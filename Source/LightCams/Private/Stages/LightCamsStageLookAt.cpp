// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsStageLookAt.h"

#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "LightCamsLog.h"

FLightCamsValidationResult FLightCamsStage_LookAt::Validate() const
{
	return FMath::IsFinite(FollowWeight) && FollowWeight >= 0.0f && FollowWeight <= 1.0f && !LookOffset.ContainsNaN()
		? FLightCamsValidationResult::Valid()
		: FLightCamsValidationResult::Invalid(TEXT("LookAt follow weight or offset is invalid"));
}

void FLightCamsStage_LookAt::Reset(void* State) const
{
	if (FLightCamsLookAtState* Typed = GetState<FLightCamsLookAtState>(State))
	{
		const bool bWarned = Typed->bWarnedAnchor;
		*Typed = FLightCamsLookAtState();
		Typed->bWarnedAnchor = bWarned;
	}
}

void FLightCamsStage_LookAt::Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& Pose) const
{
	FLightCamsLookAtState* Typed = GetState<FLightCamsLookAtState>(State);
	FTransform Place;
	if (const USceneComponent* Anchor = Context.Anchor.Get())
	{
		Place = Anchor->GetComponentTransform();
		if (Typed)
		{
			Typed->LastAnchor = Place;
			Typed->bHasLastAnchor = true;
		}
	}
	else if (Typed && Typed->bHasLastAnchor)
	{
		// The anchor went away while this mode is live (a destroyed hint): the camera stays where it stood.
		Place = Typed->LastAnchor;
	}
	else
	{
		if (Typed && !Typed->bWarnedAnchor)
		{
			Typed->bWarnedAnchor = true;
			UE_LOG(LogLightCams, Warning, TEXT("LookAt stage on %s has no anchor; the camera stays where the earlier stages put it."),
				*GetNameSafe(Context.Target.Get()));
		}
		return;
	}
	Pose.Location = Place.GetLocation();
	const FVector Look = Pose.Pivot + LookOffset - Pose.Location;
	const FQuat Fixed = Place.GetRotation();
	const FQuat Follow = Look.IsNearlyZero() ? Fixed : Look.Rotation().Quaternion();
	Pose.Rotation = FQuat::Slerp(Fixed, Follow, FollowWeight).Rotator();
}
