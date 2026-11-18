// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "LightCamsRuntime.h"
#include "LightCamsSolverCollision.generated.h"

USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsCollisionProbe
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Probe") float Yaw = 0.0f;
	UPROPERTY(EditAnywhere, Category="Probe") float Pitch = 0.0f;
	UPROPERTY(EditAnywhere, Category="Probe") float Radius = 14.0f;
	UPROPERTY(EditAnywhere, Category="Probe") float WorldWeight = 1.0f;
	UPROPERTY(EditAnywhere, Category="Probe") int32 Interval = 0;
};

USTRUCT()
struct LIGHTCAMS_API FLightCamsCollisionState
{
	GENERATED_BODY()

	float BlockedPct = 1.0f;
	/** Rate of BlockedPct while the spring moves it. */
	float BlockedVelocity = 0.0f;
	TArray<int32, TInlineAllocator<8>> FramesUntilTrace;
	/** Per probe: free share of its ray at its last trace, and which way it points from the main ray (-1, 0, 1). */
	TArray<float, TInlineAllocator<8>> ProbeFree;
	TArray<int8, TInlineAllocator<8>> ProbeYawSide;
	TArray<int8, TInlineAllocator<8>> ProbePitchSide;
	/** Current turn of the arm and view toward free space, degrees about world up and the arm's horizontal axis. */
	float SteerYaw = 0.0f;
	float SteerPitch = 0.0f;
	/** The side a steering turn picked when it started (-1, 1), kept until it is back at zero; 0 while idle. */
	int8 SteerYawSide = 0;
	int8 SteerPitchSide = 0;
	/** How long the unsteered main ray has been free, seconds. */
	float UnsteeredFreeTime = 0.0f;
	/** The turn made the shown ray worse than the unsteered one: it goes back and waits for the player or free space. */
	bool bSteerGaveUp = false;
	/** The unsteered view rotation of the last frame, to tell when the player turns the view. */
	FRotator LastViewRotation = FRotator::ZeroRotator;
	/** Seconds since the player last turned the view, and which way the last yaw turn went (-1, 0, 1). */
	float TimeSinceLook = TNumericLimits<float>::Max();
	int8 LastLookYawSign = 0;
	bool bHaveLastView = false;
	bool bWarnedBadInput = false;
	bool bWarnedMissingCollision = false;
};

/** Post-blend, one-query-per-due-ray camera collision solver. Probe zero is the hard main ray. */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsSolver_Collision : public FLightCamsSolver
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Collision") TArray<FLightCamsCollisionProbe> Probes;
	UPROPERTY(EditAnywhere, Category="Collision") float PushOutDistance = 2.0f;
	UPROPERTY(EditAnywhere, Category="Collision") float BlendInTime = 0.1f;
	UPROPERTY(EditAnywhere, Category="Collision") float BlendOutTime = 0.15f;
	/**
	 * Pawns whose bodies block the camera channel (vehicles, large creatures, ragdolls) push the camera in like walls.
	 * Off (default): the camera sees through every pawn; character capsules never block either way.
	 */
	UPROPERTY(EditAnywhere, Category="Collision") bool bPawnsBlock = false;
	/**
	 * Natural frequency (rad/s) of a critically damped spring that moves the camera in (soft probes) and out instead of
	 * the timed blends; the hard main-ray push stays instant. Multiplied by LightCams.Param.CollisionStiffness. Zero
	 * keeps the timed blends.
	 */
	UPROPERTY(EditAnywhere, Category="Collision", meta=(ClampMin=0)) float SpringFrequency = 0.0f;
	/**
	 * Most the arm and view turn toward the freer side when the main ray is blocked (degrees); zero never turns. A turn
	 * picks its side once, from the probes of the unsteered pose, and keeps it; it grows only while the shown ray is
	 * blocked and the player has not turned the view for SteerInputCooldown, gives up when turning made the view worse
	 * than not turning, and goes back once an extra main ray along the unsteered pose has been free for
	 * SteerReturnDelay. Within the cooldown a yaw return only runs the way the player last turned.
	 */
	UPROPERTY(EditAnywhere, Category="Steer", meta=(ClampMin=0, ClampMax=90)) float SteerYawMax = 0.0f;
	UPROPERTY(EditAnywhere, Category="Steer", meta=(ClampMin=0, ClampMax=60)) float SteerPitchMax = 0.0f;
	/** Degrees per second toward the freer side, and back (easing out over the last few degrees). */
	UPROPERTY(EditAnywhere, Category="Steer", meta=(ClampMin=0)) float SteerSpeed = 60.0f;
	UPROPERTY(EditAnywhere, Category="Steer", meta=(ClampMin=0)) float SteerReturnSpeed = 20.0f;
	/** Seconds the unsteered main ray must stay free before a turn goes back, so a ray grazing an edge cannot pump it. */
	UPROPERTY(EditAnywhere, Category="Steer", meta=(ClampMin=0)) float SteerReturnDelay = 0.25f;
	/**
	 * Seconds after the player last turned the view before steering may turn it again, so a pause between stick
	 * nudges never pulls the view back to where it came from.
	 */
	UPROPERTY(EditAnywhere, Category="Steer", meta=(ClampMin=0)) float SteerInputCooldown = 1.0f;
	/** A parameter above 0.5 turns steering back off (combat). LightCams.Param.Combat by default. */
	UPROPERTY(EditAnywhere, Category="Steer") FGameplayTag SteerBlockParam;

	FLightCamsSolver_Collision();

	virtual UScriptStruct* GetStateType() const override { return FLightCamsCollisionState::StaticStruct(); }
	virtual int32 GetMaxCount() const override { return 1; }
	virtual FLightCamsValidationResult Validate() const override;
	virtual void Reset(void* State) const override;
	/**
	 * Below a full solver share (a blend with a level camera) the steering and the soft distance mix in by the share,
	 * while the hard main ray of the mixed pose applies whole: the camera never enters a wall during the blend.
	 */
	virtual void Solve(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
	virtual bool AppliesSolverWeight() const override { return true; }
	bool IsValidConfig() const;
};
