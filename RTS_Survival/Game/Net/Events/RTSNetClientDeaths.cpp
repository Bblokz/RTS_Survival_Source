// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/Events/RTSNetClientDeaths.h"
#include "RTS_Survival/Game/Net/Vision/RTSVisionBindings.h"
#include "Components/AudioComponent.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeFight.h"

#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Game/Net/State/RTSNetRuntimeActorRecords.h"
#include "Engine/GameInstance.h"
#include "Engine/NetDriver.h"
#include "Engine/NetConnection.h"
#include "EngineUtils.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Net/Events/RTSNetMapIds.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostUnits.h"
#include "Engine/World.h"
#include "Net/Core/PropertyConditions/PropertyConditions.h"
#include "UObject/UnrealType.h"
#include "GameFramework/Pawn.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Game/Net/State/RTSNetMatchBootstrap.h"

FRTSNetDeathLedger* FRTSNetDeathLedger::Get(const UWorld* World)
{
	if (not FRTSNetHostEvents::Requested(World))
	{
		return nullptr;
	}
	auto* const Game = World->GetGameInstance();
	auto* const Bootstrap = Game ? Game->GetSubsystem<URTSNetMatchBootstrap>() : nullptr;
	if (not Bootstrap || (FRTSNetRole::GetIsConnectedClient(World) && not Bootstrap->MapIds.bEventsActive))
	{
		return nullptr;
	}
	return &Bootstrap->Deaths;
}

void FRTSNetDeathLedger::RememberPawn(AActor& Actor, const UNetConnection* Connection)
{
	if (not Connection || not FRTSNetRole::GetIsConnectedClient(Actor))
	{
		return;
	}
	// The initial actor bunch can precede both negotiation and the first movement sample.
	// Keep only a weak identity until the channel enables the ledger.
	auto* const Game = Actor.GetWorld()->GetGameInstance();
	auto* const Boot = Game ? Game->GetSubsystem<URTSNetMatchBootstrap>() : nullptr;
	if (not Boot || not Boot->MapIds.CanCaptureIdentities())
	{
		return;
	}
	const auto Id = FRTSNetHostUnits::GetUnitIdOfActor(*Connection, Actor);
	if (Id.GetIsValid())
	{
		Boot->Deaths.SeenPawns.Add(Id.Value, &Actor);
	}
}

void FRTSNetDeathLedger::ReleasePawn(const uint64 Key, AActor* Actor)
{
	ClosedPawns.Add(Key);
	if (not IsValid(Actor))
	{
		return;
	}
	if ((Key & 3) == uint8(ERTSNetAddressKind::Pawn))
	{
		SeenPawns.Add(Key >> 2, Actor);
	}
	// Tear-off and the reliable release can arrive in either order. The pending
	// Death still owns a live body, even if it is many seconds behind.
	if (M_Played.Contains(Key) && not Playing.Contains(FObjectKey(Actor)))
	{
		// If release wins the race, FinishTornOff must retire this exact body.
		Stopped.Add(FObjectKey(Actor));
		Hide(*Actor);
		if (Actor->GetTearOff())
		{
			Actor->Destroy();
		}
	}
}

void FRTSNetDeathLedger::FinishTornOff(AActor& Actor)
{
	if (not IsValid(&Actor) || not FRTSNetRole::GetIsConnectedClient(Actor))
	{
		return;
	}
	auto* const Ledger = Get(Actor.GetWorld());
	if (not Ledger || Ledger->Playing.Contains(FObjectKey(&Actor)))
	{
		return;
	}
	if (Ledger->Stopped.Contains(FObjectKey(&Actor)))
	{
		Actor.Destroy();
		return;
	}
	// The engine can close the actor channel before the reliable release RPC. Recover
	// the reverse GUID or a movement binding while we still have the exact actor.
	RememberPawn(Actor, Actor.GetWorld()->GetNetDriver()->ServerConnection);
	if (FRTSNetMapIds::Find(Actor) || Ledger->SeenPawns.FindKey(TWeakObjectPtr<AActor>(&Actor)))
	{
		return;
	}
	for (TActorIterator<ARTSNetStateChannel> Channel(Actor.GetWorld()); Channel; ++Channel)
	{
		const auto& Table = Channel->GetClientUnits().GetTable();
		for (int32 Index = 0; Index < Table.Num(); ++Index)
		{
			const auto& Unit = Table.GetUnit(Index);
			if (Unit.BoundObject.Get() == &Actor)
			{
				Ledger->SeenPawns.Add(Unit.UnitId.Value, &Actor);
				return;
			}
		}
	}
	// No identity survived. Never guess a different pawn for the buffered death.
	Hide(Actor);
	Actor.Destroy();
}

bool FRTSNetDeathLedger::IsSoldierDeathBody(const AActor& Actor) const
{
	const auto* const Kind = Playing.Find(FObjectKey(&Actor));
	if (Kind && *Kind == ERTSNetAddressKind::Soldier)
	{
		return true;
	}
	return Departed.ContainsByPredicate([&Actor](const FRTSNetDeparture& Entry)
	{
		return Entry.Address.Kind == ERTSNetAddressKind::Soldier && Entry.Actor.Get() == &Actor;
	});
}

namespace RTSNetRetirementPrivate
{
	void SilenceAndHide(AActor& Actor)
	{
		Actor.Tags.AddUnique(FRTSNetRole::LingeringTag());
		Actor.SetActorHiddenInGame(true);
		Actor.SetActorEnableCollision(false);
		if (auto* const Fog = Actor.FindComponentByClass<UFowComp>())
		{
			Fog->StopForRetirement();
		}
		TInlineComponentArray<UAudioComponent*> Sounds(&Actor);
		for (UAudioComponent* const Sound : Sounds)
		{
			if (IsValid(Sound))
			{
				Sound->Stop();
			}
		}
	}
}

void FRTSNetDeathLedger::Hide(AActor& Actor)
{
	RTSNetRetirementPrivate::SilenceAndHide(Actor);
	TArray<AActor*> Children;
	Actor.GetAttachedActors(Children, true, true);
	for (AActor* const Child : Children)
	{
		if (not IsValid(Child) || (Child->GetParentActor() != &Actor && Child->GetOwner() != &Actor))
		{
			continue;
		}
		RTSNetRetirementPrivate::SilenceAndHide(*Child);
	}
	Actor.SetActorTickEnabled(false);
}

void FRTSNetEventNotes::LingerInMatch(AActor& Actor)
{
	auto* const Host = FRTSNetHostEvents::Find(Actor.GetWorld());
	if (not Actor.GetIsReplicated() || not Actor.IsA<APawn>() || not Host || not Host->HasReader(Actor.GetWorld()))
	{
		Actor.Destroy();
		return;
	}
	// Dormancy can still send one final update. The client hides this retired pawn in its death player.
	const bool bAwaitingPlayback = Host->HoldPawn(Actor);
	if (bAwaitingPlayback)
	{
		static const auto* const Hidden = FindFieldChecked<FProperty>(AActor::StaticClass(), AActor::GetHiddenPropertyName());
		auto& Conditions = UE::Net::Private::FNetPropertyConditionManager::Get();
		Conditions.FindOrCreatePropertyTracker(FObjectKey(&Actor));
		Conditions.SetPropertyActiveOverride(&Actor, Hidden->RepIndex, false);
	}
	Actor.SetNetDormancy(DORM_DormantAll);
	FRTSNetDeathLedger::Hide(Actor);
	// The channel releases this body on playback or tears it off when the host deadline expires.
	Actor.SetLifeSpan(bAwaitingPlayback ? 0.f : FRTSNetDeathLedger::PawnTailSeconds);
}

bool FRTSNetClientDeaths::IsPlaying(const AActor& Actor)
{
	const auto* const Ledger = FRTSNetDeathLedger::Get(Actor.GetWorld());
	return Ledger && FRTSNetRole::GetIsConnectedClient(Actor) && Ledger->Playing.Contains(FObjectKey(&Actor));
}

void FRTSNetClientDeaths::EndActor(AActor& Actor)
{
	auto* const Ledger = FRTSNetDeathLedger::Get(Actor.GetWorld());
	if (not Ledger || not FRTSNetRole::GetIsConnectedClient(Actor))
	{
		return;
	}
	ERTSNetAddressKind Kind;
	if (not Ledger->Playing.RemoveAndCopyValue(FObjectKey(&Actor), Kind))
	{
		return;
	}
	if (Kind == ERTSNetAddressKind::Pawn && not Actor.GetTearOff())
	{
		Ledger->Stopped.Add(FObjectKey(&Actor));
		FRTSNetDeathLedger::Hide(Actor);
		return;
	}
	Actor.Destroy();
}

bool FRTSNetDeathLedger::Hold(AActor& Actor, const FRTSNetAddress Address, const int64 Since, const int64 Until)
{
	auto* const Ledger = Get(Actor.GetWorld());
	if (not Ledger || not FRTSNetRole::GetIsConnectedClient(Actor))
	{
		return false;
	}
	return Ledger->Retain(Actor, Address, Since, Until);
}

bool FRTSNetDeathLedger::Retain(AActor& Actor, const FRTSNetAddress Address, const int64 Since, const int64 Until)
{
	if (Playing.Contains(FObjectKey(&Actor)))
	{
		return true;
	}
	// Expiring pickups, cargo and pre-join removals have no associated event.
	if (Address.Kind != ERTSNetAddressKind::Soldier && not Expected.Contains(Address.Key()))
	{
		return false;
	}
	if (FRTSNetSmokeFight::Enabled())
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIGHT_HOLD key=%llu actor=%u hidden=%d"), Address.Key(), Actor.GetUniqueID(), Actor.IsHidden() ? 1 : 0);
	}
	if (auto* Vision = FRTSVisionBindings::Find(Actor.GetWorld()))
	{
		Vision->Retire(Actor);
	}
	Departed.Add(FRTSNetDeparture{Address, Since, Until, &Actor});
	return true;
}

AActor* FRTSNetClientDeaths::FindDeparted(UWorld& World, const FRTSNetAddress Address, const int64 Generation)
{
	const auto* const Ledger = FRTSNetDeathLedger::Get(&World);
	if (not Ledger || not FRTSNetRole::GetIsConnectedClient(&World))
	{
		return nullptr;
	}
	for (const auto& Entry : Ledger->Departed)
	{
		if (Entry.Matches(Address, Generation))
		{
			return Entry.Actor.Get();
		}
	}
	return nullptr;
}

void FRTSNetDeathLedger::Begin(AActor& Actor, const FRTSNetAddress Address)
{
	if (FRTSNetSmokeFight::Enabled())
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIGHT_DEATH_BEGIN key=%llu actor=%u hidden=%d"), Address.Key(), Actor.GetUniqueID(), Actor.IsHidden() ? 1 : 0);
	}
	if (auto* Vision = FRTSVisionBindings::Find(Actor.GetWorld()))
	{
		Vision->Retire(Actor);
	}
	Playing.Add(FObjectKey(&Actor), Address.Kind);
	if (Address.Kind == ERTSNetAddressKind::Pawn && not Actor.IsA<AAircraftMaster>())
	{
		Stopped.Add(FObjectKey(&Actor));
	}
	Departed.RemoveAllSwap([&Actor](const FRTSNetDeparture& Entry)
	{
		return not Entry.Actor.IsValid() || Entry.Actor.Get() == &Actor;
	});
}

void FRTSNetDeathLedger::Complete(const FRTSNetAddress Address)
{
	Expected.Remove(Address.Key());
	if (Address.Kind == ERTSNetAddressKind::Soldier)
	{
		return;
	}
	M_Played.Add(Address.Key());
	TArray<FWreck> Reveal;
	for (int32 Index = M_Hidden.Num() - 1; Index >= 0; --Index)
	{
		if (M_Hidden[Index].Block.Source.Key() == Address.Key())
		{
			Reveal.Add(M_Hidden[Index]);
			M_Hidden.RemoveAtSwap(Index);
		}
	}
	for (const auto& Wreck : Reveal)
	{
		if (AActor* const Copy = Wreck.Copy.Get())
		{
			ShowOrHold(*Copy, Wreck.Block);
		}
	}
}

void FRTSNetDeathLedger::ShowOrHold(AActor& Copy, const FRTSNetDressingBlock& Block)
{
	if (Expected.Contains(Block.Source.Key()) && not M_Played.Contains(Block.Source.Key()))
	{
		Copy.SetActorHiddenInGame(true);
		M_Hidden.Add(FWreck{&Copy, Block});
		return;
	}
	Dressing.Add(FObjectKey(&Copy), Block);
	Copy.SetActorHiddenInGame(false);
	FRTSNetRemnantDressing::Apply(Copy, Block);
}

int32 FRTSNetDeathLedger::Waiting() const
{
	int32 Count = 0;
	for (const auto& Entry : Departed)
	{
		Count += Entry.Actor.IsValid() ? 1 : 0;
	}
	for (const auto& Wreck : M_Hidden)
	{
		Count += Wreck.Copy.IsValid() ? 1 : 0;
	}
	for (const auto& Entry : Playing)
	{
		if (Entry.Value == ERTSNetAddressKind::Map)
		{
			continue;
		}
		Count += IsValid(Entry.Key.ResolveObjectPtr()) ? 1 : 0;
	}
	return Count;
}

bool FRTSNetWreckWire::Pack(const FRTSNetDressingBlock& Block, TArray<uint8>& Extra)
{
	FRTSNetEvent Payload;
	FRTSNetEventBytes Writer(Payload);
	Writer.Put(Block.Variant);
	Writer.Put(Block.Flags);
	Writer.Put(Block.Seed, 2);
	Writer.Put(Block.Yaw);
	if (not Writer.Address(Block.Source) || Extra.Num() + Payload.Size + 1 > FRTSNetRuntimeActorWire::MaxExtraBytes)
	{
		return false;
	}
	Extra.Append(Payload.Body, Payload.Size);
	Extra.Add(Payload.Size);
	return true;
}

int32 FRTSNetWreckWire::Read(const TConstArrayView<uint8> Extra, FRTSNetDressingBlock& Block)
{
	if (Extra.IsEmpty() || Extra.Last() >= Extra.Num())
	{
		return INDEX_NONE;
	}
	const int32 Start = Extra.Num() - Extra.Last() - 1;
	FRTSNetEventBytes Reader(Extra.GetData() + Start, Extra.Last());
	Block.Variant = uint8(Reader.Take());
	Block.Flags = uint8(Reader.Take());
	Block.Seed = uint16(Reader.Take(2));
	Block.Yaw = uint8(Reader.Take());
	return Reader.ReadAddress(Block.Source) && Reader.Good() && Reader.Used() == Extra.Last() ? Start : INDEX_NONE;
}

bool FRTSNetWreckWire::Append(const AActor& Actor, TArray<uint8>& Extra)
{
	const auto* const Ledger = FRTSNetDeathLedger::Get(Actor.GetWorld());
	const auto* const Block = Ledger ? Ledger->Dressing.Find(FObjectKey(&Actor)) : nullptr;
	if (not Block)
	{
		return false;
	}
	if (not Pack(*Block, Extra))
	{
		UE_LOG(LogTemp, Warning, TEXT("Remnant dressing exceeds Extra for %s"), *Actor.GetName());
		return false;
	}
	return true;
}

AActor* FRTSNetDeathLedger::FindDeathBody(const FRTSNetEvent& Event) const
{
	// A reset can rebase the local generation. Only expected deaths enter Departed.
	AActor* Candidate = nullptr;
	for (const auto& Entry : Departed)
	{
		if (Entry.Address.Key() != Event.Address.Key() || not Entry.Actor.IsValid())
		{
			continue;
		}
		const int64 First = Entry.Since + uint8(Event.Generation - uint8(Entry.Since));
		if (First < Entry.Until)
		{
			return Entry.Actor.Get();
		}
		Candidate = Entry.Actor.Get();
	}
	return Candidate;
}
