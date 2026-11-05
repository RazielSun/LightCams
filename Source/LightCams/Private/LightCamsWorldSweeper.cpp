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
	UWorld* World = GetWorld();
	const int32 ActorCount = World ? World->GetActorCount() : 0;
	if (BuiltFrame != GFrameCounter || BuiltActorCount != ActorCount)
	{
		BuiltFrame = GFrameCounter;
		BuiltActorCount = ActorCount;
		++RebuildCount;
		Ignored.Reset();
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->ActorHasTag(IgnoreTag)) { Ignored.Add(*It); }
		}
	}
	return Ignored;
}

FLightCamsWorldSweeper::FLightCamsWorldSweeper(UWorld* InWorld) : World(InWorld) {}

FLightCamsWorldSweeper::~FLightCamsWorldSweeper() = default;

void FLightCamsWorldSweeper::SetWorld(UWorld* InWorld)
{
	World = InWorld;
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
	if (ULightCamsCollisionCache* Cache = QueryWorld->GetSubsystem<ULightCamsCollisionCache>())
	{
		Params.AddIgnoredActors(Cache->GetIgnoredActors());
	}
	FCollisionResponseParams Response;
	Response.CollisionResponse.SetResponse(ECC_Pawn, ECR_Overlap);
	Hits.Reset();
	++QueryCount;
	LightCamsDiagnostics::AddQuery();
	QueryWorld->SweepMultiByChannel(Hits, Request.Start, Request.End, FQuat::Identity, ECC_Camera,
		FCollisionShape::MakeSphere(Request.Radius), Params, Response);

	float NearestTime = TNumericLimits<float>::Max();
	for (const FHitResult& Hit : Hits)
	{
		AActor* Actor = Hit.GetActor();
		if (!Hit.bBlockingHit || !Actor || Actor->IsA<APawn>()
			|| Actor->ActorHasTag(ULightCamsCollisionCache::IgnoreTag))
		{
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
	const bool bHit = NearestTime != TNumericLimits<float>::Max();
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
