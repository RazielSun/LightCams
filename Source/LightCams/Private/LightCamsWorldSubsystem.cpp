// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsWorldSubsystem.h"

#include "Engine/World.h"
#include "LightCamsComponent.h"

ULightCamsWorldSubsystem* ULightCamsWorldSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<ULightCamsWorldSubsystem>() : nullptr;
}

void ULightCamsWorldSubsystem::Register(ULightCamsComponent& Component)
{
	Components.RemoveAll([](const TWeakObjectPtr<ULightCamsComponent>& Entry) { return !Entry.IsValid(); });
	Components.AddUnique(&Component);
}

void ULightCamsWorldSubsystem::Unregister(ULightCamsComponent& Component)
{
	Components.RemoveAll([&Component](const TWeakObjectPtr<ULightCamsComponent>& Entry) { return !Entry.IsValid() || Entry.Get() == &Component; });
}

void ULightCamsWorldSubsystem::GetComponents(TArray<ULightCamsComponent*>& Out) const
{
	Out.Reset(Components.Num());
	for (const TWeakObjectPtr<ULightCamsComponent>& Entry : Components)
	{
		if (ULightCamsComponent* Component = Entry.Get()) { Out.Add(Component); }
	}
}

void ULightCamsWorldSubsystem::Deinitialize()
{
	Components.Reset();
	Super::Deinitialize();
}
