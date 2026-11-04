// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "Support/LightCamsTestHelpers.h"

TEST_CLASS_WITH_FLAGS(FLightCamsStackSpec, "LightCams.Stack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(FixedDeltaBlendCoversOldModeAndRetainsItsCache)
	{
		FLightCamsRuntime Runtime;
		ULightCamsModeAsset* A = LightCamsTest::MakeMode(0.0f);
		ULightCamsModeAsset* B = LightCamsTest::MakeMode(100.0f, 1.0f);
		Runtime.SetRig(LightCamsTest::MakeRig(A));
		FLightCamsPose Pose;
		ASSERT_THAT(IsTrue(Runtime.Evaluate(LightCamsTest::Context(0.0f), nullptr, Pose)));
		UObject* Requester = NewObject<ULightCamsTestObject>();
		Runtime.GetResolver().Request(Requester, B, 1);
		ASSERT_THAT(IsTrue(Runtime.Evaluate(LightCamsTest::Context(0.25f), nullptr, Pose)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(25.0, Pose.Location.X)));
		ASSERT_THAT(IsTrue(Runtime.Evaluate(LightCamsTest::Context(0.25f), nullptr, Pose)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(50.0, Pose.Location.X)));
		ASSERT_THAT(IsTrue(Runtime.Evaluate(LightCamsTest::Context(0.5f), nullptr, Pose)));
		ASSERT_THAT(AreEqual(1, Runtime.GetLive().Num()));
		FLightCamsMemoryProbe Probe;
		Runtime.GetMemoryProbe(Probe);
		ASSERT_THAT(AreEqual(2, Probe.CachedModeNum));
	}

	TEST_METHOD(RePushUsesCurrentTotalContributionWithoutResettingState)
	{
		FLightCamsTestStage::ResetCalls = 0;
		FLightCamsRuntime Runtime;
		ULightCamsModeAsset* A = LightCamsTest::MakeMode(0.0f);
		ULightCamsModeAsset* B = LightCamsTest::MakeMode(100.0f, 1.0f, ELightCamsTestStateType::State4);
		ULightCamsModeAsset* C = LightCamsTest::MakeMode(200.0f, 1.0f);
		Runtime.SetRig(LightCamsTest::MakeRig(A));
		FLightCamsPose Pose;
		Runtime.Evaluate(LightCamsTest::Context(0.0f), nullptr, Pose);
		UObject* BRequester = NewObject<ULightCamsTestObject>();
		UObject* CRequester = NewObject<ULightCamsTestObject>();
		Runtime.GetResolver().Request(BRequester, B, 1);
		Runtime.Evaluate(LightCamsTest::Context(0.2f), nullptr, Pose);
		Runtime.GetResolver().Request(CRequester, C, 2);
		Runtime.Evaluate(LightCamsTest::Context(0.25f), nullptr, Pose);
		const int32 ResetsBeforeRepush = FLightCamsTestStage::ResetCalls;
		Runtime.GetResolver().Request(BRequester, B, 3);
		ASSERT_THAT(IsTrue(Runtime.Evaluate(LightCamsTest::Context(0.0f), nullptr, Pose)));
		ASSERT_THAT(IsTrue(Runtime.GetTopMode() == B));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(0.3375f, Runtime.GetLive().Last().Weight, 0.0001f)));
		ASSERT_THAT(AreEqual(ResetsBeforeRepush, FLightCamsTestStage::ResetCalls));
	}

	TEST_METHOD(NinthModeGrowsCacheAndRemainsValid)
	{
		TestRunner->AddExpectedError(TEXT("mode cache grew beyond"), EAutomationExpectedErrorFlags::Contains, 1);
		FLightCamsRuntime Runtime;
		ULightCamsModeAsset* First = LightCamsTest::MakeMode(0.0f);
		Runtime.SetRig(LightCamsTest::MakeRig(First));
		FLightCamsPose Pose;
		Runtime.Evaluate(LightCamsTest::Context(0.01f), nullptr, Pose);
		UObject* Requester = NewObject<ULightCamsTestObject>();
		for (int32 Index = 1; Index < 9; ++Index)
		{
			ULightCamsModeAsset* Mode = LightCamsTest::MakeMode(static_cast<float>(Index));
			ASSERT_THAT(IsTrue(Runtime.GetResolver().Request(Requester, Mode, Index)));
			ASSERT_THAT(IsTrue(Runtime.Evaluate(LightCamsTest::Context(0.01f), nullptr, Pose)));
		}
		FLightCamsMemoryProbe Probe;
		Runtime.GetMemoryProbe(Probe);
		ASSERT_THAT(AreEqual(9, Probe.CachedModeNum));
		ASSERT_THAT(IsTrue(Probe.CachedModeCapacity >= 9));
	}

	TEST_METHOD(ZeroDeltaDoesNotAdvanceStateAndNaNDoesNotMutateRuntime)
	{
		FLightCamsRuntime Runtime;
		ULightCamsModeAsset* Mode = LightCamsTest::MakeMode(
			10.0f, 0.0f, ELightCamsTestStateType::State4);
		Runtime.SetRig(LightCamsTest::MakeRig(Mode));
		FLightCamsPose Pose;
		ASSERT_THAT(IsTrue(Runtime.Evaluate(LightCamsTest::Context(0.0f), nullptr, Pose)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(10.0, Pose.Location.X)));
		ASSERT_THAT(IsTrue(Runtime.Evaluate(LightCamsTest::Context(0.1f), nullptr, Pose)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(11.0, Pose.Location.X)));
		ASSERT_THAT(IsTrue(Runtime.Evaluate(LightCamsTest::Context(0.0f), nullptr, Pose)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(11.0, Pose.Location.X)));
		const uint64 Evaluations = Runtime.GetCounters().Evaluations;
		const int32 Live = Runtime.GetLive().Num();
		ASSERT_THAT(IsFalse(Runtime.Evaluate(LightCamsTest::Context(NAN), nullptr, Pose)));
		ASSERT_THAT(AreEqual(Evaluations, Runtime.GetCounters().Evaluations));
		ASSERT_THAT(AreEqual(Live, Runtime.GetLive().Num()));
	}

	TEST_METHOD(EaseBlendShapesWeightAndRePushResumesFromTheSameWeight)
	{
		ULightCamsModeAsset* A = LightCamsTest::MakeMode(0.0f);
		ULightCamsModeAsset* B = LightCamsTest::MakeMode(100.0f, 1.0f);
		B->BlendFunction = ELightCamsBlendFunction::EaseOut;
		B->BlendExponent = 2.0f;
		FLightCamsRuntime Runtime;
		Runtime.SetRig(LightCamsTest::MakeRig(A));
		FLightCamsPose Pose;
		Runtime.Evaluate(LightCamsTest::Context(0.0f), nullptr, Pose);
		UObject* Requester = NewObject<ULightCamsTestObject>();
		Runtime.GetResolver().Request(Requester, B, 1);
		Runtime.Evaluate(LightCamsTest::Context(0.5f), nullptr, Pose);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(0.75f, Runtime.GetLive().Last().Weight, 0.0001f)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(75.0, Pose.Location.X, 0.01)));

		Runtime.GetResolver().Request(Requester, A, 2);
		Runtime.Evaluate(LightCamsTest::Context(0.0f), nullptr, Pose);
		Runtime.GetResolver().Request(Requester, B, 3);
		Runtime.Evaluate(LightCamsTest::Context(0.0f), nullptr, Pose);
		const FLightCamsLiveEntry& Top = Runtime.GetLive().Last();
		ASSERT_THAT(IsTrue(Top.Mode == B));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(1.0f - FMath::Square(1.0f - Top.Alpha), Top.Weight, 0.001f)));
	}
};

#endif
