// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "Support/LightCamsTestHelpers.h"

namespace FLightCamsModeHoldSpecPrivate
{
	constexpr float Step = 0.1f;

	struct FFixture
	{
		FLightCamsRuntime Runtime;
		ULightCamsModeAsset* Default = LightCamsTest::MakeMode(0.0f);
		ULightCamsModeAsset* Held = LightCamsTest::MakeMode(10.0f);
		UObject* Requester = NewObject<ULightCamsTestObject>();
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(Default, { Held });

		FFixture()
		{
			Held->MinActiveTime = 0.45f;
			Held->MarkModified();
			Runtime.SetRig(Rig);
			Evaluate();
			Runtime.GetResolver().Request(Requester, Held, 5);
			Evaluate();
		}

		void Evaluate(float DeltaTime = Step)
		{
			FLightCamsPose Pose;
			Runtime.Evaluate(LightCamsTest::Context(DeltaTime), nullptr, Pose);
		}
	};
}

using namespace FLightCamsModeHoldSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsModeHoldSpec, "LightCams.Hold",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(MinActiveTimeKeepsTheModeOnTopAfterItsRequestIsCleared)
	{
		FFixture Fixture;
		ASSERT_THAT(IsTrue(Fixture.Runtime.GetTopMode() == Fixture.Held));
		Fixture.Runtime.GetResolver().Clear(Fixture.Requester);
		Fixture.Evaluate();
		ASSERT_THAT(IsTrue(Fixture.Runtime.GetTopMode() == Fixture.Held));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Fixture.Runtime.GetHoldRemaining(), 0.25f, 0.001f)));
		Fixture.Evaluate();
		Fixture.Evaluate();
		Fixture.Evaluate();
		ASSERT_THAT(IsTrue(Fixture.Runtime.GetTopMode() == Fixture.Held));
		Fixture.Evaluate();
		ASSERT_THAT(IsTrue(Fixture.Runtime.GetTopMode() == Fixture.Default));
	}

	TEST_METHOD(SamePriorityRequestWaitsButAHigherOneInterrupts)
	{
		FFixture Fixture;
		ULightCamsModeAsset* Other = LightCamsTest::MakeMode(20.0f);
		Fixture.Rig->Modes.Add(Other);
		Fixture.Rig->MarkModified();
		UObject* Rival = NewObject<ULightCamsTestObject>();
		Fixture.Runtime.GetResolver().Request(Rival, Other, 5);
		Fixture.Evaluate();
		ASSERT_THAT(IsTrue(Fixture.Runtime.GetTopMode() == Fixture.Held));
		Fixture.Runtime.GetResolver().Request(Rival, Other, 6);
		Fixture.Evaluate();
		ASSERT_THAT(IsTrue(Fixture.Runtime.GetTopMode() == Other));
		ASSERT_THAT(IsTrue(FMath::IsNearlyZero(Fixture.Runtime.GetHoldRemaining())));
	}

	TEST_METHOD(ZeroTimeEvaluationsDoNotRunTheHoldDown)
	{
		FFixture Fixture;
		Fixture.Runtime.GetResolver().Clear(Fixture.Requester);
		for (int32 Frame = 0; Frame < 10; ++Frame) { Fixture.Evaluate(0.0f); }
		ASSERT_THAT(IsTrue(Fixture.Runtime.GetTopMode() == Fixture.Held));
	}

	TEST_METHOD(NegativeMinActiveTimeIsInvalid)
	{
		ULightCamsModeAsset* Mode = LightCamsTest::MakeMode(0.0f);
		Mode->MinActiveTime = -1.0f;
		ASSERT_THAT(IsFalse(Mode->ValidateRuntime().bValid));
	}

	TEST_METHOD(ModeWeightFollowsTheBlend)
	{
		FLightCamsRuntime Runtime;
		ULightCamsModeAsset* Base = LightCamsTest::MakeMode(0.0f);
		ULightCamsModeAsset* Blended = LightCamsTest::MakeMode(10.0f, 1.0f);
		Runtime.SetRig(LightCamsTest::MakeRig(Base, { Blended }));
		FLightCamsPose Pose;
		Runtime.Evaluate(LightCamsTest::Context(Step), nullptr, Pose);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Runtime.GetModeWeight(Base), 1.0f)));
		UObject* Requester = NewObject<ULightCamsTestObject>();
		Runtime.GetResolver().Request(Requester, Blended, 1);
		for (int32 Frame = 0; Frame < 5; ++Frame) { Runtime.Evaluate(LightCamsTest::Context(Step), nullptr, Pose); }
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Runtime.GetModeWeight(Blended), 0.5f, 0.001f)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Runtime.GetModeWeight(Base), 0.5f, 0.001f)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Pose.Location.X, 5.0, 0.01)));
		for (int32 Frame = 0; Frame < 5; ++Frame) { Runtime.Evaluate(LightCamsTest::Context(Step), nullptr, Pose); }
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Runtime.GetModeWeight(Blended), 1.0f, 0.001f)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyZero(Runtime.GetModeWeight(Base), 0.001f)));
	}
};

#endif
