// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsHint.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "LightCamsComponent.h"
#include "LightCamsPlayers.h"

ALightCamsHint::ALightCamsHint()
{
	PrimaryActorTick.bCanEverTick = false;
	Area = CreateDefaultSubobject<UBoxComponent>(TEXT("Area"));
	Area->SetBoxExtent(FVector(200.0, 200.0, 200.0));
	// The subsystem tests containment itself: no physics, no overlap events.
	Area->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Area->SetGenerateOverlapEvents(false);
	Area->SetCanEverAffectNavigation(false);
	Area->ShapeColor = FColor(80, 200, 255);
	SetRootComponent(Area);
	CameraPoint = CreateDefaultSubobject<USceneComponent>(TEXT("CameraPoint"));
	CameraPoint->SetupAttachment(Area);
	CameraPoint->SetRelativeLocationAndRotation(FVector(-300.0, 0.0, 250.0), FRotator(-25.0, 0.0, 0.0));
#if WITH_EDITORONLY_DATA
	CameraArrow = CreateEditorOnlyDefaultSubobject<UArrowComponent>(TEXT("CameraArrow"));
	if (CameraArrow)
	{
		CameraArrow->SetupAttachment(CameraPoint);
		CameraArrow->ArrowColor = FColor(255, 180, 40);
		CameraArrow->bIsScreenSizeScaled = true;
	}
#endif
}

float ALightCamsHint::GetDepth(const FVector& Location) const
{
	const FVector Extent = Area->GetScaledBoxExtent();
	const FVector Local = Area->GetComponentQuat().UnrotateVector(Location - Area->GetComponentLocation());
	return FMath::Min3(Extent.X - FMath::Abs(Local.X), Extent.Y - FMath::Abs(Local.Y), Extent.Z - FMath::Abs(Local.Z));
}

float ALightCamsHint::GetBlendWeight(float Depth) const
{
	if (Depth < 0.0f)
	{
		return 0.0f;
	}
	return BlendDistance > 0.0f ? FMath::Clamp(Depth / BlendDistance, 0.0f, 1.0f) : 1.0f;
}

void ALightCamsHint::BeginPlay()
{
	Super::BeginPlay();
	if (ULightCamsHintSubsystem* Hints = GetWorld()->GetSubsystem<ULightCamsHintSubsystem>())
	{
		Hints->Register(this);
	}
}

void ALightCamsHint::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ULightCamsHintSubsystem* Hints = GetWorld() ? GetWorld()->GetSubsystem<ULightCamsHintSubsystem>() : nullptr)
	{
		Hints->Unregister(this);
	}
	Super::EndPlay(EndPlayReason);
}

void ULightCamsHintSubsystem::Register(ALightCamsHint* Hint)
{
	if (IsValid(Hint))
	{
		Hints.AddUnique(Hint);
	}
}

void ULightCamsHintSubsystem::Unregister(ALightCamsHint* Hint)
{
	for (FState& State : States)
	{
		if (State.Hint.Get() == Hint) { LetGo(State); }
	}
	States.RemoveAll([Hint](const FState& State) { return State.Hint.Get() == Hint; });
	Hints.Remove(Hint);
}

void ULightCamsHintSubsystem::LetGo(FState& State)
{
	ALightCamsHint* Hint = State.Hint.Get();
	ULightCamsComponent* Component = State.Component.Get();
	if (State.bApplied && Hint && Component)
	{
		// The mode keeps the camera point it was requested with while it blends out or its MinActiveTime holds it.
		Component->ClearRequest(Hint);
		// A hint without a mode lent its point to the component (for gameplay's own LookAt mode): it takes it back.
		Component->ClearAnchor(Hint->GetCameraPoint());
		// Gameplay's own values were never touched, so letting go only takes the hint's overrides away.
		Component->ClearParamOverrides(Hint);
	}
	State.bApplied = false;
	State.bModePending = false;
	State.Inside = 0.0f;
}

void ULightCamsHintSubsystem::UpdateCamera(ULightCamsComponent& Component, float DeltaTime)
{
	const AActor* Target = Component.GetTarget();
	if (!Target)
	{
		return;
	}
	const FVector Location = Target->GetActorLocation();
	const float Step = FMath::IsFinite(DeltaTime) ? FMath::Max(DeltaTime, 0.0f) : 0.0f;
	for (const TWeakObjectPtr<ALightCamsHint>& Weak : Hints)
	{
		ALightCamsHint* Hint = Weak.Get();
		if (!Hint)
		{
			continue;
		}
		FState* State = States.FindByPredicate([Hint, &Component](const FState& Candidate)
		{
			return Candidate.Hint.Get() == Hint && Candidate.Component.Get() == &Component;
		});
		float Depth = Hint->GetDepth(Location);
		if (Hint->BlockParam.IsValid() && Component.GetParam(Hint->BlockParam) > 0.5f)
		{
			// Held off: the target counts as outside, whatever the box says.
			Depth = FMath::Min(Depth, -UE_KINDA_SMALL_NUMBER);
		}
		if (!State)
		{
			if (Depth < 0.0f)
			{
				continue;
			}
			State = &States.AddDefaulted_GetRef();
			State->Hint = Hint;
			State->Component = &Component;
		}
		if (Depth >= 0.0f)
		{
			State->Inside += Step;
			State->Outside = 0.0f;
		}
		else
		{
			State->Outside += Step;
			State->Inside = 0.0f;
		}
		if (!State->bApplied && Depth >= 0.0f && State->Inside >= Hint->EnterDelay)
		{
			State->bApplied = true;
			USceneComponent* Point = Hint->bAnchorCamera ? Hint->GetCameraPoint() : nullptr;
			if (Hint->ModeTag.IsValid())
			{
				// The camera point goes with the request: overlapping hints each keep their own.
				State->bModePending = !Component.RequestModeByTag(Hint, Hint->ModeTag, Hint->Priority, Point);
			}
			else if (Point)
			{
				Component.SetAnchor(Point);
			}
			if (Hint->Attention)
			{
				Component.LookAtActor(Hint->Attention, Hint->AttentionSpeed, Hint->AttentionDuration);
			}
		}
		else if (State->bApplied && Depth < 0.0f && State->Outside >= Hint->ExitDelay)
		{
			LetGo(*State);
		}
		else if (State->bApplied && State->bModePending && Depth >= 0.0f)
		{
			// A pawn spawned inside the hint, or a rig that arrived later: the mode is asked for until the rig has it.
			State->bModePending = !Component.RequestModeByTag(Hint, Hint->ModeTag, Hint->Priority, Hint->bAnchorCamera ? Hint->GetCameraPoint() : nullptr);
		}
		if (State->bApplied)
		{
			const float Weight = Hint->GetBlendWeight(Depth);
			for (const FLightCamsHintParam& Param : Hint->Params)
			{
				Component.SetParamOverride(Hint, Param.Name, Param.Value, Weight, Param.OutsideValue, Hint->Priority);
			}
		}
	}
	// A state that neither applies nor sees its target inside is forgotten.
	States.RemoveAll([&Component](const FState& State)
	{
		return State.Component.Get() == &Component && !State.bApplied && State.Inside <= 0.0f;
	});
}

void ULightCamsHintSubsystem::ReleaseCamera(ULightCamsComponent& Component)
{
	for (FState& State : States)
	{
		if (State.Component.Get() == &Component) { LetGo(State); }
	}
	States.RemoveAll([&Component](const FState& State) { return State.Component.Get() == &Component; });
}

bool ULightCamsHintSubsystem::IsApplied(const ALightCamsHint* Hint, const ULightCamsComponent* Component) const
{
	return States.ContainsByPredicate([Hint, Component](const FState& State)
	{
		return State.bApplied && State.Hint.Get() == Hint && State.Component.Get() == Component;
	});
}

void ULightCamsHintSubsystem::GetApplied(const ULightCamsComponent* Component, TArray<ALightCamsHint*>& Out) const
{
	Out.Reset();
	for (const FState& State : States)
	{
		if (State.bApplied && State.Component.Get() == Component && State.Hint.IsValid()) { Out.Add(State.Hint.Get()); }
	}
}

void ULightCamsHintSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Hints.RemoveAll([](const TWeakObjectPtr<ALightCamsHint>& Hint) { return !Hint.IsValid(); });
	States.RemoveAll([](const FState& State) { return !State.Hint.IsValid() || !State.Component.IsValid(); });
	TArray<ULightCamsComponent*, TInlineAllocator<4>> Cameras;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Controller = It->Get();
		if (!LightCamsPlayers::IsLocalPlayer(Controller))
		{
			continue;
		}
		if (ULightCamsComponent* Camera = ULightCamsComponent::FindForPlayer(Controller)) { Cameras.AddUnique(Camera); }
	}
	// Cameras no player looks through any more let go of their hints.
	for (FState& State : States)
	{
		if (!Cameras.Contains(State.Component.Get())) { LetGo(State); }
	}
	States.RemoveAll([](const FState& State) { return !State.bApplied && State.Inside <= 0.0f; });
	for (ULightCamsComponent* Camera : Cameras)
	{
		UpdateCamera(*Camera, DeltaTime);
	}
}

TStatId ULightCamsHintSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULightCamsHintSubsystem, STATGROUP_Tickables);
}

void ULightCamsHintSubsystem::Deinitialize()
{
	for (FState& State : States)
	{
		LetGo(State);
	}
	States.Reset();
	Hints.Reset();
	Super::Deinitialize();
}
