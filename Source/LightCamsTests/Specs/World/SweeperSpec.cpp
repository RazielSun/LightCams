// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "Components/ActorTestSpawner.h"
#include "Components/BoxComponent.h"
#include "GameFramework/Character.h"
#include "LightCamsWorldSweeper.h"

namespace FLightCamsWorldSweeperSpecPrivate
{
	AActor& AddBlocker(FActorTestSpawner& Spawner, float X, bool bTagged = false)
	{
		AActor& Actor = Spawner.SpawnActor<AActor>();
		UBoxComponent* Box = NewObject<UBoxComponent>(&Actor);
		Actor.SetRootComponent(Box);
		Box->SetBoxExtent(FVector(5.0f, 50.0f, 50.0f));
		Box->SetCollisionProfileName(TEXT("BlockAll"));
		Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Box->RegisterComponent();
		Actor.SetActorLocation(FVector(X, 0.0f, 0.0f));
		if (bTagged) Actor.Tags.Add(TEXT("IgnoreCameraCollision"));
		return Actor;
	}

	FLightCamsSweepRequest WorldRequest(AActor* Target = nullptr)
	{
		FLightCamsSweepRequest Request;
		Request.Start = FVector::ZeroVector;
		Request.End = FVector(100.0f, 0.0f, 0.0f);
		Request.Radius = 1.0f;
		Request.IgnoredTarget = Target;
		return Request;
	}
}

using namespace FLightCamsWorldSweeperSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsWorldSweeperSpec, "LightCams.World.Sweeper",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(WallReturnsNearestBlockingHit)
	{
		FActorTestSpawner Spawner;
		AActor& Wall = AddBlocker(Spawner, 70.0f);
		FLightCamsWorldSweeper Sweeper(&Spawner.GetWorld());
		FLightCamsSweepHit Hit;
		ASSERT_THAT(IsTrue(Sweeper.Sweep(WorldRequest(), Hit)));
		ASSERT_THAT(IsTrue(Hit.Actor.Get() == &Wall));
		ASSERT_THAT(AreEqual(static_cast<uint64>(1), Sweeper.GetQueryCount()));
	}

	TEST_METHOD(PawnBeforeWallCannotMaskWall)
	{
		FActorTestSpawner Spawner;
		ACharacter& Pawn = Spawner.SpawnActor<ACharacter>();
		Pawn.SetActorLocation(FVector(30.0f, 0.0f, 0.0f));
		AActor& Wall = AddBlocker(Spawner, 70.0f);
		FLightCamsWorldSweeper Sweeper(&Spawner.GetWorld());
		FLightCamsSweepHit Hit;
		ASSERT_THAT(IsTrue(Sweeper.Sweep(WorldRequest(), Hit)));
		ASSERT_THAT(IsTrue(Hit.Actor.Get() == &Wall));
		ASSERT_THAT(AreEqual(static_cast<uint64>(1), Sweeper.GetQueryCount()));
	}

	TEST_METHOD(TaggedActorBeforeWallCannotMaskWall)
	{
		FActorTestSpawner Spawner;
		AActor& Tagged = AddBlocker(Spawner, 30.0f, true);
		AActor& Wall = AddBlocker(Spawner, 70.0f);
		FLightCamsWorldSweeper Sweeper(&Spawner.GetWorld());
		FLightCamsSweepHit Hit;
		ASSERT_THAT(IsTrue(Sweeper.Sweep(WorldRequest(), Hit)));
		ASSERT_THAT(IsTrue(Hit.Actor.Get() == &Wall));
		ASSERT_THAT(IsTrue(Tagged.ActorHasTag(TEXT("IgnoreCameraCollision"))));
		ASSERT_THAT(AreEqual(static_cast<uint64>(1), Sweeper.GetQueryCount()));
	}

	TEST_METHOD(IgnoreScanIsSharedPerFrameAndRedoneWhenActorsChange)
	{
		FActorTestSpawner Spawner;
		AActor& Wall = AddBlocker(Spawner, 70.0f);
		FLightCamsWorldSweeper First(&Spawner.GetWorld());
		FLightCamsWorldSweeper Second(&Spawner.GetWorld());
		ULightCamsCollisionCache* Cache = Spawner.GetWorld().GetSubsystem<ULightCamsCollisionCache>();
		ASSERT_THAT(IsNotNull(Cache));
		FLightCamsSweepHit Hit;
		const uint64 Before = Cache->GetRebuildCount();
		First.Sweep(WorldRequest(), Hit);
		Second.Sweep(WorldRequest(), Hit);
		ASSERT_THAT(AreEqual(Before + 1, Cache->GetRebuildCount()));
		// A tagged blocker spawned after the scan, in the same frame, is still seen: the actor count changed.
		AddBlocker(Spawner, 30.0f, true);
		ASSERT_THAT(IsTrue(First.Sweep(WorldRequest(), Hit)));
		ASSERT_THAT(IsTrue(Hit.Actor.Get() == &Wall));
		ASSERT_THAT(AreEqual(Before + 2, Cache->GetRebuildCount()));
	}

	TEST_METHOD(IgnoredTargetAndEmptyRayCountOnlySceneSweeps)
	{
		FActorTestSpawner Spawner;
		AActor& Target = AddBlocker(Spawner, 30.0f);
		FLightCamsWorldSweeper Sweeper(&Spawner.GetWorld());
		FLightCamsSweepHit Hit;
		ASSERT_THAT(IsFalse(Sweeper.Sweep(WorldRequest(&Target), Hit)));
		ASSERT_THAT(AreEqual(static_cast<uint64>(1), Sweeper.GetQueryCount()));
		Target.SetActorLocation(FVector(-30.0f, 0.0f, 0.0f));
		ASSERT_THAT(IsFalse(Sweeper.Sweep(WorldRequest(), Hit)));
		ASSERT_THAT(AreEqual(static_cast<uint64>(2), Sweeper.GetQueryCount()));
	}
};
#endif
