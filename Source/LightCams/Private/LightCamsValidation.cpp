// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsRuntime.h"

#include "Curves/CurveFloat.h"
#include "LightCamsStages.h"
#include "LightCamsRuntimePrivate.h"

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

	/** The first config type that occurs more often than its GetMaxCount allows; null when none does. */
	template <typename T>
	const UScriptStruct* FindOverLimit(const TArray<TInstancedStruct<T>>& Configs)
	{
		for (int32 Index = 0; Index < Configs.Num(); ++Index)
		{
			const int32 Max = Configs[Index].IsValid() ? Configs[Index].Get().GetMaxCount() : 0;
			if (Max <= 0) continue;
			const UScriptStruct* Type = Configs[Index].GetScriptStruct();
			int32 Count = 0;
			for (const TInstancedStruct<T>& Other : Configs) { Count += Other.GetScriptStruct() == Type ? 1 : 0; }
			if (Count > Max) return Type;
		}
		return nullptr;
	}

	/** Empty, bare base (what a struct sliced on its way in leaves) or invalid configs, then the per-rig limits. */
	template <typename T>
	FLightCamsValidationResult ValidateRigNodes(const TArray<TInstancedStruct<T>>& Configs, const TCHAR* Kind)
	{
		for (const TInstancedStruct<T>& Config : Configs)
		{
			if (!Config.IsValid())
			{
				return FLightCamsValidationResult::Invalid(FString::Printf(TEXT("Rig has an empty %s"), Kind));
			}
			if (Config.GetScriptStruct() == T::StaticStruct())
			{
				return FLightCamsValidationResult::Invalid(FString::Printf(TEXT("Rig has a %s of the bare base type"), Kind));
			}
			const FLightCamsValidationResult Result = Config.Get().Validate();
			if (!Result.bValid)
			{
				return Result;
			}
		}
		if (const UScriptStruct* Over = FindOverLimit(Configs))
		{
			return FLightCamsValidationResult::Invalid(FString::Printf(TEXT("Rig has too many %s %ss"), *Over->GetName(), Kind));
		}
		return FLightCamsValidationResult::Valid();
	}

	/** Pivot and Lens are required in an authored mode; no stage type above its GetMaxCount. */
	FLightCamsValidationResult ValidateShippedStages(const TArray<TInstancedStruct<FLightCamsStage>>& Stages)
	{
		const bool bPivot = Stages.ContainsByPredicate([](const TInstancedStruct<FLightCamsStage>& Stage) { return Stage.GetPtr<FLightCamsStage_Pivot>() != nullptr; });
		const bool bLens = Stages.ContainsByPredicate([](const TInstancedStruct<FLightCamsStage>& Stage) { return Stage.GetPtr<FLightCamsStage_Lens>() != nullptr; });
		if (!bPivot || !bLens)
		{
			return FLightCamsValidationResult::Invalid(TEXT("Mode needs a Pivot stage and a Lens stage"));
		}
		if (const UScriptStruct* Over = FindOverLimit(Stages))
		{
			return FLightCamsValidationResult::Invalid(FString::Printf(TEXT("Mode has a duplicate singleton stage (%s)"), *Over->GetName()));
		}
		return FLightCamsValidationResult::Valid();
	}

	FLightCamsValidationResult ValidateTransitions(const TArray<FLightCamsTransition>& Transitions)
	{
		for (int32 Index = 0; Index < Transitions.Num(); ++Index)
		{
			const FLightCamsTransition& Transition = Transitions[Index];
			if (!Transition.To || !Transition.To->IsRuntimeValid()
				|| (Transition.From && !Transition.From->IsRuntimeValid())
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

namespace LightCamsValidationCache
{
	/** Starts at 1 so a zero-initialized cache is always stale. */
	static uint32 Generation = 1;
}

void LightCamsInvalidateValidation()
{
	++LightCamsValidationCache::Generation;
	if (LightCamsValidationCache::Generation == 0) { LightCamsValidationCache::Generation = 1; }
}

uint32 LightCamsValidationGeneration()
{
	return LightCamsValidationCache::Generation;
}

namespace LightCamsValidationCache
{
	uint32 NextRevision(uint32 Revision)
	{
		return Revision + 1 == 0 ? 1 : Revision + 1;
	}

	void Mix(uint64& Key, uint64 Value)
	{
		Key = (Key ^ Value) * 1099511628211ull;
	}
}

bool ULightCamsModeAsset::IsRuntimeValid() const
{
	if (ValidatedGeneration != LightCamsValidationCache::Generation || ValidatedRevision != Revision)
	{
		bValidatedResult = ValidateRuntime().bValid;
		ValidatedGeneration = LightCamsValidationCache::Generation;
		ValidatedRevision = Revision;
	}
	return bValidatedResult;
}

uint64 ULightCamsRigAsset::GetDependencyKey() const
{
	uint64 Key = 14695981039346656037ull;
	LightCamsValidationCache::Mix(Key, Revision);
	auto Add = [&Key](const ULightCamsModeAsset* Mode)
	{
		LightCamsValidationCache::Mix(Key, static_cast<uint64>(reinterpret_cast<UPTRINT>(Mode)));
		LightCamsValidationCache::Mix(Key, Mode ? Mode->GetRevision() : 0u);
	};
	// Every frame's validity check reads this: the rig's own arrays, never a copy (a rig of more modes than
	// GetAllModes keeps inline allocated on every frame). A mode named twice mixes twice, which keeps the key stable.
	Add(DefaultMode);
	for (const TObjectPtr<ULightCamsModeAsset>& Mode : Modes)
	{
		Add(Mode);
	}
	for (const FLightCamsTransition& Transition : Transitions)
	{
		Add(Transition.From);
		Add(Transition.To);
	}
	return Key;
}

TArray<ULightCamsModeAsset*, TInlineAllocator<16>> ULightCamsRigAsset::GetAllModes() const
{
	TArray<ULightCamsModeAsset*, TInlineAllocator<16>> All;
	All.AddUnique(DefaultMode);
	for (const TObjectPtr<ULightCamsModeAsset>& Mode : Modes)
	{
		All.AddUnique(Mode);
	}
	for (const FLightCamsTransition& Transition : Transitions)
	{
		All.AddUnique(Transition.From);
		All.AddUnique(Transition.To);
	}
	return All;
}

bool ULightCamsRigAsset::HasMode(const ULightCamsModeAsset* Mode) const
{
	return Mode && (DefaultMode == Mode || Modes.Contains(Mode)
		|| Transitions.ContainsByPredicate([Mode](const FLightCamsTransition& T) { return T.From == Mode || T.To == Mode; }));
}

ULightCamsModeAsset* ULightCamsRigAsset::FindMode(FGameplayTag ModeTag) const
{
	if (!ModeTag.IsValid())
	{
		return nullptr;
	}
	// GetAllModes' order without its copy: a hint retries this every frame.
	auto Matches = [ModeTag](const ULightCamsModeAsset* Mode) { return Mode && Mode->ModeTag == ModeTag; };
	if (Matches(DefaultMode))
	{
		return DefaultMode;
	}
	for (const TObjectPtr<ULightCamsModeAsset>& Mode : Modes)
	{
		if (Matches(Mode))
		{
			return Mode;
		}
	}
	for (const FLightCamsTransition& Transition : Transitions)
	{
		if (Matches(Transition.From))
		{
			return Transition.From;
		}
		if (Matches(Transition.To))
		{
			return Transition.To;
		}
	}
	return nullptr;
}

bool ULightCamsRigAsset::IsRuntimeValid() const
{
	const uint64 Key = GetDependencyKey();
	if (ValidatedGeneration != LightCamsValidationCache::Generation || ValidatedKey != Key)
	{
		bValidatedResult = ValidateRuntime().bValid;
		ValidatedGeneration = LightCamsValidationCache::Generation;
		ValidatedKey = Key;
	}
	return bValidatedResult;
}

void ULightCamsModeAsset::PostLoad()
{
	Super::PostLoad();
	MarkModified();
}

void ULightCamsRigAsset::PostLoad()
{
	Super::PostLoad();
	MarkModified();
}

void ULightCamsModeAsset::MarkModified()
{
	Revision = LightCamsValidationCache::NextRevision(Revision);
}

void ULightCamsRigAsset::MarkModified()
{
	Revision = LightCamsValidationCache::NextRevision(Revision);
}

#if WITH_EDITOR
void ULightCamsModeAsset::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	MarkModified();
}

void ULightCamsModeAsset::PostEditUndo()
{
	Super::PostEditUndo();
	MarkModified();
}

void ULightCamsRigAsset::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	MarkModified();
}

void ULightCamsRigAsset::PostEditUndo()
{
	Super::PostEditUndo();
	MarkModified();
}
#endif
FLightCamsValidationResult ULightCamsModeAsset::ValidateRuntime() const
{
	if (Stages.IsEmpty())
	{
		return FLightCamsValidationResult::Invalid(TEXT("Mode has no stages"));
	}
	if (!FMath::IsFinite(BlendIn) || BlendIn < 0.0f || !FMath::IsFinite(BlendExponent) || !FMath::IsFinite(PitchMin)
		|| !FMath::IsFinite(PitchMax) || PitchMin > PitchMax || PitchMin < -90.0f || PitchMax > 90.0f
		|| !FMath::IsFinite(MinActiveTime) || MinActiveTime < 0.0f
		|| !FMath::IsFinite(Recenter.Delay) || Recenter.Delay < 0.0f || !FMath::IsFinite(Recenter.YawSpeed) || Recenter.YawSpeed < 0.0f
		|| !FMath::IsFinite(Recenter.MinSpeed) || Recenter.MinSpeed < 0.0f || !FMath::IsFinite(Recenter.RestPitch)
		|| FMath::Abs(Recenter.RestPitch) > 89.0f || !FMath::IsFinite(Recenter.PitchSpeed) || Recenter.PitchSpeed < 0.0f)
	{
		return FLightCamsValidationResult::Invalid(TEXT("Mode scalar is invalid"));
	}
	for (int32 Index = 0; Index < Stages.Num(); ++Index)
	{
		if (!Stages[Index].IsValid())
		{
			return FLightCamsValidationResult::Invalid(TEXT("Mode has an empty stage"));
		}
		if (Stages[Index].GetScriptStruct() == FLightCamsStage::StaticStruct())
		{
			return FLightCamsValidationResult::Invalid(TEXT("Mode has a stage of the bare base type"));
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
	if (!DefaultMode || !DefaultMode->IsRuntimeValid())
	{
		return FLightCamsValidationResult::Invalid(TEXT("Rig default mode is invalid"));
	}
	if (!FMath::IsFinite(PitchLimitBlendSpeed) || PitchLimitBlendSpeed < 0.0f)
	{
		return FLightCamsValidationResult::Invalid(TEXT("Rig pitch speed is invalid"));
	}
	const FLightCamsValidationResult SolverValidation = LightCamsRuntimePrivate::ValidateRigNodes(Solvers, TEXT("solver"));
	if (!SolverValidation.bValid)
	{
		return SolverValidation;
	}
	if (!FMath::IsFinite(BlendAimDistance) || BlendAimDistance <= 0.0f)
	{
		return FLightCamsValidationResult::Invalid(TEXT("Rig blend aim distance is invalid"));
	}
	const FLightCamsValidationResult AdditiveValidation = LightCamsRuntimePrivate::ValidateRigNodes(Additives, TEXT("additive"));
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

void ULightCamsModeAsset::GetAuthoringWarnings(TArray<FString>& Out) const
{
	Out.Reset();
	const UEnum* Phases = StaticEnum<ELightCamsStagePhase>();
	// The latest phase so far and the stage that set it; a stage of an earlier phase after it is out of place.
	ELightCamsStagePhase Latest = ELightCamsStagePhase::Pivot;
	const UScriptStruct* LatestType = nullptr;
	for (int32 Index = 0; Index < Stages.Num(); ++Index)
	{
		if (!Stages[Index].IsValid()) continue;
		const ELightCamsStagePhase Phase = Stages[Index].Get().GetPhase();
		if (Phase == ELightCamsStagePhase::Any) continue;
		if (LatestType && Phase < Latest)
		{
			Out.Add(FString::Printf(TEXT("Stage %d (%s, %s phase) comes after %s (%s phase): it belongs before it."), Index,
				*Stages[Index].GetScriptStruct()->GetName(), *Phases->GetNameStringByValue(static_cast<int64>(Phase)),
				*LatestType->GetName(), *Phases->GetNameStringByValue(static_cast<int64>(Latest))));
			continue;
		}
		Latest = Phase;
		LatestType = Stages[Index].GetScriptStruct();
	}
}

FLightCamsValidationResult ULightCamsRigAsset::ValidateAuthoring() const
{
	// Not a runtime check: a listed mode half-way through an edit only sits out (the resolver skips invalid modes).
	for (const TObjectPtr<ULightCamsModeAsset>& Mode : Modes)
	{
		if (!Mode || !Mode->IsRuntimeValid())
		{
			return FLightCamsValidationResult::Invalid(TEXT("Rig mode list holds a missing or invalid mode"));
		}
	}
	const FLightCamsValidationResult Runtime = ValidateRuntime();
	if (!Runtime.bValid)
	{
		return Runtime;
	}
	const TArray<ULightCamsModeAsset*, TInlineAllocator<16>> All = GetAllModes();
	for (int32 Index = 0; Index < All.Num(); ++Index)
	{
		for (int32 OtherIndex = Index + 1; All[Index] && OtherIndex < All.Num(); ++OtherIndex)
		{
			if (All[OtherIndex] && All[Index]->ModeTag.IsValid() && All[Index]->ModeTag == All[OtherIndex]->ModeTag)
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
	TArray<FString> Warnings;
	GetAuthoringWarnings(Warnings);
	for (const FString& Warning : Warnings)
	{
		Context.AddWarning(FText::FromString(Warning));
	}
	return CombineDataValidationResults(Inherited, Own);
}

EDataValidationResult ULightCamsRigAsset::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult Inherited = Super::IsDataValid(Context);
	const EDataValidationResult Own = LightCamsRuntimePrivate::Report(ValidateAuthoring(), Context);
	return CombineDataValidationResults(Inherited, Own);
}
#endif
