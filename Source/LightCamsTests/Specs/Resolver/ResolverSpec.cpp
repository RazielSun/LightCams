// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "Support/LightCamsTestHelpers.h"

TEST_CLASS_WITH_FLAGS(FLightCamsResolverSpec, "LightCams.Resolver",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(ReplacementPriorityAndSerialAreDeterministic)
	{
		FLightCamsResolver Resolver;
		UObject* FirstRequester = NewObject<ULightCamsTestObject>();
		UObject* SecondRequester = NewObject<ULightCamsTestObject>();
		ULightCamsModeAsset* A = LightCamsTest::MakeMode(10.0f);
		ULightCamsModeAsset* B = LightCamsTest::MakeMode(20.0f);
		ULightCamsModeAsset* C = LightCamsTest::MakeMode(30.0f);
		ASSERT_THAT(IsTrue(Resolver.Request(FirstRequester, A, 5)));
		ASSERT_THAT(IsTrue(Resolver.Request(SecondRequester, B, 5)));
		ASSERT_THAT(IsTrue(Resolver.Resolve(nullptr, C) == B));
		ASSERT_THAT(IsTrue(Resolver.Request(FirstRequester, C, 6)));
		ASSERT_THAT(AreEqual(2, Resolver.Num()));
		ASSERT_THAT(IsTrue(Resolver.Resolve(nullptr, A) == C));
	}

	TEST_METHOD(InvalidInputCannotReplaceAnExistingRow)
	{
		FLightCamsResolver Resolver;
		UObject* Requester = NewObject<ULightCamsTestObject>();
		ULightCamsModeAsset* Valid = LightCamsTest::MakeMode(10.0f);
		ULightCamsModeAsset* Invalid = NewObject<ULightCamsModeAsset>();
		ASSERT_THAT(IsTrue(Resolver.Request(Requester, Valid, 1)));
		ASSERT_THAT(IsFalse(Resolver.Request(Requester, Invalid, 100)));
		ASSERT_THAT(IsFalse(Resolver.Request(nullptr, Valid, 100)));
		ASSERT_THAT(AreEqual(1, Resolver.Num()));
		ASSERT_THAT(IsTrue(Resolver.Resolve(nullptr, nullptr) == Valid));
	}

	TEST_METHOD(WeakRowsPruneAndResolutionFallsBackThroughRigThenBuiltIn)
	{
		FLightCamsResolver Resolver;
		ULightCamsModeAsset* Default = LightCamsTest::MakeMode(10.0f);
		ULightCamsModeAsset* BuiltIn = LightCamsTest::MakeMode(20.0f);
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(Default, { BuiltIn });
		UObject* Requester = NewObject<ULightCamsTestObject>();
		ASSERT_THAT(IsTrue(Resolver.Request(Requester, BuiltIn, 1)));
		Requester->MarkAsGarbage();
		ASSERT_THAT(IsTrue(Resolver.Resolve(Rig, BuiltIn) == Default));
		ASSERT_THAT(AreEqual(0, Resolver.Num()));

		Rig->DefaultMode = NewObject<ULightCamsModeAsset>();
		LightCamsInvalidateValidation();
		ASSERT_THAT(IsTrue(Resolver.Resolve(Rig, BuiltIn) == BuiltIn));
		ASSERT_THAT(IsTrue(Resolver.Resolve(Rig, BuiltIn) == BuiltIn));
	}

	TEST_METHOD(InvalidRequestedModeIsSkippedWithoutDeletingTheRow)
	{
		FLightCamsResolver Resolver;
		UObject* Requester = NewObject<ULightCamsTestObject>();
		ULightCamsModeAsset* Requested = LightCamsTest::MakeMode(10.0f);
		ULightCamsModeAsset* Default = LightCamsTest::MakeMode(20.0f);
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(Default, { Requested });
		ASSERT_THAT(IsTrue(Resolver.Request(Requester, Requested, 1)));
		Requested->BlendIn = -1.0f;
		// Runtime edits of validated assets announce themselves; editor edits do it in PostEditChangeProperty.
		LightCamsInvalidateValidation();
		ASSERT_THAT(IsTrue(Resolver.Resolve(Rig, nullptr) == Default));
		ASSERT_THAT(AreEqual(1, Resolver.Num()));
	}
};
#endif
