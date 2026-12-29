#pragma once
#include "CoreMinimal.h"
#include "Audio/RTSVoiceLineHelpers/RTS_VoiceLineHelpers.h"
#include "RTS_Survival/RTSComponents/HealthInterface/HealthBarIcons/HealthBarIcons.h"
#include "RTSComponents/ArmorCalculationComponent/Resistances/Resistances.h"
#include "RTSComponents/ArmorComponent/Armor.h"
#include "RTSComponents/DamageReduction/DamageReduction.h"

enum class EArmorPlateDamageType : uint8;

namespace DeveloperSettings
{
	inline constexpr int32 RoundToNearestMultipleOf(const int32 Value, const int32 Multiple)
	{
		return (Value / Multiple) * Multiple;
	}

	inline constexpr int32 RoundToNearestMultipleOfFive(const int32 Value)
	{
		return (Value + 2) / 5 * 5;
	}

	namespace Procedural
	{
		// How often RTSActorProxy will try to get a random seeded class using the RTSRuntimeSeedManager.
		// If the RuntimeSeedManager is still not initialized after this amount of attempts, the RTSActorProxy will fall
		// back to using a normal random stream.
		inline constexpr int32 RTSActorProxyMaxAttemptsGetRandomSeededClass = 10;

		namespace RTSSplineSystems
		{
			// A radius around the borders of a region that we want to sample.
			inline constexpr int32 RegionBorderRadius = 150;

			// The minimal distance the first and last point in a region should be away from eachother for intermediary
			// points in the spline to be allowed to generate.
			inline constexpr float MinDistanceFirstLastPoint = 2500.f;
		}
	}

	namespace Async
	{
		// How often the UGameUnitManager writes data of potential actor targets for weapon systems
		// to the AsyncGetTargetThread.
		inline constexpr float GameThreadUpdateAsyncWithActorTargetsInterval = 1.f;

		// How often the UGameUnitManager writes detailed actor data to the AsyncGetTargetThread.
		inline constexpr float GameThreadUpdateAsyncWithAllDetailedActorDataInterval = 8.67f;

		// How Long the AsyncGetTargetThread waits before handling new incoming target requests from the game thread.
		// Increasing this will cause a longer delay on the thread and hence a longer wait for target request to be processed.
		inline constexpr float AsyncGetTargetThreadUpdateInterval = 0.1f;

		// How often the UGameResourceManager writes Resource DropOff Data to the AsyncGetResourceThread.
		// Decreasing this will keep the async thread more up to date with the game state but
		// increases the load on the game thread.
		inline constexpr float GameThreadUpdateAsyncWithResourceDropOffsInterval = 2.f;
		// How often the UGameResourceManager writes Resource Data to the AsyncGetResourceThread.
		// Decreasing this will keep the async thread more up to date with the game state but
		// increases the load on the game thread.
		inline constexpr float GameThreadUpdateAsyncWithResourcesInterval = 1.25;

		// How long the AsyncGetResourceThread waits before handling new incoming TargetResource and TargetDropOff
		// requests from the game thread. Increasing this will cause a longer delay on the thread and hence a longer wait for
		// target request to be processed.
		inline constexpr float AsyncGetResourceThreadUpdateInterval = 0.25f;
	}

	namespace TargetAcquisition
	{
		inline constexpr float AddedAggroRange = 2500.f;
		inline constexpr float AddedAggroEnemyRange = 3500.f;
	}

	namespace GameBalance
	{
		namespace Resources
		{
			inline constexpr int32 HQBaseRadixiteStorage = 1000;
			inline constexpr int32 HQBaseMetalStorage = 500;
			inline constexpr int32 HQBaseVehiclePartsStorage = 250;

			inline constexpr int32 RefineryRadixiteStorage = 1500;
			// Extra radixite storage the Kaskade distillation expansion adds to its refinery while it stands.
			inline constexpr int32 RefKaskadeExtraRadixiteStorage = 1000;
			inline constexpr int32 MetalVaultMetalStorage = 800;
			inline constexpr int32 MetalVaultVehiclePartsStorage = 400;

			inline constexpr float ScavengeTimePer70Parts = 28.f;
			inline constexpr int32 PercentageVehiclePartsFromDestroyedVehicleMin = 40;
			inline constexpr int32 PercentageVehiclePartsFromDestroyedVehicleMax = 70;
			inline const FVector2D VehiclePartsFromDestroyedVehicleMltRange = FVector2D(
				PercentageVehiclePartsFromDestroyedVehicleMin / 100.f,
				PercentageVehiclePartsFromDestroyedVehicleMax / 100.f);

			inline constexpr int32 PercentageResourceFromDestroyedTeamWeaponMin = 40;
			inline constexpr int32 PercentageResourceFromDestroyedTeamWeaponMax = 70;
			inline const FVector2D ResourceFromDestroyedTeamWeaponMltRange = FVector2D(
				PercentageResourceFromDestroyedTeamWeaponMin / 100.f,
				PercentageResourceFromDestroyedTeamWeaponMax / 100.f);

			inline constexpr int32 PercentageResourceFromDestroyedNomadicRadixiteMin = 35;
			inline constexpr int32 PercentageResourceFromDestroyedNomadicRadixiteMax = 60;
			inline const FVector2D ResourceFromDestroyedNomadicRadixiteMltRange = FVector2D(
				PercentageResourceFromDestroyedNomadicRadixiteMin / 100.f,
				PercentageResourceFromDestroyedNomadicRadixiteMax / 100.f);

			inline constexpr int32 PercentageResourceFromDestroyedNomadicMetalMin = 30;
			inline constexpr int32 PercentageResourceFromDestroyedNomadicMetalMax = 55;
			inline const FVector2D ResourceFromDestroyedNomadicMetalMltRange = FVector2D(
				PercentageResourceFromDestroyedNomadicMetalMin / 100.f,
				PercentageResourceFromDestroyedNomadicMetalMax / 100.f);
		}

		namespace DigInWalls
		{
			inline constexpr float DigInWallStartHPMlt = 0.33f;
			inline constexpr float DigInWallUpdateHealthDuringConstructionInterval = 1.f;
		}

		namespace Experience
		{
			inline constexpr float GlobalExpNeededMlt = 1.f;

			inline constexpr int32 BaseInfantryExp = 10;
			inline constexpr int32 ArmoredInfantryExp = 15;
			inline constexpr int32 HazmatInfantryExp = 15;
			inline constexpr int32 ArmoredHazmatInfantryExp = 15;
			inline constexpr int32 T2InfantryExp = 25;
			inline constexpr int32 EliteInfantryExp = 35;
			inline constexpr int32 BaseLightTankExp = 150;
			inline constexpr int32 BaseArmoredCarExp = 100;
			inline constexpr int32 BaseLightMediumTankExp = 250;
			inline constexpr int32 BaseMediumTankExp = 350;
			inline constexpr int32 BaseSpecialMediumTankExp = 450;
			inline constexpr int32 BaseT2HeavyTankExp = 550;
			inline constexpr int32 BaseHeavyTankExp = 700;
			inline constexpr int32 BaseSuperHeavyTankExp = 1100;

			inline constexpr int32 T1NomadicExp = 300;
			inline constexpr int32 T2NomadicExp = 500;
			inline constexpr int32 T3NomadicExp = 800;
			inline constexpr int32 HQNomadicExp = 1200;

			inline constexpr int32 BaseAircraftExp = 500;
		}

		namespace BuildingTime
		{
			inline constexpr float GameBuildingTimeMlt = 1;
			inline constexpr float HQVehicleConversionTime = 3 * GameBuildingTimeMlt;
			inline constexpr float HQBuildingAnimationTime = 7 * GameBuildingTimeMlt;
			inline constexpr float HQPackUpTime = 10 * GameBuildingTimeMlt;
			inline constexpr float T1TruckVehicleConversionTime = 3 * GameBuildingTimeMlt;
			inline constexpr float T1TruckVehiclePackUpTime = 10 * GameBuildingTimeMlt;
			inline constexpr float BarracksBuildingAnimationTime = 6 * GameBuildingTimeMlt;
			inline constexpr float T1ResourceStorageAnimationTime = 6 * GameBuildingTimeMlt;
			inline constexpr float MechanizedDepotAnimationTime = 6 * GameBuildingTimeMlt;
			inline constexpr float LightTankFactoryBuildingAnimationTime = 10 * GameBuildingTimeMlt;

			// Nomadic T2 Building times.
			inline constexpr float T2TruckVehicleConversionTime = 4 * GameBuildingTimeMlt;
			inline constexpr float T2TruckVehiclePackUpTime = 15 * GameBuildingTimeMlt;
			inline constexpr float T2CommunicationCenterBuildingAnimationTime = 20 * GameBuildingTimeMlt;
			inline constexpr float T2MedTankFactoryBuildingAnimationTime = 20 * GameBuildingTimeMlt;
			// Nomadic T3 Building times.
			inline constexpr float T3TruckVehicleConversionTime = 4 * GameBuildingTimeMlt;
			inline constexpr float T3TruckVehiclePackUpTime = 15 * GameBuildingTimeMlt;
			inline constexpr float T3ExperimentalUnitsFactoryBuildingAnimationTime = 25 * GameBuildingTimeMlt;


			// Dig in walls building time settings.
			inline constexpr float TankWallBuildingTimeMlp = 1.f; // GameBuildingTimeMlt;
			inline constexpr float LightTankDigInWallBuildingTime = 8.f * TankWallBuildingTimeMlp;
			inline constexpr float MediumTankDigInWallBuildingTime = 12.f * TankWallBuildingTimeMlp;
			inline constexpr float HeavyTankDigInWallBuildingTime = 16.f * TankWallBuildingTimeMlp;
			// The AA truck ring covers all four sides: more sandbags than a medium tank's front wall.
			inline constexpr float AATruckRingDigInWallBuildingTime = 14.f * TankWallBuildingTimeMlp;
			// SU-76 Zaslon: the vehicle folds out its own armour screen; no sandbags are filled.
			inline constexpr float Su76ScreenDeployTime = 2.f;
			// Strike and Breakthrough variants that unfold their own armour. The fold-in time is on the vehicle's
			// UFoldingWingRowComponent.
			inline constexpr float Pz3MSkirtScreenDeployTime = 2.f;
			inline constexpr float RoadBoltShieldsDeployTime = 2.f;
			inline constexpr float MoebelwagenWallsDeployTime = 2.5f;
			inline constexpr float AssaultDoorsDeployTime = 2.f;
			inline constexpr float TentPostDeployTime = 2.f;
			inline constexpr float SturmtorGateDeployTime = 2.5f;
		}

		namespace BuildingRadii
		{
			inline constexpr float GameRadiusMlt = 1;
			inline constexpr float GameExpansionRadiusMlt = 1.f;

			inline constexpr float HQBuildingRadius = 4500.f * GameRadiusMlt;
			inline constexpr float HQExpansionRadius = 2500 * GameExpansionRadiusMlt;
			inline constexpr float T1BuildingRadius = 2500.f * GameRadiusMlt;
			inline constexpr float T2BuildingRadius = 3000.f * GameRadiusMlt;
			// Twice its old 3300 cm, then cut by 20% (5280 cm): the Gamma Facility is the truck that pushes the base outward.
			inline constexpr float GammaFacilityBuildRadius = 2.f * 3300.f * 0.8f * GameRadiusMlt;
			inline constexpr float T1ExpansionRadius = 1400.f * GameExpansionRadiusMlt;
			inline constexpr float T2ExpansionRadius = 2000.f * GameExpansionRadiusMlt;
			// Barriers (field trenches, barbed wire) may be laid this much further out than buildings, so they fit
			// in front of the buildings at the edge of the radius. The build zone shows the larger radius in its own
			// colour while a barrier is placed.
			inline constexpr float BarrierBuildRadiusMlt = 1.33f;
		}


		namespace TrainingTime
		{
			inline constexpr float GameTimeMlt = 1;
			// Infantry Training Times.
			inline constexpr int32 BasicInfantryTrainingTime = RoundToNearestMultipleOf(
				12.f * GameTimeMlt, 2);
			inline constexpr int32 ArmoredInfantryTrainingTime = RoundToNearestMultipleOf(
				15.f * GameTimeMlt, 2);
			inline constexpr int32 T2EngineersTrainingTime = RoundToNearestMultipleOf(
				15.f * GameTimeMlt, 2);
			inline constexpr int32 T2InfantryTrainingTime = RoundToNearestMultipleOf(
				20.f * GameTimeMlt, 2);
			inline constexpr int32 EliteInfantryTrainingTime = RoundToNearestMultipleOf(
				30.f * GameTimeMlt, 2);

			// Team weapon squad training times.
			inline constexpr int32 MachineGunTeamWeaponTrainingTime = RoundToNearestMultipleOf(
				12.f * GameTimeMlt, 2);
			inline constexpr int32 MediumAntiTankGunTeamWeaponTrainingTime = RoundToNearestMultipleOf(
				15.f * GameTimeMlt, 2);
			inline constexpr int32 HeavyAntiTankGunTeamWeaponTrainingTime = RoundToNearestMultipleOf(
				15.f * GameTimeMlt, 2);
			inline constexpr int32 MediumMortarTeamWeaponTrainingTime = RoundToNearestMultipleOf(
				12.f * GameTimeMlt, 2);
			inline constexpr int32 HeavyMortarTeamWeaponTrainingTime = RoundToNearestMultipleOf(
				15.f * GameTimeMlt, 2);
			inline constexpr int32 MediumFlakTeamWeaponTrainingTime = RoundToNearestMultipleOf(
				20.f * GameTimeMlt, 2);
			inline constexpr int32 HeavyFlakTeamWeaponTrainingTime = RoundToNearestMultipleOf(
				20.f * GameTimeMlt, 2);
			inline constexpr int32 MediumArtilleryTeamWeaponTrainingTime = RoundToNearestMultipleOf(
				25.f * GameTimeMlt, 2);
			inline constexpr int32 HeavyArtilleryTeamWeaponTrainingTime = RoundToNearestMultipleOf(
				25.f * GameTimeMlt, 2);

			// Harvester Training Time.
			inline constexpr int32 HarvesterTrainingTime = RoundToNearestMultipleOf(
				10.f * GameTimeMlt, 2);

			// Tank Training Times.
			inline constexpr int32 LightTankTrainingTime = RoundToNearestMultipleOf(
				15.f * GameTimeMlt, 2);
			inline constexpr int32 LightTankDestroyerTrainingTime = RoundToNearestMultipleOf(
				15.f * GameTimeMlt, 2);
			inline constexpr int32 LightMediumTankTrainingTime = RoundToNearestMultipleOf(
				20.f * GameTimeMlt, 2);
			inline constexpr int32 MediumTankTrainingTime = RoundToNearestMultipleOf(
				25.f * GameTimeMlt, 2);
			inline constexpr int32 MediumTankDestroyerTrainingTime = RoundToNearestMultipleOf(
				25.f * GameTimeMlt, 2);
			inline constexpr int32 T2HeavyTankTrainingTime = RoundToNearestMultipleOf(
				30.f * GameTimeMlt, 2);
			inline constexpr int32 T3HeavyTankTrainingTime = RoundToNearestMultipleOf(
				35.f * GameTimeMlt, 2);
			inline constexpr int32 T3MediumTankTrainingTime = RoundToNearestMultipleOf(
				30.f * GameTimeMlt, 2);
			// Like PZ V_III or V_IV
			inline constexpr int32 T3SpecialMediumTankTrainingTime = RoundToNearestMultipleOf(
				35.f * GameTimeMlt, 2);
			inline constexpr int32 T3MediumTankDestroyerTrainingTime = RoundToNearestMultipleOf(
				35.f * GameTimeMlt, 2);
			inline constexpr int32 SuperHeavyTankTrainingTime = RoundToNearestMultipleOf(
				45.f * GameTimeMlt, 2);

			// Aircraft training time.
			inline constexpr int32 BasicAircaftTrainingTime = RoundToNearestMultipleOf(
				30.f * GameTimeMlt, 2);
			inline constexpr int32 SpecialistAircaftTrainingTime = RoundToNearestMultipleOf(
				45.f * GameTimeMlt, 2);

			// Armored Car Training Times.
			inline constexpr int32 ArmoredCarTrainingTime = RoundToNearestMultipleOf(
				12.f * GameTimeMlt, 2);
			inline constexpr int32 ArmoredCarMediumCalibreTrainingTime = RoundToNearestMultipleOf(
				15.f * GameTimeMlt, 2);

			// Nomadic Training Times.
			inline constexpr int32 NomadicT1PowerPlantTrainingTime = RoundToNearestMultipleOf(
				10.f * GameTimeMlt, 2);
			inline constexpr int32 NomadicT1RefineryTrainingTime = RoundToNearestMultipleOf(
				15.f * GameTimeMlt, 2);
			inline constexpr int32 NomadicT1BarracksTrainingTime = RoundToNearestMultipleOf(
				15.f * GameTimeMlt, 2);
			inline constexpr int32 NomadicT1VehicleFactoryTrainingTime = RoundToNearestMultipleOf(
				18.f * GameTimeMlt, 2);
			inline constexpr int32 NomadicT1MechanizedDepotTrainingTime = RoundToNearestMultipleOf(
				18.f * GameTimeMlt, 2);

			// Nomadic T2
			inline constexpr int32 NomadicT2CommunicationCenterTrainingTime = 22.f * GameTimeMlt;
			inline constexpr int32 NomadicT2ArmoryTrainingTime = 22.f * GameTimeMlt;
			inline constexpr int32 NomadicT2MedFactoryTrainingTime = 22.f * GameTimeMlt;
			inline constexpr int32 NomadicT3ExperimentalUnitsFactoryTrainingTime = 30.f * GameTimeMlt;

			// Bxp Training Times.
			inline constexpr int32 T1BxpBuildTime = RoundToNearestMultipleOf(15.f * GameTimeMlt, 2);
			inline constexpr int32 BxpT2BuildTime = RoundToNearestMultipleOf(25.f * GameTimeMlt, 2);
			// The small two-man field defenses go up faster than the gun pits.
			inline constexpr int32 GerPuppchenPitBuildTime = RoundToNearestMultipleOf(15.f * GameTimeMlt, 2);
			inline constexpr int32 GerPanzerschreckPitBuildTime = RoundToNearestMultipleOf(12.f * GameTimeMlt, 2);
			inline constexpr int32 GerTwinMG42PitBuildTime = RoundToNearestMultipleOf(18.f * GameTimeMlt, 2);
			// Communication Center expansions: the concrete observation post, the two raised MG42 nests, the
			// requisition office hung on the tower and the cipher room hung over the inner yard.
			inline constexpr int32 GerCommObservationPostBuildTime = RoundToNearestMultipleOf(20.f * GameTimeMlt, 2);
			inline constexpr int32 GerCommMG42NestsBuildTime = RoundToNearestMultipleOf(20.f * GameTimeMlt, 2);
			inline constexpr int32 GerCommRequisitionOfficeBuildTime = RoundToNearestMultipleOf(20.f * GameTimeMlt, 2);
			// Two portal frames and a hung cabin: more to raise than the office.
			inline constexpr int32 GerCommCipherRoomBuildTime = RoundToNearestMultipleOf(30.f * GameTimeMlt, 2);
			// Strike Division round 2026-11-17: the radio van with its aerial tower, the Wurfrahmen lean-to and the
			// timber sniper loft.
			inline constexpr int32 GerMechDepotRadioVanBuildTime = RoundToNearestMultipleOf(25.f * GameTimeMlt, 2);
			inline constexpr int32 GerMechDepotWurfrahmenShopBuildTime = RoundToNearestMultipleOf(25.f * GameTimeMlt, 2);
			inline constexpr int32 GerMedFactorySchuerzenRackBuildTime = RoundToNearestMultipleOf(30.f * GameTimeMlt, 2);
			// A poured casemate on four piers with a crane: as long as the breakthrough concrete bunkers.
			inline constexpr int32 GerExperimentalPantherturmBuildTime = RoundToNearestMultipleOf(40.f * GameTimeMlt, 2);
			// A steel bridge over the cab with a finished gun lifted on.
			inline constexpr int32 GerGammaRadixiteCannonBuildTime = RoundToNearestMultipleOf(30.f * GameTimeMlt, 2);
			inline constexpr int32 GerBarracksSniperLoftBuildTime = RoundToNearestMultipleOf(20.f * GameTimeMlt, 2);
			// A poured concrete pillbox takes longer than a sandbag pit.
			inline constexpr int32 GerRailPakBunkerBuildTime = RoundToNearestMultipleOf(40.f * GameTimeMlt, 2);
			// The other breakthrough concrete bunkers pour as long as the rail Pak bunker.
			inline constexpr int32 GerConcreteBunkerBuildTime = GerRailPakBunkerBuildTime;
			// The supply crane yard (placeholder, not balanced yet): a big yard, as long as the concrete bunkers.
			inline constexpr int32 GerSupplyCraneBuildTime = RoundToNearestMultipleOf(40.f * GameTimeMlt, 2);
		}


		namespace UnitCosts
		{
			/**
			 * @brief On balancing costs; metal is twice as rare as radixite, and vehicle parts are three times as rare as radixite. 
			 */
			// ----------------------------------
			// ------ Tank Costs ---------------
			// ----------------------------------
			inline constexpr float GameCostMlt = 1;
			inline constexpr int32 LightTankRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(200 * GameCostMlt));
			inline constexpr int32 LightTankVehiclePartsCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(50 * GameCostMlt));
			// todo ammo and fuel costs.

			inline constexpr int32 LightTankDestroyerRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(100 * GameCostMlt));
			inline constexpr int32 LightTankDestroyerVehiclePartsCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(30 * GameCostMlt));

			inline constexpr int32 LightMediumTankRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(250 * GameCostMlt));
			inline constexpr int32 LightMediumTankVehiclePartsCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(100 * GameCostMlt));

			inline constexpr int32 MediumTankRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(400 * GameCostMlt));
			inline constexpr int32 MediumTankVehiclePartsCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(200 * GameCostMlt));

			inline constexpr int32 MediumTankDestroyerRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(300 * GameCostMlt));
			inline constexpr int32 MediumTankDestroyerVehiclePartsCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(125 * GameCostMlt));

			inline constexpr int32 T2HeavyTankRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(550 * GameCostMlt));
			inline constexpr int32 T2HeavyTankVehiclePartsCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(250 * GameCostMlt));

			inline constexpr int32 T3HeavyTankRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(900 * GameCostMlt));
			inline constexpr int32 T3HeavyTankVehiclePartsCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(450 * GameCostMlt));
			inline constexpr int32 T3MediumTankRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(600 * GameCostMlt));
			inline constexpr int32 T3MediumTankVehiclePartsCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(350 * GameCostMlt));
			inline constexpr int32 T3MediumTankDestroyerRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(500 * GameCostMlt));
			inline constexpr int32 T3MediumTankDestroyerVehiclePartsCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(300 * GameCostMlt));

			inline constexpr int32 SuperHeavyTankRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(1500 * GameCostMlt));
			inline constexpr int32 SuperHeavyTankVehiclePartsCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(1000 * GameCostMlt));

			// ----------------------------------
			// ------ Armored Cars costs --------
			// ----------------------------------
			inline constexpr int32 ArmoredCarRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(100 * GameCostMlt));
			inline constexpr int32 ArmoredCarVehiclePartsCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(40 * GameCostMlt));

			inline constexpr int32 ArmoredCarMediumCalibreRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(180 * GameCostMlt));
			inline constexpr int32 ArmoredCarMediumCalibreVehiclePartsCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(80 * GameCostMlt));

			namespace ArmoredCars
			{
				inline constexpr int32 Puma_Radixite = 180;
				inline constexpr int32 Puma_VehicleParts = 80;
				inline constexpr int32 FlamePuma_Radixite = 180;
				inline constexpr int32 FlamePuma_VehicleParts = 80;
				inline constexpr int32 Panzerwerfer_Radixite = 234;
				inline constexpr int32 Panzerwerfer_VehicleParts = 144;
				inline constexpr int32 Sdkfz232_3_Radixite = 230;
				inline constexpr int32 Sdkfz232_3_VehicleParts = 105;
				inline constexpr int32 Sdkfz250_Radixite = 100;
				inline constexpr int32 Sdkfz250_VehicleParts = 40;
				inline constexpr int32 Sdkfz9_37mm_Radixite = 100;
				inline constexpr int32 Sdkfz9_37mm_VehicleParts = 40;
				inline constexpr int32 Keubel_Radixite = 60;
				inline constexpr int32 Keubel_VehicleParts = 20;
				inline constexpr int32 Kettenkrad_Radixite = 70;
				inline constexpr int32 Kettenkrad_VehicleParts = 25;
				inline constexpr int32 ZilAmmo_Radixite = 80;
				inline constexpr int32 ZilAmmo_VehicleParts = 30;
				inline constexpr int32 ZilFuel_Radixite = 80;
				inline constexpr int32 ZilFuel_VehicleParts = 30;
				inline constexpr int32 SovietTanker_Radixite = 90;
				inline constexpr int32 SovietTanker_VehicleParts = 35;
				inline constexpr int32 Sdkfz251_22_Radixite = 225;
				inline constexpr int32 Sdkfz251_22_VehicleParts = 90;
				inline constexpr int32 Sdkfz251_Mortar_Radixite = 150;
				inline constexpr int32 Sdkfz251_Mortar_VehicleParts = 53;
				inline constexpr int32 Sdkfz251_Transport_Radixite = 130;
				inline constexpr int32 Sdkfz251_Transport_VehicleParts = 40;
				inline constexpr int32 Sdkfz231_Radixite = 100;
				inline constexpr int32 Sdkfz231_VehicleParts = 40;
				inline constexpr int32 Sdkfz251_PzIV_Radixite = 130;
				inline constexpr int32 Sdkfz251_PzIV_VehicleParts = 65;
				// A 250 with a 37mm gun: between the plain 250 and the medium calibre armoured cars.
				inline constexpr int32 Sdkfz250_37mm_Radixite = 140;
				inline constexpr int32 Sdkfz250_37mm_VehicleParts = 55;
				// Lighter four-wheeled car than the 8-rad Sd.Kfz. 231.
				inline constexpr int32 Sdkfz221_Radixite = 90;
				inline constexpr int32 Sdkfz221_VehicleParts = 35;
				// Rapid fire quad 20mm flak half-track, priced just above the Sd.Kfz. 9 37mm.
				inline constexpr int32 Sdkfz7Flakvierling_Radixite = 120;
				inline constexpr int32 Sdkfz7Flakvierling_VehicleParts = 45;
				// BM-13 Katyusha: an unarmoured truck, but sixteen 132mm rockets per salvo at long artillery range.
				// Above the Panzerwerfer (ten 150mm rockets, medium range), below the Nebelwerfer TW team weapon.
				inline constexpr int32 BM13_Radixite = 450;
				inline constexpr int32 BM13_VehicleParts = 200;
				// GAZ-MM 72-K: an unarmoured light truck with one 25mm AA autocannon; above the Zil supply trucks,
				// just below the Sd.Kfz. 7/1 Flakvierling half-track.
				inline constexpr int32 GAZMM72K_Radixite = 110;
				inline constexpr int32 GAZMM72K_VehicleParts = 40;
				// Half-tracks of the Director of Shield, each priced from its nearest neighbour: the Zil trucks, the GAZ-MM 72-K,
				// the Sd.Kfz. 251 transport, the Puma and the Sd.Kfz. 7/1 Flakvierling.
				inline constexpr int32 ZiS42_Radixite = 90;
				inline constexpr int32 ZiS42_VehicleParts = 35;
				inline constexpr int32 ZiS42AA_Radixite = 130;
				inline constexpr int32 ZiS42AA_VehicleParts = 50;
				inline constexpr int32 M3Halftrack_Radixite = 130;
				inline constexpr int32 M3Halftrack_VehicleParts = 40;
				inline constexpr int32 SU57_Radixite = 190;
				inline constexpr int32 SU57_VehicleParts = 85;
				inline constexpr int32 M17_Radixite = 140;
				inline constexpr int32 M17_VehicleParts = 55;
			}

			namespace LightTanks
			{
				inline constexpr int32 Pz38t_Radixite = 250;
				inline constexpr int32 Pz38t_VehicleParts = 50;
				inline constexpr int32 Pz38t_R_Radixite = 375;
				inline constexpr int32 Pz38t_R_VehicleParts = 90;
				inline constexpr int32 Pz38t_RailGun_Radixite = 200;
				inline constexpr int32 Pz38t_RailGun_VehicleParts = 100;
				inline constexpr int32 PzIIF_Radixite = 200;
				inline constexpr int32 PzIIF_VehicleParts = 50;
				inline constexpr int32 PzIIFlame_Radixite = 200;
				inline constexpr int32 PzIIFlame_VehicleParts = 75;
				// Same 20mm as the Pz II F but sturdier, so it costs more.
				inline constexpr int32 PzIILuchs_Radixite = 240;
				inline constexpr int32 PzIILuchs_VehicleParts = 65;
				inline constexpr int32 PzIHarvester_Radixite = 300;
				inline constexpr int32 Sdkfz140_Radixite = 225;
				inline constexpr int32 Sdkfz140_VehicleParts = 70;
				inline constexpr int32 PzJager_Radixite = 100;
				inline constexpr int32 PzJager_VehicleParts = 30;
				inline constexpr int32 PzJagerLaser_Radixite = 100;
				inline constexpr int32 PzJagerLaser_VehicleParts = 45;
				inline constexpr int32 Marder_Radixite = 180;
				inline constexpr int32 Marder_VehicleParts = 80;
				inline constexpr int32 PzI15cm_Radixite = 220;
				inline constexpr int32 PzI15cm_VehicleParts = 120;
				inline constexpr int32 Hetzer_Radixite = 250;
				inline constexpr int32 Hetzer_VehicleParts = 125;
				// 105mm howitzer on a Pz II chassis: a step up from the Pz I 15cm, trained at the medium factory.
				inline constexpr int32 Wespe_Radixite = 275;
				inline constexpr int32 Wespe_VehicleParts = 120;
				// MS-1: the cheapest Soviet tank, below the BT-7 (Pz II F - 50 / - 10) and the T-26 (Pz II F).
				inline constexpr int32 MS1_Radixite = 125;
				inline constexpr int32 MS1_VehicleParts = 30;
			}

			namespace MediumTanks
			{
				inline constexpr int32 PzIIIJ_Radixite = 250;
				inline constexpr int32 PzIIIJ_VehicleParts = 100;
				inline constexpr int32 PzIIIAA_Radixite = 325;
				inline constexpr int32 PzIIIAA_VehicleParts = 125;
				inline constexpr int32 PzIIIJCommander_Radixite = 250;
				inline constexpr int32 PzIIIJCommander_VehicleParts = 100;
				inline constexpr int32 PzIIIM_Radixite = 400;
				inline constexpr int32 PzIIIM_VehicleParts = 200;
				// Medium hull and armour, so it costs more than the Pz I harvester.
				inline constexpr int32 T34Harvester_Radixite = 400;
				// Pz IV hull with twin saws and a conveyor: priced like the T-34 harvester.
				inline constexpr int32 PzIVHarvester_Radixite = 400;
				inline constexpr int32 PzIIIFlamm_Radixite = 400;
				inline constexpr int32 PzIIIFlamm_VehicleParts = 300;
				inline constexpr int32 PzIVG_Radixite = 400;
				inline constexpr int32 PzIVG_VehicleParts = 200;
				inline constexpr int32 PzIVH_Radixite = 500;
				inline constexpr int32 PzIVH_VehicleParts = 300;
				inline constexpr int32 PzIVRockets_Radixite = 600;
				inline constexpr int32 PzIVRockets_VehicleParts = 350;
				inline constexpr int32 PzIVF1_Radixite = 275;
				inline constexpr int32 PzIVF1_VehicleParts = 150;
				inline constexpr int32 PzIVF1Commander_Radixite = 275;
				inline constexpr int32 PzIVF1Commander_VehicleParts = 150;
				inline constexpr int32 Jaguar_Radixite = 400;
				inline constexpr int32 Jaguar_VehicleParts = 250;
				inline constexpr int32 Brumbar_Radixite = 550;
				inline constexpr int32 Brumbar_VehicleParts = 400;
				inline constexpr int32 Stug_Radixite = 300;
				inline constexpr int32 Stug_VehicleParts = 125;
				// Long 75mm tank destroyer: above the StuG and the Jaguar.
				inline constexpr int32 PzIV70_Radixite = 475;
				inline constexpr int32 PzIV70_VehicleParts = 250;
				inline constexpr int32 E25_Radixite = 375;
				inline constexpr int32 E25_VehicleParts = 150;
			}

			namespace HeavyTanks
			{
				inline constexpr int32 JagdPanther_Radixite = 600;
				inline constexpr int32 JagdPanther_VehicleParts = 300;
				inline constexpr int32 Maus_Radixite = 1500;
				inline constexpr int32 Maus_VehicleParts = 1000;
				inline constexpr int32 E100_Radixite = 1500;
				inline constexpr int32 E100_VehicleParts = 1000;
				inline constexpr int32 PantherG_Radixite = 600;
				inline constexpr int32 PantherG_VehicleParts = 350;
				inline constexpr int32 PanzerV_IV_Radixite = 900;
				inline constexpr int32 PanzerV_IV_VehicleParts = 400;
				inline constexpr int32 PanzerV_III_Radixite = 900;
				inline constexpr int32 PanzerV_III_VehicleParts = 400;
				inline constexpr int32 PantherD_Radixite = 600;
				inline constexpr int32 PantherD_VehicleParts = 350;
				inline constexpr int32 PantherII_Radixite = 900;
				inline constexpr int32 PantherII_VehicleParts = 600;
				inline constexpr int32 Tiger_Radixite = 900;
				inline constexpr int32 Tiger_VehicleParts = 450;
				inline constexpr int32 TigerRail_Radixite = 900;
				inline constexpr int32 TigerRail_VehicleParts = 700;
				inline constexpr int32 SturmTiger_Radixite = 1350;
				inline constexpr int32 SturmTiger_VehicleParts = 600;
				inline constexpr int32 KingTiger_Radixite = 1300;
				inline constexpr int32 KingTiger_VehicleParts = 650;
				inline constexpr int32 JagdTiger_Radixite = 1300;
				inline constexpr int32 JagdTiger_VehicleParts = 850;
				inline constexpr int32 Tiger105_Radixite = 1350;
				inline constexpr int32 Tiger105_VehicleParts = 700;
				// 128mm E-75: above the King Tiger and Tiger 105, below the Maus / E100.
				inline constexpr int32 E75_Radixite = 1450;
				inline constexpr int32 E75_VehicleParts = 850;
				// 88mm L/100 E-50: between the Panther II and the King Tiger.
				inline constexpr int32 E50_Radixite = 1150;
				inline constexpr int32 E50_VehicleParts = 600;
				// IS-6: above the IS-2, at the IS-3's price: faster, with slightly fewer hit points.
				inline constexpr int32 IS6_Radixite = 1300;
				inline constexpr int32 IS6_VehicleParts = 700;
				// IS-3: same gun and armour as the IS-6, so the same price.
				inline constexpr int32 IS3_Radixite = 1300;
				inline constexpr int32 IS3_VehicleParts = 700;
				// SMK: two turrets (76mm + 45mm) on a long slow hull; between the KV-1 and the IS-6.
				inline constexpr int32 SMK_Radixite = 1150;
				inline constexpr int32 SMK_VehicleParts = 650;
				// KV-3: the IS-2's hit points and protection, but slower and with the lighter ZiS-6; between the IS-1 and the IS-2.
				inline constexpr int32 KV3_Radixite = 1000;
				inline constexpr int32 KV3_VehicleParts = 600;
			}

			namespace Infantry
			{
				inline constexpr int32 Scavengers_Radixite = 250;
				inline constexpr int32 Jager_Radixite = 200;
				inline constexpr int32 SteelFistAssaultSquad_Radixite = 200;
				inline constexpr int32 SteelFistAssaultSquad_Metal = 0;
				inline constexpr int32 Gebirgsjagerin_Radixite = 200;
				inline constexpr int32 Vultures_Radixite = 525;
				inline constexpr int32 Vultures_Metal = 0;
				inline constexpr int32 SniperTeam_Radixite = 650;
				inline constexpr int32 SniperTeam_Metal = 0;
				inline constexpr int32 FeuerSturm_Radixite = 500;
				inline constexpr int32 FeuerSturm_Metal = 0;
				inline constexpr int32 SturmPionieren_Radixite = 400;
				inline constexpr int32 SturmPionieren_Metal = 0;
				inline constexpr int32 PanzerGrenadiere_Radixite = 675;
				inline constexpr int32 PanzerGrenadiere_Metal = 0;
				inline constexpr int32 SturmKommandos_Radixite = 800;
				inline constexpr int32 SturmKommandos_Metal = 0;
				inline constexpr int32 LightBringers_Radixite = 800;
				inline constexpr int32 LightBringers_Metal = 0;
				inline constexpr int32 IronStorm_Radixite = 700;
				inline constexpr int32 IronStorm_Metal = 0;
				inline constexpr int32 RailTroopers_Radixite = 750;
				inline constexpr int32 RailTroopers_Metal = 0;
				// Elite Scavengers: 5 scavengers with 33% more health, 3 STG 44s and 2 Panzerfausts. Between the
				// Scavengers (250) and the armoured Panzer Grenadiers (675 + 200); well below the Rail Troopers.
				inline constexpr int32 EliteScavengers_Radixite = 450;
				inline constexpr int32 EliteScavengers_Metal = 0;
				// Burrowers: given free on contact in the Berlin mission, never trained. The value only matters
				// where a squad's worth is read (refunds, score); set a little above the Scavengers.
				inline constexpr int32 Burrowers_Radixite = 300;
				// Warsaw Poles: pocket defenders and a gift to the player, never trained. Rifles = 5 people with SMGs and
				// rifles (Jager 200, Scavengers 250); Support = MG 34, PIAT and 3 rifles (LMG squad 300).
				inline constexpr int32 PolRifles_Radixite = 225;
				inline constexpr int32 PolSupport_Radixite = 325;
				// Red Spine: 3 light mech walkers (Etasphere01) with MP46s. Priced like the elite squads it matches
				// in total health (Iron Storm 700 + 300, Panzer Grenadiers 675 + 200), below the heavier walkers.
				inline constexpr int32 RedSpine_Radixite = 650;
				inline constexpr int32 RedSpine_Metal = 0;
				// Fels Krieger: 3 medium mech walkers (Etasphere07) with Ripper Guns. A third more health per walker
				// than the Red Spine and a heavier gun, so about a third more expensive.
				inline constexpr int32 FelsKrieger_Radixite = 850;
				inline constexpr int32 FelsKrieger_Metal = 0;
			}

			namespace TeamWeapons
			{
				inline constexpr int32 LmgSquad_Radixite = 300;
				inline constexpr int32 PaK38_Radixite = 250;
				inline constexpr int32 PaK38_Metal = 180;
				inline constexpr int32 Rus53K_45mm_Radixite = 450;
				inline constexpr int32 Rus53K_45mm_Metal = 180;
				inline constexpr int32 PaK40_Radixite = 450;
				inline constexpr int32 PaK40_Metal = 180;
				inline constexpr int32 GrW42_80mm_Radixite = 225;
				inline constexpr int32 GrW42_80mm_Metal = 140;
				// Both Soviet mortar squads (80 mm and 120 mm).
				inline constexpr int32 RusMortar_Radixite = 425;
				inline constexpr int32 RusMortar_Metal = 140;
				inline constexpr int32 Flak37mm_Radixite = 200;
				inline constexpr int32 Flak37mm_Metal = 120;
				inline constexpr int32 Flak88mm_Radixite = 500;
				inline constexpr int32 Flak88mm_Metal = 220;
				inline constexpr int32 LefH18_Radixite = 600;
				inline constexpr int32 LefH18_Metal = 260;
				inline constexpr int32 Morser210mm_Radixite = 800;
				inline constexpr int32 Morser210mm_Metal = 410;
				inline constexpr int32 RusB4_203mm_Radixite = 900;
				inline constexpr int32 RusB4_203mm_Metal = 450;
				inline constexpr int32 RusML20_152mm_Radixite = 700;
				inline constexpr int32 RusML20_152mm_Metal = 350;
				inline constexpr int32 RusBS3_100mm_Radixite = 550;
				inline constexpr int32 RusBS3_100mm_Metal = 240;
				inline constexpr int32 SFH18_150mm_Radixite = 750;
				inline constexpr int32 SFH18_150mm_Metal = 350;
				inline constexpr int32 Nebelwerfer_Radixite = 600;
				inline constexpr int32 Nebelwerfer_Metal = 260;
			}

			namespace Aircraft
			{
				inline constexpr int32 Bf109_Radixite = 600;
				inline constexpr int32 Bf109_VehicleParts = 225;
				inline constexpr int32 Ju87_Radixite = 600;
				inline constexpr int32 Ju87_VehicleParts = 250;
				inline constexpr int32 Me410_Radixite = 800;
				inline constexpr int32 Me410_VehicleParts = 300;
				inline constexpr int32 Ju390B_Radixite = 1000;
				inline constexpr int32 Ju390B_VehicleParts = 400;
				inline constexpr int32 PE8_Radixite = 1000;
				inline constexpr int32 PE8_VehicleParts = 400;
				inline constexpr int32 PE2_Radixite = 800;
				inline constexpr int32 PE2_VehicleParts = 300;
				inline constexpr int32 Horten229_Radixite = 700;
				inline constexpr int32 Horten229_VehicleParts = 275;
				inline constexpr int32 Sturmovic_Radixite = 700;
				inline constexpr int32 Sturmovic_VehicleParts = 275;
				inline constexpr int32 Yak_Radixite = 600;
				inline constexpr int32 Yak_VehicleParts = 225;
				inline constexpr int32 MiG21_Radixite = 850;
				inline constexpr int32 MiG21_VehicleParts = 325;
				inline constexpr int32 Su2_Radixite = 750;
				inline constexpr int32 Su2_VehicleParts = 300;
				inline constexpr int32 Su2Attack_Radixite = 800;
				inline constexpr int32 Su2Attack_VehicleParts = 300;
			}

			// ----------------------------------
			// ------ Infantry Costs ------------
			// ----------------------------------
			namespace InfantryCosts
			{
				inline constexpr float InfantryCostMlt = 1.f;
				// Ger -- Basic infantry
				inline constexpr int32 ScavengersRadixiteCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(250 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 JagerRadixiteCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(200 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 BasicSniperRadixiteCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(200 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 ArmoredInfantryRadixiteCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(325 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 ArmoredInfantryMetalCost = 0;
				// Rus -- Basic Infantry
				inline constexpr int32 HazmatEngineersRadixiteCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(300 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 MosinSquadRadixiteCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(200 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 PTRS_SquadRadixiteCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(300 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 DyakonovSquadRadixiteCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(300 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 KorovinAssaultSquadRadixiteCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(325 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 KorovinAssaultSquadMetalCost = 0;
				inline constexpr int32 ROKS3PPSHSquadRadixiteCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(350 * GameCostMlt * InfantryCostMlt));
				// Ger -- Armory unlocked infantry
				inline constexpr int32 VulturesFg42RadixiteCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(525 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 VulturesFg42MetalCost = 0;
				inline constexpr int32 SniperTeamRadixiteCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(650 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 SniperTeamMetalCost = 0;
				// Ger -- T2 Infantry Costs
				inline constexpr int32 T2FeuerStormRadixiteCosts = RoundToNearestMultipleOfFive(
					static_cast<int32>(500 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 T2FeuerStormMetalCosts = 0;
				inline constexpr int32 T2SturmPioneerRadixiteCosts = RoundToNearestMultipleOfFive(
					static_cast<int32>(400 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 T2SturmPioneerMetalCosts = 0;
				// Rus --- T2 Infantry costs
				inline constexpr int32 T2RedHammerRadixiteCosts = RoundToNearestMultipleOfFive(
					static_cast<int32>(375 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 T2RedHammerMetalCosts = 0;
				inline constexpr int32 T2ToxicGuardRadixiteCosts = RoundToNearestMultipleOfFive(
					static_cast<int32>(450 * GameCostMlt * InfantryCostMlt));
				// Ger -- Elite infantry costs
				inline constexpr int32 PanzerGrenadierRadixiteCosts = RoundToNearestMultipleOfFive(
					static_cast<int32>(675 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 PanzerGrenadierMetalCosts = 0;
				inline constexpr int32 SturmkommandoRadixiteCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(800 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 SturmkommandoMetalCost = 0;
				inline constexpr int32 LightBringersRadixiteCosts = RoundToNearestMultipleOfFive(
					static_cast<int32>(800 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 LightBringersMetalCosts = 0;
				inline constexpr int32 EliteInfantryRadixiteCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(700 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 EliteInfantryMetalCost = 0;

				inline constexpr int32 GhostOfStalingradRadixiteCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(1000 * GameCostMlt * InfantryCostMlt));

				inline constexpr int32 EliteRusCyborgAtRadixiteCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(1000 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 EliteRusCyborgAtMetalCost = 0;

				inline constexpr int32 EliteRusCyborgFedrovRadixiteCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(700 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 EliteRusCyborgFedrovMetalCost = 0;

				inline constexpr int32 CortextOfficerRadixiteCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(1000 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 CortextOfficerMetalCost = 0;

				// Team weapon squad costs.
				inline constexpr int32 MachineGunTeamWeaponRadixiteCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(300 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 AntiTankGunTeamWeaponRadixiteCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(450 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 AntiTankGunTeamWeaponMetalCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(180 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 MortarTeamWeaponRadixiteCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(425 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 MortarTeamWeaponMetalCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(140 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 FlakTeamWeaponRadixiteCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(500 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 FlakTeamWeaponMetalCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(220 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 ArtilleryTeamWeaponRadixiteCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(600 * GameCostMlt * InfantryCostMlt));
				inline constexpr int32 ArtilleryTeamWeaponMetalCost = RoundToNearestMultipleOfFive(
					static_cast<int32>(260 * GameCostMlt * InfantryCostMlt));
			}

			namespace EnergySupplies
			{
				inline constexpr int32 HqEnergySupply = 25;
				inline constexpr int32 T1EnergyBuildingSupply = 20;
				inline constexpr int32 T1ResourceStorageBuildingSupply = -10;
				inline constexpr int32 T1BarracksSupply = -15;
				inline constexpr int32 T1MechanizedDepotSupply = -15;
				inline constexpr int32 T1VehicleFactorySupply = -30;
				inline constexpr int32 T2VehicleFactorySupply = -50;
				inline constexpr int32 T2CommunicationCenterSupply = -40;
				inline constexpr int32 T2ArmorySupply = -15;
				inline constexpr int32 T2TrainingCenterSupply = -20;
				inline constexpr int32 T2AirPadSupply = -40;
				inline constexpr int32 T3ExperimentalUnitsFactorySupply = -60;
			}

			// ----------------------------------
			// ------ Nomadic Costs -------------
			// ----------------------------------
			inline constexpr int32 NomadicSolarFarmRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(200 * GameCostMlt));
			inline constexpr int32 NomadicSolarFarmMetalCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(100 * GameCostMlt));

			inline constexpr int32 T1StorageBuildingRadixite = RoundToNearestMultipleOfFive(
				static_cast<int32>(250 * GameCostMlt));
			inline constexpr int32 T1StorageBuildingMetal = RoundToNearestMultipleOfFive(
				static_cast<int32>(125 * GameCostMlt));

			inline constexpr int32 NomadicBarracksRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(300 * GameCostMlt));
			inline constexpr int32 NomadicBarracksMetalCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(150 * GameCostMlt));

			inline constexpr int32 NomadicMechanizedDepotRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(350 * GameCostMlt));
			inline constexpr int32 NomadicMechanizedDepotMetalCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(200 * GameCostMlt));
			inline constexpr int32 NomadicMechanizedDepotVehiclePartsCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(50 * GameCostMlt));

			inline constexpr int32 NomadicT1VehicleFactoryRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(500 * GameCostMlt));
			inline constexpr int32 NomadicT1VehicleFactoryMetalCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(250 * GameCostMlt));\

			// --------------- T2 Nomadic Costs ---------------
			inline constexpr int32 NomadicT2CommunicationCenterRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(600 * GameCostMlt));
			inline constexpr int32 NomadicT2CommunicationCenterMetalCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(300 * GameCostMlt));
			inline constexpr int32 NomadicT2ArmoryRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(350 * GameCostMlt));
			inline constexpr int32 NomadicT2ArmoryMetalCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(250 * GameCostMlt));

			inline constexpr int32 NomadicT2MedFactoryRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(600 * GameCostMlt));
			inline constexpr int32 NomadicT2MedFactoryMetalCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(400 * GameCostMlt));

			inline constexpr int32 NomadicT2AirbaseRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(800 * GameCostMlt));
			inline constexpr int32 NomadicT2AirbaseMetalCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(500 * GameCostMlt));

			inline constexpr int32 NomadicT3ExperimentalUnitsFactoryRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(1000 * GameCostMlt));
			inline constexpr int32 NomadicT3ExperimentalUnitsFactoryMetalCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(500 * GameCostMlt));

			// ----------------------------------
			// ------ BXP Costs -----------------
			// ----------------------------------
			inline constexpr int32 BxpT1DefensiveRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(140 * GameCostMlt));
			inline constexpr int32 BxpT1DefensiveMetalCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(80 * GameCostMlt));
			inline constexpr int32 BxpT1UtilityRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(80 * GameCostMlt));
			inline constexpr int32 BxpT1UtilityMetalCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(40 * GameCostMlt));
			inline constexpr int32 BxpT2DefensiveRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(250 * GameCostMlt));
			inline constexpr int32 BxpT2DefensiveMetalCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(150 * GameCostMlt));
			inline constexpr int32 BxpT2BunkerRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(400 * GameCostMlt));
			inline constexpr int32 BxpT2BunkerMetalCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(200 * GameCostMlt));


			inline constexpr int32 HeavyBunkerRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(1200 * GameCostMlt));
			inline constexpr int32 HeavyBunkerMetalCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(750 * GameCostMlt));

			namespace Nomadics
			{
				inline constexpr int32 GerHq_Radixite = 100;
				inline constexpr int32 GerHq_VehicleParts = 100;
				inline constexpr int32 GerGammaFacility_Radixite = 500;
				inline constexpr int32 GerGammaFacility_Metal = 200;
				inline constexpr int32 GerRefinery_Radixite = 700;
				inline constexpr int32 GerRefinery_Metal = 300;
				inline constexpr int32 GerMetalVault_Radixite = 700;
				inline constexpr int32 GerMetalVault_Metal = 300;
				inline constexpr int32 GerBarracks_Radixite = 500;
				inline constexpr int32 GerBarracks_Metal = 200;
				inline constexpr int32 GerMechanizedDepot_Radixite = 700;
				inline constexpr int32 GerMechanizedDepot_Metal = 300;
				inline constexpr int32 GerLightSteelForge_Radixite = 800;
				inline constexpr int32 GerLightSteelForge_Metal = 400;
				inline constexpr int32 GerCommunicationCenter_Radixite = 1200;
				inline constexpr int32 GerCommunicationCenter_Metal = 600;
				inline constexpr int32 GerArmory_Radixite = 1000;
				inline constexpr int32 GerArmory_Metal = 500;
				inline constexpr int32 GerMedTankFactory_Radixite = 1200;
				inline constexpr int32 GerMedTankFactory_Metal = 600;
				inline constexpr int32 GerTrainingCentre_Radixite = 0;
				inline constexpr int32 GerTrainingCentre_Metal = 0;
				inline constexpr int32 GerAirbase_Radixite = 1200;
				inline constexpr int32 GerAirbase_Metal = 600;
				inline constexpr int32 GerExperimentalUnitsFactory_Radixite = 1600;
				inline constexpr int32 GerExperimentalUnitsFactory_Metal = 800;
			}

			namespace Bxps
			{
				inline constexpr int32 Ger37mmFlak_Radixite = 140;
				inline constexpr int32 Ger37mmFlak_Metal = 80;
				inline constexpr int32 Ger88mmFlak_Radixite = 420;
				inline constexpr int32 Ger88mmFlak_Metal = 320;
				inline constexpr int32 SolarSmall_Radixite = 80;
				inline constexpr int32 SolarSmall_Metal = 40;
				inline constexpr int32 SolarLarge_Radixite = 155;
				inline constexpr int32 SolarLarge_Metal = 90;
				inline constexpr int32 GerPak38_Radixite = 250;
				inline constexpr int32 GerPak38_Metal = 150;
				inline constexpr int32 GerFlakBunker_Radixite = 1600;
				inline constexpr int32 GerFlakBunker_Metal = 1500;
				inline constexpr int32 GerLeFH150mm_Radixite = 450;
				inline constexpr int32 GerLeFH150mm_Metal = 225;
				inline constexpr int32 Ger37mmCaptureBunker_Radixite = 700;
				inline constexpr int32 Ger37mmCaptureBunker_Metal = 300;
				inline constexpr int32 GerTurretCaptureBunker_Radixite = 700;
				inline constexpr int32 GerTurretCaptureBunker_Metal = 300;
				inline constexpr int32 GerRefConverter_Radixite = 200;
				inline constexpr int32 GerRefConverter_Metal = 100;
				inline constexpr int32 GerRefKaskade_Radixite = 300;
				inline constexpr int32 GerRefKaskade_Metal = 200;
				inline constexpr int32 GerRefFlakStand_Radixite = 420;
				inline constexpr int32 GerRefFlakStand_Metal = 220;
				inline constexpr int32 GerMetalVaultSmelter_Radixite = 250;
				inline constexpr int32 GerMetalVaultSmelter_Metal = 100;
				inline constexpr int32 GerBarracksRadixReactor_Radixite = 200;
				inline constexpr int32 GerBarracksRadixReactor_Metal = 200;
				inline constexpr int32 GerBarracksFuelCell_Radixite = 150;
				inline constexpr int32 GerBarracksFuelCell_Metal = 150;
				inline constexpr int32 GerHQHarvester_Radixite = 300;
				inline constexpr int32 GerHQHarvester_Metal = 150;
				inline constexpr int32 GerHQRadar_Radixite = 200;
				inline constexpr int32 GerHQRadar_Metal = 180;
				inline constexpr int32 GerHQPlatform_Radixite = 150;
				inline constexpr int32 GerHQPlatform_Metal = 75;
				inline constexpr int32 GerHQTower_Radixite = 200;
				inline constexpr int32 GerHQTower_Metal = 75;
				inline constexpr int32 GerHQLaser_Radixite = 450;
				inline constexpr int32 GerHQLaser_Metal = 150;
				inline constexpr int32 GerHQRepairBay_Radixite = 300;
				inline constexpr int32 GerHQRepairBay_Metal = 150;
				inline constexpr int32 GerLFactoryRadixiteReactor_Radixite = 300;
				inline constexpr int32 GerLFactoryRadixiteReactor_Metal = 300;
				inline constexpr int32 GerForgeSchreckFrame_Radixite = 380;
				inline constexpr int32 GerForgeSchreckFrame_Metal = 220;
				inline constexpr int32 GerLFactoryFuelStorage_Radixite = 200;
				inline constexpr int32 GerLFactoryFuelStorage_Metal = 200;
				inline constexpr int32 RusFactory_Radixite = 2000;
				inline constexpr int32 RusFactory_Metal = 1000;
				inline constexpr int32 GerMarderStugFactory_Radixite = 2000;
				inline constexpr int32 GerMarderStugFactory_Metal = 1000;
				inline constexpr int32 RusPlatformFactory_Radixite = 3500;
				inline constexpr int32 RusPlatformFactory_Metal = 1750;
				inline constexpr int32 RusAssemblyYard_Radixite = 3500;
				inline constexpr int32 RusAssemblyYard_Metal = 1750;
				inline constexpr int32 RusResearchCenter_Radixite = 750;
				inline constexpr int32 RusResearchCenter_Metal = 370;
				inline constexpr int32 RusCoolingTowers_Radixite = 750;
				inline constexpr int32 RusCoolingTowers_Metal = 370;
				inline constexpr int32 RusBarracks_Radixite = 210;
				inline constexpr int32 RusBarracks_Metal = 120;
				inline constexpr int32 RusBunkerMG_Radixite = 180;
				inline constexpr int32 RusBunkerMG_Metal = 100;
				inline constexpr int32 RusGuardTower_Radixite = 250;
				inline constexpr int32 RusGuardTower_Metal = 140;
				inline constexpr int32 RusBoforsPosition_Radixite = 280;
				inline constexpr int32 RusBoforsPosition_Metal = 160;
				inline constexpr int32 RusWall_Radixite = 140;
				inline constexpr int32 RusWall_Metal = 160;
				inline constexpr int32 RusAmmoStorage_Radixite = 140;
				inline constexpr int32 RusAmmoStorage_Metal = 80;
				inline constexpr int32 RusFuelStorage1_Radixite = 140;
				inline constexpr int32 RusFuelStorage1_Metal = 80;
				inline constexpr int32 RusFuelStorage2_Radixite = 280;
				inline constexpr int32 RusFuelStorage2_Metal = 160;
				inline constexpr int32 RusBunker05_Radixite = 600;
				inline constexpr int32 RusBunker05_Metal = 400;
				inline constexpr int32 RusBunker05WithTurrets_Radixite = 1000;
				inline constexpr int32 RusBunker05WithTurrets_Metal = 650;
				inline constexpr int32 RusBunker02ZIS_Radixite = 1200;
				inline constexpr int32 RusBunker02ZIS_Metal = 750;
				inline constexpr int32 RusBunker02_204MM_Radixite = 1800;
				inline constexpr int32 RusBunker02_204MM_Metal = 980;
				inline constexpr int32 RusLongCamoBunker_Radixite = 400;
				inline constexpr int32 RusLongCamoBunker_Metal = 220;
				inline constexpr int32 RusDomeBunker_Radixite = 520;
				inline constexpr int32 RusDomeBunker_Metal = 240;
				inline constexpr int32 RusB4HowitzerPit_Radixite = 1600;
				inline constexpr int32 RusB4HowitzerPit_Metal = 900;
				// The Shield rail guns: as in UShieldRailSettings::PlayerPrices, which is what a player pays.
				inline constexpr int32 RusRailTurret180_Radixite = 1000;
				inline constexpr int32 RusRailTurret180_Metal = 500;
				inline constexpr int32 RusRailB4Mound_Radixite = 900;
				inline constexpr int32 RusRailB4Mound_Metal = 500;
				inline constexpr int32 RusRailKatyusha_Radixite = 900;
				inline constexpr int32 RusRailKatyusha_Metal = 450;
				inline constexpr int32 RusRailBarrelThrower_Radixite = 500;
				inline constexpr int32 RusRailBarrelThrower_Metal = 300;
				inline constexpr int32 RusDShKPit_Radixite = 240;
				inline constexpr int32 RusDShKPit_Metal = 120;
				inline constexpr int32 RusAmpulometPit_Radixite = 280;
				inline constexpr int32 RusAmpulometPit_Metal = 140;
				inline constexpr int32 Rus53KPit_Radixite = 320;
				inline constexpr int32 Rus53KPit_Metal = 180;
				inline constexpr int32 Rus53KSectorPit_Radixite = 260;
				inline constexpr int32 Rus53KSectorPit_Metal = 140;
				inline constexpr int32 RusML20Pit_Radixite = 1250;
				inline constexpr int32 RusML20Pit_Metal = 700;
				inline constexpr int32 RusBS3Pit_Radixite = 650;
				inline constexpr int32 RusBS3Pit_Metal = 320;
				inline constexpr int32 GerPak40Pit_Radixite = 700;
				inline constexpr int32 GerPak40Pit_Metal = 300;
				inline constexpr int32 GerLeFH18Pit_Radixite = 900;
				inline constexpr int32 GerLeFH18Pit_Metal = 500;
				inline constexpr int32 GerSFH18Pit_Radixite = 1200;
				inline constexpr int32 GerSFH18Pit_Metal = 600;
				inline constexpr int32 GerFlak37Pit_Radixite = 500;
				inline constexpr int32 GerFlak37Pit_Metal = 250;
				inline constexpr int32 GerPuppchenPit_Radixite = 400;
				inline constexpr int32 GerPuppchenPit_Metal = 150;
				inline constexpr int32 GerPanzerschreckPit_Radixite = 250;
				inline constexpr int32 GerPanzerschreckPit_Metal = 60;
				inline constexpr int32 GerTwinMG42Pit_Radixite = 320;
				inline constexpr int32 GerTwinMG42Pit_Metal = 140;
				inline constexpr int32 GerCommObservationPost_Radixite = 250;
				inline constexpr int32 GerCommObservationPost_Metal = 150;
				inline constexpr int32 GerCommMG42Nests_Radixite = 360;
				inline constexpr int32 GerCommMG42Nests_Metal = 160;
				inline constexpr int32 GerCommRequisitionOffice_Radixite = 300;
				inline constexpr int32 GerCommRequisitionOffice_Metal = 180;
				// While the player has a Requisition office, field defenses cost this fraction of their price.
				inline constexpr float GerCommRequisitionOfficeFieldDefenseCostMlt = 0.75f;
				inline constexpr int32 GerCommCipherRoom_Radixite = 400;
				inline constexpr int32 GerCommCipherRoom_Metal = 220;
				// While the player has a Cipher room, commander abilities recharge in this fraction of their cooldown.
				inline constexpr float GerCommCipherRoomGlobalAbilityCooldownMlt = 0.8f;
				// Strike Division round 2026-11-17 (mechanized depot and barracks origin expansions).
				inline constexpr int32 GerMechDepotRadioVan_Radixite = 320;
				inline constexpr int32 GerMechDepotRadioVan_Metal = 180;
				inline constexpr int32 GerMechDepotWurfrahmenShop_Radixite = 360;
				inline constexpr int32 GerMechDepotWurfrahmenShop_Metal = 220;
				// Medium tank factory Schuerzen rack: trained tanks get add-on skirt armour (USchuerzenRackBonusSubsystem).
				inline constexpr int32 GerMedFactorySchuerzenRack_Radixite = 380;
				inline constexpr int32 GerMedFactorySchuerzenRack_Metal = 260;
				// Experimental units factory Pantherturm: a Panther D turret (KwK 42 L/70) on a raised concrete casemate,
				// a heavy anti-armour concrete emplacement like the breakthrough Flak 88 bunker.
				inline constexpr int32 GerExperimentalPantherturm_Radixite = 900;
				inline constexpr int32 GerExperimentalPantherturm_Metal = 450;
				// Gamma Facility Radixite cannon: artillery with a fixed arc, below the Pantherturm.
				inline constexpr int32 GerGammaRadixiteCannon_Radixite = 700;
				inline constexpr int32 GerGammaRadixiteCannon_Metal = 350;
				// While the player has a Wurfrahmen shop, Panzerwerfers reload in this fraction of their reload time.
				inline constexpr float GerMechDepotWurfrahmenShopPanzerwerferReloadMlt = 0.75f;
				// Priced like the Schreck frame: a crewed origin defence on a raised deck.
				inline constexpr int32 GerBarracksSniperLoft_Radixite = 340;
				inline constexpr int32 GerBarracksSniperLoft_Metal = 160;
				inline constexpr int32 GerRailPakBunker_Radixite = 900;
				inline constexpr int32 GerRailPakBunker_Metal = 500;
				// Breakthrough concrete bunkers (user pick 2026-11-20).
				inline constexpr int32 GerFlak88Bunker_Radixite = 1500;
				inline constexpr int32 GerFlak88Bunker_Metal = 800;
				inline constexpr int32 GerFlakvierlingBunker_Radixite = 600;
				inline constexpr int32 GerFlakvierlingBunker_Metal = 350;
				inline constexpr int32 GerPZ38TBunker_Radixite = 600;
				inline constexpr int32 GerPZ38TBunker_Metal = 350;
				inline constexpr int32 GerFlak88Pit_Radixite = 1200;
				inline constexpr int32 GerFlak88Pit_Metal = 600;
				inline constexpr int32 GerMortarPit_Radixite = 340;
				inline constexpr int32 GerMortarPit_Metal = 160;
				// Supply crane yard: placeholder price (not balanced), below the Gamma Facility that unlocks it.
				inline constexpr int32 GerSupplyCrane_Radixite = 400;
				inline constexpr int32 GerSupplyCrane_Metal = 150;
				// Per trench piece of any length (caps and junctions too): paid when its digging starts.
				inline constexpr int32 GerFieldTrench_RadixitePerPiece = 50;
				// Per 4 m piece of the HQ's barbed wire line: paid when it is strung.
				inline constexpr int32 GerBarbedWireLine_RadixitePerPiece = 20;
				// Per hedgehog of the HQ's hedgehog row (one every 3 m): paid when it is set.
				inline constexpr int32 GerHedgehogLine_RadixitePerPiece = 30;
				// Trench positions, set onto a built trench piece and paid at once. MG 42 and Panzerschreck are the
				// owner's prices; mortar and observation post are placeholders (not balanced).
				inline constexpr int32 GerTrenchMG42_Radixite = 100;
				inline constexpr int32 GerTrenchPanzerschreck_Radixite = 200;
				inline constexpr int32 GerTrenchMortar_Radixite = 150;
				inline constexpr int32 GerTrenchObservation_Radixite = 75;
				inline constexpr int32 Rus120MortarPit_Radixite = 480;
				inline constexpr int32 Rus120MortarPit_Metal = 240;
			}

			// ----------------------------------
			// ------ Aircraft Costs-----------------
			// ----------------------------------
			inline constexpr int32 FighterRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(600 * GameCostMlt));
			inline constexpr int32 FighterVehiclePartsCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(225 * GameCostMlt));
			inline constexpr int32 AttackAircraftRadixiteCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(800 * GameCostMlt));
			inline constexpr int32 AttackAircraftVehiclePartsCost = RoundToNearestMultipleOfFive(
				static_cast<int32>(300 * GameCostMlt));
		}

		namespace Ranges
		{
			// How much further weapon trace is allowed to fly than its range; flight range = weapon range * this mlt.
			inline constexpr float TraceSimulationRangeMlt = 2.25f;
			// Ground weapons engaging an aircraft reach this much further than their range (altitude + flight paths).
			// Applied to the aircraft search, the in-range check and the shot's flight range; never to the weapon's
			// own range so the range shown to the player stays the ground range.
			inline constexpr float AntiAirRangeMlt = 4.f;
			inline constexpr float GameRangeMlt = 0.4f;
			// Range boost for every weapon that is not artillery (small arms, cannons, lasers, flame, aircraft guns).
			// Literal ranges outside this namespace multiply by it too.
			inline constexpr float DirectFireRangeMlt = 1.1f;
			// Range boost for mortars, rocket artillery, howitzers and arcing guns; the *ArtilleryRange constants.
			inline constexpr float ArtilleryRangeMlt = 1.1f;
			inline constexpr float BasicSmallArmsRange = RoundToNearestMultipleOfFive(
				8000.f * GameRangeMlt * DirectFireRangeMlt);
			inline constexpr float SmallArmsRifleRange = RoundToNearestMultipleOfFive(
				8400.f * GameRangeMlt * DirectFireRangeMlt);
			inline constexpr float SmallArmsSniperRange = RoundToNearestMultipleOfFive(
				8700.f * GameRangeMlt * DirectFireRangeMlt);
			inline constexpr float AircraftSmallArmsRange = RoundToNearestMultipleOfFive(8000 * DirectFireRangeMlt);

			inline constexpr float LightCannonRange = RoundToNearestMultipleOfFive(
				8700.f * GameRangeMlt * DirectFireRangeMlt);
			inline constexpr float LightAssaultCannonRange = RoundToNearestMultipleOfFive(
				9800.f * GameRangeMlt * DirectFireRangeMlt);
			inline constexpr float MediumCannonRange = RoundToNearestMultipleOfFive(
				9200.f * GameRangeMlt * DirectFireRangeMlt);
			inline constexpr float MediumAssaultCannonRange = RoundToNearestMultipleOfFive(
				10600.f * GameRangeMlt * DirectFireRangeMlt);
			inline constexpr float HeavyCannonRange = RoundToNearestMultipleOfFive(
				9200.f * GameRangeMlt * DirectFireRangeMlt);
			inline constexpr float HeavyAssaultCannonRange = RoundToNearestMultipleOfFive(
				10600.f * GameRangeMlt * DirectFireRangeMlt);

			// Medium artillery range ~105 mm howitzers
			inline constexpr float LightArtilleryRange = RoundToNearestMultipleOfFive(
				14000.f * GameRangeMlt * ArtilleryRangeMlt);
			inline constexpr float MediumArtilleryRange = 17000.f * GameRangeMlt * ArtilleryRangeMlt;
			inline constexpr float HeavyArtilleryRange = 19000.f * GameRangeMlt * ArtilleryRangeMlt;

			// Static artillery range  /  howitzers
			inline constexpr float HowitzerArtilleryRange = 22000.f * GameRangeMlt * ArtilleryRangeMlt;
			inline constexpr float RailwayArtilleryRange = 30000.f * GameRangeMlt * ArtilleryRangeMlt;

			// Laser weapons; MediumCannonRange already carries DirectFireRangeMlt.
			inline constexpr float MediumLaserWeaponRange = RoundToNearestMultipleOf(MediumCannonRange * 1.2f, 100);

			// Flame weapons
			inline constexpr float LightFlameRange = RoundToNearestMultipleOf(
				1800 * GameRangeMlt * DirectFireRangeMlt, 5);
			inline constexpr float MediumFlameRange = RoundToNearestMultipleOf(
				3000 * GameRangeMlt * DirectFireRangeMlt, 5);
		}

		// Ground weapons aim ahead of a moving aircraft (FWeaponTargetingData::GetAircraftLeadAimLocation).
		// Only aircraft targets pay for it; RTS.AntiAir.LeadAim 0 turns it off for A/B tests.
		namespace AntiAirLeadAim
		{
			// Turrets refresh their aim every 0.3 s and fire along that direction until the next refresh; aiming
			// half an interval further ahead centres the error of the shots in between on the aircraft.
			inline constexpr float AimRefreshCompensationSeconds = 0.15f;
			// Caps the lead so an aircraft far away or turning hard does not drag the aim far off its path.
			inline constexpr float MaxLeadSeconds = 1.5f;
			// Share of the full lead a gunner aims ahead, from a weapon of accuracy 0 to one of accuracy 100. Below
			// 1 so anti-air keeps missing some shots: a perfect lead would multiply its damage.
			inline constexpr float MinLeadFraction = 0.7f;
			inline constexpr float MaxLeadFraction = 0.95f;
			// Aircraft velocity is measured from positions sampled at the aim refreshes; closer samples are skipped.
			inline constexpr float MinVelocitySampleSeconds = 0.05f;
			// A sample older than this says little about how the aircraft flies now; the estimate restarts from the
			// aircraft's movement velocity instead.
			inline constexpr float MaxVelocitySampleAgeSeconds = 1.f;
			// Weight of the newest measured velocity against the previous estimate (1 = no smoothing).
			inline constexpr float NewVelocitySampleWeight = 0.6f;
			// Passes of time of flight -> predicted point -> time of flight; two are within centimetres at these
			// shell and aircraft speeds.
			inline constexpr int32 InterceptPasses = 2;
		}

		namespace VisionRadii
		{
			namespace BuildingVision
			{
				inline constexpr float BuildRadiusToVisionRadius = 1.222;
				// Originally the build radius for hq was 4500 for which 5500 is a good vision radius.
				inline constexpr float HQVisionRadius = BuildingRadii::HQBuildingRadius * BuildRadiusToVisionRadius;
				inline constexpr float T1BuildingVisionRadius = 2000.f * BuildRadiusToVisionRadius;
				inline constexpr float T2BuildingVisionRadius = 3000.f * BuildRadiusToVisionRadius;
			}

			namespace BxpVision
			{
				// Like light tanks.
				inline constexpr float T1BxpVisionRadius = 4000.f;
				// like medium tanks.
				inline constexpr float T2BxpVisionRadius = 4500.f;
				inline constexpr float MegaBunkerVisionRadius = 10000.f;
				// The radio van's 12 m aerial tower: twice a medium tank's sight, so clearly above the Communication
				// Center's observation post (T2BxpVisionRadius); below the mega bunker.
				inline constexpr float GerMechDepotRadioVanVisionRadius = 9000.f;
				// The sniper loft's deck: a scope on a raised post, so it sees most of the Kar98k sniper's reach
				// (SmallArmsSniperRange) by itself; above every team weapon.
				inline constexpr float GerBarracksSniperLoftVisionRadius = 8000.f;
			}

			namespace UnitVision
			{
				// Sight boost applied to every unit's vision radius; buildings and expansions keep theirs.
				inline constexpr float UnitVisionMlt = 1.1f;

				inline constexpr float T1TankVisionRadius = 4000.f * UnitVisionMlt;
				inline constexpr float OpenTopVehicleVisionRadius = 4800.f * UnitVisionMlt;
				inline constexpr float ArmoredCarVisionRadius = 5500 * UnitVisionMlt;
				inline constexpr float T2TankVisionRadius = 4500.f * UnitVisionMlt;
				inline constexpr float T3TankVisionRadius = 5000.f * UnitVisionMlt;
				inline constexpr float SuperHeavyTankVision = 5000.f * UnitVisionMlt;
				inline constexpr float TrainVisionRadius = 12000.f * UnitVisionMlt;

				inline constexpr float InfantryVisionRadius = 4500.f * UnitVisionMlt;
				inline constexpr float MachineGunTeamWeaponVisionRadius = 5000.f * UnitVisionMlt;
				inline constexpr float AntiTankGunTeamWeaponVisionRadius = 5800.f * UnitVisionMlt;
				inline constexpr float MortarTeamWeaponVisionRadius = 6500.f * UnitVisionMlt;
				inline constexpr float FlakTeamWeaponVisionRadius = 6200.f * UnitVisionMlt;
				inline constexpr float ArtilleryTeamWeaponVisionRadius = 7000.f * UnitVisionMlt;
				inline constexpr float AircraftVisionRadius = 12000.f * UnitVisionMlt;
			}
		}

		namespace Repair
		{
			inline constexpr float RepairTickInterval = 0.5;
			inline constexpr float RepairPower4UnitSquadIn10Seconds = 300.f;
			// We assume a 4 unit sq can repair 300 hp in 10 seconds. -> 30/sec = 15/ 4repairticks.
			inline constexpr float HpRepairedPerTick = RepairPower4UnitSquadIn10Seconds / 4.f / 10.f / (1 /
				RepairTickInterval);
		}

		namespace Weapons
		{
			namespace ImpactAOE
			{
				/**
				 * @brief Designer-facing bounds for AoE damage falloff caused by shrapnel particle count.
				 *
				 * The final falloff exponent blends between these values:
				 * - Fewer shrapnel particles use a value closer to Max, causing sharper center-focused damage.
				 * - More shrapnel particles use a value closer to Min, causing flatter damage across the AoE.
				 *
				 * Lower values make edge damage stronger and the AoE feel more even.
				 * Higher values make damage drop off faster toward the edge.
				 * If you only make MaxExponent higher, you make the falloff harsher mostly for low shrapnel particle counts.
				 */
				inline constexpr float AOEMinParticlesScaleDamageFallOffExponent = 0.5;
				inline constexpr float AOEMaxParticlesScaleDamageFallOffExponent = 3;
			}

			namespace FlameWeapons
			{
				// How often the flame weapon does traces for dealing damage; how long one flame duration tick is.
				inline constexpr float FlameIterationTime = 1.f;
				// With how many degrees we multiply the ConeAngleMlt on flame weapons to derive the ConeAngle to set on the niagara
				// flame thrower system
				inline constexpr float FlameConeAngleUnit = 10.f;
			}

			namespace LaserWeapons
			{
				// How often the laser deals damage again and updates end location within one pulse (laser weapons are
				// always single fire and this settings adjusts how many beam updates exist within one shot).
				inline constexpr float LaserIterationTimeInOnePulse = 0.25f;
				// Global multiplier for all laser weapon base damage.
				inline constexpr float LaserWeaponDamageMlt = 1.0f;
				// Used by PZ V/III Strahlkanone 39 laser tank cannon.
				inline constexpr float Strahlkanone39BaseDamage = 20.f;
				// Used by LB 14 handheld laser weapon.
				inline constexpr float LB14BaseDamage = 8.f;
				// Used by Spektr V infantry laser weapon.
				inline constexpr float SpektrVBaseDamage = 8.f;
				// Used by LightStorm light laser MG handheld weapon.
				inline constexpr float LightStormBaseDamage = 8.f;
				// Used by T-34/76L laser cannon.
				inline constexpr float Luch50LBaseDamage = 18.f;
				// Used by SU-85L laser tank destroyer cannon.
				inline constexpr float Luch85LBaseDamage = 24.f;
				// Used by T-44/100L laser tank cannon.
				inline constexpr float Zarya100LBaseDamage = 35.f;
			}

			namespace SmallArmsAccuracy
			{
				inline constexpr int32 HMGAccuracy = 30.f;
				inline constexpr int32 RifleAccuracy = 70.f;
				inline constexpr int32 SniperAccuracy = 100.f;
				inline constexpr int32 SmgAccuracy = 40.f;
			}

			namespace ArmorAndModules
			{
				inline TMap<EArmorPlateDamageType, int32> PlateTypeToHeHeatDamageChance =
				{
					{EArmorPlateDamageType::DamageFront, 25},
					{EArmorPlateDamageType::DamageSides, 33},
					{EArmorPlateDamageType::DamageRear, 50}
				};

				inline TMap<EArmorPlateDamageType, float> PlateTypeToHeHeatDamageMlt =
				{
					{EArmorPlateDamageType::DamageFront, 0.15f},
					{EArmorPlateDamageType::DamageSides, 0.2},
					{EArmorPlateDamageType::DamageRear, 0.25}
				};
				// Multiplied with the real full damage to get the damage when the shell bounces.
				inline constexpr float HeHeatBounceDamageMlt = 0.2;

				// Flanking pays: damage multiplier for a kinetic shell that penetrates this side (turret plates included).
				// Rollback: set all three to 1.
				inline TMap<EArmorPlateDamageType, float> PlateTypeToKineticPenDamageMlt =
				{
					{EArmorPlateDamageType::DamageFront, 1.f},
					{EArmorPlateDamageType::DamageSides, 1.5f},
					{EArmorPlateDamageType::DamageRear, 2.f}
				};

				// Realistic vehicle balance only: chance that a kinetic penetration through this side detonates the
				// ammunition and kills the tank outright (cook-off death with turret toss). Rollback: set all three to 0.
				inline TMap<EArmorPlateDamageType, float> PlateTypeToAmmoDetonationChance =
				{
					{EArmorPlateDamageType::DamageFront, 0.f},
					{EArmorPlateDamageType::DamageSides, 0.15f},
					{EArmorPlateDamageType::DamageRear, 0.25f}
				};
				// Smaller guns can still penetrate a rear plate but do not detonate ammunition.
				inline constexpr float AmmoDetonationMinCalibreMm = 75.f;

				// Realistic vehicle balance only: a kinetic penetration "crushes" the armor and destroys the vehicle in
				// one hit when its pen at impact is at least this many times the effective (angled) armor...
				inline constexpr float OvermatchPenToEffectiveArmorRatio = 1.5f;
				// ...and its shell damage is at least this share of the target's max health. This keeps the Pz IV's
				// long 75 (41% of a T-34/76) out while the Tiger's 88 (56%) and the Panther's L70 (57%) qualify.
				inline constexpr float OvermatchMinDamageShareOfMaxHealth = 0.45f;
				// Front overmatch kills play the regular death this often; the rest split evenly between an ammo
				// detonation (turret toss) and a fuel explosion. Side and rear overmatch kills always play the regular
				// death.
				inline constexpr float OvermatchRegularDeathChance = 0.5f;
			}

			inline constexpr float DamagePerMM = 1.2;
			inline constexpr float DamagePerMM_FireProjectileBonus = 0.5f;
			inline constexpr float DamageBonusSmallArmsMlt = 1.25;
			inline constexpr float SniperDamage = 100;

			namespace Mortars
			{
				inline constexpr float MortarArmorPenPerMM = 320.f / 380.f;
			}

			namespace RailGun
			{
				// Flat bonus damage added on top of the base cannon damage which is dmg per mm
				inline constexpr float DamageBonusMlt = 3;
				// Percentage bonus to apply to the base cannon range for rail gun variants.
				inline constexpr float RangeBonusPercentage = 20.f;
				//  range mlt applied only rail gun weapon projectiles to be able to over-pen near max range. 
				inline constexpr float RailGunProjectileRangeMlt = 2;
				// What the projectile speed is multiplied with after Over penetration.
				inline constexpr float OverPenProjectileSpeedMlt = 0.33f;
			}

			inline constexpr float DamagePerTNTEquivalentGrams = 1.8f;
			// Filler up to this amount counts fully towards cannon damage.
			inline constexpr float CannonFullDamageTNTGrams = 150.f;
			// Part of the filler above CannonFullDamageTNTGrams that still counts towards cannon damage.
			inline constexpr float CannonExcessTNTDamageFraction = 0.25f;
			// Long high-velocity guns (2.5+ mm pen per mm calibre): the formula has no velocity term, so they get it here.
			inline constexpr float HighVelocityDamageMlt = 1.25f;
			// Short low-velocity guns (under 1 mm pen per mm calibre): calibre and filler alone overrate them.
			inline constexpr float LowVelocityDamageMlt = 0.8f;

			/**
			 * @brief Keeps big shells from dominating cannon damage; blast and shrapnel still use the real filler.
			 * @param TNTGrams The shell's real filler.
			 * @return The filler to feed into the direct damage formula.
			 */
			constexpr float GetCannonDamageTNTGrams(const float TNTGrams)
			{
				return TNTGrams <= CannonFullDamageTNTGrams
					       ? TNTGrams
					       : CannonFullDamageTNTGrams
					       + (TNTGrams - CannonFullDamageTNTGrams) * CannonExcessTNTDamageFraction;
			}
			inline constexpr float DamageFluxPercentage = 10.f;
			inline constexpr float CooldownFluxPercentage = 10.f;
			inline constexpr float BaseTankMGReloadTime = 8.f;
			// These cannons usually have less pen but get more damage for their explosive munitions.
			inline constexpr float DamageBonusFlakAmmoPercentage = 10.f;
			// Multiply calibre of the shell with this to obtain the shrapnel amount.
			inline constexpr float ShrapnelAmountPerMM = 0.5;
			// Divide mm of the gun to obtain shrapnel range.
			inline constexpr float ShrapnelRangePerMM = 2;
			// Dived gun pen by this factor to obtain shrapnel pen.
			inline constexpr float ShrapnelPenPerMM = 0.5;
			// Shrapnel damage per gram of TNT equivalent.
			inline constexpr float ShrapnelDamagePerTNTGram = 0.5;
			// Stored ceiling for cannon splash; HE multiplies it to the Sturmtiger's 1200 fired splash.
			inline constexpr float MaxCannonShrapnelDamage = 800.f;

			/**
			 * @brief Splash follows the same filler cap as direct damage, so big shells cannot wipe an area on their own.
			 * @param TNTGrams The shell's real filler.
			 * @return The stored shrapnel damage, before any shell multiplier.
			 */
			constexpr float GetCannonShrapnelDamage(const float TNTGrams)
			{
				const float ShrapnelDamage = GetCannonDamageTNTGrams(TNTGrams) * ShrapnelDamagePerTNTGram;
				return ShrapnelDamage < MaxCannonShrapnelDamage ? ShrapnelDamage : MaxCannonShrapnelDamage;
			}
			// Bonus multiplier for mortar AOE ranges compared to standard shrapnel range.
			inline constexpr float MortarAOEMlt = 3.f;
			// Indirect-fire artillery (howitzers, gun-howitzers, siege mortars): splash radius over the calibre rule.
			// Applied once after all initializers, see ACPPGameState::ApplyArtilleryAoeBonus.
			inline constexpr float ArtilleryShrapnelRangeMlt = 1.5f;
			// Artillery splash damage on infantry only; vehicles and buildings take the normal splash.
			inline constexpr float ArtilleryShrapnelVsInfantryMlt = 1.5f;
			// KwK 37 L/24 (Pz IV F1, Sd.Kfz. 250 howitzer, Stummel): the short 75mm is the anti-infantry support gun.
			inline constexpr float KwK37ShrapnelRangeMlt = 2.f;
			inline constexpr float KwK37ShrapnelDamageMlt = 2.5f;
			inline constexpr float KwK37ShrapnelVsInfantryMlt = 1.5f;
			// How much a projectile's penetration can differ from the base value in percentages
			inline constexpr float ArmorPenFluxPercentage = 10.f;


			// @ZEROaccuracy how many centimeters may the trace bullet be divereged on every axis?
			inline constexpr float TraceBulletAccuracy = 400.f;
			// @ZEROaccuracy how many centimeters may the trace bullet be divereged on every axis?
			inline constexpr float TraceBulletAircraftAccuracy = 1200.f;
			// @ZEROaccuracy how many centimeters may the trace laser be divereged on every axis?
			inline constexpr float TraceLaserAccuracy = 400.f;

			inline constexpr float SmallArmsCooldownMlt = 2.f;
			inline constexpr float SmallArmsCooldownFluxMlt = 3.f;

			// Multiplied with the base degree accuracy calculation for projectiles, 1 makes it 10 degrees of variation
			// for a weapon with zero accuracy.
			inline constexpr float ProjectileAccuracyMlt = 0.8;
			inline constexpr float ProjectileGravityScale = 0.05f;
			inline constexpr float RocketProjectileGravityScale = 1.f;
			inline constexpr float RocketProjectileAccuracyMlt = 0.8f;
			inline constexpr int32 MortarAccuracy = 10;

			// Influences the projectile accuracy for mortars and artillery this the amount of centimeters in deviation
			// from the targeted position (deviates only in x,y).
			inline constexpr float ArchProjectileAccuracyMlt = 8.f;

			// 100 pen with decay of 2 example:
			// 30 degrees --> 76.5
			// 60 degrees --> 36.8
			// 90 degrees --> 13.5
			// 100 pen with decay of 1.5 example:
			// 30 degrees --> 81.8
			// 60 degrees --> 47.2
			// 90 degrees --> 22.3
			// 100 pen with decay of 1 example:
			// 30 degrees --> 87.4
			// 60 degrees --> 60.7
			// 90 degrees --> 36.8
			// 100 pen with decay of 0.5 example:
			// 30 degrees --> 93.5
			// 60 degrees --> 77.8
			// 90 degrees --> 60.7

			// Used for exponential decay of the armor pen potential of the round given the impact angle.
			// e ^−k×(1−cos(θ))
			inline constexpr float PenetrationExponentialDecayFactor = 0.75f;


			inline constexpr int32 MaxArmorPlatesPerMesh = 16;

			namespace Projectiles
			{
				// Range bonus applied to projectiles to fly beyond the aim radius of the weapon
				inline constexpr float DefaultProjectileRangeMlt = 1.67f;
				// Range bonus applied to projectiles from trace weapons to fly beyond the aim radius of the weapon
				inline constexpr float DefaultTraceRangeMlt = 1.67f;
				// Ground weapons shooting at an aircraft launch their shells this much faster so they can hit it.
				// Only the shot at the aircraft is faster; the weapon data (and ground fire) keeps its own speed.
				inline constexpr float AntiAirProjectileSpeedMlt = 1.5f;
				// Armor pen of projectile gets divided by this after a bounce.
				inline constexpr float AmorPenBounceDivider = 3.f;
				inline constexpr int MaxBouncesPerProjectile = 3;
				// How much bigger the raw pen value of the projectile must at least be than the raw armor value
				// of the plate to go through regardless of the angle.
				// 3*80 = 240mm pen needed to go through 80mm armor plate.
				inline constexpr float AllowPenRegardlessOfAngleFactor = 3.f;
				// How APCR manipulates the projectile speed.
				inline constexpr float APCR_ProjectileSpeedMlt = 1.4f;
				// How much APCR increases pen.
				inline constexpr float APCR_ArmorPenMlt = 1.5f;
				// How much APCR changes damage.
				inline constexpr float APCR_DamageMlt = 0.7;
				// How the HE shell manipulates the projectile speed.
				inline constexpr float HE_ProjectileSpeedMlt = 0.66;
				// How much HE changes pen.
				inline constexpr float HE_ArmorPenMlt = 0.1f;
				// How much HE changes damage.
				inline constexpr float HE_DamageMlt = 1.6;
				// How much HE changes shrapnel damage.
				inline constexpr float HE_ShrapnelDamageMlt = 1.5;
				// How much HE change shrapnell range.
				inline constexpr float HE_ShrapnelRangeMlt = 1.5;
				inline constexpr float HE_TNTExplosiveGramsMlt = 3;
				// How much HE changes shrapnel pen.
				inline constexpr float HE_ShrapnelPenMlt = 1.5;
				// How much HE changes shrapnel particles amount.
				inline constexpr float HE_ShrapnelParticlesMlt = 1.5;
				// How HEAT shells manipulate the projectile speed.
				inline constexpr float HEAT_ProjectileSpeedMlt = 0.85f;
				// How much Heat changes armor pen, also make sure to set the max range pen to min range pen!
				inline constexpr float HEAT_ArmorPenMlt = 1.2f;
				// How much Radixite changes base damage.
				inline constexpr float Radixite_DamageMlt = 1.2f;
				// How much Radixite reduces armor penetration at max range.
				inline constexpr float Radixite_ArmorPenMaxRangeMlt = 0.67f;
				// Accuracy change in points for Radixite shells.
				inline constexpr int32 Radixite_AccuracyDelta = -10;
				// How much APHEBC changes the distance between min and max range pen (lerp factor)
				inline constexpr float APHEBC_ArmorPenLerpFactor = 0.5f;

				// Minimal callibre needed to stun vehicles with HE or HEAT rounds.
				inline constexpr float StunCalibreThreshold = 100.f;
			}
		}

		namespace UnitHealth
		{
			// To scale all game health calculations.
			inline constexpr float OverallHealthMlt = 0.8f;
			// Scales only the armored-vehicle bases below (cars, tanks, shot steps), on top of OverallHealthMlt.
			// Infantry, buildings, trains, aircraft and nomadic trucks keep their health. Rollback: set to 1.
			// See Docs/Balance/TankLethality.md.
			inline constexpr float VehicleHealthMlt = 0.75f;
			inline constexpr float VehicleHealthScale = OverallHealthMlt * VehicleHealthMlt;
			// Realistic T-34/85 sits this far under the medium step so three Pz IV 75mm hits (3 x 221.4) still kill it.
			// Arcade vehicle balance adds it back so the T-34/85 returns to its old 900.
			inline constexpr float T34_85BreakpointTrim = 15.f;
			// Fixed amounts some vehicles add to their base; VehicleHealthMlt does not scale them, so the arcade
			// vehicle balance takes them out before undoing the multiplier.
			namespace FixedVehicleHealthOffsets
			{
				inline constexpr float Sdkfz251 = 150.f;
				inline constexpr float Sdkfz251PzIV = 50.f;
				inline constexpr float BT7 = -50.f;
				inline constexpr float MS1 = -75.f;
				inline constexpr float T70 = 25.f;
				inline constexpr float PzIIIAA = 50.f;
				inline constexpr float PzIVF1 = -150.f;
				inline constexpr float Brumbar = 400.f;
				inline constexpr float SturmTiger = 400.f;
			}

			// One light tank shot on avg in hp points.
			inline constexpr float OneLightTankShotHp = RoundToNearestMultipleOfFive(100.f * VehicleHealthScale);
			// one medium tank shot on avg in hp points.
			inline constexpr float OneMediumTankShotHp = RoundToNearestMultipleOfFive(225.f * VehicleHealthScale);
			// one heavy tank shot on avg in hp points.
			inline constexpr float OneHeavyTankShotHp = RoundToNearestMultipleOfFive(350.f * VehicleHealthScale);


			// T1 light calibre 37mm-50mm deals 80~105 damage. base armored vehicle gets killed in 3-4 shots.
			inline constexpr float ArmoredCarHealthBase = RoundToNearestMultipleOfFive(450.f * VehicleHealthScale);
			// T1 Light calibre 37mm~50mm deals 80~105 damage. Base light tank gets killed in 5 shots.
			inline constexpr float LightTankHealthBase = RoundToNearestMultipleOfFive(450.f * VehicleHealthScale);
			// T1.5 Between a light and medium tank, takes 6 light shots or 3 mediums shots on avg.
			inline constexpr float LightMediumTankBase = RoundToNearestMultipleOfFive(600.f * VehicleHealthScale);
			inline constexpr float CommandVehicleHp = RoundToNearestMultipleOfFive(1375.f * VehicleHealthScale);
			// T2 medium calibre 75mm~85mm deals 220~260 damage. Base medium tank gets killed in 3 frontal shots.
			inline constexpr float MediumTankHealthBase = RoundToNearestMultipleOfFive(900.f * VehicleHealthScale);
			// T2 heavy tank. A mid game heavy, not as durable as a T3 heavy tank.
			inline constexpr float T2HeavyTankBase = RoundToNearestMultipleOfFive(1125.f * VehicleHealthScale);
			// T3 medium tank, a late game medium tank.
			inline constexpr float T3MediumTankBase = RoundToNearestMultipleOfFive(1125.f * VehicleHealthScale);
			// T3 Heavy tank, very durable vehicle, gets killed in 3 frontal 88mm shots.
			inline constexpr float T3HeavyTankBase = RoundToNearestMultipleOfFive(1500.f * VehicleHealthScale);
			// Super heavy tank, the most durable vehicle in the game.
			inline constexpr float SuperHeavyTankBase = RoundToNearestMultipleOfFive(2300.f * VehicleHealthScale);
			inline constexpr float LightTrainHealth = RoundToNearestMultipleOfFive(4000.f * OverallHealthMlt);
			inline constexpr float MediumTrainHealth = RoundToNearestMultipleOfFive(7000.f * OverallHealthMlt);
			inline constexpr float HeavyTrainHealth = RoundToNearestMultipleOfFive(10000.f * OverallHealthMlt);

			// How much Health on the destroyed version of the tank.
			inline constexpr float DestroyedTankHealthFraction = 0.8;
			// How much the destroyed tank health can differ between instances.
			inline constexpr float DestroyedTankHealthFlux = 0.1;

			// Nomadic Trucks Health settings.

			// The most durable nomadic vehicle.
			inline constexpr float NomadicHQTruckHealth = RoundToNearestMultipleOfFive(7000 * OverallHealthMlt);
			// More health in base mode; takes 10 heavy tank shots to destroy.
			inline constexpr float NomadicHQBuildingHealth = RoundToNearestMultipleOfFive(12000 * OverallHealthMlt);
			inline constexpr float T1NomadicTruckHealth = RoundToNearestMultipleOfFive(1600 * OverallHealthMlt);
			inline constexpr float T1NomadicBuildingHealth = RoundToNearestMultipleOfFive(5000 * OverallHealthMlt);
			inline constexpr float T2NomadicTruckHealth = RoundToNearestMultipleOfFive(4000 * OverallHealthMlt);
			inline constexpr float T2NomadicBuildingHealth = RoundToNearestMultipleOfFive(9000 * OverallHealthMlt);
			inline constexpr float T3NomadicTruckHealth = RoundToNearestMultipleOfFive(5000 * OverallHealthMlt);
			inline constexpr float T3NomadicBuildingHealth = RoundToNearestMultipleOfFive(10000 * OverallHealthMlt);

			// Building expansions health settings.
			inline constexpr float T1BxpHealth = RoundToNearestMultipleOfFive(1000 * OverallHealthMlt);
			inline constexpr float T2BxpHealth = RoundToNearestMultipleOfFive(1100 * OverallHealthMlt);
			inline constexpr float BxpWallHealth = RoundToNearestMultipleOfFive(700 * OverallHealthMlt);
			inline constexpr float BxpGateHealth = RoundToNearestMultipleOfFive(900 * OverallHealthMlt);
			inline constexpr float T2BxpBunkerHealth = RoundToNearestMultipleOfFive(900 * OverallHealthMlt);
			inline constexpr float T3BxpBunkerHealth = RoundToNearestMultipleOfFive(1400 * OverallHealthMlt);
			inline constexpr float BxpHeavyBunkerHealth = RoundToNearestMultipleOfFive(2000 * OverallHealthMlt);
			inline constexpr float BxpMegaBunkerHealth = RoundToNearestMultipleOfFive(5000 * OverallHealthMlt);

			// Infantry health Settings
			inline constexpr float BasicInfantryHealth = RoundToNearestMultipleOfFive(200.f * OverallHealthMlt);
			// Elite Scavengers: the scavenger soldier with 33% more health, rounded to whole hit points
			// (a multiple of five would drift to 1.31 or 1.34).
			inline constexpr float EliteScavengersHealthMlt = 1.33f;
			inline constexpr float EliteScavengersHealth = static_cast<float>(
				static_cast<int32>(BasicInfantryHealth * EliteScavengersHealthMlt + 0.5f));
			// Red Spine light mech walker, per walker: 1.2x an elite soldier, on heavy infantry armour. A squad of
			// three (1440) sits just under a 4-man Iron Storm squad (4 x 400) and below the heavier walkers.
			inline constexpr float RedSpineWalkerHealth = RoundToNearestMultipleOfFive(600.f * OverallHealthMlt);
			// Fels Krieger medium mech walker, per walker: a third more than the Red Spine (640 vs 480), on heavy
			// infantry armour. A squad of three (1920) sits above the Red Spine squad (1440), below the heavy walkers.
			inline constexpr float FelsKriegerWalkerHealth = RoundToNearestMultipleOfFive(800.f * OverallHealthMlt);
			inline constexpr float BasicSniperHealth = RoundToNearestMultipleOfFive(300.f * OverallHealthMlt);
			inline constexpr float ArmoredInfantryHealth = RoundToNearestMultipleOfFive(300.f * OverallHealthMlt);
			inline constexpr float HazmatInfantryHealth = RoundToNearestMultipleOfFive(300.f * OverallHealthMlt);
			inline constexpr float ArmoredHazmatInfantryHealth = RoundToNearestMultipleOfFive(400.f * OverallHealthMlt);
			inline constexpr float T2InfantryHealth = RoundToNearestMultipleOfFive(400.f * OverallHealthMlt);
			inline constexpr float EliteInfantryHealth = RoundToNearestMultipleOfFive(500.f * OverallHealthMlt);
			inline constexpr float CommandoInfantryHealth = RoundToNearestMultipleOfFive(1000.f * OverallHealthMlt);

			// Dig in walls health settings.
			inline constexpr float LightTankDigInWallHealth = RoundToNearestMultipleOfFive(400.f * OverallHealthMlt);
			inline constexpr float MediumTankDigInWallHealth = RoundToNearestMultipleOfFive(700.f * OverallHealthMlt);
			inline constexpr float HeavyTankDigInWallHealth = RoundToNearestMultipleOfFive(1200.f * OverallHealthMlt);
			// Ring around the unarmoured AA truck: tougher than the light and medium tank walls.
			inline constexpr float AATruckRingDigInWallHealth = RoundToNearestMultipleOfFive(900.f * OverallHealthMlt);
			// SU-76 Zaslon: the folding armour screen holds as long as a medium tank's sandbag wall.
			inline constexpr float Su76ScreenHealth = MediumTankDigInWallHealth;
			// Panzer III M: shared out over its six plates, which are shot off one by one.
			inline constexpr float Pz3MSkirtScreenHealth = RoundToNearestMultipleOfFive(MediumTankDigInWallHealth * 1.5f);
			inline constexpr float RoadBoltShieldsHealth = 600.f;
			// TUNABLE: the plan gives no number.
			inline constexpr float MoebelwagenWallsHealth = MediumTankDigInWallHealth;
			inline constexpr float AssaultDoorsHealth = LightTankDigInWallHealth;
			inline constexpr float TentPostHealth = LightTankDigInWallHealth;
			inline constexpr float SturmtorGateHealth = HeavyTankDigInWallHealth;

			// Aircraft Health settings.
			inline constexpr float FighterHealth = RoundToNearestMultipleOfFive(800.f * OverallHealthMlt);
			inline constexpr float AttackAircraftHealth = RoundToNearestMultipleOfFive(800.f * OverallHealthMlt);
			inline constexpr float HeavyBomberHealth = 1500.f;
			// The Me 410 and the Horten 229 take twice the punishment of the other attack aircraft.
			inline constexpr float ToughAttackAircraftHealthMlt = 2.f;
		}

		namespace UnitResistances
		{
			namespace BasicInfantry
			{
				// Takes 10% laser damage 
				// Radiation damage is 100%
				inline constexpr FLaserRadiationDamageMlt LaserRadiationMlt{
					FDamageMltPerSide::Uniform(0.1f),
					FDamageMltPerSide::Uniform(1.f)
				};
				inline constexpr float FireThresholdMaxHPMlt = 0.1f;
				inline constexpr float FireRecoveryPerSec = 5.f;
				inline constexpr ETargetTypeIcon TargetTypeIcon = ETargetTypeIcon::BasicInfantryArmor;
				// This damage reduction struct applies to all types of damage
				inline constexpr FDamageReductionSettings DamageReduction(0, 1.f);
			}


			namespace HeavyInfantryArmor
			{
				// Takes 15% laser damage 
				// Radiation damage is 70%
				inline constexpr FLaserRadiationDamageMlt LaserRadiationMlt{
					FDamageMltPerSide::Uniform(0.15f),
					FDamageMltPerSide::Uniform(0.7f)
				};
				inline constexpr float FireThresholdMaxHPMlt = 0.1f;
				inline constexpr float FireRecoveryPerSec = 5.f;
				inline constexpr ETargetTypeIcon TargetTypeIcon = ETargetTypeIcon::HeavyInfantryArmor;
				// This damage reduction struct applies to all types of damage
				inline constexpr FDamageReductionSettings DamageReduction(5, 0.9f);
			}

			namespace CommandoInfantryArmor
			{
				// Takes 15% laser damage 
				// Radiation damage is 50%
				inline constexpr FLaserRadiationDamageMlt LaserRadiationMlt{
					FDamageMltPerSide::Uniform(0.15f),
					FDamageMltPerSide::Uniform(0.5f)
				};
				inline constexpr float FireThresholdMaxHPMlt = 0.25f;
				inline constexpr float FireRecoveryPerSec = 15.f;
				inline constexpr ETargetTypeIcon TargetTypeIcon = ETargetTypeIcon::CommandoInfantryArmor;
				// This damage reduction struct applies to all types of damage
				inline constexpr FDamageReductionSettings DamageReduction(5, 0.66f);
			}

			namespace HazmatInfantry
			{
				// Takes 10% laser Damage
				// Radiation damage is 0%
				inline constexpr FLaserRadiationDamageMlt LaserRadiationMlt{
					FDamageMltPerSide::Uniform(0.1f),
					FDamageMltPerSide::Uniform(0.f)
				};
				inline constexpr float FireThresholdMaxHPMlt = 0.1f;
				inline constexpr float FireRecoveryPerSec = 5.f;
				inline constexpr ETargetTypeIcon TargetTypeIcon = ETargetTypeIcon::HazmatInfantryArmor;
				// This damage reduction struct applies to all types of damage
				inline constexpr FDamageReductionSettings DamageReduction(2, 1.f);
			}

			namespace ArmoredHazmatInfantry
			{
				// Takes 10% laser Damage
				// Radiation damage is 0%
				inline constexpr FLaserRadiationDamageMlt LaserRadiationMlt{
					FDamageMltPerSide::Uniform(0.1f),
					FDamageMltPerSide::Uniform(0.f)
				};
				inline constexpr float FireThresholdMaxHPMlt = 0.1f;
				inline constexpr float FireRecoveryPerSec = 5.f;
				inline constexpr ETargetTypeIcon TargetTypeIcon = ETargetTypeIcon::HazmatInfantryArmor;
				// This damage reduction struct applies to all types of damage
				inline constexpr FDamageReductionSettings DamageReduction(4, 0.9f);
			}

			namespace ArmoredCar
			{
				// Takes 6% laser damage on front and 10% on sides and 15% on rear.
				// Radiation damage is 45% front, 55% sides and 60% rear.
				inline constexpr FLaserRadiationDamageMlt LaserRadiationMlt{
					FDamageMltPerSide{0.06f, 0.1f, 0.15f},
					FDamageMltPerSide{0.45f, 0.55f, 0.6f}
				};
				inline constexpr float FireThresholdMaxHPMlt = 0.1f;
				inline constexpr float FireRecoveryPerSec = 15.f;
				inline constexpr ETargetTypeIcon TargetTypeIcon = ETargetTypeIcon::ArmoredCarArmor;
				// This damage reduction struct applies to all types of damage
				inline constexpr FDamageReductionSettings DamageReduction(0, 1.f);
			}

			namespace LightArmor
			{
				// Takes 20% laser damage on front and 25% on sides and 30% on rear.
				// Radiation damage is 30% front, 40% sides and 45% rear.
				inline constexpr FLaserRadiationDamageMlt LaserRadiationMlt{
					FDamageMltPerSide{0.2f, 0.25, 0.3f},
					FDamageMltPerSide{0.3f, 0.40f, 0.45f}
				};
				inline constexpr float FireThresholdMaxHPMlt = 0.15f;
				inline constexpr float FireRecoveryPerSec = 20.f;
				inline constexpr ETargetTypeIcon TargetTypeIcon = ETargetTypeIcon::LightArmor;
				// This damage reduction struct applies to all types of damage
				inline constexpr FDamageReductionSettings DamageReduction(0, 1.f);
			}

			namespace MediumArmor
			{
				// Takes 60% laser damage on front and 65% on sides and 70% on rear.
				// Radiation damage is 20% front, 30% sides and 35% rear.
				inline constexpr FLaserRadiationDamageMlt LaserRadiationMlt{
					FDamageMltPerSide{0.6f, 0.65f, 0.7f},
					FDamageMltPerSide{0.2f, 0.3f, 0.35f}
				};
				inline constexpr float FireThresholdMaxHPMlt = 0.25;
				inline constexpr float FireRecoveryPerSec = 25.f;
				inline constexpr ETargetTypeIcon TargetTypeIcon = ETargetTypeIcon::MediumArmor;
				// This damage reduction struct applies to all types of damage
				inline constexpr FDamageReductionSettings DamageReduction(0, 1.f);
			}

			namespace HeavyArmor
			{
				// Takes 90% laser damage on front and 95% on sides and 100% on rear.
				// Radiation damage is 5% front, 8% sides and 12% rear.
				inline constexpr FLaserRadiationDamageMlt LaserRadiationMlt{
					FDamageMltPerSide{0.9f, 0.95f, 1.f},
					FDamageMltPerSide{0.05f, 0.08f, 0.12f}
				};
				inline constexpr float FireThresholdMaxHPMlt = 0.30;
				inline constexpr float FireRecoveryPerSec = 35.f;
				inline constexpr ETargetTypeIcon TargetTypeIcon = ETargetTypeIcon::HeavilyArmored;
				// This damage reduction struct applies to all types of damage
				inline constexpr FDamageReductionSettings DamageReduction(0, 1.f);
			}

			namespace SuperHeavyArmor
			{
				// Takes 110% laser damage on front and 115% on sides and 120% on rear.
				// radiation damage is 1% front, 3% sides and 5% rear.
				inline constexpr FLaserRadiationDamageMlt LaserRadiationMlt{
					FDamageMltPerSide{1.1f, 1.15f, 1.2f},
					FDamageMltPerSide{0.01f, 0.03f, 0.05f}
				};
				inline constexpr float FireThresholdMaxHPMlt = 0.33;
				inline constexpr float FireRecoveryPerSec = 55.f;
				inline constexpr ETargetTypeIcon TargetTypeIcon = ETargetTypeIcon::SuperHeavyArmor;
				// This damage reduction struct applies to all types of damage
				inline constexpr FDamageReductionSettings DamageReduction(0, 1.f);
			}

			// A type of building armor.
			namespace BasicBuildingArmor
			{
				// Takes 60% laser damage
				// Takes 15% radiation damage
				inline constexpr FLaserRadiationDamageMlt LaserRadiationMlt{
					FDamageMltPerSide::Uniform(0.6),
					FDamageMltPerSide::Uniform(0.15)
				};
				inline constexpr float FireThresholdMaxHPMlt = 0.05;
				inline constexpr float FireRecoveryPerSec = 5.f;
				inline constexpr ETargetTypeIcon TargetTypeIcon = ETargetTypeIcon::BasicBuildingArmor;
				// This damage reduction struct applies to all types of damage
				inline constexpr FDamageReductionSettings DamageReduction(20, 1.f);
			};

			// A type of building armor.
			namespace ReinforcedArmor
			{
				// Takes 80% laser damage
				// Takes 10% radiation damage
				inline constexpr FLaserRadiationDamageMlt LaserRadiationMlt{
					FDamageMltPerSide::Uniform(0.8),
					FDamageMltPerSide::Uniform(0.1)
				};
				inline constexpr float FireThresholdMaxHPMlt = 0.05;
				inline constexpr float FireRecoveryPerSec = 8.f;
				inline constexpr ETargetTypeIcon TargetTypeIcon = ETargetTypeIcon::Reinforced;
				// This damage reduction struct applies to all types of damage
				inline constexpr FDamageReductionSettings DamageReduction(25, 0.7f);
			};
		}

		// Soviet base buildings take their health from a number of medium tank shots instead of a flat value.
		// Reference shot: the Pz IV's KwK 40 L48 firing APHE (the default shell) as a direct hit, ~221 damage.
		// Buildings carry no armor calculation and projectile damage has no flux, so shots to kill are exact; HE
		// (x1.6) needs fewer shots. Splash ignores the directly hit actor, so it does not add to the count.
		namespace SovietBuildingShotHealth
		{
			inline constexpr float MediumTankShotCalibreMM = 75.f;
			inline constexpr float MediumTankShotTNTGrams = 73.f;
			inline constexpr float MediumTankShotDamage =
				Weapons::DamagePerMM * MediumTankShotCalibreMM
				+ Weapons::DamagePerTNTEquivalentGrams * MediumTankShotTNTGrams;
			inline constexpr float HealthRoundingStep = 10.f;
			// Health sits half a shot below the kill threshold so small damage tweaks do not change the count.
			inline constexpr float ShotBracketCentreOffset = 0.5f;

			/**
			 * @brief Health that dies to exactly this many reference shots against the given armor reduction.
			 * @param ShotsToKill Reference shots that destroy the building; one fewer leaves it standing.
			 * @param Reduction The armor preset's damage reduction (multiplier first, then flat points).
			 * @return Health rounded to a multiple of ten, centred in the shot bracket.
			 */
			constexpr float GetHealthForMediumTankShots(const int32 ShotsToKill,
			                                            const FDamageReductionSettings& Reduction)
			{
				const float DamagePerShot = MediumTankShotDamage * Reduction.DamageReductionMlt
					- Reduction.DamageReduction;
				const float CentredHealth = (ShotsToKill - ShotBracketCentreOffset) * DamagePerShot;
				return static_cast<int32>(CentredHealth / HealthRoundingStep + 0.5f) * HealthRoundingStep;
			}

			constexpr float BasicHealthForShots(const int32 ShotsToKill)
			{
				return GetHealthForMediumTankShots(ShotsToKill, UnitResistances::BasicBuildingArmor::DamageReduction);
			}

			constexpr float ReinforcedHealthForShots(const int32 ShotsToKill)
			{
				return GetHealthForMediumTankShots(ShotsToKill, UnitResistances::ReinforcedArmor::DamageReduction);
			}

			// Basic building armor.
			inline constexpr int32 FuelStorageSmallShots = 3;
			inline constexpr int32 AmmoStorageShots = 3;
			inline constexpr int32 BarracksShots = 4;
			inline constexpr int32 AntennaShots = 4;
			// Also used by the supplies storage, which shares the large fuel storage's data.
			inline constexpr int32 FuelStorageLargeShots = 5;
			inline constexpr int32 WarehouseShots = 5;
			inline constexpr int32 CoolingTowersShots = 6;
			// Steel lattice tower on a camo drum: as tough as the cooling towers.
			inline constexpr int32 AirControlTowerShots = 6;
			// Open steel crane on a camo concrete pedestal: as tough as the barracks.
			inline constexpr int32 ConstructionCraneShots = 4;
			// Steel rail carriage with a cryo tank car: as tough as the cooling towers, so it is worth a raid.
			inline constexpr int32 ColdMortarShots = 6;
			// Air control tower plus its landing pad: a little tougher than the tower alone, it brings reinforcements.
			inline constexpr int32 AirDropFieldShots = 8;
			// Reinforced armor.
			inline constexpr int32 AquirfierVerticalShots = 8;
			inline constexpr int32 AquirfierShots = 10;
			inline constexpr int32 ResearchCenterShots = 8;
			inline constexpr int32 IndustrialRefineryShots = 10;
			inline constexpr int32 ChemicalPlantShots = 12;
			// The large factories stay sturdier than the rest of the base.
			inline constexpr int32 FactoryShots = 12;
			inline constexpr int32 PlatformFactoryShots = 16;
		}


		namespace InfantrySettings
		{
			// Infantry Speed Settings.
			inline constexpr float BasicInfantrySpeed = 500.f;
			inline constexpr float BasicInfantryAcceleration = 1350.f;
			inline constexpr float FastInfantrySpeed = 700.f;
			inline constexpr float FastInfantryAcceleration = 1800.f;
			inline constexpr float SlowInfantrySpeed = 400.f;
			inline constexpr float SlowInfantryAcceleration = 1050.f;

			// Stress tolerance: the part of its maximum health a soldier in cover may lose within the stress
			// window (Project Settings > Infantry Cover Finder > Infantry Stress) before it gets stressed.
			// Health and armour already make better infantry lose that part more slowly, so the steps between
			// the tiers are kept small. A value of one or more can never be reached: such a soldier dies first.
			namespace StressTolerance
			{
				// Scales the stress tolerance of every squad at once.
				inline constexpr float StressToleranceMlt = 1.f;
				// Workers and conscripts.
				inline constexpr float Untrained = 0.2f * StressToleranceMlt;
				// Tier 1 line infantry.
				inline constexpr float Regular = 0.25f * StressToleranceMlt;
				// Tier 1 armoured assault infantry and machine gun crews.
				inline constexpr float Hardened = 0.3f * StressToleranceMlt;
				// Tier 2 infantry, specialists and the crews of heavy team weapons.
				inline constexpr float Veteran = 0.4f * StressToleranceMlt;
				inline constexpr float Elite = 0.5f * StressToleranceMlt;
				inline constexpr float Commando = 0.65f * StressToleranceMlt;
			}
		}
	}

	namespace GamePlay
	{
		namespace Audio
		{
			// How many spatial audio actors we pool to play spatial voice lines.
			inline constexpr int32 SpatialAudioPoolSize = 32;
			// Pooled audio components for the clang of add-on armour panels (side skirts) shot off a tank; when all
			// are busy the oldest one is reused.
			inline constexpr int32 AddOnArmorOffAudioPoolSize = 16;
			inline constexpr float BaseIntervalBetweenSpatialVoiceLines = 12.f;
			inline constexpr float FluxPercentageIntervalBetweenSpatialVoiceLines = 30.f;
			inline constexpr float MaxStaggerBetweenSpatialVoiceLines = 1.f;
			// Default cooldown used when no per-type override is configured.
			inline constexpr float CoolDownBetweenSpatialAudioOfSameType = 2.f;
			inline constexpr float CheckResourceStorageFullInterval = 5.6f;
			inline constexpr float MinDelayBetweenVoiceLines = 2.f;

			/**
			 * @brief Optional per-type overrides for the spatial cooldown between
			 *        voice lines of the same type.
			 *
			 * If a given ERTSVoiceLine is not present in this map, the engine will
			 * fall back to CoolDownBetweenSpatialAudioOfSameType.
			 */
			inline const TMap<ERTSVoiceLine, float> SpatialVoiceLineCooldowns = {
				{ERTSVoiceLine::Fire, 1.0f},
				{ERTSVoiceLine::ShotBounced, 1.5f},
				{ERTSVoiceLine::ShotConnected, 1.5f},
				{ERTSVoiceLine::IdleTalk, 8.0f},
				{ERTSVoiceLine::InCombatTalk, 6.f},
				// Vehicles that run into the enemy together: one of them calls the contact, not the whole column.
				{ERTSVoiceLine::AttackStressed, 4.f},
			};

			// A player vehicle that enters combat calls a stressed attack line, when it has not spoken a fire or
			// contact line within this many seconds (see USpatialVoiceLinePlayer::OnOwnerEnteredCombat).
			// Longer than the unit's own spatial cooldown (BaseIntervalBetweenSpatialVoiceLines) so it adds lines.
			inline constexpr float CombatEntryRecentFireVoiceLineWindow = 30.f;
			// Entering combat only counts as running into the enemy when the unit was last reported entering combat
			// at least this long ago. The in-combat flag drops every few seconds during one fight (URTSComponent),
			// so without this the line would repeat in the middle of a fight.
			inline constexpr float CombatEntryMinTimeSincePreviousCombat = 15.f;
			/**
			 * @brief Chance (0–1) that a given spatial voice line will actually fire.
			 * Used by USpatialVoiceLinePlayer::ShouldPlaySpatialVoiceLine().
			 * @note This does only contain voice lines we expect to be spatial no radio voice lines.
			 */
			inline const TMap<ERTSVoiceLine, float> SpatialVoiceLinePlayProbability = {
				{ERTSVoiceLine::Fire, 0.50f},
				{ERTSVoiceLine::ShotBounced, 0.70f},
				{ERTSVoiceLine::ShotConnected, 0.70f},
				{ERTSVoiceLine::UnitDies, 1.00f},
				{ERTSVoiceLine::EnemyDestroyed, 1.f},
				// Played when a vehicle enters combat (USpatialVoiceLinePlayer::OnOwnerEnteredCombat).
				{ERTSVoiceLine::AttackStressed, 1.f},
			};

			namespace SquadUnits
			{
				inline constexpr float BaseIntervalBetweenSpatialVoiceLines = 30.f;
				inline constexpr float FluxPercentageIntervalBetweenSpatialVoiceLines = 30.f;
				inline constexpr float TimeBetweenIdleVoiceLines = 60.f;
				inline constexpr int32 IdleVoiceLineFluxPercentage = 10.f;

				/**
				 * @brief Chance (0–1) that a given spatial voice line will actually fire.
				 * Used by USpatialVoiceLinePlayer::ShouldPlaySpatialVoiceLine().
				 * @note This does only contain voice lines we expect to be spatial no radio voice lines.
				 */
				inline const TMap<ERTSVoiceLine, float> SpatialVoiceLinePlayProbability = {
					{ERTSVoiceLine::Fire, 0.1f},
					{ERTSVoiceLine::ShotBounced, 1.f},
					{ERTSVoiceLine::ShotConnected, 1.f},
					{ERTSVoiceLine::UnitDies, 1.00f},
					{ERTSVoiceLine::EnemyDestroyed, 1.f},
					{ERTSVoiceLine::Stressed, 1.f},
				};
			}
		}

		namespace Formation
		{
			// The maximum amount of priorities used in unit formation. 
			inline constexpr uint64 MaxPriorities = 30;

			// Hulls of the player's vehicles block each other instead of driving through one another.
			inline constexpr bool LetPlayerTanksCollide = true;

			// The same for the hulls of enemy vehicles among themselves.
			inline constexpr bool LetEnemyTanksCollide = true;

			// Nomadic vehicles become buildings; allied vehicles keep driving through them as before.
			inline constexpr bool LetPlayerNomadicVehiclesCollide = false;

			// Harvesters drive through the vehicles of their own side, other harvesters included; enemy vehicles
			// still block them.
			inline constexpr bool LetHarvestersCollideWithAllies = false;

			inline constexpr float SpawnFormationEdgeLenght = 800;

			// Determines the size of the array of formation position effects.
			// These effects are used to visualize the formation, should be a power of two.
			inline constexpr int32 MaxFormationEffects = 32;
		}

		namespace Navigation
		{
			namespace Aircraft
			{
				// scales how far the point is placed to get the aircraft out of the deadzone.
				inline constexpr float InDeadZonePointDistMlt = 2.f;
				// Divides the angle to the deadzone point to obtain the angle at which we place the point to get out of the deadzone.
				inline constexpr float InDeadZonePointAngleDivider = 5.f;
				// Divides the total angle to the move to point to calculate how many bezier samples we need to use in the curve.
				inline constexpr float MoveToAngleBezierSampleDivider = 2.f;
				// How far from the out-of-dive point the next path point on the aircraft will be to restore rotation.
				inline constexpr float OutOfDivePointOffset = 1000.f;
				// Multiplies how much longer the path of altitude recovery should be after an aircraft performed a dive.
				inline constexpr float AltitudeRecoveryPathLengthMlt = 1.5f;

				// Percentage margin we use for when the target is too far and we want  to determine to fly-to point within
				// attack range for the aircraft. if set to 75 we fly to a point that is 75% of the max attack range.
				// do not set this higher than 99 as this will cause the aircraft to fly to a point that is too far away
				inline constexpr float PercentageMaxAttackRangeToTarget = 75.f;

				// Delta from  abs degrees to enemy location to determine whether we are on an extreme angle to the enemy.
				// within range of 180 degrees.
				inline constexpr float DeltaAngleExtreme = 25.f;

				// How much the aircraft will turn on each UTurn Approach point.
				// These points are placed before the bezier of the U turn.
				inline constexpr float UTurnApproachPointAngle = 20.f;

				// Scales the max attack distance to find beyond which distance we consider the target as extremely far and
				// perform a regular move towards it first.
				inline constexpr float MaxAttackDistanceScale = 1.5f;
			}

			// If the final destination is within this incline degree range, then the vehicle will reduce throttle.
			// If not the vehicle will not reduce throttle as it is slowed by gravity.
			inline constexpr uint64 TrackVehicleIncline = 5;

			// How low the speed of a vehicle will count to being stuck.
			inline constexpr float StuckSpeedThreshold = 30.f;

			// Determines how strong the gravity is applied to the tank's mesh.
			inline float TankTrackGravityMultiplier = 0.5f;

			// If above this threshold the tank will try to unflip the vehicle.
			inline constexpr float TankPitchRollConstrainAngle = 45.f;
			
			inline constexpr float VehicleOffNavAreaProjectionMlt = 1.33;

			// The distance used as offset to the path finding point for units in the squad
			// to make the squad move more spread out.
			inline constexpr float SqPathFinding_OffsetDistance = 75.f;
			// The offset / spread of the squad when moving to the final destination.
			inline constexpr float SqPathFinding_FinalDestSpread = 150.f;


			// How big the nav radius gets around the target location for the squad to move to per 2 units increase.
			inline constexpr float OffsetPer2UnitsInSquadnavigation = 150.f;

			inline constexpr float SquadUnitAcceptanceRadius = 30.f;
			inline constexpr float SquadUnitCargoEntranceAcceptanceRadius = 350.f;

			// At this distance the squad can instantly pickup the weapon, to prevent errors where the overlap event will not
			// occur properly.
			inline constexpr float SquadUnitWeaponPickupDistance = 250.f;
			inline constexpr float SquadUnitFieldConstructionDistance = 250.f;

			inline FVector RTSToNavProjectionExtent = FVector(300.f, 300.f, 100.f);

			// At this distance the squad can instantly scavenge the object, to prevent errors where the overlap event will not
			// occur properly.
			// takes 100 as avg radius for object into account.
			inline constexpr float SquadUnitScavengeDistance = 350.f;

			// Extent used to project potential harvester positions to the navmesh.
			inline constexpr float HarvesterPositionProjectedExtent = 850.f;

			// Distance beyond the cached building-mesh bounds used to place a backup drop-off destination.
			inline constexpr float HarvesterBackupDropOffMeshClearance = 100.f;

			// Extra 2D arrival tolerance around a projected backup drop-off destination.
			inline constexpr float HarvesterBackupDropOffAcceptanceMargin = 200.f;

			inline constexpr float MinTimeBetweenDropOffNotificationHarvester = 12.5f;

			// Extent used in X-Y to project potential formation locations for enemy formations.
			inline constexpr float EnemyFormationPositionProjectionExtent = 200.f;
		}

		namespace Environment
		{
			constexpr float RTSDecalHeight = 50.f;
		}

		namespace FoW
		{
			inline const FName TagUnitInEnemyVision = "IsInEnemyVision";
			// On an AI-owned unit while the fog, and nothing else, hides it from the human: other AI players
			// still see such a unit. Set and cleared by UFowComp only.
			inline const FName TagUnitHiddenByFog = "IsHiddenByFog";
			inline constexpr float VisibleEnoughToRevealEnemy = 0.10;
			// Note that enemy vision is binary as either a player unit is in enemy vision which means that the particle
			// associated with this unit has size 1 or not in which case the size is zero.
			inline constexpr float VisibleEnoughToRevealPlayer = 0.20;
		}

		namespace Turret
		{
			// The amount of cm we subtract from the max range of the turret to obtain a radius within which we
			// search for a valid target.
			inline constexpr float RangeMargin = 201.f;
			// Base time between idle turret animations.
			inline constexpr float RotateAnimationInterval = 15.f;
			inline constexpr float RotateAnimationFlux = 3.f;

			// Minimum elapsed time between turret-driven move-to-target reissues while already moving.
			inline constexpr float MoveToTargetReissueElapsedSeconds = 2.0f;
		}

		namespace Projectile
		{
			// Projectile pool size for smallarms.
			inline constexpr int32 SmallArmsProjectilePoolSize = 1024;
			// Global speed scale for every projectile: weapon data (applied once after InitAllGameWeaponData),
			// small arms tracers and ability-launched attached rockets.
			inline constexpr float GlobalProjectileSpeedMlt = 1.4f;
			// Gravity-timed arcs (artillery/mortar SetupArcedLaunch and its ascent fallback) take their flight time from
			// apex height and gravity, not speed. Gravity x Mlt^2 keeps the same arc shape and divides flight time by Mlt.
			inline constexpr float GlobalArcGravityMlt = GlobalProjectileSpeedMlt * GlobalProjectileSpeedMlt;
			inline constexpr int32 SmallArmsProjectileSpeed = static_cast<int32>(7500 * GlobalProjectileSpeedMlt);
			// Projectile pool size for tank projectiles.
			inline constexpr int32 TankProjectilePoolSize = 64;
			// For any regular tank weapon.
			inline constexpr float BaseProjectileSpeed = 7000;
			// For high velocity guns.
			inline constexpr float HighVelocityProjectileSpeed = 8000;
			// For He shells and slower projectiles.
			inline constexpr float HEProjectileSpeed = 5500;

			namespace ProjectilesVfx
			{
				// Defines how large the launch smoke and muzzle flash can grow.
				inline constexpr float MaxLaunchVfxMlt = 1.5f;
				// Basic width for 75mm projectiles.
				inline constexpr float BaseShellWidth = 16.f;
				inline constexpr float APShellWidthMlt = 1.0;
				inline constexpr float APBCShellWidthMlt = 1.0;
				inline constexpr float HEShellWidthMlt = 1.8f;
				inline constexpr float FireShellWidthMlt = 1.8f;
				inline constexpr float HEATShellWidthMlt = 1.2f;
				inline constexpr float APCRShellWidthMlt = 0.8;
				inline const FVector RailGunProjectileScaleBase = FVector(1.0f, 1.0f, 1.0f);
			}
		}

		namespace Construction
		{
			// How many Material Instances the construction preview supports.
			inline constexpr int MaxNumberMaterialsOnPreviewMesh = 30;

			// Amount of incline degrees buildings are allowed to be placed on a hill.
			inline constexpr float DegreesAllowedOnHill = 5;

			// The amount of cms added to each trace point on a preview mesh to check if the slope is too steep.
			inline constexpr float AddedHeightToTraceSlopeCheckPoint = 100.f;

			// Amount of cms with which we calculated gird squares to help the player place buildings.
			inline constexpr float GridSnapSize = 50.f;


			// Name part that sockets need to have to be recognized as BXP sockets.
			const FString BxpSocketTrigger = "BXP";

			namespace FieldDefense
			{
				// Ground samples per footprint axis when checking the incline of a field defense placement.
				inline constexpr int32 InclineSamplesPerAxis = 5;

				// Keeps the outer samples just inside the footprint so they do not measure the neighbouring tiles.
				inline constexpr float InclineSampleInset = 10.f;

				// How far above and below the placement the incline traces start and end; covers steep hills.
				inline constexpr float InclineTraceHalfHeight = 2000.f;

				// How far one ground sample may lie above or below the footprint's average plane (bumps, ditches).
				inline constexpr float MaxHeightDeviationFromPlane = 75.f;

				// Half height of the box that keeps a planned field defense's footprint blocked for other buildings.
				inline constexpr float PlannedFootprintBlockerHalfHeight = 400.f;

				// Keeps the blocker of a planned footprint off the neighbouring grid tiles.
				inline constexpr float PlannedFootprintBlockerInset = 2.f;

				// Edge length of the cells that sample a field defense mesh's top-down silhouette (FMeshFootprintMask).
				// A cell lands wholly in one tile, so a thin edge strip can shift by half a cell along the tile's
				// border; at 5 cm that stays well inside the coverage threshold below (10 cm cells missed 3 % tiles).
				inline constexpr float FootprintMaskCellSize = 5.f;

				// The share of a grid tile that the mesh's silhouette must cover before the tile joins the footprint;
				// 2.5 % of a 2.05 m tile is a 32 x 32 cm corner or a 5 cm strip along a whole edge. Below it the mesh
				// only grazes the tile, such as a round berm's curve cutting a diagonal tile's corner.
				inline constexpr float MinFootprintTileCoverage = 0.025f;

				// Triangles that lie wholly below this local height are buried skirts and leave the silhouette out.
				inline constexpr float FootprintVisibleMinZ = 0.f;
			}
		}

		namespace Training
		{
			// The maximum amount of training items a trainer can have in the queue.
			inline constexpr uint32 MaxTrainingQueueSize = 128;

			inline constexpr int32 TimeRemainingStartAsyncLoading = 2;

			// How many field defenses a trainer may have placed that have not started their construction yet.
			inline constexpr int32 MaxPlannedFieldDefenses = 8;
		}

		namespace ActionUI
		{
			// Defines the maximum lenght for an ability array of a unit.
			inline constexpr int32 MaxAbilitiesForActionUI = 15;
		}

		namespace Resources
		{
			// Used to check if a spot at a resource for harvesting is already occupied by another harvester.
			// The higher this value, the more widely a harvester location will block other harvester locations;
			// for small resources a too large radius may prevent the harvester from finding a spot.
			inline constexpr float HarvesterLocationBlockageRadiusSquared = 2500.f;

			// How often the harvester should check if it is idle and if so it will resume harvesting operations.
			inline constexpr float HarvesterIdleCheckInterval = 5.f;
		}

		namespace HealthCompAndHealthBar
		{
			// Divide the max health by this to obtain the amount of slices.
			constexpr int32 HPBarSliceRatio = 85;
			// Divide the max FireThreshold by this to obtain the amount of slices.
			constexpr int32 FireThresholdBarSliceRatio = 50;
		}


		// If the absolute value of the angular velocity of the tank is below this value, the tank will consider
		// the movement as straight
		inline constexpr float AngleIgnoreLeftRightTrackAnim = 5.f;
	}


	namespace UIUX
	{
		// The amount of UE cms that determines the max distance the mouse can be away from the camera;
		// still checking for collision with the landscape.
		inline constexpr float SightDistanceMouse = 10000;

		// Camera zoom limits, zoom/pan/movement speeds and pitch limit live in URTSCameraDeveloperSettings
		// (Project Settings -> RTS -> Camera) so they can be swapped for cinematic values.
		inline constexpr float ZoomForPlayerStartOverview = 10000.f;
		inline constexpr float DefaultTerrainHeight = 110.f;
		// How long the player needs to hover an actor to get the hover popup.
		inline static float HoverTime = 0.5f;
		// How much the mouse needs to have moved in pixels for the hover popup to disappear.
		inline static float HoverMouseMoveThreshold = 2.f;
		// How many pixels (Screen space) the mouse needs to move for dragging logic to be triggered.
		inline static constexpr float MouseDragThreshold = 2.f;


		namespace TechTree
		{
			inline constexpr float TechTreeWidth = 5000.f;
			inline constexpr float TechTreeHeight = 3000.f;
			// if set to true we invert the mouse navigation on the tech tree.
			inline constexpr bool bUseTechTreeMouseDragNavigation = true;
			inline constexpr float PanSpeed = 1.f;
			inline constexpr float PanSmoothness = 10;
		}


		namespace ClickVfx
		{
			inline constexpr int MaxAmountPlacementEffects = 64;
		}
	}

	namespace Optimization
	{
		// Minimum weapon calibre that can trigger tank hull fire feedback.
		inline constexpr int32 MinCalibreWeaponFeedback = 19;
		// Minimum weapon calibre that can trigger camera shake.
		inline constexpr int32 MinCalibreCameraShake = 87;

		// Below this distance we always consider the unit within FOV.
		inline constexpr float DistanceAlwaysConsiderUnitInFOV = 4000.f;
		inline constexpr float DistanceAlwaysConsiderUnitInFOVSquared = DistanceAlwaysConsiderUnitInFOV *
			DistanceAlwaysConsiderUnitInFOV;
		// The distance outside of FOV we consider the unit to be far away and is optimized the most.
		inline constexpr float OutOfFOVConsideredFarAwayUnit = 8000.f;
		inline constexpr float OutOfFOVConsideredFarAwayUnitSquared = OutOfFOVConsideredFarAwayUnit *
			OutOfFOVConsideredFarAwayUnit;

		// If a component ticks and is out of FOV but close this is the multiplier used to determine the new tick time.
		inline constexpr float OutofFOVCloseTickTimeMlt = 2.f;
		// If a component ticks and is out of FOV and considered far then this is the multiplier we use to determine the new tick time.
		inline constexpr float OutofFOVFarTickTimeMlt = 5.f;

		// If a ticking component has 0.f as tick time then this is the tick time used out of Fov close.
		inline constexpr float ImportantTickCompOutOfFOVCloseTickRate = 0.33;

		// If a ticking component has 0.f as tick time then this is the tick time used out of Fov far.
		inline constexpr float ImportantTickCompOutOfFOVFarTickRate = 1.f;

		namespace Tank
		{
			// For tanks we use the same tick interval in full fov as in close out of fov to ensure smooth rotate towards.
			inline constexpr float OutOfFOVFar_TankTickInterval = 0.5f;
		}

		namespace Turrets
		{
			inline constexpr float OutOfFOVClose_TurretTickInterval = 0.2f;
			inline constexpr float OutOfFOVFar_TurretTickInterval = 0.5f;
		}


		namespace CharacterMovement
		{
			// How often we tick out of fov close character movement components.
			inline constexpr float OutOfFOVClose_CharacterMovementTickInterval = 0.2f;
			inline constexpr int32 OutOfFOVClose_CharacterMovementSimulationSteps = 4;

			// How often we tick out of fov far character movement components.
			inline constexpr float OutOfFOVFar_CharacterMovementTickInterval = 0.5f;
			inline constexpr int32 OutOfFOVFar_CharacterMovementSimulationSteps = 2;
		}


		namespace CleanUp
		{
			// How often the GameUnitManager cleans the unit arrays of invalid pointers, in seconds.
			constexpr float UnitMngrCleanUpInterval = 5.f;
			// How often the GameResourceManager cleans the Resource and DropOff arrays of invalid pointers, in seconds.
			constexpr float ResourceMngrCleanUpInterval = 10.f;
		}


		// Determines the orientation frequency of the HealthBar towards the camera.
		// at 30 fps, this is 1.0f/30.0f = 0.03333f
		inline constexpr float OrientHealthBarInterval = 0.03333f;
		inline constexpr float UpdateIntervalProgressBar = 0.1f;
		// Update at 15 fps: 1/15 = 0.0666666666666667
		inline constexpr float UpdateEngineSoundsInterval = 0.0666666666666667;
		inline constexpr float UpdateSquadAnimInterval = 0.00666666666666667;
		inline constexpr float TurretTickInterval = 0.0167;
		inline constexpr float UpdateChassisVFXInterval = 0.33;
		// How often the projectile traces in front to see if it hits something.
		inline constexpr float ProjectileTraceInterval = 0.15;
		// How often marker widgets in screen space are updated to point to their world space location.
		inline constexpr float UpdateMarkerWidgetInterval = 0.1f;
	}

	namespace Debugging
	{
		constexpr bool GNomadicSkeletalAttachments_Compile_DebugSymbols = false;
		constexpr bool GCampaignConnectionGeneration_Compile_DebugSymbols = false;
		constexpr bool GCampaignBacktracking_Report_Compile_DebugSymbols = false;
		constexpr bool GCampaignBacktracking_Compile_DebugSymbols = false;
		constexpr bool GWorldFow_Compile_DebugSymbols = false;
		// Overlap logic; tanks evasion.
		constexpr bool GTankOverlaps_Compile_DebugSymbols = false;
		constexpr bool GTankModuleSystem_Compile_DebugSymbols = false;
		constexpr bool GWpoTreeAndFoliage_Compile_DebugSymbols = false;
		// Debug enemy controller
		constexpr bool GEnemyController_Compile_DebugSymbols = false;
		constexpr bool GEnemyController_StrategicAI_Compile_DebugSymbols = false;
		constexpr bool GEnemyController_NavDetector_DebugSymbols = false;
		constexpr bool GEnemyController_DirectControl_Compile_DebugSymbols = false;
		constexpr bool ExplosionsManager_Compile_DebugSymbols = false;
		constexpr bool GPlayerStartLocations_Compile_DebugSymbols = false;
		constexpr bool GCamera_Player_Compile_DebugSymbols = false;
		// Debug info about the units registered at the unit manager.
		constexpr bool GUnitManager_Compile_DebugSymbols = false;
		constexpr bool GAction_UI_Compile_DebugSymbols = false;
		constexpr bool GBuilding_Mode_Compile_DebugSymbols = false;
		constexpr bool GTurret_Master_Compile_DebugSymbols = false;
		constexpr bool GEmbedded_Turret_Compile_DebugSymbols = false;
		// Team weapon crew arming, disarming and reload synced reaction montages.
		constexpr bool GTeamWeapon_CrewAnimations_Compile_DebugSymbols = false;
		// Hull Weapon components.
		constexpr bool GHull_Weapons_Compile_DebugSymbols = false;
		constexpr bool GTargetAimOffsets_Compile_DebugSymbols = false;
		constexpr bool GTargetAcquisition_Compile_DebugSymbols = false;
		constexpr bool GAOELibrary_Compile_DebugSymbols = false;
		// Damage taken on actors
		constexpr bool GDamage_System_Compile_DebugSymbols = false;
		// ICommands.
		constexpr bool GCommands_Compile_DebugSymbols = false;
		constexpr bool GArchProjectile_Compile_DebugSymbols = false;
		// Reinforcement provider and ability debug draws.
		constexpr bool GReinforcementAbility_Compile_DebugSymbols = false;
		constexpr bool GPathFollowing_Compile_DebugSymbols = false;
		constexpr bool GRTSNavAgents_Compile_DebugSymbols = false;
		constexpr bool GPathFindingCosts_Compile_DebugSymbols = false;
		// Track animation
		constexpr bool GVehicle_Track_Animation_Compile_DebugSymbols = false;
		// Wheel Animation
		constexpr bool GVehicle_Wheel_Animation_Compile_DebugSymbols = false;
		constexpr bool GConstruction_Preview_Compile_DebugSymbols = false;
		constexpr bool GPlayerClickAndAction_Compile_DebugSymbols = false;
		constexpr bool GPlayerSelection_Compile_DebugSymbols = false;
		// Harvesting
		constexpr bool GHarvestResources_Compile_DebugSymbols = false;
		constexpr bool ResourcesShowOccupyingHarvesters = false;
		constexpr bool GWeapon_ArmorPen_Compile_DebugSymbols = false;
		constexpr bool GArmorCalculation_Compile_DebugSymbols = false;
		constexpr bool GArmorCalculation_Resistances_Compile_DebugSymbols = false;
		constexpr bool GSquadUnit_Weapons_Compile_DebugSymbols = false;
		constexpr bool GSquadUnit_SwitchPickUp_Weapons_Compile_DebugSymbols = false;
		constexpr bool GScavenging_Compile_DebugSymbols = false;
		constexpr bool GRepair_Compile_DebugSymbols = false;
		constexpr bool GTechTree_Compile_DebugSymbols = false;
		constexpr bool GBuildRadius_Compile_DebugSymbols = false;
		// Card system
		constexpr bool GCardSystem_Compile_DebugSymbols = false;
		constexpr bool GFowSystem_Compile_DebugSymbols = false;
		constexpr bool GFowComponents_Compile_DebugSymbols = false;
		constexpr bool GAsyncTargetFinding_Compile_DebugSymbols = false;
		// Compile cover-search visualization and diagnostic commands while the first phase is being tuned.
		constexpr bool GCoverFinder_Compile_DebugSymbols = true;
		constexpr bool GControlGroups_Compile_DebugSymbols = false;
		constexpr bool GMouseHover_Compile_DebugSymbols = false;
		// Formations layout calculations.
		constexpr bool GFormations_Compile_DebugSymbols = false;
		// Physical Materials / Surface Types
		constexpr bool GPhysicalMaterialSurfaces_Compile_DebugSymbols = false;
		// Crushable actor debugging messages.
		constexpr bool GCrushableActors_Compile_DebugSymbols = false;
		// Compile debug for destructable actors taking damage.
		constexpr bool GDestructableActors_Compile_DebugSymbols = false;
		// The Small arms projectile pool.
		constexpr bool GProjectilePooling_Compile_DebugSymbols = false;
		// The experience system.
		constexpr bool GExperienceSystem_Compile_DebugSymbols = false;
		// Missions
		constexpr bool GMissions_CompileDebugSymbols = false;
		// Player audio / voiceline controller
		constexpr bool GAudioController_Compile_DebugSymbols = false;
		// Player rotation arrow
		constexpr bool GPlayerRotationArrow_Compile_DebugSymbols = false;
		// Training component
		constexpr bool GTrainingComponent_Compile_DebugSymbols = false;
		// Debug landscape divider system.
		constexpr bool GLandscapeDivider_Compile_DebugSymbols = false;
		// Debug Landscape deform manager.
		constexpr bool GLandscapeDeformManager_Compile_DebugSymbols = false;
		// Debug Healthcomponent, healthbar.
		constexpr bool GHealthComponent_Compile_DebugSymbols = false;
		// Optimization component.
		constexpr bool GOptimComponent_Compile_DebugSymbols = false;
		// For aircraft movement.
		constexpr bool GAircraftMovement_Compile_DebugSymbols = false;
		// For Aircraft bombing.
		constexpr bool GBombBay_Compile_DebugSymbols = false;
		// Ammo tracking system.
		constexpr bool GAmmoTracking_Compile_DebugSymbols = false;
		// Debug World Path Finding
		constexpr bool GWorldCampaign_DivisionPathing_Compile_DebugSymbols = false;
		
	}
}

// On debugging sounds.
// stat sounds -debug
// au.debug.sounds 1
// for 3d visualization:
// 
