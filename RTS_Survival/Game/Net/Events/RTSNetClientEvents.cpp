// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetClientEvents.h"

bool FRTSNetEventWindow::Accept(const uint16 Sequence)
{
	const int32 Ahead = bM_Started ? FRTSNetMoveBatch::GetBatchesAhead(Sequence, M_Newest) : Capacity;
	if (Ahead <= -Capacity)
	{
		return false;
	}
	if (Ahead >= Capacity)
	{
		FMemory::Memzero(M_Bits);
	}
	else if (Ahead > 0)
	{
		for (int32 Step = 1; Step <= Ahead; ++Step)
		{
			const int32 Bit = (M_Newest + Step) % Capacity;
			M_Bits[Bit / 64] &= ~(uint64(1) << (Bit % 64));
		}
	}
	bM_Started = true;
	M_Newest = Ahead > 0 ? Sequence : M_Newest;
	uint64& Word = M_Bits[(Sequence % Capacity) / 64];
	const uint64 Mask = uint64(1) << (Sequence % 64);
	const bool bNew = (Word & Mask) == 0;
	Word |= Mask;
	return bNew;
}

ERTSNetEventRead FRTSNetClientEvents::Receive(const FRTSNetBatchHeader& Header, const TConstArrayView<uint8> Bytes,
                                             const FRTSNetEventPlayout& Playout, const uint8 Generation)
{
	const auto Result = FRTSNetEventWire::Read(Header, Bytes, M_Decoded);
	if (Result != ERTSNetEventRead::Ok)
	{
		return Result;
	}
	FRTSNetEventWindow Window = M_Window;
	M_Staged.Reset();
	int32 Held = M_Held.Num();
	int32 Repeats = 0;
	for (FRTSNetEvent& Event : M_Decoded)
	{
		if (Event.IsAssured() && not Window.Accept(Event.Sequence))
		{
			++Repeats;
			continue;
		}
		if (Event.Type == ERTSNetEventType::Look || Event.Type == ERTSNetEventType::MountAim)
		{
			Event.Generation = Generation;
		}
		const bool bWait = Event.Type != ERTSNetEventType::PlayerNotice && Playout.Resolve(Event).bWait;
		Held += bWait ? 1 : 0;
		if (Held > MaxHeld || Pending() + M_Staged.Num() >= Capacity)
		{
			return ERTSNetEventRead::Full;
		}
		FEntry& Entry = M_Staged.AddDefaulted_GetRef();
		Entry.Event = Event;
		Entry.Order = M_Order++;
		Entry.HoldUntil = bWait ? FRTSNetMoveBatch::GetHostSeconds(Header.HostStampMs) + 1.0 : 0;
	}
	M_Window = Window;
	Duplicates += Repeats;
	for (const FEntry& Entry : M_Staged)
	{
		Admit(Entry, Playout);
	}
	return ERTSNetEventRead::Ok;
}

void FRTSNetClientEvents::Admit(const FEntry& Entry, const FRTSNetEventPlayout& Playout)
{
	if (Entry.Event.Type == ERTSNetEventType::PlayerNotice)
	{
		const double Age = Playout.RenderSeconds - FRTSNetMoveBatch::GetHostSeconds(Entry.Event.StampMs);
		if (Age * 1000 > Entry.Event.LifetimeMs())
		{
			++Expired;
			return;
		}
		Playout.Play(Entry.Event, Playout.Resolve(Entry.Event).Actor, 0, false);
		return;
	}
	if (Entry.HoldUntil > 0)
	{
		M_Held.Add(Entry);
		return;
	}
	M_Heap.HeapPush(Entry);
}

bool FRTSNetClientEvents::IsStale(const FRTSNetEvent& Event)
{
	if (Event.Priority() != ERTSNetPriority::State)
	{
		return false;
	}
	const FRTSNetStateKey Key(Event);
	const uint32* const Stamp = M_Applied.Find(Key);
	if (Stamp != nullptr && *Stamp >= Event.StampMs)
	{
		return true;
	}
	M_Applied.Add(Key, Event.StampMs);
	return false;
}

void FRTSNetClientEvents::Apply(const FEntry& Entry, const FRTSNetEventPlayout& Playout)
{
	const FRTSNetEvent& Event = Entry.Event;
	const double Late = FMath::Max(0.0, Playout.RenderSeconds - FRTSNetMoveBatch::GetHostSeconds(Event.StampMs));
	const uint32 Lifetime = Event.LifetimeMs();
	const bool bExpired = Lifetime != 0 && Late * 1000 > Lifetime;
	if (bExpired && not Event.IsAssured())
	{
		++Expired;
		return;
	}
	const FRTSNetEventTarget Target = Playout.Resolve(Event);
	if (Target.bWait && M_Held.Num() < MaxHeld)
	{
		FEntry Waiting = Entry;
		Waiting.HoldUntil = Playout.RenderSeconds + 1.0;
		M_Held.Add(Waiting);
		return;
	}
	if (Target.bWait || Target.bGone)
	{
		++Unresolved;
		return;
	}
	if (IsStale(Event))
	{
		return;
	}
	const bool bEndOnly = Event.Type != ERTSNetEventType::Death && (Entry.bEndOnly || bExpired);
	Playout.Play(Event, Target.Actor, float(Late), bEndOnly);
}

void FRTSNetClientEvents::Retry(const FRTSNetEventPlayout& Playout)
{
	for (int32 Index = M_Held.Num() - 1; Index >= 0; --Index)
	{
		const FEntry Entry = M_Held[Index];
		const FRTSNetEventTarget Target = Playout.Resolve(Entry.Event);
		const bool bKnownDeath = Entry.Event.Type == ERTSNetEventType::Death && Target.bExpected;
		if (Target.bWait && (bKnownDeath || Playout.RenderSeconds <= Entry.HoldUntil))
		{
			continue;
		}
		M_Held.RemoveAtSwap(Index, 1, EAllowShrinking::No);
		if (Target.bWait || Target.bGone)
		{
			++Unresolved;
			continue;
		}
		if (Entry.bEndOnly)
		{
			Apply(Entry, Playout);
			continue;
		}
		M_Heap.HeapPush(Entry);
	}
}

void FRTSNetClientEvents::Draw(const FRTSNetEventPlayout& Playout)
{
	Retry(Playout);
	while (not M_Heap.IsEmpty()
		&& FRTSNetMoveBatch::GetHostSeconds(M_Heap.HeapTop().Event.StampMs) <= Playout.RenderSeconds)
	{
		FEntry Entry;
		M_Heap.HeapPop(Entry, EAllowShrinking::No);
		if (M_Held.Num() >= MaxHeld && Entry.Event.IsAssured() && Playout.Resolve(Entry.Event).bWait)
		{
			M_Heap.HeapPush(Entry);
			break;
		}
		Apply(Entry, Playout);
	}
}

void FRTSNetClientEvents::Reset(const FRTSNetEventPlayout& Playout)
{
	TArray<FEntry> Remaining = MoveTemp(M_Heap);
	Remaining.Append(M_Held);
	M_Held.Reset();
	M_Window = FRTSNetEventWindow();
	M_Applied.Reset();
	Remaining.Sort();
	for (FEntry& Entry : Remaining)
	{
		if (not Entry.Event.IsAssured())
		{
			continue;
		}
		Entry.bEndOnly = true;
		Apply(Entry, Playout);
	}
}

int32 FRTSNetClientEvents::Pending() const
{
	return M_Heap.Num() + M_Held.Num();
}
