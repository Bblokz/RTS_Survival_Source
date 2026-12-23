#include "RTSGuestViewPlayCheck.h"

#if RTS_WITH_MAP_TESTS
#include "Engine/World.h"
#include "EngineUtils.h"
#include "UObject/UnrealType.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundBase.h"
#include "RTS_Survival/Audio/RTSVoiceLines/RTSVoicelines.h"
#include "RTS_Survival/Audio/SpacialVoiceLinePlayer/SquadUnitSpacialVoiceLinePlayer/SquadUnitSpatialVoiceLinePlayer.h"
#include "RTS_Survival/Enemy/DugInContactWarning/DugInContactWarningSubsystem.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishColdMortarComponent.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventTypes.h"
#include "RTS_Survival/Game/Net/Events/RTSNetFeedback.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Net/Orders/RTSPlacementValidator.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionAbilityComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldConstruction.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Squads/Reinforcement/ReinforcementPoint.h"
#include "RTS_Survival/Units/Squads/Reinforcement/SquadReinforcementComponent.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"

namespace RTSGuestViewInfantry
{
	int32 LoadedRounds(const ATrackedTankMaster& Hunter)
	{
		const auto Turrets = Hunter.GetTurrets();
		int32 Rounds = 0;
		for (auto* const Turret : Turrets)
		{
			const auto* const Gun = IsValid(Turret) ? Turret->GetLargestCalibreWeapon() : nullptr;
			if (IsValid(Gun))
			{
				Rounds += Gun->GetCurrentMagCapacity();
			}
		}
		return Rounds;
	}

	UReinforcementPoint* FindPoint(UWorld& World, const uint8 Player)
	{
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			auto* const Point = It->FindComponentByClass<UReinforcementPoint>();
			if (IsValid(Point) && Point->GetIsReinforcementEnabled() && FRTSPlayers::GetOwningPlayerOfActor(*It) == Player)
			{
				return Point;
			}
		}
		return nullptr;
	}

	ASquadUnit* Soldier(ASquadController& Squad)
	{
		for (auto* const Unit : Squad.GetSquadUnitsForNetRoster())
		{
			if (IsValid(Unit) && Unit->IsUnitAlive())
			{
				return Unit;
			}
		}
		return nullptr;
	}

	bool Reinforce(ASquadController& Squad, const uint8 Player)
	{
		auto* const Supply = FindPoint(*Squad.GetWorld(), Player);
		auto* const Request = Squad.FindComponentByClass<USquadReinforcementComponent>();
		auto* const Model = Soldier(Squad);
		if (not IsValid(Supply) || not IsValid(Request) || not Model)
		{
			return false;
		}
		// Model missing field-kit soldiers without killing any fixture or shrinking its network roster. The host seat
		// asks for one, the usual two-second bar. The guest seat asks for more, so a lost short bar tells itself apart.
		constexpr int32 LongBarSoldiers = 3;
		const int32 Missing = Player == FRTSMatchSlots::Host ? 1 : LongBarSoldiers;
		for (int32 Index = 0; Index < Missing; ++Index)
		{
			Request->AddExpectedSquadUnitClass(Model->GetClass());
		}
		Request->ActivateReinforcements(true, Supply);
		return Request->Reinforce(Supply) && not FGuestViewSeat::Look(Squad, ERTSNetLookField::Timer).IsEmpty();
	}

	bool Build(ASquadController& Squad)
	{
		auto* const Order = Squad.FindComponentByClass<UFieldConstructionAbilityComponent>();
		const auto* const Builder = Soldier(Squad);
		if (not IsValid(Order) || not Builder)
		{
			return false;
		}
		constexpr double Offset = 350.;
		constexpr int32 Directions = 8;
		for (int32 Index = 0; Index < Directions; ++Index)
		{
			const FRotator Turn(0., 360. * Index / Directions, 0.);
			FVector Site = Builder->GetActorLocation() + Turn.Vector() * Offset;
			if (FRTSPlacementValidator::Ground(*Squad.GetWorld(), Site))
			{
				Order->ExecuteFieldConstruction(Site, FRotator::ZeroRotator, nullptr);
				return true;
			}
		}
		return false;
	}

	bool BuildingBar(const ASquadController& Squad)
	{
		// Field construction anchors the bar on the new actor, unlike the reinforcement bar on the squad.
		for (TActorIterator<AFieldConstruction> Site(Squad.GetWorld()); Site; ++Site)
		{
			if (Site->GetOwner() == &Squad && not FGuestViewSeat::Look(**Site, ERTSNetLookField::Timer).IsEmpty())
			{
				return true;
			}
		}
		return false;
	}

	bool Speak(ASquadUnit& Unit, const ERTSVoiceLine Line)
	{
		auto* const Speaker = Unit.FindComponentByClass<USquadUnitSpatialVoiceLinePlayer>();
		// Probability and cooldown can silently reject a request. Only successful playback stores audio.
		const auto* const Last = FindFProperty<FWeakObjectProperty>(USpatialVoiceLinePlayer::StaticClass(),
			TEXT("M_LastSpacialAudio"));
		if (not IsValid(Speaker) || not Last)
		{
			return false;
		}
		const auto* const Old = Last->GetObjectPropertyValue_InContainer(Speaker);
		if (Line == ERTSVoiceLine::Stressed)
		{
			Speaker->ForcePlaySpatialVoiceLine(Line, Unit.GetActorLocation());
		}
		else
		{
			Speaker->PlaySpatialVoiceLine(Line, Unit.GetActorLocation(), false);
		}
		auto* const Sound = IsValid(Speaker) ? Cast<UAudioComponent>(Last->GetObjectPropertyValue_InContainer(Speaker)) : nullptr;
		return IsValid(Sound) && Sound != Old && IsValid(Sound->GetSound());
	}

	USkirmishColdMortarComponent* StandingMortar(UWorld& World)
	{
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			auto* const Mortar = It->FindComponentByClass<USkirmishColdMortarComponent>();
			if (IsValid(Mortar) && Mortar->GetHasStandingMortar())
			{
				return Mortar;
			}
		}
		return nullptr;
	}
}

void FGuestViewSeat::Mortar(UWorld& World)
{
	const auto* const Battery = RTSGuestViewInfantry::StandingMortar(World);
	if (not Battery)
	{
		return Finish(false, TEXT("needs_skirmish"));
	}
	// The controller owns the only public route to a strike, through its normal timer.
	if (Stage == 0)
	{
		Before = Battery->GetStrikesFired();
		Waiting = TEXT("strike_timeout");
		++Stage;
		return;
	}
	if (Battery->GetStrikesFired() > Before)
	{
		Finish(true, nullptr);
	}
}

void FGuestViewSeat::TeamWeapon(UWorld& World)
{
	if (not Squad(World, EUnit::Crew, ESquadSubtype::Squad_Ger_PaK40))
	{
		return;
	}
	auto* const Crew = Cast<ATeamWeaponController>(Live(EUnit::Crew));
	if (not Crew || not Crew->GetHasControlledTeamWeapon())
	{
		return Finish(false, TEXT("no_gun"));
	}
	Waiting = TEXT("crew_timeout");
	const auto State = Crew->GetTeamWeaponState();
	if (Stage == 0 && State == ETeamWeaponState::Ready_Packed)
	{
		++Stage;
		if (Crew->DigIn(true) != ECommandQueueError::NoError)
		{
			return Finish(false, TEXT("deploy_refused"));
		}
		return;
	}
	if (Stage <= 1 && Crew->GetIsReadyDeployed())
	{
		constexpr double Distance = 1600.;
		FVector Point = Crew->GetOwnerLocation() + FVector::ForwardVector * Distance;
		if (not FRTSPlacementValidator::Ground(World, Point)
			|| Crew->MoveToLocation(Point, true, FRotator::ZeroRotator) != ECommandQueueError::NoError)
		{
			return Finish(false, TEXT("move_refused"));
		}
		Stage = 2;
		return;
	}
	if ((Stage == 1 && State == ETeamWeaponState::Deploying) || (Stage == 2 && State == ETeamWeaponState::Packing))
	{
		Finish(true, nullptr);
	}
}

void FGuestViewSeat::Bars(UWorld& World)
{
	const bool bRoster = Squad(World, EUnit::Infantry, ESquadSubtype::Squad_Ger_JagerTruppKar98k);
	const bool bCrew = Squad(World, EUnit::Builders, ESquadSubtype::Squad_Ger_SturmPionieren);
	if (not bRoster || not bCrew)
	{
		return;
	}
	auto* const Infantry = Cast<ASquadController>(Live(EUnit::Infantry));
	auto* const Builders = Cast<ASquadController>(Live(EUnit::Builders));
	if (not Infantry || not Builders)
	{
		return Finish(false, TEXT("missing_squads"));
	}
	if (Stage == 0)
	{
		// The guest attaches the bar to a soldier it can see, so let the new squads arrive there first.
		constexpr float Arrive = 4.f;
		++Stage;
		Next = World.GetTimeSeconds() + Arrive;
		return;
	}
	if (Stage == 1)
	{
		Before = int32(RTSGuestViewInfantry::Reinforce(*Infantry, Player));
		if (not RTSGuestViewInfantry::Build(*Builders))
		{
			return Finish(false, TEXT("no_builder"));
		}
		++Stage;
		Waiting = TEXT("construction_timeout");
		return;
	}
	if (RTSGuestViewInfantry::BuildingBar(*Builders))
	{
		Finish(Before != 0, TEXT("no_reinforcement_bar"));
	}
}

void FGuestViewSeat::Voice(UWorld& World, const bool bStress)
{
	if (not Squad(World, EUnit::Infantry, ESquadSubtype::Squad_Ger_JagerTruppKar98k))
	{
		return;
	}
	auto* const SquadActor = Cast<ASquadController>(Live(EUnit::Infantry));
	if (not SquadActor)
	{
		return Finish(false, TEXT("no_squad"));
	}
	const auto Talk = Player == FRTSMatchSlots::Host ? ERTSVoiceLine::IdleTalk : ERTSVoiceLine::InCombatTalk;
	const auto Line = bStress ? ERTSVoiceLine::Stressed : Talk;
	const auto Soldiers = SquadActor->GetSquadUnitsForNetRoster();
	for (auto* const Unit : Soldiers)
	{
		if (IsValid(Unit) && Unit->IsUnitAlive() && RTSGuestViewInfantry::Speak(*Unit, Line))
		{
			return Finish(true, nullptr);
		}
	}
	Finish(false, TEXT("voice_refused"));
}

void FGuestViewSeat::Ambush(UWorld& World)
{
	auto* const Warning = UDugInContactWarningSubsystem::Get(&World);
	if (not IsValid(Warning) || (Stage == 0 && Warning->GetHasPlayedWarning()))
	{
		return Finish(false, TEXT("warning_unavailable"));
	}
	if (not Tank(World, EUnit::Bait, ETankSubtype::Tank_PzIV_H)
		|| not Tank(World, EUnit::Ambusher, ETankSubtype::Tank_SU_85))
	{
		return;
	}
	auto* const Hunter = Cast<ATrackedTankMaster>(Live(EUnit::Ambusher));
	auto* const Target = Live(EUnit::Bait);
	auto* const Dig = Hunter ? Hunter->GetDigInComponent().Get() : nullptr;
	if (not IsValid(Dig) || not Target || FRTSPlayers::GetOwningPlayerOfActor(Hunter) != FRTSMatchSlots::Soviet)
	{
		return Finish(false, TEXT("no_ambusher_or_target"));
	}
	if (Stage == 0)
	{
		if (Hunter->DigIn(true) != ECommandQueueError::NoError)
		{
			return Finish(false, TEXT("dig_refused"));
		}
		Waiting = TEXT("ambush_timeout");
		++Stage;
		return;
	}
	if (not Dig->GetIsDugIn())
	{
		return;
	}
	if (Warning->GetHasPlayedWarning())
	{
		const bool bShot = Stage > 1 && RTSGuestViewInfantry::LoadedRounds(*Hunter) < Before;
		return Finish(bShot && Warning->GetLastResult() == EDugInContactWarningResult::Played
			&& FRTSNetFeedback::Allowed(Hunter), TEXT("warning_without_visible_shot"));
	}
	if (Stage == 1)
	{
		Before = RTSGuestViewInfantry::LoadedRounds(*Hunter);
		if (Before <= 0)
		{
			return Finish(false, TEXT("no_su85_round"));
		}
		++Stage;
		Hunter->ReleaseMountedWeaponLock(World.GetSubsystem<URTSGuestViewPlayCheck>(), false);
		if (Hunter->AttackActor(Target, true) != ECommandQueueError::NoError)
		{
			Finish(false, TEXT("attack_refused"));
		}
	}
}
#endif
