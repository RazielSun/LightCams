// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "LightCamsRuntime.h"

/** One source's value for a parameter, mixed by Weight over what lies below it. */
struct LIGHTCAMS_API FLightCamsParamOverride
{
	TWeakObjectPtr<const UObject> Source;
	FGameplayTag Name;
	float Value = 0.0f;
	float Weight = 1.0f;
	/** What the override mixes from when nothing lies below it: gameplay never set the parameter and no lower override has it. */
	float Below = 0.0f;
	int32 Priority = 0;
	uint64 Serial = 0;
};

/**
 * The parameters of one camera: a base value per tag that gameplay sets, and overrides that hints, the console and
 * other sources add on top and take away by source (as mode requests). Stages read the flattened result: the base,
 * then each override from the lowest priority up (the older first at equal priority) mixed in by its weight.
 */
class LIGHTCAMS_API FLightCamsParamTable
{
public:
	bool SetBase(FGameplayTag Name, float Value);
	void ClearBase(FGameplayTag Name);
	/** Adds or updates Source's override of Name; an update keeps its place among overrides of the same priority. */
	bool SetOverride(const UObject* Source, FGameplayTag Name, float Value, float Weight = 1.0f, float Below = 0.0f, int32 Priority = 0);
	void ClearOverride(const UObject* Source, FGameplayTag Name);
	void ClearOverrides(const UObject* Source);
	void Reset();
	/** The values stages read; overrides of destroyed sources drop out. */
	const FLightCamsParams& Get() const;
	const FLightCamsParams& GetBase() const { return Base; }
	/** The live overrides in the order they apply. */
	void GetOverrides(TArray<FLightCamsParamOverride>& Out) const;

private:
	FLightCamsParams Base;
	mutable FLightCamsParams Resolved;
	mutable TArray<FLightCamsParamOverride, TInlineAllocator<8>> Overrides;
	uint64 NextSerial = 0;
	mutable bool bDirty = true;

	void Prune() const;
};
