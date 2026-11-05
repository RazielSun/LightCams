// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "Curves/CurveFloat.h"
#include "LightCamsRuntime.h"
#include "LightCamsStageDrive.generated.h"

/** What a Drive stage reads. */
UENUM(BlueprintType)
enum class ELightCamsDriveInput : uint8
{
	/** The pose's view pitch so far, degrees, looking up positive. */
	ViewPitch,
	/** The target's speed along the ground, cm/s. */
	GroundSpeed,
	/** The target's speed, cm/s. */
	Speed,
	/** A tagged parameter (InputParam), unset reads 0. */
	Param
};

/** What a Drive stage writes. Arm and offset outputs belong before PivotDamping, lens outputs after Lens. */
UENUM(BlueprintType)
enum class ELightCamsDriveOutput : uint8
{
	/** Degrees added to the field of view. */
	FOVAdd,
	/** Multiplier of the field of view. */
	FOVScale,
	/** Multiplier of the arm, the pivot-to-camera vector. */
	ArmScale,
	/** Centimetres to the right of the view, camera and pivot together. */
	OffsetRight,
	/** Centimetres up, camera and pivot together. */
	OffsetUp,
	/** Degrees added to the view pitch; the camera stays where it is. */
	PitchOffset,
	/** Multiplier of an orthographic width. */
	OrthoWidthScale,
	/**
	 * Centimetres above the pivot the view looks at; turned into pitch by the current arm length, so the same curve
	 * frames the same at any distance (the look-target curve of a follow camera). The camera stays where it is.
	 */
	LookOffsetUp
};

/** The smoothed output, and whether it has a first value yet. */
USTRUCT()
struct LIGHTCAMS_API FLightCamsDriveState
{
	GENERATED_BODY()

	float Value = 0.0f;
	bool bStarted = false;
};

/**
 * One curve from a camera or target input to one pose quantity: FOV from speed, arm length or shoulder from pitch,
 * framing from a gameplay parameter. Several Drive stages may sit in one mode. The output is smoothed toward the
 * curve's value over SmoothTime; a freshly pushed mode starts at the value.
 */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsStage_Drive : public FLightCamsStage
{
	GENERATED_BODY()

	FLightCamsStage_Drive();

	UPROPERTY(EditAnywhere, Category="Drive") ELightCamsDriveInput Input = ELightCamsDriveInput::GroundSpeed;
	UPROPERTY(EditAnywhere, Category="Drive", meta=(EditCondition="Input==ELightCamsDriveInput::Param")) FGameplayTag InputParam;
	/** Output value by input value; the default is flat zero. */
	UPROPERTY(EditAnywhere, Category="Drive") FRuntimeFloatCurve Curve;
	UPROPERTY(EditAnywhere, Category="Drive") ELightCamsDriveOutput Output = ELightCamsDriveOutput::FOVAdd;
	/** Seconds to close about 63% of a change; zero follows at once. */
	UPROPERTY(EditAnywhere, Category="Drive", meta=(ClampMin=0)) float SmoothTime = 0.2f;

	virtual UScriptStruct* GetStateType() const override { return FLightCamsDriveState::StaticStruct(); }
	/** By output: offsets and the arm before PivotDamping, lens outputs after Lens, view tilts anywhere. */
	virtual ELightCamsStagePhase GetPhase() const override;
	virtual FLightCamsValidationResult Validate() const override;
	virtual void Reset(void* State) const override;
	virtual void Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;

	/** The curve's value for the current input, before smoothing. */
	float Sample(const FLightCamsContext& Context, const FLightCamsPose& Pose) const;
	static void Apply(ELightCamsDriveOutput Output, float Value, FLightCamsPose& InOutPose);
};

/** The smoothed lead offset. */
USTRUCT()
struct LIGHTCAMS_API FLightCamsLookAheadState
{
	GENERATED_BODY()

	FVector Offset = FVector::ZeroVector;
	bool bStarted = false;
};

/**
 * Leads the target's motion: pivot and camera move ahead along the target's velocity by Time seconds of travel, at most
 * MaxDistance, smoothed over SmoothTime. Place it after the orbit and before PivotDamping.
 */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsStage_LookAhead : public FLightCamsStage
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="LookAhead", meta=(ClampMin=0)) float Time = 0.3f;
	UPROPERTY(EditAnywhere, Category="LookAhead", meta=(ClampMin=0)) float MaxDistance = 150.0f;
	UPROPERTY(EditAnywhere, Category="LookAhead", meta=(ClampMin=0)) float SmoothTime = 0.4f;
	/** Ignores vertical motion (jumps, falls). */
	UPROPERTY(EditAnywhere, Category="LookAhead") bool bHorizontalOnly = true;

	virtual UScriptStruct* GetStateType() const override { return FLightCamsLookAheadState::StaticStruct(); }
	virtual ELightCamsStagePhase GetPhase() const override { return ELightCamsStagePhase::Offset; }
	virtual int32 GetMaxCount() const override { return 1; }
	virtual FLightCamsValidationResult Validate() const override;
	virtual void Reset(void* State) const override;
	virtual void Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
};
