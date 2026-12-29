// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleInterface.h"
#include "Templates/SharedPointer.h"

class FLightCamsViewExtension;

class FLightCamsModule : public IModuleInterface
{
public:
	/**
	 * Registers the plugin's Config/Tags, which the gameplay tag manager does not scan for plugins by itself, and
	 * outside Shipping the `ShowDebug LightCams` HUD category.
	 */
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

	/**
	 * Registers, once per process, the scene view extension that puts an ALightCamsPlayerCameraManager's presentation
	 * offset (kicks, shakes) back into the rendered picture; that manager's GetCameraViewPoint takes it out for aim.
	 * Needs GEngine; the manager calls it as it starts.
	 */
	static void EnsureViewExtension();

private:
	FDelegateHandle ShowDebugHandle;
	TSharedPtr<FLightCamsViewExtension, ESPMode::ThreadSafe> ViewExtension;
};
