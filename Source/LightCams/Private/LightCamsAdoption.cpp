// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsAdoption.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "LightCamsComponent.h"
#include "LightCamsLog.h"
#include "LightCamsPlayers.h"
#include "LightCamsBuild.h"
#include "Misc/ScopeExit.h"

namespace LightCamsAdoptionPrivate
{
	/** Lens, projection, first-person and post-process settings of Camera onto Component. */
	void CopyCameraSettings(ULightCamsComponent& Component, const UCameraComponent& Camera)
	{
		for (TFieldIterator<FProperty> It(UCameraComponent::StaticClass(), EFieldIteratorFlags::ExcludeSuper); It; ++It)
		{
			It->CopyCompleteValue_InContainer(&Component, &Camera);
		}
	}

	const TCHAR* LexState(ELightCamsAdoptionState State)
	{
		switch (State)
		{
		case ELightCamsAdoptionState::Adopted: return TEXT("adopted");
		case ELightCamsAdoptionState::Suspended: return TEXT("suspended");
		default: return TEXT("waiting");
		}
	}
}

void ULightCamsAdoptionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	BindPossession();
}

void ULightCamsAdoptionSubsystem::BindPossession()
{
	// Possession changes reach the subsystem the moment they happen, on the server and (through OnRep_Controller) on
	// clients; Tick catches anything missed. The world may get its game instance after the subsystem starts.
	UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	if (GameInstance && BoundGameInstance.Get() != GameInstance)
	{
		GameInstance->GetOnPawnControllerChanged().AddUniqueDynamic(this, &ULightCamsAdoptionSubsystem::HandlePawnControllerChanged);
		BoundGameInstance = GameInstance;
	}
}

ULightCamsAdoptionTravel* ULightCamsAdoptionSubsystem::GetTravel() const
{
	const UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<ULightCamsAdoptionTravel>() : nullptr;
}

bool ULightCamsAdoptionSubsystem::IsAdoptingPlayers() const
{
	const ULightCamsAdoptionTravel* Travel = GetTravel();
	return Travel ? Travel->bAdoptPlayers : bLocalAdoptPlayers;
}

ULightCamsRigAsset* ULightCamsAdoptionSubsystem::GetPlayerRig() const
{
	const ULightCamsAdoptionTravel* Travel = GetTravel();
	return Travel ? Travel->PlayerRig.Get() : LocalPlayerRig.Get();
}

ULightCamsAdoptionSubsystem::FRow* ULightCamsAdoptionSubsystem::FindRow(const AActor* Target)
{
	const TSharedRef<FRow>* Found = Target ? Adopted.FindByPredicate([Target](const TSharedRef<FRow>& Candidate) { return Candidate->Target.Get() == Target; }) : nullptr;
	return Found ? &Found->Get() : nullptr;
}

TSharedPtr<ULightCamsAdoptionSubsystem::FRow> ULightCamsAdoptionSubsystem::FindShared(const AActor* Target) const
{
	const TSharedRef<FRow>* Found = Target ? Adopted.FindByPredicate([Target](const TSharedRef<FRow>& Candidate) { return Candidate->Target.Get() == Target; }) : nullptr;
	return Found ? TSharedPtr<FRow>(*Found) : nullptr;
}

const ULightCamsAdoptionSubsystem::FRow* ULightCamsAdoptionSubsystem::FindRow(const AActor* Target) const
{
	const TSharedRef<FRow>* Found = Target ? Adopted.FindByPredicate([Target](const TSharedRef<FRow>& Candidate) { return Candidate->Target.Get() == Target; }) : nullptr;
	return Found ? &Found->Get() : nullptr;
}

ELightCamsAdoptionState ULightCamsAdoptionSubsystem::DesiredState(FRow& Row) const
{
	Row.Suspenders.RemoveAll([](const TWeakObjectPtr<const UObject>& By) { return !By.IsValid(); });
	if (!Row.Suspenders.IsEmpty())
	{
		return ELightCamsAdoptionState::Suspended;
	}
	const UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return ELightCamsAdoptionState::Waiting;
	}
	const APawn* Pawn = Cast<APawn>(Row.Target.Get());
	if (!Pawn)
	{
		return ELightCamsAdoptionState::Adopted;
	}
	if (const AController* Controller = Pawn->GetController())
	{
		return LightCamsPlayers::IsLocalPlayer(Controller) ? ELightCamsAdoptionState::Adopted : ELightCamsAdoptionState::Waiting;
	}
	// Nobody controls it. An adopted pawn keeps its camera (a body after unpossess is often still the view target);
	// otherwise single player adopts at once (BeginPlay before possession), a networked game waits for a local player
	// (a remote player's pawn on a client, a simulated proxy, never gets one).
	if (Row.State == ELightCamsAdoptionState::Adopted || World->GetNetMode() == NM_Standalone)
	{
		return ELightCamsAdoptionState::Adopted;
	}
	return ELightCamsAdoptionState::Waiting;
}

ULightCamsComponent* ULightCamsAdoptionSubsystem::Update(FRow& Row, bool bAgain)
{
	const ELightCamsAdoptionState Next = DesiredState(Row);
	if (Next == ELightCamsAdoptionState::Adopted)
	{
		// Again on request (Adopt), or when the component was destroyed elsewhere: it is replaced, the rig applied.
		const bool bCurrent = Row.State == ELightCamsAdoptionState::Adopted && Row.Applied.Component.IsValid();
		return bAgain || !bCurrent ? Apply(Row) : Row.Applied.Component.Get();
	}
	if (Row.State == ELightCamsAdoptionState::Adopted)
	{
		const APawn* Pawn = Cast<APawn>(Row.Target.Get());
		if (Next == ELightCamsAdoptionState::Suspended)
		{
			UE_LOG(LogLightCams, Log, TEXT("LightCams: adoption of %s suspended by %s; its own camera is back until it resumes."),
				*GetNameSafe(Row.Target.Get()), *GetNameSafe(Row.Suspenders.Last().Get()));
		}
		else
		{
			UE_LOG(LogLightCams, Log, TEXT("LightCams: %s is controlled by %s now; its own camera is back until a local player controls it."),
				*GetNameSafe(Row.Target.Get()), *GetNameSafe(Pawn ? Pawn->GetController() : nullptr));
		}
		GiveBack(Row);
	}
	Row.State = Next;
	return nullptr;
}

ULightCamsComponent* ULightCamsAdoptionSubsystem::Adopt(AActor* Target, ULightCamsRigAsset* Rig)
{
	check(IsInGameThread());
	if (!IsValid(Target) || Target->GetWorld() != GetWorld())
	{
		return nullptr;
	}
	if (GetWorld()->GetNetMode() == NM_DedicatedServer)
	{
		if (!bLoggedServer)
		{
			bLoggedServer = true;
			UE_LOG(LogLightCams, Log, TEXT("LightCams: no adoption on a dedicated server (asked for %s): cameras are for local players."), *GetNameSafe(Target));
		}
		return nullptr;
	}
	BindPossession();
	FRow* Row = FindRow(Target);
	if (!Row)
	{
		Row = &Adopted.Add_GetRef(MakeShared<FRow>()).Get();
		Row->Target = Target;
	}
	if (Rig)
	{
		Row->Rig.Reset(Rig);
		Row->bMimic = false;
	}
	const TSharedPtr<FRow> Keep = FindShared(Target);
	ULightCamsComponent* Component = Update(*Row, true);
	if (!Component)
	{
		UE_LOG(LogLightCams, Verbose, TEXT("LightCams: %s is %s, not adopted yet."), *GetNameSafe(Target), LightCamsAdoptionPrivate::LexState(Row->State));
	}
	return Component;
}

bool ULightCamsAdoptionSubsystem::TryGetSeenView(const AActor& Target, FMinimalViewInfo& OutView) const
{
	// What a local player actually saw, when this actor is its view target: some cameras compute the view in
	// GetCameraView and their transform says nothing about it.
	const APawn* Pawn = Cast<APawn>(&Target);
	const APlayerController* Controller = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	const APlayerCameraManager* Manager = Controller ? Controller->PlayerCameraManager.Get() : nullptr;
	if (!Manager || Manager->GetViewTarget() != &Target)
	{
		return false;
	}
	// The manager caches its view after this subsystem ticks: a view target that changed since (a respawn, a possession
	// this frame) still has the previous target's view in the cache.
	const FSeenView* Seen = SeenViews.FindByPredicate([Manager](const FSeenView& Candidate) { return Candidate.Manager.Get() == Manager; });
	if (Seen && Seen->ViewTarget.Get() != &Target)
	{
		return false;
	}
	OutView = Manager->GetCameraCacheView();
	return true;
}

ULightCamsComponent* ULightCamsAdoptionSubsystem::Apply(FRow& Row)
{
	AActor* Target = Row.Target.Get();
	if (!Target)
	{
		return nullptr;
	}
	// Registering, activating and deactivating components runs other code's callbacks, which may adopt another actor or
	// release this one: keep the row alive and stop if it left the table meanwhile.
	const TSharedPtr<FRow> Keep = FindShared(Target);
	FRow::FApplied& Applied = Row.Applied;
	ULightCamsComponent* Component = Applied.Component.IsValid() ? Applied.Component.Get() : Target->FindComponentByClass<ULightCamsComponent>();
	TInlineComponentArray<UCameraComponent*> Cameras(Target);
	ULightCamsRigAsset* Rig = Row.Rig.Get();
	bool bAdded = false;
	bool bMimic = false;
	if (!Component)
	{
		Component = NewObject<ULightCamsComponent>(Target,
			MakeUniqueObjectName(Target, ULightCamsComponent::StaticClass(), TEXT("LightCamsAdopted")), RF_Transient);
		// Lens, projection, first-person and post-process settings come from the camera the view used so far.
		UCameraComponent* const* Found = Cameras.FindByPredicate([](const UCameraComponent* Camera) { return Camera && Camera->IsActive(); });
		if (const UCameraComponent* Previous = Found ? *Found : nullptr)
		{
			LightCamsAdoptionPrivate::CopyCameraSettings(*Component, *Previous);
			if (!Rig)
			{
				// No rig: start from what the player saw, so adopting changes the camera's behaviour, not the picture.
				FMinimalViewInfo SeenView;
				const bool bSeen = TryGetSeenView(*Target, SeenView);
				if (bSeen)
				{
					// Under a vertical aspect constraint the FOV is horizontal at the view's own ratio, so a manager that
					// never set it (FMinimalViewInfo's 4:3) frames more than the component's 16:9 would.
					Component->SetAspectRatio(SeenView.AspectRatio);
					Component->SetConstraintAspectRatio(SeenView.bConstrainAspectRatio);
				}
				else
				{
					// Else the camera's own view, not its transform: some cameras (Lyra's) compute the view in GetCameraView
					// and keep a stale or absolute transform until then.
					const_cast<UCameraComponent*>(Previous)->GetCameraView(0.0f, SeenView);
				}
				Rig = LightCamsPresets::MimicCamera(*Component, *Previous, *Target, &SeenView);
				bMimic = true;
			}
		}
		Component->SetupAttachment(Target->GetRootComponent());
		Target->AddInstanceComponent(Component);
		Component->RegisterComponent();
		bAdded = true;
	}
	// A component destroyed elsewhere is replaced; the cameras switched off so far stay on the row for Release.
	if (Applied.Component.Get() != Component)
	{
		Applied.Component = Component;
		Applied.bAdded = bAdded;
		Applied.bWasActive = bAdded || Component->IsActive();
		Row.bMimic = bMimic;
		Row.AdoptedFrame = GFrameCounter;
		Row.bWarnedStalled = false;
		for (const FRow::FReplaced& Replaced : Applied.Replaced) { Component->AddViewFollower(Replaced.Camera.Get()); }
	}
	if (Rig)
	{
		Component->SetRig(Rig);
	}
	for (UCameraComponent* Camera : Cameras)
	{
		if (!Camera || Camera == Component)
		{
			continue;
		}
		Watch(Row, *Camera);
		if (Camera->IsActive())
		{
			Replace(Row, *Camera, false);
		}
	}
	Component->Activate(true);
	if (Keep && FindRow(Target) != Keep.Get())
	{
		UE_LOG(LogLightCams, Log, TEXT("LightCams: %s was released while it was being adopted; its cameras are given back."), *GetNameSafe(Target));
		GiveBack(Row);
		return nullptr;
	}
	Row.State = ELightCamsAdoptionState::Adopted;
	UE_LOG(LogLightCams, Log, TEXT("Adopted %s with %s (%s component, %d camera(s) deactivated)."), *GetNameSafe(Target),
		*GetNameSafe(Component->GetRig()), Applied.bAdded ? TEXT("added") : TEXT("existing"), Applied.Replaced.Num());
	return Component;
}

void ULightCamsAdoptionSubsystem::Watch(FRow& Row, UCameraComponent& Camera)
{
	if (!Row.Applied.Watched.Contains(&Camera))
	{
		Camera.OnComponentActivated.AddUniqueDynamic(this, &ULightCamsAdoptionSubsystem::HandleCameraActivated);
		Row.Applied.Watched.Add(&Camera);
	}
}

void ULightCamsAdoptionSubsystem::Unwatch(FRow& Row)
{
	for (const TWeakObjectPtr<UCameraComponent>& Watched : Row.Applied.Watched)
	{
		if (UCameraComponent* Camera = Watched.Get()) { Camera->OnComponentActivated.RemoveDynamic(this, &ULightCamsAdoptionSubsystem::HandleCameraActivated); }
	}
}

void ULightCamsAdoptionSubsystem::Replace(FRow& Row, UCameraComponent& Camera, bool bGameChoice)
{
	FRow::FApplied& Applied = Row.Applied;
	if (bGameChoice)
	{
		for (FRow::FReplaced& Replaced : Applied.Replaced) { Replaced.bRestoreActive = false; }
	}
	FRow::FReplaced* Existing = Applied.Replaced.FindByPredicate([&Camera](const FRow::FReplaced& Candidate) { return Candidate.Camera.Get() == &Camera; });
	if (!Existing)
	{
		Existing = &Applied.Replaced.AddDefaulted_GetRef();
		Existing->Camera = &Camera;
		Existing->Relative = Camera.GetRelativeTransform();
	}
	Existing->bRestoreActive = true;
	Camera.Deactivate();
	// Gameplay that still reads the replaced camera (aim traces, attached lights) sees the LightCams view.
	if (ULightCamsComponent* Component = Applied.Component.Get())
	{
		Component->AddViewFollower(&Camera);
	}
	// Its spring arm would keep tracing for a camera nobody looks through.
	USpringArmComponent* Arm = Cast<USpringArmComponent>(Camera.GetAttachParent());
	if (Arm && Arm->IsComponentTickEnabled() && !Applied.PausedArms.Contains(Arm))
	{
		Arm->SetComponentTickEnabled(false);
		Applied.PausedArms.Add(Arm);
	}
}

void ULightCamsAdoptionSubsystem::HandleCameraActivated(UActorComponent* Activated, bool bReset)
{
	UCameraComponent* Camera = Cast<UCameraComponent>(Activated);
	AActor* Owner = Camera ? Camera->GetOwner() : nullptr;
	const TSharedPtr<FRow> Row = bRestoring ? nullptr : FindShared(Owner);
	ULightCamsComponent* Component = Row && Row->State == ELightCamsAdoptionState::Adopted ? Row->Applied.Component.Get() : nullptr;
	if (!Component || Camera == Component)
	{
		return;
	}
	// The game switched cameras (first/third person, a vehicle seat): LightCams keeps the view, the camera follows it.
	// A mimic follows the switch: it copies the camera the game chose.
	if (Row->bMimic)
	{
		if (const FRow::FReplaced* Before = Row->Applied.Replaced.FindByPredicate([Camera](const FRow::FReplaced& Candidate) { return Candidate.Camera.Get() == Camera; }))
		{
			Camera->SetRelativeTransform(Before->Relative);
		}
		LightCamsAdoptionPrivate::CopyCameraSettings(*Component, *Camera);
		Component->SetRig(LightCamsPresets::MimicCamera(*Component, *Camera, *Owner, nullptr));
	}
	Replace(*Row, *Camera, true);
	if (!Row->bLoggedSwitch)
	{
		Row->bLoggedSwitch = true;
		UE_LOG(LogLightCams, Log, TEXT("LightCams: the game turned on %s of adopted %s; it follows the LightCams view instead (%s). Release gives it back."),
			*Camera->GetName(), *GetNameSafe(Owner), Row->bMimic ? TEXT("the mimic now copies it") : TEXT("the rig stays"));
	}
}

void ULightCamsAdoptionSubsystem::GiveBack(FRow& Row)
{
	FRow::FApplied& Applied = Row.Applied;
	Unwatch(Row);
	if (ULightCamsComponent* Component = Applied.Component.Get())
	{
		for (const FRow::FReplaced& Replaced : Applied.Replaced) { Component->RemoveViewFollower(Replaced.Camera.Get()); }
		if (Applied.bAdded) { Component->DestroyComponent(); }
		else if (!Applied.bWasActive) { Component->Deactivate(); }
	}
	{
		TGuardValue<bool> Restoring(bRestoring, true);
		for (const FRow::FReplaced& Replaced : Applied.Replaced)
		{
			if (UCameraComponent* Camera = Replaced.Camera.Get())
			{
				Camera->SetRelativeTransform(Replaced.Relative);
				if (Replaced.bRestoreActive) { Camera->Activate(); }
			}
		}
	}
	for (const TWeakObjectPtr<UActorComponent>& Arm : Applied.PausedArms)
	{
		if (UActorComponent* Valid = Arm.Get()) { Valid->SetComponentTickEnabled(true); }
	}
	Applied = FRow::FApplied();
	Row.bMimic = false;
	Row.State = ELightCamsAdoptionState::Waiting;
}

bool ULightCamsAdoptionSubsystem::Release(AActor* Target)
{
	check(IsInGameThread());
	const int32 Index = Adopted.IndexOfByPredicate([Target](const TSharedRef<FRow>& Candidate) { return Candidate->Target.Get() == Target; });
	if (Index == INDEX_NONE)
	{
		return false;
	}
	// The row object outlives the array slot while an Apply further up the stack still holds it (see Apply).
	const TSharedRef<FRow> Row = Adopted[Index];
	Adopted.RemoveAtSwap(Index);
	GiveBack(*Row);
	return true;
}

bool ULightCamsAdoptionSubsystem::Suspend(AActor* Target, const UObject* By)
{
	check(IsInGameThread());
	FRow* Row = FindRow(Target);
	if (!Row || !By)
	{
		return false;
	}
	Row->Suspenders.AddUnique(By);
	Update(*Row, false);
	return true;
}

bool ULightCamsAdoptionSubsystem::Resume(AActor* Target, const UObject* By)
{
	check(IsInGameThread());
	FRow* Row = FindRow(Target);
	if (!Row || Row->Suspenders.Remove(By) == 0)
	{
		return false;
	}
	if (ULightCamsComponent* Component = Update(*Row, false))
	{
		// The pose it had before the suspension belongs to another moment.
		Component->ResetCamera();
	}
	return true;
}

void ULightCamsAdoptionSubsystem::AdoptPlayers(ULightCamsRigAsset* Rig)
{
	if (ULightCamsAdoptionTravel* Travel = GetTravel())
	{
		Travel->bAdoptPlayers = true;
		Travel->PlayerRig = Rig;
	}
	else
	{
		bLocalAdoptPlayers = true;
		LocalPlayerRig = Rig;
	}
	for (const TSharedRef<FRow>& Shared : Adopted)
	{
		FRow& Row = *Shared;
		if (!Rig) { continue; }
		Row.Rig.Reset(Rig);
		Row.bMimic = false;
		if (Row.Applied.Component.IsValid()) { Row.Applied.Component->SetRig(Rig); }
	}
	AdoptLocalPlayers();
}

void ULightCamsAdoptionSubsystem::ReleaseAll()
{
	if (ULightCamsAdoptionTravel* Travel = GetTravel())
	{
		Travel->bAdoptPlayers = false;
		Travel->PlayerRig = nullptr;
	}
	bLocalAdoptPlayers = false;
	LocalPlayerRig = nullptr;
	while (!Adopted.IsEmpty())
	{
		AActor* Target = Adopted.Last()->Target.Get();
		if (!Target || !Release(Target)) { Adopted.Pop(EAllowShrinking::No); }
	}
}

bool ULightCamsAdoptionSubsystem::IsAdopted(const AActor* Target) const
{
	const FRow* Row = FindRow(Target);
	return Row && Row->State == ELightCamsAdoptionState::Adopted;
}

bool ULightCamsAdoptionSubsystem::IsWaiting(const AActor* Target) const
{
	const FRow* Row = FindRow(Target);
	return Row && Row->State == ELightCamsAdoptionState::Waiting;
}

bool ULightCamsAdoptionSubsystem::IsSuspended(const AActor* Target) const
{
	const FRow* Row = FindRow(Target);
	return Row && Row->State == ELightCamsAdoptionState::Suspended;
}

int32 ULightCamsAdoptionSubsystem::NumAdopted() const
{
	int32 Count = 0;
	for (const TSharedRef<FRow>& Row : Adopted) { Count += Row->State == ELightCamsAdoptionState::Adopted ? 1 : 0; }
	return Count;
}

void ULightCamsAdoptionSubsystem::AdoptLocalPlayers()
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	ULightCamsRigAsset* Rig = GetPlayerRig();
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* Controller = It->Get();
		APawn* Pawn = LightCamsPlayers::IsLocalPlayer(Controller) ? Controller->GetPawn() : nullptr;
		if (Pawn && !FindRow(Pawn))
		{
			Adopt(Pawn, Rig);
		}
	}
}

void ULightCamsAdoptionSubsystem::HandlePawnControllerChanged(APawn* Pawn, AController* Controller)
{
	if (!Pawn || Pawn->GetWorld() != GetWorld())
	{
		return;
	}
	if (FRow* Row = FindRow(Pawn))
	{
		Update(*Row, false);
	}
	else if (IsAdoptingPlayers() && LightCamsPlayers::IsLocalPlayer(Controller))
	{
		Adopt(Pawn, GetPlayerRig());
	}
}

void ULightCamsAdoptionSubsystem::RecordSeenViews()
{
	SeenViews.RemoveAllSwap([](const FSeenView& Seen) { return !Seen.Manager.IsValid(); });
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Controller = It->Get();
		const APlayerCameraManager* Manager = LightCamsPlayers::IsLocalPlayer(Controller) ? Controller->PlayerCameraManager.Get() : nullptr;
		if (!Manager)
		{
			continue;
		}
		FSeenView* Seen = SeenViews.FindByPredicate([Manager](const FSeenView& Candidate) { return Candidate.Manager.Get() == Manager; });
		if (!Seen)
		{
			Seen = &SeenViews.AddDefaulted_GetRef();
			Seen->Manager = Manager;
		}
		Seen->ViewTarget = Manager->GetViewTarget();
	}
}

int32 ULightCamsAdoptionSubsystem::WarnStalledViews(uint64 FrameCounter)
{
	UWorld* World = GetWorld();
	int32 Warned = 0;
	for (const TSharedRef<FRow>& Shared : Adopted)
	{
		FRow& Row = *Shared;
		const ULightCamsComponent* Component = Row.Applied.Component.Get();
		const AActor* Target = Row.Target.Get();
		if (Row.State != ELightCamsAdoptionState::Adopted || Row.bWarnedStalled || !Target || !Component || !Component->IsRegistered()
			|| !Component->IsActive() || FrameCounter < FMath::Max(Row.AdoptedFrame, Component->GetLastEvaluationFrame()) + StalledViewFrames)
		{
			continue;
		}
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			const APlayerController* Controller = It->Get();
			const APlayerCameraManager* Manager = LightCamsPlayers::IsLocalPlayer(Controller) ? Controller->PlayerCameraManager.Get() : nullptr;
			if (Manager && Manager->GetViewTarget() == Target)
			{
				UE_LOG(LogLightCams, Warning, TEXT("LightCams: %s is the view target of %s, but its LightCams component made no view for %llu frames: %s or the actor's CalcCamera computes the view itself. Make the view there from the component, or use ALightCamsPlayerCameraManager."),
					*GetNameSafe(Target), *GetNameSafe(Controller), static_cast<unsigned long long>(StalledViewFrames), *GetNameSafe(Manager));
				Row.bWarnedStalled = true;
				++Warned;
				break;
			}
		}
	}
	return Warned;
}

void ULightCamsAdoptionSubsystem::ClaimTravelers()
{
	ULightCamsAdoptionTravel* Travel = GetTravel();
	if (!Travel || Travel->Travelers.IsEmpty())
	{
		return;
	}
	Travel->Travelers.RemoveAllSwap([](const FRow& Row) { return !Row.Target.IsValid(); });
	for (int32 Index = Travel->Travelers.Num() - 1; Index >= 0; --Index)
	{
		if (Travel->Travelers[Index].Target->GetWorld() != GetWorld())
		{
			continue;
		}
		FRow& Row = Adopted.Add_GetRef(MakeShared<FRow>(MoveTemp(Travel->Travelers[Index]))).Get();
		Travel->Travelers.RemoveAtSwap(Index);
		// The cameras it watches report to this world's subsystem from now on.
		const TArray<TWeakObjectPtr<UCameraComponent>, TInlineAllocator<2>> Watched = MoveTemp(Row.Applied.Watched);
		Row.Applied.Watched.Reset();
		for (const TWeakObjectPtr<UCameraComponent>& Camera : Watched)
		{
			if (UCameraComponent* Valid = Camera.Get()) { Watch(Row, *Valid); }
		}
		UE_LOG(LogLightCams, Log, TEXT("LightCams: %s travelled into %s, %s."), *GetNameSafe(Row.Target.Get()), *GetNameSafe(GetWorld()),
			LightCamsAdoptionPrivate::LexState(Row.State));
	}
}

void ULightCamsAdoptionSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	BindPossession();
	ClaimTravelers();
	Adopted.RemoveAllSwap([](const TSharedRef<FRow>& Row) { return !Row->Target.IsValid(); });
	if (IsAdoptingPlayers())
	{
		AdoptLocalPlayers();
	}
	for (int32 Index = 0; Index < Adopted.Num(); ++Index)
	{
		// Held for the iteration: a camera callback inside Update may release this row or adopt another actor.
		const TSharedRef<FRow> Shared = Adopted[Index];
		FRow& Row = *Shared;
		// Possession changes the delegate did not report (a controller set without NotifyControllerChanged), suspenders
		// that are gone.
		Update(Row, false);
		// Cameras added after the adoption that the game turned on.
		ULightCamsComponent* Component = Row.State == ELightCamsAdoptionState::Adopted ? Row.Applied.Component.Get() : nullptr;
		if (!Component)
		{
			continue;
		}
		TInlineComponentArray<UCameraComponent*> Cameras(Row.Target.Get());
		for (UCameraComponent* Camera : Cameras)
		{
			if (Camera && Camera != Component && !Row.Applied.Watched.Contains(Camera))
			{
				Watch(Row, *Camera);
				if (Camera->IsActive()) { HandleCameraActivated(Camera, false); }
			}
		}
	}
	WarnStalledViews(GFrameCounter);
	RecordSeenViews();
}

bool ULightCamsAdoptionSubsystem::IsTickable() const
{
	// Also without rows: the view targets the managers had are what tells a fresh cached view from a stale one.
	const UWorld* World = GetWorld();
	return World && World->IsGameWorld() && World->GetNetMode() != NM_DedicatedServer;
}

TStatId ULightCamsAdoptionSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULightCamsAdoptionSubsystem, STATGROUP_Tickables);
}

void ULightCamsAdoptionSubsystem::Deinitialize()
{
	// The world ends. An actor seamless travel moved into the next world already belongs to it: its adoption travels
	// along (the next world's subsystem claims the row). Everything else gets its cameras back. AdoptPlayers stays the
	// game instance's choice: the next world adopts its local players again.
	ULightCamsAdoptionTravel* Travel = GetTravel();
	for (int32 Index = Adopted.Num() - 1; Index >= 0; --Index)
	{
		FRow& Row = *Adopted[Index];
		const AActor* Target = Row.Target.Get();
		if (Travel && Target && Target->GetWorld() && Target->GetWorld() != GetWorld())
		{
			Unwatch(Row);
			Travel->Travelers.Add(MoveTemp(Row));
			Adopted.RemoveAtSwap(Index);
		}
	}
	while (!Adopted.IsEmpty())
	{
		const TSharedRef<FRow> Shared = Adopted.Pop(EAllowShrinking::No);
		FRow& Row = *Shared;
		if (Row.Target.IsValid()) { GiveBack(Row); }
	}
	if (UGameInstance* GameInstance = BoundGameInstance.Get())
	{
		GameInstance->GetOnPawnControllerChanged().RemoveDynamic(this, &ULightCamsAdoptionSubsystem::HandlePawnControllerChanged);
	}
	BoundGameInstance.Reset();
	Super::Deinitialize();
}

void ULightCamsAdoptionTravel::Deinitialize()
{
	Travelers.Reset();
	PlayerRig = nullptr;
	bAdoptPlayers = false;
	Super::Deinitialize();
}
