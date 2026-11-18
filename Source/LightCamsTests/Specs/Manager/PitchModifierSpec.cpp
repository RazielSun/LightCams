// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "Camera/PlayerCameraManager.h"
#include "CQTest.h"
#include "Components/ActorTestSpawner.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "LightCamsPitchModifier.h"
#include "Support/LightCamsTestHelpers.h"

namespace FLightCamsPitchModifierSpecPrivate
{
	/** A plain engine camera manager (as in host templates or Lyra) with the modifier, and a pawn with a narrow mode. */
	struct FFixture
	{
		const uint64 SavedFrame = GFrameCounter;
		FActorTestSpawner Spawner;
		APawn& Pawn;
		APlayerCameraManager& Manager;
		ULightCamsTestComponent& Component;

		FFixture()
			: Pawn(Spawner.SpawnActor<APawn>())
			, Manager(Spawner.SpawnActor<APlayerCameraManager>())
			, Component(*NewObject<ULightCamsTestComponent>(&Pawn))
		{
			GFrameCounter = 5000;
			Manager.ViewPitchMin = -70.0f;
			Manager.ViewPitchMax = 80.0f;
			Manager.AddNewCameraModifier(ULightCamsPitchModifier::StaticClass());
			Manager.ViewTarget.Target = &Pawn;
			Pawn.AddInstanceComponent(&Component);
			Component.RegisterComponent();
			Component.StartPlay();
			ULightCamsModeAsset* Narrow = LightCamsTest::MakeMode(0.0f);
			Narrow->PitchMin = -30.0f;
			Narrow->PitchMax = 40.0f;
			Component.SetRig(LightCamsTest::MakeRig(Narrow));
			FMinimalViewInfo View;
			Component.EvaluateView(0.0f, View);
		}

		~FFixture()
		{
			if (Component.HasBegunPlay()) { Component.FinishPlay(); }
			GFrameCounter = SavedFrame;
		}

		float Process(float Pitch)
		{
			++GFrameCounter;
			FRotator View(Pitch, 0.0, 0.0);
			FRotator Delta = FRotator::ZeroRotator;
			Manager.ProcessViewRotation(1.0f / 60.0f, View, Delta);
			return View.Pitch;
		}
	};

	/** A pawn a player controller possesses, with the controller's own engine camera manager and a LightCams component. */
	struct FPossessed
	{
		FActorTestSpawner Spawner;
		APawn& Pawn;
		APlayerController& Controller;
		ULightCamsTestComponent& Component;

		FPossessed()
			: Pawn(Spawner.SpawnActor<APawn>())
			, Controller(Spawner.SpawnActor<APlayerController>())
			, Component(AddComponent())
		{
			Controller.Possess(&Pawn);
		}

		~FPossessed()
		{
			TInlineComponentArray<ULightCamsTestComponent*> Components(&Pawn);
			for (ULightCamsTestComponent* Each : Components)
			{
				if (Each->HasBegunPlay()) { Each->FinishPlay(); }
			}
		}

		ULightCamsTestComponent& AddComponent()
		{
			ULightCamsTestComponent* Added = NewObject<ULightCamsTestComponent>(&Pawn);
			Pawn.AddInstanceComponent(Added);
			Added->RegisterComponent();
			Added->StartPlay();
			Added->SetRig(LightCamsTest::MakeRig(LightCamsTest::MakeMode(0.0f)));
			return *Added;
		}

		void Evaluate()
		{
			FMinimalViewInfo View;
			Component.EvaluateView(0.0f, View);
		}
	};
}

using namespace FLightCamsPitchModifierSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsPitchModifierSpec, "LightCams.Manager.PitchModifier",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(AnyCameraManagerClampsToTheModeLimits)
	{
		FFixture Fixture;
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Process(75.0f), 40.0f, 0.01f)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(FRotator::NormalizeAxis(Fixture.Process(-60.0f)), -30.0f, 0.01f)));
	}

	TEST_METHOD(InactiveComponentRestoresTheManagerLimits)
	{
		FFixture Fixture;
		Fixture.Process(0.0f);
		Fixture.Component.Deactivate();
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Process(75.0f), 75.0f, 0.01f)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Process(85.0f), 80.0f, 0.01f)));
	}

	TEST_METHOD(TheModifierAComponentAddedLeavesWithTheLastComponent)
	{
		FPossessed First;
		APlayerCameraManager* Manager = First.Controller.PlayerCameraManager;
		ASSERT_THAT(IsNotNull(Manager));
		const float OriginalMax = Manager->ViewPitchMax;
		First.Evaluate();
		ASSERT_THAT(IsNotNull(Manager->FindCameraModifierByClass(ULightCamsPitchModifier::StaticClass())));
		// A second component driving the same manager keeps the modifier alive when the first one ends.
		ULightCamsTestComponent& Second = First.AddComponent();
		FMinimalViewInfo View;
		Second.EvaluateView(0.0f, View);
		First.Component.FinishPlay();
		ASSERT_THAT(IsNotNull(Manager->FindCameraModifierByClass(ULightCamsPitchModifier::StaticClass())));
		// The modifier writes the mode's limits while LightCams makes the view; removing it puts the manager's back.
		First.Controller.SetViewTarget(&First.Pawn);
		FRotator ViewRotation = FRotator::ZeroRotator;
		FRotator Delta = FRotator::ZeroRotator;
		Manager->ProcessViewRotation(1.0f / 60.0f, ViewRotation, Delta);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Manager->ViewPitchMax, FMath::Min(89.0f, OriginalMax))));
		Second.FinishPlay();
		ASSERT_THAT(IsNull(Manager->FindCameraModifierByClass(ULightCamsPitchModifier::StaticClass())));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Manager->ViewPitchMax, OriginalMax)));
	}

	/** LCR-2: while the view target has no LightCams (a vehicle), the game's own limits work and later bound the mode. */
	TEST_METHOD(LimitsTheGameSetsWithoutLightCamsAreKept)
	{
		FFixture Fixture;
		Fixture.Process(0.0f);
		AActor& Vehicle = Fixture.Spawner.SpawnActor<AActor>();
		Fixture.Manager.ViewTarget.Target = &Vehicle;
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Process(75.0f), 75.0f, 0.01f)));
		// The vehicle's code sets its own limits.
		Fixture.Manager.ViewPitchMax = 20.0f;
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Process(75.0f), 20.0f, 0.01f)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Manager.ViewPitchMax, 20.0f)));
		// Back on the pawn the mode narrows the game's new limits, never widens them.
		Fixture.Manager.ViewTarget.Target = &Fixture.Pawn;
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Process(75.0f), 20.0f, 0.01f)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(FRotator::NormalizeAxis(Fixture.Process(-60.0f)), -30.0f, 0.01f)));
	}

	TEST_METHOD(AModifierTheHostInstalledStays)
	{
		FPossessed Possessed;
		APlayerCameraManager* Manager = Possessed.Controller.PlayerCameraManager;
		Manager->AddNewCameraModifier(ULightCamsPitchModifier::StaticClass());
		Possessed.Evaluate();
		Possessed.Component.FinishPlay();
		ASSERT_THAT(IsNotNull(Manager->FindCameraModifierByClass(ULightCamsPitchModifier::StaticClass())));
	}
};

#endif
