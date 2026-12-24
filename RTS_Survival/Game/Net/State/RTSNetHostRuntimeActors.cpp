// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetHostRuntimeActors.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderLines.h"
#include "RTS_Survival/Game/Net/Smoke/M3/RTSSlotSmoke.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Buildings/BarbedWireLine/RTSBarbedWireLine.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/RTSNetRuntimeActorNotes.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostWorld.h"
#include "RTS_Survival/Game/Net/State/RTSNetMatchBootstrap.h"
#include "RTS_Survival/Game/Net/State/RTSNetRuntimeActorKinds.h"
#include "RTS_Survival/Game/Net/State/RTSNetWorldRecords.h"

namespace RTSNetHostRuntimeActorsPrivate
{
	/**
	 * @return The kind the class of an actor gives it. Asked with the class default object: the tests of the
	 * actor itself (came with the map, replicated, seeded, an attachment) are made when the actor is read.
	 */
	ERTSNetRuntimeActorKind ClassifyClass(const UClass& Class)
	{
		const AActor* const DefaultActor = Cast<AActor>(Class.GetDefaultObject(false));
		return DefaultActor != nullptr ? FRTSNetRuntimeActorKinds::ClassifySpawned(*DefaultActor) : ERTSNetRuntimeActorKind::None;
	}
}

FRTSNetHostRuntimeActors* FRTSNetHostRuntimeActors::Find(const UWorld* World)
{
	if (not FRTSNetRole::GetIsNetworkedMatch(World) || FRTSNetRole::GetIsConnectedClient(World))
	{
		return nullptr;
	}
	const UGameInstance* const GameInstance = World->GetGameInstance();
	URTSNetMatchBootstrap* const Bootstrap = GameInstance != nullptr ? GameInstance->GetSubsystem<URTSNetMatchBootstrap>() : nullptr;
	return Bootstrap != nullptr ? Bootstrap->FindRuntimeActorsOf(World) : nullptr;
}

void FRTSNetHostRuntimeActors::StartMatch(UWorld& World)
{
	*this = FRTSNetHostRuntimeActors();
	// What the host made between the load of the map and its own login.
	for (TActorIterator<AActor> It(&World); It; ++It)
	{
		if (not It->IsNetStartupActor())
		{
			OnActorSpawned(**It);
		}
	}
}

ERTSNetRuntimeActorKind FRTSNetHostRuntimeActors::GetKindOfClass(const UClass& Class)
{
	const FObjectKey ClassKey(&Class);
	if (const ERTSNetRuntimeActorKind* const Known = M_KindsByClass.Find(ClassKey))
	{
		return *Known;
	}
	const ERTSNetRuntimeActorKind Kind = RTSNetHostRuntimeActorsPrivate::ClassifyClass(Class);
	M_KindsByClass.Add(ClassKey, Kind);
#if RTS_WITH_MAP_TESTS
	const auto* const Sample = Cast<AActor>(Class.GetDefaultObject(false));
	const bool bIsSentByEngine = Sample && Sample->GetIsReplicated();
	if (Kind == ERTSNetRuntimeActorKind::None && not bIsSentByEngine)
	{
		// Read after a match: a class here that a player can see is one the client misses.
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_UNTOLD class=%s"), *Class.GetPathName());
	}
#endif
	return Kind;
}

void FRTSNetHostRuntimeActors::OnActorSpawned(AActor& Actor)
{
	if (GetKindOfClass(*Actor.GetClass()) == ERTSNetRuntimeActorKind::None || Actor.ActorHasTag(FRTSNetPoolSlots::CrystalTag()))
	{
		return;
	}
	++M_Stats.SpawnsOfToldClasses;
	FPending& Pending = M_Pending.FindOrAdd(FObjectKey(&Actor));
	Pending.Actor = &Actor;
}

void FRTSNetHostRuntimeActors::OnActorDestroyed(const AActor& Actor)
{
	const FObjectKey Key(&Actor);
	M_Stats.GoneBeforeRead += M_Pending.Remove(Key);
	Forget(Key);
}

void FRTSNetHostRuntimeActors::Forget(const FObjectKey& Key)
{
	FTracked Tracked;
	if (not M_Tracked.RemoveAndCopyValue(Key, Tracked))
	{
		return;
	}
	M_Noted.Remove(Key);
	M_Timed.RemoveSingleSwap(Key);
	M_Ledger.RemoveActor(Tracked.Id);
	M_SweepKeys.RemoveAtSwap(Tracked.SweepIndex, 1, EAllowShrinking::No);
	if (M_SweepKeys.IsValidIndex(Tracked.SweepIndex))
	{
		M_Tracked.FindChecked(M_SweepKeys[Tracked.SweepIndex]).SweepIndex = Tracked.SweepIndex;
	}
}

void FRTSNetHostRuntimeActors::SweepDeadActors()
{
	constexpr int32 MaxChecksPerFrame = 8;
	const int32 Checks = FMath::Min(MaxChecksPerFrame, M_SweepKeys.Num());
	for (int32 CheckIndex = 0; CheckIndex < Checks && not M_SweepKeys.IsEmpty(); ++CheckIndex)
	{
		M_SweepIndex %= M_SweepKeys.Num();
		const FObjectKey Key = M_SweepKeys[M_SweepIndex];
		if (M_Tracked.FindChecked(Key).Actor.Get() == nullptr)
		{
			Forget(Key);
			continue;
		}
		++M_SweepIndex;
	}
}

void FRTSNetHostRuntimeActors::NoteLookChanged(const AActor& Actor)
{
	// An actor that is still waiting for its first read is read whole then.
	if (M_Tracked.Contains(FObjectKey(&Actor)))
	{
		M_Noted.Add(FObjectKey(&Actor));
		++M_Stats.Notes;
	}
}

void FRTSNetHostRuntimeActors::NoteActorOfKind(AActor& Actor, const ERTSNetRuntimeActorKind Kind)
{
	if (M_Tracked.Contains(FObjectKey(&Actor)))
	{
		return;
	}
	++M_Stats.Notes;
	FPending& Pending = M_Pending.FindOrAdd(FObjectKey(&Actor));
	Pending.Actor = &Actor;
	Pending.NotedKind = Kind;
}

void FRTSNetHostRuntimeActors::NoteMapActorOwner(const AActor& MapActor, const uint8 OwningPlayer)
{
	if (not MapActor.IsNetStartupActor() && not FRTSSlotSmoke::IsGeneratedCapture(MapActor))
	{
		return;
	}
	if (not FRTSNetWorldRules::GetIsInLevelNamedAlikeOnBothSides(MapActor))
	{
		++M_Stats.OwnersNotToldForLevel;
		return;
	}
	++M_Stats.Notes;
	const FRTSNetMapActorKey Key = FRTSNetWorldRules::MakeMapActorKey(MapActor);
	M_Ledger.SetMapActorOwner(Key.LevelPackage, Key.ActorName, OwningPlayer);
}

uint32 FRTSNetHostRuntimeActors::FindId(const AActor& Actor) const
{
	const AActor& Owner = FRTSNetRuntimeActorKinds::AddressOwner(Actor);
	const FTracked* const Tracked = M_Tracked.Find(FObjectKey(&Owner));
	// A burst can happen after sight was lost but before the next position sample.
	if (Tracked && Tracked->Kind == ERTSNetRuntimeActorKind::TrenchPosition
		&& not FRTSNetRuntimeActorKinds::CanSendPosition(Owner))
	{
		return 0;
	}
	return Tracked != nullptr ? Tracked->Id : 0;
}

void FRTSNetHostRuntimeActors::ForEachTracked(
	const TFunctionRef<void(const AActor& Actor, uint32 Id, ERTSNetRuntimeActorKind Kind)> Visit) const
{
	for (const TPair<FObjectKey, FTracked>& Pair : M_Tracked)
	{
		AActor* const Actor = Pair.Value.Actor.Get();
		if (not Actor || Pair.Value.Id == 0 || (Pair.Value.Kind == ERTSNetRuntimeActorKind::TrenchPosition
			&& not FRTSNetRuntimeActorKinds::CanSendPosition(*Actor)))
		{
			continue;
		}
		Visit(*FRTSNetRuntimeActorKinds::EventTarget(Actor), Pair.Value.Id, Pair.Value.Kind);
	}
}

void FRTSNetHostRuntimeActors::TakeIn(AActor& Actor, const ERTSNetRuntimeActorKind NotedKind, const double NowSeconds)
{
	if (M_Tracked.Contains(FObjectKey(&Actor)))
	{
		return;
	}
	// With the actor itself now: one that came with the map, that the engine replicates, that both sides
	// spawn from the map's data or that an expansion spawned onto itself is not told.
	ERTSNetRuntimeActorKind Kind = FRTSNetRuntimeActorKinds::ClassifySpawned(Actor);
	if (NotedKind != ERTSNetRuntimeActorKind::None
		&& not Actor.IsNetStartupActor() && not Actor.GetIsReplicated())
	{
		Kind = NotedKind;
	}
	// With the plain-actor switch of slice 4 the engine sends these; told twice they would stand twice.
	const bool bIsSentByEngine = FRTSNetHostPlainActors::GetIsEnabled() && FRTSNetHostPlainActors::GetIsPlainActor(Actor);
	if (Kind == ERTSNetRuntimeActorKind::None || bIsSentByEngine)
	{
		return;
	}
	FTracked& Tracked = M_Tracked.Add(FObjectKey(&Actor));
	Tracked.SweepIndex = M_SweepKeys.Add(FObjectKey(&Actor));
	Tracked.Actor = &Actor;
	Tracked.Kind = Kind;
	Tracked.FirstReadSeconds = NowSeconds;
	Read(Tracked, NowSeconds);
}

void FRTSNetHostRuntimeActors::Read(FTracked& Tracked, const double NowSeconds)
{
	const AActor* const Actor = Tracked.Actor.Get();
	if (Actor == nullptr)
	{
		return;
	}
	++M_Stats.ActorsRead;
	M_PathNumbers.Reset();
	FRTSNetRuntimeActorReadContext Context;
	Context.Paths.GetNumber = [this](const FString& Path) { return M_Ledger.GetOrAddClass(Path); };
	Context.PathNumbers = &M_PathNumbers;
	if (Tracked.Kind == ERTSNetRuntimeActorKind::TrenchPosition && IsValid(Actor->GetOwner()))
	{
		Context.ParentId = FindId(*Actor->GetOwner());
	}
	Context.AgeSeconds = NowSeconds - Tracked.FirstReadSeconds;
	FRTSNetRuntimeActorState State;
	const double ReadAgainSeconds = FRTSNetRuntimeActorKinds::ReadState(*Actor, Tracked.Kind, Context, State);
	if (State.Extra.Num() > FRTSNetRuntimeActorWire::MaxExtraBytes
		&& not ((Tracked.Kind == ERTSNetRuntimeActorKind::FieldTrench || Tracked.Kind == ERTSNetRuntimeActorKind::BarrierLine)
			&& FRTSOrderLines::IsExtended(State.Extra)))
	{
		// More than a record carries: the actor is told without its extra rather than not at all.
		State.Extra.Reset();
		M_PathNumbers.Reset();
	}
	Publish(Tracked, *Actor, State);
	const bool bWasTimed = Tracked.NextReadSeconds > 0.0;
	Tracked.NextReadSeconds = ReadAgainSeconds > 0.0 ? NowSeconds + ReadAgainSeconds : 0.0;
	const bool bIsTimed = Tracked.NextReadSeconds > 0.0;
	if (bIsTimed && not bWasTimed)
	{
		M_Timed.Add(FObjectKey(Actor));
	}
	else if (bWasTimed && not bIsTimed)
	{
		M_Timed.RemoveSingleSwap(FObjectKey(Actor));
	}
}

void FRTSNetHostRuntimeActors::Publish(FTracked& Tracked, const AActor& Actor, const FRTSNetRuntimeActorState& State)
{
	// Withdraw the address too. A hidden copy must not keep receiving aim or bursts through its old id.
	if (State.bIsHidden && (Tracked.Kind == ERTSNetRuntimeActorKind::CargoTrain
		|| Tracked.Kind == ERTSNetRuntimeActorKind::TrenchPosition || Tracked.Kind == ERTSNetRuntimeActorKind::Follower
		|| Tracked.Kind == ERTSNetRuntimeActorKind::PlannedSite))
	{
		M_Ledger.RemoveActor(Tracked.Id);
		Tracked.Id = 0;
		return;
	}
	if (Tracked.Id == 0)
	{
		const uint32 ClassNumber = M_Ledger.GetOrAddClass(Actor.GetClass()->GetPathName());
		Tracked.Id = M_Ledger.AddActor(Tracked.Kind, ClassNumber, State, &M_PathNumbers);
		FRTSNetRuntimeActorKinds::Proof(Actor, State, nullptr);
		return;
	}
	const auto* const Previous = M_Ledger.Find(Tracked.Id);
	FRTSNetRuntimeActorKinds::Proof(Actor, State, Previous ? &Previous->State : nullptr);
	M_Ledger.SetState(Tracked.Id, State, &M_PathNumbers);
}

void FRTSNetHostRuntimeActors::DrainPending(const double NowSeconds)
{
	// Taking in reads, and a read never spawns: the list does not grow under the loop.
	TMap<FObjectKey, FPending> Pending = MoveTemp(M_Pending);
	M_Pending.Reset();
	for (const auto& Pair : Pending)
	{
		const FPending& Entry = Pair.Value;
		AActor* const Actor = Entry.Actor.Get();
		if (Actor == nullptr || Actor->IsActorBeingDestroyed())
		{
			++M_Stats.GoneBeforeRead;
			continue;
		}
		if (not Actor->HasActorBegunPlay())
		{
			// Spawned deferred and not finished yet: looked at again next frame.
			M_Pending.Add(Pair.Key, Entry);
			continue;
		}
		TakeIn(*Actor, Entry.NotedKind, NowSeconds);
	}
}

void FRTSNetHostRuntimeActors::Update(const double NowSeconds)
{
	if (M_LastUpdateFrame == GFrameCounter)
	{
		return;
	}
	M_LastUpdateFrame = GFrameCounter;
	SweepDeadActors();
	if (not M_Pending.IsEmpty())
	{
		DrainPending(NowSeconds);
	}
	if (not M_Noted.IsEmpty())
	{
		for (const FObjectKey& Key : M_Noted)
		{
			if (FTracked* const Tracked = M_Tracked.Find(Key))
			{
				Read(*Tracked, NowSeconds);
			}
		}
		M_Noted.Reset();
	}
	// Backwards: a read can take the actor off the list.
	for (int32 Index = M_Timed.Num() - 1; Index >= 0; --Index)
	{
		FTracked* const Tracked = M_Tracked.Find(M_Timed[Index]);
		if (Tracked == nullptr)
		{
			M_Timed.RemoveAtSwap(Index);
			continue;
		}
		if (NowSeconds >= Tracked->NextReadSeconds)
		{
			++M_Stats.TimedReads;
			Read(*Tracked, NowSeconds);
		}
	}
}

void FRTSNetRuntimeActorNotes::NoteLookChangedInMatch(const AActor& Actor)
{
	if (FRTSNetHostRuntimeActors* const Watch = FRTSNetHostRuntimeActors::Find(Actor.GetWorld()))
	{
		Watch->NoteLookChanged(Actor);
	}
}

void FRTSNetRuntimeActorNotes::NoteRemnantSpawnedInMatch(AActor& Remnant)
{
	if (FRTSNetHostRuntimeActors* const Watch = FRTSNetHostRuntimeActors::Find(Remnant.GetWorld()))
	{
		Watch->NoteActorOfKind(Remnant, ERTSNetRuntimeActorKind::Remnant);
	}
}

void FRTSNetRuntimeActorNotes::NoteLineConstructionStartedInMatch(AActor& Line)
{
	FRTSNetHostRuntimeActors* const Watch = FRTSNetHostRuntimeActors::Find(Line.GetWorld());
	if (Watch == nullptr)
	{
		return;
	}
	if (Line.IsA(ARTSFieldTrench::StaticClass()))
	{
		Watch->NoteActorOfKind(Line, ERTSNetRuntimeActorKind::FieldTrench);
	}
	else if (Line.IsA(ARTSBarbedWireLine::StaticClass()))
	{
		Watch->NoteActorOfKind(Line, ERTSNetRuntimeActorKind::BarrierLine);
	}
}

void FRTSNetRuntimeActorNotes::NoteMapActorOwnerInMatch(const AActor& MapActor, const uint8 OwningPlayer)
{
	if (FRTSNetHostRuntimeActors* const Watch = FRTSNetHostRuntimeActors::Find(MapActor.GetWorld()))
	{
		Watch->NoteMapActorOwner(MapActor, OwningPlayer);
	}
}
