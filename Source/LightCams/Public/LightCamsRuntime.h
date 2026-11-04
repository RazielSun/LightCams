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
class UWorld;

LIGHTCAMS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_LightCams_Param_Shoulder);
LIGHTCAMS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_LightCams_Param_AimAlpha);

USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsPose
{
	GENERATED_BODY()

	UPROPERTY() FVector Location = FVector::ZeroVector;
	UPROPERTY() FRotator Rotation = FRotator::ZeroRotator;
	UPROPERTY() float FOV = 90.0f;
	UPROPERTY() FVector Pivot = FVector::ZeroVector;

	bool IsFinite() const;
	static FLightCamsPose Blend(const FLightCamsPose& A, const FLightCamsPose& B, float Alpha);
};

struct LIGHTCAMS_API FLightCamsParams
{
	bool Set(FGameplayTag Name, float Value);
	float Get(FGameplayTag Name, float DefaultValue = 0.0f) const;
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

USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsStage
{
	GENERATED_BODY()

	virtual ~FLightCamsStage() = default;
	virtual UScriptStruct* GetStateType() const { return nullptr; }
	/** Runtime-safe check of the authored scalars and curves; an invalid stage makes its mode unusable. */
	virtual FLightCamsValidationResult Validate() const { return FLightCamsValidationResult::Valid(); }
	virtual void Reset(void* State) const {}
	virtual bool SupportsHandOver() const { return false; }
	virtual FName GetHandOverKey() const { return NAME_None; }
	virtual void HandOver(void* NewState, const void* OldState) const {}
	virtual void Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const {}
};

USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsSolver
{
	GENERATED_BODY()

	virtual ~FLightCamsSolver() = default;
	virtual UScriptStruct* GetStateType() const { return nullptr; }
	virtual FLightCamsValidationResult Validate() const { return FLightCamsValidationResult::Valid(); }
	virtual void Reset(void* State) const {}
	virtual void Solve(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const {}
};

USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsAdditive
{
	GENERATED_BODY()

	virtual ~FLightCamsAdditive() = default;
	virtual UScriptStruct* GetStateType() const { return nullptr; }
	virtual FLightCamsValidationResult Validate() const { return FLightCamsValidationResult::Valid(); }
	virtual void Reset(void* State) const {}
	/** Applies to the copy of the base pose that becomes the final view; it must not touch anything else. */
	virtual void Apply(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const {}
	/** Queues a rotational view impulse in the additive's state. Returns false when this additive ignores it. */
	virtual bool QueueViewKick(void* State, const FRotator& Kick) const { return false; }
	/** Queues a field-of-view punch in the additive's state. Returns false when this additive ignores it. */
	virtual bool QueueFovPunch(void* State, float Degrees) const { return false; }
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

	UPROPERTY(EditAnywhere) TObjectPtr<ULightCamsModeAsset> From = nullptr;
	UPROPERTY(EditAnywhere) TObjectPtr<ULightCamsModeAsset> To = nullptr;
	UPROPERTY(EditAnywhere) float BlendTime = 0.0f;
	UPROPERTY(EditAnywhere) ELightCamsBlendFunction BlendFunction = ELightCamsBlendFunction::Linear;
	UPROPERTY(EditAnywhere) float BlendExponent = 4.0f;
};

UCLASS(BlueprintType)
class LIGHTCAMS_API ULightCamsModeAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) FGameplayTag ModeTag;
	UPROPERTY(EditAnywhere) TArray<TInstancedStruct<FLightCamsStage>> Stages;
	UPROPERTY(EditAnywhere) float BlendIn = 0.0f;
	UPROPERTY(EditAnywhere) ELightCamsBlendFunction BlendFunction = ELightCamsBlendFunction::Linear;
	UPROPERTY(EditAnywhere) float BlendExponent = 4.0f;
	UPROPERTY(EditAnywhere) float PitchMin = -89.0f;
	UPROPERTY(EditAnywhere) float PitchMax = 89.0f;

	/** Runtime-safe rejection rules; the one rule set that the editor validation also reports. */
	FLightCamsValidationResult ValidateRuntime() const;
	/** ValidateRuntime plus the rules that only apply to authored shipped modes: Pivot and Lens, each exactly once. */
	FLightCamsValidationResult ValidateAuthoring() const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};

UCLASS(BlueprintType)
class LIGHTCAMS_API ULightCamsRigAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) TObjectPtr<ULightCamsModeAsset> DefaultMode = nullptr;
	UPROPERTY(EditAnywhere) TArray<FLightCamsTransition> Transitions;
	UPROPERTY(EditAnywhere) TArray<TInstancedStruct<FLightCamsSolver>> Solvers;
	UPROPERTY(EditAnywhere) TArray<TInstancedStruct<FLightCamsAdditive>> Additives;
	UPROPERTY(EditAnywhere) float PitchLimitBlendSpeed = 180.0f;

	FLightCamsValidationResult ValidateRuntime() const;
	/** ValidateRuntime plus duplicate mode tags across the rig's default and transition modes. */
	FLightCamsValidationResult ValidateAuthoring() const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};

struct LIGHTCAMS_API FLightCamsStateSlot
{
	UScriptStruct* Type = nullptr;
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
	void AddReferencedObjects(FReferenceCollector& Collector, const UObject* Owner) const;

private:
	FLightCamsStateLayout Layout;
	uint8* Memory = nullptr;
	int32 Initialized = 0;
};

class LIGHTCAMS_API FLightCamsResolver
{
public:
	bool Request(UObject* Requester, ULightCamsModeAsset* Mode, int32 Priority);
	void Clear(UObject* Requester);
	void ClearAll();
	void Prune();
	ULightCamsModeAsset* Resolve(ULightCamsRigAsset* Rig, ULightCamsModeAsset* Fallback);
	void AddReferencedObjects(FReferenceCollector& Collector) const;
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
	/** Queue view-only presentation impulses on the rig's additives. False when no additive takes them. */
	bool AddViewKick(const FRotator& Kick);
	bool AddFovPunch(float Degrees);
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
	void AddReferencedObjects(FReferenceCollector& Collector, const UObject* Owner) const;
	const TArray<FLightCamsLiveEntry, TInlineAllocator<8>>& GetLive() const { return Live; }

private:
	struct FCache
	{
		TObjectPtr<ULightCamsModeAsset> Mode = nullptr;
		FLightCamsStateLayout Layout;
		FLightCamsStateArena Arena;
	};

	TObjectPtr<ULightCamsRigAsset> Rig = nullptr;
	FLightCamsResolver Resolver;
	TArray<FCache, TInlineAllocator<8>> Cache;
	TArray<FLightCamsLiveEntry, TInlineAllocator<8>> Live;
	FLightCamsStateLayout RigLayout;
	TArray<int32> RigSolverToSlot;
	TArray<int32> RigAdditiveToSlot;
	FLightCamsStateArena RigArena;
	FLightCamsPose BasePose;
	FLightCamsRuntimeCounters Counters;
	FLightCamsPitchLimits DesiredPitch;
	FLightCamsPitchLimits EffectivePitch;
	uint64 LastPitchFrame = 0;
	bool bPitchAdvanced = false;
	bool bHasBasePose = false;
	bool bWarnedCacheGrowth = false;

	FCache* FindOrCreate(ULightCamsModeAsset* Mode);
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
