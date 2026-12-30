#include "PDMergePair.h"

#if RTS_WITH_MAP_TESTS
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "TimerManager.h"
#include "UObject/UObjectIterator.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/RTSEngagementStance/RTSAggroBehaviour.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderSession.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostUnits.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Net/Vision/RTSVisionBindings.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/ENUMS/Enum_UnitType.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Gifts/PDMergeGiftGeometry.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeNet.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDPoisonSubsystem.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/RTSMapTests/DamageHooks/DamageMapTestHooks.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"

namespace PDMergePairSpring
{
	constexpr int32 Lane = 1; // Cast, unlike CastReverse, always puts the Walker in the guest lane.
	constexpr uint32 FullSerial = 2;
	constexpr float StagingDistanceCm = 875.f;
	constexpr float StagingRadiusCm = 275.f;
	constexpr float StagingDriftCm = 40.f;
	constexpr float SettledSpeedCm = 10.f;
	constexpr float ThroughDistanceCm = 285.f;
	constexpr float FarSideClearanceCm = 55.f;
	constexpr float GuestSightRadiusCm = 550.f;
	constexpr uint32 ObservePastExpiryMs = 600;
	constexpr uint32 ArmVisibilityLeadMs = 350;
	constexpr float HealthTolerance = 0.02f;
	constexpr ESquadSubtype Infantry = ESquadSubtype::Squad_Rus_Mosin;

	uint32 Millis(const double Seconds)
	{
		return uint32(FMath::RoundToInt64(Seconds * 1000.0));
	}

	bool IsInfantry(const AActor& Actor)
	{
		const URTSComponent* RTS = Actor.FindComponentByClass<URTSComponent>();
		return IsValid(RTS) && RTS->GetOwningPlayer() == FRTSMatchSlots::Soviet
			&& RTS->GetUnitType() == EAllUnitType::UNType_Squad && RTS->GetUnitSubType() == static_cast<uint8>(Infantry);
	}

	bool Feet(const ASquadUnit& Soldier, FVector& Out)
	{
		const UCapsuleComponent* Capsule = Soldier.GetCapsuleComponent();
		if (not IsValid(Capsule))
		{
			return false;
		}
		Out = Soldier.GetActorLocation() - FVector::UpVector * Capsule->GetScaledCapsuleHalfHeight();
		return true;
	}

	FVector StagingPoint(const AActor& Walker)
	{
		return Walker.GetActorLocation() + Walker.GetActorForwardVector() * StagingDistanceCm;
	}

	bool BothSee(const AActor& Soldier)
	{
		return FRTSVisionBindings::CanTarget(Soldier, FRTSMatchSlots::Host)
			&& FRTSVisionBindings::CanTarget(Soldier, FRTSMatchSlots::Guest);
	}

	struct FOrdinaryRoster
	{
		uint64 NetId = 0;
		uint32 Live = 0;
		uint32 Shown = 0;
		TMap<uint8, ASquadUnit*> Members;
	};

	bool ReadHostRoster(const ARTSNetStateChannel& Channel, const ASquadController* Squad,
	                    const uint32 SquadId, FOrdinaryRoster& Out)
	{
		const auto& Squads = Channel.GetHostSquads();
		Out.Live = Squads.GetRoster().GetLiveMask(SquadId);
		if (not IsValid(Squad))
		{
			return Out.Live == 0;
		}
		const UNetConnection* Connection = Channel.GetNetConnection();
		if (not Connection || Squads.FindSquadId(Squad) != SquadId)
		{
			return false;
		}
		Out.NetId = FRTSNetHostUnits::GetUnitIdOfActor(*Connection, *Squad).Value;
		for (ASquadUnit* Soldier : Squad->GetSquadUnitsForNetRoster())
		{
			if (not IsValid(Soldier) || not Soldier->IsUnitAlive())
			{
				continue;
			}
			FRTSNetSquadSlotId Slot;
			bool bSent = false;
			if (not Squads.FindSlotOfSoldier(Soldier, Slot, bSent) || not Slot.GetIsValid() || Slot.SquadId != SquadId
				|| Out.Members.Contains(Slot.Slot))
			{
				return false;
			}
			Out.Members.Add(Slot.Slot, Soldier);
			if (bSent && BothSee(*Soldier) && Squads.GetRoster().GetIsSlotSentShown(SquadId, Slot.Slot))
			{
				Out.Shown |= 1u << Slot.Slot;
			}
		}
		return Out.NetId != 0;
	}

	void ReadGuestRoster(const FRTSNetClientSquads& Squads, const uint32 SquadId, FOrdinaryRoster& Out)
	{
		const auto* Row = Squads.GetRoster().FindSquad(SquadId);
		if (not Row)
		{
			return;
		}
		Out.NetId = Row->bHasIdentity && not Row->Key.bIsMapName && Row->OwningPlayer == FRTSMatchSlots::Soviet
			? Row->Key.NetId : 0;
		Out.Live = Row->LiveMask;
		const auto& Table = Squads.GetTable();
		for (uint8 Slot = 0; Slot < FRTSNetSquadSlotId::MaxSlots; ++Slot)
		{
			const int32 Index = Table.FindIndex(FRTSNetSquadSlotId{SquadId, Slot});
			if (Index == INDEX_NONE)
			{
				continue;
			}
			const auto& Entry = Table.GetSoldier(Index);
			ASquadUnit* Puppet = Cast<ASquadUnit>(Entry.Puppet.Get());
			if (not IsValid(Puppet))
			{
				continue;
			}
			Out.Members.Add(Slot, Puppet);
			const uint32 Bit = 1u << Slot;
			if ((Out.Live & Bit) && not (Row->HiddenMask & Bit) && Entry.bHasDrawn
				&& not Entry.bIsHidden && not Entry.bIsPuppetHidden && Puppet->GetIsHostDrivenPuppet()
				&& not Puppet->IsHidden() && not Entry.bDeathPlayed)
			{
				Out.Shown |= Bit;
			}
		}
	}
}

bool UPDMergePair::UsesSpring() const
{
	static const bool bRequested = FParse::Param(FCommandLine::Get(), TEXT("PDMergeSpring"));
	return bRequested && M_Case == TEXT("Cast");
}

bool UPDMergePair::ProtectSpringActor(const AActor& Actor) const
{
	const ASquadController* Squad = M_Spring.Squad.Get();
	if (not IsValid(Squad))
	{
		return false;
	}
	if (&Actor == Squad)
	{
		return true;
	}
	const ASquadUnit* Soldier = Cast<ASquadUnit>(&Actor);
	if (not Soldier)
	{
		Soldier = Cast<ASquadUnit>(Actor.GetParentActor());
	}
	if (not IsValid(Soldier))
	{
		Soldier = Cast<ASquadUnit>(Actor.GetAttachParentActor());
	}
	return IsValid(Soldier) && Soldier->GetHasSquadController() && Soldier->GetSquadControllerChecked().Get() == Squad;
}

void UPDMergePair::SpawnSpringSquad(const AActor& Walker)
{
	using namespace PDMergePairSpring;
	if (not FRTSPlayers::AreHostile(FRTSMatchSlots::Guest, FRTSMatchSlots::Soviet)
		|| not FRTSPlayers::AreHostile(FRTSMatchSlots::Host, FRTSMatchSlots::Soviet))
	{
		Finish(TEXT("spring_soviet_slot_not_hostile_to_both"));
		return;
	}
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	const FTrainingOption Option(EAllUnitType::UNType_Squad, static_cast<uint8>(Infantry));
	FVector Ground;
	const FVector Staging = StagingPoint(Walker);
	if (not IsValid(Spawner) || not Spawner->GetHasClassForTrainingOption(Option)
		|| not GlobalAbilityHelpers::TryFindGroundLocation(this, Staging, Ground))
	{
		Finish(TEXT("spring_missing_mosin_spawner_row_or_ground"));
		return;
	}
	M_Spring.bRequested = true;
	Log(TEXT("spring_spawn"), FString::Printf(TEXT("host_key=%llu stamp_ms=%u"),
		M_Lanes[Lane].Keys[0], Millis(GetWorld()->GetTimeSeconds())));
	const TWeakObjectPtr<UPDMergePair> WeakThis(this);
	constexpr int32 CrossingSquadIndex = 8;
	WatchSpawn(*Spawner, Option, CrossingSquadIndex);
	if (not Spawner->AsyncSpawnOptionAtLocation(Option, Ground, this, CrossingSquadIndex,
		[WeakThis](const FTrainingOption&, AActor* Unit, int32 Slot)
		{
			UPDMergePair* Pair = WeakThis.Get();
			if (not IsValid(Pair) || not Pair->ReceivedSpawn(Unit, Slot))
			{
				return;
			}
			ASquadController* Squad = Cast<ASquadController>(Unit);
			if (not IsValid(Squad) || not IsInfantry(*Squad))
			{
				Pair->Finish(TEXT("spring_wrong_spawned_hostile_squad"));
				return;
			}
			Pair->M_Spring.Squad = Squad;
			Squad->SetAutomaticCoverBlocked(true);
			Squad->SetAggroStance(ERTSAggroBehaviour::Stance_HoldPosition);
			// Consume the default delayed spawn move only for this fixture squad.
			Squad->SetSpawnRallyOrder([](ASquadController&) { return true; });
			Pair->HoldSpringInfantry(Squad);
		}, Walker.GetActorRotation(), FRTSMatchSlots::Soviet))
	{
		Finish(TEXT("spring_hostile_spawn_refused"));
	}
}

void UPDMergePair::ObserveSpringRoster(const ARTSNetStateChannel& Channel, const AActor& Walker)
{
	using namespace PDMergePairSpring;
	uint32 SquadId = M_Spring.SquadId;
	ASquadController* Squad = M_Spring.Squad.Get();
	M_Spring.bRosterShown = false;
	M_Spring.ShownMask = 0;
	FOrdinaryRoster Roster;
	if (bM_Host)
	{
		if (not SquadId && IsValid(Squad))
		{
			SquadId = Channel.GetHostSquads().FindSquadId(Squad);
		}
		if (not SquadId || not ReadHostRoster(Channel, Squad, SquadId, Roster))
		{
			return;
		}
	}
	else
	{
		const auto& Squads = Channel.GetClientSquads();
		if (not M_Spring.bCapturedPriorSquads)
		{
			for (const auto& Entry : Squads.GetRoster().GetSquads())
			{
				if (not Entry.Value.Key.bIsMapName && Entry.Value.Key.NetId)
				{
					M_Spring.PriorRuntimeSquads.Add(Entry.Value.Key.NetId);
				}
			}
			M_Spring.bCapturedPriorSquads = true;
			return;
		}
		if (not SquadId && M_CastLanes[Lane].Shots[0].bReleased)
		{
			SquadId = FindSpringGuestSquad(Squads, Walker);
		}
		if (not SquadId)
		{
			return;
		}
		Squad = Squads.FindSquadActor(SquadId);
		ReadGuestRoster(Squads, SquadId, Roster);
	}
	if (not M_Spring.SquadId)
	{
		if (IsValid(Squad) && Roster.NetId && Roster.Live && Roster.Live == Roster.Shown
			&& Roster.Members.Num() == FMath::CountBits(Roster.Live))
		{
			BindSpringOriginals(*Squad, SquadId, Roster.NetId, Roster.Live, Roster.Members);
		}
		return;
	}
	CheckSpringOriginals(Squad, Roster.NetId, Roster.Live, Roster.Shown, Roster.Members);
}

uint32 UPDMergePair::FindSpringGuestSquad(const FRTSNetClientSquads& Squads, const AActor& Walker)
{
	using namespace PDMergePairSpring;
	uint32 Match = 0;
	for (const auto& Entry : Squads.GetRoster().GetSquads())
	{
		const auto& Row = Entry.Value;
		ASquadController* Candidate = Squads.FindSquadActor(Entry.Key);
		if (not Row.bHasIdentity || Row.Key.bIsMapName || not Row.Key.NetId || Row.OwningPlayer != FRTSMatchSlots::Soviet
			|| M_Spring.PriorRuntimeSquads.Contains(Row.Key.NetId) || not IsValid(Candidate) || not IsInfantry(*Candidate)
			|| FVector::DistSquared2D(Candidate->GetActorLocation(), StagingPoint(Walker)) > FMath::Square(StagingRadiusCm))
		{
			continue;
		}
		if (Match)
		{
			Finish(TEXT("spring_ambiguous_new_mosin_roster"));
			return 0;
		}
		Match = Entry.Key;
	}
	return Match;
}

void UPDMergePair::BindSpringOriginals(ASquadController& Squad, const uint32 SquadId, const uint64 NetId,
	const uint32 Mask, const TMap<uint8, ASquadUnit*>& Members)
{
	using namespace PDMergePairSpring;
	if (bM_Host && (not Squad.GetIsSquadFullyLoadedAndInitialized() || not Squad.GetIsUnitIdle()
		|| Squad.GetSquadUnitsCount() != FMath::CountBits(Mask) || not HoldSpringInfantry(&Squad)))
	{
		return;
	}
	TArray<FSpringBody> Observed;
	for (const auto& Member : Members)
	{
		ASquadUnit* Soldier = Member.Value;
		FSpringBody Sample;
		if (not Soldier->GetHasSquadController() || Soldier->GetSquadControllerChecked().Get() != &Squad
			|| not Feet(*Soldier, Sample.Feet) || (bM_Host && Soldier->GetVelocity().SizeSquared2D() > FMath::Square(SettledSpeedCm)))
		{
			return;
		}
		const UHealthComponent* HP = Soldier->FindComponentByClass<UHealthComponent>();
		if (bM_Host && (not IsValid(HP) || HP->GetCurrentHealth() <= 0.f
			|| not FMath::IsNearlyEqual(HP->GetCurrentHealth(), HP->GetMaxHealth(), HealthTolerance)))
		{
			Finish(TEXT("spring_mosin_damaged_before_crossing"));
			return;
		}
		Sample.Original = Soldier;
		Sample.Slot = Member.Key;
		Sample.LastHP = IsValid(HP) ? HP->GetCurrentHealth() : 0.f;
		Observed.Add(Sample);
	}
	M_Spring.Squad = &Squad;
	M_Spring.SquadId = SquadId;
	M_Spring.NetId = NetId;
	M_Spring.InitialMask = Mask;
	M_Spring.LiveMask = Mask;
	M_Spring.ShownMask = Mask;
	M_Spring.bRosterShown = true;
	M_Spring.Bodies = MoveTemp(Observed);
	if (bM_Host)
	{
		M_Spring.DamageHandle = FDamageMapTestHooks::OnDamageApplied().AddUObject(this, &UPDMergePair::OnSpringDamage);
		// The smoke counter sums all magazine drops. Name the weapons present at staging, even after the verdict.
		for (TObjectIterator<UWeaponState> It; It; ++It)
		{
			if (IsValid(*It) && not It->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject) && It->GetWorld() == GetWorld())
			{
				M_Spring.Magazines.Add(*It, It->GetCurrentMagCapacity());
			}
		}
		GetWorld()->GetTimerManager().SetTimer(M_Spring.MagazineTimer, this, &UPDMergePair::SampleSpringMagazines, .05f, true);
	}
	for (const FSpringBody& Body : M_Spring.Bodies)
	{
		Log(TEXT("spring_roster"), FString::Printf(TEXT("host_key=%llu squad=%u net_id=%llu slot=%u owner=%u live_mask=%u shown=1"),
			M_Lanes[Lane].Keys[0], SquadId, NetId, Body.Slot, FRTSMatchSlots::Soviet, Mask));
	}
}

void UPDMergePair::SampleSpringMagazines()
{
	for (auto& Entry : M_Spring.Magazines)
	{
		UWeaponState* Weapon = Entry.Key.Get();
		if (not IsValid(Weapon))
		{
			continue;
		}
		const int32 Current = Weapon->GetCurrentMagCapacity();
		if (Current < Entry.Value)
		{
			UE_LOG(LogTemp, Display, TEXT("PD_MERGE_SPRING_MAG ms=%u afterVerdict=%d actor=%s weapon=%s before=%d after=%d"),
				PDMergePairSpring::Millis(GetWorld()->GetTimeSeconds()), bM_Finished,
				*GetNameSafe(FDamageMapTestHooks::GetFiringActorOfWeaponState(Weapon)), *Weapon->GetPathName(), Entry.Value, Current);
		}
		Entry.Value = Current;
	}
}

void UPDMergePair::CheckSpringOriginals(const ASquadController* Squad, const uint64 NetId, const uint32 Live,
	const uint32 Shown, const TMap<uint8, ASquadUnit*>& Members)
{
	if ((NetId && NetId != M_Spring.NetId) || (Live && not NetId)
		|| (IsValid(Squad) && Squad != M_Spring.Squad.Get()) || (Live & ~M_Spring.InitialMask))
	{
		Finish(TEXT("spring_squad_or_original_slot_replaced"));
		return;
	}
	for (const auto& Member : Members)
	{
		const FSpringBody* Original = M_Spring.Bodies.FindByPredicate([&Member](const FSpringBody& Body)
		{
			return Body.Slot == Member.Key;
		});
		if (not Original || Original->Original.Get() != Member.Value)
		{
			Finish(TEXT("spring_original_actor_replaced"));
			return;
		}
	}
	const uint32 Removed = M_Spring.InitialMask & ~Live;
	if (bM_Host ? (Removed & ~M_Spring.LostMask) != 0 : (Live & M_Spring.LostMask) != 0)
	{
		Finish(TEXT("spring_unproved_loss_or_reused_slot"));
		return;
	}
	if (not bM_Host)
	{
		M_Spring.LostMask |= Removed;
	}
	M_Spring.LiveMask = Live;
	M_Spring.ShownMask = Shown;
	M_Spring.bRosterShown = Live == Shown && Removed == M_Spring.LostMask && (not Live || IsValid(Squad));
}

bool UPDMergePair::HoldSpringInfantry(ASquadController* Squad)
{
	if (not IsValid(Squad))
	{
		return false;
	}
	bool bReady = true;
	for (ASquadUnit* Soldier : Squad->GetSquadUnitsForNetRoster())
	{
		if (not IsValid(Soldier) || not Soldier->IsUnitAlive())
		{
			continue;
		}
		// Do not let an autonomous approach pre-empt the measured crossing. Never stop the test Move or recross.
		if (Squad == M_Spring.Squad.Get() && M_Spring.Step == ESpringStep::Staging && Soldier->GetIsPathFollowingActive())
		{
			if (AController* Driver = Soldier->GetController(); IsValid(Driver))
			{
				UE_LOG(LogTemp, Display, TEXT("PD_MERGE_SPRING_HOLD soldier=%s position=%s ms=%u"),
					*GetNameSafe(Soldier), *Soldier->GetActorLocation().ToString(), PDMergePairSpring::Millis(GetWorld()->GetTimeSeconds()));
				Driver->StopMovement();
			}
		}
		AInfantryWeaponMaster* Weapon = Soldier->GetInfantryWeapon();
		if (not IsValid(Weapon))
		{
			bReady = false;
			continue;
		}
		if (not Weapon->GetIsWeaponFireLocked())
		{
			Weapon->LockWeaponFire();
		}
	}
	return bReady;
}

bool UPDMergePair::HoldSpringWeapons()
{
	bool bReady = true;
	for (const FLane& Lane : M_Lanes)
	{
		ATankMaster* Tank = Cast<ATankMaster>(Lane.Actors[0].Get());
		if (IsValid(Tank) && not Tank->GetHasMountedWeaponLock())
		{
			Tank->AcquireMountedWeaponLock(this);
			M_Spring.HeldHosts.Add(Tank);
		}
		for (int32 Role = 1; Role < UE_ARRAY_COUNT(Lane.Actors); ++Role)
		{
			ASquadController* Pack = Cast<ASquadController>(Lane.Actors[Role].Get());
			if (IsValid(Pack))
			{
				bReady &= HoldSpringInfantry(Pack);
			}
		}
	}
	return bReady;
}

bool UPDMergePair::MoveSpringSquad(ASquadController& Squad, const FVector& Point, const FVector& Direction)
{
	FVector Ground;
	if (not GlobalAbilityHelpers::TryFindGroundLocation(this, Point, Ground)
		|| Squad.MoveToLocation(Ground, true, Direction.Rotation()) != ECommandQueueError::NoError)
	{
		Finish(TEXT("spring_native_move_refused_or_no_ground"));
		return false;
	}
	return true;
}

void UPDMergePair::TickSpring(const FRTSMatchStart& Start)
{
	using namespace PDMergePairSpring;
	AActor* Walker = M_Lanes[Lane].Actors[0].Get();
	if (not IsValid(Walker))
	{
		Finish(TEXT("spring_walker_lost"));
		return;
	}
	const ARTSNetStateChannel* Channel = Start.Channel.Get();
	if (not IsValid(Channel))
	{
		return;
	}
	bool bHeld = true;
	if (bM_Host)
	{
		bHeld = HoldSpringWeapons();
		if (not M_Spring.bRequested && bHeld && M_Lanes[Lane].LastPaid == 12 && M_CastLanes[Lane].Shots[0].bReleased)
		{
			SpawnSpringSquad(*Walker);
			return;
		}
		if (ASquadController* Squad = M_Spring.Squad.Get(); IsValid(Squad))
		{
			bHeld &= HoldSpringInfantry(Squad);
		}
	}
	ObserveSpringRoster(*Channel, *Walker);
	if (not bM_Finished && not bM_Host && M_Spring.SquadId)
	{
		CheckSpringVision(Start, *Channel);
	}
	if (bM_Finished || not bM_Host || not M_Spring.SquadId || M_Spring.Step == ESpringStep::Complete)
	{
		return;
	}
	const FCastShot& Shot = M_CastLanes[Lane].Shots[1];
	if (not Shot.bArmed)
	{
		return;
	}
	if (not bHeld)
	{
		Finish(TEXT("spring_missing_weapon_hold_at_full_wire"));
		return;
	}
	FPDMergeSettings Settings;
	if (not PDMerge::GetSettings(*Walker, Settings) || Settings.Shape != EPDGiftShape::Wire)
	{
		Finish(TEXT("spring_missing_wire_catalog"));
		return;
	}
	const uint32 NowMs = Millis(GetWorld()->GetTimeSeconds());
	if (M_Spring.Step != ESpringStep::Staging || NowMs >= Shot.StartMs + Millis(Settings.DelaySeconds) + ArmVisibilityLeadMs)
	{
		TrackSpringCrossing(Shot, Settings, NowMs);
	}
}

void UPDMergePair::TrackSpringCrossing(const FCastShot& Shot, const FPDMergeSettings& Settings, const uint32 NowMs)
{
	using namespace PDMergePairSpring;
	ASquadController* Squad = M_Spring.Squad.Get();
	if (not IsValid(Squad))
	{
		Finish(TEXT("spring_mosin_squad_lost_before_recross"));
		return;
	}
	FPDGiftCast Wire;
	Wire.Aim = Shot.Aim;
	Wire.Origin = Shot.Origin;
	if (M_Spring.Step == ESpringStep::Staging)
	{
		StartSpringCrossing(*Squad, Wire, Settings, Shot, NowMs);
		return;
	}
	if (M_Spring.Step == ESpringStep::Crossing || M_Spring.Step == ESpringStep::Returning)
	{
		TrackSpringBodies(*Squad, Wire, Settings, Shot, NowMs);
		return;
	}
	if (NowMs >= Shot.EndMs + ObservePastExpiryMs)
	{
		const bool bSawEntry = M_Spring.Bodies.ContainsByPredicate([](const FSpringBody& Body) { return Body.bEntered; });
		if (not bSawEntry || not M_Spring.DirectHits || not M_Spring.PoisonTicks || not M_Spring.NativePoisonCount
			|| not Shot.bReleased || M_Spring.FirstDirectMs >= Shot.EndMs)
		{
			Finish(TEXT("spring_missing_early_clear_or_native_damage_and_venom"));
			return;
		}
		Log(TEXT("spring_complete"), FString::Printf(TEXT("host_key=%llu squad=%u serial=%u stamp_ms=%u direct=%d venom=%d native_count=%d"),
			M_Lanes[Lane].Keys[0], M_Spring.SquadId, FullSerial, NowMs, M_Spring.DirectHits,
			M_Spring.PoisonTicks, M_Spring.NativePoisonCount));
		M_Spring.Step = ESpringStep::Complete;
	}
}

void UPDMergePair::StartSpringCrossing(ASquadController& Squad, const FPDGiftCast& Wire,
	const FPDMergeSettings& Settings, const FCastShot& Shot, const uint32 NowMs)
{
	using namespace PDMergePairSpring;
	const auto* Poison = GetWorld()->GetSubsystem<UPDPoisonSubsystem>();
	const FVector Axis = PDMergeGifts::Direction(Wire);
	if (not IsValid(Poison) || Poison->GetPoisonedCount() || NowMs >= Shot.EndMs || M_Spring.DirectHits || Axis.IsNearlyZero()
		|| not M_Spring.bRosterShown || M_Spring.LiveMask != M_Spring.InitialMask || not Squad.GetIsUnitIdle())
	{
		Finish(TEXT("spring_no_clean_armed_start"));
		return;
	}
	for (FSpringBody& Body : M_Spring.Bodies)
	{
		ASquadUnit* Soldier = Body.Original.Get();
		FVector FeetNow = FVector::ZeroVector;
		if (not IsValid(Soldier) || not Soldier->IsUnitAlive() || not Feet(*Soldier, FeetNow)
			|| FVector::DistSquared2D(FeetNow, Body.Feet) > FMath::Square(StagingDriftCm)
			|| Soldier->GetVelocity().SizeSquared2D() > FMath::Square(SettledSpeedCm)
			|| FVector::DotProduct(FeetNow - Wire.Aim, Axis) <= Settings.WireWidthCm * 0.5
			|| not BothSee(*Soldier))
		{
			UE_LOG(LogTemp, Display, TEXT("PD_MERGE_SPRING_STAGE slot=%u valid=%d alive=%d drift=%.2f speed=%.2f along=%.2f halfWidth=%.2f visible=%d"),
				Body.Slot, IsValid(Soldier), IsValid(Soldier) && Soldier->IsUnitAlive(), FVector::Dist2D(FeetNow, Body.Feet),
				IsValid(Soldier) ? Soldier->GetVelocity().Size2D() : -1., FVector::DotProduct(FeetNow - Wire.Aim, Axis),
				Settings.WireWidthCm * .5, IsValid(Soldier) && BothSee(*Soldier));
			Finish(TEXT("spring_body_moved_or_not_visible_outside_armed_wire"));
			return;
		}
		Body.Feet = FeetNow;
	}
	M_Spring.LastSampleMs = NowMs;
	if (MoveSpringSquad(Squad, Wire.Aim - Axis * ThroughDistanceCm, -Axis))
	{
		M_Spring.Step = ESpringStep::Crossing;
		Log(TEXT("spring_move"), FString::Printf(TEXT("host_key=%llu squad=%u serial=%u stamp_ms=%u width=%.3f length=%.3f cap=%d"),
			M_Lanes[Lane].Keys[0], M_Spring.SquadId, FullSerial, NowMs, Settings.WireWidthCm,
			Settings.WireLengthCm, Settings.MaxVictims));
	}
}

void UPDMergePair::TrackSpringBodies(ASquadController& Squad, const FPDGiftCast& Wire,
	const FPDMergeSettings& Settings, const FCastShot& Shot, const uint32 NowMs)
{
	using namespace PDMergePairSpring;
	if (NowMs >= Shot.EndMs)
	{
		Finish(TEXT("spring_second_crossing_missing_before_original_expiry"));
		return;
	}
	const FVector Axis = PDMergeGifts::Direction(Wire);
	const bool bReturning = M_Spring.Step == ESpringStep::Returning;
	const double FarSide = -Settings.WireWidthCm * 0.5 - FarSideClearanceCm;
	bool bSurvivorPastWire = false;
	for (FSpringBody& Body : M_Spring.Bodies)
	{
		ASquadUnit* Soldier = Body.Original.Get();
		FVector FeetNow;
		if (not IsValid(Soldier) || not Feet(*Soldier, FeetNow))
		{
			continue;
		}
		const double Before = FVector::DotProduct(Body.Feet - Wire.Aim, Axis);
		const double After = FVector::DotProduct(FeetNow - Wire.Aim, Axis);
		const bool bOutside = Soldier->IsUnitAlive() && After < FarSide;
		Body.bPassedFarSide |= not bReturning && Body.bEntered && bOutside;
		bSurvivorPastWire |= Body.bPassedFarSide && bOutside;
		double Fraction = 0.;
		if (not bReturning && not Body.bEntered && After < Before && BothSee(*Soldier)
			&& PDMergeGifts::FirstWireContact(Wire, Settings, Body.Feet, FeetNow, Fraction))
		{
			LogSpringEntry(Body, FMath::Lerp(Body.Feet, FeetNow, Fraction), NowMs);
		}
		if (bReturning && Body.bPassedFarSide && Before < 0. && After >= 0.
			&& Soldier->IsUnitAlive() && BothSee(*Soldier))
		{
			const FVector Centre = FMath::Lerp(Body.Feet, FeetNow, -Before / (After - Before));
			if (PDMergeGifts::FirstWireContact(Wire, Settings, Centre, Centre, Fraction))
			{
				Log(TEXT("spring_recross"), FString::Printf(
					TEXT("host_key=%llu squad=%u slot=%u serial=%u stamp_ms=%u point_x=%.3f point_y=%.3f point_z=%.3f"),
					M_Lanes[Lane].Keys[0], M_Spring.SquadId, Body.Slot,
					FullSerial, NowMs, Centre.X, Centre.Y, Centre.Z));
				M_Spring.Step = ESpringStep::Observing;
				return;
			}
		}
		Body.Feet = FeetNow;
	}
	M_Spring.LastSampleMs = NowMs;
	if (not bReturning && bSurvivorPastWire && M_Spring.FirstDirectMs && Shot.bReleased
		&& MoveSpringSquad(Squad, Wire.Aim + Axis * ThroughDistanceCm, Axis))
	{
		M_Spring.Step = ESpringStep::Returning;
		Log(TEXT("spring_turn"), FString::Printf(TEXT("host_key=%llu squad=%u serial=%u stamp_ms=%u"),
			M_Lanes[Lane].Keys[0], M_Spring.SquadId, FullSerial, NowMs));
	}
}

void UPDMergePair::LogSpringEntry(FSpringBody& Body, const FVector& Point, const uint32 NowMs)
{
	using namespace PDMergePairSpring;
	Body.bEntered = true;
	Log(TEXT("spring_entry"), FString::Printf(
		TEXT("host_key=%llu squad=%u slot=%u serial=%u from_ms=%u stamp_ms=%u point_x=%.3f point_y=%.3f point_z=%.3f"),
		M_Lanes[Lane].Keys[0], M_Spring.SquadId, Body.Slot, FullSerial,
		M_Spring.LastSampleMs, NowMs, Point.X, Point.Y, Point.Z));
}

void UPDMergePair::OnSpringDamage(const FMapTestDamageReport& Report)
{
	using namespace PDMergePairSpring;
	AActor* Victim = Report.Victim.Get();
	if (not IsValid(Victim) || Victim->GetWorld() != GetWorld() || bM_Finished)
	{
		return;
	}
	FSpringBody* Body = M_Spring.Bodies.FindByPredicate([Victim](const FSpringBody& Entry)
	{
		return Entry.Original.Get() == Victim;
	});
	if (not Body)
	{
		return;
	}
	AActor* Walker = M_Lanes[Lane].Actors[0].Get();
	const bool bDirect = IsValid(Walker) && Report.AttackingActor.Get() == Walker
		&& Report.AttackingPlayer == FRTSMatchSlots::Guest;
	const auto* Squad = M_Spring.Squad.Get();
	const auto* Marker = IsValid(Squad) ? Squad->FindComponentByClass<UBehaviourComp>() : nullptr;
	const bool bNativeVenom = M_Spring.FirstDirectMs && Report.AttackingActor.IsExplicitlyNull()
		&& Report.AttackingPlayer == INDEX_NONE && IsValid(Marker)
		&& IsValid(Marker->GetBehaviourByClass(UPDPoisonBehaviour::StaticClass()));
	const FCastShot& Shot = M_CastLanes[Lane].Shots[1];
	const uint32 NowMs = Millis(GetWorld()->GetTimeSeconds());
	const auto* HP = Victim->FindComponentByClass<UHealthComponent>();
	const float After = IsValid(HP) ? HP->GetCurrentHealth() : -1.f;
	const uint32 Bit = 1u << Body->Slot;
	const bool bLossMatches = FMath::IsNearlyEqual(Body->LastHP - After, Report.AppliedDamage, HealthTolerance);
	const bool bCrossing = M_Spring.Step == ESpringStep::Crossing;
	const bool bSamePulse = not M_Spring.FirstDirectMs || M_Spring.FirstDirectMs == NowMs;
	UE_LOG(LogTemp, Display,
		TEXT("PD_MERGE_SPRING_DAMAGE attacker=%s walker=%s player=%d victim=%s owner=%d Before=%.5f After=%.5f AppliedDamage=%.5f ")
		TEXT("slot=%u bit=%u lost=%u ms=%u first_ms=%u end_ms=%u step=%d crossing=%d entered=%d direct=%d venom=%d alreadyHit=%d ")
		TEXT("killed=%d killMatches=%d ownerMatches=%d validHP=%d positive=%d lossMatches=%d beforeEnd=%d samePulse=%d"),
		*GetNameSafe(Report.AttackingActor.Get()), *GetNameSafe(Walker), Report.AttackingPlayer, *GetNameSafe(Victim),
		Report.VictimOwner, Body->LastHP, After, Report.AppliedDamage, Body->Slot, Bit, M_Spring.LostMask & Bit, NowMs,
		M_Spring.FirstDirectMs, Shot.EndMs, int32(M_Spring.Step), bCrossing, Body->bEntered, bDirect, bNativeVenom,
		Body->bDirect, Report.bKilled, Report.bKilled == (After == 0.f), Report.VictimOwner == FRTSMatchSlots::Soviet,
		After >= 0.f, Report.AppliedDamage > 0.f, bLossMatches, NowMs < Shot.EndMs, bSamePulse);
	if ((M_Spring.LostMask & Bit) || (Report.bKilled != (After == 0.f)) || (not bDirect && not bNativeVenom)
		|| Report.VictimOwner != FRTSMatchSlots::Soviet || After < 0.f || Report.AppliedDamage <= 0.f || not bLossMatches
		|| (bDirect && (Body->bDirect || not bCrossing || NowMs >= Shot.EndMs || not bSamePulse)))
	{
		Finish(TEXT("spring_unexpected_damage_or_repeated_direct_hit"));
		return;
	}
	if (bDirect)
	{
		Body->bDirect = true;
		M_Spring.FirstDirectMs = NowMs;
		++M_Spring.DirectHits;
	}
	else
	{
		const auto* Poison = GetWorld()->GetSubsystem<UPDPoisonSubsystem>();
		if (IsValid(Poison))
		{
			M_Spring.NativePoisonCount = FMath::Max(M_Spring.NativePoisonCount, Poison->GetPoisonedCount());
		}
		++M_Spring.PoisonTicks;
	}
	Log(TEXT("spring_damage"), FString::Printf(
		TEXT("host_key=%llu squad=%u slot=%u serial=%u stamp_ms=%u damage_kind=%s before=%.5f after=%.5f loss=%.5f killed=%u native_count=%d"),
		M_Lanes[Lane].Keys[0], M_Spring.SquadId, Body->Slot, FullSerial, NowMs,
		bDirect ? TEXT("direct") : TEXT("venom"), Body->LastHP, After, Report.AppliedDamage,
		Report.bKilled ? 1u : 0u, M_Spring.NativePoisonCount));
	Body->LastHP = After;
	if (Report.bKilled)
	{
		M_Spring.LostMask |= Bit;
	}
	M_Spring.bRosterShown = false;
}

void UPDMergePair::CheckSpringVision(const FRTSMatchStart& Start, const ARTSNetStateChannel& Channel)
{
	using namespace PDMergePairSpring;
	if (M_Spring.InstalledMs && not M_Spring.bObservedDrawTime)
	{
		LogSpringDistances(Start, Channel, false);
	}
	if (M_CastLanes[Lane].Shots[1].StartMs)
	{
		return;
	}
	// A drawn roster slot can precede its order address and first fog picture.
	const auto* Vision = FRTSVisionBindings::Find(GetWorld());
	uint32 Bound = 0;
	uint32 Resolved = 0;
	uint32 Tracked = 0;
	uint32 Eligible = 0;
	uint32 Lit = 0;
	for (const FSpringBody& Body : M_Spring.Bodies)
	{
		ASquadUnit* Soldier = Body.Original.Get();
		if (not Vision || not IsValid(Soldier))
		{
			continue;
		}
		const uint32 Bit = 1u << Body.Slot;
		const FRTSNetSquadSlotId Slot{M_Spring.SquadId, Body.Slot};
		const FRTSNetAddress Address{Slot.ToUnitId().Value, ERTSNetAddressKind::Soldier};
		Bound |= Start.Orders && Start.Orders->Resolver.Bindings.Contains(Address.Key()) ? Bit : 0u;
		Resolved |= Channel.OrderActor(Address) == Soldier ? Bit : 0u;
		Tracked |= Vision->IsTrackedAndShown(*Soldier) ? Bit : 0u;
		Eligible |= FRTSVisionBindings::Eligible(Soldier) ? Bit : 0u;
		Lit |= Vision->Visible(FVector2D(Soldier->GetActorLocation())) ? Bit : 0u;
	}
	const uint32 Ready = M_Spring.ShownMask & Tracked & Eligible & Lit;
	M_Spring.bRosterShown &= Ready == M_Spring.InitialMask;
	const double Now = GetWorld()->GetTimeSeconds();
	if (Ready != M_Spring.LastSightMask || Now >= M_Spring.NextSightLog)
	{
		M_Spring.LastSightMask = Ready;
		M_Spring.NextSightLog = Now + 1.;
		UE_LOG(LogTemp, Display, TEXT("PD_MERGE_SPRING_READY ms=%u squad=%u roster=%u bound=%u resolved=%u tracked=%u eligible=%u lit=%u ready=%u"),
			Millis(Now), M_Spring.SquadId, M_Spring.ShownMask, Bound, Resolved, Tracked, Eligible, Lit, Ready);
	}
}

void UPDMergePair::LogSpringDistances(const FRTSMatchStart& Start, const ARTSNetStateChannel& Channel, const bool bReceipt)
{
	using namespace PDMergePairSpring;
	const auto& Squads = Channel.GetClientSquads();
	const uint64 DrawMs = Squads.GetHasRenderTime() && Start.HostTick
		? FRTSVisionBindings::DrawTime(Start.SimulationMs, Start.MovementMs, Start.RateMilli, Squads.GetRenderHostSeconds()) : 0;
	if (not bReceipt && DrawMs < M_Spring.InstalledMs)
	{
		return;
	}
	const FCastShot& Shot = M_CastLanes[Lane].Shots[1];
	const FVector Axis = (Shot.Aim - Shot.Origin).GetSafeNormal2D();
	const FVector Across = FVector::CrossProduct(FVector::UpVector, Axis);
	const AActor* Walker = M_Lanes[Lane].Actors[0].Get();
	FPDMergeSettings Settings;
	if (not IsValid(Walker) || not PDMerge::GetSettings(*Walker, Settings))
	{
		Finish(TEXT("spring_missing_draw_geometry"));
		return;
	}
	const auto* Vision = FRTSVisionBindings::Find(GetWorld());
	const auto& Table = Squads.GetTable();
	for (const FSpringBody& Body : M_Spring.Bodies)
	{
		const int32 Index = Table.FindIndex(FRTSNetSquadSlotId{M_Spring.SquadId, Body.Slot});
		ASquadUnit* Soldier = Body.Original.Get();
		if (Index == INDEX_NONE || not IsValid(Soldier) || Table.GetSoldier(Index).Puppet.Get() != Soldier)
		{
			continue;
		}
		const auto& Entry = Table.GetSoldier(Index);
		const FVector Position = Entry.DrawnPosition;
		const FVector Delta = Position - Shot.Aim;
		const double Along = FMath::Abs(FVector::DotProduct(Delta, Axis));
		const double Beyond = FMath::Max(0., FMath::Abs(FVector::DotProduct(Delta, Across)) - Settings.WireLengthCm * .5);
		const double Outside = FMath::Max(0., Along - Settings.WireWidthCm * .5);
		UE_LOG(LogTemp, Display,
			TEXT("PD_MERGE_SPRING_DRAW phase=%s slot=%u contact_ms=%u draw_ms=%llu delay_ms=%.2f shown=%d tracked=%d eligible=%d lit=%d moving=%d ")
			TEXT("x=%.2f y=%.2f pointCm=%.2f strandCm=%.2f outsideCm=%.2f"),
			bReceipt ? TEXT("receipt") : TEXT("contact"), Body.Slot, M_Spring.InstalledMs, DrawMs,
			Channel.GetHostClock().GetAppliedInterpolationDelay() * 1000., (M_Spring.ShownMask & (1u << Body.Slot)) != 0,
			Vision && Vision->IsTrackedAndShown(*Soldier), FRTSVisionBindings::Eligible(Soldier),
			Vision && Vision->Visible(FVector2D(Position)), Entry.bWasDrawnMoving, Position.X, Position.Y,
			FVector::Dist2D(Position, M_Spring.InstalledPoint), FMath::Sqrt(Along * Along + Beyond * Beyond),
			FMath::Sqrt(Outside * Outside + Beyond * Beyond));
	}
	M_Spring.bObservedDrawTime = DrawMs >= M_Spring.InstalledMs;
}

void UPDMergePair::ObserveInstalledSpring(const PDMerge::Net::FHostState& Observation)
{
	using namespace PDMergePairSpring;
	const FCastShot& Shot = M_CastLanes[Lane].Shots[1];
	if (Observation.SpringSerial != FullSerial || not Shot.bArmed || Observation.Paid != 12
		|| Observation.SpringMs < Shot.StartMs || Observation.SpringMs >= Shot.EndMs
		|| (M_Spring.InstalledMs && (Observation.SpringMs != M_Spring.InstalledMs
			|| Observation.SpringPoint != M_Spring.InstalledPoint)))
	{
		Finish(TEXT("spring_guest_unexpected_serial_stamp_or_point"));
		return;
	}
	if (M_Spring.InstalledMs)
	{
		return; // Multiple ticks can read the same installed facet.
	}
	const AActor* Walker = M_Lanes[Lane].Actors[0].Get();
	const auto* Vision = FRTSVisionBindings::Find(GetWorld());
	// Check actual sight at receipt as well as the roster proof. The draw clock is observed separately.
	M_Spring.InstalledPoint = Observation.SpringPoint;
	M_Spring.InstalledMs = Observation.SpringMs;
	if (const auto* Start = FRTSMatchStart::Find(GetWorld()); Start && Start->Channel.IsValid())
	{
		LogSpringDistances(*Start, *Start->Channel.Get(), true);
	}
	uint32 NearbyShown = 0;
	uint32 Tracked = 0;
	double NearestCm = -1.;
	for (const FSpringBody& Body : M_Spring.Bodies)
	{
		ASquadUnit* Soldier = Body.Original.Get();
		const uint32 Bit = 1u << Body.Slot;
		if (not Vision || not IsValid(Soldier) || not (Bit & M_Spring.ShownMask & M_Spring.LiveMask))
		{
			continue;
		}
		Tracked |= Vision->IsTrackedAndShown(*Soldier) ? Bit : 0u;
		const FVector Position = Soldier->GetActorLocation();
		const double DistanceCm = FVector::Dist2D(Position, Observation.SpringPoint);
		NearestCm = NearestCm < 0. ? DistanceCm : FMath::Min(NearestCm, DistanceCm);
		if (DistanceCm <= GuestSightRadiusCm && (Tracked & Bit) && FRTSVisionBindings::Eligible(Soldier)
			&& Vision->Visible(FVector2D(Position.X, Position.Y)))
		{
			NearbyShown |= Bit;
		}
	}
	const bool bGround = Vision && Vision->Visible(FVector2D(Observation.SpringPoint.X, Observation.SpringPoint.Y));
	UE_LOG(LogTemp, Display,
		TEXT("PD_MERGE_SPRING_SIGHT squad=%u walker=%s vision=%d ground=%d live=%u shown=%u tracked=%u nearby=%u nearestCm=%.2f"),
		M_Spring.SquadId, *GetNameSafe(Walker), Vision != nullptr, bGround, M_Spring.LiveMask, M_Spring.ShownMask,
		Tracked, NearbyShown, NearestCm);
	if (not M_Spring.SquadId || not IsValid(Walker) || not NearbyShown || not bGround)
	{
		Finish(TEXT("spring_guest_missing_shown_crossing_squad_or_ground"));
		return;
	}
	Log(TEXT("spring_installed"), FString::Printf(
		TEXT("host_key=%llu squad=%u serial=%u spring_ms=%u stamp_ms=%u point_x=%.3f point_y=%.3f point_z=%.3f"),
		M_Lanes[Lane].Keys[0], M_Spring.SquadId, Observation.SpringSerial, Observation.SpringMs,
		Observation.Header.StampMs, Observation.SpringPoint.X, Observation.SpringPoint.Y, Observation.SpringPoint.Z));
}

bool UPDMergePair::AllowSpringRelease(const int32 LaneIndex, const int32 ShotIndex, const uint32 StampMs) const
{
	using namespace PDMergePairSpring;
	const uint32 SpringMs = bM_Host ? M_Spring.FirstDirectMs : M_Spring.InstalledMs;
	return LaneIndex == Lane && ShotIndex + 1 == FullSerial && SpringMs && StampMs >= SpringMs;
}

bool UPDMergePair::HasSpringProof() const
{
	return M_Spring.bRosterShown && (bM_Host ? M_Spring.Step == ESpringStep::Complete : M_Spring.InstalledMs != 0 && M_Spring.bObservedDrawTime);
}

void UPDMergePair::LogSpringSurvivors() const
{
	using namespace PDMergePairSpring;
	Log(TEXT("spring_survivors"), FString::Printf(TEXT("host_key=%llu squad=%u net_id=%llu live_mask=%u"),
		M_Lanes[Lane].Keys[0], M_Spring.SquadId, M_Spring.NetId, M_Spring.LiveMask));
}

void UPDMergePair::UnbindSpring(const bool bWorldEnding)
{
	if (M_Spring.DamageHandle.IsValid())
	{
		FDamageMapTestHooks::OnDamageApplied().Remove(M_Spring.DamageHandle);
		M_Spring.DamageHandle.Reset();
	}
	if (not bWorldEnding)
	{
		return;
	}
	if (M_Spring.MagazineTimer.IsValid() && GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(M_Spring.MagazineTimer);
	}
	for (const TWeakObjectPtr<AActor>& Host : M_Spring.HeldHosts)
	{
		ATankMaster* Tank = Cast<ATankMaster>(Host.Get());
		if (IsValid(Tank))
		{
			Tank->ReleaseMountedWeaponLock(this, false);
		}
	}
}
#endif
