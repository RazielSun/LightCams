// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

// The runtime that steps one camera: state layouts and arenas, the resolver, the live stack. Hosts and stages include
// the headers below it for the types they need; this one is the pipeline's own machinery (and its tests').

#include "LightCamsTypes.h"
#include "LightCamsNodes.h"
#include "LightCamsAssets.h"

class FReferenceCollector;
class UObject;
class USceneComponent;

struct LIGHTCAMS_API FLightCamsStateSlot
{
	TObjectPtr<UScriptStruct> Type = nullptr;
	int32 Offset = 0;
	int32 Size = 0;
};

struct LIGHTCAMS_API FLightCamsStateLayout
{
	TArray<FLightCamsStateSlot> Slots;
	TArray<int32> ConfigToSlot;
	int32 TotalBytes = 0;
	int32 Alignment = 1;

	bool Build(const TArray<TInstancedStruct<FLightCamsStage>>& Configs, FString* OutError = nullptr);
	bool BuildSolvers(const TArray<TInstancedStruct<FLightCamsSolver>>& Configs, FString* OutError = nullptr);
	bool BuildAdditives(const TArray<TInstancedStruct<FLightCamsAdditive>>& Configs, FString* OutError = nullptr);
	bool BuildRig(
		const TArray<TInstancedStruct<FLightCamsSolver>>& Solvers,
		const TArray<TInstancedStruct<FLightCamsAdditive>>& Additives,
		TArray<int32>& OutSolverToSlot,
		TArray<int32>& OutAdditiveToSlot,
		FString* OutError = nullptr);
};

/**
 * What a state layout was built for: each config's type and its state type, in order. The runtime compares it with the
 * asset when the validation generation changes and rebuilds a layout whose configs were added, removed or retyped.
 */
struct LIGHTCAMS_API FLightCamsLayoutKey
{
	TArray<const UScriptStruct*, TInlineAllocator<16>> Types;

	template <typename T>
	void Append(const TArray<TInstancedStruct<T>>& Configs)
	{
		for (const TInstancedStruct<T>& Config : Configs)
		{
			Types.Add(Config.GetScriptStruct());
			Types.Add(Config.IsValid() ? Config.Get().GetStateType() : nullptr);
		}
	}

	bool operator==(const FLightCamsLayoutKey& Other) const { return Types == Other.Types; }
};

class LIGHTCAMS_API FLightCamsStateArena
{
public:
	FLightCamsStateArena() = default;
	~FLightCamsStateArena();
	FLightCamsStateArena(const FLightCamsStateArena&) = delete;
	FLightCamsStateArena& operator=(const FLightCamsStateArena&) = delete;
	FLightCamsStateArena(FLightCamsStateArena&& Other) noexcept;
	FLightCamsStateArena& operator=(FLightCamsStateArena&& Other) noexcept;

	bool Initialize(const FLightCamsStateLayout& InLayout);
	void Reset();
	void* Get(int32 Slot) const;
	/** The state type the slot holds; null for a slot this arena does not have. */
	const UScriptStruct* GetType(int32 Slot) const { return Memory && Layout.Slots.IsValidIndex(Slot) ? Layout.Slots[Slot].Type.Get() : nullptr; }
	int32 GetBytes() const { return Layout.TotalBytes; }
	int32 GetInitializedCount() const { return Initialized; }
	void AddReferencedObjects(FReferenceCollector& Collector, const UObject* Owner);

private:
	FLightCamsStateLayout Layout;
	uint8* Memory = nullptr;
	int32 Initialized = 0;
};

/** One live request, as diagnostics see it. */
struct LIGHTCAMS_API FLightCamsRequestInfo
{
	TWeakObjectPtr<UObject> Requester;
	TObjectPtr<ULightCamsModeAsset> Mode = nullptr;
	int32 Priority = 0;
	TWeakObjectPtr<const USceneComponent> Anchor;
};

/** What the resolver picked: the winning request's mode, priority and anchor, or a default mode. */
struct LIGHTCAMS_API FLightCamsResolved
{
	ULightCamsModeAsset* Mode = nullptr;
	/** MIN_int32 for a default mode. */
	int32 Priority = MIN_int32;
	TWeakObjectPtr<const USceneComponent> Anchor;
	/** The request carried an anchor (it may have been destroyed since). */
	bool bAnchored = false;
};

class LIGHTCAMS_API FLightCamsResolver
{
public:
	/** Anchor, when set, is the camera point of this request: the mode reads it for as long as it stays in the stack. */
	bool Request(UObject* Requester, ULightCamsModeAsset* Mode, int32 Priority, const USceneComponent* Anchor = nullptr);
	void Clear(UObject* Requester);
	void ClearAll();
	void Prune();
	/**
	 * The winning request's mode, else the rig default, else Fallback. With a rig only requests for its own modes
	 * (ULightCamsRigAsset::HasMode) take part. OutPriority gets the winner's, MIN_int32 for a default.
	 */
	ULightCamsModeAsset* Resolve(ULightCamsRigAsset* Rig, ULightCamsModeAsset* Fallback, int32* OutPriority = nullptr);
	/** Resolve with the winning request's anchor. */
	FLightCamsResolved ResolveRequest(ULightCamsRigAsset* Rig, ULightCamsModeAsset* Fallback);
	/** The rows in winning order (priority, then newest), for diagnostics. */
	void GetRequests(TArray<FLightCamsRequestInfo>& Out) const;
	void AddReferencedObjects(FReferenceCollector& Collector);
	int32 Num() const { return Rows.Num(); }
	int32 Capacity() const { return Rows.Max(); }

private:
	struct FRow
	{
		TWeakObjectPtr<UObject> Requester;
		TObjectPtr<ULightCamsModeAsset> Mode;
		int32 Priority = 0;
		uint64 Serial = 0;
		TWeakObjectPtr<const USceneComponent> Anchor;
		bool bAnchored = false;
	};

	FRow* FindWinner(const ULightCamsRigAsset* Rig);

	TArray<FRow, TInlineAllocator<8>> Rows;
	uint64 NextSerial = 0;
};

struct LIGHTCAMS_API FLightCamsLiveEntry
{
	TObjectPtr<ULightCamsModeAsset> Mode = nullptr;
	float Weight = 1.0f;
	float BlendTime = 0.0f;
	/** Linear blend progress; Weight is this shaped by Function and Exponent. */
	float Alpha = 1.0f;
	ELightCamsBlendFunction Function = ELightCamsBlendFunction::Linear;
	float Exponent = 4.0f;
	ELightCamsBlendSpace Space = ELightCamsBlendSpace::Linear;
	/** The anchor of the request that put this mode on top; stages read it while the entry is live (blend out, hold). */
	TWeakObjectPtr<const USceneComponent> Anchor;
	/** The request carried an anchor: stages read it (or, once it is destroyed, LookAt holds its last place). */
	bool bAnchored = false;

	void SetAlpha(float NewAlpha);
	/** Sets the weight and the progress that produces it, as when a lower mode is pushed back on top. */
	void SetWeight(float NewWeight);
};

class LIGHTCAMS_API FLightCamsRuntime
{
public:
	void SetRig(ULightCamsRigAsset* InRig);
	void Reset();
	FLightCamsResolver& GetResolver() { return Resolver; }
	const FLightCamsResolver& GetResolver() const { return Resolver; }
	/**
	 * One pipeline step. False when nothing usable came out: an invalid mode, a target that describes a non-finite place
	 * (the step is skipped), or a non-finite pose (the state restarts on the next step). Both warn once.
	 */
	bool Evaluate(const FLightCamsContext& Context, ULightCamsModeAsset* Fallback, FLightCamsPose& OutPose);
	/**
	 * Restarts the camera's state on the next Evaluate: stage and rig state (lag, springs, kicks, collision), the blend
	 * stack collapses onto its top mode, the pitch limits snap. Requests and parameters stay. For camera cuts and teleports.
	 */
	void RequestReset() { bResetPending = true; }
	bool IsResetPending() const { return bResetPending; }
	bool HasBasePose() const { return bHasBasePose; }
	bool TryGetBasePose(FLightCamsPose& Out) const;
	ULightCamsModeAsset* GetTopMode() const;
	const ULightCamsRigAsset* GetRig() const { return Rig; }
	/** Hands Event to every solver and additive of the rig. False when none takes it. */
	bool SendEvent(const FLightCamsEvent& Event);
	/** SendEvent of the shipped impulses: view-only, taken by the ViewKick, FovPunch and Trauma additives. */
	bool AddViewKick(const FRotator& Kick);
	bool AddFovPunch(float Degrees);
	bool AddTrauma(float Amount);
	/** What the live entry at Index contributes to the blended pose: its weight times what the entries above leave. */
	float GetLiveContribution(int32 Index) const;
	/** Sum of the live contributions of Mode; 1 when it alone makes the pose, 0 when it is not live. */
	float GetModeWeight(const ULightCamsModeAsset* Mode) const;
	/** Seconds the top mode's MinActiveTime still holds it against lower-priority requests; 0 when nothing holds. */
	float GetHoldRemaining() const;
	/**
	 * Moves the effective pitch limits toward the desired ones at the rig speed, at most once per FrameCounter.
	 * The first call snaps, as does a non-positive speed. A non-finite or negative DeltaTime changes nothing.
	 * Returns true when this call advanced the limits.
	 */
	bool AdvancePitchLimits(float DeltaTime, uint64 FrameCounter);
	FLightCamsPitchLimits GetDesiredPitchLimits() const { return DesiredPitch; }
	FLightCamsPitchLimits GetEffectivePitchLimits() const { return EffectivePitch; }
	void GetMemoryProbe(FLightCamsMemoryProbe& Out) const;
	const FLightCamsRuntimeCounters& GetCounters() const { return Counters; }
	void AddReferencedObjects(FReferenceCollector& Collector, const UObject* Owner);
	const TArray<FLightCamsLiveEntry, TInlineAllocator<8>>& GetLive() const { return Live; }
	/** The anchor the top mode reads when its request carried one; false when it reads the component's own. */
	bool TryGetTopAnchor(const USceneComponent*& OutAnchor) const;

private:
	/** The state of one mode this camera pushed, kept until SetRig: the rig's modes bound how many there are. */
	struct FModeState
	{
		TObjectPtr<ULightCamsModeAsset> Mode = nullptr;
		FLightCamsLayoutKey Key;
		FLightCamsStateLayout Layout;
		FLightCamsStateArena Arena;
	};

	TObjectPtr<ULightCamsRigAsset> Rig = nullptr;
	FLightCamsResolver Resolver;
	TArray<FModeState, TInlineAllocator<8>> States;
	TArray<FLightCamsLiveEntry, TInlineAllocator<8>> Live;
	/** Bumped by every push that changes the top entry; the offset decay captures when it moves. */
	uint32 PushSerial = 0;
	/** ELightCamsBlendModel::OffsetDecay: the gap being eased out and the last pose shown before the solvers. */
	struct FOffsetDecay
	{
		FLightCamsPose Shown;
		bool bHasShown = false;
		/** The mode shown last frame: on a switch it runs once more, so the gap is taken from where it is now. */
		TObjectPtr<ULightCamsModeAsset> LastTop = nullptr;
		uint32 Serial = 0;
		FVector LocalLocation = FVector::ZeroVector;
		FVector LocalAim = FVector::ZeroVector;
		FQuat Rotation = FQuat::Identity;
		FVector Pivot = FVector::ZeroVector;
		float FOV = 0.0f;
		float OrthoWidth = 0.0f;
		float Progress = 1.0f;
		float Time = 0.0f;
		ELightCamsBlendFunction Function = ELightCamsBlendFunction::Linear;
		float Exponent = 4.0f;
		ELightCamsBlendSpace Space = ELightCamsBlendSpace::Linear;
	} Decay;
	FLightCamsLayoutKey RigKey;
	FLightCamsStateLayout RigLayout;
	TArray<int32> RigSolverToSlot;
	TArray<int32> RigAdditiveToSlot;
	FLightCamsStateArena RigArena;
	/** What the layouts were last checked against: the global generation, the rig's dependency key, the revisions of the modes it holds state for. */
	uint64 CheckedEpoch = 0;
	/** The rig became invalid while in use: its solvers and additives sit out until it is valid again. */
	bool bRigSuspended = false;
	bool bWarnedRigSuspended = false;
	FLightCamsPose BasePose;
	FLightCamsRuntimeCounters Counters;
	FLightCamsPitchLimits DesiredPitch;
	FLightCamsPitchLimits EffectivePitch;
	uint64 LastPitchFrame = 0;
	/** Priority of the request that pushed the top mode (MIN_int32 for a default) and how long it has been on top. */
	int32 TopPriority = MIN_int32;
	float TopTime = 0.0f;
	bool bPitchAdvanced = false;
	bool bHasBasePose = false;
	bool bResetPending = false;
	/** The solvers sat out the last step (no live mode wanted them): they restart when a mode that wants them comes in. */
	bool bSolversIdle = false;
	bool bWarnedNonFinitePose = false;
	bool bWarnedNonFiniteTarget = false;
	/** Where the target was at the last evaluation, for the teleport check. */
	FVector LastTargetLocation = FVector::ZeroVector;
	/** Which of the target's objects describe it, kept between evaluations. */
	FLightCamsTargetLookup TargetLookup;
	bool bHasLastTarget = false;
	/** How much more than its velocity times the step a target may travel before it counts as a teleport. */
	static constexpr double TeleportSpeedSlack = 1.5;

	FModeState* FindOrAddState(ULightCamsModeAsset* Mode);
	bool BuildModeLayout(FModeState& Entry);
	void ResetRigState();
	bool BuildRigLayout();
	/** Rebuilds the layouts whose asset changed shape, drops modes that became invalid, suspends an invalid rig. */
	void RefreshLayouts();
	/**
	 * RefreshLayouts when an asset may have changed since the last check (validation generation, config counts). Every
	 * entry point that touches node state calls it first: Evaluate, SendEvent (kicks, trauma) and the reset.
	 */
	void EnsureLayoutsCurrent();
	/** The global generation, the rig's dependency key and the revisions of the modes it holds state for, mixed. */
	uint64 ComputeEpoch() const;
	/** True when a stateful mode's or the rig's configs no longer match their layout key (edited without MarkModified). */
	bool HasLayoutMismatch() const;
	bool IsRigUsable() const { return Rig && !bRigSuspended; }
	void SelectBlend(ULightCamsModeAsset* From, ULightCamsModeAsset* To, FLightCamsLiveEntry& Entry) const;
	bool Push(ULightCamsModeAsset* Mode);
	bool RePush(int32 Existing);
	bool PushFresh(ULightCamsModeAsset* Mode);
	void ResetModeState(FModeState& Entry);
	void HandOver(const FModeState& Outgoing, FModeState& Incoming);
	void AdvanceStack(float DeltaTime);
	bool BlendStack(const FLightCamsContext& Context, FLightCamsPose& OutPose);
	/** ELightCamsBlendModel::OffsetDecay: evaluates the top mode and adds the easing gap. */
	bool BlendByOffsetDecay(const FLightCamsContext& Context, FLightCamsPose& OutPose);
	void CaptureOffset(const FLightCamsPose& Top, const FLightCamsLiveEntry& Entry, float AimDistance);
	/** What the outgoing mode, with its own easing gap, shows this frame; false when it cannot run. */
	bool ShowOutgoingNow(const FLightCamsContext& Context, float AimDistance, FLightCamsPose& OutShown);
	void ApplyOffset(FLightCamsPose& InOutPose, float AimDistance) const;
	void EvaluateMode(const FLightCamsContext& Context, const FLightCamsLiveEntry& LiveEntry, FModeState& Entry, FLightCamsPose& Pose);
	/** The rig's solvers on the blended pose, each with Context.SolverWeight (see AppliesSolverWeight). */
	void EvaluateSolvers(const FLightCamsContext& Context, FLightCamsPose& InOutPose);
	void EvaluateAdditives(const FLightCamsContext& Context, FLightCamsPose& InOutPose);
	void ResetPitchLimits();
	/** What RequestReset asked for, once the layouts are current and the top mode is pushed. */
	void ApplyReset();
	/** Evaluate's steps. PrepareStep: a finite context, current layouts, the target described, the teleport check. */
	bool PrepareStep(FLightCamsContext& Context, FLightCamsTargetInfo& Described);
	/** The winning request (or the held top) pushed, its anchor, the top's time, the desired pitch limits. */
	bool SelectTop(const FLightCamsContext& Context, ULightCamsModeAsset* Fallback);
	/** A pending reset, the stack advanced by the step, the live modes evaluated and blended. */
	bool BlendModes(const FLightCamsContext& Context, FLightCamsPose& OutPose);
	/** The rig's solvers with the share of the modes that want them; none at a zero share. */
	void Solve(const FLightCamsContext& Context, FLightCamsPose& InOutPose);
	/** The base pose kept, the additives over it, the pole clamp. False on a non-finite pose. */
	bool Present(const FLightCamsContext& Context, FLightCamsPose& Result, FLightCamsPose& OutPose);
	/** A non-finite pose: the state restarts on the next step (warned once). Returns false. */
	bool RejectNonFinite();
};
