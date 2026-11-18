// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "HAL/MemoryBase.h"
#include "HAL/PlatformTLS.h"

/**
 * Counts the heap allocations (and reallocations) the creating thread makes while it lives: the global allocator
 * (UE::Private::GMalloc, what FMemory calls) is wrapped, every call goes on to the allocator underneath, and the
 * wrapper is taken out again on destruction. Other threads' calls are passed through uncounted. For "a warmed evaluation never allocates" checks; keep its scope tight.
 */
class FLightCamsAllocCounter final : public FMalloc
{
public:
	FLightCamsAllocCounter()
		: Inner(UE::Private::GMalloc)
		, Thread(FPlatformTLS::GetCurrentThreadId())
	{
		UE::Private::GMalloc = this;
	}

	virtual ~FLightCamsAllocCounter() override
	{
		UE::Private::GMalloc = Inner;
	}

	int64 GetCount() const { return Count; }

	virtual void* Malloc(SIZE_T Size, uint32 Alignment) override { Note(); return Inner->Malloc(Size, Alignment); }
	virtual void* TryMalloc(SIZE_T Size, uint32 Alignment) override { Note(); return Inner->TryMalloc(Size, Alignment); }
	virtual void* Realloc(void* Original, SIZE_T Size, uint32 Alignment) override { Note(); return Inner->Realloc(Original, Size, Alignment); }
	virtual void* TryRealloc(void* Original, SIZE_T Size, uint32 Alignment) override { Note(); return Inner->TryRealloc(Original, Size, Alignment); }
	virtual void* MallocZeroed(SIZE_T Size, uint32 Alignment) override { Note(); return Inner->MallocZeroed(Size, Alignment); }
	virtual void* TryMallocZeroed(SIZE_T Size, uint32 Alignment) override { Note(); return Inner->TryMallocZeroed(Size, Alignment); }
	virtual void Free(void* Original) override { Inner->Free(Original); }
	virtual SIZE_T QuantizeSize(SIZE_T Size, uint32 Alignment) override { return Inner->QuantizeSize(Size, Alignment); }
	virtual bool GetAllocationSize(void* Original, SIZE_T& SizeOut) override { return Inner->GetAllocationSize(Original, SizeOut); }
	virtual void Trim(bool bTrimThreadCaches) override { Inner->Trim(bTrimThreadCaches); }
	virtual void SetupTLSCachesOnCurrentThread() override { Inner->SetupTLSCachesOnCurrentThread(); }
	virtual void MarkTLSCachesAsUsedOnCurrentThread() override { Inner->MarkTLSCachesAsUsedOnCurrentThread(); }
	virtual void MarkTLSCachesAsUnusedOnCurrentThread() override { Inner->MarkTLSCachesAsUnusedOnCurrentThread(); }
	virtual void ClearAndDisableTLSCachesOnCurrentThread() override { Inner->ClearAndDisableTLSCachesOnCurrentThread(); }
	virtual bool IsInternallyThreadSafe() const override { return Inner->IsInternallyThreadSafe(); }
	virtual bool ValidateHeap() override { return Inner->ValidateHeap(); }
	virtual const TCHAR* GetDescriptiveName() override { return Inner->GetDescriptiveName(); }

private:
	void Note()
	{
		if (FPlatformTLS::GetCurrentThreadId() == Thread) { ++Count; }
	}

	FMalloc* Inner;
	uint32 Thread;
	int64 Count = 0;
};