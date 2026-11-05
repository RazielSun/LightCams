// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "LightCamsScriptLibrary.h"
#include "LightCamsStagePivot.h"

TEST_CLASS_WITH_FLAGS(FLightCamsScriptLibrarySpec, "LightCams.Scripting",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(StagesAreBuiltByTypeByTextAndEditedByProperty)
	{
		ULightCamsModeAsset* Mode = NewObject<ULightCamsModeAsset>();
		ASSERT_THAT(AreEqual(0, ULightCamsScriptLibrary::AddStage(Mode, FLightCamsStage_Pivot::StaticStruct())));
		ASSERT_THAT(AreEqual(-1, ULightCamsScriptLibrary::AddStage(Mode, FLightCamsStage::StaticStruct())));
		ASSERT_THAT(AreEqual(1, ULightCamsScriptLibrary::AddStageFromText(Mode, TEXT("/Script/LightCams.LightCamsStage_Lens(FOV=55.000000)"))));
		ASSERT_THAT(AreEqual(-1, ULightCamsScriptLibrary::AddStageFromText(Mode, TEXT("/Script/Engine.Vector(X=1)"))));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Mode->Stages[1].Get<FLightCamsStage_Lens>().FOV, 55.0f)));

		ASSERT_THAT(IsTrue(ULightCamsScriptLibrary::SetStageProperty(Mode, 0, TEXT("RotationSource"), TEXT("Fixed"))));
		ASSERT_THAT(IsTrue(ULightCamsScriptLibrary::SetStageProperty(Mode, 0, TEXT("FixedRotation"), TEXT("(Pitch=-45.000000,Yaw=30.000000,Roll=0.000000)"))));
		ASSERT_THAT(IsFalse(ULightCamsScriptLibrary::SetStageProperty(Mode, 0, TEXT("NoSuchField"), TEXT("1"))));
		const FLightCamsStage_Pivot& Pivot = Mode->Stages[0].Get<FLightCamsStage_Pivot>();
		ASSERT_THAT(IsTrue(Pivot.RotationSource == ELightCamsRotationSource::Fixed));
		ASSERT_THAT(IsTrue(Pivot.FixedRotation.Equals(FRotator(-45.0, 30.0, 0.0), 0.01)));

		const FString Text = ULightCamsScriptLibrary::GetStageText(Mode, 1);
		ASSERT_THAT(IsTrue(Text.StartsWith(TEXT("/Script/LightCams.LightCamsStage_Lens(")), *Text));
		ASSERT_THAT(AreEqual(2, ULightCamsScriptLibrary::AddStageFromText(Mode, Text)));
		ASSERT_THAT(IsTrue(ULightCamsScriptLibrary::RemoveStage(Mode, 2)));
		ASSERT_THAT(IsTrue(ULightCamsScriptLibrary::ValidateMode(Mode).IsEmpty(), *ULightCamsScriptLibrary::ValidateMode(Mode)));
	}

	TEST_METHOD(EditsInvalidateCachedValidity)
	{
		ULightCamsModeAsset* Mode = NewObject<ULightCamsModeAsset>();
		ULightCamsScriptLibrary::MakeHeadMode(Mode, FLightCamsHeadPreset());
		ASSERT_THAT(IsTrue(Mode->IsRuntimeValid()));
		ASSERT_THAT(IsTrue(ULightCamsScriptLibrary::SetStageProperty(Mode, 2, TEXT("FOV"), TEXT("-5"))));
		ASSERT_THAT(IsFalse(Mode->IsRuntimeValid()));
		ASSERT_THAT(IsFalse(ULightCamsScriptLibrary::ValidateMode(Mode, false).IsEmpty()));
	}

	TEST_METHOD(RigSetupAndTransitions)
	{
		ULightCamsModeAsset* Explore = NewObject<ULightCamsModeAsset>();
		ULightCamsModeAsset* Aim = NewObject<ULightCamsModeAsset>();
		ULightCamsScriptLibrary::MakeOrbitMode(Explore, FLightCamsOrbitPreset());
		FLightCamsOrbitPreset Close;
		Close.Distance = 150.0f;
		Close.Shoulder = 60.0f;
		ULightCamsScriptLibrary::MakeOrbitMode(Aim, Close);
		ULightCamsRigAsset* Rig = NewObject<ULightCamsRigAsset>();
		ULightCamsScriptLibrary::SetupRig(Rig, Explore, true, true);
		ULightCamsScriptLibrary::SetTransition(Rig, nullptr, Aim, 0.25f);
		ULightCamsScriptLibrary::SetTransition(Rig, Aim, Explore, 0.4f, ELightCamsBlendFunction::EaseOut);
		ASSERT_THAT(IsTrue(ULightCamsScriptLibrary::ValidateRig(Rig).IsEmpty(), *ULightCamsScriptLibrary::ValidateRig(Rig)));
		ASSERT_THAT(AreEqual(2, Rig->Transitions.Num()));
		ASSERT_THAT(AreEqual(1, Rig->Solvers.Num()));
		ASSERT_THAT(AreEqual(3, Rig->Additives.Num()));
	}
};

#endif
