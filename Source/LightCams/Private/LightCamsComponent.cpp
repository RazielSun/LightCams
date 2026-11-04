// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsComponent.h"

#include "LightCamsFallbackStage.h"
#include "LightCamsDiagnostics.h"
#include "LightCamsLog.h"
#include "LightCamsSolverCollision.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Engine/Engine.h"
#include "NativeGameplayTags.h"
#include "UObject/UObjectGlobals.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_LightCams_Mode_BuiltInFallback, "LightCams.Mode.BuiltInFallback");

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
	WorldSweeper.SetWorld(GetWorld());
	BuildFallback();
	ULightCamsRigAsset* Selected = ConfiguredRig;
	if (!Selected || !Selected->ValidateRuntime().bValid)
	{
		if (Selected && !bWarnedInvalidRig)
		{
			UE_LOG(LogLightCams, Warning, TEXT("%s rejected invalid configured rig %s; using built-in fallback."),
				*GetNameSafe(this), *GetNameSafe(Selected));
			bWarnedInvalidRig = true;
		}
		Selected = FallbackRig;
	}
	Runtime.SetRig(Selected);
}

void ULightCamsComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (!bEnded)
	{
		bEnded = true;
		Runtime.Reset();
		Params.Reset();
		LastEvaluationFrame = 0;
		WorldSweeper.SetWorld(nullptr);
	}
	Super::EndPlay(EndPlayReason);
}

void ULightCamsComponent::SetRig(ULightCamsRigAsset* InRig)
{
	if (!IsMutationThread()) { return; }
	BuildFallback();
	ULightCamsRigAsset* Selected = InRig;
	if (!Selected || !Selected->ValidateRuntime().bValid)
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
	Runtime.SetRig(Selected);
}

void ULightCamsComponent::RequestMode(UObject* Requester, ULightCamsModeAsset* Mode, int32 Priority)
{
	if (!IsMutationThread()) { return; }
	Runtime.GetResolver().Request(Requester, Mode, Priority);
}

void ULightCamsComponent::ClearRequest(UObject* Requester)
{
	if (!IsMutationThread()) { return; }
	Runtime.GetResolver().Clear(Requester);
}

void ULightCamsComponent::ClearAllRequests()
{
	if (!IsMutationThread()) { return; }
	Runtime.GetResolver().ClearAll();
}

void ULightCamsComponent::SetParam(FGameplayTag Name, float Value)
{
	if (!IsMutationThread()) { return; }
	Params.Set(Name, Value);
}

void ULightCamsComponent::AddViewKick(const FRotator& Kick)
{
	if (!IsMutationThread()) { return; }
	Runtime.AddViewKick(Kick);
}

void ULightCamsComponent::AddFovPunch(float Degrees)
{
	if (!IsMutationThread()) { return; }
	Runtime.AddFovPunch(Degrees);
}

bool ULightCamsComponent::AdvancePitchLimits(float DeltaTime, uint64 FrameCounter)
{
	if (!IsMutationThread()) { return false; }
	return Runtime.AdvancePitchLimits(DeltaTime, FrameCounter);
}

FLightCamsPitchLimits ULightCamsComponent::GetEffectivePitchLimits() const
{
	return Runtime.GetEffectivePitchLimits();
}

FLightCamsPitchLimits ULightCamsComponent::GetDesiredPitchLimits() const
{
	return Runtime.GetDesiredPitchLimits();
}

bool ULightCamsComponent::HasBasePose() const
{
	return Runtime.HasBasePose();
}

bool ULightCamsComponent::TryGetBasePose(FLightCamsPose& OutPose) const
{
	return Runtime.TryGetBasePose(OutPose);
}

ULightCamsModeAsset* ULightCamsComponent::GetTopMode() const
{
	return Runtime.GetTopMode();
}

ULightCamsModeAsset* ULightCamsComponent::GetRequestedModeDiagnostic()
{
	if (!IsMutationThread()) { return nullptr; }
	return Runtime.GetResolver().Resolve(nullptr, nullptr);
}

const ULightCamsRigAsset* ULightCamsComponent::GetRig() const
{
	return Runtime.GetRig();
}

void ULightCamsComponent::GetMemoryProbe(FLightCamsMemoryProbe& Out) const
{
	Runtime.GetMemoryProbe(Out);
}

void ULightCamsComponent::GetSnapshot(FLightCamsSnapshot& Out) const
{
	Out = {};
	for (const FLightCamsLiveEntry& Entry : Runtime.GetLive())
	{
		FLightCamsSnapshotEntry& Snapshot = Out.Live.AddDefaulted_GetRef();
		Snapshot.Name = Entry.Mode ? Entry.Mode->GetFName() : NAME_None;
		Snapshot.Weight = Entry.Weight;
	}
	for (const TPair<FGameplayTag, float>& Pair : Params.GetValues())
	{
		Out.Params.Add(Pair);
	}
	Runtime.GetMemoryProbe(Out.Memory);
	Out.Counters = Runtime.GetCounters();
}

void ULightCamsComponent::DumpToLog() const
{
	LightCamsDiagnostics::DumpComponent(*this);
}

void ULightCamsComponent::GetCameraView(float DeltaTime, FMinimalViewInfo& DesiredView)
{
	Super::GetCameraView(DeltaTime, DesiredView);
	if (!IsMutationThread()) { return; }
	BuildFallback();

	AActor* Target = GetOwner();
	FRotator ControlRotation = GetComponentRotation();
	if (const APawn* Pawn = Cast<APawn>(Target))
	{
		if (const AController* Controller = Pawn->GetController())
		{
			ControlRotation = Controller->GetControlRotation();
		}
	}

	FLightCamsContext Context;
	Context.Target = Target;
	Context.World = GetWorld();
	Context.DeltaTime = DeltaTime;
	Context.ControlRotation = ControlRotation;
	Context.Params = &Params;
	WorldSweeper.SetWorld(GetWorld());
	Context.Sweeper = &WorldSweeper;

	FLightCamsPose Pose;
	if (!Runtime.Evaluate(Context, FallbackMode, Pose))
	{
		return;
	}
	LastEvaluationFrame = GFrameCounter;

	SetWorldLocationAndRotation(Pose.Location, Pose.Rotation);
	FieldOfView = Pose.FOV;
	DesiredView.Location = Pose.Location;
	DesiredView.Rotation = Pose.Rotation;
	DesiredView.FOV = Pose.FOV;
#if !UE_BUILD_SHIPPING
	if (LightCamsDiagnostics::IsScreenDebugEnabled())
	{
		const FLightCamsMemoryProbe Probe = [this] { FLightCamsMemoryProbe Value; GetMemoryProbe(Value); return Value; }();
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(reinterpret_cast<uint64>(this), 0.0f, FColor::Cyan,
				FString::Printf(TEXT("LightCams %s live=%d cache=%d queries=%llu"), *GetName(), Probe.LiveNum,
					Probe.CachedModeNum, static_cast<unsigned long long>(WorldSweeper.GetQueryCount())));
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
	Component->Runtime.AddReferencedObjects(Collector, Component);
}
