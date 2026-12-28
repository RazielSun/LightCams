// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "Subsystems/GameInstanceSubsystem.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/StrongObjectPtr.h"
#include "LightCamsAdoption.generated.h"

class AActor;
class AController;
class APawn;
class APlayerCameraManager;
class UActorComponent;
class UCameraComponent;
class ULightCamsComponent;
class ULightCamsRigAsset;
struct FMinimalViewInfo;

/** Where one actor's adoption stands. */
enum class ELightCamsAdoptionState : uint8
{
	/** Asked for; waits for a local player to control it (also after a remote player or an AI took it over). */
	Waiting,
	/** LightCams makes its view; its other cameras are off and follow that view. */
	Adopted,
	/** Its own cameras are back while something suspends it (a cutscene); the last Resume adopts it again. */
	Suspended
};

/**
 * One actor the adoption subsystem looks after, and what Apply did to it so that GiveBack undoes exactly that.
 * Internal to ULightCamsAdoptionSubsystem; public only so that seamless travel can carry a row to the next world.
 */
struct LIGHTCAMS_API FLightCamsAdoptionRow
{
	struct FReplaced
	{
		TWeakObjectPtr<UCameraComponent> Camera;
		/** Where it hung, restored on release: it follows the LightCams view meanwhile. */
		FTransform Relative;
		/** Whether release turns it back on: it was on, or the game turned it on last. */
		bool bRestoreActive = true;
	};

	/** What Apply changed on the actor; empty unless the row is Adopted. */
	struct FApplied
	{
		TWeakObjectPtr<ULightCamsComponent> Component;
		TArray<FReplaced, TInlineAllocator<2>> Replaced;
		/** Spring arms of replaced cameras whose tick was turned off; they tick again on release. */
		TArray<TWeakObjectPtr<UActorComponent>, TInlineAllocator<2>> PausedArms;
		/** Cameras whose activation is watched. */
		TArray<TWeakObjectPtr<UCameraComponent>, TInlineAllocator<2>> Watched;
		/** The component was added by the adoption (destroyed on release), not found on the actor. */
		bool bAdded = false;
		/** A found component was active before (it stays active on release). */
		bool bWasActive = false;
	};

	TWeakObjectPtr<AActor> Target;
	ELightCamsAdoptionState State = ELightCamsAdoptionState::Waiting;
	/** The rig asked for; null keeps the component's own, or a mimic of the replaced camera. */
	TStrongObjectPtr<ULightCamsRigAsset> Rig;
	/** The rig in use copies the replaced camera (no rig asked for): a camera the game turns on is copied again. */
	bool bMimic = false;
	/** Who suspends the actor now; it stays Suspended while any of them lives. */
	TArray<TWeakObjectPtr<const UObject>, TInlineAllocator<1>> Suspenders;
	FApplied Applied;
	/** Engine frame of the adoption, the start of the stalled-view count. */
	uint64 AdoptedFrame = 0;
	bool bWarnedStalled = false;
	bool bLoggedSwitch = false;
};

/**
 * Trial of LightCams on actors that already own a camera, without host code: Adopt adds (or reuses) a LightCams
 * component, deactivates the actor's other active cameras, and Release undoes exactly that. AdoptPlayers keeps every
 * local player's pawn adopted, also after respawn, a possession change or a map change (it is the game instance's
 * choice, not one world's), until ReleaseAll.
 *
 * Cameras are presentation for the players on this machine: a pawn is adopted only while a local player controls it
 * (in single player also while nobody controls it yet), never for a remote player or an AI, and nothing is adopted on
 * a dedicated server. A pawn asked for too early (BeginPlay before possession, a simulated proxy) is remembered and
 * adopted when a local player possesses it; it gives the camera back when a remote player or an AI takes it over.
 *
 * It swaps only the camera component AActor::CalcCamera picks. A pawn that overrides CalcCamera and a camera manager
 * that computes the view itself keep doing so. The replaced cameras follow the base pose, so gameplay reading them
 * (aim traces, attached lights) sees the LightCams view; gameplay writing them (FOV, ortho width) does not reach it.
 * A camera the game turns on while the actor is adopted (first/third person, a vehicle seat) is switched off again
 * and follows too; Release hands the game the camera it turned on last. A spring arm under a replaced camera stops
 * tracing meanwhile.
 *
 * Cutscenes: a sequence that cuts to its own camera actor needs nothing (the pawn is not the view target meanwhile,
 * and LightCams restarts when the view comes back). A sequence that shows the pawn's own camera suspends the adoption
 * for its length (Suspend / Resume): the actor's cameras are back and nothing turns them off until it resumes.
 * Seamless travel carries the adoption of an actor that travels into the next world.
 */
UCLASS()
class LIGHTCAMS_API ULightCamsAdoptionSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/**
	 * Null Rig keeps the component's configured rig; without one, a transient rig that reproduces the replaced camera's
	 * current view (LightCamsPresets::MimicCamera), else the built-in fallback. Returns the component when Target is
	 * adopted now; null when it waits for a local player, is suspended, or on a dedicated server.
	 */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	ULightCamsComponent* Adopt(AActor* Target, ULightCamsRigAsset* Rig);
	/** Gives Target its cameras back and forgets it. */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	bool Release(AActor* Target);
	/** Keeps every local player's pawn adopted with Rig (null: a mimic of each pawn's camera), in this and later worlds. */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void AdoptPlayers(ULightCamsRigAsset* Rig);
	/** Releases every actor and stops adopting players (in later worlds too). */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	void ReleaseAll();
	UFUNCTION(BlueprintPure, Category="LightCams")
	bool IsAdoptingPlayers() const;
	/**
	 * Gives an adopted (or waiting) Target its own cameras back on behalf of By, e.g. a sequence that shows the pawn's
	 * camera; AdoptPlayers and possession leave it alone meanwhile. Several may suspend one actor; it adopts again when
	 * the last one resumes or is destroyed. False when Target is not one of the adoption's actors.
	 */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	bool Suspend(AActor* Target, const UObject* By);
	/** Takes back By's suspension; the camera restarts at its view when it is adopted again. */
	UFUNCTION(BlueprintCallable, Category="LightCams")
	bool Resume(AActor* Target, const UObject* By);
	/** True while Target's camera is LightCams' (not while it waits for a local player or is suspended). */
	UFUNCTION(BlueprintPure, Category="LightCams")
	bool IsAdopted(const AActor* Target) const;
	/** True when Target was asked for and waits for a local player to control it. */
	UFUNCTION(BlueprintPure, Category="LightCams")
	bool IsWaiting(const AActor* Target) const;
	UFUNCTION(BlueprintPure, Category="LightCams")
	bool IsSuspended(const AActor* Target) const;
	/** Actors adopted now. */
	UFUNCTION(BlueprintPure, Category="LightCams")
	int32 NumAdopted() const;

	/** Frames an adopted view target may go without a LightCams view before WarnStalledViews reports it. */
	static constexpr uint64 StalledViewFrames = 30;
	/**
	 * Warns once per adopted actor that is a local player's view target while its component has not made a view for
	 * StalledViewFrames: a camera manager or CalcCamera computes that view itself. Tick calls it; returns new warnings.
	 */
	int32 WarnStalledViews(uint64 FrameCounter);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickable() const override;
	virtual TStatId GetStatId() const override;

private:
	using FRow = FLightCamsAdoptionRow;

	/** The view target each local camera manager had at the last tick, just before it cached its view. */
	struct FSeenView
	{
		TWeakObjectPtr<const APlayerCameraManager> Manager;
		TWeakObjectPtr<const AActor> ViewTarget;
	};

	/** Shared rows: Apply and Tick hold one across camera callbacks that may adopt (grow the array) or release it. */
	TArray<TSharedRef<FRow>> Adopted;
	TArray<FSeenView> SeenViews;
	/** AdoptPlayers without a game instance (bare test worlds); otherwise the game instance's ULightCamsAdoptionTravel keeps it. */
	UPROPERTY(Transient) TObjectPtr<ULightCamsRigAsset> LocalPlayerRig = nullptr;
	bool bLocalAdoptPlayers = false;
	/** Set while this subsystem turns cameras on itself, so its own activations are not taken for the game's. */
	bool bRestoring = false;
	bool bLoggedServer = false;
	TWeakObjectPtr<class UGameInstance> BoundGameInstance;

	class ULightCamsAdoptionTravel* GetTravel() const;
	ULightCamsRigAsset* GetPlayerRig() const;
	void BindPossession();

	FRow* FindRow(const AActor* Target);
	const FRow* FindRow(const AActor* Target) const;
	TSharedPtr<FRow> FindShared(const AActor* Target) const;
	/** The state Row should be in now: Suspended while anything suspends it, else Adopted when a local player has it. */
	ELightCamsAdoptionState DesiredState(FRow& Row) const;
	/** Moves Row to DesiredState; bAgain applies an adopted row again (Adopt). Returns the component when adopted. */
	ULightCamsComponent* Update(FRow& Row, bool bAgain);
	ULightCamsComponent* Apply(FRow& Row);
	void GiveBack(FRow& Row);
	/** Switches Camera off for Row and lets it follow the view; bGameChoice marks it the one release turns on. */
	void Replace(FRow& Row, UCameraComponent& Camera, bool bGameChoice);
	void Watch(FRow& Row, UCameraComponent& Camera);
	void Unwatch(FRow& Row);
	/** The cached view of a local player's manager whose view target is Target, when it was made for Target. */
	bool TryGetSeenView(const AActor& Target, FMinimalViewInfo& OutView) const;
	void AdoptLocalPlayers();
	void RecordSeenViews();
	/** Takes over the rows seamless travel brought along with actors that are in this world now. */
	void ClaimTravelers();

	UFUNCTION()
	void HandleCameraActivated(UActorComponent* Component, bool bReset);
	UFUNCTION()
	void HandlePawnControllerChanged(APawn* Pawn, AController* Controller);
};

/**
 * What adoption keeps across worlds of one game instance: whether every local player's pawn is adopted (and with
 * which rig), and the rows of adopted actors that seamless travel carries into the next world.
 */
UCLASS()
class LIGHTCAMS_API ULightCamsAdoptionTravel : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	bool bAdoptPlayers = false;
	UPROPERTY(Transient) TObjectPtr<ULightCamsRigAsset> PlayerRig = nullptr;
	/** Rows whose actor left its world by seamless travel, until the subsystem of the world they arrive in claims them. */
	TArray<FLightCamsAdoptionRow> Travelers;

	virtual void Deinitialize() override;
};
