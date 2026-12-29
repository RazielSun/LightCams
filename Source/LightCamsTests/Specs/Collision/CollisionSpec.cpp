// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "Components/ActorTestSpawner.h"
#include "GameFramework/CameraBlockingVolume.h"
#include "GameFramework/Character.h"
#include "LightCamsStages.h"
#include "Support/LightCamsStageFixture.h"
#include "Support/LightCamsTestHelpers.h"

namespace FLightCamsCollisionSpecPrivate
{
	struct FScriptedResponse
	{
		bool bHit = false;
		float Time = 1.0f;
		bool bOverrideLocation = false;
		FVector Location = FVector::ZeroVector;
		TWeakObjectPtr<AActor> Actor;
	};

	struct FLoggedSweep
	{
		FLightCamsSweepRequest Request;
		int32 Frame = 0;
	};

	class FScriptedSweeper final : public ILightCamsSweeper
	{
	public:
		TArray<FScriptedResponse> Responses;
		TArray<FLoggedSweep> Sweeps;
		int32 Frame = 0;

		void Miss() { Responses.AddDefaulted(); }

		void Hit(float Time, AActor* Actor = nullptr, TOptional<FVector> Location = {})
		{
			FScriptedResponse& Response = Responses.AddDefaulted_GetRef();
			Response.bHit = true;
			Response.Time = Time;
			Response.Actor = Actor;
			if (Location.IsSet())
			{
				Response.bOverrideLocation = true;
				Response.Location = Location.GetValue();
			}
		}

		virtual bool Sweep(const FLightCamsSweepRequest& Request, FLightCamsSweepHit& OutHit) override
		{
			Sweeps.Add({ Request, Frame });
			if (!Responses.IsValidIndex(NextResponse)) return false;
			const FScriptedResponse& Response = Responses[NextResponse++];
			if (!Response.bHit) return false;
			OutHit.Time = Response.Time;
			OutHit.Location = Response.bOverrideLocation
				? Response.Location : FMath::Lerp(Request.Start, Request.End, Response.Time);
			OutHit.Actor = Response.Actor;
			return true;
		}

	private:
		int32 NextResponse = 0;
	};

	class FFiniteObstacleSweeper final : public ILightCamsSweeper
	{
	public:
		virtual bool Sweep(const FLightCamsSweepRequest& Request, FLightCamsSweepHit& OutHit) override
		{
			Requests.Add(Request);
			if (!FMath::IsWithinInclusive(Request.End.X, -410.0, -390.0)) return false;
			OutHit.Time = 0.5f;
			OutHit.Location = FMath::Lerp(Request.Start, Request.End, OutHit.Time);
			return true;
		}

		TArray<FLightCamsSweepRequest> Requests;
	};

	FLightCamsPose CameraPose(const AActor& Target)
	{
		FLightCamsPose Result;
		Result.Location = Target.GetActorLocation() + FVector(-400.0f, 0.0f, 50.0f);
		Result.Rotation = FRotator::ZeroRotator;
		return Result;
	}

	FLightCamsSolver_Collision MainOnlySolver()
	{
		FLightCamsSolver_Collision Solver;
		Solver.Probes.AddDefaulted();
		return Solver;
	}

	ULightCamsRigAsset* CollisionRig(ULightCamsModeAsset* Mode, const FLightCamsSolver_Collision& Solver, TArray<ULightCamsModeAsset*> Listed = {})
	{
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(Mode, MoveTemp(Listed));
		Rig->Solvers.Add(TInstancedStruct<FLightCamsSolver>::Make<FLightCamsSolver_Collision>(Solver));
		return Rig;
	}

	float ExpectedHitPct(const FLightCamsSweepRequest& Request, float HitTime, float PushOutDistance,
		float WorldWeight = 1.0f)
	{
		const float Length = FVector::Distance(Request.Start, Request.End);
		const float HitDistance = FMath::Max(HitTime * Length - PushOutDistance, 0.0f);
		const float RawPct = Length > UE_SMALL_NUMBER ? FMath::Min(HitDistance / Length, 1.0f) : 1.0f;
		return RawPct + (1.0f - RawPct) * (1.0f - WorldWeight);
	}

	TArray<int32> FramesForRadius(const FScriptedSweeper& Sweeper, float Radius)
	{
		TArray<int32> Result;
		for (const FLoggedSweep& Sweep : Sweeper.Sweeps)
		{
			if (FMath::IsNearlyEqual(Sweep.Request.Radius, Radius)) Result.Add(Sweep.Frame);
		}
		return Result;
	}
}

using namespace FLightCamsCollisionSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsCollisionSpec, "LightCams.Collision",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(MainHitAtPointFourSnapsInSameFrame)
	{
		LightCamsTest::FStageFixture Fixture;
		FLightCamsSolver_Collision Solver = MainOnlySolver();
		FLightCamsCollisionState State;
		Solver.Reset(&State);
		FScriptedSweeper Sweeper;
		Sweeper.Hit(0.4f);
		Fixture.Context.Sweeper = &Sweeper;
		FLightCamsPose Pose = CameraPose(Fixture.Character);
		Solver.Solve(Fixture.Context, &State, Pose);

		ASSERT_THAT(AreEqual(1, Sweeper.Sweeps.Num()));
		const float Expected = ExpectedHitPct(Sweeper.Sweeps[0].Request, 0.4f, Solver.PushOutDistance);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Expected, State.BlockedPct, 0.0001f)));
		ASSERT_THAT(IsTrue(Pose.Location.Equals(
			FMath::Lerp(Sweeper.Sweeps[0].Request.Start, Sweeper.Sweeps[0].Request.End, Expected), 0.01)));
	}

	TEST_METHOD(ASafePointNearTheCapsuleSideStillStartsTheRayInsideIt)
	{
		// A view line through the capsule a few cm inside its side (an over-the-shoulder camera turned toward a wall the
		// character stands against): the main ray's sphere must still start wholly inside the capsule.
		LightCamsTest::FStageFixture Fixture;
		FLightCamsSolver_Collision Solver = MainOnlySolver();
		FLightCamsCollisionState State;
		Solver.Reset(&State);
		FScriptedSweeper Sweeper;
		Sweeper.Miss();
		Fixture.Context.Sweeper = &Sweeper;
		const UCapsuleComponent* Capsule = Fixture.Character.GetCapsuleComponent();
		const double Radius = Capsule->GetScaledCapsuleRadius();
		const FVector Center = Capsule->GetComponentLocation();
		FLightCamsPose Pose = CameraPose(Fixture.Character);
		Pose.Location.Y += Radius - 3.0;
		Solver.Solve(Fixture.Context, &State, Pose);

		ASSERT_THAT(AreEqual(1, Sweeper.Sweeps.Num()));
		const FVector Start = Sweeper.Sweeps[0].Request.Start;
		const double FromAxis = FVector::Dist2D(Start, Center);
		const double Allowed = Radius - Sweeper.Sweeps[0].Request.Radius - Solver.PushOutDistance;
		ASSERT_THAT(IsTrue(FromAxis <= Allowed + 0.01, *FString::Printf(TEXT("the ray starts %.2f cm off the axis, %.2f allowed"), FromAxis, Allowed)));
		ASSERT_THAT(IsTrue(FromAxis > Allowed - 0.5, TEXT("pulled in only as far as it must")));
	}

	TEST_METHOD(WeightedSoftProbeConvergesAtConfiguredRate)
	{
		LightCamsTest::FStageFixture Fixture;
		FLightCamsSolver_Collision Solver = MainOnlySolver();
		Solver.Probes.Add({ 15.0f, 0.0f, 11.0f, 0.5f, 1 });
		Solver.BlendInTime = 0.1f;
		FLightCamsCollisionState State;
		Solver.Reset(&State);
		FScriptedSweeper Sweeper;
		Fixture.Context.Sweeper = &Sweeper;
		Fixture.Context.DeltaTime = 0.025f;
		for (int32 Frame = 1; Frame <= 4; ++Frame)
		{
			Sweeper.Miss();
			Sweeper.Hit(0.4f);
			Sweeper.Frame = Frame;
			FLightCamsPose Pose = CameraPose(Fixture.Character);
			Solver.Solve(Fixture.Context, &State, Pose);
		}

		const FLightCamsSweepRequest& ProbeRequest = Sweeper.Sweeps[1].Request;
		const float Requested = ExpectedHitPct(ProbeRequest, 0.4f, Solver.PushOutDistance, 0.5f);
		float Expected = 1.0f;
		for (int32 Step = 0; Step < 4; ++Step) Expected += 0.25f * (Requested - Expected);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Expected, State.BlockedPct, 0.0001f)));
	}

	TEST_METHOD(ClearFramesPullOutAtConfiguredRate)
	{
		LightCamsTest::FStageFixture Fixture;
		FLightCamsSolver_Collision Solver = MainOnlySolver();
		Solver.BlendOutTime = 0.15f;
		FLightCamsCollisionState State;
		Solver.Reset(&State);
		FScriptedSweeper Sweeper;
		Sweeper.Hit(0.4f);
		Fixture.Context.Sweeper = &Sweeper;
		Fixture.Context.DeltaTime = 0.05f;
		FLightCamsPose Pose = CameraPose(Fixture.Character);
		Solver.Solve(Fixture.Context, &State, Pose);
		float Expected = ExpectedHitPct(Sweeper.Sweeps[0].Request, 0.4f, Solver.PushOutDistance);
		for (int32 Step = 0; Step < 3; ++Step)
		{
			Pose = CameraPose(Fixture.Character);
			Solver.Solve(Fixture.Context, &State, Pose);
			Expected += (1.0f / 3.0f) * (1.0f - Expected);
			ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Expected, State.BlockedPct, 0.0001f)));
		}
	}

	TEST_METHOD(IntervalsOneTwoThreeUseExactFramesOneThroughSix)
	{
		LightCamsTest::FStageFixture Fixture;
		FLightCamsSolver_Collision Solver = MainOnlySolver();
		Solver.Probes[0].Radius = 10.0f;
		Solver.Probes.Add({ 10.0f, 0.0f, 11.0f, 1.0f, 1 });
		Solver.Probes.Add({ 20.0f, 0.0f, 12.0f, 1.0f, 2 });
		Solver.Probes.Add({ 30.0f, 0.0f, 13.0f, 1.0f, 3 });
		FLightCamsCollisionState State;
		Solver.Reset(&State);
		FScriptedSweeper Sweeper;
		Fixture.Context.Sweeper = &Sweeper;
		for (int32 Frame = 1; Frame <= 6; ++Frame)
		{
			Sweeper.Frame = Frame;
			FLightCamsPose Pose = CameraPose(Fixture.Character);
			Solver.Solve(Fixture.Context, &State, Pose);
		}

		ASSERT_THAT(AreEqual(TArray<int32>({ 1, 2, 3, 4, 5, 6 }), FramesForRadius(Sweeper, 10.0f)));
		ASSERT_THAT(AreEqual(TArray<int32>({ 1, 2, 3, 4, 5, 6 }), FramesForRadius(Sweeper, 11.0f)));
		ASSERT_THAT(AreEqual(TArray<int32>({ 1, 3, 5 }), FramesForRadius(Sweeper, 12.0f)));
		ASSERT_THAT(AreEqual(TArray<int32>({ 1, 4 }), FramesForRadius(Sweeper, 13.0f)));
	}

	TEST_METHOD(ZeroDeltaFreezesProbeSchedulesAndSmoothing)
	{
		LightCamsTest::FStageFixture Fixture;
		FLightCamsSolver_Collision Solver = MainOnlySolver();
		Solver.Probes.Add({ 10.0f, 0.0f, 11.0f, 1.0f, 2 });
		FLightCamsCollisionState State;
		Solver.Reset(&State);
		FScriptedSweeper Sweeper;
		Fixture.Context.Sweeper = &Sweeper;
		FLightCamsPose Pose = CameraPose(Fixture.Character);
		Solver.Solve(Fixture.Context, &State, Pose);
		const float Before = State.BlockedPct;
		const int32 BeforeQueries = Sweeper.Sweeps.Num();
		Fixture.Context.DeltaTime = 0.0f;
		Solver.Solve(Fixture.Context, &State, Pose);
		ASSERT_THAT(AreEqual(BeforeQueries, Sweeper.Sweeps.Num()));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Before, State.BlockedPct)));
		Fixture.Context.DeltaTime = 1.0f / 60.0f;
		Solver.Solve(Fixture.Context, &State, Pose);
		ASSERT_THAT(AreEqual(BeforeQueries + 1, Sweeper.Sweeps.Num()));
	}

	TEST_METHOD(ModeChangeRetainsBlockedPercentage)
	{
		LightCamsTest::FStageFixture Fixture;
		ULightCamsModeAsset* A = LightCamsTest::MakeMode(-300.0f);
		ULightCamsModeAsset* B = LightCamsTest::MakeMode(-500.0f, 1.0f);
		FLightCamsRuntime Runtime;
		Runtime.SetRig(CollisionRig(A, MainOnlySolver(), { B }));
		FScriptedSweeper Sweeper;
		Sweeper.Hit(0.4f);
		Fixture.Context.Sweeper = &Sweeper;
		Fixture.Context.DeltaTime = 0.05f;
		FLightCamsPose Pose;
		ASSERT_THAT(IsTrue(Runtime.Evaluate(Fixture.Context, nullptr, Pose)));
		UObject* Requester = NewObject<ULightCamsTestObject>();
		Runtime.GetResolver().Request(Requester, B, 1);
		ASSERT_THAT(IsTrue(Runtime.Evaluate(Fixture.Context, nullptr, Pose)));
		ASSERT_THAT(IsTrue(Pose.Location.X > -310.0f));
	}

	TEST_METHOD(ChangedRigResetsBlockedPercentage)
	{
		LightCamsTest::FStageFixture Fixture;
		ULightCamsModeAsset* A = LightCamsTest::MakeMode(-300.0f);
		ULightCamsModeAsset* B = LightCamsTest::MakeMode(-300.0f);
		FLightCamsRuntime Runtime;
		Runtime.SetRig(CollisionRig(A, MainOnlySolver()));
		FScriptedSweeper Sweeper;
		Sweeper.Hit(0.4f);
		Fixture.Context.Sweeper = &Sweeper;
		FLightCamsPose Pose;
		ASSERT_THAT(IsTrue(Runtime.Evaluate(Fixture.Context, nullptr, Pose)));
		Runtime.SetRig(CollisionRig(B, MainOnlySolver()));
		ASSERT_THAT(IsTrue(Runtime.Evaluate(Fixture.Context, nullptr, Pose)));
		ASSERT_THAT(IsTrue(Pose.Location.Equals(FVector(-300.0f, 0.0f, 0.0f), 0.01)));
	}

	TEST_METHOD(BlendedPoseCrossesFiniteObstacleAndSolvesOnce)
	{
		LightCamsTest::FStageFixture Fixture;
		ULightCamsModeAsset* A = LightCamsTest::MakeMode(-600.0f);
		ULightCamsModeAsset* B = LightCamsTest::MakeMode(-200.0f, 1.0f);
		FLightCamsRuntime Runtime;
		Runtime.SetRig(CollisionRig(A, MainOnlySolver(), { B }));
		FFiniteObstacleSweeper Sweeper;
		Fixture.Context.Sweeper = &Sweeper;
		Fixture.Context.DeltaTime = 0.0f;
		FLightCamsPose Pose;
		ASSERT_THAT(IsTrue(Runtime.Evaluate(Fixture.Context, nullptr, Pose)));
		UObject* Requester = NewObject<ULightCamsTestObject>();
		Runtime.GetResolver().Request(Requester, B, 1);
		const uint64 Before = Runtime.GetCounters().SolverEvaluations;
		Fixture.Context.DeltaTime = 0.5f;
		ASSERT_THAT(IsTrue(Runtime.Evaluate(Fixture.Context, nullptr, Pose)));
		ASSERT_THAT(AreEqual(Before + 1, Runtime.GetCounters().SolverEvaluations));
		ASSERT_THAT(AreEqual(1, Sweeper.Requests.Num()));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(-400.0, Sweeper.Requests[0].End.X, 0.01)));
		ASSERT_THAT(IsTrue(Pose.Location.X > -400.0f));
	}

	TEST_METHOD(FrontSideCameraBlockingVolumeIsIgnored)
	{
		LightCamsTest::FStageFixture Fixture;
		ACameraBlockingVolume& Volume = Fixture.Spawner.SpawnActor<ACameraBlockingVolume>();
		FLightCamsSolver_Collision Solver = MainOnlySolver();
		FLightCamsCollisionState State;
		Solver.Reset(&State);
		FScriptedSweeper Sweeper;
		Sweeper.Hit(0.25f, &Volume, Fixture.Character.GetActorLocation() + FVector(100.0f, 0.0f, 0.0f));
		Fixture.Context.Sweeper = &Sweeper;
		const FLightCamsPose Expected = CameraPose(Fixture.Character);
		FLightCamsPose Pose = Expected;
		Solver.Solve(Fixture.Context, &State, Pose);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(1.0f, State.BlockedPct)));
		ASSERT_THAT(IsTrue(Pose.Location.Equals(Expected.Location)));
	}

	TEST_METHOD(InvalidAndDegeneratePosesWarnOnceAndStayUnchanged)
	{
		TestRunner->AddExpectedMessage(TEXT("invalid or degenerate camera ray"), ELogVerbosity::Warning,
			EAutomationExpectedMessageFlags::Contains, 1);
		LightCamsTest::FStageFixture Fixture;
		FLightCamsSolver_Collision Solver = MainOnlySolver();
		FLightCamsCollisionState State;
		Solver.Reset(&State);
		FScriptedSweeper Sweeper;
		Fixture.Context.Sweeper = &Sweeper;
		FLightCamsPose Invalid = CameraPose(Fixture.Character);
		Invalid.Location.X = NAN;
		const FLightCamsPose InvalidBefore = Invalid;
		Solver.Solve(Fixture.Context, &State, Invalid);
		ASSERT_THAT(IsTrue(FMath::IsNaN(Invalid.Location.X) && Invalid.Location.Y == InvalidBefore.Location.Y));
		FLightCamsPose Degenerate;
		Degenerate.Location = Fixture.Character.GetActorLocation();
		const FLightCamsPose DegenerateBefore = Degenerate;
		Solver.Solve(Fixture.Context, &State, Degenerate);
		ASSERT_THAT(IsTrue(Degenerate.Location.Equals(DegenerateBefore.Location)));
		ASSERT_THAT(AreEqual(0, Sweeper.Sweeps.Num()));
	}

	/** A dead or ragdolled character: its capsule's collision is off, the world still stops the camera. */
	TEST_METHOD(ARootWithItsCollisionOffStillStopsTheCamera)
	{
		LightCamsTest::FStageFixture Fixture;
		Fixture.Character.GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		FLightCamsSolver_Collision Solver = MainOnlySolver();
		FLightCamsCollisionState State;
		Solver.Reset(&State);
		FScriptedSweeper Sweeper;
		Sweeper.Hit(0.4f);
		Fixture.Context.Sweeper = &Sweeper;
		FLightCamsPose Pose = CameraPose(Fixture.Character);
		Solver.Solve(Fixture.Context, &State, Pose);

		ASSERT_THAT(AreEqual(1, Sweeper.Sweeps.Num()));
		ASSERT_THAT(IsTrue(Sweeper.Sweeps[0].Request.IgnoredTarget.Get() == &Fixture.Character, TEXT("the sweep must go through the target itself")));
		const float Expected = ExpectedHitPct(Sweeper.Sweeps[0].Request, 0.4f, Solver.PushOutDistance);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Expected, State.BlockedPct, 0.0001f)));
	}

	TEST_METHOD(TheArmModelAlsoCastsPastARootWithItsCollisionOff)
	{
		LightCamsTest::FStageFixture Fixture;
		Fixture.Character.GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		FLightCamsSolver_Collision Solver = MainOnlySolver();
		Solver.Model = ELightCamsCollisionModel::Arm;
		FLightCamsCollisionState State;
		Solver.Reset(&State);
		FScriptedSweeper Sweeper;
		Fixture.Context.Sweeper = &Sweeper;
		FLightCamsPose Pose = CameraPose(Fixture.Character);
		Pose.Pivot = Fixture.Character.GetPawnViewLocation();
		Solver.Solve(Fixture.Context, &State, Pose);
		ASSERT_THAT(IsTrue(Sweeper.Sweeps.Num() > 0, TEXT("the arm cast nothing")));
	}

	/** Steering held from earlier frames is part of a solve: a frame that cannot solve returns the pose it was given. */
	TEST_METHOD(AFrameThatCannotSolveReturnsThePoseUnsteered)
	{
		TestRunner->AddExpectedMessage(TEXT("no usable root collision"), ELogVerbosity::Warning,
			EAutomationExpectedMessageFlags::Contains, 0);
		FActorTestSpawner Spawner;
		AActor& Target = Spawner.SpawnActor<AActor>();
		FScriptedSweeper Sweeper;
		for (const ELightCamsCollisionModel Model : { ELightCamsCollisionModel::Share, ELightCamsCollisionModel::Arm })
		{
			for (const float DeltaTime : { 1.0f / 60.0f, 0.0f })
			{
				FLightCamsContext Context;
				Context.Target = &Target;
				Context.DeltaTime = DeltaTime;
				Context.Sweeper = &Sweeper;
				FLightCamsSolver_Collision Solver = MainOnlySolver();
				Solver.Model = Model;
				FLightCamsCollisionState State;
				Solver.Reset(&State);
				State.SteerYaw = 20.0f;
				State.SteerPitch = 5.0f;
				const FLightCamsPose Expected = CameraPose(Target);
				FLightCamsPose Pose = Expected;
				Solver.Solve(Context, &State, Pose);
				ASSERT_THAT(IsTrue(Pose.Location.Equals(Expected.Location) && Pose.Rotation.Equals(Expected.Rotation),
					*FString::Printf(TEXT("model %d, dt %.3f: %s %s"), static_cast<int32>(Model), DeltaTime, *Pose.Location.ToString(), *Pose.Rotation.ToString())));
			}
		}
		ASSERT_THAT(AreEqual(0, Sweeper.Sweeps.Num()));
	}

	TEST_METHOD(MissingRootCollisionWarnsOnceAndStaysUnchanged)
	{
		TestRunner->AddExpectedMessage(TEXT("no usable root collision"), ELogVerbosity::Warning,
			EAutomationExpectedMessageFlags::Contains, 1);
		FActorTestSpawner Spawner;
		AActor& Target = Spawner.SpawnActor<AActor>();
		FLightCamsContext Context;
		Context.Target = &Target;
		Context.DeltaTime = 1.0f / 60.0f;
		FScriptedSweeper Sweeper;
		Context.Sweeper = &Sweeper;
		FLightCamsSolver_Collision Solver = MainOnlySolver();
		FLightCamsCollisionState State;
		Solver.Reset(&State);
		const FLightCamsPose Expected = CameraPose(Target);
		FLightCamsPose Pose = Expected;
		Solver.Solve(Context, &State, Pose);
		Solver.Solve(Context, &State, Pose);
		ASSERT_THAT(IsTrue(Pose.Location.Equals(Expected.Location)));
		ASSERT_THAT(AreEqual(0, Sweeper.Sweeps.Num()));
	}
};
#endif
