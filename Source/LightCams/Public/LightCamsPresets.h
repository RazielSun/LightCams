// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "LightCamsRuntime.h"
#include "LightCamsPresets.generated.h"

class AActor;
class UCameraComponent;
struct FMinimalViewInfo;

/**
 * Third-person orbit: Pivot, CrouchOffset, OrbitByPitch, optional Shoulder, LookAhead and PivotDamping, Lens, optional
 * speed FOV Drive; the mode's Recenter is set from the preset.
 */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsOrbitPreset
{
	GENERATED_BODY()

	/** Arm length behind the pivot, used when PitchDistance is empty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") float Distance = 400.0f;
	/** Optional (pitch degrees, distance) keys, e.g. closer when looking up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") TArray<FVector2D> PitchDistance;
	/** Arm height in view space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") float Height = 0.0f;
	/** Lateral shoulder offset scaled by LightCams.Param.Shoulder; zero adds no Shoulder stage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") float Shoulder = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") float FOV = 90.0f;
	/** Location and rotation lag speed; zero adds no PivotDamping stage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") float LagSpeed = 0.0f;
	/** How far the lagged pivot may trail the target (cm); zero leaves it unbounded. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") float LagMaxDistance = 300.0f;
	/** Spring-arm-on-the-capsule behaviour: the arm endpoint drops by the target's base eye height. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") bool bArmFromCapsuleCenter = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") bool bCrouch = true;
	/** Seconds of the target's travel to lead by; zero adds no LookAhead stage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") float LookAheadTime = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") float LookAheadMax = 150.0f;
	/** Degrees added to the FOV at SpeedFovAt ground speed (linear from standing); zero adds no Drive stage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") float SpeedFov = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") float SpeedFovAt = 600.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") FLightCamsRecenter Recenter;
	/** Optional (pitch degrees, cm above the pivot the view looks at) keys: the look-target curve of a follow camera. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") TArray<FVector2D> PitchLook;
};

/** A camera placed in the level: Pivot, LookAt (at the component's anchor), Lens; the rig's solvers are off. */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsFixedPreset
{
	GENERATED_BODY()

	/** 0 keeps the anchor's rotation, 1 looks at the target. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") float FollowWeight = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") FVector LookOffset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") float FOV = 70.0f;
};

/** First person: Pivot on a socket (or the eyes), a small view-space offset, Lens, pitch limits. */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsHeadPreset
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") FName Socket = TEXT("head");
	/** The component with Socket, by name; None reads the character's mesh. A first-person arms mesh the camera hangs on
	 *  ("First Person Mesh" in the First Person template) keeps the arms still in view as they animate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") FName SocketComponent = NAME_None;
	/** In the socket's own space: the relative location of a camera hung on the socket (the template's), turning with the bone. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") FVector SocketOffset = FVector::ZeroVector;
	/** View-space offset from the socket point (after SocketOffset). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") FVector Offset = FVector(5.0, 0.0, 0.0);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") float FOV = 90.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") float PitchMin = -89.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") float PitchMax = 89.0f;
};

/** Top-down, isometric or side view: Pivot with a fixed rotation, an arm along the view, optional lag, Lens. */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsOverheadPreset
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") FRotator Rotation = FRotator(-60.0, 0.0, 0.0);
	/** Turn with the target's yaw instead of a world yaw. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") bool bFollowActorYaw = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") float Distance = 800.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") float FOV = 90.0f;
	/** Positive: orthographic with this width. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") float OrthoWidth = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") float LagSpeed = 0.0f;
	/** How far the lagged pivot may trail the target (cm); zero leaves it unbounded. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") float LagMaxDistance = 300.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") bool bArmFromCapsuleCenter = true;
	/** Seconds of the target's travel to lead by; zero adds no LookAhead stage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") float LookAheadTime = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LightCams") float LookAheadMax = 300.0f;
};

/**
 * Code-built modes and rigs: the same builders serve hosts, tests, the scripting library and the adoption fallback.
 * Every builder replaces the mode's stages (scalars like BlendIn stay) and bumps the validation generation.
 */
namespace LightCamsPresets
{
	LIGHTCAMS_API void Orbit(ULightCamsModeAsset& Mode, const FLightCamsOrbitPreset& Preset);
	LIGHTCAMS_API void Head(ULightCamsModeAsset& Mode, const FLightCamsHeadPreset& Preset);
	LIGHTCAMS_API void Overhead(ULightCamsModeAsset& Mode, const FLightCamsOverheadPreset& Preset);

	/** Main ray of Radius plus, with bProbes, two predictive side probes every other frame. Replaces solvers. */
	LIGHTCAMS_API void Collision(ULightCamsRigAsset& Rig, float Radius = 12.0f, bool bProbes = true);
	/** A level-placed camera mode (FLightCamsFixedPreset). Sets bSolvers off. */
	LIGHTCAMS_API void Fixed(ULightCamsModeAsset& Mode, const FLightCamsFixedPreset& Preset);
	/**
	 * Feel of the rig's collision solver: steering toward free space (degrees, zero off) and the critically damped
	 * spring frequency (zero keeps the timed blends). False when the rig has no collision solver.
	 */
	LIGHTCAMS_API bool CollisionFeel(ULightCamsRigAsset& Rig, float SteerYawMax, float SteerPitchMax, float SpringFrequency);
	/** ViewKick, FovPunch and Trauma with their defaults. Replaces additives. */
	LIGHTCAMS_API void Additives(ULightCamsRigAsset& Rig);
	/** Adds or replaces the (From, To) row; null From is the wildcard row. */
	LIGHTCAMS_API void Transition(ULightCamsRigAsset& Rig, ULightCamsModeAsset* From, ULightCamsModeAsset* To, float BlendTime,
		ELightCamsBlendFunction Function = ELightCamsBlendFunction::EaseInOut, ELightCamsBlendSpace Space = ELightCamsBlendSpace::Linear);

	/**
	 * A transient rig, outered to Outer, whose single mode reproduces what Camera shows of Target right now: an orbit
	 * that follows control rotation when the camera looks along it (with collision when it sits behind the target, on
	 * the mesh socket it is attached to when it is a first-person camera), else a view that turns with the actor when
	 * every attachment up to the root inherits its rotation, else a fixed view; same FOV and orthographic width. A spring
	 * arm that collision shortens right now counts at its free length. The adoption fallback when no rig is given.
	 * SeenView, when given, is what the player saw last frame (the camera manager's cache): it wins over the camera's
	 * transform, which cameras that compute the view in GetCameraView (Lyra's) do not keep, and a view that matches
	 * control rotation counts as following it.
	 */
	LIGHTCAMS_API ULightCamsRigAsset* MimicCamera(UObject& Outer, const UCameraComponent& Camera, const AActor& Target,
		const FMinimalViewInfo* SeenView = nullptr);
}
