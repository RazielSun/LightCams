// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "Support/LightCamsTestTypes.h"
#include "UObject/UObjectGlobals.h"

namespace LightCamsTest
{
	inline ULightCamsModeAsset* MakeMode(
		float X,
		float BlendIn = 0.0f,
		ELightCamsTestStateType StateType = ELightCamsTestStateType::None,
		bool bHandOver = false,
		FName HandOverKey = NAME_None)
	{
		ULightCamsModeAsset* Mode = NewObject<ULightCamsModeAsset>();
		Mode->ModeTag = TAG_LightCams_Param_Shoulder;
		Mode->BlendIn = BlendIn;
		FLightCamsTestStage Stage;
		Stage.X = X;
		Stage.StateType = StateType;
		Stage.bHandOver = bHandOver;
		Stage.HandOverKey = HandOverKey;
		Mode->Stages.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsTestStage>(Stage));
		return Mode;
	}

	/** A rig of DefaultMode; Listed are the other modes it runs (a camera runs only its rig's modes). */
	inline ULightCamsRigAsset* MakeRig(ULightCamsModeAsset* DefaultMode, TArray<ULightCamsModeAsset*> Listed = {})
	{
		ULightCamsRigAsset* Rig = NewObject<ULightCamsRigAsset>();
		Rig->DefaultMode = DefaultMode;
		for (ULightCamsModeAsset* Mode : Listed) { Rig->Modes.AddUnique(Mode); }
		return Rig;
	}

	inline FLightCamsContext Context(float DeltaTime)
	{
		FLightCamsContext Result;
		Result.DeltaTime = DeltaTime;
		return Result;
	}
}
