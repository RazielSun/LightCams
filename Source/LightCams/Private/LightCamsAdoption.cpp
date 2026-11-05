// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsAdoption.h"

#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "LightCamsComponent.h"
#include "LightCamsLog.h"
#include "LightCamsPresets.h"
#include "Camera/PlayerCameraManager.h"

ULightCamsComponent* ULightCamsAdoptionSubsystem::Adopt(AActor* Target, ULightCamsRigAsset* Rig)
{
	check(IsInGameThread());
	if (!IsValid(Target) || Target->GetWorld() != GetWorld())
	{
		return nullptr;
	}
	FAdopted* Row = Adopted.FindByPredicate([Target](const FAdopted& Candidate) { return Candidate.Target.Get() == Target; });
	ULightCamsComponent* Component = Row && Row->Component.IsValid() ? Row->Component.Get() : Target->FindComponentByClass<ULightCamsComponent>();
	TInlineComponentArray<UCameraComponent*> Cameras(Target);
	bool bAdded = false;
	if (!Component)
	{
		Component = NewObject<ULightCamsComponent>(Target,
			MakeUniqueObjectName(Target, ULightCamsComponent::StaticClass(), TEXT("LightCamsAdopted")), RF_Transient);
		// Lens, projection, first-person and post-process settings come from the camera the view used so far.
		UCameraComponent* const* Found = Cameras.FindByPredicate([](const UCameraComponent* Camera) { return Camera && Camera->IsActive(); });
		if (const UCameraComponent* Previous = Found ? *Found : nullptr)
		{
			for (TFieldIterator<FProperty> It(UCameraComponent::StaticClass(), EFieldIteratorFlags::ExcludeSuper); It; ++It)
			{
				It->CopyCompleteValue_InContainer(Component, Previous);
			}
			if (!Rig)
			{
				// No rig: start from what the player saw, so adopting changes the camera's behaviour, not the picture.
				// What a local player actually saw, when this actor is its view target: some cameras compute the view
				// in GetCameraView and their transform says nothing about it.
				const FMinimalViewInfo* Seen = nullptr;
				FMinimalViewInfo SeenView;
				const APawn* Pawn = Cast<APawn>(Target);
				const APlayerController* Controller = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
				if (Controller && Controller->PlayerCameraManager && Controller->PlayerCameraManager->GetViewTarget() == Target)
				{
					SeenView = Controller->PlayerCameraManager->GetCameraCacheView();
					Seen = &SeenView;
					// Under a vertical aspect constraint the FOV is horizontal at the view's own ratio, so a manager that
					// never set it (FMinimalViewInfo's 4:3) frames more than the component's 16:9 would.
					Component->SetAspectRatio(SeenView.AspectRatio);
					Component->SetConstraintAspectRatio(SeenView.bConstrainAspectRatio);
				}
				Rig = LightCamsPresets::MimicCamera(*Component, *Previous, *Target, Seen);
			}
		}
		Component->SetupAttachment(Target->GetRootComponent());
		Target->AddInstanceComponent(Component);
		Component->RegisterComponent();
		bAdded = true;
	}
	if (!Row)
	{
		Row = &Adopted.AddDefaulted_GetRef();
		Row->Target = Target;
	}
	// A component destroyed elsewhere is replaced; the cameras switched off so far stay on the row for Release.
	if (Row->Component.Get() != Component)
	{
		Row->Component = Component;
		Row->bAdded = bAdded;
		Row->bWasActive = bAdded || Component->IsActive();
		Row->AdoptedFrame = GFrameCounter;
		Row->bWarnedStalled = false;
		for (const TPair<TWeakObjectPtr<UCameraComponent>, FTransform>& Camera : Row->Deactivated) { Component->AddViewFollower(Camera.Key.Get()); }
	}
	if (Rig)
	{
		Component->SetRig(Rig);
	}
	for (UCameraComponent* Camera : Cameras)
	{
		if (Camera && Camera != Component && Camera->IsActive())
		{
			Camera->Deactivate();
			Row->Deactivated.Emplace(Camera, Camera->GetRelativeTransform());
			// Gameplay that still reads the replaced camera (aim traces, attached lights) sees the LightCams view.
			Component->AddViewFollower(Camera);
		}
	}
	Component->Activate(true);
	UE_LOG(LogLightCams, Log, TEXT("Adopted %s with %s (%s component, %d camera(s) deactivated)."), *GetNameSafe(Target),
		*GetNameSafe(Component->GetRig()), Row->bAdded ? TEXT("added") : TEXT("existing"), Row->Deactivated.Num());
	return Component;
}

bool ULightCamsAdoptionSubsystem::Release(AActor* Target)
{
	check(IsInGameThread());
	const int32 Index = Adopted.IndexOfByPredicate([Target](const FAdopted& Candidate) { return Candidate.Target.Get() == Target; });
	if (Index == INDEX_NONE)
	{
		return false;
	}
	FAdopted Row = MoveTemp(Adopted[Index]);
	Adopted.RemoveAtSwap(Index);
	if (ULightCamsComponent* Component = Row.Component.Get())
	{
		for (const TPair<TWeakObjectPtr<UCameraComponent>, FTransform>& Camera : Row.Deactivated) { Component->RemoveViewFollower(Camera.Key.Get()); }
		if (Row.bAdded) { Component->DestroyComponent(); }
		else if (!Row.bWasActive) { Component->Deactivate(); }
	}
	for (const TPair<TWeakObjectPtr<UCameraComponent>, FTransform>& Camera : Row.Deactivated)
	{
		if (UCameraComponent* Valid = Camera.Key.Get())
		{
			Valid->SetRelativeTransform(Camera.Value);
			Valid->Activate();
		}
	}
	return true;
}

void ULightCamsAdoptionSubsystem::AdoptPlayers(ULightCamsRigAsset* Rig)
{
	PlayerRig = Rig;
	bAdoptPlayers = true;
	for (FAdopted& Row : Adopted)
	{
		if (Rig && Row.Component.IsValid()) { Row.Component->SetRig(Rig); }
	}
	AdoptLocalPlayers();
}

void ULightCamsAdoptionSubsystem::ReleaseAll()
{
	bAdoptPlayers = false;
	PlayerRig = nullptr;
	while (!Adopted.IsEmpty())
	{
		AActor* Target = Adopted.Last().Target.Get();
		if (!Target || !Release(Target)) { Adopted.Pop(EAllowShrinking::No); }
	}
}

bool ULightCamsAdoptionSubsystem::IsAdopted(const AActor* Target) const
{
	return Target && Adopted.ContainsByPredicate([Target](const FAdopted& Candidate) { return Candidate.Target.Get() == Target; });
}

void ULightCamsAdoptionSubsystem::AdoptLocalPlayers()
{
	Adopted.RemoveAllSwap([](const FAdopted& Row) { return !Row.Target.IsValid(); });
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* Controller = It->Get();
		APawn* Pawn = Controller && Controller->IsLocalController() ? Controller->GetPawn() : nullptr;
		if (!Pawn || IsAdopted(Pawn))
		{
			continue;
		}
		Adopt(Pawn, PlayerRig);
	}
}

int32 ULightCamsAdoptionSubsystem::WarnStalledViews(uint64 FrameCounter)
{
	UWorld* World = GetWorld();
	int32 Warned = 0;
	for (FAdopted& Row : Adopted)
	{
		const ULightCamsComponent* Component = Row.Component.Get();
		const AActor* Target = Row.Target.Get();
		if (Row.bWarnedStalled || !Target || !Component || !Component->IsRegistered() || !Component->IsActive()
			|| FrameCounter < FMath::Max(Row.AdoptedFrame, Component->GetLastEvaluationFrame()) + StalledViewFrames)
		{
			continue;
		}
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			const APlayerController* Controller = It->Get();
			const APlayerCameraManager* Manager = Controller && Controller->IsLocalController() ? Controller->PlayerCameraManager.Get() : nullptr;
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

void ULightCamsAdoptionSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (bAdoptPlayers)
	{
		AdoptLocalPlayers();
	}
	WarnStalledViews(GFrameCounter);
}

TStatId ULightCamsAdoptionSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULightCamsAdoptionSubsystem, STATGROUP_Tickables);
}

void ULightCamsAdoptionSubsystem::Deinitialize()
{
	ReleaseAll();
	Super::Deinitialize();
}
