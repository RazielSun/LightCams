// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

// Robustness: rotation source without a controller, non-finite poses, kicks over the pole,
// game pitch limits, one recenter per frame, the aim view point without kicks, the Lag preset's trail bound.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "Camera/PlayerCameraManager.h"
#include "CQTest.h"
#include "Components/ActorTestSpawner.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "SceneViewExtension.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "LightCamsStages.h"
#include "LightCamsPlayerCameraManager.h"
#include "LightCamsBuild.h"
#include "Support/LightCamsTestHelpers.h"
#include <limits>

namespace FLightCamsRobustnessSpecPrivate
{
	const FVector NaNVector(std::numeric_limits<double>::quiet_NaN());

	/** Pivot (control rotation), optionally lagged PivotDamping; the rig carries the shipped additives. */
	ULightCamsRigAsset* PivotRig(float LagSpeed = 0.0f)
	{
		ULightCamsModeAsset* Mode = NewObject<ULightCamsModeAsset>();
		Mode->Stages.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsStage_Pivot>());
		if (LagSpeed > 0.0f)
		{
			FLightCamsStage_PivotDamping Damping;
			Damping.bEnableLocationLag = true;
			Damping.LocationLagSpeed = LagSpeed;
			Mode->Stages.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsStage_PivotDamping>(Damping));
		}
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(Mode);
		LightCamsPresets::Additives(*Rig);
		return Rig;
	}

	/** A character nobody controls (a simulated proxy, a dead body) with a LightCams camera attached to it. */
	struct FUncontrolled
	{
		FActorTestSpawner Spawner;
		ACharacter& Character;
		ULightCamsTestComponent& Component;

		explicit FUncontrolled(float LagSpeed = 0.0f)
			: Character(Spawner.SpawnActor<ACharacter>())
			, Component(*NewObject<ULightCamsTestComponent>(&Character))
		{
			Character.SetActorRotation(FRotator(0.0, 40.0, 0.0));
			Component.SetupAttachment(Character.GetRootComponent());
			Character.AddInstanceComponent(&Component);
			Component.RegisterComponent();
			Component.StartPlay();
			Component.SetRig(PivotRig(LagSpeed));
		}

		~FUncontrolled()
		{
			if (Component.HasBegunPlay()) { Component.FinishPlay(); }
		}

		FMinimalViewInfo Evaluate()
		{
			FMinimalViewInfo View;
			Component.EvaluateView(1.0f / 60.0f, View);
			return View;
		}
	};

	double AngleBetween(const FRotator& A, const FRotator& B)
	{
		const FRotator Delta = (A - B).GetNormalized();
		return FMath::Max(FMath::Abs(Delta.Pitch), FMath::Abs(Delta.Yaw));
	}
}

using namespace FLightCamsRobustnessSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsRobustnessSpec, "LightCams.Robustness",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	/** Without a controller the view follows the pawn's aim, and kicks never feed back into it. */
	TEST_METHOD(AnUncontrolledPawnsViewFollowsItsAimAndKicksDoNotAccumulate)
	{
		FUncontrolled Fixture;
		for (int32 Frame = 0; Frame < 30; ++Frame)
		{
			Fixture.Component.AddViewKick(FRotator(3.0, 2.0, 0.0));
			Fixture.Evaluate();
		}
		FMinimalViewInfo View;
		for (int32 Frame = 0; Frame < 120; ++Frame) { View = Fixture.Evaluate(); }
		const double Drift = AngleBetween(View.Rotation, Fixture.Character.GetBaseAimRotation());
		ASSERT_THAT(IsTrue(Drift < 0.1, *FString::Printf(TEXT("the view drifted %.2f deg after the kicks"), Drift)));
		Fixture.Character.SetActorRotation(FRotator(0.0, 70.0, 0.0));
		View = Fixture.Evaluate();
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(View.Rotation.Yaw, 70.0, 0.1), TEXT("the view does not follow the pawn's aim")));
	}

	/** A rig on an actor that is no pawn reads the rotation it is given, else the one it started with. */
	TEST_METHOD(AnOwnerlessRigReadsItsExplicitRotationSource)
	{
		FActorTestSpawner Spawner;
		AActor& Rig = Spawner.SpawnActor<AActor>();
		ULightCamsTestComponent& Component = *NewObject<ULightCamsTestComponent>(&Rig);
		Rig.AddInstanceComponent(&Component);
		Component.RegisterComponent();
		Component.SetWorldRotation(FRotator(-10.0, 25.0, 0.0));
		Component.StartPlay();
		Component.SetRig(PivotRig());
		FMinimalViewInfo View;
		for (int32 Frame = 0; Frame < 20; ++Frame)
		{
			Component.AddViewKick(FRotator(2.0, 2.0, 0.0));
			Component.EvaluateView(1.0f / 60.0f, View);
		}
		for (int32 Frame = 0; Frame < 120; ++Frame) { Component.EvaluateView(1.0f / 60.0f, View); }
		ASSERT_THAT(IsTrue(AngleBetween(View.Rotation, FRotator(-10.0, 25.0, 0.0)) < 0.1, TEXT("the owner-less rig drifted with its kicks")));
		Component.SetControlRotation(FRotator(5.0, -30.0, 0.0));
		Component.EvaluateView(1.0f / 60.0f, View);
		ASSERT_THAT(IsTrue(AngleBetween(View.Rotation, FRotator(5.0, -30.0, 0.0)) < 0.01));
		Component.ClearControlRotation();
		Component.FinishPlay();
	}

	/** A target that reports a non-finite place for one frame is skipped with one warning; the lag is not poisoned. */
	TEST_METHOD(ATargetThatGoesNonFiniteOnceDoesNotFreezeTheCamera)
	{
		FActorTestSpawner Spawner;
		ALightCamsTestTarget& Target = Spawner.SpawnActor<ALightCamsTestTarget>();
		Target.EyePivot = FVector(0.0, 0.0, 100.0);
		FLightCamsRuntime Runtime;
		Runtime.SetRig(PivotRig(5.0f));
		FLightCamsContext Context = LightCamsTest::Context(1.0f / 60.0f);
		Context.Target = &Target;
		FLightCamsPose Pose;
		for (int32 Frame = 0; Frame < 5; ++Frame) { ASSERT_THAT(IsTrue(Runtime.Evaluate(Context, nullptr, Pose))); }
		TestRunner->AddExpectedMessage(TEXT("non-finite"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
		Target.EyePivot = NaNVector;
		Runtime.Evaluate(Context, nullptr, Pose);
		Runtime.Evaluate(Context, nullptr, Pose);
		Target.EyePivot = FVector(0.0, 0.0, 100.0);
		for (int32 Frame = 0; Frame < 3; ++Frame) { ASSERT_THAT(IsTrue(Runtime.Evaluate(Context, nullptr, Pose), TEXT("the camera stays frozen"))); }
		ASSERT_THAT(IsTrue(Pose.IsFinite() && Pose.Pivot.Equals(FVector(0.0, 0.0, 100.0), 1.0)));
	}

	/** A stage that emits a non-finite pose for a frame resets the state behind it; the next frame is whole again. */
	TEST_METHOD(ANonFinitePoseResetsTheStateInsteadOfFreezing)
	{
		ULightCamsModeAsset* Mode = LightCamsTest::MakeMode(10.0f);
		FLightCamsStage_PivotDamping Damping;
		Damping.bEnableLocationLag = true;
		Damping.LocationLagSpeed = 5.0f;
		Mode->Stages.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsStage_PivotDamping>(Damping));
		FLightCamsRuntime Runtime;
		Runtime.SetRig(LightCamsTest::MakeRig(Mode));
		const FLightCamsContext Context = LightCamsTest::Context(1.0f / 60.0f);
		FLightCamsPose Pose;
		for (int32 Frame = 0; Frame < 3; ++Frame) { ASSERT_THAT(IsTrue(Runtime.Evaluate(Context, nullptr, Pose))); }
		TestRunner->AddExpectedMessage(TEXT("non-finite"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
		FLightCamsTestStage::bEmitNaN = true;
		ASSERT_THAT(IsFalse(Runtime.Evaluate(Context, nullptr, Pose)));
		FLightCamsTestStage::bEmitNaN = false;
		ASSERT_THAT(IsTrue(Runtime.Evaluate(Context, nullptr, Pose), TEXT("the camera stays frozen")));
		ASSERT_THAT(IsTrue(Pose.IsFinite() && Pose.Pivot.Equals(FVector(10.0, 0.0, 0.0), 0.01)));
	}

	/** A pitch kick at the limit never tips the view over the pole. */
	TEST_METHOD(AKickAtThePitchLimitNeverTipsTheViewOverThePole)
	{
		FActorTestSpawner Spawner;
		ACharacter& Character = Spawner.SpawnActor<ACharacter>();
		FLightCamsRuntime Runtime;
		Runtime.SetRig(PivotRig());
		FLightCamsContext Context = LightCamsTest::Context(1.0f / 60.0f);
		Context.Target = &Character;
		Context.ControlRotation = FRotator(89.0, 0.0, 0.0);
		FLightCamsPose Pose;
		Runtime.Evaluate(Context, nullptr, Pose);
		Runtime.AddViewKick(FRotator(20.0, 0.0, 0.0));
		double MaxPitch = -90.0;
		for (int32 Frame = 0; Frame < 30; ++Frame)
		{
			Runtime.Evaluate(Context, nullptr, Pose);
			MaxPitch = FMath::Max(MaxPitch, FRotator::NormalizeAxis(Pose.Rotation.Pitch));
		}
		ASSERT_THAT(IsTrue(MaxPitch < 90.0, *FString::Printf(TEXT("the kicked view reached pitch %.1f"), MaxPitch)));
		FLightCamsPose Base;
		ASSERT_THAT(IsTrue(Runtime.TryGetBasePose(Base) && FMath::IsNearlyEqual(Base.Rotation.Pitch, 89.0, 0.01)));
	}

	/** A mode with wide limits never widens the limits the game set on its camera manager. */
	TEST_METHOD(TheGamesNarrowerPitchLimitsStay)
	{
		const uint64 SavedFrame = GFrameCounter;
		FActorTestSpawner Spawner;
		ACharacter& Pawn = Spawner.SpawnActor<ACharacter>();
		APlayerCameraManager& Manager = Spawner.SpawnActor<APlayerCameraManager>();
		Manager.ViewPitchMin = -70.0f;
		Manager.ViewPitchMax = 80.0f;
		Manager.AddNewCameraModifier(ULightCamsPitchModifier::StaticClass());
		Manager.ViewTarget.Target = &Pawn;
		ULightCamsTestComponent& Component = *NewObject<ULightCamsTestComponent>(&Pawn);
		Pawn.AddInstanceComponent(&Component);
		Component.RegisterComponent();
		Component.StartPlay();
		Component.SetRig(LightCamsTest::MakeRig(LightCamsTest::MakeMode(0.0f)));
		auto Process = [&Manager](double Pitch)
		{
			++GFrameCounter;
			FRotator View(Pitch, 0.0, 0.0);
			FRotator Delta = FRotator::ZeroRotator;
			Manager.ProcessViewRotation(1.0f / 60.0f, View, Delta);
			return FRotator::NormalizeAxis(View.Pitch);
		};
		const double Up = Process(85.0);
		const double Down = Process(-85.0);
		// The game narrows its limits later: they still win.
		Manager.ViewPitchMax = 60.0f;
		const double Later = Process(85.0);
		Component.FinishPlay();
		GFrameCounter = SavedFrame;
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Up, 80.0, 0.01), *FString::Printf(TEXT("pitch up clamped at %.1f, the game's limit is 80"), Up)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Down, -70.0, 0.01), *FString::Printf(TEXT("pitch down clamped at %.1f, the game's limit is -70"), Down)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Later, 60.0, 0.01), *FString::Printf(TEXT("the game's later limit 60 became %.1f"), Later)));
	}

	/** Two camera managers that process the same camera in one frame (a shared split-screen view) recenter it once. */
	TEST_METHOD(TwoManagersInOneFrameRecenterOnce)
	{
		const uint64 SavedFrame = GFrameCounter;
		FActorTestSpawner Spawner;
		ALightCamsTestTarget& Target = Spawner.SpawnActor<ALightCamsTestTarget>();
		Target.Velocity = FVector(0.0, 300.0, 0.0);
		ULightCamsTestComponent& Component = *NewObject<ULightCamsTestComponent>(&Target);
		Target.AddInstanceComponent(&Component);
		Component.RegisterComponent();
		Component.StartPlay();
		ULightCamsModeAsset* Mode = LightCamsTest::MakeMode(0.0f);
		Mode->Recenter.bEnabled = true;
		Mode->Recenter.Delay = 0.5f;
		Mode->Recenter.YawSpeed = 90.0f;
		Mode->Recenter.MinSpeed = 50.0f;
		Mode->MarkModified();
		Component.SetRig(LightCamsTest::MakeRig(Mode));
		FMinimalViewInfo View;
		Component.EvaluateView(0.0f, View);
		APlayerCameraManager* Managers[2];
		for (APlayerCameraManager*& Manager : Managers)
		{
			Manager = &Spawner.SpawnActor<APlayerCameraManager>();
			Manager->AddNewCameraModifier(ULightCamsPitchModifier::StaticClass());
			Manager->ViewTarget.Target = &Target;
		}
		double Turned = 0.0;
		for (int32 Frame = 0; Frame < 24; ++Frame)
		{
			++GFrameCounter;
			for (APlayerCameraManager* Manager : Managers)
			{
				FRotator Rotation = FRotator::ZeroRotator;
				FRotator Delta = FRotator::ZeroRotator;
				Manager->ProcessViewRotation(1.0f / 60.0f, Rotation, Delta);
				Turned += FMath::Abs(Rotation.Yaw);
			}
		}
		Component.FinishPlay();
		GFrameCounter = SavedFrame;
		// 0.4 s of a 0.5 s delay: nothing yet.
		ASSERT_THAT(IsTrue(FMath::IsNearlyZero(Turned), *FString::Printf(TEXT("recentered %.1f deg before the delay ran out"), Turned)));
	}

	/** The aim view point of a LightCams camera manager leaves out view kicks: they are presentation, not aim. */
	TEST_METHOD(TheManagersAimViewPointLeavesOutKicks)
	{
		FActorTestSpawner Spawner;
		ACharacter& Pawn = Spawner.SpawnActor<ACharacter>();
		ALightCamsTestManager& Manager = Spawner.SpawnActor<ALightCamsTestManager>();
		ULightCamsTestComponent& Component = *NewObject<ULightCamsTestComponent>(&Pawn);
		Pawn.AddInstanceComponent(&Component);
		Component.RegisterComponent();
		Component.StartPlay();
		Component.SetRig(PivotRig());
		Manager.Active = &Component;
		Manager.ViewTarget.Target = &Pawn;
		FMinimalViewInfo View;
		Component.EvaluateView(1.0f / 60.0f, View);
		Component.AddViewKick(FRotator(5.0, 0.0, 0.0));
		for (int32 Frame = 0; Frame < 3; ++Frame) { Component.EvaluateView(1.0f / 60.0f, View); }
		FLightCamsPose Base;
		ASSERT_THAT(IsTrue(Component.TryGetBasePose(Base)));
		ASSERT_THAT(IsTrue(AngleBetween(View.Rotation, Base.Rotation) > 1.0, TEXT("the kick did not show")));
		Manager.SetCameraCachePOV(View);
		FVector Location;
		FRotator Rotation;
		Manager.GetCameraViewPoint(Location, Rotation);
		Component.FinishPlay();
		ASSERT_THAT(IsTrue(AngleBetween(Rotation, Base.Rotation) < 0.01, *FString::Printf(TEXT("the aim carries the kick: %s vs %s"), *Rotation.ToString(), *Base.Rotation.ToString())));
	}

	/**
	 * Under the manager the picture carries the kicks its aim view point leaves out. ULocalPlayer::GetViewPoint renders
	 * the cached view with GetPlayerViewPoint's location and rotation, then lets the scene view extensions adjust them:
	 * this runs that same sequence (5.8 and 5.9 LocalPlayer.cpp) without a viewport.
	 */
	TEST_METHOD(ThePictureUnderTheManagerCarriesTheKicksItsAimLeavesOut)
	{
		FActorTestSpawner Spawner;
		ACharacter& Pawn = Spawner.SpawnActor<ACharacter>();
		ALightCamsTestManager& Manager = Spawner.SpawnActor<ALightCamsTestManager>();
		APlayerController& Controller = Spawner.SpawnActor<APlayerController>();
		Controller.PlayerCameraManager = &Manager;
		ULightCamsTestComponent& Component = *NewObject<ULightCamsTestComponent>(&Pawn);
		Pawn.AddInstanceComponent(&Component);
		Component.RegisterComponent();
		Component.StartPlay();
		Component.SetRig(PivotRig());
		Manager.Active = &Component;
		Manager.ViewTarget.Target = &Pawn;
		FMinimalViewInfo View;
		Component.EvaluateView(1.0f / 60.0f, View);
		Component.AddViewKick(FRotator(5.0, 0.0, 0.0));
		for (int32 Frame = 0; Frame < 3; ++Frame) { Component.EvaluateView(1.0f / 60.0f, View); }
		Manager.SetCameraCachePOV(View);
		FLightCamsPose Base;
		ASSERT_THAT(IsTrue(Component.TryGetBasePose(Base)));
		ASSERT_THAT(IsTrue(AngleBetween(View.Rotation, Base.Rotation) > 1.0, TEXT("the kick did not show")));

		FMinimalViewInfo Picture = Manager.GetCameraCacheView();
		Manager.GetCameraViewPoint(Picture.Location, Picture.Rotation);
		const FRotator Aim = Picture.Rotation;
		for (const FSceneViewExtensionRef& Extension : GEngine->ViewExtensions->GatherActiveExtensions(FSceneViewExtensionContext()))
		{
			Extension->SetupViewPoint(&Controller, Picture);
		}
		Component.FinishPlay();
		ASSERT_THAT(IsTrue(AngleBetween(Aim, Base.Rotation) < 0.01, TEXT("the aim carries the kick")));
		ASSERT_THAT(IsTrue(AngleBetween(Picture.Rotation, View.Rotation) < 0.01, *FString::Printf(TEXT("the picture lost the kick: %s vs %s"), *Picture.Rotation.ToString(), *View.Rotation.ToString())));
		ASSERT_THAT(IsTrue(Picture.Location.Equals(View.Location, 0.01)));
	}

	/** A target that jumps (a teleport), or a camera that made no view for a while (a cutscene), restarts the lag. */
	TEST_METHOD(ATeleportOrAGapInTheViewRestartsTheLag)
	{
		const uint64 SavedFrame = GFrameCounter;
		FUncontrolled Fixture(2.0f);
		auto Step = [&Fixture]
		{
			++GFrameCounter;
			Fixture.Evaluate();
			FLightCamsPose Base;
			Fixture.Component.TryGetBasePose(Base);
			return FVector::Dist(Base.Pivot, Fixture.Character.GetPawnViewLocation());
		};
		for (int32 Frame = 0; Frame < 10; ++Frame) { Step(); }
		Fixture.Character.SetActorLocation(Fixture.Character.GetActorLocation() + FVector(5000.0, 0.0, 0.0), false, nullptr, ETeleportType::TeleportPhysics);
		const double AfterTeleport = Step();
		// A short move while the camera was not viewed (30 frames without a view) also starts at the target.
		GFrameCounter += 30;
		Fixture.Character.SetActorLocation(Fixture.Character.GetActorLocation() + FVector(0.0, 300.0, 0.0), false, nullptr, ETeleportType::TeleportPhysics);
		const double AfterGap = Step();
		// An ordinary step still lags.
		Fixture.Character.SetActorLocation(Fixture.Character.GetActorLocation() + FVector(0.0, 50.0, 0.0));
		const double Walking = Step();
		GFrameCounter = SavedFrame;
		ASSERT_THAT(IsTrue(AfterTeleport < 1.0, *FString::Printf(TEXT("the pivot trails %.0f cm after a teleport"), AfterTeleport)));
		ASSERT_THAT(IsTrue(AfterGap < 1.0, *FString::Printf(TEXT("the pivot trails %.0f cm after a gap in the view"), AfterGap)));
		ASSERT_THAT(IsTrue(Walking > 1.0, TEXT("an ordinary step no longer lags")));
	}

	/** A fast target over a long frame (a car through a hitch) is not a teleport: the lag keeps going. */
	TEST_METHOD(AFastTargetThroughAHitchIsNotATeleport)
	{
		const uint64 SavedFrame = GFrameCounter;
		FUncontrolled Fixture(2.0f);
		// 60 m/s along X: one metre a frame at 60 Hz, twelve metres in a 200 ms hitch.
		Fixture.Character.GetCharacterMovement()->Velocity = FVector(6000.0, 0.0, 0.0);
		auto Step = [&Fixture](float DeltaTime)
		{
			++GFrameCounter;
			Fixture.Character.SetActorLocation(Fixture.Character.GetActorLocation() + FVector(6000.0 * DeltaTime, 0.0, 0.0));
			FMinimalViewInfo View;
			Fixture.Component.EvaluateView(DeltaTime, View);
			FLightCamsPose Base;
			Fixture.Component.TryGetBasePose(Base);
			return FVector::Dist(Base.Pivot, Fixture.Character.GetPawnViewLocation());
		};
		for (int32 Frame = 0; Frame < 10; ++Frame) { Step(1.0f / 60.0f); }
		const double AfterHitch = Step(0.2f);
		GFrameCounter = SavedFrame;
		ASSERT_THAT(IsTrue(AfterHitch > 1.0, *FString::Printf(TEXT("the lag restarted at the target (%.1f cm) as after a teleport"), AfterHitch)));
	}
	/** ResetCamera restarts the lag at the target on the next view, whatever the distance. */
	TEST_METHOD(ResetCameraRestartsTheLagAtTheTarget)
	{
		FUncontrolled Fixture(2.0f);
		for (int32 Frame = 0; Frame < 5; ++Frame) { Fixture.Evaluate(); }
		Fixture.Character.SetActorLocation(Fixture.Character.GetActorLocation() + FVector(0.0, 200.0, 0.0));
		Fixture.Evaluate();
		FLightCamsPose Base;
		ASSERT_THAT(IsTrue(Fixture.Component.TryGetBasePose(Base)));
		ASSERT_THAT(IsTrue(FVector::Dist(Base.Pivot, Fixture.Character.GetPawnViewLocation()) > 50.0, TEXT("the step did not lag")));
		Fixture.Component.ResetCamera();
		Fixture.Evaluate();
		ASSERT_THAT(IsTrue(Fixture.Component.TryGetBasePose(Base)));
		ASSERT_THAT(IsTrue(FVector::Dist(Base.Pivot, Fixture.Character.GetPawnViewLocation()) < 1.0, TEXT("the reset view still trails")));
	}

	/** The Lag presets bound the trail, so a fast or teleporting target never leaves the camera kilometres behind. */
	TEST_METHOD(TheLagPresetsBoundTheTrail)
	{
		ULightCamsModeAsset* Orbit = NewObject<ULightCamsModeAsset>();
		FLightCamsOrbitPreset OrbitPreset;
		OrbitPreset.LagSpeed = 8.0f;
		LightCamsPresets::Orbit(*Orbit, OrbitPreset);
		ULightCamsModeAsset* Overhead = NewObject<ULightCamsModeAsset>();
		FLightCamsOverheadPreset OverheadPreset;
		OverheadPreset.LagSpeed = 3.0f;
		LightCamsPresets::Overhead(*Overhead, OverheadPreset);
		for (const ULightCamsModeAsset* Mode : { Orbit, Overhead })
		{
			const FLightCamsStage_PivotDamping* Damping = nullptr;
			for (const TInstancedStruct<FLightCamsStage>& Stage : Mode->Stages)
			{
				Damping = Damping ? Damping : Stage.GetPtr<FLightCamsStage_PivotDamping>();
			}
			ASSERT_THAT(IsNotNull(Damping));
			ASSERT_THAT(IsTrue(Damping->MaxLagDistance > 0.0f && Damping->MaxLagDistance <= 1000.0f,
				*FString::Printf(TEXT("the preset's lag trail is bounded by %.0f cm"), Damping->MaxLagDistance)));
		}
	}
};

#endif
