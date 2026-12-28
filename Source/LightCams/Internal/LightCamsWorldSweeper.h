// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "Engine/HitResult.h"
#include "LightCamsRuntime.h"
#include "Subsystems/WorldSubsystem.h"
#include "LightCamsWorldSweeper.generated.h"

class UWorld;

/**
 * Actors tagged IgnoreCameraCollision, shared by every camera sweep in the world. The world is scanned once, on first
 * use (or after Invalidate); after that the list only learns: a tagged actor a sweep runs into is added (that sweep
 * goes again without it), and actors that are gone or lost the tag drop out once per frame. No sweep pays for a scan
 * of the world. Prefer a camera-channel Ignore response on such geometry: it costs nothing and needs no tag.
 */
UCLASS()
class LIGHTCAMS_API ULightCamsCollisionCache : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static const FName IgnoreTag;

	/** The known tagged actors, all alive and still tagged; valid until the next call. */
	const TArray<const AActor*>& GetIgnoredActors();
	/** A tagged actor found by a sweep. */
	void Note(const AActor* Actor);
	/** Forces the next GetIgnoredActors to rescan the world. */
	void Invalidate() { bScanned = false; }
	/** Full scans of the world so far. */
	uint64 GetRebuildCount() const { return RebuildCount; }

private:
	TArray<TWeakObjectPtr<const AActor>> Known;
	TArray<const AActor*> Ignored;
	uint64 PrunedFrame = MAX_uint64;
	uint64 RebuildCount = 0;
	bool bScanned = false;
};

/**
 * One camera sweep: a multi-hit sweep on the camera channel where pawn capsules only overlap. A blocking hit that must
 * not count (a pawn whose body is no capsule, such as a ragdoll or a vehicle, unless the request lets pawns block, or a
 * tagged actor) stopped the query before the walls behind it, so the query goes again without that actor (a few times
 * at most): every query counts. Such pawns are remembered for a second and left out of the first query from then on, so
 * a vehicle in front of the camera costs one query, not two, per frame. When the retries run out with such an actor
 * still in the way, the ray counts as blocked there: the camera never takes unknown space behind it for free.
 */
class LIGHTCAMS_API FLightCamsWorldSweeper final : public ILightCamsSweeper
{
public:
	explicit FLightCamsWorldSweeper(UWorld* InWorld = nullptr);
	virtual ~FLightCamsWorldSweeper() override;

	void SetWorld(UWorld* InWorld);
	/**
	 * Actors every sweep of this sweeper goes through until the next call (an empty list clears): geometry the camera's
	 * target is passing through on purpose, such as the obstacle of a climb.
	 */
	void SetIgnoredActors(TConstArrayView<const AActor*> Actors);
	void ResetCounters() { QueryCount = 0; }
	uint64 GetQueryCount() const { return QueryCount; }
	virtual bool Sweep(const FLightCamsSweepRequest& Request, FLightCamsSweepHit& OutHit) override;

private:
	/** A pawn a sweep went through, and the frame it last did. */
	struct FRememberedPawn
	{
		TWeakObjectPtr<const AActor> Actor;
		uint64 Frame = 0;
	};
	/** Frames a pawn stays left out of the first query after the last sweep that ran into it. */
	static constexpr uint64 RememberFrames = 60;

	TWeakObjectPtr<UWorld> World;
	TArray<FHitResult> Hits;
	TArray<FRememberedPawn, TInlineAllocator<4>> RememberedPawns;
	TArray<TWeakObjectPtr<const AActor>, TInlineAllocator<4>> IgnoredActors;
	uint64 QueryCount = 0;
};
