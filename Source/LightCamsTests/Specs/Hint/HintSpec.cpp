// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "Components/ActorTestSpawner.h"
#include "Components/BoxComponent.h"
#include "GameFramework/Character.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "LightCamsHint.h"
#include "LightCamsStageLookAt.h"
#include "Support/LightCamsTestHelpers.h"

namespace FLightCamsHintSpecPrivate
{
	constexpr float Step = 0.1f;

	/** A character with a LightCams camera, and a 200 cm box hint at the origin. Nothing ticks by itself. */
	struct FFixture
	{
		FActorTestSpawner Spawner;
		ACharacter& Character;
		ULightCamsTestComponent& Component;
		ALightCamsHint& Hint;
		ULightCamsHintSubsystem& Hints;
		ULightCamsModeAsset* Default = LightCamsTest::MakeMode(0.0f);
		ULightCamsModeAsset* Hinted = LightCamsTest::MakeMode(10.0f);

		FFixture()
			: Character(Spawner.SpawnActor<ACharacter>())
			, Component(*NewObject<ULightCamsTestComponent>(&Character))
			, Hint(Spawner.SpawnActor<ALightCamsHint>())
			, Hints(*Spawner.GetWorld().GetSubsystem<ULightCamsHintSubsystem>())
		{
			Character.AddInstanceComponent(&Component);
			Component.RegisterComponent();
			Component.StartPlay();
			Component.SetRig(LightCamsTest::MakeRig(Default));
			Hint.SetActorLocation(FVector::ZeroVector);
			Hint.GetArea()->SetBoxExtent(FVector(200.0));
			Hint.Mode = Hinted;
			Hint.Priority = 3;
			Hint.ExitDelay = 0.25f;
			Hints.Register(&Hint);
			MoveTo(FVector(1000.0, 0.0, 0.0));
		}

		~FFixture()
		{
			Hints.Unregister(&Hint);
			if (Component.HasBegunPlay()) { Component.FinishPlay(); }
		}

		void MoveTo(const FVector& Location) { Character.SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics); }
		void Update(float DeltaTime = Step) { Hints.UpdateCamera(Component, DeltaTime); }
		ULightCamsModeAsset* Requested() { return Component.GetRequestedModeDiagnostic(); }

		/** A camera placed in the level by its anchor (LookAt after the pivot), as a hint's Fixed mode. */
		ULightCamsModeAsset* PlacedMode()
		{
			ULightCamsModeAsset* Mode = LightCamsTest::MakeMode(10.0f);
			Mode->Stages.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsStage_LookAt>());
			Mode->bSolvers = false;
			return Mode;
		}

		/** One camera step; the view location. */
		FVector View(float DeltaTime = Step)
		{
			FMinimalViewInfo Out;
			Component.EvaluateView(DeltaTime, Out);
			return Out.Location;
		}

		float Param(FGameplayTag Tag)
		{
			FLightCamsSnapshot Snapshot;
			Component.GetSnapshot(Snapshot);
			const TPair<FGameplayTag, float>* Found = Snapshot.Params.FindByPredicate([Tag](const TPair<FGameplayTag, float>& Pair) { return Pair.Key == Tag; });
			return Found ? Found->Value : -1.0f;
		}
	};
}

using namespace FLightCamsHintSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsHintSpec, "LightCams.Hint",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(DepthIsPositiveInsideAndNegativeOutside)
	{
		FFixture Fixture;
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Hint.GetDepth(FVector(150.0, 0.0, 0.0)), 50.0f, 0.01f)));
		ASSERT_THAT(IsTrue(Fixture.Hint.GetDepth(FVector(0.0, 250.0, 0.0)) < 0.0f));
		Fixture.Hint.SetActorRotation(FRotator(0.0, 45.0, 0.0));
		ASSERT_THAT(IsTrue(Fixture.Hint.GetDepth(FVector(250.0, 0.0, 0.0)) > 0.0f));
	}

	TEST_METHOD(EnteringRequestsTheModeAndLeavingClearsItAfterTheExitDelay)
	{
		FFixture Fixture;
		Fixture.Update();
		ASSERT_THAT(IsTrue(Fixture.Requested() == nullptr));
		Fixture.MoveTo(FVector(50.0, 0.0, 0.0));
		Fixture.Update();
		ASSERT_THAT(IsTrue(Fixture.Requested() == Fixture.Hinted));
		ASSERT_THAT(IsTrue(Fixture.Hints.IsApplied(&Fixture.Hint, &Fixture.Component)));
		Fixture.MoveTo(FVector(1000.0, 0.0, 0.0));
		Fixture.Update();
		Fixture.Update();
		ASSERT_THAT(IsTrue(Fixture.Requested() == Fixture.Hinted));
		Fixture.Update();
		ASSERT_THAT(IsTrue(Fixture.Requested() == nullptr));
		ASSERT_THAT(IsFalse(Fixture.Hints.IsApplied(&Fixture.Hint, &Fixture.Component)));
	}

	TEST_METHOD(ABriefVisitShorterThanTheEnterDelayChangesNothing)
	{
		FFixture Fixture;
		Fixture.Hint.EnterDelay = 0.25f;
		Fixture.MoveTo(FVector::ZeroVector);
		Fixture.Update();
		Fixture.Update();
		ASSERT_THAT(IsTrue(Fixture.Requested() == nullptr));
		Fixture.MoveTo(FVector(1000.0, 0.0, 0.0));
		Fixture.Update();
		Fixture.MoveTo(FVector::ZeroVector);
		Fixture.Update();
		Fixture.Update();
		ASSERT_THAT(IsTrue(Fixture.Requested() == nullptr));
		Fixture.Update();
		ASSERT_THAT(IsTrue(Fixture.Requested() == Fixture.Hinted));
	}

	TEST_METHOD(ParamsBlendByDepthFromTheOutsideValueAndLeaveNothingBehind)
	{
		FFixture Fixture;
		Fixture.Hint.Mode = nullptr;
		Fixture.Hint.ExitDelay = 0.0f;
		Fixture.Hint.BlendDistance = 100.0f;
		FLightCamsHintParam& Zoom = Fixture.Hint.Params.AddDefaulted_GetRef();
		Zoom.Name = TAG_LightCams_Param_Zoom;
		Zoom.Value = 2.0f;
		Zoom.OutsideValue = 1.0f;
		Fixture.MoveTo(FVector(150.0, 0.0, 0.0));
		Fixture.Update();
		ASSERT_THAT(IsTrue(Fixture.Requested() == nullptr));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Param(TAG_LightCams_Param_Zoom), 1.5f, 0.01f)));
		Fixture.MoveTo(FVector::ZeroVector);
		Fixture.Update();
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Param(TAG_LightCams_Param_Zoom), 2.0f, 0.01f)));
		Fixture.MoveTo(FVector(1000.0, 0.0, 0.0));
		Fixture.Update();
		// Gameplay never set it, so once the hint lets go stages read their own default again.
		ASSERT_THAT(IsTrue(Fixture.Param(TAG_LightCams_Param_Zoom) == -1.0f));
	}

	TEST_METHOD(ParamsMixFromGameplaysValueAndGiveItBack)
	{
		FFixture Fixture;
		Fixture.Hint.Mode = nullptr;
		Fixture.Hint.ExitDelay = 0.0f;
		Fixture.Hint.BlendDistance = 100.0f;
		FLightCamsHintParam& Zoom = Fixture.Hint.Params.AddDefaulted_GetRef();
		Zoom.Name = TAG_LightCams_Param_Zoom;
		Zoom.Value = 2.0f;
		Zoom.OutsideValue = 1.0f;
		Fixture.Component.SetParam(TAG_LightCams_Param_Zoom, 1.5f);
		Fixture.MoveTo(FVector(150.0, 0.0, 0.0));
		Fixture.Update();
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Param(TAG_LightCams_Param_Zoom), 1.75f, 0.01f)));
		// Gameplay changes its value inside the zone: the hint mixes over the new one.
		Fixture.Component.SetParam(TAG_LightCams_Param_Zoom, 3.0f);
		Fixture.Update();
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Param(TAG_LightCams_Param_Zoom), 2.5f, 0.01f)));
		Fixture.MoveTo(FVector(1000.0, 0.0, 0.0));
		Fixture.Update();
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Param(TAG_LightCams_Param_Zoom), 3.0f, 0.01f)));
	}

	TEST_METHOD(UnregisteringLetsGoAndTheGameplayRequestAboveWins)
	{
		FFixture Fixture;
		Fixture.MoveTo(FVector::ZeroVector);
		Fixture.Update();
		ULightCamsModeAsset* Gameplay = LightCamsTest::MakeMode(20.0f);
		UObject* Requester = NewObject<ULightCamsTestObject>(&Fixture.Character);
		Fixture.Component.RequestMode(Requester, Gameplay, 10);
		ASSERT_THAT(IsTrue(Fixture.Requested() == Gameplay));
		Fixture.Component.ClearRequest(Requester);
		ASSERT_THAT(IsTrue(Fixture.Requested() == Fixture.Hinted));
		Fixture.Hints.Unregister(&Fixture.Hint);
		ASSERT_THAT(IsTrue(Fixture.Requested() == nullptr));
		ASSERT_THAT(AreEqual(0, Fixture.Hints.NumHints()));
	}

	TEST_METHOD(AnAnchoringHintLendsItsCameraPointWhileItsModeIsLive)
	{
		FFixture Fixture;
		Fixture.Hint.Mode = Fixture.PlacedMode();
		Fixture.Hint.bAnchorCamera = true;
		Fixture.Hint.ExitDelay = 0.0f;
		Fixture.MoveTo(FVector::ZeroVector);
		Fixture.Update();
		ASSERT_THAT(IsTrue(Fixture.View().Equals(Fixture.Hint.GetCameraPoint()->GetComponentLocation(), 0.01)));
		ASSERT_THAT(IsTrue(Fixture.Component.GetAnchor() == Fixture.Hint.GetCameraPoint()));
		Fixture.MoveTo(FVector(600.0, 0.0, 0.0));
		Fixture.Update();
		Fixture.View();
		ASSERT_THAT(IsNull(Fixture.Component.GetAnchor()));
	}

	TEST_METHOD(AHintWithoutAModeLendsItsPointToTheComponent)
	{
		FFixture Fixture;
		Fixture.Hint.Mode = nullptr;
		Fixture.Hint.bAnchorCamera = true;
		Fixture.Hint.ExitDelay = 0.0f;
		Fixture.MoveTo(FVector::ZeroVector);
		Fixture.Update();
		ASSERT_THAT(IsTrue(Fixture.Component.GetAnchor() == Fixture.Hint.GetCameraPoint()));
		Fixture.MoveTo(FVector(600.0, 0.0, 0.0));
		Fixture.Update();
		ASSERT_THAT(IsNull(Fixture.Component.GetAnchor()));
	}

	/** LCR-1: leaving the hint, the placed camera blends out from its camera point, not from the character's head. */
	TEST_METHOD(LeavingBlendsOutFromTheCameraPoint)
	{
		FFixture Fixture;
		Fixture.Default->BlendIn = 1.0f;
		Fixture.Hint.Mode = Fixture.PlacedMode();
		Fixture.Hint.bAnchorCamera = true;
		Fixture.Hint.ExitDelay = 0.0f;
		const FVector Point = Fixture.Hint.GetCameraPoint()->GetComponentLocation();
		Fixture.MoveTo(FVector::ZeroVector);
		Fixture.Update();
		ASSERT_THAT(IsTrue(Fixture.View().Equals(Point, 0.01)));
		Fixture.MoveTo(FVector(600.0, 0.0, 0.0));
		Fixture.Update();
		const FVector Blended = Fixture.View(0.25f);
		ASSERT_THAT(IsTrue(Blended.Equals(FMath::Lerp(Point, FVector::ZeroVector, 0.25), 0.5),
			*FString::Printf(TEXT("a quarter into the blend out the view is at %s"), *Blended.ToString())));
	}

	/** LCR-1: MinActiveTime keeps the placed camera where the hint put it after the target left. */
	TEST_METHOD(AHeldPlacedModeStaysAtTheCameraPoint)
	{
		FFixture Fixture;
		Fixture.Hint.Mode = Fixture.PlacedMode();
		Fixture.Hint.Mode->MinActiveTime = 1.0f;
		Fixture.Hint.bAnchorCamera = true;
		Fixture.Hint.ExitDelay = 0.0f;
		const FVector Point = Fixture.Hint.GetCameraPoint()->GetComponentLocation();
		Fixture.MoveTo(FVector::ZeroVector);
		Fixture.Update();
		Fixture.View();
		Fixture.MoveTo(FVector(600.0, 0.0, 0.0));
		Fixture.Update();
		ASSERT_THAT(IsTrue(Fixture.Requested() == nullptr));
		ASSERT_THAT(IsTrue(Fixture.View().Equals(Point, 0.01)));
		ASSERT_THAT(IsTrue(Fixture.Component.GetTopMode() == Fixture.Hint.Mode));
		// The hold runs out: the default mode takes over.
		Fixture.View(1.0f);
		ASSERT_THAT(IsTrue(Fixture.View().Equals(FVector::ZeroVector, 0.01)));
	}

	/** LCR-1: leaving the inner of two anchoring hints leaves the outer one's camera at its own point. */
	TEST_METHOD(OverlappingAnchoringHintsKeepTheirOwnPoints)
	{
		FFixture Fixture;
		Fixture.Hint.Mode = Fixture.PlacedMode();
		Fixture.Hint.bAnchorCamera = true;
		Fixture.Hint.ExitDelay = 0.0f;
		ALightCamsHint& Inner = Fixture.Spawner.SpawnActor<ALightCamsHint>();
		Inner.SetActorLocation(FVector::ZeroVector);
		Inner.GetArea()->SetBoxExtent(FVector(50.0));
		Inner.GetCameraPoint()->SetRelativeLocation(FVector(300.0, 0.0, 250.0));
		Inner.Mode = Fixture.PlacedMode();
		Inner.Priority = Fixture.Hint.Priority + 1;
		Inner.bAnchorCamera = true;
		Inner.ExitDelay = 0.0f;
		Fixture.Hints.Register(&Inner);
		Fixture.MoveTo(FVector::ZeroVector);
		Fixture.Update();
		ASSERT_THAT(IsTrue(Fixture.View().Equals(Inner.GetCameraPoint()->GetComponentLocation(), 0.01)));
		Fixture.MoveTo(FVector(150.0, 0.0, 0.0));
		Fixture.Update();
		const FVector Outer = Fixture.View();
		Fixture.Hints.Unregister(&Inner);
		ASSERT_THAT(IsTrue(Outer.Equals(Fixture.Hint.GetCameraPoint()->GetComponentLocation(), 0.01),
			*FString::Printf(TEXT("the outer hint's camera is at %s"), *Outer.ToString())));
	}
	TEST_METHOD(AHintWithAttentionTurnsThePlayerOnEntering)
	{
		FFixture Fixture;
		Fixture.Hint.Attention = &Fixture.Hint;
		Fixture.MoveTo(FVector::ZeroVector);
		ASSERT_THAT(IsFalse(Fixture.Component.HasAttention()));
		Fixture.Update();
		ASSERT_THAT(IsTrue(Fixture.Component.HasAttention()));
	}

	TEST_METHOD(TickFollowsTheLocalPlayersCamera)
	{
		FFixture Fixture;
		APlayerController& Controller = Fixture.Spawner.SpawnActor<APlayerController>();
		// Without a net driver the engine calls a controller local only when a local player owns it.
		Controller.Player = NewObject<ULocalPlayer>(GEngine);
		Controller.Possess(&Fixture.Character);
		Controller.SetViewTarget(&Fixture.Character);
		Fixture.MoveTo(FVector::ZeroVector);
		Fixture.Hints.Tick(Step);
		ASSERT_THAT(IsTrue(Fixture.Requested() == Fixture.Hinted));
		// A camera no local player looks through lets go at once.
		Controller.UnPossess();
		Controller.SetViewTarget(&Fixture.Hint);
		Fixture.Hints.Tick(Step);
		ASSERT_THAT(IsTrue(Fixture.Requested() == nullptr));
		Controller.Player = nullptr;
	}
};

#endif
