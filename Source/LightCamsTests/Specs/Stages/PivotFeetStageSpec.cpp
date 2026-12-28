// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "LightCamsStages.h"

namespace FLightCamsPivotFeetStageSpecPrivate
{
	/** A standing body: centre 100 cm up, half height 90, feet on the ground. */
	FLightCamsTargetInfo Body(float HalfHeight = 90.0f, float Scale = 1.0f, float Stance = 0.0f, const FVector& Up = FVector::UpVector)
	{
		FLightCamsTargetInfo Info;
		Info.Up = Up;
		Info.Feet = FVector(10.0, 20.0, 0.0);
		Info.Location = Info.Feet + Up * (HalfHeight * Scale);
		Info.CollisionHalfHeight = HalfHeight * Scale;
		Info.Scale = Scale;
		Info.Stance = Stance;
		return Info;
	}

	FLightCamsStage_Pivot FeetStage(float CrouchDrop = 0.0f, float SettleTime = 0.2f)
	{
		FLightCamsStage_Pivot Stage;
		Stage.Anchor = ELightCamsPivotAnchor::Feet;
		Stage.PivotHeight = 150.0f;
		Stage.CrouchDrop = CrouchDrop;
		Stage.CrouchSettleTime = SettleTime;
		return Stage;
	}

	FVector Step(const FLightCamsStage_Pivot& Stage, FLightCamsPivotState& State, const FLightCamsTargetInfo& Info, float DeltaTime)
	{
		FLightCamsContext Context;
		Context.DeltaTime = DeltaTime;
		Context.TargetInfo = &Info;
		FLightCamsPose Pose;
		Stage.Evaluate(Context, &State, Pose);
		return Pose.Pivot;
	}
}

TEST_CLASS_WITH_FLAGS(FLightCamsPivotFeetStageSpec, "LightCams.Stages.PivotFeet",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(ThePivotStandsOnTheFeetAndAResizeLeavesItInPlace)
	{
		using namespace FLightCamsPivotFeetStageSpecPrivate;
		for (const float Scale : { 1.0f, 1.5f })
		{
			const FLightCamsStage_Pivot Stage = FeetStage();
			FLightCamsPivotState State;
			const FVector Standing = Step(Stage, State, Body(90.0f, Scale), 1.0f / 60.0f);
			ASSERT_THAT(IsTrue(Standing.Equals(FVector(10.0, 20.0, 150.0 * Scale), 0.001)));
			// The capsule halves on the crouch frame; the feet stay, and so does a pivot without a crouch drop.
			const FVector Resized = Step(Stage, State, Body(45.0f, Scale, 1.0f), 1.0f / 60.0f);
			ASSERT_THAT(IsTrue(FVector::Dist(Standing, Resized) < 0.01, *FString::Printf(TEXT("scale %.1f moved %.4f cm"), Scale, FVector::Dist(Standing, Resized))));
		}
	}

	TEST_METHOD(ACustomUpTiltsThePivotWithTheBody)
	{
		using namespace FLightCamsPivotFeetStageSpecPrivate;
		const FVector Up = FVector(1.0, 0.0, 1.0).GetSafeNormal();
		FLightCamsPivotState State;
		const FVector Pivot = Step(FeetStage(), State, Body(90.0f, 1.0f, 0.0f, Up), 0.0f);
		ASSERT_THAT(IsTrue(Pivot.Equals(FVector(10.0, 20.0, 0.0) + Up * 150.0, 0.001)));
	}

	TEST_METHOD(AFreshStateStartsAtTheStance)
	{
		using namespace FLightCamsPivotFeetStageSpecPrivate;
		FLightCamsPivotState State;
		const FVector Pivot = Step(FeetStage(40.0f), State, Body(45.0f, 1.0f, 1.0f), 1.0f / 60.0f);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Pivot.Z, 110.0, 0.001)));
		FeetStage(40.0f).Reset(&State);
		ASSERT_THAT(IsFalse(State.bDropStarted));
	}

	TEST_METHOD(TheCrouchDropRisesMonotonicallyAndSettlesInTimeAtEveryRate)
	{
		for (const float Hz : { 30.0f, 60.0f, 120.0f })
		{
			const float Dt = 1.0f / Hz;
			float Value = 0.0f, Speed = 0.0f, Last = 0.0f, Time = 0.0f;
			bool bReached = false;
			while (Time < 1.0f)
			{
				FLightCamsStage_Pivot::StepDrop(Value, Speed, 40.0f, 0.25f, Dt);
				Time += Dt;
				ASSERT_THAT(IsTrue(Value >= Last - 1e-4f && Value <= 40.0f + 1e-4f, *FString::Printf(TEXT("%.0f Hz: not monotonic at %.3f s"), Hz, Time)));
				Last = Value;
				if (!bReached && Value >= 0.95f * 40.0f)
				{
					bReached = true;
					ASSERT_THAT(IsTrue(Time <= 0.25f + Dt + 1e-4f, *FString::Printf(TEXT("%.0f Hz: 95 %% at %.3f s"), Hz, Time)));
				}
			}
			ASSERT_THAT(IsTrue(bReached));
		}
	}

	TEST_METHOD(AnInterruptionHalfwayTurnsBackWithoutAJump)
	{
		float Value = 0.0f, Speed = 0.0f;
		const float Dt = 1.0f / 60.0f;
		float LastFrameMove = 0.0f;
		for (int32 Frame = 0; Frame < 6; ++Frame)
		{
			const float Was = Value;
			FLightCamsStage_Pivot::StepDrop(Value, Speed, 40.0f, 0.2f, Dt);
			LastFrameMove = Value - Was;
		}
		const float Before = Value;
		FLightCamsStage_Pivot::StepDrop(Value, Speed, 0.0f, 0.2f, Dt);
		// No jump and no snap back: the frame after the target flips moves less than the frame before it did, in either
		// direction, because the spring carries its speed and turns it over several frames.
		ASSERT_THAT(IsTrue(FMath::Abs(Value - Before) < LastFrameMove, *FString::Printf(TEXT("moved %.3f after the flip, %.3f before"), Value - Before, LastFrameMove)));
		for (int32 Frame = 0; Frame < 120; ++Frame) { FLightCamsStage_Pivot::StepDrop(Value, Speed, 0.0f, 0.2f, Dt); }
		ASSERT_THAT(IsTrue(FMath::Abs(Value) < 0.01f));
	}

	TEST_METHOD(ZeroSettleTimeFollowsAtOnceAndBadNumbersFailValidation)
	{
		float Value = 0.0f, Speed = 3.0f;
		FLightCamsStage_Pivot::StepDrop(Value, Speed, 40.0f, 0.0f, 1.0f / 60.0f);
		ASSERT_THAT(IsTrue(Value == 40.0f && Speed == 0.0f));
		FLightCamsStage_Pivot Stage;
		Stage.CrouchSettleTime = -1.0f;
		ASSERT_THAT(IsFalse(Stage.Validate().bValid));
		Stage.CrouchSettleTime = 0.2f;
		Stage.PivotHeight = NAN;
		ASSERT_THAT(IsFalse(Stage.Validate().bValid));
	}
};

#endif
