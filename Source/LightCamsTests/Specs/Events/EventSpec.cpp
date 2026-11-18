// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "Camera/PlayerCameraManager.h"
#include "CQTest.h"
#include "Components/ActorTestSpawner.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "LightCamsAdditives.h"
#include "LightCamsPitchModifier.h"
#include "Support/LightCamsTestHelpers.h"

namespace FLightCamsEventSpecPrivate
{
	FLightCamsTestAdditive EventAdditive(FGameplayTag Type)
	{
		FLightCamsTestAdditive Additive;
		Additive.EventType = Type;
		return Additive;
	}
}

using namespace FLightCamsEventSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsEventSpec, "LightCams.Events",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(AProjectAdditiveTakesItsOwnEventAndTheShippedOnesTheirs)
	{
		FLightCamsRuntime Runtime;
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(LightCamsTest::MakeMode(0.0f));
		Rig->Additives.Add(TInstancedStruct<FLightCamsAdditive>::Make<FLightCamsTestAdditive>(EventAdditive(TAG_LightCams_Param_AimAlpha)));
		Rig->Additives.Add(TInstancedStruct<FLightCamsAdditive>::Make<FLightCamsAdditive_Trauma>());
		Runtime.SetRig(Rig);
		FLightCamsTestAdditive::EventAmounts = 0.0f;
		FLightCamsEvent Own;
		Own.Type = TAG_LightCams_Param_AimAlpha;
		Own.Amount = 2.5f;
		ASSERT_THAT(IsTrue(Runtime.SendEvent(Own)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(FLightCamsTestAdditive::EventAmounts, 2.5f)));
		// Trauma goes to the trauma additive only; nobody takes a kick.
		ASSERT_THAT(IsTrue(Runtime.AddTrauma(0.5f)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(FLightCamsTestAdditive::EventAmounts, 2.5f)));
		ASSERT_THAT(IsFalse(Runtime.AddViewKick(FRotator(1.0, 0.0, 0.0))));
		FLightCamsEvent Untyped;
		Untyped.Amount = 1.0f;
		ASSERT_THAT(IsFalse(Runtime.SendEvent(Untyped)));
	}

	TEST_METHOD(GetMaxCountLimitsAProjectNodeWithoutTouchingTheValidator)
	{
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(LightCamsTest::MakeMode(0.0f));
		FLightCamsTestAdditive Single;
		Single.MaxCount = 1;
		Rig->Additives.Add(TInstancedStruct<FLightCamsAdditive>::Make<FLightCamsTestAdditive>(Single));
		ASSERT_THAT(IsTrue(Rig->ValidateRuntime().bValid));
		Rig->Additives.Add(TInstancedStruct<FLightCamsAdditive>::Make<FLightCamsTestAdditive>(Single));
		const FLightCamsValidationResult Result = Rig->ValidateRuntime();
		ASSERT_THAT(IsFalse(Result.bValid));
		ASSERT_THAT(IsTrue(Result.Reason.Contains(TEXT("LightCamsTestAdditive"))));
	}
};

TEST_CLASS_WITH_FLAGS(FLightCamsFindForPlayerSpec, "LightCams.Component.FindForPlayer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(TheViewTargetsComponentElseThePawns)
	{
		FActorTestSpawner Spawner;
		APawn& Pawn = Spawner.SpawnActor<APawn>();
		APawn& Other = Spawner.SpawnActor<APawn>();
		APlayerController& Controller = Spawner.SpawnActor<APlayerController>();
		Controller.Possess(&Pawn);
		ULightCamsTestComponent* OnPawn = NewObject<ULightCamsTestComponent>(&Pawn);
		Pawn.AddInstanceComponent(OnPawn);
		OnPawn->RegisterComponent();
		ULightCamsTestComponent* OnOther = NewObject<ULightCamsTestComponent>(&Other);
		Other.AddInstanceComponent(OnOther);
		OnOther->RegisterComponent();
		ASSERT_THAT(IsNull(ULightCamsComponent::FindForPlayer(nullptr)));
		ASSERT_THAT(IsTrue(ULightCamsComponent::FindForPlayer(&Controller) == OnPawn));
		if (Controller.PlayerCameraManager)
		{
			Controller.SetViewTarget(&Other);
			ASSERT_THAT(IsTrue(ULightCamsComponent::FindForPlayer(&Controller) == OnOther));
		}
	}
};

TEST_CLASS_WITH_FLAGS(FLightCamsViewRotationSpec, "LightCams.Manager.SameViewControl",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(TheLightCamsManagerAndTheModifierTurnTheViewAlike)
	{
		const uint64 SavedFrame = GFrameCounter;
		FActorTestSpawner Spawner;
		FRotator Views[2];
		for (int32 Run = 0; Run < 2; ++Run)
		{
			ALightCamsTestTarget& Target = Spawner.SpawnActor<ALightCamsTestTarget>();
			ULightCamsTestComponent& Component = *NewObject<ULightCamsTestComponent>(&Target);
			Target.AddInstanceComponent(&Component);
			Component.RegisterComponent();
			Component.StartPlay();
			ULightCamsModeAsset* Mode = LightCamsTest::MakeMode(0.0f);
			Mode->PitchMin = -20.0f;
			Mode->PitchMax = 30.0f;
			Mode->Recenter.bEnabled = true;
			Mode->Recenter.Delay = 0.2f;
			Mode->Recenter.MinSpeed = 10.0f;
			Mode->MarkModified();
			Component.SetRig(LightCamsTest::MakeRig(Mode));
			FMinimalViewInfo View;
			Component.EvaluateView(0.0f, View);
			Target.Velocity = FVector(0.0, 300.0, 0.0);
			APlayerCameraManager* Manager = nullptr;
			if (Run == 0)
			{
				ALightCamsTestManager& LightCamsManager = Spawner.SpawnActor<ALightCamsTestManager>();
				LightCamsManager.Active = &Component;
				Manager = &LightCamsManager;
			}
			else
			{
				Manager = &Spawner.SpawnActor<APlayerCameraManager>();
				Manager->AddNewCameraModifier(ULightCamsPitchModifier::StaticClass());
				Manager->ViewTarget.Target = &Target;
			}
			FRotator Rotation(60.0, 0.0, 0.0);
			for (int32 Frame = 0; Frame < 20; ++Frame)
			{
				++GFrameCounter;
				FRotator Delta = FRotator::ZeroRotator;
				Manager->ProcessViewRotation(0.1f, Rotation, Delta);
			}
			Views[Run] = Rotation;
			Component.FinishPlay();
		}
		GFrameCounter = SavedFrame;
		ASSERT_THAT(IsTrue(Views[0].Equals(Views[1], 0.01), *FString::Printf(TEXT("%s vs %s"), *Views[0].ToString(), *Views[1].ToString())));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Views[0].Pitch, 30.0, 0.01)));
		ASSERT_THAT(IsTrue(Views[0].Yaw > 1.0));
	}
};

#endif
