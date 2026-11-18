// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

// What a stage, solver or additive is: everything a project needs to write its own node.

#include "LightCamsTypes.h"
#include "LightCamsNodes.generated.h"

/** What every stage, solver and additive shares: its state, its validation, its limit per mode or rig, its events. */
USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsNode
{
	GENERATED_BODY()

	virtual ~FLightCamsNode() = default;
	/** The struct this node keeps per camera between frames, in the runtime's state arena; null when stateless. */
	virtual UScriptStruct* GetStateType() const { return nullptr; }
	/** Runtime-safe check of the authored scalars and curves; an invalid node makes its mode or rig unusable. */
	virtual FLightCamsValidationResult Validate() const { return FLightCamsValidationResult::Valid(); }
	/**
	 * Puts State back to how a fresh camera starts (a push, a reset, a teleport). The default restores the defaults of
	 * the state type (its constructor), so a stateful node needs no Reset of its own; override it only when the fresh
	 * state depends on the node's settings (the collision solver sizes its arrays by its probes).
	 */
	virtual void Reset(void* State) const;
	/**
	 * How many nodes of this type one mode (stages, an authoring rule) or one rig (solvers and additives, a runtime
	 * rule) may hold; zero for any number.
	 */
	virtual int32 GetMaxCount() const { return 0; }
	/** Takes an event sent to the camera into the node's state. Returns false when this node ignores it. */
	virtual bool HandleEvent(void* State, const FLightCamsEvent& Event) const { return false; }

	/**
	 * State as the node's state type, checked against GetStateType in builds with checks: a mismatch between the two
	 * fails at once instead of reading another type's memory. Null stays null.
	 */
	template <typename TState>
	TState* GetState(void* State) const
	{
		checkf(!State || GetStateType() == std::remove_const_t<TState>::StaticStruct(), TEXT("LightCams node state is not a %s"), *std::remove_const_t<TState>::StaticStruct()->GetName());
		return static_cast<TState*>(State);
	}
	template <typename TState>
	const TState* GetState(const void* State) const
	{
		return GetState<const TState>(const_cast<void*>(State));
	}
};

/** Where in a mode's chain a stage belongs; authoring validation warns about a stage after one of a later phase. */
UENUM(BlueprintType)
enum class ELightCamsStagePhase : uint8
{
	/** Pivot and rotation source. */
	Pivot,
	/** The arm from pivot to camera (Orbit, Shoulder, Crouch). */
	Arm,
	/** Moves of camera and pivot together (LookAhead, Drive offsets). */
	Offset,
	/** Lag of the finished arm (PivotDamping). */
	Damping,
	/** The lens (Lens writes FOV and width). */
	Lens,
	/** After the lens (Drive lens outputs). */
	PostLens,
	/** No place of its own: never warned about. */
	Any
};

USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsStage : public FLightCamsNode
{
	GENERATED_BODY()

	virtual bool SupportsHandOver() const { return false; }
	virtual FName GetHandOverKey() const { return NAME_None; }
	virtual void HandOver(void* NewState, const void* OldState) const {}
	virtual ELightCamsStagePhase GetPhase() const { return ELightCamsStagePhase::Any; }
	virtual void Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const {}
};

USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsSolver : public FLightCamsNode
{
	GENERATED_BODY()

	virtual void Solve(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const {}
	/**
	 * True when Solve applies Context.SolverWeight itself (a hard limit whole, the rest by the share), as the collision
	 * solver does. Otherwise the runtime mixes the solver's output with its input by the share.
	 */
	virtual bool AppliesSolverWeight() const { return false; }
};

USTRUCT(BlueprintType)
struct LIGHTCAMS_API FLightCamsAdditive : public FLightCamsNode
{
	GENERATED_BODY()

	/** Applies to the copy of the base pose that becomes the final view; it must not touch anything else. */
	virtual void Apply(const FLightCamsContext& Context, void* State, FLightCamsPose& InOutPose) const {}
};
