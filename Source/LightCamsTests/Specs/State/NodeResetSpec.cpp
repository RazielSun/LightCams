// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "Support/LightCamsTestHelpers.h"

TEST_CLASS_WITH_FLAGS(FLightCamsNodeResetSpec, "LightCams.State.NodeReset",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	/** LCR-11: a stateful stage without a Reset of its own still starts over on a reset (a cut, a teleport, a push). */
	TEST_METHOD(AStageWithoutItsOwnResetStartsOver)
	{
		ULightCamsModeAsset* Mode = NewObject<ULightCamsModeAsset>();
		Mode->Stages.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsTestPlainStateStage>());
		FLightCamsRuntime Runtime;
		Runtime.SetRig(LightCamsTest::MakeRig(Mode));
		FLightCamsPose Pose;
		for (int32 Frame = 0; Frame < 3; ++Frame) { ASSERT_THAT(IsTrue(Runtime.Evaluate(LightCamsTest::Context(0.1f), nullptr, Pose))); }
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Pose.Location.X, 3.0)));
		Runtime.RequestReset();
		ASSERT_THAT(IsTrue(Runtime.Evaluate(LightCamsTest::Context(0.1f), nullptr, Pose)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Pose.Location.X, 1.0), *FString::Printf(TEXT("the state survived the reset: X %.0f"), Pose.Location.X)));
	}

	/** LCR-11: the typed state access refuses another node's state type (in builds with checks). */
	TEST_METHOD(TypedStateAccessMatchesTheDeclaredType)
	{
		FLightCamsTestPlainStateStage Stage;
		FLightCamsTestPlainState State;
		ASSERT_THAT(IsTrue(Stage.GetState<FLightCamsTestPlainState>(&State) == &State));
		ASSERT_THAT(IsNull(Stage.GetState<FLightCamsTestPlainState>(static_cast<void*>(nullptr))));
	}
};

#endif