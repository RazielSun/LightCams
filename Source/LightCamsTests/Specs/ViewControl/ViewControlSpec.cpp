// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "Components/ActorTestSpawner.h"
#include "LightCamsStages.h"
#include "LightCamsViewControl.h"
#include "Support/LightCamsStageFixture.h"
#include "Support/LightCamsTestHelpers.h"

namespace FLightCamsViewControlSpecPrivate
{
	constexpr float Step = 1.0f / 60.0f;

	/** Blocks every ray pointing to -Y of +0.25, halfway along: a wall with a gap to the side. */
	class FGapSweeper final : public ILightCamsSweeper
	{
	public:
		virtual bool Sweep(const FLightCamsSweepRequest& Request, FLightCamsSweepHit& OutHit) override
		{
			if ((Request.End - Request.Start).GetSafeNormal().Y >= 0.25) return false;
			OutHit.Time = 0.5f;
			OutHit.Location = FMath::Lerp(Request.Start, Request.End, 0.5f);
			return true;
		}
	};

	/** A steering collision solver at a wall, fed a pose that turns by YawPerFrame (recentering, attention). */
	struct FSteerFixture
	{
		LightCamsTest::FStageFixture Stage;
		FGapSweeper Sweeper;
		FLightCamsParams Params;
		FLightCamsCollisionState State;
		FLightCamsSolver_Collision Solver;
		FLightCamsLookInput Look;
		double Yaw = 0.0;

		FSteerFixture()
		{
			Solver.Probes.AddDefaulted();
			for (const float ProbeYaw : { 20.0f, -20.0f })
			{
				FLightCamsCollisionProbe& Probe = Solver.Probes.AddDefaulted_GetRef();
				Probe.Yaw = ProbeYaw;
				Probe.WorldWeight = 0.5f;
				Probe.Interval = 1;
			}
			Solver.SteerYawMax = 25.0f;
			Solver.SteerSpeed = 60.0f;
			Stage.Context.Sweeper = &Sweeper;
			Stage.Context.Params = &Params;
			Stage.Context.DeltaTime = Step;
			Stage.Context.LookInput = &Look;
			Look.bKnown = true;
			Solver.Reset(&State);
		}

		void Frame(double YawPerFrame)
		{
			Yaw += YawPerFrame;
			FLightCamsPose Pose;
			Pose.Pivot = Stage.Character.GetActorLocation();
			Pose.Rotation = FRotator(0.0, Yaw, 0.0);
			Pose.Location = Pose.Pivot - Pose.Rotation.Vector() * 400.0;
			Solver.Solve(Stage.Context, &State, Pose);
			if (Look.TimeSince < 1.0e6f) { Look.TimeSince += Step; }
		}
	};
}

using namespace FLightCamsViewControlSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsViewControlSpec, "LightCams.ViewControl",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(SteeringKeepsWorkingWhileTheCameraNotThePlayerTurnsTheView)
	{
		// A view turning 30 deg/s with no look input (recentering): the old guess took it for the player and held still.
		FSteerFixture Fixture;
		for (int32 Frame = 0; Frame < 60; ++Frame) { Fixture.Frame(0.5); }
		ASSERT_THAT(IsTrue(FMath::Abs(Fixture.State.SteerYaw) > 5.0f, *FString::Printf(TEXT("steer %.2f"), Fixture.State.SteerYaw)));
	}

	TEST_METHOD(ThePlayersInputHoldsSteeringStillEvenWithoutAViewTurn)
	{
		FSteerFixture Fixture;
		for (int32 Frame = 0; Frame < 60; ++Frame)
		{
			Fixture.Look.TimeSince = 0.0f;
			Fixture.Look.LastYawSign = 1;
			Fixture.Frame(0.0);
		}
		ASSERT_THAT(IsTrue(Fixture.State.SteerYaw == 0.0f));
		ASSERT_THAT(AreEqual(static_cast<int8>(1), Fixture.State.LastLookYawSign));
	}

	TEST_METHOD(WithoutAManagerTheRotationGuessStillHoldsSteering)
	{
		FSteerFixture Fixture;
		Fixture.Look.bKnown = false;
		for (int32 Frame = 0; Frame < 60; ++Frame) { Fixture.Frame(0.5); }
		// Only the first frame, before the guess has a previous rotation to compare with, steers at all.
		ASSERT_THAT(IsTrue(FMath::Abs(Fixture.State.SteerYaw) < 2.0f, *FString::Printf(TEXT("steer %.2f"), Fixture.State.SteerYaw)));
	}

	TEST_METHOD(OnlyThePlayersDeltaIsRecordedNotWhatRecenteringAdds)
	{
		FLightCamsViewControl Control;
		ULightCamsModeAsset* Mode = LightCamsTest::MakeMode(0.0f);
		Mode->Recenter.bEnabled = true;
		Mode->Recenter.Delay = 0.0f;
		Mode->Recenter.MinSpeed = 0.0f;
		FActorTestSpawner Spawner;
		ALightCamsTestTarget& Target = Spawner.SpawnActor<ALightCamsTestTarget>();
		Target.Velocity = FVector(0.0, 300.0, 0.0);
		FLightCamsViewControl::FInputs Inputs;
		Inputs.TopMode = Mode;
		Inputs.Target = &Target;
		FRotator Delta(0.0, 2.0, 0.0);
		Control.Process(Inputs, 0.1f, FRotator::ZeroRotator, Delta, 10);
		FLightCamsLookInput Look = Control.GetLookInput(10);
		ASSERT_THAT(IsTrue(Look.bKnown && Look.TimeSince == 0.0f && Look.LastYawSign == 1));
		for (uint64 Frame = 11; Frame < 15; ++Frame)
		{
			Delta = FRotator::ZeroRotator;
			ASSERT_THAT(IsTrue(Control.Process(Inputs, 0.1f, FRotator::ZeroRotator, Delta, Frame)));
			ASSERT_THAT(IsTrue(Delta.Yaw > 0.0));
		}
		Look = Control.GetLookInput(14);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Look.TimeSince, 0.4f, 1.0e-4f)));
		// Unknown once no manager has processed the view for more than a frame.
		ASSERT_THAT(IsFalse(Control.GetLookInput(16).bKnown));
	}

	TEST_METHOD(ABlockingTopModeRecordsTheLookButDropsItAndTheModeAboveGetsItBack)
	{
		FLightCamsViewControl Control;
		ULightCamsModeAsset* Placed = LightCamsTest::MakeMode(0.0f);
		Placed->bBlockLook = true;
		FLightCamsViewControl::FInputs Inputs;
		Inputs.TopMode = Placed;
		FRotator Delta(1.0, 2.0, 0.0);
		ASSERT_THAT(IsFalse(Control.Process(Inputs, 0.1f, FRotator::ZeroRotator, Delta, 10)));
		ASSERT_THAT(IsTrue(Delta.IsZero()));
		// The player still looked: what reads the look input (collision steering) sees it.
		const FLightCamsLookInput Look = Control.GetLookInput(10);
		ASSERT_THAT(IsTrue(Look.bKnown && Look.TimeSince == 0.0f && Look.LastYawSign == 1));
		// Aiming pushes an ordinary mode on top: look turns the view again.
		Inputs.TopMode = LightCamsTest::MakeMode(0.0f);
		Delta = FRotator(1.0, 2.0, 0.0);
		Control.Process(Inputs, 0.1f, FRotator::ZeroRotator, Delta, 11);
		ASSERT_THAT(IsTrue(Delta.Equals(FRotator(1.0, 2.0, 0.0))));
	}
};

#endif
