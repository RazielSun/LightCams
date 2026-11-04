// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsWorldSweeper.h"
#include "LightCamsDiagnostics.h"

#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "WorldCollision.h"

namespace LightCamsWorldSweeperPrivate
{
	const FName IgnoreCameraCollision(TEXT("IgnoreCameraCollision"));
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
	for (TActorIterator<AActor> It(QueryWorld); It; ++It)
	{
		if (It->ActorHasTag(LightCamsWorldSweeperPrivate::IgnoreCameraCollision))
		{
			Params.AddIgnoredActor(*It);
		}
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
			|| Actor->ActorHasTag(LightCamsWorldSweeperPrivate::IgnoreCameraCollision))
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
	return NearestTime != TNumericLimits<float>::Max();
}
