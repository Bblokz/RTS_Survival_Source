#include "StrikeDivisionSkirmishComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "SkirmishFuelRoute.h"

#include "Algo/AnyOf.h"
#include "Components/MeshComponent.h"
#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BxpCraneRig/BxpCraneRigComponent.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/RTSTrenchModification.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyBaseTrenchComponent/EnemyBaseTrenchComponent.h"
#include "RTS_Survival/Enemy/Fallback/EnemyFallbackSubsystem.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/GameState/GameResourceManager/GameResourceManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackPhysicsMovementComp/TrackPhysicsMovement.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitGroundRecovery/RTSUnitGroundRecovery.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "SkirmishEnemyController.h"

namespace StrikeDivisionSkirmish
{
	constexpr float ThinkInterval = 2.f;
	constexpr int32 PointLimit = 100;
	constexpr int32 UnitLimit = 36;
	constexpr int32 NormalCombatOptionCount = 5;
	constexpr float SiteResourceDistance = 1800.f;
	constexpr float MaxDeployedResourceDistance = 2500.f;
	constexpr float ExistingDropOffDistance = 4600.f;
	constexpr float ResourceSearchDistance = 24000.f;
	constexpr int32 ResourcesPerPoint = 50;
	// A building site's navmesh point lies this close above or below the landscape; more means it is on a prop.
	constexpr float MaxSiteHeightAboveLandscape = 35.f;
	// The corners checked for landscape lie at this part of the footprint radius from the site's middle.
	constexpr float SiteCornerClearanceFraction = 0.7f;

	// Standalone structures (built in place like the player's field defenses).
	constexpr float CraneFootprintClearance = 1150.f;
	// Half the widest pit it builds: the raised Pak 40 pit (2026-12-15), whose slab feet reach about 8.8 m out.
	constexpr float PitFootprintClearance = 900.f;
	const TCHAR* const MGTowerClass = TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/MGTower/Ger_BXP_GerMGTower.Ger_BXP_GerMGTower_C");
	const TCHAR* const Pak40PitClass = TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/Ger_BXP_GerPit_Pak40.Ger_BXP_GerPit_Pak40_C");

	namespace Trench
	{
		constexpr int32 PointCost = 3;
		// Points a trench leaves for the next truck of the build order.
		constexpr int32 ReservedForBuildOrder = 6;
		constexpr int32 MaxLines = 1;
		constexpr int32 MaxLinesTurtle = 3;
		constexpr double RetrySeconds = 20.0;
		constexpr float LineLength = 1500.f;
		// Past the HQ's first truck ring (2800) and the Turtle's pits (4300), inside the second truck ring (5000).
		constexpr float LineRadius = 4650.f;
		constexpr float NomadClearance = 1500.f;
		constexpr float StandaloneClearance = 400.f;
		// Tried in this order: straight at the enemy first, then either side of it.
		constexpr float LineYawOffsets[] = {0.f, 28.f, -28.f, 56.f, -56.f, 84.f, -84.f};
	}

	namespace Crane
	{
		const TCHAR* const ClassPath = TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/SupplyCrane/Ger_Bxp_SupplyCrane.Ger_Bxp_SupplyCrane_C");
		constexpr int32 PointCost = 20;
		constexpr double BuildTime = 30.0;
		// Between the HQ's first truck ring (2800) and its second (5000). A base that has grown around that ring
		// leaves no room on it for a replacement crane: the next rings lie between the second truck ring and the
		// pit ring, and past the pit ring.
		constexpr float SiteRadii[] = {3900.f, 5900.f, 7900.f};
		constexpr int32 SiteSamples = 16;
		constexpr float NomadClearance = 2400.f;

		// The crane's own queue: an outer ring of pits around the HQ, past the trucks' rings.
		constexpr int32 DefensePointCost = 8;
		constexpr double DefenseBuildTime = 16.0;
		constexpr int32 MaxDefenses = 8;
		// Points the crane queue leaves for the next truck of the build order.
		constexpr int32 ReservedForBuildOrder = 12;
		constexpr float DefenseRadius = 6800.f;
		constexpr int32 DefenseSamples = 16;
		constexpr float DefenseNomadClearance = 2100.f;
		constexpr float DefenseSpacing = 1800.f;
		const TCHAR* const DefenseClasses[] = {
			MGTowerClass,
			Pak40PitClass,
			TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/Ger_BXP_GerPit_Mortar.Ger_BXP_GerPit_Mortar_C"),
			TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/Ger_BXP_GerPit_Flak37.Ger_BXP_GerPit_Flak37_C"),
		};
	}

	// Building points per minute that come in by themselves.
	constexpr float PassiveBuildingPointsPerMinute = 12.f;

	/** @return The resources one point costs with the AI's harvest bonus; never below one. */
	int32 GetResourcesPerPoint(const float HarvestIncomeMultiplier)
	{
		return FMath::Max(1, FMath::RoundToInt(ResourcesPerPoint / FMath::Max(HarvestIncomeMultiplier, KINDA_SMALL_NUMBER)));
	}

	int32 GetPointsFromStock(const int32 Stock, const int32 CurrentPoints, const int32 StockPerPoint = ResourcesPerPoint)
	{
		return FMath::Max(0, FMath::Min(Stock / FMath::Max(1, StockPerPoint), PointLimit - CurrentPoints));
	}

	template <typename SubtypeType>
	FTrainingOption Option(const EAllUnitType Type, const SubtypeType Subtype)
	{
		return FTrainingOption(Type, static_cast<uint8>(Subtype));
	}

	ENomadicSubtype GetSubtype(const ANomadicVehicle& Nomad)
	{
		const URTSComponent* RTS = Nomad.FindComponentByClass<URTSComponent>();
		return IsValid(RTS) ? RTS->GetSubtypeAsNomadicSubtype() : ENomadicSubtype::Nomadic_None;
	}

	bool IsDeployed(const ANomadicVehicle* Nomad)
	{
		return UEnemyFallbackSubsystem::GetIsUnitActorAlive(Nomad) &&
			Nomad->GetNomadicStatus() == ENomadStatus::Building;
	}

	ANomadicVehicle* FindNomad(const TArray<ANomadicVehicle*>& Nomads, const ENomadicSubtype Subtype,
		const bool bDeployed)
	{
		ANomadicVehicle* const* Match = Nomads.FindByPredicate([Subtype, bDeployed](const ANomadicVehicle* Nomad)
		{
			return GetSubtype(*Nomad) == Subtype && (!bDeployed || IsDeployed(Nomad));
		});
		return Match != nullptr ? *Match : nullptr;
	}

	bool HasBuildingPrerequisites(const ENomadicSubtype Subtype, const TArray<ANomadicVehicle*>& Nomads)
	{
		const auto HasBuilding = [&Nomads](const ENomadicSubtype Required)
		{
			return FindNomad(Nomads, Required, true) != nullptr;
		};
		switch (Subtype)
		{
		case ENomadicSubtype::Nomadic_GerMechanizedDepot:
			return HasBuilding(ENomadicSubtype::Nomadic_GerGammaFacility);
		case ENomadicSubtype::Nomadic_GerLightSteelForge:
			return HasBuilding(ENomadicSubtype::Nomadic_GerGammaFacility) &&
				HasBuilding(ENomadicSubtype::Nomadic_GerBarracks);
		case ENomadicSubtype::Nomadic_GerMedTankFactory:
		case ENomadicSubtype::Nomadic_GerCommunicationCenter:
			return HasBuilding(ENomadicSubtype::Nomadic_GerMechanizedDepot) ||
				HasBuilding(ENomadicSubtype::Nomadic_GerLightSteelForge);
		case ENomadicSubtype::Nomadic_GerExperimentalUnitsFactory:
			return HasBuilding(ENomadicSubtype::Nomadic_GerMedTankFactory) &&
				HasBuilding(ENomadicSubtype::Nomadic_GerCommunicationCenter);
		default:
			return true;
		}
	}

	bool HasResource(const UGameResourceManager* Resources, const ERTSResourceType Type)
	{
		return IsValid(Resources) && Resources->GetCopyOfMapResources().ContainsByPredicate(
			[Type](const TWeakObjectPtr<UResourceComponent>& WeakResource)
			{
				const UResourceComponent* Resource = WeakResource.Get();
				return IsValid(Resource) && Resource->GetResourceType() == Type && Resource->StillContainsResources();
			});
	}

	struct FCombatOption
	{
		ENomadicSubtype Producer;
		FTrainingOption Unit;
		int32 Cost;
	};

	const FCombatOption CombatOptions[] = {
		{ENomadicSubtype::Nomadic_GerBarracks, Option(EAllUnitType::UNType_Squad, ESquadSubtype::Squad_Ger_JagerTruppKar98k), 4},
		{ENomadicSubtype::Nomadic_GerMechanizedDepot, Option(EAllUnitType::UNType_Tank, ETankSubtype::Tank_Sdkfz_221), 6},
		{ENomadicSubtype::Nomadic_GerLightSteelForge, Option(EAllUnitType::UNType_Tank, ETankSubtype::Tank_PzIII_J), 9},
		{ENomadicSubtype::Nomadic_GerMedTankFactory, Option(EAllUnitType::UNType_Tank, ETankSubtype::Tank_PzIII_M), 12},
		{ENomadicSubtype::Nomadic_GerExperimentalUnitsFactory, Option(EAllUnitType::UNType_Tank, ETankSubtype::Tank_PantherD), 16},
		{ENomadicSubtype::Nomadic_GerExperimentalUnitsFactory, Option(EAllUnitType::UNType_Tank, ETankSubtype::Tank_SturmTiger), 20},
		{ENomadicSubtype::Nomadic_GerExperimentalUnitsFactory, Option(EAllUnitType::UNType_Tank, ETankSubtype::Tank_E100), 24}
	};

	// The same producers and prices with the units of the Breakthrough Doctrine, which has the same buildings.
	const FCombatOption BreakthroughOptions[] = {
		{ENomadicSubtype::Nomadic_GerBarracks, Option(EAllUnitType::UNType_Squad, ESquadSubtype::Squad_Ger_JagerTruppKar98k), 4},
		{ENomadicSubtype::Nomadic_GerMechanizedDepot, Option(EAllUnitType::UNType_Tank, ETankSubtype::Tank_Sdkfz250_37mm), 6},
		{ENomadicSubtype::Nomadic_GerLightSteelForge, Option(EAllUnitType::UNType_Tank, ETankSubtype::Tank_PzIV_F1), 9},
		{ENomadicSubtype::Nomadic_GerMedTankFactory, Option(EAllUnitType::UNType_Tank, ETankSubtype::Tank_PzIV_G), 12},
		{ENomadicSubtype::Nomadic_GerExperimentalUnitsFactory, Option(EAllUnitType::UNType_Tank, ETankSubtype::Tank_TigerH1), 16},
		{ENomadicSubtype::Nomadic_GerExperimentalUnitsFactory, Option(EAllUnitType::UNType_Tank, ETankSubtype::Tank_KingTiger), 20},
		{ENomadicSubtype::Nomadic_GerExperimentalUnitsFactory, Option(EAllUnitType::UNType_Tank, ETankSubtype::Tank_Maus), 24}
	};
	// PreferredCombatOption gives places in either list.
	static_assert(UE_ARRAY_COUNT(BreakthroughOptions) == UE_ARRAY_COUNT(CombatOptions));

	TConstArrayView<FCombatOption> GetCombatOptions(const ERTSFaction Faction)
	{
		return Faction == ERTSFaction::GerBreakthroughDoctrine ? MakeArrayView(BreakthroughOptions) : MakeArrayView(CombatOptions);
	}

	void RemoveUnusedDepotMovement(ANomadicVehicle& Depot)
	{
		const UTrackPhysicsMovement* Movement = Depot.GetTrackPhysicsMovement();
		if (!IsValid(Movement))
		{
			return;
		}

		// The depot Blueprint still carries an unused movement component alongside the native driver.
		const FName UnusedMovementName(TEXT("TrackPhysicsMovementComp"));
		TInlineComponentArray<UTrackPhysicsMovement*> Components(&Depot);
		for (UTrackPhysicsMovement* Component : Components)
		{
			if (IsValid(Component) && Component != Movement && Component->GetFName() == UnusedMovementName &&
				!Component->GetHasConfiguredChassis())
			{
				Component->SetIsAnchored(true);
				Component->DestroyComponent();
				UE_LOG(LogTemp, Display, TEXT("SKIRMISH_DEPOT_REMOVED_UNUSED_MOVEMENT actor=%s"), *Depot.GetName());
			}
		}
	}

	bool IsMilitaryProducer(const ENomadicSubtype Subtype)
	{
		for (const FCombatOption& Entry : CombatOptions)
		{
			if (Entry.Producer == Subtype)
			{
				return true;
			}
		}
		return false;
	}

	bool IsMilitaryOrder(const FTrainingOption& Unit, const ENomadicSubtype Producer)
	{
		const auto GetIsOrder = [&Unit, Producer](const FCombatOption& Entry)
		{
			return Entry.Unit == Unit && Entry.Producer == Producer;
		};
		return Algo::AnyOf(CombatOptions, GetIsOrder) || Algo::AnyOf(BreakthroughOptions, GetIsOrder);
	}

	int32 PreferredCombatOption(const ESkirmishBuildFocus Focus, const int32 ProductionCount)
	{
		switch (Focus)
		{
		case ESkirmishBuildFocus::InfantryAndArmoredCars: return ProductionCount % 2;
		case ESkirmishBuildFocus::TankLover: return 3;
		case ESkirmishBuildFocus::HeavyTankRoller: return UE_ARRAY_COUNT(CombatOptions) - 1;
		case ESkirmishBuildFocus::Turtle: return 0;
		default: return ProductionCount % NormalCombatOptionCount;
		}
	}
}

ASkirmishEnemyController* UStrikeDivisionSkirmishComponent::GetController() const
{
	return Cast<ASkirmishEnemyController>(GetOwner());
}

void UStrikeDivisionSkirmishComponent::BeginPlay()
{
	Super::BeginPlay();
	ASkirmishEnemyController* const Controller = GetController();
	if (not IsValid(Controller) || not Controller->HasAuthority() || FRTSNetRole::GetIsConnectedClient(*this)
		|| not Controller->GetIsStrikeDivision())
	{
		return;
	}
	LastThinkTime = GetWorld()->GetTimeSeconds();
	GetWorld()->GetTimerManager().SetTimer(ThinkTimer, this, &ThisClass::Think,
		StrikeDivisionSkirmish::ThinkInterval, true);
}

void UStrikeDivisionSkirmishComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ThinkTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void UStrikeDivisionSkirmishComponent::Think()
{
	using namespace StrikeDivisionSkirmish;
	const ASkirmishEnemyController* Controller = GetController();
	if (!IsValid(Controller) || !IsValid(GetStrategy()))
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	const float Elapsed = FMath::Max(0.f, Now - LastThinkTime);
	LastThinkTime = Now;
	constexpr float SecondsPerMinute = 60.f;
	BuildingPointRemainder += Elapsed * PassiveBuildingPointsPerMinute * GetStrategy()->GetPassiveIncomeMultiplier()
		/ SecondsPerMinute;
	const int32 EarnedPoints = FMath::FloorToInt(BuildingPointRemainder);
	AddPoints(FMath::Min(EarnedPoints, PointLimit - GetBuildingPoints()), true);
	BuildingPointRemainder -= EarnedPoints;

	const ACPPGameState* State = FRTS_Statics::GetGameState(this);
	const UGameResourceManager* Resources = IsValid(State) ? State->GetGameResourceManager() : nullptr;
	if (IsValid(Resources))
	{
		CollectStock(*Resources);
	}
	ManageHarvesters(Resources);

	TArray<ANomadicVehicle*> Nomads;
	for (TActorIterator<ANomadicVehicle> It(GetWorld()); It; ++It)
	{
		ANomadicVehicle* Nomad = *It;
		if (FRTSPlayers::GetOwningPlayerOfActor(Nomad) != Controller->GetControlledPlayer() ||
			!UEnemyFallbackSubsystem::GetIsUnitActorAlive(Nomad))
		{
			continue;
		}
		Nomads.Add(Nomad);
		if (GetSubtype(*Nomad) == ENomadicSubtype::Nomadic_GerHq)
		{
			bHadHQ = true;
		}
		if (IsDeployed(Nomad) && !DeployedBuildings.Contains(Nomad))
		{
			DeployedBuildings.Add(Nomad);
			++DeployedBuildingCount;
			if (IsMilitaryProducer(GetSubtype(*Nomad)))
			{
				++DeployedMilitaryProducerCount;
			}
			if (const FDeploymentOrder* Deployment = Deployments.Find(Nomad))
			{
				const UResourceComponent* Field = Deployment->ExpansionField.Get();
				if (IsValid(Field) && IsValid(Field->GetOwner()) && Field->StillContainsResources() &&
					FVector::DistSquared2D(Nomad->GetActorLocation(), Field->GetOwner()->GetActorLocation()) <=
						FMath::Square(MaxDeployedResourceDistance))
				{
					++ExpansionCount;
				}
			}
		}
	}
	for (auto It = Deployments.CreateIterator(); It; ++It)
	{
		if (!UEnemyFallbackSubsystem::GetIsUnitActorAlive(It.Key().Get()) || IsDeployed(It.Key().Get()))
		{
			It.RemoveCurrent();
		}
	}
	for (auto It = DeployedBuildings.CreateIterator(); It; ++It)
	{
		if (!(*It).IsValid())
		{
			It.RemoveCurrent();
		}
	}
	for (auto It = CombatUnits.CreateIterator(); It; ++It)
	{
		if (!UEnemyFallbackSubsystem::GetIsUnitActorAlive((*It).Get()))
		{
			It.RemoveCurrent();
		}
	}

	PlanDefense(Nomads);
	PlanTrenches(Nomads);
	PlanCrane(Nomads);
	PlanCraneDefense(Nomads);
	PlanBuilding(Nomads, Resources);
	PlanTraining(Nomads, Resources);
	AdvanceOrder(BuildingOrder, true);
	AdvanceOrder(TrainingOrder, false);
}

void UStrikeDivisionSkirmishComponent::CollectStock(const UGameResourceManager& Resources)
{
	using namespace StrikeDivisionSkirmish;
	const UEnemyStrategicAIComponent* Strategy = GetStrategy();
	const int32 StockPerPoint = GetResourcesPerPoint(IsValid(Strategy) ? Strategy->GetHarvestIncomeMultiplier() : 1.f);
	for (const TWeakObjectPtr<UResourceDropOff>& WeakDropOff :
		Resources.GetCopyOfResourceDropOffsOfPlayer(GetController()->GetControlledPlayer()))
	{
		UResourceDropOff* DropOff = WeakDropOff.Get();
		if (!IsValid(DropOff) || !DropOff->GetIsDropOffActive())
		{
			continue;
		}
		for (const ERTSResourceType Type : DropOff->GetResourcesSupported())
		{
			if (Type != ERTSResourceType::Resource_Metal && Type != ERTSResourceType::Resource_Radixite)
			{
				continue;
			}
			const bool bBuilding = Type == ERTSResourceType::Resource_Metal;
			const int32 CurrentPoints = bBuilding ? GetBuildingPoints() : GetTrainingPoints();
			const int32 Points = GetPointsFromStock(DropOff->GetDropOffAmountStored(Type), CurrentPoints, StockPerPoint);
			if (Points > 0)
			{
				DropOff->RemoveResources(Type, Points * StockPerPoint);
				AddPoints(Points, bBuilding);
				int32& EarnedPoints = bBuilding ? BuildingPointsFromStock : TrainingPointsFromStock;
				EarnedPoints += Points;
			}
		}
	}
}

void UStrikeDivisionSkirmishComponent::ManageHarvesters(const UGameResourceManager* Resources)
{
	using namespace StrikeDivisionSkirmish;
	if (!IsValid(Resources))
	{
		return;
	}
	const bool bHasRadixite = HasResource(Resources, ERTSResourceType::Resource_Radixite);
	const bool bHasMetal = HasResource(Resources, ERTSResourceType::Resource_Metal);
	const int32 Player = GetController()->GetControlledPlayer();
	int32 RadixiteHarvesterCount = 0;
	int32 MetalHarvesterCount = 0;
	ManagedHarvesterCount = 0;
	TArray<UHarvester*> IdleHarvesters;
	for (TActorIterator<ATankMaster> It(GetWorld()); It; ++It)
	{
		ATankMaster* Tank = *It;
		if (FRTSPlayers::GetOwningPlayerOfActor(Tank) != Player ||
			!UEnemyFallbackSubsystem::GetIsUnitActorAlive(Tank))
		{
			continue;
		}
		UHarvester* Harvester = Tank->FindComponentByClass<UHarvester>();
		if (!IsValid(Harvester) || Harvester->GetIsCombatUnit())
		{
			continue;
		}
		++ManagedHarvesterCount;
		const ERTSResourceType Current = Harvester->GetAutonomousResourceType();
		if (Current == ERTSResourceType::Resource_Radixite && bHasRadixite)
		{
			++RadixiteHarvesterCount;
		}
		else if (Current == ERTSResourceType::Resource_Metal && bHasMetal)
		{
			++MetalHarvesterCount;
		}
		else
		{
			IdleHarvesters.Add(Harvester);
		}
	}
	for (UHarvester* Harvester : IdleHarvesters)
	{
		const bool bCanGatherRadixite = bHasRadixite && Harvester->GetCanHarvestResource(ERTSResourceType::Resource_Radixite);
		const bool bCanGatherMetal = bHasMetal && Harvester->GetCanHarvestResource(ERTSResourceType::Resource_Metal);
		if (bCanGatherRadixite && (!bCanGatherMetal || RadixiteHarvesterCount <= MetalHarvesterCount))
		{
			Harvester->StartAutonomousHarvest(ERTSResourceType::Resource_Radixite);
			++RadixiteHarvesterCount;
		}
		else if (bCanGatherMetal)
		{
			Harvester->StartAutonomousHarvest(ERTSResourceType::Resource_Metal);
			++MetalHarvesterCount;
		}
	}
}

void UStrikeDivisionSkirmishComponent::PlanBuilding(const TArray<ANomadicVehicle*>& Nomads,
	const UGameResourceManager* Resources)
{
	using namespace StrikeDivisionSkirmish;
	for (ANomadicVehicle* Nomad : Nomads)
	{
		const FDeploymentOrder* Deployment = Deployments.Find(Nomad);
		if (!Nomad->GetIsInTruckMode() || GetSubtype(*Nomad) < ENomadicSubtype::Nomadic_GerHq ||
			(Deployment && Deployment->RetryAt > GetWorld()->GetTimeSeconds()))
		{
			continue;
		}
		FVector Destination;
		UResourceComponent* ExpansionField = nullptr;
		if (!TryFindDeploymentSite(*Nomad, Nomads, Resources, Destination, ExpansionField))
		{
			UE_LOG(LogTemp, Verbose, TEXT("SKIRMISH_STRIKE_DEPLOY_NO_SITE truck=%s at=%s"),
				*Nomad->GetName(), *Nomad->GetActorLocation().ToCompactString());
			continue;
		}
		const ECommandQueueError OrderResult = Nomad->CreateBuildingAtLocation(Destination, Nomad->GetActorRotation(), true);
		UE_LOG(LogTemp, Display, TEXT("SKIRMISH_STRIKE_DEPLOY_ORDER truck=%s at=%s site=%s retry=%d result=%d"),
			*Nomad->GetName(), *Nomad->GetActorLocation().ToCompactString(), *Destination.ToCompactString(),
			Deployment ? 1 : 0, static_cast<int32>(OrderResult));
		if (OrderResult == ECommandQueueError::NoError)
		{
			Deployments.Add(Nomad, FDeploymentOrder{Destination, GetWorld()->GetTimeSeconds() + 90.0, ExpansionField});
		}
	}
	if (!BuildingOrder.Option.IsNone())
	{
		return;
	}

	ANomadicVehicle* HQ = FindNomad(Nomads, ENomadicSubtype::Nomadic_GerHq, true);
	if (!IsValid(HQ))
	{
		if (!bHadHQ)
		{
			TrySpawn(Option(EAllUnitType::UNType_Nomadic, ENomadicSubtype::Nomadic_GerHq), nullptr, 0, true);
		}
		return;
	}

	if (FindNomad(Nomads, ENomadicSubtype::Nomadic_GerBarracks, true) &&
		TryOrderAdditionalDropOff(*HQ, Nomads, Resources))
	{
		return;
	}
	const ESkirmishBuildFocus Focus = GetController()->GetBuildFocus();
	TArray<TPair<ENomadicSubtype, int32>> BuildPlan;
	if (Focus == ESkirmishBuildFocus::HeavyTankRoller)
	{
		BuildPlan.Emplace(ENomadicSubtype::Nomadic_GerRefinery, 7);
		BuildPlan.Emplace(ENomadicSubtype::Nomadic_GerMetalVault, 8);
	}
	BuildPlan.Emplace(ENomadicSubtype::Nomadic_GerBarracks, 6);
	BuildPlan.Emplace(ENomadicSubtype::Nomadic_GerGammaFacility, 8);
	BuildPlan.Emplace(ENomadicSubtype::Nomadic_GerMechanizedDepot, 7);
	if (Focus != ESkirmishBuildFocus::HeavyTankRoller)
	{
		BuildPlan.Emplace(ENomadicSubtype::Nomadic_GerRefinery, 7);
		BuildPlan.Emplace(ENomadicSubtype::Nomadic_GerMetalVault, 8);
	}
	BuildPlan.Emplace(ENomadicSubtype::Nomadic_GerLightSteelForge, 9);
	BuildPlan.Emplace(ENomadicSubtype::Nomadic_GerMedTankFactory, 12);
	BuildPlan.Emplace(ENomadicSubtype::Nomadic_GerCommunicationCenter, 10);
	BuildPlan.Emplace(ENomadicSubtype::Nomadic_GerExperimentalUnitsFactory, 16);

	for (const auto& Entry : BuildPlan)
	{
		if (!FindNomad(Nomads, Entry.Key, false) && HasBuildingPrerequisites(Entry.Key, Nomads))
		{
			if ((Entry.Key == ENomadicSubtype::Nomadic_GerRefinery &&
				!HasResource(Resources, ERTSResourceType::Resource_Radixite)) ||
				(Entry.Key == ENomadicSubtype::Nomadic_GerMetalVault &&
				!HasResource(Resources, ERTSResourceType::Resource_Metal)))
			{
				continue;
			}
			if (TrySpawn(Option(EAllUnitType::UNType_Nomadic, Entry.Key), HQ, Entry.Value, true))
			{
				return;
			}
			// Save for the next available step in the build order.
			if (GetBuildingPoints() < Entry.Value)
			{
				return;
			}
		}
	}
}

bool UStrikeDivisionSkirmishComponent::TryOrderAdditionalDropOff(ANomadicVehicle& HQ,
	const TArray<ANomadicVehicle*>& Nomads, const UGameResourceManager* Resources)
{
	using namespace StrikeDivisionSkirmish;
	const double Now = GetWorld()->GetTimeSeconds();
	if (!IsValid(Resources) || Now < NextExpansionReviewAt || GetBuildingPoints() < 7)
	{
		return false;
	}
	NextExpansionReviewAt = Now + 10.0;

	const TPair<ENomadicSubtype, int32> DropOffs[] = {
		{ENomadicSubtype::Nomadic_GerRefinery, 7}, {ENomadicSubtype::Nomadic_GerMetalVault, 8}
	};
	for (const auto& Entry : DropOffs)
	{
		const TArray<ANomadicVehicle*> Existing = Nomads.FilterByPredicate([Subtype = Entry.Key](const ANomadicVehicle* Nomad)
		{
			return GetSubtype(*Nomad) == Subtype;
		});
		// At most two drop-offs of either type, with the first in service before buying the second.
		if (Existing.Num() != 1 || !IsDeployed(Existing[0]) || GetBuildingPoints() < Entry.Value)
		{
			continue;
		}
		FVector Destination;
		UResourceComponent* Field = nullptr;
		if (TryFindDeploymentSite(*Existing[0], Nomads, Resources, Destination, Field, false) &&
			TrySpawn(Option(EAllUnitType::UNType_Nomadic, Entry.Key), &HQ, Entry.Value, true))
		{
			return true;
		}
	}
	return false;
}

void UStrikeDivisionSkirmishComponent::PlanTraining(const TArray<ANomadicVehicle*>& Nomads,
	const UGameResourceManager* Resources)
{
	using namespace StrikeDivisionSkirmish;
	const ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	if (!TrainingOrder.Option.IsNone() || !IsValid(Spawner))
	{
		return;
	}
	const ESkirmishBuildFocus Focus = GetController()->GetBuildFocus();
	const int32 HarvesterTarget = Focus == ESkirmishBuildFocus::HeavyTankRoller ? 4 : 2;
	ANomadicVehicle* HQ = FindNomad(Nomads, ENomadicSubtype::Nomadic_GerHq, true);
	if (IsValid(HQ))
	{
		const bool bHasRadixite = HasResource(Resources, ERTSResourceType::Resource_Radixite);
		const bool bHasMetal = HasResource(Resources, ERTSResourceType::Resource_Metal);
		const FTrainingOption Harvester = Option(EAllUnitType::UNType_Tank, ETankSubtype::Tank_PzI_Harvester);
		if ((bHasRadixite || bHasMetal) && ManagedHarvesterCount < HarvesterTarget &&
			TrySpawn(Harvester, HQ, 3, false))
		{
			return;
		}
	}
	if (CombatUnits.Num() >= GetController()->GetGermanUnitLimit(UnitLimit))
	{
		return;
	}
	const TConstArrayView<FCombatOption> Options = GetCombatOptions(GetController()->GetGermanFaction());
	const int32 Preferred = PreferredCombatOption(Focus, ProducedUnitCount);
	for (int32 Index = Preferred; Index >= 0; --Index)
	{
		const FCombatOption& Entry = Options[Index];
		if (ANomadicVehicle* Building = FindNomad(Nomads, Entry.Producer, true);
			Building && Spawner->GetHasClassForTrainingOption(Entry.Unit))
		{
			if (TrySpawn(Entry.Unit, Building, Entry.Cost, false) || GetTrainingPoints() < Entry.Cost)
			{
				return;
			}
		}
	}
	// A surviving higher-tier producer can still train after the barracks is lost.
	for (int32 Index = Preferred + 1; Index < Options.Num(); ++Index)
	{
		const FCombatOption& Entry = Options[Index];
		if (ANomadicVehicle* Building = FindNomad(Nomads, Entry.Producer, true);
			Building && Spawner->GetHasClassForTrainingOption(Entry.Unit))
		{
			if (TrySpawn(Entry.Unit, Building, Entry.Cost, false) || GetTrainingPoints() < Entry.Cost)
			{
				return;
			}
		}
	}
}

bool UStrikeDivisionSkirmishComponent::TryFindDeploymentSite(const ANomadicVehicle& Truck,
	const TArray<ANomadicVehicle*>& Nomads, const UGameResourceManager* Resources, FVector& OutLocation,
	UResourceComponent*& OutExpansionField, const bool bAllowLocalSite) const
{
	using namespace StrikeDivisionSkirmish;
	UWorld* World = GetWorld();
	const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!IsValid(Nav))
	{
		return false;
	}
	const FVector Origin = Truck.GetActorLocation();
	FVector PathStart = Origin;
	if (IsDeployed(&Truck))
	{
		FNavLocation ProjectedStart;
		if (!Nav->ProjectPointToNavigation(Origin, ProjectedStart, FVector(2200.f, 2200.f, 650.f)))
		{
			return false;
		}
		PathStart = ProjectedStart.Location;
	}
	const ENomadicSubtype Subtype = GetSubtype(Truck);
	ERTSResourceType TargetType = ERTSResourceType::Resource_None;
	if (Subtype == ENomadicSubtype::Nomadic_GerRefinery)
	{
		TargetType = ERTSResourceType::Resource_Radixite;
	}
	else if (Subtype == ENomadicSubtype::Nomadic_GerMetalVault)
	{
		TargetType = ERTSResourceType::Resource_Metal;
	}

	const UStaticMesh* Preview = Truck.GetPreviewMesh();
	const double Clearance = IsValid(Preview)
		? FMath::Max(600.0, FVector2D(Preview->GetBounds().BoxExtent).Size()) : 600.0;
	const auto TrySample = [&](const FVector& Center, const float Radius, const bool bIncludeCenter, const double PreferredYawOffset = 0.)
	{
		const int32 FirstSample = bIncludeCenter ? -1 : 0;
		const double ApproachAngle = FMath::Atan2(Origin.Y - Center.Y, Origin.X - Center.X);
		for (int32 Sample = FirstSample; Sample < 12; ++Sample)
		{
			const double Angle = ApproachAngle + PreferredYawOffset + Sample * (UE_TWO_PI / 12.f);
			const FVector Desired = Sample < 0 ? Center :
				Center + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * Radius;
			FNavLocation Projected;
			if (!Nav->ProjectPointToNavigation(Desired, Projected, FVector(300.f, 300.f, 650.f)))
			{
				continue;
			}
			const bool bNearBuilding = Nomads.ContainsByPredicate([&](ANomadicVehicle* Other)
			{
				if (Other == &Truck)
				{
					return false;
				}
				const UStaticMesh* OtherPreview = Other->GetPreviewMesh();
				const double OtherClearance = IsValid(OtherPreview)
					? FVector2D(OtherPreview->GetBounds().BoxExtent).Size() : 600.0;
				const FDeploymentOrder* Deployment = Deployments.Find(Other);
				const FVector OtherLocation = Deployment ? Deployment->Destination : Other->GetActorLocation();
				return FVector::DistSquared2D(Projected.Location, OtherLocation) <
					FMath::Square(Clearance + OtherClearance + 250.0);
			});
			if (bNearBuilding || GetIsNearStandalone(Projected.Location, static_cast<float>(Clearance + 250.0))
				|| not GetIsSiteOnLandscape(Projected.Location, static_cast<float>(Clearance)))
			{
				continue;
			}
			UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(
				GetWorld(), PathStart, Projected.Location, const_cast<ANomadicVehicle*>(&Truck));
			if (FVector::DistSquared2D(Origin, Projected.Location) > FMath::Square(90.f) &&
				(!IsValid(Path) || !Path->IsValid() || Path->IsPartial()))
			{
				continue;
			}
			OutLocation = Projected.Location;
			return true;
		}
		return false;
	};

	if (TargetType != ERTSResourceType::Resource_None && IsValid(Resources))
	{
		struct FField
		{
			UResourceComponent* Resource;
			double Score;
		};

		const auto DropOffs = Resources->GetCopyOfResourceDropOffsOfPlayer(GetController()->GetControlledPlayer());
		TArray<FField> Fields;
		for (const TWeakObjectPtr<UResourceComponent>& WeakResource : Resources->GetCopyOfMapResources())
		{
			UResourceComponent* Field = WeakResource.Get();
			if (!IsValid(Field) || !IsValid(Field->GetOwner()) || !Field->StillContainsResources() ||
				Field->GetResourceType() != TargetType)
			{
				continue;
			}
			const FVector Location = Field->GetOwner()->GetActorLocation();
			const double Distance = FVector::Dist2D(Origin, Location);
			if (Distance > ResourceSearchDistance || DropOffs.ContainsByPredicate([&](const auto& Entry)
			{
				const UResourceDropOff* DropOff = Entry.Get();
				return IsValid(DropOff) && IsValid(DropOff->GetOwner()) && DropOff->GetIsDropOffActive() &&
					DropOff->GetResourcesSupported().Contains(TargetType) &&
					FVector::DistSquared2D(Location, DropOff->GetOwner()->GetActorLocation()) <
						FMath::Square(ExistingDropOffDistance);
			}))
			{
				continue;
			}
			Fields.Add({Field, Distance - FMath::Min(4000.0, Field->GetTotalAmount() * 2.0)});
		}
		Fields.Sort([](const FField& A, const FField& B) { return A.Score < B.Score; });
		for (int32 Index = 0; Index < FMath::Min(Fields.Num(), 3); ++Index)
		{
			if (TrySample(Fields[Index].Resource->GetOwner()->GetActorLocation(), SiteResourceDistance, false))
			{
				OutExpansionField = Fields[Index].Resource;
				return true;
			}
		}
	}

	const ANomadicVehicle* HQ = FindNomad(Nomads, ENomadicSubtype::Nomadic_GerHq, true);
	const FVector Center = IsValid(HQ) ? HQ->GetActorLocation() : Origin;
	OutExpansionField = nullptr;
	// Group military producers across the HQ from the refinery so their exits avoid harvester traffic.
	double YardOffset = 0.;
	const ANomadicVehicle* Refinery = FindNomad(Nomads, ENomadicSubtype::Nomadic_GerRefinery, true);
	if (IsValid(HQ) && IsValid(Refinery) && IsMilitaryProducer(Subtype))
	{
		const FVector Yard = Center - Refinery->GetActorLocation();
		YardOffset = FMath::Atan2(Yard.Y, Yard.X) - FMath::Atan2(Origin.Y - Center.Y, Origin.X - Center.X);
	}
	return bAllowLocalSite && (TrySample(Center, 2800.f, !IsValid(HQ), YardOffset)
		|| TrySample(Center, 5000.f, false, YardOffset));
}

bool UStrikeDivisionSkirmishComponent::GetIsSiteOnLandscape(const FVector& Site, const float Clearance) const
{
	using namespace StrikeDivisionSkirmish;
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	// Navmesh also lies on top of rocks, platforms and wrecks, and can hang over the map border. A truck cannot
	// unpack up there: it drove to such a site, failed to arrive twice and cancelled, again and again.
	FVector Surface;
	if (not FRTSUnitGroundRecovery::TryFindLandscapeSurface(*World, Site, Surface)
		|| FMath::Abs(Site.Z - Surface.Z) > MaxSiteHeightAboveLandscape)
	{
		return false;
	}
	// The whole building must stand on the map, not only its middle.
	const float CornerOffset = Clearance * SiteCornerClearanceFraction;
	for (const FVector2D& Corner : {FVector2D(1.0, 1.0), FVector2D(1.0, -1.0), FVector2D(-1.0, 1.0), FVector2D(-1.0, -1.0)})
	{
		const FVector CornerLocation = Site + FVector(Corner.X * CornerOffset, Corner.Y * CornerOffset, 0.0);
		if (not FRTSUnitGroundRecovery::TryFindLandscapeSurface(*World, CornerLocation, Surface))
		{
			return false;
		}
	}
	return true;
}

bool UStrikeDivisionSkirmishComponent::TrySpawn(const FTrainingOption& Option, ANomadicVehicle* Producer,
	const int32 Cost, const bool bBuilding)
{
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	UEnemyStrategicAIComponent* Strategy = GetStrategy();
	if (!IsValid(Strategy) || !IsValid(Spawner) || !Spawner->GetHasClassForTrainingOption(Option))
	{
		return false;
	}
	if (Cost > 0 && bBuilding && !Strategy->TrySpendBuildingPoints(Cost))
	{
		return false;
	}
	if (!bBuilding)
	{
		int32& Points = Strategy->GetEditableEnemyTrainingState().TrainingPoints;
		if (Points < Cost)
		{
			return false;
		}
		Points -= Cost;
	}
	FProductionOrder& Order = bBuilding ? BuildingOrder : TrainingOrder;
	Order.Option = Option;
	Order.Producer = Producer;
	Order.Cost = Cost;
	Order.ReadyAt = GetWorld()->GetTimeSeconds() + Cost * (bBuilding ? 0.75f : 1.5f);
	Order.bNeedsProducer = IsValid(Producer);
	return true;
}

void UStrikeDivisionSkirmishComponent::AdvanceOrder(FProductionOrder& Order, const bool bBuilding)
{
	using namespace StrikeDivisionSkirmish;
	if (Order.Option.IsNone() || Order.Request != INDEX_NONE || Order.ReadyAt > GetWorld()->GetTimeSeconds())
	{
		return;
	}
	ANomadicVehicle* Producer = Order.Producer.Get();
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	if ((Order.bNeedsProducer && !IsDeployed(Producer)) || !IsValid(Spawner))
	{
		AddPoints(Order.Cost, bBuilding);
		Order = {};
		return;
	}

	const ASkirmishEnemyController* Controller = GetController();
	FTransform SpawnTransform = Controller->GetActorTransform();
	if (IsValid(Producer))
	{
		const UTrainerComponent* Trainer = Producer->GetTrainerComponent();
		const FTrainerSettings Settings = IsValid(Trainer) ? Trainer->GetTrainerSettings() : FTrainerSettings{};
		if (!IsValid(Settings.TrainingMesh) || !Settings.TrainingMesh->DoesSocketExist(Settings.SpawnSocketName) ||
			!Trainer->GetSpawnTransform(SpawnTransform))
		{
			FVector BoundsOrigin;
			FVector BoundsExtent;
			Producer->GetActorBounds(true, BoundsOrigin, BoundsExtent);
			SpawnTransform = FTransform(Producer->GetActorRotation(), Producer->GetActorLocation() +
				Producer->GetActorForwardVector() * (FVector2D(BoundsExtent).Size() + 550.f));
		}
	}
	FNavLocation Projected;
	const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const FVector WantedSpawnLocation = SpawnTransform.GetLocation();
	const bool bOnNavmesh = IsValid(Nav) && Nav->ProjectPointToNavigation(WantedSpawnLocation, Projected,
		FVector(750.f, 750.f, 750.f));
	if (bOnNavmesh)
	{
		SpawnTransform.SetLocation(Projected.Location);
	}
	UE_LOG(LogTemp, Display, TEXT("SKIRMISH_STRIKE_SPAWN player=%d option=%s producer=%s wanted=%s on_navmesh=%d at=%s"),
		Controller->GetControlledPlayer(), *Order.Option.GetTrainingName(), *GetNameSafe(Producer),
		*WantedSpawnLocation.ToCompactString(), bOnNavmesh ? 1 : 0, *SpawnTransform.GetLocation().ToCompactString());

	if (Order.Option.UnitType == EAllUnitType::UNType_Tank || Order.Option.UnitType == EAllUnitType::UNType_Nomadic)
	{
		const FVector Location = SpawnTransform.GetLocation();
		const FVector TraceRange(0, 0, 2500);
		constexpr double VehicleSpawnClearance = 140.0;
		FHitResult Ground;
		if (GetWorld()->LineTraceSingleByChannel(Ground, Location + TraceRange, Location - TraceRange,
			COLLISION_TRACE_LANDSCAPE))
		{
			SpawnTransform.SetLocation(Ground.ImpactPoint + FVector(0, 0, VehicleSpawnClearance));
		}
	}

	const int32 Request = NextRequest++;
	const FTrainingOption Option = Order.Option;
	Order.Request = Request;
	const TWeakObjectPtr<UStrikeDivisionSkirmishComponent> WeakThis(this);
	if (!Spawner->AsyncSpawnOptionAtLocation(Option, SpawnTransform.GetLocation(), this, Request,
		[WeakThis](const FTrainingOption& SpawnedOption, AActor* Unit, const int32 ID)
		{
			if (UStrikeDivisionSkirmishComponent* Component = WeakThis.Get())
			{
				Component->FinishSpawn(ID, SpawnedOption, Unit);
			}
		}, SpawnTransform.Rotator(), Controller->GetControlledPlayer()))
	{
		FinishSpawn(Request, Option, nullptr);
	}
}

void UStrikeDivisionSkirmishComponent::FinishSpawn(const int32 Request, const FTrainingOption& Option, AActor* Unit)
{
	using namespace StrikeDivisionSkirmish;
	const bool bBuilding = BuildingOrder.Request == Request;
	FProductionOrder& Order = bBuilding ? BuildingOrder : TrainingOrder;
	if (Order.Request != Request)
	{
		return;
	}
	const ASkirmishEnemyController* Controller = GetController();
	if (!IsValid(Unit) || FRTSPlayers::GetOwningPlayerOfActor(Unit) != Controller->GetControlledPlayer())
	{
		Controller->LogSpawnedUnitOwnerMismatch(Unit);
		AddPoints(Order.Cost, bBuilding);
	}
	else if (bBuilding)
	{
		const ENomadicSubtype Subtype = static_cast<ENomadicSubtype>(Option.SubtypeValue);
		bHadHQ |= Subtype == ENomadicSubtype::Nomadic_GerHq;
		if (Subtype == ENomadicSubtype::Nomadic_GerMechanizedDepot)
		{
			if (ANomadicVehicle* Depot = Cast<ANomadicVehicle>(Unit))
			{
				StrikeDivisionSkirmish::RemoveUnusedDepotMovement(*Depot);
			}
		}
	}
	else if (const ANomadicVehicle* Producer = Order.Producer.Get();
		IsValid(Producer) && IsMilitaryOrder(Option, GetSubtype(*Producer)))
	{
		++ProducedUnitCount;
		CombatUnits.Add(Unit);
		if (UEnemyStrategicAIComponent* Strategy = GetStrategy())
		{
			Strategy->OnBuildingTrainerUnitSpawned(Option, Unit, Unit->GetActorLocation());
		}
	}
	Order = {};
}

bool UStrikeDivisionSkirmishComponent::GetDeploymentDestination(const ANomadicVehicle* Truck,
	FVector& OutDestination) const
{
	const FDeploymentOrder* Deployment = Deployments.Find(const_cast<ANomadicVehicle*>(Truck));
	if (Deployment == nullptr)
	{
		return false;
	}
	OutDestination = Deployment->Destination;
	return true;
}

FString UStrikeDivisionSkirmishComponent::DescribeOrders() const
{
	const auto Describe = [](const FProductionOrder& Order)
	{
		return Order.Option.IsNone() ? FString(TEXT("none")) : FString::Printf(TEXT("%s(request=%d ready_at=%.0f producer=%s)"),
			*Order.Option.GetTrainingName(), Order.Request, Order.ReadyAt, *GetNameSafe(Order.Producer.Get()));
	};
	return FString::Printf(TEXT("building=%s training=%s deployments=%d"), *Describe(BuildingOrder),
		*Describe(TrainingOrder), Deployments.Num());
}

UEnemyStrategicAIComponent* UStrikeDivisionSkirmishComponent::GetStrategy() const
{
	const ASkirmishEnemyController* Controller = GetController();
	return IsValid(Controller) ? Controller->GetEnemyStrategicAIComponent() : nullptr;
}

int32 UStrikeDivisionSkirmishComponent::GetTrainingPoints() const
{
	UEnemyStrategicAIComponent* Strategy = GetStrategy();
	return IsValid(Strategy) ? Strategy->GetEditableEnemyTrainingState().TrainingPoints : 0;
}

int32 UStrikeDivisionSkirmishComponent::GetBuildingPoints() const
{
	const UEnemyStrategicAIComponent* Strategy = GetStrategy();
	return IsValid(Strategy) ? Strategy->GetBuildingPoints() : 0;
}

void UStrikeDivisionSkirmishComponent::AddPoints(const int32 Points, const bool bBuilding)
{
	UEnemyStrategicAIComponent* Strategy = GetStrategy();
	if (!IsValid(Strategy) || Points <= 0)
	{
		return;
	}
	if (bBuilding)
	{
		Strategy->AddBuildingPoints(Points);
	}
	else
	{
		Strategy->AddBonusTrainingPoints(Points);
	}
}



void UStrikeDivisionSkirmishComponent::PlanDefense(const TArray<ANomadicVehicle*>& Nomads)
{
	constexpr double BuildTime = 12.0;
	constexpr int32 PointCost = 8;
	const double Now = GetWorld()->GetTimeSeconds();
	if (ABuildingExpansion* Defense = ActiveDefense.Get(); IsValid(Defense) && Defense->IsUnitAlive())
	{
		const float Elapsed = static_cast<float>(Now - DefenseStartedAt);
		Defense->SyncFieldDefenseConstructionProgress(BuildTime, Elapsed, false);
		if (Elapsed >= BuildTime)
		{
			Defense->FinishFieldDefenseConstruction();
			ActiveDefense.Reset();
		}
		return;
	}

	const ASkirmishEnemyController* Controller = GetController();
	if (Controller->GetBuildFocus() != ESkirmishBuildFocus::Turtle || GetBuildingPoints() < PointCost)
	{
		return;
	}
	using namespace StrikeDivisionSkirmish;
	const ANomadicVehicle* HQ = FindNomad(Nomads, ENomadicSubtype::Nomadic_GerHq, true);
	if (!IsValid(HQ))
	{
		return;
	}

	Defenses.RemoveAll([](const TWeakObjectPtr<ABuildingExpansion>& Defense)
	{
		return !UEnemyFallbackSubsystem::GetIsUnitActorAlive(Defense.Get());
	});
	if (Defenses.Num() >= 3)
	{
		return;
	}
	const TCHAR* DefenseClass = Defenses.Num() == 0 ? MGTowerClass : Pak40PitClass;
	if (ABuildingExpansion* Defense = TryStartStandalone(DefenseClass, HQ->GetActorLocation(), 4300.f, 12, 2100.f,
		2300.f, PointCost, Nomads))
	{
		DefenseStartedAt = Now;
		ActiveDefense = Defense;
		Defenses.Add(Defense);
	}
}

void UStrikeDivisionSkirmishComponent::PlanTrenches(const TArray<ANomadicVehicle*>& Nomads)
{
	using namespace StrikeDivisionSkirmish;
	const ASkirmishEnemyController* Controller = GetController();
	UEnemyBaseTrenchComponent* Trenches = Controller->GetEnemyBaseTrenchComponent();
	UEnemyStrategicAIComponent* Strategy = GetStrategy();
	const ANomadicVehicle* HQ = FindNomad(Nomads, ENomadicSubtype::Nomadic_GerHq, true);
	if (not IsValid(Trenches) || not IsValid(Strategy) || not IsValid(HQ))
	{
		return;
	}
	// The strategic AI of this side may not build, so the trench component's own think step sets none.
	if (const ARTSTrenchModification* Position = Trenches->TrySetTrenchPosition())
	{
		UE_LOG(LogTemp, Display, TEXT("SKIRMISH_STRIKE_TRENCH_POSITION player=%d type=%s points=%d"),
			Controller->GetControlledPlayer(), *Global_GetBxpTypeEnumAsString(Position->GetModificationType()),
			GetBuildingPoints());
	}
	TrenchLines.RemoveAll([](const TWeakObjectPtr<ARTSFieldTrench>& Line) { return not Line.IsValid(); });
	const double Now = GetWorld()->GetTimeSeconds();
	const int32 MaxLines = Controller->GetBuildFocus() == ESkirmishBuildFocus::Turtle ? Trench::MaxLinesTurtle : Trench::MaxLines;
	if (TrenchLines.Num() >= MaxLines || Now < NextTrenchAt || not GetCanStartTrenchLine())
	{
		return;
	}
	NextTrenchAt = Now + Trench::RetrySeconds;
	const FVector Origin = HQ->GetActorLocation();
	const FVector2D Threat = FindThreatDirection(Origin);
	if (Threat.IsNearlyZero())
	{
		LogTrenchLineWait(TEXT("enemy_base"));
		return;
	}
	// One site per try, so a site that does not fit (a cliff, a building) is passed over on the next try.
	const float YawOffset = Trench::LineYawOffsets[TrenchSitesTried % UE_ARRAY_COUNT(Trench::LineYawOffsets)];
	++TrenchSitesTried;
	const FVector2D Outward = Threat.GetRotated(YawOffset);
	const FVector2D Along(-Outward.Y, Outward.X);
	const FVector2D Centre = FVector2D(Origin) + Outward * Trench::LineRadius;
	FEnemyTrenchDigArea Area;
	Area.Centre = Origin;
	Area.BuildRadius = Trench::LineRadius + Trench::LineLength;
	Area.bBlockedByDestructibles = true;
	Area.IsKeptOut = [this, &Nomads](const FVector& Point) { return GetIsTrenchSiteKeptOut(Point, Nomads); };
	ARTSFieldTrench* Line = Trenches->DigPlannedTrench(
		Area, {Centre - Along * Trench::LineLength * 0.5f, Centre + Along * Trench::LineLength * 0.5f}, Trench::LineLength);
	if (not IsValid(Line) || not Strategy->TrySpendBuildingPoints(Trench::PointCost))
	{
		LogTrenchLineWait(TEXT("free_site"));
		return;
	}
	TrenchLines.Add(Line);
	TrenchLineWaitsFor = NAME_None;
	UE_LOG(LogTemp, Display, TEXT("SKIRMISH_STRIKE_TRENCH player=%d pieces=%d points=%d"),
		Controller->GetControlledPlayer(), Line->GetPieces().Num(), GetBuildingPoints());
}

bool UStrikeDivisionSkirmishComponent::GetCanStartTrenchLine()
{
	using namespace StrikeDivisionSkirmish;
	// Not before the first military building stands: the opening build order comes first.
	if (DeployedMilitaryProducerCount == 0)
	{
		LogTrenchLineWait(TEXT("military_building"));
		return false;
	}
	if (GetBuildingPoints() < Trench::PointCost + Trench::ReservedForBuildOrder)
	{
		LogTrenchLineWait(TEXT("building_points"));
		return false;
	}
	return true;
}

void UStrikeDivisionSkirmishComponent::LogTrenchLineWait(const FName WaitsFor)
{
	if (TrenchLineWaitsFor == WaitsFor)
	{
		return;
	}
	TrenchLineWaitsFor = WaitsFor;
	UE_LOG(LogTemp, Display, TEXT("SKIRMISH_STRIKE_TRENCH_WAIT player=%d waits_for=%s points=%d"),
		GetController()->GetControlledPlayer(), *WaitsFor.ToString(), GetBuildingPoints());
}

FVector2D UStrikeDivisionSkirmishComponent::FindThreatDirection(const FVector& From) const
{
	const ASkirmishEnemyController* Controller = GetController();
	const ANomadicVehicle* NearestHostile = nullptr;
	float NearestDistanceSquared = TNumericLimits<float>::Max();
	for (TActorIterator<ANomadicVehicle> It(GetWorld()); It; ++It)
	{
		const float DistanceSquared = FVector::DistSquared2D(It->GetActorLocation(), From);
		if (DistanceSquared < NearestDistanceSquared && UEnemyFallbackSubsystem::GetIsUnitActorAlive(*It) &&
			FRTSPlayers::IsActorHostileToPlayer(*It, Controller->GetControlledPlayer()))
		{
			NearestHostile = *It;
			NearestDistanceSquared = DistanceSquared;
		}
	}
	if (IsValid(NearestHostile))
	{
		return (FVector2D(NearestHostile->GetActorLocation()) - FVector2D(From)).GetSafeNormal();
	}
	// A hostile AI without base trucks (the Soviets): start positions are no secret in a skirmish.
	FVector2D NearestStart = FVector2D::ZeroVector;
	for (TActorIterator<ASkirmishEnemyController> Other(GetWorld()); Other; ++Other)
	{
		const float DistanceSquared = FVector::DistSquared2D(Other->GetActorLocation(), From);
		if (*Other != Controller && DistanceSquared < NearestDistanceSquared &&
			FRTSPlayers::AreHostile(Controller->GetControlledPlayer(), Other->GetControlledPlayer()))
		{
			NearestStart = FVector2D(Other->GetActorLocation());
			NearestDistanceSquared = DistanceSquared;
		}
	}
	return NearestStart.IsZero() ? FVector2D::ZeroVector : (NearestStart - FVector2D(From)).GetSafeNormal();
}

bool UStrikeDivisionSkirmishComponent::GetIsTrenchSiteKeptOut(const FVector& Point,
	const TArray<ANomadicVehicle*>& Nomads) const
{
	using namespace StrikeDivisionSkirmish;
	if (GetIsNearStandalone(Point, Trench::StandaloneClearance))
	{
		return true;
	}
	const auto IsNear = [&Point](const FVector& Other)
	{
		return FVector::DistSquared2D(Point, Other) < FMath::Square(Trench::NomadClearance);
	};
	// Trucks on their way keep their destination free, like the standalone structures do.
	for (const auto& Deployment : Deployments)
	{
		if (IsNear(Deployment.Value.Destination))
		{
			return true;
		}
	}
	return Nomads.ContainsByPredicate([&IsNear](const ANomadicVehicle* Nomad) { return IsNear(Nomad->GetActorLocation()); });
}

ABuildingExpansion* UStrikeDivisionSkirmishComponent::GetStandingCrane() const
{
	ABuildingExpansion* Standing = Crane.Get();
	return UEnemyFallbackSubsystem::GetIsUnitActorAlive(Standing)
		&& Standing->GetBuildingExpansionStatus() == EBuildingExpansionStatus::BXS_Built ? Standing : nullptr;
}

void UStrikeDivisionSkirmishComponent::PlanCrane(const TArray<ANomadicVehicle*>& Nomads)
{
	using namespace StrikeDivisionSkirmish;
	const double Now = GetWorld()->GetTimeSeconds();
	if (CraneSlot.Building.IsValid())
	{
		if (UpdateStandaloneSlot(CraneSlot, Now))
		{
			UE_LOG(LogTemp, Display, TEXT("SKIRMISH_STRIKE_CRANE_BUILT player=%d"),
				GetController()->GetControlledPlayer());
		}
		return;
	}
	if (UEnemyFallbackSubsystem::GetIsUnitActorAlive(Crane.Get()))
	{
		return;
	}
	if (GetController()->GetGermanFaction() != ERTSFaction::GerStrikeDivision)
	{
		// The other German players have no crane either.
		return;
	}
	// Like the player's: the crane unlocks with the Gamma Facility. It comes before the rest of the build order.
	const ANomadicVehicle* HQ = FindNomad(Nomads, ENomadicSubtype::Nomadic_GerHq, true);
	if (!IsValid(HQ) || !FindNomad(Nomads, ENomadicSubtype::Nomadic_GerGammaFacility, true)
		|| GetBuildingPoints() < Crane::PointCost)
	{
		return;
	}
	ABuildingExpansion* NewCrane = nullptr;
	for (const float SiteRadius : Crane::SiteRadii)
	{
		NewCrane = TryStartStandalone(Crane::ClassPath, HQ->GetActorLocation(), SiteRadius, Crane::SiteSamples,
			Crane::NomadClearance, CraneFootprintClearance + PitFootprintClearance, Crane::PointCost, Nomads);
		if (NewCrane != nullptr)
		{
			break;
		}
	}
	if (NewCrane == nullptr)
	{
		return;
	}
	Crane = NewCrane;
	CraneSlot = FStandaloneSlot{NewCrane, Now, Crane::BuildTime};
	UE_LOG(LogTemp, Display, TEXT("SKIRMISH_STRIKE_CRANE_START player=%d at=%s"),
		GetController()->GetControlledPlayer(), *NewCrane->GetActorLocation().ToCompactString());
}

void UStrikeDivisionSkirmishComponent::PlanCraneDefense(const TArray<ANomadicVehicle*>& Nomads)
{
	using namespace StrikeDivisionSkirmish;
	const double Now = GetWorld()->GetTimeSeconds();
	if (CraneDefenseSlot.Building.IsValid())
	{
		if (UpdateStandaloneSlot(CraneDefenseSlot, Now))
		{
			++CraneDefenseCount;
			SetCraneWorking(false);
		}
		return;
	}
	SetCraneWorking(false);
	CraneDefenses.RemoveAll([](const TWeakObjectPtr<ABuildingExpansion>& Defense)
	{
		return !UEnemyFallbackSubsystem::GetIsUnitActorAlive(Defense.Get());
	});
	const ANomadicVehicle* HQ = FindNomad(Nomads, ENomadicSubtype::Nomadic_GerHq, true);
	if (!GetStandingCrane() || !IsValid(HQ) || CraneDefenses.Num() >= Crane::MaxDefenses
		|| GetBuildingPoints() < Crane::DefensePointCost + Crane::ReservedForBuildOrder)
	{
		return;
	}
	const TCHAR* DefenseClass = Crane::DefenseClasses[CraneDefenseCount % UE_ARRAY_COUNT(Crane::DefenseClasses)];
	if (ABuildingExpansion* Defense = TryStartStandalone(DefenseClass, HQ->GetActorLocation(), Crane::DefenseRadius,
		Crane::DefenseSamples, Crane::DefenseNomadClearance, Crane::DefenseSpacing, Crane::DefensePointCost, Nomads))
	{
		CraneDefenseSlot = FStandaloneSlot{Defense, Now, Crane::DefenseBuildTime};
		CraneDefenses.Add(Defense);
		SetCraneWorking(true);
		UE_LOG(LogTemp, Display, TEXT("SKIRMISH_STRIKE_CRANE_QUEUE_START player=%d defense=%s"),
			GetController()->GetControlledPlayer(), *Defense->GetClass()->GetName());
	}
}

void UStrikeDivisionSkirmishComponent::SetCraneWorking(const bool bWorking) const
{
	const ABuildingExpansion* Standing = GetStandingCrane();
	if (UBxpCraneRigComponent* Rig = IsValid(Standing) ? Standing->FindComponentByClass<UBxpCraneRigComponent>() : nullptr)
	{
		Rig->SetExternalWork(bWorking);
	}
}

bool UStrikeDivisionSkirmishComponent::UpdateStandaloneSlot(FStandaloneSlot& Slot, const double Now) const
{
	ABuildingExpansion* Building = Slot.Building.Get();
	if (!IsValid(Building) || !Building->IsUnitAlive())
	{
		Slot = FStandaloneSlot();
		return false;
	}
	const float Elapsed = static_cast<float>(Now - Slot.StartedAt);
	Building->SyncFieldDefenseConstructionProgress(static_cast<float>(Slot.Duration), Elapsed, false);
	if (Elapsed < Slot.Duration)
	{
		return false;
	}
	Building->FinishFieldDefenseConstruction();
	if (Building == Crane.Get())
	{
		const double Clearance = StrikeDivisionSkirmish::CraneFootprintClearance;
		SkirmishFuelRoute::Establish(*Building, FVector2D(Clearance, Clearance));
	}
	Slot = FStandaloneSlot();
	return true;
}

bool UStrikeDivisionSkirmishComponent::GetIsNearStandalone(const FVector& Location, const float Clearance) const
{
	using namespace StrikeDivisionSkirmish;
	// Clearance: the other structure's own footprint radius is added per type.
	const auto IsNear = [&Location](const ABuildingExpansion* Building, const float Distance)
	{
		return IsValid(Building) && FVector::DistSquared2D(Location, Building->GetActorLocation()) < FMath::Square(Distance);
	};
	if (IsNear(Crane.Get(), Clearance + CraneFootprintClearance))
	{
		return true;
	}
	const auto IsNearPit = [&](const TWeakObjectPtr<ABuildingExpansion>& Defense)
	{
		return IsNear(Defense.Get(), Clearance + PitFootprintClearance);
	};
	return Defenses.ContainsByPredicate(IsNearPit) || CraneDefenses.ContainsByPredicate(IsNearPit);
}

ABuildingExpansion* UStrikeDivisionSkirmishComponent::TryStartStandalone(const TCHAR* ClassPath, const FVector& Origin,
	const float Radius, const int32 SampleCount, const float NomadClearance, const float BuildingClearance,
	const int32 PointCost, const TArray<ANomadicVehicle*>& Nomads)
{
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const ASkirmishEnemyController* Controller = GetController();
	if (!IsValid(Nav) || !IsValid(Controller) || SampleCount <= 0)
	{
		return nullptr;
	}
	FNavLocation Site;
	FRotator Facing;
	bool bFoundSite = false;
	for (int32 Index = 0; Index < SampleCount && !bFoundSite; ++Index)
	{
		Facing = FRotator(0.f, Index * 360.f / SampleCount, 0.f);
		const FVector Desired = Origin + Facing.Vector() * Radius;
		// Navmesh on a rock, a platform or past the map border is no building ground (see GetIsSiteOnLandscape).
		if (!Nav->ProjectPointToNavigation(Desired, Site, FVector(300.f, 300.f, 650.f))
			|| not GetIsSiteOnLandscape(Site.Location, StrikeDivisionSkirmish::PitFootprintClearance))
		{
			continue;
		}
		bFoundSite = !Nomads.ContainsByPredicate([&Site, NomadClearance](const ANomadicVehicle* Nomad)
		{
			return FVector::DistSquared2D(Site.Location, Nomad->GetActorLocation()) < FMath::Square(NomadClearance);
		}) && !GetIsNearStandalone(Site.Location, BuildingClearance - StrikeDivisionSkirmish::PitFootprintClearance);
		// Trucks on their way keep their destination free.
		for (const auto& Deployment : Deployments)
		{
			bFoundSite &= FVector::DistSquared2D(Site.Location, Deployment.Value.Destination) >= FMath::Square(NomadClearance);
		}
	}
	UClass* Class = bFoundSite ? LoadClass<ABuildingExpansion>(nullptr, ClassPath) : nullptr;
	UEnemyStrategicAIComponent* Strategy = GetStrategy();
	if (!IsValid(Class) || !IsValid(Strategy) || !Strategy->TrySpendBuildingPoints(PointCost))
	{
		return nullptr;
	}
	const FTransform Transform(Facing, Site.Location);
	ABuildingExpansion* Building = Cast<ABuildingExpansion>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*GetWorld(), Class, Transform, Controller->GetControlledPlayer(),
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn, [](AActor& Actor)
		{
			CastChecked<ABuildingExpansion>(&Actor)->PrepareForStandaloneConstruction();
		}));
	if (IsValid(Building))
	{
		Building->StartFieldDefenseConstruction(Site.Location, Facing);
		if (Building->GetBuildingExpansionStatus() == EBuildingExpansionStatus::BXS_BeingBuild)
		{
			return Building;
		}
		Building->Destroy();
	}
	AddPoints(PointCost, true);
	return nullptr;
}


#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStrikeDivisionSkirmishDoctrineTest,
	"RTS.Skirmish.StrikeDivision.Doctrine",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStrikeDivisionSkirmishDoctrineTest::RunTest(const FString& Parameters)
{
	using namespace StrikeDivisionSkirmish;
	const auto& Infantry = CombatOptions[PreferredCombatOption(ESkirmishBuildFocus::InfantryAndArmoredCars, 0)];
	const auto& Car = CombatOptions[PreferredCombatOption(ESkirmishBuildFocus::InfantryAndArmoredCars, 1)];
	const auto& Medium = CombatOptions[PreferredCombatOption(ESkirmishBuildFocus::TankLover, 0)];
	const auto& Heavy = CombatOptions[PreferredCombatOption(ESkirmishBuildFocus::HeavyTankRoller, 0)];
	TestTrue(TEXT("Infantry comes from the barracks"), Infantry.Producer == ENomadicSubtype::Nomadic_GerBarracks);
	TestTrue(TEXT("Armored cars come from the depot"), Car.Producer == ENomadicSubtype::Nomadic_GerMechanizedDepot);
	TestTrue(TEXT("Tank Lover wants the medium factory"), Medium.Producer == ENomadicSubtype::Nomadic_GerMedTankFactory);
	TestTrue(TEXT("Heavy Tank Roller wants an E-100 from the experimental factory"),
		Heavy.Producer == ENomadicSubtype::Nomadic_GerExperimentalUnitsFactory &&
		Heavy.Unit.SubtypeValue == static_cast<uint8>(ETankSubtype::Tank_E100));
	TestTrue(TEXT("Heavy units spend more points"), Heavy.Cost > Medium.Cost && Medium.Cost > Infantry.Cost);
	TestTrue(TEXT("The actual barracks unit counts as military production"), IsMilitaryOrder(Infantry.Unit, Infantry.Producer));
	TestFalse(TEXT("A worker from the HQ does not count as military production"),
		IsMilitaryOrder(Option(EAllUnitType::UNType_Tank, ETankSubtype::Tank_PzI_Harvester), ENomadicSubtype::Nomadic_GerHq));
	TestFalse(TEXT("A Scavenger from the HQ does not count as military production"),
		IsMilitaryOrder(Option(EAllUnitType::UNType_Squad, ESquadSubtype::Squad_Ger_Scavengers), ENomadicSubtype::Nomadic_GerHq));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStrikeDivisionSkirmishStockTest,
	"RTS.Skirmish.StrikeDivision.StockConversion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStrikeDivisionSkirmishStockTest::RunTest(const FString& Parameters)
{
	using namespace StrikeDivisionSkirmish;
	TestEqual(TEXT("Partial deposits stay in storage"), GetPointsFromStock(ResourcesPerPoint - 1, 0), 0);
	TestEqual(TEXT("Whole points convert"), GetPointsFromStock(2 * ResourcesPerPoint + 1, 0), 2);
	TestEqual(TEXT("Conversion cannot overflow the point pool"), GetPointsFromStock(2 * ResourcesPerPoint, PointLimit - 1), 1);
	TestEqual(TEXT("A full pool leaves the deposit in storage"), GetPointsFromStock(ResourcesPerPoint, PointLimit), 0);
	// Difficulty bonus: a point costs fewer resources.
	TestEqual(TEXT("No bonus keeps the normal price"), GetResourcesPerPoint(1.f), ResourcesPerPoint);
	TestEqual(TEXT("Ironman harvest bonus lowers the price"), GetResourcesPerPoint(1.75f), 29);
	TestEqual(TEXT("The bonus price converts more points"), GetPointsFromStock(100, 0, GetResourcesPerPoint(2.f)), 4);
	return true;
}

#endif
