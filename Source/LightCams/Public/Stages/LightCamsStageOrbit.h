// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "Curves/CurveFloat.h"
#include "LightCamsRuntime.h"
#include "LightCamsStageOrbit.generated.h"

/** Local arm from three pitch curves, rotated by the pose and added to Pivot. */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsStage_OrbitByPitch : public FLightCamsStage
{
	GENERATED_BODY()

	/** Arm components in pivot-rotation space, evaluated at the pose pitch in degrees (positive looks up). */
	UPROPERTY(EditAnywhere) FRuntimeFloatCurve OffsetX;
	UPROPERTY(EditAnywhere) FRuntimeFloatCurve OffsetY;
	UPROPERTY(EditAnywhere) FRuntimeFloatCurve OffsetZ;

	/** Subtracts the target class default BaseEyeHeight from the arm endpoint only; the pivot stays put. */
	UPROPERTY(EditAnywhere) bool bOffsetArmFromCapsuleCenter = true;

	virtual FLightCamsValidationResult Validate() const override;
	virtual void Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
};

/** Adds a view-local lateral offset scaled by the LightCams.Param.Shoulder parameter. */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsStage_Shoulder : public FLightCamsStage
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere) float Offset = 0.0f;

	virtual FLightCamsValidationResult Validate() const override;
	virtual void Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
};
