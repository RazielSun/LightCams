// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "LightCamsWorldSubsystem.generated.h"

class ULightCamsComponent;

/**
 * The LightCams components registered in one world. Components register in OnRegister and leave in OnUnregister, so
 * everything that asks for "the cameras of this world" (world trauma, the console, the pitch modifier's owner count)
 * walks this list instead of every object of the class.
 */
UCLASS()
class LIGHTCAMS_API ULightCamsWorldSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static ULightCamsWorldSubsystem* Get(const UObject* WorldContextObject);

	void Register(ULightCamsComponent& Component);
	void Unregister(ULightCamsComponent& Component);
	/** The live registered components in registration order. */
	void GetComponents(TArray<ULightCamsComponent*>& Out) const;
	int32 Num() const { return Components.Num(); }

	virtual void Deinitialize() override;

private:
	TArray<TWeakObjectPtr<ULightCamsComponent>> Components;
};
