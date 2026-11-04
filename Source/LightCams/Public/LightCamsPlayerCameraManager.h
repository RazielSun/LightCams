// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "Camera/PlayerCameraManager.h"
#include "LightCamsPlayerCameraManager.generated.h"

class ULightCamsComponent;

/**
 * Applies the active LightCams component's effective pitch limits to control rotation and prints
 * `showdebug lightcams`. With no active component the engine view limits fall back to the plugin defaults.
 */
UCLASS()
class LIGHTCAMS_API ALightCamsPlayerCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

public:
	static constexpr float DefaultFovDegrees = 80.0f;
	static constexpr float DefaultPitchBound = 89.0f;

	ALightCamsPlayerCameraManager(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual void ProcessViewRotation(float DeltaTime, FRotator& OutViewRotation, FRotator& OutDeltaRot) override;
	virtual void DisplayDebug(UCanvas* Canvas, const FDebugDisplayInfo& DebugDisplay, float& YL, float& YPos) override;

	/**
	 * The component that drives the view target's camera. Among several on the view target it prefers
	 * the one that evaluated most recently, then the lowest name, so the choice never depends on array order.
	 */
	virtual ULightCamsComponent* FindActiveLightCams() const;
};
