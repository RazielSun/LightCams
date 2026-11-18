// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "Camera/CameraComponent.h"
#include "CQTest.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "LightCamsPresets.h"
#include "LightCamsStagePivot.h"
#include "LightCamsSolverCollision.h"
#include "Support/LightCamsStageFixture.h"
#include "Support/LightCamsTestHelpers.h"
#include "Support/LightCamsTestTypes.h"

namespace FLightCamsPresetsSpecPrivate
{
	/** One runtime frame of Rig on the fixture's character, without a world sweeper. */
	FLightCamsPose Evaluate(LightCamsTest::FStageFixture& Fixture, ULightCamsRigAsset* Rig)
	{
		FLightCamsRuntime Runtime;
		Runtime.SetRig(Rig);
		FLightCamsPose Pose;
		Runtime.Evaluate(Fixture.Context, nullptr, Pose);
		return Pose;
	}

	UCameraComponent* Camera(ACharacter& Character, const FVector& Location, const FRotator& Rotation)
	{
		UCameraComponent* Result = NewObject<UCameraComponent>(&Character);
		Character.AddInstanceComponent(Result);
		Result->RegisterComponent();
		Result->SetWorldLocationAndRotation(Location, Rotation);
		Result->FieldOfView = 70.0f;
		return Result;
	}
}

using namespace FLightCamsPresetsSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsPresetsSpec, "LightCams.Presets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(EveryPresetPassesAuthoringValidation)
	{
		ULightCamsModeAsset* Orbit = NewObject<ULightCamsModeAsset>();
		FLightCamsOrbitPreset OrbitPreset;
		OrbitPreset.Shoulder = 50.0f;
		OrbitPreset.LagSpeed = 8.0f;
		OrbitPreset.PitchDistance = { FVector2D(-60.0, 250.0), FVector2D(0.0, 400.0), FVector2D(60.0, 300.0) };
		OrbitPreset.LookAheadTime = 0.3f;
		OrbitPreset.SpeedFov = 6.0f;
		OrbitPreset.Recenter.bEnabled = true;
		OrbitPreset.PitchLook = { FVector2D(-60.0, -30.0), FVector2D(0.0, 0.0), FVector2D(60.0, 40.0) };
		LightCamsPresets::Orbit(*Orbit, OrbitPreset);
		ULightCamsModeAsset* Head = NewObject<ULightCamsModeAsset>();
		LightCamsPresets::Head(*Head, FLightCamsHeadPreset());
		ULightCamsModeAsset* Overhead = NewObject<ULightCamsModeAsset>();
		FLightCamsOverheadPreset OverheadPreset;
		OverheadPreset.OrthoWidth = 1500.0f;
		OverheadPreset.LagSpeed = 2.0f;
		OverheadPreset.LookAheadTime = 0.5f;
		LightCamsPresets::Overhead(*Overhead, OverheadPreset);
		for (ULightCamsModeAsset* Mode : { Orbit, Head, Overhead })
		{
			const FLightCamsValidationResult Result = Mode->ValidateAuthoring();
			ASSERT_THAT(IsTrue(Result.bValid, *Result.Reason));
		}
		ULightCamsRigAsset* Rig = NewObject<ULightCamsRigAsset>();
		Rig->DefaultMode = Orbit;
		LightCamsPresets::Collision(*Rig);
		ASSERT_THAT(IsTrue(LightCamsPresets::CollisionFeel(*Rig, 25.0f, 10.0f, 12.0f)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Rig->Solvers[0].Get<FLightCamsSolver_Collision>().SteerYawMax, 25.0f)));
		LightCamsPresets::Additives(*Rig);
		LightCamsPresets::Transition(*Rig, nullptr, Head, 0.2f);
		LightCamsPresets::Transition(*Rig, nullptr, Head, 0.4f);
		ASSERT_THAT(AreEqual(1, Rig->Transitions.Num()));
		ASSERT_THAT(IsTrue(Rig->ValidateAuthoring().bValid));
	}

	TEST_METHOD(OrbitPresetPutsTheCameraBehindAtTheAuthoredDistance)
	{
		LightCamsTest::FStageFixture Fixture;
		ULightCamsModeAsset* Mode = NewObject<ULightCamsModeAsset>();
		FLightCamsOrbitPreset Preset;
		Preset.bArmFromCapsuleCenter = false;
		LightCamsPresets::Orbit(*Mode, Preset);
		const FLightCamsPose Pose = Evaluate(Fixture, LightCamsTest::MakeRig(Mode));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(FVector::Dist(Pose.Location, Pose.Pivot), 400.0, 0.5)));
	}

	TEST_METHOD(MimicReproducesAThirdPersonCameraBehindTheTarget)
	{
		LightCamsTest::FStageFixture Fixture;
		const FVector Center = Fixture.Character.GetActorLocation();
		UCameraComponent* ThirdPerson = Camera(Fixture.Character, Center + FVector(-400.0, 30.0, 0.0), FRotator::ZeroRotator);
		ThirdPerson->bUsePawnControlRotation = true;
		ULightCamsRigAsset* Rig = LightCamsPresets::MimicCamera(Fixture.Character, *ThirdPerson, Fixture.Character);
		ASSERT_THAT(IsTrue(Rig->IsRuntimeValid()));
		ASSERT_THAT(AreEqual(1, Rig->Solvers.Num()));
		ASSERT_THAT(IsTrue(Rig->Solvers[0].GetScriptStruct() == FLightCamsSolver_Collision::StaticStruct()));
		const FLightCamsPose Pose = Evaluate(Fixture, Rig);
		ASSERT_THAT(IsTrue(Pose.Location.Equals(ThirdPerson->GetComponentLocation(), 0.5)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Pose.FOV, 70.0f)));
	}

	TEST_METHOD(MimicKeepsAFirstPersonCameraAtTheHead)
	{
		LightCamsTest::FStageFixture Fixture;
		FVector Eye;
		FRotator Ignored;
		Fixture.Character.GetActorEyesViewPoint(Eye, Ignored);
		UCameraComponent* Head = Camera(Fixture.Character, Eye + FVector(10.0, 0.0, 5.0), FRotator::ZeroRotator);
		Head->bUsePawnControlRotation = true;
		ULightCamsRigAsset* Rig = LightCamsPresets::MimicCamera(Fixture.Character, *Head, Fixture.Character);
		ASSERT_THAT(AreEqual(0, Rig->Solvers.Num()));
		const FLightCamsPose Pose = Evaluate(Fixture, Rig);
		ASSERT_THAT(IsTrue(Pose.Location.Equals(Head->GetComponentLocation(), 0.5)));
	}

	TEST_METHOD(MimicFollowsTheSocketOfTheComponentTheCameraHangsOn)
	{
		// The First Person template: the camera on the head of an arms mesh, not of the character's own mesh.
		LightCamsTest::FStageFixture Fixture;
		FVector Eye;
		FRotator Ignored;
		Fixture.Character.GetActorEyesViewPoint(Eye, Ignored);
		ULightCamsTestSocketComponent* Arms = NewObject<ULightCamsTestSocketComponent>(&Fixture.Character, TEXT("First Person Mesh"));
		Arms->TipOffset = FVector(10.0, 0.0, 5.0);
		Arms->SetupAttachment(Fixture.Character.GetRootComponent());
		Arms->SetRelativeLocation(Eye - Fixture.Character.GetActorLocation());
		Fixture.Character.AddInstanceComponent(Arms);
		Arms->RegisterComponent();
		UCameraComponent* Head = NewObject<UCameraComponent>(&Fixture.Character);
		Head->SetupAttachment(Arms, ULightCamsTestSocketComponent::Tip);
		Head->bUsePawnControlRotation = true;
		Fixture.Character.AddInstanceComponent(Head);
		Head->RegisterComponent();
		ULightCamsRigAsset* Rig = LightCamsPresets::MimicCamera(Fixture.Character, *Head, Fixture.Character);
		const FLightCamsStage_Pivot& Pivot = Rig->DefaultMode->Stages[0].Get<FLightCamsStage_Pivot>();
		ASSERT_THAT(IsTrue(Pivot.SocketName == ULightCamsTestSocketComponent::Tip));
		ASSERT_THAT(IsTrue(Pivot.SocketComponent == FName(TEXT("First Person Mesh"))));
		const FLightCamsPose Pose = Evaluate(Fixture, Rig);
		ASSERT_THAT(IsTrue(Pose.Location.Equals(Head->GetComponentLocation(), 0.5)));
	}

	/** The template camera sits off the socket in the socket's space: the mimic keeps it there while the bone turns. */
	TEST_METHOD(MimicKeepsTheCamerasPlaceOnTheSocketAsTheBoneTurns)
	{
		LightCamsTest::FStageFixture Fixture;
		FVector Eye;
		FRotator Ignored;
		Fixture.Character.GetActorEyesViewPoint(Eye, Ignored);
		ULightCamsTestSocketComponent* Arms = NewObject<ULightCamsTestSocketComponent>(&Fixture.Character, TEXT("First Person Mesh"));
		Arms->TipOffset = FVector(10.0, 0.0, 5.0);
		Arms->SetupAttachment(Fixture.Character.GetRootComponent());
		Arms->SetRelativeLocation(Eye - Fixture.Character.GetActorLocation());
		Fixture.Character.AddInstanceComponent(Arms);
		Arms->RegisterComponent();
		UCameraComponent* Head = NewObject<UCameraComponent>(&Fixture.Character);
		Head->SetupAttachment(Arms, ULightCamsTestSocketComponent::Tip);
		Head->SetRelativeLocation(FVector(-2.8, 5.9, 3.0));
		Head->bUsePawnControlRotation = true;
		Fixture.Character.AddInstanceComponent(Head);
		Head->RegisterComponent();
		ULightCamsRigAsset* Rig = LightCamsPresets::MimicCamera(Fixture.Character, *Head, Fixture.Character);
		ASSERT_THAT(IsTrue(Evaluate(Fixture, Rig).Location.Equals(Head->GetComponentLocation(), 0.1)));
		// The arms' head pitches with the aim offset: the camera on it moves with it.
		Arms->SetRelativeRotation(FRotator(35.0, 20.0, 0.0));
		const FLightCamsPose Turned = Evaluate(Fixture, Rig);
		ASSERT_THAT(IsTrue(Turned.Location.Equals(Head->GetComponentLocation(), 0.1),
			*FString::Printf(TEXT("the mimic is %.2f cm off the turned camera"), FVector::Dist(Turned.Location, Head->GetComponentLocation()))));
	}

	TEST_METHOD(MimicFixesAViewThatDoesNotFollowControlRotation)
	{
		LightCamsTest::FStageFixture Fixture;
		const FVector Center = Fixture.Character.GetActorLocation();
		const FRotator Overhead(-60.0, 0.0, 0.0);
		UCameraComponent* TopDown = Camera(Fixture.Character, Center - Overhead.Vector() * 800.0, Overhead);
		TopDown->ProjectionMode = ECameraProjectionMode::Orthographic;
		TopDown->OrthoWidth = 2048.0f;
		ULightCamsRigAsset* Rig = LightCamsPresets::MimicCamera(Fixture.Character, *TopDown, Fixture.Character);
		Fixture.Context.ControlRotation = FRotator(10.0, 90.0, 0.0);
		const FLightCamsPose Pose = Evaluate(Fixture, Rig);
		ASSERT_THAT(IsTrue(Pose.Rotation.Equals(Overhead, 0.01)));
		ASSERT_THAT(IsTrue(Pose.Location.Equals(TopDown->GetComponentLocation(), 0.5)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Pose.OrthoWidth, 2048.0f)));
	}

	TEST_METHOD(MimicTurnsWithTheActorWhenTheCameraInheritsItsRotation)
	{
		LightCamsTest::FStageFixture Fixture;
		Fixture.Character.SetActorRotation(FRotator(0.0, 30.0, 0.0));
		UCameraComponent* Chase = NewObject<UCameraComponent>(&Fixture.Character);
		Chase->SetupAttachment(Fixture.Character.GetRootComponent());
		Chase->SetRelativeLocationAndRotation(FVector(-300.0, 50.0, 200.0), FRotator(-35.0, 10.0, 0.0));
		Fixture.Character.AddInstanceComponent(Chase);
		Chase->RegisterComponent();
		ULightCamsRigAsset* Rig = LightCamsPresets::MimicCamera(Fixture.Character, *Chase, Fixture.Character);
		const FLightCamsStage_Pivot& Pivot = Rig->DefaultMode->Stages[0].Get<FLightCamsStage_Pivot>();
		ASSERT_THAT(IsTrue(Pivot.RotationSource == ELightCamsRotationSource::ActorYaw));
		Fixture.Character.SetActorRotation(FRotator(0.0, 120.0, 0.0));
		const FLightCamsPose Pose = Evaluate(Fixture, Rig);
		ASSERT_THAT(IsTrue(Pose.Rotation.Equals(Chase->GetComponentRotation(), 0.01)));
		ASSERT_THAT(IsTrue(Pose.Location.Equals(Chase->GetComponentLocation(), 0.5)));
	}

	TEST_METHOD(MimicKeepsAnAbsoluteSpringArmFixed)
	{
		LightCamsTest::FStageFixture Fixture;
		USpringArmComponent* Arm = NewObject<USpringArmComponent>(&Fixture.Character);
		Arm->SetupAttachment(Fixture.Character.GetRootComponent());
		Arm->SetUsingAbsoluteRotation(true);
		Arm->SetWorldRotation(FRotator(-60.0, 0.0, 0.0));
		Arm->bDoCollisionTest = false;
		Fixture.Character.AddInstanceComponent(Arm);
		Arm->RegisterComponent();
		UCameraComponent* TopDown = NewObject<UCameraComponent>(&Fixture.Character);
		TopDown->SetupAttachment(Arm, USpringArmComponent::SocketName);
		Fixture.Character.AddInstanceComponent(TopDown);
		TopDown->RegisterComponent();
		ULightCamsRigAsset* Rig = LightCamsPresets::MimicCamera(Fixture.Character, *TopDown, Fixture.Character);
		ASSERT_THAT(IsTrue(Rig->DefaultMode->Stages[0].Get<FLightCamsStage_Pivot>().RotationSource == ELightCamsRotationSource::Fixed));
	}
};

#endif
