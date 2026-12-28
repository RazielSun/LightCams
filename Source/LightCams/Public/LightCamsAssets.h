// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

// The authored assets: modes (a chain of stages, blend, pitch, recentering) and rigs (default mode, transitions,
// solvers, additives), with their validation.

#include "Engine/DataAsset.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif
#include "StructUtils/InstancedStruct.h"
#include "LightCamsNodes.h"
#include "LightCamsAssets.generated.h"

class ULightCamsModeAsset;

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

/** How a camera blends from one mode to the next. */
UENUM(BlueprintType)
enum class ELightCamsBlendModel : uint8
{
	/** Every live mode is evaluated and the poses are mixed by weight. */
	Stack,
	/**
	 * Only the top mode is evaluated. On a change the gap between the shown pose and the new mode's pose is kept as an
	 * offset (location in the new pose's frame, rotation as a quaternion, FOV) and eased to zero over the blend time,
	 * so an interruption starts again from what is on screen and never pops. A mode that comes back while it still
	 * owns a share s eases over (1 - s) of its time, at least a quarter. Mode weights still report the shares.
	 */
	OffsetDecay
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
	 * While this mode is on top, the player's look input does not turn control rotation: the camera manager records it
	 * (FLightCamsLookInput) and drops it. For a camera placed in the level, whose picture ignores control rotation, so
	 * "forward" does not turn unseen. A mode pushed above it (aiming) gets look back at once.
	 */
	UPROPERTY(EditAnywhere, Category="Mode") bool bBlockLook = false;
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
	/** ValidateRuntime().bValid computed once per revision of this mode; the per-frame paths use this one. */
	bool IsRuntimeValid() const;
	/**
	 * Call after changing this mode at runtime from code: its revision moves on, so its cached validity, the rigs that
	 * use it and the runtimes that run it recheck. Loading and editor edits call it themselves.
	 */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void MarkModified();
	/** Moves on with every MarkModified (load, editor edit, code edit). Never zero. */
	uint32 GetRevision() const { return Revision; }

	virtual void PostLoad() override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
	virtual void PostEditUndo() override;
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

private:
	uint32 Revision = 1;
	mutable uint32 ValidatedGeneration = 0;
	mutable uint32 ValidatedRevision = 0;
	mutable bool bValidatedResult = false;
};

UCLASS(BlueprintType)
class LIGHTCAMS_API ULightCamsRigAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Modes") TObjectPtr<ULightCamsModeAsset> DefaultMode = nullptr;
	/**
	 * The other modes a camera on this rig runs: RequestMode accepts only these, the default mode and the transition
	 * modes (HasMode). A tagged one is also found by RequestModeByTag (FindMode).
	 */
	UPROPERTY(EditAnywhere, Category="Modes") TArray<TObjectPtr<ULightCamsModeAsset>> Modes;
	UPROPERTY(EditAnywhere, Category="Modes") TArray<FLightCamsTransition> Transitions;
	UPROPERTY(EditAnywhere, Category="Solvers") TArray<TInstancedStruct<FLightCamsSolver>> Solvers;
	UPROPERTY(EditAnywhere, Category="Additives") TArray<TInstancedStruct<FLightCamsAdditive>> Additives;
	UPROPERTY(EditAnywhere, Category="Pitch") float PitchLimitBlendSpeed = 180.0f;
	/** How far ahead of each pose its aim point lies for AimPoint blends (cm). */
	UPROPERTY(EditAnywhere, Category="Modes") float BlendAimDistance = 2000.0f;
	/** How a mode change reaches the picture (ELightCamsBlendModel). */
	UPROPERTY(EditAnywhere, Category="Modes") ELightCamsBlendModel BlendModel = ELightCamsBlendModel::Stack;
	/**
	 * A target that moves farther than this between two evaluations, beyond what its own velocity covers in that step,
	 * has teleported: the camera's state (lag, springs, blends) restarts at the new place instead of trailing from the
	 * old one. Zero never restarts on distance.
	 */
	UPROPERTY(EditAnywhere, Category="Modes", meta=(ClampMin=0)) float TeleportDistance = 1000.0f;

	/** The rig's mode with exactly this tag: the default mode, then Modes, then the transition modes; null if none. */
	ULightCamsModeAsset* FindMode(FGameplayTag ModeTag) const;
	/** True for the default mode, a listed mode or a transition's mode: the only modes a camera on this rig runs. */
	bool HasMode(const ULightCamsModeAsset* Mode) const;

	FLightCamsValidationResult ValidateRuntime() const;
	/** ValidateRuntime plus duplicate mode tags across the rig's default, listed and transition modes. */
	FLightCamsValidationResult ValidateAuthoring() const;
	/** ValidateRuntime().bValid computed once per dependency key (this rig's revision and its modes'). */
	bool IsRuntimeValid() const;
	/** Call after changing this rig at runtime from code: it and the runtimes that run it recheck (see the mode's). */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void MarkModified();
	uint32 GetRevision() const { return Revision; }
	/** This rig's revision mixed with the identity and revision of every mode it names: changes when any of them does. */
	uint64 GetDependencyKey() const;

	virtual void PostLoad() override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
	virtual void PostEditUndo() override;
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

private:
	/** Every mode the rig names once, in FindMode's order: default, Modes, transitions. Nulls included. */
	TArray<ULightCamsModeAsset*, TInlineAllocator<16>> GetAllModes() const;

	uint32 Revision = 1;
	mutable uint32 ValidatedGeneration = 0;
	mutable uint64 ValidatedKey = 0;
	mutable bool bValidatedResult = false;
};
