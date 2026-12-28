// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "Camera/CameraComponent.h"
#include "Engine/StreamableManager.h"
#include "LightCamsAssets.h"
#include "LightCamsTypes.h"
#include "Templates/PimplPtr.h"
#include "LightCamsComponent.generated.h"

class AController;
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
	/**
	 * Asks for Mode on behalf of Requester (one request per requester; ClearRequest takes it away). Anchor, when set, is
	 * the camera point this request's mode reads (LookAt): it stays with the mode while the mode is in the stack, also
	 * while it blends out or MinActiveTime holds it after the request is cleared. Mode must be one of the rig's modes
	 * (ULightCamsRigAsset::HasMode): another one clears the requester's request and warns once.
	 */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void RequestMode(UObject* Requester, ULightCamsModeAsset* Mode, int32 Priority, USceneComponent* Anchor = nullptr);
	/**
	 * RequestMode with the current rig's mode of this tag (ULightCamsRigAsset::FindMode). Without such a mode the
	 * requester's earlier request is cleared and this returns false. The mode is resolved now: a later SetRig keeps it.
	 */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	bool RequestModeByTag(UObject* Requester, FGameplayTag ModeTag, int32 Priority, USceneComponent* Anchor = nullptr);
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
	 * What a camera manager does with this component while it processes view rotation, before it adds DeltaRot: the
	 * pitch limits step (once per engine frame) and go to Manager, then attention and recentering add to DeltaRot.
	 * ALightCamsPlayerCameraManager and ULightCamsPitchModifier call it.
	 */
	void ProcessViewRotation(APlayerCameraManager& Manager, float DeltaTime, const FRotator& ViewRotation, FRotator& InOutDeltaRot);
	/**
	 * The same with the game's own pitch limits as the outer bound: the manager gets the mode's limits narrowed to
	 * GameLimits, never widened past them. A manager whose controller does not turn this camera (a spectator), or a
	 * second manager in the same frame (a view shared in split screen), only gets GameLimits and no recentering.
	 */
	void ProcessViewRotation(APlayerCameraManager& Manager, float DeltaTime, const FRotator& ViewRotation, FRotator& InOutDeltaRot,
		const FLightCamsPitchLimits& GameLimits);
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
	bool HasAttention() const;
	/** The player's look input as the camera manager last handed it over (unknown without a manager this frame or the last). */
	FLightCamsLookInput GetLookInput() const;
	/**
	 * The scene component LookAt stages place the camera at when the request of their mode carried none (a level
	 * marker gameplay sets). Prefer the anchor of RequestMode: it lives exactly as long as its mode.
	 */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void SetAnchor(USceneComponent* InAnchor);
	/** Clears the anchor; with Only, only while the anchor is still that one. */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void ClearAnchor(USceneComponent* Only = nullptr);
	/** The anchor the top mode reads: its request's, else the one SetAnchor set. */
	UFUNCTION(BlueprintPure, Category="LightCams")
	USceneComponent* GetAnchor() const;
	/**
	 * Restarts the camera at the next view: lag, springs, kicks and collision start from the current target, a running
	 * blend snaps to its mode. Requests and parameters stay. Call it on a cut the camera cannot see: a cutscene that
	 * hands the view back, a respawn, a teleport. The component also does it by itself when the viewing camera manager
	 * marks a camera cut (SetGameCameraCutThisFrame), when it made no view in the frame before, and when the target
	 * moves farther than the rig's TeleportDistance in one step.
	 */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void ResetCamera();
	/**
	 * The rotation stages read as control rotation, for a camera no controller turns: a rig on a camera actor, a
	 * cutscene or a staging camera. It wins over the controller while set. Without it, a pawn's camera reads
	 * its controller's control rotation, else the pawn's replicated aim (GetBaseAimRotation: simulated proxies, dead
	 * bodies); a camera on any other actor keeps the rotation it had when it first made a view. The camera's own output
	 * (with kicks and shakes) never feeds back into it.
	 */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void SetControlRotation(FRotator Rotation);
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void ClearControlRotation();
	/**
	 * Where gameplay should aim from: the view without the presentation additives (kicks, shakes, FOV punches). A camera
	 * manager's view point (APlayerController::GetPlayerViewPoint) carries them; ALightCamsPlayerCameraManager takes them
	 * out, an engine manager cannot. False before the first view.
	 */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	bool GetAimViewPoint(FVector& OutLocation, FRotator& OutRotation) const;
	/** The last view minus its base pose: what the additives added. False before the first view. */
	bool GetPresentationOffset(FVector& OutLocation, FRotator& OutRotation) const;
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
	/** A rig is set, or a soft rig is authored (possibly still loading): defaults must not replace it. */
	bool HasAuthoredRig() const { return ConfiguredRig != nullptr || !SoftRig.IsNull(); }
	/** The mode the live requests resolve to, ignoring the rig default; null when no request is valid. */
	ULightCamsModeAsset* GetRequestedModeDiagnostic();
	/**
	 * Actors this camera's collision goes through until the next call; an empty list clears. For geometry the target
	 * passes through on purpose (a climb's obstacle): a pivot inside it would pull the camera into the target.
	 */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void SetCollisionIgnoredActors(const TArray<AActor*>& Actors);
		uint64 GetCollisionQueryCount() const;
	void ResetCollisionQueryCount();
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
	// What ProcessViewRotation does, one manager per frame; protected so nothing steps them a second time beside it.
	/**
	 * Records DeltaRot as the player's look input, then attention and the top mode's Recenter (after its delay without
	 * look input, toward the target's motion or facing) add to it. ProcessViewRotation calls it before the manager
	 * adds DeltaRot to the view rotation. Returns true when attention or recentering turned.
	 */
	bool ApplyRecenter(float DeltaTime, const FRotator& ViewRotation, FRotator& InOutDeltaRot);
	/** Advances the effective pitch limits once per engine frame; ProcessViewRotation calls this. */
	bool AdvancePitchLimits(float DeltaTime, uint64 FrameCounter);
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
	/** Runtime, parameter table, world sweeper and view control: internal to the plugin (Internal/LightCamsComponentCore.h). */
	TPimplPtr<struct FLightCamsComponentCore> Core;
	/** The engine frame of the last GetCameraView; a second call in it repeats that view from LastFinalPose. */
	uint64 LastViewFrame = 0;
	bool bHasLastView = false;
	TArray<TWeakObjectPtr<USceneComponent>, TInlineAllocator<2>> ViewFollowers;
	TWeakObjectPtr<AActor> TargetOverride;
	/** The camera manager that got a ULightCamsPitchModifier from this component. */
	TWeakObjectPtr<APlayerCameraManager> PitchModifierManager;
	UPROPERTY(Transient) TObjectPtr<ULightCamsModeAsset> FallbackMode = nullptr;
	UPROPERTY(Transient) TObjectPtr<ULightCamsRigAsset> FallbackRig = nullptr;
	uint64 LastEvaluationFrame = 0;
	double LastEvaluationRealTime = 0.0;
	double LastEvaluationUnpausedTime = 0.0;
	TWeakObjectPtr<USceneComponent> Anchor;
	/** SetControlRotation's rotation while set. */
	TOptional<FRotator> ControlRotationOverride;
	/** A non-pawn camera's rotation from its first view: what it holds without SetControlRotation. */
	TOptional<FRotator> HeldRotation;
	/** The last view after the additives, beside the runtime's base pose. */
	FLightCamsPose LastFinalPose;
	/** The manager that last processed view rotation, and in which frame: a second one in that frame does not recenter. */
	TWeakObjectPtr<const APlayerCameraManager> LastRotationManager;
	uint64 LastRotationFrame = 0;
	/** The viewing manager's camera cut flag at the last view: a rising edge restarts the camera. */
	bool bLastCameraCut = false;
	bool bEnded = false;
	bool bWarnedInvalidRig = false;
	bool bWarnedForeignMode = false;

	TSharedPtr<FStreamableHandle> PendingRigLoad;

	bool IsMutationThread() const;
	void BuildFallback();
	void EnsurePitchModifier(const AActor* ViewTarget);
	/** Removes the pitch modifier this component added when no other live component still drives that manager. */
	void ReleasePitchModifier();
	void CancelRigLoad();
	/** The controller whose control rotation this camera reads: the owner's, else the target's; null when none. */
	const AController* GetRotationController() const;
	/** What stages read as control rotation this view (see SetControlRotation). */
	FRotator ResolveControlRotation();
	/** The engine's view of this component where it stands, without its own turn toward the pawn's control rotation. */
	void GetPlacedView(float DeltaTime, FMinimalViewInfo& DesiredView);
	/** The pose's place and lens onto View. */
	static void ApplyPose(const FLightCamsPose& Pose, FMinimalViewInfo& View);
	/** The camera manager that shows this camera: its rotation controller's, if that is a player's. */
	APlayerCameraManager* GetViewingManager() const;
};
