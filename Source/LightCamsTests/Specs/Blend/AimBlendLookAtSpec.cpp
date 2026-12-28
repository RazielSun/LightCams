// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "Components/ActorTestSpawner.h"
#include "Components/SceneComponent.h"
#include "LightCamsBuild.h"
#include "LightCamsStages.h"
#include "Support/LightCamsStageFixture.h"
#include "Support/LightCamsTestHelpers.h"

namespace FLightCamsAimBlendSpecPrivate
{
	FLightCamsPose Pose(const FVector& Location, const FRotator& Rotation)
	{
		FLightCamsPose Result;
		Result.Location = Location;
		Result.Rotation = Rotation;
		return Result;
	}

	/** Distance from Point to the line through the pose's screen centre. */
	double OffCentre(const FLightCamsPose& View, const FVector& Point)
	{
		return FMath::PointDistToLine(Point, View.Rotation.Vector(), View.Location);
	}
}

using namespace FLightCamsAimBlendSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsAimBlendSpec, "LightCams.Blend.AimBlend",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(AimPointBlendKeepsTheCentreOnTheStraightPathBetweenAimPoints)
	{
		const FLightCamsPose Follow = Pose(FVector(-400.0, 0.0, 100.0), FRotator(-10.0, 0.0, 0.0));
		const FLightCamsPose Aim = Pose(FVector(-150.0, 60.0, 70.0), FRotator(0.0, 5.0, 0.0));
		const float Distance = 2000.0f;
		const FVector AimA = Follow.Location + Follow.Rotation.Vector() * Distance;
		const FVector AimB = Aim.Location + Aim.Rotation.Vector() * Distance;
		for (const float Alpha : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
		{
			const FLightCamsPose Blended = FLightCamsPose::BlendAimPoint(Follow, Aim, Alpha, Distance);
			ASSERT_THAT(IsTrue(OffCentre(Blended, FMath::Lerp(AimA, AimB, Alpha)) < 0.01));
		}
		ASSERT_THAT(IsTrue(FLightCamsPose::BlendAimPoint(Follow, Aim, 0.0f, Distance).Rotation.Equals(Follow.Rotation, 0.001)));
		ASSERT_THAT(IsTrue(FLightCamsPose::BlendAimPoint(Follow, Aim, 1.0f, Distance).Rotation.Equals(Aim.Rotation, 0.001)));
	}

	TEST_METHOD(ATransitionChoosesItsBlendSpace)
	{
		FLightCamsRuntime Runtime;
		ULightCamsModeAsset* Base = LightCamsTest::MakeMode(0.0f);
		ULightCamsModeAsset* Other = LightCamsTest::MakeMode(10.0f, 1.0f);
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(Base, { Other });
		LightCamsPresets::Transition(*Rig, nullptr, Other, 1.0f, ELightCamsBlendFunction::Linear, ELightCamsBlendSpace::AimPoint);
		Runtime.SetRig(Rig);
		FLightCamsPose Out;
		Runtime.Evaluate(LightCamsTest::Context(0.1f), nullptr, Out);
		Runtime.GetResolver().Request(NewObject<ULightCamsTestObject>(), Other, 1);
		Runtime.Evaluate(LightCamsTest::Context(0.1f), nullptr, Out);
		ASSERT_THAT(IsTrue(Runtime.GetLive().Last().Space == ELightCamsBlendSpace::AimPoint));
	}
};

TEST_CLASS_WITH_FLAGS(FLightCamsLookAtSpec, "LightCams.Blend.LookAt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(TheCameraStandsAtTheAnchorAndLooksAtThePivot)
	{
		FActorTestSpawner Spawner;
		AActor& Marker = Spawner.SpawnActor<AActor>();
		USceneComponent* Anchor = NewObject<USceneComponent>(&Marker);
		Marker.SetRootComponent(Anchor);
		Anchor->RegisterComponent();
		Anchor->SetWorldLocationAndRotation(FVector(500.0, 500.0, 300.0), FRotator(-30.0, 0.0, 0.0));
		FLightCamsContext Context;
		Context.Anchor = Anchor;
		FLightCamsStage_LookAt LookAt;
		LookAt.LookOffset = FVector(0.0, 0.0, 50.0);
		FLightCamsPose Out;
		Out.Pivot = FVector(0.0, 0.0, 100.0);
		LookAt.Evaluate(Context, nullptr, Out);
		ASSERT_THAT(IsTrue(Out.Location.Equals(FVector(500.0, 500.0, 300.0), 0.01)));
		ASSERT_THAT(IsTrue(Out.Rotation.Vector().Equals((FVector(0.0, 0.0, 150.0) - Out.Location).GetSafeNormal(), 0.001)));
		LookAt.FollowWeight = 0.0f;
		LookAt.Evaluate(Context, nullptr, Out);
		ASSERT_THAT(IsTrue(Out.Rotation.Equals(FRotator(-30.0, 0.0, 0.0), 0.01)));
	}

	TEST_METHOD(WithoutAnAnchorThePoseStaysAndOneWarningIsLogged)
	{
		TestRunner->AddExpectedMessage(TEXT("has no anchor"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
		FLightCamsStage_LookAt LookAt;
		FLightCamsLookAtState State;
		FLightCamsPose Out = Pose(FVector(1.0, 2.0, 3.0), FRotator(10.0, 20.0, 0.0));
		LookAt.Evaluate(FLightCamsContext(), &State, Out);
		LookAt.Evaluate(FLightCamsContext(), &State, Out);
		ASSERT_THAT(IsTrue(Out.Location.Equals(FVector(1.0, 2.0, 3.0)) && Out.Rotation.Equals(FRotator(10.0, 20.0, 0.0))));
	}

	TEST_METHOD(ModesWithoutSolversTakeTheirShareBackUnsolved)
	{
		FLightCamsRuntime Runtime;
		ULightCamsModeAsset* Solved = LightCamsTest::MakeMode(0.0f);
		ULightCamsModeAsset* Placed = LightCamsTest::MakeMode(0.0f, 1.0f);
		Placed->bSolvers = false;
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(Solved, { Placed });
		FLightCamsTestSolver Solver;
		Solver.Y = 100.0f;
		Rig->Solvers.Add(TInstancedStruct<FLightCamsSolver>::Make<FLightCamsTestSolver>(Solver));
		Runtime.SetRig(Rig);
		FLightCamsPose Out;
		Runtime.Evaluate(LightCamsTest::Context(0.1f), nullptr, Out);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Out.Location.Y, 100.0, 0.01)));
		Runtime.GetResolver().Request(NewObject<ULightCamsTestObject>(), Placed, 1);
		for (int32 Frame = 0; Frame < 5; ++Frame) { Runtime.Evaluate(LightCamsTest::Context(0.1f), nullptr, Out); }
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Out.Location.Y, 50.0, 0.5)));
		for (int32 Frame = 0; Frame < 6; ++Frame) { Runtime.Evaluate(LightCamsTest::Context(0.1f), nullptr, Out); }
		ASSERT_THAT(IsTrue(FMath::IsNearlyZero(Out.Location.Y, 0.01)));
	}

	TEST_METHOD(TheFixedPresetIsAValidLevelCameraMode)
	{
		ULightCamsModeAsset* Mode = NewObject<ULightCamsModeAsset>();
		FLightCamsFixedPreset Preset;
		Preset.FollowWeight = 0.5f;
		LightCamsPresets::Fixed(*Mode, Preset);
		const FLightCamsValidationResult Result = Mode->ValidateAuthoring();
		ASSERT_THAT(IsTrue(Result.bValid, *Result.Reason));
		ASSERT_THAT(IsFalse(Mode->bSolvers));
		Mode->Stages.Insert(TInstancedStruct<FLightCamsStage>::Make<FLightCamsStage_LookAt>(), 1);
		ASSERT_THAT(IsFalse(Mode->ValidateAuthoring().bValid));
	}
};

#endif
