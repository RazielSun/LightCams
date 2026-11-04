// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "LightCamsStageOrbit.h"
#include "Support/LightCamsStageFixture.h"

namespace FLightCamsOrbitShoulderStageSpecPrivate
{
	void SetKeys(FRuntimeFloatCurve& Curve, float Down, float Level, float Up)
	{
		FRichCurve* Rich = Curve.GetRichCurve();
		Rich->Reset();
		Rich->AddKey(-60.0f, Down);
		Rich->AddKey(0.0f, Level);
		Rich->AddKey(60.0f, Up);
	}

	FLightCamsStage_OrbitByPitch MakeOrbit(bool bCompensate)
	{
		FLightCamsStage_OrbitByPitch Orbit;
		SetKeys(Orbit.OffsetX, -300.0f, -200.0f, -100.0f);
		SetKeys(Orbit.OffsetY, 10.0f, 20.0f, 30.0f);
		SetKeys(Orbit.OffsetZ, 90.0f, 60.0f, 20.0f);
		Orbit.bOffsetArmFromCapsuleCenter = bCompensate;
		return Orbit;
	}

	FLightCamsPose PoseAt(float Pitch)
	{
		FLightCamsPose Pose;
		Pose.Pivot = FVector(100.0, 200.0, 300.0);
		Pose.Location = Pose.Pivot;
		Pose.Rotation = FRotator(Pitch, 40.0, 0.0);
		return Pose;
	}

	FVector ExpectedArm(float Pitch)
	{
		const float Alpha = FMath::Abs(Pitch) / 60.0f;
		const float Sign = Pitch < 0.0f ? -1.0f : 1.0f;
		// Linear keys: the value is a straight line between the three authored points on either side of level.
		const auto Line = [&](float Down, float Level, float Up)
		{
			return Level + Alpha * ((Sign < 0.0f ? Down : Up) - Level);
		};
		return FVector(Line(-300.0f, -200.0f, -100.0f), Line(10.0f, 20.0f, 30.0f), Line(90.0f, 60.0f, 20.0f));
	}
}

using namespace FLightCamsOrbitShoulderStageSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsOrbitShoulderStageSpec, "LightCams.Stages.Orbit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(ArmFollowsPitchInPivotRotationSpace)
	{
		LightCamsTest::FStageFixture Fixture;
		const FLightCamsStage_OrbitByPitch Orbit = MakeOrbit(false);
		for (const float Pitch : { -60.0f, -30.0f, 0.0f, 30.0f, 60.0f })
		{
			FLightCamsPose Pose = PoseAt(Pitch);
			Orbit.Evaluate(Fixture.Context, nullptr, Pose);
			const FVector Expected = Pose.Pivot + Pose.Rotation.RotateVector(ExpectedArm(Pitch));
			ASSERT_THAT(IsTrue(Pose.Location.Equals(Expected, 0.01)));
			ASSERT_THAT(IsTrue(Pose.Pivot.Equals(FVector(100.0, 200.0, 300.0), 0.0001)));
		}
	}

	TEST_METHOD(CapsuleCompensationMovesOnlyTheEndpointByDefaultEyeHeight)
	{
		LightCamsTest::FStageFixture Fixture;
		const float EyeHeight = Fixture.Default().BaseEyeHeight;
		const FLightCamsStage_OrbitByPitch Plain = MakeOrbit(false);
		const FLightCamsStage_OrbitByPitch Compensated = MakeOrbit(true);
		for (const float Pitch : { -60.0f, 0.0f, 60.0f })
		{
			FLightCamsPose A = PoseAt(Pitch);
			FLightCamsPose B = PoseAt(Pitch);
			Plain.Evaluate(Fixture.Context, nullptr, A);
			Compensated.Evaluate(Fixture.Context, nullptr, B);
			ASSERT_THAT(IsTrue(B.Location.Equals(A.Location - FVector(0.0, 0.0, EyeHeight), 0.001)));
			ASSERT_THAT(IsTrue(B.Pivot.Equals(A.Pivot, 0.0001)));
			ASSERT_THAT(IsTrue(B.Rotation.Equals(A.Rotation, 0.0001f)));
		}
	}

	TEST_METHOD(EvaluationKeepsLightCamsCapacityFixed)
	{
		LightCamsTest::FStageFixture Fixture;
		const FLightCamsStage_OrbitByPitch Orbit = MakeOrbit(true);
		FLightCamsParams Params;
		Fixture.Context.Params = &Params;
		for (int32 Frame = 0; Frame < 100; ++Frame)
		{
			FLightCamsPose Pose = PoseAt(-60.0f + Frame);
			Orbit.Evaluate(Fixture.Context, nullptr, Pose);
		}
		ASSERT_THAT(AreEqual(0, Params.Num()));
		ASSERT_THAT(AreEqual(16, Params.Capacity()));
	}

	TEST_METHOD(ShoulderScalesTheViewLocalOffsetByTheParameter)
	{
		FLightCamsStage_Shoulder Stage;
		Stage.Offset = 50.0f;
		FLightCamsParams Params;
		FLightCamsContext Context;
		Context.Params = &Params;
		for (const float Side : { 1.0f, -1.0f, 0.5f })
		{
			Params.Set(TAG_LightCams_Param_Shoulder, Side);
			FLightCamsPose Pose = PoseAt(15.0f);
			const FVector Before = Pose.Location;
			Stage.Evaluate(Context, nullptr, Pose);
			ASSERT_THAT(IsTrue(Pose.Location.Equals(Before + Pose.Rotation.RotateVector(FVector(0.0, 50.0 * Side, 0.0)), 0.001)));
		}
	}

	TEST_METHOD(MissingParameterDefaultsToOneAndZeroOffsetIsInert)
	{
		FLightCamsStage_Shoulder Stage;
		Stage.Offset = 40.0f;
		FLightCamsPose Pose = PoseAt(0.0f);
		const FVector Before = Pose.Location;
		Stage.Evaluate(FLightCamsContext(), nullptr, Pose);
		ASSERT_THAT(IsTrue(Pose.Location.Equals(Before + Pose.Rotation.RotateVector(FVector(0.0, 40.0, 0.0)), 0.001)));
		Stage.Offset = 0.0f;
		FLightCamsPose Same = PoseAt(0.0f);
		Stage.Evaluate(FLightCamsContext(), nullptr, Same);
		ASSERT_THAT(IsTrue(Same.Location.Equals(Before, 0.0001)));
	}
};
#endif
