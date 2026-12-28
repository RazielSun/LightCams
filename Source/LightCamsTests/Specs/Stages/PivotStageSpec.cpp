// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "LightCamsStages.h"
#include "Support/LightCamsStageFixture.h"
#include "Support/LightCamsTestTypes.h"

namespace FLightCamsPivotStageSpecPrivate
{
	constexpr float Step = 1.0f / 60.0f;

	/** Pivot Z after `Frames` fixed steps of a crouch change from rest, at the accepted linear blend. */
	float ExpectedFraction(int32 Frames, float Multiplier)
	{
		return FMath::Min(1.0f, Frames * Step * Multiplier);
	}

	ULightCamsTestSocketComponent* AddSocket(ACharacter& Character, const TCHAR* Name, const FVector& Tip)
	{
		ULightCamsTestSocketComponent* Component = NewObject<ULightCamsTestSocketComponent>(&Character, Name);
		Component->TipOffset = Tip;
		Component->SetupAttachment(Character.GetRootComponent());
		Character.AddInstanceComponent(Component);
		Component->RegisterComponent();
		return Component;
	}
}

using namespace FLightCamsPivotStageSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsPivotStageSpec, "LightCams.Stages.Pivot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(EyePivotAndClampedRotation)
	{
		LightCamsTest::FStageFixture Fixture;
		Fixture.Context.ControlRotation = FRotator(120.0, 35.0, 0.0);
		Fixture.Context.PitchMin = -60.0f;
		Fixture.Context.PitchMax = 50.0f;
		FLightCamsPivotState State;
		FLightCamsPose Pose;
		FLightCamsStage_Pivot().Evaluate(Fixture.Context, &State, Pose);
		FVector Eye;
		FRotator IgnoredRotation;
		Fixture.Character.GetActorEyesViewPoint(Eye, IgnoredRotation);
		ASSERT_THAT(IsTrue(Pose.Pivot.Equals(Eye, 0.01)));
		ASSERT_THAT(IsTrue(Pose.Location.Equals(Eye, 0.01)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(50.0f, Pose.Rotation.Pitch, 0.001f)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(35.0f, Pose.Rotation.Yaw, 0.001f)));

		Fixture.Context.ControlRotation = FRotator(-80.0, 35.0, 0.0);
		FLightCamsStage_Pivot().Evaluate(Fixture.Context, &State, Pose);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(-60.0f, Pose.Rotation.Pitch, 0.001f)));
		Fixture.Context.ControlRotation = FRotator(350.0, 0.0, 0.0);
		FLightCamsStage_Pivot().Evaluate(Fixture.Context, &State, Pose);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(-10.0f, Pose.Rotation.Pitch, 0.001f)));
	}

	TEST_METHOD(CrouchingDoesNotMoveThePivotStage)
	{
		LightCamsTest::FStageFixture Fixture;
		FLightCamsPivotState State;
		FLightCamsPose Standing;
		FLightCamsStage_Pivot().Evaluate(Fixture.Context, &State, Standing);
		Fixture.SetCrouched(true);
		ASSERT_THAT(IsTrue(Fixture.Character.IsCrouched()));
		FLightCamsPose Crouched;
		FLightCamsStage_Pivot().Evaluate(Fixture.Context, &State, Crouched);
		ASSERT_THAT(IsTrue(Crouched.Pivot.Equals(Standing.Pivot, 0.01)));
	}

	TEST_METHOD(MissingSocketFallsBackToEyesAndWarnsOncePerState)
	{
		TestRunner->AddExpectedMessage(TEXT("Pivot socket"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 2);
		LightCamsTest::FStageFixture Fixture;
		FLightCamsStage_Pivot Stage;
		Stage.SocketName = TEXT("NoSuchSocket");
		FLightCamsPivotState First;
		FLightCamsPivotState Second;
		FLightCamsPose Pose;
		for (int32 Frame = 0; Frame < 5; ++Frame)
		{
			Stage.Evaluate(Fixture.Context, &First, Pose);
		}
		FVector Eye;
		FRotator IgnoredRotation;
		Fixture.Character.GetActorEyesViewPoint(Eye, IgnoredRotation);
		ASSERT_THAT(IsTrue(Pose.Pivot.Equals(Eye, 0.01)));
		ASSERT_THAT(IsTrue(First.bWarnedSocket));
		ASSERT_THAT(IsFalse(Second.bWarnedSocket));
		Stage.Evaluate(Fixture.Context, &Second, Pose);
		Stage.Evaluate(Fixture.Context, &Second, Pose);
	}

	TEST_METHOD(SocketComponentPicksWhichComponentsSocketIsUsed)
	{
		LightCamsTest::FStageFixture Fixture;
		// The First Person template: the same socket name on the body and on the arms mesh the camera hangs on.
		ULightCamsTestSocketComponent* Body = AddSocket(Fixture.Character, TEXT("Body"), FVector(0.0, 0.0, 60.0));
		ULightCamsTestSocketComponent* Arms = AddSocket(Fixture.Character, TEXT("First Person Mesh"), FVector(20.0, 0.0, 70.0));
		FLightCamsStage_Pivot Stage;
		Stage.SocketName = ULightCamsTestSocketComponent::Tip;
		Stage.SocketComponent = TEXT("First Person Mesh");
		FLightCamsPivotState State;
		FLightCamsPose Pose;
		Stage.Evaluate(Fixture.Context, &State, Pose);
		ASSERT_THAT(IsTrue(Pose.Pivot.Equals(Arms->GetSocketLocation(ULightCamsTestSocketComponent::Tip), 0.01)));
		ASSERT_THAT(IsTrue(State.SocketSource.Get() == Arms));
		Stage.SocketComponent = TEXT("Body");
		Stage.Evaluate(Fixture.Context, &State, Pose);
		ASSERT_THAT(IsTrue(Pose.Pivot.Equals(Body->GetSocketLocation(ULightCamsTestSocketComponent::Tip), 0.01)));
		ASSERT_THAT(IsFalse(State.bWarnedSocket));
	}

	TEST_METHOD(CrouchEnterAndExitFollowTheAcceptedLinearBlend)
	{
		LightCamsTest::FStageFixture Fixture;
		const float Delta = Fixture.Default().CrouchedEyeHeight - Fixture.Default().BaseEyeHeight;
		FLightCamsStage_CrouchOffset Stage;
		FLightCamsCrouchState State;
		// A fresh state takes the stance it first sees: one standing frame, then the crouch blends.
		{ FLightCamsPose Standing; Stage.Evaluate(Fixture.Context, &State, Standing); }
		Fixture.SetCrouched(true);
		for (int32 Frame = 1; Frame <= 15; ++Frame)
		{
			FLightCamsPose Pose;
			Stage.Evaluate(Fixture.Context, &State, Pose);
			const float Expected = Delta * ExpectedFraction(Frame, Stage.BlendMultiplier);
			ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Expected, Pose.Pivot.Z, 0.001f)));
			ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Expected, Pose.Location.Z, 0.001f)));
		}
		Fixture.SetCrouched(false);
		const float Start = State.CurrentOffset;
		for (int32 Frame = 1; Frame <= 15; ++Frame)
		{
			FLightCamsPose Pose;
			Stage.Evaluate(Fixture.Context, &State, Pose);
			ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Start * (1.0f - ExpectedFraction(Frame, Stage.BlendMultiplier)),
				Pose.Pivot.Z, 0.001f)));
		}
	}

	TEST_METHOD(ChangeRestartsFromCurrentOffsetAndDeltaZeroHolds)
	{
		LightCamsTest::FStageFixture Fixture;
		const float Delta = Fixture.Default().CrouchedEyeHeight - Fixture.Default().BaseEyeHeight;
		FLightCamsStage_CrouchOffset Stage;
		FLightCamsCrouchState State;
		// A fresh state takes the stance it first sees: one standing frame, then the crouch blends.
		{ FLightCamsPose Standing; Stage.Evaluate(Fixture.Context, &State, Standing); }
		Fixture.SetCrouched(true);
		FLightCamsPose Pose;
		for (int32 Frame = 0; Frame < 6; ++Frame) { Stage.Evaluate(Fixture.Context, &State, Pose); }
		const float Mid = State.CurrentOffset;
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(0.5f * Delta, Mid, 0.001f)));

		Fixture.Context.DeltaTime = 0.0f;
		Pose = FLightCamsPose();
		Stage.Evaluate(Fixture.Context, &State, Pose);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Mid, Pose.Pivot.Z, 0.0001f)));

		Fixture.Context.DeltaTime = Step;
		Fixture.SetCrouched(false);
		Pose = FLightCamsPose();
		Stage.Evaluate(Fixture.Context, &State, Pose);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Mid * (1.0f - Step * Stage.BlendMultiplier), Pose.Pivot.Z, 0.001f)));
	}

	// A mode pushed while crouched starts at the crouched offset instead of blending down from standing.
	TEST_METHOD(AFreshStateStartsAtTheCurrentStance)
	{
		LightCamsTest::FStageFixture Fixture;
		const float Delta = Fixture.Default().CrouchedEyeHeight - Fixture.Default().BaseEyeHeight;
		FLightCamsStage_CrouchOffset Stage;
		FLightCamsCrouchState State;
		Fixture.SetCrouched(true);
		FLightCamsPose Pose;
		Stage.Evaluate(Fixture.Context, &State, Pose);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Delta, Pose.Pivot.Z, 0.001f), TEXT("a fresh crouch state blended from standing")));
	}

	TEST_METHOD(CrouchStateIsIsolatedPerArena)
	{
		LightCamsTest::FStageFixture Fixture;
		FLightCamsStage_CrouchOffset Stage;
		FLightCamsCrouchState A;
		FLightCamsCrouchState B;
		Fixture.SetCrouched(true);
		FLightCamsPose Pose;
		for (int32 Frame = 0; Frame < 12; ++Frame) { Stage.Evaluate(Fixture.Context, &A, Pose); }
		ASSERT_THAT(IsTrue(A.CurrentOffset < -1.0f));
		ASSERT_THAT(IsTrue(FMath::IsNearlyZero(B.CurrentOffset)));
		Stage.Reset(&A);
		ASSERT_THAT(IsTrue(FMath::IsNearlyZero(A.CurrentOffset)));
	}

	TEST_METHOD(LensWritesValidatedFov)
	{
		FLightCamsStage_Lens Stage;
		FLightCamsPose Pose;
		Pose.FOV = 70.0f;
		Stage.FOV = 55.0f;
		Stage.Evaluate(FLightCamsContext(), nullptr, Pose);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(55.0f, Pose.FOV)));
		for (const float Bad : { 0.0f, -10.0f, 180.0f, 400.0f, NAN })
		{
			Stage.FOV = Bad;
			Stage.Evaluate(FLightCamsContext(), nullptr, Pose);
			ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(55.0f, Pose.FOV)));
		}
	}
};
#endif
