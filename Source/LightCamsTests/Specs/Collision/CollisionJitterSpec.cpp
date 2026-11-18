// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "GameFramework/Character.h"
#include "LightCamsPresets.h"
#include "LightCamsSolverCollision.h"
#include "Support/LightCamsStageFixture.h"

namespace FLightCamsCollisionJitterSpecPrivate
{
	constexpr float Step = 1.0f / 60.0f;

	/** Boxes standing on the XY plane, endless in Z: exact sphere sweeps against their rounded outline. */
	class FBoxSweeper final : public ILightCamsSweeper
	{
	public:
		TArray<FBox2D> Boxes;

		virtual bool Sweep(const FLightCamsSweepRequest& Request, FLightCamsSweepHit& OutHit) override
		{
			const FVector2D Start(Request.Start);
			const FVector2D Delta = FVector2D(Request.End) - Start;
			double Best = TNumericLimits<double>::Max();
			for (const FBox2D& Box : Boxes) { Best = FMath::Min(Best, Hit(Box, Start, Delta, Request.Radius)); }
			if (Best > 1.0) return false;
			OutHit.Time = static_cast<float>(Best);
			OutHit.Location = FMath::Lerp(Request.Start, Request.End, Best);
			return true;
		}

	private:
		/** First time in [0, 1] a circle of Radius moving by Delta from Start touches Box; above 1 when it never does. */
		static double Hit(const FBox2D& Box, const FVector2D& Start, const FVector2D& Delta, double Radius)
		{
			const FVector2D Clamped(FMath::Clamp(Start.X, Box.Min.X, Box.Max.X), FMath::Clamp(Start.Y, Box.Min.Y, Box.Max.Y));
			if (FVector2D::DistSquared(Clamped, Start) <= Radius * Radius) return 0.0;
			double Best = 2.0;
			// The box grown along one axis at a time, then the four corner circles: together its rounded outline.
			for (int32 Axis = 0; Axis < 2; ++Axis)
			{
				FVector2D Min = Box.Min, Max = Box.Max;
				Min[Axis] -= Radius;
				Max[Axis] += Radius;
				Best = FMath::Min(Best, Slab(Min, Max, Start, Delta));
			}
			for (const FVector2D& Corner : { Box.Min, Box.Max, FVector2D(Box.Min.X, Box.Max.Y), FVector2D(Box.Max.X, Box.Min.Y) })
			{
				const FVector2D Offset = Start - Corner;
				const double A = Delta.SizeSquared();
				const double B = 2.0 * FVector2D::DotProduct(Offset, Delta);
				const double C = Offset.SizeSquared() - Radius * Radius;
				const double Disc = B * B - 4.0 * A * C;
				if (A <= 0.0 || Disc < 0.0) continue;
				const double T = (-B - FMath::Sqrt(Disc)) / (2.0 * A);
				if (T >= 0.0 && T <= 1.0) Best = FMath::Min(Best, T);
			}
			return Best;
		}

		static double Slab(const FVector2D& Min, const FVector2D& Max, const FVector2D& Start, const FVector2D& Delta)
		{
			double Enter = 0.0, Leave = 1.0;
			for (int32 Axis = 0; Axis < 2; ++Axis)
			{
				if (FMath::IsNearlyZero(Delta[Axis]))
				{
					if (Start[Axis] < Min[Axis] || Start[Axis] > Max[Axis]) return 2.0;
					continue;
				}
				double A = (Min[Axis] - Start[Axis]) / Delta[Axis];
				double B = (Max[Axis] - Start[Axis]) / Delta[Axis];
				if (A > B) Swap(A, B);
				Enter = FMath::Max(Enter, A);
				Leave = FMath::Min(Leave, B);
				if (Enter > Leave) return 2.0;
			}
			return Enter;
		}
	};

	/** The DA_LC_TP_Rig collision: main ray plus two side probes every other frame, steering 25/10, spring 12. */
	FLightCamsSolver_Collision ThirdPersonSolver()
	{
		ULightCamsRigAsset* Rig = NewObject<ULightCamsRigAsset>();
		LightCamsPresets::Collision(*Rig);
		LightCamsPresets::CollisionFeel(*Rig, 25.0f, 10.0f, 12.0f);
		return Rig->Solvers[0].Get<FLightCamsSolver_Collision>();
	}

	struct FWallScene
	{
		const TCHAR* Name;
		TArray<FBox2D> Boxes;
	};

	struct FRunStats
	{
		/** Camera travel over the settled second while nothing moved, cm. */
		double Travel = 0.0;
		/** Largest single-frame camera jump in that second, cm. */
		double MaxJump = 0.0;
		/** Times the steering changed direction in that second. */
		int32 Reversals = 0;
		float SteerYaw = 0.0f;
		float Blocked = 1.0f;
	};

	struct FTurnStats
	{
		int32 Pops = 0;
		int32 Against = 0;
		int32 Flips = 0;
		/** Resting frames the view moved back against the last input, and by how many degrees in all. */
		int32 PulledBack = 0;
		double PulledBackDegrees = 0.0;
		double MaxAccel = 0.0;
		float AtYaw = 0.0f;
	};

	struct FFixture
	{
		LightCamsTest::FStageFixture Stage;
		FBoxSweeper Sweeper;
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

		FVector Center() const { return Stage.Character.GetActorLocation(); }

		/** The Explore orbit at Yaw: 400 cm behind the eye pivot, dropped to the capsule centre, level view. */
		FLightCamsPose Solve(float Yaw)
		{
			const FRotator View(0.0, Yaw, 0.0);
			FLightCamsPose Pose;
			Pose.Pivot = Center() + FVector(0.0, 0.0, Stage.Default().BaseEyeHeight);
			Pose.Location = Center() - View.Vector() * 400.0;
			Pose.Rotation = View;
			Solver.Solve(Stage.Context, &State, Pose);
			return Pose;
		}

		/** Settles at a fixed yaw for two seconds, then measures one more still second. */
		FRunStats RunStill(float Yaw)
		{
			Solver.Reset(&State);
			for (int32 Frame = 0; Frame < 120; ++Frame) { Solve(Yaw); }
			FRunStats Stats;
			FVector Last = Solve(Yaw).Location;
			float LastSteer = State.SteerYaw;
			int32 LastSign = 0;
			for (int32 Frame = 0; Frame < 60; ++Frame)
			{
				const FVector Location = Solve(Yaw).Location;
				const double Jump = FVector::Dist(Location, Last);
				Stats.Travel += Jump;
				Stats.MaxJump = FMath::Max(Stats.MaxJump, Jump);
				const float SteerDelta = State.SteerYaw - LastSteer;
				const int32 Sign = FMath::Abs(SteerDelta) > 1.0e-4f ? (SteerDelta > 0.0f ? 1 : -1) : 0;
				if (Sign != 0 && LastSign != 0 && Sign != LastSign) ++Stats.Reversals;
				if (Sign != 0) LastSign = Sign;
				Last = Location;
				LastSteer = State.SteerYaw;
			}
			Stats.SteerYaw = State.SteerYaw;
			Stats.Blocked = State.BlockedPct;
			return Stats;
		}

		/**
		 * Turns the input yaw at Rate (deg/s) for Seconds while the character walks at Velocity, and counts what a player
		 * sees as shaking: camera jerks (second difference above 3 cm), frames the view turns against the input, and
		 * flips of the view's turning direction. With Pulse above zero the input turns for Pulse seconds and rests as long,
		 * like a stick nudged in bursts; a view that moves back against the last input while it rests counts as pulled
		 * back. Trace collects one line per frame when given.
		 */
		FTurnStats RunTurn(float FromYaw, float Rate, float Seconds, const FVector& Velocity, TArray<FString>* Trace = nullptr, float Pulse = 0.0f)
		{
			const FVector Start = Center();
			Solver.Reset(&State);
			for (int32 Frame = 0; Frame < 30; ++Frame) { Solve(FromYaw); }
			FTurnStats Stats;
			FVector Prev2 = Solve(FromYaw).Location - Center(), Prev1 = Prev2;
			double LastViewYaw = FromYaw + State.SteerYaw;
			int32 LastSign = 0;
			float Yaw = FromYaw;
			const int32 Frames = FMath::RoundToInt(Seconds / Step);
			int32 LastInputSign = 0;
			for (int32 Frame = 0; Frame < Frames; ++Frame)
			{
				const bool bResting = Pulse > 0.0f && FMath::FloorToInt(Frame * Step / Pulse) % 2 == 1;
				const double Input = bResting ? 0.0 : Rate * Step;
				if (!FMath::IsNearlyZero(Input)) LastInputSign = Input > 0.0 ? 1 : -1;
				Yaw += Input;
				Stage.Character.SetActorLocation(Start + Velocity * (Frame + 1) * Step);
				const FLightCamsPose Pose = Solve(Yaw);
				// The camera relative to the character, so walking itself is no jerk.
				const FVector Local = Pose.Location - Center();
				const double Accel = (Local - 2.0 * Prev1 + Prev2).Size();
				if (Accel > 3.0) ++Stats.Pops;
				if (Accel > Stats.MaxAccel) { Stats.MaxAccel = Accel; Stats.AtYaw = Yaw; }
				const double ViewDelta = FMath::FindDeltaAngleDegrees(LastViewYaw, Pose.Rotation.Yaw);
				if (!FMath::IsNearlyZero(Input) && ViewDelta * FMath::Sign(Input) < -0.05) ++Stats.Against;
				if (bResting && LastInputSign != 0 && ViewDelta * LastInputSign < -0.05)
				{
					++Stats.PulledBack;
					Stats.PulledBackDegrees -= ViewDelta * LastInputSign;
				}
				const int32 Sign = FMath::Abs(ViewDelta - Input) > 0.05 ? (ViewDelta > Input ? 1 : -1) : 0;
				if (Sign != 0 && LastSign != 0 && Sign != LastSign) ++Stats.Flips;
				if (Sign != 0) LastSign = Sign;
				if (Trace)
				{
					Trace->Add(FString::Printf(TEXT("f%4d yaw %7.2f view %7.2f steer %6.2f blocked %.3f dist %6.1f accel %6.2f free %s"),
						Frame, Yaw, Pose.Rotation.Yaw, State.SteerYaw, State.BlockedPct, Local.Size2D(), Accel,
						*FString::JoinBy(State.ProbeFree, TEXT(","), [](float V) { return FString::Printf(TEXT("%.2f"), V); })));
				}
				Prev2 = Prev1;
				Prev1 = Local;
				LastViewYaw = Pose.Rotation.Yaw;
			}
			Stage.Character.SetActorLocation(Start);
			return Stats;
		}
	};

	/**
	 * An uneven curved wall: blocks of Size along an arc of Radius about Center (plan), from From to To degrees every Every degrees,
	 * each pushed out or in by up to Bumps cm in a fixed pattern.
	 */
	TArray<FBox2D> Arc(const FVector2D& Center, double Radius, double From, double To, double Every, double Size, double Bumps)
	{
		TArray<FBox2D> Boxes;
		int32 Index = 0;
		for (double Angle = From; Angle <= To; Angle += Every, ++Index)
		{
			const double Bump = Bumps * FMath::Sin(Index * 2.399);
			const FVector2D At = Center + FVector2D(FMath::Cos(FMath::DegreesToRadians(Angle)), FMath::Sin(FMath::DegreesToRadians(Angle))) * (Radius + Bump);
			Boxes.Add(FBox2D(At - FVector2D(Size * 0.5), At + FVector2D(Size * 0.5)));
		}
		return Boxes;
	}

	/** A wall 100 cm to the side with a 40 cm pilaster every 3 m, for walking past. */
	TArray<FBox2D> Pilasters(const FVector2D& C)
	{
		TArray<FBox2D> Boxes = { FBox2D(C + FVector2D(-3000, -400), C + FVector2D(3000, -100)) };
		for (double X = -1500; X < 3000; X += 300) { Boxes.Add(FBox2D(C + FVector2D(X, -100), C + FVector2D(X + 40, -60))); }
		return Boxes;
	}

	/** Scenes around the character centre C, in plan; the camera circles C in 5 degree steps. */
	TArray<FWallScene> Scenes(const FVector& C3)
	{
		const FVector2D C(C3);
		auto Box = [&C](double X0, double Y0, double X1, double Y1) { return FBox2D(C + FVector2D(X0, Y0), C + FVector2D(X1, Y1)); };
		return {
			{ TEXT("concave arc r150 uneven"), Arc(C, 170.0, 90.0, 270.0, 6.0, 40.0, 10.0) },
			{ TEXT("concave arc r250 uneven"), Arc(C, 270.0, 60.0, 300.0, 5.0, 40.0, 15.0) },
			{ TEXT("convex column r120 at 250"), Arc(C + FVector2D(-250.0, 60.0), 120.0, 0.0, 359.0, 8.0, 30.0, 6.0) },
			{ TEXT("near convex r200 uneven"), Arc(C + FVector2D(0.0, -260.0), 200.0, 0.0, 359.0, 5.0, 30.0, 10.0) },
			{ TEXT("side wall 45"), { Box(-3000, -400, 3000, -45) } },
			{ TEXT("side wall 100"), { Box(-3000, -400, 3000, -100) } },
			{ TEXT("wall 200"), { Box(-3000, -600, 3000, -200) } },
			{ TEXT("outer corner"), { Box(-3000, -3000, -80, -60) } },
			{ TEXT("inner corner"), { Box(-3000, -400, 3000, -50), Box(-400, -3000, -50, 3000) } },
			{ TEXT("pillar 40 at 200"), { Box(-220, -20, -180, 20) } },
			{ TEXT("pillar 40 at 200 off 30"), { Box(-220, 10, -180, 50) } },
			{ TEXT("pillar 80 at 150"), { Box(-190, -40, -110, 40) } },
			{ TEXT("doorway 120 at 150"), { Box(-170, -3000, -150, -60), Box(-170, 60, -150, 3000) } },
			{ TEXT("wall 100 + pilasters"), Pilasters(C) },
		};
	}
}

using namespace FLightCamsCollisionJitterSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsCollisionJitterSpec, "LightCams.Collision.Jitter",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(StillCameraNeverMovesNearWalls)
	{
		FFixture Fixture(ThirdPersonSolver());
		for (const FWallScene& Scene : Scenes(Fixture.Center()))
		{
			Fixture.Sweeper.Boxes = Scene.Boxes;
			for (float Yaw = 0.0f; Yaw < 360.0f; Yaw += 5.0f)
			{
				const FRunStats Stats = Fixture.RunStill(Yaw);
				ASSERT_THAT(IsTrue(Stats.Travel <= 1.0 && Stats.Reversals == 0, *FString::Printf(
					TEXT("%s yaw %.0f: travel %.2f cm/s, jump %.2f, steer reversals %d"), Scene.Name, Yaw, Stats.Travel, Stats.MaxJump, Stats.Reversals)));
			}
		}
	}

	/**
	 * The shake the DA_LC_TP_Rig showed at edges and uneven curved walls: steering chased its own probes, turned the
	 * view against the player's turn and flipped every few frames. A player turning or walking must never see that.
	 */
	TEST_METHOD(TurningAndWalkingNeverFightTheInputNorFlip)
	{
		FFixture Fixture(ThirdPersonSolver());
		struct FCase { const TCHAR* Name; float Rate; FVector Velocity; int32 MaxFlips; };
		const FCase Cases[] = {
			{ TEXT("turn +40"), 40.0f, FVector::ZeroVector, 0 },
			{ TEXT("turn -40"), -40.0f, FVector::ZeroVector, 0 },
			{ TEXT("turn +120"), 120.0f, FVector::ZeroVector, 0 },
			// Walking without input may start and end a turn: one start and one return per pass.
			{ TEXT("walk 300"), 0.0f, FVector(300.0, 0.0, 0.0), 2 },
			{ TEXT("walk 300 turn +20"), 20.0f, FVector(300.0, 0.0, 0.0), 0 },
		};
		for (const FWallScene& Scene : Scenes(Fixture.Center()))
		{
			Fixture.Sweeper.Boxes = Scene.Boxes;
			for (const FCase& Case : Cases)
			{
				FTurnStats Sum;
				for (float From = 0.0f; From < 360.0f; From += 30.0f)
				{
					const FTurnStats Stats = Fixture.RunTurn(From, Case.Rate, 4.0f, Case.Velocity);
					if (Stats.Against > 0 || Stats.Flips > Case.MaxFlips)
					{
						TArray<FString> Trace;
						Fixture.RunTurn(From, Case.Rate, 4.0f, Case.Velocity, &Trace);
						for (const FString& Line : Trace) { UE_LOG(LogTemp, Display, TEXT("LCTRACE %s"), *Line); }
					}
					ASSERT_THAT(IsTrue(Stats.Against == 0 && Stats.Flips <= Case.MaxFlips, *FString::Printf(
						TEXT("%s, %s from %.0f: %d frames against the input, %d flips (trace in the log, LCTRACE)"),
						Scene.Name, Case.Name, From, Stats.Against, Stats.Flips)));
					Sum.Pops += Stats.Pops;
					Sum.MaxAccel = FMath::Max(Sum.MaxAccel, Stats.MaxAccel);
				}
				UE_LOG(LogTemp, Display, TEXT("LightCams.Collision.Jitter %-26s %-18s pops %4d max jerk %6.2f cm"), Scene.Name, Case.Name, Sum.Pops, Sum.MaxAccel);
			}
		}
	}

	/**
	 * Turning in bursts along a wall (stick nudged, released, nudged): steering grew in every pause and pulled the view
	 * back up to SteerYawMax toward where the player came from. Pauses shorter than SteerInputCooldown never do.
	 */
	TEST_METHOD(PausesBetweenTurnsNeverPullTheViewBack)
	{
		FFixture Fixture(ThirdPersonSolver());
		const float Pulse = Fixture.Solver.SteerInputCooldown * 0.4f;
		for (const FWallScene& Scene : Scenes(Fixture.Center()))
		{
			Fixture.Sweeper.Boxes = Scene.Boxes;
			for (const float Rate : { 60.0f, -60.0f })
			{
				for (float From = 0.0f; From < 360.0f; From += 30.0f)
				{
					const FTurnStats Stats = Fixture.RunTurn(From, Rate, 6.0f, FVector::ZeroVector, nullptr, Pulse);
					if (Stats.PulledBack > 0 || Stats.Against > 0)
					{
						TArray<FString> Trace;
						Fixture.RunTurn(From, Rate, 6.0f, FVector::ZeroVector, &Trace, Pulse);
						for (const FString& Line : Trace) { UE_LOG(LogTemp, Display, TEXT("LCTRACE %s"), *Line); }
					}
					ASSERT_THAT(IsTrue(Stats.PulledBack == 0 && Stats.Against == 0, *FString::Printf(
						TEXT("%s, rate %.0f from %.0f: pulled back %d frames (%.1f deg), %d frames against the input (trace in the log, LCTRACE)"),
						Scene.Name, Rate, From, Stats.PulledBack, Stats.PulledBackDegrees, Stats.Against)));
				}
			}
		}
	}
};

#endif
