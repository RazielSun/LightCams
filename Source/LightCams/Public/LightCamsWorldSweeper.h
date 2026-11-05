// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "Engine/HitResult.h"
#include "LightCamsRuntime.h"
#include "Subsystems/WorldSubsystem.h"
#include "LightCamsWorldSweeper.generated.h"

class UWorld;

/**
 * Actors tagged IgnoreCameraCollision, gathered once per engine frame (or when the actor count changes) and shared by
 * every camera sweep in the world. A tag added mid-frame to an existing actor counts from the next frame.
 * Prefer a camera-channel Ignore response on such geometry: it costs nothing and needs no tag.
 */
UCLASS()
class LIGHTCAMS_API ULightCamsCollisionCache : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static const FName IgnoreTag;

	const TArray<const AActor*>& GetIgnoredActors();
	/** Forces the next GetIgnoredActors to rescan the world. */
	void Invalidate() { BuiltFrame = MAX_uint64; }
	uint64 GetRebuildCount() const { return RebuildCount; }

private:
	TArray<const AActor*> Ignored;
	uint64 BuiltFrame = MAX_uint64;
	int32 BuiltActorCount = -1;
	uint64 RebuildCount = 0;
};

/** One multi-hit camera sweep. Ignored actors are excluded before the scene query. */
class LIGHTCAMS_API FLightCamsWorldSweeper final : public ILightCamsSweeper
{
public:
	explicit FLightCamsWorldSweeper(UWorld* InWorld = nullptr);
	virtual ~FLightCamsWorldSweeper() override;

	void SetWorld(UWorld* InWorld);
	void ResetCounters() { QueryCount = 0; }
	uint64 GetQueryCount() const { return QueryCount; }
	virtual bool Sweep(const FLightCamsSweepRequest& Request, FLightCamsSweepHit& OutHit) override;

private:
	TWeakObjectPtr<UWorld> World;
	TArray<FHitResult> Hits;
	uint64 QueryCount = 0;
};
