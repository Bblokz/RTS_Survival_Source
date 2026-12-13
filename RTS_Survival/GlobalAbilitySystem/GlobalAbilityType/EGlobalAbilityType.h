#pragma once


#include "CoreMinimal.h"

#include "EGlobalAbilityType.generated.h"

UENUM(BlueprintType)
enum class EGlobalAbility : uint8
{
	GA_None,
	GA_Me410Airstrike,
	GA_InfantryDrop,
	GA_HarvesterDrop,
	GA_Barrage,
	GA_SovietSmallBarrage,
	GA_SovietLargeBarrage,
	GA_SovietLargeBarrageVariation,
	GA_LargeBarrage,
	GA_3xJu87Strafing,
	GA_Ju87Strafing,
	GA_3xBf109Strafing,
	GA_HeavyCarpet_Ju390B_250Gr,
	GA_HeavyCarpet_Ju390B_500Gr,
	GA_HeavyCarpet_PE8_500Gr,
	GA_HeavyCarpet_PE8_1000Gr,
	GA_HeavyCarpet_PE8_3000Gr,
	GA_2xPE2Strafing,
	GA_4xPE2Strafing,
	GA_2xHortentrafing,
	GA_SovietT34Drop,
	GA_SovietT34DropVariation,
	GA_SovietInfantryDrop,
	GA_SovietHeavyTankDrop,
	GA_SovietHeavyTankDropVariation,
	GA_ScavengersDrop,
	GA_SovietParatroopers,
	GA_GerParatroopers,
	GA_GerPzIIIFlak41Drop,
	GA_GerSdkfz7FlakDrop,
	GA_GerRadixitePzIIMarderDrop,
	GA_GerFlakLuchsStugDrop,
	GA_GerSpotterPzIIIDrop,
	GA_GerReconFlight,
	GA_SovietReconFlight,
	GA_GerFlareCurtain,
	GA_GerAirMinefield,
	GA_SovietAirMinefield,
	GA_GerRadixiteNuke,
	GA_SovietRadixiteNuke,
	// Commander kits (2026-11). Appended so existing assets and config keep their values.
	GA_GerPzIHarvesterDrop,
	GA_GerRadixiteMetalSupplyDrop,
	GA_GerRadixiteCacheDrop,
	GA_GerPz38tRailgunDrop,
	GA_2xBf110Strafing,
	GA_GerRailBombardment,
	GA_GerSturmtigerDrop,
	GA_GerJagdTigerDrop,
	GA_GerKingTiger105Drop,
	GA_GerE100Drop,
	GA_GerTigerRailDrop,
	GA_GerSpiesInfiltration,
	GA_GerV2Rocket,
	// Rail Engineer: a transport lands two Rail Trooper squads (Squad_Ger_RailTroopers).
	GA_GerRailTroopersDrop,
	// Commander kits round 3 (2026-11-04), see Docs/Abilities/Commanders.md. Appended so stored values stay valid.
	// Parachuted field guns and buildings.
	GA_GerFlak88Drop,
	GA_GerSFH18Drop,
	GA_GerPanzerschreckPitDrop,
	GA_GerPakPitDrop,
	GA_GerFieldBunkerDrop,
	// Several aircraft, each with its own delivery, fired at one target.
	GA_GerLuftlandeSturm,
	GA_GerMarderScavengerDrop,
	GA_GerEliteScavengersPakDrop,
	GA_GerSturmPionierenPakPitDrop,
	// Resource drops.
	GA_GerConstructionSupplyDrop,
	// New strikes.
	GA_GerSonnengewehr,
	GA_GerIncendiaryJu87,
	GA_GerFireBarrage,
	// Unit drops built from existing ability classes.
	GA_GerEliteScavengersParadrop,
	GA_GerE50Drop,
	GA_GerE75Drop,
	GA_GerMausDrop,
	GA_GerJagdTigerLaserDrop,
	GA_GerJagdPantherFlamerDrop,
	GA_Bf109Strafing,
	GA_GerRadixitePzIIDrop,
	GA_GerRadixitePzIIIWespeDrop,
	GA_GerRailTroopersParadrop,
	GA_GerLightBringersParadrop,
	GA_GerPzJagerLaserDrop,
	GA_GerFeuerSturmParadrop,
	GA_GerPzIIIFlammDrop,
	GA_GerRedSpineDrop,
	GA_GerRedSpinePairDrop,
	// Sky-Drop Quartermaster kit (2026-11-05).
	GA_GerMassiveFlare,
	GA_GerPumaDrop,
	GA_GerVehiclePartsSupplyDrop,
	GA_GerJu87GTankBusters,
	GA_GerFieldWorkshopDrop,
	// Sturmkommandant's "STG squad" = Iron Storm, and the Stahlläufer's Fels Krieger walkers (2026-11-05).
	GA_GerIronStormParadrop,
	GA_GerPzGrenIronStormParadrop,
	GA_GerFelsKriegerDrop,
	// Enemy: two Il-2 Sturmoviks strafe with their wing MGs (2026-11-24); a light/medium air strike like the Pe-2 strafes.
	GA_2xIl2Strafing,
	// Enemy: Soviet airstrike aircraft (owner picks 2026-12-12). Yak-3 fighters strafe with cannon + MGs; MiG-21s
	// strafe with the GSh-23 and fire their two heavy rockets at the pull-out; Su-2s strafe with four ShKAS and drop
	// their four 250 kg bombs at the pull-out; Su-2 tank busters fire NS-37 APCR pods and hunt tanks (no bombs).
	GA_2xYak3Strafing,
	GA_2xMiG21RocketStrike,
	GA_2xSu2Bombing,
	GA_2xSu2TankBusters,
};
