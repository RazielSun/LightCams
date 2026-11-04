// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsSolverCollision.h"

#include "LightCamsDiagnostics.h"

#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/CameraBlockingVolume.h"
#include "LightCamsLog.h"

namespace LightCamsCollisionPrivate
{
	bool IsFrontSideVolume(const AActor& Target, const FLightCamsSweepHit& Hit)
	{
		if (!Hit.Actor.IsValid() || !Hit.Actor->IsA<ACameraBlockingVolume>()) { return false; }
		return FVector::DotProduct(Target.GetActorForwardVector().GetSafeNormal2D(),
			(Hit.Location - Target.GetActorLocation()).GetSafeNormal2D()) > 0.0f;
	}

	float InterpTo(float Current, float Target, float Time, float DeltaTime)
	{
		return Time > DeltaTime ? Current + DeltaTime / Time * (Target - Current) : Target;
	}

	void WarnBadInput(FLightCamsCollisionState& State)
	{
		if (State.bWarnedBadInput) return;
		UE_LOG(LogLightCams, Warning, TEXT("LightCams collision skipped: invalid or degenerate camera ray."));
		State.bWarnedBadInput = true;
	}

	void WarnMissingCollision(FLightCamsCollisionState& State)
	{
		if (State.bWarnedMissingCollision) return;
		UE_LOG(LogLightCams, Warning, TEXT("LightCams collision skipped: target has no usable root collision."));
		State.bWarnedMissingCollision = true;
	}

	bool BuildRay(const FLightCamsSolver_Collision& Solver, const FLightCamsContext& Context,
		FLightCamsCollisionState& State, const FLightCamsPose& Pose, AActor*& OutTarget,
		FVector& OutSafe, FVector& OutRay)
	{
		OutTarget = Context.Target.Get();
		UPrimitiveComponent* Root = OutTarget
			? Cast<UPrimitiveComponent>(OutTarget->GetRootComponent()) : nullptr;
		if (!OutTarget || !Root || !Root->IsCollisionEnabled())
		{
			WarnMissingCollision(State);
			return false;
		}
		FVector Closest;
		FMath::PointDistToLine(OutTarget->GetActorLocation(), Pose.Rotation.Vector(), Pose.Location, Closest);
		const float PushIn = Solver.Probes[0].Radius + Solver.PushOutDistance;
		const float HalfHeight = FMath::Max(OutTarget->GetSimpleCollisionHalfHeight() - PushIn, 0.0f);
		OutSafe = OutTarget->GetActorLocation();
		OutSafe.Z = FMath::Clamp(Closest.Z, OutSafe.Z - HalfHeight, OutSafe.Z + HalfHeight);
		float DistanceSqr = 0.0f;
		if (!Root->GetSquaredDistanceToCollision(Closest, DistanceSqr, OutSafe) || OutSafe.ContainsNaN())
		{
			WarnMissingCollision(State);
			return false;
		}
		OutSafe += (OutSafe - Closest).GetSafeNormal() * PushIn;
		OutRay = Pose.Location - OutSafe;
		if (!OutRay.IsNearlyZero() && !OutRay.ContainsNaN()) return true;
		WarnBadInput(State);
		return false;
	}

	struct FProbeResult
	{
		float Hard = 1.0f;
		float Soft = 1.0f;
		float ThisFrame = 1.0f;
	};

	FProbeResult EvaluateProbes(const FLightCamsSolver_Collision& Solver, const FLightCamsContext& Context,
		FLightCamsCollisionState& State, AActor& Target, const FVector& Safe, const FVector& BaseRay)
	{
		FProbeResult Result{ State.BlockedPct, State.BlockedPct, 1.0f };
		const FRotator RayRotation = BaseRay.Rotation();
		const FVector Right = RayRotation.RotateVector(FVector::RightVector);
		const FVector Up = RayRotation.RotateVector(FVector::UpVector);
		for (int32 Index = 0; Index < Solver.Probes.Num(); ++Index)
		{
			int32& Remaining = State.FramesUntilTrace[Index];
			if (Remaining > 0 && --Remaining > 0) continue;
			const FLightCamsCollisionProbe& Probe = Solver.Probes[Index];
			LightCamsDiagnostics::AddProbe();
			const FVector Ray = BaseRay.RotateAngleAxis(Probe.Yaw, Up).RotateAngleAxis(Probe.Pitch, Right);
			FLightCamsSweepHit Hit;
			const bool bHit = Context.Sweeper->Sweep({ Safe, Safe + Ray, Probe.Radius, &Target }, Hit)
				&& !IsFrontSideVolume(Target, Hit);
			Remaining = Probe.Interval;
			if (bHit)
			{
				const float Length = Ray.Size();
				const float Pct = Length > UE_SMALL_NUMBER
					? FMath::Clamp((Hit.Location - Safe).Size() - Solver.PushOutDistance, 0.0f, Length) / Length : 1.0f;
				Result.ThisFrame = FMath::Min(Result.ThisFrame,
					Pct + (1.0f - Pct) * (1.0f - Probe.WorldWeight));
				Remaining = 0;
			}
			if (Index == 0) Result.Hard = Result.ThisFrame; else Result.Soft = Result.ThisFrame;
		}
		return Result;
	}
}

FLightCamsValidationResult FLightCamsSolver_Collision::Validate() const
{
	if (Probes.IsEmpty())
	{
		return FLightCamsValidationResult::Invalid(TEXT("Collision has no main ray"));
	}
	if (!FMath::IsFinite(PushOutDistance) || PushOutDistance < 0.0f
		|| !FMath::IsFinite(BlendInTime) || BlendInTime < 0.0f || !FMath::IsFinite(BlendOutTime) || BlendOutTime < 0.0f)
	{
		return FLightCamsValidationResult::Invalid(TEXT("Collision push or blend time is invalid"));
	}
	for (int32 Index = 0; Index < Probes.Num(); ++Index)
	{
		const FLightCamsCollisionProbe& Probe = Probes[Index];
		if (!FMath::IsFinite(Probe.Yaw) || !FMath::IsFinite(Probe.Pitch) || !FMath::IsFinite(Probe.Radius)
			|| Probe.Radius < 0.0f || !FMath::IsFinite(Probe.WorldWeight) || Probe.WorldWeight < 0.0f
			|| Probe.WorldWeight > 1.0f || Probe.Interval < 0)
		{
			return FLightCamsValidationResult::Invalid(TEXT("Collision probe radius, weight or interval is invalid"));
		}
		const bool bMain = Index == 0;
		if (bMain != (Probe.Interval == 0) || (bMain && (!FMath::IsNearlyZero(Probe.Yaw)
			|| !FMath::IsNearlyZero(Probe.Pitch) || !FMath::IsNearlyEqual(Probe.WorldWeight, 1.0f))))
		{
			return FLightCamsValidationResult::Invalid(TEXT("Collision main ray is missing or misconfigured"));
		}
	}
	return FLightCamsValidationResult::Valid();
}

bool FLightCamsSolver_Collision::IsValidConfig() const
{
	return Validate().bValid;
}

void FLightCamsSolver_Collision::Reset(void* State) const
{
	FLightCamsCollisionState* Collision = static_cast<FLightCamsCollisionState*>(State);
	if (!Collision) return;
	Collision->BlockedPct = 1.0f;
	Collision->FramesUntilTrace.Init(0, Probes.Num());
	Collision->bWarnedBadInput = false;
	Collision->bWarnedMissingCollision = false;
}

void FLightCamsSolver_Collision::Solve(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const
{
	FLightCamsCollisionState* Collision = static_cast<FLightCamsCollisionState*>(State);
	if (!Collision || !Context.Sweeper || !IsValidConfig()) return;
	if (Context.DeltaTime <= 0.0f) return;
	if (!FMath::IsFinite(Context.DeltaTime) || !InOutPose.IsFinite())
	{
		LightCamsCollisionPrivate::WarnBadInput(*Collision);
		return;
	}
	AActor* Target = nullptr;
	FVector Safe;
	FVector BaseRay;
	if (!LightCamsCollisionPrivate::BuildRay(*this, Context, *Collision, InOutPose, Target, Safe, BaseRay)) return;
	if (Collision->FramesUntilTrace.Num() != Probes.Num()) Collision->FramesUntilTrace.Init(0, Probes.Num());
	const LightCamsCollisionPrivate::FProbeResult Result =
		LightCamsCollisionPrivate::EvaluateProbes(*this, Context, *Collision, *Target, Safe, BaseRay);
	if (Collision->BlockedPct < Result.ThisFrame) Collision->BlockedPct = LightCamsCollisionPrivate::InterpTo(
		Collision->BlockedPct, Result.ThisFrame, BlendOutTime, Context.DeltaTime);
	else if (Collision->BlockedPct > Result.Hard) Collision->BlockedPct = Result.Hard;
	else if (Collision->BlockedPct > Result.Soft) Collision->BlockedPct = LightCamsCollisionPrivate::InterpTo(
		Collision->BlockedPct, Result.Soft, BlendInTime, Context.DeltaTime);
	Collision->BlockedPct = FMath::Clamp(Collision->BlockedPct, 0.0f, 1.0f);
	InOutPose.Location = Safe + BaseRay * Collision->BlockedPct;
}
