// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailPlayerTestSubsystem.h"

#if RTS_WITH_MAP_TESTS
// The weapon headers are not self-contained: these engine types must come first.
#include "AI/Navigation/NavigationTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshSocket.h"
#include "GameFramework/DamageType.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Engine/World.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailConstructionComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailAmmoComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBuildings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailCar.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSites.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

namespace ShieldRailPlayerGuns
{
	// Of the range of the weapon, so that every gun reaches its target.
	constexpr double TargetShare = 0.7;
	constexpr int32 WantedDeliveries = 2;

	/** @return The first place that takes the building. */
	FShieldRailBuildingPlan FindPlan(AShieldRailBase& Base, const FShieldRailBuilding& Design)
	{
		Base.BeginPlanning();
		FShieldRailSiteQuery Query;
		Query.RegionId = Base.GetState().GetNextRegionId();
		for (const FShieldRailSite& Site : ShieldRailSites::GetSites(Design, Base.GetState().GetRegions(), Query))
		{
			if (not Base.GetIsGroundFree(Site.Region))
			{
				continue;
			}
			const FShieldRailBuildingPlan Plan = Base.PlanBuilding(Design, Site.ActorLocation, Site.ActorYawDegrees);
			if (Plan.GetIsAllowed())
			{
				return Plan;
			}
		}
		return FShieldRailBuildingPlan();
	}
}

void UShieldRailPlayerTestSubsystem::BuildGuns()
{
	AShieldRailBase* Base = FindBase();
	for (const FShieldRailBuilding& Design : ShieldRailBuildings::GetAll())
	{
		if (not Design.GetHasOwnAmmoCar())
		{
			continue;
		}
		const FShieldRailBuildingPlan Plan = ShieldRailPlayerGuns::FindPlan(*Base, Design);
		ABuildingExpansion* Building = UShieldRailConstructionComponent::FindOrAdd(*Base)->StartBuilding(Plan);
		if (not IsValid(Building))
		{
			Finish(false, TEXT("no place or class for ") + Design.GetClassPath());
			return;
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER gun=%s at=%s"), *Building->GetName(),
		       *Plan.Site.GetLocation().ToCompactString());
		M_Guns.AddDefaulted_GetRef().Building = Building;
	}
	EnterStep(EStep::WatchGuns);
	M_NextStepAt = 0.0;
}

void UShieldRailPlayerTestSubsystem::WatchGuns()
{
	// Every frame: the four barrels of a throw leave within a quarter of a second.
	M_NextStepAt = 0.0;
	const double Now = GetWorld()->GetTimeSeconds();
	int32 DoneCount = 0;
	for (FGun& Gun : M_Guns)
	{
		ABuildingExpansion* Building = Gun.Building.Get();
		if (not IsValid(Building))
		{
			Finish(false, TEXT("a gun is gone"));
			return;
		}
		const UShieldRailAmmoComponent* Ammo = Building->FindComponentByClass<UShieldRailAmmoComponent>();
		const TArray<ACPPTurretsMaster*> Turrets = Building->GetTurrets();
		const TArray<UWeaponState*> Weapons = Building->GetAllWeapons();
		if (not Building->GetIsStanding())
		{
			continue;
		}
		if (Turrets.IsEmpty() || Weapons.IsEmpty() || not IsValid(Ammo))
		{
			Finish(false, FString::Printf(TEXT("%s has turrets=%d weapons=%d ammo=%d"), *Building->GetName(),
			                              Turrets.Num(), Weapons.Num(), IsValid(Ammo) ? 1 : 0));
			return;
		}
		const UWeaponState* Weapon = Weapons[0];
		const int32 Rounds = Weapon->GetCurrentMagCapacity();
		if (Gun.LastRounds == INDEX_NONE)
		{
			// Away from the HQ, so that it does not stand in the line of fire.
			const FVector Away = (Building->GetActorLocation() - FindHeadquarters()->GetActorLocation()).GetSafeNormal2D();
			const double Reach = Weapon->GetRange() * ShieldRailPlayerGuns::TargetShare;
			Turrets[0]->SetEngageGroundLocation(Building->GetActorLocation() + Away * Reach);
			UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER gun=%s stands rounds=%d range_m=%.0f"),
			       *Building->GetName(), Rounds, Weapon->GetRange() / 100.0);
		}
		else if (Rounds < Gun.LastRounds)
		{
			Gun.ShotCount += Gun.LastRounds - Rounds;
			Gun.EmptyAt = Rounds == 0 ? Now : Gun.EmptyAt;
			UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER gun=%s shot at=%.2f rounds_left=%d yaw=%.0f"),
			       *Building->GetName(), Now, Rounds, Turrets[0]->GetActorRotation().Yaw);
		}
		else if (Rounds > Gun.LastRounds)
		{
			Gun.CycleSeconds = Now - Gun.EmptyAt;
			UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER gun=%s loaded after=%.1f deliveries=%d shots=%d"),
			       *Building->GetName(), Gun.CycleSeconds, Ammo->GetDeliveryCount(), Gun.ShotCount);
		}
		Gun.LastRounds = Rounds;
		const bool bIsReloadingAlone = Weapon->GetIsReloading() && Ammo->GetStep() != EShieldRailAmmoStep::Unloading;
		if (bIsReloadingAlone)
		{
			Finish(false, Building->GetName() + TEXT(" reloads without its ammunition car"));
			return;
		}
		// The second magazine proves that the gun goes on by itself.
		const int32 Magazine = Weapon->GetRawWeaponData().MagCapacity;
		DoneCount += Ammo->GetDeliveryCount() >= ShieldRailPlayerGuns::WantedDeliveries && Gun.ShotCount >= Magazine * 2 ? 1 : 0;
	}
	if (DoneCount == M_Guns.Num() && not M_Guns.IsEmpty())
	{
		Finish(true, TEXT("every gun fired, waited for its car and fired again"));
	}
}
#endif
