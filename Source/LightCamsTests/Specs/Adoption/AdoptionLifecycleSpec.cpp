// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/ActorTestSpawner.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "LightCamsAdoption.h"
#include "Support/LightCamsTestHelpers.h"
#include "TestGameInstance.h"

namespace FLightCamsAdoptionLifecycleSpecPrivate
{
	UCameraComponent* AddCamera(APawn& Pawn)
	{
		UCameraComponent* Camera = NewObject<UCameraComponent>(&Pawn);
		Pawn.AddInstanceComponent(Camera);
		Camera->RegisterComponent();
		return Camera;
	}

	ULightCamsComponent* LightCamsOf(const AActor& Actor)
	{
		ULightCamsComponent* Found = Actor.FindComponentByClass<ULightCamsComponent>();
		return IsValid(Found) && !Found->IsBeingDestroyed() ? Found : nullptr;
	}

	/** A local player's pawn with its own camera, adopted with a rig whose pose counts its steps (X = 10 + steps). */
	struct FPlayer
	{
		const uint64 SavedFrame = GFrameCounter;
		FActorTestSpawner Spawner;
		APawn& Pawn;
		UCameraComponent* Original;
		APlayerController& Controller;
		ULightCamsAdoptionSubsystem& Adoption;
		ULightCamsComponent* Adopted = nullptr;

		FPlayer()
			: Pawn(Spawner.SpawnActor<APawn>())
			, Original(AddCamera(Pawn))
			, Controller(Spawner.SpawnActor<APlayerController>())
			, Adoption(*Spawner.GetWorld().GetSubsystem<ULightCamsAdoptionSubsystem>())
		{
			GFrameCounter = 20000;
			// Without a net driver the engine calls a controller local only when a local player owns it.
			Controller.Player = NewObject<ULocalPlayer>(GEngine);
			Controller.Possess(&Pawn);
			Controller.SetViewTarget(&Pawn);
			Adopted = Adoption.Adopt(&Pawn, LightCamsTest::MakeRig(LightCamsTest::MakeMode(10.0f, 0.0f, ELightCamsTestStateType::State4)));
		}

		~FPlayer()
		{
			Adoption.ReleaseAll();
			Controller.Player = nullptr;
			GFrameCounter = SavedFrame;
		}

		/** One engine frame of the camera manager; where the player looks from. */
		FVector Frame()
		{
			++GFrameCounter;
			Adoption.Tick(0.1f);
			Controller.PlayerCameraManager->UpdateCamera(0.1f);
			return Controller.PlayerCameraManager->GetCameraLocation();
		}
	};
}

using namespace FLightCamsAdoptionLifecycleSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsAdoptionLifecycleSpec, "LightCams.Adoption.Lifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	/** XR-12: a sequence's camera has the screen without LightCams in the way, and the view comes back fresh. */
	TEST_METHOD(ASequenceCameraHasTheScreenAndTheViewComesBackFresh)
	{
		FPlayer Player;
		ASSERT_THAT(IsNotNull(Player.Adopted));
		ASSERT_THAT(IsTrue(Player.Frame().Equals(FVector(11.0, 0.0, 0.0), 0.01)));
		ACameraActor& Shot = Player.Spawner.SpawnActor<ACameraActor>();
		Shot.SetActorLocation(FVector(500.0, 500.0, 500.0));
		// What a camera cut track does: the sequence's camera actor becomes the view target.
		Player.Controller.SetViewTarget(&Shot);
		const uint64 LastView = Player.Adopted->GetLastEvaluationFrame();
		for (int32 Frame = 0; Frame < 5; ++Frame)
		{
			ASSERT_THAT(IsTrue(Player.Frame().Equals(FVector(500.0, 500.0, 500.0), 0.01)));
		}
		ASSERT_THAT(AreEqual(LastView, Player.Adopted->GetLastEvaluationFrame()));
		ASSERT_THAT(IsTrue(Shot.GetCameraComponent()->IsActive()));
		ASSERT_THAT(IsFalse(Player.Original->IsActive()));
		ASSERT_THAT(IsTrue(Player.Adoption.IsAdopted(&Player.Pawn)));
		// The cut back: LightCams restarts at its view instead of finishing what it had before the sequence.
		Player.Controller.SetViewTarget(&Player.Pawn);
		const FVector Back = Player.Frame();
		ASSERT_THAT(IsTrue(Back.Equals(FVector(11.0, 0.0, 0.0), 0.01), *FString::Printf(TEXT("the view came back at %s"), *Back.ToString())));
	}

	/** XR-12: a sequence that shows the pawn's own camera suspends the adoption; possession and AdoptPlayers wait. */
	TEST_METHOD(ASuspendedPawnShowsItsOwnCameraUntilTheLastResume)
	{
		FPlayer Player;
		Player.Adoption.AdoptPlayers(nullptr);
		UObject* Sequence = NewObject<ULightCamsTestObject>();
		UObject* Other = NewObject<ULightCamsTestObject>();
		ASSERT_THAT(IsTrue(Player.Adoption.Suspend(&Player.Pawn, Sequence)));
		ASSERT_THAT(IsTrue(Player.Adoption.Suspend(&Player.Pawn, Other)));
		ASSERT_THAT(IsTrue(Player.Adoption.IsSuspended(&Player.Pawn)));
		ASSERT_THAT(IsTrue(Player.Original->IsActive()));
		ASSERT_THAT(IsNull(LightCamsOf(Player.Pawn)));
		Player.Frame();
		ASSERT_THAT(IsTrue(Player.Adoption.IsSuspended(&Player.Pawn)));
		ASSERT_THAT(IsTrue(Player.Original->IsActive()));
		ASSERT_THAT(IsTrue(Player.Adoption.Resume(&Player.Pawn, Sequence)));
		ASSERT_THAT(IsTrue(Player.Adoption.IsSuspended(&Player.Pawn)));
		ASSERT_THAT(IsFalse(Player.Adoption.Resume(&Player.Pawn, Sequence)));
		// The last suspender going away resumes it too.
		Other->MarkAsGarbage();
		Player.Frame();
		ASSERT_THAT(IsTrue(Player.Adoption.IsAdopted(&Player.Pawn)));
		ASSERT_THAT(IsFalse(Player.Original->IsActive()));
		ASSERT_THAT(IsNotNull(LightCamsOf(Player.Pawn)));
	}

	/** LCR-13: AdoptPlayers is the game instance's choice: the next world adopts its players too. */
	TEST_METHOD(AdoptingPlayersOutlivesTheWorld)
	{
		FActorTestSpawner First;
		First.InitializeGameSubsystems();
		UTestGameInstance* GameInstance = First.GetGameInstance();
		First.GetWorld().GetSubsystem<ULightCamsAdoptionSubsystem>()->AdoptPlayers(nullptr);
		FActorTestSpawner Next;
		Next.GetWorld().SetGameInstance(GameInstance);
		ULightCamsAdoptionSubsystem* NextAdoption = Next.GetWorld().GetSubsystem<ULightCamsAdoptionSubsystem>();
		ASSERT_THAT(IsTrue(NextAdoption->IsAdoptingPlayers()));
		NextAdoption->ReleaseAll();
		ASSERT_THAT(IsFalse(First.GetWorld().GetSubsystem<ULightCamsAdoptionSubsystem>()->IsAdoptingPlayers()));
		Next.GetWorld().SetGameInstance(nullptr);
	}

	/** LCR-13: an actor seamless travel carries into the next world keeps its adoption; release there restores it. */
	TEST_METHOD(AnActorThatTravelsKeepsItsAdoption)
	{
		FActorTestSpawner Next;
		Next.InitializeGameSubsystems();
		TOptional<FActorTestSpawner> Old;
		Old.Emplace();
		UWorld& OldWorld = Old->GetWorld();
		OldWorld.SetGameInstance(Next.GetGameInstance());
		// Spawned by the world, not the spawner: the spawner would destroy it with the old world.
		APawn* Pawn = OldWorld.SpawnActor<APawn>();
		ASSERT_THAT(IsNotNull(Pawn));
		UCameraComponent* Original = AddCamera(*Pawn);
		ULightCamsAdoptionSubsystem* OldAdoption = OldWorld.GetSubsystem<ULightCamsAdoptionSubsystem>();
		ASSERT_THAT(IsNotNull(OldAdoption->Adopt(Pawn, LightCamsTest::MakeRig(LightCamsTest::MakeMode(10.0f)))));
		// What seamless travel does with an actor it keeps, before the old world is cleaned up.
		Pawn->UnregisterAllComponents();
		Pawn->Rename(nullptr, Next.GetWorld().PersistentLevel);
		Pawn->RegisterAllComponents();
		Old.Reset();
		ULightCamsAdoptionSubsystem* NextAdoption = Next.GetWorld().GetSubsystem<ULightCamsAdoptionSubsystem>();
		NextAdoption->Tick(0.0f);
		ASSERT_THAT(IsTrue(NextAdoption->IsAdopted(Pawn)));
		ASSERT_THAT(IsNotNull(LightCamsOf(*Pawn)));
		ASSERT_THAT(IsFalse(Original->IsActive()));
		// The cameras report to the new world: one the game turns on is taken over there.
		ASSERT_THAT(IsTrue(NextAdoption->Release(Pawn)));
		ASSERT_THAT(IsTrue(Original->IsActive()));
		ASSERT_THAT(IsNull(LightCamsOf(*Pawn)));
		Pawn->Destroy();
	}
};

#endif
