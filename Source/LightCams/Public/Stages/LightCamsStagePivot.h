// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "LightCamsRuntime.h"
#include "LightCamsStagePivot.generated.h"

/** Warn-once flag for a missing authored socket. Kept across Reset so a cached mode does not re-warn. */
USTRUCT()
struct LIGHTCAMS_API FLightCamsPivotState
{
	GENERATED_BODY()

	bool bWarnedSocket = false;
};

/** Sets Pivot and Location from the target's eye pivot or an authored socket, and Rotation from the clamped control rotation. */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsStage_Pivot : public FLightCamsStage
{
	GENERATED_BODY()

	/** Skeletal socket on the target to orbit instead of the eyes. A missing socket warns once and uses the eyes. */
	UPROPERTY(EditAnywhere) FName SocketName = NAME_None;

	virtual UScriptStruct* GetStateType() const override { return FLightCamsPivotState::StaticStruct(); }
	virtual void Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
};

/** Crouch blend: current/initial/target vertical offset and the blend progress between the last two. */
USTRUCT()
struct LIGHTCAMS_API FLightCamsCrouchState
{
	GENERATED_BODY()

	float CurrentOffset = 0.0f;
	float InitialOffset = 0.0f;
	float TargetOffset = 0.0f;
	float BlendPct = 1.0f;
};

/** Blends the crouched-eye-height delta into Pivot and Location. */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsStage_CrouchOffset : public FLightCamsStage
{
	GENERATED_BODY()

	/** Blend progress per second; 5 completes a crouch change in 0.2 s. */
	UPROPERTY(EditAnywhere) float BlendMultiplier = 5.0f;

	virtual UScriptStruct* GetStateType() const override { return FLightCamsCrouchState::StaticStruct(); }
	virtual FLightCamsValidationResult Validate() const override;
	virtual void Reset(void* State) const override;
	virtual void Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
};

/** Writes the field of view. Invalid values fall back to the pose's current FOV. */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsStage_Lens : public FLightCamsStage
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere) float FOV = 80.0f;

	virtual FLightCamsValidationResult Validate() const override;
	virtual void Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
};
