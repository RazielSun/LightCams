// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS

#include "CQTest.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "LightCamsBuild.h"
#include "Support/LightCamsAllocCounter.h"
#include "Support/LightCamsStageFixture.h"
#include "Support/LightCamsTestHelpers.h"

namespace FLightCamsPerfPrivate
{
	constexpr float DeltaTime = 1.0f / 60.0f;

	struct FFakeSweeper final : ILightCamsSweeper
	{
		virtual bool Sweep(const FLightCamsSweepRequest&, FLightCamsSweepHit&) override { ++Calls; return false; }
		uint64 Calls = 0;
	};

	FLightCamsContext Context(FFakeSweeper& Sweeper)
	{
		FLightCamsContext Value = LightCamsTest::Context(DeltaTime);
		Value.Sweeper = &Sweeper;
		return Value;
	}

	ULightCamsModeAsset* Mode(float Blend = 100000.0f)
	{
		return LightCamsTest::MakeMode(0.0f, Blend);
	}

	void Warm(FLightCamsRuntime& Runtime, ULightCamsRigAsset* Rig, const TArray<ULightCamsModeAsset*>& Modes,
		FFakeSweeper& Sweeper, FLightCamsPose& Pose)
	{
		Runtime.SetRig(Rig);
		Runtime.Evaluate(Context(Sweeper), nullptr, Pose);
		for (int32 Index = 1; Index < Modes.Num(); ++Index)
		{
			UObject* Requester = NewObject<ULightCamsTestObject>();
			Runtime.GetResolver().Request(Requester, Modes[Index], Index);
			Runtime.Evaluate(Context(Sweeper), nullptr, Pose);
		}
	}

	bool SameProbe(const FLightCamsMemoryProbe& A, const FLightCamsMemoryProbe& B)
	{
		return A.ModeArenaBytes == B.ModeArenaBytes && A.RigArenaBytes == B.RigArenaBytes
			&& A.CachedModeCapacity == B.CachedModeCapacity && A.LiveCapacity == B.LiveCapacity
			&& A.RequestCapacity == B.RequestCapacity;
	}

	void WriteReport(FAutomationTestBase& Test, const TCHAR* Bench, const TSharedRef<FJsonObject>& Values)
	{
		const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
		Root->SetStringField(TEXT("bench"), Bench);
		Root->SetStringField(TEXT("host"), FPlatformProcess::ComputerName());
		Root->SetStringField(TEXT("config"), LexToString(FApp::GetBuildConfiguration()));
		Root->SetObjectField(TEXT("values"), Values);
		FString Json;
		FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&Json));
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("LightCams/perf");
		IFileManager::Get().MakeDirectory(*Directory, true);
		const FString Path = Directory / (FString(Bench) + TEXT(".json"));
		if (!FFileHelper::SaveStringToFile(Json, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) Test.AddError(TEXT("cannot write ") + Path);
		Test.AddInfo(FString::Printf(TEXT("LightCams perf: %s"), *Path));
	}
}

using namespace FLightCamsPerfPrivate;

TEST_CLASS_WITH_FLAGS(FLightCamsPerfSpec, "LightCams.Perf",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TEST_METHOD(Evaluate)
	{
		constexpr int32 Frames = 10000;
		FFakeSweeper Sweeper;
		ULightCamsModeAsset* A = Mode();
		ULightCamsModeAsset* B = Mode();
		ULightCamsModeAsset* C = Mode();
		TArray<ULightCamsModeAsset*> Modes{ A, B, C };
		FLightCamsRuntime Runtime;
		FLightCamsPose Pose;
		Warm(Runtime, LightCamsTest::MakeRig(A, Modes), Modes, Sweeper, Pose);
		FLightCamsMemoryProbe Before;
		Runtime.GetMemoryProbe(Before);
		const uint64 StageBefore = Runtime.GetCounters().StageEvaluations;
		TArray<uint64> Samples;
		Samples.Reserve(Frames);
		const uint64 Begin = FPlatformTime::Cycles64();
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			const uint64 FrameBegin = FPlatformTime::Cycles64();
			ASSERT_THAT(IsTrue(Runtime.Evaluate(Context(Sweeper), nullptr, Pose)));
			Samples.Add(FPlatformTime::Cycles64() - FrameBegin);
		}
		const uint64 Cycles = FPlatformTime::Cycles64() - Begin;
		FLightCamsMemoryProbe After;
		Runtime.GetMemoryProbe(After);
		ASSERT_THAT(IsTrue(SameProbe(Before, After), TEXT("warmed runtime grew")));
		ASSERT_THAT(AreEqual(static_cast<uint64>(Frames * 3), Runtime.GetCounters().StageEvaluations - StageBefore));
		const TSharedRef<FJsonObject> Values = MakeShared<FJsonObject>();
		Values->SetNumberField(TEXT("frames"), Frames);
		Values->SetNumberField(TEXT("median_cycles_per_frame"), Samples[Samples.Num() / 2]);
		Values->SetNumberField(TEXT("cycles_per_frame"), static_cast<double>(Cycles) / Frames);
		Values->SetNumberField(TEXT("mode_arena_bytes"), After.ModeArenaBytes);
		Values->SetNumberField(TEXT("capacity_growth"), 0);
		WriteReport(*TestRunner, TEXT("Evaluate"), Values);
	}

	/** Shipped stages (orbit on curves, crouch, shoulder, damping, lens) and additives on a real character, warmed. */
	TEST_METHOD(Shipped)
	{
		constexpr int32 Frames = 10000;
		LightCamsTest::FStageFixture Fixture;
		FFakeSweeper Sweeper;
		FLightCamsParams Params;
		Fixture.Context.Sweeper = &Sweeper;
		Fixture.Context.Params = &Params;
		ULightCamsModeAsset* Mode = NewObject<ULightCamsModeAsset>();
		FLightCamsOrbitPreset Preset;
		Preset.Shoulder = 50.0f;
		Preset.LagSpeed = 10.0f;
		Preset.PitchDistance = { FVector2D(-60.0, 250.0), FVector2D(0.0, 400.0), FVector2D(60.0, 300.0) };
		LightCamsPresets::Orbit(*Mode, Preset);
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(Mode);
		LightCamsPresets::Additives(*Rig);
		FLightCamsRuntime Runtime;
		Runtime.SetRig(Rig);
		FLightCamsPose Pose;
		ASSERT_THAT(IsTrue(Runtime.Evaluate(Fixture.Context, nullptr, Pose)));
		FLightCamsMemoryProbe Before;
		Runtime.GetMemoryProbe(Before);
		const uint64 Begin = FPlatformTime::Cycles64();
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			Runtime.Evaluate(Fixture.Context, nullptr, Pose);
		}
		const uint64 Cycles = FPlatformTime::Cycles64() - Begin;
		FLightCamsMemoryProbe After;
		Runtime.GetMemoryProbe(After);
		ASSERT_THAT(IsTrue(SameProbe(Before, After), TEXT("warmed runtime grew")));
		const TSharedRef<FJsonObject> Values = MakeShared<FJsonObject>();
		Values->SetNumberField(TEXT("frames"), Frames);
		Values->SetNumberField(TEXT("cycles_per_frame"), static_cast<double>(Cycles) / Frames);
		Values->SetNumberField(TEXT("microseconds_per_frame"), FPlatformTime::ToMilliseconds64(Cycles) * 1000.0 / Frames);
		Values->SetNumberField(TEXT("capacity_growth"), 0);
		WriteReport(*TestRunner, TEXT("Shipped"), Values);
	}

	/**
	 * The contract's "a warmed mode never allocates from LightCams during evaluation", counted. The shipped
	 * third-person rig (orbit on curves, lag, collision with probes, the three additives) on a character, warmed, then
	 * evaluated with every heap allocation of this thread counted; the sweeper is a fake that allocates nothing.
	 */
	TEST_METHOD(WarmAllocations)
	{
		constexpr int32 Frames = 2000;
		LightCamsTest::FStageFixture Fixture;
		FFakeSweeper Sweeper;
		FLightCamsParams Params;
		Fixture.Context.Sweeper = &Sweeper;
		Fixture.Context.Params = &Params;
		ULightCamsModeAsset* Mode = NewObject<ULightCamsModeAsset>();
		FLightCamsOrbitPreset Preset;
		Preset.Shoulder = 50.0f;
		Preset.LagSpeed = 10.0f;
		Preset.PitchDistance = { FVector2D(-60.0, 250.0), FVector2D(0.0, 400.0), FVector2D(60.0, 300.0) };
		LightCamsPresets::Orbit(*Mode, Preset);
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(Mode);
		LightCamsPresets::Collision(*Rig, 12.0f, true);
		LightCamsPresets::Additives(*Rig);
		FLightCamsRuntime Runtime;
		Runtime.SetRig(Rig);
		FLightCamsPose Pose;
		for (int32 Frame = 0; Frame < 10; ++Frame) { ASSERT_THAT(IsTrue(Runtime.Evaluate(Fixture.Context, nullptr, Pose))); }
		ASSERT_THAT(IsTrue(Runtime.AddTrauma(0.5f)));
		ASSERT_THAT(IsTrue(Runtime.Evaluate(Fixture.Context, nullptr, Pose)));
		int64 Allocations = 0;
		uint64 Cycles = 0;
		{
			FLightCamsAllocCounter Counter;
			const uint64 Begin = FPlatformTime::Cycles64();
			for (int32 Frame = 0; Frame < Frames; ++Frame)
			{
				Runtime.Evaluate(Fixture.Context, nullptr, Pose);
			}
			Cycles = FPlatformTime::Cycles64() - Begin;
			Allocations = Counter.GetCount();
		}
		const TSharedRef<FJsonObject> Values = MakeShared<FJsonObject>();
		Values->SetNumberField(TEXT("frames"), Frames);
		Values->SetNumberField(TEXT("allocations"), static_cast<double>(Allocations));
		Values->SetNumberField(TEXT("sweeps_per_frame"), static_cast<double>(Sweeper.Calls) / (Frames + 11));
		Values->SetNumberField(TEXT("microseconds_per_frame"), FPlatformTime::ToMilliseconds64(Cycles) * 1000.0 / Frames);
		WriteReport(*TestRunner, TEXT("WarmAllocations"), Values);
		AddInfo(FString::Printf(TEXT("LightCamsPerf: %lld allocations in %d warm evaluations, %.2f us/evaluate"), Allocations, Frames,
			FPlatformTime::ToMilliseconds64(Cycles) * 1000.0 / Frames));
		ASSERT_THAT(AreEqual(static_cast<int64>(0), Allocations, TEXT("a warmed evaluation allocated")));
	}

	/** The same count for a rig naming more modes than a validity check keeps inline (20 here, on top a listed one). */
	TEST_METHOD(WarmAllocationsWithManyModes)
	{
		LightCamsTest::FStageFixture Fixture;
		FFakeSweeper Sweeper;
		FLightCamsParams Params;
		Fixture.Context.Sweeper = &Sweeper;
		Fixture.Context.Params = &Params;
		TArray<ULightCamsModeAsset*> Modes;
		for (int32 Index = 0; Index < 20; ++Index)
		{
			ULightCamsModeAsset* Listed = NewObject<ULightCamsModeAsset>();
			LightCamsPresets::Orbit(*Listed, FLightCamsOrbitPreset());
			Modes.Add(Listed);
		}
		ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(Modes[0], Modes);
		LightCamsPresets::Collision(*Rig, 12.0f, true);
		LightCamsPresets::Additives(*Rig);
		FLightCamsRuntime Runtime;
		Runtime.SetRig(Rig);
		UObject* Requester = NewObject<ULightCamsTestObject>();
		Runtime.GetResolver().Request(Requester, Modes.Last(), 1);
		FLightCamsPose Pose;
		for (int32 Frame = 0; Frame < 10; ++Frame) { ASSERT_THAT(IsTrue(Runtime.Evaluate(Fixture.Context, nullptr, Pose))); }
		int64 Allocations = 0;
		{
			FLightCamsAllocCounter Counter;
			for (int32 Frame = 0; Frame < 200; ++Frame) { Runtime.Evaluate(Fixture.Context, nullptr, Pose); }
			Allocations = Counter.GetCount();
		}
		ASSERT_THAT(IsTrue(Runtime.GetTopMode() == Modes.Last()));
		ASSERT_THAT(AreEqual(static_cast<int64>(0), Allocations, TEXT("a warmed evaluation of a 20-mode rig allocated")));
	}

	TEST_METHOD(Churn)
	{
		constexpr int32 Frames = 1000;
		FFakeSweeper Sweeper;
		TArray<ULightCamsModeAsset*> Modes{ Mode(), Mode(), Mode(), Mode() };
		FLightCamsRuntime Runtime;
		FLightCamsPose Pose;
		Warm(Runtime, LightCamsTest::MakeRig(Modes[0], Modes), Modes, Sweeper, Pose);
		TArray<UObject*> Requesters;
		for (int32 Index = 0; Index < Modes.Num(); ++Index)
		{
			UObject* Requester = NewObject<ULightCamsTestObject>();
			Requesters.Add(Requester);
			Runtime.GetResolver().Request(Requester, Modes[Index], Index);
		}
		Runtime.Evaluate(Context(Sweeper), nullptr, Pose);
		FLightCamsMemoryProbe Before;
		Runtime.GetMemoryProbe(Before);
		TArray<uint64> Samples;
		Samples.Reserve(Frames);
		const uint64 Begin = FPlatformTime::Cycles64();
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			if (Frame % 5 == 0)
			{
				Runtime.GetResolver().Request(Requesters[(Frame / 5) % Requesters.Num()], Modes[(Frame / 5) % Modes.Num()], 1);
			}
			const uint64 FrameBegin = FPlatformTime::Cycles64();
			ASSERT_THAT(IsTrue(Runtime.Evaluate(Context(Sweeper), nullptr, Pose)));
			Samples.Add(FPlatformTime::Cycles64() - FrameBegin);
		}
		const uint64 Cycles = FPlatformTime::Cycles64() - Begin;
		FLightCamsMemoryProbe After;
		Runtime.GetMemoryProbe(After);
		ASSERT_THAT(IsTrue(SameProbe(Before, After), TEXT("warmed churn grew")));
		const TSharedRef<FJsonObject> Values = MakeShared<FJsonObject>();
		Values->SetNumberField(TEXT("frames"), Frames);
		Values->SetNumberField(TEXT("switch_every_frames"), 5);
		Values->SetNumberField(TEXT("cycles_per_frame"), static_cast<double>(Cycles) / Frames);
		Values->SetNumberField(TEXT("capacity_growth"), 0);
		WriteReport(*TestRunner, TEXT("Churn"), Values);
	}

	TEST_METHOD(Fleet)
	{
		constexpr int32 Frames = 500;
		const TSharedRef<FJsonObject> Values = MakeShared<FJsonObject>();
		for (const int32 Count : { 8, 64 })
		{
			FFakeSweeper Sweeper;
			ULightCamsModeAsset* Asset = Mode();
			ULightCamsRigAsset* Rig = LightCamsTest::MakeRig(Asset);
			TArray<FLightCamsRuntime> Fleet;
			Fleet.Reserve(Count);
			TArray<FLightCamsPose> Poses;
			Poses.SetNum(Count);
			for (int32 Index = 0; Index < Count; ++Index) { Fleet.AddDefaulted(); Fleet.Last().SetRig(Rig); ASSERT_THAT(IsTrue(Fleet.Last().Evaluate(Context(Sweeper), nullptr, Poses[Index]))); }
			FLightCamsMemoryProbe Before;
			Fleet[0].GetMemoryProbe(Before);
			const uint64 Begin = FPlatformTime::Cycles64();
			for (int32 Frame = 0; Frame < Frames; ++Frame) for (int32 Index = 0; Index < Count; ++Index) ASSERT_THAT(IsTrue(Fleet[Index].Evaluate(Context(Sweeper), nullptr, Poses[Index])));
			const uint64 Cycles = FPlatformTime::Cycles64() - Begin;
			for (const FLightCamsRuntime& Runtime : Fleet) { FLightCamsMemoryProbe After; Runtime.GetMemoryProbe(After); ASSERT_THAT(IsTrue(SameProbe(Before, After), TEXT("warmed fleet grew"))); }
			Values->SetNumberField(FString::Printf(TEXT("fleet_%d_cycles_per_runtime_frame"), Count), static_cast<double>(Cycles) / (Frames * Count));
		}
		Values->SetNumberField(TEXT("capacity_growth"), 0);
		WriteReport(*TestRunner, TEXT("Fleet"), Values);
	}
};
#endif
