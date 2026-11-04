// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "Curves/CurveFloat.h"
#include "LightCamsRuntime.h"
#include "LightCamsAdditives.generated.h"

/** Spring position and velocity per axis, plus the velocity impulse that waits for the next positive step. */
USTRUCT()
struct LIGHTCAMS_API FLightCamsViewKickState
{
	GENERATED_BODY()

	FRotator Offset = FRotator::ZeroRotator;
	FRotator Velocity = FRotator::ZeroRotator;
	FRotator PendingVelocity = FRotator::ZeroRotator;
};

/**
 * View-only rotational kick on a critically damped spring. A queued kick of K degrees peaks at K degrees
 * on that axis and then decays; it never touches control rotation or the base pose.
 */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsAdditive_ViewKick : public FLightCamsAdditive
{
	GENERATED_BODY()

	/** Spring natural frequency in radians per second. */
	UPROPERTY(EditAnywhere) float Frequency = 14.0f;
	/** Offset and velocity below this settle to exactly zero. */
	UPROPERTY(EditAnywhere) float RestThreshold = 0.001f;

	virtual UScriptStruct* GetStateType() const override { return FLightCamsViewKickState::StaticStruct(); }
	virtual FLightCamsValidationResult Validate() const override;
	virtual void Reset(void* State) const override;
	virtual void Apply(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
	virtual bool QueueViewKick(void* State, const FRotator& Kick) const override;
};

/** The running punch: its starting amplitude, how long it has played and the amplitude that waits for the next step. */
USTRUCT()
struct LIGHTCAMS_API FLightCamsFovPunchState
{
	GENERATED_BODY()

	float Amplitude = 0.0f;
	float Elapsed = 0.0f;
	float Pending = 0.0f;
	bool bActive = false;
};

/** View-only FOV punch: the amplitude shaped by an authored normalized curve over Duration. */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsAdditive_FovPunch : public FLightCamsAdditive
{
	GENERATED_BODY()

	FLightCamsAdditive_FovPunch();

	UPROPERTY(EditAnywhere) float Duration = 0.25f;
	/** Multiplier over normalized time 0..1; the default falls linearly from 1 to 0. */
	UPROPERTY(EditAnywhere) FRuntimeFloatCurve Curve;

	virtual UScriptStruct* GetStateType() const override { return FLightCamsFovPunchState::StaticStruct(); }
	virtual FLightCamsValidationResult Validate() const override;
	virtual void Reset(void* State) const override;
	virtual void Apply(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
	virtual bool QueueFovPunch(void* State, float Degrees) const override;

	/** Curve multiplier at elapsed time, clamped to the authored duration. */
	float Sample(float Elapsed) const;
};
