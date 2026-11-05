// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsStageDrive.h"

#include "LightCamsTarget.h"

namespace LightCamsDrivePrivate
{
	/** Exponential approach: the share of the remaining gap closed over DeltaTime. */
	float Approach(float SmoothTime, float DeltaTime)
	{
		return SmoothTime > 0.0f ? 1.0f - FMath::Exp(-DeltaTime / SmoothTime) : 1.0f;
	}
}

FLightCamsStage_Drive::FLightCamsStage_Drive()
{
	FRichCurve* Rich = Curve.GetRichCurve();
	Rich->AddKey(0.0f, 0.0f);
}

ELightCamsStagePhase FLightCamsStage_Drive::GetPhase() const
{
	switch (Output)
	{
	case ELightCamsDriveOutput::FOVAdd:
	case ELightCamsDriveOutput::FOVScale:
	case ELightCamsDriveOutput::OrthoWidthScale:
		return ELightCamsStagePhase::PostLens;
	case ELightCamsDriveOutput::ArmScale:
	case ELightCamsDriveOutput::OffsetRight:
	case ELightCamsDriveOutput::OffsetUp:
		return ELightCamsStagePhase::Offset;
	default:
		return ELightCamsStagePhase::Any;
	}
}

FLightCamsValidationResult FLightCamsStage_Drive::Validate() const
{
	if (!FMath::IsFinite(SmoothTime) || SmoothTime < 0.0f)
	{
		return FLightCamsValidationResult::Invalid(TEXT("Drive smooth time is invalid"));
	}
	if (Input == ELightCamsDriveInput::Param && !InputParam.IsValid())
	{
		return FLightCamsValidationResult::Invalid(TEXT("Drive reads a parameter but names none"));
	}
	return LightCamsValidateCurve(Curve, TEXT("Drive curve"));
}

void FLightCamsStage_Drive::Reset(void* State) const
{
	*static_cast<FLightCamsDriveState*>(State) = FLightCamsDriveState();
}

float FLightCamsStage_Drive::Sample(const FLightCamsContext& Context, const FLightCamsPose& Pose) const
{
	float In = 0.0f;
	switch (Input)
	{
	case ELightCamsDriveInput::ViewPitch:
		In = FRotator::NormalizeAxis(Pose.Rotation.Pitch);
		break;
	case ELightCamsDriveInput::GroundSpeed:
	case ELightCamsDriveInput::Speed:
	{
		FLightCamsTargetInfo Scratch;
		const FVector& Velocity = LightCamsTarget::Get(Context, Scratch).Velocity;
		In = Input == ELightCamsDriveInput::Speed ? Velocity.Size() : Velocity.Size2D();
		break;
	}
	default:
		In = Context.Params ? Context.Params->Get(InputParam, 0.0f) : 0.0f;
		break;
	}
	const FRichCurve* Rich = Curve.GetRichCurveConst();
	return Rich ? Rich->Eval(In) : 0.0f;
}

void FLightCamsStage_Drive::Apply(ELightCamsDriveOutput Output, float Value, FLightCamsPose& Pose)
{
	switch (Output)
	{
	case ELightCamsDriveOutput::FOVAdd:
		Pose.FOV = FMath::Clamp(Pose.FOV + Value, 1.0f, 179.0f);
		break;
	case ELightCamsDriveOutput::FOVScale:
		Pose.FOV = FMath::Clamp(Pose.FOV * Value, 1.0f, 179.0f);
		break;
	case ELightCamsDriveOutput::ArmScale:
		Pose.Location = Pose.Pivot + (Pose.Location - Pose.Pivot) * FMath::Max(Value, 0.0f);
		break;
	case ELightCamsDriveOutput::OffsetRight:
	case ELightCamsDriveOutput::OffsetUp:
	{
		const FVector Offset = Output == ELightCamsDriveOutput::OffsetUp
			? FVector(0.0, 0.0, Value) : Pose.Rotation.RotateVector(FVector(0.0, Value, 0.0));
		Pose.Location += Offset;
		Pose.Pivot += Offset;
		break;
	}
	case ELightCamsDriveOutput::PitchOffset:
		Pose.Rotation.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Pose.Rotation.Pitch + Value), -89.0, 89.0);
		break;
	case ELightCamsDriveOutput::LookOffsetUp:
	{
		const double Arm = FMath::Max(FVector::Dist(Pose.Location, Pose.Pivot), 1.0);
		const double Degrees = FMath::RadiansToDegrees(FMath::Atan2(static_cast<double>(Value), Arm));
		Pose.Rotation.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Pose.Rotation.Pitch + Degrees), -89.0, 89.0);
		break;
	}
	default:
		if (Pose.OrthoWidth > 0.0f)
		{
			Pose.OrthoWidth = FMath::Max(Pose.OrthoWidth * Value, 1.0f);
		}
		break;
	}
}

void FLightCamsStage_Drive::Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& Pose) const
{
	const float Target = Sample(Context, Pose);
	float Value = Target;
	if (FLightCamsDriveState* Typed = static_cast<FLightCamsDriveState*>(State))
	{
		if (!Typed->bStarted)
		{
			Typed->Value = Target;
			Typed->bStarted = true;
		}
		else if (Context.DeltaTime > 0.0f)
		{
			Typed->Value += (Target - Typed->Value) * LightCamsDrivePrivate::Approach(SmoothTime, Context.DeltaTime);
		}
		Value = Typed->Value;
	}
	if (FMath::IsFinite(Value))
	{
		Apply(Output, Value, Pose);
	}
}

FLightCamsValidationResult FLightCamsStage_LookAhead::Validate() const
{
	return FMath::IsFinite(Time) && Time >= 0.0f && FMath::IsFinite(MaxDistance) && MaxDistance >= 0.0f
		&& FMath::IsFinite(SmoothTime) && SmoothTime >= 0.0f
		? FLightCamsValidationResult::Valid()
		: FLightCamsValidationResult::Invalid(TEXT("LookAhead time, distance or smoothing is invalid"));
}

void FLightCamsStage_LookAhead::Reset(void* State) const
{
	*static_cast<FLightCamsLookAheadState*>(State) = FLightCamsLookAheadState();
}

void FLightCamsStage_LookAhead::Evaluate(const FLightCamsContext& Context, void* State, FLightCamsPose& Pose) const
{
	FLightCamsTargetInfo Scratch;
	FVector Lead = LightCamsTarget::Get(Context, Scratch).Velocity * Time;
	if (bHorizontalOnly)
	{
		Lead.Z = 0.0;
	}
	Lead = Lead.GetClampedToMaxSize(MaxDistance);
	FVector Offset = Lead;
	if (FLightCamsLookAheadState* Typed = static_cast<FLightCamsLookAheadState*>(State))
	{
		if (!Typed->bStarted)
		{
			Typed->Offset = Lead;
			Typed->bStarted = true;
		}
		else if (Context.DeltaTime > 0.0f)
		{
			Typed->Offset += (Lead - Typed->Offset) * LightCamsDrivePrivate::Approach(SmoothTime, Context.DeltaTime);
		}
		Offset = Typed->Offset;
	}
	if (!Offset.ContainsNaN())
	{
		Pose.Pivot += Offset;
		Pose.Location += Offset;
	}
}
