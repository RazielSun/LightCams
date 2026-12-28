// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsWorldSweeper.h"
#include "LightCamsDiagnostics.h"

#include "DrawDebugHelpers.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "WorldCollision.h"

const FName ULightCamsCollisionCache::IgnoreTag(TEXT("IgnoreCameraCollision"));

const TArray<const AActor*>& ULightCamsCollisionCache::GetIgnoredActors()
{
	if (!bScanned)
	{
		bScanned = true;
		++RebuildCount;
		Known.Reset();
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			if (It->ActorHasTag(IgnoreTag)) { Known.Add(*It); }
		}
		PrunedFrame = MAX_uint64;
	}
	if (PrunedFrame != GFrameCounter)
	{
		// The raw list the queries take holds only live, still tagged actors: rebuilt from the weak one once per frame.
		PrunedFrame = GFrameCounter;
		Known.RemoveAllSwap([](const TWeakObjectPtr<const AActor>& Actor) { return !Actor.IsValid() || !Actor->ActorHasTag(IgnoreTag); });
		Ignored.Reset(Known.Num());
		for (const TWeakObjectPtr<const AActor>& Actor : Known) { Ignored.Add(Actor.Get()); }
	}
	return Ignored;
}

void ULightCamsCollisionCache::Note(const AActor* Actor)
{
	if (Actor && Actor->ActorHasTag(IgnoreTag) && !Known.Contains(Actor))
	{
		Known.Add(Actor);
		Ignored.AddUnique(Actor);
	}
}

FLightCamsWorldSweeper::FLightCamsWorldSweeper(UWorld* InWorld) : World(InWorld) {}

FLightCamsWorldSweeper::~FLightCamsWorldSweeper() = default;

void FLightCamsWorldSweeper::SetWorld(UWorld* InWorld)
{
	World = InWorld;
}

void FLightCamsWorldSweeper::SetIgnoredActors(TConstArrayView<const AActor*> Actors)
{
	IgnoredActors.Reset();
	for (const AActor* Actor : Actors)
	{
		if (Actor) IgnoredActors.AddUnique(Actor);
	}
}

bool FLightCamsWorldSweeper::Sweep(const FLightCamsSweepRequest& Request, FLightCamsSweepHit& OutHit)
{
	OutHit = {};
	UWorld* QueryWorld = World.Get();
	if (!QueryWorld || Request.Start.ContainsNaN() || Request.End.ContainsNaN()
		|| !FMath::IsFinite(Request.Radius) || Request.Radius < 0.0f)
	{
		return false;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(LightCamsCameraSweep), false);
	if (AActor* Target = Request.IgnoredTarget.Get()) { Params.AddIgnoredActor(Target); }
	if (AActor* Also = Request.AlsoIgnored.Get()) { Params.AddIgnoredActor(Also); }
	for (const TWeakObjectPtr<const AActor>& Ignored : IgnoredActors)
	{
		if (const AActor* Actor = Ignored.Get()) { Params.AddIgnoredActor(Actor); }
	}
	ULightCamsCollisionCache* Cache = QueryWorld->GetSubsystem<ULightCamsCollisionCache>();
	if (Cache)
	{
		Params.AddIgnoredActors(Cache->GetIgnoredActors());
	}
	// Pawns earlier sweeps went through stay out of the first query for a while (a vehicle in front of the camera).
	RememberedPawns.RemoveAllSwap([](const FRememberedPawn& Pawn) { return !Pawn.Actor.IsValid() || GFrameCounter > Pawn.Frame + RememberFrames; });
	if (!Request.bPawnsBlock)
	{
		for (const FRememberedPawn& Pawn : RememberedPawns) { Params.AddIgnoredActor(Pawn.Actor.Get()); }
	}
	FCollisionResponseParams Response;
	Response.CollisionResponse.SetResponse(ECC_Pawn, ECR_Overlap);

	float NearestTime = TNumericLimits<float>::Max();
	// A blocking hit that must not count ends the multi-sweep before the walls behind it: go again without its actor.
	constexpr int32 MaxQueries = 4;
	FHitResult SkippedHit;
	bool bSkippedLast = false;
	for (int32 Query = 0; Query < MaxQueries; ++Query)
	{
		Hits.Reset();
		++QueryCount;
		LightCamsDiagnostics::AddQuery();
		QueryWorld->SweepMultiByChannel(Hits, Request.Start, Request.End, FQuat::Identity, ECC_Camera,
			FCollisionShape::MakeSphere(Request.Radius), Params, Response);

		const AActor* Skipped = nullptr;
		for (const FHitResult& Hit : Hits)
		{
			AActor* Actor = Hit.GetActor();
			if (!Hit.bBlockingHit || !Actor)
			{
				continue;
			}
			const bool bPassThroughPawn = !Request.bPawnsBlock && Actor->IsA<APawn>();
			if (bPassThroughPawn || Actor->ActorHasTag(ULightCamsCollisionCache::IgnoreTag))
			{
				Skipped = Actor;
				SkippedHit = Hit;
				continue;
			}
			if (Hit.Time < NearestTime)
			{
				NearestTime = Hit.Time;
				OutHit.Time = Hit.Time;
				OutHit.Location = Hit.Location;
				OutHit.Normal = Hit.Normal;
				OutHit.Actor = Actor;
			}
		}
		bSkippedLast = Skipped != nullptr;
		if (NearestTime != TNumericLimits<float>::Max() || !Skipped)
		{
			break;
		}
		Params.AddIgnoredActor(Skipped);
		if (Cache) { Cache->Note(Skipped); }
		if (Skipped->IsA<APawn>())
		{
			FRememberedPawn* Known = RememberedPawns.FindByPredicate([Skipped](const FRememberedPawn& Pawn) { return Pawn.Actor.Get() == Skipped; });
			if (!Known) { Known = &RememberedPawns.AddDefaulted_GetRef(); Known->Actor = Skipped; }
			Known->Frame = GFrameCounter;
		}
	}
	if (NearestTime == TNumericLimits<float>::Max() && bSkippedLast)
	{
		// Out of retries with something still in the way: what lies behind it is unknown, so the ray stops there.
		NearestTime = SkippedHit.Time;
		OutHit.Time = SkippedHit.Time;
		OutHit.Location = SkippedHit.Location;
		OutHit.Normal = SkippedHit.Normal;
		OutHit.Actor = SkippedHit.GetActor();
	}	const bool bHit = NearestTime != TNumericLimits<float>::Max();
#if ENABLE_DRAW_DEBUG
	if (LightCamsDiagnostics::IsDrawEnabled())
	{
		// Green for a free ray, red up to the blocking hit; the sphere is the swept radius at the end.
		const FVector End = bHit ? OutHit.Location : Request.End;
		DrawDebugLine(QueryWorld, Request.Start, End, bHit ? FColor::Red : FColor::Green, false, -1.0f, 0, 0.5f);
		DrawDebugSphere(QueryWorld, End, FMath::Max(Request.Radius, 1.0f), 8, bHit ? FColor::Red : FColor::Green, false, -1.0f);
	}
#endif
	return bHit;
}
