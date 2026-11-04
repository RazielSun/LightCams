// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsRuntime.h"

#include "Curves/CurveFloat.h"
#include "LightCamsAdditives.h"
#include "LightCamsRuntimePrivate.h"
#include "LightCamsSolverCollision.h"
#include "LightCamsStageOrbit.h"
#include "LightCamsStagePivot.h"
#include "LightCamsStagePivotDamping.h"

FLightCamsValidationResult LightCamsValidateCurve(const FRuntimeFloatCurve& Curve, const TCHAR* Name)
{
	const FRichCurve* Rich = Curve.GetRichCurveConst();
	if (!Rich || Rich->GetNumKeys() == 0)
	{
		return FLightCamsValidationResult::Invalid(FString::Printf(TEXT("%s is empty"), Name));
	}
	for (const FRichCurveKey& Key : Rich->GetConstRefOfKeys())
	{
		if (!FMath::IsFinite(Key.Time) || !FMath::IsFinite(Key.Value)
			|| !FMath::IsFinite(Key.ArriveTangent) || !FMath::IsFinite(Key.LeaveTangent))
		{
			return FLightCamsValidationResult::Invalid(FString::Printf(TEXT("%s has a non-finite key"), Name));
		}
	}
	return FLightCamsValidationResult::Valid();
}

namespace LightCamsRuntimePrivate
{

	FLightCamsValidationResult ValidateSolvers(const TArray<TInstancedStruct<FLightCamsSolver>>& Solvers)
	{
		int32 CollisionSolvers = 0;
		for (const TInstancedStruct<FLightCamsSolver>& Solver : Solvers)
		{
			if (!Solver.IsValid())
			{
				return FLightCamsValidationResult::Invalid(TEXT("Rig has an empty solver"));
			}
			const FLightCamsValidationResult Result = Solver.Get().Validate();
			if (!Result.bValid)
			{
				return Result;
			}
			CollisionSolvers += Solver.GetPtr<FLightCamsSolver_Collision>() ? 1 : 0;
		}
		return CollisionSolvers > 1
			? FLightCamsValidationResult::Invalid(TEXT("Rig has more than one collision solver"))
			: FLightCamsValidationResult::Valid();
	}

	FLightCamsValidationResult ValidateAdditives(const TArray<TInstancedStruct<FLightCamsAdditive>>& Additives)
	{
		for (const TInstancedStruct<FLightCamsAdditive>& Additive : Additives)
		{
			if (!Additive.IsValid())
			{
				return FLightCamsValidationResult::Invalid(TEXT("Rig has an empty additive"));
			}
			const FLightCamsValidationResult Result = Additive.Get().Validate();
			if (!Result.bValid)
			{
				return Result;
			}
		}
		return FLightCamsValidationResult::Valid();
	}

	template <typename T>
	int32 CountStages(const TArray<TInstancedStruct<FLightCamsStage>>& Stages)
	{
		int32 Count = 0;
		for (const TInstancedStruct<FLightCamsStage>& Stage : Stages)
		{
			Count += Stage.GetPtr<T>() ? 1 : 0;
		}
		return Count;
	}

	/** Pivot and Lens are required in an authored mode; every shipped stage is a singleton. */
	FLightCamsValidationResult ValidateShippedStages(const TArray<TInstancedStruct<FLightCamsStage>>& Stages)
	{
		const int32 Pivot = CountStages<FLightCamsStage_Pivot>(Stages);
		const int32 Lens = CountStages<FLightCamsStage_Lens>(Stages);
		if (Pivot == 0 || Lens == 0)
		{
			return FLightCamsValidationResult::Invalid(TEXT("Mode needs a Pivot stage and a Lens stage"));
		}
		if (Pivot > 1 || Lens > 1 || CountStages<FLightCamsStage_CrouchOffset>(Stages) > 1
			|| CountStages<FLightCamsStage_OrbitByPitch>(Stages) > 1 || CountStages<FLightCamsStage_Shoulder>(Stages) > 1
			|| CountStages<FLightCamsStage_PivotDamping>(Stages) > 1)
		{
			return FLightCamsValidationResult::Invalid(TEXT("Mode has a duplicate singleton stage"));
		}
		return FLightCamsValidationResult::Valid();
	}

	FLightCamsValidationResult ValidateTransitions(const TArray<FLightCamsTransition>& Transitions)
	{
		for (int32 Index = 0; Index < Transitions.Num(); ++Index)
		{
			const FLightCamsTransition& Transition = Transitions[Index];
			if (!Transition.To || !Transition.To->ValidateRuntime().bValid
				|| (Transition.From && !Transition.From->ValidateRuntime().bValid)
				|| !FMath::IsFinite(Transition.BlendTime) || Transition.BlendTime < 0.0f
				|| !FMath::IsFinite(Transition.BlendExponent))
			{
				return FLightCamsValidationResult::Invalid(TEXT("Rig transition is invalid"));
			}
			for (int32 OtherIndex = Index + 1; OtherIndex < Transitions.Num(); ++OtherIndex)
			{
				const FLightCamsTransition& Other = Transitions[OtherIndex];
				if (Transition.From == Other.From && Transition.To == Other.To)
				{
					return FLightCamsValidationResult::Invalid(TEXT("Rig has duplicate transitions"));
				}
			}
		}
		return FLightCamsValidationResult::Valid();
	}
}

FLightCamsValidationResult ULightCamsModeAsset::ValidateRuntime() const
{
	if (!ModeTag.IsValid())
	{
		return FLightCamsValidationResult::Invalid(TEXT("Mode tag is invalid"));
	}
	if (Stages.IsEmpty())
	{
		return FLightCamsValidationResult::Invalid(TEXT("Mode has no stages"));
	}
	if (!FMath::IsFinite(BlendIn) || BlendIn < 0.0f || !FMath::IsFinite(BlendExponent) || !FMath::IsFinite(PitchMin)
		|| !FMath::IsFinite(PitchMax) || PitchMin > PitchMax || PitchMin < -90.0f || PitchMax > 90.0f)
	{
		return FLightCamsValidationResult::Invalid(TEXT("Mode scalar is invalid"));
	}
	for (int32 Index = 0; Index < Stages.Num(); ++Index)
	{
		if (!Stages[Index].IsValid())
		{
			return FLightCamsValidationResult::Invalid(TEXT("Mode has an empty stage"));
		}
		const FLightCamsStage& Stage = Stages[Index].Get();
		const FLightCamsValidationResult StageResult = Stage.Validate();
		if (!StageResult.bValid)
		{
			return StageResult;
		}
		if (Stage.SupportsHandOver() && !Stage.GetStateType())
		{
			return FLightCamsValidationResult::Invalid(TEXT("Stateless stage enables hand-over"));
		}
		for (int32 OtherIndex = Index + 1; OtherIndex < Stages.Num(); ++OtherIndex)
		{
			if (Stages[OtherIndex].IsValid()
				&& LightCamsRuntimePrivate::SameHandOverIdentity(Stage, Stages[OtherIndex].Get()))
			{
				return FLightCamsValidationResult::Invalid(TEXT("Mode has duplicate hand-over identities"));
			}
		}
	}
	FLightCamsStateLayout Layout;
	FString Error;
	if (!Layout.Build(Stages, &Error))
	{
		return FLightCamsValidationResult::Invalid(MoveTemp(Error));
	}
	return FLightCamsValidationResult::Valid();
}

FLightCamsValidationResult ULightCamsRigAsset::ValidateRuntime() const
{
	if (!DefaultMode || !DefaultMode->ValidateRuntime().bValid)
	{
		return FLightCamsValidationResult::Invalid(TEXT("Rig default mode is invalid"));
	}
	if (!FMath::IsFinite(PitchLimitBlendSpeed) || PitchLimitBlendSpeed < 0.0f)
	{
		return FLightCamsValidationResult::Invalid(TEXT("Rig pitch speed is invalid"));
	}
	const FLightCamsValidationResult SolverValidation = LightCamsRuntimePrivate::ValidateSolvers(Solvers);
	if (!SolverValidation.bValid)
	{
		return SolverValidation;
	}
	const FLightCamsValidationResult AdditiveValidation = LightCamsRuntimePrivate::ValidateAdditives(Additives);
	if (!AdditiveValidation.bValid)
	{
		return AdditiveValidation;
	}
	const FLightCamsValidationResult TransitionValidation =
		LightCamsRuntimePrivate::ValidateTransitions(Transitions);
	if (!TransitionValidation.bValid)
	{
		return TransitionValidation;
	}

	FLightCamsStateLayout Layout;
	TArray<int32> SolverToSlot;
	TArray<int32> AdditiveToSlot;
	FString Error;
	if (!Layout.BuildRig(Solvers, Additives, SolverToSlot, AdditiveToSlot, &Error))
	{
		return FLightCamsValidationResult::Invalid(MoveTemp(Error));
	}
	return FLightCamsValidationResult::Valid();
}

FLightCamsValidationResult ULightCamsModeAsset::ValidateAuthoring() const
{
	const FLightCamsValidationResult Runtime = ValidateRuntime();
	return Runtime.bValid ? LightCamsRuntimePrivate::ValidateShippedStages(Stages) : Runtime;
}

FLightCamsValidationResult ULightCamsRigAsset::ValidateAuthoring() const
{
	const FLightCamsValidationResult Runtime = ValidateRuntime();
	if (!Runtime.bValid)
	{
		return Runtime;
	}
	TArray<const ULightCamsModeAsset*, TInlineAllocator<8>> Modes;
	Modes.AddUnique(DefaultMode);
	for (const FLightCamsTransition& Transition : Transitions)
	{
		Modes.AddUnique(Transition.From);
		Modes.AddUnique(Transition.To);
	}
	for (int32 Index = 0; Index < Modes.Num(); ++Index)
	{
		for (int32 OtherIndex = Index + 1; Modes[Index] && OtherIndex < Modes.Num(); ++OtherIndex)
		{
			if (Modes[OtherIndex] && Modes[Index]->ModeTag == Modes[OtherIndex]->ModeTag)
			{
				return FLightCamsValidationResult::Invalid(TEXT("Rig modes share a mode tag"));
			}
		}
	}
	return FLightCamsValidationResult::Valid();
}

#if WITH_EDITOR
namespace LightCamsRuntimePrivate
{
	EDataValidationResult Report(const FLightCamsValidationResult& Result, FDataValidationContext& Context)
	{
		if (Result.bValid)
		{
			return EDataValidationResult::Valid;
		}
		Context.AddError(FText::FromString(Result.Reason));
		return EDataValidationResult::Invalid;
	}
}

EDataValidationResult ULightCamsModeAsset::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult Inherited = Super::IsDataValid(Context);
	const EDataValidationResult Own = LightCamsRuntimePrivate::Report(ValidateAuthoring(), Context);
	return CombineDataValidationResults(Inherited, Own);
}

EDataValidationResult ULightCamsRigAsset::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult Inherited = Super::IsDataValid(Context);
	const EDataValidationResult Own = LightCamsRuntimePrivate::Report(ValidateAuthoring(), Context);
	return CombineDataValidationResults(Inherited, Own);
}
#endif
