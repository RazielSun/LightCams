// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "Components/ActorTestSpawner.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "LightCamsStagePivot.h"
#include "Support/LightCamsStageFixture.h"
#include "Support/LightCamsTestHelpers.h"

namespace FLightCamsTargetSpecPrivate
{
	/** Pivot, CrouchOffset and Lens: the stages that read the described target. */
	ULightCamsModeAsset* MakePivotMode()
	{
		ULightCamsModeAsset* Mode = NewObject<ULightCamsModeAsset>();
		Mode->Stages.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsStage_Pivot>());
		Mode->Stages.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsStage_CrouchOffset>());
		Mode->Stages.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsStage_Lens>());
		return Mode;
	}

	FLightCamsPose Evaluate(FLightCamsRuntime& Runtime, AActor& Target, float DeltaTime = 1.0f / 60.0f)
	{
		FLightCamsContext Context = LightCamsTest::Context(DeltaTime);
		Context.Target = &Target;
		FLightCamsPose Pose;
		Runtime.Evaluate(Context, nullptr, Pose);
		return Pose;
	}
}

using namespace FLightCamsTargetSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsTargetSpec, "LightCams.Target",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(CharacterDefaultsComeFromItsClassAndCapsule)
	{
		LightCamsTest::FStageFixture Fixture;
		FLightCamsTargetInfo Info;
		LightCamsTarget::Describe(&Fixture.Character, Info);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Info.EyeHeight, Fixture.Default().BaseEyeHeight)));
		ASSERT_THAT(IsTrue(Info.EyePivot.Equals(Fixture.Character.GetActorLocation() + FVector(0.0, 0.0, Fixture.Default().BaseEyeHeight), 0.01)));
		ASSERT_THAT(IsTrue(Info.Collision.Get() == Fixture.Character.GetCapsuleComponent()));
		ASSERT_THAT(IsTrue(Info.SocketSource.Get() == Fixture.Character.GetMesh()));
		ASSERT_THAT(IsTrue(FMath::IsNearlyZero(Info.CrouchOffset)));
		Fixture.SetCrouched(true);
		LightCamsTarget::Describe(&Fixture.Character, Info);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Info.CrouchOffset, Fixture.Default().CrouchedEyeHeight - Fixture.Default().BaseEyeHeight)));
	}

	TEST_METHOD(AnActorProviderMovesThePivot)
	{
		FActorTestSpawner Spawner;
		ALightCamsTestTarget& Target = Spawner.SpawnActor<ALightCamsTestTarget>();
		Target.EyePivot = FVector(100.0, 200.0, 300.0);
		FLightCamsRuntime Runtime;
		Runtime.SetRig(LightCamsTest::MakeRig(MakePivotMode()));
		ASSERT_THAT(IsTrue(Evaluate(Runtime, Target).Pivot.Equals(FVector(100.0, 200.0, 300.0), 0.01)));
	}

	TEST_METHOD(AComponentProviderDescribesItsOwner)
	{
		FActorTestSpawner Spawner;
		AActor& Target = Spawner.SpawnActor<AActor>();
		ULightCamsTestTargetComponent* Provider = NewObject<ULightCamsTestTargetComponent>(&Target);
		Target.AddInstanceComponent(Provider);
		Provider->RegisterComponent();
		Provider->EyePivot = FVector(-50.0, 0.0, 900.0);
		FLightCamsTargetInfo Info;
		LightCamsTarget::Describe(&Target, Info);
		ASSERT_THAT(IsTrue(Info.EyePivot.Equals(FVector(-50.0, 0.0, 900.0), 0.01)));
	}

	TEST_METHOD(TheCrouchStageBlendsTheProvidersCrouch)
	{
		FActorTestSpawner Spawner;
		ALightCamsTestTarget& Target = Spawner.SpawnActor<ALightCamsTestTarget>();
		Target.EyePivot = FVector::ZeroVector;
		FLightCamsRuntime Runtime;
		Runtime.SetRig(LightCamsTest::MakeRig(MakePivotMode()));
		Evaluate(Runtime, Target);
		Target.CrouchOffset = -40.0f;
		FLightCamsPose Pose;
		for (int32 Frame = 0; Frame < 30; ++Frame) { Pose = Evaluate(Runtime, Target); }
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Pose.Pivot.Z, -40.0, 0.01)));
	}

	TEST_METHOD(ADirectlyDrivenStageDescribesTheTargetItself)
	{
		LightCamsTest::FStageFixture Fixture;
		FLightCamsPose Pose;
		FLightCamsStage_Pivot().Evaluate(Fixture.Context, nullptr, Pose);
		FLightCamsTargetInfo Info;
		LightCamsTarget::Describe(&Fixture.Character, Info);
		ASSERT_THAT(IsTrue(Pose.Pivot.Equals(Info.EyePivot, 0.01)));
	}
};

#endif
