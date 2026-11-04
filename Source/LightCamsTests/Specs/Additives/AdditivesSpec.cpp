// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "LightCamsAdditives.h"
#include "Support/LightCamsTestHelpers.h"

namespace FLightCamsAdditivesSpecPrivate
{
	constexpr float Step = 1.0f / 60.0f;

	ULightCamsRigAsset* MakeKickRig(ULightCamsModeAsset* Mode)
	{
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(Mode);
		Rig->Additives.Add(TInstancedStruct<FLightCamsAdditive>::Make<FLightCamsAdditive_ViewKick>());
		Rig->Additives.Add(TInstancedStruct<FLightCamsAdditive>::Make<FLightCamsAdditive_FovPunch>());
		return Rig;
	}

	FLightCamsPose Evaluate(FLightCamsRuntime& Runtime, float DeltaTime, const FRotator& Control = FRotator::ZeroRotator)
	{
		FLightCamsContext Context = LightCamsTest::Context(DeltaTime);
		Context.ControlRotation = Control;
		FLightCamsPose Pose;
		Runtime.Evaluate(Context, nullptr, Pose);
		return Pose;
	}
}

using namespace FLightCamsAdditivesSpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsAdditivesSpec, "LightCams.Additives",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(KickPeaksAtTheRequestedAngleThenDecaysToExactRest)
	{
		FLightCamsRuntime Runtime;
		Runtime.SetRig(MakeKickRig(LightCamsTest::MakeMode(0.0f)));
		Evaluate(Runtime, 0.0f);
		ASSERT_THAT(IsTrue(Runtime.AddViewKick(FRotator(10.0, 0.0, 0.0))));
		double Peak = 0.0;
		for (int32 Frame = 0; Frame < 30; ++Frame)
		{
			Peak = FMath::Max(Peak, static_cast<double>(Evaluate(Runtime, Step).Rotation.Pitch));
		}
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(10.0, Peak, 0.1)));
		FLightCamsPose Last;
		for (int32 Frame = 0; Frame < 90; ++Frame)
		{
			const double Before = Evaluate(Runtime, Step).Rotation.Pitch;
			Last = Evaluate(Runtime, Step);
			ASSERT_THAT(IsTrue(Last.Rotation.Pitch <= Before + 1.0e-9));
		}
		ASSERT_THAT(IsTrue(Last.Rotation.Pitch == 0.0));
	}

	TEST_METHOD(DecayDoesNotDependOnHowTimeIsSplit)
	{
		FLightCamsRuntime Coarse;
		FLightCamsRuntime Fine;
		Coarse.SetRig(MakeKickRig(LightCamsTest::MakeMode(0.0f)));
		Fine.SetRig(MakeKickRig(LightCamsTest::MakeMode(0.0f)));
		Evaluate(Coarse, 0.0f);
		Evaluate(Fine, 0.0f);
		Coarse.AddViewKick(FRotator(8.0, -4.0, 0.0));
		Fine.AddViewKick(FRotator(8.0, -4.0, 0.0));
		const FLightCamsPose A = Evaluate(Coarse, 0.2f);
		FLightCamsPose B;
		for (int32 Frame = 0; Frame < 20; ++Frame) { B = Evaluate(Fine, 0.01f); }
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(A.Rotation.Pitch, B.Rotation.Pitch, 0.001)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(A.Rotation.Yaw, B.Rotation.Yaw, 0.001)));
	}

	TEST_METHOD(ZeroDeltaKeepsImpulsesPendingAndTheNextStepConsumesThemOnce)
	{
		FLightCamsRuntime Runtime;
		Runtime.SetRig(MakeKickRig(LightCamsTest::MakeMode(0.0f)));
		Evaluate(Runtime, 0.0f);
		Runtime.AddViewKick(FRotator(10.0, 0.0, 0.0));
		Runtime.AddFovPunch(5.0f);
		ASSERT_THAT(IsTrue(Evaluate(Runtime, 0.0f).Rotation.Pitch == 0.0));
		ASSERT_THAT(IsTrue(Evaluate(Runtime, 0.0f).FOV == 90.0f));
		double Peak = 0.0;
		for (int32 Frame = 0; Frame < 30; ++Frame)
		{
			Peak = FMath::Max(Peak, static_cast<double>(Evaluate(Runtime, Step).Rotation.Pitch));
		}
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(10.0, Peak, 0.1)));
	}

	TEST_METHOD(NonFiniteInputIsRejectedAndLeavesNoTrace)
	{
		FLightCamsRuntime Runtime;
		Runtime.SetRig(MakeKickRig(LightCamsTest::MakeMode(0.0f)));
		Evaluate(Runtime, 0.0f);
		ASSERT_THAT(IsFalse(Runtime.AddViewKick(FRotator(NAN, 0.0, 0.0))));
		ASSERT_THAT(IsFalse(Runtime.AddFovPunch(std::numeric_limits<float>::infinity())));
		ASSERT_THAT(IsFalse(Runtime.AddFovPunch(NAN)));
		const FLightCamsPose Pose = Evaluate(Runtime, Step);
		ASSERT_THAT(IsTrue(Pose.Rotation.Pitch == 0.0 && Pose.FOV == 90.0f));
	}

	TEST_METHOD(FovPunchSamplesTheNormalizedCurveExactly)
	{
		FLightCamsRuntime Runtime;
		ULightCamsRigAsset* Rig = MakeKickRig(LightCamsTest::MakeMode(0.0f));
		FLightCamsAdditive_FovPunch* Punch = Rig->Additives[1].GetMutablePtr<FLightCamsAdditive_FovPunch>();
		Punch->Duration = 0.5f;
		Runtime.SetRig(Rig);
		Evaluate(Runtime, 0.0f);
		ASSERT_THAT(IsTrue(Runtime.AddFovPunch(8.0f)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(90.0f + 8.0f * 0.75f, Evaluate(Runtime, 0.125f).FOV, 1.0e-4f)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(90.0f + 8.0f * 0.5f, Evaluate(Runtime, 0.125f).FOV, 1.0e-4f)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(90.0f + 8.0f * 0.25f, Evaluate(Runtime, 0.125f).FOV, 1.0e-4f)));
		ASSERT_THAT(IsTrue(Evaluate(Runtime, 0.125f).FOV == 90.0f));
		ASSERT_THAT(IsTrue(Evaluate(Runtime, Step).FOV == 90.0f));
	}

	TEST_METHOD(FovPunchFollowsAnAuthoredCurveShape)
	{
		FLightCamsRuntime Runtime;
		ULightCamsRigAsset* Rig = MakeKickRig(LightCamsTest::MakeMode(0.0f));
		FLightCamsAdditive_FovPunch* Punch = Rig->Additives[1].GetMutablePtr<FLightCamsAdditive_FovPunch>();
		Punch->Duration = 1.0f;
		FRichCurve* Rich = Punch->Curve.GetRichCurve();
		Rich->Reset();
		Rich->AddKey(0.0f, 0.0f);
		Rich->AddKey(0.5f, 1.0f);
		Rich->AddKey(1.0f, 0.0f);
		for (FRichCurveKey& Key : Rich->Keys) { Key.InterpMode = RCIM_Linear; }
		Runtime.SetRig(Rig);
		Evaluate(Runtime, 0.0f);
		Runtime.AddFovPunch(10.0f);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(95.0f, Evaluate(Runtime, 0.25f).FOV, 1.0e-4f)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(100.0f, Evaluate(Runtime, 0.25f).FOV, 1.0e-4f)));
	}

	TEST_METHOD(BasePoseKeepsTheUnkickedViewWhileTheFinalPoseDiverges)
	{
		FLightCamsRuntime Runtime;
		Runtime.SetRig(MakeKickRig(LightCamsTest::MakeMode(0.0f)));
		const FRotator Control(12.0, 34.0, 0.0);
		FLightCamsContext Context = LightCamsTest::Context(Step);
		Context.ControlRotation = Control;
		FLightCamsPose Final;
		ASSERT_THAT(IsTrue(Runtime.Evaluate(Context, nullptr, Final)));
		Runtime.AddViewKick(FRotator(6.0, 3.0, 0.0));
		Runtime.AddFovPunch(4.0f);
		ASSERT_THAT(IsTrue(Runtime.Evaluate(Context, nullptr, Final)));
		FLightCamsPose Base;
		ASSERT_THAT(IsTrue(Runtime.TryGetBasePose(Base)));
		ASSERT_THAT(IsTrue(Base.Rotation == FRotator::ZeroRotator));
		ASSERT_THAT(IsTrue(Base.FOV == 90.0f));
		ASSERT_THAT(IsTrue(Final.Rotation.Pitch > 0.0 && Final.Rotation.Yaw > 0.0));
		ASSERT_THAT(IsTrue(Final.FOV > 90.0f));
		ASSERT_THAT(IsTrue(Context.ControlRotation == Control));
	}

	TEST_METHOD(ChangedRigAndResetClearBasePoseAndPendingImpulses)
	{
		FLightCamsRuntime Runtime;
		ULightCamsModeAsset* Mode = LightCamsTest::MakeMode(0.0f);
		Runtime.SetRig(MakeKickRig(Mode));
		Evaluate(Runtime, 0.0f);
		ASSERT_THAT(IsTrue(Runtime.HasBasePose()));
		Runtime.AddViewKick(FRotator(10.0, 0.0, 0.0));
		Runtime.AddFovPunch(5.0f);
		Runtime.SetRig(MakeKickRig(Mode));
		ASSERT_THAT(IsFalse(Runtime.HasBasePose()));
		const FLightCamsPose Pose = Evaluate(Runtime, Step);
		ASSERT_THAT(IsTrue(Pose.Rotation.Pitch == 0.0 && Pose.FOV == 90.0f));

		Runtime.AddViewKick(FRotator(10.0, 0.0, 0.0));
		Runtime.Reset();
		ASSERT_THAT(IsFalse(Runtime.HasBasePose()));
		ASSERT_THAT(IsFalse(Runtime.AddViewKick(FRotator(1.0, 0.0, 0.0))));
	}

	TEST_METHOD(ARigWithoutKickAdditivesIgnoresTheImpulses)
	{
		FLightCamsRuntime Runtime;
		Runtime.SetRig(LightCamsTest::MakeRig(LightCamsTest::MakeMode(0.0f)));
		Evaluate(Runtime, 0.0f);
		ASSERT_THAT(IsFalse(Runtime.AddViewKick(FRotator(5.0, 0.0, 0.0))));
		ASSERT_THAT(IsFalse(Runtime.AddFovPunch(5.0f)));
	}
};
#endif
