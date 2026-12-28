// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "LightCamsRuntime.h"

#include "LightCamsLog.h"
#include "LightCamsDiagnostics.h"
#include "LightCamsRuntimePrivate.h"
#include "LightCamsStages.h"
#include "LightCamsTypes.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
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

void FLightCamsNode::Reset(void* State) const
{
	if (UScriptStruct* Type = State ? GetStateType() : nullptr)
	{
		Type->ClearScriptStruct(State);
	}
}

namespace LightCamsRuntimePrivate
{
	/** Everything a stage may read from the target description is a finite number. */
	bool IsFinite(const FLightCamsTargetInfo& Info)
	{
		return !Info.Location.ContainsNaN() && !Info.Rotation.ContainsNaN() && !Info.Velocity.ContainsNaN() && !Info.EyePivot.ContainsNaN()
			&& FMath::IsFinite(Info.EyeHeight) && FMath::IsFinite(Info.CrouchOffset) && FMath::IsFinite(Info.CollisionHalfHeight);
	}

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

	/**
	 * Fn(Node, State) for every config in order; State is null for a stateless one. Stops at the shorter array. A config
	 * that no longer matches its slot (emptied or retyped without MarkModified, before the next layout check) is skipped:
	 * its node never sees another type's memory.
	 */
	template <typename T, typename F>
	void ForEachNode(const TArray<TInstancedStruct<T>>& Configs, const TArray<int32>& ToSlot, const FLightCamsStateArena& Arena, F&& Fn)
	{
		const int32 Num = FMath::Min(Configs.Num(), ToSlot.Num());
		for (int32 Index = 0; Index < Num; ++Index)
		{
			const TInstancedStruct<T>& Config = Configs[Index];
			if (!Config.IsValid())
			{
				continue;
			}
			const T& Node = Config.Get();
			const int32 Slot = ToSlot[Index];
			if (Slot == INDEX_NONE)
			{
				if (!Node.GetStateType()) { Fn(Node, nullptr); }
			}
			else if (Arena.GetType(Slot) == Node.GetStateType())
			{
				Fn(Node, Arena.Get(Slot));
			}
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
	// The layout is a public struct: check every slot against its real type (size, alignment) and its neighbours, as
	// FLightCamsStateLayout::Build lays them out (ascending, no overlap), before constructing anything in the block.
	int32 PreviousEnd = 0;
	for (const FLightCamsStateSlot& Slot : InLayout.Slots)
	{
		if (!Slot.Type || Slot.Size <= 0 || Slot.Offset < 0
			|| Slot.Offset > InLayout.TotalBytes || Slot.Size > InLayout.TotalBytes - Slot.Offset)
		{
			return false;
		}
		const int32 TypeAlignment = Slot.Type->GetMinAlignment();
		if (Slot.Size < Slot.Type->GetStructureSize() || TypeAlignment <= 0 || TypeAlignment > InLayout.Alignment
			|| Slot.Offset % TypeAlignment != 0 || Slot.Offset < PreviousEnd)
		{
			return false;
		}
		PreviousEnd = Slot.Offset + Slot.Size;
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

bool FLightCamsResolver::Request(UObject* Requester, ULightCamsModeAsset* Mode, int32 Priority, const USceneComponent* Anchor)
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
	Row->Anchor = Anchor;
	Row->bAnchored = Anchor != nullptr;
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

FLightCamsResolver::FRow* FLightCamsResolver::FindWinner(const ULightCamsRigAsset* Rig)
{
	Prune();
	FRow* Best = nullptr;
	for (FRow& Row : Rows)
	{
		if (IsValid(Row.Mode) && Row.Mode->IsRuntimeValid() && (!IsValid(Rig) || Rig->HasMode(Row.Mode))
			&& (!Best || Row.Priority > Best->Priority
				|| (Row.Priority == Best->Priority && Row.Serial > Best->Serial)))
		{
			Best = &Row;
		}
	}
	return Best;
}

FLightCamsResolved FLightCamsResolver::ResolveRequest(ULightCamsRigAsset* Rig, ULightCamsModeAsset* Fallback)
{
	FLightCamsResolved Result;
	if (const FRow* Best = FindWinner(Rig))
	{
		Result.Mode = Best->Mode;
		Result.Priority = Best->Priority;
		Result.Anchor = Best->Anchor;
		Result.bAnchored = Best->bAnchored;
	}
	// The default mode, not the whole rig: a rig half-way through an edit (an empty solver just added) keeps its picture.
	else if (IsValid(Rig) && IsValid(Rig->DefaultMode) && Rig->DefaultMode->IsRuntimeValid())
	{
		Result.Mode = Rig->DefaultMode;
	}
	else if (IsValid(Fallback) && Fallback->IsRuntimeValid())
	{
		Result.Mode = Fallback;
	}
	return Result;
}

ULightCamsModeAsset* FLightCamsResolver::Resolve(ULightCamsRigAsset* Rig, ULightCamsModeAsset* Fallback, int32* OutPriority)
{
	const FLightCamsResolved Resolved = ResolveRequest(Rig, Fallback);
	if (OutPriority)
	{
		*OutPriority = Resolved.Priority;
	}
	return Resolved.Mode;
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
		Out.Add({ Row->Requester, Row->Mode, Row->Priority, Row->Anchor });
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
	States.Reset();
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
	bResetPending = false;
	bHasLastTarget = false;
	Decay = {};
	Decay.Serial = PushSerial;

	if (!IsValid(InRig) || !InRig->IsRuntimeValid())
	{
		return;
	}
	Rig = InRig;
	if (!BuildRigLayout())
	{
		Rig = nullptr;
	}
	CheckedEpoch = ComputeEpoch();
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

bool FLightCamsRuntime::BuildModeLayout(FModeState& Entry)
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

namespace LightCamsRuntimePrivate
{
	/** True while Configs still have the config and state types Key was built from, read from Key.Types[Cursor] on. */
	template <typename T>
	bool MatchesKey(const TArray<TInstancedStruct<T>>& Configs, const FLightCamsLayoutKey& Key, int32& Cursor)
	{
		for (const TInstancedStruct<T>& Config : Configs)
		{
			if (!Key.Types.IsValidIndex(Cursor + 1) || Key.Types[Cursor] != Config.GetScriptStruct()
				|| Key.Types[Cursor + 1] != (Config.IsValid() ? Config.Get().GetStateType() : nullptr))
			{
				return false;
			}
			Cursor += 2;
		}
		return true;
	}
}

bool FLightCamsRuntime::HasLayoutMismatch() const
{
	if (Rig)
	{
		int32 Cursor = 0;
		if (!LightCamsRuntimePrivate::MatchesKey(Rig->Solvers, RigKey, Cursor) || !LightCamsRuntimePrivate::MatchesKey(Rig->Additives, RigKey, Cursor)
			|| Cursor != RigKey.Types.Num())
		{
			return true;
		}
	}
	return States.ContainsByPredicate([](const FModeState& Entry)
	{
		int32 Cursor = 0;
		return Entry.Mode && (!LightCamsRuntimePrivate::MatchesKey(Entry.Mode->Stages, Entry.Key, Cursor) || Cursor != Entry.Key.Types.Num());
	});
}
void FLightCamsRuntime::RefreshLayouts()
{
	// A mode that became invalid leaves the stack and its state goes; the resolver picks what replaces it.
	for (int32 Index = States.Num() - 1; Index >= 0; --Index)
	{
		FModeState& Entry = States[Index];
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
			States.RemoveAt(Index, 1, EAllowShrinking::No);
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

void FLightCamsRuntime::EnsureLayoutsCurrent()
{
	// An edited asset (Details during play, scripts) gets layouts that match it before anything indexes its state.
	// One asset's edit (MarkModified, an editor change, a load) moves only its own revision: runtimes that do not run it
	// never notice. The count check catches an edit nobody announced.
	const uint64 Epoch = ComputeEpoch();
	if (Epoch != CheckedEpoch || HasLayoutMismatch())
	{
		RefreshLayouts();
		++Counters.LayoutRefreshes;
		CheckedEpoch = ComputeEpoch();
	}
}

uint64 FLightCamsRuntime::ComputeEpoch() const
{
	uint64 Epoch = 14695981039346656037ull;
	auto Mix = [&Epoch](uint64 Value) { Epoch = (Epoch ^ Value) * 1099511628211ull; };
	Mix(LightCamsValidationGeneration());
	Mix(Rig ? Rig->GetDependencyKey() : 0u);
	for (const FModeState& Entry : States)
	{
		Mix(static_cast<uint64>(reinterpret_cast<UPTRINT>(Entry.Mode.Get())));
		Mix(Entry.Mode ? Entry.Mode->GetRevision() : 0u);
	}
	return Epoch;
}

bool FLightCamsRuntime::SendEvent(const FLightCamsEvent& Event)
{
	if (!Event.Type.IsValid() || !Event.IsFinite()) { return false; }
	// Gameplay sends events from its own tick, often before this frame's evaluation: the rig may have been edited since.
	EnsureLayoutsCurrent();
	if (!IsRigUsable()) { return false; }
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

FLightCamsRuntime::FModeState* FLightCamsRuntime::FindOrAddState(ULightCamsModeAsset* Mode)
{
	if (!IsValid(Mode) || !Mode->IsRuntimeValid())
	{
		return nullptr;
	}
	if (FModeState* Found = States.FindByPredicate([Mode](const FModeState& Candidate) { return Candidate.Mode == Mode; }))
	{
		return Found;
	}

	FModeState& Added = States.AddDefaulted_GetRef();
	Added.Mode = Mode;
	if (!BuildModeLayout(Added))
	{
		States.Pop(EAllowShrinking::No);
		return nullptr;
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

void FLightCamsRuntime::ResetModeState(FModeState& Entry)
{
	LightCamsRuntimePrivate::ResetNodes(Entry.Mode->Stages, Entry.Layout.ConfigToSlot, Entry.Arena);
}

void FLightCamsRuntime::HandOver(const FModeState& Outgoing, FModeState& Incoming)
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
	// Every live mode keeps its contribution (weight times what the modes above it leave), not only the promoted one:
	// the reorder alone must not move the pose. Contributions are taken in the old order...
	TArray<float, TInlineAllocator<8>> Contribution;
	Contribution.SetNumUninitialized(Live.Num());
	float Above = 1.0f;
	for (int32 Index = Live.Num() - 1; Index >= 0; --Index)
	{
		Contribution[Index] = Live[Index].Weight * Above;
		Above *= 1.0f - Live[Index].Weight;
	}
	const float Promoted = Contribution[Existing];
	FLightCamsLiveEntry Entry = Live[Existing];
	Live.RemoveAt(Existing, 1, EAllowShrinking::No);
	Contribution.RemoveAt(Existing, 1, EAllowShrinking::No);
	Live.Add(Entry);
	++PushSerial;
	Contribution.Add(Promoted);
	// ...and the weights rebuilt from the top in the new one. Under a top that leaves nothing, the weights stay.
	float Left = 1.0f;
	for (int32 Index = Live.Num() - 1; Index >= 0 && Left > UE_KINDA_SMALL_NUMBER; --Index)
	{
		const float Weight = FMath::Clamp(Contribution[Index] / Left, 0.0f, 1.0f);
		Live[Index].SetWeight(Weight);
		Left *= 1.0f - Weight;
	}
	return true;
}

bool FLightCamsRuntime::PushFresh(ULightCamsModeAsset* Mode)
{
	ULightCamsModeAsset* OutgoingMode = GetTopMode();
	if (OutgoingMode && !FindOrAddState(OutgoingMode))
	{
		return false;
	}
	FModeState* Incoming = FindOrAddState(Mode);
	if (!Incoming)
	{
		return false;
	}
	FModeState* Outgoing = OutgoingMode
		? States.FindByPredicate([OutgoingMode](const FModeState& Candidate) { return Candidate.Mode == OutgoingMode; })
		: nullptr;
	ResetModeState(*Incoming);
	if (Outgoing)
	{
		HandOver(*Outgoing, *Incoming);
	}

	FLightCamsLiveEntry& NewEntry = Live.AddDefaulted_GetRef();
	++PushSerial;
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

void FLightCamsRuntime::EvaluateMode(const FLightCamsContext& Context, const FLightCamsLiveEntry& LiveEntry, FModeState& Entry, FLightCamsPose& Pose)
{
	FLightCamsContext ModeContext = Context;
	ModeContext.PitchMin = EffectivePitch.Min;
	ModeContext.PitchMax = EffectivePitch.Max;
	if (LiveEntry.bAnchored)
	{
		// The request's own camera point, for as long as this mode is live; a destroyed one reads as none.
		ModeContext.Anchor = LiveEntry.Anchor;
	}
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
	if (IsRigUsable() && Rig->BlendModel == ELightCamsBlendModel::OffsetDecay)
	{
		return BlendByOffsetDecay(Context, OutPose);
	}
	bool bFirst = true;
	for (const FLightCamsLiveEntry& Entry : Live)
	{
		FModeState* Cached = FindOrAddState(Entry.Mode);
		if (!Cached)
		{
			return false;
		}
		FLightCamsPose ModePose;
		EvaluateMode(Context, Entry, *Cached, ModePose);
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
	const float Weight = FMath::Clamp(Context.SolverWeight, 0.0f, 1.0f);
	LightCamsRuntimePrivate::ForEachNode(Rig->Solvers, RigSolverToSlot, RigArena,
		[this, &Context, &InOutPose, Weight](const FLightCamsSolver& Solver, void* State)
		{
			if (Weight >= 1.0f || Solver.AppliesSolverWeight())
			{
				Solver.Solve(Context, State, InOutPose);
			}
			else
			{
				const FLightCamsPose Unsolved = InOutPose;
				Solver.Solve(Context, State, InOutPose);
				InOutPose = FLightCamsPose::Blend(Unsolved, InOutPose, Weight);
			}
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
	// One step: the context and the target (PrepareStep), the mode on top (SelectTop), the blended stack (BlendModes),
	// the solvers on it (Solve), then the additives over the base pose (Present).
	FLightCamsTargetInfo Described;
	FLightCamsContext Context = InContext;
	if (!PrepareStep(Context, Described) || !SelectTop(Context, Fallback))
	{
		return false;
	}
	FLightCamsPose Result;
	if (!BlendModes(Context, Result))
	{
		return false;
	}
	Solve(Context, Result);
	return Present(Context, Result, OutPose);
}

bool FLightCamsRuntime::PrepareStep(FLightCamsContext& Context, FLightCamsTargetInfo& Described)
{
	if (!Context.IsFinite())
	{
		return false;
	}
	EnsureLayoutsCurrent();
	// Every stage and solver reads one description of the target per evaluation.
	if (!Context.TargetInfo)
	{
		LightCamsTarget::Describe(Context.Target.Get(), Described, TargetLookup);
		Context.TargetInfo = &Described;
	}
	// A target in a non-finite place (a physics explosion, a broken provider) would poison every stateful stage: skip it.
	if (!LightCamsRuntimePrivate::IsFinite(*Context.TargetInfo))
	{
		if (!bWarnedNonFiniteTarget)
		{
			bWarnedNonFiniteTarget = true;
			UE_LOG(LogLightCams, Warning, TEXT("LightCams: target %s describes a non-finite place; the camera holds its last view until it is finite again (warned once)."),
				*GetNameSafe(Context.Target.Get()));
		}
		return false;
	}
	// A target that jumped farther than a frame's travel has teleported: start over at the new place. Its own speed over
	// this step is allowed on top, so a fast vehicle through a hitch (a long frame) is not taken for a teleport.
	const float TeleportDistance = Rig ? Rig->TeleportDistance : 0.0f;
	if (bHasLastTarget && TeleportDistance > 0.0f)
	{
		const double Travel = Context.TargetInfo->Velocity.Size() * FMath::Max(static_cast<double>(Context.DeltaTime), 0.0) * TeleportSpeedSlack;
		if (FVector::DistSquared(Context.TargetInfo->Location, LastTargetLocation) > FMath::Square(TeleportDistance + Travel))
		{
			bResetPending = true;
		}
	}
	LastTargetLocation = Context.TargetInfo->Location;
	bHasLastTarget = true;
	return true;
}

bool FLightCamsRuntime::SelectTop(const FLightCamsContext& Context, ULightCamsModeAsset* Fallback)
{
	const FLightCamsResolved Resolved = Resolver.ResolveRequest(Rig, Fallback);
	ULightCamsModeAsset* Mode = Resolved.Mode;
	int32 Priority = Resolved.Priority;
	ULightCamsModeAsset* Top = GetTopMode();
	bool bHeld = false;
	if (Top && Mode != Top && Priority <= TopPriority && TopTime < Top->MinActiveTime && Top->IsRuntimeValid())
	{
		// MinActiveTime holds the top against everything but a request above the one that pushed it.
		Mode = Top;
		Priority = TopPriority;
		bHeld = true;
	}
	if (!Push(Mode) || Live.IsEmpty())
	{
		return false;
	}
	if (!bHeld)
	{
		// The winning request's anchor goes with its mode; a held mode keeps the one it was pushed with.
		Live.Last().Anchor = Resolved.Anchor;
		Live.Last().bAnchored = Resolved.bAnchored;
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
	return true;
}

bool FLightCamsRuntime::BlendModes(const FLightCamsContext& Context, FLightCamsPose& OutPose)
{
	if (bResetPending)
	{
		ApplyReset();
	}
	AdvanceStack(Context.DeltaTime);
	SET_DWORD_STAT(STAT_LightCams_Live, Live.Num());
	return BlendStack(Context, OutPose);
}

void FLightCamsRuntime::Solve(const FLightCamsContext& Context, FLightCamsPose& InOutPose)
{
	// Solvers run on the blended pose with the share of the modes that want them (a camera placed in the level opts out):
	// the collision solver keeps its hard main ray whole and mixes only its soft part, so a blend never enters a wall.
	float SolverWeight = 0.0f;
	for (int32 Index = 0; Index < Live.Num(); ++Index)
	{
		SolverWeight += Live[Index].Mode && Live[Index].Mode->bSolvers ? GetLiveContribution(Index) : 0.0f;
	}
	// Any positive share keeps the solvers (the contract's hard main ray): a tolerance dropped it in the last frames of
	// a blend to a level camera behind a wall, where the remaining share is tiny but real.
	if (SolverWeight <= 0.0f)
	{
		// Nothing shown wants them: no sweeps, and no state built on a pose that is not theirs.
		bSolversIdle = true;
		return;
	}
	if (bSolversIdle && IsRigUsable())
	{
		// Coming back (out of a level camera): the solvers start over from this pose, not from where they stopped.
		LightCamsRuntimePrivate::ResetNodes(Rig->Solvers, RigSolverToSlot, RigArena);
	}
	bSolversIdle = false;
	FLightCamsContext SolverContext = Context;
	SolverContext.SolverWeight = FMath::Min(SolverWeight, 1.0f);
	EvaluateSolvers(SolverContext, InOutPose);
}

bool FLightCamsRuntime::Present(const FLightCamsContext& Context, FLightCamsPose& Result, FLightCamsPose& OutPose)
{
	if (!Result.IsFinite())
	{
		return RejectNonFinite();
	}
	const FLightCamsPose CandidateBasePose = Result;
	EvaluateAdditives(Context, Result);
	if (!Result.IsFinite())
	{
		return RejectNonFinite();
	}
	// Kicks and shakes add after the pitch clamp: they may not tip the view over the pole (a pose already beyond, such
	// as a straight-down top view, keeps its own pitch as the bound).
	const double PoleLimit = FMath::Max(89.9, FMath::Abs(FRotator::NormalizeAxis(CandidateBasePose.Rotation.Pitch)));
	Result.Rotation.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Result.Rotation.Pitch), -PoleLimit, PoleLimit);
	BasePose = CandidateBasePose;
	bHasBasePose = true;
	OutPose = Result;
	++Counters.Evaluations;
	return true;
}

bool FLightCamsRuntime::RejectNonFinite()
{
	// A stage, solver or additive produced NaN or infinity: whatever state carried it restarts next step instead of
	// keeping the camera frozen forever.
	bResetPending = true;
	if (!bWarnedNonFinitePose)
	{
		bWarnedNonFinitePose = true;
		UE_LOG(LogLightCams, Warning, TEXT("LightCams: rig %s produced a non-finite pose (mode %s); its state restarts on the next frame (warned once)."),
			*GetNameSafe(Rig), *GetNameSafe(GetTopMode()));
	}
	return false;
}
void FLightCamsRuntime::ApplyReset()
{
	bResetPending = false;
	// A cut shows the new place at once: no gap is eased out from what was shown before it.
	Decay.bHasShown = false;
	Decay.Progress = 1.0f;
	Decay.Serial = PushSerial;
	// The blend stack collapses onto the mode now on top: a cut does not finish a blend that started before it.
	if (Live.Num() > 1)
	{
		Live.RemoveAt(0, Live.Num() - 1, EAllowShrinking::No);
	}
	if (!Live.IsEmpty())
	{
		Live[0].SetWeight(1.0f);
	}
	for (FModeState& Entry : States)
	{
		if (Entry.Mode && Entry.Layout.ConfigToSlot.Num() == Entry.Mode->Stages.Num())
		{
			ResetModeState(Entry);
		}
	}
	if (IsRigUsable())
	{
		ResetRigState();
	}
	EffectivePitch = DesiredPitch;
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

bool FLightCamsRuntime::TryGetTopAnchor(const USceneComponent*& OutAnchor) const
{
	if (Live.IsEmpty() || !Live.Last().bAnchored)
	{
		return false;
	}
	OutAnchor = Live.Last().Anchor.Get();
	return true;
}

void FLightCamsRuntime::GetMemoryProbe(FLightCamsMemoryProbe& Out) const
{
	Out = {};
	for (const FModeState& Entry : States)
	{
		Out.ModeArenaBytes += Entry.Arena.GetBytes();
	}
	Out.RigArenaBytes = RigArena.GetBytes();
	Out.CachedModeNum = States.Num();
	Out.CachedModeCapacity = States.Max();
	Out.LiveNum = Live.Num();
	Out.LiveCapacity = Live.Max();
	Out.RequestNum = Resolver.Num();
	Out.RequestCapacity = Resolver.Capacity();
}

void FLightCamsRuntime::AddReferencedObjects(FReferenceCollector& Collector, const UObject* Owner)
{
	Collector.AddReferencedObject(Rig);
	Collector.AddReferencedObject(Decay.LastTop);
	Resolver.AddReferencedObjects(Collector);
	for (FModeState& Entry : States)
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
