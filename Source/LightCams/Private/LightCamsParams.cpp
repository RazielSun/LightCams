// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsParams.h"

bool FLightCamsParamTable::SetBase(FGameplayTag Name, float Value)
{
	const bool bSet = Base.Set(Name, Value);
	bDirty |= bSet;
	return bSet;
}

void FLightCamsParamTable::ClearBase(FGameplayTag Name)
{
	bDirty |= Base.Remove(Name);
}

bool FLightCamsParamTable::SetOverride(const UObject* Source, FGameplayTag Name, float Value, float Weight, float Below, int32 Priority)
{
	if (!Source || !Name.IsValid() || !FMath::IsFinite(Value) || !FMath::IsFinite(Weight) || !FMath::IsFinite(Below))
	{
		return false;
	}
	FLightCamsParamOverride* Row = Overrides.FindByPredicate([Source, &Name](const FLightCamsParamOverride& Candidate)
	{
		return Candidate.Source.Get() == Source && Candidate.Name == Name;
	});
	if (!Row)
	{
		Row = &Overrides.AddDefaulted_GetRef();
		Row->Source = Source;
		Row->Name = Name;
		Row->Serial = ++NextSerial;
	}
	Row->Value = Value;
	Row->Weight = FMath::Clamp(Weight, 0.0f, 1.0f);
	Row->Below = Below;
	Row->Priority = Priority;
	bDirty = true;
	return true;
}

void FLightCamsParamTable::ClearOverride(const UObject* Source, FGameplayTag Name)
{
	bDirty |= Overrides.RemoveAll([Source, &Name](const FLightCamsParamOverride& Row) { return Row.Source.Get() == Source && Row.Name == Name; }) > 0;
}

void FLightCamsParamTable::ClearOverrides(const UObject* Source)
{
	bDirty |= Overrides.RemoveAll([Source](const FLightCamsParamOverride& Row) { return Row.Source.Get() == Source; }) > 0;
}

void FLightCamsParamTable::Reset()
{
	Base.Reset();
	Resolved.Reset();
	Overrides.Reset();
	bDirty = true;
}

void FLightCamsParamTable::Prune() const
{
	bDirty |= Overrides.RemoveAll([](const FLightCamsParamOverride& Row) { return !Row.Source.IsValid(); }) > 0;
}

void FLightCamsParamTable::GetOverrides(TArray<FLightCamsParamOverride>& Out) const
{
	Prune();
	Out.Reset(Overrides.Num());
	Out.Append(Overrides.GetData(), Overrides.Num());
	Out.StableSort([](const FLightCamsParamOverride& A, const FLightCamsParamOverride& B)
	{
		return A.Priority != B.Priority ? A.Priority < B.Priority : A.Serial < B.Serial;
	});
}

const FLightCamsParams& FLightCamsParamTable::Get() const
{
	Prune();
	if (!bDirty)
	{
		return Resolved;
	}
	Resolved = Base;
	if (!Overrides.IsEmpty())
	{
		TArray<const FLightCamsParamOverride*, TInlineAllocator<8>> Order;
		for (const FLightCamsParamOverride& Row : Overrides) { Order.Add(&Row); }
		Order.Sort([](const FLightCamsParamOverride& A, const FLightCamsParamOverride& B)
		{
			return A.Priority != B.Priority ? A.Priority < B.Priority : A.Serial < B.Serial;
		});
		for (const FLightCamsParamOverride* Row : Order)
		{
			const float* Below = Resolved.Find(Row->Name);
			Resolved.Set(Row->Name, FMath::Lerp(Below ? *Below : Row->Below, Row->Value, Row->Weight));
		}
	}
	bDirty = false;
	return Resolved;
}
