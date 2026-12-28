// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsDiagnostics.h"

#include "LightCamsComponent.h"
#include "LightCamsHint.h"
#include "LightCamsLog.h"
#include "Camera/PlayerCameraManager.h"
#include "DisplayDebugHelpers.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Stats/Stats.h"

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
	static TAutoConsoleVariable<int32> CVarDraw(
		TEXT("lightcams.DrawProbes"), 0, TEXT("Draw LightCams collision sweeps (green free, red blocked) in the world (0/1)."), ECVF_Default);
	static TAutoConsoleVariable<int32> CVarLogCollision(
		TEXT("lightcams.LogCollision"), 0, TEXT("Log one LogLightCams line per frame from every collision solver: view, steering, distance, probes and what they hit (0/1)."), ECVF_Default);
#endif

	bool IsCollisionLogEnabled()
	{
#if !UE_BUILD_SHIPPING
		return CVarLogCollision.GetValueOnGameThread() != 0;
#else
		return false;
#endif
	}

	bool IsDrawEnabled()
	{
#if !UE_BUILD_SHIPPING
		return CVarDraw.GetValueOnGameThread() != 0;
#else
		return false;
#endif
	}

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
		TArray<FString> Lines;
		DescribeComponent(Component, Lines);
		for (int32 Index = 1; Index < Lines.Num(); ++Index)
		{
			UE_LOG(LogLightCams, Display, TEXT("  %s"), *Lines[Index]);
		}
	}

	void DescribeComponent(const ULightCamsComponent& Component, TArray<FString>& OutLines)
	{
		FLightCamsSnapshot Snapshot;
		Component.GetSnapshot(Snapshot);
		const ULightCamsRigAsset* Configured = Component.GetConfiguredRig();
		FString Rig = GetNameSafe(Component.GetRig());
		if (Configured && Configured != Component.GetRig()) { Rig += FString::Printf(TEXT(" (configured %s rejected)"), *Configured->GetName()); }
		if (Component.IsRigLoading()) { Rig += TEXT(", loading another"); }
		OutLines.Add(FString::Printf(TEXT("LightCams %s on %s: rig %s"), *Component.GetName(), *GetNameSafe(Component.GetOwner()), *Rig));
		FLightCamsPose Base;
		if (Component.TryGetBasePose(Base))
		{
			const FString Ortho = Base.OrthoWidth > 0.0f ? FString::Printf(TEXT(" ortho %.0f"), Base.OrthoWidth) : FString();
			OutLines.Add(FString::Printf(TEXT("view %s %s fov %.1f%s, target %s"), *Component.GetComponentLocation().ToCompactString(),
				*Component.GetComponentRotation().ToCompactString(), Component.FieldOfView, *Ortho, *GetNameSafe(Component.GetTarget())));
		}
		const FString Hold = Snapshot.HoldRemaining > 0.0f ? FString::Printf(TEXT(", top held %.2f s"), Snapshot.HoldRemaining) : FString();
		OutLines.Add(FString::Printf(TEXT("pitch desired [%.1f, %.1f] effective [%.1f, %.1f]%s"), Snapshot.DesiredPitch.Min,
			Snapshot.DesiredPitch.Max, Snapshot.EffectivePitch.Min, Snapshot.EffectivePitch.Max, *Hold));
		for (int32 Index = Snapshot.Live.Num() - 1; Index >= 0; --Index)
		{
			const FLightCamsSnapshotEntry& Entry = Snapshot.Live[Index];
			OutLines.Add(FString::Printf(TEXT("%s %s [%s] weight %.2f, contributes %.2f"), Index == Snapshot.Live.Num() - 1 ? TEXT("top ") : TEXT("live"),
				*Entry.Name.ToString(), *Entry.Tag.ToString(), Entry.Weight, Entry.Contribution));
		}
		for (const FLightCamsSnapshotRequest& Request : Snapshot.Requests)
		{
			OutLines.Add(FString::Printf(TEXT("request %s -> %s, priority %d"), *Request.Requester.ToString(), *Request.Mode.ToString(), Request.Priority));
		}
		for (const TPair<FGameplayTag, float>& Param : Snapshot.Params)
		{
			// Who holds the value: gameplay's base, then each override on top.
			FString Holders;
			const TPair<FGameplayTag, float>* Gameplay = Snapshot.ParamBase.FindByPredicate([&Param](const TPair<FGameplayTag, float>& Pair) { return Pair.Key == Param.Key; });
			if (Gameplay) { Holders = FString::Printf(TEXT("base %.3f"), Gameplay->Value); }
			for (const FLightCamsSnapshotParamOverride& Override : Snapshot.ParamOverrides)
			{
				if (Override.Name != Param.Key) continue;
				Holders += FString::Printf(TEXT("%s%s %.3f x%.2f"), Holders.IsEmpty() ? TEXT("") : TEXT("; "), *Override.Source.ToString(), Override.Value, Override.Weight);
			}
			OutLines.Add(FString::Printf(TEXT("param %s = %.3f (%s)"), *Param.Key.ToString(), Param.Value, *Holders));
		}
		if (const ULightCamsHintSubsystem* Hints = Component.GetWorld() ? Component.GetWorld()->GetSubsystem<ULightCamsHintSubsystem>() : nullptr)
		{
			TArray<ALightCamsHint*> Applied;
			Hints->GetApplied(&Component, Applied);
			for (const ALightCamsHint* Hint : Applied)
			{
				OutLines.Add(FString::Printf(TEXT("hint %s -> %s"), *Hint->GetName(), *Hint->ModeTag.ToString()));
			}
		}
		OutLines.Add(FString::Printf(TEXT("queries %llu, evaluations %llu"), static_cast<unsigned long long>(Component.GetCollisionQueryCount()),
			static_cast<unsigned long long>(Snapshot.Counters.Evaluations)));
	}

#if !UE_BUILD_SHIPPING
	/** `ShowDebug LightCams`: the state of the component that makes the HUD owner's view. */
	void ShowDebug(AHUD* HUD, UCanvas* Canvas, const FDebugDisplayInfo& DisplayInfo, float& YL, float& YPos)
	{
		static const FName NAME_LightCams(TEXT("LightCams"));
		if (!Canvas || !HUD || !DisplayInfo.IsDisplayOn(NAME_LightCams))
		{
			return;
		}
		const ULightCamsComponent* Component = ULightCamsComponent::FindForPlayer(HUD->PlayerOwner);
		FDisplayDebugManager& Display = Canvas->DisplayDebugManager;
		Display.SetFont(GEngine->GetSmallFont());
		Display.SetDrawColor(FColor::Cyan);
		if (!Component)
		{
			Display.DrawString(TEXT("LightCams: no active component on the view target or pawn"));
			return;
		}
		TArray<FString> Lines;
		DescribeComponent(*Component, Lines);
		for (int32 Index = 0; Index < Lines.Num(); ++Index)
		{
			Display.SetDrawColor(Index == 0 ? FColor::Cyan : FColor::White);
			Display.DrawString(Lines[Index], Index == 0 ? 0.0f : 8.0f);
		}
	}
#endif
}
