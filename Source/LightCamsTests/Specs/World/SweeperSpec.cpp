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

	/** A pawn whose blocking body is a box on the physics channel (a vehicle, a ragdoll): not a capsule the sweep overlaps. */
	APawn& AddBodyPawn(FActorTestSpawner& Spawner, float X)
	{
		APawn& Pawn = Spawner.SpawnActor<APawn>();
		UBoxComponent* Body = NewObject<UBoxComponent>(&Pawn);
		Pawn.SetRootComponent(Body);
		Body->SetBoxExtent(FVector(2.0f, 50.0f, 50.0f));
		Body->SetCollisionProfileName(TEXT("PhysicsActor"));
		Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Body->RegisterComponent();
		Pawn.SetActorLocation(FVector(X, 0.0f, 0.0f));
		return Pawn;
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

	TEST_METHOD(IgnoredActorsLetTheSweepThroughUntilCleared)
	{
		FActorTestSpawner Spawner;
		AActor& Near = AddBlocker(Spawner, 40.0f);
		AActor& Far = AddBlocker(Spawner, 70.0f);
		FLightCamsWorldSweeper Sweeper(&Spawner.GetWorld());
		const AActor* Ignored[] = { &Near };
		Sweeper.SetIgnoredActors(Ignored);
		FLightCamsSweepHit Hit;
		ASSERT_THAT(IsTrue(Sweeper.Sweep(WorldRequest(), Hit)));
		ASSERT_THAT(IsTrue(Hit.Actor.Get() == &Far));
		Sweeper.SetIgnoredActors({});
		ASSERT_THAT(IsTrue(Sweeper.Sweep(WorldRequest(), Hit)));
		ASSERT_THAT(IsTrue(Hit.Actor.Get() == &Near));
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

	TEST_METHOD(IgnoreScanIsSharedAndLearnsTaggedActorsFromHits)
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
		// A tagged blocker spawned after the scan is learnt from the sweep that runs into it: no second scan.
		AddBlocker(Spawner, 30.0f, true);
		ASSERT_THAT(IsTrue(First.Sweep(WorldRequest(), Hit)));
		ASSERT_THAT(IsTrue(Hit.Actor.Get() == &Wall));
		ASSERT_THAT(AreEqual(static_cast<uint64>(3), First.GetQueryCount()));
		ASSERT_THAT(IsTrue(Second.Sweep(WorldRequest(), Hit) && Hit.Actor.Get() == &Wall));
		ASSERT_THAT(AreEqual(static_cast<uint64>(2), Second.GetQueryCount()));
		ASSERT_THAT(AreEqual(Before + 1, Cache->GetRebuildCount()));
	}

	/** The ignore list is not a scan of the whole world every frame. */
	TEST_METHOD(TheIgnoreListIsNotRebuiltEveryFrame)
	{
		const uint64 SavedFrame = GFrameCounter;
		FActorTestSpawner Spawner;
		AActor& Wall = AddBlocker(Spawner, 70.0f);
		FLightCamsWorldSweeper Sweeper(&Spawner.GetWorld());
		ULightCamsCollisionCache* Cache = Spawner.GetWorld().GetSubsystem<ULightCamsCollisionCache>();
		ASSERT_THAT(IsNotNull(Cache));
		const uint64 Before = Cache->GetRebuildCount();
		FLightCamsSweepHit Hit;
		bool bAlwaysWall = true;
		for (int32 Frame = 0; Frame < 10; ++Frame)
		{
			++GFrameCounter;
			bAlwaysWall &= Sweeper.Sweep(WorldRequest(), Hit) && Hit.Actor.Get() == &Wall;
		}
		GFrameCounter = SavedFrame;
		ASSERT_THAT(IsTrue(bAlwaysWall));
		ASSERT_THAT(IsTrue(Cache->GetRebuildCount() - Before <= 1, *FString::Printf(TEXT("%llu world scans in 10 frames"), Cache->GetRebuildCount() - Before)));
	}

	/** A pawn whose blocking body is not a capsule (a ragdoll, a vehicle) never hides the wall behind it. */
	TEST_METHOD(ANonCapsulePawnBeforeAWallCannotMaskTheWall)
	{
		FActorTestSpawner Spawner;
		APawn& Pawn = Spawner.SpawnActor<APawn>();
		UBoxComponent* Body = NewObject<UBoxComponent>(&Pawn);
		Pawn.SetRootComponent(Body);
		Body->SetBoxExtent(FVector(5.0f, 50.0f, 50.0f));
		// A physics body blocks the camera channel; the sweep's Pawn-overlap response does not cover it.
		Body->SetCollisionProfileName(TEXT("PhysicsActor"));
		Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Body->RegisterComponent();
		Pawn.SetActorLocation(FVector(30.0f, 0.0f, 0.0f));
		AActor& Wall = AddBlocker(Spawner, 70.0f);
		FLightCamsWorldSweeper Sweeper(&Spawner.GetWorld());
		FLightCamsSweepHit Hit;
		ASSERT_THAT(IsTrue(Sweeper.Sweep(WorldRequest(), Hit), TEXT("the wall behind the pawn was missed")));
		ASSERT_THAT(IsTrue(Hit.Actor.Get() == &Wall));
	}

	/** More pass-through bodies than retries in front of a wall: the ray stops at the last one, never "free". */
	TEST_METHOD(RetriesThatRunOutCountTheBodyInTheWay)
	{
		FActorTestSpawner Spawner;
		for (int32 Index = 0; Index < 6; ++Index) { AddBodyPawn(Spawner, 10.0f + 8.0f * Index); }
		AddBlocker(Spawner, 70.0f);
		FLightCamsWorldSweeper Sweeper(&Spawner.GetWorld());
		FLightCamsSweepHit Hit;
		ASSERT_THAT(IsTrue(Sweeper.Sweep(WorldRequest(), Hit), TEXT("the space behind the bodies was taken as free")));
		ASSERT_THAT(IsTrue(Hit.Location.X < 70.0));
	}

	/** A vehicle in front of the camera costs one query per frame once a sweep went through it. */
	TEST_METHOD(APawnTheSweepWentThroughIsLeftOutNextFrame)
	{
		const uint64 SavedFrame = GFrameCounter;
		FActorTestSpawner Spawner;
		AddBodyPawn(Spawner, 30.0f);
		AActor& Wall = AddBlocker(Spawner, 70.0f);
		FLightCamsWorldSweeper Sweeper(&Spawner.GetWorld());
		FLightCamsSweepHit Hit;
		ASSERT_THAT(IsTrue(Sweeper.Sweep(WorldRequest(), Hit) && Hit.Actor.Get() == &Wall));
		ASSERT_THAT(AreEqual(static_cast<uint64>(2), Sweeper.GetQueryCount()));
		++GFrameCounter;
		const bool bWall = Sweeper.Sweep(WorldRequest(), Hit) && Hit.Actor.Get() == &Wall;
		const uint64 Queries = Sweeper.GetQueryCount();
		GFrameCounter = SavedFrame;
		ASSERT_THAT(IsTrue(bWall));
		ASSERT_THAT(AreEqual(static_cast<uint64>(3), Queries));
	}

	/** A solver that lets pawns block stops at a vehicle's body. */
	TEST_METHOD(PawnsBlockWhenTheRequestSaysSo)
	{
		FActorTestSpawner Spawner;
		APawn& Vehicle = AddBodyPawn(Spawner, 30.0f);
		AddBlocker(Spawner, 70.0f);
		FLightCamsWorldSweeper Sweeper(&Spawner.GetWorld());
		FLightCamsSweepRequest Request = WorldRequest();
		Request.bPawnsBlock = true;
		FLightCamsSweepHit Hit;
		ASSERT_THAT(IsTrue(Sweeper.Sweep(Request, Hit)));
		ASSERT_THAT(IsTrue(Hit.Actor.Get() == &Vehicle));
		ASSERT_THAT(AreEqual(static_cast<uint64>(1), Sweeper.GetQueryCount()));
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
