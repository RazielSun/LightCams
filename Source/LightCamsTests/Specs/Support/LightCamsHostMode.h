// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/Class.h"
#include "UObject/UnrealType.h"

/**
 * XR-14: which animation the LightCams host specs run on. By default AniMantis (when the host has it) does not
 * auto-adopt the characters: the specs see the template's own Animation Blueprint, so a change in AniMantis (a head
 * socket, the arms' pose) cannot turn a LightCams spec red or green. -LightCamsHostAniMantis keeps the host's AniMantis
 * settings (bAutoAdopt as DefaultGame.ini has it) for the second run. Without the AniMantis plugin it does nothing.
 * Pin before the map loads (BEFORE_EACH), Restore after the test (AFTER_EACH). The same file is in every host.
 */
struct FLightCamsHostAniMantisMode
{
	void Pin()
	{
		if (FParse::Param(FCommandLine::Get(), TEXT("LightCamsHostAniMantis")))
		{
			return;
		}
		const UClass* Class = FindObject<UClass>(nullptr, TEXT("/Script/AniMantis.AniMantisSettings"));
		Property = Class ? FindFProperty<FBoolProperty>(Class, TEXT("bAutoAdopt")) : nullptr;
		Settings = Property ? Class->GetDefaultObject() : nullptr;
		if (Settings)
		{
			bSaved = Property->GetPropertyValue_InContainer(Settings);
			Property->SetPropertyValue_InContainer(Settings, false);
		}
	}

	void Restore()
	{
		if (Settings)
		{
			Property->SetPropertyValue_InContainer(Settings, bSaved);
		}
		Settings = nullptr;
		Property = nullptr;
	}

	/** For the test log: which animation the characters ran on. */
	static const TCHAR* Describe()
	{
		return FParse::Param(FCommandLine::Get(), TEXT("LightCamsHostAniMantis")) ? TEXT("host AniMantis settings") : TEXT("template animation (AniMantis auto-adopt off)");
	}

private:
	FBoolProperty* Property = nullptr;
	UObject* Settings = nullptr;
	bool bSaved = false;
};