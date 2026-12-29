// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsPlayerCameraManager.h"

#include "GameFramework/Actor.h"
#include "LightCamsComponent.h"
#include "LightCamsModule.h"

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

void ALightCamsPlayerCameraManager::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	// GetCameraViewPoint keeps the additives out of aim; the extension puts them back into the picture.
	FLightCamsModule::EnsureViewExtension();
}

void ALightCamsPlayerCameraManager::ProcessViewRotation(float DeltaTime, FRotator& OutViewRotation, FRotator& OutDeltaRot)
{
	// Limits gameplay set since the last frame are the game's own; what this manager wrote itself is not.
	if (ViewPitchMin != WrittenPitchMin) { GamePitchMin = ViewPitchMin; }
	if (ViewPitchMax != WrittenPitchMax) { GamePitchMax = ViewPitchMax; }
	// Restore first so losing the component, or its backend, never keeps the previous narrow limits.
	ViewPitchMin = GamePitchMin;
	ViewPitchMax = GamePitchMax;
	if (ULightCamsComponent* LightCams = FindActiveLightCams())
	{
		LightCams->ProcessViewRotation(*this, DeltaTime, OutViewRotation, OutDeltaRot, FLightCamsPitchLimits{ GamePitchMin, GamePitchMax });
	}
	WrittenPitchMin = ViewPitchMin;
	WrittenPitchMax = ViewPitchMax;
	Super::ProcessViewRotation(DeltaTime, OutViewRotation, OutDeltaRot);
}

void ALightCamsPlayerCameraManager::GetCameraViewPoint(FVector& OutCamLoc, FRotator& OutCamRot) const
{
	Super::GetCameraViewPoint(OutCamLoc, OutCamRot);
	FVector Offset;
	FRotator Turn;
	if (GetPresentationOffset(Offset, Turn))
	{
		OutCamLoc -= Offset;
		OutCamRot = (OutCamRot - Turn).GetNormalized();
	}
}

bool ALightCamsPlayerCameraManager::GetPresentationOffset(FVector& OutLocation, FRotator& OutRotation) const
{
	OutLocation = FVector::ZeroVector;
	OutRotation = FRotator::ZeroRotator;
	const ULightCamsComponent* LightCams = FindActiveLightCams();
	// Only a view made this frame or the last: an older offset belongs to a picture no longer on screen.
	if (!LightCams || LightCams->GetLastEvaluationFrame() + 1 < GFrameCounter || !LightCams->GetPresentationOffset(OutLocation, OutRotation))
	{
		OutLocation = FVector::ZeroVector;
		OutRotation = FRotator::ZeroRotator;
		return false;
	}
	return true;
}

void ALightCamsPlayerCameraManager::ApplyPresentation(FMinimalViewInfo& InOutView) const
{
	FVector Offset;
	FRotator Turn;
	if (GetPresentationOffset(Offset, Turn))
	{
		InOutView.Location += Offset;
		InOutView.Rotation = (InOutView.Rotation + Turn).GetNormalized();
	}
}
