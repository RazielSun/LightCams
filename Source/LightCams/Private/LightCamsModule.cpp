// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsModule.h"

#include "LightCamsDiagnostics.h"
#include "GameFramework/HUD.h"
#include "GameplayTagsManager.h"
#include "Interfaces/IPluginManager.h"
#include "Modules/ModuleManager.h"

void FLightCamsModule::StartupModule()
{
	if (const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("LightCams")))
	{
		UGameplayTagsManager::Get().AddTagIniSearchPath(Plugin->GetBaseDir() / TEXT("Config") / TEXT("Tags"));
	}
#if !UE_BUILD_SHIPPING
	ShowDebugHandle = AHUD::OnShowDebugInfo.AddStatic(&LightCamsDiagnostics::ShowDebug);
#endif
}

void FLightCamsModule::ShutdownModule()
{
#if !UE_BUILD_SHIPPING
	AHUD::OnShowDebugInfo.Remove(ShowDebugHandle);
#endif
}

IMPLEMENT_MODULE(FLightCamsModule, LightCams)
