// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "CQTest.h"
#include "Components/ActorTestSpawner.h"
#include "HAL/IConsoleManager.h"
#include "Misc/OutputDeviceNull.h"
#include "Support/LightCamsTestHelpers.h"

namespace FLightCamsConsoleSpecPrivate
{
	ULightCamsTestComponent* Component(FActorTestSpawner& Spawner, ULightCamsRigAsset* Rig)
	{
		APawn& Owner = Spawner.SpawnActor<APawn>();
		ULightCamsTestComponent* Result = NewObject<ULightCamsTestComponent>(&Owner);
		Owner.AddInstanceComponent(Result);
		Result->RegisterComponent();
		Result->StartPlay();
		Result->SetRig(Rig);
		return Result;
	}

	bool Run(const FString& Command, UWorld& World)
	{
		FOutputDeviceNull Output;
		return IConsoleManager::Get().ProcessUserConsoleInput(*Command, Output, &World);
	}
}

using namespace FLightCamsConsoleSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsConsoleSpec, "LightCams.Console",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(WorldScopedDumpForceAndClear)
	{
		FActorTestSpawner FirstSpawner;
		FActorTestSpawner SecondSpawner;
		ULightCamsModeAsset* Default = LightCamsTest::MakeMode(0.0f);
		ULightCamsModeAsset* Forced = NewObject<ULightCamsModeAsset>(GetTransientPackage(), TEXT("LightCamsConsoleUniqueMode"));
		Forced->ModeTag = TAG_LightCams_Param_AimAlpha;
		Forced->Stages.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsTestStage>());
		ULightCamsTestComponent* First = Component(FirstSpawner, LightCamsTest::MakeRig(Default));
		ULightCamsTestComponent* Second = Component(SecondSpawner, LightCamsTest::MakeRig(Default));
		FMinimalViewInfo View;
		First->EvaluateView(0.0f, View);
		Second->EvaluateView(0.0f, View);

		ASSERT_THAT(IsTrue(Run(TEXT("lightcams.Dump"), FirstSpawner.GetWorld())));
		ASSERT_THAT(IsTrue(Run(TEXT("lightcams.Force LightCamsConsoleUniqueMode"), FirstSpawner.GetWorld())));
		First->EvaluateView(0.1f, View);
		Second->EvaluateView(0.1f, View);
		ASSERT_THAT(AreEqual(Forced, First->GetTopMode()));
		ASSERT_THAT(AreEqual(Default, Second->GetTopMode()));
		ASSERT_THAT(IsTrue(Run(TEXT("lightcams.Force does-not-exist"), FirstSpawner.GetWorld())));
		ASSERT_THAT(AreEqual(Forced, First->GetTopMode()));
		ASSERT_THAT(IsTrue(Run(TEXT("lightcams.Force"), FirstSpawner.GetWorld())));
		First->EvaluateView(0.1f, View);
		ASSERT_THAT(AreEqual(Default, First->GetTopMode()));

		ULightCamsModeAsset* AmbiguousA = NewObject<ULightCamsModeAsset>(NewObject<ULightCamsTestObject>(), TEXT("LightCamsConsoleAmbiguous"));
		ULightCamsModeAsset* AmbiguousB = NewObject<ULightCamsModeAsset>(NewObject<ULightCamsTestObject>(), TEXT("LightCamsConsoleAmbiguous"));
		AmbiguousA->ModeTag = AmbiguousB->ModeTag = TAG_LightCams_Param_AimAlpha;
		ASSERT_THAT(IsTrue(Run(TEXT("lightcams.Force LightCamsConsoleAmbiguous"), FirstSpawner.GetWorld())));
		ASSERT_THAT(AreEqual(Default, First->GetTopMode()));
		First->FinishPlay();
		ASSERT_THAT(IsTrue(Run(TEXT("lightcams.Dump"), FirstSpawner.GetWorld())));
		Second->FinishPlay();
	}
};
#endif
