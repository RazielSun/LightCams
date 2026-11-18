// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS && WITH_EDITOR

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/MapTestSpawner.h"
#include "CQTest.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameMapsSettings.h"
#include "LightCamsAdoption.h"
#include "LightCamsComponent.h"
#include "Support/LightCamsHostMode.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"

namespace FLightCamsHostAdoptionSpecPrivate
{
	/** The host's own map and pawn: -LightCamsHostMap=<map> else the game default map; -LightCamsHostRig=<rig> else the fallback. */
	FString HostMap()
	{
		FString Map = UGameMapsSettings::GetGameDefaultMap();
		FParse::Value(FCommandLine::Get(), TEXT("LightCamsHostMap="), Map);
		return FPackageName::ObjectPathToPackageName(Map);
	}

	ULightCamsRigAsset* HostRig()
	{
		FString Rig;
		return FParse::Value(FCommandLine::Get(), TEXT("LightCamsHostRig="), Rig) ? LoadObject<ULightCamsRigAsset>(nullptr, *Rig) : nullptr;
	}

	FTimespan Timeout()
	{
		int32 Seconds = 60;
		FParse::Value(FCommandLine::Get(), TEXT("LightCamsHostTimeout="), Seconds);
		return FTimespan::FromSeconds(Seconds);
	}
}

using namespace FLightCamsHostAdoptionSpecPrivate;

/** Drop-in check on a real host map in PIE; opt in with the LightCamsHost. filter. */
TEST_CLASS_WITH_FLAGS(FLightCamsHostAdoptionSpec, "LightCamsHost.Adoption",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	TUniquePtr<FMapTestSpawner> Spawner;
	TWeakObjectPtr<APawn> Pawn;
	TWeakObjectPtr<ULightCamsComponent> Adopted;
	TArray<TWeakObjectPtr<UCameraComponent>> Replaced;
	uint64 Mark = 0;
	/** The view before adoption, relative to the pawn: the mimic fallback must keep it. */
	FVector ViewBefore = FVector::ZeroVector;
	/** With a vertical aspect constraint the ratio scales the picture as much as the FOV does. */
	float AspectBefore = 0.0f;
	bool bMimic = false;

	FLightCamsHostAniMantisMode AniMantisMode;

	AFTER_EACH()
	{
		AniMantisMode.Restore();
	}

	BEFORE_EACH()
	{
		AniMantisMode.Pin();
		AddInfo(FString::Printf(TEXT("characters run on the %s"), FLightCamsHostAniMantisMode::Describe()));
		const FString Map = HostMap();
		ASSERT_THAT(IsTrue(FPackageName::DoesPackageExist(Map)));
		// Host Blueprints can log runtime errors that are not about the camera, e.g. Niagara under -nullrhi.
		if (FParse::Param(FCommandLine::Get(), TEXT("LightCamsHostAllowBlueprintErrors")))
		{
			TestRunner->AddExpectedError(TEXT("Blueprint Runtime Error"), EAutomationExpectedErrorFlags::Contains, 0);
		}
		Spawner = MakeUnique<FMapTestSpawner>(FPackageName::GetLongPackagePath(Map), FPackageName::GetShortName(Map));
		Spawner->AddWaitUntilLoadedCommand(TestRunner);
	}

	ULightCamsAdoptionSubsystem* Adoption() { return Spawner->GetWorld().GetSubsystem<ULightCamsAdoptionSubsystem>(); }

	bool Evaluated(uint64 After) const { return Adopted.IsValid() && Adopted->GetLastEvaluationFrame() > After; }

	TEST_METHOD(AdoptsThePlayerPawnDrivesTheViewAndReleases)
	{
		TestCommandBuilder
			.StartWhen(TEXT("a player pawn"), [this] { Pawn = Spawner->FindFirstPlayerPawn(); return Pawn.IsValid(); }, Timeout())
			.Then(TEXT("adopt"), [this]
			{
				TInlineComponentArray<UCameraComponent*> Cameras(Pawn.Get());
				for (UCameraComponent* Camera : Cameras)
				{
					// A LightCams camera already there (a host that adopts its pawn itself) is not one adoption replaces.
					if (Camera->IsActive() && !Camera->IsA<ULightCamsComponent>()) Replaced.Add(Camera);
				}
				const APlayerCameraManager* Before = Spawner->GetWorld().GetFirstPlayerController()->PlayerCameraManager;
				ViewBefore = Before->GetCameraLocation() - Pawn->GetActorLocation();
				AspectBefore = Before->GetCameraCacheView().AspectRatio;
				bMimic = HostRig() == nullptr;
				Adoption()->AdoptPlayers(HostRig());
				Adopted = Pawn->FindComponentByClass<ULightCamsComponent>();
				ASSERT_THAT(IsTrue(Adopted.IsValid()));
				AddInfo(FString::Printf(TEXT("host pawn %s, %d camera(s) replaced, rig %s, manager %s"), *Pawn->GetClass()->GetName(),
					Replaced.Num(), *GetNameSafe(Adopted->GetRig()), *GetNameSafe(Spawner->GetWorld().GetFirstPlayerController()->PlayerCameraManager)));
			})
			.Until(TEXT("evaluated"), [this] { return Evaluated(0); }, Timeout())
			.Then(TEXT("mark"), [this] { Mark = Adopted->GetLastEvaluationFrame(); })
			.Until(TEXT("one more frame"), [this] { return Evaluated(Mark); }, Timeout())
			.Then(TEXT("view and release"), [this]
			{
				const APlayerCameraManager* Manager = Spawner->GetWorld().GetFirstPlayerController()->PlayerCameraManager;
				ASSERT_THAT(IsTrue(Manager->GetCameraLocation().Equals(Adopted->GetComponentLocation(), 1.0)));
				if (bMimic)
				{
					const FVector ViewAfter = Manager->GetCameraLocation() - Pawn->GetActorLocation();
					AddInfo(FString::Printf(TEXT("mimic: view moved %.1f cm relative to the pawn"), FVector::Dist(ViewBefore, ViewAfter)));
					ASSERT_THAT(IsTrue(FVector::Dist(ViewBefore, ViewAfter) < 30.0, TEXT("adopting without a rig changed the picture")));
					ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(AspectBefore, Manager->GetCameraCacheView().AspectRatio, 0.01f),
						TEXT("adopting without a rig changed the aspect ratio")));
				}
				for (const TWeakObjectPtr<UCameraComponent>& Camera : Replaced)
				{
					ASSERT_THAT(IsTrue(Camera.IsValid() && !Camera->IsActive()));
				}
				Adoption()->ReleaseAll();
				for (const TWeakObjectPtr<UCameraComponent>& Camera : Replaced)
				{
					ASSERT_THAT(IsTrue(Camera.IsValid() && Camera->IsActive()));
				}
			});
	}
};

#endif
