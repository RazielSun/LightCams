// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "Containers/Array.h"
#include "Containers/UnrealString.h"
#include "HAL/LowLevelMemTracker.h"
#include "Stats/Stats.h"

class AHUD;
class FDebugDisplayInfo;
class UCanvas;
class ULightCamsComponent;

DECLARE_STATS_GROUP(TEXT("LightCams"), STATGROUP_LightCams, STATCAT_Advanced);
DECLARE_CYCLE_STAT_EXTERN(TEXT("Evaluate"), STAT_LightCams_Evaluate, STATGROUP_LightCams, LIGHTCAMS_API);
DECLARE_CYCLE_STAT_EXTERN(TEXT("Solve"), STAT_LightCams_Solve, STATGROUP_LightCams, LIGHTCAMS_API);
DECLARE_DWORD_COUNTER_STAT_EXTERN(TEXT("Live modes"), STAT_LightCams_Live, STATGROUP_LightCams, LIGHTCAMS_API);
DECLARE_DWORD_COUNTER_STAT_EXTERN(TEXT("Stages"), STAT_LightCams_Stages, STATGROUP_LightCams, LIGHTCAMS_API);
DECLARE_DWORD_COUNTER_STAT_EXTERN(TEXT("Queries"), STAT_LightCams_Queries, STATGROUP_LightCams, LIGHTCAMS_API);
DECLARE_DWORD_COUNTER_STAT_EXTERN(TEXT("Probes"), STAT_LightCams_Probes, STATGROUP_LightCams, LIGHTCAMS_API);
LLM_DECLARE_TAG(LightCams_State);

namespace LightCamsDiagnostics
{
	bool IsScreenDebugEnabled();
	/** lightcams.DrawProbes: world lines for camera sweeps and the pivot. Never in Shipping. */
	bool IsDrawEnabled();
	/** lightcams.LogCollision: one log line per frame from every collision solver. Never in Shipping. */
	bool IsCollisionLogEnabled();
	/** The component's state as text lines: rig, pose, pitch, hold, live stack, requests, parameters, applied hints. */
	void DescribeComponent(const ULightCamsComponent& Component, TArray<FString>& OutLines);
	void SetLiveModes(int32 Count);
	void AddQuery();
	void AddProbe();
	void DumpComponent(const ULightCamsComponent& Component);
#if !UE_BUILD_SHIPPING
	/** `ShowDebug LightCams`: the state of the component that makes the HUD owner's view; the module registers it. */
	void ShowDebug(AHUD* HUD, UCanvas* Canvas, const FDebugDisplayInfo& DisplayInfo, float& YL, float& YPos);
#endif
}
