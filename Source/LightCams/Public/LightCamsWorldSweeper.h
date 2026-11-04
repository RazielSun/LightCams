// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "LightCamsRuntime.h"

class UWorld;

/** One multi-hit camera sweep. Ignored actors are excluded before the scene query. */
class LIGHTCAMS_API FLightCamsWorldSweeper final : public ILightCamsSweeper
{
public:
	explicit FLightCamsWorldSweeper(UWorld* InWorld = nullptr) : World(InWorld) {}

	void SetWorld(UWorld* InWorld) { World = InWorld; }
	void ResetCounters() { QueryCount = 0; }
	uint64 GetQueryCount() const { return QueryCount; }
	virtual bool Sweep(const FLightCamsSweepRequest& Request, FLightCamsSweepHit& OutHit) override;

private:
	TWeakObjectPtr<UWorld> World;
	TArray<struct FHitResult> Hits;
	uint64 QueryCount = 0;
};
