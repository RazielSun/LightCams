// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "Support/LightCamsTestHelpers.h"

TEST_CLASS_WITH_FLAGS(FLightCamsTransitionSpec, "LightCams.Transition",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(ExactPrecedesWildcardThenIncomingBlend)
	{
		ULightCamsModeAsset* A = LightCamsTest::MakeMode(0.0f);
		ULightCamsModeAsset* B = LightCamsTest::MakeMode(100.0f, 1.0f);
		ULightCamsModeAsset* C = LightCamsTest::MakeMode(200.0f, 0.5f);
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(A, { B, C });
		FLightCamsTransition Wildcard;
		Wildcard.To = B;
		Wildcard.BlendTime = 0.8f;
		Rig->Transitions.Add(Wildcard);
		FLightCamsTransition Exact;
		Exact.From = A;
		Exact.To = B;
		Exact.BlendTime = 0.2f;
		Rig->Transitions.Add(Exact);
		FLightCamsRuntime Runtime;
		Runtime.SetRig(Rig);
		FLightCamsPose Pose;
		Runtime.Evaluate(LightCamsTest::Context(0.0f), nullptr, Pose);
		UObject* Requester = NewObject<ULightCamsTestObject>();
		Runtime.GetResolver().Request(Requester, B, 1);
		Runtime.Evaluate(LightCamsTest::Context(0.1f), nullptr, Pose);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(0.5f, Runtime.GetLive().Last().Weight)));

		Runtime.GetResolver().Request(Requester, C, 2);
		Runtime.Evaluate(LightCamsTest::Context(0.1f), nullptr, Pose);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(0.2f, Runtime.GetLive().Last().Weight)));
	}

	TEST_METHOD(UniqueMutualHandOverRunsAfterReset)
	{
		FLightCamsTestStage::ResetCalls = 0;
		FLightCamsTestStage::HandOverCalls = 0;
		const FName Key(TEXT("Pivot"));
		ULightCamsModeAsset* A = LightCamsTest::MakeMode(
			0.0f, 0.0f, ELightCamsTestStateType::State4, true, Key);
		ULightCamsModeAsset* B = LightCamsTest::MakeMode(
			100.0f, 0.0f, ELightCamsTestStateType::State4, true, Key);
		FLightCamsRuntime Runtime;
		Runtime.SetRig(LightCamsTest::MakeRig(A, { B }));
		FLightCamsPose Pose;
		Runtime.Evaluate(LightCamsTest::Context(0.1f), nullptr, Pose);
		UObject* Requester = NewObject<ULightCamsTestObject>();
		Runtime.GetResolver().Request(Requester, B, 1);
		ASSERT_THAT(IsTrue(Runtime.Evaluate(LightCamsTest::Context(0.0f), nullptr, Pose)));
		ASSERT_THAT(AreEqual(1, FLightCamsTestStage::HandOverCalls));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(101.0f, Pose.Location.X)));
		ASSERT_THAT(AreEqual(2, FLightCamsTestStage::ResetCalls));
	}
};
#endif
