// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "Components/ActorTestSpawner.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "LightCamsBuild.h"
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
		// RigB runs A too, so A's request, kept across the rig change, can win again.
		ULightCamsRigAsset* RigB = LightCamsTest::MakeRig(B, { A });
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

	TEST_METHOD(OrthographicLensReachesTheViewAndTargetCanBeAnotherActor)
	{
		FFixture Fixture;
		ULightCamsModeAsset* Overhead = NewObject<ULightCamsModeAsset>();
		FLightCamsOverheadPreset Preset;
		Preset.Rotation = FRotator(-90.0, 0.0, 0.0);
		Preset.Distance = 1000.0f;
		Preset.OrthoWidth = 1200.0f;
		Preset.bArmFromCapsuleCenter = false;
		LightCamsPresets::Overhead(*Overhead, Preset);
		Fixture.Component.SetRig(LightCamsTest::MakeRig(Overhead));
		FMinimalViewInfo View = Fixture.Evaluate();
		ASSERT_THAT(IsTrue(View.ProjectionMode == ECameraProjectionMode::Orthographic));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(View.OrthoWidth, 1200.0f)));

		AActor& Other = Fixture.Spawner.SpawnActor<AActor>();
		USceneComponent* Root = NewObject<USceneComponent>(&Other);
		Other.SetRootComponent(Root);
		Root->RegisterComponent();
		Other.SetActorLocation(FVector(5000.0, 0.0, 0.0));
		Fixture.Component.SetTarget(&Other);
		ASSERT_THAT(IsTrue(Fixture.Component.GetTarget() == &Other));
		View = Fixture.Evaluate();
		ASSERT_THAT(IsTrue(View.Location.Equals(FVector(5000.0, 0.0, 1000.0), 0.5)));
		Fixture.Component.SetTarget(nullptr);
		ASSERT_THAT(IsTrue(Fixture.Component.GetTarget() == &Fixture.Pawn));
	}

	TEST_METHOD(IsModeActiveMatchesTheTopModeTagHierarchically)
	{
		FFixture Fixture;
		ULightCamsModeAsset* Mode = LightCamsTest::MakeMode(10.0f);
		Fixture.Component.SetRig(LightCamsTest::MakeRig(Mode));
		Fixture.Evaluate();
		const FGameplayTag Parent = FGameplayTag::RequestGameplayTag(TEXT("LightCams.Param"));
		ASSERT_THAT(IsTrue(Fixture.Component.IsModeActive(TAG_LightCams_Param_Shoulder, true)));
		ASSERT_THAT(IsTrue(Fixture.Component.IsModeActive(Parent)));
		ASSERT_THAT(IsFalse(Fixture.Component.IsModeActive(Parent, true)));
		ASSERT_THAT(IsFalse(Fixture.Component.IsModeActive(TAG_LightCams_Param_AimAlpha)));
	}

	TEST_METHOD(ModeWeightByTagRisesThroughTheBlend)
	{
		FFixture Fixture;
		ULightCamsModeAsset* Base = LightCamsTest::MakeMode(0.0f);
		ULightCamsModeAsset* Aim = LightCamsTest::MakeMode(10.0f, 1.0f);
		Aim->ModeTag = TAG_LightCams_Param_AimAlpha;
		Aim->MarkModified();
		Fixture.Component.SetRig(LightCamsTest::MakeRig(Base, { Aim }));
		Fixture.Evaluate(0.1f);
		ASSERT_THAT(IsTrue(FMath::IsNearlyZero(Fixture.Component.GetModeWeight(TAG_LightCams_Param_AimAlpha))));
		Fixture.Component.RequestMode(NewObject<ULightCamsTestObject>(&Fixture.Pawn), Aim, 1);
		for (int32 Frame = 0; Frame < 4; ++Frame) { Fixture.Evaluate(0.1f); }
		ASSERT_THAT(IsTrue(Fixture.Component.IsModeActive(TAG_LightCams_Param_AimAlpha)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Component.GetModeWeight(TAG_LightCams_Param_AimAlpha), 0.4f, 0.001f)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Component.GetModeWeight(TAG_LightCams_Param_Shoulder), 0.6f, 0.001f)));
	}

	TEST_METHOD(RequestModeByTagPicksTheRigsModeAndAnUnknownTagClearsTheRequest)
	{
		FFixture Fixture;
		ULightCamsModeAsset* Base = LightCamsTest::MakeMode(0.0f);
		ULightCamsModeAsset* Aim = LightCamsTest::MakeMode(10.0f);
		Aim->ModeTag = TAG_LightCams_Param_AimAlpha;
		Aim->MarkModified();
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(Base);
		Rig->Modes.Add(Aim);
		Rig->MarkModified();
		Fixture.Component.SetRig(Rig);
		UObject* Requester = NewObject<ULightCamsTestObject>(&Fixture.Pawn);

		ASSERT_THAT(IsTrue(Rig->FindMode(TAG_LightCams_Param_Shoulder) == Base));
		ASSERT_THAT(IsTrue(Fixture.Component.RequestModeByTag(Requester, TAG_LightCams_Param_AimAlpha, 1)));
		Fixture.Evaluate();
		ASSERT_THAT(IsTrue(Fixture.Component.GetTopMode() == Aim));

		ASSERT_THAT(IsFalse(Fixture.Component.RequestModeByTag(Requester, TAG_LightCams_Param_Zoom, 1)));
		Fixture.Evaluate();
		ASSERT_THAT(IsTrue(Fixture.Component.GetTopMode() == Base));
		ASSERT_THAT(IsFalse(Fixture.Component.RequestModeByTag(Requester, FGameplayTag(), 1)));
	}

	TEST_METHOD(ARigRefusesAnInvalidListedModeAndTwoModesWithOneTag)
	{
		ULightCamsModeAsset* Base = LightCamsTest::MakeMode(0.0f);
		ULightCamsModeAsset* Listed = LightCamsTest::MakeMode(10.0f);
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(Base);
		Rig->Modes.Add(Listed);
		Rig->MarkModified();
		ASSERT_THAT(IsTrue(Rig->ValidateRuntime().bValid));
		ASSERT_THAT(IsFalse(Rig->ValidateAuthoring().bValid));

		Rig->Modes.Add(nullptr);
		Rig->MarkModified();
		ASSERT_THAT(IsTrue(Rig->ValidateRuntime().bValid));
		Listed->ModeTag = TAG_LightCams_Param_Zoom;
		Listed->MarkModified();
		ASSERT_THAT(IsFalse(Rig->ValidateAuthoring().bValid));
		Rig->Modes.Pop();
		Rig->MarkModified();

		Listed->ModeTag = TAG_LightCams_Param_Zoom;
		Listed->MarkModified();
		ASSERT_THAT(IsTrue(Rig->ValidateAuthoring().bValid));
	}

	TEST_METHOD(SnapshotListsRequestsInWinningOrder)
	{
		FFixture Fixture;
		ULightCamsModeAsset* Mode = LightCamsTest::MakeMode(10.0f);
		Fixture.Component.SetRig(LightCamsTest::MakeRig(LightCamsTest::MakeMode(0.0f), { Mode }));
		UObject* Low = NewObject<ULightCamsTestObject>(&Fixture.Pawn, TEXT("Low"));
		UObject* High = NewObject<ULightCamsTestObject>(&Fixture.Pawn, TEXT("High"));
		UObject* Newer = NewObject<ULightCamsTestObject>(&Fixture.Pawn, TEXT("Newer"));
		Fixture.Component.RequestMode(Low, Mode, 1);
		Fixture.Component.RequestMode(High, Mode, 7);
		Fixture.Component.RequestMode(Newer, Mode, 1);
		FLightCamsSnapshot Snapshot;
		Fixture.Component.GetSnapshot(Snapshot);
		ASSERT_THAT(AreEqual(3, Snapshot.Requests.Num()));
		ASSERT_THAT(IsTrue(Snapshot.Requests[0].Requester == TEXT("High") && Snapshot.Requests[0].Priority == 7));
		ASSERT_THAT(IsTrue(Snapshot.Requests[1].Requester == TEXT("Newer")));
		ASSERT_THAT(IsTrue(Snapshot.Requests[2].Requester == TEXT("Low")));
	}

	TEST_METHOD(SetRigAsyncAppliesALoadedRigAtOnceAndNullClears)
	{
		FFixture Fixture;
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(LightCamsTest::MakeMode(10.0f));
		Fixture.Component.SetRigAsync(TSoftObjectPtr<ULightCamsRigAsset>(Rig));
		ASSERT_THAT(IsFalse(Fixture.Component.IsRigLoading()));
		ASSERT_THAT(IsTrue(Fixture.Component.GetRig() == Rig));
		Fixture.Component.SetRigAsync(TSoftObjectPtr<ULightCamsRigAsset>());
		ASSERT_THAT(IsTrue(Fixture.Component.GetRig() != Rig && Fixture.Component.GetRig() != nullptr));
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
