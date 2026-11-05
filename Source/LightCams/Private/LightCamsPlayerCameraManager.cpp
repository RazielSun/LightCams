// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsPlayerCameraManager.h"

#include "GameFramework/Actor.h"
#include "LightCamsComponent.h"

ALightCamsPlayerCameraManager::ALightCamsPlayerCameraManager(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	DefaultFOV = DefaultFovDegrees;
	ViewPitchMin = -DefaultPitchBound;
	ViewPitchMax = DefaultPitchBound;
}

ULightCamsComponent* ALightCamsPlayerCameraManager::FindActiveLightCams() const
{
	// GetViewTarget verifies the target against the owning controller, which a detached manager does not have.
	return ULightCamsComponent::FindActive(PCOwner ? GetViewTarget() : ViewTarget.Target.Get());
}

void ALightCamsPlayerCameraManager::ProcessViewRotation(float DeltaTime, FRotator& OutViewRotation, FRotator& OutDeltaRot)
{
	// Restore first so losing the component, or its backend, never keeps the previous narrow limits.
	ViewPitchMin = -DefaultPitchBound;
	ViewPitchMax = DefaultPitchBound;
	if (ULightCamsComponent* LightCams = FindActiveLightCams())
	{
		LightCams->ProcessViewRotation(*this, DeltaTime, OutViewRotation, OutDeltaRot);
	}
	Super::ProcessViewRotation(DeltaTime, OutViewRotation, OutDeltaRot);
}
