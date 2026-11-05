// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "LightCamsParams.h"
#include "Support/LightCamsTestHelpers.h"

TEST_CLASS_WITH_FLAGS(FLightCamsParamsSpec, "LightCams.Params.Sources",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(OverridesMixOverTheBaseAndLeaveItWhenTheyGo)
	{
		FLightCamsParamTable Table;
		UObject* Hint = NewObject<ULightCamsTestObject>();
		Table.SetBase(TAG_LightCams_Param_Zoom, 2.0f);
		Table.SetOverride(Hint, TAG_LightCams_Param_Zoom, 4.0f, 0.5f, 1.0f);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Table.Get().Get(TAG_LightCams_Param_Zoom), 3.0f)));
		Table.ClearOverrides(Hint);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Table.Get().Get(TAG_LightCams_Param_Zoom), 2.0f)));
	}

	TEST_METHOD(WithoutABaseTheOverrideMixesFromItsBelowValue)
	{
		FLightCamsParamTable Table;
		UObject* Hint = NewObject<ULightCamsTestObject>();
		Table.SetOverride(Hint, TAG_LightCams_Param_Zoom, 3.0f, 0.25f, 1.0f);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Table.Get().Get(TAG_LightCams_Param_Zoom), 1.5f)));
		Table.ClearOverride(Hint, TAG_LightCams_Param_Zoom);
		ASSERT_THAT(IsTrue(Table.Get().Find(TAG_LightCams_Param_Zoom) == nullptr));
	}

	TEST_METHOD(HigherPriorityAppliesLaterAndEqualPriorityKeepsItsOrder)
	{
		FLightCamsParamTable Table;
		UObject* Low = NewObject<ULightCamsTestObject>();
		UObject* High = NewObject<ULightCamsTestObject>();
		UObject* Later = NewObject<ULightCamsTestObject>();
		Table.SetOverride(High, TAG_LightCams_Param_Shoulder, 5.0f, 1.0f, 0.0f, 2);
		Table.SetOverride(Low, TAG_LightCams_Param_Shoulder, 1.0f, 1.0f, 0.0f, 1);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Table.Get().Get(TAG_LightCams_Param_Shoulder), 5.0f)));
		Table.SetOverride(Later, TAG_LightCams_Param_Shoulder, 7.0f, 1.0f, 0.0f, 2);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Table.Get().Get(TAG_LightCams_Param_Shoulder), 7.0f)));
		// Updating the older override does not move it above the newer one.
		Table.SetOverride(High, TAG_LightCams_Param_Shoulder, 6.0f, 1.0f, 0.0f, 2);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Table.Get().Get(TAG_LightCams_Param_Shoulder), 7.0f)));
		TArray<FLightCamsParamOverride> Order;
		Table.GetOverrides(Order);
		ASSERT_THAT(AreEqual(3, Order.Num()));
		ASSERT_THAT(IsTrue(Order[0].Source.Get() == Low && Order[2].Source.Get() == Later));
	}

	TEST_METHOD(ADestroyedSourceTakesItsOverrideWithIt)
	{
		FLightCamsParamTable Table;
		UObject* Hint = NewObject<ULightCamsTestObject>();
		Table.SetBase(TAG_LightCams_Param_Zoom, 1.0f);
		Table.SetOverride(Hint, TAG_LightCams_Param_Zoom, 3.0f);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Table.Get().Get(TAG_LightCams_Param_Zoom), 3.0f)));
		Hint->MarkAsGarbage();
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Table.Get().Get(TAG_LightCams_Param_Zoom), 1.0f)));
	}
};

#endif
