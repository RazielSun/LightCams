// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

// Mode probes on the host's own game mode (-LightCamsNetGameMode=<class path>, else the project's global default):
// listen server, dedicated server, split screen, respawn, camera cuts and a game switching cameras with SetActive.
// CQTest's PIE network component plays a new empty map, so the pawns are frozen in the air where the mode spawns them.

#include "Misc/AutomationTest.h"

#if WITH_AUTOMATION_TESTS && WITH_EDITOR

#include "Components/PIENetworkComponent.h"

#if ENABLE_PIE_NETWORK_TEST

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "CQTest.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameMapsSettings.h"
#include "Kismet/GameplayStatics.h"
#include "LightCamsAdoption.h"
#include "LightCamsComponent.h"
#include "LightCamsLog.h"
#include "LightCamsBuild.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/StrongObjectPtr.h"

namespace FLightCamsNetSpecPrivate
{
	const FTimespan NetTimeout = FTimespan::FromSeconds(180.0);
	using FState = FBasePIENetworkComponentState;

	TSubclassOf<AGameModeBase> HostGameMode()
	{
		FString Path = UGameMapsSettings::GetGlobalDefaultGameMode();
		FParse::Value(FCommandLine::Get(), TEXT("LightCamsNetGameMode="), Path);
		UClass* Class = Path.IsEmpty() ? nullptr : LoadClass<AGameModeBase>(nullptr, *Path);
		return Class ? Class : AGameModeBase::StaticClass();
	}

	/** An orbit 300 cm behind the eyes with the shipped additives; LagSpeed lags the pivot, bRecenter turns to the facing. */
	ULightCamsRigAsset* MakeRig(float LagSpeed = 0.0f, bool bRecenter = false)
	{
		ULightCamsModeAsset* Mode = NewObject<ULightCamsModeAsset>(GetTransientPackage());
		FLightCamsOrbitPreset Preset;
		Preset.Distance = 300.0f;
		Preset.LagSpeed = LagSpeed;
		Preset.bCrouch = false;
		if (bRecenter)
		{
			Preset.Recenter.bEnabled = true;
			Preset.Recenter.Delay = 0.0f;
			Preset.Recenter.MinSpeed = 0.0f;
			Preset.Recenter.YawSpeed = 90.0f;
			Preset.Recenter.Target = ELightCamsRecenterTarget::ActorForward;
		}
		LightCamsPresets::Orbit(*Mode, Preset);
		ULightCamsRigAsset* Rig = NewObject<ULightCamsRigAsset>(GetTransientPackage());
		Rig->DefaultMode = Mode;
		LightCamsPresets::Additives(*Rig);
		return Rig;
	}

	ULightCamsAdoptionSubsystem& Adoption(UWorld* World) { return *World->GetSubsystem<ULightCamsAdoptionSubsystem>(); }

	TArray<APawn*> Pawns(UWorld* World)
	{
		TArray<APawn*> Out;
		for (TActorIterator<APawn> It(World); It; ++It)
		{
			if (IsValid(*It) && !It->IsActorBeingDestroyed()) { Out.Add(*It); }
		}
		return Out;
	}

	ULightCamsComponent* LightCams(const AActor* Actor)
	{
		TInlineComponentArray<ULightCamsComponent*> Components(Actor);
		for (ULightCamsComponent* Component : Components)
		{
			if (IsValid(Component) && !Component->IsBeingDestroyed() && Component->IsRegistered()) { return Component; }
		}
		return nullptr;
	}

	/** A local player's pawn: the one a player on this machine controls. */
	bool IsLocalPlayerPawn(const APawn* Pawn)
	{
		const APlayerController* Controller = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
		return Controller && Controller->IsLocalController();
	}

	int32 CountPlayerPawns(UWorld* World, bool bLocalOnly)
	{
		int32 Count = 0;
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			const APlayerController* Controller = It->Get();
			Count += Controller && Controller->GetPawn() && (!bLocalOnly || Controller->IsLocalController()) ? 1 : 0;
		}
		return Count;
	}

	/** The new map has no floor: characters hover where they spawned. */
	void FreezePawns(UWorld* World)
	{
		for (APawn* Pawn : Pawns(World))
		{
			if (ACharacter* Character = Cast<ACharacter>(Pawn); Character && Character->GetCharacterMovement())
			{
				Character->GetCharacterMovement()->GravityScale = 0.0f;
				Character->GetCharacterMovement()->Velocity = FVector::ZeroVector;
				Character->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
			}
		}
	}

	FString RoleName(ENetRole Role)
	{
		switch (Role)
		{
		case ROLE_Authority: return TEXT("authority");
		case ROLE_AutonomousProxy: return TEXT("autonomous");
		case ROLE_SimulatedProxy: return TEXT("simulated");
		default: return TEXT("none");
		}
	}

	FString NetModeName(const UWorld* World)
	{
		switch (World->GetNetMode())
		{
		case NM_Standalone: return TEXT("standalone");
		case NM_DedicatedServer: return TEXT("dedicated");
		case NM_ListenServer: return TEXT("listen");
		default: return TEXT("client");
		}
	}

	/** One log line per pawn: role, who controls it, whether it carries a LightCams component. Returns the non-local adopted count. */
	int32 Report(const TCHAR* Probe, UWorld* World)
	{
		int32 Wrong = 0;
		for (APawn* Pawn : Pawns(World))
		{
			const bool bLocal = IsLocalPlayerPawn(Pawn);
			const bool bAdopted = LightCams(Pawn) != nullptr;
			Wrong += bAdopted && !bLocal ? 1 : 0;
			UE_LOG(LogLightCams, Display, TEXT("LightCamsNetProbe %s world=%s pawn=%s role=%s controller=%s local=%d lightcams=%d"), Probe,
				*NetModeName(World), *Pawn->GetName(), *RoleName(Pawn->GetLocalRole()), *GetNameSafe(Pawn->GetController()), bLocal ? 1 : 0, bAdopted ? 1 : 0);
		}
		return Wrong;
	}

	/** Adopts every pawn in World, as a host pawn that calls Adopt in BeginPlay does on every machine. */
	void AdoptEveryPawn(UWorld* World, ULightCamsRigAsset* Rig)
	{
		for (APawn* Pawn : Pawns(World)) { Adoption(World).Adopt(Pawn, Rig); }
	}

	double AngleBetween(const FRotator& A, const FRotator& B)
	{
		const FRotator Delta = (A - B).GetNormalized();
		return FMath::Max(FMath::Abs(Delta.Pitch), FMath::Abs(Delta.Yaw));
	}

	/** Evaluates Component once (it steps once per engine frame), kicking it while Frame < KickFrames. */
	FMinimalViewInfo StepView(ULightCamsComponent& Component, int32 Frame, int32 KickFrames)
	{
		if (Frame < KickFrames) { Component.AddViewKick(FRotator(3.0, 2.0, 0.0)); }
		FMinimalViewInfo View;
		static_cast<UCameraComponent&>(Component).GetCameraView(1.0f / 60.0f, View);
		return View;
	}

	/** A LightCams component an observer would put on a pawn it does not control (a spectator camera, a kill cam). */
	ULightCamsComponent* AddObserverCamera(APawn& Pawn, ULightCamsRigAsset* Rig)
	{
		ULightCamsComponent* Component = NewObject<ULightCamsComponent>(&Pawn, TEXT("LightCamsObserver"));
		Component->SetupAttachment(Pawn.GetRootComponent());
		Pawn.AddInstanceComponent(Component);
		Component->RegisterComponent();
		Component->SetRig(Rig);
		return Component;
	}
}

using namespace FLightCamsNetSpecPrivate;

/** What the probes share: the network, a rig kept alive, a frame counter for waits. */
#define LIGHTCAMS_NET_COMMON() \
	FPIENetworkComponent<FState> Network{TestRunner, TestCommandBuilder, bInitializing}; \
	TStrongObjectPtr<ULightCamsRigAsset> Rig; \
	int32 Frames = 0; \
	void WaitFrames(int32 Count) \
	{ \
		Network.Then([this] { Frames = 0; }).Until(TEXT("frames"), [this, Count] { return ++Frames > Count; }, NetTimeout); \
	}

NETWORK_TEST_CLASS(FLightCamsNetListenSpec, "LightCams.Net.ListenServer")
{
	LIGHTCAMS_NET_COMMON()
	TWeakObjectPtr<ULightCamsComponent> Observer;
	TWeakObjectPtr<APawn> Observed;
	FRotator LastView = FRotator::ZeroRotator;

	BEFORE_EACH()
	{
		Rig.Reset(MakeRig());
		FNetworkComponentBuilder<FState>().AsListenServer().WithClients(1).WithGameMode(HostGameMode()).Build(Network);
	}

	void WaitForPlayers()
	{
		Network.UntilServer(TEXT("both players have pawns"), [](FState& Server) { return CountPlayerPawns(Server.World, false) >= 2; }, NetTimeout)
			.UntilClients(TEXT("the client sees both pawns"), [](FState& Client) { return CountPlayerPawns(Client.World, true) >= 1 && Pawns(Client.World).Num() >= 2; }, NetTimeout)
			.ThenServer(TEXT("freeze"), [](FState& Server) { FreezePawns(Server.World); })
			.ThenClients(TEXT("freeze"), [](FState& Client) { FreezePawns(Client.World); });
	}

	/** Host pawns adopt themselves in BeginPlay on every machine: only the pawn a local player controls may end up adopted. */
	TEST_METHOD(AdoptionInBeginPlayTakesOnlyLocallyControlledPawns)
	{
		WaitForPlayers();
		Network.ThenServer(TEXT("adopt every pawn"), [this](FState& Server) { AdoptEveryPawn(Server.World, Rig.Get()); })
			.ThenClients(TEXT("adopt every pawn"), [this](FState& Client) { AdoptEveryPawn(Client.World, Rig.Get()); });
		WaitFrames(5);
		Network.ThenServer(TEXT("server: only its own player"), [this](FState& Server)
			{
				ASSERT_THAT(AreEqual(0, Report(TEXT("BeginPlayAdopt"), Server.World), TEXT("the server adopted a remote player's pawn")));
				for (APawn* Pawn : Pawns(Server.World))
				{
					if (IsLocalPlayerPawn(Pawn)) { ASSERT_THAT(IsNotNull(LightCams(Pawn), TEXT("the listen server's own pawn was not adopted"))); }
				}
			})
			.ThenClients(TEXT("client: only its own player"), [this](FState& Client)
			{
				ASSERT_THAT(AreEqual(0, Report(TEXT("BeginPlayAdopt"), Client.World), TEXT("the client adopted a simulated proxy")));
				ASSERT_THAT(IsNotNull(LightCams(Client.World->GetFirstPlayerController()->GetPawn()), TEXT("the client's own pawn was not adopted")));
			});
	}

	/** AdoptPlayers in every world: each machine adopts its own player, and its view is the LightCams view. */
	TEST_METHOD(AdoptPlayersTakesEachMachinesLocalPlayer)
	{
		WaitForPlayers();
		Network.ThenServer(TEXT("adopt players"), [this](FState& Server) { Adoption(Server.World).AdoptPlayers(Rig.Get()); })
			.ThenClients(TEXT("adopt players"), [this](FState& Client) { Adoption(Client.World).AdoptPlayers(Rig.Get()); });
		WaitFrames(5);
		auto Check = [this](FState& State)
		{
			ASSERT_THAT(AreEqual(0, Report(TEXT("AdoptPlayers"), State.World)));
			const APlayerController* Local = State.World->GetFirstPlayerController();
			const ULightCamsComponent* Component = LightCams(Local->GetPawn());
			ASSERT_THAT(IsNotNull(Component));
			ASSERT_THAT(IsTrue(Local->PlayerCameraManager->GetCameraLocation().Equals(Component->GetComponentLocation(), 1.0), TEXT("the player does not see the LightCams view")));
		};
		Network.ThenServer(TEXT("server"), Check).ThenClients(TEXT("client"), Check);
	}

	/** A camera on a pawn nobody here controls (the server's player on the client) follows its aim and never drifts with kicks. */
	TEST_METHOD(AProxyCameraFollowsTheReplicatedAimAndDoesNotDrift)
	{
		WaitForPlayers();
		Network.UntilClients(TEXT("the server's player replicated"), [](FState& Client)
			{
				return Pawns(Client.World).ContainsByPredicate([](const APawn* Pawn) { return Pawn->GetLocalRole() == ROLE_SimulatedProxy; });
			}, NetTimeout)
			.ThenClients(TEXT("observe the server's player"), [this](FState& Client)
			{
				for (APawn* Pawn : Pawns(Client.World))
				{
					if (Pawn->GetLocalRole() == ROLE_SimulatedProxy) { Observed = Pawn; }
				}
				ASSERT_THAT(IsTrue(Observed.IsValid(), TEXT("no simulated proxy on the client")));
				Observer = AddObserverCamera(*Observed, Rig.Get());
				Frames = 0;
			})
			.UntilClients(TEXT("kick 30 frames, settle 120"), [this](FState&)
			{
				if (!Observer.IsValid()) { return true; }
				LastView = StepView(*Observer, Frames, 30).Rotation;
				return ++Frames > 150;
			}, NetTimeout)
			.ThenClients(TEXT("the view is back on the proxy's aim"), [this](FState&)
			{
				ASSERT_THAT(IsTrue(Observer.IsValid() && Observed.IsValid()));
				FRotator Aim = Observed->GetBaseAimRotation();
				Aim.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Aim.Pitch), -89.0, 89.0);
				const double Drift = AngleBetween(LastView, Aim);
				UE_LOG(LogLightCams, Display, TEXT("LightCamsNetProbe ProxyDrift role=%s view=%s aim=%s drift=%.2f deg"), *RoleName(Observed->GetLocalRole()),
					*LastView.ToString(), *Aim.ToString(), Drift);
				ASSERT_THAT(IsTrue(Drift < 0.5, *FString::Printf(TEXT("the proxy's view drifted %.2f deg from its aim"), Drift)));
			});
	}
};

NETWORK_TEST_CLASS(FLightCamsNetDedicatedSpec, "LightCams.Net.Dedicated")
{
	LIGHTCAMS_NET_COMMON()

	BEFORE_EACH()
	{
		Rig.Reset(MakeRig());
		FNetworkComponentBuilder<FState>().AsDedicatedServer().WithClients(2).WithGameMode(HostGameMode()).Build(Network);
	}

	/** Nothing on the dedicated server, whatever host code asks; each client adopts only its own player. */
	TEST_METHOD(TheServerAdoptsNothingAndEachClientOnlyItsPlayer)
	{
		Network.UntilServer(TEXT("both players have pawns"), [](FState& Server) { return CountPlayerPawns(Server.World, false) >= 2; }, NetTimeout)
			.UntilClients(TEXT("each client sees both pawns"), [](FState& Client) { return CountPlayerPawns(Client.World, true) >= 1 && Pawns(Client.World).Num() >= 2; }, NetTimeout)
			.ThenServer(TEXT("adopt everything"), [this](FState& Server)
			{
				FreezePawns(Server.World);
				AdoptEveryPawn(Server.World, Rig.Get());
				Adoption(Server.World).AdoptPlayers(Rig.Get());
			})
			.ThenClients(TEXT("adopt everything"), [this](FState& Client)
			{
				FreezePawns(Client.World);
				AdoptEveryPawn(Client.World, Rig.Get());
				Adoption(Client.World).AdoptPlayers(Rig.Get());
			});
		WaitFrames(5);
		Network.ThenServer(TEXT("none on the server"), [this](FState& Server)
			{
				Report(TEXT("Dedicated"), Server.World);
				int32 Components = 0;
				for (APawn* Pawn : Pawns(Server.World)) { Components += LightCams(Pawn) ? 1 : 0; }
				UE_LOG(LogLightCams, Display, TEXT("LightCamsNetProbe Dedicated server components=%d adopted=%d"), Components, Adoption(Server.World).NumAdopted());
				ASSERT_THAT(AreEqual(0, Components, TEXT("the dedicated server created LightCams components")));
				ASSERT_THAT(AreEqual(0, Adoption(Server.World).NumAdopted()));
			})
			.ThenClients(TEXT("each client: its own player"), [this](FState& Client)
			{
				ASSERT_THAT(AreEqual(0, Report(TEXT("Dedicated"), Client.World)));
				ASSERT_THAT(IsNotNull(LightCams(Client.World->GetFirstPlayerController()->GetPawn())));
			});
	}
};

NETWORK_TEST_CLASS(FLightCamsNetSplitScreenSpec, "LightCams.Net.SplitScreen")
{
	LIGHTCAMS_NET_COMMON()
	TArray<TWeakObjectPtr<APlayerController>> Locals;
	TArray<double> StartYaw;
	double StartTime = 0.0;

	BEFORE_EACH()
	{
		if (FParse::Param(FCommandLine::Get(), TEXT("LightCamsNetAllowHostEnsures")))
		{
			// Lyra's CommonUI ensures once that the second local player has no Slate user under -nullrhi.
			TestRunner->AddExpectedError(TEXT("LogOutputDevice"), EAutomationExpectedErrorFlags::Contains, 0);
			TestRunner->AddExpectedError(TEXT("Ensure condition failed: SlateUser"), EAutomationExpectedErrorFlags::Contains, 0);
		}
		Rig.Reset(MakeRig(0.0f, true));
		FNetworkComponentBuilder<FState>().AsListenServer().WithClients(1).WithGameMode(HostGameMode()).Build(Network);
	}

	/** Two local players on the listen server: each sees its own pawn's LightCams view and recenters at the mode's speed. */
	TEST_METHOD(EachLocalPlayerSeesItsOwnViewAndRecentersAtTheModeSpeed)
	{
		Network.UntilServer(TEXT("players"), [](FState& Server) { return CountPlayerPawns(Server.World, false) >= 2; }, NetTimeout)
			.ThenServer(TEXT("second local player"), [this](FState& Server)
			{
				ASSERT_THAT(IsNotNull(UGameplayStatics::CreatePlayer(Server.World, -1, true), TEXT("CreatePlayer failed")));
			})
			.UntilServer(TEXT("two local pawns"), [](FState& Server) { return CountPlayerPawns(Server.World, true) >= 2; }, NetTimeout)
			.ThenServer(TEXT("adopt players"), [this](FState& Server)
			{
				FreezePawns(Server.World);
				Adoption(Server.World).AdoptPlayers(Rig.Get());
			});
		WaitFrames(5);
		Network.ThenServer(TEXT("own views, then face 90 degrees away"), [this](FState& Server)
			{
				Report(TEXT("SplitScreen"), Server.World);
				Locals.Reset();
				StartYaw.Reset();
				for (FConstPlayerControllerIterator It = Server.World->GetPlayerControllerIterator(); It; ++It)
				{
					APlayerController* Controller = It->Get();
					if (!Controller || !Controller->IsLocalController()) { continue; }
					APawn* Pawn = Controller->GetPawn();
					const ULightCamsComponent* Component = LightCams(Pawn);
					ASSERT_THAT(IsNotNull(Component, TEXT("a local player's pawn was not adopted")));
					ASSERT_THAT(IsTrue(Controller->PlayerCameraManager->GetCameraLocation().Equals(Component->GetComponentLocation(), 1.0),
						TEXT("a split-screen player does not see its own LightCams view")));
					Pawn->bUseControllerRotationYaw = false;
					if (ACharacter* Character = Cast<ACharacter>(Pawn))
					{
						Character->GetCharacterMovement()->bOrientRotationToMovement = false;
						Character->GetCharacterMovement()->bUseControllerDesiredRotation = false;
					}
					Pawn->SetActorRotation(FRotator(0.0, Controller->GetControlRotation().Yaw + 90.0, 0.0));
					Locals.Add(Controller);
					StartYaw.Add(Controller->GetControlRotation().Yaw);
				}
				ASSERT_THAT(AreEqual(2, Locals.Num()));
				StartTime = Server.World->GetTimeSeconds();
			})
			.UntilServer(TEXT("0.4 s of recentering"), [this](FState& Server) { return Server.World->GetTimeSeconds() - StartTime >= 0.4; }, NetTimeout)
			.ThenServer(TEXT("each turned at about 90 deg/s"), [this](FState& Server)
			{
				const double Elapsed = Server.World->GetTimeSeconds() - StartTime;
				for (int32 Index = 0; Index < Locals.Num(); ++Index)
				{
					ASSERT_THAT(IsTrue(Locals[Index].IsValid()));
					const double Turned = FMath::Abs(FMath::FindDeltaAngleDegrees(StartYaw[Index], Locals[Index]->GetControlRotation().Yaw));
					const double Rate = Turned / FMath::Max(Elapsed, 0.001);
					UE_LOG(LogLightCams, Display, TEXT("LightCamsNetProbe SplitScreenRecenter player=%d turned=%.1f deg in %.2f s rate=%.1f deg/s"), Index, Turned, Elapsed, Rate);
					ASSERT_THAT(IsTrue(Rate > 45.0 && Rate < 112.0, *FString::Printf(TEXT("player %d recentered at %.1f deg/s, the mode says 90"), Index, Rate)));
				}
			});
	}
};

NETWORK_TEST_CLASS(FLightCamsNetLifecycleSpec, "LightCams.Net.Lifecycle")
{
	LIGHTCAMS_NET_COMMON()
	TWeakObjectPtr<APawn> Pawn;
	TWeakObjectPtr<APawn> Respawned;
	TWeakObjectPtr<ACameraActor> Cutscene;
	TWeakObjectPtr<UCameraComponent> Alternate;
	double Steady = 0.0;
	bool bNoTemplateView = false;

	BEFORE_EACH()
	{
		Rig.Reset(MakeRig(2.0f));
		FNetworkComponentBuilder<FState>().AsListenServer().WithClients(1).WithGameMode(HostGameMode()).Build(Network);
	}

	APlayerController* Local(FState& Server) { return Server.World->GetFirstPlayerController(); }
	FVector ViewLocation(FState& Server) { return Local(Server)->PlayerCameraManager->GetCameraLocation(); }
	double ViewDistance(FState& Server) { return FVector::Dist(ViewLocation(Server), Pawn.IsValid() ? Pawn->GetActorLocation() : FVector::ZeroVector); }

	/** The listen server's player, adopted with the lagged rig, after the lag settled. */
	void AdoptTheServerPlayer(bool bWithRig = true)
	{
		Network.UntilServer(TEXT("players"), [](FState& Server) { return CountPlayerPawns(Server.World, false) >= 2; }, NetTimeout)
			.ThenServer(TEXT("adopt"), [this, bWithRig](FState& Server)
			{
				FreezePawns(Server.World);
				Pawn = Local(Server)->GetPawn();
				ASSERT_THAT(IsTrue(Pawn.IsValid()));
				if (bWithRig) { Adoption(Server.World).AdoptPlayers(Rig.Get()); }
			});
		WaitFrames(20);
		Network.ThenServer(TEXT("steady"), [this](FState& Server) { Steady = ViewDistance(Server); });
	}

	/** A teleport the game marks as a camera cut: the next view starts at the new place, not lagging from the old one. */
	TEST_METHOD(ATeleportWithACameraCutDoesNotDragTheView)
	{
		AdoptTheServerPlayer();
		Network.ThenServer(TEXT("teleport 50 m"), [this](FState& Server)
			{
				Pawn->SetActorLocation(Pawn->GetActorLocation() + FVector(5000.0, 0.0, 0.0), false, nullptr, ETeleportType::TeleportPhysics);
				Local(Server)->PlayerCameraManager->SetGameCameraCutThisFrame();
			});
		WaitFrames(2);
		Network.ThenServer(TEXT("the view is at the pawn"), [this](FState& Server)
			{
				const double Distance = ViewDistance(Server);
				UE_LOG(LogLightCams, Display, TEXT("LightCamsNetProbe TeleportCut steady=%.1f after=%.1f cm"), Steady, Distance);
				ASSERT_THAT(IsTrue(FMath::Abs(Distance - Steady) < 50.0, *FString::Printf(TEXT("the view trails %.0f cm after the cut (steady %.0f)"), Distance, Steady)));
			});
	}

	/** After a cutscene camera had the view while the pawn moved, the LightCams view starts at the pawn again. */
	TEST_METHOD(AfterACutsceneTheViewStartsAtThePawn)
	{
		AdoptTheServerPlayer();
		Network.ThenServer(TEXT("cut to a cutscene camera"), [this](FState& Server)
			{
				Cutscene = Server.World->SpawnActor<ACameraActor>(Pawn->GetActorLocation() + FVector(0.0, 2000.0, 500.0), FRotator::ZeroRotator);
				ASSERT_THAT(IsTrue(Cutscene.IsValid()));
				Local(Server)->SetViewTarget(Cutscene.Get());
			});
		WaitFrames(10);
		Network.ThenServer(TEXT("the pawn moves 30 m meanwhile"), [this](FState&)
			{
				Pawn->SetActorLocation(Pawn->GetActorLocation() + FVector(3000.0, 0.0, 0.0), false, nullptr, ETeleportType::TeleportPhysics);
			});
		WaitFrames(10);
		Network.ThenServer(TEXT("cut back"), [this](FState& Server) { Local(Server)->SetViewTarget(Pawn.Get()); });
		WaitFrames(2);
		Network.ThenServer(TEXT("the view is at the pawn"), [this](FState& Server)
			{
				const double Distance = ViewDistance(Server);
				UE_LOG(LogLightCams, Display, TEXT("LightCamsNetProbe CutsceneReturn steady=%.1f after=%.1f cm"), Steady, Distance);
				ASSERT_THAT(IsTrue(FMath::Abs(Distance - Steady) < 50.0, *FString::Printf(TEXT("the view trails %.0f cm after the cutscene (steady %.0f)"), Distance, Steady)));
			});
	}

	/** Respawn: a pawn adopted right after its possession is mimicked from its own camera, not from the last frame's view. */
	TEST_METHOD(ARespawnedPawnIsMimickedFromItsOwnCamera)
	{
		AdoptTheServerPlayer(false);
		Network.ThenServer(TEXT("respawn 40 m away and adopt at once"), [this](FState& Server)
			{
				FActorSpawnParameters Parameters;
				Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				Respawned = Server.World->SpawnActor<APawn>(Pawn->GetClass(), Pawn->GetActorLocation() + FVector(4000.0, 0.0, 0.0), Pawn->GetActorRotation(), Parameters);
				ASSERT_THAT(IsTrue(Respawned.IsValid()));
				Local(Server)->Possess(Respawned.Get());
				// Some games switch the view target later (Lyra once the pawn data is ready): the respawn frame is the same.
				Local(Server)->SetViewTarget(Respawned.Get());
				FreezePawns(Server.World);
				// A pawn spawned outside the game's own flow may have no view of its own (Lyra's camera needs the hero's
				// pawn data and reports the origin): there is nothing to mimic, so this host cannot run the probe.
				TInlineComponentArray<UCameraComponent*> Cameras(Respawned.Get());
				// A pawn without a camera (the engine's DefaultPawn in an empty project) has no camera to mimic either.
				if (!Cameras.ContainsByPredicate([](const UCameraComponent* Camera) { return Camera->IsActive(); }))
				{
					bNoTemplateView = true;
					TestRunner->AddWarning(FString::Printf(TEXT("%s has no active camera: respawn probe skipped on this host"), *Respawned->GetName()));
				}
				for (UCameraComponent* Camera : Cameras)
				{
					FMinimalViewInfo Own;
					if (Camera->IsActive()) { Camera->GetCameraView(0.0f, Own); }
					if (Camera->IsActive() && FVector::Dist(Own.Location, Respawned->GetActorLocation()) > 2000.0)
					{
						bNoTemplateView = true;
						TestRunner->AddWarning(FString::Printf(TEXT("%s's camera %s has no view of its own (%.0f cm away): respawn probe skipped on this host"),
							*Respawned->GetName(), *Camera->GetName(), FVector::Dist(Own.Location, Respawned->GetActorLocation())));
					}
				}
				ASSERT_THAT(IsNotNull(Adoption(Server.World).Adopt(Respawned.Get(), nullptr)));
				Pawn = Respawned;
			});
		WaitFrames(5);
		Network.ThenServer(TEXT("the template's distance"), [this](FState& Server)
			{
				if (bNoTemplateView) { return; }
				// The mimic's own view: some games (Lyra) move the manager's view target to a new pawn only later.
				ULightCamsComponent* Mimic = LightCams(Pawn.Get());
				ASSERT_THAT(IsNotNull(Mimic));
				FMinimalViewInfo View;
				static_cast<UCameraComponent*>(Mimic)->GetCameraView(1.0f / 60.0f, View);
				const double Distance = FVector::Dist(View.Location, Pawn->GetActorLocation());
				UE_LOG(LogLightCams, Display, TEXT("LightCamsNetProbe RespawnMimic template=%.1f mimic=%.1f cm (manager view %.1f cm, view target %s)"), Steady, Distance,
					ViewDistance(Server), *GetNameSafe(Local(Server)->PlayerCameraManager->GetViewTarget()));
				ASSERT_THAT(IsTrue(FMath::Abs(Distance - Steady) < 30.0, *FString::Printf(TEXT("the mimic sits %.0f cm from the pawn, the template camera %.0f"), Distance, Steady)));
			});
	}

	/** The game switches to another camera of the pawn with SetActive: LightCams keeps making the view. */
	TEST_METHOD(AGameCameraSwitchWithSetActiveKeepsTheLightCamsView)
	{
		Network.UntilServer(TEXT("players"), [](FState& Server) { return CountPlayerPawns(Server.World, false) >= 2; }, NetTimeout)
			.ThenServer(TEXT("an inactive alternate camera, then adopt"), [this](FState& Server)
			{
				FreezePawns(Server.World);
				Pawn = Local(Server)->GetPawn();
				UCameraComponent* Camera = NewObject<UCameraComponent>(Pawn.Get(), TEXT("AlternateCamera"));
				Camera->SetupAttachment(Pawn->GetRootComponent());
				Camera->SetRelativeLocation(FVector(-800.0, 0.0, 600.0));
				Camera->bAutoActivate = false;
				Pawn->AddInstanceComponent(Camera);
				Camera->RegisterComponent();
				Camera->Deactivate();
				Alternate = Camera;
				Adoption(Server.World).AdoptPlayers(Rig.Get());
			});
		WaitFrames(5);
		Network.ThenServer(TEXT("the game turns the alternate camera on"), [this](FState&) { Alternate->SetActive(true); });
		WaitFrames(3);
		Network.ThenServer(TEXT("still the LightCams view"), [this](FState& Server)
			{
				const ULightCamsComponent* Component = LightCams(Pawn.Get());
				ASSERT_THAT(IsNotNull(Component));
				const double Off = FVector::Dist(ViewLocation(Server), Component->GetComponentLocation());
				UE_LOG(LogLightCams, Display, TEXT("LightCamsNetProbe SetActiveSwitch view-to-lightcams=%.1f cm alternate-active=%d"), Off, Alternate->IsActive() ? 1 : 0);
				ASSERT_THAT(IsTrue(Off < 1.0, *FString::Printf(TEXT("the view is %.0f cm off the LightCams camera"), Off)));
				ASSERT_THAT(IsFalse(Alternate->IsActive(), TEXT("the alternate camera stayed active beside LightCams")));
			});
	}
};

#undef LIGHTCAMS_NET_COMMON

#endif // ENABLE_PIE_NETWORK_TEST
#endif
