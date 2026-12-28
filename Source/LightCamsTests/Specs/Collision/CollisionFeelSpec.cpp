// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "GameFramework/Character.h"
#include "LightCamsStages.h"
#include "Support/LightCamsStageFixture.h"
#include "Support/LightCamsTestHelpers.h"

namespace FLightCamsCollisionFeelSpecPrivate
{
	constexpr float Step = 1.0f / 60.0f;

	/** Blocks every ray its predicate blocks, halfway along. */
	class FDirectionalSweeper final : public ILightCamsSweeper
	{
	public:
		TFunction<bool(const FVector&)> Blocks = [](const FVector&) { return false; };

		virtual bool Sweep(const FLightCamsSweepRequest& Request, FLightCamsSweepHit& OutHit) override
		{
			if (!Blocks((Request.End - Request.Start).GetSafeNormal())) return false;
			OutHit.Time = 0.5f;
			OutHit.Location = FMath::Lerp(Request.Start, Request.End, 0.5f);
			return true;
		}
	};

	/** A wall everywhere except a gap that opens toward +Y past about 14 degrees off straight back. */
	bool WallWithGapToTheSide(const FVector& Direction) { return Direction.Y < 0.25; }

	FLightCamsSolver_Collision SteeringSolver()
	{
		FLightCamsSolver_Collision Solver;
		Solver.Probes.AddDefaulted();
		for (const float Yaw : { 20.0f, -20.0f })
		{
			FLightCamsCollisionProbe& Probe = Solver.Probes.AddDefaulted_GetRef();
			Probe.Yaw = Yaw;
			Probe.WorldWeight = 0.5f;
			Probe.Interval = 1;
		}
		Solver.SteerYawMax = 25.0f;
		Solver.SteerSpeed = 60.0f;
		return Solver;
	}

	struct FFixture
	{
		LightCamsTest::FStageFixture Stage;
		FDirectionalSweeper Sweeper;
		FLightCamsParams Params;
		FLightCamsCollisionState State;
		FLightCamsSolver_Collision Solver;

		explicit FFixture(const FLightCamsSolver_Collision& InSolver) : Solver(InSolver)
		{
			Stage.Context.Sweeper = &Sweeper;
			Stage.Context.Params = &Params;
			Stage.Context.DeltaTime = Step;
			Solver.Reset(&State);
		}

		/** The pose the stages would make every frame: 400 cm straight behind the pivot, looking forward. */
		FLightCamsPose Solve()
		{
			FLightCamsPose Pose;
			Pose.Pivot = Stage.Character.GetActorLocation();
			Pose.Location = Pose.Pivot - FVector(400.0, 0.0, 0.0);
			Pose.Rotation = FRotator::ZeroRotator;
			Solver.Solve(Stage.Context, &State, Pose);
			return Pose;
		}
	};
}

using namespace FLightCamsCollisionFeelSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsCollisionFeelSpec, "LightCams.Collision.Feel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(SteeringTurnsArmAndViewTowardTheFreeSideAndHolds)
	{
		FFixture Fixture(SteeringSolver());
		Fixture.Sweeper.Blocks = &WallWithGapToTheSide;
		FLightCamsPose Pose;
		for (int32 Frame = 0; Frame < 120; ++Frame) { Pose = Fixture.Solve(); }
		const FVector Arm = (Pose.Location - Pose.Pivot).GetSafeNormal();
		ASSERT_THAT(IsTrue(Arm.Y > 0.2 && Arm.Y < 0.45, *FString::Printf(TEXT("arm %s, steer %.1f"), *Arm.ToString(), Fixture.State.SteerYaw)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(FMath::Abs(Fixture.State.SteerYaw), 14.5f, 3.0f)));
		// The view keeps looking at the target from the steered spot.
		ASSERT_THAT(IsTrue(FVector::DotProduct(Pose.Rotation.Vector(), -Arm) > 0.99));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Pose.Location.Z, Pose.Pivot.Z, 1.0)));
	}

	TEST_METHOD(ZeroDeltaReadKeepsTheSteering)
	{
		FFixture Fixture(SteeringSolver());
		Fixture.Sweeper.Blocks = &WallWithGapToTheSide;
		FLightCamsPose Steered;
		for (int32 Frame = 0; Frame < 120; ++Frame) { Steered = Fixture.Solve(); }
		ASSERT_THAT(IsTrue(Fixture.State.SteerYaw != 0.0f));
		Fixture.Stage.Context.DeltaTime = 0.0f;
		const FLightCamsPose Paused = Fixture.Solve();
		ASSERT_THAT(IsTrue(Paused.Location.Equals(Steered.Location, 1.0), *FString::Printf(TEXT("%s vs %s"), *Paused.Location.ToString(), *Steered.Location.ToString())));
		ASSERT_THAT(IsTrue(Paused.Rotation.Equals(Steered.Rotation, 0.1f)));
	}

	TEST_METHOD(SteeringIsOffByDefaultAndInCombat)
	{
		FLightCamsSolver_Collision Plain = SteeringSolver();
		Plain.SteerYawMax = 0.0f;
		FFixture Off(Plain);
		Off.Sweeper.Blocks = &WallWithGapToTheSide;
		for (int32 Frame = 0; Frame < 60; ++Frame) { ASSERT_THAT(IsTrue(Off.Solve().Rotation.IsZero())); }

		FFixture Combat(SteeringSolver());
		Combat.Sweeper.Blocks = &WallWithGapToTheSide;
		for (int32 Frame = 0; Frame < 30; ++Frame) { Combat.Solve(); }
		ASSERT_THAT(IsTrue(FMath::Abs(Combat.State.SteerYaw) > 5.0f));
		Combat.Params.Set(TAG_LightCams_Param_Combat, 1.0f);
		for (int32 Frame = 0; Frame < 120; ++Frame) { Combat.Solve(); }
		ASSERT_THAT(IsTrue(FMath::IsNearlyZero(Combat.State.SteerYaw)));
	}

	TEST_METHOD(SpringPullsOutSmoothlyAndTheHardRayStillSnapsIn)
	{
		FLightCamsSolver_Collision Solver;
		Solver.Probes.AddDefaulted();
		Solver.SpringFrequency = 12.0f;
		FFixture Fixture(Solver);
		Fixture.Sweeper.Blocks = [](const FVector&) { return true; };
		Fixture.Solve();
		const float Blocked = Fixture.State.BlockedPct;
		ASSERT_THAT(IsTrue(Blocked < 0.6f));
		Fixture.Sweeper.Blocks = [](const FVector&) { return false; };
		float Previous = Blocked;
		float AfterOne = 0.0f;
		for (int32 Frame = 0; Frame < 60; ++Frame)
		{
			Fixture.Solve();
			ASSERT_THAT(IsTrue(Fixture.State.BlockedPct >= Previous - 1.0e-5f && Fixture.State.BlockedPct <= 1.0f));
			if (Frame == 0) AfterOne = Fixture.State.BlockedPct;
			Previous = Fixture.State.BlockedPct;
		}
		ASSERT_THAT(IsTrue(AfterOne - Blocked < 0.1f));
		ASSERT_THAT(IsTrue(Previous > 0.99f));
		Fixture.Sweeper.Blocks = [](const FVector&) { return true; };
		Fixture.Solve();
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.State.BlockedPct, Blocked, 0.01f)));
	}

	TEST_METHOD(StiffnessParameterSpeedsTheSpringUp)
	{
		FLightCamsSolver_Collision Solver;
		Solver.Probes.AddDefaulted();
		Solver.SpringFrequency = 6.0f;
		float Reached[2] = {};
		for (int32 Run = 0; Run < 2; ++Run)
		{
			FFixture Fixture(Solver);
			if (Run == 1) Fixture.Params.Set(TAG_LightCams_Param_CollisionStiffness, 3.0f);
			Fixture.Sweeper.Blocks = [](const FVector&) { return true; };
			Fixture.Solve();
			Fixture.Sweeper.Blocks = [](const FVector&) { return false; };
			for (int32 Frame = 0; Frame < 10; ++Frame) { Fixture.Solve(); }
			Reached[Run] = Fixture.State.BlockedPct;
		}
		ASSERT_THAT(IsTrue(Reached[1] > Reached[0] + 0.1f));
	}

	TEST_METHOD(SpringAndSteeringValuesAreValidated)
	{
		FLightCamsSolver_Collision Solver = SteeringSolver();
		ASSERT_THAT(IsTrue(Solver.Validate().bValid));
		Solver.SpringFrequency = -1.0f;
		ASSERT_THAT(IsFalse(Solver.Validate().bValid));
		Solver.SpringFrequency = 0.0f;
		Solver.SteerYawMax = 120.0f;
		ASSERT_THAT(IsFalse(Solver.Validate().bValid));
		Solver.SteerYawMax = 25.0f;
		Solver.SteerReturnDelay = -1.0f;
		ASSERT_THAT(IsFalse(Solver.Validate().bValid));
		Solver.SteerReturnDelay = 0.25f;
		Solver.SteerInputCooldown = -1.0f;
		ASSERT_THAT(IsFalse(Solver.Validate().bValid));
	}

	TEST_METHOD(SteeringKeepsStillWhileThePlayerTurnsAndGoesBackOnceFree)
	{
		FFixture Fixture(SteeringSolver());
		Fixture.Sweeper.Blocks = &WallWithGapToTheSide;
		for (int32 Frame = 0; Frame < 60; ++Frame) { Fixture.Solve(); }
		const float Steered = Fixture.State.SteerYaw;
		ASSERT_THAT(IsTrue(FMath::Abs(Steered) > 5.0f));
		// The player turns the view: the turn holds, whatever the probes see.
		for (int32 Frame = 0; Frame < 30; ++Frame)
		{
			FLightCamsPose Pose;
			Pose.Pivot = Fixture.Stage.Character.GetActorLocation();
			Pose.Rotation = FRotator(0.0, Frame * 0.5, 0.0);
			Pose.Location = Pose.Pivot - Pose.Rotation.Vector() * 400.0;
			Fixture.Solver.Solve(Fixture.Stage.Context, &Fixture.State, Pose);
		}
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.State.SteerYaw, Steered, 0.01f)));
		// Free space: nothing happens before the return delay, then it eases back to zero.
		Fixture.Sweeper.Blocks = [](const FVector&) { return false; };
		const int32 DelayFrames = FMath::FloorToInt(Fixture.Solver.SteerReturnDelay / Step) - 1;
		for (int32 Frame = 0; Frame < DelayFrames; ++Frame) { Fixture.Solve(); }
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.State.SteerYaw, Steered, 0.01f)));
		// A return that would turn the view back against the last turn also waits out the input cooldown.
		for (int32 Frame = 0; Frame < 240; ++Frame) { Fixture.Solve(); }
		ASSERT_THAT(IsTrue(Fixture.State.SteerYaw == 0.0f && Fixture.State.SteerYawSide == 0));
	}

	TEST_METHOD(SteeringWaitsForTheInputCooldownBeforeTurning)
	{
		FFixture Fixture(SteeringSolver());
		Fixture.Sweeper.Blocks = &WallWithGapToTheSide;
		// The player has just turned the view: steering keeps still for the cooldown, then turns.
		Fixture.State.TimeSinceLook = 0.0f;
		const int32 CooldownFrames = FMath::FloorToInt(Fixture.Solver.SteerInputCooldown / Step) - 1;
		for (int32 Frame = 0; Frame < CooldownFrames; ++Frame) { Fixture.Solve(); }
		ASSERT_THAT(IsTrue(Fixture.State.SteerYaw == 0.0f));
		for (int32 Frame = 0; Frame < 30; ++Frame) { Fixture.Solve(); }
		ASSERT_THAT(IsTrue(FMath::Abs(Fixture.State.SteerYaw) > 5.0f));
	}
};

#endif
