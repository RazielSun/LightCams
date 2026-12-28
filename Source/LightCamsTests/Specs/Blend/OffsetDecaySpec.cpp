// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "LightCamsAssets.h"
#include "LightCamsRuntime.h"
#include "Support/LightCamsTestHelpers.h"
#include "Support/LightCamsTestTypes.h"

namespace FLightCamsOffsetDecaySpecPrivate
{
	constexpr float Dt = 1.0f / 60.0f;

	ULightCamsModeAsset* PoseMode(const FVector& Location, const FRotator& Rotation, float BlendIn, float FOV = 90.0f,
		ELightCamsBlendFunction Function = ELightCamsBlendFunction::Linear)
	{
		ULightCamsModeAsset* Mode = NewObject<ULightCamsModeAsset>();
		Mode->ModeTag = TAG_LightCams_Param_Shoulder;
		Mode->BlendIn = BlendIn;
		Mode->BlendFunction = Function;
		Mode->BlendExponent = 2.0f;
		FLightCamsTestPoseStage Stage;
		Stage.Location = Location;
		Stage.Rotation = Rotation;
		Stage.FOV = FOV;
		Mode->Stages.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsTestPoseStage>(Stage));
		return Mode;
	}

	ULightCamsRigAsset* DecayRig(ULightCamsModeAsset* Default, TArray<ULightCamsModeAsset*> Listed)
	{
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(Default, MoveTemp(Listed));
		Rig->BlendModel = ELightCamsBlendModel::OffsetDecay;
		return Rig;
	}

	FLightCamsPose Step(FLightCamsRuntime& Runtime, float DeltaTime = Dt)
	{
		FLightCamsPose Pose;
		Runtime.Evaluate(LightCamsTest::Context(DeltaTime), nullptr, Pose);
		return Pose;
	}

	FVector Aim(const FLightCamsPose& Pose, float Distance) { return Pose.Location + Pose.Rotation.Vector() * Distance; }
}

using namespace FLightCamsOffsetDecaySpecPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsOffsetDecaySpec, "LightCams.Blend.OffsetDecay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(ASwitchStartsFromTheShownPoseEvaluatesOnlyTheTopAndEndsOnIt)
	{
		FLightCamsRuntime Runtime;
		ULightCamsModeAsset* A = PoseMode(FVector(0.0, 0.0, 0.0), FRotator(0.0, 0.0, 0.0), 0.0f, 90.0f);
		ULightCamsModeAsset* B = PoseMode(FVector(100.0, 50.0, 0.0), FRotator(-20.0, 60.0, 0.0), 0.5f, 60.0f);
		Runtime.SetRig(DecayRig(A, { B }));
		const FLightCamsPose Before = Step(Runtime);
		Runtime.GetResolver().Request(NewObject<ULightCamsTestObject>(), B, 1);
		const uint64 StagesBefore = Runtime.GetCounters().StageEvaluations;
		const FLightCamsPose First = Step(Runtime);
		// The switch frame runs the outgoing mode once more (its motion goes on); every later frame only the top.
		ASSERT_THAT(AreEqual(StagesBefore + 2, Runtime.GetCounters().StageEvaluations));
		ASSERT_THAT(IsTrue(First.Location.Equals(Before.Location, 0.01) && First.Rotation.Equals(Before.Rotation, 0.01)
			&& FMath::IsNearlyEqual(First.FOV, Before.FOV, 0.01f), *FString::Printf(TEXT("first frame %s %s"), *First.Location.ToString(), *First.Rotation.ToString())));
		FLightCamsPose Last = Step(Runtime);
		ASSERT_THAT(AreEqual(StagesBefore + 3, Runtime.GetCounters().StageEvaluations));
		for (int32 Frame = 0; Frame < 29; ++Frame) { Last = Step(Runtime); }
		ASSERT_THAT(IsTrue(Last.Location.Equals(FVector(100.0, 50.0, 0.0), 0.01) && Last.Rotation.Equals(FRotator(-20.0, 60.0, 0.0), 0.01)
			&& FMath::IsNearlyEqual(Last.FOV, 60.0f, 0.01f)));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(1.0f, Runtime.GetModeWeight(B), 1e-4f)));
	}

	TEST_METHOD(RandomSwitchesNeverPopSharesSumToOneAndAQuietTopIsShownExactly)
	{
		FLightCamsRuntime Runtime;
		const float T = 0.4f;
		TArray<ULightCamsModeAsset*> Modes{
			PoseMode(FVector(0.0, 0.0, 0.0), FRotator::ZeroRotator, T),
			PoseMode(FVector(300.0, 0.0, 0.0), FRotator(0.0, 90.0, 0.0), T, 90.0f, ELightCamsBlendFunction::EaseInOut),
			PoseMode(FVector(0.0, 300.0, 100.0), FRotator(-30.0, -90.0, 0.0), T, 90.0f, ELightCamsBlendFunction::EaseOut) };
		Runtime.SetRig(DecayRig(Modes[0], { Modes[1], Modes[2] }));
		double Widest = 0.0;
		for (const ULightCamsModeAsset* X : Modes)
			for (const ULightCamsModeAsset* Y : Modes)
				Widest = FMath::Max(Widest, FVector::Dist(X->Stages[0].Get<FLightCamsTestPoseStage>().Location, Y->Stages[0].Get<FLightCamsTestPoseStage>().Location));
		// Steepest ease slope is the exponent (2), over the shortest decay (a quarter of T).
		const double MaxStep = Widest * 2.0 * Dt / (0.25 * T) + 0.01;
		UObject* Requester = NewObject<ULightCamsTestObject>();
		FRandomStream Random(1234);
		FLightCamsPose Shown = Step(Runtime);
		int32 Quiet = 0;
		for (int32 Frame = 0; Frame < 10000; ++Frame)
		{
			if (Random.FRand() < 0.04f)
			{
				const int32 Pick = Random.RandRange(0, 2);
				if (Pick == 0) Runtime.GetResolver().Clear(Requester);
				else Runtime.GetResolver().Request(Requester, Modes[Pick], 1);
				Quiet = 0;
			}
			const FLightCamsPose Next = Step(Runtime);
			ASSERT_THAT(IsTrue(FVector::Dist(Next.Location, Shown.Location) <= MaxStep,
				*FString::Printf(TEXT("frame %d moved %.2f cm (bound %.2f)"), Frame, FVector::Dist(Next.Location, Shown.Location), MaxStep)));
			float Sum = 0.0f;
			for (const ULightCamsModeAsset* Mode : Modes) { Sum += Runtime.GetModeWeight(Mode); }
			ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Sum, 1.0f, 1e-3f), *FString::Printf(TEXT("frame %d shares sum %.4f"), Frame, Sum)));
			if (++Quiet * Dt > T + Dt)
			{
				const FVector Top = Runtime.GetTopMode()->Stages[0].Get<FLightCamsTestPoseStage>().Location;
				ASSERT_THAT(IsTrue(Next.Location.Equals(Top, 0.01), *FString::Printf(TEXT("frame %d quiet but %.3f cm off the top"), Frame, FVector::Dist(Next.Location, Top))));
			}
			Shown = Next;
		}
	}

	TEST_METHOD(ATapOfThreeFramesComesBackInAQuarterOfTheTime)
	{
		FLightCamsRuntime Runtime;
		const float T = 0.4f;
		ULightCamsModeAsset* Hip = PoseMode(FVector(0.0, 0.0, 0.0), FRotator::ZeroRotator, T);
		ULightCamsModeAsset* Aim = PoseMode(FVector(200.0, 0.0, 0.0), FRotator::ZeroRotator, T);
		Runtime.SetRig(DecayRig(Hip, { Aim }));
		Step(Runtime);
		UObject* Requester = NewObject<ULightCamsTestObject>();
		Runtime.GetResolver().Request(Requester, Aim, 1);
		for (int32 Frame = 0; Frame < 3; ++Frame) { Step(Runtime); }
		Runtime.GetResolver().Clear(Requester);
		const int32 Frames = FMath::CeilToInt(0.25f * T / Dt) + 1;
		FLightCamsPose Pose;
		for (int32 Frame = 0; Frame < Frames; ++Frame) { Pose = Step(Runtime); }
		ASSERT_THAT(IsTrue(Pose.Location.Equals(FVector::ZeroVector, 0.01), *FString::Printf(TEXT("%.3f cm off hip after %d frames"), Pose.Location.Size(), Frames)));
	}

	TEST_METHOD(AnAimPointBlendKeepsTheScreenCentreOnAStraightLine)
	{
		FLightCamsRuntime Runtime;
		ULightCamsModeAsset* Follow = PoseMode(FVector(-400.0, 0.0, 100.0), FRotator(-10.0, 0.0, 0.0), 0.0f);
		ULightCamsModeAsset* AimMode = PoseMode(FVector(-150.0, 60.0, 70.0), FRotator(0.0, 5.0, 0.0), 0.5f);
		AimMode->BlendSpace = ELightCamsBlendSpace::AimPoint;
		ULightCamsRigAsset* Rig = DecayRig(Follow, { AimMode });
		Runtime.SetRig(Rig);
		const float Distance = Rig->BlendAimDistance;
		const FVector From = Aim(Step(Runtime), Distance);
		const FVector To = FVector(-150.0, 60.0, 70.0) + FRotator(0.0, 5.0, 0.0).Vector() * Distance;
		Runtime.GetResolver().Request(NewObject<ULightCamsTestObject>(), AimMode, 1);
		for (int32 Frame = 0; Frame < 40; ++Frame)
		{
			const FLightCamsPose View = Step(Runtime);
			FVector OnRay, OnPath;
			FMath::SegmentDistToSegmentSafe(View.Location, View.Location + View.Rotation.Vector() * (Distance * 3.0), From, To, OnRay, OnPath);
			ASSERT_THAT(IsTrue(FVector::Dist(OnRay, OnPath) < 0.5,
				*FString::Printf(TEXT("frame %d: view misses the straight aim path by %.3f cm"), Frame, FVector::Dist(OnRay, OnPath))));
		}
	}

	/** A moving outgoing mode keeps moving on the switch frame: the picture does not stand still for one frame. */
	TEST_METHOD(TheSwitchFrameKeepsTheOutgoingMotion)
	{
		FLightCamsRuntime Runtime;
		ULightCamsModeAsset* A = LightCamsTest::MakeMode(0.0f, 0.0f, ELightCamsTestStateType::State4);
		ULightCamsModeAsset* B = LightCamsTest::MakeMode(0.0f, 0.5f, ELightCamsTestStateType::State4);
		Runtime.SetRig(DecayRig(A, { B }));
		FLightCamsPose Last;
		for (int32 Frame = 0; Frame < 10; ++Frame) { Last = Step(Runtime); }
		Runtime.GetResolver().Request(NewObject<ULightCamsTestObject>(), B, 1);
		const FLightCamsPose Switch = Step(Runtime);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Switch.Location.X - Last.Location.X, 1.0, 0.01),
			*FString::Printf(TEXT("switch frame moved %.3f cm, the mode moves 1"), Switch.Location.X - Last.Location.X)));
	}

	TEST_METHOD(ACutShowsTheNewModeAtOnce)
	{
		FLightCamsRuntime Runtime;
		ULightCamsModeAsset* A = PoseMode(FVector::ZeroVector, FRotator::ZeroRotator, 0.0f);
		ULightCamsModeAsset* B = PoseMode(FVector(100.0, 0.0, 0.0), FRotator::ZeroRotator, 0.5f);
		Runtime.SetRig(DecayRig(A, { B }));
		Step(Runtime);
		Runtime.GetResolver().Request(NewObject<ULightCamsTestObject>(), B, 1);
		Runtime.RequestReset();
		const FLightCamsPose Pose = Step(Runtime);
		ASSERT_THAT(IsTrue(Pose.Location.Equals(FVector(100.0, 0.0, 0.0), 0.01), *Pose.Location.ToString()));
	}
};

#endif
