// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif
#include "NativeGameplayTags.h"
#include "StructUtils/InstancedStruct.h"
#include "LightCamsRuntime.generated.h"

class AActor;
class FReferenceCollector;
struct FRuntimeFloatCurve;
class ULightCamsModeAsset;
class ULightCamsRigAsset;
class USceneComponent;
class UWorld;
struct FLightCamsTargetInfo;

LIGHTCAMS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_LightCams_Param_Shoulder);
LIGHTCAMS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_LightCams_Param_AimAlpha);
/** Lens multiplier the host drives: FOV in perspective, width in orthographic. 1 when unset. */
LIGHTCAMS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_LightCams_Param_Zoom);
/** Multiplier of trauma shakes, e.g. an accessibility setting: 0 turns them off. 1 when unset. */
LIGHTCAMS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_LightCams_Param_ShakeScale);
/** Gameplay's "in combat" flag (0/1): collision steering and recentering can be blocked by it. */
LIGHTCAMS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_LightCams_Param_Combat);
/** Multiplier of the collision spring frequency (tighter in combat). 1 when unset. */
LIGHTCAMS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_LightCams_Param_CollisionStiffness);

/** Bumps the validation generation: cached IsRuntimeValid results are recomputed. Editor edits call it themselves. */
LIGHTCAMS_API void LightCamsInvalidateValidation();
/** The current validation generation; it changes whenever a mode or rig may have been edited. Never zero. */
LIGHTCAMS_API uint32 LightCamsValidationGeneration();

USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsPose
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="LightCams") FVector Location = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category="LightCams") FRotator Rotation = FRotator::ZeroRotator;
	UPROPERTY(BlueprintReadOnly, Category="LightCams") float FOV = 90.0f;
	UPROPERTY(BlueprintReadOnly, Category="LightCams") FVector Pivot = FVector::ZeroVector;
	/** Positive: orthographic with this width. Zero: the component's own projection (perspective unless authored otherwise). */
	UPROPERTY(BlueprintReadOnly, Category="LightCams") float OrthoWidth = 0.0f;

	bool IsFinite() const;
	static FLightCamsPose Blend(const FLightCamsPose& A, const FLightCamsPose& B, float Alpha);
	/**
	 * Blend that keeps the screen centre on a straight path: positions blend, and the view looks from the blended
	 * position at the blend of both poses' aim points (each pose's location plus AimDistance along its view).
	 */
	static FLightCamsPose BlendAimPoint(const FLightCamsPose& A, const FLightCamsPose& B, float Alpha, float AimDistance);
};

struct LIGHTCAMS_API FLightCamsParams
{
	bool Set(FGameplayTag Name, float Value);
	float Get(FGameplayTag Name, float DefaultValue = 0.0f) const;
	/** The value, or null when the parameter is unset. */
	const float* Find(FGameplayTag Name) const;
	bool Remove(FGameplayTag Name);
	void Reset();
	int32 Num() const { return Values.Num(); }
	int32 Capacity() const { return Values.Max(); }
	const TArray<TPair<FGameplayTag, float>, TInlineAllocator<16>>& GetValues() const { return Values; }

private:
	TArray<TPair<FGameplayTag, float>, TInlineAllocator<16>> Values;
	bool bWarnedCapacity = false;
};

struct LIGHTCAMS_API FLightCamsSweepRequest
{
	FVector Start = FVector::ZeroVector;
	FVector End = FVector::ZeroVector;
	float Radius = 0.0f;
	TWeakObjectPtr<AActor> IgnoredTarget;
};

struct LIGHTCAMS_API FLightCamsSweepHit
{
	float Time = 1.0f;
	FVector Location = FVector::ZeroVector;
	FVector Normal = FVector::UpVector;
	TWeakObjectPtr<AActor> Actor;
};

class LIGHTCAMS_API ILightCamsSweeper
{
public:
	virtual ~ILightCamsSweeper() = default;
	virtual bool Sweep(const FLightCamsSweepRequest& Request, FLightCamsSweepHit& OutHit) = 0;
};

/**
 * The player's own view turns, as the camera manager handed them over before LightCams added attention or recentering.
 * One source for everything that must tell the player's turn from the camera's (collision steering, recentering).
 */
struct LIGHTCAMS_API FLightCamsLookInput
{
	/** False when no camera manager processed this camera's view rotation this frame or the last: consumers guess. */
	bool bKnown = false;
	/** The player's turn this frame, degrees. */
	FRotator Delta = FRotator::ZeroRotator;
	/** Seconds since the player last turned the view; zero in a frame with a turn. */
	float TimeSince = TNumericLimits<float>::Max();
	/** Which way the player's last yaw turn went (-1, 0, 1). */
	int8 LastYawSign = 0;
};

struct LIGHTCAMS_API FLightCamsContext
{
	TWeakObjectPtr<AActor> Target;
	TWeakObjectPtr<UWorld> World;
	float DeltaTime = 0.0f;
	FRotator ControlRotation = FRotator::ZeroRotator;
	/** Effective limits for this evaluation; the runtime fills them in, hosts only set them when driving a stage directly. */
	float PitchMin = -89.0f;
	float PitchMax = 89.0f;
	const FLightCamsParams* Params = nullptr;
	ILightCamsSweeper* Sweeper = nullptr;
	/** Target described once for this evaluation (LightCamsTarget::Describe); stages read it through LightCamsTarget::Get. */
	const FLightCamsTargetInfo* TargetInfo = nullptr;
	/** A world point for stages that place the camera in the level (LookAt), set on the component; none when unset. */
	TWeakObjectPtr<const USceneComponent> Anchor;
	/** The player's look input (FLightCamsViewControl); null when the host steps the pipeline without a camera manager. */
	const FLightCamsLookInput* LookInput = nullptr;

	bool IsFinite() const { return FMath::IsFinite(DeltaTime) && !ControlRotation.ContainsNaN(); }
};

struct LIGHTCAMS_API FLightCamsValidationResult
{
	bool bValid = true;
	FString Reason;

	static FLightCamsValidationResult Valid() { return {}; }
	static FLightCamsValidationResult Invalid(FString InReason)
	{
		FLightCamsValidationResult Result;
		Result.bValid = false;
		Result.Reason = MoveTemp(InReason);
		return Result;
	}
};

/** Rejects an empty curve and any non-finite key time, value or tangent. */
LIGHTCAMS_API FLightCamsValidationResult LightCamsValidateCurve(const FRuntimeFloatCurve& Curve, const TCHAR* Name);

LIGHTCAMS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_LightCams_Event_ViewKick);
LIGHTCAMS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_LightCams_Event_FovPunch);
LIGHTCAMS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_LightCams_Event_Trauma);

/**
 * Something that happened to the camera: a view kick (Rotation, degrees), a FOV punch (Amount, degrees), trauma
 * (Amount, 0..1), or a project's own type. The rig's solvers and additives see every event; each takes the types it knows.
 */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsEvent
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") FGameplayTag Type;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") FRotator Rotation = FRotator::ZeroRotator;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") float Amount = 0.0f;

	bool IsFinite() const { return !Rotation.ContainsNaN() && FMath::IsFinite(Amount); }
};

/** What every stage, solver and additive shares: its state, its validation, its limit per mode or rig, its events. */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsNode
{
	GENERATED_BODY()

	virtual ~FLightCamsNode() = default;
	/** The struct this node keeps per camera between frames, in the runtime's state arena; null when stateless. */
	virtual UScriptStruct* GetStateType() const { return nullptr; }
	/** Runtime-safe check of the authored scalars and curves; an invalid node makes its mode or rig unusable. */
	virtual FLightCamsValidationResult Validate() const { return FLightCamsValidationResult::Valid(); }
	virtual void Reset(void* State) const {}
	/**
	 * How many nodes of this type one mode (stages, an authoring rule) or one rig (solvers and additives, a runtime
	 * rule) may hold; zero for any number.
	 */
	virtual int32 GetMaxCount() const { return 0; }
	/** Takes an event sent to the camera into the node's state. Returns false when this node ignores it. */
	virtual bool HandleEvent(void* State, const FLightCamsEvent& Event) const { return false; }
};

/** Where in a mode's chain a stage belongs; authoring validation warns about a stage after one of a later phase. */
UENUM(BlueprintType)
enum class ELightCamsStagePhase : uint8
{
	/** Pivot and rotation source. */
	Pivot,
	/** The arm from pivot to camera (Orbit, Shoulder, Crouch). */
	Arm,
	/** Moves of camera and pivot together (LookAhead, Drive offsets). */
	Offset,
	/** Lag of the finished arm (PivotDamping). */
	Damping,
	/** The lens (Lens writes FOV and width). */
	Lens,
	/** After the lens (Drive lens outputs). */
	PostLens,
	/** No place of its own: never warned about. */
	Any
};

USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsStage : public FLightCamsNode
{
	GENERATED_BODY()

	virtual bool SupportsHandOver() const { return false; }
	virtual FName GetHandOverKey() const { return NAME_None; }
	virtual void HandOver(void* NewState, const void* OldState) const {}
	virtual ELightCamsStagePhase GetPhase() const { return ELightCamsStagePhase::Any; }
	virtual void Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const {}
};

USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsSolver : public FLightCamsNode
{
	GENERATED_BODY()

	virtual void Solve(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const {}
};

USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsAdditive : public FLightCamsNode
{
	GENERATED_BODY()

	/** Applies to the copy of the base pose that becomes the final view; it must not touch anything else. */
	virtual void Apply(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const {}
};

/** How a blend moves the view between two poses. */
UENUM(BlueprintType)
enum class ELightCamsBlendSpace : uint8
{
	/** Location and per-axis rotation interpolate (the original contract). */
	Linear,
	/** The screen centre travels straight between the two aim points: no swing of the centre (aim <-> follow). */
	AimPoint
};

/** Shapes the blend weight from the linear progress alpha. Linear ignores the exponent. */
UENUM(BlueprintType)
enum class ELightCamsBlendFunction : uint8
{
	Linear,
	EaseIn,
	EaseOut,
	EaseInOut
};

USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsTransition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Transition") TObjectPtr<ULightCamsModeAsset> From = nullptr;
	UPROPERTY(EditAnywhere, Category="Transition") TObjectPtr<ULightCamsModeAsset> To = nullptr;
	UPROPERTY(EditAnywhere, Category="Transition") float BlendTime = 0.0f;
	UPROPERTY(EditAnywhere, Category="Transition") ELightCamsBlendFunction BlendFunction = ELightCamsBlendFunction::Linear;
	UPROPERTY(EditAnywhere, Category="Transition") float BlendExponent = 4.0f;
	UPROPERTY(EditAnywhere, Category="Transition") ELightCamsBlendSpace BlendSpace = ELightCamsBlendSpace::Linear;
};

/** What recentering turns the view toward. */
UENUM(BlueprintType)
enum class ELightCamsRecenterTarget : uint8
{
	/** Where the target moves (along the ground). */
	Velocity,
	/** Where the target faces. */
	ActorForward
};

/**
 * Turns control rotation back behind the target after the player stops looking around. The camera manager applies it
 * before it adds the look input (ULightCamsPitchModifier or ALightCamsPlayerCameraManager): the one place LightCams
 * turns control rotation, opt-in per mode.
 */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsRecenter
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Recenter") bool bEnabled = false;
	/** Seconds without look input before recentering starts; any look input restarts the wait. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Recenter", meta=(ClampMin=0)) float Delay = 1.5f;
	/** Degrees per second of yaw. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Recenter", meta=(ClampMin=0)) float YawSpeed = 90.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Recenter") ELightCamsRecenterTarget Target = ELightCamsRecenterTarget::Velocity;
	/** Ground speed below which nothing recenters (cm/s); zero recenters while standing too (ActorForward). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Recenter", meta=(ClampMin=0)) float MinSpeed = 100.0f;
	/** Also bring pitch to RestPitch at PitchSpeed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Recenter") bool bPitch = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Recenter") float RestPitch = -10.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Recenter", meta=(ClampMin=0)) float PitchSpeed = 45.0f;
	/** A parameter above 0.5 holds recentering off (combat, aiming); none never blocks. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Recenter") FGameplayTag BlockParam;
};

UCLASS(BlueprintType)
class LIGHTCAMS_API ULightCamsModeAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Optional. Gameplay asks IsModeActive by tag (hierarchically); a rig refuses two of its modes with the same tag. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Mode") FGameplayTag ModeTag;
	UPROPERTY(EditAnywhere, Category="Mode") TArray<TInstancedStruct<FLightCamsStage>> Stages;
	UPROPERTY(EditAnywhere, Category="Blend") float BlendIn = 0.0f;
	UPROPERTY(EditAnywhere, Category="Blend") ELightCamsBlendFunction BlendFunction = ELightCamsBlendFunction::Linear;
	UPROPERTY(EditAnywhere, Category="Blend") float BlendExponent = 4.0f;
	UPROPERTY(EditAnywhere, Category="Blend") ELightCamsBlendSpace BlendSpace = ELightCamsBlendSpace::Linear;
	/**
	 * The rig's solvers (collision) apply to this mode. Off for a camera placed in the level (LookAt): during a blend the
	 * solved and unsolved poses mix by the live weight of the modes that want solvers, so turning it off never pops.
	 */
	UPROPERTY(EditAnywhere, Category="Mode") bool bSolvers = true;
	/**
	 * Seconds this mode stays on top once pushed, whatever the requests do meanwhile, unless a request with a higher
	 * priority than the one that pushed it arrives. Against flicker at zone borders and fast gameplay toggles.
	 */
	UPROPERTY(EditAnywhere, Category="Blend") float MinActiveTime = 0.0f;
	UPROPERTY(EditAnywhere, Category="Pitch") float PitchMin = -89.0f;
	UPROPERTY(EditAnywhere, Category="Pitch") float PitchMax = 89.0f;
	UPROPERTY(EditAnywhere, Category="Recenter") FLightCamsRecenter Recenter;

	/** Runtime-safe rejection rules; the one rule set that the editor validation also reports. */
	FLightCamsValidationResult ValidateRuntime() const;
	/** ValidateRuntime plus the rules that only apply to authored shipped modes: Pivot and Lens, each exactly once. */
	FLightCamsValidationResult ValidateAuthoring() const;
	/**
	 * Advice that never blocks the mode: each stage placed after a stage of a later phase (ELightCamsStagePhase), e.g. a
	 * Drive FOV output before Lens, which Lens then overwrites. The editor's data validation shows them as warnings.
	 */
	void GetAuthoringWarnings(TArray<FString>& Out) const;
	/** ValidateRuntime().bValid computed once per validation generation; the per-frame paths use this one. */
	bool IsRuntimeValid() const;
	/** Call after changing this mode at runtime from code: cached validity is recomputed (LightCamsInvalidateValidation). */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void MarkModified();

	virtual void PostLoad() override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
	virtual void PostEditUndo() override;
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

private:
	mutable uint32 ValidatedGeneration = 0;
	mutable bool bValidatedResult = false;
};

UCLASS(BlueprintType)
class LIGHTCAMS_API ULightCamsRigAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Modes") TObjectPtr<ULightCamsModeAsset> DefaultMode = nullptr;
	UPROPERTY(EditAnywhere, Category="Modes") TArray<FLightCamsTransition> Transitions;
	UPROPERTY(EditAnywhere, Category="Solvers") TArray<TInstancedStruct<FLightCamsSolver>> Solvers;
	UPROPERTY(EditAnywhere, Category="Additives") TArray<TInstancedStruct<FLightCamsAdditive>> Additives;
	UPROPERTY(EditAnywhere, Category="Pitch") float PitchLimitBlendSpeed = 180.0f;
	/** How far ahead of each pose its aim point lies for AimPoint blends (cm). */
	UPROPERTY(EditAnywhere, Category="Modes") float BlendAimDistance = 2000.0f;

	FLightCamsValidationResult ValidateRuntime() const;
	/** ValidateRuntime plus duplicate mode tags across the rig's default and transition modes. */
	FLightCamsValidationResult ValidateAuthoring() const;
	/** ValidateRuntime().bValid computed once per validation generation. */
	bool IsRuntimeValid() const;
	/** Call after changing this rig at runtime from code: cached validity is recomputed (LightCamsInvalidateValidation). */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void MarkModified();

	virtual void PostLoad() override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
	virtual void PostEditUndo() override;
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

private:
	mutable uint32 ValidatedGeneration = 0;
	mutable bool bValidatedResult = false;
};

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
};

class LIGHTCAMS_API FLightCamsResolver
{
public:
	bool Request(UObject* Requester, ULightCamsModeAsset* Mode, int32 Priority);
	void Clear(UObject* Requester);
	void ClearAll();
	void Prune();
	/** The winning request's mode, else the rig default, else Fallback. OutPriority gets the winner's, MIN_int32 for a default. */
	ULightCamsModeAsset* Resolve(ULightCamsRigAsset* Rig, ULightCamsModeAsset* Fallback, int32* OutPriority = nullptr);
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
	};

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

	void SetAlpha(float NewAlpha);
	/** Sets the weight and the progress that produces it, as when a lower mode is pushed back on top. */
	void SetWeight(float NewWeight);
};

struct LIGHTCAMS_API FLightCamsMemoryProbe
{
	int32 ModeArenaBytes = 0;
	int32 RigArenaBytes = 0;
	int32 CachedModeNum = 0;
	int32 CachedModeCapacity = 0;
	int32 LiveNum = 0;
	int32 LiveCapacity = 0;
	int32 RequestNum = 0;
	int32 RequestCapacity = 0;
};

struct LIGHTCAMS_API FLightCamsPitchLimits
{
	float Min = -89.0f;
	float Max = 89.0f;

	bool operator==(const FLightCamsPitchLimits& Other) const { return Min == Other.Min && Max == Other.Max; }
};

struct LIGHTCAMS_API FLightCamsRuntimeCounters
{
	uint64 Evaluations = 0;
	uint64 StageEvaluations = 0;
	uint64 SolverEvaluations = 0;
	uint64 AdditiveEvaluations = 0;
};

class LIGHTCAMS_API FLightCamsRuntime
{
public:
	void SetRig(ULightCamsRigAsset* InRig);
	void Reset();
	FLightCamsResolver& GetResolver() { return Resolver; }
	const FLightCamsResolver& GetResolver() const { return Resolver; }
	bool Evaluate(const FLightCamsContext& Context, ULightCamsModeAsset* Fallback, FLightCamsPose& OutPose);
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

private:
	struct FCache
	{
		TObjectPtr<ULightCamsModeAsset> Mode = nullptr;
		FLightCamsLayoutKey Key;
		FLightCamsStateLayout Layout;
		FLightCamsStateArena Arena;
	};

	TObjectPtr<ULightCamsRigAsset> Rig = nullptr;
	FLightCamsResolver Resolver;
	TArray<FCache, TInlineAllocator<8>> Cache;
	TArray<FLightCamsLiveEntry, TInlineAllocator<8>> Live;
	FLightCamsLayoutKey RigKey;
	FLightCamsStateLayout RigLayout;
	TArray<int32> RigSolverToSlot;
	TArray<int32> RigAdditiveToSlot;
	FLightCamsStateArena RigArena;
	/** Validation generation the layouts were last checked against. */
	uint32 CheckedGeneration = 0;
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
	bool bWarnedCacheGrowth = false;

	FCache* FindOrCreate(ULightCamsModeAsset* Mode);
	bool BuildModeLayout(FCache& Entry);
	void ResetRigState();
	bool BuildRigLayout();
	/** Rebuilds the layouts whose asset changed shape, drops modes that became invalid, suspends an invalid rig. */
	void RefreshLayouts();
	/** True when a live mode's or the rig's config count no longer matches its layout (edited without MarkModified). */
	bool HasLayoutCountMismatch() const;
	bool IsRigUsable() const { return Rig && !bRigSuspended; }
	void SelectBlend(ULightCamsModeAsset* From, ULightCamsModeAsset* To, FLightCamsLiveEntry& Entry) const;
	bool Push(ULightCamsModeAsset* Mode);
	bool RePush(int32 Existing);
	bool PushFresh(ULightCamsModeAsset* Mode);
	void ResetModeState(FCache& Entry);
	void HandOver(const FCache& Outgoing, FCache& Incoming);
	void AdvanceStack(float DeltaTime);
	bool BlendStack(const FLightCamsContext& Context, FLightCamsPose& OutPose);
	void EvaluateMode(const FLightCamsContext& Context, FCache& Entry, FLightCamsPose& Pose);
	void EvaluateSolvers(const FLightCamsContext& Context, FLightCamsPose& InOutPose);
	void EvaluateAdditives(const FLightCamsContext& Context, FLightCamsPose& InOutPose);
	void ResetPitchLimits();
};
