// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "AssetRegistry/AssetRegistryModule.h"
#include "CQTest.h"
#include "LightCamsLog.h"
#include "LightCamsPresets.h"
#include "LightCamsStageDrive.h"
#include "LightCamsStagePivot.h"
#include "Support/LightCamsTestHelpers.h"

namespace FLightCamsPhaseSpecPrivate
{
	TArray<FString> Warnings(const ULightCamsModeAsset& Mode)
	{
		TArray<FString> Out;
		Mode.GetAuthoringWarnings(Out);
		return Out;
	}

	FLightCamsStage_Drive& AddDrive(ULightCamsModeAsset& Mode, ELightCamsDriveOutput Output, int32 Index)
	{
		FLightCamsStage_Drive Drive;
		Drive.Output = Output;
		Mode.Stages.Insert(TInstancedStruct<FLightCamsStage>::Make<FLightCamsStage_Drive>(Drive), Index);
		return Mode.Stages[Index].GetMutable<FLightCamsStage_Drive>();
	}
}

using namespace FLightCamsPhaseSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsPhaseSpec, "LightCams.Validation.Phases",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(EveryPresetIsInPhaseOrder)
	{
		FLightCamsOrbitPreset Orbit;
		Orbit.bCrouch = true;
		Orbit.Shoulder = 40.0f;
		Orbit.LookAheadTime = 0.3f;
		Orbit.LookAheadMax = 100.0f;
		Orbit.LagSpeed = 10.0f;
		Orbit.SpeedFov = 10.0f;
		Orbit.SpeedFovAt = 600.0f;
		Orbit.PitchLook = { FVector2D(-60.0, 20.0), FVector2D(60.0, -20.0) };
		ULightCamsModeAsset* Mode = NewObject<ULightCamsModeAsset>();
		LightCamsPresets::Orbit(*Mode, Orbit);
		ASSERT_THAT(AreEqual(0, Warnings(*Mode).Num()));
		LightCamsPresets::Head(*Mode, FLightCamsHeadPreset());
		ASSERT_THAT(AreEqual(0, Warnings(*Mode).Num()));
		FLightCamsOverheadPreset Overhead;
		Overhead.LookAheadTime = 0.3f;
		Overhead.LagSpeed = 8.0f;
		LightCamsPresets::Overhead(*Mode, Overhead);
		ASSERT_THAT(AreEqual(0, Warnings(*Mode).Num()));
		LightCamsPresets::Fixed(*Mode, FLightCamsFixedPreset());
		ASSERT_THAT(AreEqual(0, Warnings(*Mode).Num()));
	}

	TEST_METHOD(AStageBeforeTheStageThatUndoesItIsWarnedAboutButStaysValid)
	{
		ULightCamsModeAsset* Mode = NewObject<ULightCamsModeAsset>();
		LightCamsPresets::Orbit(*Mode, FLightCamsOrbitPreset());
		const int32 Lens = Mode->Stages.IndexOfByPredicate([](const TInstancedStruct<FLightCamsStage>& Stage) { return Stage.GetPtr<FLightCamsStage_Lens>() != nullptr; });
		ASSERT_THAT(IsTrue(Lens > 0));
		// A FOV output before Lens does nothing: Lens writes the FOV after it.
		AddDrive(*Mode, ELightCamsDriveOutput::FOVAdd, Lens);
		TArray<FString> Found = Warnings(*Mode);
		ASSERT_THAT(AreEqual(1, Found.Num()));
		ASSERT_THAT(IsTrue(Found[0].Contains(TEXT("LightCamsStage_Lens")), *Found[0]));
		ASSERT_THAT(IsTrue(Mode->ValidateAuthoring().bValid));
		// A view tilt has no phase: anywhere after the orbit is fine.
		Mode->Stages.RemoveAt(Lens);
		AddDrive(*Mode, ELightCamsDriveOutput::LookOffsetUp, Lens);
		ASSERT_THAT(AreEqual(0, Warnings(*Mode).Num()));
	}

	TEST_METHOD(TheHostsModesAreListedWithTheirWarnings)
	{
		// Not a pass/fail rule for host content: it logs what the authoring warnings say about every mode asset.
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		TArray<FAssetData> Assets;
		Registry.GetAssetsByClass(ULightCamsModeAsset::StaticClass()->GetClassPathName(), Assets, true);
		int32 Warned = 0;
		for (const FAssetData& Asset : Assets)
		{
			const ULightCamsModeAsset* Mode = Cast<ULightCamsModeAsset>(Asset.GetAsset());
			if (!Mode) continue;
			for (const FString& Warning : Warnings(*Mode))
			{
				UE_LOG(LogLightCams, Display, TEXT("LightCamsPhase %s: %s"), *Asset.GetObjectPathString(), *Warning);
				++Warned;
			}
		}
		UE_LOG(LogLightCams, Display, TEXT("LightCamsPhase: %d mode asset(s), %d warning(s)."), Assets.Num(), Warned);
		ASSERT_THAT(IsTrue(Warned >= 0));
	}
};

#endif
