// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "LightCamsSolverCollision.h"
#include "Support/LightCamsStageFixture.h"
#include "Support/LightCamsTestHelpers.h"

namespace FLightCamsCollisionShareSpecPrivate
{
	/** A wall across X = WallX: anything swept from its front through it stops there. */
	class FWallSweeper final : public ILightCamsSweeper
	{
	public:
		double WallX = -200.0;
		int32 Sweeps = 0;

		virtual bool Sweep(const FLightCamsSweepRequest& Request, FLightCamsSweepHit& OutHit) override
		{
			++Sweeps;
			if (Request.Start.X <= WallX || Request.End.X >= WallX)
			{
				return false;
			}
			OutHit.Time = static_cast<float>((Request.Start.X - WallX) / (Request.Start.X - Request.End.X));
			OutHit.Location = FMath::Lerp(Request.Start, Request.End, static_cast<double>(OutHit.Time));
			OutHit.Normal = FVector::ForwardVector;
			return true;
		}
	};

	/**
	 * A character in front of the wall; the default mode is a level camera behind it (no solvers), Orbit a camera behind
	 * the wall too that wants the collision solver, blended in over BlendIn seconds.
	 */
	struct FFixture
	{
		LightCamsTest::FStageFixture Stage;
		FWallSweeper Wall;
		FLightCamsRuntime Runtime;
		ULightCamsModeAsset* Placed = LightCamsTest::MakeMode(-600.0f);
		ULightCamsModeAsset* Orbit = LightCamsTest::MakeMode(-400.0f, 1.0f);
		UObject* Requester = NewObject<ULightCamsTestObject>();
		FLightCamsPose Pose;

		FFixture()
		{
			Stage.Character.SetActorLocation(FVector::ZeroVector);
			Placed->bSolvers = false;
			FLightCamsSolver_Collision Solver;
			Solver.Probes.AddDefaulted();
			ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(Placed);
			Rig->TeleportDistance = 0.0f;
			Rig->Solvers.Add(TInstancedStruct<FLightCamsSolver>::Make<FLightCamsSolver_Collision>(Solver));
			Runtime.SetRig(Rig);
			Stage.Context.Sweeper = &Wall;
		}

		bool Frame(float DeltaTime)
		{
			Stage.Context.DeltaTime = DeltaTime;
			return Runtime.Evaluate(Stage.Context, nullptr, Pose);
		}
	};
}

using namespace FLightCamsCollisionShareSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsCollisionShareSpec, "LightCams.Collision.SolverShare",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	/** LCR-5 (K4): half way into a mode with collision the camera is already out of the wall, not half in it. */
	TEST_METHOD(ABlendIntoCollisionNeverEntersTheWall)
	{
		FFixture Fixture;
		ASSERT_THAT(IsTrue(Fixture.Frame(0.1f)));
		Fixture.Runtime.GetResolver().Request(Fixture.Requester, Fixture.Orbit, 1);
		for (int32 Step = 0; Step < 10; ++Step)
		{
			ASSERT_THAT(IsTrue(Fixture.Frame(0.1f)));
			ASSERT_THAT(IsTrue(Fixture.Pose.Location.X >= Fixture.Wall.WallX - 0.5,
				*FString::Printf(TEXT("step %d: the camera is at X %.1f, behind the wall at %.1f"), Step, Fixture.Pose.Location.X, Fixture.Wall.WallX)));
		}
	}

	/** LCR-5: while no live mode wants the solvers, nothing is swept, and they start over when one comes back. */
	TEST_METHOD(ALevelCameraAloneSweepsNothing)
	{
		FFixture Fixture;
		for (int32 Step = 0; Step < 5; ++Step) { ASSERT_THAT(IsTrue(Fixture.Frame(0.1f))); }
		ASSERT_THAT(AreEqual(0, Fixture.Wall.Sweeps));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Pose.Location.X, -600.0, 0.01)));
		Fixture.Orbit->BlendIn = 0.0f;
		Fixture.Runtime.GetResolver().Request(Fixture.Requester, Fixture.Orbit, 1);
		ASSERT_THAT(IsTrue(Fixture.Frame(0.1f)));
		ASSERT_THAT(IsTrue(Fixture.Wall.Sweeps > 0));
		ASSERT_THAT(IsTrue(Fixture.Pose.Location.X >= Fixture.Wall.WallX - 0.5));
	}
};

#endif
