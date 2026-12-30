// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/State/RTSNetClientSquads.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeFight.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventWire.h"
#include "RTS_Survival/Game/Net/Events/RTSNetMapIds.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientDeaths.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderSession.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "Engine/AssetManager.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "Engine/NetDriver.h"
#include "Engine/PackageMapClient.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSHostClockEstimate.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace RTSNetClientSquadsPrivate
{
	// A batch of soldier entries starts with the byte of its roster generation.
	constexpr int32 NumGenerationBytes = 1;
	// History a timeline keeps behind the drawn moment (keyframe note, client rule 4).
	constexpr double PruneMarginSeconds = 0.25;
	// How long the map is left alone after a search for a squad of the map found none.
	constexpr double SquadSearchIntervalSeconds = 0.5;
	// How long a soldier whose puppet could not be built is left alone.
	constexpr double BuildRetrySeconds = 2.0;
	// A puppet that stands is put in place again only when it is further than this from where it was put.
	constexpr double StandingRedrawCm = 0.5;
	constexpr float StandingRedrawDegrees = 0.5f;
	// Below this speed a puppet counts as standing for the redraw rule.
	constexpr double StandingSpeedCmPerSecond = 1.0;
	// What building one puppet counts for at least against the frame's budget: 40 puppets a frame at most.
	constexpr double MinCountedBuildSeconds = 0.00005;

	// The share of a frame's build budget that soldiers outside this player's view may use: the rest is kept for
	// the soldiers the player looks at, wherever they stand in the table.
	constexpr double OutOfViewBuildBudgetShare = 0.5;
	// Half the angle of the cone a place counts as on screen in: wider than any camera of the game shows.
	constexpr float OnScreenHalfAngleDegrees = 60.f;

	/** @return Whether the place may be on this player's screen: in front of the camera, or close to it. */
	bool GetMayBeOnLocalScreen(const UWorld& World, const FVector& Location)
	{
		const APlayerController* const Controller = World.GetFirstPlayerController();
		if (not IsValid(Controller))
		{
			return true;
		}
		FVector ViewLocation = FVector::ZeroVector;
		FRotator ViewRotation = FRotator::ZeroRotator;
		Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);
		const FVector ToLocation = Location - ViewLocation;
		const bool bIsCloseBy = ToLocation.SizeSquared() <= DeveloperSettings::Optimization::DistanceAlwaysConsiderUnitInFOVSquared;
		const double CosOnScreen = FMath::Cos(FMath::DegreesToRadians(OnScreenHalfAngleDegrees));
		return bIsCloseBy || FVector::DotProduct(ViewRotation.Vector(), ToLocation.GetSafeNormal()) >= CosOnScreen;
	}

	ASquadController* FindSquadOfMap(UWorld& World, const FString& MapName)
	{
		for (TActorIterator<ASquadController> Iterator(&World); Iterator; ++Iterator)
		{
			// Only a squad that came with the map: a spawned one never shares a name with the host on purpose.
			if (Iterator->IsNetStartupActor() && Iterator->GetName() == MapName)
			{
				return *Iterator;
			}
		}
		return nullptr;
	}

	ASquadController* FindSquadOfNetId(const UWorld& World, const uint64 NetId)
	{
		const UNetDriver* const NetDriver = World.GetNetDriver();
		FNetGUIDCache* const GuidCache = NetDriver != nullptr ? NetDriver->GuidCache.Get() : nullptr;
		if (GuidCache == nullptr)
		{
			return nullptr;
		}
		FNetworkGUID NetGuid;
		NetGuid.ObjectId = NetId;
		// Null without a word for an id this client has not been told of yet. Only a squad: an id must never
		// hand soldiers to another kind of actor.
		return Cast<ASquadController>(GuidCache->GetObjectFromNetGUID(NetGuid, true));
	}
}

bool FRTSNetClientSquads::SetWireSetup(const FRTSNetWireSetup& Setup)
{
	M_Grid = FRTSWirePositionGrid();
	if (Setup.ProtocolVersion != FRTSNetWireSetup::CurrentProtocolVersion)
	{
		return false;
	}
	return Setup.MakeGrid(M_Grid);
}

bool FRTSNetClientSquads::ReadRosterMessage(const uint8* Bytes, const int32 NumBytes)
{
	M_Changes.Reset();
	// Counted also when the message cannot be read: the host counted it when it sent it.
	++M_RosterGeneration;
	const int64 NumResetsBefore = M_Roster.GetStats().Resets;
	if (not M_Roster.ApplyMessage(Bytes, NumBytes, M_Changes))
	{
		++M_Stats.RosterMessagesRefused;
		// What the message said is lost for good: only the whole roster again repairs that.
		FRTSNetRosterResyncRule::NoteRefusedMessage(M_RosterResync);
		return false;
	}
	++M_Stats.RosterMessagesRead;
	if (M_Roster.GetStats().Resets != NumResetsBefore)
	{
		++M_Stats.RosterResets;
		M_ResetPoses.Reset();
		for (int32 Index = 0; Index < M_Table.Num(); ++Index)
		{
			const auto& Previous = M_Table.GetSoldier(Index);
			// A state can land after the last draw, including while the slot is hidden.
			const auto* const Body = Cast<ASquadUnit>(Previous.Puppet.Get());
			const auto& Latest = Body && Body->NetCopy_LastCombatState().bReceived
				? Body->NetCopy_LastCombatState() : Previous.Presentation.Target;
			if (Previous.bDeathPlayed || Previous.bDeathExpected || not Latest.bReceived)
			{
				continue;
			}
			M_ResetPoses.Add(Previous.SlotId.ToUnitId().Value, FResetPose{Previous.ClassIndex, Latest});
		}
		FRTSNetRosterResyncRule::NoteReset(M_RosterResync);
		// The host's count of this message: from here on both sides count alike again. Taken over before the
		// changes are carried out, which give every soldier the generation it is held since.
		M_RosterGeneration = M_Roster.GetLastResetGeneration();
		// What was kept was counted from the number this side had before.
		M_HeldBatches.Reset();
	}
	for (const FRTSNetRosterChange& Change : M_Changes)
	{
		ApplyRosterChange(Change);
	}
	// The first full squad record after a reset identifies all surviving slots. A later
	// reinforcement must never inherit an old pose just because it has the same class.
	if (not M_ResetPoses.IsEmpty())
	{
		for (const auto& Change : M_Changes)
		{
			DiscardUnusedResetPoses(Change);
		}
	}
	ReadHeldBatches();
	return true;
}

uint32 FRTSNetClientSquads::GetMergeAnchorGeneration() const
{
	if (M_RosterGeneration == 0 || M_RosterResync.bWantsRoster)
	{
		return 0;
	}
	// A fresh channel counts its reliable roster messages from one. A repair or return reset supplies the host's count.
	constexpr uint32 FirstReliableGeneration = 1;
	return FMath::Max(FirstReliableGeneration, M_Roster.GetLastResetGeneration());
}

uint32 FRTSNetClientSquads::GetMergeSlotGeneration(const FRTSNetSquadSlotId Slot) const
{
	const uint32 Anchor = GetMergeAnchorGeneration();
	if (not Slot.GetIsValid() || Anchor == 0)
	{
		return 0;
	}
	const int32 Index = M_Table.FindIndex(Slot);
	if (Index == INDEX_NONE)
	{
		return 0;
	}
	const FRTSNetClientSoldier& Soldier = M_Table.GetSoldier(Index);
	return not Soldier.bIsHidden && Soldier.SinceGeneration >= Anchor ? Soldier.SinceGeneration : 0;
}

void FRTSNetClientSquads::DiscardUnusedResetPoses(const FRTSNetRosterChange& Change)
{
	if (Change.Kind != FRTSNetRosterChange::EKind::SquadAdded)
	{
		return;
	}
	for (uint8 Slot = 0; Slot < FRTSNetSquadSlotId::MaxSlots; ++Slot)
	{
		const FRTSNetSquadSlotId Id{Change.SquadId, Slot};
		M_ResetPoses.Remove(Id.ToUnitId().Value);
	}
}

void FRTSNetClientSquads::ReadHeldBatches()
{
	M_HeldBatches.Expire(M_LastTickLocalSeconds);
	int32 Index = 0;
	while (Index < M_HeldBatches.Num())
	{
		const FRTSNetHeldSoldierBatches::FBatch& Batch = M_HeldBatches.Get(Index);
		if (bM_HasClockEpoch && Batch.ClockEpoch != M_ClockEpoch)
		{
			// Its stamp is of a time base the clock does not run on: it would put keyframes at wrong times.
			++M_Stats.HeldBatchesOfOtherClock;
			M_HeldBatches.RemoveAt(Index);
			continue;
		}
		const int64 BatchGeneration = FRTSNetRosterGeneration::FromWire(Batch.EntryBytes[0], M_RosterGeneration);
		if (BatchGeneration > static_cast<int64>(M_RosterGeneration))
		{
			// Still waits for a later message.
			++Index;
			continue;
		}
		// Not acknowledged: the host sent or sends these soldiers again, and that batch is answered.
		ReadBatchInStep(Batch.EntryBytes, Batch.NumEntryBytes, Batch.NumEntries, Batch.StampMs, BatchGeneration);
		// Its message came: the batch was ahead only because the message was late.
		FRTSNetRosterResyncRule::NoteInStepWithRoster(M_RosterResync);
		++M_Stats.HeldBatchesRead;
		M_HeldBatches.RemoveAt(Index);
	}
}

void FRTSNetClientSquads::AddPresentationSlot(const FRTSNetSquadSlotId SlotId, const uint16 ClassIndex)
{
	if (not M_Table.AddSoldier(SlotId, ClassIndex))
	{
		return;
	}
	auto& Soldier = M_Table.GetSoldier(M_Table.FindIndex(SlotId));
	Soldier.SinceGeneration = M_RosterGeneration;
	Soldier.JoinedGeneration = M_RosterGeneration;
	FResetPose Previous;
	if (M_ResetPoses.RemoveAndCopyValue(SlotId.ToUnitId().Value, Previous) && Previous.ClassIndex == ClassIndex)
	{
		Soldier.Presentation.Target = Previous.Target;
	}
}

void FRTSNetClientSquads::ApplyRosterChange(const FRTSNetRosterChange& Change)
{
	FRTSNetSquadSlotId SlotId;
	SlotId.SquadId = Change.SquadId;
	SlotId.Slot = Change.Slot;
	switch (Change.Kind)
	{
	case FRTSNetRosterChange::EKind::SquadAdded:
		M_SquadRows.FindOrAdd(Change.SquadId) = FSquadRow();
		break;
	case FRTSNetRosterChange::EKind::SlotAdded:
		AddPresentationSlot(SlotId, Change.ClassIndex);
		break;
	case FRTSNetRosterChange::EKind::SlotRemoved:
		RemovePuppet(SlotId);
		M_Table.RemoveSoldier(SlotId);
		break;
	case FRTSNetRosterChange::EKind::SlotHidden:
		SetSoldierHidden(SlotId, true);
		break;
	case FRTSNetRosterChange::EKind::SlotShown:
		SetSoldierHidden(SlotId, false);
		break;
	case FRTSNetRosterChange::EKind::SquadRemoved:
		M_SquadRows.Remove(Change.SquadId);
		break;
	case FRTSNetRosterChange::EKind::MapSquadRemoved:
		// Carried out in the next frame, which has the world to search.
		M_MapSquadsToRemove.AddUnique(Change.MapName);
		break;
	}
}

void FRTSNetClientSquads::SetPuppetHidden(FRTSNetClientSoldier& Soldier, ASquadUnit& Puppet, const bool bIsHidden)
{
	Puppet.SetActorHiddenInGame(bIsHidden);
	// Hidden, it is in nobody's way and under no cursor.
	Puppet.SetActorEnableCollision(not bIsHidden);
	// And in no selection box: a soldier inside a building or a vehicle is not picked by its place on screen.
	if (USelectionComponent* const Selection = Puppet.GetSelectionComponent())
	{
		Selection->SetCanBeSelected(not bIsHidden);
	}
	Soldier.bIsPuppetHidden = bIsHidden;
}

void FRTSNetClientSquads::SetSoldierHidden(const FRTSNetSquadSlotId SlotId, const bool bIsHidden)
{
	const int32 SoldierIndex = M_Table.FindIndex(SlotId);
	if (SoldierIndex == INDEX_NONE)
	{
		return;
	}
	FRTSNetClientSoldier& Soldier = M_Table.GetSoldier(SoldierIndex);
	Soldier.bIsHidden = bIsHidden;
	// Keyframes from before are of another stay: the soldier comes back wherever its next keyframe says. That
	// keyframe cannot be among the ones dropped here: it comes in a batch of this roster generation or a later
	// one, which is not read before this message was.
	Soldier.SinceGeneration = M_RosterGeneration;
	Soldier.Timeline.Reset();
#if RTS_WITH_MAP_TESTS
	Soldier.SmokeEntryTimes.Reset();
#endif
	Soldier.bHasJumpPending = false;
	Soldier.bJumpsAtNextDraw = true;
	Soldier.NumPassedOver = 0;
	Soldier.bHasTakenEntry = false;
	ASquadUnit* const Puppet = Cast<ASquadUnit>(Soldier.Puppet.Get());
	// Shown again by the draw of its first keyframe, not here: until then nobody knows where it is.
	if (not bIsHidden || not IsValid(Puppet))
	{
		return;
	}
	Soldier.Presentation.Suspend(*Puppet);
	SetPuppetHidden(Soldier, *Puppet, true);
}

void FRTSNetClientSquads::RemoveMapSquads(UWorld& World)
{
	const auto* const Map = FRTSNetMapIds::Get(&World);
	if (Map && Map->WaitingForVerification())
	{
		return;
	}
	for (const FString& MapName : M_MapSquadsToRemove)
	{
		ASquadController* const Squad = RTSNetClientSquadsPrivate::FindSquadOfMap(World, MapName);
		if (not IsValid(Squad))
		{
			continue;
		}
		// What the engine does to the client's copy of a spawned squad when the host's ends: the squad takes the
		// soldiers it still holds along and reports no loss.
		M_MapSquadBeingRemoved = Squad;
		Squad->Destroy();
		M_MapSquadBeingRemoved.Reset();
		++M_Stats.MapSquadsRemoved;
	}
	M_MapSquadsToRemove.Reset();
}

void FRTSNetClientSquads::CheckSoldiersNeverTaken(const double NowLocalSeconds)
{
	if (not M_Table.TakeHasSoldierNeverTakenTooLong(NowLocalSeconds))
	{
		return;
	}
	++M_Stats.RosterAskedForPassedOver;
	FRTSNetRosterResyncRule::NoteRefusedMessage(M_RosterResync);
}

void FRTSNetClientSquads::NoteClockEpoch(const uint8 ClockEpoch)
{
	// Only a new time base (the host's clock started again) voids the keyframes.
	if (bM_HasClockEpoch && ClockEpoch != M_ClockEpoch)
	{
		M_Table.ResetTimelines();
		// Their stamps are of the time base that ended.
		M_HeldBatches.Reset();
	}
	M_ClockEpoch = ClockEpoch;
	bM_HasClockEpoch = true;
}

bool FRTSNetClientSquads::TryTakeRosterRequest(const double NowLocalSeconds)
{
	if (not FRTSNetRosterResyncRule::TryTakeRequest(M_RosterResync, NowLocalSeconds))
	{
		return false;
	}
	++M_Stats.RosterRequestsSent;
	return true;
}

bool FRTSNetClientSquads::ReadMoveBatch(const uint8* EntryBytes, const int32 NumEntryBytes, const int32 NumEntries,
                                        const uint32 BatchStampMs, const uint8 ClockEpoch)
{
	// The byte before the first entry: the roster generation the host built the batch under.
	if (EntryBytes == nullptr || NumEntryBytes <= RTSNetClientSquadsPrivate::NumGenerationBytes)
	{
		++M_Stats.MoveBatchesTooShort;
		return false;
	}
	const int64 BatchGeneration = FRTSNetRosterGeneration::FromWire(EntryBytes[0], M_RosterGeneration);
	if (BatchGeneration <= static_cast<int64>(M_RosterGeneration))
	{
		FRTSNetRosterResyncRule::NoteInStepWithRoster(M_RosterResync);
		return ReadBatchInStep(EntryBytes, NumEntryBytes, NumEntries, BatchStampMs, BatchGeneration);
	}
	// Ahead of the roster: the table counts it and reads nothing of it. It is kept for the roster message it
	// waits for; when none ever comes, the two sides count the messages differently and the rule asks.
	M_Table.ReadMoveBatch(EntryBytes + RTSNetClientSquadsPrivate::NumGenerationBytes,
	                      NumEntryBytes - RTSNetClientSquadsPrivate::NumGenerationBytes, NumEntries, M_Grid, BatchStampMs,
	                      bM_HasRenderTime, M_RenderHostSeconds, BatchGeneration, M_RosterGeneration);
	M_HeldBatches.Hold(EntryBytes, NumEntryBytes, NumEntries, BatchStampMs, M_LastTickLocalSeconds, ClockEpoch);
	FRTSNetRosterResyncRule::NoteAheadOfRoster(M_RosterResync, M_LastTickLocalSeconds);
	return false;
}

bool FRTSNetClientSquads::ReadBatchInStep(const uint8* EntryBytes, const int32 NumEntryBytes, const int32 NumEntries,
                                          const uint32 BatchStampMs, const int64 BatchGeneration)
{
	const int64 NumUnknownBefore = M_Table.GetStats().BatchesWithUnknownSlot;
	const bool bMayBeAcknowledged = M_Table.ReadMoveBatch(
		EntryBytes + RTSNetClientSquadsPrivate::NumGenerationBytes,
		NumEntryBytes - RTSNetClientSquadsPrivate::NumGenerationBytes, NumEntries, M_Grid, BatchStampMs,
		bM_HasRenderTime, M_RenderHostSeconds, BatchGeneration, M_RosterGeneration);
	if (M_Table.GetHadSoldierPassedOverTooLong())
	{
		// The generation byte says "earlier" for a soldier that is shown, batch after batch: the two sides
		// count the roster messages differently, and only the whole roster with the host's count repairs it.
		++M_Stats.RosterAskedForPassedOver;
		FRTSNetRosterResyncRule::NoteRefusedMessage(M_RosterResync);
	}
	if (M_Table.GetStats().BatchesWithUnknownSlot == NumUnknownBefore)
	{
		return bMayBeAcknowledged;
	}
	for (const uint32 SquadId : M_Table.GetUnknownSquadIdsOfLastBatch())
	{
		FRTSNetRosterResyncRule::NoteUnknownSlot(M_RosterResync, SquadId, M_LastTickLocalSeconds);
	}
	return bMayBeAcknowledged;
}

void FRTSNetClientSquads::HoldShowUntil(const AActor& Squad, const double HostSeconds)
{
	if (auto* const Ledger = FRTSNetDeathLedger::Get(Squad.GetWorld()); Ledger && FRTSNetRole::GetIsConnectedClient(Squad))
	{
		Ledger->ShowAfter.Add(FObjectKey(&Squad), HostSeconds);
	}
}




ASquadController* FRTSNetClientSquads::FindSquadActor(const uint32 SquadId) const
{
	const FSquadRow* const Row = M_SquadRows.Find(SquadId);
	ASquadController* const Squad = Row != nullptr ? Row->Squad.Get() : nullptr;
	return IsValid(Squad) ? Squad : nullptr;
}

ASquadController* FRTSNetClientSquads::FindOrResolveSquad(UWorld& World, const uint32 SquadId, const double NowLocalSeconds)
{
	using namespace RTSNetClientSquadsPrivate;
	if (ASquadController* const KnownSquad = FindSquadActor(SquadId))
	{
		return KnownSquad;
	}
	FSquadRow* const Row = M_SquadRows.Find(SquadId);
	const FRTSNetRosterSquadState* const State = M_Roster.FindSquad(SquadId);
	if (Row == nullptr || State == nullptr)
	{
		return nullptr;
	}
	if (not State->Key.bIsMapName)
	{
		ASquadController* const Squad = FindSquadOfNetId(World, State->Key.NetId);
		if (not IsValid(Squad))
		{
			return nullptr;
		}
		return CacheRuntimeSquad(*Squad, *State, FRTSMatchStart::Find(&World));
	}
	if (NowLocalSeconds < Row->NextSearchLocalSeconds)
	{
		return nullptr;
	}
	Row->NextSearchLocalSeconds = NowLocalSeconds + SquadSearchIntervalSeconds;
	Row->Squad = FindSquadOfMap(World, State->Key.MapName);
	return FindSquadActor(SquadId);
}

ASquadController* FRTSNetClientSquads::CacheRuntimeSquad(ASquadController& Squad,
	const FRTSNetRosterSquadState& State, const FRTSMatchStart* const Match)
{
	const uint32 SquadId = State.SquadId;
	if (Match && Match->GetIsCoopMatch() && not Match->bHost)
	{
		// The first puppet can arrive before its controller's binding. A roster replay, however,
		// still carries the original owner even if the binding has since changed.
		const FRTSNetAddress Address{State.Key.NetId, ERTSNetAddressKind::Pawn};
		const auto* const Binding = Match->Orders ? Match->Orders->Resolver.Bindings.Find(Address.Key()) : nullptr;
		const int32 Owner = Binding && Binding->Owner != INDEX_NONE ? Binding->Owner : State.OwningPlayer;
		auto* const Component = Squad.FindComponentByClass<URTSComponent>();
		if (not IsValid(Component) || not FRTSMatchSlots::ValidOwner(Owner))
		{
			return nullptr;
		}
		const TWeakObjectPtr<ASquadController> WeakSquad(&Squad);
		if (Component->GetOwningPlayer() != Owner)
		{
			Component->SetOwningPlayerRuntime(static_cast<uint8>(Owner));
		}
		if (not WeakSquad.IsValid())
		{
			return nullptr;
		}
	}

	// Owner change delegates may have invalidated the row.
	FSquadRow* const Row = M_SquadRows.Find(SquadId);
	if (not Row)
	{
		return nullptr;
	}
	Row->Squad = &Squad;
	return FindSquadActor(SquadId);
}

void FRTSNetClientSquads::FinishClassLoad(FSoldierClass& SoldierClass, UClass* LoadedClass)
{
	// Only a soldier class: the path came over the network.
	const bool bIsSoldierClass = LoadedClass != nullptr && LoadedClass->IsChildOf(ASquadUnit::StaticClass());
	SoldierClass.Class = bIsSoldierClass ? LoadedClass : nullptr;
	SoldierClass.bHasFailed = not bIsSoldierClass;
	M_Stats.ClassesNotFound += bIsSoldierClass ? 0 : 1;
}

UClass* FRTSNetClientSquads::FindOrLoadClass(const uint16 ClassIndex)
{
	FSoldierClass& SoldierClass = M_Classes.FindOrAdd(ClassIndex);
	if (UClass* const KnownClass = SoldierClass.Class.Get())
	{
		return KnownClass;
	}
	const FString* const ClassPath = M_Roster.FindClassPath(ClassIndex);
	if (SoldierClass.bHasFailed || ClassPath == nullptr)
	{
		return nullptr;
	}
	if (SoldierClass.LoadHandle.IsValid())
	{
		if (SoldierClass.LoadHandle->HasLoadCompleted())
		{
			FinishClassLoad(SoldierClass, Cast<UClass>(SoldierClass.LoadHandle->GetLoadedAsset()));
		}
		return SoldierClass.Class.Get();
	}
	if (UClass* const LoadedClass = FindObject<UClass>(nullptr, **ClassPath))
	{
		FinishClassLoad(SoldierClass, LoadedClass);
		return SoldierClass.Class.Get();
	}
	// Loaded in the background: a soldier class brings its meshes and animations along.
	SoldierClass.LoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(FSoftObjectPath(*ClassPath));
	if (not SoldierClass.LoadHandle.IsValid())
	{
		FinishClassLoad(SoldierClass, nullptr);
	}
	return nullptr;
}

void FRTSNetClientSquads::SetUpPuppet(ASquadUnit& Puppet)
{
	// The puppet has no controller and gets no orders; its movement component would only let it fall and slide
	// between two keyframes. The speed the animation reads is written into it with every draw.
	if (UCharacterMovementComponent* const Movement = Puppet.GetCharacterMovement())
	{
		Movement->SetComponentTickEnabled(false);
	}
}

ASquadUnit* FRTSNetClientSquads::FindOrBuildPuppet(UWorld& World, FRTSNetClientSoldier& Soldier, const FRTSMoveSample& Sample,
                                                   const double NowLocalSeconds, double& InOutBuildSeconds)
{
	using namespace RTSNetClientSquadsPrivate;
	if (ASquadUnit* const Puppet = Cast<ASquadUnit>(Soldier.Puppet.Get()))
	{
		return IsValid(Puppet) ? Puppet : nullptr;
	}
	ASquadController* const Squad = FindOrResolveSquad(World, Soldier.SlotId.SquadId, NowLocalSeconds);
	const FRTSNetRosterSquadState* const SquadState = M_Roster.FindSquad(Soldier.SlotId.SquadId);
	if (Squad == nullptr || SquadState == nullptr)
	{
		++M_Stats.NumWaitingForSquad;
		return nullptr;
	}
	UClass* const SoldierClass = FindOrLoadClass(Soldier.ClassIndex);
	if (SoldierClass == nullptr)
	{
		++M_Stats.NumWaitingForClass;
		return nullptr;
	}
	// Without a keyframe there is no place to build the puppet at.
	if (not Sample.bIsValid)
	{
		++M_Stats.NumWaitingForKeyframe;
		return nullptr;
	}
	// A soldier this player may look at is built before the frame's whole budget is used, any other only
	// before its share of it.
	const double BudgetSeconds = GetMayBeOnLocalScreen(World, Sample.Position)
		                             ? PuppetBuildBudgetSeconds
		                             : PuppetBuildBudgetSeconds * OutOfViewBuildBudgetShare;
	if (InOutBuildSeconds >= BudgetSeconds || NowLocalSeconds < Soldier.NextBuildTryLocalSeconds)
	{
		return nullptr;
	}
	const double BuildStartSeconds = FPlatformTime::Seconds();
	ASquadUnit* const Puppet = Squad->SpawnHostDrivenSoldierPuppet(SoldierClass, Sample.Position, SquadState->OwningPlayer);
	// Never zero: a clock that did not move must not let one frame build every puppet.
	InOutBuildSeconds += FMath::Max(FPlatformTime::Seconds() - BuildStartSeconds, MinCountedBuildSeconds);
	if (not IsValid(Puppet))
	{
		Soldier.NextBuildTryLocalSeconds = NowLocalSeconds + BuildRetrySeconds;
		++M_Stats.PuppetBuildsFailed;
		return nullptr;
	}
	SetUpPuppet(*Puppet);
#if RTS_WITH_MAP_TESTS
	FRTSNetSmokeFight::PuppetBuilt(World, Soldier.SlotId.ToUnitId().Value);
#endif
	Soldier.Puppet = Puppet;
	Soldier.Presentation.Restore(*Puppet);
	const auto* const Ledger = FRTSNetDeathLedger::Get(&World);
	if (Ledger && Ledger->ShowAfter.FindRef(FObjectKey(Squad)) > M_RenderHostSeconds)
	{
		SetPuppetHidden(Soldier, *Puppet, true);
	}
	Soldier.bJumpsAtNextDraw = true;
	Soldier.bHasDrawn = false;
	++M_Stats.PuppetsBuilt;
	return Puppet;
}

#include "RTS_Survival/Game/Net/State/RTSNetClientSquads_DrawPuppet.inl"
void FRTSNetClientSquads::Tick(UWorld& World, FRTSHostClockEstimate& HostClock, const double NowLocalSeconds)
{
	using namespace RTSNetClientSquadsPrivate;
	SetLocalSeconds(NowLocalSeconds);
	if (M_MapSquadsToRemove.Num() > 0)
	{
		RemoveMapSquads(World);
	}
	CheckSoldiersNeverTaken(NowLocalSeconds);
	// Before the early return below: what was kept is of the old time base also while no soldier is held.
	if (HostClock.GetHasSample())
	{
		NoteClockEpoch(HostClock.GetHostTimeEpoch());
	}
	// The clock's first answer fixes what it slews from: it is not asked before there is something to draw.
	if (M_Table.Num() == 0 || not HostClock.GetHasSample())
	{
		return;
	}
	M_RenderHostSeconds = HostClock.GetRenderTime(NowLocalSeconds);
	bM_HasRenderTime = true;
	M_Stats.NumPuppets = 0;
	M_Stats.NumDrawn = 0;
	M_Stats.NumWaitingForSquad = 0;
	M_Stats.NumWaitingForClass = 0;
	M_Stats.NumWaitingForKeyframe = 0;
	M_Stats.NumHidden = 0;
	double BuildSeconds = 0.0;
	for (int32 SoldierIndex = 0; SoldierIndex < M_Table.Num(); ++SoldierIndex)
	{
		FRTSNetClientSoldier& Soldier = M_Table.GetSoldier(SoldierIndex);
		if (Soldier.bDeathPlayed)
		{
			continue;
		}
		if (Soldier.bIsHidden)
		{
			// Neither built nor drawn; keyframes that were still under way when it went are not kept.
			++M_Stats.NumHidden;
			continue;
		}
		Soldier.Timeline.PruneOlderThan(M_RenderHostSeconds, PruneMarginSeconds);
#if RTS_WITH_MAP_TESTS
		const int32 Current = Soldier.SmokeEntryTimes.FindLastByPredicate(
			[RenderTime = M_RenderHostSeconds](const double Stamp)
			{
				return Stamp <= RenderTime;
			});
		if (Current > 0)
		{
			Soldier.SmokeEntryTimes.RemoveAt(0, Current, EAllowShrinking::No);
		}
#endif
		const FRTSMoveSample Sample = Soldier.Timeline.Evaluate(M_RenderHostSeconds);
		ASquadUnit* const Puppet = FindOrBuildPuppet(World, Soldier, Sample, NowLocalSeconds, BuildSeconds);
		if (Puppet == nullptr)
		{
			continue;
		}
		++M_Stats.NumPuppets;
		if (not Sample.bIsValid)
		{
			// The clock went to a new time base: the puppet stays where it is until the next keyframe.
			Soldier.bJumpsAtNextDraw = true;
			continue;
		}
		DrawPuppet(*Puppet, Soldier, Sample);
		++M_Stats.NumDrawn;
	}
	M_Stats.PuppetBuildSeconds += BuildSeconds;
	M_Stats.MaxPuppetBuildSecondsInFrame = FMath::Max(M_Stats.MaxPuppetBuildSecondsInFrame, BuildSeconds);
	FollowSoldiers(World.GetDeltaSeconds());
}

void FRTSNetClientSquads::FollowSoldiers(const float DeltaSeconds) const
{
	for (const auto& Row : M_SquadRows)
	{
		if (ASquadController* const Squad = Row.Value.Squad.Get(); IsValid(Squad))
		{
			Squad->NetCopy_FollowSoldiers(DeltaSeconds);
		}
	}
}

bool FRTSNetClientSquads::GetIsPuppet(const AActor* Actor) const
{
	if (Actor == nullptr)
	{
		return false;
	}
	for (int32 SoldierIndex = 0; SoldierIndex < M_Table.Num(); ++SoldierIndex)
	{
		if (M_Table.GetSoldier(SoldierIndex).Puppet.Get() == Actor)
		{
			return true;
		}
	}
	return false;
}

void FRTSNetClientSquads::AnchorHiddenWeapon(UWorld& World, const FRTSNetEvent& Event)
{
	FRTSNetSquadSlotId Slot;
	const int64 Generation = FRTSNetRosterGeneration::FromWire(Event.Generation, M_RosterGeneration);
	if (not FRTSNetRole::GetIsConnectedClient(&World) || Generation > M_RosterGeneration
		|| not FRTSNetSquadSlotId::TryFromUnitId(FRTSNetUnitId{Event.Address.Id}, Slot))
	{
		return;
	}
	const int32 Index = M_Table.FindIndex(Slot);
	if (Index < 0 || Index >= M_Table.Num())
	{
		return;
	}
	auto& Soldier = M_Table.GetSoldier(Index);
	if (not Soldier.bIsHidden || Soldier.bDeathPlayed || Generation < Soldier.SinceGeneration)
	{
		return;
	}
	FRTSNetEventBytes Reader(Event.Body + 1, RTSNetBurst::OriginBytes);
	FRTSMoveSample Sample;
	Sample.Position = Reader.ReadPoint();
	Sample.bIsValid = Reader.Good();
	double BuildSeconds = 0.;
	auto* const Puppet = FindOrBuildPuppet(World, Soldier, Sample, FPlatformTime::Seconds(), BuildSeconds);
	if (not IsValid(Puppet))
	{
		return;
	}
	SetPuppetHidden(Soldier, *Puppet, true);
	Puppet->SetActorLocation(Sample.Position, false, nullptr, ETeleportType::TeleportPhysics);
}
void FRTSNetClientSquads::DrawPresentation(const double Now)
{
	for (int32 Index = 0; Index < M_Table.Num(); ++Index)
	{
		auto& Soldier = M_Table.GetSoldier(Index);
		if (Soldier.bDeathPlayed || Soldier.bIsHidden)
		{
			continue;
		}
		if (auto* const Puppet = Cast<ASquadUnit>(Soldier.Puppet.Get()))
		{
			Soldier.Presentation.Draw(*Puppet, Now);
		}
	}
}
