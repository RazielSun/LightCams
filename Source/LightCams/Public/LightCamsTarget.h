// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "LightCamsTarget.generated.h"

class AActor;
class UPrimitiveComponent;
class USceneComponent;
struct FLightCamsContext;

/**
 * What stages and solvers know about the framed actor, described once per evaluation. The defaults come from the
 * actor (a character's standing eye height, crouch and capsule; a pawn's view location; any actor's location), and an
 * ILightCamsTargetProvider on the actor or one of its components can change any of it: a vehicle, a mount, a
 * cutscene dummy frames like a character without being one.
 */
struct LIGHTCAMS_API FLightCamsTargetInfo
{
	FVector Location = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	FVector Velocity = FVector::ZeroVector;
	/** Where the Pivot stage orbits by default: the standing eyes, whatever the crouch (CrouchOffset adds it). */
	FVector EyePivot = FVector::ZeroVector;
	/** Standing eye height above the collision center; an orbit armed from the capsule center drops by it. */
	float EyeHeight = 0.0f;
	/** Vertical eye change the crouch stage blends toward now: crouched minus standing eye height, else zero. */
	float CrouchOffset = 0.0f;
	/** The body the camera stays out of, and its half height; the collision solver measures from it. */
	TWeakObjectPtr<UPrimitiveComponent> Collision;
	float CollisionHalfHeight = 0.0f;
	/** The component whose sockets the Pivot stage's SocketName names. */
	TWeakObjectPtr<USceneComponent> SocketSource;
};

UINTERFACE(MinimalAPI, meta=(CannotImplementInterfaceInBlueprint))
class ULightCamsTargetProvider : public UInterface
{
	GENERATED_BODY()
};

/** Implemented by an actor, or one of its components, that frames differently from what its class says. */
class LIGHTCAMS_API ILightCamsTargetProvider
{
	GENERATED_BODY()

public:
	/** Info arrives filled with the defaults; change what differs. Runs once per camera evaluation. */
	virtual void DescribeLightCamsTarget(FLightCamsTargetInfo& Info) const = 0;
};

/**
 * Which of a target's objects describe it: its provider (the actor or a component) and, for a pawn that is no
 * character, its skeletal mesh. Kept by whoever describes the same target every frame (the runtime, recentering), so a
 * description does not search the actor's components each time; it looks again when the target, its number of
 * components or the provider changes.
 */
struct LIGHTCAMS_API FLightCamsTargetLookup
{
	TWeakObjectPtr<const AActor> Target;
	TWeakObjectPtr<const UObject> Provider;
	TWeakObjectPtr<USceneComponent> Mesh;
	int32 ComponentCount = -1;
	bool bHasProvider = false;
	bool bHasMesh = false;
};

namespace LightCamsTarget
{
	/** The defaults for Target, then its provider (the actor first, else its first component that implements one). */
	LIGHTCAMS_API void Describe(const AActor* Target, FLightCamsTargetInfo& Out);
	/** Describe with Lookup remembering the provider and mesh between calls for the same target. */
	LIGHTCAMS_API void Describe(const AActor* Target, FLightCamsTargetInfo& Out, FLightCamsTargetLookup& Lookup);
	/** The context's described target, or Scratch described from Context.Target when a caller drove a stage directly. */
	LIGHTCAMS_API const FLightCamsTargetInfo& Get(const FLightCamsContext& Context, FLightCamsTargetInfo& Scratch);
}
