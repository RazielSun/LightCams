// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "LightCamsParams.h"
#include "LightCamsRuntime.h"
#include "LightCamsViewControl.h"
#include "LightCamsWorldSweeper.h"

/** What a ULightCamsComponent runs on, kept out of its public header. */
struct FLightCamsComponentCore
{
	FLightCamsRuntime Runtime;
	FLightCamsParamTable Params;
	FLightCamsWorldSweeper WorldSweeper;
	/** Look input, attention and recentering: what the camera manager's view rotation step does with this camera. */
	FLightCamsViewControl ViewControl;
};
