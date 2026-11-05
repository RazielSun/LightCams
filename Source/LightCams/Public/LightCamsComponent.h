// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "Camera/CameraComponent.h"
#include "Engine/StreamableManager.h"
#include "LightCamsParams.h"
#include "LightCamsRuntime.h"
#include "LightCamsViewControl.h"
#include "LightCamsWorldSweeper.h"
#include "LightCamsComponent.generated.h"

class APlayerCameraManager;

USTRUCT()
struct LIGHTCAMS_API FLightCamsSnapshotEntry
{
	GENERATED_BODY()

	FName Name;
	FGameplayTag Tag;
	float Weight = 0.0f;
	/** What this entry contributes to the blended pose. */
	float Contribution = 0.0f;
};

USTRUCT()
struct LIGHTCAMS_API FLightCamsSnapshotRequest
{
	GENERATED_BODY()

	FName Requester;
	FName Mode;
	int32 Priority = 0;
};

USTRUCT()
struct LIGHTCAMS_API FLightCamsSnapshotParamOverride
{
	GENERATED_BODY()

	FName Source;
	FGameplayTag Name;
	float Value = 0.0f;
	float Weight = 1.0f;
	int32 Priority = 0;
};

USTRUCT()
struct LIGHTCAMS_API FLightCamsSnapshot
{
	GENERATED_BODY()

	TArray<FLightCamsSnapshotEntry> Live;
	/** Live requests in winning order. */
	TArray<FLightCamsSnapshotRequest> Requests;
	/** The values stages read: gameplay's base with the overrides mixed in. */
	TArray<TPair<FGameplayTag, float>> Params;
	/** What gameplay set (SetParam), and the overrides on top in the order they apply. */
	TArray<TPair<FGameplayTag, float>> ParamBase;
	TArray<FLightCamsSnapshotParamOverride> ParamOverrides;
	float HoldRemaining = 0.0f;
	FLightCamsPitchLimits DesiredPitch;
	FLightCamsPitchLimits EffectivePitch;
	FLightCamsMemoryProbe Memory;
	FLightCamsRuntimeCounters Counters;
};

UCLASS(ClassGroup=Camera, meta=(BlueprintSpawnableComponent))
class LIGHTCAMS_API ULightCamsComponent : public UCameraComponent
{
	GENERATED_BODY()

public:
	ULightCamsComponent(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	UFUNCTION(BlueprintCallable, Category="LightCams")
	void SetRig(ULightCamsRigAsset* InRig);
	/** Constructor-safe default rig of a native host: no validation and no runtime rebuild; OnRegister applies it. */
	void SetDefaultRig(ULightCamsRigAsset* InRig) { ConfiguredRig = InRig; }
	/**
	 * SetRig once the rig is loaded: at once when it already is, else after an asynchronous load, meanwhile the current
	 * rig (or the fallback) keeps the view. A later SetRig or SetRigAsync cancels a pending one. Null clears like SetRig.
	 */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void SetRigAsync(TSoftObjectPtr<ULightCamsRigAsset> InRig);
	/** True while a SetRigAsync load is pending. */
	UFUNCTION(BlueprintPure, Category="LightCams")
	bool IsRigLoading() const { return PendingRigLoad.IsValid() && PendingRigLoad->IsLoadingInProgress(); }
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void RequestMode(UObject* Requester, ULightCamsModeAsset* Mode, int32 Priority);
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void ClearRequest(UObject* Requester);
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void ClearAllRequests();
	/** Gameplay's value of a parameter, the base that overrides (hints, the console) mix over. */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void SetParam(FGameplayTag Name, float Value);
	/** Unsets gameplay's value: stages read their default again, or what overrides make of it. */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void ClearParam(FGameplayTag Name);
	/** The value stages read now: the base with the overrides mixed in, DefaultValue when unset. */
	UFUNCTION(BlueprintPure, Category="LightCams")
	float GetParam(FGameplayTag Name, float DefaultValue = 0.0f) const;
	/**
	 * Source's value of a parameter on top of gameplay's: the result is the value below (the base, else Below) mixed
	 * toward Value by Weight (0..1). Higher priorities apply later; at equal priority the earlier override applies first.
	 * The same source and name update the override in place; ClearParamOverrides takes all of Source's away.
	 */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void SetParamOverride(UObject* Source, FGameplayTag Name, float Value, float Weight = 1.0f, float Below = 1.0f, int32 Priority = 0);
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void ClearParamOverride(UObject* Source, FGameplayTag Name);
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void ClearParamOverrides(UObject* Source);
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void AddViewKick(const FRotator& Kick);
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void AddFovPunch(float Degrees);
	/** Adds trauma (0..1) to the rig's trauma shake additives; negative removes it. */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void AddTrauma(float Amount);
	/**
	 * Hands an event to the rig's solvers and additives: LightCams.Event.ViewKick, FovPunch and Trauma (what AddViewKick,
	 * AddFovPunch and AddTrauma send), or a project's own type for its own additive. True when one of them took it.
	 */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	bool SendCameraEvent(const FLightCamsEvent& Event);
	/**
	 * Trauma from an event in the world (explosion, landing quake) for every active LightCams camera in the world: full
	 * Amount for targets within InnerRadius of Location, falling linearly to none at OuterRadius. Returns the cameras reached.
	 */
	UFUNCTION(BlueprintCallable, Category="LightCams", meta=(WorldContext="WorldContextObject"))
	static int32 AddTraumaAt(const UObject* WorldContextObject, FVector Location, float Amount, float InnerRadius, float OuterRadius);
	/**
	 * Records DeltaRot as the player's look input, then attention and the top mode's Recenter (after its delay without
	 * look input, toward the target's motion or facing) add to it. Camera managers call it (ProcessViewRotation) before
	 * they add DeltaRot to the view rotation. Returns true when attention or recentering turned.
	 */
	bool ApplyRecenter(float DeltaTime, const FRotator& ViewRotation, FRotator& InOutDeltaRot);
	/**
	 * What a camera manager does with this component while it processes view rotation, before it adds DeltaRot: the
	 * pitch limits step (once per engine frame) and go to Manager, then attention and recentering add to DeltaRot.
	 * ALightCamsPlayerCameraManager and ULightCamsPitchModifier call it.
	 */
	void ProcessViewRotation(APlayerCameraManager& Manager, float DeltaTime, const FRotator& ViewRotation, FRotator& InOutDeltaRot);
	/**
	 * Turns the player's view toward Point at Speed (degrees per second) through the camera manager, for Duration
	 * seconds (0: until it faces the point once). Any look input stops it. Points of interest, hint attention.
	 */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void LookAtPoint(FVector Point, float Speed = 120.0f, float Duration = 0.0f);
	/** LookAtPoint that follows Actor while it lasts. */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void LookAtActor(AActor* Actor, float Speed = 120.0f, float Duration = 0.0f);
	/** Turns the player's view to Rotation at Speed, e.g. the angle a cutscene ends on; any look input stops it. */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void TurnTo(FRotator Rotation, float Speed = 180.0f);
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void StopAttention();
	UFUNCTION(BlueprintPure, Category="LightCams")
	bool HasAttention() const { return ViewControl.HasAttention(); }
	/** The player's look input as the camera manager last handed it over (unknown without a manager this frame or the last). */
	FLightCamsLookInput GetLookInput() const { return ViewControl.GetLookInput(GFrameCounter); }
	/** The scene component LookAt stages place the camera at (a hint's camera point, a level marker). */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void SetAnchor(USceneComponent* InAnchor);
	/** Clears the anchor; with Only, only while the anchor is still that one. */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void ClearAnchor(USceneComponent* Only = nullptr);
	UFUNCTION(BlueprintPure, Category="LightCams")
	USceneComponent* GetAnchor() const { return Anchor.Get(); }
	/** The actor stages frame instead of the owner; null returns to the owner. Control rotation stays the owner's controller's. */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void SetTarget(AActor* InTarget);
	UFUNCTION(BlueprintPure, Category="LightCams")
	AActor* GetTarget() const;
	/** True when the resolved top mode carries Tag, or a child of it unless bExact. */
	UFUNCTION(BlueprintPure, Category="LightCams")
	bool IsModeActive(FGameplayTag Tag, bool bExact = false) const;
	/**
	 * How much of the current picture comes from live modes carrying Tag (or a child unless bExact): 0 when none is live,
	 * 1 when they alone make it. Rises during a blend in and falls during a blend out, unlike IsModeActive.
	 */
	UFUNCTION(BlueprintPure, Category="LightCams")
	float GetModeWeight(FGameplayTag Tag, bool bExact = false) const;
	/** Advances the effective pitch limits once per engine frame; the player camera manager calls this. */
	bool AdvancePitchLimits(float DeltaTime, uint64 FrameCounter);
	FLightCamsPitchLimits GetEffectivePitchLimits() const;
	FLightCamsPitchLimits GetDesiredPitchLimits() const;
	/** Engine frame counter of the last successful view evaluation; zero before the first. */
	uint64 GetLastEvaluationFrame() const { return LastEvaluationFrame; }
	bool HasBasePose() const;
	bool TryGetBasePose(FLightCamsPose& OutPose) const;
	UFUNCTION(BlueprintPure, Category="LightCams")
	ULightCamsModeAsset* GetTopMode() const;
	void GetSnapshot(FLightCamsSnapshot& Out) const;
	/** Logs this component's bounded snapshot; used by the world-scoped diagnostic command. */
	void DumpToLog() const;
	void GetMemoryProbe(FLightCamsMemoryProbe& Out) const;
	const ULightCamsRigAsset* GetRig() const;
	/** The rig assigned by authoring or SetRig, before the invalid-rig fallback; null when none was assigned. */
	ULightCamsRigAsset* GetConfiguredRig() const { return ConfiguredRig; }
	/** The mode the live requests resolve to, ignoring the rig default; null when no request is valid. */
	ULightCamsModeAsset* GetRequestedModeDiagnostic();
	uint64 GetCollisionQueryCount() const { return WorldSweeper.GetQueryCount(); }
	void ResetCollisionQueryCount() { WorldSweeper.ResetCounters(); }
	/** Moves a scene component to the base pose (before additives) after every evaluation, e.g. a replaced camera gameplay still reads. */
	void AddViewFollower(USceneComponent* Follower);
	void RemoveViewFollower(USceneComponent* Follower);

	/**
	 * The component that drives Target's camera: among several registered and active ones, the one that evaluated
	 * most recently, then the lowest name, so the choice never depends on array order. Null when there is none.
	 */
	static ULightCamsComponent* FindActive(const AActor* Target);
	/** The component that makes Controller's view: the active one on its camera manager's view target, else on its pawn. */
	static ULightCamsComponent* FindForPlayer(const APlayerController* Controller);

	static void AddReferencedObjects(UObject* InThis, FReferenceCollector& Collector);

protected:
	virtual void OnRegister() override;
	virtual void OnUnregister() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	/** Once per engine frame: a second call in the same frame (split screen, a spectator, gameplay CalcCamera) returns the same view. */
	virtual void GetCameraView(float DeltaTime, FMinimalViewInfo& DesiredView) override;
	/** One step of the pipeline whatever the frame; GetCameraView calls it once per frame, tests step with it directly. */
	void EvaluateViewNow(float DeltaTime, FMinimalViewInfo& DesiredView);

	UPROPERTY(EditDefaultsOnly, Category="LightCams")
	TObjectPtr<ULightCamsRigAsset> ConfiguredRig = nullptr;
	/** Used when ConfiguredRig is empty: loaded asynchronously from OnRegister (SetRigAsync), the fallback meanwhile. */
	UPROPERTY(EditDefaultsOnly, Category="LightCams")
	TSoftObjectPtr<ULightCamsRigAsset> SoftRig;

private:
	FLightCamsRuntime Runtime;
	FLightCamsParamTable Params;
	/** The view the last GetCameraView made, and the engine frame it made it in. */
	FMinimalViewInfo LastView;
	uint64 LastViewFrame = 0;
	bool bHasLastView = false;
	FLightCamsWorldSweeper WorldSweeper;
	TArray<TWeakObjectPtr<USceneComponent>, TInlineAllocator<2>> ViewFollowers;
	TWeakObjectPtr<AActor> TargetOverride;
	/** The camera manager that got a ULightCamsPitchModifier from this component. */
	TWeakObjectPtr<APlayerCameraManager> PitchModifierManager;
	UPROPERTY(Transient) TObjectPtr<ULightCamsModeAsset> FallbackMode = nullptr;
	UPROPERTY(Transient) TObjectPtr<ULightCamsRigAsset> FallbackRig = nullptr;
	uint64 LastEvaluationFrame = 0;
	/** Look input, attention and recentering: what the camera manager's view rotation step does with this camera. */
	FLightCamsViewControl ViewControl;
	TWeakObjectPtr<USceneComponent> Anchor;
	bool bEnded = false;
	bool bWarnedInvalidRig = false;

	TSharedPtr<FStreamableHandle> PendingRigLoad;

	bool IsMutationThread() const;
	void BuildFallback();
	void EnsurePitchModifier(const AActor* ViewTarget);
	/** Removes the pitch modifier this component added when no other live component still drives that manager. */
	void ReleasePitchModifier();
	void CancelRigLoad();
};
