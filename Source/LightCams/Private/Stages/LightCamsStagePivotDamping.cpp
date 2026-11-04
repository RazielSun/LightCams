// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsStagePivotDamping.h"

namespace FLightCamsStagePivotDampingPrivate
{
	/**
	 * Lagged pivot after one step when the ideal pivot moved in a straight line from Previous to Ideal.
	 * With e = Lagged - Ideal, e' = -k e - v, so e(dt) = e0 exp(-k dt) - (v / k)(1 - exp(-k dt)).
	 */
	FVector StepLocation(const FLightCamsPivotDampingState& State, const FVector& Ideal, float Speed, float DeltaTime)
	{
		const float Decay = FMath::Exp(-Speed * DeltaTime);
		const FVector Velocity = (Ideal - State.PreviousIdealPivot) / DeltaTime;
		const FVector Error = State.LaggedPivot - State.PreviousIdealPivot;
		return Ideal + Error * Decay - Velocity * ((1.0f - Decay) / Speed);
	}

	FVector ClampTrail(const FVector& Lagged, const FVector& Ideal, float MaxDistance)
	{
		const FVector Trail = Lagged - Ideal;
		return MaxDistance > 0.0f && Trail.SizeSquared() > FMath::Square(MaxDistance)
			? Ideal + Trail.GetSafeNormal() * MaxDistance
			: Lagged;
	}
}

using namespace FLightCamsStagePivotDampingPrivate;

FLightCamsValidationResult FLightCamsStage_PivotDamping::Validate() const
{
	return FMath::IsFinite(LocationLagSpeed) && FMath::IsFinite(RotationLagSpeed)
			&& FMath::IsFinite(MaxLagDistance) && MaxLagDistance >= 0.0f
		? FLightCamsValidationResult::Valid()
		: FLightCamsValidationResult::Invalid(TEXT("PivotDamping speed or max distance is invalid"));
}

void FLightCamsStage_PivotDamping::Reset(void* State) const
{
	*static_cast<FLightCamsPivotDampingState*>(State) = FLightCamsPivotDampingState();
}

void FLightCamsStage_PivotDamping::HandOver(void* NewState, const void* OldState) const
{
	const FLightCamsPivotDampingState& Old = *static_cast<const FLightCamsPivotDampingState*>(OldState);
	if (Old.bInitialized)
	{
		*static_cast<FLightCamsPivotDampingState*>(NewState) = Old;
	}
}

void FLightCamsStage_PivotDamping::Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& Pose) const
{
	FLightCamsPivotDampingState& Lag = *static_cast<FLightCamsPivotDampingState*>(State);
	const FVector IdealPivot = Pose.Pivot;
	const FQuat IdealRotation = Pose.Rotation.Quaternion();
	const FVector Arm = Pose.Rotation.UnrotateVector(Pose.Location - Pose.Pivot);

	if (!Lag.bInitialized)
	{
		Lag.bInitialized = true;
		Lag.LaggedPivot = IdealPivot;
		Lag.LaggedRotation = IdealRotation;
		Lag.PreviousIdealPivot = IdealPivot;
	}
	else if (Context.DeltaTime > 0.0f)
	{
		Lag.LaggedPivot = bEnableLocationLag && LocationLagSpeed > 0.0f
			? ClampTrail(StepLocation(Lag, IdealPivot, LocationLagSpeed, Context.DeltaTime), IdealPivot, MaxLagDistance)
			: IdealPivot;
		Lag.LaggedRotation = bEnableRotationLag && RotationLagSpeed > 0.0f
			? FMath::QInterpTo(Lag.LaggedRotation, IdealRotation, Context.DeltaTime, RotationLagSpeed)
			: IdealRotation;
		Lag.PreviousIdealPivot = IdealPivot;
	}

	const FVector Pivot = bEnableLocationLag ? Lag.LaggedPivot : IdealPivot;
	const FQuat Rotation = bEnableRotationLag ? Lag.LaggedRotation : IdealRotation;
	Pose.Pivot = Pivot;
	Pose.Rotation = bEnableRotationLag ? Rotation.Rotator() : Pose.Rotation;
	Pose.Location = Pivot + Rotation.RotateVector(Arm);
}
