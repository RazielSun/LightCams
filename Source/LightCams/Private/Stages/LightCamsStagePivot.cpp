// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsStagePivot.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "LightCamsLog.h"

namespace FLightCamsStagePivotPrivate
{
	/** Standing eye height above the actor, whatever the current crouch: the capsule drop is added back. */
	FVector EyePivot(const AActor* Target)
	{
		if (const ACharacter* Character = Cast<ACharacter>(Target))
		{
			const ACharacter* Default = Character->GetClass()->GetDefaultObject<ACharacter>();
			const float DefaultHalf = Default->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
			const float ActualHalf = Character->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
			return Character->GetActorLocation() + FVector::UpVector * ((DefaultHalf - ActualHalf) + Default->BaseEyeHeight);
		}
		if (const APawn* Pawn = Cast<APawn>(Target))
		{
			return Pawn->GetPawnViewLocation();
		}
		return Target ? Target->GetActorLocation() : FVector::ZeroVector;
	}

	bool TryGetSocketPivot(const AActor* Target, FName Socket, FVector& Out)
	{
		const ACharacter* Character = Cast<ACharacter>(Target);
		const USkeletalMeshComponent* Mesh = Character ? Character->GetMesh()
			: (Target ? Target->FindComponentByClass<USkeletalMeshComponent>() : nullptr);
		if (!Mesh || !Mesh->DoesSocketExist(Socket))
		{
			return false;
		}
		Out = Mesh->GetSocketLocation(Socket);
		return true;
	}

	FRotator ClampedRotation(const FLightCamsContext& Context)
	{
		const float Pitch = FRotator::NormalizeAxis(Context.ControlRotation.Pitch);
		return FRotator(FMath::Clamp(Pitch, Context.PitchMin, Context.PitchMax), Context.ControlRotation.Yaw, Context.ControlRotation.Roll);
	}

	float TargetCrouchOffset(const AActor* Target)
	{
		const ACharacter* Character = Cast<ACharacter>(Target);
		if (!Character || !Character->IsCrouched())
		{
			return 0.0f;
		}
		const ACharacter* Default = Character->GetClass()->GetDefaultObject<ACharacter>();
		return Default->CrouchedEyeHeight - Default->BaseEyeHeight;
	}
}

using namespace FLightCamsStagePivotPrivate;

void FLightCamsStage_Pivot::Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& Pose) const
{
	FLightCamsPivotState* Typed = static_cast<FLightCamsPivotState*>(State);
	const AActor* Target = Context.Target.Get();
	FVector Pivot = FVector::ZeroVector;
	bool bHaveSocket = false;
	if (!SocketName.IsNone())
	{
		bHaveSocket = TryGetSocketPivot(Target, SocketName, Pivot);
		if (!bHaveSocket && Typed && !Typed->bWarnedSocket)
		{
			Typed->bWarnedSocket = true;
			UE_LOG(LogLightCams, Warning, TEXT("Pivot socket %s is missing on %s; using the eye pivot."),
				*SocketName.ToString(), *GetNameSafe(Target));
		}
	}
	if (!bHaveSocket)
	{
		Pivot = EyePivot(Target);
	}
	Pose.Pivot = Pivot;
	Pose.Location = Pivot;
	Pose.Rotation = ClampedRotation(Context);
}

FLightCamsValidationResult FLightCamsStage_CrouchOffset::Validate() const
{
	return FMath::IsFinite(BlendMultiplier) && BlendMultiplier >= 0.0f
		? FLightCamsValidationResult::Valid()
		: FLightCamsValidationResult::Invalid(TEXT("CrouchOffset blend multiplier is invalid"));
}

void FLightCamsStage_CrouchOffset::Reset(void* State) const
{
	*static_cast<FLightCamsCrouchState*>(State) = FLightCamsCrouchState();
}

void FLightCamsStage_CrouchOffset::Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& Pose) const
{
	FLightCamsCrouchState& Crouch = *static_cast<FLightCamsCrouchState*>(State);
	if (Context.DeltaTime > 0.0f)
	{
		const float NewTarget = TargetCrouchOffset(Context.Target.Get());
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

FLightCamsValidationResult FLightCamsStage_Lens::Validate() const
{
	return FMath::IsFinite(FOV) && FOV > 0.0f && FOV < 180.0f
		? FLightCamsValidationResult::Valid()
		: FLightCamsValidationResult::Invalid(TEXT("Lens FOV is invalid"));
}

void FLightCamsStage_Lens::Evaluate(const FLightCamsContext&, void*, FLightCamsPose& Pose) const
{
	if (FMath::IsFinite(FOV) && FOV > 0.0f && FOV < 180.0f)
	{
		Pose.FOV = FOV;
	}
}
