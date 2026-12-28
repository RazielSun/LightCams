// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "LightCamsStages.h"
#include "Support/LightCamsStageFixture.h"
#include "Support/LightCamsTestHelpers.h"

namespace FLightCamsPitchSpecPrivate
{
	constexpr float Step = 1.0f / 60.0f;

	ULightCamsModeAsset* MakeLimitedMode(float Min, float Max)
	{
		ULightCamsModeAsset* Mode = LightCamsTest::MakeMode(0.0f);
		Mode->PitchMin = Min;
		Mode->PitchMax = Max;
		return Mode;
	}

	/** A runtime resting on mode A with the manager already advanced once, so the effective limits are A's. */
	struct FSetup
	{
		FLightCamsRuntime Runtime;
		ULightCamsModeAsset* A;
		ULightCamsModeAsset* B;
		UObject* Requester = NewObject<ULightCamsTestObject>();
		FLightCamsPose Pose;

		FSetup(float AMin, float AMax, float BMin, float BMax, float Speed = 180.0f)
			: A(MakeLimitedMode(AMin, AMax)), B(MakeLimitedMode(BMin, BMax))
		{
			ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(A, { B });
			Rig->PitchLimitBlendSpeed = Speed;
			Runtime.SetRig(Rig);
			Runtime.Evaluate(LightCamsTest::Context(0.0f), nullptr, Pose);
			Runtime.AdvancePitchLimits(Step, 1);
			Runtime.GetResolver().Request(Requester, B, 1);
			Runtime.Evaluate(LightCamsTest::Context(Step), nullptr, Pose);
		}
	};
}

using namespace FLightCamsPitchSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsPitchSpec, "LightCams.Pitch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(NarrowingMovesExactlyThreeDegreesPerSixtiethAtRigSpeed)
	{
		FSetup Setup(-89.0f, 89.0f, -60.0f, 60.0f);
		ASSERT_THAT(IsTrue(Setup.Runtime.GetDesiredPitchLimits() == FLightCamsPitchLimits{ -60.0f, 60.0f }));
		ASSERT_THAT(IsTrue(Setup.Runtime.GetEffectivePitchLimits() == FLightCamsPitchLimits{ -89.0f, 89.0f }));
		ASSERT_THAT(IsTrue(Setup.Runtime.AdvancePitchLimits(Step, 2)));
		ASSERT_THAT(IsTrue(Setup.Runtime.GetEffectivePitchLimits() == FLightCamsPitchLimits{ -86.0f, 86.0f }));
		ASSERT_THAT(IsTrue(Setup.Runtime.AdvancePitchLimits(Step, 3)));
		ASSERT_THAT(IsTrue(Setup.Runtime.GetEffectivePitchLimits() == FLightCamsPitchLimits{ -83.0f, 83.0f }));
	}

	TEST_METHOD(ArrivalLandsOnTheDesiredLimitWithoutOvershoot)
	{
		FSetup Setup(-89.0f, 89.0f, -60.0f, 60.0f);
		for (uint64 Frame = 2; Frame < 40; ++Frame)
		{
			Setup.Runtime.AdvancePitchLimits(Step, Frame);
			ASSERT_THAT(IsTrue(Setup.Runtime.GetEffectivePitchLimits().Max >= 60.0f));
		}
		ASSERT_THAT(IsTrue(Setup.Runtime.GetEffectivePitchLimits() == FLightCamsPitchLimits{ -60.0f, 60.0f }));
	}

	TEST_METHOD(WideningMovesAtTheSameRate)
	{
		FSetup Setup(-30.0f, 30.0f, -89.0f, 89.0f);
		ASSERT_THAT(IsTrue(Setup.Runtime.AdvancePitchLimits(Step, 2)));
		ASSERT_THAT(IsTrue(Setup.Runtime.GetEffectivePitchLimits() == FLightCamsPitchLimits{ -33.0f, 33.0f }));
	}

	TEST_METHOD(AnEngineFrameAdvancesAtMostOnce)
	{
		FSetup Setup(-89.0f, 89.0f, -60.0f, 60.0f);
		ASSERT_THAT(IsTrue(Setup.Runtime.AdvancePitchLimits(Step, 2)));
		ASSERT_THAT(IsFalse(Setup.Runtime.AdvancePitchLimits(Step, 2)));
		ASSERT_THAT(IsFalse(Setup.Runtime.AdvancePitchLimits(1.0f, 2)));
		ASSERT_THAT(IsTrue(Setup.Runtime.GetEffectivePitchLimits() == FLightCamsPitchLimits{ -86.0f, 86.0f }));
	}

	TEST_METHOD(FirstUseAndNonPositiveSpeedSnap)
	{
		FLightCamsRuntime First;
		First.SetRig(LightCamsTest::MakeRig(MakeLimitedMode(-40.0f, 20.0f)));
		FLightCamsPose Pose;
		First.Evaluate(LightCamsTest::Context(0.0f), nullptr, Pose);
		ASSERT_THAT(IsTrue(First.AdvancePitchLimits(Step, 7)));
		ASSERT_THAT(IsTrue(First.GetEffectivePitchLimits() == FLightCamsPitchLimits{ -40.0f, 20.0f }));

		FSetup Snap(-89.0f, 89.0f, -60.0f, 60.0f, 0.0f);
		ASSERT_THAT(IsTrue(Snap.Runtime.AdvancePitchLimits(Step, 2)));
		ASSERT_THAT(IsTrue(Snap.Runtime.GetEffectivePitchLimits() == FLightCamsPitchLimits{ -60.0f, 60.0f }));
	}

	TEST_METHOD(InvalidDeltaChangesNothingAndDoesNotConsumeTheFrame)
	{
		FSetup Setup(-89.0f, 89.0f, -60.0f, 60.0f);
		ASSERT_THAT(IsFalse(Setup.Runtime.AdvancePitchLimits(NAN, 2)));
		ASSERT_THAT(IsFalse(Setup.Runtime.AdvancePitchLimits(-Step, 2)));
		ASSERT_THAT(IsFalse(Setup.Runtime.AdvancePitchLimits(std::numeric_limits<float>::infinity(), 2)));
		ASSERT_THAT(IsTrue(Setup.Runtime.GetEffectivePitchLimits() == FLightCamsPitchLimits{ -89.0f, 89.0f }));
		ASSERT_THAT(IsTrue(Setup.Runtime.AdvancePitchLimits(Step, 2)));
		ASSERT_THAT(IsTrue(Setup.Runtime.GetEffectivePitchLimits() == FLightCamsPitchLimits{ -86.0f, 86.0f }));
	}

	TEST_METHOD(WithoutAManagerThePictureFollowsTheResolvedMode)
	{
		FLightCamsRuntime Runtime;
		Runtime.SetRig(LightCamsTest::MakeRig(MakeLimitedMode(-20.0f, 35.0f)));
		FLightCamsPose Pose;
		Runtime.Evaluate(LightCamsTest::Context(Step), nullptr, Pose);
		ASSERT_THAT(IsTrue(Runtime.GetEffectivePitchLimits() == FLightCamsPitchLimits{ -20.0f, 35.0f }));
	}

	TEST_METHOD(ARequestAfterTheManagerChangesControlNextFrameWhileThePictureStaysInsideThisFrameBounds)
	{
		LightCamsTest::FStageFixture Fixture;
		ULightCamsModeAsset* A = LightCamsTest::MakeMode(0.0f);
		ULightCamsModeAsset* B = LightCamsTest::MakeMode(0.0f);
		for (ULightCamsModeAsset* Mode : { A, B })
		{
			Mode->Stages.Reset();
			Mode->Stages.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsStage_Pivot>());
		}
		B->PitchMin = -60.0f;
		B->PitchMax = 60.0f;
		FLightCamsRuntime Runtime;
		Runtime.SetRig(LightCamsTest::MakeRig(A, { B }));
		FLightCamsContext Context = Fixture.Context;
		Context.ControlRotation = FRotator(85.0, 10.0, 0.0);
		FLightCamsPose Pose;
		ASSERT_THAT(IsTrue(Runtime.Evaluate(Context, nullptr, Pose)));
		Runtime.AdvancePitchLimits(Context.DeltaTime, 1);

		// Frame 2: the manager ran first with A on top; the request lands afterwards, during camera evaluation.
		Runtime.AdvancePitchLimits(Context.DeltaTime, 2);
		UObject* Requester = NewObject<ULightCamsTestObject>();
		Runtime.GetResolver().Request(Requester, B, 1);
		ASSERT_THAT(IsTrue(Runtime.Evaluate(Context, nullptr, Pose)));
		ASSERT_THAT(IsTrue(Runtime.GetDesiredPitchLimits() == FLightCamsPitchLimits{ -60.0f, 60.0f }));
		ASSERT_THAT(IsTrue(Runtime.GetEffectivePitchLimits() == FLightCamsPitchLimits{ -89.0f, 89.0f }));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(85.0, Pose.Rotation.Pitch)));

		// Later frames: the effective bound closes in at the rig speed and the picture never exceeds it.
		for (uint64 Frame = 3; Frame < 20; ++Frame)
		{
			Runtime.AdvancePitchLimits(Context.DeltaTime, Frame);
			const FLightCamsPitchLimits Effective = Runtime.GetEffectivePitchLimits();
			ASSERT_THAT(IsTrue(Runtime.Evaluate(Context, nullptr, Pose)));
			ASSERT_THAT(IsTrue(Pose.Rotation.Pitch <= Effective.Max + 1.0e-4));
			ASSERT_THAT(IsTrue(Pose.Rotation.Pitch >= Effective.Min - 1.0e-4));
		}
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(60.0, Pose.Rotation.Pitch, 1.0e-3)));
	}
};
#endif
