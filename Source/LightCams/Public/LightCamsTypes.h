// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

// What the pipeline passes around: pose, parameters, sweeps, look input, the context of one step, validation results,
// events, and the plugin's parameter and event tags.

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "NativeGameplayTags.h"
#include "UObject/Interface.h"
#include "LightCamsTypes.generated.h"

class AActor;
class USceneComponent;
class UWorld;
struct FRuntimeFloatCurve;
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

/**
 * Bumps the global validation generation: every mode's and rig's cached IsRuntimeValid is recomputed, every runtime
 * rechecks its layouts. For bulk changes (an asset kit regenerating many assets); one asset's edit calls its MarkModified,
 * which only touches that asset and what uses it.
 */
LIGHTCAMS_API void LightCamsInvalidateValidation();
/** The current global validation generation; it changes only with LightCamsInvalidateValidation. Never zero. */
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
	/** Pawn bodies that block the camera channel (vehicles, ragdolls) stop the sweep; by default it sees through pawns. */
	bool bPawnsBlock = false;
	/** One more actor this sweep goes through (a camera blocking volume the solver does not count for this ray). */
	TWeakObjectPtr<AActor> AlsoIgnored;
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
	/**
	 * A world point for stages that place the camera in the level (LookAt): the anchor of the request that pushed the
	 * mode being evaluated (it lives as long as that mode is in the stack, also while it blends out or is held), else
	 * the component's own (SetAnchor); none when unset.
	 */
	TWeakObjectPtr<const USceneComponent> Anchor;
	/** The player's look input (FLightCamsViewControl); null when the host steps the pipeline without a camera manager. */
	const FLightCamsLookInput* LookInput = nullptr;
	/**
	 * The share of the picture the rig's solvers own this step: the live weight of the modes that want solvers (bSolvers).
	 * Below 1 during a blend with a mode placed in the level; the runtime skips the solvers at 0.
	 */
	float SolverWeight = 1.0f;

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

/** Diagnostics of one camera: pitch limits, memory and evaluation counters (ULightCamsComponent getters). */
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
	/** Times the layouts were checked against edited assets (RefreshLayouts). */
	uint64 LayoutRefreshes = 0;
};

class AActor;
class UPrimitiveComponent;
class USceneComponent;
struct FLightCamsContext;

/**
 * What stages and solvers know about the framed actor, described once per evaluation. The defaults come from the
 * actor (a character's standing eye height, crouch and capsule; a pawn's view location; any actor's location), and an
 * ILightCamsTargetProvider on the actor or one of its components can change any of it: a vehicle, a mount, a
 * cutscene dummy frames like a character without being one.
 */
struct LIGHTCAMS_API FLightCamsTargetInfo
{
	FVector Location = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	FVector Velocity = FVector::ZeroVector;
	/** Where the Pivot stage orbits by default: the standing eyes, whatever the crouch (CrouchOffset adds it). */
	FVector EyePivot = FVector::ZeroVector;
	/** Standing eye height above the collision center; an orbit armed from the capsule center drops by it. */
	float EyeHeight = 0.0f;
	/** Vertical eye change the crouch stage blends toward now: crouched minus standing eye height, else zero. */
	float CrouchOffset = 0.0f;
	/** The body the camera stays out of, and its half height; the collision solver measures from it. */
	TWeakObjectPtr<UPrimitiveComponent> Collision;
	float CollisionHalfHeight = 0.0f;
	/** The component whose sockets the Pivot stage's SocketName names. */
	TWeakObjectPtr<USceneComponent> SocketSource;
	/** The body's up, the bottom of its collision (a resize leaves it in place) and its vertical scale. */
	FVector Up = FVector::UpVector;
	FVector Feet = FVector::ZeroVector;
	float Scale = 1.0f;
	/** How far the body is into its crouch: 0 standing, 1 at its crouched height. Read from the collision height. */
	float Stance = 0.0f;
};

UINTERFACE(MinimalAPI, meta=(CannotImplementInterfaceInBlueprint))
class ULightCamsTargetProvider : public UInterface
{
	GENERATED_BODY()
};

/** Implemented by an actor, or one of its components, that frames differently from what its class says. */
class LIGHTCAMS_API ILightCamsTargetProvider
{
	GENERATED_BODY()

public:
	/** Info arrives filled with the defaults; change what differs. Runs once per camera evaluation. */
	virtual void DescribeLightCamsTarget(FLightCamsTargetInfo& Info) const = 0;
};

/**
 * Which of a target's objects describe it: its provider (the actor or a component) and, for a pawn that is no
 * character, its skeletal mesh. Kept by whoever describes the same target every frame (the runtime, recentering), so a
 * description does not search the actor's components each time; it looks again when the target, its number of
 * components or the provider changes.
 */
struct LIGHTCAMS_API FLightCamsTargetLookup
{
	TWeakObjectPtr<const AActor> Target;
	TWeakObjectPtr<const UObject> Provider;
	TWeakObjectPtr<USceneComponent> Mesh;
	int32 ComponentCount = -1;
	bool bHasProvider = false;
	bool bHasMesh = false;
};

namespace LightCamsTarget
{
	/** The defaults for Target, then its provider (the actor first, else its first component that implements one). */
	LIGHTCAMS_API void Describe(const AActor* Target, FLightCamsTargetInfo& Out);
	/** Describe with Lookup remembering the provider and mesh between calls for the same target. */
	LIGHTCAMS_API void Describe(const AActor* Target, FLightCamsTargetInfo& Out, FLightCamsTargetLookup& Lookup);
	/** The context's described target, or Scratch described from Context.Target when a caller drove a stage directly. */
	LIGHTCAMS_API const FLightCamsTargetInfo& Get(const FLightCamsContext& Context, FLightCamsTargetInfo& Scratch);
}
