// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetRuntimeActorLedger.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderLines.h"

namespace RTSNetRuntimeActorLedgerPrivate
{
	// Between the level and the name in the key of a map actor; in neither of the two.
	const TCHAR* const KeySeparator = TEXT(":");
}

uint32 FRTSNetRuntimeActorLedger::GetOrAddClass(const FString& ClassPath)
{
	if (const uint32* const Known = M_ClassNumbers.Find(ClassPath))
	{
		return *Known;
	}
	M_ClassPaths.Add(ClassPath);
	const uint32 ClassNumber = static_cast<uint32>(M_ClassPaths.Num());
	M_ClassNumbers.Add(ClassPath, ClassNumber);
	return ClassNumber;
}

const FString* FRTSNetRuntimeActorLedger::FindClassPath(const uint32 ClassNumber) const
{
	const int32 Index = static_cast<int32>(ClassNumber) - 1;
	return M_ClassPaths.IsValidIndex(Index) ? &M_ClassPaths[Index] : nullptr;
}

uint32 FRTSNetRuntimeActorLedger::AddActor(const ERTSNetRuntimeActorKind Kind, const uint32 ClassNumber,
                                           const FRTSNetRuntimeActorState& State, const TArray<uint32>* const PathNumbers)
{
	const uint32 ActorId = ++M_LastId;
	FEntry& Entry = M_Entries.Add(ActorId);
	Entry.Kind = Kind;
	Entry.ClassNumber = ClassNumber;
	Entry.State = State;
	if (PathNumbers != nullptr)
	{
		Entry.PathNumbers = *PathNumbers;
	}
	Notify(ActorId);
	++M_Stats.ActorsAdded;
	return ActorId;
}

bool FRTSNetRuntimeActorLedger::SetState(const uint32 ActorId, const FRTSNetRuntimeActorState& State,
                                         const TArray<uint32>* const PathNumbers)
{
	FEntry* const Entry = M_Entries.Find(ActorId);
	if (Entry == nullptr || Entry->Kind == ERTSNetRuntimeActorKind::None || Entry->State == State)
	{
		return false;
	}
	Entry->State = State;
	if (PathNumbers != nullptr)
	{
		Entry->PathNumbers = *PathNumbers;
	}
	else
	{
		Entry->PathNumbers.Reset();
	}
	++Entry->Version;
	Notify(ActorId);
	++M_Stats.StateChanges;
	return true;
}

bool FRTSNetRuntimeActorLedger::RemoveActor(const uint32 ActorId)
{
	const FEntry* const Entry = M_Entries.Find(ActorId);
	if (Entry == nullptr || Entry->Kind == ERTSNetRuntimeActorKind::None)
	{
		return false;
	}
	M_Entries.Remove(ActorId);
	Notify(ActorId);
	++M_Stats.ActorsRemoved;
	return true;
}

void FRTSNetRuntimeActorLedger::SetMapActorOwner(const FString& LevelPackage, const FString& ActorName,
                                                 const uint8 OwningPlayer)
{
	const FString Key = LevelPackage + RTSNetRuntimeActorLedgerPrivate::KeySeparator + ActorName;
	if (const uint32* const KnownId = M_MapOwnerIds.Find(Key))
	{
		FEntry& Entry = M_Entries.FindChecked(*KnownId);
		if (Entry.State.OwningPlayer == OwningPlayer)
		{
			return;
		}
		Entry.State.OwningPlayer = OwningPlayer;
		++Entry.Version;
		Notify(*KnownId);
		++M_Stats.MapActorOwnerChanges;
		return;
	}
	const uint32 EntryId = ++M_LastId;
	FEntry& Entry = M_Entries.Add(EntryId);
	Entry.LevelPackage = LevelPackage;
	Entry.ActorName = ActorName;
	Entry.State.OwningPlayer = OwningPlayer;
	M_MapOwnerIds.Add(Key, EntryId);
	Notify(EntryId);
	++M_Stats.MapActorOwnerChanges;
}

void FRTSNetRuntimeActorFeed::Hand(const TArray<uint8>& Body, const TFunctionRef<void(const TArray<uint8>& Body)> Emit,
                                   int32& InOutNumBodies)
{
	Emit(Body);
	++InOutNumBodies;
	M_Stats.BodyBytes += Body.Num();
}

void FRTSNetRuntimePendingIds::DropConsumed()
{
	if (First == Ids.Num())
	{
		Ids.Reset();
		First = 0;
	}
	else if (First >= Ids.Num() / 2)
	{
		Ids.RemoveAt(0, First, EAllowShrinking::No);
		First = 0;
	}
}

TSharedPtr<FRTSNetRuntimePendingIds> FRTSNetRuntimeActorLedger::Subscribe() const
{
	const TSharedPtr<FRTSNetRuntimePendingIds> Queue = MakeShared<FRTSNetRuntimePendingIds>();
	M_Entries.GenerateKeyArray(Queue->Ids);
	Queue->Ids.Sort();
	for (const uint32 Id : Queue->Ids)
	{
		Queue->Pending.Add(Id);
	}
	M_Subscribers.RemoveAllSwap([](const TWeakPtr<FRTSNetRuntimePendingIds>& Subscriber)
	{
		return not Subscriber.IsValid();
	});
	M_Subscribers.Add(Queue);
	return Queue;
}

void FRTSNetRuntimeActorLedger::Notify(const uint32 Id)
{
	for (int32 Index = M_Subscribers.Num() - 1; Index >= 0; --Index)
	{
		const TSharedPtr<FRTSNetRuntimePendingIds> Queue = M_Subscribers[Index].Pin();
		if (not Queue)
		{
			M_Subscribers.RemoveAtSwap(Index);
			continue;
		}
		Queue->Add(Id);
	}
}

bool FRTSNetRuntimeActorFeed::TellPath(const FRTSNetRuntimeActorLedger& Ledger, const uint32 PathNumber,
                                       const TFunctionRef<void(const TArray<uint8>& Body)> Emit, int32& InOutNumBodies)
{
	if (M_ToldClasses.Contains(PathNumber))
	{
		return true;
	}
	const FString* const Path = Ledger.FindClassPath(PathNumber);
	if (Path == nullptr || not FRTSNetRuntimeActorWire::MakeClassBody(PathNumber, *Path, M_Body))
	{
		++M_Stats.PathsRefused;
		return false;
	}
	Hand(M_Body, Emit, InOutNumBodies);
	M_ToldClasses.Add(PathNumber);
	++M_Stats.ClassRecords;
	return true;
}

void FRTSNetRuntimeActorFeed::MakeUpdate(const uint32 Id, const FRTSNetRuntimeActorLedger::FEntry& Entry)
{
	FRTSNetRuntimeActorState* const Previous = M_LineBaselines.Find(Id);
	if (Previous == nullptr || not FRTSNetRuntimeActorWire::TryMakePieceChanges(Id, *Previous, Entry.State, M_Body))
	{
		FRTSNetRuntimeActorWire::MakeStateBody(Id, Entry.State, M_Body);
	}
	if (Previous != nullptr)
	{
		*Previous = Entry.State;
	}
}

int32 FRTSNetRuntimeActorFeed::Collect(const FRTSNetRuntimeActorLedger& Ledger,
                                       const TFunctionRef<void(const TArray<uint8>& Body)> Emit, const int32 MaxChanges)
{
	if (not M_Queue)
	{
		M_Queue = Ledger.Subscribe();
	}
	int32 NumBodies = 0;
	const int32 Count = FMath::Min(MaxChanges, M_Queue->Ids.Num() - M_Queue->First);
	for (int32 Walked = 0; Walked < Count; ++Walked)
	{
		const uint32 Id = M_Queue->Ids[M_Queue->First++];
		M_Queue->Pending.Remove(Id);
		CollectId(Ledger, Id, Emit, NumBodies);
	}
	M_Queue->DropConsumed();
	return NumBodies;
}

void FRTSNetRuntimeActorFeed::CollectId(const FRTSNetRuntimeActorLedger& Ledger, const uint32 Id,
                                        TFunctionRef<void(const TArray<uint8>& Body)> Emit, int32& NumBodies)
{
	const FRTSNetRuntimeActorLedger::FEntry* const Entry = Ledger.Find(Id);
	if (Entry == nullptr)
	{
		if (M_ToldVersions.Remove(Id) == 0)
		{
			++M_Stats.NeverTold;
			return;
		}
		M_LineBaselines.Remove(Id);
		FRTSNetRuntimeActorWire::MakeRemovedBody(Id, M_Body);
		Hand(M_Body, Emit, NumBodies);
		++M_Stats.RemovedRecords;
		return;
	}
	if (Entry->Kind == ERTSNetRuntimeActorKind::None)
	{
		if (FRTSNetRuntimeActorWire::MakeMapActorOwnerBody(Entry->LevelPackage, Entry->ActorName,
		                                                  Entry->State.OwningPlayer, M_Body))
		{
			M_ToldVersions.Add(Id, Entry->Version);
			Hand(M_Body, Emit, NumBodies);
			++M_Stats.MapActorOwnerRecords;
		}
		return;
	}
	for (const uint32 PathNumber : Entry->PathNumbers)
	{
		if (not TellPath(Ledger, PathNumber, Emit, NumBodies))
		{
			return;
		}
	}
	if ((Entry->Kind == ERTSNetRuntimeActorKind::FieldTrench || Entry->Kind == ERTSNetRuntimeActorKind::BarrierLine)
		&& FRTSOrderLines::IsExtended(Entry->State.Extra))
	{
		FRTSNetRuntimeActorRecordData Record;
		Record.ActorId = Id;
		Record.Kind = Entry->Kind;
		Record.State = Entry->State;
		Record.ClassNumber = M_ToldVersions.Contains(Id) ? 0 : Entry->ClassNumber;
		const uint32 Revision = Entry->Version;
		if (Record.ClassNumber && not TellPath(Ledger, Record.ClassNumber, Emit, NumBodies))
		{
			return;
		}
		const auto Parts = FRTSOrderLines::Split(Record, Revision);
		if (Parts.IsEmpty())
		{
			return;
		}
		M_ToldVersions.Add(Id, Revision);
		M_LineBaselines.Remove(Id);
		Record.ClassNumber ? ++M_Stats.SpawnedRecords : ++M_Stats.StateRecords;
		for (const auto& Part : Parts)
		{
			Hand(Part, Emit, NumBodies);
		}
		return;
	}
	if (M_ToldVersions.Contains(Id))
	{
		MakeUpdate(Id, *Entry);
		++M_Stats.StateRecords;
	}
	else
	{
		if (not TellPath(Ledger, Entry->ClassNumber, Emit, NumBodies))
		{
			return;
		}
		if (Entry->Kind == ERTSNetRuntimeActorKind::FieldTrench || Entry->Kind == ERTSNetRuntimeActorKind::BarrierLine)
		{
			M_LineBaselines.Add(Id, Entry->State);
		}
		FRTSNetRuntimeActorWire::MakeSpawnedBody(Id, Entry->Kind, Entry->ClassNumber, Entry->State, M_Body);
		++M_Stats.SpawnedRecords;
	}
	M_ToldVersions.Add(Id, Entry->Version);
	Hand(M_Body, Emit, NumBodies);
}
