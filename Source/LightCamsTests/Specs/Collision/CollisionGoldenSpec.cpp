// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "LightCamsLog.h"
#include "LightCamsSolverCollision.h"
#include "Support/LightCamsStageFixture.h"
#include "Support/LightCamsTestHelpers.h"

namespace FLightCamsCollisionGoldenSpecPrivate
{
	constexpr float Step = 1.0f / 60.0f;

	/** A wall behind the target whose gap opens to +Y, and a pillar to -Y past 40 degrees: both sides and both ends. */
	class FSceneSweeper final : public ILightCamsSweeper
	{
	public:
		virtual bool Sweep(const FLightCamsSweepRequest& Request, FLightCamsSweepHit& OutHit) override
		{
			const FVector Direction = (Request.End - Request.Start).GetSafeNormal();
			const bool bWall = Direction.Y < 0.2 && Direction.X < 0.0;
			const bool bPillar = Direction.Y < -0.64;
			if (!bWall && !bPillar) return false;
			OutHit.Time = bPillar ? 0.3f : 0.55f;
			OutHit.Location = FMath::Lerp(Request.Start, Request.End, OutHit.Time);
			return true;
		}
	};

	/** The pinned pass of the solver through a fixed script of turns, pauses, look input and combat. */
	double RunScript(float& OutMaxSteer)
	{
		LightCamsTest::FStageFixture Stage;
		FSceneSweeper Sweeper;
		FLightCamsParams Params;
		FLightCamsLookInput Look;
		Look.bKnown = true;
		FLightCamsSolver_Collision Solver;
		Solver.Probes.AddDefaulted();
		for (const float Yaw : { 20.0f, -20.0f })
		{
			FLightCamsCollisionProbe& Probe = Solver.Probes.AddDefaulted_GetRef();
			Probe.Yaw = Yaw;
			Probe.WorldWeight = 0.5f;
			Probe.Interval = 2;
		}
		FLightCamsCollisionProbe& Up = Solver.Probes.AddDefaulted_GetRef();
		Up.Pitch = 15.0f;
		Up.WorldWeight = 0.3f;
		Up.Interval = 3;
		Solver.SteerYawMax = 25.0f;
		Solver.SteerPitchMax = 10.0f;
		Solver.SpringFrequency = 9.0f;
		FLightCamsCollisionState State;
		Solver.Reset(&State);
		Stage.Context.Sweeper = &Sweeper;
		Stage.Context.Params = &Params;
		Stage.Context.DeltaTime = Step;
		double Sum = 0.0;
		OutMaxSteer = 0.0f;
		double Yaw = 0.0;
		for (int32 Frame = 0; Frame < 600; ++Frame)
		{
			// 0-2 s still at the wall, 2-3 s the player turns left, 3-5 s the camera turns right on its own (no input),
			// 5-6 s no manager (guessed input), 6-8 s combat, 8-10 s free again and still.
			double Turn = 0.0;
			Look.bKnown = Frame < 300 || Frame >= 360;
			if (Frame >= 120 && Frame < 180) { Turn = -0.6; Look.TimeSince = 0.0f; Look.LastYawSign = -1; }
			else if (Look.TimeSince < 1.0e6f) { Look.TimeSince += Step; }
			if (Frame >= 180 && Frame < 300) Turn = 0.4;
			if (Frame >= 300 && Frame < 360) Turn = 0.2;
			Params.Set(TAG_LightCams_Param_Combat, Frame >= 360 && Frame < 480 ? 1.0f : 0.0f);
			Stage.Context.LookInput = Look.bKnown ? &Look : nullptr;
			Yaw += Turn;
			FLightCamsPose Pose;
			Pose.Pivot = Stage.Character.GetActorLocation();
			Pose.Rotation = FRotator(-10.0, Yaw, 0.0);
			Pose.Location = Pose.Pivot - Pose.Rotation.Vector() * 400.0;
			Solver.Solve(Stage.Context, &State, Pose);
			Sum += (Pose.Location - Pose.Pivot).Size() * 1.0e-3 + Pose.Rotation.Yaw * 1.0e-2 + Pose.Rotation.Pitch * 1.0e-2
				+ State.SteerYaw + State.SteerPitch + State.BlockedPct;
			OutMaxSteer = FMath::Max(OutMaxSteer, FMath::Max(FMath::Abs(State.SteerYaw), FMath::Abs(State.SteerPitch)));
		}
		return Sum;
	}
}

using namespace FLightCamsCollisionGoldenSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsCollisionGoldenSpec, "LightCams.Collision.Golden",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(TheScriptedPassStaysWhatItWas)
	{
		float MaxSteer = 0.0f;
		const double Sum = RunScript(MaxSteer);
		UE_LOG(LogLightCams, Display, TEXT("LightCamsGolden %.9f steer %.4f"), Sum, MaxSteer);
		// Recorded from the solver before it was split into probes, distance and steering (0.5.0); refresh only on purpose.
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Sum, -5992.404722901, 1.0e-5), *FString::Printf(TEXT("%.9f"), Sum)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(MaxSteer, 25.0f, 1.0e-3f)));
	}
};

#endif
