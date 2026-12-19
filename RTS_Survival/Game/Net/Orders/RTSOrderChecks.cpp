#include "RTSOrderExecutor.h"
#include "RTSOrderRules.h"
#include "../Vision/RTSVisionBindings.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/RallyPointActor/RallyPointAction.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/Cargo/Cargo.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/CargoSquad/CargoSquad.h"
#include "RTS_Survival/RTSComponents/TowMechanic/TowAbilityTypes/TowAbilityTypes.h"
#include "RTS_Survival/RTSComponents/TowMechanic/TowedActor/TowedActor.h"
#include "RTS_Survival/RTSComponents/TowMechanic/VehicleTow/VehicleTow.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/PickupItems/Items/ItemsMaster.h"
#include "RTS_Survival/Resources/Resource.h"

bool UCargo::HasHostileOccupant(const int32 Player) const
{
	for (const auto& Squad : M_VacancyState.M_InsideSquads)
	{
		if (IsValid(Squad) && FRTSPlayers::IsActorHostileToPlayer(Squad, Player))
		{
			return true;
		}
	}
	return false;
}

bool FRTSOrderExecutor::TowAllowed(AActor& Source, AActor* Target, const uint8 Subtype)
{
	if (not IsValid(Target) || &Source == Target || not Source.IsUnitAlive() || not Target->IsUnitAlive())
	{
		return false;
	}
	const int32 Player = FRTSOrderResolver::Owner(Source);
	const auto* const Hitch = Source.FindComponentByClass<UVehicleTowComponent>();
	const auto* const Towed = Target->FindComponentByClass<UTowedActorComponent>();
	auto* const Gun = Cast<ATeamWeapon>(Target);
	if (not FRTSPlayers::IsValidPlayer(Player)
		|| not RTSOrderRules::CanTow(Player, FRTSOrderResolver::Owner(*Target), Gun != nullptr, Subtype)
		|| not Hitch || Hitch->GetTowedActor() || not Towed || not Towed->IsTowFree())
	{
		return false;
	}
	if (not Gun)
	{
		return Target->IsA<ATankMaster>();
	}
	auto* const Crew = Gun->GetTeamWeaponController();
	const auto* const Seats = Source.FindComponentByClass<UCargo>();
	const auto* const Passenger = IsValid(Crew) ? Crew->FindComponentByClass<UCargoSquad>() : nullptr;
	return Passenger && Crew->IsUnitAlive() && FRTSOrderResolver::Owner(*Crew) == Player
		&& not Passenger->GetIsInsideCargo() && Seats && Seats->GetIsEnabledAndVacant()
		&& not Seats->HasHostileOccupant(Player) && Seats->GetCanFitSquadPure(Crew);
}

bool FRTSOrderExecutor::PackAllowed(AActor* Source)
{
	auto* const Truck = Cast<ANomadicVehicle>(Source);
	return IsValid(Truck) && Truck->IsUnitAlive() && RTSOrderRules::CanPack(
		Truck->GetNomadicStatus() == ENomadStatus::Building, Truck->GetIsBeingSold());
}

bool FRTSOrderExecutor::RallyAllowed(AActor& Source, AActor* Target, const uint8 Action, const bool bExecuting)
{
	using R = ERallyPointAction;
	const int32 Player = FRTSOrderResolver::Owner(Source);
	if (not IsValid(Target) || not Target->IsUnitAlive() || Source.GetWorld() != Target->GetWorld()
		|| not FRTSPlayers::IsHumanPlayer(Player) || not RTSOrderRules::RallyTarget(
			FRTSVisionBindings::CanTarget(*Target, uint8(Player)), FRallyPointActionHelpers::GetIsTargetUsable(R(Action), Target)))
	{
		return false;
	}
	switch (R(Action))
	{
	case R::EnterCargo:
	{
		const auto* Cargo = Target->FindComponentByClass<UCargo>();
		return Cargo && RTSOrderRules::CargoAccess(FRTSPlayers::IsActorHostileToPlayer(Target, Player), Cargo->HasHostileOccupant(Player))
			&& (not bExecuting || ValidTarget(Source, Target, ERTSUnitOrderKind::EnterCargo, Player));
	}
	case R::HarvestResource:
		return Target->IsA<ACPPResourceMaster>();
	case R::PickupItem:
		return Target->IsA<AItemsMaster>();
	case R::ManTeamWeapon:
		return Target->IsA<ATeamWeapon>() && (not bExecuting || ValidTarget(Source, Target, ERTSUnitOrderKind::ManAbandonedTeamWeapon, Player));
	case R::Capture:
		return not FRTSPlayers::IsActorAlliedToPlayer(Target, Player) && (not bExecuting || ValidTarget(Source, Target, ERTSUnitOrderKind::CaptureActor, Player));
	case R::Scavenge:
		return not bExecuting || ValidTarget(Source, Target, ERTSUnitOrderKind::ScavengeObject, Player);
	default:
		return false;
	}
}
