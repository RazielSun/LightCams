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
	UPROPERTY(EditAnywhere, Category="ViewKick") float Frequency = 14.0f;
	/** Offset and velocity below this settle to exactly zero. */
	UPROPERTY(EditAnywhere, Category="ViewKick") float RestThreshold = 0.001f;

	virtual UScriptStruct* GetStateType() const override { return FLightCamsViewKickState::StaticStruct(); }
	virtual FLightCamsValidationResult Validate() const override;
	virtual void Reset(void* State) const override;
	virtual void Apply(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
	/** Takes LightCams.Event.ViewKick: Rotation in degrees. */
	virtual bool HandleEvent(void* State, const FLightCamsEvent& Event) const override;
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

	UPROPERTY(EditAnywhere, Category="FovPunch") float Duration = 0.25f;
	/** Multiplier over normalized time 0..1; the default falls linearly from 1 to 0. */
	UPROPERTY(EditAnywhere, Category="FovPunch") FRuntimeFloatCurve Curve;

	virtual UScriptStruct* GetStateType() const override { return FLightCamsFovPunchState::StaticStruct(); }
	virtual FLightCamsValidationResult Validate() const override;
	virtual void Reset(void* State) const override;
	virtual void Apply(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
	/** Takes LightCams.Event.FovPunch: Amount in degrees. */
	virtual bool HandleEvent(void* State, const FLightCamsEvent& Event) const override;

	/** Curve multiplier at elapsed time, clamped to the authored duration. */
	float Sample(float Elapsed) const;
};

/** Current trauma, the trauma that waits for the next step, and the noise clock. */
USTRUCT()
struct LIGHTCAMS_API FLightCamsTraumaState
{
	GENERATED_BODY()

	float Trauma = 0.0f;
	float Pending = 0.0f;
	float Time = 0.0f;
};

/**
 * View-only trauma shake: hits add trauma (clamped to 0..1), it falls by DecayPerSecond, and the view shakes by
 * smooth noise scaled by trauma^Exponent, so small hits barely move it and big ones do. ScaleParam multiplies it all.
 */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsAdditive_Trauma : public FLightCamsAdditive
{
	GENERATED_BODY()

	FLightCamsAdditive_Trauma();

	/** Rotation at full trauma, degrees per axis. */
	UPROPERTY(EditAnywhere, Category="Trauma") FRotator MaxAngles = FRotator(3.0, 3.0, 2.0);
	/** Translation at full trauma in view space, centimetres (forward, right, up). */
	UPROPERTY(EditAnywhere, Category="Trauma") FVector MaxOffset = FVector::ZeroVector;
	/** Noise speed: how many independent wobbles per second. */
	UPROPERTY(EditAnywhere, Category="Trauma") float Frequency = 12.0f;
	/** Trauma lost per second; 1 lets a full hit fade in a second. */
	UPROPERTY(EditAnywhere, Category="Trauma") float DecayPerSecond = 1.0f;
	/** Shake amount is trauma raised to this power. */
	UPROPERTY(EditAnywhere, Category="Trauma") float Exponent = 2.0f;
	/** Parameter multiplying the shake (clamped to 0..10), unset reads 1. LightCams.Param.ShakeScale by default. */
	UPROPERTY(EditAnywhere, Category="Trauma") FGameplayTag ScaleParam;

	virtual UScriptStruct* GetStateType() const override { return FLightCamsTraumaState::StaticStruct(); }
	virtual FLightCamsValidationResult Validate() const override;
	virtual void Reset(void* State) const override;
	virtual void Apply(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
	/** Takes LightCams.Event.Trauma: Amount, 0..1, negative removes. */
	virtual bool HandleEvent(void* State, const FLightCamsEvent& Event) const override;
};
