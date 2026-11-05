// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsTarget.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "LightCamsRuntime.h"

void LightCamsTarget::Describe(const AActor* Target, FLightCamsTargetInfo& Out)
{
	Out = FLightCamsTargetInfo();
	if (!Target)
	{
		return;
	}
	Out.Location = Target->GetActorLocation();
	Out.Rotation = Target->GetActorRotation();
	Out.Velocity = Target->GetVelocity();
	Out.Collision = Cast<UPrimitiveComponent>(Target->GetRootComponent());
	Out.CollisionHalfHeight = Target->GetSimpleCollisionHalfHeight();
	if (const ACharacter* Character = Cast<ACharacter>(Target))
	{
		// Standing eye height above the actor whatever the current crouch: the capsule drop is added back.
		const ACharacter* Default = Character->GetClass()->GetDefaultObject<ACharacter>();
		const float DefaultHalf = Default->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
		const float ActualHalf = Character->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
		Out.EyePivot = Out.Location + FVector::UpVector * ((DefaultHalf - ActualHalf) + Default->BaseEyeHeight);
		Out.EyeHeight = Default->BaseEyeHeight;
		Out.CrouchOffset = Character->IsCrouched() ? Default->CrouchedEyeHeight - Default->BaseEyeHeight : 0.0f;
		Out.SocketSource = Character->GetMesh();
	}
	else
	{
		const APawn* Pawn = Cast<APawn>(Target);
		Out.EyePivot = Pawn ? Pawn->GetPawnViewLocation() : Out.Location;
		Out.SocketSource = Target->FindComponentByClass<USkeletalMeshComponent>();
	}
	if (const ILightCamsTargetProvider* Provider = Cast<ILightCamsTargetProvider>(Target))
	{
		Provider->DescribeLightCamsTarget(Out);
	}
	else if (const ILightCamsTargetProvider* Component = Cast<ILightCamsTargetProvider>(Target->FindComponentByInterface(ULightCamsTargetProvider::StaticClass())))
	{
		Component->DescribeLightCamsTarget(Out);
	}
}

const FLightCamsTargetInfo& LightCamsTarget::Get(const FLightCamsContext& Context, FLightCamsTargetInfo& Scratch)
{
	if (Context.TargetInfo)
	{
		return *Context.TargetInfo;
	}
	Describe(Context.Target.Get(), Scratch);
	return Scratch;
}
