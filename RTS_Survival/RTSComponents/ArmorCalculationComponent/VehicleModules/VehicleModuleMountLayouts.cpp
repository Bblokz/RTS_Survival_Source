// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VehicleModuleMountLayouts.h"

#include "RTS_Survival/Units/Enums/Enum_UnitType.h"

namespace VehicleModuleMountLayoutsPrivate
{
	using EMount = EVehicleModuleMount;

	FVehicleModuleMountLayout MakeLayout(const EMount Transmission, const EMount FirstFuelTank,
	                                               const EMount SecondFuelTank = EMount::Unspecified)
	{
		FVehicleModuleMountLayout Layout;
		Layout.TransmissionMount = Transmission;
		Layout.FirstFuelTankMount = FirstFuelTank;
		Layout.SecondFuelTankMount = SecondFuelTank;
		return Layout;
	}

	// German tanks drive through the front sprocket; the gearbox sits beside the driver.
	const FVehicleModuleMountLayout GermanFrontDriveRearFuel = MakeLayout(EMount::Front, EMount::Rear);
	// Pz IV chassis: fuel tanks under the fighting compartment floor, reached through either side.
	const FVehicleModuleMountLayout PanzerIvChassis = MakeLayout(EMount::Front, EMount::BothSides);
	// Kettenkrad: mid-mounted engine driving the front sprockets; its fuel sits beside the engine.
	const FVehicleModuleMountLayout Kettenkrad = MakeLayout(EMount::Front, EMount::BothSides);
	// E-series and Maus: engine, gearbox and fuel all moved to the rear.
	const FVehicleModuleMountLayout RearDriveRearFuel = MakeLayout(EMount::Rear, EMount::Rear);
	// T-34 chassis: rear gearbox; fuel in the front sponsons and in tanks along both sides.
	const FVehicleModuleMountLayout T34Chassis = MakeLayout(EMount::Rear, EMount::Front, EMount::BothSides);
	// T-44 chassis: rear gearbox; the fuel tanks moved to the front of the hull.
	const FVehicleModuleMountLayout T44Chassis = MakeLayout(EMount::Rear, EMount::Front);
	// KV chassis: rear gearbox; fuel along the fighting compartment sides.
	const FVehicleModuleMountLayout KvChassis = MakeLayout(EMount::Rear, EMount::BothSides);
	// IS chassis: like the KV, plus the external tanks on the rear.
	const FVehicleModuleMountLayout IsChassis = MakeLayout(EMount::Rear, EMount::BothSides, EMount::Rear);
	// Front-engined trucks, half-tracks and cars: gearbox behind the engine, fuel tank under the rear floor.
	const FVehicleModuleMountLayout FrontEngineRearFuel = MakeLayout(EMount::Front, EMount::Rear);
	// Rear-engined armoured cars (8-rad, SdKfz 221, Kubelwagen): gearbox at the rear.
	const FVehicleModuleMountLayout RearEngineCar = MakeLayout(EMount::Rear, EMount::Front);
	// 8-rad Puma family: rear gearbox, fuel tanks along both sides of the hull.
	const FVehicleModuleMountLayout EightWheelerSideFuel = MakeLayout(EMount::Rear, EMount::BothSides);
	// Soft trucks: fuel tank under the cab; tankers also carry their cargo tank at the rear.
	const FVehicleModuleMountLayout Truck = MakeLayout(EMount::Front, EMount::Front);
	const FVehicleModuleMountLayout FuelTankerTruck = MakeLayout(EMount::Front, EMount::Front, EMount::Rear);

	bool TryGetGermanArmoredCarLayout(const ETankSubtype TankSubtype, FVehicleModuleMountLayout& OutLayout);
	bool TryGetGermanTrackedLayout(const ETankSubtype TankSubtype, FVehicleModuleMountLayout& OutLayout);
	bool TryGetSovietLayout(const ETankSubtype TankSubtype, FVehicleModuleMountLayout& OutLayout);
	bool TryGetSovietSoftVehicleLayout(const ETankSubtype TankSubtype, FVehicleModuleMountLayout& OutLayout);

	bool TryGetGermanArmoredCarLayout(const ETankSubtype TankSubtype, FVehicleModuleMountLayout& OutLayout)
	{
		switch (TankSubtype)
		{
		case ETankSubtype::Tank_Sdkfz251:
		case ETankSubtype::Tank_Sdkfz250:
		case ETankSubtype::Tank_Sdkfz250_37mm:
		case ETankSubtype::Tank_Sdkfz251_PZIV:
		case ETankSubtype::Tank_Sdkfz251_22:
		case ETankSubtype::Tank_Sdkfz251_Mortar:
		case ETankSubtype::Tank_Sdkfz251_Transport:
		case ETankSubtype::Tank_Sdkfz9_37mm:
		case ETankSubtype::Tank_Sdkfz_7_Flakvierling:
		case ETankSubtype::Tank_Panzerwerfer:
			OutLayout = FrontEngineRearFuel;
			return true;
		case ETankSubtype::Tank_Puma:
		case ETankSubtype::Tank_FlamePuma:
		case ETankSubtype::Tank_Sdkfz_232_3:
			OutLayout = EightWheelerSideFuel;
			return true;
		case ETankSubtype::Tank_Sdkfz_231:
		case ETankSubtype::Tank_Sdkfz_221:
		case ETankSubtype::Tank_Keubel:
			OutLayout = RearEngineCar;
			return true;
		case ETankSubtype::Tank_Kettenkrad:
			OutLayout = Kettenkrad;
			return true;
		case ETankSubtype::Tank_OpelSupplyTruck:
			OutLayout = Truck;
			return true;
		default:
			return false;
		}
	}

	bool TryGetGermanTrackedLayout(const ETankSubtype TankSubtype, FVehicleModuleMountLayout& OutLayout)
	{
		switch (TankSubtype)
		{
		case ETankSubtype::Tank_PanzerIv:
		case ETankSubtype::Tank_PzIV_F1:
		case ETankSubtype::Tank_PzIV_F1_Commander:
		case ETankSubtype::Tank_PzIV_G:
		case ETankSubtype::Tank_PzIV_H:
		case ETankSubtype::Tank_PZIV_Rockets:
		case ETankSubtype::Tank_PzIV_70:
		case ETankSubtype::Tank_Brumbar:
		case ETankSubtype::Tank_Jaguar:
		case ETankSubtype::Tank_PzIV_Harvester:
			OutLayout = PanzerIvChassis;
			return true;
		case ETankSubtype::Tank_E25:
		case ETankSubtype::Tank_E50:
		case ETankSubtype::Tank_E75:
		case ETankSubtype::Tank_E100:
		case ETankSubtype::Tank_Maus:
			OutLayout = RearDriveRearFuel;
			return true;
		case ETankSubtype::Tank_PzJager:
		case ETankSubtype::Tank_PzJagerLaser:
		case ETankSubtype::Tank_PzI_Harvester:
		case ETankSubtype::Tank_PzI_Scout:
		case ETankSubtype::Tank_PzI_15cm:
		case ETankSubtype::Tank_Pz38t:
		case ETankSubtype::Tank_Pz38t_R:
		case ETankSubtype::Tank_Pz38t_RailGun:
		case ETankSubtype::Tank_PzII_F:
		case ETankSubtype::Tank_PZII_Flame:
		case ETankSubtype::Tank_PzII_Luchs:
		case ETankSubtype::Tank_Wespe:
		case ETankSubtype::Tank_Sdkfz_140:
		case ETankSubtype::Tank_PzIII_J:
		case ETankSubtype::Tank_PzIII_AA:
		case ETankSubtype::Tank_PzIII_FLamm:
		case ETankSubtype::Tank_PzIII_J_Commander:
		case ETankSubtype::Tank_PzIII_M:
		case ETankSubtype::Tank_Stug:
		case ETankSubtype::Tank_Marder:
		case ETankSubtype::Tank_Hetzer:
		case ETankSubtype::Tank_PantherD:
		case ETankSubtype::Tank_PantherG:
		case ETankSubtype::Tank_PanzerV_III:
		case ETankSubtype::Tank_PanzerV_IV:
		case ETankSubtype::Tank_PantherII:
		case ETankSubtype::Tank_KeugelT38:
		case ETankSubtype::Tank_JagdPanther:
		case ETankSubtype::Tank_SturmTiger:
		case ETankSubtype::Tank_Tiger:
		case ETankSubtype::Tank_TigerH1:
		case ETankSubtype::Tank_TigerRail:
		case ETankSubtype::Tank_KingTiger:
		case ETankSubtype::Tank_Tiger105:
		case ETankSubtype::Tank_JagdTiger:
			OutLayout = GermanFrontDriveRearFuel;
			return true;
		default:
			return false;
		}
	}

	bool TryGetSovietLayout(const ETankSubtype TankSubtype, FVehicleModuleMountLayout& OutLayout)
	{
		switch (TankSubtype)
		{
		case ETankSubtype::Tank_T34_85:
		case ETankSubtype::Tank_PD_HuskTank:
		case ETankSubtype::Tank_T34_85_Karusel:
		case ETankSubtype::Tank_T34_85_Yozh:
		case ETankSubtype::Tank_T34_85_Rubin:
		case ETankSubtype::Tank_T34_100:
		case ETankSubtype::Tank_T34_100_Yozh:
		case ETankSubtype::Tank_T34_100_Nakal:
		case ETankSubtype::Tank_T34_76:
		case ETankSubtype::Tank_T34_76_Pastukh:
		case ETankSubtype::Tank_T34_AA:
		case ETankSubtype::Tank_T34_76_L:
		case ETankSubtype::Tank_T34E:
		case ETankSubtype::Tank_T34_Harvester:
		case ETankSubtype::Tank_SU_85:
		case ETankSubtype::Tank_SU_85_L:
		case ETankSubtype::Tank_SU_100:
		case ETankSubtype::Tank_SU_100_Thresher:
		case ETankSubtype::Tank_SU_100_RedSickle:
		case ETankSubtype::Tank_SU_122:
		case ETankSubtype::Tank_SU_122_Rezak:
		case ETankSubtype::Tank_SU_122_Kovsh:
			OutLayout = T34Chassis;
			return true;
		case ETankSubtype::Tank_T44_100L:
		case ETankSubtype::Tank_T44_155:
			OutLayout = T44Chassis;
			return true;
		case ETankSubtype::Tank_KV_1:
		case ETankSubtype::Tank_KV_2:
		case ETankSubtype::Tank_KV_1E:
		case ETankSubtype::Tank_KV_1_Arc:
		case ETankSubtype::Tank_KV_1_Garden:
		case ETankSubtype::Tank_KV_1_Homestead:
		case ETankSubtype::Tank_KV_2_Kletka:
		case ETankSubtype::Tank_KV_2_Kuvalda:
		case ETankSubtype::Tank_KV_IS:
		case ETankSubtype::Tank_KV_5:
		case ETankSubtype::Tank_KV3:
		case ETankSubtype::Tank_SU_152:
		case ETankSubtype::Tank_BT7:
		case ETankSubtype::Tank_BT7_4:
		case ETankSubtype::Tank_BT7_Runner:
		// T-50: rear engine and gearbox, fuel tanks along the sides like the BT-7.
		case ETankSubtype::Tank_T50:
			OutLayout = KvChassis;
			return true;
		case ETankSubtype::Tank_IS_1:
		case ETankSubtype::Tank_IS_2:
		case ETankSubtype::Tank_IS_3:
		case ETankSubtype::Tank_IS_3_Flame:
		case ETankSubtype::Tank_IS6:
		case ETankSubtype::Tank_ISU_152:
		case ETankSubtype::Tank_ISU_130:
			OutLayout = IsChassis;
			return true;
		case ETankSubtype::Tank_T35:
		case ETankSubtype::Tank_T28:
		case ETankSubtype::Tank_T28F:
		case ETankSubtype::Tank_T28_Cheshuya:
		case ETankSubtype::Tank_T28_Domna:
		case ETankSubtype::Tank_T28_Harvest_ThreeSisters:
		case ETankSubtype::Tank_T28_Harvest_ColdStore:
		case ETankSubtype::Tank_SMK:
		case ETankSubtype::Tank_MS1:
			OutLayout = RearDriveRearFuel;
			return true;
		case ETankSubtype::Tank_T26:
		case ETankSubtype::Tank_T26_OxTeam:
		case ETankSubtype::Tank_T26_Weevils:
		case ETankSubtype::Tank_T70:
		case ETankSubtype::Tank_T70F:
		case ETankSubtype::Tank_T70_CropDuster:
		case ETankSubtype::Tank_T70_SeedDrill:
		case ETankSubtype::Tank_SU_76:
		case ETankSubtype::Tank_SU_76_Burdock:
		case ETankSubtype::Tank_SU_76_Stork:
			OutLayout = FrontEngineRearFuel;
			return true;
		default:
			return TryGetSovietSoftVehicleLayout(TankSubtype, OutLayout);
		}
	}

	bool TryGetSovietSoftVehicleLayout(const ETankSubtype TankSubtype, FVehicleModuleMountLayout& OutLayout)
	{
		switch (TankSubtype)
		{
		case ETankSubtype::Tank_Ba12:
		case ETankSubtype::Tank_Ba14:
			OutLayout = FrontEngineRearFuel;
			return true;
		case ETankSubtype::Tank_ZilAmmo:
		case ETankSubtype::Tank_BM13:
		case ETankSubtype::Tank_GAZMM_72K:
		case ETankSubtype::Tank_ZiS42:
		case ETankSubtype::Tank_ZiS42_AA:
		case ETankSubtype::Tank_M3_Halftrack:
		case ETankSubtype::Tank_SU_57:
		case ETankSubtype::Tank_M17:
		case ETankSubtype::Tank_BTR152A:
			OutLayout = Truck;
			return true;
		case ETankSubtype::Tank_ZilFuel:
		case ETankSubtype::Tank_SovietTanker:
			OutLayout = FuelTankerTruck;
			return true;
		default:
			return false;
		}
	}
}

bool VehicleModuleMountLayouts::TryGetMountLayout(const ETankSubtype TankSubtype, FVehicleModuleMountLayout& OutLayout)
{
	using namespace VehicleModuleMountLayoutsPrivate;
	OutLayout = FVehicleModuleMountLayout();
	return TryGetGermanArmoredCarLayout(TankSubtype, OutLayout)
		|| TryGetGermanTrackedLayout(TankSubtype, OutLayout)
		|| TryGetSovietLayout(TankSubtype, OutLayout);
}
