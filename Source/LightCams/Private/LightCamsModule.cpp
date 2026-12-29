// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsModule.h"

#include "LightCamsDiagnostics.h"
#include "LightCamsPlayerCameraManager.h"
#include "Engine/Engine.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "GameplayTagsManager.h"
#include "Interfaces/IPluginManager.h"
#include "Modules/ModuleManager.h"
#include "SceneViewExtension.h"

/**
 * ULocalPlayer::GetViewPoint renders the camera cache's view with the location and rotation of
 * APlayerController::GetPlayerViewPoint, which is the manager's GetCameraViewPoint: under ALightCamsPlayerCameraManager
 * that is the aim view, without kicks and shakes. SetupViewPoint runs after it, for the picture only, and puts them back.
 */
class FLightCamsViewExtension final : public FSceneViewExtensionBase
{
public:
	explicit FLightCamsViewExtension(const FAutoRegister& AutoRegister) : FSceneViewExtensionBase(AutoRegister) {}

	virtual void SetupViewPoint(APlayerController* Player, FMinimalViewInfo& InViewInfo) override
	{
		if (const ALightCamsPlayerCameraManager* Manager = Player ? Cast<ALightCamsPlayerCameraManager>(Player->PlayerCameraManager) : nullptr)
		{
			Manager->ApplyPresentation(InViewInfo);
		}
	}
};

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
	// The engine holds extensions weakly: releasing ours unregisters it.
	ViewExtension.Reset();
#if !UE_BUILD_SHIPPING
	AHUD::OnShowDebugInfo.Remove(ShowDebugHandle);
#endif
}

void FLightCamsModule::EnsureViewExtension()
{
	FLightCamsModule* Module = FModuleManager::GetModulePtr<FLightCamsModule>(TEXT("LightCams"));
	if (Module && !Module->ViewExtension.IsValid() && GEngine && GEngine->ViewExtensions.IsValid())
	{
		Module->ViewExtension = FSceneViewExtensions::NewExtension<FLightCamsViewExtension>();
	}
}

IMPLEMENT_MODULE(FLightCamsModule, LightCams)
