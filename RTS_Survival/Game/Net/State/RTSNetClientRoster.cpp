// Copyright (C) Bas Blokzijl - All rights reserved.

// The client's side of the squad roster: FRTSNetClientRoster of RTSNetSquadRoster.h.
#include "RTSNetSquadRoster.h"

bool FRTSNetClientRoster::ApplyMessage(const uint8* Bytes, const int32 NumBytes, TArray<FRTSNetRosterChange>& OutChanges)
{
	TArray<FRTSNetRosterRecord> Records;
	if (not FRTSNetRosterWire::TryRead(Bytes, NumBytes, Records))
	{
		++M_Stats.MessagesRefused;
		return false;
	}
	for (const FRTSNetRosterRecord& Record : Records)
	{
		ApplyRecord(Record, OutChanges);
	}
	++M_Stats.MessagesApplied;
	return true;
}

void FRTSNetClientRoster::ApplyRecord(const FRTSNetRosterRecord& Record, TArray<FRTSNetRosterChange>& OutChanges)
{
	switch (Record.Kind)
	{
	case ERTSNetRosterRecordKind::Squad:
		ApplySquadRecord(Record.Squad, OutChanges);
		return;
	case ERTSNetRosterRecordKind::SquadRemoved:
		ApplySquadRemoved(Record.Squad.SquadId, OutChanges);
		return;
	case ERTSNetRosterRecordKind::Reset:
		ApplyReset(Record.Generation, OutChanges);
		return;
	case ERTSNetRosterRecordKind::MapSquadRemoved:
		{
			FRTSNetRosterChange& Change = OutChanges.AddDefaulted_GetRef();
			Change.Kind = FRTSNetRosterChange::EKind::MapSquadRemoved;
			Change.MapName = Record.MapName;
			++M_Stats.MapSquadsRemoved;
			return;
		}
	case ERTSNetRosterRecordKind::ClassDefined:
		break;
	}
	const int32 ClassIndex = static_cast<int32>(Record.ClassIndex);
	if (not M_ClassPaths.IsValidIndex(ClassIndex))
	{
		M_ClassPaths.SetNum(ClassIndex + 1);
	}
	M_ClassPaths[ClassIndex] = Record.ClassPath;
}

void FRTSNetClientRoster::ApplyReset(const uint32 Generation, TArray<FRTSNetRosterChange>& OutChanges)
{
	M_LastResetGeneration = Generation;
	TArray<uint32> SquadIds;
	M_Squads.GenerateKeyArray(SquadIds);
	for (const uint32 SquadId : SquadIds)
	{
		ApplySquadRemoved(SquadId, OutChanges);
	}
	M_ClassPaths.Reset();
	++M_Stats.Resets;
}

void FRTSNetClientRoster::ApplyHiddenMask(FRTSNetRosterSquadState& Squad, const uint32 NewHiddenMask,
                                          TArray<FRTSNetRosterChange>& OutChanges)
{
	const uint32 ChangedMask = Squad.HiddenMask ^ NewHiddenMask;
	FRTSNetRosterChange Change;
	Change.SquadId = Squad.SquadId;
	for (int32 Slot = 0; Slot < FRTSNetSquadSlotId::MaxSlots && ChangedMask != 0; ++Slot)
	{
		const uint32 SlotBit = 1u << Slot;
		if ((ChangedMask & SlotBit) == 0)
		{
			continue;
		}
		const bool bIsHidden = (NewHiddenMask & SlotBit) != 0;
		Change.Kind = bIsHidden ? FRTSNetRosterChange::EKind::SlotHidden : FRTSNetRosterChange::EKind::SlotShown;
		Change.Slot = static_cast<uint8>(Slot);
		Change.ClassIndex = Squad.ClassOfSlot[Slot];
		OutChanges.Add(Change);
		M_Stats.SlotsHidden += bIsHidden ? 1 : 0;
		M_Stats.SlotsShown += bIsHidden ? 0 : 1;
	}
	Squad.HiddenMask = NewHiddenMask;
}

void FRTSNetClientRoster::ApplySquadRecord(const FRTSNetRosterSquadState& Record, TArray<FRTSNetRosterChange>& OutChanges)
{
	FRTSNetRosterSquadState* Squad = M_Squads.Find(Record.SquadId);
	if (Squad == nullptr && not Record.bHasIdentity)
	{
		++M_Stats.SquadRecordsWithoutIdentity;
		return;
	}
	FRTSNetRosterChange Change;
	Change.SquadId = Record.SquadId;
	if (Squad == nullptr)
	{
		Squad = &M_Squads.Add(Record.SquadId);
		Squad->SquadId = Record.SquadId;
		Squad->bHasIdentity = true;
		Squad->Key = Record.Key;
		Squad->OwningPlayer = Record.OwningPlayer;
		Change.Kind = FRTSNetRosterChange::EKind::SquadAdded;
		OutChanges.Add(Change);
	}
	const FRTSNetRosterDiff Diff = FRTSNetRosterDiff::Make(Squad->LiveMask, Squad->ClassOfSlot, Record.LiveMask,
	                                                       Record.ClassOfSlot);
	// Removals first: a slot whose soldier was replaced is emptied before it is filled.
	for (int32 Slot = 0; Slot < FRTSNetSquadSlotId::MaxSlots; ++Slot)
	{
		if ((Diff.RemovedMask & (1u << Slot)) == 0)
		{
			continue;
		}
		Change.Kind = FRTSNetRosterChange::EKind::SlotRemoved;
		Change.Slot = static_cast<uint8>(Slot);
		Change.ClassIndex = Squad->ClassOfSlot[Slot];
		OutChanges.Add(Change);
		++M_Stats.SlotsRemoved;
	}
	for (int32 Slot = 0; Slot < FRTSNetSquadSlotId::MaxSlots; ++Slot)
	{
		if ((Diff.AddedMask & (1u << Slot)) == 0)
		{
			continue;
		}
		Change.Kind = FRTSNetRosterChange::EKind::SlotAdded;
		Change.Slot = static_cast<uint8>(Slot);
		Change.ClassIndex = Record.ClassOfSlot[Slot];
		OutChanges.Add(Change);
		++M_Stats.SlotsAdded;
	}
	Squad->LiveMask = Record.LiveMask;
	FMemory::Memcpy(Squad->ClassOfSlot, Record.ClassOfSlot, sizeof(Squad->ClassOfSlot));
	// A slot that was emptied or filled anew holds a soldier that is shown until the record says otherwise.
	Squad->HiddenMask &= Record.LiveMask & ~Diff.AddedMask;
	ApplyHiddenMask(*Squad, Record.HiddenMask & Record.LiveMask, OutChanges);
}

void FRTSNetClientRoster::ApplySquadRemoved(const uint32 SquadId, TArray<FRTSNetRosterChange>& OutChanges)
{
	const FRTSNetRosterSquadState* const Squad = M_Squads.Find(SquadId);
	if (Squad == nullptr)
	{
		return;
	}
	FRTSNetRosterChange Change;
	Change.SquadId = SquadId;
	for (int32 Slot = 0; Slot < FRTSNetSquadSlotId::MaxSlots; ++Slot)
	{
		if ((Squad->LiveMask & (1u << Slot)) == 0)
		{
			continue;
		}
		Change.Kind = FRTSNetRosterChange::EKind::SlotRemoved;
		Change.Slot = static_cast<uint8>(Slot);
		Change.ClassIndex = Squad->ClassOfSlot[Slot];
		OutChanges.Add(Change);
		++M_Stats.SlotsRemoved;
	}
	Change.Kind = FRTSNetRosterChange::EKind::SquadRemoved;
	Change.Slot = 0;
	Change.ClassIndex = 0;
	OutChanges.Add(Change);
	M_Squads.Remove(SquadId);
	++M_Stats.SquadsRemoved;
}

bool FRTSNetClientRoster::GetHasSlot(const uint32 SquadId, const uint8 Slot) const
{
	const FRTSNetRosterSquadState* const Squad = M_Squads.Find(SquadId);
	return Squad != nullptr && Slot < FRTSNetSquadSlotId::MaxSlots && (Squad->LiveMask & (1u << Slot)) != 0;
}

bool FRTSNetClientRoster::GetIsSlotHidden(const uint32 SquadId, const uint8 Slot) const
{
	const FRTSNetRosterSquadState* const Squad = M_Squads.Find(SquadId);
	return Squad != nullptr && Slot < FRTSNetSquadSlotId::MaxSlots && (Squad->HiddenMask & (1u << Slot)) != 0;
}

const FString* FRTSNetClientRoster::FindClassPath(const int32 ClassIndex) const
{
	return M_ClassPaths.IsValidIndex(ClassIndex) && not M_ClassPaths[ClassIndex].IsEmpty() ? &M_ClassPaths[ClassIndex] : nullptr;
}
