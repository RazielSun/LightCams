// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "CQTest.h"
#include "Components/ActorTestSpawner.h"
#include "GameFramework/Pawn.h"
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
		ULightCamsTestComponent* First = Component(FirstSpawner, LightCamsTest::MakeRig(Default, { Forced }));
		ULightCamsTestComponent* Second = Component(SecondSpawner, LightCamsTest::MakeRig(Default, { Forced }));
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

	TEST_METHOD(ParamIsWorldScopedAndRejectsUnknownTags)
	{
		FActorTestSpawner FirstSpawner;
		FActorTestSpawner SecondSpawner;
		ULightCamsTestComponent* First = Component(FirstSpawner, LightCamsTest::MakeRig(LightCamsTest::MakeMode(0.0f)));
		ULightCamsTestComponent* Second = Component(SecondSpawner, LightCamsTest::MakeRig(LightCamsTest::MakeMode(0.0f)));
		ASSERT_THAT(IsTrue(Run(TEXT("lightcams.Param LightCams.Param.Shoulder -1"), FirstSpawner.GetWorld())));
		ASSERT_THAT(IsTrue(Run(TEXT("lightcams.Param No.Such.Tag 2"), FirstSpawner.GetWorld())));
		ASSERT_THAT(IsTrue(Run(TEXT("lightcams.ViewKick 2 1"), FirstSpawner.GetWorld())));
		ASSERT_THAT(IsTrue(Run(TEXT("lightcams.FovPunch 3"), FirstSpawner.GetWorld())));
		ASSERT_THAT(IsTrue(Run(TEXT("lightcams.Trauma 0.5"), FirstSpawner.GetWorld())));
		FLightCamsSnapshot Snapshot;
		First->GetSnapshot(Snapshot);
		ASSERT_THAT(AreEqual(1, Snapshot.Params.Num()));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(-1.0f, Snapshot.Params[0].Value)));
		Second->GetSnapshot(Snapshot);
		ASSERT_THAT(AreEqual(0, Snapshot.Params.Num()));
		First->FinishPlay();
		Second->FinishPlay();
	}
};
#endif
