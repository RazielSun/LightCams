// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsStages.h"

#include "LightCamsCollisionShared.h"
#include "LightCamsDiagnostics.h"
#include "LightCamsSpring.h"

#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/CameraBlockingVolume.h"
#include "LightCamsLog.h"
#include "LightCamsTypes.h"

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

	/** Which way Probe turns from Base about Axis: -1, 0 or 1. */
	int8 Side(const FVector& Base, const FVector& Probe, const FVector& Axis)
	{
		const double Turn = FVector::DotProduct(FVector::CrossProduct(Base, Probe), Axis);
		return Turn > UE_KINDA_SMALL_NUMBER ? 1 : (Turn < -UE_KINDA_SMALL_NUMBER ? -1 : 0);
	}

	/** The horizontal axis the steering pitch turns the arm about. */
	FVector PitchAxis(const FVector& Arm)
	{
		const FVector Axis = FVector::CrossProduct(Arm, FVector::UpVector).GetSafeNormal();
		return Axis.IsNearlyZero() ? FVector::RightVector : Axis;
	}

	/** Turns arm and view about the pivot by the current steering: camera only, control rotation is untouched. */
	void ApplySteer(const FLightCamsCollisionState& State, FLightCamsPose& Pose)
	{
		if (State.SteerYaw == 0.0f && State.SteerPitch == 0.0f) return;
		const FVector Arm = Pose.Location - Pose.Pivot;
		const FQuat Turn = FQuat(FVector::UpVector, FMath::DegreesToRadians(State.SteerYaw))
			* FQuat(PitchAxis(Arm), FMath::DegreesToRadians(State.SteerPitch));
		Pose.Location = Pose.Pivot + Turn.RotateVector(Arm);
		Pose.Rotation = (Turn * Pose.Rotation.Quaternion()).Rotator();
	}

	/** Mean free share of the probes on each side of one axis; false when a side has no probe. */
	bool SideFreedom(const FLightCamsCollisionState& State, const TArray<int8, TInlineAllocator<8>>& Sides, float& OutBias, bool& bOutOpen)
	{
		float Sum[2] = { 0.0f, 0.0f };
		int32 Count[2] = { 0, 0 };
		for (int32 Index = 1; Index < Sides.Num() && Index < State.ProbeFree.Num(); ++Index)
		{
			if (Sides[Index] == 0) continue;
			const int32 Slot = Sides[Index] > 0 ? 1 : 0;
			Sum[Slot] += State.ProbeFree[Index];
			++Count[Slot];
		}
		if (Count[0] == 0 || Count[1] == 0) return false;
		const float Negative = Sum[0] / Count[0];
		const float Positive = Sum[1] / Count[1];
		OutBias = Positive - Negative;
		bOutOpen = Negative > 0.99f && Positive > 0.99f;
		return true;
	}

	/** Without a manager's look input: the view turn rate (deg/s) above which the player counts as turning the view. */
	constexpr float LookRate = 5.0f;
	/** The last degrees of a return slow down toward a fifth of the return speed, so it settles instead of stopping dead. */
	constexpr float ReturnEaseDegrees = 5.0f;

	/**
	 * Moves one steering angle. The probes judge the unsteered pose, so steering never changes what they see: no loop
	 * between the two can shake the camera. A turn picks the freer side once and keeps it, grows only while the shown
	 * ray is blocked and the player is not turning the view, and goes back (easing out) when told to.
	 */
	void Steer(float& Angle, int8& Side, float Max, float Speed, float ReturnSpeed, bool bHaveSides, float Bias,
		float ShownNeed, bool bLooking, bool bReturn, float Dt)
	{
		if (Max <= 0.0f)
		{
			Angle = 0.0f;
			Side = 0;
			return;
		}
		if (bReturn)
		{
			const float Step = ReturnSpeed * FMath::Clamp(FMath::Abs(Angle) / ReturnEaseDegrees, 0.2f, 1.0f) * Dt;
			Angle = FMath::Abs(Angle) <= Step ? 0.0f : Angle - FMath::Sign(Angle) * Step;
			if (Angle == 0.0f) Side = 0;
			return;
		}
		if (bLooking || ShownNeed <= 0.01f) return;
		if (Side == 0)
		{
			if (!bHaveSides || FMath::Abs(Bias) <= 0.05f) return;
			Side = Bias > 0.0f ? 1 : -1;
		}
		Angle = FMath::Clamp(Angle + Side * Speed * FMath::Min(1.0f, ShownNeed * 2.0f) * Dt, -Max, Max);
	}

	void WarnBadInput(FLightCamsCollisionState& State)
	{
		if (State.bWarnedBadInput) return;
		UE_LOG(LogLightCams, Warning, TEXT("LightCams collision not solved: invalid or degenerate camera ray."));
		State.bWarnedBadInput = true;
	}

	void WarnMissingCollision(FLightCamsCollisionState& State)
	{
		if (State.bWarnedMissingCollision) return;
		UE_LOG(LogLightCams, Warning, TEXT("LightCams collision not solved: target has no usable root collision (no root primitive)."));
		State.bWarnedMissingCollision = true;
	}

	/**
	 * The point of Body nearest to Point (Point itself when inside). A character's capsule is solved in closed form: the
	 * physics query allocates its shape list on every call, once per frame and camera.
	 */
	bool ClosestOnBody(const UPrimitiveComponent& Body, const FVector& Point, FVector& OutClosest)
	{
		const UCapsuleComponent* Capsule = Cast<UCapsuleComponent>(&Body);
		if (Capsule && Capsule->GetComponentScale().AllComponentsEqual())
		{
			const FVector Up = Capsule->GetUpVector();
			const FVector Center = Capsule->GetComponentLocation();
			const double Half = Capsule->GetScaledCapsuleHalfHeight_WithoutHemisphere();
			const double Radius = Capsule->GetScaledCapsuleRadius();
			const FVector OnAxis = FMath::ClosestPointOnSegment(Point, Center - Up * Half, Center + Up * Half);
			const FVector Out = Point - OnAxis;
			const double Distance = Out.Size();
			OutClosest = Distance <= Radius ? Point : OnAxis + Out * (Radius / Distance);
			return true;
		}
		float DistanceSqr = 0.0f;
		if (Body.GetSquaredDistanceToCollision(Point, DistanceSqr, OutClosest)) return true;
		// A body whose collision is off (a ragdoll's root, a dead character's) has no shape to query: its bounds stand in.
		if (Body.IsCollisionEnabled()) return false;
		OutClosest = Body.Bounds.GetBox().GetClosestPointTo(Point);
		return !OutClosest.ContainsNaN();
	}
	bool BuildRay(const FLightCamsSolver_Collision& Solver, const FLightCamsContext& Context,
		FLightCamsCollisionState& State, const FLightCamsPose& Pose, AActor*& OutTarget,
		FVector& OutSafe, FVector& OutRay)
	{
		OutTarget = Context.Target.Get();
		FLightCamsTargetInfo Scratch;
		const FLightCamsTargetInfo& Info = LightCamsTarget::Get(Context, Scratch);
		// The root only places the safe point; its collision may be off (a ragdoll, a dead character): the world is still
		// swept, the target itself ignored, so the camera never goes through walls.
		UPrimitiveComponent* Root = OutTarget ? Info.Collision.Get() : nullptr;
		if (!OutTarget || !Root)
		{
			WarnMissingCollision(State);
			return false;
		}
		const FVector Center = Root->GetComponentLocation();
		FVector Closest;
		FMath::PointDistToLine(Center, Pose.Rotation.Vector(), Pose.Location, Closest);
		const float PushIn = Solver.Probes[0].Radius + Solver.PushOutDistance;
		const float HalfHeight = FMath::Max(Info.CollisionHalfHeight - PushIn, 0.0f);
		OutSafe = Center;
		OutSafe.Z = FMath::Clamp(Closest.Z, OutSafe.Z - HalfHeight, OutSafe.Z + HalfHeight);
		if (!ClosestOnBody(*Root, Closest, OutSafe) || OutSafe.ContainsNaN())
		{
			WarnMissingCollision(State);
			return false;
		}
		OutSafe += (OutSafe - Closest).GetSafeNormal() * PushIn;
		// The main ray's sphere starts wholly inside the capsule, which the character keeps out of the world, so the ray
		// never starts in a wall. A view line through the capsule close to its side took Safe as that point itself: with
		// the character against a wall the sphere began inside it and the camera collapsed onto the character
		// (a character hugging cover, 2026-12-05). Outside the capsule the push-in above already gives this.
		if (const UCapsuleComponent* Capsule = Cast<UCapsuleComponent>(Root); Capsule && Capsule->GetComponentScale().AllComponentsEqual())
		{
			const FVector Up = Capsule->GetUpVector();
			const FVector Center2 = Capsule->GetComponentLocation();
			const double Half = Capsule->GetScaledCapsuleHalfHeight_WithoutHemisphere();
			const double Inner = FMath::Max(Capsule->GetScaledCapsuleRadius() - PushIn, 0.0);
			const FVector OnAxis = FMath::ClosestPointOnSegment(OutSafe, Center2 - Up * Half, Center2 + Up * Half);
			const FVector Off = OutSafe - OnAxis;
			if (Off.SizeSquared() > Inner * Inner) OutSafe = OnAxis + Off.GetSafeNormal() * Inner;
		}
		OutRay = Pose.Location - OutSafe;
		if (!OutRay.IsNearlyZero() && !OutRay.ContainsNaN()) return true;
		WarnBadInput(State);
		return false;
	}

	/** Free share of one sweep along Ray from Safe: 1 when nothing blocks it. HitName, when given, names what it hit. */
	float SweepFree(const FLightCamsSolver_Collision& Solver, const FLightCamsContext& Context, AActor& Target,
		const FVector& Safe, const FVector& Ray, float Radius, FString* HitName)
	{
		LightCamsDiagnostics::AddProbe();
		FLightCamsSweepHit Hit;
		FLightCamsSweepRequest Request{ Safe, Safe + Ray, Radius, &Target, Solver.bPawnsBlock };
		if (!Context.Sweeper->Sweep(Request, Hit)) return 1.0f;
		if (IsFrontSideVolume(Target, Hit))
		{
			// The volume does not count on this side, but the sweep stopped there: a wall behind it was never tested and
			// the ray came back free. Sweep again through it.
			Request.AlsoIgnored = Hit.Actor;
			if (!Context.Sweeper->Sweep(Request, Hit) || IsFrontSideVolume(Target, Hit)) return 1.0f;
		}
		if (HitName) *HitName = GetNameSafe(Hit.Actor.Get());
		const float Length = Ray.Size();
		return Length > UE_SMALL_NUMBER
			? FMath::Clamp((Hit.Location - Safe).Size() - Solver.PushOutDistance, 0.0f, Length) / Length : 1.0f;
	}

	/** Every due probe around BaseRay; probe sides are taken about BaseRay. HitNames, when given, gets one entry per probe. */
	FProbeResult EvaluateProbes(const FLightCamsSolver_Collision& Solver, const FLightCamsContext& Context,
		FLightCamsCollisionState& State, AActor& Target, const FVector& Safe, const FVector& BaseRay, TArray<FString>* HitNames)
	{
		FProbeResult Result{ State.BlockedPct, State.BlockedPct, 1.0f };
		const FRotator RayRotation = BaseRay.Rotation();
		const FVector Right = RayRotation.RotateVector(FVector::RightVector);
		const FVector Up = RayRotation.RotateVector(FVector::UpVector);
		const FVector SteerPitchAxis = PitchAxis(BaseRay);
		if (HitNames) HitNames->Init(TEXT("-"), Solver.Probes.Num());
		for (int32 Index = 0; Index < Solver.Probes.Num(); ++Index)
		{
			int32& Remaining = State.FramesUntilTrace[Index];
			if (Remaining > 0 && --Remaining > 0) continue;
			const FLightCamsCollisionProbe& Probe = Solver.Probes[Index];
			const FVector Ray = BaseRay.RotateAngleAxis(Probe.Yaw, Up).RotateAngleAxis(Probe.Pitch, Right);
			const float Pct = SweepFree(Solver, Context, Target, Safe, Ray, Probe.Radius, HitNames ? &(*HitNames)[Index] : nullptr);
			Remaining = Pct < 1.0f ? 0 : Probe.Interval;
			State.ProbeFree[Index] = Pct;
			State.ProbeYawSide[Index] = Side(BaseRay, Ray, FVector::UpVector);
			State.ProbePitchSide[Index] = Side(BaseRay, Ray, SteerPitchAxis);
			if (Pct < 1.0f)
			{
				Result.ThisFrame = FMath::Min(Result.ThisFrame, Pct + (1.0f - Pct) * (1.0f - Probe.WorldWeight));
			}
			if (Index == 0) Result.Hard = Result.ThisFrame; else Result.Soft = Result.ThisFrame;
		}
		return Result;
	}

	// The solver in three blocks, each with its own part of the state: Probes (the rays of this frame), Distance (how
	// far along the ray the camera sits) and Steer (the turn toward free space for the next frame).

	/**
	 * Probes: the previous frame's steering turns the arm before this frame's rays, so they test the pose that is shown.
	 * Steering picks its side only while at zero, where that pose is the unsteered one: turning never changes what chose
	 * it. While turned, one extra main ray along the unsteered pose tells when to go back. False when nothing can be swept.
	 */
	bool RunProbes(const FLightCamsSolver_Collision& Solver, const FLightCamsContext& Context, FLightCamsCollisionState& State,
		FLightCamsPose& InOutPose, bool bLog, FProbePass& Out)
	{
		Out.ViewRotation = InOutPose.Rotation;
		Out.bSteered = State.SteerYaw != 0.0f || State.SteerPitch != 0.0f;
		const FLightCamsPose Unsteered = InOutPose;
		ApplySteer(State, InOutPose);
		if (!BuildRay(Solver, Context, State, InOutPose, Out.Target, Out.Safe, Out.BaseRay))
		{
			// Nothing to sweep from: the unsolved pose, without the steering a solve would have tested.
			InOutPose = Unsteered;
			return false;
		}
		const int32 Num = Solver.Probes.Num();
		if (State.FramesUntilTrace.Num() != Num) State.FramesUntilTrace.Init(0, Num);
		if (State.ProbeFree.Num() != Num)
		{
			State.ProbeFree.Init(1.0f, Num);
			State.ProbeYawSide.Init(0, Num);
			State.ProbePitchSide.Init(0, Num);
		}
		Out.Result = EvaluateProbes(Solver, Context, State, *Out.Target, Out.Safe, Out.BaseRay, bLog ? &Out.HitNames : nullptr);
		Out.UnsteeredHard = Out.Result.Hard;
		if (Out.bSteered)
		{
			AActor* UnsteeredTarget = nullptr;
			FVector UnsteeredSafe, UnsteeredRay;
			Out.UnsteeredHard = BuildRay(Solver, Context, State, Unsteered, UnsteeredTarget, UnsteeredSafe, UnsteeredRay)
				? SweepFree(Solver, Context, *UnsteeredTarget, UnsteeredSafe, UnsteeredRay, Solver.Probes[0].Radius, bLog ? &Out.UnsteeredHit : nullptr)
				: Out.Result.Hard;
		}
		return true;
	}

	/** Distance: the hard main ray snaps in, the soft probes and the way back move by the spring or the timed blends. */
	float MoveDistance(const FLightCamsSolver_Collision& Solver, const FLightCamsContext& Context, FLightCamsCollisionState& State,
		const FProbeResult& Result)
	{
		const float Stiffness = Context.Params ? FMath::Max(Context.Params->Get(TAG_LightCams_Param_CollisionStiffness, 1.0f), 0.0f) : 1.0f;
		const double Omega = static_cast<double>(Solver.SpringFrequency) * Stiffness;
		float& Blocked = State.BlockedPct;
		if (Blocked > Result.Hard)
		{
			// The hard main ray always snaps in: the camera never enters the wall.
			Blocked = Result.Hard;
			State.BlockedVelocity = 0.0f;
		}
		else if (Omega > 0.0)
		{
			const float Goal = Blocked < Result.ThisFrame ? Result.ThisFrame : FMath::Min(Blocked, Result.Soft);
			LightCamsSpring::Step(Blocked, State.BlockedVelocity, Goal, Omega, Context.DeltaTime);
			Blocked = FMath::Min(Blocked, Result.Hard);
		}
		else if (Blocked < Result.ThisFrame) Blocked = InterpTo(Blocked, Result.ThisFrame, Solver.BlendOutTime, Context.DeltaTime);
		else if (Blocked > Result.Soft) Blocked = InterpTo(Blocked, Result.Soft, Solver.BlendInTime, Context.DeltaTime);
		Blocked = FMath::Clamp(Blocked, 0.0f, 1.0f);
		return Blocked;
	}

	/**
	 * Steer, the player's part: the turns come from the camera manager's look input. Without one (no manager), a stage
	 * rotation changing faster than LookRate counts as the player turning, which also takes recentering or a blend for
	 * the player. Returns whether the player turns the view this frame.
	 */
	bool TrackLook(const FLightCamsContext& Context, FLightCamsCollisionState& State, const FRotator& ViewRotation)
	{
		const float Dt = Context.DeltaTime;
		bool bLooking = false;
		if (const FLightCamsLookInput* Look = Context.LookInput; Look && Look->bKnown)
		{
			bLooking = Look->TimeSince <= 0.0f;
			State.TimeSinceLook = Look->TimeSince;
			State.LastLookYawSign = Look->LastYawSign;
		}
		else
		{
			const double YawTurn = State.bHaveLastView ? FMath::FindDeltaAngleDegrees(State.LastViewRotation.Yaw, ViewRotation.Yaw) : 0.0;
			const double PitchTurn = State.bHaveLastView ? FMath::FindDeltaAngleDegrees(State.LastViewRotation.Pitch, ViewRotation.Pitch) : 0.0;
			const bool bLookingYaw = FMath::Abs(YawTurn) > LookRate * Dt;
			bLooking = bLookingYaw || FMath::Abs(PitchTurn) > LookRate * Dt;
			if (bLooking)
			{
				State.TimeSinceLook = 0.0f;
				if (bLookingYaw) State.LastLookYawSign = YawTurn > 0.0 ? 1 : -1;
			}
			else if (State.TimeSinceLook < TNumericLimits<float>::Max() - Dt)
			{
				State.TimeSinceLook += Dt;
			}
		}
		State.LastViewRotation = ViewRotation;
		State.bHaveLastView = true;
		return bLooking;
	}

	/** Steer, the camera's part: the side, the growth, the give-up and the return of the turn for the next frame. */
	void UpdateSteer(const FLightCamsSolver_Collision& Solver, const FLightCamsContext& Context, FLightCamsCollisionState& State,
		const FProbePass& Pass, bool bLooking)
	{
		const float Dt = Context.DeltaTime;
		const float UnsteeredHard = Pass.UnsteeredHard;
		const bool bSteerBlocked = Solver.SteerBlockParam.IsValid() && Context.Params && Context.Params->Get(Solver.SteerBlockParam, 0.0f) > 0.5f;
		const bool bRecentLook = State.TimeSinceLook < Solver.SteerInputCooldown;
		State.UnsteeredFreeTime = UnsteeredHard >= 0.99f ? State.UnsteeredFreeTime + Dt : 0.0f;
		// A turn that leaves the view more blocked than no turn (round a column, into the next wall) is undone, and not
		// tried again until the player turns the view or the unsteered ray clears: retrying alone would pump.
		if (bLooking || UnsteeredHard >= 0.99f) State.bSteerGaveUp = false;
		if (Pass.bSteered && Pass.Result.Hard < UnsteeredHard - 0.02f) State.bSteerGaveUp = true;
		// The unsteered ray must be free now; a zero delay alone would return while it is blocked.
		const bool bFreeLongEnough = State.bSteerGaveUp || (UnsteeredHard >= 0.99f && State.UnsteeredFreeTime >= Solver.SteerReturnDelay);
		// Shortly after the player turned the view, a return may only add to that turn (a yaw return turns the view by
		// -SteerYaw): never back to where the player came from.
		const bool bReturnYaw = bSteerBlocked || (bFreeLongEnough
			&& (!bRecentLook || State.LastLookYawSign == -FMath::Sign(State.SteerYaw)));
		const bool bReturnPitch = bSteerBlocked || (bFreeLongEnough && !bRecentLook);
		// Nothing to steer around while the unsteered ray is free, whatever the steered one meets on its way back.
		const float ShownNeed = UnsteeredHard >= 0.99f || State.bSteerGaveUp ? 0.0f : 1.0f - Pass.Result.Hard;
		float YawBias = 0.0f, PitchBias = 0.0f;
		bool bYawOpen = false, bPitchOpen = false;
		const bool bYawSides = SideFreedom(State, State.ProbeYawSide, YawBias, bYawOpen);
		const bool bPitchSides = SideFreedom(State, State.ProbePitchSide, PitchBias, bPitchOpen);
		Steer(State.SteerYaw, State.SteerYawSide, Solver.SteerYawMax, Solver.SteerSpeed, Solver.SteerReturnSpeed, bYawSides, YawBias, ShownNeed, bRecentLook, bReturnYaw, Dt);
		Steer(State.SteerPitch, State.SteerPitchSide, Solver.SteerPitchMax, Solver.SteerSpeed, Solver.SteerReturnSpeed, bPitchSides, PitchBias, ShownNeed, bRecentLook, bReturnPitch, Dt);
	}

	void LogFrame(const FLightCamsSolver_Collision& Solver, const FLightCamsContext& Context, const FLightCamsCollisionState& State,
		const FProbePass& Pass, bool bLooking)
	{
#if !UE_BUILD_SHIPPING
		FString ProbeText;
		for (int32 Index = 0; Index < Solver.Probes.Num(); ++Index)
		{
			ProbeText += FString::Printf(TEXT(" p%d=%.2f(%s)"), Index, State.ProbeFree[Index], *Pass.HitNames[Index]);
		}
		// Probe values are for the shown (steered) pose; unsteered is the extra ray while turned. Steer is for next frame.
		UE_LOG(LogLightCams, Display, TEXT("LightCamsCollision f=%llu dt=%.4f %s view=(%.2f,%.2f) look=%d sinceLook=%.2f steer=(%.2f,%.2f) side=(%d,%d) gaveup=%d unsteered=%.3f(%s) hard=%.3f soft=%.3f blocked=%.3f vel=%.3f dist=%.1f/%.1f freeT=%.2f%s"),
			static_cast<unsigned long long>(GFrameCounter), Context.DeltaTime, *GetNameSafe(Pass.Target), Pass.ViewRotation.Pitch, Pass.ViewRotation.Yaw, bLooking ? 1 : 0,
			FMath::Min(State.TimeSinceLook, 99.0f), State.SteerPitch, State.SteerYaw, State.SteerPitchSide, State.SteerYawSide, State.bSteerGaveUp ? 1 : 0,
			Pass.UnsteeredHard, Pass.UnsteeredHit.IsEmpty() ? TEXT("-") : *Pass.UnsteeredHit, Pass.Result.Hard, Pass.Result.ThisFrame, State.BlockedPct, State.BlockedVelocity,
			Pass.BaseRay.Size() * State.BlockedPct, Pass.BaseRay.Size(), State.UnsteeredFreeTime, *ProbeText);
#endif
	}
}

FLightCamsSolver_Collision::FLightCamsSolver_Collision()
	: SteerBlockParam(TAG_LightCams_Param_Combat)
{
}

FLightCamsValidationResult FLightCamsSolver_Collision::Validate() const
{
	if (!FMath::IsFinite(SpringFrequency) || SpringFrequency < 0.0f || !FMath::IsFinite(SteerYawMax) || SteerYawMax < 0.0f
		|| SteerYawMax > 90.0f || !FMath::IsFinite(SteerPitchMax) || SteerPitchMax < 0.0f || SteerPitchMax > 60.0f
		|| !FMath::IsFinite(SteerSpeed) || SteerSpeed < 0.0f || !FMath::IsFinite(SteerReturnSpeed) || SteerReturnSpeed < 0.0f
		|| !FMath::IsFinite(SteerReturnDelay) || SteerReturnDelay < 0.0f
		|| !FMath::IsFinite(SteerInputCooldown) || SteerInputCooldown < 0.0f)
	{
		return FLightCamsValidationResult::Invalid(TEXT("Collision spring or steering is invalid"));
	}
	if (Model == ELightCamsCollisionModel::Arm) return LightCamsArm::Validate(*this);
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
	FLightCamsCollisionState* Collision = GetState<FLightCamsCollisionState>(State);
	if (!Collision) return;
	Collision->BlockedPct = 1.0f;
	Collision->BlockedVelocity = 0.0f;
	Collision->FramesUntilTrace.Init(0, Probes.Num());
	Collision->ProbeFree.Init(1.0f, Probes.Num());
	Collision->ProbeYawSide.Init(0, Probes.Num());
	Collision->ProbePitchSide.Init(0, Probes.Num());
	Collision->SteerYaw = 0.0f;
	Collision->SteerPitch = 0.0f;
	Collision->SteerYawSide = 0;
	Collision->SteerPitchSide = 0;
	Collision->UnsteeredFreeTime = 0.0f;
	Collision->bSteerGaveUp = false;
	Collision->bHaveLastView = false;
	Collision->TimeSinceLook = TNumericLimits<float>::Max();
	Collision->LastLookYawSign = 0;
	Collision->bWarnedBadInput = false;
	Collision->bWarnedMissingCollision = false;
	Collision->ArmPull = 0.0f;
	Collision->ArmPullSpeed = 0.0f;
	Collision->ArmHold = 0.0f;
	Collision->NextFeeler = 0;
	Collision->LastArmStart = FVector::ZeroVector;
	Collision->LastArmDirection = FVector::ZeroVector;
	if (Model == ELightCamsCollisionModel::Arm)
	{
		// Index 0 stands for the hard cast, 1..FanCount for the feelers: the steering reads them like probe rows.
		Collision->FramesUntilTrace.Reset();
		Collision->ProbeFree.Init(1.0f, FanCount + 1);
		Collision->ProbeYawSide.Init(0, FanCount + 1);
		Collision->ProbePitchSide.Init(0, FanCount + 1);
	}
}

void FLightCamsSolver_Collision::Solve(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const
{
	FLightCamsCollisionState* Collision = GetState<FLightCamsCollisionState>(State);
	if (!Collision || !Context.Sweeper) return;
	if (!FMath::IsFinite(Context.DeltaTime) || !InOutPose.IsFinite())
	{
		LightCamsCollisionPrivate::WarnBadInput(*Collision);
		return;
	}
	if (Model == ELightCamsCollisionModel::Arm)
	{
		LightCamsArm::Solve(*this, Context, *Collision, InOutPose);
		return;
	}
	// The runtime runs a solver only while its rig validates, so a cheap guard on the main ray is all that is left here.
	if (Probes.IsEmpty()) return;
	using namespace LightCamsCollisionPrivate;
	if (Context.DeltaTime <= 0.0f)
	{
		// A zero-time read (paused, or a host asking for the view twice) advances nothing and queries nothing, but it
		// still shows the solved arm: the distance the state holds. The unsolved pose put the camera in the wall and
		// became the frame's cached view. The steering of the last frame is kept too, as a real frame would show it.
		const FLightCamsPose Unsteered = InOutPose;
		ApplySteer(*Collision, InOutPose);
		InOutPose = FLightCamsPose::Blend(Unsteered, InOutPose, FMath::Clamp(Context.SolverWeight, 0.0f, 1.0f));
		AActor* Target = nullptr;
		FVector Safe, Ray;
		if (BuildRay(*this, Context, *Collision, InOutPose, Target, Safe, Ray))
		{
			InOutPose.Location = Safe + Ray * Collision->BlockedPct;
		}
		else
		{
			InOutPose = Unsteered;
		}
		return;
	}
	const bool bLog = LightCamsDiagnostics::IsCollisionLogEnabled();
	const FLightCamsPose Unsolved = InOutPose;
	FProbePass Pass;
	if (!RunProbes(*this, Context, *Collision, InOutPose, bLog, Pass)) return;
	InOutPose.Location = Pass.Safe + Pass.BaseRay * MoveDistance(*this, Context, *Collision, Pass.Result);
	const bool bLooking = TrackLook(Context, *Collision, Pass.ViewRotation);
	UpdateSteer(*this, Context, *Collision, Pass, bLooking);
	if (bLog) LogFrame(*this, Context, *Collision, Pass, bLooking);
	const float Weight = FMath::Clamp(Context.SolverWeight, 0.0f, 1.0f);
	if (Weight < 1.0f)
	{
		// A blend with a camera placed in the level: steering and the soft distance by the share, then the hard main
		// ray of the pose actually shown, whole.
		InOutPose = FLightCamsPose::Blend(Unsolved, InOutPose, Weight);
		AActor* Target = nullptr;
		FVector Safe, Ray;
		if (BuildRay(*this, Context, *Collision, InOutPose, Target, Safe, Ray))
		{
			InOutPose.Location = Safe + Ray * SweepFree(*this, Context, *Target, Safe, Ray, Probes[0].Radius, nullptr);
		}
	}
}
