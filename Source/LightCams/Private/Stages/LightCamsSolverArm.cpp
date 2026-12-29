// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsCollisionShared.h"

#include "LightCamsDiagnostics.h"
#include "LightCamsLog.h"
#include "LightCamsSpring.h"
#include "LightCamsTypes.h"

#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"

// The arm model of the collision solver (LightCams rework 4.1, specs/unsorted/lightcams_rework_research.md). The state
// is how far the arm is pulled in, in centimetres: a hard cast clamps it at once, feelers pull it in early when the arm
// sweeps toward what they found, and a spring with separate half-lives in and out moves it otherwise.
namespace LightCamsArmPrivate
{
	using namespace LightCamsCollisionPrivate;

	/** Where one frame's arm starts and where it points. */
	struct FArm
	{
		AActor* Target = nullptr;
		/** The cast's start: the pivot, or where the first leg from inside the body stopped short of it. */
		FVector Start = FVector::ZeroVector;
		FVector Direction = FVector::ForwardVector;
		/** The authored arm this frame, start to the unsolved camera, cm. */
		float Length = 0.0f;
		float Radius = 0.0f;
	};

	float CastRadius(const FLightCamsSolver_Collision& Solver, const FLightCamsPose& Pose)
	{
		if (Solver.CastRadius > 0.0f) return Solver.CastRadius;
		// The near plane's corners stay out of the walls: its half diagonal at the horizontal field of view, 16:9.
		const double HalfWidth = GNearClippingPlane * FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Pose.FOV, 1.0f, 170.0f) * 0.5));
		return static_cast<float>(HalfWidth * FMath::Sqrt(1.0 + FMath::Square(9.0 / 16.0)));
	}

	/**
	 * Whether a cast sphere at Pivot lies wholly inside the body. OutAxisPoint is the pivot's height clamped onto the
	 * body's axis, shortened by the radius: a sphere there is inside a capsule by construction (radius within its own).
	 */
	bool PivotInsideBody(const UPrimitiveComponent& Root, const FLightCamsTargetInfo& Info, const FVector& Pivot, float Radius,
		FVector& OutAxisPoint)
	{
		const FVector Center = Root.GetComponentLocation();
		const FVector Up = Root.GetUpVector();
		const UCapsuleComponent* Capsule = Cast<UCapsuleComponent>(&Root);
		const double HalfHeight = Capsule ? Capsule->GetScaledCapsuleHalfHeight() : Info.CollisionHalfHeight;
		const double BodyRadius = Capsule ? Capsule->GetScaledCapsuleRadius() : 0.0;
		const double Along = FVector::DotProduct(Pivot - Center, Up);
		const double Reach = FMath::Max(HalfHeight - Radius, 0.0);
		OutAxisPoint = Center + Up * FMath::Clamp(Along, -Reach, Reach);
		const double Cylinder = FMath::Max(HalfHeight - BodyRadius, 0.0);
		const FVector OnSegment = Center + Up * FMath::Clamp(Along, -Cylinder, Cylinder);
		return FVector::Dist(Pivot, OnSegment) + Radius <= BodyRadius;
	}

	/**
	 * Free share of a sphere cast along Ray from From: 1 when nothing blocks it. A hit backs off by PushOutDistance, so
	 * the sphere stops short of the surface and a cast from there along a wall does not start touching it.
	 */
	float Free(const FLightCamsSolver_Collision& Solver, const FLightCamsContext& Context, AActor* Target, const FVector& From,
		const FVector& Ray, float Radius)
	{
		const double Length = Ray.Size();
		if (Length <= UE_KINDA_SMALL_NUMBER) return 1.0f;
		LightCamsDiagnostics::AddProbe();
		FLightCamsSweepHit Hit;
		const FLightCamsSweepRequest Request{ From, From + Ray, Radius, Target, Solver.bPawnsBlock };
		if (!Context.Sweeper->Sweep(Request, Hit)) return 1.0f;
		const double Reached = FVector::DotProduct(Hit.Location - From, Ray) / Length - Solver.PushOutDistance;
		return FMath::Clamp(static_cast<float>(Reached / Length), 0.0f, 1.0f);
	}

	/**
	 * The arm of Pose. Two legs: inside the body's axis out to the pivot (skipped while a sphere at the pivot is inside
	 * the body, and when bQuery is false), then pivot to camera. The second never starts in a wall the body touches.
	 */
	bool BuildArm(const FLightCamsSolver_Collision& Solver, const FLightCamsContext& Context, FLightCamsCollisionState& State,
		const FLightCamsPose& Pose, bool bQuery, FArm& Out)
	{
		Out.Target = Context.Target.Get();
		FLightCamsTargetInfo Scratch;
		const FLightCamsTargetInfo& Info = LightCamsTarget::Get(Context, Scratch);
		// The root only places the arm's start; with its collision off (a ragdoll, a dead character) the world is still cast.
		const UPrimitiveComponent* Root = Out.Target ? Info.Collision.Get() : nullptr;
		if (!Root)
		{
			WarnMissingCollision(State);
			return false;
		}
		Out.Radius = CastRadius(Solver, Pose);
		Out.Start = Pose.Pivot;
		FVector AxisPoint;
		if (bQuery && !PivotInsideBody(*Root, Info, Pose.Pivot, Out.Radius, AxisPoint))
		{
			const FVector Leg = Pose.Pivot - AxisPoint;
			Out.Start = AxisPoint + Leg * Free(Solver, Context, Out.Target, AxisPoint, Leg, Out.Radius);
		}
		const FVector Arm = Pose.Location - Out.Start;
		Out.Length = static_cast<float>(Arm.Size());
		if (Out.Length <= UE_KINDA_SMALL_NUMBER || Arm.ContainsNaN())
		{
			WarnBadInput(State);
			return false;
		}
		Out.Direction = Arm / Out.Length;
		return true;
	}

	/** Feeler Index stands FanAngle off the arm at its share of the way round; OutAcross is its sideways unit offset. */
	FVector FeelerDirection(const FLightCamsSolver_Collision& Solver, const FVector& Direction, int32 Index, FVector& OutAcross)
	{
		const FRotator Frame = Direction.Rotation();
		const double Round = UE_TWO_PI * Index / Solver.FanCount;
		OutAcross = Frame.RotateVector(FVector::RightVector) * FMath::Cos(Round) + Frame.RotateVector(FVector::UpVector) * FMath::Sin(Round);
		const double Angle = FMath::DegreesToRadians(Solver.FanAngle);
		return Direction * FMath::Cos(Angle) + OutAcross * FMath::Sin(Angle);
	}

	/** Traces the next feeler in turn (one a frame) and keeps its free share and sides for the limit and the steering. */
	void TraceFeeler(const FLightCamsSolver_Collision& Solver, const FLightCamsContext& Context, FLightCamsCollisionState& State,
		const FArm& Arm)
	{
		if (Solver.FanCount <= 0) return;
		const int32 Index = State.NextFeeler % Solver.FanCount;
		State.NextFeeler = (Index + 1) % Solver.FanCount;
		FVector Across;
		const FVector Feeler = FeelerDirection(Solver, Arm.Direction, Index, Across);
		const int32 Slot = Index + 1;
		State.ProbeFree[Slot] = Free(Solver, Context, Arm.Target, Arm.Start, Feeler * Arm.Length, Arm.Radius);
		State.ProbeYawSide[Slot] = Side(Arm.Direction, Feeler, FVector::UpVector);
		State.ProbePitchSide[Slot] = Side(Arm.Direction, Feeler, PitchAxis(Arm.Direction));
	}

	/** Below this sideways speed (cm/s) the arm counts as not sweeping toward a feeler: input noise pulls nothing in. */
	constexpr double MinSweepSpeed = 1.0;

	/**
	 * The arm the feelers allow. A blocked feeler would block the arm at its hit distance once the arm has swept onto it:
	 * the arm's point at that distance closes the gap (hit distance times the sine of FanAngle) at its sideways speed
	 * toward the feeler. The sooner within FeelerHorizon, the more of that shortening applies; a still arm ignores it.
	 */
	float FeelerLimit(const FLightCamsSolver_Collision& Solver, const FLightCamsCollisionState& State, const FArm& Arm, float Dt)
	{
		if (Solver.FanCount <= 0 || State.LastArmDirection.IsZero() || Dt <= 0.0f || Solver.FeelerHorizon <= 0.0f) return Arm.Length;
		const double Sine = FMath::Sin(FMath::DegreesToRadians(Solver.FanAngle));
		float Limit = Arm.Length;
		for (int32 Index = 0; Index < Solver.FanCount; ++Index)
		{
			const float FreeShare = State.ProbeFree[Index + 1];
			if (FreeShare >= 1.0f) continue;
			FVector Across;
			FeelerDirection(Solver, Arm.Direction, Index, Across);
			const double HitDistance = FreeShare * Arm.Length;
			const FVector Now = Arm.Start + Arm.Direction * HitDistance;
			const FVector Then = State.LastArmStart + State.LastArmDirection * HitDistance;
			const double Speed = FVector::DotProduct(Now - Then, Across) / Dt;
			if (Speed <= MinSweepSpeed) continue;
			const double Reach = FMath::Max(HitDistance * Sine, static_cast<double>(Arm.Radius)) / Speed;
			const double Weight = FMath::Clamp(1.0 - Reach / Solver.FeelerHorizon, 0.0, 1.0);
			Limit = FMath::Min(Limit, static_cast<float>(Arm.Length * (1.0 - Weight * (1.0 - FreeShare))));
		}
		return Limit;
	}

	/** One spring step of the pull toward Goal; a zero half-life snaps. */
	void StepPull(FLightCamsCollisionState& State, float Goal, float HalfLife, float Stiffness, float Dt)
	{
		if (HalfLife <= 0.0f)
		{
			State.ArmPull = Goal;
			State.ArmPullSpeed = 0.0f;
			return;
		}
		LightCamsSpring::Step(State.ArmPull, State.ArmPullSpeed, Goal, LightCamsSpring::HalfWay * Stiffness / HalfLife, Dt);
	}

	/**
	 * Moves the pull toward what the feelers allow (spring in, spring out after the hold) and clamps it at once to the
	 * hard cast, which restarts the hold. Returns the arm length to show.
	 */
	float MovePull(const FLightCamsSolver_Collision& Solver, const FLightCamsContext& Context, FLightCamsCollisionState& State,
		const FArm& Arm, float Hard, float Soft)
	{
		const float Dt = Context.DeltaTime;
		const float Stiffness = Context.Params ? FMath::Max(Context.Params->Get(TAG_LightCams_Param_CollisionStiffness, 1.0f), UE_KINDA_SMALL_NUMBER) : 1.0f;
		const float HardPull = Arm.Length - Hard;
		const float Goal = FMath::Max(Arm.Length - Soft, HardPull);
		State.ArmPull = FMath::Clamp(State.ArmPull, 0.0f, Arm.Length);
		State.ArmHold = FMath::Max(State.ArmHold - Dt, 0.0f);
		if (HardPull > 0.0f && State.ArmPull <= HardPull)
		{
			State.ArmPull = HardPull;
			State.ArmPullSpeed = 0.0f;
			State.ArmHold = Solver.ReleaseHold;
		}
		else if (Goal > State.ArmPull)
		{
			StepPull(State, Goal, Solver.HalfLifeIn, Stiffness, Dt);
		}
		else if (State.ArmHold > 0.0f)
		{
			State.ArmPullSpeed = 0.0f;
		}
		else
		{
			StepPull(State, Goal, Solver.HalfLifeOut, Stiffness, Dt);
		}
		State.ArmPull = FMath::Clamp(State.ArmPull, HardPull, Arm.Length);
		State.BlockedPct = (Arm.Length - State.ArmPull) / Arm.Length;
		return Arm.Length - State.ArmPull;
	}

	/** Free share of the hard cast of the pose before steering turned it, which tells the steering when to go back. */
	float UnsteeredFree(const FLightCamsSolver_Collision& Solver, const FLightCamsContext& Context, FLightCamsCollisionState& State,
		const FLightCamsPose& Unsteered, float Fallback)
	{
		FArm Arm;
		if (!BuildArm(Solver, Context, State, Unsteered, true, Arm)) return Fallback;
		return Free(Solver, Context, Arm.Target, Arm.Start, Arm.Direction * Arm.Length, Arm.Radius);
	}

	void LogFrame(const FLightCamsContext& Context, const FLightCamsCollisionState& State, const FArm& Arm, const FProbePass& Pass,
		float Soft, bool bLooking)
	{
#if !UE_BUILD_SHIPPING
		FString Feelers;
		for (int32 Index = 1; Index < State.ProbeFree.Num(); ++Index) { Feelers += FString::Printf(TEXT(" f%d=%.2f"), Index - 1, State.ProbeFree[Index]); }
		UE_LOG(LogLightCams, Display, TEXT("LightCamsArm f=%llu dt=%.4f %s look=%d steer=(%.2f,%.2f) side=(%d,%d) gaveup=%d unsteered=%.3f hard=%.1f soft=%.1f arm=%.1f/%.1f pull=%.1f speed=%.1f hold=%.2f r=%.1f%s"),
			static_cast<unsigned long long>(GFrameCounter), Context.DeltaTime, *GetNameSafe(Arm.Target), bLooking ? 1 : 0, State.SteerPitch, State.SteerYaw,
			State.SteerPitchSide, State.SteerYawSide, State.bSteerGaveUp ? 1 : 0, Pass.UnsteeredHard, Pass.Result.Hard * Arm.Length, Soft,
			Arm.Length - State.ArmPull, Arm.Length, State.ArmPull, State.ArmPullSpeed, State.ArmHold, Arm.Radius, *Feelers);
#endif
	}

	/**
	 * Below a full solver share (a blend with a level camera) the steering and the soft pull mix in by the share, then
	 * the hard cast of the mixed pose applies whole: the camera never enters a wall during the blend.
	 */
	void ApplyShare(const FLightCamsSolver_Collision& Solver, const FLightCamsContext& Context, FLightCamsCollisionState& State,
		const FLightCamsPose& Unsolved, FLightCamsPose& InOutPose)
	{
		const float Weight = FMath::Clamp(Context.SolverWeight, 0.0f, 1.0f);
		if (Weight >= 1.0f) return;
		InOutPose = FLightCamsPose::Blend(Unsolved, InOutPose, Weight);
		FArm Arm;
		if (BuildArm(Solver, Context, State, InOutPose, true, Arm))
		{
			InOutPose.Location = Arm.Start + Arm.Direction * Arm.Length * Free(Solver, Context, Arm.Target, Arm.Start, Arm.Direction * Arm.Length, Arm.Radius);
		}
	}

	/**
	 * A zero-time read (paused, or a host asking for the view twice) queries nothing and advances nothing, but shows the
	 * held pull: the unsolved pose would put the camera in the wall. Without queries the arm starts at the pivot.
	 */
	void ShowHeld(const FLightCamsSolver_Collision& Solver, const FLightCamsContext& Context, FLightCamsCollisionState& State,
		FLightCamsPose& InOutPose)
	{
		const FLightCamsPose Unsolved = InOutPose;
		ApplySteer(State, InOutPose);
		FArm Arm;
		if (BuildArm(Solver, Context, State, InOutPose, false, Arm))
		{
			InOutPose.Location = Arm.Start + Arm.Direction * FMath::Max(Arm.Length - State.ArmPull, 0.0f);
		}
		else
		{
			InOutPose = Unsolved;
		}
	}
}

FLightCamsValidationResult LightCamsArm::Validate(const FLightCamsSolver_Collision& Solver)
{
	const bool bValid = FMath::IsFinite(Solver.CastRadius) && Solver.CastRadius >= 0.0f
		&& FMath::IsFinite(Solver.FanAngle) && Solver.FanAngle >= 1.0f && Solver.FanAngle <= 60.0f
		&& Solver.FanCount >= 0 && Solver.FanCount <= 16
		&& FMath::IsFinite(Solver.FeelerHorizon) && Solver.FeelerHorizon >= 0.0f
		&& FMath::IsFinite(Solver.HalfLifeIn) && Solver.HalfLifeIn >= 0.0f
		&& FMath::IsFinite(Solver.HalfLifeOut) && Solver.HalfLifeOut >= 0.0f
		&& FMath::IsFinite(Solver.ReleaseHold) && Solver.ReleaseHold >= 0.0f;
	return bValid ? FLightCamsValidationResult::Valid()
		: FLightCamsValidationResult::Invalid(TEXT("Collision arm radius, fan, half-lives or hold is invalid"));
}

void LightCamsArm::Solve(const FLightCamsSolver_Collision& Solver, const FLightCamsContext& Context, FLightCamsCollisionState& State,
	FLightCamsPose& InOutPose)
{
	using namespace LightCamsArmPrivate;
	if (State.ProbeFree.Num() != Solver.FanCount + 1)
	{
		State.ProbeFree.Init(1.0f, Solver.FanCount + 1);
		State.ProbeYawSide.Init(0, Solver.FanCount + 1);
		State.ProbePitchSide.Init(0, Solver.FanCount + 1);
	}
	if (Context.DeltaTime <= 0.0f)
	{
		ShowHeld(Solver, Context, State, InOutPose);
		return;
	}
	const FLightCamsPose Unsolved = InOutPose;
	FProbePass Pass;
	Pass.ViewRotation = InOutPose.Rotation;
	Pass.bSteered = State.SteerYaw != 0.0f || State.SteerPitch != 0.0f;
	ApplySteer(State, InOutPose);
	FArm Arm;
	if (!BuildArm(Solver, Context, State, InOutPose, true, Arm))
	{
		// Nothing to cast from: the unsolved pose, without the steering a solve would have tested.
		InOutPose = Unsolved;
		return;
	}
	const float Hard = Arm.Length * Free(Solver, Context, Arm.Target, Arm.Start, Arm.Direction * Arm.Length, Arm.Radius);
	TraceFeeler(Solver, Context, State, Arm);
	const float Soft = FeelerLimit(Solver, State, Arm, Context.DeltaTime);
	InOutPose.Location = Arm.Start + Arm.Direction * MovePull(Solver, Context, State, Arm, Hard, Soft);
	State.LastArmStart = Arm.Start;
	State.LastArmDirection = Arm.Direction;
	State.ProbeFree[0] = Hard / Arm.Length;
	Pass.Target = Arm.Target;
	Pass.Safe = Arm.Start;
	Pass.BaseRay = Arm.Direction * Arm.Length;
	Pass.Result = { State.ProbeFree[0], Soft / Arm.Length, FMath::Min(State.ProbeFree[0], Soft / Arm.Length) };
	Pass.UnsteeredHard = Pass.bSteered ? UnsteeredFree(Solver, Context, State, Unsolved, Pass.Result.Hard) : Pass.Result.Hard;
	const bool bLooking = TrackLook(Context, State, Pass.ViewRotation);
	UpdateSteer(Solver, Context, State, Pass, bLooking);
	if (LightCamsDiagnostics::IsCollisionLogEnabled()) LogFrame(Context, State, Arm, Pass, Soft, bLooking);
	ApplyShare(Solver, Context, State, Unsolved, InOutPose);
}
