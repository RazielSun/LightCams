// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsComponent.h"
#include "LightCamsComponentCore.h"

#include "LightCamsFallbackStage.h"
#include "LightCamsDiagnostics.h"
#include "LightCamsLog.h"
#include "LightCamsPlayerCameraManager.h"
#include "LightCamsStages.h"
#include "LightCamsTypes.h"
#include "LightCamsWorldSubsystem.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "NativeGameplayTags.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/UObjectHash.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_LightCams_Mode_BuiltInFallback, "LightCams.Mode.BuiltInFallback");

namespace LightCamsComponentPrivate
{
	FStreamableManager& Streamable()
	{
		static FStreamableManager Manager;
		return Manager;
	}

	bool CarriesTag(const ULightCamsModeAsset* Mode, const FGameplayTag& Tag, bool bExact)
	{
		return Mode && Tag.IsValid() && Mode->ModeTag.IsValid() && (bExact ? Mode->ModeTag == Tag : Mode->ModeTag.MatchesTag(Tag));
	}
}

void FLightCamsStage_BuiltInFallback::Evaluate(
	const FLightCamsContext& Context,
	void*,
	FLightCamsPose& Pose) const
{
	FVector Eye = FVector::ZeroVector;
	FRotator IgnoredEyeRotation = FRotator::ZeroRotator;
	if (const AActor* Target = Context.Target.Get())
	{
		Target->GetActorEyesViewPoint(Eye, IgnoredEyeRotation);
	}
	const FRotator Rotation(
		FMath::Clamp(Context.ControlRotation.Pitch, -89.0f, 89.0f),
		Context.ControlRotation.Yaw,
		Context.ControlRotation.Roll);
	Pose.Pivot = Eye;
	Pose.Rotation = Rotation;
	Pose.Location = Eye + Rotation.RotateVector(FVector(-400.0f, 0.0f, 0.0f));
	Pose.FOV = 90.0f;
}

ULightCamsComponent::ULightCamsComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
	, Core(MakePimpl<FLightCamsComponentCore>())
{
	PrimaryComponentTick.bCanEverTick = false;
}

bool ULightCamsComponent::IsMutationThread() const
{
	const bool bGameThread = IsInGameThread();
	checkf(bGameThread, TEXT("ULightCamsComponent mutation must run on the game thread"));
	return bGameThread;
}

void ULightCamsComponent::BuildFallback()
{
	if (FallbackMode && FallbackRig)
	{
		return;
	}
	FallbackMode = NewObject<ULightCamsModeAsset>(this, TEXT("LightCamsBuiltInFallbackMode"), RF_Transient);
	FallbackMode->ModeTag = TAG_LightCams_Mode_BuiltInFallback;
	FallbackMode->Stages.Add(TInstancedStruct<FLightCamsStage>::Make<FLightCamsStage_BuiltInFallback>());
	FallbackRig = NewObject<ULightCamsRigAsset>(this, TEXT("LightCamsBuiltInFallbackRig"), RF_Transient);
	FallbackRig->DefaultMode = FallbackMode;
	FLightCamsSolver_Collision Collision;
	Collision.Probes.AddDefaulted();
	FallbackRig->Solvers.Add(TInstancedStruct<FLightCamsSolver>::Make<FLightCamsSolver_Collision>(Collision));
}

void ULightCamsComponent::OnRegister()
{
	Super::OnRegister();
	bEnded = false;
	if (ULightCamsWorldSubsystem* Registry = ULightCamsWorldSubsystem::Get(this))
	{
		Registry->Register(*this);
	}
	Core->WorldSweeper.SetWorld(GetWorld());
	BuildFallback();
	ULightCamsRigAsset* Selected = ConfiguredRig;
	if (!Selected || !Selected->IsRuntimeValid())
	{
		if (Selected && !bWarnedInvalidRig)
		{
			UE_LOG(LogLightCams, Warning, TEXT("%s rejected invalid configured rig %s; using built-in fallback."),
				*GetNameSafe(this), *GetNameSafe(Selected));
			bWarnedInvalidRig = true;
		}
		Selected = FallbackRig;
	}
	Core->Runtime.SetRig(Selected);
	if (!ConfiguredRig && !SoftRig.IsNull() && !PendingRigLoad.IsValid())
	{
		SetRigAsync(SoftRig);
	}
}

void ULightCamsComponent::OnUnregister()
{
	if (ULightCamsWorldSubsystem* Registry = ULightCamsWorldSubsystem::Get(this))
	{
		Registry->Unregister(*this);
	}
	Super::OnUnregister();
}

void ULightCamsComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (!bEnded)
	{
		bEnded = true;
		CancelRigLoad();
		ReleasePitchModifier();
		Core->ViewControl.Reset();
		Anchor.Reset();
		Core->Runtime.Reset();
		Core->Params.Reset();
		ViewFollowers.Reset();
		LastEvaluationFrame = 0;
		bHasLastView = false;
		HeldRotation.Reset();
		LastRotationManager.Reset();
		bLastCameraCut = false;
		Core->WorldSweeper.SetWorld(nullptr);
	}
	Super::EndPlay(EndPlayReason);
}

void ULightCamsComponent::SetCollisionIgnoredActors(const TArray<AActor*>& Actors)
{
	TArray<const AActor*, TInlineAllocator<4>> Const;
	for (AActor* Actor : Actors) Const.Add(Actor);
	Core->WorldSweeper.SetIgnoredActors(Const);
}

void ULightCamsComponent::SetRig(ULightCamsRigAsset* InRig)
{
	if (!IsMutationThread()) { return; }
	CancelRigLoad();
	BuildFallback();
	ULightCamsRigAsset* Selected = InRig;
	if (!Selected || !Selected->IsRuntimeValid())
	{
		if (Selected && !bWarnedInvalidRig)
		{
			UE_LOG(LogLightCams, Warning, TEXT("%s rejected invalid rig %s; using built-in fallback."),
				*GetNameSafe(this), *GetNameSafe(Selected));
			bWarnedInvalidRig = true;
		}
		Selected = FallbackRig;
	}
	ConfiguredRig = InRig;
	Core->Runtime.SetRig(Selected);
}

void ULightCamsComponent::SetRigAsync(TSoftObjectPtr<ULightCamsRigAsset> InRig)
{
	if (!IsMutationThread()) { return; }
	if (ULightCamsRigAsset* Loaded = InRig.Get(); Loaded || InRig.IsNull())
	{
		SetRig(Loaded);
		return;
	}
	CancelRigLoad();
	TWeakObjectPtr<ULightCamsComponent> WeakThis(this);
	PendingRigLoad = LightCamsComponentPrivate::Streamable().RequestAsyncLoad(InRig.ToSoftObjectPath(),
		FStreamableDelegate::CreateLambda([WeakThis, InRig]
		{
			ULightCamsComponent* Component = WeakThis.Get();
			if (!Component || Component->bEnded)
			{
				return;
			}
			Component->PendingRigLoad.Reset();
			if (ULightCamsRigAsset* Rig = InRig.Get())
			{
				Component->SetRig(Rig);
			}
			else
			{
				UE_LOG(LogLightCams, Warning, TEXT("%s could not load rig %s; keeping %s."), *GetNameSafe(Component),
					*InRig.ToString(), *GetNameSafe(Component->GetRig()));
			}
		}));
	// A load that finished inside the request already ran the callback, which reset the handle.
}

void ULightCamsComponent::CancelRigLoad()
{
	if (TSharedPtr<FStreamableHandle> Pending = MoveTemp(PendingRigLoad))
	{
		Pending->CancelHandle();
	}
}

void ULightCamsComponent::RequestMode(UObject* Requester, ULightCamsModeAsset* Mode, int32 Priority, USceneComponent* InAnchor)
{
	if (!IsMutationThread()) { return; }
	const ULightCamsRigAsset* CurrentRig = GetRig();
	if (Mode && CurrentRig && !CurrentRig->HasMode(Mode))
	{
		// A camera runs only its rig's modes: list the mode in the rig's Modes (or ask by tag).
		if (!bWarnedForeignMode)
		{
			UE_LOG(LogLightCams, Warning, TEXT("LightCams: %s asked %s for mode %s, which its rig %s does not have; the request is dropped (warned once)."),
				*GetNameSafe(Requester), *GetPathNameSafe(this), *GetNameSafe(Mode), *GetNameSafe(CurrentRig));
			bWarnedForeignMode = true;
		}
		Core->Runtime.GetResolver().Clear(Requester);
		return;
	}
	Core->Runtime.GetResolver().Request(Requester, Mode, Priority, InAnchor);
}

bool ULightCamsComponent::RequestModeByTag(UObject* Requester, FGameplayTag ModeTag, int32 Priority, USceneComponent* InAnchor)
{
	if (!IsMutationThread()) { return false; }
	const ULightCamsRigAsset* CurrentRig = GetRig();
	ULightCamsModeAsset* Mode = CurrentRig ? CurrentRig->FindMode(ModeTag) : nullptr;
	if (!Mode)
	{
		Core->Runtime.GetResolver().Clear(Requester);
		return false;
	}
	Core->Runtime.GetResolver().Request(Requester, Mode, Priority, InAnchor);
	return true;
}

void ULightCamsComponent::ClearRequest(UObject* Requester)
{
	if (!IsMutationThread()) { return; }
	Core->Runtime.GetResolver().Clear(Requester);
}

void ULightCamsComponent::ClearAllRequests()
{
	if (!IsMutationThread()) { return; }
	Core->Runtime.GetResolver().ClearAll();
}

void ULightCamsComponent::SetParam(FGameplayTag Name, float Value)
{
	if (!IsMutationThread()) { return; }
	Core->Params.SetBase(Name, Value);
}

void ULightCamsComponent::ClearParam(FGameplayTag Name)
{
	if (!IsMutationThread()) { return; }
	Core->Params.ClearBase(Name);
}

float ULightCamsComponent::GetParam(FGameplayTag Name, float DefaultValue) const
{
	return Core->Params.Get().Get(Name, DefaultValue);
}

void ULightCamsComponent::SetParamOverride(UObject* Source, FGameplayTag Name, float Value, float Weight, float Below, int32 Priority)
{
	if (!IsMutationThread()) { return; }
	Core->Params.SetOverride(Source, Name, Value, Weight, Below, Priority);
}

void ULightCamsComponent::ClearParamOverride(UObject* Source, FGameplayTag Name)
{
	if (!IsMutationThread()) { return; }
	Core->Params.ClearOverride(Source, Name);
}

void ULightCamsComponent::ClearParamOverrides(UObject* Source)
{
	if (!IsMutationThread()) { return; }
	Core->Params.ClearOverrides(Source);
}

void ULightCamsComponent::AddViewKick(const FRotator& Kick)
{
	if (!IsMutationThread()) { return; }
	Core->Runtime.AddViewKick(Kick);
}

void ULightCamsComponent::AddFovPunch(float Degrees)
{
	if (!IsMutationThread()) { return; }
	Core->Runtime.AddFovPunch(Degrees);
}

void ULightCamsComponent::AddTrauma(float Amount)
{
	if (!IsMutationThread()) { return; }
	Core->Runtime.AddTrauma(Amount);
}

bool ULightCamsComponent::SendCameraEvent(const FLightCamsEvent& Event)
{
	if (!IsMutationThread()) { return false; }
	return Core->Runtime.SendEvent(Event);
}

int32 ULightCamsComponent::AddTraumaAt(const UObject* WorldContextObject, FVector Location, float Amount, float InnerRadius, float OuterRadius)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (!World || !IsInGameThread() || !FMath::IsFinite(Amount) || Location.ContainsNaN())
	{
		return 0;
	}
	const float Inner = FMath::Max(InnerRadius, 0.0f);
	const float Outer = FMath::Max(OuterRadius, Inner);
	const ULightCamsWorldSubsystem* Registry = World->GetSubsystem<ULightCamsWorldSubsystem>();
	if (!Registry)
	{
		return 0;
	}
	TArray<ULightCamsComponent*> Components;
	Registry->GetComponents(Components);
	int32 Reached = 0;
	for (ULightCamsComponent* Component : Components)
	{
		if (Component->bEnded || !Component->IsRegistered() || !Component->IsActive())
		{
			continue;
		}
		const AActor* Target = Component->GetTarget();
		const float Distance = FVector::Dist(Target ? Target->GetActorLocation() : Component->GetComponentLocation(), Location);
		const float Falloff = Distance <= Inner ? 1.0f : (Distance >= Outer ? 0.0f : 1.0f - (Distance - Inner) / (Outer - Inner));
		if (Falloff > 0.0f)
		{
			Component->AddTrauma(Amount * Falloff);
			++Reached;
		}
	}
	return Reached;
}

void ULightCamsComponent::LookAtPoint(FVector Point, float Speed, float Duration)
{
	if (!IsMutationThread() || Point.ContainsNaN()) { return; }
	Core->ViewControl.LookAtPoint(Point, Speed, Duration);
}

void ULightCamsComponent::LookAtActor(AActor* Actor, float Speed, float Duration)
{
	if (!IsMutationThread() || !Actor) { return; }
	Core->ViewControl.LookAtActor(Actor, Speed, Duration);
}

void ULightCamsComponent::TurnTo(FRotator Rotation, float Speed)
{
	if (!IsMutationThread() || Rotation.ContainsNaN()) { return; }
	Core->ViewControl.TurnTo(Rotation, Speed);
}

void ULightCamsComponent::StopAttention()
{
	if (!IsMutationThread()) { return; }
	Core->ViewControl.StopAttention();
}

void ULightCamsComponent::SetAnchor(USceneComponent* InAnchor)
{
	if (!IsMutationThread()) { return; }
	Anchor = InAnchor;
}

void ULightCamsComponent::ClearAnchor(USceneComponent* Only)
{
	if (!IsMutationThread()) { return; }
	if (!Only || Anchor.Get() == Only)
	{
		Anchor.Reset();
	}
}

USceneComponent* ULightCamsComponent::GetAnchor() const
{
	const USceneComponent* TopAnchor = nullptr;
	return const_cast<USceneComponent*>(Core->Runtime.TryGetTopAnchor(TopAnchor) ? TopAnchor : Anchor.Get());
}

bool ULightCamsComponent::ApplyRecenter(float DeltaTime, const FRotator& ViewRotation, FRotator& InOutDeltaRot)
{
	if (!IsMutationThread()) { return false; }
	FLightCamsViewControl::FInputs Inputs;
	Inputs.TopMode = GetTopMode();
	Inputs.Limits = Core->Runtime.GetEffectivePitchLimits();
	Inputs.Params = &Core->Params.Get();
	Inputs.Target = GetTarget();
	Inputs.ViewLocation = GetComponentLocation();
	return Core->ViewControl.Process(Inputs, DeltaTime, ViewRotation, InOutDeltaRot, GFrameCounter);
}

void ULightCamsComponent::ProcessViewRotation(APlayerCameraManager& Manager, float DeltaTime, const FRotator& ViewRotation, FRotator& InOutDeltaRot)
{
	ProcessViewRotation(Manager, DeltaTime, ViewRotation, InOutDeltaRot, FLightCamsPitchLimits{ -90.0f, 90.0f });
}

void ULightCamsComponent::ProcessViewRotation(APlayerCameraManager& Manager, float DeltaTime, const FRotator& ViewRotation, FRotator& InOutDeltaRot,
	const FLightCamsPitchLimits& GameLimits)
{
	if (!IsMutationThread()) { return; }
	// Only the manager of the controller this camera turns with steps it, once per frame: a spectator's manager or a
	// second manager sharing the view in split screen would add a second recentering step.
	const AController* Turning = GetRotationController();
	const bool bOtherController = Manager.PCOwner && Turning && Manager.PCOwner.Get() != Turning;
	const bool bSecondManager = LastRotationFrame == GFrameCounter && LastRotationManager.IsValid() && LastRotationManager.Get() != &Manager;
	if (bOtherController || bSecondManager)
	{
		Manager.ViewPitchMin = GameLimits.Min;
		Manager.ViewPitchMax = GameLimits.Max;
		return;
	}
	LastRotationManager = &Manager;
	LastRotationFrame = GFrameCounter;
	Core->Runtime.AdvancePitchLimits(DeltaTime, GFrameCounter);
	const FLightCamsPitchLimits Limits = Core->Runtime.GetEffectivePitchLimits();
	// The game's limits stay the outer bound: a mode narrows them, it never opens what the game closed.
	const float Min = FMath::Max(Limits.Min, GameLimits.Min);
	const float Max = FMath::Min(Limits.Max, GameLimits.Max);
	Manager.ViewPitchMin = Min <= Max ? Min : GameLimits.Min;
	Manager.ViewPitchMax = Min <= Max ? Max : GameLimits.Max;
	ApplyRecenter(DeltaTime, ViewRotation, InOutDeltaRot);
}

void ULightCamsComponent::ResetCamera()
{
	if (!IsMutationThread()) { return; }
	Core->Runtime.RequestReset();
}

void ULightCamsComponent::SetControlRotation(FRotator Rotation)
{
	if (!IsMutationThread() || Rotation.ContainsNaN()) { return; }
	ControlRotationOverride = Rotation;
}

void ULightCamsComponent::ClearControlRotation()
{
	if (!IsMutationThread()) { return; }
	ControlRotationOverride.Reset();
}

bool ULightCamsComponent::GetAimViewPoint(FVector& OutLocation, FRotator& OutRotation) const
{
	FLightCamsPose Base;
	if (!Core->Runtime.TryGetBasePose(Base))
	{
		return false;
	}
	OutLocation = Base.Location;
	OutRotation = Base.Rotation;
	return true;
}

bool ULightCamsComponent::GetPresentationOffset(FVector& OutLocation, FRotator& OutRotation) const
{
	FLightCamsPose Base;
	if (!Core->Runtime.TryGetBasePose(Base) || LastEvaluationFrame == 0)
	{
		return false;
	}
	OutLocation = LastFinalPose.Location - Base.Location;
	OutRotation = (LastFinalPose.Rotation - Base.Rotation).GetNormalized();
	return true;
}

const AController* ULightCamsComponent::GetRotationController() const
{
	for (const AActor* Candidate : { GetOwner(), GetTarget() })
	{
		const APawn* Pawn = Cast<APawn>(Candidate);
		if (const AController* Controller = Pawn ? Pawn->GetController() : nullptr)
		{
			return Controller;
		}
	}
	return nullptr;
}

FRotator ULightCamsComponent::ResolveControlRotation()
{
	if (ControlRotationOverride)
	{
		return *ControlRotationOverride;
	}
	if (const AController* Controller = GetRotationController())
	{
		return Controller->GetControlRotation();
	}
	// No controller here: a simulated proxy, a body after unpossess. Its replicated aim, never this camera's own output,
	// which carries kicks and shakes and would accumulate them frame after frame.
	for (const AActor* Candidate : { GetOwner(), GetTarget() })
	{
		if (const APawn* Pawn = Cast<APawn>(Candidate))
		{
			return Pawn->GetBaseAimRotation();
		}
	}
	if (!HeldRotation)
	{
		HeldRotation = GetComponentRotation();
	}
	return *HeldRotation;
}

APlayerCameraManager* ULightCamsComponent::GetViewingManager() const
{
	const APlayerController* Controller = Cast<APlayerController>(GetRotationController());
	return Controller ? Controller->PlayerCameraManager.Get() : nullptr;
}

bool ULightCamsComponent::AdvancePitchLimits(float DeltaTime, uint64 FrameCounter)
{
	if (!IsMutationThread()) { return false; }
	return Core->Runtime.AdvancePitchLimits(DeltaTime, FrameCounter);
}

FLightCamsPitchLimits ULightCamsComponent::GetEffectivePitchLimits() const
{
	return Core->Runtime.GetEffectivePitchLimits();
}

FLightCamsPitchLimits ULightCamsComponent::GetDesiredPitchLimits() const
{
	return Core->Runtime.GetDesiredPitchLimits();
}

bool ULightCamsComponent::HasBasePose() const
{
	return Core->Runtime.HasBasePose();
}

bool ULightCamsComponent::TryGetBasePose(FLightCamsPose& OutPose) const
{
	return Core->Runtime.TryGetBasePose(OutPose);
}

ULightCamsModeAsset* ULightCamsComponent::GetTopMode() const
{
	return Core->Runtime.GetTopMode();
}

ULightCamsModeAsset* ULightCamsComponent::GetRequestedModeDiagnostic()
{
	if (!IsMutationThread()) { return nullptr; }
	return Core->Runtime.GetResolver().Resolve(nullptr, nullptr);
}

const ULightCamsRigAsset* ULightCamsComponent::GetRig() const
{
	return Core->Runtime.GetRig();
}

void ULightCamsComponent::GetMemoryProbe(FLightCamsMemoryProbe& Out) const
{
	Core->Runtime.GetMemoryProbe(Out);
}

void ULightCamsComponent::GetSnapshot(FLightCamsSnapshot& Out) const
{
	Out = {};
	const TArray<FLightCamsLiveEntry, TInlineAllocator<8>>& Live = Core->Runtime.GetLive();
	for (int32 Index = 0; Index < Live.Num(); ++Index)
	{
		const FLightCamsLiveEntry& Entry = Live[Index];
		FLightCamsSnapshotEntry& Snapshot = Out.Live.AddDefaulted_GetRef();
		Snapshot.Name = Entry.Mode ? Entry.Mode->GetFName() : NAME_None;
		Snapshot.Tag = Entry.Mode ? Entry.Mode->ModeTag : FGameplayTag();
		Snapshot.Weight = Entry.Weight;
		Snapshot.Contribution = Core->Runtime.GetLiveContribution(Index);
	}
	TArray<FLightCamsRequestInfo> Requests;
	Core->Runtime.GetResolver().GetRequests(Requests);
	for (const FLightCamsRequestInfo& Request : Requests)
	{
		const UObject* Requester = Request.Requester.Get();
		Out.Requests.Add({ Requester ? Requester->GetFName() : NAME_None, Request.Mode ? Request.Mode->GetFName() : NAME_None, Request.Priority });
	}
	Out.Params.Append(Core->Params.Get().GetValues());
	Out.ParamBase.Append(Core->Params.GetBase().GetValues());
	TArray<FLightCamsParamOverride> Overrides;
	Core->Params.GetOverrides(Overrides);
	for (const FLightCamsParamOverride& Override : Overrides)
	{
		const UObject* Source = Override.Source.Get();
		Out.ParamOverrides.Add({ Source ? Source->GetFName() : NAME_None, Override.Name, Override.Value, Override.Weight, Override.Priority });
	}
	Out.HoldRemaining = Core->Runtime.GetHoldRemaining();
	Out.DesiredPitch = Core->Runtime.GetDesiredPitchLimits();
	Out.EffectivePitch = Core->Runtime.GetEffectivePitchLimits();
	Core->Runtime.GetMemoryProbe(Out.Memory);
	Out.Counters = Core->Runtime.GetCounters();
}

ULightCamsComponent* ULightCamsComponent::FindActive(const AActor* Target)
{
	if (!Target)
	{
		return nullptr;
	}
	TInlineComponentArray<ULightCamsComponent*> Components(Target);
	ULightCamsComponent* Best = nullptr;
	for (ULightCamsComponent* Candidate : Components)
	{
		if (!Candidate || !Candidate->IsRegistered() || !Candidate->IsActive())
		{
			continue;
		}
		const bool bNewer = Best && Candidate->GetLastEvaluationFrame() > Best->GetLastEvaluationFrame();
		const bool bSameFrame = Best && Candidate->GetLastEvaluationFrame() == Best->GetLastEvaluationFrame();
		if (!Best || bNewer || (bSameFrame && Candidate->GetFName().LexicalLess(Best->GetFName())))
		{
			Best = Candidate;
		}
	}
	return Best;
}

ULightCamsComponent* ULightCamsComponent::FindForPlayer(const APlayerController* Controller)
{
	if (!Controller)
	{
		return nullptr;
	}
	const APlayerCameraManager* Manager = Controller->PlayerCameraManager;
	ULightCamsComponent* Found = FindActive(Manager ? Manager->GetViewTarget() : Controller->GetViewTarget());
	return Found ? Found : FindActive(Controller->GetPawn());
}

void ULightCamsComponent::SetTarget(AActor* InTarget)
{
	if (!IsMutationThread()) { return; }
	TargetOverride = InTarget;
}

AActor* ULightCamsComponent::GetTarget() const
{
	AActor* Override = TargetOverride.Get();
	return Override ? Override : GetOwner();
}

bool ULightCamsComponent::IsModeActive(FGameplayTag Tag, bool bExact) const
{
	return LightCamsComponentPrivate::CarriesTag(GetTopMode(), Tag, bExact);
}

float ULightCamsComponent::GetModeWeight(FGameplayTag Tag, bool bExact) const
{
	const TArray<FLightCamsLiveEntry, TInlineAllocator<8>>& Live = Core->Runtime.GetLive();
	float Weight = 0.0f;
	for (int32 Index = 0; Index < Live.Num(); ++Index)
	{
		Weight += LightCamsComponentPrivate::CarriesTag(Live[Index].Mode, Tag, bExact) ? Core->Runtime.GetLiveContribution(Index) : 0.0f;
	}
	return FMath::Min(Weight, 1.0f);
}

void ULightCamsComponent::EnsurePitchModifier(const AActor* ViewTarget)
{
	const APawn* Pawn = Cast<APawn>(ViewTarget);
	const APlayerController* Controller = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	APlayerCameraManager* Manager = Controller ? Controller->PlayerCameraManager.Get() : nullptr;
	if (!Manager || PitchModifierManager.Get() == Manager)
	{
		return;
	}
	ReleasePitchModifier();
	PitchModifierManager = Manager;
	if (!Manager->IsA<ALightCamsPlayerCameraManager>() && !Manager->FindCameraModifierByClass(ULightCamsPitchModifier::StaticClass()))
	{
		if (ULightCamsPitchModifier* Added = Cast<ULightCamsPitchModifier>(Manager->AddNewCameraModifier(ULightCamsPitchModifier::StaticClass())))
		{
			Added->bAddedByLightCams = true;
		}
	}
}

void ULightCamsComponent::ReleasePitchModifier()
{
	APlayerCameraManager* Manager = PitchModifierManager.Get();
	PitchModifierManager.Reset();
	if (!Manager)
	{
		return;
	}
	bool bShared = false;
	if (const ULightCamsWorldSubsystem* Registry = ULightCamsWorldSubsystem::Get(Manager))
	{
		TArray<ULightCamsComponent*> Components;
		Registry->GetComponents(Components);
		for (const ULightCamsComponent* Other : Components)
		{
			bShared |= Other != this && !Other->bEnded && Other->PitchModifierManager.Get() == Manager;
		}
	}
	if (!bShared)
	{
		// Only the one a component added: a modifier the host installed itself stays.
		ULightCamsPitchModifier* Modifier = Cast<ULightCamsPitchModifier>(Manager->FindCameraModifierByClass(ULightCamsPitchModifier::StaticClass()));
		if (Modifier && Modifier->bAddedByLightCams)
		{
			Modifier->RestoreLimits();
			Manager->RemoveCameraModifier(Modifier);
		}
	}
}

void ULightCamsComponent::AddViewFollower(USceneComponent* Follower)
{
	if (!IsMutationThread() || !Follower || Follower == this || IsAttachedTo(Follower)) { return; }
	ViewFollowers.AddUnique(Follower);
}

void ULightCamsComponent::RemoveViewFollower(USceneComponent* Follower)
{
	if (!IsMutationThread()) { return; }
	ViewFollowers.RemoveAll([Follower](const TWeakObjectPtr<USceneComponent>& Candidate) { return !Candidate.IsValid() || Candidate.Get() == Follower; });
}

void ULightCamsComponent::DumpToLog() const
{
	LightCamsDiagnostics::DumpComponent(*this);
}

void ULightCamsComponent::GetCameraView(float DeltaTime, FMinimalViewInfo& DesiredView)
{
	// The editor asks too (the camera preview of a selected actor, thumbnails): outside a game world the pipeline would
	// move and re-lens the instance placed in the level, and that would be saved with it. The authored view instead.
	const UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		Super::GetCameraView(DeltaTime, DesiredView);
		return;
	}
	// Springs, timers and steering step once per frame however many managers or gameplay calls ask for the view. A
	// second call makes the view of this component again (it already stands at the pose) and puts the pose's lens on
	// it: no step, and no copy of a whole view with its post-process settings (kilobytes) kept for it.
	if (bHasLastView && LastViewFrame == GFrameCounter)
	{
		GetPlacedView(DeltaTime, DesiredView);
		if (LastEvaluationFrame == GFrameCounter)
		{
			ApplyPose(LastFinalPose, DesiredView);
		}
		return;
	}
	EvaluateViewNow(DeltaTime, DesiredView);
	LastViewFrame = GFrameCounter;
	bHasLastView = true;
}

void ULightCamsComponent::GetPlacedView(float DeltaTime, FMinimalViewInfo& DesiredView)
{
	// LightCams places this component itself: the engine's turn toward the pawn's control rotation (a setting adoption
	// copies from the replaced camera) would only move it before the pose moves it back.
	const bool bPawnRotation = bUsePawnControlRotation;
	bUsePawnControlRotation = false;
	Super::GetCameraView(DeltaTime, DesiredView);
	bUsePawnControlRotation = bPawnRotation;
}

void ULightCamsComponent::ApplyPose(const FLightCamsPose& Pose, FMinimalViewInfo& DesiredView)
{
	DesiredView.Location = Pose.Location;
	DesiredView.Rotation = Pose.Rotation;
	DesiredView.FOV = Pose.FOV;
	if (Pose.OrthoWidth > 0.0f)
	{
		DesiredView.ProjectionMode = ECameraProjectionMode::Orthographic;
		DesiredView.OrthoWidth = Pose.OrthoWidth;
	}
}

void ULightCamsComponent::EvaluateViewNow(float DeltaTime, FMinimalViewInfo& DesiredView)
{
	GetPlacedView(DeltaTime, DesiredView);
	if (!IsMutationThread()) { return; }
	BuildFallback();

	AActor* Target = GetTarget();
	const FRotator ControlRotation = ResolveControlRotation();
	EnsurePitchModifier(GetOwner());

	// Cuts the camera cannot see in its own motion restart it: the viewing manager's camera cut (a teleport, a sequencer
	// cut), and a frame without a view from this camera (another view target had the screen meanwhile).
	const APlayerCameraManager* Viewing = GetViewingManager();
	const bool bCameraCut = Viewing && Viewing->bGameCameraCutThisFrame;
	// Frames skipped while the world was paused (real time ran, unpaused time did not) are no gap.
	const UWorld* World = GetWorld();
	const double RealTime = World ? World->GetRealTimeSeconds() : 0.0;
	const double UnpausedTime = World ? World->GetUnpausedTimeSeconds() : 0.0;
	const bool bPausedGap = RealTime > LastEvaluationRealTime && UnpausedTime <= LastEvaluationUnpausedTime;
	const bool bMissedFrames = LastEvaluationFrame != 0 && GFrameCounter > LastEvaluationFrame + 1 && !bPausedGap;
	if ((bCameraCut && !bLastCameraCut) || bMissedFrames)
	{
		Core->Runtime.RequestReset();
	}
	bLastCameraCut = bCameraCut;

	FLightCamsContext Context;
	Context.Target = Target;
	Context.World = GetWorld();
	Context.DeltaTime = DeltaTime;
	Context.ControlRotation = ControlRotation;
	Context.Params = &Core->Params.Get();
	Context.Anchor = Anchor.Get();
	const FLightCamsLookInput Look = Core->ViewControl.GetLookInput(GFrameCounter);
	Context.LookInput = &Look;
	Core->WorldSweeper.SetWorld(GetWorld());
	Context.Sweeper = &Core->WorldSweeper;

	FLightCamsPose Pose;
	if (!Core->Runtime.Evaluate(Context, FallbackMode, Pose))
	{
		return;
	}
	LastEvaluationFrame = GFrameCounter;
	LastEvaluationRealTime = RealTime;
	LastEvaluationUnpausedTime = UnpausedTime;
	LastFinalPose = Pose;

	SetWorldLocationAndRotation(Pose.Location, Pose.Rotation);
	// Followers get the base pose: view kicks and FOV punches are presentation and must not move aim traces.
	FLightCamsPose Base = Pose;
	Core->Runtime.TryGetBasePose(Base);
	for (const TWeakObjectPtr<USceneComponent>& Follower : ViewFollowers)
	{
		if (USceneComponent* Valid = Follower.Get()) { Valid->SetWorldLocationAndRotation(Base.Location, Base.Rotation); }
	}
	FieldOfView = Pose.FOV;
	ApplyPose(Pose, DesiredView);
#if !UE_BUILD_SHIPPING
	if (LightCamsDiagnostics::IsScreenDebugEnabled())
	{
		const FLightCamsMemoryProbe Probe = [this] { FLightCamsMemoryProbe Value; GetMemoryProbe(Value); return Value; }();
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(reinterpret_cast<uint64>(this), 0.0f, FColor::Cyan,
				FString::Printf(TEXT("LightCams %s live=%d cache=%d queries=%llu"), *GetName(), Probe.LiveNum,
					Probe.CachedModeNum, static_cast<unsigned long long>(Core->WorldSweeper.GetQueryCount())));
		}
	}
#endif
}

void ULightCamsComponent::AddReferencedObjects(UObject* InThis, FReferenceCollector& Collector)
{
	Super::AddReferencedObjects(InThis, Collector);
	ULightCamsComponent* Component = CastChecked<ULightCamsComponent>(InThis);
	Collector.AddReferencedObject(Component->FallbackMode);
	Collector.AddReferencedObject(Component->FallbackRig);
	Component->Core->Runtime.AddReferencedObjects(Collector, Component);
}

bool ULightCamsComponent::HasAttention() const { return Core->ViewControl.HasAttention(); }
FLightCamsLookInput ULightCamsComponent::GetLookInput() const { return Core->ViewControl.GetLookInput(GFrameCounter); }
uint64 ULightCamsComponent::GetCollisionQueryCount() const { return Core->WorldSweeper.GetQueryCount(); }
void ULightCamsComponent::ResetCollisionQueryCount() { Core->WorldSweeper.ResetCounters(); }
