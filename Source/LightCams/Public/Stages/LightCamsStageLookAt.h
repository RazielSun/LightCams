// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "LightCamsRuntime.h"
#include "LightCamsStageLookAt.generated.h"

/** The anchor's last place, held when the anchor goes away while the mode is still live; warn-once flag. */
USTRUCT()
struct LIGHTCAMS_API FLightCamsLookAtState
{
	GENERATED_BODY()

	FTransform LastAnchor = FTransform::Identity;
	bool bHasLastAnchor = false;
	bool bWarnedAnchor = false;
};

/**
 * A camera placed in the level: the view stands at the context's anchor (a scene component the component was given,
 * e.g. a hint's camera point) and looks at the pivot plus LookOffset. FollowWeight 0 keeps the anchor's own rotation,
 * 1 follows the target. Place it after Pivot, instead of the orbit; such modes usually turn bSolvers off.
 * An anchor that goes away while the mode is live (a destroyed hint) is held where it was last; without any anchor
 * since the mode was pushed the pose is left as the earlier stages made it (and one warning is logged).
 */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsStage_LookAt : public FLightCamsStage
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="LookAt", meta=(ClampMin=0, ClampMax=1)) float FollowWeight = 1.0f;
	/** World offset from the pivot to the point looked at (cm). */
	UPROPERTY(EditAnywhere, Category="LookAt") FVector LookOffset = FVector::ZeroVector;

	virtual UScriptStruct* GetStateType() const override { return FLightCamsLookAtState::StaticStruct(); }
	virtual ELightCamsStagePhase GetPhase() const override { return ELightCamsStagePhase::Arm; }
	virtual int32 GetMaxCount() const override { return 1; }
	virtual FLightCamsValidationResult Validate() const override;
	/** Forgets the held anchor place; the missing-anchor warning stays once per mode. */
	virtual void Reset(void* State) const override;
	virtual void Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
};
