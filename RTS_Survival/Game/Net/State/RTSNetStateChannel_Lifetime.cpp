// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "../Orders/RTSOrderSession.h"
#include "../Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/Events/RTSNetFeedback.h"
#include "RTS_Survival/Game/Net/Events/RTSNetMapIds.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeFight.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/Net/Events/RTSNetHostEvents.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeGateProbes.h"
#include "RTS_Survival/Game/Players/RTSLocalViewer.h"

#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Engine/ActorChannel.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientDeaths.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/PackageMapClient.h"
#include "Misc/CommandLine.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostRuntimeActors.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannelPrivate.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/Player/CPPController.h"

void ARTSNetStateChannel::CheckMapIds()
{
	if (bM_MapReady || bM_MapMismatch || bM_HasWireMismatch)
	{
		return;
	}
	auto* const Table = FRTSNetMapIds::Get(GetWorld());
	if (not Table)
	{
		if (bM_IsHostSide)
		{
			M_MapCount = -2;
			ForceNetUpdate();
		}
		else if (FRTSNetRole::GetIsConnectedClient(*this))
		{
			ServerReportWireMismatch(FRTSNetWireSetup::CurrentProtocolVersion, uint8(ERTSNetWireVerdict::MapIds));
		}
		HandleStreamVerdict(uint8(ERTSNetWireVerdict::MapIds));
		return;
	}
	if (Table->Count == INDEX_NONE)
	{
		return;
	}
	if (bM_IsHostSide)
	{
		M_MapCount = Table->Count;
		M_MapChecksum = Table->Checksum;
		bM_MapReady = Table->Count >= 0;
		bM_MapMismatch = not bM_MapReady;
		ForceNetUpdate();
		return;
	}
	if (M_MapCount == INDEX_NONE || not FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		return;
	}
	bM_MapReady = M_MapCount >= 0 && M_MapCount == Table->Count && M_MapChecksum == Table->Checksum;
	Table->bVerified = bM_MapReady;
	if (not bM_MapReady)
	{
		bM_MapMismatch = true;
		Table->bRejected = true;
		if (auto* const Ledger = FRTSNetDeathLedger::Get(GetWorld()))
		{
			const auto Keys = Ledger->Expected.Array();
			for (const uint64 Key : Keys)
			{
				if ((Key & 3) == uint8(ERTSNetAddressKind::Map))
				{
					Ledger->Complete({Key >> 2, ERTSNetAddressKind::Map});
				}
			}
		}
		++M_Stats.MapFailures;
		UE_LOG(LogTemp, Error, TEXT("RTS_NET_SMOKE MAP_IDS_FAILED mismatch host=%d/%08x client=%d/%08x"),
			M_MapCount, M_MapChecksum, Table->Count, Table->Checksum);
		ServerReportWireMismatch(FRTSNetWireSetup::CurrentProtocolVersion, uint8(ERTSNetWireVerdict::MapIds));
	}
}

bool ARTSNetStateChannel::HoldDyingPawn(AActor& Actor)
{
	if (not CanCollectEvents())
	{
		return false;
	}
	for (auto& Pair : M_PawnDeaths)
	{
		if (Pair.Value.Notified.Get() == &Actor)
		{
			Pair.Value.Body = &Actor;
			return true;
		}
	}
	return false;
}

void ARTSNetStateChannel::ServerPawnDeathPlayed_Implementation(const uint64 PawnId, const bool bPlayed)
{
	FPawnDeathWait Wait;
	if (not bM_IsHostSide || not M_PawnDeaths.RemoveAndCopyValue(PawnId, Wait))
	{
		return;
	}
	if (not bPlayed)
	{
		++M_Stats.UnknownPawnDeaths;
	}
	if (AActor* const Body = Wait.Body.Get())
	{
		Body->SetLifeSpan(FRTSNetDeathLedger::PawnTailSeconds);
	}
}

void ARTSNetStateChannel::ReleaseDyingPawns()
{
	for (const auto& Pair : M_PawnDeaths)
	{
		if (AActor* const Body = Pair.Value.Body.Get(); Body)
		{
			Body->SetLifeSpan(FRTSNetDeathLedger::PawnTailSeconds);
		}
	}
	M_PawnDeaths.Reset();
}

AActor* ARTSNetStateChannel::ResolveSoldier(const FRTSNetEvent& Event, bool& bExpected, const FRTSNetDeathLedger* Ledger) const
{
	const auto& Table = M_ClientSquads.GetTable();
	const uint32 Current = M_ClientSquads.GetRosterGeneration();
	const int64 Generation = FRTSNetRosterGeneration::FromWire(Event.Generation, Current);
	FRTSNetSquadSlotId Slot;
	if (Event.Type == ERTSNetEventType::Death)
	{
		if (AActor* const Retained = Ledger ? Ledger->FindDeathBody(Event) : nullptr)
		{
			return Retained;
		}
		if (M_ClientSquads.LostExpectedBody(Event.Address.Id))
		{
			bExpected = false;
			return nullptr;
		}
	}
	bExpected = false;
	if (not FRTSNetSquadSlotId::TryFromUnitId(FRTSNetUnitId{Event.Address.Id}, Slot))
	{
		return nullptr;
	}
	const int32 Index = Table.FindIndex(Slot);
	if (Index >= 0 && Index < Table.Num())
	{
		const auto& Soldier = Table.GetSoldier(Index);
		const bool bMarked = Event.Type == ERTSNetEventType::Death && Soldier.bDeathExpected;
		if (not bMarked && (Generation > Current || Generation < Soldier.JoinedGeneration))
		{
			bExpected = Generation > Current || Event.Type == ERTSNetEventType::Death;
			return nullptr;
		}
		bExpected = not Soldier.bDeathPlayed && not M_ClientSquads.ClassFailed(Soldier.ClassIndex);
		return Cast<AActor>(Soldier.Puppet.Get());
	}
	// Every emitted soldier death has a reliable expectation. Wait for its stay or
	// the explicit never-built verdict, even when the low generation byte wrapped.
	bExpected = Generation > Current || Event.Type == ERTSNetEventType::Death;
	return bExpected ? nullptr : FRTSNetClientDeaths::FindDeparted(*GetWorld(), Event.Address, Generation);
}

void ARTSNetStateChannel::ResolveDepartedRuntime(const FRTSNetEvent& Event, FRTSNetEventTarget& Target) const
{
	if (Target.bGone)
	{
		Target.Actor = FRTSNetClientDeaths::FindDeparted(*GetWorld(), Event.Address, 0);
		Target.bGone = not IsValid(Target.Actor);
	}
}

FRTSNetEventTarget ARTSNetStateChannel::ResolveEvent(const FRTSNetEvent& Event, const bool bLiveOnly) const
{
	FRTSNetEventTarget Target;
	UWorld* const World = GetWorld();
	if (Event.Address.Id == 0 || not FRTSNetRole::GetIsConnectedClient(World))
	{
		return Target;
	}
	const auto* const Driver = World->GetNetDriver();
	FNetworkGUID Guid;
	Guid.ObjectId = Event.Address.Id;
	switch (Event.Address.Kind)
	{
	case ERTSNetAddressKind::Pawn:
	{
		if (Driver->GuidCache.IsValid())
		{
			Target.Actor = Cast<AActor>(Driver->GuidCache->GetObjectFromNetGUID(Guid, true));
			// A missing registration may arrive later. Also check closed and previously mapped identities below.
			Target.bGone = not Target.Actor && Driver->GuidCache->IsGUIDBroken(Guid, false);
		}
		if (auto* const Ledger = FRTSNetDeathLedger::Get(World))
		{
			if (IsValid(Target.Actor))
			{
				Ledger->SeenPawns.Add(Event.Address.Id, Target.Actor);
			}
			else if (not bLiveOnly)
			{
				Target.Actor = Ledger->SeenPawns.FindRef(Event.Address.Id).Get();
				Target.bGone = not Target.Actor && (Target.bGone || Ledger->MissingPawnIsGone(Event.Address));
			}
		}
		if (not bLiveOnly)
		{
			ResolveDepartedRuntime(Event, Target);
		}
		break;
	}
	case ERTSNetAddressKind::Soldier:
		Target.Actor = ResolveSoldier(Event, Target.bExpected, FRTSNetDeathLedger::Get(World));
		// This stay has ended or the puppet class failed permanently.
		Target.bGone = not Target.bExpected && not Target.Actor;
		break;
	case ERTSNetAddressKind::Runtime:
		Target.Actor = M_ClientWorld.GetRuntimeActors().FindEventTarget(uint32(Event.Address.Id), Target.bGone, Target.bExpected);
		if (not Target.Actor && not Target.bExpected)
		{
			const auto* const Ledger = FRTSNetDeathLedger::Get(World);
			Target.bGone |= Ledger && Ledger->MissingRuntimeIsGone(Event.Address);
		}
		if (not bLiveOnly)
		{
			ResolveDepartedRuntime(Event, Target);
		}
		break;
	case ERTSNetAddressKind::Map:
		Target.Actor = (bM_MapReady || bLiveOnly) ? FRTSNetMapIds::Resolve(*World, uint32(Event.Address.Id)) : nullptr;
		Target.bGone = bM_MapMismatch || (bM_MapReady && Target.Actor == nullptr);
		Target.bExpected = not bM_MapReady && not bM_MapMismatch;
		if (not bLiveOnly && not bM_MapMismatch)
		{
			ResolveDepartedRuntime(Event, Target);
		}
		break;
	}
	Target.bWait = not Target.bGone && not IsValid(Target.Actor);
	if (Event.Type == ERTSNetEventType::BehaviourFeedback && not Target.bGone)
	{
		// The class hint and the first visible frame can trail the datagram.
		// Retry only within the original cosmetic lifetime.
		Target.bWait = Target.bWait || not FRTSNetFeedback::GuestAttachment(Target.Actor)
			|| not M_ClientWorld.Feedback.Resolve(Event);
	}
	return Target;
}

bool ARTSNetStateChannel::CanCollectEvents() const
{
	return not ReturnBlocked() && bM_EventsEnabled && bM_IsHostSide && (bM_HasClientAnswered || bM_ControlReady) && not bM_HasWireMismatch
		&& GetNetConnection() != nullptr;
}

void ARTSNetStateChannel::CheckPawnWaits(const double Now)
{
	for (auto It = M_PawnDeaths.CreateIterator(); It; ++It)
	{
		if (Now < It.Value().Deadline)
		{
			continue;
		}
		if (AActor* const Body = It.Value().Body.Get())
		{
			// Leave a detached local presentation for a delayed Death.
			Body->FlushNetDormancy();
			Body->TearOff();
			Body->SetLifeSpan(FRTSNetDeathLedger::PawnTailSeconds);
		}
		ClientPawnReleased(It.Key());
		++M_Stats.PawnWaitTimeouts;
		UE_LOG(LogTemp, Warning, TEXT("RTS_NET_SMOKE PAWN_WAIT_TIMEOUT key=%llu"), It.Key());
		It.RemoveCurrent();
	}
}

void ARTSNetStateChannel::AnswerDeath(const FRTSNetEvent& Event, const bool bPlayed)
{
	if (Event.Type != ERTSNetEventType::Death || not FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (Event.Address.Kind == ERTSNetAddressKind::Soldier && not bPlayed)
	{
#if RTS_WITH_MAP_TESTS
		if (M_ClientSquads.LostExpectedBody(Event.Address.Id))
		{
			FRTSNetSmokeFight::AbsentDeath(*GetWorld(), Event);
		}
#endif
		M_ClientSquads.ConsumeAbsentDeath(Event.Address.Id);
	}
	if (Event.Address.Kind != ERTSNetAddressKind::Soldier)
	{
		ServerPawnDeathPlayed(Event.Address.Key(), bPlayed);
	}
}

void ARTSNetStateChannel::ClientPawnReleased_Implementation(const uint64 Key)
{
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	auto* const Ledger = FRTSNetDeathLedger::Get(GetWorld());
	if (not Ledger)
	{
		return;
	}
	FRTSNetEvent Death;
	Death.Type = ERTSNetEventType::Death;
	Death.Address = {Key >> 2, ERTSNetAddressKind(Key & 3)};
	AActor* Body = ResolveEvent(Death).Actor;
	if (not Body && Death.Address.Kind == ERTSNetAddressKind::Pawn)
	{
		const auto& Table = M_ClientUnits.GetTable();
		const int32 Index = Table.FindUnitIndex(FRTSNetUnitId{Death.Address.Id});
		if (Index != INDEX_NONE)
		{
			Body = Cast<AActor>(Table.GetUnit(Index).BoundObject.Get());
		}
	}
	Ledger->ReleasePawn(Key, Body);
}

bool ARTSNetStateChannel::ReturnBlocked() const
{
	const auto* Context = FRTSMatchStart::Find(GetWorld());
	return Context && Context->Resume && (Context->Resume->Blocked() || Context->Channel.Get() != this);
}

FRTSNetAddress ARTSNetStateChannel::EventAddress(const AActor& Actor) const
{
	return bM_EventsEnabled ? OrderAddress(Actor) : FRTSNetAddress();
}

FRTSNetEvent ARTSNetStateChannel::CurrentOrderQuery(const FRTSNetAddress Address) const
{
	FRTSNetEvent Query;
	Query.Address = Address;
	// Layout and orders refer to the current stay. Only recorded events carry a historical generation.
	Query.Generation = FRTSNetRosterGeneration::ToWire(M_ClientSquads.GetRosterGeneration());
	return Query;
}

AActor* ARTSNetStateChannel::OrderActor(const FRTSNetAddress Address) const
{
	if (Address.Kind == ERTSNetAddressKind::Map)
	{
		const auto* const Context = FRTSMatchStart::Find(GetWorld());
		if (Context && Context->Orders && Context->Channel.Get() == this)
		{
			auto* const Placed = Context->Orders->Resolver.MapActors.FindRef(uint32(Address.Id)).Get();
			return Placed && not Placed->IsActorBeingDestroyed() ? Placed : nullptr;
		}
	}
	const auto Target = ResolveEvent(CurrentOrderQuery(Address), true);
	return not Target.bGone && not Target.bWait && IsValid(Target.Actor)
		&& not Target.Actor->IsActorBeingDestroyed() ? Target.Actor : nullptr;
}
