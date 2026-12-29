// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "Camera/CameraModifier.h"
#include "Camera/PlayerCameraManager.h"
#include "LightCamsPlayerCameraManager.generated.h"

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

	virtual void PostInitializeComponents() override;
	virtual void ProcessViewRotation(float DeltaTime, FRotator& OutViewRotation, FRotator& OutDeltaRot) override;
	/**
	 * The view point gameplay aims from (APlayerController::GetPlayerViewPoint, AI sight of a player pawn): the cached
	 * view without its presentation offset (GetPresentationOffset: kicks, shakes), which is picture only.
	 */
	virtual void GetCameraViewPoint(FVector& OutCamLoc, FRotator& OutCamRot) const override;

	/**
	 * What the rendered picture has on top of the view point gameplay aims from, this frame: by default what the active
	 * LightCams component's additives added (kicks, shakes), when it made a view this frame or the last. GetCameraViewPoint
	 * takes it out; the plugin's scene view extension puts it back into the picture (ULocalPlayer::GetViewPoint reads the
	 * location and rotation from GetPlayerViewPoint, then lets extensions adjust them). A subclass whose own picture-only
	 * offset must stay out of aim adds it here. False, with both outputs zero, when there is none.
	 */
	virtual bool GetPresentationOffset(FVector& OutLocation, FRotator& OutRotation) const;
	/** Puts GetPresentationOffset back into a view that GetCameraViewPoint made: the picture the player sees. */
	void ApplyPresentation(FMinimalViewInfo& InOutView) const;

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
