// Copyright (C) Bas Blokzijl - All rights reserved.

// The host's side of the squad roster: FRTSNetHostRoster of RTSNetSquadRoster.h.
#include "RTSNetSquadRoster.h"

#include "Containers/StringConv.h"

int32 FRTSNetHostRoster::FindOrAddClass(const FString& ClassPath)
{
	if (const int32* const KnownIndex = M_IndexOfClassPath.Find(ClassPath))
	{
		return *KnownIndex;
	}
	const bool bCanBeSent = not ClassPath.IsEmpty()
		&& FTCHARToUTF8(*ClassPath).Length() <= FRTSNetRosterWire::MaxClassPathBytes
		&& M_ClassPaths.Num() <= static_cast<int32>(FRTSNetRosterWire::MaxClassIndex);
	if (not bCanBeSent)
	{
		return INDEX_NONE;
	}
	const int32 ClassIndex = M_ClassPaths.Add(ClassPath);
	M_IndexOfClassPath.Add(ClassPath, ClassIndex);
	return ClassIndex;
}

uint32 FRTSNetHostRoster::AddSquad(const FRTSNetRosterSquadKey& Key, const uint8 OwningPlayer, const double NowSeconds,
                                     const bool bTrackMergeSlots)
{
	const bool bIsKeyUsable = Key.bIsMapName
		                          ? not Key.MapName.IsEmpty()
		                          && FTCHARToUTF8(*Key.MapName).Length() <= FRTSNetRosterWire::MaxMapNameBytes
		                          : Key.NetId != 0;
	if (not bIsKeyUsable)
	{
		return 0;
	}
	// The lowest id the client has let go of long enough ago; small ids are short on the wire.
	int32 ReusedIndex = INDEX_NONE;
	for (int32 Index = 0; Index < M_FreedSquadIds.Num(); ++Index)
	{
		const FFreedSquadId& Freed = M_FreedSquadIds[Index];
		const bool bMayBeTaken = Freed.bIsRemovalSent
			&& NowSeconds - Freed.RemovalSentAtSeconds >= FRTSNetRosterSlots::ReuseWaitSeconds;
		if (bMayBeTaken && (ReusedIndex == INDEX_NONE || Freed.SquadId < M_FreedSquadIds[ReusedIndex].SquadId))
		{
			ReusedIndex = Index;
		}
	}
	uint32 SquadId = 0;
	if (ReusedIndex != INDEX_NONE)
	{
		SquadId = M_FreedSquadIds[ReusedIndex].SquadId;
		M_FreedSquadIds.RemoveAtSwap(ReusedIndex, 1, EAllowShrinking::No);
		++M_Stats.SquadIdsReused;
	}
	else if (M_NextNeverUsedSquadId <= FRTSNetSquadSlotId::LargestSquadId)
	{
		SquadId = M_NextNeverUsedSquadId++;
	}
	if (SquadId == 0)
	{
		return 0;
	}
	FSquad& Squad = M_Squads.Add(SquadId);
	Squad.Key = Key;
	Squad.OwningPlayer = OwningPlayer;
	if (bTrackMergeSlots)
	{
		M_MergeSlots.Add(SquadId);
	}
	return SquadId;
}

void FRTSNetHostRoster::RemoveSquad(const uint32 SquadId, const double NowSeconds)
{
	const FSquad* const Squad = M_Squads.Find(SquadId);
	if (Squad == nullptr)
	{
		return;
	}
	FFreedSquadId& Freed = M_FreedSquadIds.AddDefaulted_GetRef();
	Freed.SquadId = SquadId;
	// A squad the client never heard of needs no removal; its id still waits before it names another squad.
	Freed.bIsRemovalSent = not Squad->bIsIdentitySent;
	Freed.RemovalSentAtSeconds = NowSeconds;
	M_Squads.Remove(SquadId);
	if (not M_MergeSlots.IsEmpty())
	{
		M_MergeSlots.Remove(SquadId);
	}
}

bool FRTSNetHostRoster::TryAddSoldier(const uint32 SquadId, const FString& ClassPath, const double NowSeconds,
                                      uint8& OutSlot)
{
	FSquad* const Squad = M_Squads.Find(SquadId);
	if (Squad == nullptr)
	{
		return false;
	}
	const int32 ClassIndex = FindOrAddClass(ClassPath);
	const int32 NumEverTakenBefore = Squad->Slots.GetNumEverTaken();
	// A slot the client still holds the old soldier of is not handed out: the removal must reach it first.
	if (ClassIndex == INDEX_NONE || not Squad->Slots.TryTake(NowSeconds, Squad->SentMask, OutSlot))
	{
		++M_Stats.SoldiersRefused;
		return false;
	}
	M_Stats.SlotsReused += Squad->Slots.GetNumEverTaken() == NumEverTakenBefore ? 1 : 0;
	Squad->ClassOfSlot[OutSlot] = static_cast<uint16>(ClassIndex);
	Squad->HiddenMask &= ~(1u << OutSlot);
	return true;
}

void FRTSNetHostRoster::RemoveSoldier(const uint32 SquadId, const uint8 Slot, const double NowSeconds)
{
	FSquad* const Squad = M_Squads.Find(SquadId);
	if (Squad != nullptr && Squad->Slots.Free(Slot, NowSeconds))
	{
		Squad->HiddenMask &= ~(1u << Slot);
	}
}

void FRTSNetHostRoster::SetSoldierHidden(const uint32 SquadId, const uint8 Slot, const bool bIsHidden)
{
	FSquad* const Squad = M_Squads.Find(SquadId);
	if (Squad == nullptr || not Squad->Slots.GetIsLive(Slot))
	{
		return;
	}
	const uint32 SlotBit = 1u << Slot;
	Squad->HiddenMask = bIsHidden ? (Squad->HiddenMask | SlotBit) : (Squad->HiddenMask & ~SlotBit);
}

void FRTSNetHostRoster::AddRemovedMapSquad(const FString& MapName)
{
	const bool bCanBeSent = not MapName.IsEmpty() && FTCHARToUTF8(*MapName).Length() <= FRTSNetRosterWire::MaxMapNameBytes;
	if (bCanBeSent)
	{
		M_RemovedMapSquadNames.AddUnique(MapName);
	}
}

void FRTSNetHostRoster::RequestFullResend()
{
	bM_OwesReset = true;
	M_NumClassesSent = 0;
	M_NumRemovedMapSquadsSent = 0;
	for (TPair<uint32, FSquad>& SquadOfId : M_Squads)
	{
		SquadOfId.Value.bIsIdentitySent = false;
		SquadOfId.Value.SentMask = 0;
		SquadOfId.Value.SentHiddenMask = 0;
	}
	// The reset empties the client: no removal is owed for a squad it forgets anyway.
	for (FFreedSquadId& Freed : M_FreedSquadIds)
	{
		Freed.bIsRemovalSent = true;
	}
	++M_Stats.FullResends;
}

uint32 FRTSNetHostRoster::GetMergeSlotGeneration(const FRTSNetSquadSlotId Slot) const
{
	const FMergeSlots* Generations = M_MergeSlots.Find(Slot.SquadId);
	return Generations && Slot.GetIsValid() && GetIsSlotSentShown(Slot.SquadId, Slot.Slot)
		? Generations->Generation[Slot.Slot] : 0;
}

uint32 FRTSNetHostRoster::GetMergeSquadGeneration(const uint32 SquadId) const
{
	const auto* Generations = M_MergeSlots.Find(SquadId);
	const uint32 Anchor = GetLastMergeResetGeneration();
	return Generations && Anchor != 0 && Generations->SquadGeneration >= Anchor ? Generations->SquadGeneration : 0;
}

bool FRTSNetHostRoster::GetIsSlotSentShown(const uint32 SquadId, const uint8 Slot) const
{
	return Slot < FRTSNetSquadSlotId::MaxSlots && (GetSentShownMask(SquadId) & (1u << Slot)) != 0;
}

uint32 FRTSNetHostRoster::GetSentShownMask(const uint32 SquadId) const
{
	const FSquad* const Squad = M_Squads.Find(SquadId);
	if (not Squad || not Squad->bIsIdentitySent)
	{
		return 0;
	}
	return Squad->Slots.GetLiveMask() & Squad->SentMask & ~(Squad->HiddenMask | Squad->SentHiddenMask);
}

bool FRTSNetHostRoster::GetIsSlotSent(const uint32 SquadId, const uint8 Slot) const
{
	const FSquad* const Squad = M_Squads.Find(SquadId);
	// A slot that is sent and still taken holds the soldier the client was told of: a sent slot is not handed
	// out again before a record without it went out.
	return Squad != nullptr && Squad->bIsIdentitySent && Squad->Slots.GetIsLive(Slot) && (Squad->SentMask & (1u << Slot)) != 0;
}

uint32 FRTSNetHostRoster::GetLiveMask(const uint32 SquadId) const
{
	const FSquad* const Squad = M_Squads.Find(SquadId);
	return Squad != nullptr ? Squad->Slots.GetLiveMask() : 0;
}

bool FRTSNetHostRoster::GetHasUnsent() const
{
	if (bM_OwesReset || M_NumClassesSent < M_ClassPaths.Num() || M_NumRemovedMapSquadsSent < M_RemovedMapSquadNames.Num())
	{
		return true;
	}
	for (const FFreedSquadId& Freed : M_FreedSquadIds)
	{
		if (not Freed.bIsRemovalSent)
		{
			return true;
		}
	}
	for (const TPair<uint32, FSquad>& SquadOfId : M_Squads)
	{
		if (GetIsUnsent(SquadOfId.Value))
		{
			return true;
		}
	}
	return false;
}

bool FRTSNetHostRoster::BuildMessage(TArray<uint8>& OutMessage, const double NowSeconds, const int32 MaxBytes)
{
	FRTSNetRosterWire::Begin(OutMessage);
	int32 NumRecords = 0;
	// The first record that does not fit ends the message: what comes after it in the stream may need it.
	if (AppendOwedResetAndClasses(OutMessage, MaxBytes, NumRecords)
		&& AppendOwedRemovals(OutMessage, NowSeconds, MaxBytes, NumRecords))
	{
		AppendOwedSquads(OutMessage, MaxBytes, NumRecords);
	}
	if (NumRecords == 0)
	{
		OutMessage.Reset();
		return false;
	}
	++M_Stats.MessagesBuilt;
	M_Stats.MessageBytesBuilt += OutMessage.Num();
	// A built message counts as sent: a soldier batch built from now on is of the next generation.
	++M_Generation;
	return true;
}

bool FRTSNetHostRoster::AppendOwedResetAndClasses(TArray<uint8>& InOutMessage, const int32 MaxBytes, int32& InOutNumRecords)
{
	if (bM_OwesReset)
	{
		// The message this record opens is the next one counted: see the end of BuildMessage.
		if (not FRTSNetRosterWire::TryAppendReset(InOutMessage, M_Generation + 1, MaxBytes))
		{
			return false;
		}
		bM_OwesReset = false;
		M_MergeAnchorGeneration = M_Generation + 1;
		++M_Stats.ResetRecords;
		++InOutNumRecords;
	}
	while (M_NumClassesSent < M_ClassPaths.Num())
	{
		if (not FRTSNetRosterWire::TryAppendClass(InOutMessage, static_cast<uint32>(M_NumClassesSent),
		                                          M_ClassPaths[M_NumClassesSent], MaxBytes))
		{
			return false;
		}
		++M_NumClassesSent;
		++M_Stats.ClassRecords;
		++InOutNumRecords;
	}
	return true;
}

bool FRTSNetHostRoster::AppendOwedRemovals(TArray<uint8>& InOutMessage, const double NowSeconds, const int32 MaxBytes,
                                           int32& InOutNumRecords)
{
	for (FFreedSquadId& Freed : M_FreedSquadIds)
	{
		if (Freed.bIsRemovalSent)
		{
			continue;
		}
		if (not FRTSNetRosterWire::TryAppendSquadRemoved(InOutMessage, Freed.SquadId, MaxBytes))
		{
			return false;
		}
		Freed.bIsRemovalSent = true;
		Freed.RemovalSentAtSeconds = NowSeconds;
		++M_Stats.RemovedRecords;
		++InOutNumRecords;
	}
	while (M_NumRemovedMapSquadsSent < M_RemovedMapSquadNames.Num())
	{
		if (not FRTSNetRosterWire::TryAppendMapSquadRemoved(InOutMessage, M_RemovedMapSquadNames[M_NumRemovedMapSquadsSent],
		                                                    MaxBytes))
		{
			return false;
		}
		++M_NumRemovedMapSquadsSent;
		++M_Stats.MapSquadRemovedRecords;
		++InOutNumRecords;
	}
	return true;
}

bool FRTSNetHostRoster::AppendOwedSquads(TArray<uint8>& InOutMessage, const int32 MaxBytes, int32& InOutNumRecords)
{
	for (TPair<uint32, FSquad>& SquadOfId : M_Squads)
	{
		FSquad& Squad = SquadOfId.Value;
		if (not GetIsUnsent(Squad))
		{
			continue;
		}
		FRTSNetRosterSquadState State;
		State.SquadId = SquadOfId.Key;
		State.LiveMask = Squad.Slots.GetLiveMask();
		State.HiddenMask = Squad.HiddenMask;
		FMemory::Memcpy(State.ClassOfSlot, Squad.ClassOfSlot, sizeof(State.ClassOfSlot));
		State.bHasIdentity = not Squad.bIsIdentitySent;
		State.Key = Squad.Key;
		State.OwningPlayer = Squad.OwningPlayer;
		if (not FRTSNetRosterWire::TryAppendSquad(InOutMessage, State, MaxBytes))
		{
			return false;
		}
		FMergeSlots* MergeSlots = M_MergeSlots.IsEmpty() ? nullptr : M_MergeSlots.Find(State.SquadId);
		if (MergeSlots)
		{
			MergeSlots->SquadGeneration = M_Generation + 1;
			if (M_MergeAnchorGeneration == 0)
			{
				M_MergeAnchorGeneration = MergeSlots->SquadGeneration;
			}
			uint32 NewlyShown = (State.LiveMask & ~State.HiddenMask) & ~(Squad.SentMask & ~Squad.SentHiddenMask);
			while (NewlyShown != 0)
			{
				const uint32 Slot = FMath::CountTrailingZeros(NewlyShown);
				MergeSlots->Generation[Slot] = M_Generation + 1;
				NewlyShown &= NewlyShown - 1;
			}
		}
		Squad.SentMask = State.LiveMask;
		Squad.SentHiddenMask = State.HiddenMask;
		Squad.bIsIdentitySent = true;
		++M_Stats.SquadRecords;
		++InOutNumRecords;
	}
	return true;
}
