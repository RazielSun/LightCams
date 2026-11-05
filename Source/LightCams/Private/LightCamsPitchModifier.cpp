// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsPitchModifier.h"

#include "Camera/PlayerCameraManager.h"
#include "LightCamsComponent.h"

void ULightCamsPitchModifier::AddedToCamera(APlayerCameraManager* Camera)
{
	Super::AddedToCamera(Camera);
	if (Camera)
	{
		OriginalPitchMin = Camera->ViewPitchMin;
		OriginalPitchMax = Camera->ViewPitchMax;
	}
}

void ULightCamsPitchModifier::RestoreLimits()
{
	if (APlayerCameraManager* Manager = CameraOwner)
	{
		Manager->ViewPitchMin = OriginalPitchMin;
		Manager->ViewPitchMax = OriginalPitchMax;
	}
}

bool ULightCamsPitchModifier::ProcessViewRotation(AActor* ViewTarget, float DeltaTime, FRotator& OutViewRotation, FRotator& OutDeltaRot)
{
	APlayerCameraManager* Manager = CameraOwner;
	if (!Manager)
	{
		return false;
	}
	if (ULightCamsComponent* LightCams = ULightCamsComponent::FindActive(ViewTarget))
	{
		LightCams->ProcessViewRotation(*Manager, DeltaTime, OutViewRotation, OutDeltaRot);
	}
	else
	{
		RestoreLimits();
	}
	// Never consume the rotation: the other modifiers run, then the engine adds the delta and clamps.
	return false;
}
