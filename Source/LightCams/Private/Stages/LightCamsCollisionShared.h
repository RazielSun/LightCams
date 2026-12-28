// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "LightCamsStages.h"

/** What both collision models share: the steering, the warnings and what one frame's casts found. */
namespace LightCamsCollisionPrivate
{
	/** Free shares of one frame: the hard main ray, the soft probes, and the lowest of this frame's traces. */
	struct FProbeResult
	{
		float Hard = 1.0f;
		float Soft = 1.0f;
		float ThisFrame = 1.0f;
	};

	/** What the probes of one frame found, for the distance and the steering. */
	struct FProbePass
	{
		AActor* Target = nullptr;
		FVector Safe = FVector::ZeroVector;
		FVector BaseRay = FVector::ZeroVector;
		FProbeResult Result;
		/** Free share of the extra main ray along the unsteered pose, while steered; else the shown main ray's. */
		float UnsteeredHard = 1.0f;
		bool bSteered = false;
		/** The stages' rotation, before steering turned it. */
		FRotator ViewRotation = FRotator::ZeroRotator;
		/** What the extra ray hit, named only while lightcams.LogCollision is on: an empty string never allocates. */
		FString UnsteeredHit;
		TArray<FString> HitNames;
	};

	/** Which way Probe turns from Base about Axis: -1, 0 or 1. */
	int8 Side(const FVector& Base, const FVector& Probe, const FVector& Axis);
	/** The horizontal axis the steering pitch turns the arm about. */
	FVector PitchAxis(const FVector& Arm);
	/** Turns arm and view about the pivot by the current steering: camera only, control rotation is untouched. */
	void ApplySteer(const FLightCamsCollisionState& State, FLightCamsPose& Pose);
	/** Whether the player turns the view this frame; keeps the look timing in State. */
	bool TrackLook(const FLightCamsContext& Context, FLightCamsCollisionState& State, const FRotator& ViewRotation);
	/** The side, growth, give-up and return of the steering turn for the next frame. */
	void UpdateSteer(const FLightCamsSolver_Collision& Solver, const FLightCamsContext& Context, FLightCamsCollisionState& State,
		const FProbePass& Pass, bool bLooking);
	void WarnBadInput(FLightCamsCollisionState& State);
	void WarnMissingCollision(FLightCamsCollisionState& State);
}

/** The arm model (LightCamsSolverArm.cpp). */
namespace LightCamsArm
{
	FLightCamsValidationResult Validate(const FLightCamsSolver_Collision& Solver);
	void Solve(const FLightCamsSolver_Collision& Solver, const FLightCamsContext& Context, FLightCamsCollisionState& State,
		FLightCamsPose& InOutPose);
}
