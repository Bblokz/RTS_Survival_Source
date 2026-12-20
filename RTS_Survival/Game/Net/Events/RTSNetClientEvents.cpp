// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/Events/RTSNetClientEvents.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetLaunchTrace.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeFight.h"
#if RTS_WITH_MAP_TESTS
#include "RTS_Survival/Game/Net/Smoke/PlayCheck/RTSTextPlayCheck.h"
#endif
#include "RTS_Survival/Game/Net/Events/RTSNetClientDeaths.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

void FRTSNetEventPlayout::UnresolvedDeath(const FRTSNetEvent& Event) const
{
	if (Event.Type != ERTSNetEventType::Death || not FRTSNetRole::GetIsConnectedClient(World))
	{
		return;
	}
	if (Channel)
	{
		Channel->AnswerDeath(Event, false);
	}
	if (auto* const Ledger = FRTSNetDeathLedger::Get(World))
	{
		Ledger->Complete(Event.Address);
	}
}

static const TCHAR* UnresolvedReason(const FRTSNetEventTarget& Target)
{
	if (Target.bGone)
	{
		return TEXT("gone");
	}
	return IsValid(Target.Actor) ? TEXT("not_visible_here") : TEXT("no_unit_here");
}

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
	const bool bBurst = not M_Decoded.IsEmpty() && (M_Decoded[0].Type == ERTSNetEventType::TraceBurst
		|| M_Decoded[0].Type == ERTSNetEventType::StrafeVolley
		|| M_Decoded[0].Priority() == ERTSNetPriority::Cosmetic);
	const uint64 Identity = 1 + ((uint64(Header.HostStampMs) << 16) | Header.BatchNumber);
	uint64& Seen = M_BurstBatches[Header.BatchNumber % FRTSNetSentBatchRing::Capacity];
	if (bBurst && Seen == Identity)
	{
		return ERTSNetEventRead::Ok;
	}
	FRTSNetEventWindow Window = M_Window;
	M_Staged.Reset();
	int32 Held = M_Held.Num();
	bool bFull = false;
	int32 Repeats = 0;
	for (FRTSNetEvent& Event : M_Decoded)
	{
		if (Event.IsAssured() && not Window.Accept(Event.Sequence))
		{
			++Repeats;
			continue;
		}
		// Soldier Looks can beat the reliable roster. Keep the sender's generation so
		// the resolver waits for the correct stay instead of retiring it as gone.
		if (Event.Type == ERTSNetEventType::MountAim)
		{
			Event.Generation = Generation;
		}
		const bool bWait = Event.Type != ERTSNetEventType::PlayerNotice && Playout.Resolve(Event).bWait;
		Held += bWait && not Protected(Event) ? 1 : 0;
		if (Held > MaxHeld || M_Heap.Num() + M_Held.Num() + M_Staged.Num() >= Capacity)
		{
			bFull = true;
		}
		FEntry& Entry = M_Staged.AddDefaulted_GetRef();
		Entry.Event = Event;
		Entry.Order = M_Order++;
		Entry.HoldUntil = bWait ? FRTSNetMoveBatch::GetHostSeconds(Header.HostStampMs) + 1.0 : 0;
	}
	if (bFull)
	{
		AdmitProtected();
		return ERTSNetEventRead::Full;
	}
	if (bBurst)
	{
		Seen = Identity;
	}
	M_Window = Window;
	Duplicates += Repeats;
	for (const FEntry& Entry : M_Staged)
	{
#if RTS_WITH_MAP_TESTS
		if (Entry.Event.Type == ERTSNetEventType::BehaviourFeedback)
		{
			URTSTextPlayCheck::Received(Playout.World, Entry.Event);
		}
#endif
		Admit(Entry);
	}
	return ERTSNetEventRead::Ok;
}

void FRTSNetClientEvents::AdmitProtected()
{
	// The batch remains unacked. Commit only protected sequences to the real window,
	// so retries can still deliver every ordinary entry when capacity returns.
	for (const FEntry& Entry : M_Staged)
	{
		if (Protected(Entry.Event) && M_Window.Accept(Entry.Event.Sequence))
		{
			Admit(Entry);
		}
	}
}

void FRTSNetClientEvents::Admit(const FEntry& Entry)
{
#if RTS_WITH_MAP_TESTS
	FRTSNetSmokeFight::Admitted(Entry.Event);
#endif
	if (Entry.HoldUntil > 0)
	{
		Hold(Entry);
		return;
	}
	Schedule(Entry);
}

bool FRTSNetClientEvents::Protected(const FRTSNetEvent& Event)
{
	return Event.Type == ERTSNetEventType::Death || Event.Type == ERTSNetEventType::Break;
}

void FRTSNetClientEvents::Schedule(const FEntry& Entry)
{
	auto& Queue = Entry.Event.Type == ERTSNetEventType::Death ? M_Deaths : M_Heap;
	Queue.HeapPush(Entry);
}

void FRTSNetClientEvents::Hold(const FEntry& Entry)
{
	if (Protected(Entry.Event))
	{
		M_Protected.Add(Entry);
		return;
	}
	// An expected puppet can load slowly. Keep one latest value per field for this roster stay.
	if (Entry.Event.Priority() == ERTSNetPriority::State)
	{
		const FRTSNetStateKey Key(Entry.Event);
		for (FEntry& Previous : M_Held)
		{
			if (Previous.Event.Generation != Entry.Event.Generation || not (FRTSNetStateKey(Previous.Event) == Key))
			{
				continue;
			}
			if (Previous.Event.StampMs < Entry.Event.StampMs)
			{
				// Repeated updates must not extend a failed load indefinitely.
				const double Deadline = Previous.HoldUntil;
				Previous = Entry;
				Previous.HoldUntil = Deadline;
			}
			return;
		}
	}
	M_Held.Add(Entry);
}

void FRTSNetClientEvents::CancelHand(const uint64 Key, const uint32 DeathStamp)
{
	const auto Hand = Hands.FindRef(Key);
	if (not Hand || DeathStamp < Hand->Stamp)
	{
		return;
	}
	Hands.Remove(Key);
	if (not Hand->Shot)
	{
		return;
	}
#if RTS_WITH_MAP_TESTS
	FRTSNetLaunchTrace::ThrowerDied(Hand->Shot);
#endif
	if (Hand->Cancel)
	{
		Hand->Cancel();
	}
}

bool FRTSNetClientEvents::HasScheduledDeath(const uint64 Key, const uint32 Start, const uint32 Deadline) const
{
	const auto Matches = [Key, Start, Deadline](const FEntry& Entry)
	{
		return Entry.Event.Type == ERTSNetEventType::Death && Entry.Event.Address.Key() == Key
			&& Entry.Event.StampMs >= Start && Entry.Event.StampMs <= Deadline;
	};
	return M_Deaths.ContainsByPredicate(Matches) || M_Protected.ContainsByPredicate(Matches);
}

bool FRTSNetClientEvents::HasNewerSoldierState(const FRTSNetEvent& Event) const
{
	if (Event.Address.Kind != ERTSNetAddressKind::Soldier)
	{
		return false;
	}
	const FRTSNetStateKey Pose(Event.Address.Key(), ERTSNetEventType::SoldierState, 0);
	const uint32* const Applied = M_Applied.Find(Pose);
	return Applied && *Applied > Event.StampMs;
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
	if (Event.Type == ERTSNetEventType::PlayerNotice)
	{
		if (bExpired)
		{
			++Expired;
			return;
		}
		Playout.Play(Event, Playout.Resolve(Event).Actor, 0, Entry.bEndOnly);
		return;
	}
	if (bExpired && not Event.IsAssured())
	{
		FRTSNetSmokeFight::BurstDrop(Event, TEXT("expired"));
		++Expired;
		return;
	}
	const FRTSNetEventTarget Target = Playout.Resolve(Event);
	// Reset can put already accepted deaths back into the hold list together.
	if (Target.bWait && (M_Held.Num() < MaxHeld || Protected(Event)))
	{
		FEntry Waiting = Entry;
		Waiting.HoldUntil = Playout.RenderSeconds + 1.0;
		Hold(Waiting);
		return;
	}
	if (Target.bWait || Target.bGone)
	{
		++Unresolved;
		if (FRTSNetSmokeFight::Enabled())
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIGHT_UNRESOLVED type=%u key=%llu gone=%d stamp=%u"),
				uint32(Event.Type), Event.Address.Key(), int32(Target.bGone), Event.StampMs);
		}
		FRTSNetSmokeFight::BurstDrop(Event, UnresolvedReason(Target));
#if RTS_WITH_MAP_TESTS
		if (Event.Type == ERTSNetEventType::BehaviourFeedback && (Target.bGone || IsValid(Target.Actor)))
		{
			URTSTextPlayCheck::Excused(Playout.World, Event);
		}
#endif
		Playout.UnresolvedDeath(Event);
		return;
	}
	if (IsStale(Event))
	{
		return;
	}
	// A deferred launch owns the assets for its later contacts. Only its actual flight
	// lifetime can expire it. Impacts and deaths have no age cutoff.
	const bool bShell = Event.Type == ERTSNetEventType::ShellLaunch || Event.Type == ERTSNetEventType::ShellImpact;
	const bool bEndOnly = Event.Type != ERTSNetEventType::Death && (bExpired || (Entry.bEndOnly && not bShell));
	if (Event.Type == ERTSNetEventType::Death && not Event.bSaturatedAge && FRTSNetSmokeFight::Enabled())
	{
		// The first draw to reach the stamp is on time, even between two frame boundaries.
		const double Stamp = FRTSNetMoveBatch::GetHostSeconds(Event.StampMs);
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIGHT_DEATH_TIMING seq=%u stamp=%u previous=%.6f render=%.6f missed=%d"),
			uint32(Event.Sequence), Event.StampMs, M_PreviousDrawSeconds, Playout.RenderSeconds,
			M_PreviousDrawSeconds >= Stamp ? 1 : 0);
	}
	Playout.Play(Event, Target.Actor, float(Late), bEndOnly);
}

void FRTSNetClientEvents::Retry(const FRTSNetEventPlayout& Playout, TArray<FEntry>& Waiting)
{
	for (int32 Index = Waiting.Num() - 1; Index >= 0; --Index)
	{
		const FEntry Entry = Waiting[Index];
		constexpr double SecondsPerMillisecond = 0.001;
		if (Entry.Event.Type == ERTSNetEventType::BehaviourFeedback
			&& Playout.RenderSeconds > FRTSNetMoveBatch::GetHostSeconds(Entry.Event.StampMs)
				+ Entry.Event.LifetimeMs() * SecondsPerMillisecond)
		{
			FRTSNetSmokeFight::BurstDrop(Entry.Event, TEXT("expired_waiting"));
			++Expired;
			Waiting.RemoveAtSwap(Index, 1, EAllowShrinking::No);
			continue;
		}
		const FRTSNetEventTarget Target = Playout.Resolve(Entry.Event);
		// Allow a slow class/roster load. A permanently stalled builder must not occupy a slot forever.
		constexpr double LoadGraceSeconds = 29.; // Plus the ordinary one-second address hold.
		const bool bLoading = Target.bExpected && Entry.Event.Priority() == ERTSNetPriority::State;
		const bool bRuntimeBreak = Entry.Event.Type == ERTSNetEventType::Break
			&& Entry.Event.Address.Kind == ERTSNetAddressKind::Runtime;
		const double Deadline = Entry.HoldUntil + (bLoading || bRuntimeBreak ? LoadGraceSeconds : 0.);
		const bool bUnlimited = Protected(Entry.Event) && not bRuntimeBreak;
		if (Target.bWait && (bUnlimited || Playout.RenderSeconds <= Deadline))
		{
			continue;
		}
		Waiting.RemoveAtSwap(Index, 1, EAllowShrinking::No);
		if (Target.bWait || Target.bGone)
		{
			++Unresolved;
			if (FRTSNetSmokeFight::Enabled())
			{
				UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIGHT_UNRESOLVED type=%u key=%llu gone=%d stamp=%u"),
					uint32(Entry.Event.Type), Entry.Event.Address.Key(), int32(Target.bGone), Entry.Event.StampMs);
			}
			StalledStates += Target.bWait && bLoading ? 1 : 0;
			FRTSNetSmokeFight::BurstDrop(Entry.Event, UnresolvedReason(Target));
#if RTS_WITH_MAP_TESTS
			if (Entry.Event.Type == ERTSNetEventType::BehaviourFeedback && (Target.bGone || IsValid(Target.Actor)))
			{
				URTSTextPlayCheck::Excused(Playout.World, Entry.Event);
			}
#endif
			Playout.UnresolvedDeath(Entry.Event);
			continue;
		}
		Schedule(Entry);
	}
}

void FRTSNetClientEvents::Draw(const FRTSNetEventPlayout& Playout)
{
	Retry(Playout, M_Protected);
	Retry(Playout, M_Held);
	constexpr int32 MaxPlays = 64;
	if (not Playout.Channel || M_DrawFrame != GFrameCounter)
	{
		M_DrawFrame = GFrameCounter;
		M_Remaining = MaxPlays;
	}
	while (M_Remaining > 0 && (not M_Deaths.IsEmpty() || not M_Heap.IsEmpty()))
	{
		// Preserve the collection order of same-stamp contacts too, except when deaths
		// alone need the remaining budget. Never jump past an earlier stamp.
		const bool bDeath = M_Heap.IsEmpty() || (not M_Deaths.IsEmpty()
			&& (M_Deaths.HeapTop() < M_Heap.HeapTop() || (M_Deaths.Num() >= M_Remaining
				&& M_Deaths.HeapTop().Event.StampMs == M_Heap.HeapTop().Event.StampMs)));
		auto& Queue = bDeath ? M_Deaths : M_Heap;
		if (FRTSNetMoveBatch::GetHostSeconds(Queue.HeapTop().Event.StampMs) > Playout.RenderSeconds)
		{
			break;
		}
		FEntry Entry;
		Queue.HeapPop(Entry, EAllowShrinking::No);
		--M_Remaining;
		Apply(Entry, Playout);
	}
	if (M_Remaining == 0)
	{
		// Only ready entries actually delayed by this draw lost their presentation budget.
		for (FEntry& Entry : M_Heap)
		{
			if (Entry.Event.IsAssured() && FRTSNetMoveBatch::GetHostSeconds(Entry.Event.StampMs) <= Playout.RenderSeconds)
			{
				Entry.bEndOnly = true;
			}
		}
	}
	M_PreviousDrawSeconds = Playout.RenderSeconds;
}

void FRTSNetClientEvents::Reset(const FRTSNetEventPlayout& Playout)
{
	TArray<FEntry> Remaining = MoveTemp(M_Heap);
	Remaining.Append(M_Held);
	M_Held.Reset();
	// Sender serials survive reset. Keep both duplicate windows.
	M_Applied.Reset();
	M_PreviousDrawSeconds = -1.;
	Remaining.Sort();
	for (FEntry& Entry : Remaining)
	{
		if (not Entry.Event.IsAssured())
		{
			continue;
		}
		Entry.bEndOnly = true;
		Schedule(Entry);
	}
	Draw(Playout);
}

int32 FRTSNetClientEvents::Pending() const
{
	return M_Heap.Num() + M_Held.Num() + M_Protected.Num() + M_Deaths.Num();
}

FString FRTSNetClientEvents::DescribePending() const
{
	FString Result;
	const auto Append = [&Result](const TArray<FEntry>& Entries, const TCHAR* Queue)
	{
		constexpr int32 MaxExamples = 4;
		for (int32 Index = 0; Index < FMath::Min(MaxExamples, Entries.Num()); ++Index)
		{
			const auto& Event = Entries[Index].Event;
			Result += FString::Printf(TEXT("%s-%d-%llu-%u,"), Queue, int32(Event.Type),
				Event.Address.Key(), Event.StampMs);
		}
	};
	Append(M_Deaths, TEXT("death"));
	Append(M_Protected, TEXT("protected"));
	Append(M_Heap, TEXT("scheduled"));
	Append(M_Held, TEXT("held"));
	return Result;
}
