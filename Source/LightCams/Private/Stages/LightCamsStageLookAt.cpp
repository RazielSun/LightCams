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

void FLightCamsStage_LookAt::Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& Pose) const
{
	const USceneComponent* Anchor = Context.Anchor.Get();
	if (!Anchor)
	{
		FLightCamsLookAtState* Typed = static_cast<FLightCamsLookAtState*>(State);
		if (Typed && !Typed->bWarnedAnchor)
		{
			Typed->bWarnedAnchor = true;
			UE_LOG(LogLightCams, Warning, TEXT("LookAt stage on %s has no anchor; the camera stays where the earlier stages put it."),
				*GetNameSafe(Context.Target.Get()));
		}
		return;
	}
	Pose.Location = Anchor->GetComponentLocation();
	const FVector Look = Pose.Pivot + LookOffset - Pose.Location;
	const FQuat Fixed = Anchor->GetComponentQuat();
	const FQuat Follow = Look.IsNearlyZero() ? Fixed : Look.Rotation().Quaternion();
	Pose.Rotation = FQuat::Slerp(Fixed, Follow, FollowWeight).Rotator();
}
