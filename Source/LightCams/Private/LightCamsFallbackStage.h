// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "LightCamsRuntime.h"
#include "LightCamsFallbackStage.generated.h"

USTRUCT()
struct FLightCamsStage_BuiltInFallback : public FLightCamsStage
{
	GENERATED_BODY()

	virtual void Evaluate(
		const FLightCamsContext& Context,
		void* State,
		FLightCamsPose& InOutPose) const override;
};
