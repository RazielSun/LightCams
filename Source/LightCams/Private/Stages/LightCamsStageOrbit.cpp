// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsStageOrbit.h"

#include "GameFramework/Character.h"

namespace FLightCamsStageOrbitPrivate
{
	float EvalCurve(const FRuntimeFloatCurve& Curve, float Pitch)
	{
		const FRichCurve* Rich = Curve.GetRichCurveConst();
		return Rich ? Rich->Eval(Pitch) : 0.0f;
	}

	float CapsuleCenterDrop(const AActor* Target)
	{
		const ACharacter* Character = Cast<ACharacter>(Target);
		return Character ? Character->GetClass()->GetDefaultObject<ACharacter>()->BaseEyeHeight : 0.0f;
	}
}

using namespace FLightCamsStageOrbitPrivate;

FLightCamsValidationResult FLightCamsStage_OrbitByPitch::Validate() const
{
	FLightCamsValidationResult Result = LightCamsValidateCurve(OffsetX, TEXT("Orbit X curve"));
	if (Result.bValid) { Result = LightCamsValidateCurve(OffsetY, TEXT("Orbit Y curve")); }
	if (Result.bValid) { Result = LightCamsValidateCurve(OffsetZ, TEXT("Orbit Z curve")); }
	return Result;
}

void FLightCamsStage_OrbitByPitch::Evaluate(const FLightCamsContext& Context, void*, FLightCamsPose& Pose) const
{
	const float Pitch = FRotator::NormalizeAxis(Pose.Rotation.Pitch);
	const FVector Arm(EvalCurve(OffsetX, Pitch), EvalCurve(OffsetY, Pitch), EvalCurve(OffsetZ, Pitch));
	Pose.Location = Pose.Pivot + Pose.Rotation.RotateVector(Arm);
	if (bOffsetArmFromCapsuleCenter)
	{
		Pose.Location.Z -= CapsuleCenterDrop(Context.Target.Get());
	}
}

FLightCamsValidationResult FLightCamsStage_Shoulder::Validate() const
{
	return FMath::IsFinite(Offset)
		? FLightCamsValidationResult::Valid()
		: FLightCamsValidationResult::Invalid(TEXT("Shoulder offset is invalid"));
}

void FLightCamsStage_Shoulder::Evaluate(const FLightCamsContext& Context, void*, FLightCamsPose& Pose) const
{
	if (FMath::IsNearlyZero(Offset))
	{
		return;
	}
	const float Side = Context.Params ? Context.Params->Get(TAG_LightCams_Param_Shoulder, 1.0f) : 1.0f;
	Pose.Location += Pose.Rotation.RotateVector(FVector(0.0f, Offset * Side, 0.0f));
}
