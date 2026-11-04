// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsPlayerCameraManager.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "GameFramework/Actor.h"
#include "DisplayDebugHelpers.h"
#include "LightCamsComponent.h"

ALightCamsPlayerCameraManager::ALightCamsPlayerCameraManager(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	DefaultFOV = DefaultFovDegrees;
	ViewPitchMin = -DefaultPitchBound;
	ViewPitchMax = DefaultPitchBound;
}

ULightCamsComponent* ALightCamsPlayerCameraManager::FindActiveLightCams() const
{
	// GetViewTarget verifies the target against the owning controller, which a detached manager does not have.
	const AActor* Target = PCOwner ? GetViewTarget() : ViewTarget.Target.Get();
	if (!Target)
	{
		return nullptr;
	}
	TInlineComponentArray<ULightCamsComponent*> Components(Target);
	ULightCamsComponent* Best = nullptr;
	for (ULightCamsComponent* Candidate : Components)
	{
		if (!Candidate || !Candidate->IsRegistered() || !Candidate->IsActive())
		{
			continue;
		}
		const bool bNewer = Best && Candidate->GetLastEvaluationFrame() > Best->GetLastEvaluationFrame();
		const bool bSameFrame = Best && Candidate->GetLastEvaluationFrame() == Best->GetLastEvaluationFrame();
		if (!Best || bNewer || (bSameFrame && Candidate->GetFName().LexicalLess(Best->GetFName())))
		{
			Best = Candidate;
		}
	}
	return Best;
}

void ALightCamsPlayerCameraManager::ProcessViewRotation(float DeltaTime, FRotator& OutViewRotation, FRotator& OutDeltaRot)
{
	// Restore first so losing the component, or its backend, never keeps the previous narrow limits.
	ViewPitchMin = -DefaultPitchBound;
	ViewPitchMax = DefaultPitchBound;
	if (ULightCamsComponent* LightCams = FindActiveLightCams())
	{
		LightCams->AdvancePitchLimits(DeltaTime, GFrameCounter);
		const FLightCamsPitchLimits Limits = LightCams->GetEffectivePitchLimits();
		ViewPitchMin = Limits.Min;
		ViewPitchMax = Limits.Max;
	}
	Super::ProcessViewRotation(DeltaTime, OutViewRotation, OutDeltaRot);
}

void ALightCamsPlayerCameraManager::DisplayDebug(UCanvas* Canvas, const FDebugDisplayInfo& DebugDisplay, float& YL, float& YPos)
{
	Super::DisplayDebug(Canvas, DebugDisplay, YL, YPos);
	if (!DebugDisplay.IsDisplayOn(TEXT("LightCams")))
	{
		return;
	}
	FDisplayDebugManager& Out = Canvas->DisplayDebugManager;
	Out.SetFont(GEngine->GetSmallFont());
	Out.SetDrawColor(FColor::Yellow);
	const ULightCamsComponent* LightCams = FindActiveLightCams();
	if (!LightCams)
	{
		Out.DrawString(TEXT("LightCams: no active component"));
		return;
	}
	FLightCamsSnapshot Snapshot;
	LightCams->GetSnapshot(Snapshot);
	const FLightCamsPitchLimits Effective = LightCams->GetEffectivePitchLimits();
	const FLightCamsPitchLimits Desired = LightCams->GetDesiredPitchLimits();
	Out.DrawString(FString::Printf(TEXT("LightCams: %s rig=%s pitch=[%.1f, %.1f] desired=[%.1f, %.1f]"),
		*GetNameSafe(LightCams), *GetNameSafe(LightCams->GetRig()), Effective.Min, Effective.Max, Desired.Min, Desired.Max));
	for (const FLightCamsSnapshotEntry& Entry : Snapshot.Live)
	{
		Out.DrawString(FString::Printf(TEXT("  mode %s weight %.3f"), *Entry.Name.ToString(), Entry.Weight));
	}
	for (const TPair<FGameplayTag, float>& Param : Snapshot.Params)
	{
		Out.DrawString(FString::Printf(TEXT("  param %s = %.3f"), *Param.Key.ToString(), Param.Value));
	}
	Out.DrawString(FString::Printf(TEXT("  evals=%llu stages=%llu solvers=%llu additives=%llu"),
		Snapshot.Counters.Evaluations, Snapshot.Counters.StageEvaluations,
		Snapshot.Counters.SolverEvaluations, Snapshot.Counters.AdditiveEvaluations));
}
