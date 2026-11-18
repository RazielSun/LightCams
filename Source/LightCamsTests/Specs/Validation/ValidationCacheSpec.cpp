// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "LightCamsSolverCollision.h"
#include "Support/LightCamsTestHelpers.h"
#include "UObject/UnrealType.h"

TEST_CLASS_WITH_FLAGS(FLightCamsValidationCacheSpec, "LightCams.Validation.Cache",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(ResultIsCachedUntilTheGenerationChanges)
	{
		ULightCamsModeAsset* Mode = LightCamsTest::MakeMode(1.0f);
		ASSERT_THAT(IsTrue(Mode->IsRuntimeValid()));
		Mode->PitchMin = 50.0f;
		Mode->PitchMax = -50.0f;
		ASSERT_THAT(IsTrue(Mode->IsRuntimeValid()));
		LightCamsInvalidateValidation();
		ASSERT_THAT(IsFalse(Mode->IsRuntimeValid()));
	}

	TEST_METHOD(RigCacheSeesItsModeChange)
	{
		ULightCamsModeAsset* Mode = LightCamsTest::MakeMode(1.0f);
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(Mode);
		ASSERT_THAT(IsTrue(Rig->IsRuntimeValid()));
		Mode->Stages.Reset();
		LightCamsInvalidateValidation();
		ASSERT_THAT(IsFalse(Rig->IsRuntimeValid()));
	}

#if WITH_EDITOR
	TEST_METHOD(EditorPropertyChangeInvalidates)
	{
		ULightCamsModeAsset* Mode = LightCamsTest::MakeMode(1.0f);
		ASSERT_THAT(IsTrue(Mode->IsRuntimeValid()));
		Mode->BlendIn = -1.0f;
		FPropertyChangedEvent Event(ULightCamsModeAsset::StaticClass()->FindPropertyByName(TEXT("BlendIn")));
		Mode->PostEditChangeProperty(Event);
		ASSERT_THAT(IsFalse(Mode->IsRuntimeValid()));
	}
#endif

	TEST_METHOD(MarkModifiedRecomputesAfterARuntimeEdit)
	{
		ULightCamsModeAsset* Mode = LightCamsTest::MakeMode(1.0f);
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(Mode);
		ASSERT_THAT(IsTrue(Mode->IsRuntimeValid() && Rig->IsRuntimeValid()));
		Mode->PitchMin = 50.0f;
		Mode->PitchMax = -50.0f;
		ASSERT_THAT(IsTrue(Mode->IsRuntimeValid()));
		Mode->MarkModified();
		ASSERT_THAT(IsFalse(Mode->IsRuntimeValid()));
		Mode->PitchMin = -50.0f;
		Mode->PitchMax = 50.0f;
		// LCR-9: an edit is the edited asset's news; the rig that names the mode follows it.
		Rig->MarkModified();
		ASSERT_THAT(IsFalse(Mode->IsRuntimeValid()));
		Mode->MarkModified();
		ASSERT_THAT(IsTrue(Mode->IsRuntimeValid() && Rig->IsRuntimeValid()));
	}

	/** LCR-9: marking one asset modified rechecks only the runtimes that run it, not every camera in every world. */
	TEST_METHOD(AnEditRechecksOnlyTheRuntimesThatUseTheAsset)
	{
		ULightCamsModeAsset* Used = LightCamsTest::MakeMode(1.0f);
		ULightCamsModeAsset* Other = LightCamsTest::MakeMode(2.0f);
		FLightCamsRuntime Runtime;
		Runtime.SetRig(LightCamsTest::MakeRig(Used));
		FLightCamsPose Pose;
		for (int32 Frame = 0; Frame < 3; ++Frame) { ASSERT_THAT(IsTrue(Runtime.Evaluate(LightCamsTest::Context(0.1f), nullptr, Pose))); }
		const uint64 Warm = Runtime.GetCounters().LayoutRefreshes;
		Other->MarkModified();
		ASSERT_THAT(IsTrue(Runtime.Evaluate(LightCamsTest::Context(0.1f), nullptr, Pose)));
		ASSERT_THAT(AreEqual(Warm, Runtime.GetCounters().LayoutRefreshes));
		Used->MarkModified();
		ASSERT_THAT(IsTrue(Runtime.Evaluate(LightCamsTest::Context(0.1f), nullptr, Pose)));
		ASSERT_THAT(AreEqual(Warm + 1, Runtime.GetCounters().LayoutRefreshes));
		// The global switch still reaches everything.
		LightCamsInvalidateValidation();
		ASSERT_THAT(IsTrue(Runtime.Evaluate(LightCamsTest::Context(0.1f), nullptr, Pose)));
		ASSERT_THAT(AreEqual(Warm + 2, Runtime.GetCounters().LayoutRefreshes));
	}

	TEST_METHOD(BareBaseStagesSolversAndAdditivesAreRejected)
	{
		ULightCamsModeAsset* Mode = LightCamsTest::MakeMode(1.0f);
		Mode->Stages.Add(TInstancedStruct<FLightCamsStage>::Make());
		ASSERT_THAT(IsFalse(Mode->ValidateRuntime().bValid));
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(LightCamsTest::MakeMode(1.0f));
		// A typed struct passed to Make without its type is sliced to the base: exactly what this catches.
		FLightCamsSolver_Collision Collision;
		Collision.Probes.AddDefaulted();
		Rig->Solvers.Add(TInstancedStruct<FLightCamsSolver>::Make(Collision));
		ASSERT_THAT(IsFalse(Rig->ValidateRuntime().bValid));
		Rig->Solvers.Reset();
		Rig->Additives.Add(TInstancedStruct<FLightCamsAdditive>::Make());
		ASSERT_THAT(IsFalse(Rig->ValidateRuntime().bValid));
	}

	TEST_METHOD(ModeTagIsOptionalAndOnlySetTagsMustBeUnique)
	{
		ULightCamsModeAsset* A = LightCamsTest::MakeMode(1.0f);
		ULightCamsModeAsset* B = LightCamsTest::MakeMode(2.0f);
		A->ModeTag = FGameplayTag();
		B->ModeTag = FGameplayTag();
		ASSERT_THAT(IsTrue(A->ValidateRuntime().bValid));
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(A);
		FLightCamsTransition& Row = Rig->Transitions.AddDefaulted_GetRef();
		Row.To = B;
		ASSERT_THAT(IsTrue(Rig->ValidateAuthoring().bValid));
		A->ModeTag = B->ModeTag = TAG_LightCams_Param_Shoulder;
		ASSERT_THAT(IsFalse(Rig->ValidateAuthoring().bValid));
	}
};

#endif
