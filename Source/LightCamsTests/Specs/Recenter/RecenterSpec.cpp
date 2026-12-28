// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "Camera/PlayerCameraManager.h"
#include "CQTest.h"
#include "Components/ActorTestSpawner.h"
#include "GameFramework/Character.h"
#include "LightCamsStages.h"
#include "LightCamsPlayerCameraManager.h"
#include "Support/LightCamsTestHelpers.h"

namespace FLightCamsRecenterSpecPrivate
{
	FGameplayTag BlockTag() { return TAG_LightCams_Param_AimAlpha; }

	/** A moving target with a LightCams camera whose mode recenters after half a second at 90 degrees per second. */
	struct FFixture
	{
		FActorTestSpawner Spawner;
		ALightCamsTestTarget& Target;
		ULightCamsTestComponent& Component;

		FFixture()
			: Target(Spawner.SpawnActor<ALightCamsTestTarget>())
			, Component(*NewObject<ULightCamsTestComponent>(&Target))
		{
			Target.AddInstanceComponent(&Component);
			Component.RegisterComponent();
			Component.StartPlay();
			ULightCamsModeAsset* Mode = LightCamsTest::MakeMode(0.0f);
			Mode->Recenter.bEnabled = true;
			Mode->Recenter.Delay = 0.5f;
			Mode->Recenter.YawSpeed = 90.0f;
			Mode->Recenter.MinSpeed = 50.0f;
			Mode->Recenter.BlockParam = BlockTag();
			Mode->MarkModified();
			Component.SetRig(LightCamsTest::MakeRig(Mode));
			FMinimalViewInfo View;
			Component.EvaluateView(0.0f, View);
			Target.Velocity = FVector(0.0, 300.0, 0.0);
		}

		~FFixture()
		{
			if (Component.HasBegunPlay()) { Component.FinishPlay(); }
		}

		/** One camera-manager step with the given look input; returns the delta the manager would add. */
		FRotator Step(const FRotator& Input = FRotator::ZeroRotator, const FRotator& View = FRotator::ZeroRotator)
		{
			FRotator Delta = Input;
			Component.ApplyRecenter(0.25f, View, Delta);
			return Delta;
		}
	};
}

using namespace FLightCamsRecenterSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsRecenterSpec, "LightCams.Recenter",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(TurnsTowardTheMotionAfterTheDelayAtItsSpeed)
	{
		FFixture Fixture;
		ASSERT_THAT(IsTrue(Fixture.Step().IsZero()));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Step().Yaw, 22.5, 0.01)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Step(FRotator::ZeroRotator, FRotator(0.0, 85.0, 0.0)).Yaw, 5.0, 0.01)));
	}

	TEST_METHOD(LookInputRestartsTheWait)
	{
		FFixture Fixture;
		Fixture.Step();
		Fixture.Step();
		ASSERT_THAT(IsTrue(Fixture.Step(FRotator(0.0, 1.0, 0.0)).Equals(FRotator(0.0, 1.0, 0.0))));
		ASSERT_THAT(IsTrue(Fixture.Step().IsZero()));
		ASSERT_THAT(IsFalse(Fixture.Step().IsZero()));
	}

	TEST_METHOD(ABlockParameterOrASlowTargetHoldsItOff)
	{
		FFixture Fixture;
		Fixture.Component.SetParam(BlockTag(), 1.0f);
		for (int32 Frame = 0; Frame < 8; ++Frame) { ASSERT_THAT(IsTrue(Fixture.Step().IsZero())); }
		Fixture.Component.SetParam(BlockTag(), 0.0f);
		Fixture.Target.Velocity = FVector(0.0, 20.0, 0.0);
		ASSERT_THAT(IsTrue(Fixture.Step().IsZero()));
		Fixture.Target.Velocity = FVector(0.0, 300.0, 0.0);
		ASSERT_THAT(IsFalse(Fixture.Step().IsZero()));
	}

	TEST_METHOD(AnEngineCameraManagerRecentersThroughTheModifier)
	{
		FFixture Fixture;
		APlayerCameraManager& Manager = Fixture.Spawner.SpawnActor<APlayerCameraManager>();
		Manager.AddNewCameraModifier(ULightCamsPitchModifier::StaticClass());
		Manager.ViewTarget.Target = &Fixture.Target;
		FRotator View = FRotator::ZeroRotator;
		for (int32 Frame = 0; Frame < 60; ++Frame)
		{
			FRotator Delta = FRotator::ZeroRotator;
			Manager.ProcessViewRotation(0.1f, View, Delta);
		}
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(View.Yaw, 90.0, 0.01)));
	}

	TEST_METHOD(AttentionTurnsTowardAPointAtItsSpeedAndInputStopsIt)
	{
		FFixture Fixture;
		Fixture.Target.Velocity = FVector::ZeroVector;
		Fixture.Component.LookAtPoint(Fixture.Component.GetComponentLocation() + FVector(0.0, 1000.0, 0.0), 40.0f);
		ASSERT_THAT(IsTrue(Fixture.Component.HasAttention()));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Step().Yaw, 10.0, 0.01)));
		ASSERT_THAT(IsTrue(Fixture.Step(FRotator(0.0, -1.0, 0.0)).Equals(FRotator(0.0, -1.0, 0.0))));
		ASSERT_THAT(IsFalse(Fixture.Component.HasAttention()));
	}

	TEST_METHOD(TurnToReachesTheRotationAndEnds)
	{
		FFixture Fixture;
		Fixture.Target.Velocity = FVector::ZeroVector;
		Fixture.Component.TurnTo(FRotator(-10.0, 30.0, 0.0), 120.0f);
		const FRotator First = Fixture.Step();
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(First.Yaw, 30.0, 0.01) && FMath::IsNearlyEqual(First.Pitch, -10.0, 0.01)));
		ASSERT_THAT(IsFalse(Fixture.Component.HasAttention()));
	}

	TEST_METHOD(TimedAttentionKeepsTrackingAnActorUntilItsTimeRunsOut)
	{
		FFixture Fixture;
		Fixture.Target.Velocity = FVector::ZeroVector;
		ACharacter& Point = Fixture.Spawner.SpawnActor<ACharacter>();
		Point.SetActorLocation(FVector(0.0, 1000.0, 0.0));
		Fixture.Component.LookAtActor(&Point, 90.0f, 0.6f);
		Fixture.Step();
		Fixture.Step();
		ASSERT_THAT(IsTrue(Fixture.Component.HasAttention()));
		Fixture.Step();
		ASSERT_THAT(IsFalse(Fixture.Component.HasAttention()));
	}

	TEST_METHOD(AModeWithoutRecenterNeverTurns)
	{
		FFixture Fixture;
		Fixture.Component.SetRig(LightCamsTest::MakeRig(LightCamsTest::MakeMode(5.0f)));
		FMinimalViewInfo View;
		Fixture.Component.EvaluateView(0.0f, View);
		for (int32 Frame = 0; Frame < 8; ++Frame) { ASSERT_THAT(IsTrue(Fixture.Step().IsZero())); }
	}
};

TEST_CLASS_WITH_FLAGS(FLightCamsImpulseSpec, "LightCams.Recenter.Impulse",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(TraumaAtReachesCamerasByDistance)
	{
		FActorTestSpawner Spawner;
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(LightCamsTest::MakeMode(0.0f));
		Rig->Additives.Add(TInstancedStruct<FLightCamsAdditive>::Make<FLightCamsAdditive_Trauma>());
		TArray<ULightCamsTestComponent*> Cameras;
		for (const double X : { 0.0, 800.0, 5000.0 })
		{
			ACharacter& Character = Spawner.SpawnActor<ACharacter>();
			Character.SetActorLocation(FVector(X, 0.0, 0.0));
			ULightCamsTestComponent* Camera = NewObject<ULightCamsTestComponent>(&Character);
			Character.AddInstanceComponent(Camera);
			Camera->RegisterComponent();
			Camera->StartPlay();
			Camera->SetRig(Rig);
			Cameras.Add(Camera);
		}
		ASSERT_THAT(AreEqual(2, ULightCamsComponent::AddTraumaAt(&Spawner.GetWorld(), FVector::ZeroVector, 1.0f, 300.0f, 1500.0f)));
		bool bNearShook = false;
		for (int32 Frame = 0; Frame < 10; ++Frame)
		{
			FMinimalViewInfo Near, Far;
			Cameras[0]->EvaluateView(1.0f / 60.0f, Near);
			Cameras[2]->EvaluateView(1.0f / 60.0f, Far);
			bNearShook |= !Near.Rotation.IsNearlyZero(0.01);
			ASSERT_THAT(IsTrue(Far.Rotation.IsNearlyZero(1.0e-4)));
		}
		ASSERT_THAT(IsTrue(bNearShook));
		for (ULightCamsTestComponent* Camera : Cameras) { Camera->FinishPlay(); }
	}
};

#endif
