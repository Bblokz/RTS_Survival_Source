#pragma once

#include "CoreMinimal.h"
#include "Enum_UnitType.generated.h"

UENUM(BlueprintType)
enum class EAllUnitType : uint8
{
	// Only used to Display no Buttons
	UNType_None UMETA(DisplayName = "No Button Display"),
	UNType_Squad UMETA(DisplayName = "Infantry"),
	UNType_Harvester UMETA(DisplayName = "Harvester"),
	UNType_Tank UMETA(DisplayName = "Tank"),
	UNType_Nomadic UMETA(DisplayName = "Nomadic"),
	UNType_BuildingExpansion UMETA(DisplayName = "Building Expansion"),
	UNType_Aircraft UMETA(DisplayName = "Aircraft"),
	UNType_StandaloneTurret UMETA(DisplayName = "Standalone Turret"),
	// A neutral building the player holds only for as long as it has soldiers inside.
	UNType_GarrisonBuilding UMETA(DisplayName = "Garrison Building"),
};

UENUM(BlueprintType)
enum class EStandaloneTurretSubtype : uint8
{
	StandaloneTurret_None UMETA(DisplayName = "No Standalone Turret Type"),
	StandaloneTurret_Standard UMETA(DisplayName = "Standalone Turret"),
	BallTurret_100mm UMETA(DisplayName = "Ball Turret 100mm"),
	BallTurret_50mm UMETA(DisplayName = "Ball Turret 50mm"),
	BallTurret_85mm UMETA(DisplayName = "Ball Turret 85mm"),
	RocketTurret UMETA(DisplayName = "Rocket Turret"),
	SovietFlame UMETA(DisplayName = "Soviet Flame Turret"),
	SovietShrapnel UMETA(DisplayName = "Shrapnel Gun"),
};

// When adding a new subtype do not forget to update the GetNomadicSubtypeString function.
// Make sure the subtype name is also used as DataTable index matching exactly, to load the truck building/conversion
// buttons.
// IN ADDITION:
// -- Make sure a ETrainingOptions exists for this subtype.
// to load the name of the associated training option.
UENUM(BlueprintType)
enum class ENomadicSubtype : uint8
{
	Nomadic_None UMETA(DisplayName = "No Nomadic Type"),
	Nomadic_RusHq UMETA(DisplayName = "Rus HQ"),
	Nomadic_GerHq UMETA(DisplayName = "Ger HQ"),
	// Tier 1 -----------------
	Nomadic_GerRefinery UMETA(DisplayName = "Ger Refinery"),
	Nomadic_GerMetalVault UMETA(DisplayName = "Ger Metal Vault"),
	Nomadic_GerGammaFacility UMETA(DisplayName = "Ger Gamma Facility"),
	Nomadic_GerLightSteelForge UMETA(DisplayName = "Ger Light Factory"),
	Nomadic_GerBarracks UMETA(DisplayName = "Ger Barracks"),
	Nomadic_GerMechanizedDepot UMETA(DisplayName = "Ger Mechanized Depot"),
	// Tier 2 -----------------
	Nomadic_GerArmory UMETA(DisplayName = "Ger Armory"),
	Nomadic_GerTrainingCentre UMETA(DisplayName = "Ger Training Centre"),
	Nomadic_GerMedTankFactory UMETA(DisplayName = "Ger Medium Tank Factory"),
	Nomadic_GerCommunicationCenter UMETA(DisplayName = "Ger Communication Center"),
	Nomadic_GerAirbase UMETA(DisplayName = "Ger Airbase"),
	// Tier 3 -----------------
	Nomadic_GerExperimentalUnitsFactory UMETA(DisplayName = "Ger Experimental Units Factory"),
};


// also fill in the training option and URTSBlueprintFunctionLibrary::BP_ConvertTankSubtypeToTrainingOption
// so the subtype can be translated into a unit image.
UENUM(BlueprintType)
enum class ETankSubtype : uint8
{
	Tank_None UMETA(DisplayName = "No Tank Type"),
	// German armored cars.
	Tank_Sdkfz251 UMETA(DisplayName = "Ger ArmCar SdKfz 251"),
	Tank_Sdkfz250 UMETA(DisplayName = "Ger ArmCar SdKfz 250"),
	Tank_Sdkfz250_37mm UMETA(DisplayName = "Ger ArmCar SdKfz 250 37mm"),
	Tank_Sdkfz251_PZIV UMETA(DisplayName = "Ger ArmCar SdKfz 251 PzIV"),
	Tank_Sdkfz251_22 UMETA(DisplayName = "Ger ArmCar SdKfz 251 75mm"),
	Tank_Sdkfz251_Mortar UMETA(DisplayName = "Ger ArmCar SdKfz 251 Mortar"),
	Tank_Sdkfz251_Transport UMETA(DisplayName = "Ger ArmCar SdKfz 251 Transport"),
	Tank_Puma UMETA(DisplayName = "Ger ArmCar Puma"),
	Tank_FlamePuma UMETA(DisplayName = "Ger ArmCar Flame Puma"),
	Tank_Panzerwerfer UMETA(DisplayName = "Ger ArmCar Panzerwerfer"),
	Tank_Sdkfz_231 UMETA(DisplayName = "Ger SdKfz 231 8-rad 2cm"),
	Tank_Sdkfz_232_3 UMETA(DisplayName = "Ger SdKfz 232/3 8-rad 75mm Puma"),
	Tank_Sdkfz9_37mm UMETA(DisplayName = "Ger ArmCar SdKfz 9 37mm"),
	Tank_Keubel UMETA(DisplayName = "Ger ArmCar Kubelwagen MG34"),
	Tank_Kettenkrad UMETA(DisplayName = "Ger ArmCar Kettenkrad MG42"),

	// German Light tanks.
	Tank_PzJager UMETA(DisplayName = "Ger Light PzJager"),
	Tank_PzJagerLaser UMETA(DisplayName = "Ger Light PzJager Laser"),
	Tank_PzI_Harvester UMETA(DisplayName = "Ger Light Pz I Harvester"),
	Tank_PzI_Scout UMETA(DisplayName = "Ger Light Pz I Scout"),
	Tank_PzI_15cm UMETA(DisplayName = "Ger Light Pz I 15cm"),
	Tank_Pz38t UMETA(DisplayName = "Ger Light Pz 38t"),
	Tank_Pz38t_R UMETA(DisplayName = "Ger Light Pz 38t R"),
	Tank_Pz38t_RailGun UMETA(DisplayName = "Ger Light Pz 38t Railgun"),
	Tank_PzII_F UMETA(DisplayName = "Ger Light Pz II F"),
	Tank_PZII_Flame UMETA(DisplayName = "Ger Light Pz II Flame"),
	Tank_Sdkfz_140 UMETA(DisplayName = "Ger Light SdKfz 140"),
	// German Medium tanks.
	Tank_PanzerIv UMETA(DisplayName = "Ger Medium Panzer IV"),
	Tank_PzIII_J UMETA(DisplayName = "Ger Medium Pz III J"),
	Tank_PzIII_AA UMETA(DisplayName = "Ger Medium Pz III AA"),
	Tank_PzIII_FLamm UMETA(DisplayName = "Ger Medium Pz III Flamm"),
	Tank_PzIII_J_Commander UMETA(DisplayName = "Ger Medium Pz III J Commander"),
	Tank_PzIII_M UMETA(DisplayName = "Ger Medium Pz III M"),
	Tank_PzIV_F1 UMETA(DisplayName = "Ger Medium Pz IV F1"),
	Tank_PzIV_F1_Commander UMETA(DisplayName = "Ger Medium Pz IV F1 Commander"),
	Tank_PzIV_G UMETA(DisplayName = "Ger Medium Pz IV G"),
	Tank_PzIV_H UMETA(DisplayName = "Ger Medium Pz IV H"),
	Tank_PZIV_Rockets UMETA(DisplayName = "Ger Medium Pz IV Rockets"),
	Tank_Stug UMETA(DisplayName = "Ger Medium Stug"),
	Tank_Marder UMETA(DisplayName = "Ger Medium Marder"),
	Tank_PzIV_70 UMETA(DisplayName = "Ger Medium Pz IV 70"),
	Tank_Brumbar UMETA(DisplayName = "Ger Medium Brumbar"),
	Tank_Hetzer UMETA(DisplayName = "Ger Medium Hetzer"),
	Tank_Jaguar UMETA(DisplayName = "Ger Medium Jaguar 35mmAuto"),
	// German Heavy tanks.
	Tank_PantherD UMETA(DisplayName = "Ger Heavy Panther D"),
	Tank_PantherG UMETA(DisplayName = "Ger Heavy Panther G"),
	Tank_PanzerV_III UMETA(DisplayName = "Ger Heavy Panzer V III"),
	Tank_PanzerV_IV UMETA(DisplayName = "Ger Heavy Panzer V IV"),
	Tank_PantherII UMETA(DisplayName = "Ger Heavy Panther II"),
	Tank_KeugelT38 UMETA(DisplayName = "Ger Heavy Keugel T38"),
	Tank_JagdPanther UMETA(DisplayName = "Ger Heavy JagdPanther"),
	Tank_SturmTiger UMETA(DisplayName = "Ger Heavy SturmTiger"),
	Tank_Tiger UMETA(DisplayName = "Ger Heavy Tiger"),
	Tank_TigerH1 UMETA(DisplayName = "Ger Heavy Tiger H1"),
	Tank_TigerRail UMETA(DisplayName = "Ger Heavy Tiger Rail"),
	Tank_KingTiger UMETA(DisplayName = "Ger Heavy King Tiger"),
	Tank_Tiger105 UMETA(DisplayName = "Ger Heavy Tiger 105"),
	Tank_E25 UMETA(DisplayName = "Ger Heavy E25"),
	Tank_JagdTiger UMETA(DisplayName = "Ger Heavy JagdTiger"),
	Tank_Maus UMETA(DisplayName = "Ger Heavy Maus"),
	Tank_E100 UMETA(DisplayName = "Ger Heavy E100"),
	// Russian armored cars.
	// 45 mm armored car.
	Tank_Ba12 UMETA(DisplayName = "Rus ArmCar BA-12"),
	// has 23 mm autocannon.
	Tank_Ba14 UMETA(DisplayName = "Rus ArmCar BA-14"),
	// Unarmed ZiS/Zil supply trucks.
	Tank_ZilAmmo UMETA(DisplayName = "Rus ArmCar Zil Ammo Truck"),
	Tank_ZilFuel UMETA(DisplayName = "Rus ArmCar Zil Fuel Truck"),
	// Unarmed fuel tanker truck.
	Tank_SovietTanker UMETA(DisplayName = "Rus ArmCar Fuel Tanker"),
	// Russian light tanks.
	Tank_BT7 UMETA(DisplayName = "Rus Light BT-7"),
	Tank_T26 UMETA(DisplayName = "Rus Light T-26"),
	Tank_BT7_4 UMETA(DisplayName = "Rus Light BT-7-4"),
	Tank_T70 UMETA(DisplayName = "Rus Light T-70"),
	Tank_T70F UMETA(DisplayName = "Rus Light T-70F"),
	Tank_SU_76 UMETA(DisplayName = "Rus Light SU-76"),
	// Russian medium tanks.
	Tank_T34_85 UMETA(DisplayName = "Rus Medium T-34/85"),
	Tank_T34_100 UMETA(DisplayName = "Rus Medium T-34/100"),
	Tank_T34_76 UMETA(DisplayName = "Rus Medium T-34/76"),
	Tank_T34_AA UMETA(DisplayName = "Rus Medium T-34-AA"),
	Tank_T34_76_L UMETA(DisplayName = "Rus Medium T-34/76L"),
	Tank_T34E UMETA(DisplayName = "Rus Medium T-34E"),
	Tank_SU_85 UMETA(DisplayName = "Rus Medium SU-85"),
	Tank_SU_85_L UMETA(DisplayName = "Rus Medium SU-85-L"),
	Tank_SU_100 UMETA(DisplayName = "Rus Medium SU-100"),
	Tank_SU_122 UMETA(DisplayName = "Rus Medium SU-122"),
	Tank_T44_100L UMETA(DisplayName = "Rus Medium T-44/100L"),
	// Russian heavy tanks.
	Tank_T35 UMETA(DisplayName = "Rus Heavy T-35"),
	Tank_KV_1 UMETA(DisplayName = "Rus Heavy KV-1"),
	Tank_KV_2 UMETA(DisplayName = "Rus Heavy KV-2"),
	Tank_KV_1E UMETA(DisplayName = "Rus Heavy KV-1E"),
	Tank_KV_1_Arc UMETA(DisplayName = "Rus Heavy KV-1 Arc"),
	Tank_T28 UMETA(DisplayName = "Rus Heavy T-28"),
	Tank_T28F UMETA(DisplayName = "Rus Heavy T-28F"),
	Tank_IS_1 UMETA(DisplayName = "Rus Heavy IS-1"),
	Tank_KV_IS UMETA(DisplayName = "Rus Heavy KV-IS"),
	Tank_IS_2 UMETA(DisplayName = "Rus Heavy IS-2"),
	Tank_IS_3 UMETA(DisplayName = "Rus Heavy IS-3"),
	Tank_IS_3_Flame UMETA(DisplayName = "Rus Heavy IS-3 Flame"),
	Tank_KV_5 UMETA(DisplayName = "Rus Heavy KV-5"),
	Tank_SU_152 UMETA(DisplayName = "Rus Heavy SU-152"),
	// Russian trains.
	Tank_FuelTrain UMETA(DisplayName = "Rus Train Fuel"),
	Tank_LightTrain UMETA(DisplayName = "Rus Train Light"),
	Tank_MediumTrain UMETA(DisplayName = "Rus Train Medium"),
	Tank_HeavyTrain UMETA(DisplayName = "Rus Train Heavy"),
	// Russian heavy tank destroyer on the IS chassis. Appended so the subtypes above, which training options
	// store as numbers, keep their values.
	Tank_ISU_152 UMETA(DisplayName = "Rus Heavy ISU-152"),
	// German vehicles appended for the same reason.
	// Half-track with the quadruple 20mm Flakvierling 38.
	Tank_Sdkfz_7_Flakvierling UMETA(DisplayName = "Ger ArmCar Sdkfz7 FlakVierling"),
	// Pz II Ausf. L reconnaissance tank: a sturdier, pricier Pz II F with the same 20mm gun.
	Tank_PzII_Luchs UMETA(DisplayName = "Ger Light Pz II Luchs"),
	// Four-wheeled light armoured car with a 20mm autocannon.
	Tank_Sdkfz_221 UMETA(DisplayName = "Ger ArmCar SdKfz 221 20mm"),
	// 105mm self-propelled howitzer on the Pz II chassis.
	Tank_Wespe UMETA(DisplayName = "Ger Light Wespe 105mm"),
	// Soviet harvester on the T-34 hull: breaks crystal with a pile-driver hammer instead of the Pz I saw.
	Tank_T34_Harvester UMETA(DisplayName = "Rus Medium T-34 Harvester"),
	// E-75 heavy tank on the King Tiger hull with the 128mm KwK 44 in an enlarged turret.
	Tank_E75 UMETA(DisplayName = "Ger Heavy E75"),
	// E-50 Ausf. F on the King Tiger hull: cast turret with the long 88mm KwK 44 L/100, faster and lighter than the King Tiger.
	Tank_E50 UMETA(DisplayName = "Ger Heavy E50"),
	// T-44 hull with a 155mm arcing howitzer in the turret and a DShK on the commander's cupola.
	Tank_T44_155 UMETA(DisplayName = "Rus Medium T-44/155"),
	// IS-6 heavy tank: IS-3 122mm gun in a wide cast turret on a long hull with angled side plates; faster than the IS-3.
	Tank_IS6 UMETA(DisplayName = "Rus Heavy IS-6"),
	// SMK twin-turret heavy tank: L-11 76mm main turret on a raised barbette over a forward 45mm turret; long and slow.
	Tank_SMK UMETA(DisplayName = "Rus Heavy SMK"),
	// ISU-130 heavy tank destroyer: the ISU-152 hull with the long S-26 130mm naval-derived gun; longer reach and
	// more penetration than the ISU-152, a smaller shell.
	Tank_ISU_130 UMETA(DisplayName = "Rus Heavy ISU-130"),
	// BM-13 "Katyusha": unarmoured ZiS truck carrying a 16-rail M-13 132mm rocket launcher; area-fire artillery.
	Tank_BM13 UMETA(DisplayName = "Rus BM-13 Katyusha"),
	// MS-1 (T-18), the first Soviet tank (1928): a small, slow, thinly riveted light tank with a short 37mm Hotchkiss
	// and a coaxial machine gun; cheaper and weaker than the T-26.
	Tank_MS1 UMETA(DisplayName = "Rus Light MS-1"),
	// KV-3 (Object 223): the KV line's 68 t step past the KV-1, with 120mm frontal armour and the 107mm ZiS-6 in a large
	// cast turret; better protected than the IS-1, slower than the IS-2.
	Tank_KV3 UMETA(DisplayName = "Rus Heavy KV-3"),
	// German harvester on the Pz IV hull: the Pz I saw grown into two toed-in saws on a bow frame, with a conveyor
	// lifting the ore into a large hopper over the engine deck.
	Tank_PzIV_Harvester UMETA(DisplayName = "Ger Medium Pz IV Harvester"),
	// BTR-152A: the open-topped six-wheeled BTR-152 carrier with a ZPTU-2 twin 14.5mm KPV mount that turns a full
	// circle and elevates to 80 degrees; a fast, thin-skinned anti-aircraft armoured car.
	Tank_BTR152A UMETA(DisplayName = "Rus ArmCar BTR-152A"),
	// GAZ-MM 72-K: the light GAZ-MM truck carrying a 25mm 72-K automatic anti-aircraft gun on a full-traverse
	// pedestal; a cheap, unarmoured anti-aircraft truck.
	Tank_GAZMM_72K UMETA(DisplayName = "Rus GAZ-MM 72-K"),
	// Unarmed, uncontrollable Opel Blitz that carries supplies from a captured supply point to the HQ.
	Tank_OpelSupplyTruck UMETA(DisplayName = "Ger Opel Supply Truck"),
	// T-50 (1941): a small, fast light tank built like a scaled-down T-34, with sloped 37mm plates, a torsion-bar
	// suspension and the same 20-K 45mm gun as the T-70; tougher and faster than the BT-7, lighter than the T-34.
	Tank_T50 UMETA(DisplayName = "Rus Light T-50"),
	// Director of Harvest versions; several of one chassis can be trained side by side.
	Tank_T34_85_Karusel UMETA(DisplayName = "Rus Medium T-34/85 Karusel"),
	Tank_T34_85_Yozh UMETA(DisplayName = "Rus Medium T-34/85 Yozh"),
	Tank_T34_85_Rubin UMETA(DisplayName = "Rus Medium T-34/85 Rubin"),
	Tank_T34_100_Yozh UMETA(DisplayName = "Rus Medium T-34/100 Yozh"),
	Tank_T34_100_Nakal UMETA(DisplayName = "Rus Medium T-34/100 Nakal"),
	Tank_SU_100_Thresher UMETA(DisplayName = "Rus Medium SU-100 Thresher"),
	Tank_SU_100_RedSickle UMETA(DisplayName = "Rus Medium SU-100 Red Sickle"),
	// Director of Forge and Director of Harvest versions, second batch. Appended only: the values are saved in assets.
	Tank_KV_2_Kletka UMETA(DisplayName = "Rus Heavy KV-2 Kletka"),
	Tank_KV_2_Kuvalda UMETA(DisplayName = "Rus Heavy KV-2 Kuvalda"),
	Tank_SU_76_Burdock UMETA(DisplayName = "Rus Light SU-76 Burdock"),
	Tank_SU_76_Stork UMETA(DisplayName = "Rus Light SU-76 Stork"),
	Tank_T28_Cheshuya UMETA(DisplayName = "Rus Heavy T-28 Cheshuya"),
	Tank_T28_Domna UMETA(DisplayName = "Rus Heavy T-28 Domna"),
	Tank_T28_Harvest_ThreeSisters UMETA(DisplayName = "Rus Heavy T-28 Three Sisters"),
	Tank_T28_Harvest_ColdStore UMETA(DisplayName = "Rus Heavy T-28 Cold Store"),
	Tank_SU_122_Rezak UMETA(DisplayName = "Rus Medium SU-122 Rezak"),
	Tank_SU_122_Kovsh UMETA(DisplayName = "Rus Medium SU-122 Kovsh"),
	Tank_T26_OxTeam UMETA(DisplayName = "Rus Light T-26 Ox Team"),
	Tank_T26_Weevils UMETA(DisplayName = "Rus Light T-26 Weevils"),
	Tank_BT7_Runner UMETA(DisplayName = "Rus Light BT-7 Steppe Runner"),
	Tank_T70_CropDuster UMETA(DisplayName = "Rus Light T-70 Crop Duster"),
	Tank_T70_SeedDrill UMETA(DisplayName = "Rus Light T-70 Seed Drill"),
	Tank_KV_1_Garden UMETA(DisplayName = "Rus Heavy KV-1 Crystal Garden"),
	Tank_KV_1_Homestead UMETA(DisplayName = "Rus Heavy KV-1 Homestead"),
	Tank_T34_76_Pastukh UMETA(DisplayName = "Rus Medium T-34/76 Pastukh"),
	// Creatures of the Purple Death, see Units/PurpleDeath/Play.
	Tank_PD_Ram UMETA(DisplayName = "Purple Death Ram"),
	Tank_PD_QuillWalker UMETA(DisplayName = "Purple Death Quill Walker"),
	// Half-tracks of the Director of Shield: the ZiS-42 tractor, bare and with a 37mm 61-K, and three Lend-Lease ones.
	Tank_ZiS42 UMETA(DisplayName = "Rus Halftrack ZiS-42 Tractor"),
	Tank_ZiS42_AA UMETA(DisplayName = "Rus Halftrack ZiS-42 37mm AA"),
	Tank_M3_Halftrack UMETA(DisplayName = "Rus Halftrack M3 Carrier"),
	Tank_SU_57 UMETA(DisplayName = "Rus Halftrack SU-57"),
	Tank_M17 UMETA(DisplayName = "Rus Halftrack M17 Quad .50"),
	// More creatures of the Purple Death; the worms are in Units/PurpleDeath/Worms.
	Tank_PD_Latcher UMETA(DisplayName = "Purple Death Latcher"),
	Tank_PD_Burster UMETA(DisplayName = "Purple Death Burster"),
	Tank_PD_MortarBloom UMETA(DisplayName = "Purple Death Mortar Bloom"),
	Tank_PD_HuskTank UMETA(DisplayName = "Purple Death Husk Tank"),
	Tank_PD_Burrower UMETA(DisplayName = "Purple Death Burrower"),
	Tank_PD_Reclaimer UMETA(DisplayName = "Purple Death Reclaimer"),
	Tank_PD_Lasher UMETA(DisplayName = "Purple Death Lasher"),
	Tank_PD_RootRunner UMETA(DisplayName = "Purple Death Root Runner"),
	Tank_PD_Carrier UMETA(DisplayName = "Purple Death Carrier"),
	Tank_PD_PurpleSwarm UMETA(DisplayName = "Purple Death Purple Swarm"),
	Tank_PD_RustSwarm UMETA(DisplayName = "Purple Death Rust Swarm"),
	Tank_PD_SporeFog UMETA(DisplayName = "Purple Death Spore Fog"),
};


static bool Global_GetIsHeavyTank(const ETankSubtype TankSubtype)
{
	switch (TankSubtype)
	{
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
	case ETankSubtype::Tank_E25:
	case ETankSubtype::Tank_JagdTiger:
	case ETankSubtype::Tank_Maus:
	case ETankSubtype::Tank_E100:
	case ETankSubtype::Tank_E75:
	case ETankSubtype::Tank_E50:
	case ETankSubtype::Tank_T35:
	case ETankSubtype::Tank_KV_1:
	case ETankSubtype::Tank_KV_2:
	case ETankSubtype::Tank_KV_1E:
	case ETankSubtype::Tank_KV_1_Arc:
	case ETankSubtype::Tank_KV_1_Garden:
	case ETankSubtype::Tank_KV_1_Homestead:
	case ETankSubtype::Tank_KV_2_Kletka:
	case ETankSubtype::Tank_KV_2_Kuvalda:
	case ETankSubtype::Tank_T28:
	case ETankSubtype::Tank_T28F:
	case ETankSubtype::Tank_T28_Cheshuya:
	case ETankSubtype::Tank_T28_Domna:
	case ETankSubtype::Tank_T28_Harvest_ThreeSisters:
	case ETankSubtype::Tank_T28_Harvest_ColdStore:
	case ETankSubtype::Tank_IS_1:
	case ETankSubtype::Tank_KV_IS:
	case ETankSubtype::Tank_IS_2:
	case ETankSubtype::Tank_IS_3:
	case ETankSubtype::Tank_IS_3_Flame:
	case ETankSubtype::Tank_KV_5:
	case ETankSubtype::Tank_SU_152:
	case ETankSubtype::Tank_ISU_152:
	case ETankSubtype::Tank_IS6:
	case ETankSubtype::Tank_SMK:
	case ETankSubtype::Tank_ISU_130:
	case ETankSubtype::Tank_KV3:
		return true;
	default:
		return false;
	}
}

static bool Global_GetIsMediumTank(const ETankSubtype TankSubtype)
{
	switch (TankSubtype)
	{
	case ETankSubtype::Tank_PanzerIv:
	case ETankSubtype::Tank_PzIII_J:
	case ETankSubtype::Tank_PzIII_AA:
	case ETankSubtype::Tank_PzIII_FLamm:
	case ETankSubtype::Tank_PzIII_J_Commander:
	case ETankSubtype::Tank_PzIII_M:
	case ETankSubtype::Tank_PzIV_F1:
	case ETankSubtype::Tank_PzIV_F1_Commander:
	case ETankSubtype::Tank_PzIV_G:
	case ETankSubtype::Tank_PzIV_H:
	case ETankSubtype::Tank_PZIV_Rockets:
	case ETankSubtype::Tank_Stug:
	case ETankSubtype::Tank_Marder:
	case ETankSubtype::Tank_PzIV_70:
	case ETankSubtype::Tank_Brumbar:
	case ETankSubtype::Tank_Hetzer:
	case ETankSubtype::Tank_Jaguar:
	case ETankSubtype::Tank_T34_85:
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
	case ETankSubtype::Tank_SU_85:
	case ETankSubtype::Tank_SU_85_L:
	case ETankSubtype::Tank_SU_100:
	case ETankSubtype::Tank_SU_100_Thresher:
	case ETankSubtype::Tank_SU_100_RedSickle:
	case ETankSubtype::Tank_SU_122:
	case ETankSubtype::Tank_SU_122_Rezak:
	case ETankSubtype::Tank_SU_122_Kovsh:
	case ETankSubtype::Tank_T44_100L:
	case ETankSubtype::Tank_T44_155:
	case ETankSubtype::Tank_PD_HuskTank:
	case ETankSubtype::Tank_PD_Burrower:
	case ETankSubtype::Tank_PD_Reclaimer:
	case ETankSubtype::Tank_PD_Lasher:
		return true;
	default:
		return false;
	}
}


static bool Global_GetIsTankDestroyer(const ETankSubtype TankSubtype)
{
	switch (TankSubtype)
	{
	case ETankSubtype::Tank_PzJager:
	case ETankSubtype::Tank_PzJagerLaser:
	case ETankSubtype::Tank_Marder:
	case ETankSubtype::Tank_PzIV_70:
	case ETankSubtype::Tank_Hetzer:
	case ETankSubtype::Tank_JagdPanther:
	case ETankSubtype::Tank_E25:
	case ETankSubtype::Tank_JagdTiger:
	case ETankSubtype::Tank_SU_76:
	case ETankSubtype::Tank_SU_76_Burdock:
	case ETankSubtype::Tank_SU_76_Stork:
	case ETankSubtype::Tank_SU_85:
	case ETankSubtype::Tank_SU_85_L:
	case ETankSubtype::Tank_SU_100:
	case ETankSubtype::Tank_SU_100_Thresher:
	case ETankSubtype::Tank_SU_100_RedSickle:
	case ETankSubtype::Tank_SU_152:
	case ETankSubtype::Tank_ISU_152:
	case ETankSubtype::Tank_ISU_130:
	case ETankSubtype::Tank_PD_Ram:
	case ETankSubtype::Tank_PD_QuillWalker:
		return true;
	default:
		return false;
	}
}

static bool Global_GetIsLightTank(const ETankSubtype TankSubtype)
{
	switch (TankSubtype)
	{
	case ETankSubtype::Tank_PzJager:
	case ETankSubtype::Tank_PzJagerLaser:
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
	case ETankSubtype::Tank_BT7:
	case ETankSubtype::Tank_T26:
	case ETankSubtype::Tank_BT7_4:
	case ETankSubtype::Tank_BT7_Runner:
	case ETankSubtype::Tank_T26_OxTeam:
	case ETankSubtype::Tank_T26_Weevils:
	case ETankSubtype::Tank_T70:
	case ETankSubtype::Tank_T70F:
	case ETankSubtype::Tank_T70_CropDuster:
	case ETankSubtype::Tank_T70_SeedDrill:
	case ETankSubtype::Tank_SU_76:
	case ETankSubtype::Tank_SU_76_Burdock:
	case ETankSubtype::Tank_SU_76_Stork:
	case ETankSubtype::Tank_MS1:
	case ETankSubtype::Tank_T50:
	case ETankSubtype::Tank_PD_Latcher:
	case ETankSubtype::Tank_PD_Burster:
	case ETankSubtype::Tank_PD_MortarBloom:
	case ETankSubtype::Tank_PD_RootRunner:
	case ETankSubtype::Tank_PD_Carrier:
	case ETankSubtype::Tank_PD_PurpleSwarm:
	case ETankSubtype::Tank_PD_RustSwarm:
	case ETankSubtype::Tank_PD_SporeFog:
		return true;
	default:
		return false;
	}
}

static bool Global_GetIsArmoredCar(const ETankSubtype TankSubtype)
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
	case ETankSubtype::Tank_Puma:
	case ETankSubtype::Tank_FlamePuma:
	case ETankSubtype::Tank_Panzerwerfer:
	case ETankSubtype::Tank_Sdkfz_231:
	case ETankSubtype::Tank_Sdkfz_232_3:
	case ETankSubtype::Tank_Sdkfz9_37mm:
	case ETankSubtype::Tank_Keubel:
	case ETankSubtype::Tank_Kettenkrad:
	case ETankSubtype::Tank_Sdkfz_7_Flakvierling:
	case ETankSubtype::Tank_Sdkfz_221:
	case ETankSubtype::Tank_Ba12:
	case ETankSubtype::Tank_Ba14:
	case ETankSubtype::Tank_ZilAmmo:
	case ETankSubtype::Tank_ZilFuel:
	case ETankSubtype::Tank_SovietTanker:
	case ETankSubtype::Tank_BM13:
	case ETankSubtype::Tank_BTR152A:
	case ETankSubtype::Tank_GAZMM_72K:
	case ETankSubtype::Tank_ZiS42:
	case ETankSubtype::Tank_ZiS42_AA:
	case ETankSubtype::Tank_M3_Halftrack:
	case ETankSubtype::Tank_SU_57:
	case ETankSubtype::Tank_M17:
	case ETankSubtype::Tank_OpelSupplyTruck:
		return true;
	default:
		return false;
	}
}

/** @return True for Soviet vehicles (display name "Rus ..."); every other subtype but Tank_None is German.
 * Keep in step with ETankSubtype: the display names are editor-only, so packaged builds cannot read them. */
static bool Global_GetIsSovietTank(const ETankSubtype TankSubtype)
{
	switch (TankSubtype)
	{
	case ETankSubtype::Tank_Ba12:
	case ETankSubtype::Tank_Ba14:
	case ETankSubtype::Tank_ZilAmmo:
	case ETankSubtype::Tank_ZilFuel:
	case ETankSubtype::Tank_SovietTanker:
	case ETankSubtype::Tank_BT7:
	case ETankSubtype::Tank_T26:
	case ETankSubtype::Tank_BT7_4:
	case ETankSubtype::Tank_BT7_Runner:
	case ETankSubtype::Tank_T26_OxTeam:
	case ETankSubtype::Tank_T26_Weevils:
	case ETankSubtype::Tank_T70:
	case ETankSubtype::Tank_T70F:
	case ETankSubtype::Tank_T70_CropDuster:
	case ETankSubtype::Tank_T70_SeedDrill:
	case ETankSubtype::Tank_SU_76:
	case ETankSubtype::Tank_SU_76_Burdock:
	case ETankSubtype::Tank_SU_76_Stork:
	case ETankSubtype::Tank_T34_85:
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
	case ETankSubtype::Tank_SU_85:
	case ETankSubtype::Tank_SU_85_L:
	case ETankSubtype::Tank_SU_100:
	case ETankSubtype::Tank_SU_100_Thresher:
	case ETankSubtype::Tank_SU_100_RedSickle:
	case ETankSubtype::Tank_SU_122:
	case ETankSubtype::Tank_SU_122_Rezak:
	case ETankSubtype::Tank_SU_122_Kovsh:
	case ETankSubtype::Tank_T44_100L:
	case ETankSubtype::Tank_T35:
	case ETankSubtype::Tank_KV_1:
	case ETankSubtype::Tank_KV_2:
	case ETankSubtype::Tank_KV_1E:
	case ETankSubtype::Tank_KV_1_Arc:
	case ETankSubtype::Tank_KV_1_Garden:
	case ETankSubtype::Tank_KV_1_Homestead:
	case ETankSubtype::Tank_KV_2_Kletka:
	case ETankSubtype::Tank_KV_2_Kuvalda:
	case ETankSubtype::Tank_T28:
	case ETankSubtype::Tank_T28F:
	case ETankSubtype::Tank_T28_Cheshuya:
	case ETankSubtype::Tank_T28_Domna:
	case ETankSubtype::Tank_T28_Harvest_ThreeSisters:
	case ETankSubtype::Tank_T28_Harvest_ColdStore:
	case ETankSubtype::Tank_IS_1:
	case ETankSubtype::Tank_KV_IS:
	case ETankSubtype::Tank_IS_2:
	case ETankSubtype::Tank_IS_3:
	case ETankSubtype::Tank_IS_3_Flame:
	case ETankSubtype::Tank_KV_5:
	case ETankSubtype::Tank_SU_152:
	case ETankSubtype::Tank_FuelTrain:
	case ETankSubtype::Tank_LightTrain:
	case ETankSubtype::Tank_MediumTrain:
	case ETankSubtype::Tank_HeavyTrain:
	case ETankSubtype::Tank_ISU_152:
	case ETankSubtype::Tank_T34_Harvester:
	case ETankSubtype::Tank_T44_155:
	case ETankSubtype::Tank_IS6:
	case ETankSubtype::Tank_SMK:
	case ETankSubtype::Tank_ISU_130:
	case ETankSubtype::Tank_BM13:
	case ETankSubtype::Tank_MS1:
	case ETankSubtype::Tank_T50:
	case ETankSubtype::Tank_KV3:
	case ETankSubtype::Tank_BTR152A:
	case ETankSubtype::Tank_GAZMM_72K:
	case ETankSubtype::Tank_ZiS42:
	case ETankSubtype::Tank_ZiS42_AA:
	case ETankSubtype::Tank_M3_Halftrack:
	case ETankSubtype::Tank_SU_57:
	case ETankSubtype::Tank_M17:
		return true;
	default:
		return false;
	}
}

UENUM(BlueprintType)
enum class ESquadSubtype: uint8
{
	Squad_None UMETA(DisplayName = "No Squad Type"),
	// German barracks squads.
	Squad_Ger_Scavengers UMETA(DisplayName = "Ger Scavengers"),
	Squad_Ger_JagerTruppKar98k UMETA(DisplayName = "Ger Jager Trupp Kar98k"),
	Squad_Ger_SteelFistAssaultSquad UMETA(DisplayName = "Ger Steel Fist Assault Squad"),
	Squad_Ger_LMGSquad UMETA(DisplayName = "Ger LMG Squad"),
	Squad_Ger_Gebirgsjagerin UMETA(DisplayName = "Ger Gebirgsjägerin Squad"),
	// Requires armory.
	Squad_Ger_Vultures UMETA(DisplayName = "Ger Vultures"),
	// Requires armoryl.
	Squad_Ger_SniperTeam UMETA(DisplayName = "Ger Sniper Team"),

	// German T2 Squads
	// Cyborg with fuel tanks.
	Squad_Ger_FeuerSturm UMETA(DisplayName = "Ger Feuer Sturm Squad (Cyborg with fuel tanks)"),
	// Cyborg with engineer pack.
	Squad_Ger_SturmPionieren UMETA(DisplayName = "Ger Sturm Pionieren Squad (Cyborg with engineer pack)"),
	// Cyborg with extra rocket ammo.
	Squad_Ger_PanzerGrenadiere UMETA(DisplayName = "Ger Panzer Grenadiere Squad (Cyborg with extra rocket ammo)"),

	// Cyborg with heavy armor.
	Squad_Ger_IronStorm UMETA(DisplayName = "Ger Elite Eis (Cyborg leg armor)"),
	// Dystopian with MG
	Squad_Ger_SturmKommandos UMETA(DisplayName = "Ger Elite Sturm Kommandos Squad (Dystopian with MG)"),
	// Dystopian with Laser guns
	Squad_Ger_LightBringers UMETA(DisplayName = "Ger Elite Light Bringers Squad (Dystopian with Laser guns)"),
	// Team weapons: anti tank guns.
	Squad_Ger_PaK38 UMETA(DisplayName = "Ger PaK 38"),
	Squad_Ger_PaK40 UMETA(DisplayName = "Ger PaK 40"),
	Squad_Rus_Zis_57MM UMETA(DisplayName = "Rus ZiS 57MM"),
	Squad_Rus_Zis_76MM UMETA(DisplayName = "Rus ZiS 76MM"),
	// Team weapons: anti air.
	Squad_Ger_37mmFlak UMETA(DisplayName = "Ger 37MM Flak"),
	Squad_Ger_88mmFlak UMETA(DisplayName = "Ger 88MM Flak"),
	Squad_Rus_Bofors UMETA(DisplayName = "Rus Bofors"),
	Squad_Rus_KS30_130MM UMETA(DisplayName = "Rus KS-30 130MM"),
	// Team weapons: mortars.
	Squad_Ger_GrW42_80mm UMETA(DisplayName = "Ger GrW42 80MM"),
	Squad_Rus_80mm_Mortar UMETA(DisplayName = "Rus 80MM Mortar"),
	Squad_Rus_120mm_Mortar UMETA(DisplayName = "Rus 120MM Mortar"),
	// Team weapons: artillery.
	Squad_Ger_LefH18 UMETA(DisplayName = "Ger leFH18"),
	Squad_Ger_210MM_Morser UMETA(DisplayName = "Ger 210MM Morser"),
	Squad_Ger_SFH18_150mm UMETA(DisplayName = "Ger sFH18 150MM"),
	Squad_Ger_Nebelwerfer UMETA(DisplayName = "Ger Nebelwerfer"),
	Squad_Rus_M1938_122mm UMETA(DisplayName = "Rus M1938 122MM"),
	// Team weapons: machine guns.
	Squad_Rus_Maxim UMETA(DisplayName = "Rus Maxim Team"),
	Squad_Rus_DShK UMETA(DisplayName = "Rus DShK Team"),

	// Ger mech walkers,
	Squad_Ger_RedSpine UMETA(DisplayName = "Ger Red Spine Squad (Light mech walkers Etasphere01)"),
	Squad_Ger_FelsKrieger UMETA(DisplayName = "Ger Fels Krieger Squad (Medium mech walkers Etasphere07)"),
	Squad_Ger_KR_12_Dachs UMETA(DisplayName = "Ger KR-12 Dachs Squad (Heay armored Mech walkers Etasphere04"),

	// Russian barracks squads.
	Squad_Rus_HazmatEngineers UMETA(DisplayName = "Rus Hazmat Engineers"),
	Squad_Rus_HazmatBazooka UMETA(DisplayName = "Rus Hazmat Bazooka"),
	Squad_Rus_Mosin UMETA(DisplayName = "Rus Mosin Squad"),
	Squad_Rus_Okhotnik UMETA(DisplayName = "Rus PTRS Squad (hunter)"),
	Squad_Rus_LargePTRS UMETA(DisplayName = "Rus Large PTRS Squad"),
	// Russian t2 squads.
	Squad_Rus_RedHammer UMETA(DisplayName = "Rus Red Hammer Squad (LightGreen Hazmat PPSH and armored)"),
	Squad_Rus_RedHamerPTRS UMETA(DisplayName = "Rus Red Hamer PTRS Squad"),
	Squad_Rus_ToxicGuard UMETA(DisplayName = "Rus Toxic Guard Squad (LightGreen Hazmat with FlameThrower)"),
	// Russian armory unlock.
	Squad_Rus_GhostsOfStalingrad UMETA(DisplayName = "Rus Female Sniper"),
	Squad_Rus_Kvarc77 UMETA(DisplayName = "Rus Laser Cyborg Squad"),
	Squad_Rus_Tucha12T UMETA(DisplayName = "Rus Fedrov Cyborg Squad"),
	Squad_Rus_CortexOfficer UMETA(DisplayName = "Rus Cortex Officer: heavily armored cyborg"),
	Squad_Rus_LargeMixBasic UMETA(DisplayName = "Rus Large Mix Basic Squad"),
	Squad_Rus_LargeMixT2 UMETA(DisplayName = "Rus Large Mix T2 Squad"),
	// Medics: fight like a basic squad and heal injured allied squad units. Added at the end, so the values
	// of the subtypes above, which training options store as numbers, stay what they were.
	Squad_Ger_Medic UMETA(DisplayName = "Ger Medic"),
	Squad_Rus_Medic UMETA(DisplayName = "Rus Medic (Soviet)"),
	// Team weapons: artillery, appended for the same reason as the medics.
	Squad_Rus_B4_203mm UMETA(DisplayName = "Rus B-4 203MM"),
	// Team weapons: anti tank guns, appended for the same reason.
	Squad_Rus_53K_45MM UMETA(DisplayName = "Rus 53-K 45MM"),
	// Team weapons: artillery, appended for the same reason.
	Squad_Rus_ML20_152mm UMETA(DisplayName = "Rus ML-20 152MM"),
	// Team weapons: anti tank guns, appended for the same reason.
	Squad_Rus_BS3_100MM UMETA(DisplayName = "Rus BS-3 100MM"),
	// Soviet assault squads: appended to preserve the numeric subtype IDs stored in training options.
	Squad_Rus_Dyakonov UMETA(DisplayName = "Rus Dyakonov Squad (grenade rifle)"),
	Squad_Rus_KorovinAssault UMETA(DisplayName = "Korovin Assautl squad"),
	Squad_Rus_ROKS3_PPSH UMETA(DisplayName = "Rus ROKS S3PPSH (flame close range)"),
	// Rail Engineer commander: heavily armoured scavengers with M920 rail rifles. Appended to preserve the
	// numeric subtype IDs stored in training options.
	Squad_Ger_RailTroopers UMETA(DisplayName = "Ger Rail Troopers (armoured scavengers with railguns)"),
	// Scrap Warlord commander: scavengers with 33% more health, 3 STG 44s and 2 Panzerfausts; delivered by the
	// GA_GerEliteScavengersParadrop. Appended to preserve the numeric subtype IDs stored in training options.
	Squad_Ger_EliteScavengers UMETA(DisplayName = "Ger Elite Scavengers (STG 44s and Panzerfausts)"),
	Squad_Rus_ArmoredMosin UMETA(DisplayName = "Rus Armored Mosin Squad"),
	// Berlin mission, BONUS "The cellar people": Burrower miners from the Friedrichshain brewery cellars. One squad is
	// given to the player on contact; not trainable. Scavenger body as SK_BurrowerKumpel (cap lamps). Appended to
	// preserve the numeric subtype IDs stored in training options.
	Squad_Ger_Burrowers UMETA(DisplayName = "Ger Burrowers (Berlin cellar miners)"),
	// Survivors who bailed out of a destroyed vehicle (UVehicleCrewEscapeSubsystem): plain infantry with MP 40s and
	// pistols (German) or PPSh and pistols (Soviet). Not trainable. Appended to preserve the numeric subtype IDs.
	Squad_Ger_TankCrew UMETA(DisplayName = "Ger Tank Crew (bailed out)"),
	Squad_Rus_TankCrew UMETA(DisplayName = "Rus Tank Crew (bailed out)"),
	// Warsaw mission: the Poles of the pockets (Docs/Environment/WarsawPoles.md). Rifles = home-made SMGs and old rifles,
	// Support = MG 34 and PIAT. Pocket defenders and a gift to the player, not trainable. Appended to preserve the
	// numeric subtype IDs stored in training options.
	Squad_Pol_Rifles UMETA(DisplayName = "Pol Rifles (Warsaw pockets)"),
	Squad_Pol_Support UMETA(DisplayName = "Pol Support (Warsaw pockets, MG 34 and PIAT)"),
	// Creatures of the Purple Death, a pack of six. Appended to preserve the numeric subtype IDs.
	Squad_PD_Crawlers UMETA(DisplayName = "Purple Death Crawlers"),
	Squad_PD_HuskSquad UMETA(DisplayName = "Purple Death Husk Squad"),
};


static bool Global_GetIsAntiTankSquad(const ESquadSubtype SquadSubtype)
{
	switch (SquadSubtype)
	{
	case ESquadSubtype::Squad_Ger_PanzerGrenadiere:
	case ESquadSubtype::Squad_Ger_RailTroopers:
	case ESquadSubtype::Squad_Ger_EliteScavengers:
	case ESquadSubtype::Squad_Ger_PaK38:
	case ESquadSubtype::Squad_Ger_PaK40:
	case ESquadSubtype::Squad_Rus_Zis_57MM:
	case ESquadSubtype::Squad_Rus_Zis_76MM:
	case ESquadSubtype::Squad_Rus_53K_45MM:
	case ESquadSubtype::Squad_Rus_BS3_100MM:
	case ESquadSubtype::Squad_Rus_Okhotnik:
	case ESquadSubtype::Squad_Rus_LargePTRS:
	case ESquadSubtype::Squad_Rus_LargeMixBasic:
	case ESquadSubtype::Squad_Rus_RedHamerPTRS:
	case ESquadSubtype::Squad_Rus_LargeMixT2:
	case ESquadSubtype::Squad_Pol_Support:
		return true;
	default:
		return false;
	}
}

// For translating training options of aircraft into a row index for the training data it is important that the enum value
// starts with Aircraft_.
UENUM(BlueprintType)
enum class EAircraftSubtype : uint8
{
	Aircarft_None UMETA(DisplayName = "No Aircraft Type"),
	Aircraft_Bf109 UMETA(DisplayName = "Aircraft Bf 109"),
	Aircraft_Ju87 UMETA(DisplayName = "Aircraft Ju 87"),
	Aircraft_Me410 UMETA(DisplayName = "Aircraft Me 410"),
	Aircraft_Ju390B UMETA(DisplayName = "Aircraft Ju 390B"),
	Aircraft_Ju390B_500Gr UMETA(DisplayName = "Aircraft Ju 390B 500Gr"),
	Aircraft_PE8 UMETA(DisplayName = "Aircraft PE-8"),
	Aircraft_PE8_4x1000 UMETA(DisplayName = "Aircraft PE-8 4x1000"),
	Aircraft_PE8_1x3000 UMETA(DisplayName = "Aircraft PE-8 1x3000"),
	Aircraft_PE2 UMETA(DisplayName = "Aircraft PE-2"),
	Aircraft_Horten229 UMETA(DisplayName = "Aircraft Horten 229"),
	Aircraft_Sturmovic UMETA(DisplayName = "Aircraft Sturmovic"),
	Aircraft_Yak UMETA(DisplayName = "Aircraft Yak"),
	// Soviet airstrike aircraft (owner picks 2026-12-12; Aircraft_Yak above is the Yak-3 "Yastreb" fighter).
	// MiG-21 "Molniya": delta interceptor, twin-barrel GSh-23 cannon + two heavy rockets.
	Aircraft_MiG21 UMETA(DisplayName = "Aircraft MiG-21"),
	// Su-2 "Ivanov": light bomber, four wing ShKAS machine guns + four bombs.
	Aircraft_Su2 UMETA(DisplayName = "Aircraft Su-2"),
	// Su-2 "Ivanov" attack variant: two underwing NS-37 anti-tank cannon pods instead of the bombs.
	Aircraft_Su2Attack UMETA(DisplayName = "Aircraft Su-2 Attack"),
	// Flying crane of the Purple Death.
	Aircraft_PD_Carrier UMETA(DisplayName = "Aircraft Purple Death Carrier"),
};


static FString Global_GetUnitTypeString(const EAllUnitType UnitType)
{
	switch (UnitType)
	{
	case EAllUnitType::UNType_None:
		return FString("No Button Display");
	case EAllUnitType::UNType_Squad:
		return FString("Infantry");
	case EAllUnitType::UNType_Harvester:
		return FString("Harvester");
	case EAllUnitType::UNType_Tank:
		return FString("Tank");
	case EAllUnitType::UNType_Nomadic:
		return FString("Nomadic");
	case EAllUnitType::UNType_BuildingExpansion:
		return FString("Building Expansion");
	case EAllUnitType::UNType_Aircraft:
		return FString("Aircraft");
	case EAllUnitType::UNType_StandaloneTurret:
		return FString("Standalone Turret");
	case EAllUnitType::UNType_GarrisonBuilding:
		return FString("Garrison Building");
	default:
		return FString("Unknown Unit Type");
	}
}

static FString Global_GetNomadicDisplayName(const ENomadicSubtype NomadicSubType)
{
	switch (NomadicSubType)
	{
	case ENomadicSubtype::Nomadic_None:
		return "None";
	case ENomadicSubtype::Nomadic_RusHq:
		return "HQ";
	case ENomadicSubtype::Nomadic_GerHq:
		return "HQ";
	case ENomadicSubtype::Nomadic_GerRefinery:
		return "Refinery";
	case ENomadicSubtype::Nomadic_GerMetalVault:
		return "Metal Vault";
	case ENomadicSubtype::Nomadic_GerGammaFacility:
		return "GammaFacility";
	case ENomadicSubtype::Nomadic_GerLightSteelForge:
		return "Light Forge";
	case ENomadicSubtype::Nomadic_GerMedTankFactory:
		return "Medium Tank Factory";
	case ENomadicSubtype::Nomadic_GerCommunicationCenter:
		return "Communication Center";
	case ENomadicSubtype::Nomadic_GerBarracks:
		return "Barracks";
	case ENomadicSubtype::Nomadic_GerMechanizedDepot:
		return "Mechanized Depot";
	case ENomadicSubtype::Nomadic_GerArmory:
		return "Armory";
	case ENomadicSubtype::Nomadic_GerTrainingCentre:
		return "Training Centre";
	case ENomadicSubtype::Nomadic_GerAirbase:
		return "Airbase";
	case ENomadicSubtype::Nomadic_GerExperimentalUnitsFactory:
		return "Experimental Units Factory";
		break;
	}
	return "None";
}

static FString Global_GetSquadDisplayName(const ESquadSubtype SquadSubType)
{
	switch (SquadSubType)
	{
	case ESquadSubtype::Squad_None:
		return "None";
		break;
	case ESquadSubtype::Squad_Ger_Scavengers:
		return "Scavengers";
		break;
	case ESquadSubtype::Squad_Ger_JagerTruppKar98k:
		return "Jager";
		break;
	case ESquadSubtype::Squad_Ger_Gebirgsjagerin:
		return "Gebirgsjägerin";
	case ESquadSubtype::Squad_Ger_SteelFistAssaultSquad:
		return "Steel Fist";
		break;
	case ESquadSubtype::Squad_Ger_LMGSquad:
		return "LMG Squad";
		break;
	case ESquadSubtype::Squad_Ger_Vultures:
		return "Vultures";
		break;
	case ESquadSubtype::Squad_Rus_Mosin:
		return "Mosin Squad";
	case ESquadSubtype::Squad_Rus_ArmoredMosin:
		return "Armored Mosin Squad";
	case ESquadSubtype::Squad_Rus_Dyakonov:
		return "Dyakonov Squad";
	case ESquadSubtype::Squad_Rus_KorovinAssault:
		return "Korovin Assault Squad";
	case ESquadSubtype::Squad_Rus_ROKS3_PPSH:
		return "ROKS-3 PPSh Squad";
	case ESquadSubtype::Squad_Ger_IronStorm:
		return "Iron Storm Squad";
	case ESquadSubtype::Squad_Ger_RailTroopers:
		return "Rail Troopers";
	case ESquadSubtype::Squad_Ger_EliteScavengers:
		return "Elite Scavengers";
	case ESquadSubtype::Squad_Ger_Burrowers:
		return "Burrowers";
	case ESquadSubtype::Squad_Ger_TankCrew:
	case ESquadSubtype::Squad_Rus_TankCrew:
		return "Tank Crew";
	case ESquadSubtype::Squad_Pol_Rifles:
		return "Polish Rifles";
	case ESquadSubtype::Squad_Pol_Support:
		return "Polish Support";
	case ESquadSubtype::Squad_PD_Crawlers:
		return "Crawlers";
	case ESquadSubtype::Squad_PD_HuskSquad:
		return "Husk Squad";
	case ESquadSubtype::Squad_Ger_RedSpine:
		return "Red Spine Walkers";
	case ESquadSubtype::Squad_Ger_FelsKrieger:
		return "Fels Krieger Walkers";
	case ESquadSubtype::Squad_Rus_RedHammer:
		return "RedHammer Squad";
	case ESquadSubtype::Squad_Rus_RedHamerPTRS:
		return "RedHamerPTRS Squad";
	case ESquadSubtype::Squad_Rus_LargeMixT2:
		return "Large Mix T2 Squad";
	case ESquadSubtype::Squad_Ger_Medic:
		return "Medic";
	case ESquadSubtype::Squad_Rus_Medic:
		return "Soviet Medic";
	case ESquadSubtype::Squad_Rus_ToxicGuard:
		return "Toxic Guard Squad";
	case ESquadSubtype::Squad_Rus_GhostsOfStalingrad:
		return "Ghost of Stalingrad";
	case ESquadSubtype::Squad_Rus_Tucha12T:
		return "Tucha 12T Squad";
	case ESquadSubtype::Squad_Rus_HazmatEngineers:
		return "Hazmat Engineers";
	case ESquadSubtype::Squad_Rus_HazmatBazooka:
		return "Hazmat Bazooka";
	case ESquadSubtype::Squad_Rus_Okhotnik:
		return "Okhotnik Squad";
	case ESquadSubtype::Squad_Rus_LargePTRS:
		return "Large PTRS Squad";
	case ESquadSubtype::Squad_Rus_LargeMixBasic:
		return "Large Mix Basic Squad";
	case ESquadSubtype::Squad_Rus_Kvarc77:
		return "Kvarc 77 Squad";
	case ESquadSubtype::Squad_Ger_SniperTeam:
		return "Sniper Team";
	case ESquadSubtype::Squad_Ger_FeuerSturm:
		return "Feuer Sturm Squad";
	case ESquadSubtype::Squad_Ger_SturmPionieren:
		return "Sturm Pionieren";
	case ESquadSubtype::Squad_Ger_PanzerGrenadiere:
		return "Panzer Grenadiers";
	case ESquadSubtype::Squad_Ger_SturmKommandos:
		return "Sturm Kommandos";
	case ESquadSubtype::Squad_Ger_LightBringers:
		return "Light Bringers";
	case ESquadSubtype::Squad_Rus_CortexOfficer:
		return "Cortex Officer";
	case ESquadSubtype::Squad_Ger_PaK38:
		return "PaK 38";
	case ESquadSubtype::Squad_Ger_PaK40:
		return "PaK 40";
	case ESquadSubtype::Squad_Rus_Zis_57MM:
		return "ZiS-57";
	case ESquadSubtype::Squad_Rus_Zis_76MM:
		return "ZiS-76";
	case ESquadSubtype::Squad_Rus_53K_45MM:
		return "53-K 45mm";
	case ESquadSubtype::Squad_Rus_BS3_100MM:
		return "BS-3 100mm";
	case ESquadSubtype::Squad_Ger_37mmFlak:
		return "Flak 37mm";
	case ESquadSubtype::Squad_Ger_88mmFlak:
		return "Flak 88mm";
	case ESquadSubtype::Squad_Rus_Bofors:
		return "Bofors";
	case ESquadSubtype::Squad_Rus_KS30_130MM:
		return "KS-30";
	case ESquadSubtype::Squad_Ger_GrW42_80mm:
		return "GrW42";
	case ESquadSubtype::Squad_Rus_80mm_Mortar:
		return "80mm Mortar";
	case ESquadSubtype::Squad_Rus_120mm_Mortar:
		return "120mm Mortar";
	case ESquadSubtype::Squad_Ger_LefH18:
		return "leFH 18";
	case ESquadSubtype::Squad_Ger_210MM_Morser:
		return "210MM Morser";
	case ESquadSubtype::Squad_Ger_SFH18_150mm:
		return "sFH 18";
	case ESquadSubtype::Squad_Ger_Nebelwerfer:
		return "Nebelwerfer";
	case ESquadSubtype::Squad_Rus_M1938_122mm:
		return "M1938 122mm";
	case ESquadSubtype::Squad_Rus_B4_203mm:
		return "B-4 203mm";
	case ESquadSubtype::Squad_Rus_ML20_152mm:
		return "ML-20 152mm";
	case ESquadSubtype::Squad_Rus_Maxim:
		return "Maxim Team";
	case ESquadSubtype::Squad_Rus_DShK:
		return "DShK Team";
	default: ;
	}
	return "Unkown squad";
}

static FString Global_GetTankDisplayName(ETankSubtype TankSubtype)
{
	if (TankSubtype == ETankSubtype::Tank_Sdkfz251_Mortar || TankSubtype == ETankSubtype::Tank_Sdkfz251_Transport)
	{
		return "sdkfz-251";
	}
	if (TankSubtype == ETankSubtype::Tank_PzIII_J_Commander || TankSubtype == ETankSubtype::Tank_PzIV_F1_Commander)
	{
		return "commander";
	}

	if (TankSubtype == ETankSubtype::Tank_PD_Ram)
	{
		return "Ram";
	}
	if (TankSubtype == ETankSubtype::Tank_PD_QuillWalker)
	{
		return "Quill Walker";
	}
	if (TankSubtype == ETankSubtype::Tank_PD_Latcher)
	{
		return "Latcher";
	}
	if (TankSubtype == ETankSubtype::Tank_PD_Burster)
	{
		return "Burster";
	}
	if (TankSubtype == ETankSubtype::Tank_PD_MortarBloom)
	{
		return "Mortar Bloom";
	}
	if (TankSubtype == ETankSubtype::Tank_PD_HuskTank)
	{
		return "Husk Tank";
	}
	if (TankSubtype == ETankSubtype::Tank_PD_Burrower)
	{
		return "Burrower";
	}
	if (TankSubtype == ETankSubtype::Tank_PD_Reclaimer)
	{
		return "Reclaimer";
	}
	if (TankSubtype == ETankSubtype::Tank_PD_Lasher)
	{
		return "Lasher";
	}
	if (TankSubtype == ETankSubtype::Tank_PD_RootRunner)
	{
		return "Root Runner";
	}
	if (TankSubtype == ETankSubtype::Tank_PD_Carrier)
	{
		return "Carrier";
	}
	if (TankSubtype == ETankSubtype::Tank_PD_PurpleSwarm)
	{
		return "Purple Swarm";
	}
	if (TankSubtype == ETankSubtype::Tank_PD_RustSwarm)
	{
		return "Rust Swarm";
	}
	if (TankSubtype == ETankSubtype::Tank_PD_SporeFog)
	{
		return "Spore Fog";
	}

	// Use StaticEnum to retrieve the UEnum* for ETankSubtype
	static UEnum* EnumPtr = StaticEnum<ETankSubtype>();

	if (not EnumPtr)
	{
		UE_LOG(LogTemp, Warning, TEXT("ETankSubtype enum not found!"));
		return FString("Unknown");
	}

	// Retrieve the enum name as a string (e.g., "ETankSubtype::Tank_Sdkfz251")
	FString EnumName = EnumPtr->GetNameStringByValue(static_cast<int64>(TankSubtype));

	// Define the prefix to remove (e.g., "ETankSubtype::Tank_")
	FString FullPrefix = FString::Printf(TEXT("%s::Tank_"), *EnumPtr->GetName());

	// Check if EnumName starts with the full prefix
	if (EnumName.StartsWith(FullPrefix))
	{
		EnumName.RemoveAt(0, FullPrefix.Len());
	}
	else
	{
		// Fallback: Attempt to remove only "Tank_" if the full prefix isn't found
		FString PartialPrefix = TEXT("Tank_");
		if (EnumName.StartsWith(PartialPrefix))
		{
			EnumName.RemoveAt(0, PartialPrefix.Len());
		}
	}

	return EnumName;
}

static FString Global_GetAircraftDisplayName(const EAircraftSubtype AircraftType)
{
	// Retrieve the UEnum for EAircraftType
	static UEnum* EnumPtr = StaticEnum<EAircraftSubtype>();
	if (!EnumPtr)
	{
		UE_LOG(LogTemp, Warning, TEXT("EAircraftType enum not found!"));
		return FString("Unknown");
	}

	// Special-case the "None" entry if desired
	if (AircraftType == EAircraftSubtype::Aircarft_None)
	{
		return FString("None");
	}

	// Get the raw enum entry name (e.g. "Aircraft_Bf109")
	FString EnumName = EnumPtr->GetNameStringByValue(static_cast<int64>(AircraftType));

	// Remove the full class-qualified prefix if present ("EAircraftType::Aircraft_")
	FString FullPrefix = FString::Printf(TEXT("%s::Aircraft_"), *EnumPtr->GetName());
	if (EnumName.StartsWith(FullPrefix))
	{
		EnumName.RemoveAt(0, FullPrefix.Len());
	}
	else if (EnumName.StartsWith(TEXT("Aircraft_")))
	{
		// Fallback: strip just "Aircraft_"
		EnumName.RemoveAt(0, FString(TEXT("Aircraft_")).Len());
	}

	return EnumName;
}
