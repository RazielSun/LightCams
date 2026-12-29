// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "Subsystems/WorldSubsystem.h"
#include "LightCamsHint.generated.h"

class UArrowComponent;
class UBoxComponent;
class ULightCamsComponent;

/**
 * A parameter a hint overrides while it applies: from the value below at its border to Value from BlendDistance deep on.
 * The value below is gameplay's (SetParam), else OutsideValue. Letting go removes the override; gameplay's value stays.
 */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsHintParam
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hint") FGameplayTag Name;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hint") float Value = 1.0f;
	/** What the border mixes from when gameplay has not set the parameter: usually what stages read when it is unset. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hint") float OutsideValue = 1.0f;
};

/**
 * Level-placed camera hint. While a local player's LightCams camera frames a target inside the box, the hint requests
 * its rig's ModeTag mode on that camera (the hint is the requester) and writes Params blended by how deep the target is. EnterDelay and
 * ExitDelay keep a target walking along the border from toggling it; the mode's MinActiveTime holds the picture.
 * Overlapping hints each request their mode, the resolver picks by priority; two hints overriding one parameter apply in
 * priority order, at equal priority the one applied first goes under. Gameplay requests above Priority beat the hint.
 */
UCLASS(Blueprintable, ClassGroup=Camera, hidecategories=(Input, Replication, HLOD, Physics, Collision, Networking, Cooking))
class LIGHTCAMS_API ALightCamsHint : public AActor
{
	GENERATED_BODY()

public:
	ALightCamsHint();

	/**
	 * The camera rig's mode of this tag, requested while the hint applies (ULightCamsComponent::RequestModeByTag); a rig
	 * without it gets no request. None only writes Params.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hint") FGameplayTag ModeTag;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hint") int32 Priority = 0;
	/** Seconds the target must stay inside before the hint applies. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hint", meta=(ClampMin=0)) float EnterDelay = 0.0f;
	/** Seconds the target must stay outside before the hint lets go. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hint", meta=(ClampMin=0)) float ExitDelay = 0.25f;
	/** Depth from the border over which Params go from OutsideValue to Value; 0 writes Value anywhere inside. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hint", meta=(ClampMin=0)) float BlendDistance = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hint") TArray<FLightCamsHintParam> Params;
	/** On entering, the player's view turns toward this actor (LookAtActor); any look input stops it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hint") TObjectPtr<AActor> Attention = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hint", meta=(ClampMin=0)) float AttentionSpeed = 90.0f;
	/** Seconds the view keeps turning toward Attention; zero stops once it faces it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hint", meta=(ClampMin=0)) float AttentionDuration = 0.0f;
	/**
	 * CameraPoint is the anchor of the hint's mode request: a LookAt mode places the camera there for as long as the
	 * mode is live, also while it blends out or its MinActiveTime holds it after the target left. Without a ModeTag the
	 * point is lent to the component (SetAnchor) while the hint applies.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hint") bool bAnchorCamera = false;
	/**
	 * A parameter above 0.5 on the camera holds the hint off: the target counts as outside, so an applied hint lets go
	 * after ExitDelay and a new one does not apply (combat, a scripted state). None never blocks.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hint") FGameplayTag BlockParam;

	UBoxComponent* GetArea() const { return Area; }
	USceneComponent* GetCameraPoint() const { return CameraPoint; }
	/** Distance from Location to the nearest face, positive inside and negative outside. Override for other shapes. */
	virtual float GetDepth(const FVector& Location) const;
	/** 0 at the border (and outside), 1 from BlendDistance deep on. */
	float GetBlendWeight(float Depth) const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Hint") TObjectPtr<UBoxComponent> Area;
	/** Where a LookAt mode puts the camera while this hint applies (with bAnchorCamera); move it in the level. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Hint") TObjectPtr<USceneComponent> CameraPoint;
#if WITH_EDITORONLY_DATA
	UPROPERTY() TObjectPtr<UArrowComponent> CameraArrow;
#endif
};

/** Applies the world's hints to each local player's LightCams camera once per frame. */
UCLASS()
class LIGHTCAMS_API ULightCamsHintSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	void Register(ALightCamsHint* Hint);
	void Unregister(ALightCamsHint* Hint);
	/** One step of every hint for Component's target. Tick runs it for the cameras local players view. */
	void UpdateCamera(ULightCamsComponent& Component, float DeltaTime);
	/** Lets go of every hint that applies to Component: clears its requests and parameter overrides. */
	void ReleaseCamera(ULightCamsComponent& Component);
	/** True while Hint applies to Component (inside, or outside for less than its exit delay). */
	bool IsApplied(const ALightCamsHint* Hint, const ULightCamsComponent* Component) const;
	void GetApplied(const ULightCamsComponent* Component, TArray<ALightCamsHint*>& Out) const;
	int32 NumHints() const { return Hints.Num(); }

	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickable() const override { return !Hints.IsEmpty() || !States.IsEmpty(); }
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;

private:
	struct FState
	{
		TWeakObjectPtr<ALightCamsHint> Hint;
		TWeakObjectPtr<ULightCamsComponent> Component;
		float Inside = 0.0f;
		float Outside = 0.0f;
		bool bApplied = false;
		/** Applied, but the camera's rig had no mode of the hint's tag yet (a rig still loading): asked again while inside. */
		bool bModePending = false;
	};

	TArray<TWeakObjectPtr<ALightCamsHint>> Hints;
	TArray<FState> States;

	static void LetGo(FState& State);
};
