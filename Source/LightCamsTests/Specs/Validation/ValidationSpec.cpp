// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "Components/ActorTestSpawner.h"
#include "GameFramework/Pawn.h"
#include "LightCamsAdditives.h"
#include "LightCamsSolverCollision.h"
#include "LightCamsStageOrbit.h"
#include "LightCamsStagePivot.h"
#include "LightCamsStagePivotDamping.h"
#include "Support/LightCamsTestHelpers.h"

namespace FLightCamsValidationSpecPrivate
{
	template <typename T>
	TInstancedStruct<FLightCamsStage> Make(const T& Stage = T()) { return TInstancedStruct<FLightCamsStage>::Make<T>(Stage); }

	ULightCamsModeAsset* MakeShippedMode(const FGameplayTag& Tag = TAG_LightCams_Param_Shoulder)
	{
		ULightCamsModeAsset* Mode = NewObject<ULightCamsModeAsset>();
		Mode->ModeTag = Tag;
		FLightCamsStage_OrbitByPitch Orbit;
		Orbit.OffsetX.GetRichCurve()->AddKey(0.0f, -400.0f);
		Orbit.OffsetY.GetRichCurve()->AddKey(0.0f, 0.0f);
		Orbit.OffsetZ.GetRichCurve()->AddKey(0.0f, 20.0f);
		Mode->Stages.Add(Make<FLightCamsStage_Pivot>());
		Mode->Stages.Add(Make<FLightCamsStage_CrouchOffset>());
		Mode->Stages.Add(Make(Orbit));
		Mode->Stages.Add(Make<FLightCamsStage_Shoulder>());
		Mode->Stages.Add(Make<FLightCamsStage_PivotDamping>());
		Mode->Stages.Add(Make<FLightCamsStage_Lens>());
		return Mode;
	}

	FLightCamsSolver_Collision MakeCollision()
	{
		FLightCamsSolver_Collision Collision;
		Collision.Probes.AddDefaulted();
		return Collision;
	}

	ULightCamsRigAsset* MakeShippedRig(ULightCamsModeAsset* Default)
	{
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(Default);
		Rig->Solvers.Add(TInstancedStruct<FLightCamsSolver>::Make<FLightCamsSolver_Collision>(MakeCollision()));
		Rig->Additives.Add(TInstancedStruct<FLightCamsAdditive>::Make<FLightCamsAdditive_ViewKick>());
		Rig->Additives.Add(TInstancedStruct<FLightCamsAdditive>::Make<FLightCamsAdditive_FovPunch>());
		return Rig;
	}

	template <typename T>
	T& StageAt(ULightCamsModeAsset* Mode, int32 Index) { return *Mode->Stages[Index].GetMutablePtr<T>(); }

	bool Runtime(const ULightCamsModeAsset* Mode) { return Mode->ValidateRuntime().bValid; }
	bool Authoring(const ULightCamsModeAsset* Mode) { return Mode->ValidateAuthoring().bValid; }
	bool Runtime(const ULightCamsRigAsset* Rig) { return Rig->ValidateRuntime().bValid; }
	bool Authoring(const ULightCamsRigAsset* Rig) { return Rig->ValidateAuthoring().bValid; }
}

using namespace FLightCamsValidationSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsValidationSpec, "LightCams.Validation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(ValidShippedModeAndRigPass)
	{
		ULightCamsModeAsset* Mode = MakeShippedMode();
		ULightCamsRigAsset* Rig = MakeShippedRig(Mode);
		ASSERT_THAT(IsTrue(Authoring(Mode)));
		ASSERT_THAT(IsTrue(Authoring(Rig)));
	}

	TEST_METHOD(EmptyStagesRejected)
	{
		ULightCamsModeAsset* Mode = MakeShippedMode();
		Mode->Stages.Reset();
		ASSERT_THAT(IsFalse(Runtime(Mode)));
	}

	TEST_METHOD(MissingPivotRejectedByAuthoring)
	{
		ULightCamsModeAsset* Mode = MakeShippedMode();
		Mode->Stages.RemoveAt(0);
		ASSERT_THAT(IsFalse(Authoring(Mode)));
	}

	TEST_METHOD(MissingLensRejectedByAuthoring)
	{
		ULightCamsModeAsset* Mode = MakeShippedMode();
		Mode->Stages.RemoveAt(Mode->Stages.Num() - 1);
		ASSERT_THAT(IsFalse(Authoring(Mode)));
		ASSERT_THAT(IsTrue(Runtime(Mode)));
	}

	TEST_METHOD(DuplicateSingletonStageRejectedByAuthoring)
	{
		ULightCamsModeAsset* Mode = MakeShippedMode();
		Mode->Stages.Add(Make<FLightCamsStage_Shoulder>());
		ASSERT_THAT(IsFalse(Authoring(Mode)));
	}

	TEST_METHOD(NonFiniteStageScalarsRejected)
	{
		const float Bad = std::numeric_limits<float>::infinity();
		ULightCamsModeAsset* Mode = MakeShippedMode();
		StageAt<FLightCamsStage_Shoulder>(Mode, 3).Offset = NAN;
		ASSERT_THAT(IsFalse(Runtime(Mode)));
		Mode = MakeShippedMode();
		StageAt<FLightCamsStage_Lens>(Mode, 5).FOV = Bad;
		ASSERT_THAT(IsFalse(Runtime(Mode)));
		Mode = MakeShippedMode();
		StageAt<FLightCamsStage_PivotDamping>(Mode, 4).LocationLagSpeed = NAN;
		ASSERT_THAT(IsFalse(Runtime(Mode)));
		Mode = MakeShippedMode();
		StageAt<FLightCamsStage_CrouchOffset>(Mode, 1).BlendMultiplier = Bad;
		ASSERT_THAT(IsFalse(Runtime(Mode)));
		Mode = MakeShippedMode();
		Mode->BlendIn = NAN;
		ASSERT_THAT(IsFalse(Runtime(Mode)));
		Mode = MakeShippedMode();
		Mode->BlendExponent = Bad;
		ASSERT_THAT(IsFalse(Runtime(Mode)));
	}

	TEST_METHOD(NonFiniteCurveKeyRejected)
	{
		ULightCamsModeAsset* Mode = MakeShippedMode();
		StageAt<FLightCamsStage_OrbitByPitch>(Mode, 2).OffsetZ.GetRichCurve()->AddKey(30.0f, NAN);
		ASSERT_THAT(IsFalse(Runtime(Mode)));
	}

	TEST_METHOD(EmptyCurveRejected)
	{
		ULightCamsModeAsset* Mode = MakeShippedMode();
		StageAt<FLightCamsStage_OrbitByPitch>(Mode, 2).OffsetY.GetRichCurve()->Reset();
		ASSERT_THAT(IsFalse(Runtime(Mode)));
	}

	TEST_METHOD(BadPitchRangeRejected)
	{
		ULightCamsModeAsset* Mode = MakeShippedMode();
		Mode->PitchMin = 10.0f;
		Mode->PitchMax = -10.0f;
		ASSERT_THAT(IsFalse(Runtime(Mode)));
		Mode = MakeShippedMode();
		Mode->PitchMax = 95.0f;
		ASSERT_THAT(IsFalse(Runtime(Mode)));
		Mode = MakeShippedMode();
		Mode->PitchMin = NAN;
		ASSERT_THAT(IsFalse(Runtime(Mode)));
	}

	TEST_METHOD(InvalidStateTypeSizeOrAlignmentRejected)
	{
		UScriptStruct* Empty = NewObject<UScriptStruct>(GetTransientPackage());
		Empty->SetPropertiesSize(0);
		FLightCamsTestStage::CustomType = Empty;
		ULightCamsModeAsset* Mode = LightCamsTest::MakeMode(0.0f, 0.0f, ELightCamsTestStateType::Custom);
		ASSERT_THAT(IsFalse(Runtime(Mode)));
		FLightCamsTestStage::CustomType = nullptr;
	}

	TEST_METHOD(StateLayoutOverflowRejected)
	{
		UScriptStruct* Huge = NewObject<UScriptStruct>(GetTransientPackage());
		Huge->SetPropertiesSize(MAX_int32 / 2 + 8);
		FLightCamsTestStage::CustomType = Huge;
		ULightCamsModeAsset* Mode = LightCamsTest::MakeMode(0.0f, 0.0f, ELightCamsTestStateType::Custom);
		FLightCamsTestStage Second;
		Second.StateType = ELightCamsTestStateType::Custom;
		Mode->Stages.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsTestStage>(Second));
		ASSERT_THAT(IsFalse(Runtime(Mode)));
		FLightCamsTestStage::CustomType = nullptr;
	}

	TEST_METHOD(StatelessStageCannotOptIntoHandOver)
	{
		ULightCamsModeAsset* Mode = LightCamsTest::MakeMode(0.0f, 0.0f, ELightCamsTestStateType::None, true);
		ASSERT_THAT(IsFalse(Runtime(Mode)));
	}

	TEST_METHOD(DuplicateHandOverIdentityRejected)
	{
		ULightCamsModeAsset* Mode = LightCamsTest::MakeMode(0.0f, 0.0f, ELightCamsTestStateType::State4, true, TEXT("Lag"));
		FLightCamsTestStage Twin;
		Twin.StateType = ELightCamsTestStateType::State4;
		Twin.bHandOver = true;
		Twin.HandOverKey = TEXT("Lag");
		Mode->Stages.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsTestStage>(Twin));
		ASSERT_THAT(IsFalse(Runtime(Mode)));
		Mode->Stages.Last().GetMutable<FLightCamsTestStage>().HandOverKey = TEXT("Other");
		ASSERT_THAT(IsTrue(Runtime(Mode)));
	}

	TEST_METHOD(NullRigDefaultRejected)
	{
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(nullptr);
		ASSERT_THAT(IsFalse(Runtime(Rig)));
	}

	TEST_METHOD(NullTransitionTargetRejected)
	{
		ULightCamsRigAsset* Rig = MakeShippedRig(MakeShippedMode());
		Rig->Transitions.AddDefaulted();
		ASSERT_THAT(IsFalse(Runtime(Rig)));
	}

	TEST_METHOD(DuplicateExactTransitionRejected)
	{
		ULightCamsModeAsset* A = MakeShippedMode();
		ULightCamsModeAsset* B = MakeShippedMode();
		ULightCamsRigAsset* Rig = MakeShippedRig(A);
		FLightCamsTransition Row;
		Row.From = A;
		Row.To = B;
		Rig->Transitions.Add(Row);
		ASSERT_THAT(IsTrue(Runtime(Rig)));
		Rig->Transitions.Add(Row);
		ASSERT_THAT(IsFalse(Runtime(Rig)));
	}

	TEST_METHOD(DuplicateWildcardTransitionRejected)
	{
		ULightCamsModeAsset* B = MakeShippedMode();
		ULightCamsRigAsset* Rig = MakeShippedRig(MakeShippedMode());
		FLightCamsTransition Row;
		Row.To = B;
		Rig->Transitions.Add(Row);
		Rig->Transitions.Add(Row);
		ASSERT_THAT(IsFalse(Runtime(Rig)));
	}

	TEST_METHOD(CollisionWithoutMainRayRejected)
	{
		ULightCamsRigAsset* Rig = MakeShippedRig(MakeShippedMode());
		Rig->Solvers.Reset();
		FLightCamsSolver_Collision Collision;
		Rig->Solvers.Add(TInstancedStruct<FLightCamsSolver>::Make<FLightCamsSolver_Collision>(Collision));
		ASSERT_THAT(IsFalse(Runtime(Rig)));
	}

	TEST_METHOD(CollisionMainRayMustComeFirstAndBeHard)
	{
		ULightCamsRigAsset* Rig = MakeShippedRig(MakeShippedMode());
		FLightCamsSolver_Collision Collision = MakeCollision();
		Collision.Probes[0].Interval = 3;
		Rig->Solvers.Reset();
		Rig->Solvers.Add(TInstancedStruct<FLightCamsSolver>::Make<FLightCamsSolver_Collision>(Collision));
		ASSERT_THAT(IsFalse(Runtime(Rig)));
	}

	TEST_METHOD(CollisionProbeRadiusWeightAndIntervalRejected)
	{
		for (int32 Case = 0; Case < 3; ++Case)
		{
			FLightCamsSolver_Collision Collision = MakeCollision();
			FLightCamsCollisionProbe Probe;
			Probe.Interval = 2;
			if (Case == 0) { Probe.Radius = NAN; }
			if (Case == 1) { Probe.WorldWeight = 2.0f; }
			if (Case == 2) { Probe.Interval = -1; }
			Collision.Probes.Add(Probe);
			ULightCamsRigAsset* Rig = MakeShippedRig(MakeShippedMode());
			Rig->Solvers.Reset();
			Rig->Solvers.Add(TInstancedStruct<FLightCamsSolver>::Make<FLightCamsSolver_Collision>(Collision));
			ASSERT_THAT(IsFalse(Runtime(Rig)));
		}
	}

	TEST_METHOD(InvalidAdditiveRejected)
	{
		ULightCamsRigAsset* Rig = MakeShippedRig(MakeShippedMode());
		Rig->Additives[0].GetMutable<FLightCamsAdditive_ViewKick>().Frequency = NAN;
		ASSERT_THAT(IsFalse(Runtime(Rig)));
		Rig = MakeShippedRig(MakeShippedMode());
		Rig->Additives[1].GetMutable<FLightCamsAdditive_FovPunch>().Curve.GetRichCurve()->Reset();
		ASSERT_THAT(IsFalse(Runtime(Rig)));
		Rig = MakeShippedRig(MakeShippedMode());
		Rig->Additives[1].GetMutable<FLightCamsAdditive_FovPunch>().Duration = 0.0f;
		ASSERT_THAT(IsFalse(Runtime(Rig)));
	}

	TEST_METHOD(DuplicateModeTagsInARigModeSetRejectedByAuthoring)
	{
		ULightCamsModeAsset* A = MakeShippedMode();
		ULightCamsModeAsset* B = MakeShippedMode();
		ULightCamsRigAsset* Rig = MakeShippedRig(A);
		FLightCamsTransition Row;
		Row.To = B;
		Rig->Transitions.Add(Row);
		ASSERT_THAT(IsTrue(Runtime(Rig)));
		ASSERT_THAT(IsFalse(Authoring(Rig)));
		B->ModeTag = TAG_LightCams_Param_AimAlpha;
		ASSERT_THAT(IsTrue(Authoring(Rig)));
	}

	TEST_METHOD(InvalidRequestedModeIsSkippedAndTheLastGoodStateSurvives)
	{
		FLightCamsRuntime Runtime;
		ULightCamsModeAsset* Good = LightCamsTest::MakeMode(10.0f);
		ULightCamsModeAsset* Bad = LightCamsTest::MakeMode(20.0f);
		Runtime.SetRig(LightCamsTest::MakeRig(Good));
		FLightCamsPose Pose;
		ASSERT_THAT(IsTrue(Runtime.Evaluate(LightCamsTest::Context(0.1f), nullptr, Pose)));
		UObject* Requester = NewObject<ULightCamsTestObject>();
		Bad->PitchMin = 50.0f;
		Bad->PitchMax = -50.0f;
		Runtime.GetResolver().Request(Requester, Bad, 5);
		ASSERT_THAT(IsTrue(Runtime.Evaluate(LightCamsTest::Context(0.1f), nullptr, Pose)));
		ASSERT_THAT(IsTrue(Runtime.GetTopMode() == Good));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(10.0, Pose.Location.X)));
	}

	TEST_METHOD(InvalidRigFallsBackToTheComponentRigWithOneWarning)
	{
		TestRunner->AddExpectedError(TEXT("rejected invalid"), EAutomationExpectedErrorFlags::Contains, 1);
		FActorTestSpawner Spawner;
		APawn& Pawn = Spawner.SpawnActor<APawn>();
		ULightCamsTestComponent& Component = *NewObject<ULightCamsTestComponent>(&Pawn);
		Pawn.AddInstanceComponent(&Component);
		Component.RegisterComponent();
		Component.StartPlay();
		ULightCamsRigAsset* Invalid = LightCamsTest::MakeRig(nullptr);
		Component.SetRig(Invalid);
		Component.SetRig(Invalid);
		FMinimalViewInfo View;
		Component.EvaluateView(0.1f, View);
		ASSERT_THAT(IsTrue(Component.GetRig() != Invalid && Component.GetRig() != nullptr));
		ASSERT_THAT(IsTrue(Component.HasBasePose()));
		Component.FinishPlay();
	}

#if WITH_EDITOR
	TEST_METHOD(EditorValidationTranslatesTheSameFindings)
	{
		ULightCamsModeAsset* Mode = MakeShippedMode();
		FDataValidationContext Clean;
		ASSERT_THAT(IsTrue(Mode->IsDataValid(Clean) == EDataValidationResult::Valid));
		ASSERT_THAT(AreEqual(0, Clean.GetNumErrors()));

		Mode->Stages.RemoveAt(0);
		FDataValidationContext Context;
		ASSERT_THAT(IsTrue(Mode->IsDataValid(Context) == EDataValidationResult::Invalid));
		ASSERT_THAT(AreEqual(1, Context.GetNumErrors()));

		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(nullptr);
		FDataValidationContext RigContext;
		ASSERT_THAT(IsTrue(Rig->IsDataValid(RigContext) == EDataValidationResult::Invalid));
		ASSERT_THAT(AreEqual(1, RigContext.GetNumErrors()));
	}
#endif
};
#endif
