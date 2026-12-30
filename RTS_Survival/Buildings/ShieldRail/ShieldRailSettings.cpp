// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailSettings.h"

#include "Magazine/ShieldRailMagazineSettings.h"
#include "MedBay/ShieldRailMedBaySettings.h"
#include "RepairBay/ShieldRailRepairSettings.h"
#include "SupplyLine/ShieldRailSupplyTrainSettings.h"
#include "Works/ShieldRailWorksSettings.h"

#include "DropOff/ShieldRailDropOffSettings.h"
#include "HarvestCart/ShieldRailHarvestCartSettings.h"
#include "Roundhouse/ShieldRailTrainSettings.h"

#include "Engine/DataTable.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "ShieldRailBuildings.h"
#include "ShieldRailHQBays.h"
#include "Storage/ShieldRailStorageSettings.h"
#include "ShieldRailPieceSet.h"

namespace ShieldRailSettingsPrivate
{
	/** @param Asset Below the folder of the rail kit, without extension. */
	FSoftObjectPath GetAssetPath(const FString& Asset)
	{
		return FSoftObjectPath(TEXT("/Game/RTS_Survival/Blueprints/Buildings/ShieldRail/") + Asset + TEXT(".") +
			FPaths::GetCleanFilename(Asset));
	}

	TSoftClassPtr<AActor> GetHalftrack(const FString& Name)
	{
		const FString Blueprint = TEXT("Rus_ArmoredCar_") + Name;
		return TSoftClassPtr<AActor>(FSoftObjectPath(
			TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_ArmoredCar/Halftracks/") + Name +
			TEXT("/") + Blueprint + TEXT(".") + Blueprint + TEXT("_C")));
	}

	FShieldRailCarDesign MakeCar(const TCHAR* Chassis, const TCHAR* Turret, const float TurretScale)
	{
		const FString MeshFolder = TEXT("/Game/RTS_Survival/Blueprints/Buildings/ShieldRail/Meshes/");
		// The Soviet turrets in the camouflage of Shield; the shared ones wear the paint of Forge.
		const FString TurretFolder = TEXT("/Game/RTS_Survival/Blueprints/Buildings/ShieldRail/Turrets/");
		FShieldRailCarDesign Design;
		Design.Chassis = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(MeshFolder + Chassis + TEXT(".") + Chassis));
		Design.Turret = TSoftClassPtr<AStandaloneTurret>(FSoftObjectPath(TurretFolder + Turret));
		Design.TurretScale = TurretScale;
		return Design;
	}
}

UShieldRailSettings::UShieldRailSettings()
	: PieceSet(FSoftObjectPath(
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/ShieldRail/DA_ShieldRailPieceSet.DA_ShieldRailPieceSet")))
{
	using namespace ShieldRailSettingsPrivate;
	ShedBuilding = TSoftObjectPtr<UStaticMesh>(GetAssetPath(TEXT("Meshes/SM_ShieldRail_RotundaHQ")));
	ShedDoorLeft = TSoftObjectPtr<UStaticMesh>(GetAssetPath(TEXT("Meshes/SM_ShieldRail_ShedDoorLeft")));
	ShedDoorRight = TSoftObjectPtr<UStaticMesh>(GetAssetPath(TEXT("Meshes/SM_ShieldRail_ShedDoorRight")));
	ShedLamps = TSoftObjectPtr<UStaticMesh>(GetAssetPath(TEXT("Meshes/SM_ShieldRail_ShedLamps")));
	ShedLampOpen = TSoftObjectPtr<UMaterialInterface>(GetAssetPath(TEXT("Materials/MI_ShieldRail_Lamp_Green")));
	ShedLampClosed = TSoftObjectPtr<UMaterialInterface>(GetAssetPath(TEXT("Materials/MI_ShieldRail_Lamp_Red")));
	HQDerrickBoom = TSoftObjectPtr<UStaticMesh>(GetAssetPath(TEXT("Meshes/SM_ShieldRail_RotundaBoom")));
	HQDerrickRope = TSoftObjectPtr<UStaticMesh>(GetAssetPath(TEXT("Meshes/SM_ShieldRail_RotundaRope")));
	HQDerrickLoad = TSoftObjectPtr<UStaticMesh>(GetAssetPath(TEXT("Meshes/SM_ShieldRail_RotundaLoad")));
	const FString Soldiers = TEXT("/Game/RTS_Survival/Blueprints/Turrets/EmbInfantryTurrets/RusBasic/");
	const TSoftClassPtr<ACPPTurretsMaster> Rifle(FSoftObjectPath(Soldiers + TEXT("Rus_EIT_Hazmat_SVT.Rus_EIT_Hazmat_SVT_C")));
	const TSoftClassPtr<ACPPTurretsMaster> Bazooka(
		FSoftObjectPath(Soldiers + TEXT("Rus_EIT_Hazmat_Bazooka.Rus_EIT_Hazmat_Bazooka_C")));
	HQHatchSoldiers = {Rifle, Bazooka, Rifle, Rifle};
	MarkerSign = TSoftObjectPtr<UStaticMesh>(GetAssetPath(TEXT("Meshes/SM_ShieldRail_MarkerSign")));
	MenuTexts = TSoftObjectPtr<UDataTable>(GetAssetPath(TEXT("UI/DT_ShieldRailTrainingOptions")));
	BuildingItems = TSoftObjectPtr<UDataTable>(GetAssetPath(TEXT("UI/DT_ShieldRailItems")));
	ExtraVehicles = {
		{ETankSubtype::Tank_ZiS42, GetHalftrack(TEXT("ZiS42"))},
		{ETankSubtype::Tank_ZiS42_AA, GetHalftrack(TEXT("ZiS42AA"))},
		{ETankSubtype::Tank_M3_Halftrack, GetHalftrack(TEXT("M3"))},
		{ETankSubtype::Tank_SU_57, GetHalftrack(TEXT("SU57"))},
		{ETankSubtype::Tank_M17, GetHalftrack(TEXT("M17"))}
	};
	const TCHAR* AutoCannon = TEXT("BP_ShieldRail_Turret_Auto.BP_ShieldRail_Turret_Auto_C");
	const TCHAR* Gun50 = TEXT("BP_ShieldRail_Turret_Ball50.BP_ShieldRail_Turret_Ball50_C");
	const TCHAR* Gun100 = TEXT("BP_ShieldRail_Turret_Ball100.BP_ShieldRail_Turret_Ball100_C");
	GunCars = {
		MakeCar(TEXT("SM_ShieldRail_GunCar"), Gun50, 0.7f),
		MakeCar(TEXT("SM_ShieldRail_GunCar"), AutoCannon, 0.85f),
		MakeCar(TEXT("SM_ShieldRail_GunCar"), Gun100, 0.72f)
	};
	CraneCar = MakeCar(TEXT("SM_ShieldRail_CraneCar"), AutoCannon, 0.3f);
	CraneCar.Boom = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/ShieldRail/Meshes/SM_ShieldRail_CraneBoom.SM_ShieldRail_CraneBoom")));
	CraneCar.TurretOffset = FVector(-260.0, 0.0, 130.0);
	CraneCar.Speed = 600.f;
	// Flat: only the load of the gun lies on it.
	AmmoCar.Chassis = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/RailDefenses/AmmoCar/")
		TEXT("SM_ShieldRail_AmmoCar.SM_ShieldRail_AmmoCar")));
	AmmoCar.Speed = 700.f;
	using EType = EBuildingExpansionType;
	PlayerPrices = {
		{EType::BTX_RusBarracks, 0, 0, 30.f},
		// The price of the German light forge; the AI's 2000 would never fit in the storage of an HQ.
		{EType::BTX_RusFactory, 800, 400, 45.f},
		{EType::BTX_RusIndustrialRefinery, 0, 0, 40.f},
		{EType::BTX_RusResearchCenter, 0, 0, 45.f},
		// All that an HQ can store.
		{EType::BTX_RusAssemblyYard, 1000, 500, 60.f},
		{EType::BTX_RusConstructionCrane, 150, 250, 30.f},
		{EType::BTX_RusColdMortar, 300, 400, 45.f},
		{EType::BTX_RusAirDropField, 300, 300, 45.f},
		{EType::BTX_RusFuelDepot, 200, 250, 35.f},
		// No more than an HQ can store.
		{EType::BTX_RusRailTurret180, 1000, 500, 50.f},
		// Cheaper than the concrete pit with the same gun, which needs no ammunition car.
		{EType::BTX_RusRailB4Mound, 900, 500, 45.f},
		{EType::BTX_RusRailKatyusha, 900, 450, 45.f},
		{EType::BTX_RusRailBarrelThrower, 500, 300, 35.f},
		// Unreviewed.
		{EType::BTX_RusRailCraneYard, 300, 350, 40.f},
		// Unreviewed.
		{EType::BTX_RusRailMagazine, 500, 300, 45.f},
		{EType::BTX_RusRailRoundhouse, 800, 400, 50.f},
		// Unreviewed, both.
		{EType::BTX_RusRailGunWorks, 700, 450, 45.f},
		{EType::BTX_RusRailGuardsHouse, 600, 300, 40.f},
		// Unreviewed, both.
		{EType::BTX_RusRailRepairBay, 400, 300, 40.f},
		{EType::BTX_RusRailMedBay, 300, 150, 30.f}
	};
}

const FShieldRailPlayerPrice* UShieldRailSettings::FindPlayerPrice(const EBuildingExpansionType Building) const
{
	return PlayerPrices.FindByPredicate([Building](const FShieldRailPlayerPrice& Price)
	{
		return Price.Building == Building;
	});
}

TArray<FSoftObjectPath> UShieldRailSettings::GetAssets() const
{
	TArray<FSoftObjectPath> Paths = {
		PieceSet.ToSoftObjectPath(), ShedBuilding.ToSoftObjectPath(), ShedDoorLeft.ToSoftObjectPath(),
		ShedDoorRight.ToSoftObjectPath(), ShedLamps.ToSoftObjectPath(), ShedLampOpen.ToSoftObjectPath(),
		ShedLampClosed.ToSoftObjectPath(), HQDerrickBoom.ToSoftObjectPath(), HQDerrickRope.ToSoftObjectPath(),
		HQDerrickLoad.ToSoftObjectPath(), MarkerSign.ToSoftObjectPath()
	};
	for (const TSoftClassPtr<ACPPTurretsMaster>& Soldier : HQHatchSoldiers)
	{
		Paths.AddUnique(Soldier.ToSoftObjectPath());
	}
	Paths.Append(GetDefault<UShieldRailStorageSettings>()->GetAssets());
	Paths.Append(GetDefault<UShieldRailDropOffSettings>()->GetAssets());
	Paths.Append(GetDefault<UShieldRailHarvestCartSettings>()->GetAssets());
	Paths.Append(GetDefault<UShieldRailMagazineSettings>()->GetAssets());
	Paths.Append(GetDefault<UShieldRailMedBaySettings>()->GetAssets());
	Paths.Append(GetDefault<UShieldRailRepairSettings>()->GetAssets());
	Paths.Append(GetDefault<UShieldRailTrainSettings>()->GetAssets());
	Paths.Append(GetDefault<UShieldRailWorksSettings>()->GetAssets());
	Paths.Append(GetDefault<UShieldRailSupplyTrainSettings>()->GetAssets());
	TArray<FShieldRailCarDesign> Cars = GunCars;
	Cars.Add(CraneCar);
	Cars.Add(AmmoCar);
	for (const FShieldRailCarDesign& Car : Cars)
	{
		Paths.AddUnique(Car.Turret.ToSoftObjectPath());
		Paths.AddUnique(Car.Chassis.ToSoftObjectPath());
		Paths.AddUnique(Car.Boom.ToSoftObjectPath());
	}
	for (const FShieldRailBuilding& Building : ShieldRailBuildings::GetAll())
	{
		Paths.Add(FSoftObjectPath(Building.GetClassPath()));
		if (Building.GetHasOwnAmmoCar())
		{
			Paths.Add(FSoftObjectPath(Building.GetLoadPath()));
		}
	}
	for (const FShieldRailHQBayPlace& Bay : ShieldRailHQBays::GetPlaces())
	{
		if (FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Bay.GetClassPath())))
		{
			Paths.Add(FSoftObjectPath(Bay.GetClassPath()));
		}
	}
	Paths.RemoveAll([](const FSoftObjectPath& Path) { return Path.IsNull(); });
	return Paths;
}
