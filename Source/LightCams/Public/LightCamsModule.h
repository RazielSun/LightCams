// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleInterface.h"

class FLightCamsModule : public IModuleInterface
{
public:
	/**
	 * Registers the plugin's Config/Tags, which the gameplay tag manager does not scan for plugins by itself, and
	 * outside Shipping the `ShowDebug LightCams` HUD category.
	 */
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

private:
	FDelegateHandle ShowDebugHandle;
};
