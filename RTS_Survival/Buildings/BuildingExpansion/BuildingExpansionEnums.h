#pragma once

#include "CoreMinimal.h"
#include "BXPConstructionRules/BXPConstructionRules.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "BuildingExpansionEnums.generated.h"

class RTS_SURVIVAL_API ABuildingExpansion;
// Defines what kind of expansion is added to the building.
UENUM(BlueprintType)
enum class EBuildingExpansionType : uint8
{
	BXT_Invalid UMETA(DisplayName = "Invalid Type Expansion"),

	// For not initialized or invalid type expansions.
	//
	// Ger HQ Expansions.
	//
	BTX_GerHQRadar UMETA(DisplayName = "Ger HQ Radar Expansion"),
	BTX_GerHQPlatform UMETA(DisplayName = "Ger HQ Platform Expansion"),
	BTX_GerHQHarvester UMETA(DisplayName = "Ger HQ Harvester Expansion"),
	BTX_GerHQRepairBay UMETA(DisplayName = "Ger HQ Repair Bay Expansion"),
	BTX_GerHQTower UMETA(DisplayName = "Ger HQ Tower Expansion"),

	// Refinery Expansions.
	//
	BTX_RefConverter UMETA(DisplayName = "Refinery Converter Expansion"),

	// Barracks expansions.
	BTX_GerBarracksRadixReactor UMETA(DisplayName = "Ger Barracks Radixite Reactor Expansion"),
	BTX_GerBarrackFuelCell UMETA(DisplayName = "Ger Barracks Fuel Cell Expansion"),

	// Ger Light Tank Factory / Forge Expansions
	//
	BTX_GerLFactoryRadixiteReactor UMETA(DisplayName = "Ger Light Factory Radixite Reactor Expansion"),
	BTX_GerLFactoryFuelStorage UMETA(DisplayName = "Ger Light Factory Fuel Storage Expansion"),
	//
	// DEFENSIVE
	//
	BXT_GerFLakBunker UMETA(DisplayName = "Ger Flak Bunker Expansion"),
	BXT_88mmFlak UMETA(DisplayName = "88mm Flak Expansion"),
	BTX_20mmFlak UMETA(DisplayName = "20mm Flak Expansion"),
	BXT_QuadFlak UMETA(DisplayName = "Quad Flak Expansion"),
	BTX_37mmFlak UMETA(DisplayName = "37mm Flak Expansion"),
	BTX_Pak38 UMETA(DisplayName = "Pak 38 Expansion"),
	BTX_LeFH_150mm UMETA(DisplayName = "LeFH 150mm Expansion"),

	// Capture Bunkers
	BTX_Ger37MMCaptureBunker UMETA(DisplayName = "Ger 37MM Capture Bunker"),
	BTX_GerTurretCaptureBunker UMETA(DisplayName = "Ger Turret Capture Bunker"),


	// Rus Bunkers.
	BTX_Bunker05_WithTurrets UMETA(DisplayName = "Bunker 05 With Turret"),
	BTX_Bunker05 UMETA(DisplayName = "Bunker 05"),
	BTX_Bunker02_ZIS UMETA(DisplayName = "Bunker 02 ZIS"),
	BTX_Bunker02_204MM UMETA(DisplayName = "Bunker 02 204MM"),
	BTX_RusBunkerMG UMETA(DisplayName = "Rus Bunker MG"),
	BTX_RusBoforsPosition UMETA(DisplayName = "Rus Bofors Position"),
	BTX_RusGuardTower UMETA(DisplayName = "Rus Guard Tower"),
	BTX_RusLongCamoBunker UMETA(DisplayName = "Rus Long Camo Bunker"),
	BTX_RusDomeBunker UMETA(DisplayName = "Rus Dome Bunker"),
	BTX_RusWall,
	BTX_RusGate,

	// Rus Buildings.
	BTX_RusBarracks UMETA(DisplayName = "Rus Barracks"),
	BTX_RusFactory UMETA(DisplayName = "Rus Factory"),
	BTX_GerMarderStugFactory UMETA(DisplayName = "Ger Marder Stug Factory"),
	BTX_RusAmmoStorage UMETA(DisplayName = "Rus Ammo Storage"),
	BTX_RusResearchCenter UMETA(DisplayName = "Rus Research Center"),
	BTX_RusPlatformFactory UMETA(DisplayName = "Rus Platform Factory"),
	BTX_RusCoolingTowers UMETA(DisplayName = "Rus Cooling Towers"),

	BTX_RusFuelStorage1 UMETA(DisplayName = "Rus Fuel Storage 1"),
	BTX_RusFuelStorage2 UMETA(DisplayName = "Rus Fuel Storage 2"),
	BTX_Rus_SuppliesStorage UMETA(DisplayName = "Rus Supplies Storage"),


	//
	// ENERGY
	//
	BXT_SolarSmall UMETA(DisplayName = "Small Solar Panel Expansion"),
	BXT_SolarLarge UMETA(DisplayName = "Radixite Solar Trailer Expansion"),

	BTX_RusIndustrialRefinery UMETA(DisplayName = "Rus Industrial Refinery"),

	// Appended to preserve the serialized values of existing BXP types.
	BTX_RusAquirfierVertical UMETA(DisplayName = "Rus Aquirfier Vertical"),
	BTX_RusAquirfier UMETA(DisplayName = "Rus Aquirfier"),
	BTX_RusWarehouse UMETA(DisplayName = "Rus Warehouse"),
	BTX_RusChemicalPlant UMETA(DisplayName = "Rus Chemical Plant"),
	BTX_RusAntenna UMETA(DisplayName = "Rus Antenna"),
	BTX_RusMegaBunker UMETA(DisplayName = "Rus Mega Bunker"),
	// Turntable gun pit with a B-4 203mm howitzer that its crew reloads with the crane.
	BTX_RusB4HowitzerPit UMETA(DisplayName = "Rus B-4 Howitzer Pit"),
	// The same pit built by the (German) player from the HQ: a captured B-4 worked by its captured crew.
	BTX_GerCapturedB4Pit UMETA(DisplayName = "Ger Captured B-4 Pit"),
	// Dug-in Soviet tank turret on a concrete pillbox in a trench line (RedLine); one type for every turret.
	BTX_RusTurretPillbox UMETA(DisplayName = "Rus Turret Pillbox"),
	// German gun pits: a low sandbag ring the Pak fires over, and a higher one shared by the two howitzers; each
	// gun turns a full circle with its crew, who hand the rounds to the loader.
	BTX_GerPak40Pit UMETA(DisplayName = "Ger Pak 40 Pit"),
	BTX_GerLeFH18Pit UMETA(DisplayName = "Ger leFH 18 Pit"),
	BTX_GerSFH18Pit UMETA(DisplayName = "Ger sFH 18 Pit"),
	// Small Soviet sandbag pit with a DShK on its tripod and a two-man crew.
	BTX_RusDShKPit UMETA(DisplayName = "Rus DShK Pit"),
	// Soviet 45mm 53-K anti-tank gun in a low ring of sandbags, several bags thick.
	BTX_Rus53KPit UMETA(DisplayName = "Rus 53-K Pit"),
	// The B-4 pit with an ML-20 152mm gun-howitzer on the turntable, loaded with the same crane drill.
	BTX_RusML20Pit UMETA(DisplayName = "Rus ML-20 Pit"),
	// Soviet 100mm BS-3 field gun in a square sandbag pit with an entrance at the rear.
	BTX_RusBS3Pit UMETA(DisplayName = "Rus BS-3 Pit"),
	// German 3.7 cm Flak 37 in a sandbag pit; a man hands the clips to the loader, the gun turns a full circle.
	BTX_GerFlak37Pit UMETA(DisplayName = "Ger Flak 37 Pit"),
	// Small Soviet sandbag pit with a 125mm Ampulomet on its tripod: a gunner and a loader who feeds the ampoules.
	BTX_RusAmpulometPit UMETA(DisplayName = "Rus Ampulomet Pit"),
	// Small square sandbag pit for the 53-K whose gun only traverses 45 degrees either way: it covers one sector.
	BTX_Rus53KSectorPit UMETA(DisplayName = "Rus 53-K Sector Pit"),
	// Small German field defenses: a Raketenwerfer 43 "Puppchen" in a small bag ring, and a Panzerschreck team in a
	// foxhole; each a gunner and a loader who carries the rocket in.
	BTX_GerPuppchenPit UMETA(DisplayName = "Ger Puppchen Pit"),
	BTX_GerPanzerschreckPit UMETA(DisplayName = "Ger Panzerschreck Foxhole"),
	// Breakthrough doctrine: a concrete pillbox whose sandbagged roof is the pit of a Pak 40 refitted with rails.
	BTX_GerRailPakBunker UMETA(DisplayName = "Ger Rail Pak Bunker"),
	// German 8.8 cm Flak dug in behind high square bag walls with stepped corners: an ammo runner brings the rounds
	// from a niche in the wall to a ring of ready crates, where the shell handler takes them for the loader.
	BTX_GerFlak88Pit UMETA(DisplayName = "Ger Flak 88 Emplacement"),
	// German 8 cm mortar and its two-man crew in a square sandbag field emplacement.
	BTX_GerMortarPit UMETA(DisplayName = "Ger Mortar Pit"),
	// Soviet 120mm mortar and its two-man crew in a square pit built from Soviet sandbags.
	BTX_Rus120MortarPit UMETA(DisplayName = "Rus 120mm Mortar Pit"),
	// MG tower (since 2026-12-15; was the twin MG 42 pit, whose assets remain for the capturable pit): a leaning pylon
	// with an 8 m deck where one scavenger fires a triple MG 42 over buildings. Kept as this type so saves, tech and
	// the build menu need no changes.
	BTX_GerTwinMG42Pit UMETA(DisplayName = "Ger MG Tower"),
	// Soviet vehicle assembly yard: a large platform where four cranes relay parts onto the vehicle being trained,
	// with a 53-K in a concrete-roofed casemate on its front corner.
	BTX_RusAssemblyYard UMETA(DisplayName = "Rus Assembly Yard"),
	// German field trench the player drags out from the HQ; priced and dug piece by piece (ARTSFieldTrench).
	BTX_GerFieldTrench UMETA(DisplayName = "Ger Field Trench"),
	// Communication Center: an artillery observation bunker with a stereo rangefinder that clicks onto either
	// sandbag-wing end (BXP_WingEndA / BXP_WingEndB sockets).
	BTX_GerCommObservationPost UMETA(DisplayName = "Ger Comm Observation Post"),
	// Communication Center: a raised MG42 nest on top of each sandbag-wing end, each with a scavenger gunner and a
	// loader who walks the deck to his ammo crate (the twin MG42 pit's turrets and crew).
	BTX_GerCommMG42Nests UMETA(DisplayName = "Ger Comm MG42 Nests"),
	// Strike Division refinery: three stepped distillation columns in the back sandbag rim feeding a bank of green
	// glass receivers; built at the building origin and adds radixite storage to the refinery's drop off.
	BTX_RefKaskade UMETA(DisplayName = "Refinery Kaskade Distillation"),
	// Strike Division refinery: a steel flak stand on four laced legs over the radixite storage tanks, reached by a
	// spiral stair; a 3.7 cm Flak 37 with a gunner and a loader behind a double bag ring; built at the building origin.
	BTX_RefFlakStand UMETA(DisplayName = "Refinery Flak Stand"),
	// Strike Division light forge: a laced steel portal over the front arch and a roof rib carrying a round deck with
	// a Panzerschreck team behind a camo-plate parapet; built at the building origin.
	BTX_GerForgeSchreckFrame UMETA(DisplayName = "Ger Forge Schreck Frame"),
	// Strike Division metal vault: a firebrick cupola inside the vault's sleeved scaffold tower, charged by a skip up
	// its back face; converts metal into vehicle parts; built at the building origin.
	BTX_GerMetalVaultSmelter UMETA(DisplayName = "Ger Metal Vault Smelter"),
	// Communication Center: a requisition cabin hung from steel outriggers on the tower head, clad like the tower;
	// built at the building origin. While it stands, its owner's field defenses cost less (FBxpData::FieldDefenseCostMlt).
	BTX_GerCommRequisitionOffice UMETA(DisplayName = "Ger Comm Requisition Office"),
	// Communication Center: a cipher cabin in the tower's style, hung from two portal frames over the inner yard's camo
	// net; built at the building origin. While it stands, its owner's commander abilities recharge faster
	// (FBxpData::GlobalAbilityCooldownMlt).
	BTX_GerCommCipherRoom UMETA(DisplayName = "Ger Comm Cipher Room"),
	// Strike Division mechanized depot: a Kfz. 17 radio van parked under a camo net beside the fold-out container,
	// with a 12 m lattice aerial tower on the container's top crate; built at the building origin. Gives the depot a
	// far larger vision radius than any other expansion (FBxpData::VisionRadius).
	BTX_GerMechDepotRadioVan UMETA(DisplayName = "Ger Mech Depot Radio Van"),
	// Strike Division mechanized depot: a lean-to rocket shop along the container where a 251 is fitted with
	// Wurfrahmen 40 racks; built at the building origin. While it stands, its owner's Panzerwerfers reload faster
	// (FBxpData::PanzerwerferReloadMlt).
	BTX_GerMechDepotWurfrahmenShop UMETA(DisplayName = "Ger Mech Depot Wurfrahmen Shop"),
	// Strike Division barracks: a timber sniper loft with a ghillie canvas and sandbag parapet; a Kar98k sniper on its
	// deck covers the front half circle (the loft's net poles block the back); built at the building origin.
	BTX_GerBarracksSniperLoft UMETA(DisplayName = "Ger Barracks Sniper Loft"),
	BTX_RusTripleCrownBunker UMETA(DisplayName = "Rus Triple Crown Ice Cannon Bunker"),
	// HQ socket expansion: the Panzer V III laser turret on a camo-painted HQ platform with radixite coil stacks.
	BTX_GerHQLaser UMETA(DisplayName = "Ger HQ Laser Platform Expansion"),
	// Breakthrough doctrine concrete bunkers, field defenses of the HQ beside the rail Pak bunker: an 8.8 cm Flak in a
	// concrete Flakstand, a Flakvierling in an open concrete emplacement and a Pz 38(t) turret on a concrete pillbox.
	BTX_GerFlak88Bunker UMETA(DisplayName = "Ger Flak 88 Bunker"),
	BTX_GerFlakvierlingBunker UMETA(DisplayName = "Ger Flakvierling Bunker"),
	BTX_GerPZ38TBunker UMETA(DisplayName = "Ger Pz 38(t) Turret Bunker"),
	// German barbed wire line the player drags out from the HQ; priced and strung piece by piece
	// (ARTSBarbedWireLine), every piece its own scavenger barbed wire.
	BTX_GerBarbedWireLine UMETA(DisplayName = "Ger Barbed Wire Line"),
	// Strike Division medium tank factory: a lean-to Schuerzen loft on the hall roof and a luffing pillar davit that
	// carries skirt plates from a crate in the roof well to a hood over the training bay (looping VAT); built at the
	// building origin. Tanks trained at that factory while it stands come out with add-on skirt armour
	// (USchuerzenRackBonusSubsystem, FBxpData::bTrainedTanksGetSchuerzen).
	BTX_GerMedFactorySchuerzenRack UMETA(DisplayName = "Ger Med Factory Schuerzen Rack"),
	// Strike Division experimental units factory: a raised concrete casemate on four piers over the end of the left
	// trench wall carrying a Panther D turret (Ger_Turret_PantherD); a pillar crane on the trench wall's crest swings
	// ammunition crates from a ground bunker into a box at the casemate's corner (looping VAT); built at the building
	// origin.
	BTX_GerExperimentalPantherturm UMETA(DisplayName = "Ger Experimental Pantherturm"),
	// Soviet AI base building: a Shukhov hyperboloid air control tower (KDP) with a turning radar on the cab roof
	// (Rus_Building_AirControlTower); placed by maps / the enemy AI, not built by the player. Long vision (radar).
	BTX_RusAirControlTower UMETA(DisplayName = "Rus Air Control Tower"),
	// Strike Division supply crane (concept S5c Umschlag): a grab crane on a parked Sd.Kfz. 9 in a cross-shaped
	// sandbag yard with metal barrel stores in three arms. Built like a field defense from the HQ's Economy tab
	// once the player has a Gamma Facility.
	BTX_GerSupplyCrane UMETA(DisplayName = "Ger Supply Crane"),
	// German row of Czech hedgehogs the player drags out from the HQ's Barriers tab, beside the barbed wire; priced and
	// set one by one (ARTSHedgehogLine), every hedgehog the squads' own: heavy tanks crush it, it stops light and medium.
	BTX_GerHedgehogLine UMETA(DisplayName = "Ger Hedgehog Line"),
	// Soviet AI construction crane: the existing Soviet grab crane on its camo concrete pedestal. The skirmish AI builds
	// it like its other base buildings; while one stands, the AI runs a second construction queue for defenses, and
	// the crane works (UBxpAnimatedCraneComponent) while that queue builds.
	BTX_RusConstructionCrane UMETA(DisplayName = "Rus Construction Crane"),
	// Trench positions (ARTSTrenchModification): not expansions but fittings set onto one built piece of a runtime
	// field trench, one per piece, from the HQ's Barriers tab; the soldier in the trench spot behind one works it.
	// See TrenchModificationTypes.h for what each is made of.
	// MG 42 on a post: anti-infantry.
	BTX_GerTrenchMG42 UMETA(DisplayName = "Ger Trench MG 42"),
	// Panzerschreck on its stand: short-range anti-tank.
	BTX_GerTrenchPanzerschreck UMETA(DisplayName = "Ger Trench Panzerschreck"),
	// 8 cm Granatwerfer 34 on the trench floor: indirect high explosive.
	BTX_GerTrenchMortar UMETA(DisplayName = "Ger Trench Mortar"),
	// Scissor scope on a post: unarmed, the soldier at it sees far.
	BTX_GerTrenchObservation UMETA(DisplayName = "Ger Trench Observation Post"),
	// Soviet DShK on a post; only the enemy AI sets it, into its own trenches.
	BTX_RusTrenchDShK UMETA(DisplayName = "Rus Trench DShK"),
	// Soviet AI Cold Mortar on a rail carriage: gun car and cryo tank car on a short length of track. The skirmish AI
	// builds one in its base; while it stands, USkirmishColdMortarComponent fires freeze strikes from it at the
	// enemy's structures, defenses first. Last in the list so no saved value moves.
	BTX_RusColdMortar UMETA(DisplayName = "Rus Cold Mortar"),
	// Soviet AI air drop field: the air control tower with a 21 m landing pad beside it (Rus_Bxp_AirDropField).
	// The skirmish AI builds one in its base; while it stands, UAirDropFieldComponent brings a single transport every
	// so often that drops paratroopers or lowers one vehicle on chains onto the pad (DA_SkirmishAirDropField).
	// Last in the list so no saved value moves.
	BTX_RusAirDropField UMETA(DisplayName = "Rus Air Drop Field"),
	BTX_GerRepairPost UMETA(DisplayName = "Scavenger Repair Post"),
	BTX_RusRepairPost UMETA(DisplayName = "Soviet Repair Post"),
	// Soviet AI wall gun platform: a concrete deck on one wall straight with a 53-K, a 120 mm mortar and DShKs, and a
	// reinforced ladder down (Rus_BXP_WallPlatform_A..E, five designs). USkirmishWallComponent raises one on a
	// standing straight and attaches it there. Last in the list so no saved value moves.
	BTX_RusWallPlatform UMETA(DisplayName = "Rus Wall Gun Platform"),
	// Soviet AI fuel depot: the long camo bunker with a fuel crane and its barrel stack beside it (Rus_BXP_FuelDepot).
	// The skirmish AI builds one in its base; once it stands, UFuelDeliveryDepotComponent brings fuel trucks from the
	// map edge behind the base and the crane's unloads give the AI training points. Last in the list so no saved value
	// moves.
	BTX_RusFuelDepot UMETA(DisplayName = "Rus Fuel Depot"),
	// Menu entries of the Shield rail base; never spawned as a building (ShieldRailDepot).
	BTX_RusRailPlate UMETA(DisplayName = "Rus Rail Plate"),
	BTX_RusRailTrack UMETA(DisplayName = "Rus Rail Track"),
	BTX_RusRailGunCar50MM UMETA(DisplayName = "Rus Rail Gun Car 50 mm"),
	BTX_RusRailGunCarAuto UMETA(DisplayName = "Rus Rail Gun Car Auto Cannon"),
	BTX_RusRailGunCar100MM UMETA(DisplayName = "Rus Rail Gun Car 100 mm"),
	// Strike Division Gamma Facility: a small Wespe (its open crew box and a shortened Radixite howitzer) on a turntable
	// on a steel bridge over the truck's cab; built at the building origin and only turns 60 degrees to either side of
	// the building's front. Last in the list so no saved value moves.
	BTX_GerGammaRadixiteCannon UMETA(DisplayName = "Ger Gamma Radixite Cannon"),
	// Two more menu entries of the Shield rail base; never spawned as a building. Last in the list so no saved value moves.
	BTX_RusRailPassingBay UMETA(DisplayName = "Rus Rail Passing Bay"),
	BTX_RusRailSiding UMETA(DisplayName = "Rus Rail Siding"),
	// Heavy guns of the Shield rail base that reload from their own ammunition car. Last in the list so no saved value moves.
	BTX_RusRailTurret180 UMETA(DisplayName = "Rus 180 mm Rail Turret"),
	BTX_RusRailB4Mound UMETA(DisplayName = "Rus B-4 Rail Howitzer"),
	BTX_RusRailKatyusha UMETA(DisplayName = "Rus Katyusha Turret"),
	BTX_RusRailBarrelThrower UMETA(DisplayName = "Rus Fire Barrel Thrower"),
	// Brings harvester loads home over the rails. The cart is a menu entry and never spawned as a building; the yard is one.
	// Last in the list so no saved value moves.
	BTX_RusRailDropCart UMETA(DisplayName = "Rus Rail Drop-off Cart"),
	BTX_RusRailCraneYard UMETA(DisplayName = "Rus Rail Crane Yard"),
	// Fills shell carts for the guns of the rail base. The cart is a menu entry and never spawned as a building.
	BTX_RusRailMagazine = 125 UMETA(DisplayName = "Rus Rail Sunken Magazine"),
	BTX_RusRailShellCart = 126 UMETA(DisplayName = "Rus Rail Shell Cart"),
	// The home of the armoured train; the wagons and the order are menu entries and never spawned as buildings. The numbers
	// are fixed, so that entries of others can go before them.
	BTX_RusRailRoundhouse = 130 UMETA(DisplayName = "Rus Rail Roundhouse"),
	BTX_RusRailWagonMotor = 131 UMETA(DisplayName = "Rus Rail Motor Wagon"),
	BTX_RusRailWagonRocket = 132 UMETA(DisplayName = "Rus Rail Rocket Wagon"),
	BTX_RusRailWagonFlak = 133 UMETA(DisplayName = "Rus Rail Flak Wagon"),
	BTX_RusRailWagonTroop = 134 UMETA(DisplayName = "Rus Rail Troop Wagon"),
	BTX_RusRailTrainOrder = 135 UMETA(DisplayName = "Rus Rail Train Order"),
	// The two bays on the plate of the rail HQ, see ShieldRailHQBays. The numbers are fixed.
	BTX_RusRailRepairBay = 140 UMETA(DisplayName = "Rus Rail Repair Bay"),
	BTX_RusRailMedBay = 141 UMETA(DisplayName = "Rus Rail Medical Bay"),
	BTX_RusRailWheelCart = 150 UMETA(DisplayName = "Rus Rail Bucket Wheel Cart"),
	// Heavy guns and assault guns; the elite squads.
	BTX_RusRailGunWorks = 155 UMETA(DisplayName = "Rus Rail Gun Works"),
	BTX_RusRailGuardsHouse = 156 UMETA(DisplayName = "Rus Rail Guards House"),
	// The Purple Death's base, 170 to 179. The numbers are fixed.
	BTX_PD_Heart = 170 UMETA(DisplayName = "PD Living Heart"),
	BTX_PD_Nest = 171 UMETA(DisplayName = "PD Nest"),
	BTX_PD_WormWell = 174 UMETA(DisplayName = "PD Worm Well"),
	BTX_PD_GlassKiln = 175 UMETA(DisplayName = "PD Glass Kiln"),
	BTX_PD_CloudChimney = 176 UMETA(DisplayName = "PD Cloud Chimney"),
	BTX_PD_NerveKnot = 177 UMETA(DisplayName = "PD Nerve Knot"),
};

static FString Global_GetBxpTypeEnumAsString(EBuildingExpansionType BxpType)
{
	switch (BxpType)
	{
	case EBuildingExpansionType::BXT_Invalid:
		return FString("BXT_Invalid");
	case EBuildingExpansionType::BXT_88mmFlak:
		return FString("BXT_88mmFlak");
	case EBuildingExpansionType::BTX_20mmFlak:
		return FString("BTX_20mmFlak");
	case EBuildingExpansionType::BXT_QuadFlak:
		return FString("BXT_QuadFlak");
	case EBuildingExpansionType::BTX_37mmFlak:
		return FString("BTX_37mmFlak");
	case EBuildingExpansionType::BTX_RusBunkerMG:
		return FString("BTX_RusBunkerMG");
	case EBuildingExpansionType::BTX_RusGuardTower:
		return FString("BTX_RusGuardTower");
	case EBuildingExpansionType::BTX_RusBoforsPosition:
		return FString("BTX_RusBoforsPosition");
	case EBuildingExpansionType::BTX_RusBarracks:
		return FString("BTX_RusBarracks");
	case EBuildingExpansionType::BTX_RusCoolingTowers:
		return FString("BTX_RusCoolingTowers");
	case EBuildingExpansionType::BTX_RusFuelStorage1:
		return FString("BTX_RusFuelStorage1");
	case EBuildingExpansionType::BTX_RusFuelStorage2:
		return FString("BTX_RusFuelStorage2");
	case EBuildingExpansionType::BTX_Rus_SuppliesStorage:
		return FString("BTX_Rus_SuppliesStorage");
	case EBuildingExpansionType::BTX_RusPlatformFactory:
		return FString("BTX_RusPlatformFactory");
	case EBuildingExpansionType::BTX_RusAssemblyYard:
		return FString("BTX_RusAssemblyYard");
	case EBuildingExpansionType::BTX_GerFieldTrench:
		return FString("BTX_GerFieldTrench");
	case EBuildingExpansionType::BTX_GerBarbedWireLine:
		return FString("BTX_GerBarbedWireLine");
	case EBuildingExpansionType::BTX_GerHedgehogLine:
		return FString("BTX_GerHedgehogLine");
	case EBuildingExpansionType::BTX_GerSupplyCrane:
		return FString("BTX_GerSupplyCrane");
	case EBuildingExpansionType::BTX_RusConstructionCrane:
		return FString("BTX_RusConstructionCrane");
	case EBuildingExpansionType::BTX_RusColdMortar:
		return FString("BTX_RusColdMortar");
	case EBuildingExpansionType::BTX_RusAirDropField:
		return FString("BTX_RusAirDropField");
	case EBuildingExpansionType::BTX_RusWallPlatform:
		return FString("BTX_RusWallPlatform");
	case EBuildingExpansionType::BTX_RusFuelDepot:
		return FString("BTX_RusFuelDepot");
	case EBuildingExpansionType::BTX_RusRailPlate:
		return FString("BTX_RusRailPlate");
	case EBuildingExpansionType::BTX_RusRailTrack:
		return FString("BTX_RusRailTrack");
	case EBuildingExpansionType::BTX_RusRailPassingBay:
		return FString("BTX_RusRailPassingBay");
	case EBuildingExpansionType::BTX_RusRailSiding:
		return FString("BTX_RusRailSiding");
	case EBuildingExpansionType::BTX_RusRailTurret180:
		return FString("BTX_RusRailTurret180");
	case EBuildingExpansionType::BTX_RusRailB4Mound:
		return FString("BTX_RusRailB4Mound");
	case EBuildingExpansionType::BTX_RusRailKatyusha:
		return FString("BTX_RusRailKatyusha");
	case EBuildingExpansionType::BTX_RusRailBarrelThrower:
		return FString("BTX_RusRailBarrelThrower");
	case EBuildingExpansionType::BTX_RusRailDropCart:
		return FString("BTX_RusRailDropCart");
	case EBuildingExpansionType::BTX_RusRailCraneYard:
		return FString("BTX_RusRailCraneYard");
	case EBuildingExpansionType::BTX_RusRailMagazine:
		return FString("BTX_RusRailMagazine");
	case EBuildingExpansionType::BTX_RusRailShellCart:
		return FString("BTX_RusRailShellCart");
	case EBuildingExpansionType::BTX_RusRailRoundhouse:
		return FString("BTX_RusRailRoundhouse");
	case EBuildingExpansionType::BTX_RusRailWagonMotor:
		return FString("BTX_RusRailWagonMotor");
	case EBuildingExpansionType::BTX_RusRailWagonRocket:
		return FString("BTX_RusRailWagonRocket");
	case EBuildingExpansionType::BTX_RusRailWagonFlak:
		return FString("BTX_RusRailWagonFlak");
	case EBuildingExpansionType::BTX_RusRailWagonTroop:
		return FString("BTX_RusRailWagonTroop");
	case EBuildingExpansionType::BTX_RusRailTrainOrder:
		return FString("BTX_RusRailTrainOrder");
	case EBuildingExpansionType::BTX_RusRailRepairBay:
		return FString("BTX_RusRailRepairBay");
	case EBuildingExpansionType::BTX_RusRailMedBay:
		return FString("BTX_RusRailMedBay");
	case EBuildingExpansionType::BTX_RusRailWheelCart:
		return FString("BTX_RusRailWheelCart");
	case EBuildingExpansionType::BTX_RusRailGunWorks:
		return FString("BTX_RusRailGunWorks");
	case EBuildingExpansionType::BTX_RusRailGuardsHouse:
		return FString("BTX_RusRailGuardsHouse");
	case EBuildingExpansionType::BTX_RusRailGunCar50MM:
		return FString("BTX_RusRailGunCar50MM");
	case EBuildingExpansionType::BTX_RusRailGunCarAuto:
		return FString("BTX_RusRailGunCarAuto");
	case EBuildingExpansionType::BTX_RusRailGunCar100MM:
		return FString("BTX_RusRailGunCar100MM");
	case EBuildingExpansionType::BTX_GerGammaRadixiteCannon:
		return FString("BTX_GerGammaRadixiteCannon");
	case EBuildingExpansionType::BTX_GerTrenchMG42:
		return FString("BTX_GerTrenchMG42");
	case EBuildingExpansionType::BTX_GerTrenchPanzerschreck:
		return FString("BTX_GerTrenchPanzerschreck");
	case EBuildingExpansionType::BTX_GerTrenchMortar:
		return FString("BTX_GerTrenchMortar");
	case EBuildingExpansionType::BTX_GerTrenchObservation:
		return FString("BTX_GerTrenchObservation");
	case EBuildingExpansionType::BTX_RusTrenchDShK:
		return FString("BTX_RusTrenchDShK");
	case EBuildingExpansionType::BTX_RusFactory:
		return FString("BTX_RusFactory");
	case EBuildingExpansionType::BTX_GerMarderStugFactory:
		return FString("BTX_GerMarderStugFactory");
	case EBuildingExpansionType::BTX_RusResearchCenter:
		return FString("BTX_RusResearchCenter");
	case EBuildingExpansionType::BTX_RusIndustrialRefinery:
		return FString("BTX_RusIndustrialRefinery");
	case EBuildingExpansionType::BTX_RusAquirfierVertical:
		return FString("BTX_RusAquirfierVertical");
	case EBuildingExpansionType::BTX_RusAquirfier:
		return FString("BTX_RusAquirfier");
	case EBuildingExpansionType::BTX_RusWarehouse:
		return FString("BTX_RusWarehouse");
	case EBuildingExpansionType::BTX_RusChemicalPlant:
		return FString("BTX_RusChemicalPlant");
	case EBuildingExpansionType::BTX_RusAntenna:
		return FString("BTX_RusAntenna");
	case EBuildingExpansionType::BXT_SolarSmall:
		return FString("BXT_SolarSmall");
	case EBuildingExpansionType::BXT_SolarLarge:
		return FString("BXT_SolarLarge");
	case EBuildingExpansionType::BTX_LeFH_150mm:
		return FString("BTX_LeFH_150mm");
	case EBuildingExpansionType::BTX_Pak38:
		return FString("BTX_Pak38");
	case EBuildingExpansionType::BTX_Bunker05:
		return FString("BTX_Bunker05");
	case EBuildingExpansionType::BTX_RusAmmoStorage:
		return FString("BTX_RusAmmoStorage");
	case EBuildingExpansionType::BTX_Bunker05_WithTurrets:
		return FString("BTX_Bunker05_WithTurrets");
	case EBuildingExpansionType::BTX_Bunker02_ZIS:
		return FString("BTX_Bunker02_ZIS");
	case EBuildingExpansionType::BTX_Bunker02_204MM:
		return FString("BTX_Bunker02_204MM");
	case EBuildingExpansionType::BTX_RusDomeBunker:
		return FString("BTX_RusDomeBunker");
	case EBuildingExpansionType::BTX_RusLongCamoBunker:
		return FString("BTX_RusLongCamoBunker");
	case EBuildingExpansionType::BTX_RusMegaBunker:
		return FString("BTX_RusMegaBunker");
	case EBuildingExpansionType::BTX_RusB4HowitzerPit:
		return FString("BTX_RusB4HowitzerPit");
	case EBuildingExpansionType::BTX_GerCapturedB4Pit:
		return FString("BTX_GerCapturedB4Pit");
	case EBuildingExpansionType::BTX_RusTurretPillbox:
		return FString("BTX_RusTurretPillbox");
	case EBuildingExpansionType::BTX_GerPak40Pit:
		return FString("BTX_GerPak40Pit");
	case EBuildingExpansionType::BTX_GerLeFH18Pit:
		return FString("BTX_GerLeFH18Pit");
	case EBuildingExpansionType::BTX_GerSFH18Pit:
		return FString("BTX_GerSFH18Pit");
	case EBuildingExpansionType::BTX_RusDShKPit:
		return FString("BTX_RusDShKPit");
	case EBuildingExpansionType::BTX_Rus53KPit:
		return FString("BTX_Rus53KPit");
	case EBuildingExpansionType::BTX_RusML20Pit:
		return FString("BTX_RusML20Pit");
	case EBuildingExpansionType::BTX_RusBS3Pit:
		return FString("BTX_RusBS3Pit");
	case EBuildingExpansionType::BTX_GerFlak37Pit:
		return FString("BTX_GerFlak37Pit");
	case EBuildingExpansionType::BTX_RusAmpulometPit:
		return FString("BTX_RusAmpulometPit");
	case EBuildingExpansionType::BTX_Rus53KSectorPit:
		return FString("BTX_Rus53KSectorPit");
	case EBuildingExpansionType::BTX_GerPuppchenPit:
		return FString("BTX_GerPuppchenPit");
	case EBuildingExpansionType::BTX_GerPanzerschreckPit:
		return FString("BTX_GerPanzerschreckPit");
	case EBuildingExpansionType::BTX_GerRailPakBunker:
		return FString("BTX_GerRailPakBunker");
	case EBuildingExpansionType::BTX_GerFlak88Pit:
		return FString("BTX_GerFlak88Pit");
	case EBuildingExpansionType::BTX_GerMortarPit:
		return FString("BTX_GerMortarPit");
	case EBuildingExpansionType::BTX_Rus120MortarPit:
		return FString("BTX_Rus120MortarPit");
	case EBuildingExpansionType::BTX_GerTwinMG42Pit:
		return FString("BTX_GerTwinMG42Pit");
	case EBuildingExpansionType::BTX_GerCommObservationPost:
		return FString("BTX_GerCommObservationPost");
	case EBuildingExpansionType::BTX_GerCommMG42Nests:
		return FString("BTX_GerCommMG42Nests");
	case EBuildingExpansionType::BTX_GerCommRequisitionOffice:
		return FString("BTX_GerCommRequisitionOffice");
	case EBuildingExpansionType::BTX_GerCommCipherRoom:
		return FString("BTX_GerCommCipherRoom");
	case EBuildingExpansionType::BTX_GerMechDepotRadioVan:
		return FString("BTX_GerMechDepotRadioVan");
	case EBuildingExpansionType::BTX_GerMechDepotWurfrahmenShop:
		return FString("BTX_GerMechDepotWurfrahmenShop");
	case EBuildingExpansionType::BTX_GerBarracksSniperLoft:
		return FString("BTX_GerBarracksSniperLoft");
	case EBuildingExpansionType::BTX_GerMedFactorySchuerzenRack:
		return FString("BTX_GerMedFactorySchuerzenRack");
	case EBuildingExpansionType::BTX_GerExperimentalPantherturm:
		return FString("BTX_GerExperimentalPantherturm");
	case EBuildingExpansionType::BTX_GerHQLaser:
		return FString("BTX_GerHQLaser");
	case EBuildingExpansionType::BTX_GerFlak88Bunker:
		return FString("BTX_GerFlak88Bunker");
	case EBuildingExpansionType::BTX_GerFlakvierlingBunker:
		return FString("BTX_GerFlakvierlingBunker");
	case EBuildingExpansionType::BTX_GerPZ38TBunker:
		return FString("BTX_GerPZ38TBunker");
	case EBuildingExpansionType::BTX_GerHQRadar:
		return FString("BTX_GerHQRadar");
	case EBuildingExpansionType::BTX_GerHQPlatform:
		return FString("BTX_GerHQPlatform");
	case EBuildingExpansionType::BTX_GerHQHarvester:
		return FString("BTX_GerHQHarvester");
	case EBuildingExpansionType::BTX_GerHQRepairBay:
		return FString("BTX_GerHQRepairBay");
	case EBuildingExpansionType::BTX_GerHQTower:
		return FString("BTX_GerHQTower");
	case EBuildingExpansionType::BTX_RefConverter:
		return FString("BTX_RefConverter");

	default:
		FString EnumString = UEnum::GetValueAsString(BxpType);
		EnumString.RemoveFromStart("EBuildingExpansionType::");
		return EnumString;
	}
}


static FString Global_GetBxpDisplayString(const EBuildingExpansionType BxpType)
{
	switch (BxpType)
	{
	case EBuildingExpansionType::BTX_RusTripleCrownBunker: return TEXT("Triple Crown Ice Cannon");
	case EBuildingExpansionType::BTX_GerHQRadar: return TEXT("HQ Radar");
	case EBuildingExpansionType::BTX_GerHQPlatform: return TEXT("HQ Platform");
	case EBuildingExpansionType::BTX_GerHQHarvester: return TEXT("HQ Harvester Hub");
	case EBuildingExpansionType::BTX_GerHQRepairBay: return TEXT("HQ Repair Bay");
	case EBuildingExpansionType::BTX_GerRepairPost: return TEXT("Scavenger Repair Post");
	case EBuildingExpansionType::BTX_RusRepairPost: return TEXT("Soviet Repair Post");
	case EBuildingExpansionType::BTX_GerHQTower: return TEXT("HQ GuardTower");
	case EBuildingExpansionType::BTX_GerHQLaser: return TEXT("HQ Laser Platform");

	case EBuildingExpansionType::BTX_GerBarracksRadixReactor: return TEXT("Barracks Radix Reactor");
	case EBuildingExpansionType::BTX_GerBarrackFuelCell: return TEXT("Barracks Fuel Cell");

	case EBuildingExpansionType::BTX_GerLFactoryRadixiteReactor: return TEXT("Light Factory Radixite Reactor");
	case EBuildingExpansionType::BTX_GerLFactoryFuelStorage: return TEXT("Light Factory Fuel Storage");

	case EBuildingExpansionType::BTX_20mmFlak: return TEXT("20mm FLAK");
	case EBuildingExpansionType::BXT_GerFLakBunker: return TEXT("FLAK Bunker");
	case EBuildingExpansionType::BXT_88mmFlak: return TEXT("88mm FLAK");
	case EBuildingExpansionType::BXT_QuadFlak: return TEXT("Quad FLAK");
	case EBuildingExpansionType::BTX_37mmFlak: return TEXT("37mm FLAK");
	case EBuildingExpansionType::BTX_Pak38: return TEXT("Pak 38");
	case EBuildingExpansionType::BTX_LeFH_150mm: return TEXT("LeFH 150mm");

	case EBuildingExpansionType::BTX_Bunker05_WithTurrets: return TEXT("Bunker 05 With Turrets");
	case EBuildingExpansionType::BTX_Bunker05: return TEXT("Bunker 05");
	case EBuildingExpansionType::BTX_Bunker02_ZIS: return TEXT("Bunker 02 ZIS");
	case EBuildingExpansionType::BTX_Bunker02_204MM: return TEXT("Bunker 02 204MM");
	case EBuildingExpansionType::BTX_RusBunkerMG: return TEXT("Bunker MG");
	case EBuildingExpansionType::BTX_RusBoforsPosition: return TEXT("Bofors Position");
	case EBuildingExpansionType::BTX_RusGuardTower: return TEXT("Guard Tower");
	case EBuildingExpansionType::BTX_RusLongCamoBunker: return TEXT("Long Camo Bunker");
	case EBuildingExpansionType::BTX_RusDomeBunker: return TEXT("Dome Bunker");
	case EBuildingExpansionType::BTX_RusMegaBunker: return TEXT("Mega Bunker");
	case EBuildingExpansionType::BTX_RusB4HowitzerPit: return TEXT("B-4 Howitzer Pit");
	case EBuildingExpansionType::BTX_GerCapturedB4Pit: return TEXT("Captured B-4 Pit");
	case EBuildingExpansionType::BTX_RusTurretPillbox: return TEXT("Turret Pillbox");
	case EBuildingExpansionType::BTX_GerPak40Pit: return TEXT("Pak 40 Pit");
	case EBuildingExpansionType::BTX_GerLeFH18Pit: return TEXT("leFH 18 Pit");
	case EBuildingExpansionType::BTX_GerSFH18Pit: return TEXT("sFH 18 Pit");
	case EBuildingExpansionType::BTX_RusDShKPit: return TEXT("DShK Pit");
	case EBuildingExpansionType::BTX_Rus53KPit: return TEXT("53-K Pit");
	case EBuildingExpansionType::BTX_RusML20Pit: return TEXT("ML-20 Pit");
	case EBuildingExpansionType::BTX_RusBS3Pit: return TEXT("BS-3 Pit");
	case EBuildingExpansionType::BTX_GerFlak37Pit: return TEXT("Flak 37 Pit");
	case EBuildingExpansionType::BTX_RusAmpulometPit: return TEXT("Ampulomet Pit");
	case EBuildingExpansionType::BTX_Rus53KSectorPit: return TEXT("53-K Sector Pit");
	case EBuildingExpansionType::BTX_GerPuppchenPit: return TEXT("Puppchen Pit");
	case EBuildingExpansionType::BTX_GerPanzerschreckPit: return TEXT("Panzerschreck Foxhole");
	case EBuildingExpansionType::BTX_GerRailPakBunker: return TEXT("Rail Pak Bunker");
	case EBuildingExpansionType::BTX_GerFlak88Bunker: return TEXT("Flak 88 Bunker");
	case EBuildingExpansionType::BTX_GerFlakvierlingBunker: return TEXT("Flakvierling Bunker");
	case EBuildingExpansionType::BTX_GerPZ38TBunker: return TEXT("Pz 38(t) Turret Bunker");
	case EBuildingExpansionType::BTX_GerFlak88Pit: return TEXT("Flak 88 Emplacement");
	case EBuildingExpansionType::BTX_GerMortarPit: return TEXT("Mortar Pit");
	case EBuildingExpansionType::BTX_Rus120MortarPit: return TEXT("120mm Mortar Pit");
	case EBuildingExpansionType::BTX_GerTwinMG42Pit: return TEXT("MG Tower");
	case EBuildingExpansionType::BTX_GerCommObservationPost: return TEXT("Observation Post");
	case EBuildingExpansionType::BTX_GerCommMG42Nests: return TEXT("MG42 Nests");
	case EBuildingExpansionType::BTX_GerCommRequisitionOffice: return TEXT("Requisition Office");
	case EBuildingExpansionType::BTX_GerCommCipherRoom: return TEXT("Cipher Room");

	case EBuildingExpansionType::BTX_RusBarracks: return TEXT("Barracks");
	case EBuildingExpansionType::BTX_RusFactory: return TEXT("Factory");
	case EBuildingExpansionType::BTX_GerMarderStugFactory: return TEXT("Marder Stug Factory");
	case EBuildingExpansionType::BTX_RusAmmoStorage: return TEXT("Ammo Storage");
	case EBuildingExpansionType::BTX_RusResearchCenter: return TEXT("Research Center");
	case EBuildingExpansionType::BTX_RusIndustrialRefinery: return TEXT("Industrial Refinery");
	case EBuildingExpansionType::BTX_RusPlatformFactory: return TEXT("Platform Factory");
	case EBuildingExpansionType::BTX_RusAssemblyYard: return TEXT("Assembly Yard");
	case EBuildingExpansionType::BTX_GerFieldTrench: return TEXT("Field Trench");
	case EBuildingExpansionType::BTX_GerBarbedWireLine: return TEXT("Barbed Wire");
	case EBuildingExpansionType::BTX_GerHedgehogLine: return TEXT("Hedgehogs");
	case EBuildingExpansionType::BTX_GerSupplyCrane: return TEXT("Supply Crane");
	case EBuildingExpansionType::BTX_RusConstructionCrane: return TEXT("Construction Crane");
	case EBuildingExpansionType::BTX_RusColdMortar: return TEXT("Cold Mortar");
	case EBuildingExpansionType::BTX_RusAirDropField: return TEXT("Air Drop Field");
	case EBuildingExpansionType::BTX_RusWallPlatform: return TEXT("Wall Gun Platform");
	case EBuildingExpansionType::BTX_RusFuelDepot: return TEXT("Fuel Depot");
	case EBuildingExpansionType::BTX_RusRailPlate: return TEXT("Empty Plate");
	case EBuildingExpansionType::BTX_RusRailTrack: return TEXT("Track");
	case EBuildingExpansionType::BTX_RusRailPassingBay: return TEXT("Passing Bay");
	case EBuildingExpansionType::BTX_RusRailSiding: return TEXT("Siding");
	case EBuildingExpansionType::BTX_RusRailTurret180: return TEXT("180 mm Rail Turret");
	case EBuildingExpansionType::BTX_RusRailB4Mound: return TEXT("B-4 Rail Howitzer");
	case EBuildingExpansionType::BTX_RusRailKatyusha: return TEXT("Katyusha Turret");
	case EBuildingExpansionType::BTX_RusRailBarrelThrower: return TEXT("Fire Barrel Thrower");
	case EBuildingExpansionType::BTX_RusRailDropCart: return TEXT("Drop-off Cart");
	case EBuildingExpansionType::BTX_RusRailCraneYard: return TEXT("Crane Yard");
	case EBuildingExpansionType::BTX_RusRailMagazine: return TEXT("Sunken Magazine");
	case EBuildingExpansionType::BTX_RusRailShellCart: return TEXT("Shell Cart");
	case EBuildingExpansionType::BTX_RusRailRoundhouse: return TEXT("Roundhouse");
	case EBuildingExpansionType::BTX_RusRailWagonMotor: return TEXT("Motor Wagon");
	case EBuildingExpansionType::BTX_RusRailWagonRocket: return TEXT("Rocket Wagon");
	case EBuildingExpansionType::BTX_RusRailWagonFlak: return TEXT("Flak Wagon");
	case EBuildingExpansionType::BTX_RusRailWagonTroop: return TEXT("Troop Wagon");
	case EBuildingExpansionType::BTX_RusRailTrainOrder: return TEXT("Send / Call Train");
	case EBuildingExpansionType::BTX_RusRailRepairBay: return TEXT("Repair Bay");
	case EBuildingExpansionType::BTX_RusRailMedBay: return TEXT("Medical Bay");
	case EBuildingExpansionType::BTX_RusRailWheelCart: return TEXT("Bucket Wheel Cart");
	case EBuildingExpansionType::BTX_RusRailGunWorks: return TEXT("Gun Works");
	case EBuildingExpansionType::BTX_RusRailGuardsHouse: return TEXT("Guards House");
	case EBuildingExpansionType::BTX_PD_Heart: return TEXT("Living Heart");
	case EBuildingExpansionType::BTX_PD_Nest: return TEXT("Nest");
	case EBuildingExpansionType::BTX_PD_WormWell: return TEXT("Worm Well");
	case EBuildingExpansionType::BTX_PD_GlassKiln: return TEXT("Glass Kiln");
	case EBuildingExpansionType::BTX_PD_CloudChimney: return TEXT("Cloud Chimney");
	case EBuildingExpansionType::BTX_PD_NerveKnot: return TEXT("Nerve Knot");
	case EBuildingExpansionType::BTX_RusRailGunCar50MM: return TEXT("50 mm Gun Car");
	case EBuildingExpansionType::BTX_RusRailGunCarAuto: return TEXT("Auto Cannon Car");
	case EBuildingExpansionType::BTX_RusRailGunCar100MM: return TEXT("100 mm Gun Car");
	case EBuildingExpansionType::BTX_GerGammaRadixiteCannon: return TEXT("Radixite Cannon");
	case EBuildingExpansionType::BTX_GerTrenchMG42: return TEXT("Trench MG 42");
	case EBuildingExpansionType::BTX_GerTrenchPanzerschreck: return TEXT("Trench Panzerschreck");
	case EBuildingExpansionType::BTX_GerTrenchMortar: return TEXT("Trench Mortar");
	case EBuildingExpansionType::BTX_GerTrenchObservation: return TEXT("Trench Observation Post");
	case EBuildingExpansionType::BTX_RusTrenchDShK: return TEXT("Trench DShK");
	case EBuildingExpansionType::BTX_RusCoolingTowers: return TEXT("Cooling Towers");
	case EBuildingExpansionType::BTX_RusFuelStorage1: return TEXT("Fuel Storage 1");
	case EBuildingExpansionType::BTX_RusFuelStorage2: return TEXT("Fuel Storage 2");
	case EBuildingExpansionType::BTX_Rus_SuppliesStorage: return TEXT("Supplies Storage");
	case EBuildingExpansionType::BTX_RusAquirfierVertical: return TEXT("Aquirfier Vertical");
	case EBuildingExpansionType::BTX_RusAquirfier: return TEXT("Aquirfier");
	case EBuildingExpansionType::BTX_RusWarehouse: return TEXT("Warehouse");
	case EBuildingExpansionType::BTX_RusChemicalPlant: return TEXT("Chemical Plant");
	case EBuildingExpansionType::BTX_RusAntenna: return TEXT("Antenna");
	case EBuildingExpansionType::BTX_RusAirControlTower: return TEXT("Air Control Tower");

	case EBuildingExpansionType::BXT_SolarSmall: return TEXT("Small Solar Panel");
	case EBuildingExpansionType::BXT_SolarLarge: return TEXT("Radixite Solar Trailer");

	case EBuildingExpansionType::BTX_RefConverter: return TEXT("Refinery Converter");
	case EBuildingExpansionType::BTX_RefKaskade: return TEXT("Kaskade Distillation");
	case EBuildingExpansionType::BTX_RefFlakStand: return TEXT("Flak Stand");
	case EBuildingExpansionType::BTX_GerForgeSchreckFrame: return TEXT("Panzerschreck Frame");
	case EBuildingExpansionType::BTX_GerMetalVaultSmelter: return TEXT("Smelter");
	case EBuildingExpansionType::BTX_GerMechDepotRadioVan: return TEXT("Radio Van");
	case EBuildingExpansionType::BTX_GerMechDepotWurfrahmenShop: return TEXT("Wurfrahmen Shop");
	case EBuildingExpansionType::BTX_GerBarracksSniperLoft: return TEXT("Sniper Loft");
	case EBuildingExpansionType::BTX_GerMedFactorySchuerzenRack: return TEXT("Schuerzen Rack");
	case EBuildingExpansionType::BTX_GerExperimentalPantherturm: return TEXT("Pantherturm");

	default:
		break;
	}

	// --- Auto-format fallback for unlisted enum values ---
	FString EnumString = UEnum::GetValueAsString(BxpType);
	EnumString.RemoveFromStart(TEXT("EBuildingExpansionType::"));

	// Strip boilerplate prefixes like BTX_, BXT_, Ger, Rus
	EnumString.RemoveFromStart(TEXT("BTX_"));
	EnumString.RemoveFromStart(TEXT("BXT_"));
	EnumString.RemoveFromStart(TEXT("Ger"));
	EnumString.RemoveFromStart(TEXT("Rus"));

	// Insert spaces before uppercase letters or digits (e.g. "HQRepairBay" → "HQ Repair Bay")
	FString Formatted;
	for (int32 i = 0; i < EnumString.Len(); ++i)
	{
		const TCHAR Char = EnumString[i];
		if (i > 0)
		{
			const TCHAR PrevChar = EnumString[i - 1];
			const bool bInsertSpace =
				(FChar::IsUpper(Char) && !FChar::IsUpper(PrevChar)) ||
				(FChar::IsDigit(Char) && !FChar::IsDigit(PrevChar));
			if (bInsertSpace)
			{
				Formatted.AppendChar(TEXT(' '));
			}
		}
		Formatted.AppendChar(Char);
	}

	return Formatted.TrimStartAndEnd();
}

// The defensive expansions the HQ's Field Defenses and Barriers tabs plan and build; a Requisition office lowers their
// price (FBxpData::FieldDefenseCostMlt), the field trench's per-piece price included. Only that discount reads this
// list: the HQ's economic works built the same way (BTX_GerSupplyCrane, see
// UTrainingMenuManager::InitAllGameFieldDefenseTrainingOptions) are left out, so they keep their full price.
static bool Global_GetIsFieldDefenseBxpType(const EBuildingExpansionType BxpType)
{
	switch (BxpType)
	{
	case EBuildingExpansionType::BTX_GerPak40Pit:
	case EBuildingExpansionType::BTX_GerFlak37Pit:
	case EBuildingExpansionType::BTX_GerMortarPit:
	case EBuildingExpansionType::BTX_GerPuppchenPit:
	case EBuildingExpansionType::BTX_GerPanzerschreckPit:
	case EBuildingExpansionType::BTX_GerTwinMG42Pit:
	case EBuildingExpansionType::BTX_GerLeFH18Pit:
	case EBuildingExpansionType::BTX_GerSFH18Pit:
	case EBuildingExpansionType::BTX_GerFlak88Pit:
	case EBuildingExpansionType::BTX_GerRailPakBunker:
	case EBuildingExpansionType::BTX_GerFlak88Bunker:
	case EBuildingExpansionType::BTX_GerFlakvierlingBunker:
	case EBuildingExpansionType::BTX_GerPZ38TBunker:
	case EBuildingExpansionType::BTX_GerFieldTrench:
	case EBuildingExpansionType::BTX_GerBarbedWireLine:
	case EBuildingExpansionType::BTX_GerHedgehogLine:
	case EBuildingExpansionType::BTX_GerTrenchMG42:
	case EBuildingExpansionType::BTX_GerTrenchPanzerschreck:
	case EBuildingExpansionType::BTX_GerTrenchMortar:
	case EBuildingExpansionType::BTX_GerTrenchObservation:
		return true;
	default:
		return false;
	}
}

// The trench positions (ARTSTrenchModification): set onto a built piece of a field trench instead of being built on
// the ground like the other expansion types. Never queued and never spawned through the expansion spawner.
static bool Global_GetIsTrenchModificationBxpType(const EBuildingExpansionType BxpType)
{
	switch (BxpType)
	{
	case EBuildingExpansionType::BTX_GerTrenchMG42:
	case EBuildingExpansionType::BTX_GerTrenchPanzerschreck:
	case EBuildingExpansionType::BTX_GerTrenchMortar:
	case EBuildingExpansionType::BTX_GerTrenchObservation:
	case EBuildingExpansionType::BTX_RusTrenchDShK:
		return true;
	default:
		return false;
	}
}

// Expansions that, once built, get a training queue of their own with the HQ's field defense tabs (Field Defenses and
// Barriers), see ABuildingExpansion::InitFieldDefenseTrainer. The player builds there next to the HQ's own queue.
static bool Global_GetIsFieldDefenseBuilderBxpType(const EBuildingExpansionType BxpType)
{
	return BxpType == EBuildingExpansionType::BTX_GerSupplyCrane;
}

// Defines the state of the building expansion.
UENUM(BlueprintType)
enum class EBuildingExpansionStatus : uint8
{
	// This expansion is not unlocked yet for the owning building.
	BXS_NotUnlocked UMETA(DisplayName = "Is Not Unlocked"),
	// The expansion is unlocked for the owning building but not built yet nor is the button for placement clicked.
	BXS_UnlockedButNotBuild UMETA(DisplayName = "Is Unlocked But Not Build"),
	// The expansion is looking for a placement location and has not started construction yet.
	BXS_LookingForPlacement UMETA(DisplayName = "Is Looking For Placement"),
	// The expansion is being built/constructed.
	BXS_BeingBuild UMETA(DisplayName = "Is Being Built/Constructed"),
	// The expansion is built and ready to be used.
	BXS_Built UMETA(DisplayName = "Is Built"),
	// The expansion is being packed up.
	BXS_BeingPackedUp UMETA(DisplayName = "Is Being Packed Up"),
	// The expansion is packed up and ready to be moved.
	BXS_PackedUp UMETA(DisplayName = "Is Packed Up"),
	// The expansion is looking for a location to unpack.
	BXS_LookingForUnpackingLocation UMETA(DisplayName = "Is Looking For Unpacking Location"),
	// The expansion is being unpacked.
	BXS_BeingUnpacked UMETA(DisplayName = "Is Being Unpacked"),
};

// Persists player conversion intent while a packed expansion has no live actor or converter component.
enum class EBuildingExpansionResourceConversionState : uint8
{
	Uninitialized,
	Enabled,
	Disabled
};

static FString Global_GetBxpStatusString(const EBuildingExpansionStatus Status)
{
	switch (Status)
	{
	case EBuildingExpansionStatus::BXS_NotUnlocked:
		return FString("BXS_NotUnlocked");
	case EBuildingExpansionStatus::BXS_UnlockedButNotBuild:
		return FString("BXS_UnlockedButNotBuild");
	case EBuildingExpansionStatus::BXS_LookingForPlacement:
		return FString("BXS_LookingForPlacement");
	case EBuildingExpansionStatus::BXS_BeingBuild:
		return FString("BXS_BeingBuild");
	case EBuildingExpansionStatus::BXS_Built:
		return FString("BXS_Built");
	case EBuildingExpansionStatus::BXS_BeingPackedUp:
		return FString("BXS_BeingPackedUp");
	case EBuildingExpansionStatus::BXS_PackedUp:
		return FString("BXS_PackedUp");
	case EBuildingExpansionStatus::BXS_LookingForUnpackingLocation:
		return FString("BXS_LookingForUnpackingLocation");
	case EBuildingExpansionStatus::BXS_BeingUnpacked:
		return FString("BXS_BeingUnpacked");
	}
	return FString("BXS_Invalid");
}

USTRUCT()
struct RTS_SURVIVAL_API FBuildingExpansionItem
{
	GENERATED_BODY()

	UPROPERTY()
	ABuildingExpansion* Expansion = nullptr;

	EBuildingExpansionType ExpansionType = EBuildingExpansionType::BXT_Invalid;

	EBuildingExpansionStatus ExpansionStatus = EBuildingExpansionStatus::BXS_UnlockedButNotBuild;

	// Originally saved in the bxp options on the owner they are propagated on option click
	// to the async spawner and once the async bxp spawn is complete they are propagated to the bxp owner to save
	// for a specific item.
	FBxpConstructionRules BxpConstructionRules;

	EBuildingExpansionResourceConversionState ResourceConversionState =
		EBuildingExpansionResourceConversionState::Uninitialized;
};
