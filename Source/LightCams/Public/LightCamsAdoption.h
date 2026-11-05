// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "LightCamsAdoption.generated.h"

class AActor;
class UCameraComponent;
class ULightCamsComponent;
class ULightCamsRigAsset;

/**
 * Trial of LightCams on actors that already own a camera, without host code: Adopt adds (or reuses) a LightCams
 * component, deactivates the actor's other active cameras, and Release undoes exactly that. AdoptPlayers keeps every
 * local player's pawn adopted, also after respawn or a possession change, until ReleaseAll.
 *
 * It swaps only the camera component AActor::CalcCamera picks. A pawn that overrides CalcCamera and a camera manager
 * that computes the view itself keep doing so. The replaced cameras follow the base pose, so gameplay reading them
 * (aim traces, attached lights) sees the LightCams view; gameplay writing them (FOV, ortho width) does not reach it.
 */
UCLASS()
class LIGHTCAMS_API ULightCamsAdoptionSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/**
	 * Null Rig keeps the component's configured rig; without one, a transient rig that reproduces the replaced camera's
	 * current view (LightCamsPresets::MimicCamera), else the built-in fallback.
	 */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	ULightCamsComponent* Adopt(AActor* Target, ULightCamsRigAsset* Rig);
	UFUNCTION(BlueprintCallable, Category="LightCams")
	bool Release(AActor* Target);
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void AdoptPlayers(ULightCamsRigAsset* Rig);
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void ReleaseAll();
	UFUNCTION(BlueprintPure, Category="LightCams")
	bool IsAdoptingPlayers() const { return bAdoptPlayers; }
	UFUNCTION(BlueprintPure, Category="LightCams")
	bool IsAdopted(const AActor* Target) const;
	UFUNCTION(BlueprintPure, Category="LightCams")
	int32 NumAdopted() const { return Adopted.Num(); }

	/** Frames an adopted view target may go without a LightCams view before WarnStalledViews reports it. */
	static constexpr uint64 StalledViewFrames = 30;
	/**
	 * Warns once per adopted actor that is a local player's view target while its component has not made a view for
	 * StalledViewFrames: a camera manager or CalcCamera computes that view itself. Tick calls it; returns new warnings.
	 */
	int32 WarnStalledViews(uint64 FrameCounter);

	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickable() const override { return bAdoptPlayers || !Adopted.IsEmpty(); }
	virtual TStatId GetStatId() const override;

private:
	struct FAdopted
	{
		TWeakObjectPtr<AActor> Target;
		TWeakObjectPtr<ULightCamsComponent> Component;
		/** Cameras switched off, with the relative transform to restore: they follow the LightCams view meanwhile. */
		TArray<TPair<TWeakObjectPtr<UCameraComponent>, FTransform>, TInlineAllocator<2>> Deactivated;
		/** Engine frame of the adoption, the start of the stalled-view count. */
		uint64 AdoptedFrame = 0;
		bool bAdded = false;
		bool bWasActive = false;
		bool bWarnedStalled = false;
	};

	TArray<FAdopted> Adopted;
	UPROPERTY(Transient) TObjectPtr<ULightCamsRigAsset> PlayerRig = nullptr;
	bool bAdoptPlayers = false;

	void AdoptLocalPlayers();
};
