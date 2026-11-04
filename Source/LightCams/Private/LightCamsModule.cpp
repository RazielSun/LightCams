// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsModule.h"

#include "LightCamsComponent.h"
#include "LightCamsDiagnostics.h"
#include "LightCamsLog.h"
#include "HAL/IConsoleManager.h"
#include "Stats/Stats.h"
#include "UObject/UObjectIterator.h"
#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY(LogLightCams);
DEFINE_STAT(STAT_LightCams_Evaluate);
DEFINE_STAT(STAT_LightCams_Solve);
DEFINE_STAT(STAT_LightCams_Live);
DEFINE_STAT(STAT_LightCams_Stages);
DEFINE_STAT(STAT_LightCams_Queries);
DEFINE_STAT(STAT_LightCams_Probes);

namespace LightCamsDiagnostics
{
#if !UE_BUILD_SHIPPING
	static TAutoConsoleVariable<int32> CVarDebug(
		TEXT("lightcams.Debug"), 0, TEXT("Draw LightCams runtime rows in the viewport (0/1)."), ECVF_Default);
#endif

	bool IsScreenDebugEnabled()
	{
#if !UE_BUILD_SHIPPING
		return CVarDebug.GetValueOnGameThread() != 0;
#else
		return false;
#endif
	}

	void SetLiveModes(int32 Count) { SET_DWORD_STAT(STAT_LightCams_Live, Count); }
	void AddQuery() { INC_DWORD_STAT(STAT_LightCams_Queries); }
	void AddProbe() { INC_DWORD_STAT(STAT_LightCams_Probes); }

	void DumpComponent(const ULightCamsComponent& Component)
	{
		FLightCamsSnapshot Snapshot;
		Component.GetSnapshot(Snapshot);
		UE_LOG(LogLightCams, Display, TEXT("LightCams %s: rig=%s top=%s live=%d cache=%d arenas=%d+%d requests=%d queries=%llu eval=%llu stages=%llu"),
			*GetNameSafe(&Component), *GetNameSafe(Component.GetRig()), *GetNameSafe(Component.GetTopMode()),
			Snapshot.Memory.LiveNum, Snapshot.Memory.CachedModeNum, Snapshot.Memory.ModeArenaBytes,
			Snapshot.Memory.RigArenaBytes, Snapshot.Memory.RequestNum,
			static_cast<unsigned long long>(Component.GetCollisionQueryCount()),
			static_cast<unsigned long long>(Snapshot.Counters.Evaluations),
			static_cast<unsigned long long>(Snapshot.Counters.StageEvaluations));
	}

#if !UE_BUILD_SHIPPING
	void ForEachInWorld(UWorld* World, TFunctionRef<void(ULightCamsComponent&)> Visitor)
	{
		if (!World) return;
		for (TObjectIterator<ULightCamsComponent> It; It; ++It)
		{
			if (It->GetWorld() == World && !It->IsUnreachable()) Visitor(**It);
		}
	}

	FAutoConsoleCommandWithWorld CCmdDump(
		TEXT("lightcams.Dump"), TEXT("Log LightCams components in this console world."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			int32 Count = 0;
			ForEachInWorld(World, [&Count](ULightCamsComponent& Component) { Component.DumpToLog(); ++Count; });
			UE_LOG(LogLightCams, Display, TEXT("lightcams.Dump: %d component(s)."), Count);
		}));

	FAutoConsoleCommandWithWorldAndArgs CCmdForce(
		TEXT("lightcams.Force"), TEXT("Force an exact loaded mode object/name in this world; no argument clears."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() > 1) { UE_LOG(LogLightCams, Warning, TEXT("lightcams.Force accepts zero or one mode name.")); return; }
			if (Args.IsEmpty())
			{
				ForEachInWorld(World, [](ULightCamsComponent& Component) { Component.ClearRequest(&Component); });
				UE_LOG(LogLightCams, Display, TEXT("lightcams.Force: cleared."));
				return;
			}
			TArray<ULightCamsModeAsset*> Matches;
			for (TObjectIterator<ULightCamsModeAsset> It; It; ++It)
			{
				if (It->GetName() == Args[0] || It->GetPathName() == Args[0]) Matches.Add(*It);
			}
			if (Matches.Num() != 1)
			{
				UE_LOG(LogLightCams, Warning, TEXT("lightcams.Force: '%s' matched %d loaded mode assets."), *Args[0], Matches.Num());
				return;
			}
			ForEachInWorld(World, [Mode = Matches[0]](ULightCamsComponent& Component) { Component.RequestMode(&Component, Mode, MAX_int32); });
			UE_LOG(LogLightCams, Display, TEXT("lightcams.Force: %s."), *Matches[0]->GetPathName());
		}));
#endif
}

IMPLEMENT_MODULE(FLightCamsModule, LightCams)
