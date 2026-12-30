// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/State/RTSNetHostSquads.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeActors.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeIntegration.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/PDMerge.h"
#include "RTS_Survival/Game/Net/Events/RTSNetStateSender.h"

#include "Engine/NetConnection.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/Events/RTSNetHostEvents.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostUnits.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveSender.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSNetHostSquads, Log, All);

namespace RTSNetHostSquadsPrivate
{
	// A frame longer than this (a hitch, a breakpoint) does not count as time the soldiers moved in.
	constexpr double MaxCountedFrameSeconds = 0.5;
	// A soldier's step is measured over the time since it last moved, but never over more than this: a soldier
	// that stood for a minute and is then put elsewhere did not walk there.
	constexpr double MaxStepMeasureSeconds = 1.0;
	// How long a squad waits before it offers a soldier that got no slot to the roster again.
	constexpr double RefusedSoldierRetrySeconds = 0.5;
	// Command line of the host: team weapon guns spawned during the match become replicated actors.
	const TCHAR* const TeamWeaponGunsSwitch = TEXT("RTSNetTeamWeaponGuns");

	bool GetReplicatesTeamWeaponGuns()
	{
		static const bool bReplicatesGuns = FParse::Param(FCommandLine::Get(), TeamWeaponGunsSwitch);
		return bReplicatesGuns;
	}

	void SetUpSoldier(AActor& Soldier)
	{
		// The client's copy of a soldier of the map came with the map: the engine keeps serving it.
		if (Soldier.IsNetStartupActor())
		{
			return;
		}
		if (Soldier.GetIsReplicated() || Soldier.GetRemoteRole() != ROLE_None)
		{
			// With no remote role the net driver drops the soldier from its list at the next replication
			// (UNetDriver::ServerReplicateActors_BuildConsiderList), so no client is ever sent it.
			Soldier.SetReplicates(false);
		}
	}

	void SetUpSpawnedSquad(AActor& Squad)
	{
		if (Squad.IsNetStartupActor())
		{
			return;
		}
		// A squad is near no viewer the engine knows of: an RTS camera is near nothing.
		Squad.bAlwaysRelevant = true;
		Squad.SetNetUpdateFrequency(FRTSNetHostSquadSetup::SquadNetUpdateFrequency);
		if (not Squad.GetIsReplicated())
		{
			Squad.SetReplicates(true);
		}
		// The client needs the squad before its roster is of use: not at the squad's first slow update.
		Squad.ForceNetUpdate();
	}

	void SetUpSpawnedGun(AActor& Gun)
	{
		const auto* const Host = FRTSNetHostEvents::Find(Gun.GetWorld());
		const bool bM1Gun = not FRTSNetHostEvents::Requested(Gun.GetWorld()) && GetReplicatesTeamWeaponGuns();
		if (Gun.IsNetStartupActor() || (not bM1Gun && (not Host || not Host->HasReader(Gun.GetWorld()))))
		{
			return;
		}
		Gun.bAlwaysRelevant = true;
		Gun.SetReplicatingMovement(true);
		Gun.SetNetUpdateFrequency(FRTSNetHostSquadSetup::GunNetUpdateFrequency);
		if (not Gun.GetIsReplicated())
		{
			Gun.SetReplicates(true);
		}
		Gun.ForceNetUpdate();
	}

	uint8 GetOwningPlayerOfSquad(const AActor& Squad)
	{
		const int32 OwningPlayer = FRTSPlayers::GetOwningPlayerOfActor(&Squad);
		return OwningPlayer > 0 && OwningPlayer <= MAX_uint8 ? static_cast<uint8>(OwningPlayer) : 0;
	}
}

FRTSKeyframeSendSettings FRTSNetHostSquadSetup::MakeSoldierSendSettings()
{
	FRTSKeyframeSendSettings Settings;
	Settings.PositionToleranceCm = SoldierPositionToleranceCm;
	Settings.StandingPositionToleranceCm = SoldierStandingPositionToleranceCm;
	Settings.YawToleranceDegrees = SoldierYawToleranceDegrees;
	Settings.MovingSpeedCmPerSecond = SoldierMovingSpeedCmPerSecond;
	return Settings;
}

bool FRTSNetHostSquadSetup::GetIsSquadActor(const AActor& Actor)
{
	// Team weapon controllers are squad controllers too.
	return Actor.IsA(ASquadUnit::StaticClass()) || Actor.IsA(ASquadController::StaticClass())
		|| Actor.IsA(ATeamWeapon::StaticClass());
}

bool FRTSNetHostSquadSetup::TrySetUp(AActor& Actor)
{
	using namespace RTSNetHostSquadsPrivate;
	// The engine takes a change of replication only from an initialized actor (AActor::SetReplicates). Until
	// then the net driver passes the actor over as well, so nothing is sent in between.
	if (not Actor.IsActorInitialized())
	{
		return false;
	}
	if (Actor.IsA(ASquadUnit::StaticClass()))
	{
		SetUpSoldier(Actor);
		return true;
	}
	if (Actor.IsA(ASquadController::StaticClass()))
	{
		SetUpSpawnedSquad(Actor);
		return true;
	}
	if (Actor.IsA(ATeamWeapon::StaticClass()))
	{
		SetUpSpawnedGun(Actor);
	}
	return true;
}

bool FRTSNetHostSquadSetup::GetIsSoldierLeftOut(const ASquadUnit& Soldier)
{
	return Soldier.IsNetStartupActor() || GetIsSoldierHiddenFromClient(Soldier);
}

bool FRTSNetHostSquadSetup::GetIsSoldierHiddenFromClient(const ASquadUnit& Soldier)
{
	return Soldier.IsHidden() && not Soldier.GetActorEnableCollision();
}

void FRTSNetHostSquads::AddActor(AActor* Actor)
{
	if (not IsValid(Actor) || not FRTSNetHostSquadSetup::GetIsSquadActor(*Actor))
	{
		return;
	}
	if (not FRTSNetHostSquadSetup::TrySetUp(*Actor))
	{
		M_PendingSetUp.AddUnique(Actor);
	}
	if (Actor->IsA<ATeamWeapon>() && not Actor->IsNetStartupActor())
	{
		M_Guns.AddUnique(Actor);
		return;
	}
	ASquadController* const Squad = Cast<ASquadController>(Actor);
	if (Squad == nullptr)
	{
		return;
	}
	for (const FSquadRow& Row : M_Squads)
	{
		if (Row.Squad.Get() == Squad)
		{
			return;
		}
	}
	FSquadRow& Row = M_Squads.AddDefaulted_GetRef();
	Row.Squad = Squad;
}

void FRTSNetHostSquads::AddAllOf(UWorld& World)
{
	for (TActorIterator<AActor> Iterator(&World); Iterator; ++Iterator)
	{
		AddActor(*Iterator);
	}
}

void FRTSNetHostSquads::SetUpPendingActors()
{
	for (int32 Index = M_PendingSetUp.Num() - 1; Index >= 0; --Index)
	{
		AActor* const Actor = M_PendingSetUp[Index].Get();
		if (not IsValid(Actor) || FRTSNetHostSquadSetup::TrySetUp(*Actor))
		{
			M_PendingSetUp.RemoveAtSwap(Index, 1, EAllowShrinking::No);
		}
	}
}

void FRTSNetHostSquads::TryNameSquad(UNetConnection& Connection, FSquadRow& Row, const double HostNowSeconds)
{
	ASquadController* const Squad = Row.Squad.Get();
	if (Squad == nullptr || not Squad->IsActorInitialized())
	{
		return;
	}
	FRTSNetRosterSquadKey Key;
	Key.bIsMapName = Squad->IsNetStartupActor();
	if (Key.bIsMapName)
	{
		// Both sides loaded the squad with the map, under the same name.
		Key.MapName = Squad->GetName();
	}
	else
	{
		// Before its actor channel is open the client cannot know the squad by any id.
		const bool bHasChannel = Connection.FindActorChannelRef(TWeakObjectPtr<AActor>(Row.Squad.Get())) != nullptr;
		const FRTSNetUnitId NetId = bHasChannel ? FRTSNetHostUnits::GetUnitIdOfActor(Connection, *Squad) : FRTSNetUnitId();
		if (not NetId.GetIsValid())
		{
			return;
		}
		Key.NetId = NetId.Value;
		Row.ControllerNetId = Key.NetId;
	}
	const bool bTrackMerge = PDMerge::Core::Pick(*Squad) == PDMerge::Crawler;
	Row.SquadId = M_Roster.AddSquad(Key, RTSNetHostSquadsPrivate::GetOwningPlayerOfSquad(*Squad), HostNowSeconds, bTrackMerge);
	if (Row.SquadId && bTrackMerge)
	{
		PDMerge::Net::SourceChanged(*Squad);
	}
}

void FRTSNetHostSquads::TakeOutOfSender(const FSquadRow& Row, FMember& Member, FRTSNetMoveSender& SoldierSender)
{
	if (not Member.bIsInSender)
	{
		return;
	}
	FRTSNetSquadSlotId SlotId;
	SlotId.SquadId = Row.SquadId;
	SlotId.Slot = Member.Slot;
	Member.NextStayEpoch = SoldierSender.GetEpochAfter(SlotId.ToUnitId());
	SoldierSender.RemoveUnit(SlotId.ToUnitId());
	Member.bIsInSender = false;
	// Whatever the soldier does next is read as new.
	Member.Step = FRTSNetSteppedMotion::FStep();
	Member.Facing = FRTSNetSoldierFacing::FState();
}

void FRTSNetHostSquads::ResendEverything(FRTSNetMoveSender& SoldierSender)
{
	for (FSquadRow& Row : M_Squads)
	{
		for (FMember& Member : Row.Members)
		{
			TakeOutOfSender(Row, Member, SoldierSender);
		}
	}
	M_Roster.RequestFullResend();
}

void FRTSNetHostSquads::SyncHiddenMembers(FSquadRow& Row, FRTSNetMoveSender& SoldierSender)
{
	for (FMember& Member : Row.Members)
	{
		const ASquadUnit* const Soldier = Member.Soldier.Get();
		const bool bIsHidden = Soldier != nullptr && FRTSNetHostSquadSetup::GetIsSoldierHiddenFromClient(*Soldier);
		if (bIsHidden == Member.bIsHidden)
		{
			continue;
		}
		Member.bIsHidden = bIsHidden;
		M_Roster.SetSoldierHidden(Row.SquadId, Member.Slot, bIsHidden);
		M_Stats.SoldiersHidden += bIsHidden ? 1 : 0;
		M_Stats.SoldiersShownAgain += bIsHidden ? 0 : 1;
		// Hidden: no movement entries. Shown again: the soldier enters the sender anew once the client was told,
		// so its first keyframe puts the puppet where the soldier came out.
		TakeOutOfSender(Row, Member, SoldierSender);
	}
}

void FRTSNetHostSquads::OnSoldierRefused(FSquadRow& Row, const double HostNowSeconds)
{
	using namespace RTSNetHostSquadsPrivate;
	Row.NextAddTrySeconds = HostNowSeconds + RefusedSoldierRetrySeconds;
	const bool bIsFull = FMath::CountBits(M_Roster.GetLiveMask(Row.SquadId)) >= FRTSNetSquadSlotId::MaxSlots;
	if (not bIsFull || Row.bHasLoggedFull)
	{
		return;
	}
	Row.bHasLoggedFull = true;
	UE_LOG(LogRTSNetHostSquads, Warning,
	       TEXT("Squad %s holds more than %d soldiers: a client is shown the first %d only."),
	       *GetNameSafe(Row.Squad.Get()), FRTSNetSquadSlotId::MaxSlots, FRTSNetSquadSlotId::MaxSlots);
}

void FRTSNetHostSquads::RemoveMember(FSquadRow& Row, const int32 MemberIndex, FRTSNetMoveSender& SoldierSender,
                                     const double HostNowSeconds)
{
	FMember& Member = Row.Members[MemberIndex];
	const auto* const Indexed = M_EventSlots.Find(Member.Identity);
	if (Indexed && Indexed->SquadId == Row.SquadId && Indexed->Slot == Member.Slot)
	{
		M_EventSlots.Remove(Member.Identity);
	}
	TakeOutOfSender(Row, Member, SoldierSender);
	M_Roster.RemoveSoldier(Row.SquadId, Member.Slot, HostNowSeconds);
	Row.Members.RemoveAtSwap(MemberIndex, 1, EAllowShrinking::No);
	++M_Stats.SoldiersRemoved;
}

void FRTSNetHostSquads::RemoveSquadRow(const int32 RowIndex, FRTSNetMoveSender& SoldierSender, const double HostNowSeconds)
{
	FSquadRow& Row = M_Squads[RowIndex];
	for (int32 MemberIndex = Row.Members.Num() - 1; MemberIndex >= 0; --MemberIndex)
	{
		RemoveMember(Row, MemberIndex, SoldierSender, HostNowSeconds);
	}
	if (Row.SquadId != 0)
	{
		M_Roster.RemoveSquad(Row.SquadId, HostNowSeconds);
	}
	M_Squads.RemoveAtSwap(RowIndex, 1, EAllowShrinking::No);
}

void FRTSNetHostSquads::SyncMembers(FSquadRow& Row, FRTSNetMoveSender& SoldierSender, const double HostNowSeconds)
{
	const ASquadController* const Squad = Row.Squad.Get();
	if (Squad == nullptr)
	{
		return;
	}
	// The squad's own list as it is, without the clean-up and error reports of GetSquadUnitsChecked.
	const TArray<ASquadUnit*>& Soldiers = Squad->GetSquadUnitsForNetRoster();
	for (int32 MemberIndex = Row.Members.Num() - 1; MemberIndex >= 0; --MemberIndex)
	{
		ASquadUnit* const Soldier = Row.Members[MemberIndex].Soldier.Get();
		// A soldier that goes out of sight stays a member: it keeps its slot for when it comes back.
		const bool bIsStillMember = IsValid(Soldier) && Soldiers.Contains(Soldier) && not Soldier->IsNetStartupActor();
		if (not bIsStillMember)
		{
			RemoveMember(Row, MemberIndex, SoldierSender, HostNowSeconds);
		}
	}
	for (ASquadUnit* const Soldier : Soldiers)
	{
		const bool bIsCandidate = IsValid(Soldier) && Soldier->IsActorInitialized() && not Soldier->IsNetStartupActor();
		const bool bIsMember = bIsCandidate && Row.Members.ContainsByPredicate([Soldier](const FMember& Member)
		{
			return Member.Soldier.Get() == Soldier;
		});
		// A soldier that got no slot (none free yet) is offered again a little later, not every frame.
		if (not bIsCandidate || bIsMember || HostNowSeconds < Row.NextAddTrySeconds)
		{
			continue;
		}
		uint8 Slot = 0;
		if (not M_Roster.TryAddSoldier(Row.SquadId, Soldier->GetClass()->GetPathName(), HostNowSeconds, Slot))
		{
			OnSoldierRefused(Row, HostNowSeconds);
			continue;
		}
		FMember& Member = Row.Members.AddDefaulted_GetRef();
		Member.Soldier = Soldier;
		Member.Identity = FObjectKey(Soldier);
		auto& EventSlot = M_EventSlots.FindOrAdd(Member.Identity);
		EventSlot.SquadId = Row.SquadId;
		EventSlot.Slot = Slot;
		Member.Slot = Slot;
		++M_Stats.SoldiersAdded;
	}
	SyncHiddenMembers(Row, SoldierSender);
}

void FRTSNetSteppedMotion::FeedObservation(FRTSNetMoveSender& Sender, const FRTSNetUnitId UnitId, FStep& Step,
                                          FRTSUnitMoveState& State, const double TickIntervalSeconds,
                                          const double WallSpeedScale, const bool bCoop)
{
	// Remote view resets the cooldown. The previous interval can still imply half a second of walking.
	const bool bResumedContinuousMovement = bCoop && Step.bIsKnown && Step.TickIntervalSeconds > 0.0
		&& TickIntervalSeconds <= 0.0;
	if (GetIsNewStep(Step, State.Position))
	{
		SetStep(Step, State.Position, State.TimeSeconds, TickIntervalSeconds);
	}
	else if (bResumedContinuousMovement)
	{
		Step.TickIntervalSeconds = TickIntervalSeconds;
	}
	else
	{
		// The soldier's movement did not tick since: it is taken to walk on from its last step.
		State.Position = GetPositionAfterStep(Step, State.Velocity, State.TimeSeconds,
		                                     Sender.GetSettings().MovingSpeedCmPerSecond, WallSpeedScale);
	}
	Sender.SetUnitState(UnitId, State, bCoop, bResumedContinuousMovement);
}

bool FRTSNetHostSquads::ReadMember(const FSquadRow& Row, FMember& Member, FRTSNetMoveSender& SoldierSender,
                                   const double HostNowSeconds, const double WallSpeedScale, const double RoundTripSeconds,
                                   const bool bCoop)
{
	using namespace RTSNetHostSquadsPrivate;
	const ASquadUnit* const Soldier = Member.Soldier.Get();
	FRTSNetSquadSlotId SlotId;
	SlotId.SquadId = Row.SquadId;
	SlotId.Slot = Member.Slot;
	const FRTSNetUnitId UnitId = SlotId.ToUnitId();
	if (Member.bSeated && not Member.bSeatAnchored)
	{
		const auto* const Record = SoldierSender.FindRecord(UnitId);
		Member.bSeatAnchored = Record && Record->bHasSentPrediction && not Record->bHasUnackedPrediction;
	}
	if (Member.bSeated && Member.bSeatAnchored)
	{
		TakeOutOfSender(Row, Member, SoldierSender);
		return false;
	}
	Member.bSeatAnchored = false;
	// Not before the roster message with the slot went out: the client could not tell whose movement it is.
	if (not Member.bIsInSender && not Member.bIsHidden && M_Roster.GetIsSlotSentShown(Row.SquadId, Member.Slot))
	{
		Member.bIsInSender = SoldierSender.AddUnit(UnitId, RoundTripSeconds, Member.NextStayEpoch);
		M_Stats.SoldiersAddedWithCarriedEpoch += Member.bIsInSender && Member.NextStayEpoch != 0 ? 1 : 0;
	}
	if (Soldier != nullptr && Soldier->GetRemoteRole() != ROLE_None)
	{
		// A controller that takes the soldier over (the repair of a lost one) makes it replicate again.
		FRTSNetHostSquadSetup::TrySetUp(*Member.Soldier.Get());
		++M_Stats.SoldiersSetUpAgain;
	}
	if (Soldier == nullptr || not Member.bIsInSender)
	{
		return false;
	}
	FRTSUnitMoveState State = FRTSNetHostUnits::ReadMoveState(*Soldier, HostNowSeconds);
	// A soldier turns on the spot and snaps to what he aims at: no turn is predicted.
	State.bHasYawRate = true;
	State.YawRateDegreesPerSecond = 0.f;
	FRTSNetWallTimeRule::Apply(State, WallSpeedScale);
	const double MovingSpeed = static_cast<double>(SoldierSender.GetSettings().MovingSpeedCmPerSecond);
	const bool bHasMoved = FRTSNetSteppedMotion::GetIsNewStep(Member.Step, State.Position);
	if (Member.Step.bIsKnown && bHasMoved)
	{
		const double StepSeconds = FMath::Min(HostNowSeconds - Member.Step.AtSeconds, MaxStepMeasureSeconds);
		FRTSNetMeasuredMotion::Apply(State, Member.Step.Position, StepSeconds, true, MovingSpeed);
		M_Stats.Teleports += State.bIsTeleport ? 1 : 0;
	}
	const UCharacterMovementComponent* const Movement = Soldier->GetCharacterMovement();
	const double TickIntervalSeconds = Movement != nullptr ? Movement->GetComponentTickInterval() : 0.0;
	State.YawDegrees = FRTSNetSoldierFacing::Update(Member.Facing, State.YawDegrees, State.Velocity, HostNowSeconds);
	FRTSNetSteppedMotion::FeedObservation(SoldierSender, UnitId, Member.Step, State, TickIntervalSeconds,
	                                     WallSpeedScale, bCoop);
	Member.FedPosition = State.Position;
	return State.Velocity.SizeSquared() > FMath::Square(MovingSpeed);
}

void FRTSNetHostSquads::PollPresentation(FRTSNetStateSender& Sender, UNetConnection& Connection)
{
	for (int32 Index = M_Guns.Num() - 1; Index >= 0; --Index)
	{
		auto* const Gun = M_Guns[Index].Get();
		if (not Gun)
		{
			M_Guns.RemoveAtSwap(Index);
			continue;
		}
		// Guns created before the first ACK did not yet have a negotiated reader.
		if (not Gun->GetIsReplicated() && Gun->IsActorInitialized())
		{
			RTSNetHostSquadsPrivate::SetUpSpawnedGun(*Gun);
		}
		Sender.Poll(*Gun, {FRTSNetHostUnits::GetUnitIdOfActor(Connection, *Gun).Value, ERTSNetAddressKind::Pawn});
	}
	// The controller has no mounts. Visit it only when its soldiers are due.
	if (not Sender.PollSoldiersNow())
	{
		return;
	}
	for (FSquadRow& Row : M_Squads)
	{
		const auto* const Squad = Row.Squad.Get();
		if (not Squad || not Row.SquadId)
		{
			continue;
		}
		if (Row.ControllerNetId)
		{
			Sender.Poll(*Squad, {Row.ControllerNetId, ERTSNetAddressKind::Pawn}, true);
		}
		const uint32 Shown = M_Roster.GetSentShownMask(Row.SquadId);
		for (FMember& Member : Row.Members)
		{
			const auto* const Soldier = Member.Soldier.Get();
			const FRTSNetSquadSlotId Slot{Row.SquadId, Member.Slot};
			Member.bSeated = Soldier && Member.Slot < FRTSNetSquadSlotId::MaxSlots && (Shown & (1u << Member.Slot))
				&& Sender.Poll(*Soldier, {Slot.ToUnitId().Value, ERTSNetAddressKind::Soldier});
		}
	}
}

void FRTSNetHostSquads::Update(UNetConnection& Connection, FRTSNetMoveSender& SoldierSender, const double HostNowSeconds,
                               const double WallSpeedScale, const double RoundTripSeconds)
{
	using namespace RTSNetHostSquadsPrivate;
	const double FrameSeconds = bM_HasUpdated
		                            ? FMath::Clamp(HostNowSeconds - M_LastUpdateHostSeconds, 0.0, MaxCountedFrameSeconds)
		                            : 0.0;
	M_LastUpdateHostSeconds = HostNowSeconds;
	bM_HasUpdated = true;
	M_Stats.NumSquadsNamed = 0;
	M_Stats.NumSoldiers = 0;
	M_Stats.NumSoldiersSent = 0;
	M_Stats.NumMoving = 0;
	const FRTSMatchStart* const Match = FRTSMatchStart::Find(Connection.GetWorld());
	const bool bCoop = Match && Match->GetIsCoopMatch();
	SoldierSender.BeginFrame();
	for (int32 RowIndex = M_Squads.Num() - 1; RowIndex >= 0; --RowIndex)
	{
		FSquadRow& Row = M_Squads[RowIndex];
		if (not IsValid(Row.Squad.Get()))
		{
			RemoveSquadRow(RowIndex, SoldierSender, HostNowSeconds);
			continue;
		}
		if (Row.SquadId == 0)
		{
			TryNameSquad(Connection, Row, HostNowSeconds);
		}
		if (Row.SquadId == 0)
		{
			continue;
		}
		++M_Stats.NumSquadsNamed;
		SyncMembers(Row, SoldierSender, HostNowSeconds);
		for (FMember& Member : Row.Members)
		{
			const bool bIsMoving = ReadMember(Row, Member, SoldierSender, HostNowSeconds, WallSpeedScale,
			                                  RoundTripSeconds, bCoop);
			M_Stats.NumSoldiersSent += Member.bIsInSender ? 1 : 0;
			M_Stats.NumMoving += bIsMoving ? 1 : 0;
			M_Stats.MovingSoldierSeconds += bIsMoving ? FrameSeconds : 0.0;
		}
		M_Stats.NumSoldiers += Row.Members.Num();
	}
	M_Stats.NumSquads = M_Squads.Num();
}

uint32 FRTSNetHostSquads::FindSquadId(const AActor* Squad) const
{
	for (const FSquadRow& Row : M_Squads)
	{
		if (Row.Squad.Get() == Squad)
		{
			return Row.SquadId;
		}
	}
	return 0;
}

bool FRTSNetHostSquads::FindSlotOfSoldier(const AActor* Soldier, FRTSNetSquadSlotId& OutSlotId, bool& bOutIsSent) const
{
	for (const FSquadRow& Row : M_Squads)
	{
		const FMember* const Member = Row.Members.FindByPredicate([Soldier](const FMember& Candidate)
		{
			return Candidate.Soldier.Get() == Soldier;
		});
		if (Member == nullptr)
		{
			continue;
		}
		OutSlotId.SquadId = Row.SquadId;
		OutSlotId.Slot = Member->Slot;
		bOutIsSent = Member->bIsInSender;
		return true;
	}
	return false;
}

bool FRTSNetHostSquads::FindLastReadOfSoldier(const AActor* Soldier, double& OutLastTickHostSeconds,
                                              FVector& OutFedPosition) const
{
	for (const FSquadRow& Row : M_Squads)
	{
		const FMember* const Member = Row.Members.FindByPredicate([Soldier](const FMember& Candidate)
		{
			return Candidate.Soldier.Get() == Soldier;
		});
		if (Member == nullptr)
		{
			continue;
		}
		OutLastTickHostSeconds = Member->Step.AtSeconds;
		OutFedPosition = Member->FedPosition;
		return Member->Step.bIsKnown;
	}
	return false;
}
