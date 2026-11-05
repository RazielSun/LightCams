// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsRuntime.h"

#include "LightCamsLog.h"
#include "LightCamsDiagnostics.h"
#include "LightCamsRuntimePrivate.h"
#include "LightCamsSolverCollision.h"
#include "LightCamsTarget.h"
#include "UObject/UObjectGlobals.h"
#include "HAL/LowLevelMemTracker.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
LLM_DEFINE_TAG(LightCams_State);

UE_DEFINE_GAMEPLAY_TAG(TAG_LightCams_Param_Shoulder, "LightCams.Param.Shoulder");
UE_DEFINE_GAMEPLAY_TAG(TAG_LightCams_Param_AimAlpha, "LightCams.Param.AimAlpha");
UE_DEFINE_GAMEPLAY_TAG(TAG_LightCams_Param_Zoom, "LightCams.Param.Zoom");
UE_DEFINE_GAMEPLAY_TAG(TAG_LightCams_Param_ShakeScale, "LightCams.Param.ShakeScale");
UE_DEFINE_GAMEPLAY_TAG(TAG_LightCams_Param_Combat, "LightCams.Param.Combat");
UE_DEFINE_GAMEPLAY_TAG(TAG_LightCams_Param_CollisionStiffness, "LightCams.Param.CollisionStiffness");
UE_DEFINE_GAMEPLAY_TAG(TAG_LightCams_Event_ViewKick, "LightCams.Event.ViewKick");
UE_DEFINE_GAMEPLAY_TAG(TAG_LightCams_Event_FovPunch, "LightCams.Event.FovPunch");
UE_DEFINE_GAMEPLAY_TAG(TAG_LightCams_Event_Trauma, "LightCams.Event.Trauma");

bool FLightCamsPose::IsFinite() const
{
	return !Location.ContainsNaN() && !Rotation.ContainsNaN() && FMath::IsFinite(FOV) && !Pivot.ContainsNaN()
		&& FMath::IsFinite(OrthoWidth) && OrthoWidth >= 0.0f;
}

FLightCamsPose FLightCamsPose::Blend(const FLightCamsPose& A, const FLightCamsPose& B, float Alpha)
{
	FLightCamsPose Result;
	Result.Location = FMath::Lerp(A.Location, B.Location, Alpha);
	Result.Pivot = FMath::Lerp(A.Pivot, B.Pivot, Alpha);
	Result.FOV = FMath::Lerp(A.FOV, B.FOV, Alpha);
	// Same projection blends the width; a perspective/orthographic change switches at half weight.
	const bool bSameProjection = (A.OrthoWidth > 0.0f) == (B.OrthoWidth > 0.0f);
	Result.OrthoWidth = bSameProjection ? FMath::Lerp(A.OrthoWidth, B.OrthoWidth, Alpha) : (Alpha < 0.5f ? A.OrthoWidth : B.OrthoWidth);
	Result.Rotation = A.Rotation + (B.Rotation - A.Rotation).GetNormalized() * Alpha;
	Result.Rotation.Normalize();
	return Result;
}

FLightCamsPose FLightCamsPose::BlendAimPoint(const FLightCamsPose& A, const FLightCamsPose& B, float Alpha, float AimDistance)
{
	FLightCamsPose Result = Blend(A, B, Alpha);
	const double Reach = FMath::Max(static_cast<double>(AimDistance), 1.0);
	const FVector AimA = A.Location + A.Rotation.Vector() * Reach;
	const FVector AimB = B.Location + B.Rotation.Vector() * Reach;
	const FVector Look = FMath::Lerp(AimA, AimB, Alpha) - Result.Location;
	if (!Look.IsNearlyZero())
	{
		const double Roll = Result.Rotation.Roll;
		Result.Rotation = Look.Rotation();
		Result.Rotation.Roll = Roll;
	}
	return Result;
}

bool FLightCamsParams::Set(FGameplayTag Name, float Value)
{
	if (!Name.IsValid() || !FMath::IsFinite(Value))
	{
		return false;
	}
	for (TPair<FGameplayTag, float>& Pair : Values)
	{
		if (Pair.Key == Name)
		{
			Pair.Value = Value;
			return true;
		}
	}
	if (Values.Num() >= 16)
	{
		if (!bWarnedCapacity)
		{
			UE_LOG(LogLightCams, Warning, TEXT("LightCams params reached 16 distinct keys."));
			bWarnedCapacity = true;
		}
		return false;
	}
	Values.Emplace(Name, Value);
	return true;
}

float FLightCamsParams::Get(FGameplayTag Name, float DefaultValue) const
{
	for (const TPair<FGameplayTag, float>& Pair : Values)
	{
		if (Pair.Key == Name)
		{
			return Pair.Value;
		}
	}
	return DefaultValue;
}

const float* FLightCamsParams::Find(FGameplayTag Name) const
{
	const TPair<FGameplayTag, float>* Found = Values.FindByPredicate([&Name](const TPair<FGameplayTag, float>& Pair) { return Pair.Key == Name; });
	return Found ? &Found->Value : nullptr;
}

bool FLightCamsParams::Remove(FGameplayTag Name)
{
	return Values.RemoveAll([&Name](const TPair<FGameplayTag, float>& Pair) { return Pair.Key == Name; }) > 0;
}

void FLightCamsParams::Reset()
{
	Values.Reset();
	bWarnedCapacity = false;
}

namespace LightCamsRuntimePrivate
{
	template <typename T>
	bool AppendConfigs(
		const TArray<TInstancedStruct<T>>& Configs,
		FLightCamsStateLayout& Layout,
		TArray<int32>& Mapping,
		int64& Offset,
		FString* Error)
	{
		Mapping.Init(INDEX_NONE, Configs.Num());
		for (int32 ConfigIndex = 0; ConfigIndex < Configs.Num(); ++ConfigIndex)
		{
			if (!Configs[ConfigIndex].IsValid())
			{
				if (Error) { *Error = TEXT("State layout contains an empty config"); }
				return false;
			}

			UScriptStruct* Type = Configs[ConfigIndex].Get().GetStateType();
			if (!Type)
			{
				continue;
			}

			const int32 Alignment = Type->GetMinAlignment();
			const int32 Size = Type->GetStructureSize();
			if (Size <= 0 || Alignment <= 0 || !FMath::IsPowerOfTwo(Alignment))
			{
				if (Error) { *Error = TEXT("State type has an invalid size or alignment"); }
				return false;
			}

			const int64 Padding = (Alignment - (Offset & (Alignment - 1))) & (Alignment - 1);
			if (Offset > MAX_int32 - Padding)
			{
				if (Error) { *Error = TEXT("State layout alignment overflows int32"); }
				return false;
			}
			Offset += Padding;
			if (Size > MAX_int32 - Offset)
			{
				if (Error) { *Error = TEXT("State layout size overflows int32"); }
				return false;
			}

			FLightCamsStateSlot& Slot = Layout.Slots.AddDefaulted_GetRef();
			Slot.Type = Type;
			Slot.Offset = static_cast<int32>(Offset);
			Slot.Size = Size;
			Mapping[ConfigIndex] = Layout.Slots.Num() - 1;
			Offset += Size;
			Layout.Alignment = FMath::Max(Layout.Alignment, Alignment);
		}
		return true;
	}

	template <typename T>
	bool BuildSingle(const TArray<TInstancedStruct<T>>& Configs, FLightCamsStateLayout& Layout, FString* Error)
	{
		Layout = {};
		int64 Offset = 0;
		if (!AppendConfigs(Configs, Layout, Layout.ConfigToSlot, Offset, Error))
		{
			Layout = {};
			return false;
		}
		Layout.TotalBytes = static_cast<int32>(Offset);
		return true;
	}

	/** Fn(Node, State) for every config in order; State is null for a stateless one. Stops at the shorter array. */
	template <typename T, typename F>
	void ForEachNode(const TArray<TInstancedStruct<T>>& Configs, const TArray<int32>& ToSlot, const FLightCamsStateArena& Arena, F&& Fn)
	{
		const int32 Num = FMath::Min(Configs.Num(), ToSlot.Num());
		for (int32 Index = 0; Index < Num; ++Index)
		{
			const int32 Slot = ToSlot[Index];
			Fn(Configs[Index].Get(), Slot == INDEX_NONE ? nullptr : Arena.Get(Slot));
		}
	}

	template <typename T>
	void ResetNodes(const TArray<TInstancedStruct<T>>& Configs, const TArray<int32>& ToSlot, const FLightCamsStateArena& Arena)
	{
		ForEachNode(Configs, ToSlot, Arena, [](const T& Node, void* State) { if (State) { Node.Reset(State); } });
	}
}


bool FLightCamsStateLayout::Build(const TArray<TInstancedStruct<FLightCamsStage>>& Configs, FString* Error)
{
	return LightCamsRuntimePrivate::BuildSingle(Configs, *this, Error);
}

bool FLightCamsStateLayout::BuildSolvers(const TArray<TInstancedStruct<FLightCamsSolver>>& Configs, FString* Error)
{
	return LightCamsRuntimePrivate::BuildSingle(Configs, *this, Error);
}

bool FLightCamsStateLayout::BuildAdditives(const TArray<TInstancedStruct<FLightCamsAdditive>>& Configs, FString* Error)
{
	return LightCamsRuntimePrivate::BuildSingle(Configs, *this, Error);
}

bool FLightCamsStateLayout::BuildRig(
	const TArray<TInstancedStruct<FLightCamsSolver>>& Solvers,
	const TArray<TInstancedStruct<FLightCamsAdditive>>& Additives,
	TArray<int32>& OutSolverToSlot,
	TArray<int32>& OutAdditiveToSlot,
	FString* Error)
{
	*this = {};
	OutSolverToSlot.Reset();
	OutAdditiveToSlot.Reset();
	int64 Offset = 0;
	if (!LightCamsRuntimePrivate::AppendConfigs(Solvers, *this, OutSolverToSlot, Offset, Error)
		|| !LightCamsRuntimePrivate::AppendConfigs(Additives, *this, OutAdditiveToSlot, Offset, Error))
	{
		*this = {};
		OutSolverToSlot.Reset();
		OutAdditiveToSlot.Reset();
		return false;
	}
	TotalBytes = static_cast<int32>(Offset);
	return true;
}

FLightCamsStateArena::~FLightCamsStateArena()
{
	Reset();
}

FLightCamsStateArena::FLightCamsStateArena(FLightCamsStateArena&& Other) noexcept
{
	*this = MoveTemp(Other);
}

FLightCamsStateArena& FLightCamsStateArena::operator=(FLightCamsStateArena&& Other) noexcept
{
	if (this != &Other)
	{
		Reset();
		Layout = MoveTemp(Other.Layout);
		Memory = Other.Memory;
		Initialized = Other.Initialized;
		Other.Layout = {};
		Other.Memory = nullptr;
		Other.Initialized = 0;
	}
	return *this;
}

bool FLightCamsStateArena::Initialize(const FLightCamsStateLayout& InLayout)
{
	LLM_SCOPE_BYTAG(LightCams_State);
	Reset();
	for (const FLightCamsStateSlot& Slot : InLayout.Slots)
	{
		if (!Slot.Type || Slot.Size <= 0 || Slot.Offset < 0
			|| Slot.Offset > InLayout.TotalBytes || Slot.Size > InLayout.TotalBytes - Slot.Offset)
		{
			return false;
		}
	}
	Layout = InLayout;
	if (Layout.TotalBytes == 0)
	{
		return Layout.Slots.IsEmpty();
	}
	if (Layout.TotalBytes < 0 || Layout.Alignment <= 0 || !FMath::IsPowerOfTwo(Layout.Alignment))
	{
		Layout = {};
		return false;
	}

	Memory = static_cast<uint8*>(FMemory::Malloc(Layout.TotalBytes, Layout.Alignment));
	if (!Memory)
	{
		Layout = {};
		return false;
	}
	for (; Initialized < Layout.Slots.Num(); ++Initialized)
	{
		const FLightCamsStateSlot& Slot = Layout.Slots[Initialized];
		Slot.Type->InitializeStruct(Memory + Slot.Offset);
	}
	return true;
}

void FLightCamsStateArena::Reset()
{
	if (Memory)
	{
		while (Initialized > 0)
		{
			--Initialized;
			const FLightCamsStateSlot& Slot = Layout.Slots[Initialized];
			Slot.Type->DestroyStruct(Memory + Slot.Offset);
		}
		FMemory::Free(Memory);
	}
	Layout = {};
	Memory = nullptr;
	Initialized = 0;
}

void* FLightCamsStateArena::Get(int32 Slot) const
{
	return Memory && Layout.Slots.IsValidIndex(Slot) ? Memory + Layout.Slots[Slot].Offset : nullptr;
}

void FLightCamsStateArena::AddReferencedObjects(FReferenceCollector& Collector, const UObject* Owner)
{
	for (int32 Index = 0; Index < Initialized; ++Index)
	{
		FLightCamsStateSlot& Slot = Layout.Slots[Index];
		Collector.AddReferencedObject(Slot.Type);
		Collector.AddPropertyReferencesWithStructARO(Slot.Type, Memory + Slot.Offset, Owner);
	}
}

bool FLightCamsResolver::Request(UObject* Requester, ULightCamsModeAsset* Mode, int32 Priority)
{
	Prune();
	if (!IsValid(Requester) || !IsValid(Mode) || !Mode->IsRuntimeValid())
	{
		return false;
	}
	FRow* Row = Rows.FindByPredicate([Requester](const FRow& Candidate)
	{
		return Candidate.Requester.Get() == Requester;
	});
	if (!Row)
	{
		Row = &Rows.AddDefaulted_GetRef();
	}
	Row->Requester = Requester;
	Row->Mode = Mode;
	Row->Priority = Priority;
	Row->Serial = ++NextSerial;
	return true;
}

void FLightCamsResolver::Clear(UObject* Requester)
{
	Prune();
	if (Requester)
	{
		Rows.RemoveAll([Requester](const FRow& Row) { return Row.Requester.Get() == Requester; });
	}
}

void FLightCamsResolver::ClearAll()
{
	Rows.Reset();
}

void FLightCamsResolver::Prune()
{
	Rows.RemoveAll([](const FRow& Row) { return !IsValid(Row.Requester.Get()); });
}

ULightCamsModeAsset* FLightCamsResolver::Resolve(ULightCamsRigAsset* Rig, ULightCamsModeAsset* Fallback, int32* OutPriority)
{
	Prune();
	FRow* Best = nullptr;
	for (FRow& Row : Rows)
	{
		if (IsValid(Row.Mode) && Row.Mode->IsRuntimeValid()
			&& (!Best || Row.Priority > Best->Priority
				|| (Row.Priority == Best->Priority && Row.Serial > Best->Serial)))
		{
			Best = &Row;
		}
	}
	if (OutPriority)
	{
		*OutPriority = Best ? Best->Priority : MIN_int32;
	}
	if (Best)
	{
		return Best->Mode;
	}
	// The default mode, not the whole rig: a rig half-way through an edit (an empty solver just added) keeps its picture.
	if (IsValid(Rig) && IsValid(Rig->DefaultMode) && Rig->DefaultMode->IsRuntimeValid())
	{
		return Rig->DefaultMode;
	}
	return IsValid(Fallback) && Fallback->IsRuntimeValid() ? Fallback : nullptr;
}

void FLightCamsResolver::GetRequests(TArray<FLightCamsRequestInfo>& Out) const
{
	// Winning order without touching the rows: priority, then the newest request.
	TArray<const FRow*, TInlineAllocator<8>> Order;
	for (const FRow& Row : Rows) { Order.Add(&Row); }
	Order.Sort([](const FRow& A, const FRow& B)
	{
		return A.Priority != B.Priority ? A.Priority > B.Priority : A.Serial > B.Serial;
	});
	Out.Reset(Order.Num());
	for (const FRow* Row : Order)
	{
		Out.Add({ Row->Requester, Row->Mode, Row->Priority });
	}
}

void FLightCamsResolver::AddReferencedObjects(FReferenceCollector& Collector)
{
	for (FRow& Row : Rows)
	{
		Collector.AddReferencedObject(Row.Mode);
	}
}

namespace LightCamsBlendPrivate
{
	float Shape(ELightCamsBlendFunction Function, float Exponent, float Alpha)
	{
		const float Power = Exponent > 0.0f ? Exponent : 1.0f;
		switch (Function)
		{
		case ELightCamsBlendFunction::EaseIn: return FMath::Pow(Alpha, Power);
		case ELightCamsBlendFunction::EaseOut: return 1.0f - FMath::Pow(1.0f - Alpha, Power);
		case ELightCamsBlendFunction::EaseInOut: return FMath::InterpEaseInOut(0.0f, 1.0f, Alpha, Power);
		default: return Alpha;
		}
	}

	/** Alpha that Shape maps to Weight. Ease curves invert with the reciprocal exponent. */
	float Unshape(ELightCamsBlendFunction Function, float Exponent, float Weight)
	{
		const float Inverse = Exponent > 0.0f ? 1.0f / Exponent : 1.0f;
		switch (Function)
		{
		case ELightCamsBlendFunction::EaseIn: return FMath::Pow(Weight, Inverse);
		case ELightCamsBlendFunction::EaseOut: return 1.0f - FMath::Pow(1.0f - Weight, Inverse);
		case ELightCamsBlendFunction::EaseInOut: return FMath::InterpEaseInOut(0.0f, 1.0f, Weight, Inverse);
		default: return Weight;
		}
	}
}

void FLightCamsLiveEntry::SetAlpha(float NewAlpha)
{
	Alpha = FMath::Clamp(NewAlpha, 0.0f, 1.0f);
	Weight = Alpha >= 1.0f ? 1.0f : LightCamsBlendPrivate::Shape(Function, Exponent, Alpha);
}

void FLightCamsLiveEntry::SetWeight(float NewWeight)
{
	Weight = FMath::Clamp(NewWeight, 0.0f, 1.0f);
	Alpha = LightCamsBlendPrivate::Unshape(Function, Exponent, Weight);
}

void FLightCamsRuntime::SetRig(ULightCamsRigAsset* InRig)
{
	if (Rig == InRig)
	{
		return;
	}
	Cache.Reset();
	Live.Reset();
	RigArena.Reset();
	RigLayout = {};
	RigKey = {};
	RigSolverToSlot.Reset();
	RigAdditiveToSlot.Reset();
	bHasBasePose = false;
	BasePose = {};
	Rig = nullptr;
	bRigSuspended = false;
	bWarnedRigSuspended = false;
	TopPriority = MIN_int32;
	TopTime = 0.0f;
	CheckedGeneration = LightCamsValidationGeneration();

	if (!IsValid(InRig) || !InRig->IsRuntimeValid())
	{
		return;
	}
	Rig = InRig;
	if (!BuildRigLayout())
	{
		Rig = nullptr;
	}
}

bool FLightCamsRuntime::BuildRigLayout()
{
	RigArena.Reset();
	RigKey = {};
	FString Error;
	if (!RigLayout.BuildRig(Rig->Solvers, Rig->Additives, RigSolverToSlot, RigAdditiveToSlot, &Error)
		|| !RigArena.Initialize(RigLayout))
	{
		RigLayout = {};
		RigSolverToSlot.Reset();
		RigAdditiveToSlot.Reset();
		return false;
	}
	RigKey.Append(Rig->Solvers);
	RigKey.Append(Rig->Additives);
	ResetRigState();
	return true;
}

void FLightCamsRuntime::ResetRigState()
{
	LightCamsRuntimePrivate::ResetNodes(Rig->Solvers, RigSolverToSlot, RigArena);
	LightCamsRuntimePrivate::ResetNodes(Rig->Additives, RigAdditiveToSlot, RigArena);
}

bool FLightCamsRuntime::BuildModeLayout(FCache& Entry)
{
	Entry.Arena.Reset();
	Entry.Key = {};
	FString Error;
	if (!Entry.Layout.Build(Entry.Mode->Stages, &Error) || !Entry.Arena.Initialize(Entry.Layout))
	{
		Entry.Layout = {};
		return false;
	}
	Entry.Key.Append(Entry.Mode->Stages);
	return true;
}

bool FLightCamsRuntime::HasLayoutCountMismatch() const
{
	if (Rig && (RigSolverToSlot.Num() != Rig->Solvers.Num() || RigAdditiveToSlot.Num() != Rig->Additives.Num()))
	{
		return true;
	}
	return Cache.ContainsByPredicate([](const FCache& Entry)
	{
		return Entry.Mode && Entry.Layout.ConfigToSlot.Num() != Entry.Mode->Stages.Num();
	});
}

void FLightCamsRuntime::RefreshLayouts()
{
	// A mode that became invalid leaves the stack and the cache; the resolver picks what replaces it.
	for (int32 Index = Cache.Num() - 1; Index >= 0; --Index)
	{
		FCache& Entry = Cache[Index];
		bool bKeep = IsValid(Entry.Mode) && Entry.Mode->IsRuntimeValid();
		if (bKeep)
		{
			FLightCamsLayoutKey Key;
			Key.Append(Entry.Mode->Stages);
			if (!(Key == Entry.Key))
			{
				// Added, removed or retyped stages: the old state belongs to other stages, so it starts over.
				bKeep = BuildModeLayout(Entry);
				if (bKeep) { ResetModeState(Entry); }
			}
		}
		if (!bKeep)
		{
			UE_LOG(LogLightCams, Warning, TEXT("LightCams mode %s became invalid while in use; it leaves the stack."), *GetNameSafe(Entry.Mode));
			ULightCamsModeAsset* Dropped = Entry.Mode;
			Live.RemoveAll([Dropped](const FLightCamsLiveEntry& LiveEntry) { return LiveEntry.Mode == Dropped; });
			Cache.RemoveAt(Index, 1, EAllowShrinking::No);
		}
	}
	if (!Live.IsEmpty())
	{
		Live[0].SetWeight(1.0f);
	}
	if (!Rig)
	{
		return;
	}
	if (!Rig->IsRuntimeValid())
	{
		if (!bWarnedRigSuspended)
		{
			UE_LOG(LogLightCams, Warning, TEXT("LightCams rig %s became invalid while in use (%s); its solvers and additives are off until it is valid again."),
				*GetNameSafe(Rig), *Rig->ValidateRuntime().Reason);
			bWarnedRigSuspended = true;
		}
		bRigSuspended = true;
		return;
	}
	bWarnedRigSuspended = false;
	FLightCamsLayoutKey Key;
	Key.Append(Rig->Solvers);
	Key.Append(Rig->Additives);
	bRigSuspended = !(Key == RigKey) && !BuildRigLayout();
}

void FLightCamsRuntime::Reset()
{
	SetRig(nullptr);
	Resolver.ClearAll();
	ResetPitchLimits();
	Counters = {};
}

void FLightCamsRuntime::ResetPitchLimits()
{
	DesiredPitch = {};
	EffectivePitch = {};
	LastPitchFrame = 0;
	bPitchAdvanced = false;
}

bool FLightCamsRuntime::SendEvent(const FLightCamsEvent& Event)
{
	if (!IsRigUsable() || !Event.Type.IsValid() || !Event.IsFinite()) { return false; }
	bool bAccepted = false;
	auto Send = [&Event, &bAccepted](const FLightCamsNode& Node, void* State) { bAccepted |= Node.HandleEvent(State, Event); };
	LightCamsRuntimePrivate::ForEachNode(Rig->Solvers, RigSolverToSlot, RigArena, Send);
	LightCamsRuntimePrivate::ForEachNode(Rig->Additives, RigAdditiveToSlot, RigArena, Send);
	return bAccepted;
}

bool FLightCamsRuntime::AddViewKick(const FRotator& Kick)
{
	FLightCamsEvent Event;
	Event.Type = TAG_LightCams_Event_ViewKick;
	Event.Rotation = Kick;
	return SendEvent(Event);
}

bool FLightCamsRuntime::AddFovPunch(float Degrees)
{
	FLightCamsEvent Event;
	Event.Type = TAG_LightCams_Event_FovPunch;
	Event.Amount = Degrees;
	return SendEvent(Event);
}

bool FLightCamsRuntime::AddTrauma(float Amount)
{
	FLightCamsEvent Event;
	Event.Type = TAG_LightCams_Event_Trauma;
	Event.Amount = Amount;
	return SendEvent(Event);
}

float FLightCamsRuntime::GetLiveContribution(int32 Index) const
{
	if (!Live.IsValidIndex(Index))
	{
		return 0.0f;
	}
	float Contribution = Live[Index].Weight;
	for (int32 Above = Index + 1; Above < Live.Num(); ++Above)
	{
		Contribution *= 1.0f - Live[Above].Weight;
	}
	return Contribution;
}

float FLightCamsRuntime::GetModeWeight(const ULightCamsModeAsset* Mode) const
{
	float Weight = 0.0f;
	for (int32 Index = 0; Index < Live.Num(); ++Index)
	{
		Weight += Mode && Live[Index].Mode == Mode ? GetLiveContribution(Index) : 0.0f;
	}
	return Weight;
}

float FLightCamsRuntime::GetHoldRemaining() const
{
	const ULightCamsModeAsset* Top = GetTopMode();
	return Top ? FMath::Max(0.0f, Top->MinActiveTime - TopTime) : 0.0f;
}

namespace LightCamsPitchPrivate
{
	float MoveTowards(float Current, float Target, float MaxDelta)
	{
		return FMath::Abs(Target - Current) <= MaxDelta ? Target : Current + FMath::Sign(Target - Current) * MaxDelta;
	}
}

bool FLightCamsRuntime::AdvancePitchLimits(float DeltaTime, uint64 FrameCounter)
{
	if (!FMath::IsFinite(DeltaTime) || DeltaTime < 0.0f)
	{
		return false;
	}
	if (bPitchAdvanced && FrameCounter == LastPitchFrame)
	{
		return false;
	}
	const float Speed = IsRigUsable() ? Rig->PitchLimitBlendSpeed : 180.0f;
	if (!bPitchAdvanced || !(Speed > 0.0f))
	{
		EffectivePitch = DesiredPitch;
	}
	else
	{
		const float Step = Speed * DeltaTime;
		EffectivePitch.Min = LightCamsPitchPrivate::MoveTowards(EffectivePitch.Min, DesiredPitch.Min, Step);
		EffectivePitch.Max = LightCamsPitchPrivate::MoveTowards(EffectivePitch.Max, DesiredPitch.Max, Step);
	}
	bPitchAdvanced = true;
	LastPitchFrame = FrameCounter;
	return true;
}

FLightCamsRuntime::FCache* FLightCamsRuntime::FindOrCreate(ULightCamsModeAsset* Mode)
{
	if (!IsValid(Mode) || !Mode->IsRuntimeValid())
	{
		return nullptr;
	}
	if (FCache* Found = Cache.FindByPredicate([Mode](const FCache& Candidate) { return Candidate.Mode == Mode; }))
	{
		return Found;
	}

	FCache& Added = Cache.AddDefaulted_GetRef();
	Added.Mode = Mode;
	if (!BuildModeLayout(Added))
	{
		Cache.Pop(EAllowShrinking::No);
		return nullptr;
	}
	if (Cache.Num() > 8 && !bWarnedCacheGrowth)
	{
		UE_LOG(LogLightCams, Warning, TEXT("LightCams mode cache grew beyond its inline capacity."));
		bWarnedCacheGrowth = true;
	}
	return &Added;
}

void FLightCamsRuntime::SelectBlend(ULightCamsModeAsset* From, ULightCamsModeAsset* To, FLightCamsLiveEntry& Entry) const
{
	const FLightCamsTransition* Chosen = nullptr;
	if (IsRigUsable())
	{
		Chosen = Rig->Transitions.FindByPredicate([From, To](const FLightCamsTransition& T) { return T.From == From && T.To == To; });
		if (!Chosen)
		{
			Chosen = Rig->Transitions.FindByPredicate([To](const FLightCamsTransition& T) { return !T.From && T.To == To; });
		}
	}
	if (Chosen)
	{
		Entry.BlendTime = Chosen->BlendTime;
		Entry.Function = Chosen->BlendFunction;
		Entry.Exponent = Chosen->BlendExponent;
		Entry.Space = Chosen->BlendSpace;
	}
	else
	{
		Entry.BlendTime = To ? To->BlendIn : 0.0f;
		Entry.Function = To ? To->BlendFunction : ELightCamsBlendFunction::Linear;
		Entry.Exponent = To ? To->BlendExponent : 1.0f;
		Entry.Space = To ? To->BlendSpace : ELightCamsBlendSpace::Linear;
	}
}

void FLightCamsRuntime::ResetModeState(FCache& Entry)
{
	LightCamsRuntimePrivate::ResetNodes(Entry.Mode->Stages, Entry.Layout.ConfigToSlot, Entry.Arena);
}

void FLightCamsRuntime::HandOver(const FCache& Outgoing, FCache& Incoming)
{
	for (int32 IncomingIndex = 0; IncomingIndex < Incoming.Mode->Stages.Num(); ++IncomingIndex)
	{
		const FLightCamsStage& IncomingStage = Incoming.Mode->Stages[IncomingIndex].Get();
		if (!IncomingStage.SupportsHandOver() || Incoming.Layout.ConfigToSlot[IncomingIndex] == INDEX_NONE)
		{
			continue;
		}

		int32 Match = INDEX_NONE;
		bool bUnique = true;
		for (int32 OutgoingIndex = 0; OutgoingIndex < Outgoing.Mode->Stages.Num(); ++OutgoingIndex)
		{
			const FLightCamsStage& OutgoingStage = Outgoing.Mode->Stages[OutgoingIndex].Get();
			if (LightCamsRuntimePrivate::SameHandOverIdentity(IncomingStage, OutgoingStage)
				&& Outgoing.Layout.ConfigToSlot[OutgoingIndex] != INDEX_NONE)
			{
				if (Match != INDEX_NONE) { bUnique = false; break; }
				Match = OutgoingIndex;
			}
		}
		if (bUnique && Match != INDEX_NONE)
		{
			IncomingStage.HandOver(
				Incoming.Arena.Get(Incoming.Layout.ConfigToSlot[IncomingIndex]),
				Outgoing.Arena.Get(Outgoing.Layout.ConfigToSlot[Match]));
		}
	}
}

bool FLightCamsRuntime::Push(ULightCamsModeAsset* Mode)
{
	if (!Mode)
	{
		return false;
	}
	if (!Live.IsEmpty() && Live.Last().Mode == Mode)
	{
		return true;
	}

	const int32 Existing = Live.IndexOfByPredicate([Mode](const FLightCamsLiveEntry& Entry)
	{
		return Entry.Mode == Mode;
	});
	return Existing == INDEX_NONE ? PushFresh(Mode) : RePush(Existing);
}


bool FLightCamsRuntime::RePush(int32 Existing)
{
	float TotalContribution = Live[Existing].Weight;
	for (int32 Index = Existing + 1; Index < Live.Num(); ++Index)
	{
		TotalContribution *= 1.0f - Live[Index].Weight;
	}
	FLightCamsLiveEntry Entry = Live[Existing];
	Entry.SetWeight(TotalContribution);
	Live.RemoveAt(Existing, 1, EAllowShrinking::No);
	Live.Add(Entry);
	return true;
}

bool FLightCamsRuntime::PushFresh(ULightCamsModeAsset* Mode)
{
	ULightCamsModeAsset* OutgoingMode = GetTopMode();
	if (OutgoingMode && !FindOrCreate(OutgoingMode))
	{
		return false;
	}
	FCache* Incoming = FindOrCreate(Mode);
	if (!Incoming)
	{
		return false;
	}
	FCache* Outgoing = OutgoingMode
		? Cache.FindByPredicate([OutgoingMode](const FCache& Candidate) { return Candidate.Mode == OutgoingMode; })
		: nullptr;
	ResetModeState(*Incoming);
	if (Outgoing)
	{
		HandOver(*Outgoing, *Incoming);
	}

	FLightCamsLiveEntry& NewEntry = Live.AddDefaulted_GetRef();
	NewEntry.Mode = Mode;
	SelectBlend(OutgoingMode, Mode, NewEntry);
	NewEntry.SetWeight(Live.Num() == 1 || NewEntry.BlendTime <= 0.0f ? 1.0f : 0.0f);
	return true;
}

void FLightCamsRuntime::AdvanceStack(float DeltaTime)
{
	if (DeltaTime <= 0.0f)
	{
		Live[0].SetWeight(1.0f);
		return;
	}
	for (int32 Index = Live.Num() - 1; Index >= 0; --Index)
	{
		FLightCamsLiveEntry& Entry = Live[Index];
		Entry.SetAlpha(Entry.BlendTime > 0.0f ? Entry.Alpha + DeltaTime / Entry.BlendTime : 1.0f);
		if (Entry.Weight >= 1.0f)
		{
			if (Index > 0) { Live.RemoveAt(0, Index, EAllowShrinking::No); }
			break;
		}
	}
	Live[0].SetWeight(1.0f);
}

void FLightCamsRuntime::EvaluateMode(const FLightCamsContext& Context, FCache& Entry, FLightCamsPose& Pose)
{
	FLightCamsContext ModeContext = Context;
	ModeContext.PitchMin = EffectivePitch.Min;
	ModeContext.PitchMax = EffectivePitch.Max;
	LightCamsRuntimePrivate::ForEachNode(Entry.Mode->Stages, Entry.Layout.ConfigToSlot, Entry.Arena,
		[this, &ModeContext, &Pose](const FLightCamsStage& Stage, void* State)
		{
			Stage.Evaluate(ModeContext, State, Pose);
			++Counters.StageEvaluations;
			INC_DWORD_STAT(STAT_LightCams_Stages);
		});
}

bool FLightCamsRuntime::BlendStack(const FLightCamsContext& Context, FLightCamsPose& OutPose)
{
	bool bFirst = true;
	for (const FLightCamsLiveEntry& Entry : Live)
	{
		FCache* Cached = FindOrCreate(Entry.Mode);
		if (!Cached)
		{
			return false;
		}
		FLightCamsPose ModePose;
		EvaluateMode(Context, *Cached, ModePose);
		if (bFirst)
		{
			OutPose = ModePose;
		}
		else if (Entry.Space == ELightCamsBlendSpace::AimPoint)
		{
			OutPose = FLightCamsPose::BlendAimPoint(OutPose, ModePose, Entry.Weight, IsRigUsable() ? Rig->BlendAimDistance : 2000.0f);
		}
		else
		{
			OutPose = FLightCamsPose::Blend(OutPose, ModePose, Entry.Weight);
		}
		bFirst = false;
	}
	return true;
}

void FLightCamsRuntime::EvaluateSolvers(const FLightCamsContext& Context, FLightCamsPose& InOutPose)
{
	SCOPE_CYCLE_COUNTER(STAT_LightCams_Solve);
	TRACE_CPUPROFILER_EVENT_SCOPE(LightCams_Solve);
	if (!IsRigUsable()) { return; }
	LightCamsRuntimePrivate::ForEachNode(Rig->Solvers, RigSolverToSlot, RigArena,
		[this, &Context, &InOutPose](const FLightCamsSolver& Solver, void* State)
		{
			Solver.Solve(Context, State, InOutPose);
			++Counters.SolverEvaluations;
		});
}

void FLightCamsRuntime::EvaluateAdditives(const FLightCamsContext& Context, FLightCamsPose& InOutPose)
{
	if (!IsRigUsable()) { return; }
	LightCamsRuntimePrivate::ForEachNode(Rig->Additives, RigAdditiveToSlot, RigArena,
		[this, &Context, &InOutPose](const FLightCamsAdditive& Additive, void* State)
		{
			Additive.Apply(Context, State, InOutPose);
			++Counters.AdditiveEvaluations;
		});
}

bool FLightCamsRuntime::Evaluate(
	const FLightCamsContext& InContext,
	ULightCamsModeAsset* Fallback,
	FLightCamsPose& OutPose)
{
	SCOPE_CYCLE_COUNTER(STAT_LightCams_Evaluate);
	TRACE_CPUPROFILER_EVENT_SCOPE(LightCams_Evaluate);
	if (!InContext.IsFinite())
	{
		return false;
	}
	// An edited asset (Details during play, scripts) gets layouts that match it before anything indexes its state.
	const uint32 Generation = LightCamsValidationGeneration();
	if (Generation != CheckedGeneration || HasLayoutCountMismatch())
	{
		CheckedGeneration = Generation;
		RefreshLayouts();
	}
	// Every stage and solver reads one description of the target per evaluation.
	FLightCamsTargetInfo Described;
	FLightCamsContext Context = InContext;
	if (!Context.TargetInfo)
	{
		LightCamsTarget::Describe(Context.Target.Get(), Described);
		Context.TargetInfo = &Described;
	}
	int32 Priority = MIN_int32;
	ULightCamsModeAsset* Mode = Resolver.Resolve(Rig, Fallback, &Priority);
	ULightCamsModeAsset* Top = GetTopMode();
	if (Top && Mode != Top && Priority <= TopPriority && TopTime < Top->MinActiveTime && Top->IsRuntimeValid())
	{
		// MinActiveTime holds the top against everything but a request above the one that pushed it.
		Mode = Top;
		Priority = TopPriority;
	}
	if (!Push(Mode) || Live.IsEmpty())
	{
		return false;
	}
	if (Mode != Top)
	{
		TopTime = 0.0f;
	}
	TopPriority = Priority;
	if (Context.DeltaTime > 0.0f)
	{
		TopTime += Context.DeltaTime;
	}
	if (const ULightCamsModeAsset* Pushed = GetTopMode())
	{
		DesiredPitch = { Pushed->PitchMin, Pushed->PitchMax };
	}
	if (!bPitchAdvanced)
	{
		// No manager drives the limits, so the picture follows the resolved mode directly.
		EffectivePitch = DesiredPitch;
	}
	AdvanceStack(Context.DeltaTime);
	SET_DWORD_STAT(STAT_LightCams_Live, Live.Num());
	FLightCamsPose Result;
	if (!BlendStack(Context, Result))
	{
		return false;
	}
	// Solvers run on the blended pose; modes that opt out (a camera placed in the level) take that share back unsolved.
	float SolverWeight = 0.0f;
	for (int32 Index = 0; Index < Live.Num(); ++Index)
	{
		SolverWeight += Live[Index].Mode && Live[Index].Mode->bSolvers ? GetLiveContribution(Index) : 0.0f;
	}
	const FLightCamsPose Unsolved = Result;
	EvaluateSolvers(Context, Result);
	if (SolverWeight < 1.0f - UE_KINDA_SMALL_NUMBER)
	{
		Result = FLightCamsPose::Blend(Unsolved, Result, FMath::Clamp(SolverWeight, 0.0f, 1.0f));
	}
	if (!Result.IsFinite())
	{
		return false;
	}
	const FLightCamsPose CandidateBasePose = Result;
	EvaluateAdditives(Context, Result);
	if (!Result.IsFinite())
	{
		return false;
	}
	BasePose = CandidateBasePose;
	bHasBasePose = true;
	OutPose = Result;
	++Counters.Evaluations;
	return true;
}

bool FLightCamsRuntime::TryGetBasePose(FLightCamsPose& Out) const
{
	if (!bHasBasePose)
	{
		return false;
	}
	Out = BasePose;
	return true;
}

ULightCamsModeAsset* FLightCamsRuntime::GetTopMode() const
{
	return Live.IsEmpty() ? nullptr : Live.Last().Mode.Get();
}

void FLightCamsRuntime::GetMemoryProbe(FLightCamsMemoryProbe& Out) const
{
	Out = {};
	for (const FCache& Entry : Cache)
	{
		Out.ModeArenaBytes += Entry.Arena.GetBytes();
	}
	Out.RigArenaBytes = RigArena.GetBytes();
	Out.CachedModeNum = Cache.Num();
	Out.CachedModeCapacity = Cache.Max();
	Out.LiveNum = Live.Num();
	Out.LiveCapacity = Live.Max();
	Out.RequestNum = Resolver.Num();
	Out.RequestCapacity = Resolver.Capacity();
}

void FLightCamsRuntime::AddReferencedObjects(FReferenceCollector& Collector, const UObject* Owner)
{
	Collector.AddReferencedObject(Rig);
	Resolver.AddReferencedObjects(Collector);
	for (FCache& Entry : Cache)
	{
		Collector.AddReferencedObject(Entry.Mode);
		Entry.Arena.AddReferencedObjects(Collector, Owner);
	}
	for (FLightCamsLiveEntry& Entry : Live)
	{
		Collector.AddReferencedObject(Entry.Mode);
	}
	RigArena.AddReferencedObjects(Collector, Owner);
}
