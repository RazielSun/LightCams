// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "LightCamsRuntime.h"
#include "LightCamsStagePivotDamping.generated.h"

/** Lag history: the lagged pivot, the ideal pivot of the previous step and the lagged rotation. */
USTRUCT()
struct LIGHTCAMS_API FLightCamsPivotDampingState
{
	GENERATED_BODY()

	bool bInitialized = false;
	FVector LaggedPivot = FVector::ZeroVector;
	FVector PreviousIdealPivot = FVector::ZeroVector;
	FQuat LaggedRotation = FQuat::Identity;
};

/**
 * Rebuilds the authored arm around a damped pivot. Location lag integrates the pivot's motion, not its position,
 * so the trail behind a straight-moving pivot is speed / LagSpeed at any frame rate.
 */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsStage_PivotDamping : public FLightCamsStage
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Damping") bool bEnableLocationLag = false;
	UPROPERTY(EditAnywhere, Category="Damping") bool bEnableRotationLag = false;
	/** Non-positive speed snaps to the ideal value. */
	UPROPERTY(EditAnywhere, Category="Damping") float LocationLagSpeed = 10.0f;
	UPROPERTY(EditAnywhere, Category="Damping") float RotationLagSpeed = 10.0f;
	/** Longest the lagged pivot may trail the ideal pivot; zero means no clamp. */
	UPROPERTY(EditAnywhere, Category="Damping") float MaxLagDistance = 0.0f;
	/** Take over the outgoing history when both modes lag location and the keys match. */
	UPROPERTY(EditAnywhere, Category="Damping") bool bHandOver = true;
	UPROPERTY(EditAnywhere, Category="Damping") FName HandOverKey = NAME_None;

	virtual UScriptStruct* GetStateType() const override { return FLightCamsPivotDampingState::StaticStruct(); }
	virtual ELightCamsStagePhase GetPhase() const override { return ELightCamsStagePhase::Damping; }
	virtual int32 GetMaxCount() const override { return 1; }
	virtual FLightCamsValidationResult Validate() const override;
	virtual void Reset(void* State) const override;
	virtual bool SupportsHandOver() const override { return bHandOver && bEnableLocationLag; }
	virtual FName GetHandOverKey() const override { return HandOverKey; }
	virtual void HandOver(void* NewState, const void* OldState) const override;
	virtual void Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
};
