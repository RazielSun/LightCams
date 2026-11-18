// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "LightCamsRuntime.h"
#include "LightCamsStagePivot.generated.h"

/** Warn-once flag for a missing authored socket and the socket component found by name. Kept across Reset so a cached
 *  mode does not re-warn. */
USTRUCT()
struct LIGHTCAMS_API FLightCamsPivotState
{
	GENERATED_BODY()

	bool bWarnedSocket = false;
	TWeakObjectPtr<const USceneComponent> SocketSource;
};

/** Where the view direction comes from. */
UENUM(BlueprintType)
enum class ELightCamsRotationSource : uint8
{
	/** The controller's rotation, pitch clamped to the effective limits. */
	Control,
	/** FixedRotation in world space: top-down, isometric, side views. */
	Fixed,
	/** FixedRotation's pitch and roll, and the target's yaw plus FixedRotation's yaw: a view that turns with the body. */
	ActorYaw
};

/** Sets Pivot and Location from the target's eye pivot or an authored socket, and Rotation from the rotation source. */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsStage_Pivot : public FLightCamsStage
{
	GENERATED_BODY()

	/** Skeletal socket on the target to orbit instead of the eyes. A missing socket warns once and uses the eyes. */
	UPROPERTY(EditAnywhere, Category="Pivot") FName SocketName = NAME_None;
	/** Name of the target's component that has SocketName, such as a first-person arms mesh the template camera hung on
	 *  ("First Person Mesh"). None: the component the target description names (a character's mesh). */
	UPROPERTY(EditAnywhere, Category="Pivot") FName SocketComponent = NAME_None;
	/** Offset in the socket's own space, as a camera hung on the socket sits at its relative location: it turns with the
	 *  bone (head bob, aim offset) the way that camera does. */
	UPROPERTY(EditAnywhere, Category="Pivot") FVector SocketOffset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, Category="Pivot") ELightCamsRotationSource RotationSource = ELightCamsRotationSource::Control;
	/** Fixed: the world rotation. ActorYaw: pitch and roll, and yaw as an offset from the target's yaw. */
	UPROPERTY(EditAnywhere, Category="Pivot", meta=(EditCondition="RotationSource!=ELightCamsRotationSource::Control"))
	FRotator FixedRotation = FRotator(-60.0, 0.0, 0.0);

	virtual FLightCamsValidationResult Validate() const override;

	virtual UScriptStruct* GetStateType() const override { return FLightCamsPivotState::StaticStruct(); }
	/** Forgets the socket component it found; the missing-socket warning stays once per mode. */
	virtual void Reset(void* State) const override
	{
		if (FLightCamsPivotState* Typed = GetState<FLightCamsPivotState>(State)) { Typed->SocketSource.Reset(); }
	}
	virtual ELightCamsStagePhase GetPhase() const override { return ELightCamsStagePhase::Pivot; }
	virtual int32 GetMaxCount() const override { return 1; }
	virtual void Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
};

/** Crouch blend: current/initial/target vertical offset and the blend progress between the last two. */
USTRUCT()
struct LIGHTCAMS_API FLightCamsCrouchState
{
	GENERATED_BODY()

	float CurrentOffset = 0.0f;
	float InitialOffset = 0.0f;
	float TargetOffset = 0.0f;
	float BlendPct = 1.0f;
};

/** Blends the crouched-eye-height delta into Pivot and Location. */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsStage_CrouchOffset : public FLightCamsStage
{
	GENERATED_BODY()

	/** Blend progress per second; 5 completes a crouch change in 0.2 s. */
	UPROPERTY(EditAnywhere, Category="Crouch") float BlendMultiplier = 5.0f;

	virtual UScriptStruct* GetStateType() const override { return FLightCamsCrouchState::StaticStruct(); }
	virtual ELightCamsStagePhase GetPhase() const override { return ELightCamsStagePhase::Pivot; }
	virtual int32 GetMaxCount() const override { return 1; }
	virtual FLightCamsValidationResult Validate() const override;
	virtual void Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
};

/** Writes the field of view, or the orthographic width. Invalid values fall back to the pose's current lens. */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsStage_Lens : public FLightCamsStage
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Lens") float FOV = 80.0f;
	/** Positive: orthographic projection with this width. Zero keeps the component's projection. */
	UPROPERTY(EditAnywhere, Category="Lens") float OrthoWidth = 0.0f;
	/** Parameter multiplying FOV (perspective) or OrthoWidth; unset reads 1. LightCams.Param.Zoom by default. */
	UPROPERTY(EditAnywhere, Category="Lens") FGameplayTag ZoomParam;
	/** Bounds of the zoomed lens; the multiplier is clamped into them. */
	UPROPERTY(EditAnywhere, Category="Lens") FVector2f ZoomRange = FVector2f(0.1f, 10.0f);

	FLightCamsStage_Lens();
	virtual ELightCamsStagePhase GetPhase() const override { return ELightCamsStagePhase::Lens; }
	virtual int32 GetMaxCount() const override { return 1; }

	virtual FLightCamsValidationResult Validate() const override;
	virtual void Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
};
