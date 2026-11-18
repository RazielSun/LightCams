// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsScriptLibrary.h"

#include "LightCamsLog.h"
#include "Misc/OutputDeviceNull.h"
#include "UObject/UObjectGlobals.h"

namespace LightCamsScriptLibraryPrivate
{
	void Touch(UObject& Asset)
	{
		Asset.Modify();
		Asset.MarkPackageDirty();
		if (ULightCamsModeAsset* Mode = Cast<ULightCamsModeAsset>(&Asset)) { Mode->MarkModified(); }
		else if (ULightCamsRigAsset* Rig = Cast<ULightCamsRigAsset>(&Asset)) { Rig->MarkModified(); }
		else { LightCamsInvalidateValidation(); }
	}

	bool IsStageType(const UScriptStruct* Type)
	{
		return Type && Type->IsChildOf(FLightCamsStage::StaticStruct()) && Type != FLightCamsStage::StaticStruct();
	}
}

using namespace LightCamsScriptLibraryPrivate;

int32 ULightCamsScriptLibrary::AddStage(ULightCamsModeAsset* Mode, UScriptStruct* StageType)
{
	if (!Mode || !IsStageType(StageType))
	{
		return INDEX_NONE;
	}
	Touch(*Mode);
	TInstancedStruct<FLightCamsStage>& Stage = Mode->Stages.AddDefaulted_GetRef();
	Stage.InitializeAsScriptStruct(StageType);
	return Mode->Stages.Num() - 1;
}

int32 ULightCamsScriptLibrary::AddStageFromText(ULightCamsModeAsset* Mode, const FString& Text)
{
	FString Path;
	FString Body;
	if (!Mode || !Text.Split(TEXT("("), &Path, &Body))
	{
		return INDEX_NONE;
	}
	UScriptStruct* Type = FindObject<UScriptStruct>(nullptr, *Path.TrimStartAndEnd());
	if (!IsStageType(Type))
	{
		UE_LOG(LogLightCams, Warning, TEXT("AddStageFromText: '%s' is not a LightCams stage type."), *Path);
		return INDEX_NONE;
	}
	TInstancedStruct<FLightCamsStage> Stage;
	Stage.InitializeAsScriptStruct(Type);
	FOutputDeviceNull Errors;
	const FString Values = TEXT("(") + Body;
	if (!Type->ImportText(*Values, &Stage.GetMutable(), Mode, PPF_None, &Errors, Type->GetName()))
	{
		return INDEX_NONE;
	}
	Touch(*Mode);
	Mode->Stages.Add(MoveTemp(Stage));
	return Mode->Stages.Num() - 1;
}

bool ULightCamsScriptLibrary::SetStageProperty(ULightCamsModeAsset* Mode, int32 StageIndex, FName Property, const FString& Value)
{
	if (!Mode || !Mode->Stages.IsValidIndex(StageIndex) || !Mode->Stages[StageIndex].IsValid())
	{
		return false;
	}
	TInstancedStruct<FLightCamsStage>& Stage = Mode->Stages[StageIndex];
	const FProperty* Field = Stage.GetScriptStruct()->FindPropertyByName(Property);
	if (!Field)
	{
		UE_LOG(LogLightCams, Warning, TEXT("SetStageProperty: %s has no property %s."), *Stage.GetScriptStruct()->GetName(), *Property.ToString());
		return false;
	}
	Touch(*Mode);
	return Field->ImportText_InContainer(*Value, &Stage.GetMutable(), Mode, PPF_None) != nullptr;
}

FString ULightCamsScriptLibrary::GetStageText(const ULightCamsModeAsset* Mode, int32 StageIndex)
{
	if (!Mode || !Mode->Stages.IsValidIndex(StageIndex) || !Mode->Stages[StageIndex].IsValid())
	{
		return FString();
	}
	const UScriptStruct* Type = Mode->Stages[StageIndex].GetScriptStruct();
	FString Body;
	Type->ExportText(Body, &Mode->Stages[StageIndex].Get(), nullptr, const_cast<ULightCamsModeAsset*>(Mode), PPF_None, nullptr);
	return Type->GetPathName() + Body;
}

bool ULightCamsScriptLibrary::RemoveStage(ULightCamsModeAsset* Mode, int32 StageIndex)
{
	if (!Mode || !Mode->Stages.IsValidIndex(StageIndex))
	{
		return false;
	}
	Touch(*Mode);
	Mode->Stages.RemoveAt(StageIndex);
	return true;
}

void ULightCamsScriptLibrary::MakeOrbitMode(ULightCamsModeAsset* Mode, const FLightCamsOrbitPreset& Preset)
{
	if (!Mode) return;
	Touch(*Mode);
	LightCamsPresets::Orbit(*Mode, Preset);
}

void ULightCamsScriptLibrary::MakeHeadMode(ULightCamsModeAsset* Mode, const FLightCamsHeadPreset& Preset)
{
	if (!Mode) return;
	Touch(*Mode);
	LightCamsPresets::Head(*Mode, Preset);
}

void ULightCamsScriptLibrary::MakeOverheadMode(ULightCamsModeAsset* Mode, const FLightCamsOverheadPreset& Preset)
{
	if (!Mode) return;
	Touch(*Mode);
	LightCamsPresets::Overhead(*Mode, Preset);
}

void ULightCamsScriptLibrary::MakeFixedMode(ULightCamsModeAsset* Mode, const FLightCamsFixedPreset& Preset)
{
	if (!Mode) return;
	Touch(*Mode);
	LightCamsPresets::Fixed(*Mode, Preset);
}

bool ULightCamsScriptLibrary::SetCollisionFeel(ULightCamsRigAsset* Rig, float SteerYawMax, float SteerPitchMax, float SpringFrequency)
{
	if (!Rig) return false;
	Touch(*Rig);
	return LightCamsPresets::CollisionFeel(*Rig, SteerYawMax, SteerPitchMax, SpringFrequency);
}

void ULightCamsScriptLibrary::SetupRig(ULightCamsRigAsset* Rig, ULightCamsModeAsset* DefaultMode, bool bCollision, bool bAdditives)
{
	if (!Rig) return;
	Touch(*Rig);
	Rig->DefaultMode = DefaultMode;
	if (bCollision) { LightCamsPresets::Collision(*Rig); } else { Rig->Solvers.Reset(); }
	if (bAdditives) { LightCamsPresets::Additives(*Rig); } else { Rig->Additives.Reset(); }
}

void ULightCamsScriptLibrary::SetTransition(ULightCamsRigAsset* Rig, ULightCamsModeAsset* From, ULightCamsModeAsset* To, float BlendTime,
	ELightCamsBlendFunction Function, ELightCamsBlendSpace Space)
{
	if (!Rig || !To) return;
	Touch(*Rig);
	LightCamsPresets::Transition(*Rig, From, To, BlendTime, Function, Space);
}

FString ULightCamsScriptLibrary::ValidateMode(const ULightCamsModeAsset* Mode, bool bAuthoring)
{
	if (!Mode) return TEXT("No mode");
	const FLightCamsValidationResult Result = bAuthoring ? Mode->ValidateAuthoring() : Mode->ValidateRuntime();
	return Result.bValid ? FString() : Result.Reason;
}

TArray<FString> ULightCamsScriptLibrary::GetModeWarnings(const ULightCamsModeAsset* Mode)
{
	TArray<FString> Warnings;
	if (Mode) { Mode->GetAuthoringWarnings(Warnings); }
	return Warnings;
}

FString ULightCamsScriptLibrary::ValidateRig(const ULightCamsRigAsset* Rig, bool bAuthoring)
{
	if (!Rig) return TEXT("No rig");
	const FLightCamsValidationResult Result = bAuthoring ? Rig->ValidateAuthoring() : Rig->ValidateRuntime();
	return Result.bValid ? FString() : Result.Reason;
}
