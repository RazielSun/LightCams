// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsPlayerCameraManager.h"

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
	// Only on the transition away from LightCams: once the game's limits are back, they are the game's to change (a
	// vehicle's own limits while its actor is the view target) and this modifier keeps its hands off them.
	APlayerCameraManager* Manager = CameraOwner;
	if (!Manager || !bWroteLimits)
	{
		return;
	}
	// Gameplay may have changed them since this modifier wrote them last; those stay.
	if (Manager->ViewPitchMin != WrittenPitchMin) { OriginalPitchMin = Manager->ViewPitchMin; }
	if (Manager->ViewPitchMax != WrittenPitchMax) { OriginalPitchMax = Manager->ViewPitchMax; }
	Manager->ViewPitchMin = OriginalPitchMin;
	Manager->ViewPitchMax = OriginalPitchMax;
	bWroteLimits = false;
}

bool ULightCamsPitchModifier::ProcessViewRotation(AActor* ViewTarget, float DeltaTime, FRotator& OutViewRotation, FRotator& OutDeltaRot)
{
	APlayerCameraManager* Manager = CameraOwner;
	if (!Manager)
	{
		return false;
	}
	// Limits gameplay changed since this modifier last wrote them are the game's new limits; while it did not write
	// them (no LightCams view target), the manager's limits are the game's.
	if (bWroteLimits)
	{
		if (Manager->ViewPitchMin != WrittenPitchMin) { OriginalPitchMin = Manager->ViewPitchMin; }
		if (Manager->ViewPitchMax != WrittenPitchMax) { OriginalPitchMax = Manager->ViewPitchMax; }
	}
	else
	{
		OriginalPitchMin = Manager->ViewPitchMin;
		OriginalPitchMax = Manager->ViewPitchMax;
	}
	if (ULightCamsComponent* LightCams = ULightCamsComponent::FindActive(ViewTarget))
	{
		LightCams->ProcessViewRotation(*Manager, DeltaTime, OutViewRotation, OutDeltaRot, FLightCamsPitchLimits{ OriginalPitchMin, OriginalPitchMax });
		WrittenPitchMin = Manager->ViewPitchMin;
		WrittenPitchMax = Manager->ViewPitchMax;
		bWroteLimits = true;
	}
	else
	{
		RestoreLimits();
	}
	// Never consume the rotation: the other modifiers run, then the engine adds the delta and clamps.
	return false;
}
