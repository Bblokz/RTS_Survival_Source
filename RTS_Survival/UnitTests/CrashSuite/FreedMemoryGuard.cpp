// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FreedMemoryGuard.h"

#if RTS_WITH_CRASH_SUITE

#include "HAL/MemoryBase.h"
#include "HAL/UnrealMemory.h"
#include "UObject/UObjectGlobals.h"

namespace RTSCrashSuite
{
	namespace
	{
		// As an address it is never mapped and as an object index it is negative, so every use of it faults.
		// Two bits would hide stale pointers instead, and must be clear (0xDD, the usual choice, sets both):
		// bit 6, because IsValid(Object) only looks at RF_MirroredGarbage and would call a freed object "not valid";
		// bit 0, because an editor build takes a TObjectPtr with it for one that was never loaded, and reads it as null.
		constexpr uint8 FreedPattern = 0x94;
		static_assert((static_cast<uint32>(FreedPattern) * 0x01010101u & RF_MirroredGarbage) == 0u);
		static_assert((FreedPattern & 1) == 0);
		// Only the start of very large blocks (render and mesh buffers) is filled; objects are far smaller.
		constexpr SIZE_T MaxFilledBytes = 64 * 1024;
		constexpr int32 MaxHeldBlocks = 512 * 1024;
		constexpr SIZE_T MaxHeldBytes = 512ull * 1024 * 1024;

		/** Passes everything on to the engine's allocator; only Free does something extra. */
		class FFillOnFreeMalloc final : public FMalloc
		{
		public:
			explicit FFillOnFreeMalloc(FMalloc* InUsedMalloc)
				: M_UsedMalloc(InUsedMalloc)
			{
				// Allocated once, before the guard is active: the ring itself must never allocate inside Free.
				M_HeldBlocks = static_cast<FHeldBlock*>(M_UsedMalloc->Malloc(sizeof(FHeldBlock) * MaxHeldBlocks, 0));
			}

			virtual void Free(void* Original) override
			{
				if (Original == nullptr)
				{
					return;
				}
				SIZE_T Size = 0;
				if (not M_UsedMalloc->GetAllocationSize(Original, Size) || Size == 0)
				{
					M_UsedMalloc->Free(Original);
					return;
				}
				FMemory::Memset(Original, FreedPattern, FMath::Min(Size, MaxFilledBytes));
				if (bM_IsCollecting.load(std::memory_order_relaxed) && Size <= MaxFilledBytes)
				{
					Hold(Original, Size);
					return;
				}
				M_UsedMalloc->Free(Original);
			}

			void SetIsCollecting(const bool bIsCollecting) { bM_IsCollecting.store(bIsCollecting); }
			FMalloc* GetUsedMalloc() const { return M_UsedMalloc; }

			virtual void* Malloc(SIZE_T Count, uint32 Alignment) override { return M_UsedMalloc->Malloc(Count, Alignment); }
			virtual void* TryMalloc(SIZE_T Count, uint32 Alignment) override { return M_UsedMalloc->TryMalloc(Count, Alignment); }
			virtual void* Realloc(void* Original, SIZE_T Count, uint32 Alignment) override
			{
				return M_UsedMalloc->Realloc(Original, Count, Alignment);
			}
			virtual void* TryRealloc(void* Original, SIZE_T Count, uint32 Alignment) override
			{
				return M_UsedMalloc->TryRealloc(Original, Count, Alignment);
			}
			virtual void* MallocZeroed(SIZE_T Count, uint32 Alignment) override
			{
				return M_UsedMalloc->MallocZeroed(Count, Alignment);
			}
			virtual void* TryMallocZeroed(SIZE_T Count, uint32 Alignment) override
			{
				return M_UsedMalloc->TryMallocZeroed(Count, Alignment);
			}
			virtual SIZE_T QuantizeSize(SIZE_T Count, uint32 Alignment) override
			{
				return M_UsedMalloc->QuantizeSize(Count, Alignment);
			}
			virtual bool GetAllocationSize(void* Original, SIZE_T& SizeOut) override
			{
				return M_UsedMalloc->GetAllocationSize(Original, SizeOut);
			}
			virtual void Trim(bool bTrimThreadCaches) override { M_UsedMalloc->Trim(bTrimThreadCaches); }
			virtual void SetupTLSCachesOnCurrentThread() override { M_UsedMalloc->SetupTLSCachesOnCurrentThread(); }
			virtual void MarkTLSCachesAsUsedOnCurrentThread() override { M_UsedMalloc->MarkTLSCachesAsUsedOnCurrentThread(); }
			virtual void MarkTLSCachesAsUnusedOnCurrentThread() override
			{
				M_UsedMalloc->MarkTLSCachesAsUnusedOnCurrentThread();
			}
			virtual void ClearAndDisableTLSCachesOnCurrentThread() override
			{
				M_UsedMalloc->ClearAndDisableTLSCachesOnCurrentThread();
			}
			virtual void UpdateStats() override { M_UsedMalloc->UpdateStats(); }
			virtual void GetAllocatorStats(FGenericMemoryStats& OutStats) override { M_UsedMalloc->GetAllocatorStats(OutStats); }
			virtual void DumpAllocatorStats(FOutputDevice& Ar) override { M_UsedMalloc->DumpAllocatorStats(Ar); }
			virtual bool IsInternallyThreadSafe() const override { return M_UsedMalloc->IsInternallyThreadSafe(); }
			virtual bool ValidateHeap() override { return M_UsedMalloc->ValidateHeap(); }
			virtual const TCHAR* GetDescriptiveName() override { return M_UsedMalloc->GetDescriptiveName(); }
			virtual uint64 GetFreeCachedMemorySize() const override { return M_UsedMalloc->GetFreeCachedMemorySize(); }

		private:
			struct FHeldBlock
			{
				void* Memory;
				SIZE_T Size;
			};

			void Hold(void* Memory, const SIZE_T Size)
			{
				// Objects can also be destroyed on the purge thread.
				FScopeLock Lock(&M_HeldLock);
				while (M_HeldCount > 0 && (M_HeldCount == MaxHeldBlocks || M_HeldBytes + Size > MaxHeldBytes))
				{
					const FHeldBlock& Oldest = M_HeldBlocks[M_OldestHeld];
					M_HeldBytes -= Oldest.Size;
					M_UsedMalloc->Free(Oldest.Memory);
					M_OldestHeld = (M_OldestHeld + 1) % MaxHeldBlocks;
					--M_HeldCount;
				}
				M_HeldBlocks[(M_OldestHeld + M_HeldCount) % MaxHeldBlocks] = {Memory, Size};
				++M_HeldCount;
				M_HeldBytes += Size;
			}

			FMalloc* M_UsedMalloc = nullptr;
			// Ring of blocks freed by garbage collections, oldest first.
			FHeldBlock* M_HeldBlocks = nullptr;
			FCriticalSection M_HeldLock;
			std::atomic<bool> bM_IsCollecting{false};
			SIZE_T M_HeldBytes = 0;
			int32 M_OldestHeld = 0;
			int32 M_HeldCount = 0;
		};

		FFillOnFreeMalloc* GGuard = nullptr;
	}

	void FFreedMemoryGuard::Install()
	{
		if (GGuard != nullptr)
		{
			return;
		}
		GGuard = new FFillOnFreeMalloc(GMalloc);
		GMalloc = GGuard;
	}

	void FFreedMemoryGuard::Uninstall()
	{
		if (GGuard == nullptr || GMalloc != GGuard)
		{
			return;
		}
		// The guard is leaked on purpose: another thread can still be inside it. Held blocks are plain engine blocks.
		GMalloc = GGuard->GetUsedMalloc();
	}

	void FFreedMemoryGuard::CollectGarbageGuarded()
	{
		if (GGuard != nullptr)
		{
			GGuard->SetIsCollecting(true);
		}
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS, true);
		if (GGuard != nullptr)
		{
			GGuard->SetIsCollecting(false);
		}
	}
}

#endif // RTS_WITH_CRASH_SUITE
