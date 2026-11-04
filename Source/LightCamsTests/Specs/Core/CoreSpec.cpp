// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "LightCamsRuntime.h"

TEST_CLASS_WITH_FLAGS(FLightCamsCoreSpec, "LightCams.Core", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(PoseBlendAndFinite)
	{
		FLightCamsPose A; A.Location = FVector(1,2,3); A.Pivot = FVector(4,5,6); A.Rotation = FRotator(0,170,0); A.FOV = 70;
		FLightCamsPose B; B.Location = FVector(11,12,13); B.Pivot = FVector(14,15,16); B.Rotation = FRotator(0,-170,0); B.FOV = 90;
		ASSERT_THAT(IsTrue(FLightCamsPose::Blend(A,B,0).Location == A.Location)); ASSERT_THAT(IsTrue(FLightCamsPose::Blend(A,B,1).Location == B.Location));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(180.f, FMath::Abs(FLightCamsPose::Blend(A,B,.5f).Rotation.Yaw), .01f))); A.FOV = NAN; ASSERT_THAT(IsFalse(A.IsFinite()));
	}
	TEST_METHOD(ParamsRejectBadAndReset)
	{
		FLightCamsParams Params; ASSERT_THAT(IsFalse(Params.Set(FGameplayTag(), 1))); ASSERT_THAT(IsFalse(Params.Set(TAG_LightCams_Param_Shoulder, NAN)));
		ASSERT_THAT(IsTrue(Params.Set(TAG_LightCams_Param_Shoulder, 1))); ASSERT_THAT(IsTrue(Params.Set(TAG_LightCams_Param_Shoulder, 2))); ASSERT_THAT(AreEqual(1, Params.Num())); ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(2.f, Params.Get(TAG_LightCams_Param_Shoulder), .001f))); Params.Reset(); ASSERT_THAT(AreEqual(0, Params.Num()));
	}
};
#endif
