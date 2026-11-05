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

bool FLightCamsAdditive_ViewKick::HandleEvent(void* State, const FLightCamsEvent& Event) const
{
	const FRotator& Kick = Event.Rotation;
	if (!State || Event.Type != TAG_LightCams_Event_ViewKick || Kick.ContainsNaN())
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

bool FLightCamsAdditive_FovPunch::HandleEvent(void* State, const FLightCamsEvent& Event) const
{
	const float Degrees = Event.Amount;
	if (!State || Event.Type != TAG_LightCams_Event_FovPunch || !FMath::IsFinite(Degrees))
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

FLightCamsAdditive_Trauma::FLightCamsAdditive_Trauma()
	: ScaleParam(TAG_LightCams_Param_ShakeScale)
{
}

FLightCamsValidationResult FLightCamsAdditive_Trauma::Validate() const
{
	if (MaxAngles.ContainsNaN() || MaxOffset.ContainsNaN() || !FMath::IsFinite(Frequency) || Frequency <= 0.0f
		|| !FMath::IsFinite(DecayPerSecond) || DecayPerSecond < 0.0f || !FMath::IsFinite(Exponent) || Exponent <= 0.0f)
	{
		return FLightCamsValidationResult::Invalid(TEXT("Trauma amplitude, frequency, decay or exponent is invalid"));
	}
	return FLightCamsValidationResult::Valid();
}

void FLightCamsAdditive_Trauma::Reset(void* State) const
{
	*static_cast<FLightCamsTraumaState*>(State) = FLightCamsTraumaState();
}

bool FLightCamsAdditive_Trauma::HandleEvent(void* State, const FLightCamsEvent& Event) const
{
	const float Amount = Event.Amount;
	if (!State || Event.Type != TAG_LightCams_Event_Trauma || !FMath::IsFinite(Amount))
	{
		return false;
	}
	FLightCamsTraumaState& Typed = *static_cast<FLightCamsTraumaState*>(State);
	Typed.Pending = FMath::Clamp(Typed.Pending + Amount, -1.0f, 1.0f);
	return true;
}

void FLightCamsAdditive_Trauma::Apply(const FLightCamsContext& Context, void* State, FLightCamsPose& Pose) const
{
	FLightCamsTraumaState& Typed = *static_cast<FLightCamsTraumaState*>(State);
	if (Context.DeltaTime <= 0.0f)
	{
		return;
	}
	Typed.Trauma = FMath::Clamp(Typed.Trauma + Typed.Pending, 0.0f, 1.0f);
	Typed.Pending = 0.0f;
	if (Typed.Trauma <= 0.0f)
	{
		// At rest the clock restarts, so the same hit always plays the same shake.
		Typed.Time = 0.0f;
		return;
	}
	Typed.Time += Context.DeltaTime;
	const float Scale = ScaleParam.IsValid() && Context.Params ? FMath::Clamp(Context.Params->Get(ScaleParam, 1.0f), 0.0f, 10.0f) : 1.0f;
	const float Amount = FMath::Pow(Typed.Trauma, Exponent) * Scale;
	Typed.Trauma = FMath::Max(0.0f, Typed.Trauma - DecayPerSecond * Context.DeltaTime);
	if (Amount <= 0.0f)
	{
		return;
	}
	// One noise channel per axis, far apart on the noise line so they do not move together.
	const float Clock = Typed.Time * Frequency;
	auto Noise = [Clock](float Seed) { return FMath::PerlinNoise1D(Clock + Seed); };
	const FRotator Shake(MaxAngles.Pitch * Noise(0.5f), MaxAngles.Yaw * Noise(37.5f), MaxAngles.Roll * Noise(71.5f));
	const FVector Offset(MaxOffset.X * Noise(113.5f), MaxOffset.Y * Noise(151.5f), MaxOffset.Z * Noise(197.5f));
	Pose.Location += Pose.Rotation.RotateVector(Offset * Amount);
	Pose.Rotation += Shake * Amount;
	Pose.Rotation.Normalize();
}
