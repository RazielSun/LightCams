// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "Components/ActorTestSpawner.h"
#include "LightCamsStageDrive.h"
#include "LightCamsStagePivot.h"
#include "Support/LightCamsTestHelpers.h"

namespace FLightCamsDriveSpecPrivate
{
	void Linear(FRuntimeFloatCurve& Curve, TArray<FVector2f> Keys)
	{
		FRichCurve* Rich = Curve.GetRichCurve();
		Rich->Reset();
		for (const FVector2f& Key : Keys) { Rich->SetKeyInterpMode(Rich->AddKey(Key.X, Key.Y), RCIM_Linear); }
	}

	/** A target moving at Velocity, described into the context the way the runtime does it. */
	struct FFixture
	{
		FActorTestSpawner Spawner;
		ALightCamsTestTarget& Target;
		FLightCamsTargetInfo Info;
		FLightCamsParams Params;
		FLightCamsContext Context;

		explicit FFixture(const FVector& Velocity = FVector::ZeroVector)
			: Target(Spawner.SpawnActor<ALightCamsTestTarget>())
		{
			SetVelocity(Velocity);
			Context.Target = &Target;
			Context.Params = &Params;
			Context.DeltaTime = 0.1f;
		}

		void SetVelocity(const FVector& Velocity)
		{
			Target.Velocity = Velocity;
			LightCamsTarget::Describe(&Target, Info);
			Context.TargetInfo = &Info;
		}
	};
}

using namespace FLightCamsDriveSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsDriveSpec, "LightCams.Drive",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(GroundSpeedWidensTheFovAlongTheCurve)
	{
		FFixture Fixture(FVector(300.0, 0.0, 900.0));
		FLightCamsStage_Drive Drive;
		Linear(Drive.Curve, { FVector2f(0.0f, 0.0f), FVector2f(600.0f, 10.0f) });
		Drive.SmoothTime = 0.0f;
		FLightCamsPose Pose;
		Pose.FOV = 80.0f;
		Drive.Evaluate(Fixture.Context, nullptr, Pose);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Pose.FOV, 85.0f, 0.01f)));
	}

	TEST_METHOD(TheOutputStartsAtItsValueThenSmooths)
	{
		FFixture Fixture;
		FLightCamsStage_Drive Drive;
		Linear(Drive.Curve, { FVector2f(0.0f, 0.0f), FVector2f(600.0f, 10.0f) });
		Drive.SmoothTime = 0.5f;
		FLightCamsDriveState State;
		FLightCamsPose Pose;
		Pose.FOV = 80.0f;
		Drive.Evaluate(Fixture.Context, &State, Pose);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Pose.FOV, 80.0f, 0.01f)));
		Fixture.SetVelocity(FVector(600.0, 0.0, 0.0));
		Pose.FOV = 80.0f;
		Drive.Evaluate(Fixture.Context, &State, Pose);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Pose.FOV, 80.0f + 10.0f * (1.0f - FMath::Exp(-0.2f)), 0.01f)));
	}

	TEST_METHOD(ViewPitchScalesTheArm)
	{
		FFixture Fixture;
		FLightCamsStage_Drive Drive;
		Drive.Input = ELightCamsDriveInput::ViewPitch;
		Drive.Output = ELightCamsDriveOutput::ArmScale;
		Linear(Drive.Curve, { FVector2f(0.0f, 1.0f), FVector2f(60.0f, 0.5f) });
		FLightCamsPose Pose;
		Pose.Rotation = FRotator(30.0, 0.0, 0.0);
		Pose.Location = FVector(-400.0, 0.0, 0.0);
		Drive.Evaluate(Fixture.Context, nullptr, Pose);
		ASSERT_THAT(IsTrue(Pose.Location.Equals(FVector(-300.0, 0.0, 0.0), 0.01)));
	}

	TEST_METHOD(AParameterRaisesPivotAndCamera)
	{
		FFixture Fixture;
		Fixture.Params.Set(TAG_LightCams_Param_AimAlpha, 2.0f);
		FLightCamsStage_Drive Drive;
		Drive.Input = ELightCamsDriveInput::Param;
		Drive.InputParam = TAG_LightCams_Param_AimAlpha;
		Drive.Output = ELightCamsDriveOutput::OffsetUp;
		Linear(Drive.Curve, { FVector2f(0.0f, 0.0f), FVector2f(10.0f, 100.0f) });
		FLightCamsPose Pose;
		Drive.Evaluate(Fixture.Context, nullptr, Pose);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Pose.Location.Z, 20.0, 0.01) && FMath::IsNearlyEqual(Pose.Pivot.Z, 20.0, 0.01)));
	}

	TEST_METHOD(LookOffsetTiltsTheViewByTheArmLength)
	{
		FFixture Fixture;
		FLightCamsStage_Drive Drive;
		Drive.Input = ELightCamsDriveInput::ViewPitch;
		Drive.Output = ELightCamsDriveOutput::LookOffsetUp;
		Drive.SmoothTime = 0.0f;
		Linear(Drive.Curve, { FVector2f(-90.0f, 100.0f), FVector2f(90.0f, 100.0f) });
		for (const double Arm : { 400.0, 100.0 })
		{
			FLightCamsPose Pose;
			Pose.Location = FVector(-Arm, 0.0, 0.0);
			Drive.Evaluate(Fixture.Context, nullptr, Pose);
			ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Pose.Rotation.Pitch, FMath::RadiansToDegrees(FMath::Atan2(100.0, Arm)), 0.01)));
			ASSERT_THAT(IsTrue(Pose.Location.Equals(FVector(-Arm, 0.0, 0.0))));
		}
	}

	TEST_METHOD(DriveRejectsAMissingParameterAndNegativeSmoothing)
	{
		FLightCamsStage_Drive Drive;
		ASSERT_THAT(IsTrue(Drive.Validate().bValid));
		Drive.Input = ELightCamsDriveInput::Param;
		ASSERT_THAT(IsFalse(Drive.Validate().bValid));
		Drive.InputParam = TAG_LightCams_Param_AimAlpha;
		Drive.SmoothTime = -1.0f;
		ASSERT_THAT(IsFalse(Drive.Validate().bValid));
	}

	TEST_METHOD(LookAheadLeadsAlongTheGroundAndIsClamped)
	{
		FFixture Fixture(FVector(1000.0, 0.0, 500.0));
		FLightCamsStage_LookAhead LookAhead;
		LookAhead.Time = 0.3f;
		LookAhead.MaxDistance = 150.0f;
		FLightCamsPose Pose;
		LookAhead.Evaluate(Fixture.Context, nullptr, Pose);
		ASSERT_THAT(IsTrue(Pose.Pivot.Equals(FVector(150.0, 0.0, 0.0), 0.01) && Pose.Location.Equals(Pose.Pivot, 0.01)));
	}

	TEST_METHOD(LookAheadEasesTowardANewLead)
	{
		FFixture Fixture;
		FLightCamsStage_LookAhead LookAhead;
		LookAhead.SmoothTime = 0.1f;
		FLightCamsLookAheadState State;
		FLightCamsPose Pose;
		LookAhead.Evaluate(Fixture.Context, &State, Pose);
		Fixture.SetVelocity(FVector(0.0, 300.0, 0.0));
		Pose = FLightCamsPose();
		LookAhead.Evaluate(Fixture.Context, &State, Pose);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Pose.Pivot.Y, 90.0 * (1.0 - FMath::Exp(-1.0)), 0.01)));
	}

	TEST_METHOD(ASecondLookAheadIsRejectedInAnAuthoredMode)
	{
		ULightCamsModeAsset* Mode = NewObject<ULightCamsModeAsset>();
		Mode->Stages.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsStage_Pivot>());
		Mode->Stages.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsStage_LookAhead>());
		Mode->Stages.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsStage_Drive>());
		Mode->Stages.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsStage_Drive>());
		Mode->Stages.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsStage_Lens>());
		ASSERT_THAT(IsTrue(Mode->ValidateAuthoring().bValid));
		Mode->Stages.Insert(TInstancedStruct<FLightCamsStage>::Make<FLightCamsStage_LookAhead>(), 1);
		ASSERT_THAT(IsFalse(Mode->ValidateAuthoring().bValid));
	}
};

#endif
