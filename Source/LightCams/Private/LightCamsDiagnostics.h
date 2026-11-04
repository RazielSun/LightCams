// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "HAL/LowLevelMemTracker.h"
#include "Stats/Stats.h"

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
	void SetLiveModes(int32 Count);
	void AddQuery();
	void AddProbe();
	void DumpComponent(const ULightCamsComponent& Component);
}
