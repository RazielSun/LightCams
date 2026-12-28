// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

// ELightCamsBlendModel::OffsetDecay: only the top mode runs; a switch eases out the gap from the shown picture.
// Idea credited: inertialization in animation (D. Bollo, GDC 2018). Written from the behaviour in
// specs/unsorted/lightcams_rework_research.md 4.4, no donor code.

#include "LightCamsRuntime.h"
#include "LightCamsAssets.h"

namespace LightCamsBlendPrivate
{
	/** The blend curve, LightCamsRuntime.cpp. */
	float Shape(ELightCamsBlendFunction Function, float Exponent, float Alpha);
}

bool FLightCamsRuntime::BlendByOffsetDecay(const FLightCamsContext& Context, FLightCamsPose& OutPose)
{
	const FLightCamsLiveEntry& Top = Live.Last();
	FModeState* State = FindOrAddState(Top.Mode);
	if (!State)
	{
		return false;
	}
	FLightCamsPose TopPose;
	EvaluateMode(Context, Top, *State, TopPose);
	const float AimDistance = FMath::Max(Rig->BlendAimDistance, 1.0f);
	if (Decay.Serial != PushSerial)
	{
		Decay.Serial = PushSerial;
		if (Decay.bHasShown && Top.BlendTime > 0.0f && Top.Weight < 1.0f)
		{
			// Last frame's picture would stand still for a frame while the target moves on: take the outgoing one now.
			FLightCamsPose OutgoingNow;
			if (ShowOutgoingNow(Context, AimDistance, OutgoingNow))
			{
				Decay.Shown = OutgoingNow;
			}
			CaptureOffset(TopPose, Top, AimDistance);
		}
		else
		{
			Decay.Progress = 1.0f;
		}
	}
	else if (Decay.Progress < 1.0f && Context.DeltaTime > 0.0f)
	{
		Decay.Progress = Decay.Time > 0.0f ? FMath::Min(1.0f, Decay.Progress + Context.DeltaTime / Decay.Time) : 1.0f;
	}
	OutPose = TopPose;
	ApplyOffset(OutPose, AimDistance);
	Decay.Shown = OutPose;
	Decay.bHasShown = true;
	Decay.LastTop = Top.Mode;
	return true;
}

bool FLightCamsRuntime::ShowOutgoingNow(const FLightCamsContext& Context, const float AimDistance, FLightCamsPose& OutShown)
{
	ULightCamsModeAsset* Outgoing = Decay.LastTop;
	const FLightCamsLiveEntry* Entry = Outgoing && Outgoing != Live.Last().Mode
		? Live.FindByPredicate([Outgoing](const FLightCamsLiveEntry& Candidate) { return Candidate.Mode == Outgoing; })
		: nullptr;
	FModeState* State = Entry
		? States.FindByPredicate([Outgoing](const FModeState& Candidate) { return Candidate.Mode == Outgoing; })
		: nullptr;
	if (!State)
	{
		return false;
	}
	EvaluateMode(Context, *Entry, *State, OutShown);
	if (Decay.Progress < 1.0f && Context.DeltaTime > 0.0f)
	{
		Decay.Progress = Decay.Time > 0.0f ? FMath::Min(1.0f, Decay.Progress + Context.DeltaTime / Decay.Time) : 1.0f;
	}
	ApplyOffset(OutShown, AimDistance);
	return true;
}

void FLightCamsRuntime::CaptureOffset(const FLightCamsPose& Top, const FLightCamsLiveEntry& Entry, const float AimDistance)
{
	// The gap from what is on screen now, in the new pose's frame so an orbit's offset turns with it.
	const FLightCamsPose& Shown = Decay.Shown;
	const FQuat TopRotation = Top.Rotation.Quaternion();
	Decay.LocalLocation = TopRotation.UnrotateVector(Shown.Location - Top.Location);
	const FVector ShownAim = Shown.Location + Shown.Rotation.Vector() * AimDistance;
	const FVector TopAim = Top.Location + Top.Rotation.Vector() * AimDistance;
	Decay.LocalAim = TopRotation.UnrotateVector(ShownAim - TopAim);
	Decay.Rotation = Shown.Rotation.Quaternion() * TopRotation.Inverse();
	Decay.Rotation.EnforceShortestArcWith(FQuat::Identity);
	Decay.Pivot = Shown.Pivot - Top.Pivot;
	Decay.FOV = Shown.FOV - Top.FOV;
	Decay.OrthoWidth = Shown.OrthoWidth - Top.OrthoWidth;
	// A mode coming back with share s eases over the part it still lacks, never under a quarter of its time.
	Decay.Time = Entry.BlendTime * FMath::Max(1.0f - Entry.Weight, 0.25f);
	Decay.Function = Entry.Function;
	Decay.Exponent = Entry.Exponent;
	Decay.Space = Entry.Space;
	Decay.Progress = 0.0f;
}

void FLightCamsRuntime::ApplyOffset(FLightCamsPose& InOutPose, const float AimDistance) const
{
	if (Decay.Progress >= 1.0f)
	{
		return;
	}
	const float Left = 1.0f - LightCamsBlendPrivate::Shape(Decay.Function, Decay.Exponent, Decay.Progress);
	const FQuat TopRotation = InOutPose.Rotation.Quaternion();
	const FVector TopLocation = InOutPose.Location;
	InOutPose.Location = TopLocation + TopRotation.RotateVector(Decay.LocalLocation * Left);
	InOutPose.Pivot += Decay.Pivot * Left;
	InOutPose.FOV += Decay.FOV * Left;
	InOutPose.OrthoWidth += Decay.OrthoWidth * Left;
	if (Decay.Space == ELightCamsBlendSpace::AimPoint)
	{
		// The screen centre travels straight: the aim point eases, and the view looks at it from the eased place.
		const FVector Aim = TopLocation + TopRotation.Vector() * AimDistance + TopRotation.RotateVector(Decay.LocalAim * Left);
		const FVector Look = Aim - InOutPose.Location;
		if (!Look.IsNearlyZero())
		{
			const double Roll = InOutPose.Rotation.Roll;
			InOutPose.Rotation = Look.Rotation();
			InOutPose.Rotation.Roll = Roll;
		}
		return;
	}
	InOutPose.Rotation = (FQuat::Slerp(FQuat::Identity, Decay.Rotation, Left) * TopRotation).Rotator();
}
