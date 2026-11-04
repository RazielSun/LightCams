// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "LightCamsComponent.h"
#include "LightCamsPlayerCameraManager.h"
#include "LightCamsRuntime.h"
#include "LightCamsTestTypes.generated.h"

USTRUCT()
struct FLightCamsTestState4
{
	GENERATED_BODY()

	FLightCamsTestState4() { ++Constructed; }
	~FLightCamsTestState4() { ++Destroyed; }

	int32 Value = 0;
	static inline int32 Constructed = 0;
	static inline int32 Destroyed = 0;
};

USTRUCT()
struct alignas(16) FLightCamsTestState16
{
	GENERATED_BODY()

	FVector4f Value = FVector4f::Zero();
};

USTRUCT()
struct alignas(64) FLightCamsTestState64
{
	GENERATED_BODY()

	uint8 Value[64] = {};
};

USTRUCT()
struct FLightCamsTestGCState
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<UObject> Held = nullptr;
};

enum class ELightCamsTestStateType : uint8
{
	None,
	State4,
	State16,
	State64,
	GC,
	/** Whatever struct FLightCamsTestStage::CustomType holds, for layouts the real state types cannot produce. */
	Custom
};

UCLASS()
class ULightCamsTestObject : public UObject
{
	GENERATED_BODY()
};

USTRUCT()
struct FLightCamsTestStage : public FLightCamsStage
{
	GENERATED_BODY()

	ELightCamsTestStateType StateType = ELightCamsTestStateType::None;
	float X = 0.0f;
	bool bHandOver = false;
	FName HandOverKey = NAME_None;

	static inline int32 ResetCalls = 0;
	static inline int32 HandOverCalls = 0;
	static inline UObject* ObjectToCapture = nullptr;
	static inline UScriptStruct* CustomType = nullptr;

	virtual UScriptStruct* GetStateType() const override
	{
		switch (StateType)
		{
		case ELightCamsTestStateType::State4: return FLightCamsTestState4::StaticStruct();
		case ELightCamsTestStateType::State16: return FLightCamsTestState16::StaticStruct();
		case ELightCamsTestStateType::State64: return FLightCamsTestState64::StaticStruct();
		case ELightCamsTestStateType::GC: return FLightCamsTestGCState::StaticStruct();
		case ELightCamsTestStateType::Custom: return CustomType;
		default: return nullptr;
		}
	}

	virtual void Reset(void* State) const override
	{
		++ResetCalls;
		if (StateType == ELightCamsTestStateType::State4)
		{
			static_cast<FLightCamsTestState4*>(State)->Value = 0;
		}
		else if (StateType == ELightCamsTestStateType::GC)
		{
			static_cast<FLightCamsTestGCState*>(State)->Held = nullptr;
		}
	}

	virtual bool SupportsHandOver() const override { return bHandOver; }
	virtual FName GetHandOverKey() const override { return HandOverKey; }

	virtual void HandOver(void* NewState, const void* OldState) const override
	{
		++HandOverCalls;
		if (StateType == ELightCamsTestStateType::State4)
		{
			static_cast<FLightCamsTestState4*>(NewState)->Value =
				static_cast<const FLightCamsTestState4*>(OldState)->Value;
		}
	}

	virtual void Evaluate(
		const FLightCamsContext& Context,
		void* State,
		FLightCamsPose& InOutPose) const override
	{
		float StateValue = 0.0f;
		if (StateType == ELightCamsTestStateType::State4)
		{
			FLightCamsTestState4* Typed = static_cast<FLightCamsTestState4*>(State);
			if (Context.DeltaTime > 0.0f) { ++Typed->Value; }
			StateValue = Typed->Value;
		}
		else if (StateType == ELightCamsTestStateType::GC && ObjectToCapture)
		{
			static_cast<FLightCamsTestGCState*>(State)->Held = ObjectToCapture;
		}
		InOutPose.Location = FVector(X + StateValue, 0.0, 0.0);
		InOutPose.Pivot = FVector(X, 0.0, 0.0);
		InOutPose.Rotation = FRotator::ZeroRotator;
		InOutPose.FOV = 90.0f;
	}
};

USTRUCT()
struct FLightCamsTestSolver : public FLightCamsSolver
{
	GENERATED_BODY()

	ELightCamsTestStateType StateType = ELightCamsTestStateType::None;
	float Y = 0.0f;

	virtual UScriptStruct* GetStateType() const override
	{
		return StateType == ELightCamsTestStateType::State16 ? FLightCamsTestState16::StaticStruct() : nullptr;
	}
	virtual void Solve(const FLightCamsContext&, void*, FLightCamsPose& InOutPose) const override
	{
		InOutPose.Location.Y += Y;
	}
};

USTRUCT()
struct FLightCamsTestAdditive : public FLightCamsAdditive
{
	GENERATED_BODY()

	ELightCamsTestStateType StateType = ELightCamsTestStateType::None;
	float FOV = 0.0f;

	virtual UScriptStruct* GetStateType() const override
	{
		return StateType == ELightCamsTestStateType::State64 ? FLightCamsTestState64::StaticStruct() : nullptr;
	}
	virtual void Apply(const FLightCamsContext&, void*, FLightCamsPose& InOutPose) const override
	{
		InOutPose.FOV += FOV;
	}
};

UCLASS()
class ULightCamsTestComponent : public ULightCamsComponent
{
	GENERATED_BODY()

public:
	void EvaluateView(float DeltaTime, FMinimalViewInfo& OutView) { GetCameraView(DeltaTime, OutView); }
	void StartPlay() { BeginPlay(); }
	void FinishPlay() { EndPlay(EEndPlayReason::Destroyed); }
};

/** A manager whose active component is chosen by the test; the real selection has its own rows. */
UCLASS()
class ALightCamsTestManager : public ALightCamsPlayerCameraManager
{
	GENERATED_BODY()

public:
	TObjectPtr<ULightCamsComponent> Active = nullptr;

	virtual ULightCamsComponent* FindActiveLightCams() const override { return Active; }
};
