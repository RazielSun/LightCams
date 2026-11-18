// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "Camera/PlayerCameraManager.h"
#include "LightCamsPlayerCameraManager.generated.h"

class ULightCamsComponent;

/**
 * Applies the active LightCams component's effective pitch limits and recentering to control rotation. With no active
 * component the engine view limits fall back to the plugin defaults. `ShowDebug LightCams` comes from the module.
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
	/**
	 * The view point gameplay aims from (APlayerController::GetPlayerViewPoint, AI sight of a player pawn): the cached
	 * view without what the active LightCams component's additives added (kicks, shakes), which are presentation only.
	 */
	virtual void GetCameraViewPoint(FVector& OutCamLoc, FRotator& OutCamRot) const override;

	/**
	 * The component that drives the view target's camera. Among several on the view target it prefers
	 * the one that evaluated most recently, then the lowest name, so the choice never depends on array order.
	 */
	virtual ULightCamsComponent* FindActiveLightCams() const;

private:
	/** The game's own limits (ViewPitchMin/Max as gameplay last set them): the outer bound of every mode's limits. */
	float GamePitchMin = -DefaultPitchBound;
	float GamePitchMax = DefaultPitchBound;
	/** What this manager last wrote, so a change gameplay made since is told apart from it. */
	float WrittenPitchMin = -DefaultPitchBound;
	float WrittenPitchMax = DefaultPitchBound;
};
