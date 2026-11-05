// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/ActorTestSpawner.h"
#include "GameFramework/Pawn.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "LightCamsAdoption.h"
#include "Support/LightCamsTestHelpers.h"

namespace FLightCamsAdoptionSpecPrivate
{
	template <typename T>
	T* AddComponent(APawn& Pawn)
	{
		T* Component = NewObject<T>(&Pawn);
		Pawn.AddInstanceComponent(Component);
		Component->RegisterComponent();
		return Component;
	}

	int32 CountLightCams(APawn& Pawn)
	{
		TInlineComponentArray<ULightCamsComponent*> Components(&Pawn);
		int32 Count = 0;
		for (ULightCamsComponent* Component : Components)
		{
			Count += IsValid(Component) && !Component->IsBeingDestroyed() ? 1 : 0;
		}
		return Count;
	}
}

using namespace FLightCamsAdoptionSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsAdoptionSpec, "LightCams.Adoption",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(AdoptSwapsTheActiveCameraAndReleaseRestoresIt)
	{
		FActorTestSpawner Spawner;
		APawn& Pawn = Spawner.SpawnActor<APawn>();
		UCameraComponent* Original = AddComponent<UCameraComponent>(Pawn);
		ULightCamsAdoptionSubsystem* Adoption = Spawner.GetWorld().GetSubsystem<ULightCamsAdoptionSubsystem>();
		ASSERT_THAT(IsNotNull(Adoption));
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(LightCamsTest::MakeMode(10.0f));

		ULightCamsComponent* Adopted = Adoption->Adopt(&Pawn, Rig);
		ASSERT_THAT(IsNotNull(Adopted));
		ASSERT_THAT(IsTrue(Adopted->IsActive()));
		ASSERT_THAT(IsFalse(Original->IsActive()));
		ASSERT_THAT(IsTrue(Adopted->GetRig() == Rig));
		ASSERT_THAT(AreEqual(Adopted, Adoption->Adopt(&Pawn, nullptr)));
		ASSERT_THAT(AreEqual(1, CountLightCams(Pawn)));
		ASSERT_THAT(AreEqual(1, Adoption->NumAdopted()));

		// A follower is moved to the view meanwhile; release puts it back where it was attached.
		const FTransform Relative = Original->GetRelativeTransform();
		Original->SetWorldLocation(FVector(1000.0, 2000.0, 3000.0));
		ASSERT_THAT(IsTrue(Adoption->Release(&Pawn)));
		ASSERT_THAT(IsTrue(Original->GetRelativeTransform().Equals(Relative)));
		ASSERT_THAT(IsTrue(Original->IsActive()));
		ASSERT_THAT(AreEqual(0, CountLightCams(Pawn)));
		ASSERT_THAT(IsFalse(Adoption->Release(&Pawn)));
	}

	TEST_METHOD(ComponentDestroyedElsewhereIsReplacedAndReleaseStillRestores)
	{
		FActorTestSpawner Spawner;
		APawn& Pawn = Spawner.SpawnActor<APawn>();
		UCameraComponent* Original = AddComponent<UCameraComponent>(Pawn);
		ULightCamsAdoptionSubsystem* Adoption = Spawner.GetWorld().GetSubsystem<ULightCamsAdoptionSubsystem>();

		ULightCamsComponent* First = Adoption->Adopt(&Pawn, nullptr);
		First->DestroyComponent();
		ULightCamsComponent* Second = Adoption->Adopt(&Pawn, nullptr);
		ASSERT_THAT(IsNotNull(Second));
		ASSERT_THAT(IsTrue(Second != First && Second->IsActive()));
		ASSERT_THAT(AreEqual(1, Adoption->NumAdopted()));
		ASSERT_THAT(IsTrue(Adoption->Release(&Pawn)));
		ASSERT_THAT(IsTrue(Original->IsActive()));
		ASSERT_THAT(AreEqual(0, CountLightCams(Pawn)));
	}

	TEST_METHOD(AuthoredComponentIsReusedAndKeptOnRelease)
	{
		FActorTestSpawner Spawner;
		APawn& Pawn = Spawner.SpawnActor<APawn>();
		UCameraComponent* Original = AddComponent<UCameraComponent>(Pawn);
		ULightCamsComponent* Authored = AddComponent<ULightCamsComponent>(Pawn);
		Authored->Deactivate();
		ULightCamsAdoptionSubsystem* Adoption = Spawner.GetWorld().GetSubsystem<ULightCamsAdoptionSubsystem>();

		ASSERT_THAT(AreEqual(Authored, Adoption->Adopt(&Pawn, nullptr)));
		ASSERT_THAT(IsTrue(Authored->IsActive()));
		ASSERT_THAT(IsFalse(Original->IsActive()));
		Adoption->ReleaseAll();
		ASSERT_THAT(IsTrue(Original->IsActive()));
		ASSERT_THAT(IsFalse(Authored->IsActive()));
		ASSERT_THAT(AreEqual(1, CountLightCams(Pawn)));
		ASSERT_THAT(AreEqual(0, Adoption->NumAdopted()));
	}

	TEST_METHOD(AViewTargetWhoseComponentMakesNoViewIsReportedOnce)
	{
		FActorTestSpawner Spawner;
		APawn& Pawn = Spawner.SpawnActor<APawn>();
		AddComponent<UCameraComponent>(Pawn);
		APlayerController& Controller = Spawner.SpawnActor<APlayerController>();
		// Without a net driver the engine calls a controller local only when a local player owns it.
		Controller.Player = NewObject<ULocalPlayer>(GEngine);
		Controller.Possess(&Pawn);
		Controller.SetViewTarget(&Pawn);
		ULightCamsAdoptionSubsystem* Adoption = Spawner.GetWorld().GetSubsystem<ULightCamsAdoptionSubsystem>();
		ASSERT_THAT(IsNotNull(Adoption->Adopt(&Pawn, LightCamsTest::MakeRig(LightCamsTest::MakeMode(10.0f)))));
		const uint64 Now = GFrameCounter;
		ASSERT_THAT(AreEqual(0, Adoption->WarnStalledViews(Now + ULightCamsAdoptionSubsystem::StalledViewFrames - 1)));
		TestRunner->AddExpectedMessage(TEXT("made no view for"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
		ASSERT_THAT(AreEqual(1, Adoption->WarnStalledViews(Now + ULightCamsAdoptionSubsystem::StalledViewFrames)));
		ASSERT_THAT(AreEqual(0, Adoption->WarnStalledViews(Now + 10 * ULightCamsAdoptionSubsystem::StalledViewFrames)));
		Adoption->ReleaseAll();
		Controller.Player = nullptr;
	}

	TEST_METHOD(MimicKeepsTheAspectRatioThePlayerSaw)
	{
		FActorTestSpawner Spawner;
		APawn& Pawn = Spawner.SpawnActor<APawn>();
		UCameraComponent* Original = AddComponent<UCameraComponent>(Pawn);
		Original->SetAspectRatio(16.0f / 9.0f);
		APlayerController& Controller = Spawner.SpawnActor<APlayerController>();
		Controller.Player = NewObject<ULocalPlayer>(GEngine);
		Controller.Possess(&Pawn);
		Controller.SetViewTarget(&Pawn);
		ASSERT_THAT(IsNotNull(Controller.PlayerCameraManager.Get()));
		// A manager that computes the view itself and never sets the ratio, like the side-scrolling template's.
		FMinimalViewInfo Seen;
		Seen.Location = Pawn.GetActorLocation() + FVector(0.0, 1000.0, 0.0);
		Seen.Rotation = FRotator(0.0, -90.0, 0.0);
		Seen.FOV = 65.0f;
		Controller.PlayerCameraManager->SetCameraCachePOV(Seen);
		ULightCamsAdoptionSubsystem* Adoption = Spawner.GetWorld().GetSubsystem<ULightCamsAdoptionSubsystem>();
		ULightCamsComponent* Adopted = Adoption->Adopt(&Pawn, nullptr);
		ASSERT_THAT(IsNotNull(Adopted));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Adopted->AspectRatio, Seen.AspectRatio)));
		Adoption->ReleaseAll();
		Controller.Player = nullptr;
	}

	TEST_METHOD(AnActorNoPlayerViewsIsNeverReported)
	{
		FActorTestSpawner Spawner;
		APawn& Pawn = Spawner.SpawnActor<APawn>();
		AddComponent<UCameraComponent>(Pawn);
		ULightCamsAdoptionSubsystem* Adoption = Spawner.GetWorld().GetSubsystem<ULightCamsAdoptionSubsystem>();
		Adoption->Adopt(&Pawn, LightCamsTest::MakeRig(LightCamsTest::MakeMode(10.0f)));
		ASSERT_THAT(AreEqual(0, Adoption->WarnStalledViews(GFrameCounter + 100 * ULightCamsAdoptionSubsystem::StalledViewFrames)));
		Adoption->ReleaseAll();
	}
};

#endif
