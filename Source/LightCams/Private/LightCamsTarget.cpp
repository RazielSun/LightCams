// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsTarget.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "LightCamsRuntime.h"

void LightCamsTarget::Describe(const AActor* Target, FLightCamsTargetInfo& Out)
{
	FLightCamsTargetLookup Lookup;
	Describe(Target, Out, Lookup);
}

void LightCamsTarget::Describe(const AActor* Target, FLightCamsTargetInfo& Out, FLightCamsTargetLookup& Lookup)
{
	Out = FLightCamsTargetInfo();
	if (!Target)
	{
		return;
	}
	const ACharacter* Character = Cast<ACharacter>(Target);
	const int32 ComponentCount = Target->GetComponents().Num();
	if (Lookup.Target.Get() != Target || Lookup.ComponentCount != ComponentCount || (Lookup.bHasProvider && !Lookup.Provider.IsValid())
		|| (Lookup.bHasMesh && !Lookup.Mesh.IsValid()))
	{
		// Searching the components is the costly part of a description: once per target and component set.
		Lookup = FLightCamsTargetLookup();
		Lookup.Target = Target;
		Lookup.ComponentCount = ComponentCount;
		if (Cast<ILightCamsTargetProvider>(Target))
		{
			Lookup.Provider = Target;
		}
		else
		{
			Lookup.Provider = Target->FindComponentByInterface(ULightCamsTargetProvider::StaticClass());
		}
		Lookup.bHasProvider = Lookup.Provider.IsValid();
		if (!Character)
		{
			Lookup.Mesh = Target->FindComponentByClass<USkeletalMeshComponent>();
			Lookup.bHasMesh = Lookup.Mesh.IsValid();
		}
	}
	Out.Location = Target->GetActorLocation();
	Out.Rotation = Target->GetActorRotation();
	Out.Velocity = Target->GetVelocity();
	Out.Collision = Cast<UPrimitiveComponent>(Target->GetRootComponent());
	Out.CollisionHalfHeight = Target->GetSimpleCollisionHalfHeight();
	if (Character)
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
		Out.SocketSource = Lookup.Mesh;
	}
	if (const ILightCamsTargetProvider* Provider = Cast<ILightCamsTargetProvider>(Lookup.Provider.Get()))
	{
		Provider->DescribeLightCamsTarget(Out);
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
