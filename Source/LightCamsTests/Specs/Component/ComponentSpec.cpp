// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "Components/ActorTestSpawner.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Support/LightCamsTestHelpers.h"

namespace FLightCamsComponentSpecPrivate
{
	struct FFixture
	{
		FActorTestSpawner Spawner;
		APawn& Pawn;
		APlayerController& Controller;
		ULightCamsTestComponent& Component;

		FFixture()
			: Pawn(Spawner.SpawnActor<APawn>())
			, Controller(Spawner.SpawnActor<APlayerController>())
			, Component(*NewObject<ULightCamsTestComponent>(&Pawn))
		{
			Pawn.SetActorLocation(FVector(100.0, 200.0, 300.0));
			Pawn.AddInstanceComponent(&Component);
			Component.RegisterComponent();
			Component.StartPlay();
			Controller.Possess(&Pawn);
			Controller.SetControlRotation(FRotator(20.0, 35.0, 0.0));
		}

		~FFixture()
		{
			if (Component.HasBegunPlay()) { Component.FinishPlay(); }
		}

		FMinimalViewInfo Evaluate(float DeltaTime = 0.0f)
		{
			FMinimalViewInfo View;
			Component.EvaluateView(DeltaTime, View);
			return View;
		}
	};
}

using namespace FLightCamsComponentSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsComponentSpec, "LightCams.Component",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(ComponentOwnedFallbackProducesViewWithoutChangingControlRotation)
	{
		FFixture Fixture;
		const FRotator ControlBefore = Fixture.Controller.GetControlRotation();
		const FMinimalViewInfo View = Fixture.Evaluate();
		FVector Eye;
		FRotator EyeRotation;
		Fixture.Pawn.GetActorEyesViewPoint(Eye, EyeRotation);
		FLightCamsPose Base;
		ASSERT_THAT(IsTrue(Fixture.Component.TryGetBasePose(Base)));
		ASSERT_THAT(IsTrue(Base.Pivot.Equals(Eye, KINDA_SMALL_NUMBER)));
		ASSERT_THAT(IsTrue(View.Location.Equals(
			Eye + ControlBefore.RotateVector(FVector(-400.0, 0.0, 0.0)), KINDA_SMALL_NUMBER)));
		ASSERT_THAT(IsTrue(Fixture.Controller.GetControlRotation().Equals(ControlBefore, KINDA_SMALL_NUMBER)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(90.0f, View.FOV)));
	}

	TEST_METHOD(SameRigIsNoOpAndChangedRigPreservesRequestsAndParams)
	{
		FFixture Fixture;
		ULightCamsModeAsset* A = LightCamsTest::MakeMode(10.0f);
		ULightCamsModeAsset* B = LightCamsTest::MakeMode(20.0f);
		ULightCamsRigAsset* RigA = LightCamsTest::MakeRig(A);
		ULightCamsRigAsset* RigB = LightCamsTest::MakeRig(B);
		Fixture.Component.SetRig(RigA);
		UObject* Requester = NewObject<ULightCamsTestObject>(&Fixture.Pawn);
		Fixture.Component.RequestMode(Requester, A, 1);
		Fixture.Component.SetParam(TAG_LightCams_Param_Shoulder, 0.75f);
		Fixture.Evaluate();
		ASSERT_THAT(IsTrue(Fixture.Component.HasBasePose()));
		Fixture.Component.SetRig(RigA);
		ASSERT_THAT(IsTrue(Fixture.Component.HasBasePose()));
		ASSERT_THAT(IsTrue(Fixture.Component.GetTopMode() == A));

		Fixture.Component.SetRig(RigB);
		ASSERT_THAT(IsFalse(Fixture.Component.HasBasePose()));
		ASSERT_THAT(IsTrue(Fixture.Component.GetTopMode() == nullptr));
		ASSERT_THAT(IsTrue(Fixture.Component.GetRig() == RigB));
		FLightCamsSnapshot Snapshot;
		Fixture.Component.GetSnapshot(Snapshot);
		ASSERT_THAT(AreEqual(1, Snapshot.Memory.RequestNum));
		ASSERT_THAT(AreEqual(1, Snapshot.Params.Num()));
		Fixture.Evaluate();
		ASSERT_THAT(IsTrue(Fixture.Component.GetTopMode() == A));
	}

	TEST_METHOD(EndPlayIsIdempotentAndLeavesEmptyObservableState)
	{
		FFixture Fixture;
		Fixture.Component.SetParam(TAG_LightCams_Param_Shoulder, 1.0f);
		Fixture.Component.RequestMode(NewObject<ULightCamsTestObject>(&Fixture.Pawn), LightCamsTest::MakeMode(10.0f), 1);
		Fixture.Component.AddViewKick(FRotator(1.0, 2.0, 0.0));
		Fixture.Component.AddFovPunch(3.0f);
		Fixture.Evaluate(0.1f);
		Fixture.Component.FinishPlay();

		FLightCamsSnapshot Snapshot;
		Fixture.Component.GetSnapshot(Snapshot);
		ASSERT_THAT(AreEqual(0, Snapshot.Live.Num()));
		ASSERT_THAT(AreEqual(0, Snapshot.Params.Num()));
		ASSERT_THAT(AreEqual(0, Snapshot.Memory.RequestNum));
		ASSERT_THAT(AreEqual(0, Snapshot.Memory.CachedModeNum));
		ASSERT_THAT(IsFalse(Fixture.Component.HasBasePose()));
	}
};

#endif
