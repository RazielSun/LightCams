// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "Components/ActorTestSpawner.h"
#include "GameFramework/Pawn.h"
#include "LightCamsWorldSubsystem.h"
#include "Support/LightCamsTestHelpers.h"

namespace FLightCamsRegistrySpecPrivate
{
	ULightCamsTestComponent* AddCamera(FActorTestSpawner& Spawner)
	{
		APawn& Pawn = Spawner.SpawnActor<APawn>();
		ULightCamsTestComponent* Component = NewObject<ULightCamsTestComponent>(&Pawn);
		Pawn.AddInstanceComponent(Component);
		Component->RegisterComponent();
		return Component;
	}

	TArray<ULightCamsComponent*> Registered(FActorTestSpawner& Spawner)
	{
		TArray<ULightCamsComponent*> Out;
		if (const ULightCamsWorldSubsystem* Registry = ULightCamsWorldSubsystem::Get(&Spawner.GetWorld())) { Registry->GetComponents(Out); }
		return Out;
	}
}

using namespace FLightCamsRegistrySpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsRegistrySpec, "LightCams.World.Registry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(ComponentsRegisterInTheirOwnWorldAndLeaveOnUnregister)
	{
		FActorTestSpawner First;
		FActorTestSpawner Second;
		ULightCamsTestComponent* A = AddCamera(First);
		ULightCamsTestComponent* B = AddCamera(First);
		ULightCamsTestComponent* C = AddCamera(Second);
		ASSERT_THAT(IsNotNull(ULightCamsWorldSubsystem::Get(&First.GetWorld())));
		ASSERT_THAT(IsTrue(Registered(First) == TArray<ULightCamsComponent*>({ A, B })));
		ASSERT_THAT(IsTrue(Registered(Second) == TArray<ULightCamsComponent*>({ C })));
		A->UnregisterComponent();
		ASSERT_THAT(IsTrue(Registered(First) == TArray<ULightCamsComponent*>({ B })));
		A->RegisterComponent();
		ASSERT_THAT(IsTrue(Registered(First) == TArray<ULightCamsComponent*>({ B, A })));
	}
};

#endif
