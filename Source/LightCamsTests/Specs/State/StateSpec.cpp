// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "Support/LightCamsTestHelpers.h"

TEST_CLASS_WITH_FLAGS(FLightCamsStateLayoutSpec, "LightCams.State.Layout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(MixedAlignmentAndMappings)
	{
		TArray<TInstancedStruct<FLightCamsStage>> Configs;
		Configs.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsTestStage>());
		for (ELightCamsTestStateType Type : { ELightCamsTestStateType::State4,
			ELightCamsTestStateType::State16, ELightCamsTestStateType::State64 })
		{
			FLightCamsTestStage Stage;
			Stage.StateType = Type;
			Configs.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsTestStage>(Stage));
		}

		FLightCamsStateLayout Layout;
		ASSERT_THAT(IsTrue(Layout.Build(Configs)));
		ASSERT_THAT(AreEqual(4, Layout.ConfigToSlot.Num()));
		ASSERT_THAT(AreEqual(INDEX_NONE, Layout.ConfigToSlot[0]));
		ASSERT_THAT(AreEqual(0, Layout.ConfigToSlot[1]));
		ASSERT_THAT(AreEqual(1, Layout.ConfigToSlot[2]));
		ASSERT_THAT(AreEqual(2, Layout.ConfigToSlot[3]));
		ASSERT_THAT(AreEqual(0, Layout.Slots[0].Offset % FLightCamsTestState4::StaticStruct()->GetMinAlignment()));
		ASSERT_THAT(AreEqual(0, Layout.Slots[1].Offset % FLightCamsTestState16::StaticStruct()->GetMinAlignment()));
		ASSERT_THAT(AreEqual(0, Layout.Slots[2].Offset % FLightCamsTestState64::StaticStruct()->GetMinAlignment()));
		ASSERT_THAT(IsTrue(Layout.Alignment >= 64));
	}

	TEST_METHOD(ZeroStateAllocatesNothingAndRigMappingsShareOneLayout)
	{
		TArray<TInstancedStruct<FLightCamsStage>> Stateless;
		Stateless.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsTestStage>());
		FLightCamsStateLayout EmptyLayout;
		ASSERT_THAT(IsTrue(EmptyLayout.Build(Stateless)));
		ASSERT_THAT(AreEqual(0, EmptyLayout.TotalBytes));
		FLightCamsStateArena EmptyArena;
		ASSERT_THAT(IsTrue(EmptyArena.Initialize(EmptyLayout)));
		ASSERT_THAT(AreEqual(0, EmptyArena.GetBytes()));

		TArray<TInstancedStruct<FLightCamsSolver>> Solvers;
		Solvers.Add(TInstancedStruct<FLightCamsSolver>::Make<FLightCamsTestSolver>());
		FLightCamsTestSolver Solver;
		Solver.StateType = ELightCamsTestStateType::State16;
		Solvers.Add(TInstancedStruct<FLightCamsSolver>::Make<FLightCamsTestSolver>(Solver));
		FLightCamsTestAdditive Additive;
		Additive.StateType = ELightCamsTestStateType::State64;
		TArray<TInstancedStruct<FLightCamsAdditive>> Additives;
		Additives.Add(TInstancedStruct<FLightCamsAdditive>::Make<FLightCamsTestAdditive>(Additive));
		TArray<int32> SolverMap;
		TArray<int32> AdditiveMap;
		FLightCamsStateLayout RigLayout;
		ASSERT_THAT(IsTrue(RigLayout.BuildRig(Solvers, Additives, SolverMap, AdditiveMap)));
		ASSERT_THAT(AreEqual(INDEX_NONE, SolverMap[0]));
		ASSERT_THAT(AreEqual(0, SolverMap[1]));
		ASSERT_THAT(AreEqual(1, AdditiveMap[0]));
		ASSERT_THAT(AreEqual(2, RigLayout.Slots.Num()));
	}

	TEST_METHOD(MoveTransfersOwnershipAndDestructionIsBalanced)
	{
		FLightCamsTestState4::StaticStruct();
		const int32 Started = FLightCamsTestState4::Constructed;
		const int32 Ended = FLightCamsTestState4::Destroyed;
		FLightCamsTestStage Stage;
		Stage.StateType = ELightCamsTestStateType::State4;
		TArray<TInstancedStruct<FLightCamsStage>> Configs;
		Configs.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsTestStage>(Stage));
		FLightCamsStateLayout Layout;
		ASSERT_THAT(IsTrue(Layout.Build(Configs)));

		FLightCamsStateArena First;
		ASSERT_THAT(IsTrue(First.Initialize(Layout)));
		ASSERT_THAT(AreEqual(1, First.GetInitializedCount()));
		FLightCamsStateArena Second = MoveTemp(First);
		ASSERT_THAT(AreEqual(0, First.GetInitializedCount()));
		ASSERT_THAT(AreEqual(1, Second.GetInitializedCount()));
		Second.Reset();
		ASSERT_THAT(AreEqual(1, FLightCamsTestState4::Constructed - Started));
		ASSERT_THAT(AreEqual(1, FLightCamsTestState4::Destroyed - Ended));
	}

	TEST_METHOD(InvalidLayoutFailsWithoutPartialInitialization)
	{
		FLightCamsStateLayout Invalid;
		Invalid.TotalBytes = 4;
		Invalid.Alignment = 4;
		Invalid.Slots.Add({ nullptr, 0, 4 });
		FLightCamsStateArena Arena;
		ASSERT_THAT(IsFalse(Arena.Initialize(Invalid)));
		ASSERT_THAT(AreEqual(0, Arena.GetInitializedCount()));
	}
};
#endif
