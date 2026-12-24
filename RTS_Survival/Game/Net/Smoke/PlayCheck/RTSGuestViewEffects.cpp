#include "RTSGuestViewPlayCheck.h"

#if RTS_WITH_MAP_TESTS
#include "Engine/AssetManager.h"
#include "Engine/DamageEvents.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Game/Net/Orders/RTSPlacementValidator.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Missions/MissionProps/FuelCrane/MissionFuelCrane.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/GrenadeAbilityTypes/GrenadeAbilityTypes.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceComponent.h"
#include "RTS_Survival/Units/Aircraft/VTOLDropship/VTOLDropshipDeliveryComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent.h"
#include "RTS_Survival/Weapons/LaserWeapon/UWeaponStateMultiHitLaser.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/SovietShrapnelTurret.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

// Rows 26 to 33: effects a normal match rarely shows. Each only makes the host do the thing; the guest's own
// SHOWN lines (FRTSNetCues::ProofSome) are the evidence that it was seen there.
namespace RTSGuestViewEffects
{
	// Long enough for the shell to fly, or the volley to follow its warning, before the row ends.
	constexpr float WatchSeconds = 10.f;
	constexpr double SpawnLift = 100.;
	const FSoftObjectPath SplitterClass(TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/"
		"PZ1_15cm/Ger_Vehicle_Pz1_15CM_IndirectFire.Ger_Vehicle_Pz1_15CM_IndirectFire_C"));

	constexpr const TCHAR* CraneClass = TEXT("/Game/RTS_Survival/Blueprints/Missions/MissionProps/FuelCrane/"
		"BP_MissionFuelCrane.BP_MissionFuelCrane_C");

	template<typename TWeapon>
	UWeaponState* FindGun(ATankMaster& Tank)
	{
		TArray<UWeaponState*> Guns;
		for (auto* const Turret : Tank.GetTurrets())
		{
			if (IsValid(Turret))
			{
				Guns.Append(Turret->GetWeapons());
			}
		}
		for (auto* const Hull : Tank.GetHullWeapons())
		{
			if (IsValid(Hull))
			{
				Guns.Append(Hull->GetWeapons());
			}
		}
		auto* const Found = Guns.FindByPredicate([](const UWeaponState* Gun)
		{
			return IsValid(Gun) && Gun->IsA<TWeapon>();
		});
		return Found ? *Found : nullptr;
	}

	/** @return Null once the gun has fired, else what stopped it. */
	template<typename TWeapon>
	const TCHAR* FireAhead(ATankMaster& Tank)
	{
		constexpr double Range = 2250.;
		auto* const Gun = FindGun<TWeapon>(Tank);
		FVector Point = Tank.GetActorLocation() + Tank.GetActorForwardVector() * Range;
		if (not Gun)
		{
			return TEXT("no_such_gun");
		}
		if (not FRTSPlacementValidator::Ground(*Tank.GetWorld(), Point) || Gun->GetIsFireRestricted()
			|| Gun->GetIsReloading())
		{
			return TEXT("cannot_fire");
		}
		Gun->Fire(Point);
		return nullptr;
	}
}

bool FGuestViewSeat::Watched(UWorld& World)
{
	if (Stage == 0)
	{
		return false;
	}
	Finish(true, nullptr);
	return true;
}

void FGuestViewSeat::Watch(UWorld& World)
{
	++Stage;
	Next = World.GetTimeSeconds() + RTSGuestViewEffects::WatchSeconds;
}

void FGuestViewSeat::Promotion(UWorld& World)
{
	if (not Expansion(World, EUnit::Tower, EBuildingExpansionType::BTX_GerPak40Pit))
	{
		return;
	}
	const auto* const Pit = Cast<ABuildingExpansion>(Live(EUnit::Tower));
	auto* const Rank = Pit ? Pit->GetExperienceComponent() : nullptr;
	if (not IsValid(Rank))
	{
		return Finish(false, TEXT("no_experience"));
	}
	const int32 Level = Rank->GetCurrentLevel();
	// The first rank is the one a guest could mistake for a first look.
	Rank->ReceiveExperience(Rank->GetCumulativeExperienceNeededForLevel(Level + 1) + 1);
	Finish(Rank->GetCurrentLevel() > Level, TEXT("no_promotion"));
}

void FGuestViewSeat::CalledBack(UWorld& World)
{
	auto* const Pit = Cast<ABuildingExpansion>(Live(EUnit::Tower));
	if (not Pit)
	{
		return Finish(false, TEXT("no_expansion"));
	}
	if (Stage == 0)
	{
		// Called back well before the pack-up would finish.
		constexpr float PackSeconds = 30.f;
		Pit->StartPackUpBuildingExpansion(PackSeconds);
		return Watch(World);
	}
	if (Stage == 1)
	{
		Pit->CancelPackUpBuildingExpansion();
		return Watch(World);
	}
	Finish(Pit->GetStatus() == EBuildingExpansionStatus::BXS_Built, TEXT("not_standing_again"));
}

bool FGuestViewSeat::Made(UWorld& World, const EUnit Key, const FSoftObjectPath& Path)
{
	if (Units.Contains(Key))
	{
		return World.GetTimeSeconds() >= ReadyAt.FindRef(Key);
	}
	if (not Load)
	{
		Load = UAssetManager::GetStreamableManager().RequestAsyncLoad(Path, FStreamableDelegate());
	}
	if (Load && not Load->HasLoadCompleted())
	{
		return false;
	}
	auto* const Class = Cast<UClass>(Path.ResolveObject());
	FVector Spot;
	if (not IsValid(Class) || not Ground(World, Key, Spot))
	{
		Finish(false, TEXT("no_class_or_ground"));
		return false;
	}
	Remember(Key, FRTSUnitOwnerSpawning::SpawnUnitForPlayer(World, Class,
		FTransform(Spot + FVector::UpVector * RTSGuestViewEffects::SpawnLift), Player));
	return false;
}

void FGuestViewSeat::Splitter(UWorld& World)
{
	using namespace RTSGuestViewEffects;
	if (Watched(World) || not Made(World, EUnit::Splitter, SplitterClass))
	{
		return;
	}
	auto* const Vehicle = Cast<ATankMaster>(Live(EUnit::Splitter));
	const TCHAR* const Problem = Vehicle ? FireAhead<UWeaponStateSplitterArchProjectile>(*Vehicle) : TEXT("no_tank");
	return Problem ? Finish(false, Problem) : Watch(World);
}

void FGuestViewSeat::PiercingLaser(UWorld& World)
{
	if (Watched(World) || not Tank(World, EUnit::Laser, ETankSubtype::Tank_JagdTiger))
	{
		return;
	}
	auto* const Vehicle = Cast<ATankMaster>(Live(EUnit::Laser));
	const TCHAR* const Problem = Vehicle
		? RTSGuestViewEffects::FireAhead<UWeaponStateMultiHitLaser>(*Vehicle) : TEXT("no_tank");
	return Problem ? Finish(false, Problem) : Watch(World);
}

void FGuestViewSeat::Dropship(UWorld& World)
{
	// Deploying uses the stage, so this row marks its own progress with Before.
	if (Before != 0)
	{
		return Finish(true, nullptr);
	}
	if (not Deploy(World, EUnit::Dropship, ENomadicSubtype::Nomadic_GerCommunicationCenter))
	{
		return;
	}
	auto* const Pad = Live(EUnit::Dropship)->FindComponentByClass<UVTOLDropshipDeliveryComponent>();
	if (not IsValid(Pad))
	{
		return Finish(false, TEXT("no_dropship"));
	}
	Pad->SetDropshipDeliveryEnabled(true);
	Pad->Debug_StartRunNow();
	++Before;
	// The dropship flies in, lands and unloads.
	constexpr float FlightSeconds = 50.f;
	Next = World.GetTimeSeconds() + FlightSeconds;
}

void FGuestViewSeat::Shrapnel(UWorld& World)
{
	if (Watched(World) || not Tank(World, EUnit::Bait, ETankSubtype::Tank_PzIV_H))
	{
		return;
	}
	FVector Spot;
	if (not Ground(World, EUnit::Shrapnel, Spot))
	{
		return Finish(false, TEXT("no_turret_ground"));
	}
	auto* const Turret = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(World, ASovietShrapnelTurret::StaticClass(),
		FTransform(Spot), FRTSMatchSlots::Soviet);
	Units.Add(EUnit::Shrapnel, Turret);
	return IsValid(Turret) ? Watch(World) : Finish(false, TEXT("no_turret"));
}

void FGuestViewSeat::Bottle(UWorld& World)
{
	if (Watched(World) || not Squad(World, EUnit::Bottle, ESquadSubtype::Squad_Rus_Mosin))
	{
		return;
	}
	auto* const Throwers = Cast<ASquadController>(Live(EUnit::Bottle));
	const auto* const Target = Live(EUnit::Bait);
	if (not Throwers || not Target)
	{
		return Finish(false, TEXT("no_squad_or_target"));
	}
	const bool bOrdered = Throwers->ThrowGrenade(Target->GetActorLocation(), true,
		EGrenadeAbilityType::RusVehicleMolotov) == ECommandQueueError::NoError;
	return bOrdered ? Watch(World) : Finish(false, TEXT("throw_refused"));
}

void FGuestViewSeat::CraneDeath(UWorld& World)
{
	if (Watched(World))
	{
		return;
	}
	// The engine only shares a crane near the guest's camera, so the one in the Soviet base proves nothing.
	if (not Units.Contains(EUnit::Crane))
	{
		auto* const Class = LoadClass<AMissionFuelCrane>(nullptr, RTSGuestViewEffects::CraneClass);
		FVector Spot;
		if (not Class || not Ground(World, EUnit::Crane, Spot))
		{
			return Finish(false, TEXT("no_crane_or_ground"));
		}
		auto* const Crane = World.SpawnActor<AMissionFuelCrane>(Class, Spot, FRotator::ZeroRotator);
		Units.Add(EUnit::Crane, Crane);
		if (IsValid(Crane))
		{
			// As the fuel depot does (FuelDeliveryCrane.inl).
			Crane->SetReplicates(true);
			Crane->SetReplicateMovement(true);
		}
		constexpr float ArriveSeconds = 5.f;
		Next = World.GetTimeSeconds() + ArriveSeconds;
		return;
	}
	auto* const Crane = Live(EUnit::Crane);
	if (not Crane)
	{
		return Finish(false, TEXT("no_crane"));
	}
	constexpr float Lethal = 1.e6f;
	Crane->TakeDamage(Lethal, FDamageEvent(), nullptr, nullptr);
	return IsValid(Crane) && Crane->IsUnitAlive() ? Finish(false, TEXT("crane_survived")) : Watch(World);
}
#endif
