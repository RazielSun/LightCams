// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsAdoption.h"
#include "LightCamsComponent.h"
#include "LightCamsLog.h"
#include "LightCamsWorldSubsystem.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "UObject/UObjectIterator.h"

/** The lightcams.* console commands; non-Shipping only. */
namespace LightCamsConsole
{
#if !UE_BUILD_SHIPPING
	FAutoConsoleCommandWithWorldAndArgs CCmdTraumaAt(
		TEXT("lightcams.TraumaAt"), TEXT("Trauma from a world event for every LightCams camera in this world: <x> <y> <z> <amount> <inner radius> <outer radius>."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() != 6) { UE_LOG(LogLightCams, Warning, TEXT("lightcams.TraumaAt needs x y z amount inner outer.")); return; }
			const FVector Location(FCString::Atod(*Args[0]), FCString::Atod(*Args[1]), FCString::Atod(*Args[2]));
			const int32 Reached = ULightCamsComponent::AddTraumaAt(World, Location, FCString::Atof(*Args[3]), FCString::Atof(*Args[4]), FCString::Atof(*Args[5]));
			UE_LOG(LogLightCams, Display, TEXT("lightcams.TraumaAt: %d camera(s)."), Reached);
		}));

	void ForEachInWorld(UWorld* World, TFunctionRef<void(ULightCamsComponent&)> Visitor)
	{
		const ULightCamsWorldSubsystem* Registry = ULightCamsWorldSubsystem::Get(World);
		if (!Registry) return;
		TArray<ULightCamsComponent*> Components;
		Registry->GetComponents(Components);
		for (ULightCamsComponent* Component : Components) { Visitor(*Component); }
	}

	FAutoConsoleCommandWithWorld CCmdDump(
		TEXT("lightcams.Dump"), TEXT("Log LightCams components in this console world."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			int32 Count = 0;
			ForEachInWorld(World, [&Count](ULightCamsComponent& Component) { Component.DumpToLog(); ++Count; });
			UE_LOG(LogLightCams, Display, TEXT("lightcams.Dump: %d component(s)."), Count);
		}));

	FAutoConsoleCommandWithWorldAndArgs CCmdForce(
		TEXT("lightcams.Force"), TEXT("Force an exact loaded mode object/name in this world; no argument clears."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() > 1) { UE_LOG(LogLightCams, Warning, TEXT("lightcams.Force accepts zero or one mode name.")); return; }
			if (Args.IsEmpty())
			{
				ForEachInWorld(World, [](ULightCamsComponent& Component) { Component.ClearRequest(&Component); });
				UE_LOG(LogLightCams, Display, TEXT("lightcams.Force: cleared."));
				return;
			}
			TArray<ULightCamsModeAsset*> Matches;
			for (TObjectIterator<ULightCamsModeAsset> It; It; ++It)
			{
				if (It->GetName() == Args[0] || It->GetPathName() == Args[0]) Matches.Add(*It);
			}
			if (Matches.Num() != 1)
			{
				UE_LOG(LogLightCams, Warning, TEXT("lightcams.Force: '%s' matched %d loaded mode assets."), *Args[0], Matches.Num());
				return;
			}
			ForEachInWorld(World, [Mode = Matches[0]](ULightCamsComponent& Component) { Component.RequestMode(&Component, Mode, MAX_int32); });
			UE_LOG(LogLightCams, Display, TEXT("lightcams.Force: %s."), *Matches[0]->GetPathName());
		}));

	FAutoConsoleCommandWithWorldAndArgs CCmdParam(
		TEXT("lightcams.Param"), TEXT("Force a tagged parameter on every LightCams component in this world over gameplay and hints: <tag> <value>, e.g. LightCams.Param.Shoulder -1; <tag> alone gives it back."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const FGameplayTag Tag = Args.Num() == 1 || Args.Num() == 2 ? FGameplayTag::RequestGameplayTag(FName(*Args[0]), false) : FGameplayTag();
			if (!Tag.IsValid() || (Args.Num() == 2 && !Args[1].IsNumeric())) { UE_LOG(LogLightCams, Warning, TEXT("lightcams.Param needs a registered tag and a number, or the tag alone.")); return; }
			if (Args.Num() == 1)
			{
				ForEachInWorld(World, [&Tag](ULightCamsComponent& Component) { Component.ClearParamOverride(&Component, Tag); });
				return;
			}
			// The component is the console's source, as for lightcams.Force; the top priority puts it over every hint.
			ForEachInWorld(World, [&Tag, Value = FCString::Atof(*Args[1])](ULightCamsComponent& Component)
			{
				Component.SetParamOverride(&Component, Tag, Value, 1.0f, Value, MAX_int32);
			});
		}));

	FAutoConsoleCommandWithWorldAndArgs CCmdKick(
		TEXT("lightcams.ViewKick"), TEXT("Queue a view kick on every LightCams component in this world: <pitch> [yaw] in degrees."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.IsEmpty() || Args.Num() > 2) { UE_LOG(LogLightCams, Warning, TEXT("lightcams.ViewKick needs a pitch and an optional yaw.")); return; }
			const FRotator Kick(FCString::Atof(*Args[0]), Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0.0f, 0.0f);
			ForEachInWorld(World, [&Kick](ULightCamsComponent& Component) { Component.AddViewKick(Kick); });
		}));

	FAutoConsoleCommandWithWorldAndArgs CCmdTrauma(
		TEXT("lightcams.Trauma"), TEXT("Add shake trauma on every LightCams component in this world: <amount>, 0..1."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() != 1) { UE_LOG(LogLightCams, Warning, TEXT("lightcams.Trauma needs one amount.")); return; }
			ForEachInWorld(World, [Amount = FCString::Atof(*Args[0])](ULightCamsComponent& Component) { Component.AddTrauma(Amount); });
		}));

	FAutoConsoleCommandWithWorldAndArgs CCmdPunch(
		TEXT("lightcams.FovPunch"), TEXT("Queue a field-of-view punch on every LightCams component in this world: <degrees>."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() != 1) { UE_LOG(LogLightCams, Warning, TEXT("lightcams.FovPunch needs one number of degrees.")); return; }
			ForEachInWorld(World, [Degrees = FCString::Atof(*Args[0])](ULightCamsComponent& Component) { Component.AddFovPunch(Degrees); });
		}));

	FAutoConsoleCommandWithWorldAndArgs CCmdEvent(
		TEXT("lightcams.Event"), TEXT("Send a camera event to every LightCams component in this world: <registered tag> [amount] [pitch yaw roll], e.g. LightCams.Event.Trauma 0.5."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			FLightCamsEvent Event;
			Event.Type = !Args.IsEmpty() ? FGameplayTag::RequestGameplayTag(FName(*Args[0]), false) : FGameplayTag();
			if (!Event.Type.IsValid() || (Args.Num() != 1 && Args.Num() != 2 && Args.Num() != 5))
			{
				UE_LOG(LogLightCams, Warning, TEXT("lightcams.Event needs a registered tag, an optional amount and an optional pitch yaw roll."));
				return;
			}
			Event.Amount = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0.0f;
			if (Args.Num() == 5) { Event.Rotation = FRotator(FCString::Atof(*Args[2]), FCString::Atof(*Args[3]), FCString::Atof(*Args[4])); }
			int32 Taken = 0;
			ForEachInWorld(World, [&Event, &Taken](ULightCamsComponent& Component) { Taken += Component.SendCameraEvent(Event) ? 1 : 0; });
			UE_LOG(LogLightCams, Display, TEXT("lightcams.Event %s: taken by %d camera(s)."), *Event.Type.ToString(), Taken);
		}));

	/** An object path loads the rig; a bare name must match exactly one loaded rig. */
	ULightCamsRigAsset* FindRig(const FString& Name)
	{
		if (Name.Contains(TEXT("/")))
		{
			return LoadObject<ULightCamsRigAsset>(nullptr, *Name);
		}
		TArray<ULightCamsRigAsset*> Matches;
		for (TObjectIterator<ULightCamsRigAsset> It; It; ++It)
		{
			if (It->GetName() == Name) Matches.Add(*It);
		}
		return Matches.Num() == 1 ? Matches[0] : nullptr;
	}

	FAutoConsoleCommandWithWorldAndArgs CCmdAdopt(
		TEXT("lightcams.Adopt"), TEXT("Put LightCams on every local player's pawn in this world, also after respawn. Optional rig object path or loaded name; none keeps the configured rig or the built-in fallback."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ULightCamsAdoptionSubsystem* Adoption = World ? World->GetSubsystem<ULightCamsAdoptionSubsystem>() : nullptr;
			if (!Adoption || Args.Num() > 1) { UE_LOG(LogLightCams, Warning, TEXT("lightcams.Adopt needs a game world and at most one rig.")); return; }
			ULightCamsRigAsset* Rig = Args.IsEmpty() ? nullptr : FindRig(Args[0]);
			if (!Args.IsEmpty() && !Rig) { UE_LOG(LogLightCams, Warning, TEXT("lightcams.Adopt: '%s' is not one loadable rig."), *Args[0]); return; }
			Adoption->AdoptPlayers(Rig);
			UE_LOG(LogLightCams, Display, TEXT("lightcams.Adopt: %d actor(s), rig %s."), Adoption->NumAdopted(), *GetNameSafe(Rig));
		}));

	FAutoConsoleCommandWithWorld CCmdRelease(
		TEXT("lightcams.Release"), TEXT("Undo lightcams.Adopt in this world: remove added components and reactivate the cameras it switched off."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (ULightCamsAdoptionSubsystem* Adoption = World ? World->GetSubsystem<ULightCamsAdoptionSubsystem>() : nullptr)
			{
				Adoption->ReleaseAll();
			}
			UE_LOG(LogLightCams, Display, TEXT("lightcams.Release: done."));
		}));
#endif
}
