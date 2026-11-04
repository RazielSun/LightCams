// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "Components/ActorTestSpawner.h"
#include "GameFramework/Pawn.h"
#include "Support/LightCamsTestHelpers.h"

TEST_CLASS_WITH_FLAGS(FLightCamsSnapshotSpec, "LightCams.Snapshot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(CopiesLiveParamsCountersAndCapacitiesOnDemand)
	{
		FActorTestSpawner Spawner;
		APawn& Owner = Spawner.SpawnActor<APawn>();
		ULightCamsTestComponent* Component = NewObject<ULightCamsTestComponent>(&Owner);
		Owner.AddInstanceComponent(Component);
		Component->RegisterComponent();
		Component->StartPlay();
		Component->SetParam(TAG_LightCams_Param_AimAlpha, 0.5f);
		FMinimalViewInfo View;
		Component->EvaluateView(0.1f, View);

		FLightCamsSnapshot Snapshot;
		Component->GetSnapshot(Snapshot);
		ASSERT_THAT(AreEqual(1, Snapshot.Live.Num()));
		ASSERT_THAT(AreEqual(1, Snapshot.Params.Num()));
		ASSERT_THAT(AreEqual(1, Snapshot.Memory.LiveNum));
		ASSERT_THAT(AreEqual(1, Snapshot.Memory.CachedModeNum));
		ASSERT_THAT(IsTrue(Snapshot.Memory.LiveCapacity >= Snapshot.Memory.LiveNum));
		ASSERT_THAT(AreEqual(static_cast<uint64>(1), Snapshot.Counters.Evaluations));
		ASSERT_THAT(AreEqual(static_cast<uint64>(1), Snapshot.Counters.StageEvaluations));
		Component->FinishPlay();
	}
};
#endif
