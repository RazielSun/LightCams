// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "Camera/CameraModifier.h"
#include "LightCamsPitchModifier.generated.h"

/**
 * Applies the view target's LightCams pitch limits and recentering to control rotation inside any player camera manager:
 * APlayerCameraManager::ProcessViewRotation runs modifiers before it clamps to ViewPitchMin/Max, so this sets them first.
 * Without an active LightCams component the manager's own limits from the moment this was added come back.
 * ULightCamsComponent adds it to a non-LightCams manager the first time it drives that manager's view, and removes it
 * again (limits restored) when the last component that drives that manager ends play.
 */
UCLASS()
class LIGHTCAMS_API ULightCamsPitchModifier : public UCameraModifier
{
	GENERATED_BODY()

public:
	virtual void AddedToCamera(APlayerCameraManager* Camera) override;
	virtual bool ProcessViewRotation(AActor* ViewTarget, float DeltaTime, FRotator& OutViewRotation, FRotator& OutDeltaRot) override;
	/** Puts back the manager's limits from the moment this was added. */
	void RestoreLimits();

	/** Set when a LightCams component added this, which makes it the one to remove it. */
	bool bAddedByLightCams = false;

private:
	/** The game's limits: the manager's when this was added, or what gameplay set since. The outer bound of every mode. */
	float OriginalPitchMin = -89.9f;
	float OriginalPitchMax = 89.9f;
	/** What this modifier last wrote, so a change gameplay made since is told apart from it. */
	float WrittenPitchMin = 0.0f;
	float WrittenPitchMax = 0.0f;
	bool bWroteLimits = false;
};
