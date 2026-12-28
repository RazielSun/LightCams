// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "GameFramework/Character.h"
#include "LightCamsStages.h"
#include "Support/LightCamsBoxSweeper.h"
#include "Support/LightCamsStageFixture.h"

namespace FLightCamsArmCollisionSpecPrivate
{
	/** The box sweeper, counting its queries. */
	class FCountingSweeper final : public ILightCamsSweeper
	{
	public:
		LightCamsTest::FBoxSweeper Boxes;
		int32 Queries = 0;

		virtual bool Sweep(const FLightCamsSweepRequest& Request, FLightCamsSweepHit& OutHit) override
		{
			++Queries;
			return Boxes.Sweep(Request, OutHit);
		}
	};

	/** A cover shooter's arm numbers, without steering unless a test turns it on. */
	FLightCamsSolver_Collision ArmSolver(int32 FanCount = 6)
	{
		FLightCamsSolver_Collision Solver;
		Solver.Model = ELightCamsCollisionModel::Arm;
		Solver.CastRadius = 14.0f;
		Solver.FanAngle = 20.0f;
		Solver.FanCount = FanCount;
		Solver.FeelerHorizon = 0.4f;
		Solver.HalfLifeIn = 0.08f;
		Solver.HalfLifeOut = 0.25f;
		Solver.ReleaseHold = 0.2f;
		return Solver;
	}

	struct FFixture
	{
		LightCamsTest::FStageFixture Stage;
		FCountingSweeper Sweeper;
		FLightCamsParams Params;
		FLightCamsCollisionState State;
		FLightCamsSolver_Collision Solver;
		float Arm = 300.0f;
		/** The pivot's offset from the standing eyes, cm (a shoulder pivot pokes out of the body). */
		FVector PivotOffset = FVector::ZeroVector;

		explicit FFixture(const FLightCamsSolver_Collision& InSolver, float Step = 1.0f / 60.0f) : Solver(InSolver)
		{
			Stage.Context.Sweeper = &Sweeper;
			Stage.Context.Params = &Params;
			Stage.Context.DeltaTime = Step;
			Solver.Reset(&State);
		}

		FVector Center() const { return Stage.Character.GetActorLocation(); }
		FVector Pivot() const { return Center() + FVector(0.0, 0.0, Stage.Default().BaseEyeHeight) + PivotOffset; }

		/** The orbit at Yaw: Arm behind the pivot, level view. */
		FLightCamsPose Solve(float Yaw)
		{
			const FRotator View(0.0, Yaw, 0.0);
			FLightCamsPose Pose;
			Pose.Pivot = Pivot();
			Pose.Location = Pose.Pivot - View.Vector() * Arm;
			Pose.Rotation = View;
			Solver.Solve(Stage.Context, &State, Pose);
			return Pose;
		}

		/** The shown arm, from where the cast started. */
		double Shown(const FLightCamsPose& Pose) const { return FVector::Dist(Pose.Location, State.LastArmStart); }

		/** Whether a sphere a little smaller than the cast's at Camera overlaps a box: the picture would show inside. */
		bool Inside(const FVector& Camera)
		{
			FLightCamsSweepHit Hit;
			const FLightCamsSweepRequest Request{ Camera, Camera + FVector(0.01, 0.0, 0.0), Solver.CastRadius - 0.5f, nullptr, false };
			return Sweeper.Boxes.Sweep(Request, Hit) && Hit.Time <= 0.0f;
		}

		void Box(double X0, double Y0, double X1, double Y1)
		{
			const FVector2D C(Center());
			Sweeper.Boxes.Boxes.Add(FBox2D(C + FVector2D(X0, Y0), C + FVector2D(X1, Y1)));
		}
	};

	/** Sign changes of the arm's rate in Lengths, ignoring rates under 1 cm/s. */
	int32 RateFlips(const TArray<double>& Lengths, double Step)
	{
		int32 Flips = 0, Last = 0;
		for (int32 Index = 1; Index < Lengths.Num(); ++Index)
		{
			const double Rate = (Lengths[Index] - Lengths[Index - 1]) / Step;
			const int32 Sign = FMath::Abs(Rate) > 1.0 ? (Rate > 0.0 ? 1 : -1) : 0;
			if (Sign != 0 && Last != 0 && Sign != Last) ++Flips;
			if (Sign != 0) Last = Sign;
		}
		return Flips;
	}
}

using namespace FLightCamsArmCollisionSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsArmCollisionSpec, "LightCams.Collision.Arm",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(TheCameraNeverShowsTheInsideOfAWallTurningOrWalking)
	{
		struct FScene { const TCHAR* Name; TArray<FVector4> Boxes; };
		const FScene Scenes[] = {
			{ TEXT("wall 150"), { FVector4(-3000, -600, 3000, -150) } },
			{ TEXT("pillar 40 at 200"), { FVector4(-220, -20, -180, 20) } },
			{ TEXT("doorway 120 at 150"), { FVector4(-170, -3000, -150, -60), FVector4(-170, 60, -150, 3000) } },
			{ TEXT("inner corner"), { FVector4(-3000, -400, 3000, -50), FVector4(-400, -3000, -50, 3000) } },
		};
		for (const FScene& Scene : Scenes)
		{
			FFixture Fixture(ArmSolver());
			for (const FVector4& B : Scene.Boxes) { Fixture.Box(B.X, B.Y, B.Z, B.W); }
			const FVector Start = Fixture.Center();
			for (int32 Frame = 0; Frame < 360; ++Frame)
			{
				// The body stays clear of every wall (capsule radius 34, nearest wall 50 cm off).
				Fixture.Stage.Character.SetActorLocation(Start + FVector(FMath::Sin(Frame * 0.03) * 12.0, 0.0, 0.0));
				const FLightCamsPose Pose = Fixture.Solve(Frame * 3.0f);
				ASSERT_THAT(IsFalse(Fixture.Inside(Pose.Location), *FString::Printf(TEXT("%s frame %d: camera inside geometry"), Scene.Name, Frame)));
			}
		}
	}

	TEST_METHOD(AnObstacleTurningInMovesTheArmBeforeTheHardCastMeetsIt)
	{
		int32 FirstPull[2] = { -1, -1 };
		int32 FirstHard[2] = { -1, -1 };
		for (int32 Run = 0; Run < 2; ++Run)
		{
			FFixture Fixture(ArmSolver(Run == 0 ? 6 : 0));
			// A pillar behind the view at yaw -60: the view turns left, so the arm swings onto it.
			const FVector2D At = FVector2D(-FRotator(0.0, -60.0, 0.0).Vector()) * 200.0;
			Fixture.Box(At.X - 20.0, At.Y - 20.0, At.X + 20.0, At.Y + 20.0);
			for (int32 Frame = 0; Frame < 120; ++Frame)
			{
				Fixture.Solve(-Frame * 1.0f);
				if (FirstPull[Run] < 0 && Fixture.State.ArmPull > 0.5f) FirstPull[Run] = Frame;
				if (FirstHard[Run] < 0 && Fixture.State.ProbeFree[0] < 1.0f) FirstHard[Run] = Frame;
			}
		}
		ASSERT_THAT(IsTrue(FirstHard[0] > 0 && FirstPull[0] >= 0 && FirstPull[0] < FirstHard[0], *FString::Printf(
			TEXT("with feelers the arm moves at frame %d, the hard cast meets the pillar at %d"), FirstPull[0], FirstHard[0])));
		ASSERT_THAT(IsTrue(FirstPull[1] == FirstHard[1], *FString::Printf(
			TEXT("without feelers the arm moves at the hard hit: %d vs %d"), FirstPull[1], FirstHard[1])));
	}

	TEST_METHOD(StandingOrWalkingBesideAWallCostsNothing)
	{
		FFixture Fixture(ArmSolver());
		// A wall 45 cm to the side, along the arm: every left feeler finds it, the arm never comes near it.
		Fixture.Box(-3000.0, -600.0, 3000.0, -45.0);
		const FVector Start = Fixture.Center();
		for (int32 Frame = 0; Frame < 180; ++Frame)
		{
			Fixture.Stage.Character.SetActorLocation(Start + FVector(Frame * 3.0, 0.0, 0.0));
			const FLightCamsPose Pose = Fixture.Solve(0.0f);
			ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Shown(Pose), Fixture.Arm, 0.01), *FString::Printf(
				TEXT("frame %d: arm %.2f of %.0f"), Frame, Fixture.Shown(Pose), Fixture.Arm)));
		}
		ASSERT_THAT(IsTrue(Fixture.State.ProbeFree.ContainsByPredicate([](float Free) { return Free < 1.0f; }), TEXT("a feeler saw the wall")));
	}

	TEST_METHOD(TheArmClampsAtOnceThenWaitsAndLetsOutSlowerThanItCameIn)
	{
		constexpr float Step = 1.0f / 120.0f;
		FFixture Fixture(ArmSolver(0), Step);
		for (int32 Frame = 0; Frame < 30; ++Frame) { Fixture.Solve(0.0f); }
		// A wall appears 150 cm behind the pivot: the arm is there on the same frame.
		Fixture.Box(-160.0, -3000.0, -150.0, 3000.0);
		const double Blocked = Fixture.Shown(Fixture.Solve(0.0f));
		ASSERT_THAT(IsTrue(Blocked < 150.0 - 14.0 && Blocked > 120.0, *FString::Printf(TEXT("clamped arm %.1f"), Blocked)));
		for (int32 Frame = 0; Frame < 60; ++Frame) { Fixture.Solve(0.0f); }
		Fixture.Sweeper.Boxes.Boxes.Reset();
		const double Half = (Blocked + Fixture.Arm) * 0.5;
		int32 Moved = -1, HalfWay = -1;
		for (int32 Frame = 1; Frame <= 240 && HalfWay < 0; ++Frame)
		{
			const double Shown = Fixture.Shown(Fixture.Solve(0.0f));
			if (Moved < 0 && Shown > Blocked + 0.01) Moved = Frame;
			if (HalfWay < 0 && Shown >= Half) HalfWay = Frame;
		}
		const double HoldSeconds = (Moved - 1) * Step;
		const double OutSeconds = (HalfWay - Moved + 1) * Step;
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(HoldSeconds, Fixture.Solver.ReleaseHold, 2.0 * Step), *FString::Printf(
			TEXT("held %.3f s, hold is %.2f"), HoldSeconds, Fixture.Solver.ReleaseHold)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(OutSeconds, Fixture.Solver.HalfLifeOut, 2.0 * Step), *FString::Printf(
			TEXT("half way out in %.3f s, half-life %.2f"), OutSeconds, Fixture.Solver.HalfLifeOut)));
	}

	TEST_METHOD(APillarPassChangesTheArmRateDirectionAtMostOnce)
	{
		for (const float Offset : { -30.0f, 0.0f, 30.0f })
		{
			FFixture Fixture(ArmSolver());
			Fixture.Box(-220.0, Offset - 20.0, -180.0, Offset + 20.0);
			TArray<double> Lengths;
			for (int32 Frame = 0; Frame < 240; ++Frame) { Lengths.Add(Fixture.Shown(Fixture.Solve(-60.0f + Frame * 0.5f))); }
			const int32 Flips = RateFlips(Lengths, 1.0 / 60.0);
			ASSERT_THAT(IsTrue(Flips <= 1, *FString::Printf(TEXT("pillar off %.0f: %d rate flips"), Offset, Flips)));
		}
	}

	TEST_METHOD(TheTraceIsTheSameAt30And60And120Hz)
	{
		TArray<double> Samples[3];
		const int32 Rates[3] = { 30, 60, 120 };
		for (int32 Run = 0; Run < 3; ++Run)
		{
			const int32 Rate = Rates[Run];
			FFixture Fixture(ArmSolver(0), 1.0f / Rate);
			Fixture.Box(-3000.0, -600.0, 3000.0, -150.0);
			// The arm turns into the wall at 60 deg/s for 1.5 s and back out for 1.5 s; sampled every 1/30 s.
			for (int32 Frame = 0; Frame <= 3 * Rate; ++Frame)
			{
				const double Time = static_cast<double>(Frame) / Rate;
				const float Yaw = static_cast<float>(Time <= 1.5 ? Time * 60.0 : (3.0 - Time) * 60.0);
				const double Shown = Fixture.Shown(Fixture.Solve(Yaw));
				if (Frame % (Rate / 30) == 0) Samples[Run].Add(Shown);
			}
		}
		double Worst = 0.0;
		for (int32 Index = 0; Index < Samples[0].Num(); ++Index)
		{
			Worst = FMath::Max(Worst, FMath::Abs(Samples[1][Index] - Samples[0][Index]));
			Worst = FMath::Max(Worst, FMath::Abs(Samples[2][Index] - Samples[1][Index]));
		}
		ASSERT_THAT(IsTrue(Worst <= 3.0, *FString::Printf(TEXT("traces differ by up to %.2f cm"), Worst)));
	}

	TEST_METHOD(AFrameCostsTheHardCastAndOneFeelerPlusTheFirstLegForAPivotOutOfTheBody)
	{
		FFixture Fixture(ArmSolver());
		Fixture.Box(-3000.0, -600.0, 3000.0, -150.0);
		for (int32 Frame = 0; Frame < 20; ++Frame)
		{
			Fixture.Sweeper.Queries = 0;
			Fixture.Solve(Frame * 2.0f);
			ASSERT_THAT(AreEqual(2, Fixture.Sweeper.Queries));
		}
		Fixture.PivotOffset = FVector(0.0, 50.0, 0.0);
		for (int32 Frame = 0; Frame < 20; ++Frame)
		{
			Fixture.Sweeper.Queries = 0;
			Fixture.Solve(Frame * 2.0f);
			ASSERT_THAT(AreEqual(3, Fixture.Sweeper.Queries));
		}
	}

	TEST_METHOD(HuggingAWallTheCastStartsInFreeSpaceAndTheArmStaysLong)
	{
		FFixture Fixture(ArmSolver());
		const double Radius = Fixture.Stage.Character.GetCapsuleComponent()->GetScaledCapsuleRadius();
		// A wall touching the capsule's right side and a shoulder pivot poking 30 cm into it; the camera sits behind and a
		// little left, clear of the wall.
		Fixture.Box(-3000.0, Radius, 3000.0, Radius + 400.0);
		Fixture.PivotOffset = FVector(0.0, 30.0, 0.0);
		for (int32 Frame = 0; Frame < 30; ++Frame)
		{
			const FLightCamsPose Pose = Fixture.Solve(10.0f);
			ASSERT_THAT(IsFalse(Fixture.Inside(Fixture.State.LastArmStart), TEXT("the cast starts inside the wall")));
			const double Authored = FVector::Dist(Fixture.Pivot() - Pose.Rotation.Vector() * Fixture.Arm, Fixture.State.LastArmStart);
			ASSERT_THAT(IsTrue(Fixture.Shown(Pose) >= 0.99 * Authored, *FString::Printf(
				TEXT("frame %d: arm %.1f of %.1f"), Frame, Fixture.Shown(Pose), Authored)));
		}
	}

	TEST_METHOD(AZeroTimeReadShowsTheHeldArmAndQueriesNothing)
	{
		FFixture Fixture(ArmSolver());
		Fixture.Box(-160.0, -3000.0, -150.0, 3000.0);
		const double Solved = Fixture.Shown(Fixture.Solve(0.0f));
		Fixture.Stage.Context.DeltaTime = 0.0f;
		Fixture.Sweeper.Queries = 0;
		const FLightCamsPose Held = Fixture.Solve(0.0f);
		ASSERT_THAT(AreEqual(0, Fixture.Sweeper.Queries));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(FVector::Dist(Held.Location, Fixture.Pivot()), Solved, 0.01)));
	}

	TEST_METHOD(AZeroCastRadiusTakesTheNearPlanesHalfDiagonal)
	{
		FLightCamsSolver_Collision Solver = ArmSolver();
		Solver.CastRadius = 0.0f;
		ASSERT_THAT(IsTrue(Solver.Validate().bValid));
		Solver.FanAngle = 0.0f;
		ASSERT_THAT(IsFalse(Solver.Validate().bValid));
		Solver = ArmSolver();
		Solver.CastRadius = 0.0f;
		FFixture Fixture(Solver);
		// At 90 degrees the near plane's half width equals its distance; its half diagonal at 16:9 is 1.147 times that.
		const float Expected = GNearClippingPlane * FMath::Sqrt(1.0f + FMath::Square(9.0f / 16.0f));
		Fixture.Box(-3000.0, -600.0, 3000.0, -100.0);
		Fixture.Box(-3000.0, 100.0, 3000.0, 600.0);
		const FVector Hit = Fixture.Solve(90.0f).Location;
		// Looking along +Y the camera sits at -Y: the wall at y = -100 stops it at its radius plus the push-out.
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Center().Y - Hit.Y, 100.0 - Expected - Fixture.Solver.PushOutDistance, 0.05), *FString::Printf(
			TEXT("stopped %.2f cm before the wall, radius %.2f"), 100.0 - (Fixture.Center().Y - Hit.Y), Expected)));
	}
};

#endif
