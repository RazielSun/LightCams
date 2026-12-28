// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "LightCamsRuntime.h"
#include "LightCamsTypes.h"

class AActor;

/**
 * Everything LightCams does to control rotation, behind the one call a camera manager makes while it processes view
 * rotation: it records the player's look input first (before anything is added), then attention and then the top
 * mode's recentering add to the delta. The view loop reads the recorded input from the context.
 */
class LIGHTCAMS_API FLightCamsViewControl
{
public:
	/** What one step reads from the camera. */
	struct FInputs
	{
		const ULightCamsModeAsset* TopMode = nullptr;
		FLightCamsPitchLimits Limits;
		const FLightCamsParams* Params = nullptr;
		const AActor* Target = nullptr;
		/** Where attention looks from: the camera's location. */
		FVector ViewLocation = FVector::ZeroVector;
	};

	/** One camera-manager step in engine frame Frame. True when attention or recentering turned the view. */
	bool Process(const FInputs& Inputs, float DeltaTime, const FRotator& ViewRotation, FRotator& InOutDeltaRot, uint64 Frame);
	/** The recorded input as of Frame: known when a manager processed this frame or the one before. */
	FLightCamsLookInput GetLookInput(uint64 Frame) const;

	void LookAtPoint(const FVector& Point, float Speed, float Duration);
	void LookAtActor(AActor* Actor, float Speed, float Duration);
	void TurnTo(const FRotator& Rotation, float Speed);
	void StopAttention() { Attention = FAttention(); }
	bool HasAttention() const { return Attention.Kind != EAttentionKind::None; }
	void Reset();

private:
	enum class EAttentionKind : uint8 { None, Point, Actor, Rotation };
	struct FAttention
	{
		EAttentionKind Kind = EAttentionKind::None;
		FVector Point = FVector::ZeroVector;
		TWeakObjectPtr<AActor> Actor;
		FRotator Rotation = FRotator::ZeroRotator;
		float Speed = 120.0f;
		/** Seconds left; zero or less ends on facing the goal once. */
		float Remaining = 0.0f;
		bool bTimed = false;
	};

	FAttention Attention;
	FLightCamsLookInput Look;
	/** Seconds the recentering has waited: restarted by look input, by attention and while the mode does not recenter. */
	float RecenterWait = 0.0f;
	bool bPlayerLooked = false;
	uint64 LastFrame = 0;
	/** Which of the target's objects describe it, for recentering. */
	FLightCamsTargetLookup TargetLookup;
	bool bProcessed = false;

	void RecordInput(float DeltaTime, const FRotator& RawDelta);
	bool ApplyAttention(const FInputs& Inputs, float DeltaTime, const FRotator& ViewRotation, FRotator& InOutDeltaRot);
	bool ApplyRecenter(const FInputs& Inputs, float DeltaTime, const FRotator& ViewRotation, FRotator& InOutDeltaRot);
};
