// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "Components/ActorTestSpawner.h"
#include "GameFramework/Pawn.h"
#include "Support/LightCamsTestHelpers.h"
#include "UObject/UObjectGlobals.h"

TEST_CLASS_WITH_FLAGS(FLightCamsStateGCSpec, "LightCams.State.GC",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(RawArenaStateKeepsObjectAliveUntilRuntimeTeardown)
	{
		FActorTestSpawner Spawner;
		APawn& Owner = Spawner.SpawnActor<APawn>();
		ULightCamsTestComponent* Component = NewObject<ULightCamsTestComponent>(&Owner);
		Owner.AddInstanceComponent(Component);
		Component->RegisterComponent();
		Component->StartPlay();
		ULightCamsModeAsset* Mode = LightCamsTest::MakeMode(
			0.0f, 0.0f, ELightCamsTestStateType::GC);
		Component->SetRig(LightCamsTest::MakeRig(Mode));

		UObject* Held = NewObject<ULightCamsTestObject>();
		TWeakObjectPtr<UObject> WeakHeld = Held;
		FLightCamsTestStage::ObjectToCapture = Held;
		FMinimalViewInfo View;
		Component->EvaluateView(0.0f, View);
		FLightCamsTestStage::ObjectToCapture = nullptr;
		Held = nullptr;

		CollectGarbage(RF_NoFlags, true);
		ASSERT_THAT(IsTrue(WeakHeld.IsValid(), TEXT("arena UPROPERTY did not retain the object")));
		Component->FinishPlay();
		CollectGarbage(RF_NoFlags, true);
		ASSERT_THAT(IsFalse(WeakHeld.IsValid(), TEXT("arena released object survived teardown")));
	}
};
#endif
