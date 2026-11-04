// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "LightCamsRuntime.h"
#include "LightCamsSolverCollision.generated.h"

USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsCollisionProbe
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere) float Yaw = 0.0f;
	UPROPERTY(EditAnywhere) float Pitch = 0.0f;
	UPROPERTY(EditAnywhere) float Radius = 14.0f;
	UPROPERTY(EditAnywhere) float WorldWeight = 1.0f;
	UPROPERTY(EditAnywhere) int32 Interval = 0;
};

USTRUCT()
struct LIGHTCAMS_API FLightCamsCollisionState
{
	GENERATED_BODY()

	float BlockedPct = 1.0f;
	TArray<int32, TInlineAllocator<8>> FramesUntilTrace;
	bool bWarnedBadInput = false;
	bool bWarnedMissingCollision = false;
};

/** Post-blend, one-query-per-due-ray camera collision solver. Probe zero is the hard main ray. */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsSolver_Collision : public FLightCamsSolver
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere) TArray<FLightCamsCollisionProbe> Probes;
	UPROPERTY(EditAnywhere) float PushOutDistance = 2.0f;
	UPROPERTY(EditAnywhere) float BlendInTime = 0.1f;
	UPROPERTY(EditAnywhere) float BlendOutTime = 0.15f;

	virtual UScriptStruct* GetStateType() const override { return FLightCamsCollisionState::StaticStruct(); }
	virtual FLightCamsValidationResult Validate() const override;
	virtual void Reset(void* State) const override;
	virtual void Solve(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
	bool IsValidConfig() const;
};
