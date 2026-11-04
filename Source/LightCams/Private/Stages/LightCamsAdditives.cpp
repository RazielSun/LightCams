// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsAdditives.h"

namespace LightCamsAdditivesPrivate
{
	/** Exact step of x'' = -2w x' - w^2 x, so the result does not depend on how the time is split into frames. */
	void StepAxis(double Omega, double Dt, double& Position, double& Velocity)
	{
		const double Decay = FMath::Exp(-Omega * Dt);
		const double Carry = Velocity + Omega * Position;
		Position = Decay * (Position + Carry * Dt);
		Velocity = Decay * (Velocity - Omega * Carry * Dt);
	}

	double& Axis(FRotator& Rotator, int32 Index)
	{
		return Index == 0 ? Rotator.Pitch : (Index == 1 ? Rotator.Yaw : Rotator.Roll);
	}
}

FLightCamsValidationResult FLightCamsAdditive_ViewKick::Validate() const
{
	if (!FMath::IsFinite(Frequency) || Frequency <= 0.0f || !FMath::IsFinite(RestThreshold) || RestThreshold < 0.0f)
	{
		return FLightCamsValidationResult::Invalid(TEXT("ViewKick frequency or rest threshold is invalid"));
	}
	return FLightCamsValidationResult::Valid();
}

void FLightCamsAdditive_ViewKick::Reset(void* State) const
{
	*static_cast<FLightCamsViewKickState*>(State) = FLightCamsViewKickState();
}

bool FLightCamsAdditive_ViewKick::QueueViewKick(void* State, const FRotator& Kick) const
{
	if (!State || Kick.ContainsNaN())
	{
		return false;
	}
	// A critically damped spring released from rest with velocity v peaks at v / (w e).
	const double Scale = static_cast<double>(Frequency) * UE_DOUBLE_EULERS_NUMBER;
	FLightCamsViewKickState& Typed = *static_cast<FLightCamsViewKickState*>(State);
	const FRotator Candidate(
		Typed.PendingVelocity.Pitch + Kick.Pitch * Scale,
		Typed.PendingVelocity.Yaw + Kick.Yaw * Scale,
		Typed.PendingVelocity.Roll + Kick.Roll * Scale);
	if (Candidate.ContainsNaN())
	{
		return false;
	}
	Typed.PendingVelocity = Candidate;
	return true;
}

void FLightCamsAdditive_ViewKick::Apply(const FLightCamsContext& Context, void* State, FLightCamsPose& Pose) const
{
	FLightCamsViewKickState& Typed = *static_cast<FLightCamsViewKickState*>(State);
	if (Context.DeltaTime > 0.0f)
	{
		bool bAtRest = true;
		for (int32 Index = 0; Index < 3; ++Index)
		{
			double& Position = LightCamsAdditivesPrivate::Axis(Typed.Offset, Index);
			double& Velocity = LightCamsAdditivesPrivate::Axis(Typed.Velocity, Index);
			Velocity += LightCamsAdditivesPrivate::Axis(Typed.PendingVelocity, Index);
			LightCamsAdditivesPrivate::Axis(Typed.PendingVelocity, Index) = 0.0;
			LightCamsAdditivesPrivate::StepAxis(Frequency, Context.DeltaTime, Position, Velocity);
			bAtRest = bAtRest && FMath::Abs(Position) < RestThreshold && FMath::Abs(Velocity) < RestThreshold;
		}
		if (bAtRest)
		{
			Typed.Offset = FRotator::ZeroRotator;
			Typed.Velocity = FRotator::ZeroRotator;
		}
	}
	Pose.Rotation += Typed.Offset;
	Pose.Rotation.Normalize();
}

FLightCamsAdditive_FovPunch::FLightCamsAdditive_FovPunch()
{
	FRichCurve* Rich = Curve.GetRichCurve();
	Rich->AddKey(0.0f, 1.0f);
	Rich->AddKey(1.0f, 0.0f);
}

FLightCamsValidationResult FLightCamsAdditive_FovPunch::Validate() const
{
	if (!FMath::IsFinite(Duration) || Duration <= 0.0f)
	{
		return FLightCamsValidationResult::Invalid(TEXT("FovPunch duration is invalid"));
	}
	return LightCamsValidateCurve(Curve, TEXT("FovPunch curve"));
}

void FLightCamsAdditive_FovPunch::Reset(void* State) const
{
	*static_cast<FLightCamsFovPunchState*>(State) = FLightCamsFovPunchState();
}

float FLightCamsAdditive_FovPunch::Sample(float Elapsed) const
{
	const FRichCurve* Rich = Curve.GetRichCurveConst();
	return Rich ? Rich->Eval(FMath::Clamp(Elapsed / Duration, 0.0f, 1.0f)) : 0.0f;
}

bool FLightCamsAdditive_FovPunch::QueueFovPunch(void* State, float Degrees) const
{
	if (!State || !FMath::IsFinite(Degrees))
	{
		return false;
	}
	FLightCamsFovPunchState& Typed = *static_cast<FLightCamsFovPunchState*>(State);
	const float Candidate = Typed.Pending + Degrees;
	if (!FMath::IsFinite(Candidate))
	{
		return false;
	}
	Typed.Pending = Candidate;
	return true;
}

void FLightCamsAdditive_FovPunch::Apply(const FLightCamsContext& Context, void* State, FLightCamsPose& Pose) const
{
	FLightCamsFovPunchState& Typed = *static_cast<FLightCamsFovPunchState*>(State);
	if (Context.DeltaTime > 0.0f)
	{
		if (Typed.Pending != 0.0f)
		{
			// A new punch restarts the curve from what is playing now, so the view does not jump.
			Typed.Amplitude = (Typed.bActive ? Typed.Amplitude * Sample(Typed.Elapsed) : 0.0f) + Typed.Pending;
			Typed.Elapsed = 0.0f;
			Typed.Pending = 0.0f;
			Typed.bActive = true;
		}
		if (Typed.bActive)
		{
			Typed.Elapsed += Context.DeltaTime;
			if (Typed.Elapsed >= Duration)
			{
				Typed = FLightCamsFovPunchState();
			}
		}
	}
	if (Typed.bActive)
	{
		Pose.FOV = FMath::Clamp(Pose.FOV + Typed.Amplitude * Sample(Typed.Elapsed), 1.0f, 179.0f);
	}
}
