// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsPresets.h"

#include "Camera/CameraComponent.h"
#include "Camera/CameraTypes.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/SpringArmComponent.h"
#include "LightCamsAdditives.h"
#include "LightCamsSolverCollision.h"
#include "LightCamsStageOrbit.h"
#include "LightCamsStagePivot.h"
#include "LightCamsStageDrive.h"
#include "LightCamsStageLookAt.h"
#include "LightCamsStagePivotDamping.h"
#include "LightCamsTarget.h"

namespace LightCamsPresetsPrivate
{
	template <typename T>
	T& Add(ULightCamsModeAsset& Mode)
	{
		return Mode.Stages.Add_GetRef(TInstancedStruct<FLightCamsStage>::Make<T>()).template GetMutable<T>();
	}

	void Keys(FRuntimeFloatCurve& Curve, TConstArrayView<FVector2f> Points)
	{
		FRichCurve* Rich = Curve.GetRichCurve();
		Rich->Reset();
		for (const FVector2f& Point : Points)
		{
			Rich->SetKeyInterpMode(Rich->AddKey(Point.X, Point.Y), RCIM_Cubic);
		}
	}

	FLightCamsStage_OrbitByPitch& Arm(ULightCamsModeAsset& Mode, TConstArrayView<FVector2f> X, float Y, float Z, bool bFromCapsule)
	{
		FLightCamsStage_OrbitByPitch& Orbit = Add<FLightCamsStage_OrbitByPitch>(Mode);
		Keys(Orbit.OffsetX, X);
		Keys(Orbit.OffsetY, { FVector2f(0.0f, Y) });
		Keys(Orbit.OffsetZ, { FVector2f(0.0f, Z) });
		Orbit.bOffsetArmFromCapsuleCenter = bFromCapsule;
		return Orbit;
	}

	void Lag(ULightCamsModeAsset& Mode, float Speed, bool bRotation, float MaxDistance)
	{
		if (Speed <= 0.0f) return;
		FLightCamsStage_PivotDamping& Damping = Add<FLightCamsStage_PivotDamping>(Mode);
		Damping.bEnableLocationLag = true;
		Damping.bEnableRotationLag = bRotation;
		Damping.LocationLagSpeed = Damping.RotationLagSpeed = Speed;
		Damping.MaxLagDistance = FMath::Max(MaxDistance, 0.0f);
	}

	void LookAhead(ULightCamsModeAsset& Mode, float Time, float Max)
	{
		if (Time <= 0.0f) return;
		FLightCamsStage_LookAhead& Stage = Add<FLightCamsStage_LookAhead>(Mode);
		Stage.Time = Time;
		Stage.MaxDistance = Max;
	}

	void Lens(ULightCamsModeAsset& Mode, float Fov, float OrthoWidth)
	{
		FLightCamsStage_Lens& Lens = Add<FLightCamsStage_Lens>(Mode);
		Lens.FOV = Fov;
		Lens.OrthoWidth = OrthoWidth;
	}

	template <typename T>
	T* NewTransient(UObject& Outer, const TCHAR* Name)
	{
		return NewObject<T>(&Outer, MakeUniqueObjectName(&Outer, T::StaticClass(), Name), RF_Transient);
	}

	/** The camera sits on a socket of one of the target's components: the described SocketSource, or another one (a
	 *  first-person arms mesh) the Pivot stage then names. */
	bool TryGetMeshSocket(const UCameraComponent& Camera, const AActor& Target, FVector& OutSocket, FName& OutComponent)
	{
		const USceneComponent* Source = Camera.GetAttachParent();
		const FName Socket = Camera.GetAttachSocketName();
		if (!Source || Source->GetOwner() != &Target || Socket.IsNone() || !Source->DoesSocketExist(Socket))
		{
			return false;
		}
		OutSocket = Source->GetSocketLocation(Socket);
		OutComponent = Source->GetFName();
		return true;
	}

	/** Every attachment from the camera up to the root inherits rotation, and a spring arm on the way inherits yaw. */
	bool TurnsWithActor(const UCameraComponent& Camera, const AActor& Target)
	{
		const USceneComponent* Root = Target.GetRootComponent();
		const USceneComponent* Component = &Camera;
		for (; Component && Component != Root; Component = Component->GetAttachParent())
		{
			const USpringArmComponent* SpringArm = Cast<USpringArmComponent>(Component);
			if (Component->IsUsingAbsoluteRotation() || (SpringArm && !SpringArm->bInheritYaw))
			{
				return false;
			}
		}
		return Component && Component == Root;
	}
}

using namespace LightCamsPresetsPrivate;

void LightCamsPresets::Orbit(ULightCamsModeAsset& Mode, const FLightCamsOrbitPreset& Preset)
{
	Mode.Stages.Reset();
	Add<FLightCamsStage_Pivot>(Mode);
	if (Preset.bCrouch) Add<FLightCamsStage_CrouchOffset>(Mode);
	TArray<FVector2f, TInlineAllocator<8>> X;
	for (const FVector2D& Key : Preset.PitchDistance) X.Add(FVector2f(float(Key.X), float(-Key.Y)));
	if (X.IsEmpty()) X.Add(FVector2f(0.0f, -Preset.Distance));
	Arm(Mode, X, 0.0f, Preset.Height, Preset.bArmFromCapsuleCenter);
	if (Preset.Shoulder != 0.0f) Add<FLightCamsStage_Shoulder>(Mode).Offset = Preset.Shoulder;
	LookAhead(Mode, Preset.LookAheadTime, Preset.LookAheadMax);
	Lag(Mode, Preset.LagSpeed, true, Preset.LagMaxDistance);
	Lens(Mode, Preset.FOV, 0.0f);
	if (Preset.SpeedFov != 0.0f && Preset.SpeedFovAt > 0.0f)
	{
		FLightCamsStage_Drive& Drive = Add<FLightCamsStage_Drive>(Mode);
		Drive.Input = ELightCamsDriveInput::GroundSpeed;
		Drive.Output = ELightCamsDriveOutput::FOVAdd;
		Keys(Drive.Curve, { FVector2f(0.0f, 0.0f), FVector2f(Preset.SpeedFovAt, Preset.SpeedFov) });
	}
	if (!Preset.PitchLook.IsEmpty())
	{
		// After the lens and damping: only the view tilts toward the look target, the camera stays.
		FLightCamsStage_Drive& Look = Add<FLightCamsStage_Drive>(Mode);
		Look.Input = ELightCamsDriveInput::ViewPitch;
		Look.Output = ELightCamsDriveOutput::LookOffsetUp;
		Look.SmoothTime = 0.0f;
		TArray<FVector2f, TInlineAllocator<8>> LookKeys;
		for (const FVector2D& Key : Preset.PitchLook) LookKeys.Add(FVector2f(float(Key.X), float(Key.Y)));
		Keys(Look.Curve, LookKeys);
	}
	Mode.Recenter = Preset.Recenter;
	Mode.MarkModified();
}

void LightCamsPresets::Head(ULightCamsModeAsset& Mode, const FLightCamsHeadPreset& Preset)
{
	Mode.Stages.Reset();
	FLightCamsStage_Pivot& Pivot = Add<FLightCamsStage_Pivot>(Mode);
	Pivot.SocketName = Preset.Socket;
	Pivot.SocketComponent = Preset.SocketComponent;
	Pivot.SocketOffset = Preset.SocketOffset;
	Arm(Mode, { FVector2f(0.0f, Preset.Offset.X) }, Preset.Offset.Y, Preset.Offset.Z, false);
	Lens(Mode, Preset.FOV, 0.0f);
	Mode.PitchMin = Preset.PitchMin;
	Mode.PitchMax = Preset.PitchMax;
	Mode.MarkModified();
}

void LightCamsPresets::Overhead(ULightCamsModeAsset& Mode, const FLightCamsOverheadPreset& Preset)
{
	Mode.Stages.Reset();
	FLightCamsStage_Pivot& Pivot = Add<FLightCamsStage_Pivot>(Mode);
	Pivot.RotationSource = Preset.bFollowActorYaw ? ELightCamsRotationSource::ActorYaw : ELightCamsRotationSource::Fixed;
	Pivot.FixedRotation = Preset.Rotation;
	Arm(Mode, { FVector2f(0.0f, -Preset.Distance) }, 0.0f, 0.0f, Preset.bArmFromCapsuleCenter);
	LookAhead(Mode, Preset.LookAheadTime, Preset.LookAheadMax);
	Lag(Mode, Preset.LagSpeed, false, Preset.LagMaxDistance);
	Lens(Mode, Preset.FOV, Preset.OrthoWidth);
	Mode.MarkModified();
}

void LightCamsPresets::Fixed(ULightCamsModeAsset& Mode, const FLightCamsFixedPreset& Preset)
{
	Mode.Stages.Reset();
	Add<FLightCamsStage_Pivot>(Mode);
	FLightCamsStage_LookAt& LookAt = Add<FLightCamsStage_LookAt>(Mode);
	LookAt.FollowWeight = FMath::Clamp(Preset.FollowWeight, 0.0f, 1.0f);
	LookAt.LookOffset = Preset.LookOffset;
	Lens(Mode, Preset.FOV, 0.0f);
	Mode.bSolvers = false;
	Mode.MarkModified();
}

bool LightCamsPresets::CollisionFeel(ULightCamsRigAsset& Rig, float SteerYawMax, float SteerPitchMax, float SpringFrequency)
{
	for (TInstancedStruct<FLightCamsSolver>& Solver : Rig.Solvers)
	{
		if (FLightCamsSolver_Collision* Collision = Solver.GetMutablePtr<FLightCamsSolver_Collision>())
		{
			Collision->SteerYawMax = SteerYawMax;
			Collision->SteerPitchMax = SteerPitchMax;
			Collision->SpringFrequency = SpringFrequency;
			Rig.MarkModified();
			return true;
		}
	}
	return false;
}

void LightCamsPresets::Collision(ULightCamsRigAsset& Rig, float Radius, bool bProbes)
{
	FLightCamsSolver_Collision Collision;
	auto Probe = [&Collision](float Yaw, float ProbeRadius, float Weight, int32 Interval)
	{
		FLightCamsCollisionProbe& Added = Collision.Probes.AddDefaulted_GetRef();
		Added.Yaw = Yaw;
		Added.Radius = ProbeRadius;
		Added.WorldWeight = Weight;
		Added.Interval = Interval;
	};
	Probe(0.0f, Radius, 1.0f, 0);
	if (bProbes)
	{
		Probe(20.0f, Radius * 0.8f, 0.5f, 2);
		Probe(-20.0f, Radius * 0.8f, 0.5f, 2);
	}
	Rig.Solvers.Reset();
	Rig.Solvers.Add(TInstancedStruct<FLightCamsSolver>::Make<FLightCamsSolver_Collision>(Collision));
	Rig.MarkModified();
}

void LightCamsPresets::Additives(ULightCamsRigAsset& Rig)
{
	Rig.Additives.Reset();
	Rig.Additives.Add(TInstancedStruct<FLightCamsAdditive>::Make<FLightCamsAdditive_ViewKick>());
	Rig.Additives.Add(TInstancedStruct<FLightCamsAdditive>::Make<FLightCamsAdditive_FovPunch>());
	Rig.Additives.Add(TInstancedStruct<FLightCamsAdditive>::Make<FLightCamsAdditive_Trauma>());
	Rig.MarkModified();
}

void LightCamsPresets::Transition(ULightCamsRigAsset& Rig, ULightCamsModeAsset* From, ULightCamsModeAsset* To, float BlendTime,
	ELightCamsBlendFunction Function, ELightCamsBlendSpace Space)
{
	FLightCamsTransition* Row = Rig.Transitions.FindByPredicate([From, To](const FLightCamsTransition& T) { return T.From == From && T.To == To; });
	if (!Row) Row = &Rig.Transitions.AddDefaulted_GetRef();
	Row->From = From;
	Row->To = To;
	Row->BlendTime = BlendTime;
	Row->BlendFunction = Function;
	Row->BlendSpace = Space;
	Rig.MarkModified();
}

ULightCamsRigAsset* LightCamsPresets::MimicCamera(UObject& Outer, const UCameraComponent& Camera, const AActor& Target,
	const FMinimalViewInfo* SeenView)
{
	// The pivot the Pivot stage would use, so the arm is measured from the same point it is rebuilt from.
	FLightCamsPose Probe;
	FLightCamsContext Context;
	Context.Target = const_cast<AActor*>(&Target);
	FLightCamsTargetInfo Info;
	LightCamsTarget::Describe(&Target, Info);
	Context.TargetInfo = &Info;
	FLightCamsStage_Pivot().Evaluate(Context, nullptr, Probe);
	const FVector Pivot = Probe.Pivot;

	FVector Location = SeenView ? SeenView->Location : Camera.GetComponentLocation();
	const FRotator Rotation = SeenView ? SeenView->Rotation : Camera.GetComponentRotation();
	FRotator Control = Rotation;
	const APawn* Pawn = Cast<APawn>(&Target);
	const AController* Controller = Pawn ? Pawn->GetController() : nullptr;
	if (Controller) Control = Controller->GetControlRotation();
	// The camera or its spring arm says whether the view follows control rotation. A seen view that matches the
	// control rotation also does: cameras that compute the view themselves set neither flag.
	const USpringArmComponent* SpringArm = Cast<USpringArmComponent>(Camera.GetAttachParent());
	const bool bSeenFollows = SeenView && Controller && Rotation.Equals(Control, 2.0f);
	const bool bFollowsControl = Camera.bUsePawnControlRotation || (SpringArm && SpringArm->bUsePawnControlRotation) || bSeenFollows;
	// A spring arm that collision pushes in right now: the mode keeps the arm's free length, the collision solver
	// shortens it again where needed.
	if (SpringArm && SpringArm->IsCollisionFixApplied())
	{
		Location += SpringArm->GetUnfixedCameraPosition() - SpringArm->GetSocketLocation(USpringArmComponent::SocketName);
	}
	const bool bOrtho = SeenView ? SeenView->ProjectionMode == ECameraProjectionMode::Orthographic
		: Camera.ProjectionMode == ECameraProjectionMode::Orthographic;
	const float OrthoWidth = bOrtho ? (SeenView ? SeenView->OrthoWidth : Camera.OrthoWidth) : 0.0f;
	const float Fov = SeenView ? SeenView->FOV : Camera.FieldOfView;

	ULightCamsModeAsset* Mode = NewTransient<ULightCamsModeAsset>(Outer, TEXT("LightCamsMimicMode"));
	ULightCamsRigAsset* Rig = NewTransient<ULightCamsRigAsset>(Outer, TEXT("LightCamsMimicRig"));
	Rig->DefaultMode = Mode;
	FLightCamsStage_Pivot& PivotStage = Add<FLightCamsStage_Pivot>(*Mode);
	if (bFollowsControl)
	{
		// Behind the target: a spring arm on the capsule, so the arm drops by the eye height like the Orbit preset.
		const float EyeDrop = Info.EyeHeight;
		const bool bThirdPerson = FVector::Dist(Location, Pivot) > 50.0f;
		// A first-person camera on a mesh socket keeps following that socket (head bob, arms animation); a mesh other than
		// the described one is named, so the view stays on the arms the camera hung on.
		FVector From = Pivot;
		FName SocketComponent;
		if (!bThirdPerson && TryGetMeshSocket(Camera, Target, From, SocketComponent))
		{
			PivotStage.SocketName = Camera.GetAttachSocketName();
			PivotStage.SocketComponent = Camera.GetAttachParent() == Info.SocketSource.Get() ? NAME_None : SocketComponent;
			// The camera's place on the socket turns with the bone as it did on the template: no view-space arm is left.
			PivotStage.SocketOffset = Camera.GetRelativeLocation();
			From = Camera.GetAttachParent()->GetSocketTransform(Camera.GetAttachSocketName()).TransformPosition(PivotStage.SocketOffset);
		}
		const FVector Arm = Control.UnrotateVector(Location - From + (bThirdPerson ? FVector(0.0, 0.0, EyeDrop) : FVector::ZeroVector));
		LightCamsPresetsPrivate::Arm(*Mode, { FVector2f(0.0f, Arm.X) }, Arm.Y, Arm.Z, bThirdPerson);
		if (bThirdPerson && OrthoWidth <= 0.0f) Collision(*Rig);
	}
	else
	{
		// A camera whose rotation comes from the actor through its attachments turns with the body; else it is fixed.
		const bool bTurns = TurnsWithActor(Camera, Target);
		PivotStage.RotationSource = bTurns ? ELightCamsRotationSource::ActorYaw : ELightCamsRotationSource::Fixed;
		PivotStage.FixedRotation = bTurns ? FRotator(Rotation.Pitch, FRotator::NormalizeAxis(Rotation.Yaw - Target.GetActorRotation().Yaw), Rotation.Roll) : Rotation;
		const FVector Arm = Rotation.UnrotateVector(Location - Pivot);
		LightCamsPresetsPrivate::Arm(*Mode, { FVector2f(0.0f, Arm.X) }, Arm.Y, Arm.Z, false);
	}
	LightCamsPresetsPrivate::Lens(*Mode, Fov, OrthoWidth);
	Mode->MarkModified();
	return Rig;
}
