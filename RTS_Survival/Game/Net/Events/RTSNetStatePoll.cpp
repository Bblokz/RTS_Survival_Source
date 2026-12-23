// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/Events/RTSNetStateSender.h"

#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "GameFramework/Actor.h"

void FRTSNetStateSender::BeginPoll(const uint32 Stamp)
{
	M_Stamp = Stamp;
	constexpr uint32 SoldierIntervalMs = 100;
	bM_ReadSoldiers = M_Pass == 0 || Stamp - M_LastSoldierPassMs >= SoldierIntervalMs;
	if (bM_ReadSoldiers)
	{
		M_LastSoldierPassMs = Stamp;
	}
	++M_Pass;
}

bool FRTSNetStateSender::Seated(const FRTSNetEvent& Event)
{
	constexpr uint8 HasActivity = 128;
	constexpr uint8 SeatedActivity = 9;
	const int32 Offset = 1 + ((Event.Body[0] >> 2) & 1) + ((Event.Body[0] >> 3) & 1);
	return (Event.Body[0] & HasActivity) && Event.Size > Offset + 1 && (Event.Body[Offset] >> 4) == SeatedActivity;
}

bool FRTSNetStateSender::Poll(const AActor& Actor, const FRTSNetAddress Address, const bool bSquadPass)
{
	if (not Address.Id || not Address.IsWellFormed())
	{
		return false;
	}
	FSource& Source = M_Sources.FindOrAdd(FRTSNetSourceKey{Address.Key()});
	const FObjectKey Identity(&Actor);
	if (Source.Pass && Source.Identity != Identity)
	{
		Forget(Address);
		Source = FSource();
	}
	const bool bNew = not Source.Pass;
	Source.Pass = M_Pass;
	if (bNew)
	{
		Source.Identity = Identity;
		Source.Address = Address;
	}
	const bool bSoldier = Address.Kind == ERTSNetAddressKind::Soldier;
	Source.bSquadCadence = bSquadPass || bSoldier;
	constexpr uint32 LookIntervalMs = 100;
	constexpr uint32 OffscreenMs = 250;
	constexpr uint32 IdleOffscreenMs = 500;
	// SetShortState stores a one-byte zero stance with just its length in the high byte.
	constexpr uint64 IdleStance = uint64(1) << 56;
	const uint32 Age = M_Stamp - Source.LastLookMs;
	if (bNew || Age >= LookIntervalMs)
	{
		// Recheck visibility on every eligible pass. A turn of the camera, damage or fire
		// wakes an idle source immediately without waiting for the offscreen safety read.
		const bool bActive = bSoldier ? Source.LastStance != IdleStance : Source.bMounts && Source.bActiveMount;
		const bool bDue = Source.bChanged || Source.bSeated || Age >= (bActive ? OffscreenMs : IdleOffscreenMs)
			|| M_View.GetIsWatched(Actor.GetActorLocation());
		if (bDue)
		{
			const int32 Components = bSoldier ? 0 : Actor.GetComponents().Num();
			const bool bDiscover = bNew || Components != Source.ComponentCount || M_Stamp >= Source.NextDiscoveryMs;
			Source.ComponentCount = Components;
			ReadFields(Actor, Source, bDiscover);
			Source.bSeated = bSoldier && ReadSoldier(Actor, Source);
		}
	}
	// A target address tracks the drawn target continuously. Only loop transitions and fresh triggers
	// need the intermediate 50 ms sample. Do not repack the same target every half pass.
	const bool bMountDue = Source.bMounts && (Source.bActiveMount || Source.bChanged
		|| Source.LastLookMs == M_Stamp || M_Stamp - Source.LastMountMs >= IdleOffscreenMs);
	if (not Source.bSquadCadence && not bM_MountsClosed && (bM_FinalAim || bMountDue))
	{
		Source.LastMountMs = M_Stamp;
		Source.bMounts = PollMounts(Actor, Source);
	}
	return Source.bSeated;
}

void FRTSNetStateSender::MarkChanged(const FRTSNetAddress Address, const bool bHealth)
{
	if (FSource* const Source = M_Sources.Find(FRTSNetSourceKey{Address.Key()}))
	{
		Source->bChanged = true;
		Source->bHealthDirty |= bHealth;
		Source->bMounts = true;
	}
}

void FRTSNetStateSender::ReadFields(const AActor& Actor, FSource& Source, const bool bDiscover)
{
	// Spread component rediscovery and the safety read for changes bypassing the health widget hook.
	constexpr uint32 RefreshMs = 1000;
	if (bDiscover)
	{
		Source.NextDiscoveryMs = M_Stamp + RefreshMs - GetTypeHash(Source.Address.Key()) % (RefreshMs / 2);
		FMemory::Memzero(Source.Readers);
		Source.bMounts = true;
	}
	Source.LastLookMs = M_Stamp;
	const bool bHealth = bDiscover || Source.bHealthDirty;
	// Soldier Look only carries Health and MaxHealth. The caller still samples the pose.
	const bool bSoldier = Source.Address.Kind == ERTSNetAddressKind::Soldier;
	if (bSoldier && not bHealth)
	{
		Source.bChanged = false;
		return;
	}
	constexpr uint32 SlowIntervalMs = 250;
	const bool bSlow = bHealth || Source.bChanged || M_Stamp - Source.LastSlowMs >= SlowIntervalMs;
	if (bSlow)
	{
		Source.LastSlowMs = M_Stamp;
	}
	Source.bChanged = false;
	Source.bHealthDirty = false;
	const auto LastField = bSoldier ? ERTSNetLookField::Shield : ERTSNetLookField::Count;
	const uint8 First = bHealth ? 0 : uint8(ERTSNetLookField::Shield);
	for (uint8 Field = First; Field < uint8(LastField); ++Field)
	{
		const auto Kind = ERTSNetLookField(Field);
		if (not bSlow && (Kind == ERTSNetLookField::Level || Kind == ERTSNetLookField::Modules
			|| Kind == ERTSNetLookField::Shield || Kind >= ERTSNetLookField::Experience))
		{
			continue;
		}
		// A squad's reinforcement bar lasts two seconds. Waiting for the next rediscovery would eat half of it.
		const bool bMayStartNow = Kind == ERTSNetLookField::Timer && bSlow && not bSoldier;
		if (bDiscover || Source.Readers[Field] || bMayStartNow)
		{
			PollLook(Actor, Source.Address, ERTSNetLookField(Field), Source);
		}
	}
}

bool FRTSNetStateSender::ReadSoldier(const AActor& Actor, FSource& Source)
{
	const auto Address = Source.Address;
	const auto Reader = FRTSNetSoldierStateFns::Get().Read;
	if (not Reader)
	{
		return false;
	}
	FRTSNetEvent Event;
	Event.Type = ERTSNetEventType::SoldierState;
	Event.Address = Address;
	constexpr int32 MaxSoldierBytes = 5;
	const int32 Size = Reader(Actor, FRTSNetSoldierStateFns::PresentationTarget, MakeArrayView(Event.Body, MaxSoldierBytes));
	if (Size <= 0 || Size > MaxSoldierBytes)
	{
		return false;
	}
	Event.Size = uint8(Size);
	return SetShortState(Event, Source.LastStance) && Seated(Event);
}

bool FRTSNetStateSender::SetShortState(const FRTSNetEvent& Event, uint64& LastValue)
{
	constexpr int32 SizeShift = 56;
	if (Event.Size >= sizeof(uint64))
	{
		LastValue = 0;
		return Set(Event);
	}
	uint64 Value = uint64(Event.Size) << SizeShift;
	FMemory::Memcpy(&Value, Event.Body, Event.Size);
	if (Value == LastValue)
	{
		return true;
	}
	bool bDeferredTurn = false;
	if (not Set(Event, &bDeferredTurn))
	{
		return false;
	}
	// The short cache must describe the retained row, even when a small yaw change is valid.
	// Keep polling the final angle until the sender's one-second coalescing interval expires.
	if (not bDeferredTurn)
	{
		LastValue = Value;
	}
	return true;
}

void FRTSNetStateSender::PollLook(const AActor& Actor, const FRTSNetAddress Address,
                                  const ERTSNetLookField Field, FSource& Source)
{
	const auto Handlers = FRTSNetLookFields::Get(Field);
	if (Handlers.IsEmpty())
	{
		return;
	}
	FRTSNetEvent Event;
	Event.Type = ERTSNetEventType::Look;
	Event.Address = Address;
	constexpr uint8 Extension = 7;
	const uint8 Bit = uint8(Field);
	const int32 Prefix = Bit < Extension ? 1 : 2;
	Event.Body[0] = uint8(1 << FMath::Min(Bit, Extension));
	Event.Body[1] = uint8(1 << FMath::Max(int32(Bit) - int32(Extension), 0));
	const auto Out = MakeArrayView(Event.Body + Prefix, FRTSNetEvent::Capacity - Prefix);
	const int32 First = FMath::Max(0, int32(Source.Readers[Bit]) - 1);
	for (int32 Index = First; Index < Handlers.Num(); ++Index)
	{
		const auto& Handler = Handlers[Index];
		const int32 Size = Handler.Read ? Handler.Read(Actor, Bit, Out) : 0;
		if (Size > 0 && Size <= Out.Num())
		{
			Event.Size = uint8(Prefix + Size);
			Event.StampMs = M_Stamp;
			Source.Readers[Bit] = uint8(Index + 1);
			// A running timer still needs its rate correction even when quantisation repeats a value.
			const bool bRunning = Field == ERTSNetLookField::Timer && (Event.Body[5] || Event.Body[6]);
			if (not bRunning)
			{
				SetShortState(Event, Source.LastLook[Bit]);
				return;
			}
			Source.LastLook[Bit] = 0;
			Set(Event);
			return;
		}
	}
}

bool FRTSNetStateSender::PollMounts(const AActor& Actor, FSource& Source)
{
	const auto Address = Source.Address;
	Source.bActiveMount = false;
	const auto Reader = FRTSNetMountAimFns::Get().Read;
	if (not Reader)
	{
		return false;
	}
	constexpr uint8 MountCount = 8;
	for (uint8 Mount = 0; Mount < MountCount; ++Mount)
	{
		FRTSNetEvent Event;
		Event.Type = ERTSNetEventType::MountAim;
		Event.Address = Address;
		const int32 Size = Reader(Actor, Mount, MakeArrayView(Event.Body));
		if (Size == INDEX_NONE)
		{
			return Mount != 0;
		}
		if (Size <= 0 || Size > Event.Capacity || Event.SubKey() != Mount)
		{
			continue;
		}
		Event.Size = uint8(Size);
		constexpr uint8 GoalOrLoop = 16 | 64;
		Source.bActiveMount |= (Event.Body[0] & GoalOrLoop) != 0;
		SetShortState(Event, Source.LastAim[Mount]);
	}
	return true;
}

void FRTSNetStateSender::EndPoll()
{
	if (not bM_ReadSoldiers)
	{
		return;
	}
	for (auto Iterator = M_Sources.CreateIterator(); Iterator; ++Iterator)
	{
		if (Iterator.Value().Pass != M_Pass)
		{
			Forget(Iterator.Value().Address);
			Iterator.RemoveCurrent();
		}
	}
}
