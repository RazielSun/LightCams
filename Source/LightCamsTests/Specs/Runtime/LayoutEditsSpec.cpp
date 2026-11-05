// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "Components/ActorTestSpawner.h"
#include "GameFramework/Pawn.h"
#include "Support/LightCamsTestHelpers.h"

namespace FLightCamsLayoutEditsSpecPrivate
{
	constexpr float Step = 1.0f / 60.0f;

	FLightCamsTestStage CountingStage(float X)
	{
		FLightCamsTestStage Stage;
		Stage.X = X;
		Stage.StateType = ELightCamsTestStateType::State4;
		return Stage;
	}

	FLightCamsTestStage& StageAt(ULightCamsModeAsset& Mode, int32 Index)
	{
		return Mode.Stages[Index].GetMutable<FLightCamsTestStage>();
	}

	/** A runtime on a rig whose default mode counts frames in its stage state (pose X = stage X + frames). */
	struct FFixture
	{
		FLightCamsRuntime Runtime;
		ULightCamsModeAsset* Mode = LightCamsTest::MakeMode(0.0f, 0.0f, ELightCamsTestStateType::State4);
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(Mode);
		FLightCamsPose Pose;

		FFixture()
		{
			Mode->MarkModified();
			Runtime.SetRig(Rig);
		}

		bool Frame(float DeltaTime = Step) { return Runtime.Evaluate(LightCamsTest::Context(DeltaTime), nullptr, Pose); }
		void Frames(int32 Count) { for (int32 Index = 0; Index < Count; ++Index) { Frame(); } }
		FLightCamsMemoryProbe Memory() const { FLightCamsMemoryProbe Probe; Runtime.GetMemoryProbe(Probe); return Probe; }
	};
}

using namespace FLightCamsLayoutEditsSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsLayoutEditsSpec, "LightCams.Runtime.LayoutFollowsEdits",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(AnAddedStageGetsItsStateAndTheModeStartsOver)
	{
		FFixture Fixture;
		Fixture.Frames(3);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Pose.Location.X, 3.0)));
		Fixture.Mode->Stages.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsTestStage>(CountingStage(100.0f)));
		Fixture.Mode->MarkModified();
		ASSERT_THAT(IsTrue(Fixture.Frame()));
		// The last stage writes the pose; both stages start over from the rebuilt layout.
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Pose.Location.X, 101.0)));
		ASSERT_THAT(AreEqual(8, Fixture.Memory().ModeArenaBytes));
	}

	TEST_METHOD(AStageAddedWithoutMarkModifiedIsCaughtByItsCount)
	{
		FFixture Fixture;
		Fixture.Frames(2);
		Fixture.Mode->Stages.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsTestStage>(CountingStage(50.0f)));
		ASSERT_THAT(IsTrue(Fixture.Frame()));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Pose.Location.X, 51.0)));
		Fixture.Mode->Stages.RemoveAt(0);
		ASSERT_THAT(IsTrue(Fixture.Frame()));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Pose.Location.X, 51.0)));
	}

	TEST_METHOD(ARetypedStageGetsStateOfItsNewType)
	{
		FFixture Fixture;
		Fixture.Frames(2);
		ASSERT_THAT(AreEqual(4, Fixture.Memory().ModeArenaBytes));
		StageAt(*Fixture.Mode, 0).StateType = ELightCamsTestStateType::State64;
		Fixture.Mode->MarkModified();
		ASSERT_THAT(IsTrue(Fixture.Frame()));
		ASSERT_THAT(AreEqual(64, Fixture.Memory().ModeArenaBytes));
		StageAt(*Fixture.Mode, 0).StateType = ELightCamsTestStateType::State4;
		Fixture.Mode->MarkModified();
		ASSERT_THAT(IsTrue(Fixture.Frame()));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Pose.Location.X, 1.0)));
	}

	TEST_METHOD(EditingAValueKeepsTheState)
	{
		FFixture Fixture;
		Fixture.Frames(3);
		StageAt(*Fixture.Mode, 0).X = 10.0f;
		Fixture.Mode->MarkModified();
		ASSERT_THAT(IsTrue(Fixture.Frame()));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Pose.Location.X, 14.0)));
	}

	TEST_METHOD(AnEmptySolverTurnsTheRigsSolversOffUntilItIsFixed)
	{
		FFixture Fixture;
		FLightCamsTestSolver Solver;
		Solver.Y = 5.0f;
		Solver.StateType = ELightCamsTestStateType::State16;
		Fixture.Rig->Solvers.Add(TInstancedStruct<FLightCamsSolver>::Make<FLightCamsTestSolver>(Solver));
		Fixture.Rig->MarkModified();
		ASSERT_THAT(IsTrue(Fixture.Frame()));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Pose.Location.Y, 5.0)));
		ASSERT_THAT(AreEqual(16, Fixture.Memory().RigArenaBytes));
		Fixture.Rig->Solvers.AddDefaulted();
		Fixture.Rig->MarkModified();
		ASSERT_THAT(IsTrue(Fixture.Frame()));
		ASSERT_THAT(IsTrue(FMath::IsNearlyZero(Fixture.Pose.Location.Y)));
		ASSERT_THAT(IsFalse(Fixture.Runtime.AddTrauma(1.0f)));
		Fixture.Rig->Solvers.RemoveAt(Fixture.Rig->Solvers.Num() - 1);
		Fixture.Rig->MarkModified();
		ASSERT_THAT(IsTrue(Fixture.Frame()));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Pose.Location.Y, 5.0)));
	}

	TEST_METHOD(AModeThatBecomesInvalidLeavesTheStack)
	{
		FFixture Fixture;
		ULightCamsModeAsset* Requested = LightCamsTest::MakeMode(200.0f, 0.5f, ELightCamsTestStateType::State4);
		UObject* Requester = NewObject<ULightCamsTestObject>();
		Fixture.Frame();
		Fixture.Runtime.GetResolver().Request(Requester, Requested, 1);
		Fixture.Frames(10);
		ASSERT_THAT(AreEqual(2, Fixture.Runtime.GetLive().Num()));
		Requested->Stages.Reset();
		Requested->MarkModified();
		ASSERT_THAT(IsTrue(Fixture.Frame()));
		ASSERT_THAT(IsTrue(Fixture.Runtime.GetTopMode() == Fixture.Mode));
		ASSERT_THAT(AreEqual(1, Fixture.Runtime.GetLive().Num()));
	}
};

TEST_CLASS_WITH_FLAGS(FLightCamsFrameGuardSpec, "LightCams.Runtime.OneViewPerFrame",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(ASecondCallInTheSameFrameReturnsTheSameViewWithoutAStep)
	{
		const uint64 SavedFrame = GFrameCounter;
		FActorTestSpawner Spawner;
		APawn& Pawn = Spawner.SpawnActor<APawn>();
		ULightCamsTestComponent& Component = *NewObject<ULightCamsTestComponent>(&Pawn);
		Pawn.AddInstanceComponent(&Component);
		Component.RegisterComponent();
		Component.StartPlay();
		ULightCamsModeAsset* Mode = LightCamsTest::MakeMode(0.0f, 0.0f, ELightCamsTestStateType::State4);
		Component.SetRig(LightCamsTest::MakeRig(Mode));
		GFrameCounter = 9000;
		FMinimalViewInfo First, Second, Third;
		Component.FrameView(Step, First);
		Component.FrameView(Step, Second);
		ASSERT_THAT(IsTrue(First.Location.Equals(Second.Location)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(First.Location.X, 1.0)));
		++GFrameCounter;
		Component.FrameView(Step, Third);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Third.Location.X, 2.0)));
		Component.FinishPlay();
		GFrameCounter = SavedFrame;
	}
};

#endif
