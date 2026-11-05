// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "LightCamsStagePivot.h"
#include "Support/LightCamsStageFixture.h"

TEST_CLASS_WITH_FLAGS(FLightCamsRotationLensStageSpec, "LightCams.Stages.RotationLens",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(FixedRotationIgnoresControlRotation)
	{
		LightCamsTest::FStageFixture Fixture;
		Fixture.Context.ControlRotation = FRotator(30.0, 70.0, 0.0);
		FLightCamsStage_Pivot Pivot;
		Pivot.RotationSource = ELightCamsRotationSource::Fixed;
		Pivot.FixedRotation = FRotator(-60.0, 45.0, 0.0);
		FLightCamsPose Pose;
		Pivot.Evaluate(Fixture.Context, nullptr, Pose);
		ASSERT_THAT(IsTrue(Pose.Rotation.Equals(FRotator(-60.0, 45.0, 0.0), KINDA_SMALL_NUMBER)));
	}

	TEST_METHOD(ActorYawKeepsFixedPitchAndTurnsWithTheTarget)
	{
		LightCamsTest::FStageFixture Fixture;
		Fixture.Character.SetActorRotation(FRotator(0.0, 120.0, 0.0));
		Fixture.Context.ControlRotation = FRotator(30.0, -10.0, 0.0);
		FLightCamsStage_Pivot Pivot;
		Pivot.RotationSource = ELightCamsRotationSource::ActorYaw;
		Pivot.FixedRotation = FRotator(-50.0, 0.0, 0.0);
		FLightCamsPose Pose;
		Pivot.Evaluate(Fixture.Context, nullptr, Pose);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Pose.Rotation.Pitch, -50.0, 0.01)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Pose.Rotation.Yaw, 120.0, 0.01)));
	}

	TEST_METHOD(ControlSourceIsTheDefaultAndClamps)
	{
		LightCamsTest::FStageFixture Fixture;
		Fixture.Context.ControlRotation = FRotator(80.0, 10.0, 0.0);
		Fixture.Context.PitchMax = 45.0f;
		FLightCamsStage_Pivot Pivot;
		FLightCamsPose Pose;
		Pivot.Evaluate(Fixture.Context, nullptr, Pose);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Pose.Rotation.Pitch, 45.0, 0.01)));
	}

	TEST_METHOD(LensZoomScalesFovAndOrthoWidthWithinRange)
	{
		LightCamsTest::FStageFixture Fixture;
		FLightCamsParams Params;
		Fixture.Context.Params = &Params;
		FLightCamsStage_Lens Lens;
		Lens.FOV = 80.0f;
		Lens.OrthoWidth = 1500.0f;
		Lens.ZoomRange = FVector2f(0.5f, 2.0f);
		FLightCamsPose Pose;
		Lens.Evaluate(Fixture.Context, nullptr, Pose);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Pose.FOV, 80.0f) && FMath::IsNearlyEqual(Pose.OrthoWidth, 1500.0f)));
		Params.Set(TAG_LightCams_Param_Zoom, 2.0f);
		Lens.Evaluate(Fixture.Context, nullptr, Pose);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Pose.OrthoWidth, 3000.0f)));
		Params.Set(TAG_LightCams_Param_Zoom, 100.0f);
		Lens.Evaluate(Fixture.Context, nullptr, Pose);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Pose.FOV, 160.0f) && FMath::IsNearlyEqual(Pose.OrthoWidth, 3000.0f)));
	}

	TEST_METHOD(LensRejectsNegativeOrthoAndBadZoomRange)
	{
		FLightCamsStage_Lens Lens;
		ASSERT_THAT(IsTrue(Lens.Validate().bValid));
		Lens.OrthoWidth = -1.0f;
		ASSERT_THAT(IsFalse(Lens.Validate().bValid));
		Lens.OrthoWidth = 0.0f;
		Lens.ZoomRange = FVector2f(2.0f, 1.0f);
		ASSERT_THAT(IsFalse(Lens.Validate().bValid));
	}

	TEST_METHOD(OrthoWidthBlendsWithinAProjectionAndSwitchesAcrossAtHalf)
	{
		FLightCamsPose A;
		FLightCamsPose B;
		A.OrthoWidth = 1000.0f;
		B.OrthoWidth = 2000.0f;
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(FLightCamsPose::Blend(A, B, 0.25f).OrthoWidth, 1250.0f)));
		B.OrthoWidth = 0.0f;
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(FLightCamsPose::Blend(A, B, 0.4f).OrthoWidth, 1000.0f)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(FLightCamsPose::Blend(A, B, 0.6f).OrthoWidth, 0.0f)));
	}
};

#endif
