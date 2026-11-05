// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "LightCamsPresets.h"
#include "LightCamsScriptLibrary.generated.h"

/**
 * Typed authoring and checks for scripts (Python, Editor Utilities, editor automation bridges such as MCP): stage lists
 * of modes are TInstancedStruct arrays that scripting cannot build field by field. Every mutation marks the asset
 * modified and bumps the validation generation. Saving is the caller's job.
 */
UCLASS()
class LIGHTCAMS_API ULightCamsScriptLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Appends a default stage of StageType (a FLightCamsStage child). Returns its index, or -1. */
	UFUNCTION(BlueprintCallable, Category="LightCams|Scripting")
	static int32 AddStage(ULightCamsModeAsset* Mode, UScriptStruct* StageType);

	/** Appends a stage from ExportText form, e.g. "/Script/LightCams.LightCamsStage_Lens(FOV=70)". Returns its index, or -1. */
	UFUNCTION(BlueprintCallable, Category="LightCams|Scripting")
	static int32 AddStageFromText(ULightCamsModeAsset* Mode, const FString& Text);

	/** Sets one property of a stage from ImportText form ("70", "(Pitch=-60,Yaw=0,Roll=0)", "Fixed"). */
	UFUNCTION(BlueprintCallable, Category="LightCams|Scripting")
	static bool SetStageProperty(ULightCamsModeAsset* Mode, int32 StageIndex, FName Property, const FString& Value);

	/** The stage in ExportText form, or empty. */
	UFUNCTION(BlueprintPure, Category="LightCams|Scripting")
	static FString GetStageText(const ULightCamsModeAsset* Mode, int32 StageIndex);

	UFUNCTION(BlueprintCallable, Category="LightCams|Scripting")
	static bool RemoveStage(ULightCamsModeAsset* Mode, int32 StageIndex);

	UFUNCTION(BlueprintCallable, Category="LightCams|Scripting")
	static void MakeOrbitMode(ULightCamsModeAsset* Mode, const FLightCamsOrbitPreset& Preset);

	UFUNCTION(BlueprintCallable, Category="LightCams|Scripting")
	static void MakeHeadMode(ULightCamsModeAsset* Mode, const FLightCamsHeadPreset& Preset);

	UFUNCTION(BlueprintCallable, Category="LightCams|Scripting")
	static void MakeOverheadMode(ULightCamsModeAsset* Mode, const FLightCamsOverheadPreset& Preset);

	UFUNCTION(BlueprintCallable, Category="LightCams|Scripting")
	static void MakeFixedMode(ULightCamsModeAsset* Mode, const FLightCamsFixedPreset& Preset);

	/** Steering toward free space and the collision spring of the rig's collision solver; false without one. */
	UFUNCTION(BlueprintCallable, Category="LightCams|Scripting")
	static bool SetCollisionFeel(ULightCamsRigAsset* Rig, float SteerYawMax, float SteerPitchMax, float SpringFrequency);

	/** Default mode plus, optionally, the usual collision solver and the view kick and FOV punch additives. */
	UFUNCTION(BlueprintCallable, Category="LightCams|Scripting")
	static void SetupRig(ULightCamsRigAsset* Rig, ULightCamsModeAsset* DefaultMode, bool bCollision, bool bAdditives);

	/** Adds or replaces the (From, To) transition; null From is the wildcard row. */
	UFUNCTION(BlueprintCallable, Category="LightCams|Scripting")
	static void SetTransition(ULightCamsRigAsset* Rig, ULightCamsModeAsset* From, ULightCamsModeAsset* To, float BlendTime,
		ELightCamsBlendFunction Function = ELightCamsBlendFunction::EaseInOut, ELightCamsBlendSpace Space = ELightCamsBlendSpace::Linear);

	/** Empty when valid, else the first reason. bAuthoring adds the shipped-stage and rig tag rules. */
	UFUNCTION(BlueprintPure, Category="LightCams|Scripting")
	static FString ValidateMode(const ULightCamsModeAsset* Mode, bool bAuthoring = true);

	UFUNCTION(BlueprintPure, Category="LightCams|Scripting")
	static FString ValidateRig(const ULightCamsRigAsset* Rig, bool bAuthoring = true);

	/** Advice that never blocks the mode, one line each: stages out of their phase order. */
	UFUNCTION(BlueprintPure, Category="LightCams|Scripting")
	static TArray<FString> GetModeWarnings(const ULightCamsModeAsset* Mode);
};
