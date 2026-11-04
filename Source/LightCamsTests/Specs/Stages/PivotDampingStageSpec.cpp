// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "LightCamsStagePivot.h"
#include "LightCamsStagePivotDamping.h"
#include "Support/LightCamsStageFixture.h"
#include "Support/LightCamsTestHelpers.h"

namespace FLightCamsPivotDampingStageSpecPrivate
{
	const FVector Arm(-300.0, 20.0, 40.0);

	FLightCamsStage_PivotDamping MakeStage(bool bLocation, bool bRotation = false)
	{
		FLightCamsStage_PivotDamping Stage;
		Stage.bEnableLocationLag = bLocation;
		Stage.bEnableRotationLag = bRotation;
		return Stage;
	}

	FLightCamsPose MakePose(const FVector& Pivot, const FRotator& Rotation)
	{
		FLightCamsPose Pose;
		Pose.Pivot = Pivot;
		Pose.Rotation = Rotation;
		Pose.Location = Pivot + Rotation.RotateVector(Arm);
		return Pose;
	}

	/** Trail of the output pivot behind the ideal pivot after a pivot moving at `Speed` cm/s for `Seconds`. */
	double MovingTrail(float Fps, double Speed, double Seconds, float LagSpeed)
	{
		FLightCamsStage_PivotDamping Stage = MakeStage(true);
		Stage.LocationLagSpeed = LagSpeed;
		FLightCamsPivotDampingState State;
		FLightCamsContext Context;
		Context.DeltaTime = 1.0f / Fps;
		FLightCamsPose Pose;
		FVector Ideal = FVector::ZeroVector;
		const int32 Frames = FMath::RoundToInt(Seconds * Fps);
		for (int32 Frame = 0; Frame <= Frames; ++Frame)
		{
			Ideal.Y = Speed * Frame / Fps;
			Pose = MakePose(Ideal, FRotator::ZeroRotator);
			Stage.Evaluate(Context, &State, Pose);
		}
		return Ideal.Y - Pose.Pivot.Y;
	}

	ULightCamsModeAsset* MakeDampedMode(FName Key)
	{
		ULightCamsModeAsset* Mode = NewObject<ULightCamsModeAsset>();
		Mode->ModeTag = TAG_LightCams_Param_Shoulder;
		Mode->Stages.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsStage_Pivot>());
		FLightCamsStage_PivotDamping Damping = MakeStage(true);
		Damping.HandOverKey = Key;
		Mode->Stages.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsStage_PivotDamping>(Damping));
		return Mode;
	}
}

using namespace FLightCamsPivotDampingStageSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsPivotDampingStageSpec, "LightCams.Stages.PivotDamping",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(MovingPivotTrailsBySpeedOverLagSpeedAtAnyFrameRate)
	{
		for (const float Fps : { 30.0f, 60.0f, 144.0f })
		{
			ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(60.0, MovingTrail(Fps, 600.0, 3.0, 10.0f), 0.01)));
		}
	}

	TEST_METHOD(PureLookKeepsTheArmRigid)
	{
		FLightCamsStage_PivotDamping Stage = MakeStage(true);
		FLightCamsPivotDampingState State;
		FLightCamsContext Context;
		Context.DeltaTime = 1.0f / 60.0f;
		for (int32 Frame = 0; Frame < 90; ++Frame)
		{
			FLightCamsPose Pose = MakePose(FVector(10.0, 20.0, 30.0), FRotator(10.0, 4.0 * Frame, 0.0));
			Stage.Evaluate(Context, &State, Pose);
			ASSERT_THAT(IsTrue(Pose.Rotation.UnrotateVector(Pose.Location - Pose.Pivot).Equals(Arm, 0.001)));
			ASSERT_THAT(IsTrue(Pose.Pivot.Equals(FVector(10.0, 20.0, 30.0), 0.001)));
		}
	}

	TEST_METHOD(RotationLagConvergesAndRebuildsTheArm)
	{
		FLightCamsStage_PivotDamping Stage = MakeStage(true, true);
		FLightCamsPivotDampingState State;
		FLightCamsContext Context;
		Context.DeltaTime = 1.0f / 60.0f;
		FLightCamsPose Pose = MakePose(FVector::ZeroVector, FRotator::ZeroRotator);
		Stage.Evaluate(Context, &State, Pose);
		Pose = MakePose(FVector::ZeroVector, FRotator(0.0, 90.0, 0.0));
		Stage.Evaluate(Context, &State, Pose);
		ASSERT_THAT(IsTrue(Pose.Rotation.Yaw > 0.0f && Pose.Rotation.Yaw < 90.0f));
		ASSERT_THAT(IsTrue(Pose.Location.Equals(Pose.Rotation.RotateVector(Arm), 0.01)));
		for (int32 Frame = 0; Frame < 600; ++Frame)
		{
			Pose = MakePose(FVector::ZeroVector, FRotator(0.0, 90.0, 0.0));
			Stage.Evaluate(Context, &State, Pose);
		}
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(90.0f, Pose.Rotation.Yaw, 0.01f)));
		ASSERT_THAT(IsTrue(Pose.Location.Equals(FRotator(0.0, 90.0, 0.0).RotateVector(Arm), 0.05)));
	}

	TEST_METHOD(MaxDistanceClampsTheTrailOnlyWhenPositive)
	{
		FLightCamsPivotDampingState Clamped;
		FLightCamsPivotDampingState Free;
		FLightCamsStage_PivotDamping Limited = MakeStage(true);
		Limited.MaxLagDistance = 25.0f;
		const FLightCamsStage_PivotDamping Unlimited = MakeStage(true);
		FLightCamsContext Context;
		Context.DeltaTime = 1.0f / 60.0f;
		FLightCamsPose A;
		FLightCamsPose B;
		for (int32 Frame = 0; Frame < 240; ++Frame)
		{
			A = MakePose(FVector(0.0, 600.0 * Frame / 60.0, 0.0), FRotator::ZeroRotator);
			B = A;
			Limited.Evaluate(Context, &Clamped, A);
			Unlimited.Evaluate(Context, &Free, B);
		}
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(25.0, 600.0 * 239.0 / 60.0 - A.Pivot.Y, 0.01)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(60.0, 600.0 * 239.0 / 60.0 - B.Pivot.Y, 0.05)));
	}

	TEST_METHOD(DisabledChannelsAndNonPositiveSpeedUseIdealValues)
	{
		FLightCamsContext Context;
		Context.DeltaTime = 1.0f / 60.0f;
		FLightCamsPivotDampingState State;
		FLightCamsStage_PivotDamping Off = MakeStage(false);
		FLightCamsStage_PivotDamping Snap = MakeStage(true, true);
		Snap.LocationLagSpeed = 0.0f;
		Snap.RotationLagSpeed = -1.0f;
		FLightCamsPivotDampingState SnapState;
		for (int32 Frame = 0; Frame < 5; ++Frame)
		{
			FLightCamsPose Ideal = MakePose(FVector(0.0, 100.0 * Frame, 0.0), FRotator(0.0, 30.0 * Frame, 0.0));
			FLightCamsPose A = Ideal;
			FLightCamsPose B = Ideal;
			Off.Evaluate(Context, &State, A);
			Snap.Evaluate(Context, &SnapState, B);
			ASSERT_THAT(IsTrue(A.Location.Equals(Ideal.Location, 0.001) && A.Pivot.Equals(Ideal.Pivot, 0.001)));
			ASSERT_THAT(IsTrue(B.Location.Equals(Ideal.Location, 0.01) && B.Pivot.Equals(Ideal.Pivot, 0.001)));
			ASSERT_THAT(IsTrue(B.Rotation.Equals(Ideal.Rotation, 0.001f)));
		}
	}

	TEST_METHOD(FirstEvaluationInitializesAndInitializedZeroDeltaHolds)
	{
		FLightCamsStage_PivotDamping Stage = MakeStage(true);
		FLightCamsPivotDampingState State;
		FLightCamsContext Context;
		Context.DeltaTime = 0.0f;
		FLightCamsPose Pose = MakePose(FVector(0.0, 500.0, 0.0), FRotator::ZeroRotator);
		Stage.Evaluate(Context, &State, Pose);
		ASSERT_THAT(IsTrue(State.bInitialized));
		ASSERT_THAT(IsTrue(Pose.Pivot.Equals(FVector(0.0, 500.0, 0.0), 0.001)));

		Pose = MakePose(FVector(0.0, 900.0, 0.0), FRotator::ZeroRotator);
		Stage.Evaluate(Context, &State, Pose);
		ASSERT_THAT(IsTrue(Pose.Pivot.Equals(FVector(0.0, 500.0, 0.0), 0.001)));
		ASSERT_THAT(IsTrue(State.PreviousIdealPivot.Equals(FVector(0.0, 500.0, 0.0), 0.001)));
	}

	TEST_METHOD(HandOverCopiesTheCompleteInitializedHistory)
	{
		FLightCamsStage_PivotDamping Stage = MakeStage(true, true);
		ASSERT_THAT(IsTrue(Stage.SupportsHandOver()));
		FLightCamsPivotDampingState Old;
		Old.bInitialized = true;
		Old.LaggedPivot = FVector(1.0, 2.0, 3.0);
		Old.PreviousIdealPivot = FVector(4.0, 5.0, 6.0);
		Old.LaggedRotation = FRotator(0.0, 40.0, 0.0).Quaternion();
		FLightCamsPivotDampingState New;
		Stage.HandOver(&New, &Old);
		ASSERT_THAT(IsTrue(New.bInitialized));
		ASSERT_THAT(IsTrue(New.LaggedPivot.Equals(Old.LaggedPivot) && New.PreviousIdealPivot.Equals(Old.PreviousIdealPivot)));
		ASSERT_THAT(IsTrue(New.LaggedRotation.Equals(Old.LaggedRotation)));
		FLightCamsPivotDampingState Fresh;
		FLightCamsPivotDampingState Untouched;
		Stage.HandOver(&Fresh, &Untouched);
		ASSERT_THAT(IsFalse(Fresh.bInitialized));
		ASSERT_THAT(IsFalse(MakeStage(false).SupportsHandOver()));
	}

	TEST_METHOD(MatchingKeyKeepsTheTrailAndMismatchedKeyResets)
	{
		for (const bool bMatch : { true, false })
		{
			LightCamsTest::FStageFixture Fixture;
			ULightCamsModeAsset* A = MakeDampedMode(TEXT("Lag"));
			ULightCamsModeAsset* B = MakeDampedMode(bMatch ? TEXT("Lag") : TEXT("Other"));
			FLightCamsRuntime Runtime;
			Runtime.SetRig(LightCamsTest::MakeRig(A));
			FLightCamsPose Pose;
			FVector Start = Fixture.Character.GetActorLocation();
			for (int32 Frame = 0; Frame < 180; ++Frame)
			{
				Fixture.Character.SetActorLocation(Start + FVector(0.0, 600.0 * Frame / 60.0, 0.0));
				Runtime.Evaluate(Fixture.Context, nullptr, Pose);
			}
			UObject* Requester = NewObject<ULightCamsTestObject>();
			Runtime.GetResolver().Request(Requester, B, 1);
			Fixture.Character.SetActorLocation(Start + FVector(0.0, 600.0 * 180 / 60.0, 0.0));
			Runtime.Evaluate(Fixture.Context, nullptr, Pose);
			const double Trail = Fixture.Character.GetActorLocation().Y - Pose.Pivot.Y;
			ASSERT_THAT(IsTrue(bMatch ? Trail > 40.0 : Trail < 1.0));
		}
	}
};
#endif
