// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsStages.h"

#include "LightCamsSpring.h"

#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "LightCamsLog.h"
#include "LightCamsTypes.h"

namespace FLightCamsStagePivotPrivate
{
	/** The described socket source, or the target's component named Name (cached in the state while it stays the same). */
	const USceneComponent* FindSocketSource(const FLightCamsTargetInfo& Info, const AActor* Target, FName Name, FLightCamsPivotState* State)
	{
		if (Name.IsNone())
		{
			return Info.SocketSource.Get();
		}
		if (State && State->SocketSource.IsValid() && State->SocketSource->GetOwner() == Target && State->SocketSource->GetFName() == Name)
		{
			return State->SocketSource.Get();
		}
		const USceneComponent* Found = nullptr;
		if (Target)
		{
			TInlineComponentArray<USceneComponent*> Components(Target);
			USceneComponent* const* Match = Components.FindByPredicate([Name](const USceneComponent* Component) { return Component->GetFName() == Name; });
			Found = Match ? *Match : nullptr;
		}
		if (State)
		{
			State->SocketSource = Found;
		}
		return Found;
	}

	bool TryGetSocketPivot(const USceneComponent* Source, FName Socket, const FVector& Offset, FVector& Out)
	{
		if (!Source || !Source->DoesSocketExist(Socket))
		{
			return false;
		}
		Out = Offset.IsZero() ? Source->GetSocketLocation(Socket) : Source->GetSocketTransform(Socket).TransformPosition(Offset);
		return true;
	}

	FRotator ClampedRotation(const FLightCamsContext& Context)
	{
		const float Pitch = FRotator::NormalizeAxis(Context.ControlRotation.Pitch);
		return FRotator(FMath::Clamp(Pitch, Context.PitchMin, Context.PitchMax), Context.ControlRotation.Yaw, Context.ControlRotation.Roll);
	}
}

using namespace FLightCamsStagePivotPrivate;

void FLightCamsStage_Pivot::Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& Pose) const
{
	FLightCamsPivotState* Typed = GetState<FLightCamsPivotState>(State);
	const AActor* Target = Context.Target.Get();
	FLightCamsTargetInfo Scratch;
	const FLightCamsTargetInfo& Info = LightCamsTarget::Get(Context, Scratch);
	FVector Pivot = FVector::ZeroVector;
	bool bHaveSocket = false;
	if (!SocketName.IsNone())
	{
		const USceneComponent* Source = FindSocketSource(Info, Target, SocketComponent, Typed);
		bHaveSocket = TryGetSocketPivot(Source, SocketName, SocketOffset, Pivot);
		if (!bHaveSocket && Typed && !Typed->bWarnedSocket)
		{
			Typed->bWarnedSocket = true;
			UE_LOG(LogLightCams, Warning, TEXT("Pivot socket %s is missing on %s (component %s); using the eye pivot."),
				*SocketName.ToString(), *GetNameSafe(Target), Source ? *Source->GetName() : *SocketComponent.ToString());
		}
	}
	if (!bHaveSocket)
	{
		Pivot = Anchor == ELightCamsPivotAnchor::Feet ? FeetPivot(Context, Info, Typed) : Info.EyePivot;
	}
	Pose.Pivot = Pivot;
	Pose.Location = Pivot;
	switch (RotationSource)
	{
	case ELightCamsRotationSource::Fixed:
		Pose.Rotation = FixedRotation;
		break;
	case ELightCamsRotationSource::ActorYaw:
		Pose.Rotation = FRotator(FixedRotation.Pitch, Info.Rotation.Yaw + FixedRotation.Yaw, FixedRotation.Roll);
		break;
	default:
		Pose.Rotation = ClampedRotation(Context);
		break;
	}
}

void FLightCamsStage_Pivot::StepDrop(float& Value, float& Speed, const float Target, const float SettleTime, const float DeltaTime)
{
	if (SettleTime <= 0.0f)
	{
		Value = Target;
		Speed = 0.0f;
		return;
	}
	// 95 % of the way after SettleTime.
	LightCamsSpring::Step(Value, Speed, Target, LightCamsSpring::NinetyFivePercent / SettleTime, DeltaTime);
}

FVector FLightCamsStage_Pivot::FeetPivot(const FLightCamsContext& Context, const FLightCamsTargetInfo& Info, FLightCamsPivotState* Typed) const
{
	const float TargetDrop = CrouchDrop * Info.Stance;
	float Drop = TargetDrop;
	if (Typed)
	{
		if (!Typed->bDropStarted)
		{
			Typed->Drop = TargetDrop;
			Typed->DropSpeed = 0.0f;
			Typed->bDropStarted = true;
		}
		else if (Context.DeltaTime > 0.0f)
		{
			StepDrop(Typed->Drop, Typed->DropSpeed, TargetDrop, CrouchSettleTime, Context.DeltaTime);
		}
		Drop = Typed->Drop;
	}
	return Info.Feet + Info.Up * ((PivotHeight - Drop) * Info.Scale);
}

FLightCamsValidationResult FLightCamsStage_Pivot::Validate() const
{
	if (!FMath::IsFinite(PivotHeight) || PivotHeight < 0.0f || !FMath::IsFinite(CrouchDrop) || !FMath::IsFinite(CrouchSettleTime)
		|| CrouchSettleTime < 0.0f)
	{
		return FLightCamsValidationResult::Invalid(TEXT("Pivot feet anchor height, drop or settle time is invalid"));
	}
	return !FixedRotation.ContainsNaN() && FMath::Abs(FixedRotation.Pitch) <= 90.0 && !SocketOffset.ContainsNaN()
		? FLightCamsValidationResult::Valid()
		: FLightCamsValidationResult::Invalid(TEXT("Pivot fixed rotation is invalid"));
}

FLightCamsValidationResult FLightCamsStage_CrouchOffset::Validate() const
{
	if (!FMath::IsFinite(OffsetScale) || OffsetScale < 0.0f)
	{
		return FLightCamsValidationResult::Invalid(TEXT("CrouchOffset offset scale is invalid"));
	}
	return FMath::IsFinite(BlendMultiplier) && BlendMultiplier >= 0.0f
		? FLightCamsValidationResult::Valid()
		: FLightCamsValidationResult::Invalid(TEXT("CrouchOffset blend multiplier is invalid"));
}

void FLightCamsStage_CrouchOffset::Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& Pose) const
{
	FLightCamsCrouchState& Crouch = *GetState<FLightCamsCrouchState>(State);
	if (Context.DeltaTime > 0.0f)
	{
		FLightCamsTargetInfo Scratch;
		const float NewTarget = LightCamsTarget::Get(Context, Scratch).CrouchOffset * OffsetScale;
		if (!Crouch.bStarted)
		{
			// A mode pushed while crouched blended its own descent from standing while the mode blended in: Aim rose and
			// dipped. A fresh state takes the stance as it is; only stance changes after that are smoothed.
			Crouch.bStarted = true;
			Crouch.InitialOffset = Crouch.CurrentOffset = Crouch.TargetOffset = NewTarget;
			Crouch.BlendPct = 1.0f;
		}
		if (NewTarget != Crouch.TargetOffset)
		{
			Crouch.InitialOffset = Crouch.CurrentOffset;
			Crouch.TargetOffset = NewTarget;
			Crouch.BlendPct = 0.0f;
		}
		if (Crouch.BlendPct < 1.0f)
		{
			Crouch.BlendPct = FMath::Min(1.0f, Crouch.BlendPct + Context.DeltaTime * BlendMultiplier);
			Crouch.CurrentOffset = FMath::Lerp(Crouch.InitialOffset, Crouch.TargetOffset, Crouch.BlendPct);
		}
		else
		{
			Crouch.CurrentOffset = Crouch.TargetOffset;
		}
	}
	Pose.Pivot.Z += Crouch.CurrentOffset;
	Pose.Location.Z += Crouch.CurrentOffset;
}

FLightCamsStage_Lens::FLightCamsStage_Lens()
	: ZoomParam(TAG_LightCams_Param_Zoom)
{
}

FLightCamsValidationResult FLightCamsStage_Lens::Validate() const
{
	return FMath::IsFinite(FOV) && FOV > 0.0f && FOV < 180.0f && FMath::IsFinite(OrthoWidth) && OrthoWidth >= 0.0f
		&& FMath::IsFinite(ZoomRange.X) && FMath::IsFinite(ZoomRange.Y) && ZoomRange.X > 0.0f && ZoomRange.X <= ZoomRange.Y
		? FLightCamsValidationResult::Valid()
		: FLightCamsValidationResult::Invalid(TEXT("Lens FOV, ortho width or zoom range is invalid"));
}

void FLightCamsStage_Lens::Evaluate(const FLightCamsContext& Context, void*, FLightCamsPose& Pose) const
{
	const float Zoom = ZoomParam.IsValid() && Context.Params
		? FMath::Clamp(Context.Params->Get(ZoomParam, 1.0f), ZoomRange.X, ZoomRange.Y) : 1.0f;
	if (FMath::IsFinite(FOV) && FOV > 0.0f && FOV < 180.0f)
	{
		Pose.FOV = FMath::Clamp(FOV * Zoom, 1.0f, 179.0f);
	}
	if (FMath::IsFinite(OrthoWidth) && OrthoWidth > 0.0f)
	{
		Pose.OrthoWidth = OrthoWidth * Zoom;
	}
}
