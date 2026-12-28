// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsViewControl.h"

#include "GameFramework/Actor.h"
#include "LightCamsTypes.h"

namespace LightCamsViewControlPrivate
{
	/** A delta this small is no look input: what the managers pass on a frame without one. */
	constexpr double InputTolerance = 1.0e-4;
}

void FLightCamsViewControl::Reset()
{
	Attention = FAttention();
	Look = FLightCamsLookInput();
	RecenterWait = 0.0f;
	LastFrame = 0;
	bProcessed = false;
}

FLightCamsLookInput FLightCamsViewControl::GetLookInput(uint64 Frame) const
{
	FLightCamsLookInput Result = Look;
	Result.bKnown = bProcessed && Frame <= LastFrame + 1;
	return Result;
}

void FLightCamsViewControl::RecordInput(float DeltaTime, const FRotator& RawDelta)
{
	if (!RawDelta.IsNearlyZero(LightCamsViewControlPrivate::InputTolerance))
	{
		Look.Delta = RawDelta;
		Look.TimeSince = 0.0f;
		if (FMath::Abs(RawDelta.Yaw) > LightCamsViewControlPrivate::InputTolerance)
		{
			Look.LastYawSign = RawDelta.Yaw > 0.0 ? 1 : -1;
		}
		return;
	}
	Look.Delta = FRotator::ZeroRotator;
	if (FMath::IsFinite(DeltaTime) && DeltaTime > 0.0f && Look.TimeSince < TNumericLimits<float>::Max() - DeltaTime)
	{
		Look.TimeSince += DeltaTime;
	}
}

bool FLightCamsViewControl::Process(const FInputs& Inputs, float DeltaTime, const FRotator& ViewRotation, FRotator& InOutDeltaRot, uint64 Frame)
{
	// The player's input is what the manager hands over, before attention or recentering add anything to it.
	RecordInput(DeltaTime, InOutDeltaRot);
	// Cancellation and idle read the player's own input, also when bBlockLook drops it below.
	bPlayerLooked = !InOutDeltaRot.IsNearlyZero(LightCamsViewControlPrivate::InputTolerance);
	LastFrame = Frame;
	bProcessed = true;
	if (Inputs.TopMode && Inputs.TopMode->bBlockLook)
	{
		// Recorded above, dropped here: attention and recentering still turn the view as their mode asks.
		InOutDeltaRot = FRotator::ZeroRotator;
	}
	if (FMath::IsFinite(DeltaTime) && DeltaTime > 0.0f && ApplyAttention(Inputs, DeltaTime, ViewRotation, InOutDeltaRot))
	{
		RecenterWait = 0.0f;
		return true;
	}
	return ApplyRecenter(Inputs, DeltaTime, ViewRotation, InOutDeltaRot);
}

void FLightCamsViewControl::LookAtPoint(const FVector& Point, float Speed, float Duration)
{
	Attention = FAttention();
	Attention.Kind = EAttentionKind::Point;
	Attention.Point = Point;
	Attention.Speed = FMath::Max(Speed, 0.0f);
	Attention.Remaining = Duration;
	Attention.bTimed = Duration > 0.0f;
}

void FLightCamsViewControl::LookAtActor(AActor* Actor, float Speed, float Duration)
{
	LookAtPoint(Actor->GetActorLocation(), Speed, Duration);
	Attention.Kind = EAttentionKind::Actor;
	Attention.Actor = Actor;
}

void FLightCamsViewControl::TurnTo(const FRotator& Rotation, float Speed)
{
	Attention = FAttention();
	Attention.Kind = EAttentionKind::Rotation;
	Attention.Rotation = Rotation;
	Attention.Speed = FMath::Max(Speed, 0.0f);
}

bool FLightCamsViewControl::ApplyAttention(const FInputs& Inputs, float DeltaTime, const FRotator& ViewRotation, FRotator& InOutDeltaRot)
{
	if (Attention.Kind == EAttentionKind::None)
	{
		return false;
	}
	// The player looking around always wins: attention is a suggestion, never a lock. With no speed and no time it
	// could never end.
	if (bPlayerLooked || (Attention.Speed <= 0.0f && !Attention.bTimed))
	{
		Attention = FAttention();
		return false;
	}
	FRotator Goal = Attention.Rotation;
	if (Attention.Kind == EAttentionKind::Actor)
	{
		const AActor* Actor = Attention.Actor.Get();
		if (!Actor)
		{
			Attention = FAttention();
			return false;
		}
		Attention.Point = Actor->GetActorLocation();
	}
	if (Attention.Kind != EAttentionKind::Rotation)
	{
		const FVector LookAt = Attention.Point - Inputs.ViewLocation;
		if (LookAt.IsNearlyZero())
		{
			Attention = FAttention();
			return false;
		}
		Goal = LookAt.Rotation();
	}
	const double GoalPitch = FMath::Clamp(FRotator::NormalizeAxis(Goal.Pitch), static_cast<double>(Inputs.Limits.Min), static_cast<double>(Inputs.Limits.Max));
	const double Step = Attention.Speed * DeltaTime;
	const double YawDelta = FMath::FindDeltaAngleDegrees(ViewRotation.Yaw, Goal.Yaw);
	const double PitchDelta = GoalPitch - FRotator::NormalizeAxis(ViewRotation.Pitch);
	InOutDeltaRot.Yaw += FMath::Clamp(YawDelta, -Step, Step);
	InOutDeltaRot.Pitch += FMath::Clamp(PitchDelta, -Step, Step);
	const bool bReached = FMath::Abs(YawDelta) <= Step && FMath::Abs(PitchDelta) <= Step;
	if (Attention.bTimed)
	{
		Attention.Remaining -= DeltaTime;
		if (Attention.Remaining <= 0.0f) { Attention = FAttention(); }
	}
	else if (bReached)
	{
		Attention = FAttention();
	}
	return true;
}

bool FLightCamsViewControl::ApplyRecenter(const FInputs& Inputs, float DeltaTime, const FRotator& ViewRotation, FRotator& InOutDeltaRot)
{
	const ULightCamsModeAsset* Top = Inputs.TopMode;
	if (!Top || !Top->Recenter.bEnabled || !FMath::IsFinite(DeltaTime) || DeltaTime <= 0.0f)
	{
		RecenterWait = 0.0f;
		return false;
	}
	const FLightCamsRecenter& Recenter = Top->Recenter;
	if (bPlayerLooked)
	{
		RecenterWait = 0.0f;
		return false;
	}
	RecenterWait += DeltaTime;
	if (RecenterWait < Recenter.Delay || (Recenter.BlockParam.IsValid() && Inputs.Params && Inputs.Params->Get(Recenter.BlockParam, 0.0f) > 0.5f))
	{
		return false;
	}
	FLightCamsTargetInfo Info;
	LightCamsTarget::Describe(Inputs.Target, Info, TargetLookup);
	const double Speed = Info.Velocity.Size2D();
	if (Speed < Recenter.MinSpeed || (Recenter.Target == ELightCamsRecenterTarget::Velocity && Speed <= UE_KINDA_SMALL_NUMBER))
	{
		return false;
	}
	const double Yaw = Recenter.Target == ELightCamsRecenterTarget::Velocity ? Info.Velocity.Rotation().Yaw : Info.Rotation.Yaw;
	const double YawStep = FMath::Clamp(FMath::FindDeltaAngleDegrees(ViewRotation.Yaw, Yaw), -Recenter.YawSpeed * DeltaTime, Recenter.YawSpeed * DeltaTime);
	double PitchStep = 0.0;
	if (Recenter.bPitch)
	{
		PitchStep = FMath::Clamp(Recenter.RestPitch - FRotator::NormalizeAxis(ViewRotation.Pitch), -Recenter.PitchSpeed * DeltaTime, Recenter.PitchSpeed * DeltaTime);
	}
	InOutDeltaRot.Yaw += YawStep;
	InOutDeltaRot.Pitch += PitchStep;
	return YawStep != 0.0 || PitchStep != 0.0;
}
