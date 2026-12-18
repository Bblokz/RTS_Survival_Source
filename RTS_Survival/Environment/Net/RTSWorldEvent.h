// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

namespace RTSWorldEvent
{
	using EFacet = ERTSNetFacet;
	using FBytes = TConstArrayView<uint8>;
	constexpr int32 MaxState = 800;
	constexpr int32 BreakHeader = 3;
	constexpr int32 MaxChunkDelta = FRTSNetEvent::Capacity - BreakHeader - 1;

	bool IsSmoke();
	void Report(const AActor& Actor, EFacet Facet, FBytes State);

	inline bool IsHost(const UWorld* World)
	{
		return FRTSNetRole::GetIsNetworkedMatch(World) && FRTSNetHostEvents::Find(World) != nullptr;
	}

	/** @brief Supply the owner filter missing from the general OneShot note for private reward UI.
	 * @param Actor Source of the pickup or reward.
	 * @param Owner Controller slot entitled to the result.
	 * @param Kind Existing OneShot discriminator.
	 * @param Param Player or expected part count.
	 */
	inline void OwnerOneShot(const AActor& Actor, const uint8 Owner, const ERTSNetOneShot Kind, const uint8 Param)
	{
		auto* const Host = FRTSNetHostEvents::Find(Actor.GetWorld());
		if (not Host || Owner == 0)
		{
			return;
		}
		FRTSNetEvent Event;
		Event.Type = ERTSNetEventType::OneShot;
		FRTSNetEventBytes Writer(Event);
		Writer.Put(uint8(Kind));
		Writer.Put(Param);
		if (Writer.Point(Actor.GetActorLocation()))
		{
			Host->Collect(Event, &Actor, FRTSNetAudibility(), Owner);
		}
	}

	inline void Write16(TArray<uint8>& Bytes, const int32 Value)
	{
		Bytes.Add(uint8(Value));
		Bytes.Add(uint8(Value >> 8));
	}

	inline uint16 Read16(const FBytes Bytes, const int32 Offset = 0)
	{
		return uint16(Bytes[Offset]) | uint16(Bytes[Offset + 1]) << 8;
	}

	inline int16 Signed(const double Value)
	{
		return int16(FMath::Clamp(FMath::RoundToInt32(Value), int32(MIN_int16), int32(MAX_int16)));
	}

	inline FVector Direction(const uint8 Yaw)
	{
		return FRotator(0, FRotator::DecompressAxisFromByte(Yaw), 0).Vector();
	}

	template<typename Predicate>
	TArray<uint8> Mask(const int32 Count, Predicate IsBroken)
	{
		TArray<uint8> Result;
		Result.SetNumZeroed(FMath::DivideAndRoundUp(Count, 8));
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (IsBroken(Index))
			{
				Result[Index / 8] |= 1 << (Index % 8);
			}
		}
		return Result;
	}

	inline bool Test(const FBytes MaskBytes, const int32 Index)
	{
		return Index >= 0 && MaskBytes.IsValidIndex(Index / 8) && (MaskBytes[Index / 8] & (1 << (Index % 8)));
	}

	/** @brief Keep the Break version paired with the whole state, including silent repairs.
	 * @param Actor Map identity shared with the state feed.
	 * @param Facet Persistent part being changed.
	 * @param Version Per-facet counter starting at zero.
	 * @param State Complete replacement bytes.
	 * @param Delta Empty for a silent update.
	 */
	inline void Publish(const AActor& Actor, const EFacet Facet, uint16& Version, const FBytes State,
	                    const FBytes Delta = FBytes())
	{
		if (State.Num() > MaxState)
		{
			UE_LOG(LogTemp, Error, TEXT("M2 facet %d exceeds world record on %s"), int32(Facet), *Actor.GetName());
			return;
		}
		if (FRTSNetRole::GetIsConnectedClient(Actor))
		{
			Report(Actor, Facet, State);
			return;
		}
		++Version;
		FRTSNetEventNotes::NoteObjectState(Actor, uint8(Facet), State);
		if (not Delta.IsEmpty())
		{
			FRTSNetEventNotes::NoteBreak(Actor, uint8(Facet), Version, Delta);
		}
	}
}
