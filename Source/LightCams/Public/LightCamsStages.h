// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

// The shipped stages, solvers and additives a mode or rig is made of.

#include "LightCamsNodes.h"
#include "Curves/CurveFloat.h"
#include "LightCamsStages.generated.h"

/** Warn-once flag for a missing authored socket and the socket component found by name. Kept across Reset so a cached
 *  mode does not re-warn. */
USTRUCT()
struct LIGHTCAMS_API FLightCamsPivotState
{
	GENERATED_BODY()

	bool bWarnedSocket = false;
	TWeakObjectPtr<const USceneComponent> SocketSource;
	/** Feet anchor: the crouch drop now and its rate, and whether it has started (a fresh state starts at the stance). */
	float Drop = 0.0f;
	float DropSpeed = 0.0f;
	bool bDropStarted = false;
};

/** What a Pivot stage without a socket stands on. */
UENUM(BlueprintType)
enum class ELightCamsPivotAnchor : uint8
{
	/** The target's standing eyes (FLightCamsTargetInfo::EyePivot); a CrouchOffset stage adds the crouch. */
	Eyes,
	/** PivotHeight above the target's feet, lowered by CrouchDrop with its stance through a spring. A body resize
	 *  leaves the feet in place, so the pivot does not hop on the frame the capsule changes. */
	Feet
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
	UPROPERTY(EditAnywhere, Category="Pivot") ELightCamsPivotAnchor Anchor = ELightCamsPivotAnchor::Eyes;
	/** Feet: centimetres above the feet at scale 1 (the body's scale multiplies it). */
	UPROPERTY(EditAnywhere, Category="Pivot", meta=(EditCondition="Anchor==ELightCamsPivotAnchor::Feet", ClampMin=0))
	float PivotHeight = 160.0f;
	/** Feet: how much lower the pivot sits at a full crouch (stance 1), at scale 1. */
	UPROPERTY(EditAnywhere, Category="Pivot", meta=(EditCondition="Anchor==ELightCamsPivotAnchor::Feet"))
	float CrouchDrop = 0.0f;
	/** Feet: seconds the drop takes to cover 95 % of a stance change (critically damped); 0 follows at once. */
	UPROPERTY(EditAnywhere, Category="Pivot", meta=(EditCondition="Anchor==ELightCamsPivotAnchor::Feet", ClampMin=0))
	float CrouchSettleTime = 0.2f;
	UPROPERTY(EditAnywhere, Category="Pivot") ELightCamsRotationSource RotationSource = ELightCamsRotationSource::Control;
	/** Fixed: the world rotation. ActorYaw: pitch and roll, and yaw as an offset from the target's yaw. */
	UPROPERTY(EditAnywhere, Category="Pivot", meta=(EditCondition="RotationSource!=ELightCamsRotationSource::Control"))
	FRotator FixedRotation = FRotator(-60.0, 0.0, 0.0);

	virtual FLightCamsValidationResult Validate() const override;

	virtual UScriptStruct* GetStateType() const override { return FLightCamsPivotState::StaticStruct(); }
	/** Forgets the socket component it found; the missing-socket warning stays once per mode. */
	virtual void Reset(void* State) const override
	{
		if (FLightCamsPivotState* Typed = GetState<FLightCamsPivotState>(State))
		{
			Typed->SocketSource.Reset();
			Typed->bDropStarted = false;
		}
	}
	virtual ELightCamsStagePhase GetPhase() const override { return ELightCamsStagePhase::Pivot; }
	virtual int32 GetMaxCount() const override { return 1; }
	virtual void Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;

	/** One critically damped step of Value toward Target: 95 % of a step in SettleTime, exact at any DeltaTime. */
	static void StepDrop(float& Value, float& Speed, float Target, float SettleTime, float DeltaTime);

private:
	FVector FeetPivot(const FLightCamsContext& Context, const FLightCamsTargetInfo& Info, FLightCamsPivotState* Typed) const;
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
	/** False until the first step: a fresh state (a pushed mode, a reset) starts at the current stance, not standing. */
	bool bStarted = false;
};

/** Blends the crouched-eye-height delta into Pivot and Location. */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsStage_CrouchOffset : public FLightCamsStage
{
	GENERATED_BODY()

	/** Blend progress per second; 5 completes a crouch change in 0.2 s. */
	UPROPERTY(EditAnywhere, Category="Crouch") float BlendMultiplier = 5.0f;
	/**
	 * Multiplies the target's crouch offset (crouched minus standing eye height). Above 1 for a mode framed on the
	 * head, when the crouched head drops further than the eye heights say (an over-the-shoulder aim camera).
	 */
	UPROPERTY(EditAnywhere, Category="Crouch", meta=(ClampMin=0)) float OffsetScale = 1.0f;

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

/** Lag history: the lagged pivot, the ideal pivot of the previous step and the lagged rotation. */
USTRUCT()
struct LIGHTCAMS_API FLightCamsPivotDampingState
{
	GENERATED_BODY()

	bool bInitialized = false;
	FVector LaggedPivot = FVector::ZeroVector;
	FVector PreviousIdealPivot = FVector::ZeroVector;
	FQuat LaggedRotation = FQuat::Identity;
};

/**
 * Rebuilds the authored arm around a damped pivot. Location lag integrates the pivot's motion, not its position,
 * so the trail behind a straight-moving pivot is speed / LagSpeed at any frame rate.
 */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsStage_PivotDamping : public FLightCamsStage
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Damping") bool bEnableLocationLag = false;
	UPROPERTY(EditAnywhere, Category="Damping") bool bEnableRotationLag = false;
	/** Non-positive speed snaps to the ideal value. */
	UPROPERTY(EditAnywhere, Category="Damping") float LocationLagSpeed = 10.0f;
	UPROPERTY(EditAnywhere, Category="Damping") float RotationLagSpeed = 10.0f;
	/** Longest the lagged pivot may trail the ideal pivot; zero means no clamp. */
	UPROPERTY(EditAnywhere, Category="Damping") float MaxLagDistance = 0.0f;
	/** Take over the outgoing history when both modes lag location and the keys match. */
	UPROPERTY(EditAnywhere, Category="Damping") bool bHandOver = true;
	UPROPERTY(EditAnywhere, Category="Damping") FName HandOverKey = NAME_None;

	virtual UScriptStruct* GetStateType() const override { return FLightCamsPivotDampingState::StaticStruct(); }
	virtual ELightCamsStagePhase GetPhase() const override { return ELightCamsStagePhase::Damping; }
	virtual int32 GetMaxCount() const override { return 1; }
	virtual FLightCamsValidationResult Validate() const override;
	virtual bool SupportsHandOver() const override { return bHandOver && bEnableLocationLag; }
	virtual FName GetHandOverKey() const override { return HandOverKey; }
	virtual void HandOver(void* NewState, const void* OldState) const override;
	virtual void Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
};

/** Local arm from three pitch curves, rotated by the pose and added to Pivot. */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsStage_OrbitByPitch : public FLightCamsStage
{
	GENERATED_BODY()

	/** Arm components in pivot-rotation space, evaluated at the pose pitch in degrees (positive looks up). */
	UPROPERTY(EditAnywhere, Category="Orbit") FRuntimeFloatCurve OffsetX;
	UPROPERTY(EditAnywhere, Category="Orbit") FRuntimeFloatCurve OffsetY;
	UPROPERTY(EditAnywhere, Category="Orbit") FRuntimeFloatCurve OffsetZ;

	/** Subtracts the target class default BaseEyeHeight from the arm endpoint only; the pivot stays put. */
	UPROPERTY(EditAnywhere, Category="Orbit") bool bOffsetArmFromCapsuleCenter = true;

	virtual FLightCamsValidationResult Validate() const override;
	virtual int32 GetMaxCount() const override { return 1; }
	virtual ELightCamsStagePhase GetPhase() const override { return ELightCamsStagePhase::Arm; }
	virtual void Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
};

/** Adds a view-local lateral offset scaled by the LightCams.Param.Shoulder parameter. */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsStage_Shoulder : public FLightCamsStage
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Shoulder") float Offset = 0.0f;

	virtual FLightCamsValidationResult Validate() const override;
	virtual int32 GetMaxCount() const override { return 1; }
	virtual ELightCamsStagePhase GetPhase() const override { return ELightCamsStagePhase::Arm; }
	virtual void Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
};

/** The anchor's last place, held when the anchor goes away while the mode is still live; warn-once flag. */
USTRUCT()
struct LIGHTCAMS_API FLightCamsLookAtState
{
	GENERATED_BODY()

	FTransform LastAnchor = FTransform::Identity;
	bool bHasLastAnchor = false;
	bool bWarnedAnchor = false;
};

/**
 * A camera placed in the level: the view stands at the context's anchor (a scene component the component was given,
 * e.g. a hint's camera point) and looks at the pivot plus LookOffset. FollowWeight 0 keeps the anchor's own rotation,
 * 1 follows the target. Place it after Pivot, instead of the orbit; such modes usually turn bSolvers off.
 * An anchor that goes away while the mode is live (a destroyed hint) is held where it was last; without any anchor
 * since the mode was pushed the pose is left as the earlier stages made it (and one warning is logged).
 */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsStage_LookAt : public FLightCamsStage
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="LookAt", meta=(ClampMin=0, ClampMax=1)) float FollowWeight = 1.0f;
	/** World offset from the pivot to the point looked at (cm). */
	UPROPERTY(EditAnywhere, Category="LookAt") FVector LookOffset = FVector::ZeroVector;

	virtual UScriptStruct* GetStateType() const override { return FLightCamsLookAtState::StaticStruct(); }
	virtual ELightCamsStagePhase GetPhase() const override { return ELightCamsStagePhase::Arm; }
	virtual int32 GetMaxCount() const override { return 1; }
	virtual FLightCamsValidationResult Validate() const override;
	/** Forgets the held anchor place; the missing-anchor warning stays once per mode. */
	virtual void Reset(void* State) const override;
	virtual void Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
};

/** What a Drive stage reads. */
UENUM(BlueprintType)
enum class ELightCamsDriveInput : uint8
{
	/** The pose's view pitch so far, degrees, looking up positive. */
	ViewPitch,
	/** The target's speed along the ground, cm/s. */
	GroundSpeed,
	/** The target's speed, cm/s. */
	Speed,
	/** A tagged parameter (InputParam), unset reads 0. */
	Param
};

/** What a Drive stage writes. Arm and offset outputs belong before PivotDamping, lens outputs after Lens. */
UENUM(BlueprintType)
enum class ELightCamsDriveOutput : uint8
{
	/** Degrees added to the field of view. */
	FOVAdd,
	/** Multiplier of the field of view. */
	FOVScale,
	/** Multiplier of the arm, the pivot-to-camera vector. */
	ArmScale,
	/** Centimetres to the right of the view, camera and pivot together. */
	OffsetRight,
	/** Centimetres up, camera and pivot together. */
	OffsetUp,
	/** Degrees added to the view pitch; the camera stays where it is. */
	PitchOffset,
	/** Multiplier of an orthographic width. */
	OrthoWidthScale,
	/**
	 * Centimetres above the pivot the view looks at; turned into pitch by the current arm length, so the same curve
	 * frames the same at any distance (the look-target curve of a follow camera). The camera stays where it is.
	 */
	LookOffsetUp
};

/** The smoothed output, and whether it has a first value yet. */
USTRUCT()
struct LIGHTCAMS_API FLightCamsDriveState
{
	GENERATED_BODY()

	float Value = 0.0f;
	/** Rate of the value, for bCriticallyDamped. */
	float Rate = 0.0f;
	bool bStarted = false;
};

/**
 * One curve from a camera or target input to one pose quantity: FOV from speed, arm length or shoulder from pitch,
 * framing from a gameplay parameter. Several Drive stages may sit in one mode. The output is smoothed toward the
 * curve's value over SmoothTime; a freshly pushed mode starts at the value.
 */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsStage_Drive : public FLightCamsStage
{
	GENERATED_BODY()

	FLightCamsStage_Drive();

	UPROPERTY(EditAnywhere, Category="Drive") ELightCamsDriveInput Input = ELightCamsDriveInput::GroundSpeed;
	UPROPERTY(EditAnywhere, Category="Drive", meta=(EditCondition="Input==ELightCamsDriveInput::Param")) FGameplayTag InputParam;
	/** Output value by input value; the default is flat zero. */
	UPROPERTY(EditAnywhere, Category="Drive") FRuntimeFloatCurve Curve;
	UPROPERTY(EditAnywhere, Category="Drive") ELightCamsDriveOutput Output = ELightCamsDriveOutput::FOVAdd;
	/** Seconds to close about 63% of a change (exponential); with bCriticallyDamped the spring's smoothing time (90% of
	 * a change in ~2 x SmoothTime). Zero follows at once. */
	UPROPERTY(EditAnywhere, Category="Drive", meta=(ClampMin=0)) float SmoothTime = 0.2f;
	/**
	 * Smooth with a critically damped spring instead of an exponential: the output's speed ramps up from zero, so a
	 * step in the input never starts the camera moving at full speed in one frame (seen as a jerk).
	 */
	UPROPERTY(EditAnywhere, Category="Drive") bool bCriticallyDamped = false;

	virtual UScriptStruct* GetStateType() const override { return FLightCamsDriveState::StaticStruct(); }
	/** By output: offsets and the arm before PivotDamping, lens outputs after Lens, view tilts anywhere. */
	virtual ELightCamsStagePhase GetPhase() const override;
	virtual FLightCamsValidationResult Validate() const override;
	virtual void Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;

	/** The curve's value for the current input, before smoothing. */
	float Sample(const FLightCamsContext& Context, const FLightCamsPose& Pose) const;
	static void Apply(ELightCamsDriveOutput Output, float Value, FLightCamsPose& InOutPose);
};

/** The smoothed lead offset. */
USTRUCT()
struct LIGHTCAMS_API FLightCamsLookAheadState
{
	GENERATED_BODY()

	FVector Offset = FVector::ZeroVector;
	bool bStarted = false;
};

/**
 * Leads the target's motion: pivot and camera move ahead along the target's velocity by Time seconds of travel, at most
 * MaxDistance, smoothed over SmoothTime. Place it after the orbit and before PivotDamping.
 */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsStage_LookAhead : public FLightCamsStage
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="LookAhead", meta=(ClampMin=0)) float Time = 0.3f;
	UPROPERTY(EditAnywhere, Category="LookAhead", meta=(ClampMin=0)) float MaxDistance = 150.0f;
	UPROPERTY(EditAnywhere, Category="LookAhead", meta=(ClampMin=0)) float SmoothTime = 0.4f;
	/** Ignores vertical motion (jumps, falls). */
	UPROPERTY(EditAnywhere, Category="LookAhead") bool bHorizontalOnly = true;

	virtual UScriptStruct* GetStateType() const override { return FLightCamsLookAheadState::StaticStruct(); }
	virtual ELightCamsStagePhase GetPhase() const override { return ELightCamsStagePhase::Offset; }
	virtual int32 GetMaxCount() const override { return 1; }
	virtual FLightCamsValidationResult Validate() const override;
	virtual void Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
};

/** How the collision solver decides the arm. */
UENUM(BlueprintType)
enum class ELightCamsCollisionModel : uint8
{
	/** Probe rows with world weights move a free share of the ray (the first solver). */
	Share,
	/**
	 * Arm length in centimetres: a hard cast from the pivot clamps the arm at once; a generated feeler fan shortens it
	 * by how soon the arm turns into what a feeler found; a spring with separate half-lives moves it in and out.
	 */
	Arm
};

USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsCollisionProbe
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Probe") float Yaw = 0.0f;
	UPROPERTY(EditAnywhere, Category="Probe") float Pitch = 0.0f;
	UPROPERTY(EditAnywhere, Category="Probe") float Radius = 14.0f;
	UPROPERTY(EditAnywhere, Category="Probe") float WorldWeight = 1.0f;
	UPROPERTY(EditAnywhere, Category="Probe") int32 Interval = 0;
};

USTRUCT()
struct LIGHTCAMS_API FLightCamsCollisionState
{
	GENERATED_BODY()

	float BlockedPct = 1.0f;
	/** Rate of BlockedPct while the spring moves it. */
	float BlockedVelocity = 0.0f;
	TArray<int32, TInlineAllocator<8>> FramesUntilTrace;
	/** Per probe: free share of its ray at its last trace, and which way it points from the main ray (-1, 0, 1). */
	TArray<float, TInlineAllocator<8>> ProbeFree;
	TArray<int8, TInlineAllocator<8>> ProbeYawSide;
	TArray<int8, TInlineAllocator<8>> ProbePitchSide;
	/** Current turn of the arm and view toward free space, degrees about world up and the arm's horizontal axis. */
	float SteerYaw = 0.0f;
	float SteerPitch = 0.0f;
	/** The side a steering turn picked when it started (-1, 1), kept until it is back at zero; 0 while idle. */
	int8 SteerYawSide = 0;
	int8 SteerPitchSide = 0;
	/** How long the unsteered main ray has been free, seconds. */
	float UnsteeredFreeTime = 0.0f;
	/** The turn made the shown ray worse than the unsteered one: it goes back and waits for the player or free space. */
	bool bSteerGaveUp = false;
	/** The unsteered view rotation of the last frame, to tell when the player turns the view. */
	FRotator LastViewRotation = FRotator::ZeroRotator;
	/** Seconds since the player last turned the view, and which way the last yaw turn went (-1, 0, 1). */
	float TimeSinceLook = TNumericLimits<float>::Max();
	int8 LastLookYawSign = 0;
	bool bHaveLastView = false;
	bool bWarnedBadInput = false;
	bool bWarnedMissingCollision = false;
	/** Arm model: how far the arm is pulled in from its authored length (cm), so a mode's own arm change is no motion. */
	float ArmPull = 0.0f;
	/** Rate of ArmPull, cm/s. */
	float ArmPullSpeed = 0.0f;
	/** Seconds the arm still waits before it lets out after a hard hit. */
	float ArmHold = 0.0f;
	/** The feeler traced next. */
	int32 NextFeeler = 0;
	/** The arm's start and direction last frame, to tell how fast it sweeps toward each feeler; zero before the first. */
	FVector LastArmStart = FVector::ZeroVector;
	FVector LastArmDirection = FVector::ZeroVector;
};

/**
 * Post-blend camera collision solver. Share model: one query per due probe row, probe zero is the hard main ray. Arm
 * model: the hard cast plus one feeler a frame (and a first leg while the pivot pokes out of the body).
 */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsSolver_Collision : public FLightCamsSolver
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Collision") TArray<FLightCamsCollisionProbe> Probes;
	UPROPERTY(EditAnywhere, Category="Collision") float PushOutDistance = 2.0f;
	UPROPERTY(EditAnywhere, Category="Collision") float BlendInTime = 0.1f;
	UPROPERTY(EditAnywhere, Category="Collision") float BlendOutTime = 0.15f;
	/**
	 * Pawns whose bodies block the camera channel (vehicles, large creatures, ragdolls) push the camera in like walls.
	 * Off (default): the camera sees through every pawn; character capsules never block either way.
	 */
	UPROPERTY(EditAnywhere, Category="Collision") bool bPawnsBlock = false;
	/**
	 * Natural frequency (rad/s) of a critically damped spring that moves the camera in (soft probes) and out instead of
	 * the timed blends; the hard main-ray push stays instant. Multiplied by LightCams.Param.CollisionStiffness. Zero
	 * keeps the timed blends.
	 */
	UPROPERTY(EditAnywhere, Category="Collision", meta=(ClampMin=0)) float SpringFrequency = 0.0f;
	/**
	 * Most the arm and view turn toward the freer side when the main ray is blocked (degrees); zero never turns. A turn
	 * picks its side once, from the probes of the unsteered pose, and keeps it; it grows only while the shown ray is
	 * blocked and the player has not turned the view for SteerInputCooldown, gives up when turning made the view worse
	 * than not turning, and goes back once an extra main ray along the unsteered pose has been free for
	 * SteerReturnDelay. Within the cooldown a yaw return only runs the way the player last turned.
	 */
	UPROPERTY(EditAnywhere, Category="Steer", meta=(ClampMin=0, ClampMax=90)) float SteerYawMax = 0.0f;
	UPROPERTY(EditAnywhere, Category="Steer", meta=(ClampMin=0, ClampMax=60)) float SteerPitchMax = 0.0f;
	/** Degrees per second toward the freer side, and back (easing out over the last few degrees). */
	UPROPERTY(EditAnywhere, Category="Steer", meta=(ClampMin=0)) float SteerSpeed = 60.0f;
	UPROPERTY(EditAnywhere, Category="Steer", meta=(ClampMin=0)) float SteerReturnSpeed = 20.0f;
	/** Seconds the unsteered main ray must stay free before a turn goes back, so a ray grazing an edge cannot pump it. */
	UPROPERTY(EditAnywhere, Category="Steer", meta=(ClampMin=0)) float SteerReturnDelay = 0.25f;
	/**
	 * Seconds after the player last turned the view before steering may turn it again, so a pause between stick
	 * nudges never pulls the view back to where it came from.
	 */
	UPROPERTY(EditAnywhere, Category="Steer", meta=(ClampMin=0)) float SteerInputCooldown = 1.0f;
	/** A parameter above 0.5 turns steering back off (combat). LightCams.Param.Combat by default. */
	UPROPERTY(EditAnywhere, Category="Steer") FGameplayTag SteerBlockParam;

	/** Share (Probes, blend times, SpringFrequency) or Arm (the fields below). Steering and PushOutDistance serve both. */
	UPROPERTY(EditAnywhere, Category="Collision") ELightCamsCollisionModel Model = ELightCamsCollisionModel::Share;
	/** Arm: radius of every cast, cm. Zero: the near plane's half diagonal at the pose's field of view (16:9). */
	UPROPERTY(EditAnywhere, Category="Arm", meta=(ClampMin=0)) float CastRadius = 0.0f;
	/** Arm: the feelers stand this many degrees off the arm, evenly round it; one is traced per frame in turn. */
	UPROPERTY(EditAnywhere, Category="Arm", meta=(ClampMin=1, ClampMax=60)) float FanAngle = 20.0f;
	/** Arm: number of feelers; zero turns anticipation off. */
	UPROPERTY(EditAnywhere, Category="Arm", meta=(ClampMin=0, ClampMax=16)) int32 FanCount = 6;
	/**
	 * Arm: a feeler shortens the arm by the share it found blocked, faded in as the time the arm needs to turn onto it
	 * (FanAngle over the arm's angular speed toward it) falls from this many seconds to zero. A still arm ignores it.
	 */
	UPROPERTY(EditAnywhere, Category="Arm", meta=(ClampMin=0)) float FeelerHorizon = 0.5f;
	/**
	 * Arm: seconds a spring from rest takes to cover half its way in (toward a feeler's limit) and out. The hard cast
	 * clamps at once whatever these say. Divided by LightCams.Param.CollisionStiffness.
	 */
	UPROPERTY(EditAnywhere, Category="Arm", meta=(ClampMin=0)) float HalfLifeIn = 0.06f;
	UPROPERTY(EditAnywhere, Category="Arm", meta=(ClampMin=0)) float HalfLifeOut = 0.25f;
	/** Arm: seconds the arm waits after a hard hit before it lets out, so an edge cannot pump it. */
	UPROPERTY(EditAnywhere, Category="Arm", meta=(ClampMin=0)) float ReleaseHold = 0.2f;

	FLightCamsSolver_Collision();

	virtual UScriptStruct* GetStateType() const override { return FLightCamsCollisionState::StaticStruct(); }
	virtual int32 GetMaxCount() const override { return 1; }
	virtual FLightCamsValidationResult Validate() const override;
	virtual void Reset(void* State) const override;
	/**
	 * Below a full solver share (a blend with a level camera) the steering and the soft distance mix in by the share,
	 * while the hard main ray of the mixed pose applies whole: the camera never enters a wall during the blend.
	 */
	virtual void Solve(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
	virtual bool AppliesSolverWeight() const override { return true; }
	bool IsValidConfig() const;
};

/** Spring position and velocity per axis, plus the velocity impulse that waits for the next positive step. */
USTRUCT()
struct LIGHTCAMS_API FLightCamsViewKickState
{
	GENERATED_BODY()

	FRotator Offset = FRotator::ZeroRotator;
	FRotator Velocity = FRotator::ZeroRotator;
	FRotator PendingVelocity = FRotator::ZeroRotator;
};

/**
 * View-only rotational kick on a critically damped spring. A queued kick of K degrees peaks at K degrees
 * on that axis and then decays; it never touches control rotation or the base pose.
 */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsAdditive_ViewKick : public FLightCamsAdditive
{
	GENERATED_BODY()

	/** Spring natural frequency in radians per second. */
	UPROPERTY(EditAnywhere, Category="ViewKick") float Frequency = 14.0f;
	/** Offset and velocity below this settle to exactly zero. */
	UPROPERTY(EditAnywhere, Category="ViewKick") float RestThreshold = 0.001f;

	virtual UScriptStruct* GetStateType() const override { return FLightCamsViewKickState::StaticStruct(); }
	virtual FLightCamsValidationResult Validate() const override;
	virtual void Apply(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
	/** Takes LightCams.Event.ViewKick: Rotation in degrees. */
	virtual bool HandleEvent(void* State, const FLightCamsEvent& Event) const override;
};

/** The running punch: its starting amplitude, how long it has played and the amplitude that waits for the next step. */
USTRUCT()
struct LIGHTCAMS_API FLightCamsFovPunchState
{
	GENERATED_BODY()

	float Amplitude = 0.0f;
	float Elapsed = 0.0f;
	float Pending = 0.0f;
	bool bActive = false;
};

/** View-only FOV punch: the amplitude shaped by an authored normalized curve over Duration. */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsAdditive_FovPunch : public FLightCamsAdditive
{
	GENERATED_BODY()

	FLightCamsAdditive_FovPunch();

	UPROPERTY(EditAnywhere, Category="FovPunch") float Duration = 0.25f;
	/** Multiplier over normalized time 0..1; the default falls linearly from 1 to 0. */
	UPROPERTY(EditAnywhere, Category="FovPunch") FRuntimeFloatCurve Curve;

	virtual UScriptStruct* GetStateType() const override { return FLightCamsFovPunchState::StaticStruct(); }
	virtual FLightCamsValidationResult Validate() const override;
	virtual void Apply(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
	/** Takes LightCams.Event.FovPunch: Amount in degrees. */
	virtual bool HandleEvent(void* State, const FLightCamsEvent& Event) const override;

	/** Curve multiplier at elapsed time, clamped to the authored duration. */
	float Sample(float Elapsed) const;
};

/** Current trauma, the trauma that waits for the next step, and the noise clock. */
USTRUCT()
struct LIGHTCAMS_API FLightCamsTraumaState
{
	GENERATED_BODY()

	float Trauma = 0.0f;
	float Pending = 0.0f;
	float Time = 0.0f;
};

/**
 * View-only trauma shake: hits add trauma (clamped to 0..1), it falls by DecayPerSecond, and the view shakes by
 * smooth noise scaled by trauma^Exponent, so small hits barely move it and big ones do. ScaleParam multiplies it all.
 */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsAdditive_Trauma : public FLightCamsAdditive
{
	GENERATED_BODY()

	FLightCamsAdditive_Trauma();

	/** Rotation at full trauma, degrees per axis. */
	UPROPERTY(EditAnywhere, Category="Trauma") FRotator MaxAngles = FRotator(3.0, 3.0, 2.0);
	/** Translation at full trauma in view space, centimetres (forward, right, up). */
	UPROPERTY(EditAnywhere, Category="Trauma") FVector MaxOffset = FVector::ZeroVector;
	/** Noise speed: how many independent wobbles per second. */
	UPROPERTY(EditAnywhere, Category="Trauma") float Frequency = 12.0f;
	/** Trauma lost per second; 1 lets a full hit fade in a second. */
	UPROPERTY(EditAnywhere, Category="Trauma") float DecayPerSecond = 1.0f;
	/** Shake amount is trauma raised to this power. */
	UPROPERTY(EditAnywhere, Category="Trauma") float Exponent = 2.0f;
	/** Parameter multiplying the shake (clamped to 0..10), unset reads 1. LightCams.Param.ShakeScale by default. */
	UPROPERTY(EditAnywhere, Category="Trauma") FGameplayTag ScaleParam;

	virtual UScriptStruct* GetStateType() const override { return FLightCamsTraumaState::StaticStruct(); }
	virtual FLightCamsValidationResult Validate() const override;
	virtual void Apply(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const override;
	/** Takes LightCams.Event.Trauma: Amount, 0..1, negative removes. */
	virtual bool HandleEvent(void* State, const FLightCamsEvent& Event) const override;
};
