// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "Components/ActorTestSpawner.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Support/LightCamsTestHelpers.h"

namespace FLightCamsManagerSpecPrivate
{
	constexpr float Step = 1.0f / 60.0f;

	/** Gives the spec its own frame numbers and puts the engine counter back afterwards. */
	struct FFrameScope
	{
		const uint64 Saved = GFrameCounter;
		FFrameScope() { GFrameCounter = 1000; }
		~FFrameScope() { GFrameCounter = Saved; }
		void Next() { ++GFrameCounter; }
	};

	struct FFixture
	{
		FFrameScope Frames;
		FActorTestSpawner Spawner;
		APawn& Pawn;
		APlayerController& Controller;
		ALightCamsTestManager& Manager;
		ULightCamsTestComponent& Component;
		ULightCamsModeAsset* Wide;
		ULightCamsModeAsset* Narrow;
		UObject* Requester = NewObject<ULightCamsTestObject>();

		FFixture()
			: Pawn(Spawner.SpawnActor<APawn>())
			, Controller(Spawner.SpawnActor<APlayerController>())
			, Manager(Spawner.SpawnActor<ALightCamsTestManager>())
			, Component(*NewObject<ULightCamsTestComponent>(&Pawn, TEXT("CamA")))
			, Wide(LightCamsTest::MakeMode(0.0f))
			, Narrow(LightCamsTest::MakeMode(0.0f))
		{
			Narrow->PitchMin = -60.0f;
			Narrow->PitchMax = 60.0f;
			Pawn.AddInstanceComponent(&Component);
			Component.RegisterComponent();
			Component.StartPlay();
			Controller.Possess(&Pawn);
			Controller.SetControlRotation(FRotator(10.0, 20.0, 0.0));
			Component.SetRig(LightCamsTest::MakeRig(Wide, { Narrow }));
			Manager.Active = &Component;
			Evaluate(0.0f);
		}

		~FFixture()
		{
			if (Component.HasBegunPlay()) { Component.FinishPlay(); }
		}

		void Evaluate(float DeltaTime)
		{
			FMinimalViewInfo View;
			Component.EvaluateView(DeltaTime, View);
		}

		FRotator Process(float Pitch)
		{
			FRotator View(Pitch, 0.0, 0.0);
			FRotator Delta = FRotator::ZeroRotator;
			Manager.ProcessViewRotation(Step, View, Delta);
			return View;
		}
	};
}

using namespace FLightCamsManagerSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsManagerSpec, "LightCams.Manager",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(ConstructorOwnsThePluginDefaults)
	{
		FFixture Fixture;
		ASSERT_THAT(IsTrue(Fixture.Manager.DefaultFOV == 80.0f));
		ASSERT_THAT(IsTrue(Fixture.Manager.ViewPitchMin == -89.0f && Fixture.Manager.ViewPitchMax == 89.0f));
	}

	TEST_METHOD(NarrowingClampsControlRotationAtTheEffectiveLimit)
	{
		FFixture Fixture;
		ASSERT_THAT(IsTrue(Fixture.Process(88.0f).Pitch == 88.0f));
		Fixture.Component.RequestMode(Fixture.Requester, Fixture.Narrow, 1);
		Fixture.Evaluate(Step);
		Fixture.Frames.Next();
		ASSERT_THAT(IsTrue(Fixture.Process(88.0f).Pitch == 86.0f));
		ASSERT_THAT(IsTrue(Fixture.Manager.ViewPitchMax == 86.0f && Fixture.Manager.ViewPitchMin == -86.0f));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(-86.0, FRotator::NormalizeAxis(Fixture.Process(-88.0f).Pitch))));
	}

	TEST_METHOD(ADuplicateCallInOneEngineFrameDoesNotAdvanceTwice)
	{
		FFixture Fixture;
		Fixture.Process(0.0f);
		Fixture.Component.RequestMode(Fixture.Requester, Fixture.Narrow, 1);
		Fixture.Evaluate(Step);
		Fixture.Frames.Next();
		Fixture.Process(88.0f);
		ASSERT_THAT(IsTrue(Fixture.Process(88.0f).Pitch == 86.0f));
		ASSERT_THAT(IsTrue(Fixture.Component.GetEffectivePitchLimits().Max == 86.0f));
		Fixture.Frames.Next();
		ASSERT_THAT(IsTrue(Fixture.Process(88.0f).Pitch == 83.0f));
	}

	TEST_METHOD(LosingTheComponentRestoresTheDefaultLimits)
	{
		FFixture Fixture;
		Fixture.Process(0.0f);
		Fixture.Component.RequestMode(Fixture.Requester, Fixture.Narrow, 1);
		Fixture.Evaluate(Step);
		Fixture.Frames.Next();
		Fixture.Process(0.0f);
		ASSERT_THAT(IsTrue(Fixture.Manager.ViewPitchMax < 89.0f));
		Fixture.Manager.Active = nullptr;
		Fixture.Frames.Next();
		ASSERT_THAT(IsTrue(Fixture.Process(88.0f).Pitch == 88.0f));
		ASSERT_THAT(IsTrue(Fixture.Manager.ViewPitchMin == -89.0f && Fixture.Manager.ViewPitchMax == 89.0f));
	}

	TEST_METHOD(CameraEvaluationAndProcessingNeverWriteControlRotation)
	{
		FFixture Fixture;
		const FRotator Before = Fixture.Controller.GetControlRotation();
		Fixture.Component.RequestMode(Fixture.Requester, Fixture.Narrow, 1);
		for (int32 Frame = 0; Frame < 5; ++Frame)
		{
			Fixture.Frames.Next();
			Fixture.Process(88.0f);
			Fixture.Evaluate(Step);
		}
		ASSERT_THAT(IsTrue(Fixture.Controller.GetControlRotation() == Before));
	}

	TEST_METHOD(SelectionPrefersTheMostRecentlyEvaluatedComponentThenTheLowestName)
	{
		FFixture Fixture;
		ULightCamsTestComponent& Other = *NewObject<ULightCamsTestComponent>(&Fixture.Pawn, TEXT("CamB"));
		Fixture.Pawn.AddInstanceComponent(&Other);
		Other.RegisterComponent();
		Other.StartPlay();
		ALightCamsPlayerCameraManager& Real = Fixture.Spawner.SpawnActor<ALightCamsPlayerCameraManager>();
		Real.ViewTarget.Target = &Fixture.Pawn;
		FMinimalViewInfo View;

		Fixture.Frames.Next();
		Other.EvaluateView(Step, View);
		ASSERT_THAT(IsTrue(Real.FindActiveLightCams() == &Other));
		Fixture.Frames.Next();
		Fixture.Component.EvaluateView(Step, View);
		ASSERT_THAT(IsTrue(Real.FindActiveLightCams() == &Fixture.Component));
		Fixture.Frames.Next();
		Fixture.Component.EvaluateView(Step, View);
		Other.EvaluateView(Step, View);
		ASSERT_THAT(IsTrue(Real.FindActiveLightCams() == &Fixture.Component));
		Other.FinishPlay();
	}
};
#endif
