#include "SkirmishConstructionComponent.h"

#include "SkirmishEnemyController.h"
#include "SkirmishDefenseLineComponent.h"
#include "SkirmishScoutingComponent.h"
#include "SkirmishSiteChecks.h"
#include "SkirmishFuelRoute.h"
#include "RTS_Survival/Missions/MissionProps/FuelDelivery/FuelDeliveryNodeComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/Paths.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BxpAnimatedCrane/BxpAnimatedCraneComponent.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Enemy/SovietRefinery/SovietRefineryComponent.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "TimerManager.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Enemy/TrainingAndUnitCreation/EnemyBuildingTrainer/EnemyBuildingTrainerComponent.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/TrainingOptionClassSetup.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "UObject/UnrealType.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogSkirmishConstruction, Log, All);

const FName SkirmishConstruction::OutpostTag(TEXT("SovietSkirmishOutpost"));
const FName SkirmishConstruction::ExpansionTruckTag(TEXT("SovietExpansionTruck"));

namespace
{
	using EBxp = EBuildingExpansionType;
	constexpr float ThinkInterval = 2.f;
	constexpr float FirstThinkDelay = 3.f;
	constexpr float HomeSearchRadius = 9000.f;
	constexpr float ExpansionSearchRadius = 5200.f;
	constexpr float MinExpansionDistance = 8500.f;
	constexpr float YieldDistanceScale = 32000.f;
	constexpr float ResourceServiceRadius = 6500.f;
	constexpr float MinimumEnemySeparation = 3500.f;
	constexpr float DefenseSpacing = 2350.f;
	constexpr float DefenseCoverage = 6900.f;
	constexpr float PlacementRetrySeconds = 20.f;
	constexpr double OutpostBuildRadius = 6000.;
	constexpr float ExpansionReviewInterval = 15.f;
	constexpr float TruckArrivalDistance = 550.f;
	const TCHAR* const ExpansionTruckClass = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_ArmoredCar/ZilRadio/Rus_ArmoredCar_ZilRadio.Rus_ArmoredCar_ZilRadio_C");
	constexpr int32 MaxDefensesPerSite = 7;
	constexpr float DefaultYaw = 0.f;

	struct FRecipe
	{
		EBxp Type;
		const TCHAR* Asset;
		int32 Cost;
		float Seconds;
		FVector2D HalfExtent;
		bool bFacesThreat;
	};

	const FRecipe Recipes[] =
	{
		{EBxp::BTX_RusBarracks, TEXT("RusBuildings/Rus_Building_Barracks"), 10, 12.f, {650, 650}, false},
		{EBxp::BTX_RusFactory, TEXT("RusBuildings/Rus_Building_Factory"), 18, 18.f, {1150, 900}, false},
		{EBxp::BTX_RusIndustrialRefinery, TEXT("RusBuildings/SovietRefinery/Rus_Building_SovietRefinery_G2"), 15, 16.f, {1100, 1250}, false},
		{EBxp::BTX_RusResearchCenter, TEXT("RusBuildings/Rus_Building_ResearchCenter"), 25, 22.f, {1050, 950}, false},
		{EBxp::BTX_RusAssemblyYard, TEXT("RusBuildings/AssemblyYard/Rus_Building_AssemblyYard"), 38, 28.f, {1550, 1400}, false},
		{EBxp::BTX_RusDShKPit, TEXT("RusDShKPit/Rus_BXP_DShKPit"), 8, 10.f, {500, 500}, true},
		{EBxp::BTX_Rus53KPit, TEXT("Rus53KPit/Rus_BXP_53KPit"), 10, 12.f, {550, 550}, true},
		{EBxp::BTX_Rus120MortarPit, TEXT("RusMortarPit/Rus_BXP_120MortarPit"), 15, 14.f, {600, 600}, true},
		{EBxp::BTX_RusBS3Pit, TEXT("RusBS3Pit/Rus_BXP_BS3Pit"), 22, 18.f, {700, 700}, true},
		// The pedestal is ~9 x 8.5 m; the extra room keeps the swinging boom and grab clear of the neighbours.
		{EBxp::BTX_RusConstructionCrane, TEXT("RusBuildings/ConstructionCrane/Rus_Bxp_ConstructionCrane"), 20, 18.f,
		 {750, 750}, false},
		// Rail carriage on 20 m of track; USkirmishColdMortarComponent fires it once it stands.
		{EBxp::BTX_RusColdMortar, TEXT("RusBuildings/ColdMortar/Rus_Bxp_ColdMortar"), 40, 30.f, {1250, 550}, false}
	};

	const FRecipe OutpostRecipe = {EBxp::BTX_RusLongCamoBunker, TEXT("RusBunkers/Rus_BXP_LongCamoBunker"),
		10, 12.f, {1300, 780}, false};

	const EBxp DefenseOptions[] = {EBxp::BTX_Rus53KPit, EBxp::BTX_RusDShKPit, EBxp::BTX_Rus120MortarPit, EBxp::BTX_RusBS3Pit};

	const FRecipe* FindRecipe(const EBxp Type)
	{
		for (const FRecipe& Recipe : Recipes)
		{
			if (Recipe.Type == Type)
			{
				return &Recipe;
			}
		}
		return nullptr;
	}

	FString GetRecipeClassPath(const FRecipe& Recipe)
	{
		const FString Asset(Recipe.Asset);
		return FString::Printf(TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/%s.%s_C"),
		                       *Asset, *FPaths::GetCleanFilename(Asset));
	}

	bool IsOwnedBuilding(ABuildingExpansion& Building, const int32 Player)
	{
		return Building.IsUnitAlive() && FRTSPlayers::GetOwningPlayerOfActor(&Building) == Player;
	}

	struct FHarvestField
	{
		FVector Location;
		ERTSResourceType Resource;
		int32 RemainingAmount;
	};

	struct FConstructionSurvey
	{
		FVector Home = FVector::ZeroVector;
		TArray<FHarvestField> HarvestFields;
		TArray<FVector> Refineries;
		TArray<FVector> Outposts;
		TArray<FVector> ProductionAprons;
		TArray<FVector> Defenses;
		TArray<FVector> HostileStructures;
		TMap<EBxp, int32> BuildingCounts;
		// A finished construction crane of this player (one under construction opens no queue).
		ABuildingExpansion* StandingCrane = nullptr;
	};

	FConstructionSurvey SurveyWorld(UWorld& World, const ASkirmishEnemyController& Controller)
	{
		FConstructionSurvey Survey;
		Survey.Home = Controller.GetActorLocation();
		const int32 Player = Controller.GetControlledPlayer();
		if (const USkirmishScoutingComponent* Scouting = Controller.FindComponentByClass<USkirmishScoutingComponent>())
		{
			Survey.HostileStructures = Scouting->GetKnownHostileStructureLocations();
		}
		for (TActorIterator<ABuildingExpansion> Building(&World); Building; ++Building)
		{
			if (not IsOwnedBuilding(**Building, Player))
			{
				continue;
			}
			TInlineComponentArray<UFuelDeliveryNodeComponent*> DeliveryNodes(*Building);
			for (const UFuelDeliveryNodeComponent* Node : DeliveryNodes)
			{
				if (Node->GetNodeRole() != EFuelDeliveryNodeRole::Crane)
				{
					Survey.ProductionAprons.Add(Node->GetComponentLocation());
				}
			}
			const EBxp Type = Building->GetBuildingExpansionType();
			++Survey.BuildingCounts.FindOrAdd(Type);
			if (Building->ActorHasTag(SkirmishConstruction::OutpostTag) && Building->GetIsStanding())
			{
				Survey.Outposts.Add(Building->GetActorLocation());
			}
			if (Type == EBxp::BTX_RusConstructionCrane && Building->GetIsStanding())
			{
				Survey.StandingCrane = *Building;
			}
			if (Building->FindComponentByClass<USovietRefineryComponent>())
			{
				Survey.Refineries.Add(Building->GetActorLocation());
			}
			const FRecipe* Recipe = FindRecipe(Type);
			if (Recipe && not Recipe->bFacesThreat)
			{
				constexpr double ApronDepth = 650.;
				Survey.ProductionAprons.Add(Building->GetActorLocation() + Building->GetActorRightVector()
					* (Recipe->HalfExtent.Y + ApronDepth));
			}
			if (Recipe && Recipe->bFacesThreat)
			{
				Survey.Defenses.Add(Building->GetActorLocation());
			}
		}
		for (TActorIterator<ACPPResourceMaster> Field(&World); Field; ++Field)
		{
			const UResourceComponent* Resources = Field->GetResourceComponent();
			if (not IsValid(Resources) || Resources->GetTotalAmount() <= 0)
			{
				continue;
			}
			const ERTSResourceType Resource = Resources->GetResourceType();
			if (Resource == ERTSResourceType::Resource_Radixite || Resource == ERTSResourceType::Resource_Metal)
			{
				Survey.HarvestFields.Add({Field->GetActorLocation(), Resource, Resources->GetTotalAmount()});
			}
		}
		return Survey;
	}

	bool HasPointWithin(const TArray<FVector>& Positions, const FVector& Origin, const float Radius)
	{
		return Positions.ContainsByPredicate([&Origin, Radius](const FVector& Point)
		{
			return FVector::DistSquared2D(Point, Origin) < FMath::Square(Radius);
		});
	}

	bool IsUnservedField(const FConstructionSurvey& Survey, const FHarvestField& Field)
	{
		return Field.RemainingAmount > 0
			&& not HasPointWithin(Survey.HostileStructures, Field.Location, MinimumEnemySeparation)
			&& not HasPointWithin(Survey.Refineries, Field.Location, ResourceServiceRadius);
	}

	bool IsRefineryAnchor(const FConstructionSurvey& Survey, const FVector& Home, const FHarvestField& Field)
	{
		return IsUnservedField(Survey, Field) && (Survey.Refineries.IsEmpty()
			|| FVector::DistSquared2D(Field.Location, Home) >= FMath::Square(MinExpansionDistance));
	}

	double ScoreRefineryField(const FVector& Anchor, const FVector& Home, const TArray<FHarvestField>& Fields)
	{
		double Radixite = 0.0;
		double Metal = 0.0;
		for (const FHarvestField& Field : Fields)
		{
			const double Distance = FVector::Dist2D(Field.Location, Anchor);
			if (Distance >= ResourceServiceRadius)
			{
				continue;
			}
			// More of a distant deposit is tied up in transit; favor the clusters that keep harvesters cycling.
			const double LocalYield = Field.RemainingAmount * (1.0 - Distance / ResourceServiceRadius);
			if (Field.Resource == ERTSResourceType::Resource_Radixite)
			{
				Radixite += LocalYield;
			}
			else
			{
				Metal += LocalYield;
			}
		}
		constexpr double BalancedSupplyBonus = 2.0;
		const double HomeDistancePenalty = 1.0 + FVector::Dist2D(Anchor, Home) / YieldDistanceScale;
		return (Radixite + Metal + BalancedSupplyBonus * FMath::Min(Radixite, Metal)) / HomeDistancePenalty;
	}

	TArray<FVector> RankRefineryFields(const FConstructionSurvey& Survey, const FVector& Home)
	{
		struct FScoredField
		{
			FVector Location;
			double Score;
		};
		const TArray<FHarvestField> Available = Survey.HarvestFields.FilterByPredicate([&Survey](const FHarvestField& Field)
		{
			return IsUnservedField(Survey, Field);
		});
		TArray<FScoredField> Ranked;
		for (const FHarvestField& Field : Available)
		{
			if (IsRefineryAnchor(Survey, Home, Field))
			{
				Ranked.Add({Field.Location, ScoreRefineryField(Field.Location, Home, Available)});
			}
		}
		Ranked.StableSort([](const FScoredField& First, const FScoredField& Second)
		{
			return First.Score > Second.Score;
		});
		TArray<FVector> Locations;
		for (const FScoredField& Field : Ranked)
		{
			Locations.Add(Field.Location);
		}
		return Locations;
	}

	using SkirmishSiteChecks::TraceGround;
	using SkirmishSiteChecks::CanSeatBuilding;
	using SkirmishSiteChecks::HasNavigableApron;

	bool CoversHarvestField(const FConstructionSurvey& Survey, const FTransform& Site, const FVector2D& HalfExtent)
	{
		// Resource nodes do not answer the placement overlap test, so without this a site could bury a deposit.
		constexpr double NodeClearance = 450.0;
		for (const FHarvestField& Field : Survey.HarvestFields)
		{
			const FVector LocalNode = Site.InverseTransformPosition(Field.Location);
			if (FMath::Abs(LocalNode.X) < HalfExtent.X + NodeClearance
				&& FMath::Abs(LocalNode.Y) < HalfExtent.Y + NodeClearance)
			{
				return true;
			}
		}
		return false;
	}

	float FacingYaw(const FVector& Site, const TOptional<FVector>& Target, const bool bFacesThreat)
	{
		if (not Target.IsSet() || FVector::DistSquared2D(Site, Target.GetValue()) < KINDA_SMALL_NUMBER)
		{
			return DefaultYaw;
		}
		// The pit forward axis is +X and the refinery dock is on +Y.
		constexpr float DockYawOffset = 90.f;
		return (Target.GetValue() - Site).Rotation().Yaw - (bFacesThreat ? 0.f : DockYawOffset);
	}

	TArray<FVector> GetDefenseAnchors(const FConstructionSurvey& Survey, const FVector& Home)
	{
		TArray<FVector> Anchors = {Home};
		for (const FVector& Outpost : Survey.Outposts)
		{
			if (not HasPointWithin(Anchors, Outpost, OutpostBuildRadius))
			{
				Anchors.Add(Outpost);
			}
		}
		return Anchors;
	}

	int32 GetDefenseCoverage(const FConstructionSurvey& Survey, const FVector& Anchor)
	{
		return Survey.Defenses.FilterByPredicate([&Anchor](const FVector& Position)
		{
			return FVector::DistSquared2D(Position, Anchor) < FMath::Square(DefenseCoverage);
		}).Num();
	}

	TOptional<FVector> FindClosestThreat(const FConstructionSurvey& Survey, const FVector& Anchor)
	{
		TOptional<FVector> Target;
		double BestDistance = TNumericLimits<double>::Max();
		const auto ScoreThreat = [&Target, &Anchor, &BestDistance](const FVector& Position)
		{
			const double Distance = FVector::DistSquared2D(Position, Anchor);
			if (Distance < BestDistance)
			{
				BestDistance = Distance;
				Target = Position;
			}
		};
		for (const FVector& Structure : Survey.HostileStructures)
		{
			ScoreThreat(Structure);
		}
		return Target;
	}

	bool WantsExtraDefenses(const ASkirmishEnemyController& Controller)
	{
		return Controller.GetBuildFocus() == ESkirmishBuildFocus::Turtle
			|| Controller.GetPersonality() == ESkirmishPersonality::Defensive;
	}

	bool HasDefenseRoom(const FConstructionSurvey& Survey, const FVector& Home)
	{
		return Survey.Defenses.Num() < GetDefenseAnchors(Survey, Home).Num() * MaxDefensesPerSite;
	}

	/** The defense type the base has least of and that is not waiting out a failed placement. */
	EBxp ChooseLeastBuiltDefense(const FConstructionSurvey& Survey, const TMap<EBxp, float>& NextPlacementAttempt,
	                             const float Now)
	{
		EBxp BestType = EBxp::BXT_Invalid;
		int32 LowestCount = MAX_int32;
		for (const EBxp Option : DefenseOptions)
		{
			const int32 Count = Survey.BuildingCounts.FindRef(Option);
			if (Count < LowestCount && NextPlacementAttempt.FindRef(Option) <= Now)
			{
				BestType = Option;
				LowestCount = Count;
			}
		}
		return BestType;
	}

	TOptional<FTransform> TryPlacementSite(UWorld& World, const FConstructionSurvey& Survey,
		const FRecipe& Recipe, const FVector& XY, const TOptional<FVector>& Target,
		const USkirmishDefenseLineComponent* DefenseLines)
	{
		FHitResult Ground;
		if (HasPointWithin(Survey.HostileStructures, XY, MinimumEnemySeparation)
			|| (Recipe.bFacesThreat && HasPointWithin(Survey.Defenses, XY, DefenseSpacing))
			|| not TraceGround(World, XY, Ground))
		{
			return {};
		}
		const FTransform Site(FRotator(0.f, FacingYaw(XY, Target, Recipe.bFacesThreat), 0.f), Ground.Location);
		// The defense lines' trenches, planned lines and pit slots are kept free for them.
		constexpr double LaneHalfWidth = 450.;
		const bool bBlocksExit = Survey.ProductionAprons.ContainsByPredicate([&](const FVector& Apron)
		{
			const FVector Local = Site.InverseTransformPosition(Apron);
			return FMath::Abs(Local.X) < Recipe.HalfExtent.X + LaneHalfWidth
				&& FMath::Abs(Local.Y) < Recipe.HalfExtent.Y + LaneHalfWidth;
		});
		if (bBlocksExit || CoversHarvestField(Survey, Site, Recipe.HalfExtent)
			|| (IsValid(DefenseLines) && DefenseLines->GetIsSiteReserved(Site, Recipe.HalfExtent))
			|| not SkirmishSiteChecks::IsSiteClear(World, Site, Recipe.HalfExtent, {Ground.GetActor()})
			|| not CanSeatBuilding(World, Site, Recipe.HalfExtent) || not HasNavigableApron(World, Site, Recipe.HalfExtent))
		{
			return {};
		}
		return Site;
	}

	// Production buildings share a yard on the side away from the nearest resource traffic.
	float GetYardDirection(const FConstructionSurvey& Survey, const FVector& Anchor, const EBxp Type)
	{
		double NearestDistance = TNumericLimits<double>::Max();
		float Direction = DefaultYaw;
		for (const FHarvestField& Field : Survey.HarvestFields)
		{
			const double Distance = FVector::DistSquared2D(Anchor, Field.Location);
			if (Distance > KINDA_SMALL_NUMBER && Distance < NearestDistance)
			{
				NearestDistance = Distance;
				Direction = (Anchor - Field.Location).Rotation().Yaw;
			}
		}
		constexpr float YardFlank = 65.f;
		return Type == EBxp::BTX_RusBarracks ? Direction - YardFlank : Direction + YardFlank;
	}

	bool CanBuildRefineryAt(const FConstructionSurvey& Survey, const FVector& Field, const FVector& Position)
	{
		if (FVector::Dist2D(Field, Survey.Home) < MinExpansionDistance)
		{
			return FVector::Dist2D(Position, Survey.Home) < MinExpansionDistance;
		}
		return Survey.Outposts.ContainsByPredicate([&](const FVector& Outpost)
		{
			return FVector::Dist2D(Field, Outpost) < OutpostBuildRadius && FVector::Dist2D(Position, Outpost) < OutpostBuildRadius;
		});
	}

	TOptional<FTransform> SearchAroundAnchor(UWorld& World, const FConstructionSurvey& Survey, const FRecipe& Recipe,
		const FVector& Anchor, const TOptional<FVector>& Target, const USkirmishDefenseLineComponent* DefenseLines)
	{
		const bool bDefense = Recipe.bFacesThreat;
		const float StartRadius = bDefense ? 3300.f : 1800.f;
		const float MaxRadius = bDefense ? DefenseCoverage
			: (Recipe.Type == EBxp::BTX_RusIndustrialRefinery ? ExpansionSearchRadius : HomeSearchRadius);
		constexpr float RadiusStep = 1150.f;
		constexpr int32 SitesPerRing = 12;
		constexpr float SiteAngle = 360.f / SitesPerRing;
		const float StartAngle = bDefense && Target.IsSet() ? (Target.GetValue() - Anchor).Rotation().Yaw
			: GetYardDirection(Survey, Anchor, Recipe.Type);
		for (float Radius = StartRadius; Radius <= MaxRadius; Radius += RadiusStep)
		{
			for (int32 Index = 0; Index < SitesPerRing; ++Index)
			{
				const float RingOffset = FMath::RoundToInt((Radius - StartRadius) / RadiusStep) % 2 * SiteAngle * 0.5f;
				const float Angle = StartAngle + RingOffset + SiteAngle * Index;
				const FVector XY = Anchor + FRotator(0.f, Angle, 0.f).Vector() * Radius;
				if (Recipe.Type == EBxp::BTX_RusIndustrialRefinery && not CanBuildRefineryAt(Survey, Anchor, XY))
				{
					continue;
				}
				const TOptional<FVector> FacingTarget = bDefense && not Target.IsSet()
					? TOptional<FVector>(XY + (XY - Anchor)) : Target;
				const TOptional<FTransform> Site = TryPlacementSite(World, Survey, Recipe, XY, FacingTarget, DefenseLines);
				if (Site.IsSet())
				{
					return Site;
				}
			}
		}
		return {};
	}

	TOptional<FTransform> FindTruckDeparture(UWorld& World, const FVector& Home, const FVector& Field)
	{
		const auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		if (not IsValid(Nav))
		{
			return {};
		}
		const FVector2D HalfExtent(350., 150.);
		constexpr double DepartureOffset = 1200.;
		constexpr int32 Directions = 8;
		for (int32 Index = 0; Index < Directions; ++Index)
		{
			const FRotator Heading(0, (Field - Home).Rotation().Yaw + Index * 360. / Directions, 0);
			const FVector Desired = Home + Heading.Vector() * DepartureOffset;
			FHitResult Hit;
			FNavLocation NavPoint;
			if (not TraceGround(World, Desired, Hit)
				|| not Nav->ProjectPointToNavigation(Hit.Location, NavPoint, FVector(200, 200, 350))
				|| not SkirmishSiteChecks::IsSiteClear(World, FTransform(Heading, NavPoint.Location), HalfExtent, {Hit.GetActor()}))
			{
				continue;
			}
			constexpr double SpawnLift = 50.;
			return FTransform(Heading, NavPoint.Location + FVector::UpVector * SpawnLift);
		}
		return {};
	}

	AActor* SpawnExpansionTruck(UWorld& World, const int32 Player, const FTransform& Departure, UEnemyStrategicAIComponent& Economy)
	{
		UClass* TruckClass = LoadClass<AActor>(nullptr, ExpansionTruckClass);
		if (not IsValid(TruckClass) || not Economy.TrySpendBuildingPoints(OutpostRecipe.Cost))
		{
			return nullptr;
		}
		// The ZIL has oversized trigger volumes. The planner checks its physical footprint and ground first,
		// then uses the same pawn spawn policy as the game's normal vehicle spawner.
		AActor* Truck = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(World, TruckClass, Departure, Player,
			ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn, [](AActor& Actor)
			{
				Actor.Tags.AddUnique(SkirmishConstruction::ExpansionTruckTag);
			});
		if (not IsValid(Truck))
		{
			Economy.AddBuildingPoints(OutpostRecipe.Cost);
		}
		return Truck;
	}

	TOptional<FTransform> FindOutpostSite(UWorld& World, const FConstructionSurvey& Survey,
		const FVector& Departure, const FVector& Field, const USkirmishDefenseLineComponent* Lines)
	{
		constexpr double FieldSetback = 2800.;
		constexpr int32 Directions = 12;
		for (int32 Index = 0; Index < Directions; ++Index)
		{
			const FRotator Bearing(0, (Departure - Field).Rotation().Yaw + Index * 360. / Directions, 0);
			const FVector XY = Field + Bearing.Vector() * FieldSetback;
			if (FVector::Dist2D(XY, Survey.Home) < MinExpansionDistance)
			{
				continue;
			}
			const auto Site = TryPlacementSite(World, Survey, OutpostRecipe, XY, Field, Lines);
			if (not Site.IsSet())
			{
				continue;
			}
			const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(
				&World, Departure, Site->GetLocation());
			if (IsValid(Path) && Path->IsValid() && not Path->IsPartial())
			{
				return Site;
			}
		}
		return {};
	}

	/**
	 * @return A free defense line slot this pit can stand on, with its TrenchPort_ socket on the line's start cap;
	 * unset when the lines have none for it (none dug yet, all taken, or a side-port pit).
	 */
	TOptional<FTransform> TryDefenseLineSlot(UWorld& World, const FConstructionSurvey& Survey, const FRecipe& Recipe,
		const USkirmishDefenseLineComponent& DefenseLines, FIntPoint& OutSlotId)
	{
		UClass* PitClass = LoadClass<ABuildingExpansion>(nullptr, *GetRecipeClassPath(Recipe));
		TArray<FSkirmishDefenseSlotSite> Slots;
		DefenseLines.GetFreeSlotSites(Recipe.Type, PitClass, Slots);
		for (const FSkirmishDefenseSlotSite& Slot : Slots)
		{
			FHitResult Ground;
			const FVector SlotLocation = Slot.Site.GetLocation();
			if (HasPointWithin(Survey.HostileStructures, SlotLocation, MinimumEnemySeparation)
				|| not TraceGround(World, SlotLocation, Ground))
			{
				continue;
			}
			const FTransform Site(Slot.Site.GetRotation(), FVector(SlotLocation.X, SlotLocation.Y, Ground.Location.Z));
			// The pit replaces the trench's start cap, so the trench itself is no obstacle.
			const bool bCoversField = CoversHarvestField(Survey, Site, Recipe.HalfExtent);
			const bool bIsClear = SkirmishSiteChecks::IsSiteClear(World, Site, Recipe.HalfExtent,
			                                                      TArray<const AActor*>{Ground.GetActor(), Slot.Trench.Get()});
			const bool bCanSeat = CanSeatBuilding(World, Site, Recipe.HalfExtent);
			if (bCoversField || not bIsClear || not bCanSeat)
			{
				UE_LOG(LogSkirmishConstruction, Verbose,
				       TEXT("SKIRMISH_DEFENSE_SLOT_REFUSED type=%d slot=%d,%d site=%s covers_field=%d clear=%d can_seat=%d"),
				       static_cast<int32>(Recipe.Type), Slot.SlotId.X, Slot.SlotId.Y, *Site.GetLocation().ToCompactString(),
				       bCoversField, bIsClear, bCanSeat);
				continue;
			}
			OutSlotId = Slot.SlotId;
			return Site;
		}
		return {};
	}

	/**
	 * @brief Picks the next defense so that a dug defense line does not stay without a pit.
	 * A base that only ever replaced its least built pit type could rebuild a type that does not fit the free
	 * slot, time after time, while the line stayed empty.
	 * @return The least built defense type that fits a free line slot now; when no line waits for a pit,
	 * the least built type of all. Invalid while the slot of a pit that just died is not clear yet: the
	 * replacement waits for it.
	 */
	EBxp ChooseNextDefense(UWorld& World, const FConstructionSurvey& Survey, const TMap<EBxp, float>& NextPlacementAttempt,
	                       const float Now, const USkirmishDefenseLineComponent* DefenseLines)
	{
		EBxp BestType = EBxp::BXT_Invalid;
		int32 LowestCount = MAX_int32;
		for (const EBxp Option : DefenseOptions)
		{
			const FRecipe* Recipe = FindRecipe(Option);
			const int32 Count = Survey.BuildingCounts.FindRef(Option);
			if (not IsValid(DefenseLines) || Recipe == nullptr || Count >= LowestCount
				|| NextPlacementAttempt.FindRef(Option) > Now)
			{
				continue;
			}
			FIntPoint SlotId(INDEX_NONE, INDEX_NONE);
			if (TryDefenseLineSlot(World, Survey, *Recipe, *DefenseLines, SlotId).IsSet())
			{
				BestType = Option;
				LowestCount = Count;
			}
		}
		if (BestType != EBxp::BXT_Invalid)
		{
			return BestType;
		}
		if (IsValid(DefenseLines) && DefenseLines->GetIsAnySlotComingFree())
		{
			return EBxp::BXT_Invalid;
		}
		return ChooseLeastBuiltDefense(Survey, NextPlacementAttempt, Now);
	}
}

TArray<EBuildingExpansionType> SkirmishConstruction::MakeBuildOrder(
	const ESkirmishBuildFocus Focus, const ESkirmishPersonality Personality)
{
	const bool bDefendsEarly = Focus == ESkirmishBuildFocus::Turtle || Personality == ESkirmishPersonality::Defensive;
	const bool bHeavy = Focus == ESkirmishBuildFocus::HeavyTankRoller || Personality == ESkirmishPersonality::Steamroller;
	TArray<EBxp> Order = {EBxp::BTX_RusBarracks};
	if (bDefendsEarly)
	{
		Order.Add(EBxp::BTX_RusDShKPit);
	}
	Order.Add(EBxp::BTX_RusFactory);
	Order.Add(EBxp::BTX_RusIndustrialRefinery);
	// The crane's own queue raises the defenses; defensive profiles want it as soon as the economy runs.
	if (bDefendsEarly)
	{
		Order.Add(EBxp::BTX_RusConstructionCrane);
	}
	if (not bHeavy)
	{
		Order.Add(EBxp::BTX_Rus53KPit);
	}
	Order.Add(EBxp::BTX_RusResearchCenter);
	if (bHeavy || Focus == ESkirmishBuildFocus::TankLover)
	{
		Order.Add(EBxp::BTX_RusAssemblyYard);
	}
	if (not bDefendsEarly)
	{
		Order.Add(EBxp::BTX_RusConstructionCrane);
	}
	if (not bDefendsEarly)
	{
		Order.Add(EBxp::BTX_RusDShKPit);
	}
	if (bHeavy)
	{
		Order.Add(EBxp::BTX_Rus53KPit);
	}
	// Late and costly: the base, its tech and its first guns stand before the Cold Mortar goes up.
	Order.Add(EBxp::BTX_RusColdMortar);
	Order.Add(EBxp::BTX_Rus120MortarPit);
	Order.Add(EBxp::BTX_RusBS3Pit);
	return Order;
}

void USkirmishConstructionComponent::BeginPlay()
{
	Super::BeginPlay();
	const ASkirmishEnemyController* Controller = Cast<ASkirmishEnemyController>(GetOwner());
	UWorld* World = GetWorld();
	if (not IsValid(Controller) || not IsValid(World) || not Controller->HasAuthority() || Controller->GetIsStrikeDivision())
	{
		return;
	}
	World->GetTimerManager().SetTimer(M_ThinkTimer, this, &USkirmishConstructionComponent::Think,
	                                 ThinkInterval, true, FirstThinkDelay);
}

void USkirmishConstructionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ThinkTimer);
	}
	if (AActor* Truck = M_Expansion.Truck.Get())
	{
		Truck->Destroy();
	}
	Super::EndPlay(EndPlayReason);
}

void USkirmishConstructionComponent::Think()
{
	ASkirmishEnemyController* Controller = Cast<ASkirmishEnemyController>(GetOwner());
	if (not IsValid(Controller) || Controller->GetIsStrikeDivision() || not IsValid(GetWorld()))
	{
		return;
	}
	UEnemyStrategicAIComponent* Economy = Controller->GetEnemyStrategicAIComponent();
	if (not IsValid(Economy))
	{
		return;
	}

	const float Now = GetWorld()->GetTimeSeconds();
	if (M_PreviousThinkTime <= 0.f)
	{
		Economy->AddBuildingPoints(M_StartingBuildingPoints);
	}
	else
	{
		constexpr float SecondsPerMinute = 60.f;
		M_PassivePointRemainder += (Now - M_PreviousThinkTime) * M_BuildingPointsPerMinute / SecondsPerMinute;
		const int32 EarnedPoints = FMath::FloorToInt(M_PassivePointRemainder);
		M_PassivePointRemainder -= EarnedPoints;
		Economy->AddBuildingPoints(EarnedPoints);
	}
	M_PreviousThinkTime = Now;
	const int32 Player = Controller->GetControlledPlayer();
	UpdateConstructionSlot(M_BaseSlot, Now, Player);
	UpdateExpansion(*Controller, *Economy, Now);
	if (M_CraneSlot.GetIsBusy())
	{
		if (UpdateConstructionSlot(M_CraneSlot, Now, Player))
		{
			++M_CraneDefenseCount;
		}
		if (not M_CraneSlot.GetIsBusy())
		{
			SetCraneWorking(false);
		}
	}
	const int32 ReservedPoints = M_BaseSlot.GetIsBusy() ? 0 : TryStartNextBuilding(*Controller, *Economy, Now);
	if (not M_CraneSlot.GetIsBusy())
	{
		TryStartCraneDefense(*Controller, *Economy, Now, ReservedPoints);
	}
}

void USkirmishConstructionComponent::UpdateExpansion(const ASkirmishEnemyController& Controller,
	UEnemyStrategicAIComponent& Economy, const float Now)
{
	if (M_OutpostSlot.GetIsBusy())
	{
		UpdateConstructionSlot(M_OutpostSlot, Now, Controller.GetControlledPlayer());
		return;
	}
	if (AActor* Truck = M_Expansion.Truck.Get())
	{
		AdvanceExpansionTruck(Controller, *Truck, Now);
		return;
	}
	if (Now < M_NextExpansionReview || Economy.GetBuildingPoints() < OutpostRecipe.Cost)
	{
		return;
	}
	M_NextExpansionReview = Now + ExpansionReviewInterval;
	UWorld& World = *GetWorld();
	const FConstructionSurvey Survey = SurveyWorld(World, Controller);
	const bool bOpeningRefineryDue = Survey.Refineries.IsEmpty()
		&& M_NextPlacementAttempt.FindRef(EBxp::BTX_RusIndustrialRefinery) <= Now
		&& Survey.HarvestFields.ContainsByPredicate(
		[&](const FHarvestField& Field)
		{
			return FVector::Dist2D(Field.Location, Survey.Home) < MinExpansionDistance && IsUnservedField(Survey, Field);
		});
	if (bOpeningRefineryDue || Survey.BuildingCounts.FindRef(EBxp::BTX_RusFactory) == 0)
	{
		return;
	}
	const TArray<FVector> Fields = RankRefineryFields(Survey, Survey.Home);
	// Put the first refinery to work before paying for another truck. A blocked refinery site
	// backs off through the usual placement timer, leaving other reachable fields eligible.
	if (M_NextPlacementAttempt.FindRef(EBxp::BTX_RusIndustrialRefinery) <= Now
		&& Fields.ContainsByPredicate([&](const FVector& Field) { return HasPointWithin(Survey.Outposts, Field, OutpostBuildRadius); }))
	{
		return;
	}
	const auto* Lines = Controller.FindComponentByClass<USkirmishDefenseLineComponent>();
	for (const FVector& Field : Fields)
	{
		if (FVector::Dist2D(Field, Survey.Home) < MinExpansionDistance
			|| HasPointWithin(Survey.Outposts, Field, OutpostBuildRadius))
		{
			continue;
		}
		const auto Departure = FindTruckDeparture(World, Survey.Home, Field);
		if (not Departure.IsSet())
		{
			return;
		}
		const auto Site = FindOutpostSite(World, Survey, Departure->GetLocation(), Field, Lines);
		if (not Site.IsSet())
		{
			continue;
		}
		AActor* Truck = SpawnExpansionTruck(World, Controller.GetControlledPlayer(), *Departure, Economy);
		if (not IsValid(Truck))
		{
			return;
		}
		M_Expansion = {Truck, *Site, Field, Now};
		UE_LOG(LogSkirmishConstruction, Log, TEXT("SKIRMISH_EXPANSION_DISPATCH player=%d truck=%s from=%s site=%s"),
			Controller.GetControlledPlayer(), *Truck->GetName(), *Truck->GetActorLocation().ToCompactString(), *Site->GetLocation().ToCompactString());
		return;
	}
}

void USkirmishConstructionComponent::AdvanceExpansionTruck(const ASkirmishEnemyController& Controller,
	AActor& Truck, const float Now)
{
	if (not RTSFunctionLibrary::RTSIsValid(&Truck))
	{
		M_Expansion = {};
		M_NextExpansionReview = Now + ExpansionReviewInterval;
		return;
	}
	const FVector Destination = M_Expansion.Site.GetLocation();
	constexpr float MinimumTravelTimeout = 120.f;
	constexpr float MinimumDrivingSpeed = 100.f;
	const double Timeout = MinimumTravelTimeout + FVector::Dist2D(Controller.GetActorLocation(), Destination) / MinimumDrivingSpeed;
	ICommands* Commands = Cast<ICommands>(&Truck);
	if (Commands && Now - M_Expansion.StartedAt < Timeout && FVector::Dist2D(Truck.GetActorLocation(), Destination) > TruckArrivalDistance)
	{
		if (Commands->GetIsUnitIdle())
		{
			Commands->MoveToLocation(Destination, true, M_Expansion.Site.Rotator(), false);
		}
		return;
	}
	if (FVector::Dist2D(Truck.GetActorLocation(), Destination) <= TruckArrivalDistance)
	{
		DeployExpansionOutpost(Controller, Truck, Now);
	}
	Truck.Destroy();
	M_Expansion = {};
	M_NextExpansionReview = Now + ExpansionReviewInterval;
}

void USkirmishConstructionComponent::DeployExpansionOutpost(const ASkirmishEnemyController& Controller,
	AActor& Truck, const float Now)
{
	UWorld& World = *GetWorld();
	const FConstructionSurvey Survey = SurveyWorld(World, Controller);
	const FTransform Site = M_Expansion.Site;
	const bool bProductive = Survey.HarvestFields.ContainsByPredicate([&](const FHarvestField& Field)
	{
		return FVector::Dist2D(Field.Location, M_Expansion.Field) < ResourceServiceRadius
			&& IsUnservedField(Survey, Field);
	});
	FHitResult Hit;
	if (not bProductive || not TraceGround(World, Site.GetLocation(), Hit)
		|| HasPointWithin(Survey.HostileStructures, Site.GetLocation(), MinimumEnemySeparation)
		|| not SkirmishSiteChecks::IsSiteClear(World, Site, OutpostRecipe.HalfExtent, {Hit.GetActor(), &Truck}))
	{
		return;
	}
	UClass* OutpostClass = LoadClass<ABuildingExpansion>(nullptr, *GetRecipeClassPath(OutpostRecipe));
	ABuildingExpansion* Outpost = Cast<ABuildingExpansion>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(World,
		OutpostClass, Site, Controller.GetControlledPlayer(), ESpawnActorCollisionHandlingMethod::AlwaysSpawn,
		[](AActor& Actor)
		{
			Actor.Tags.AddUnique(SkirmishConstruction::OutpostTag);
			CastChecked<ABuildingExpansion>(&Actor)->PrepareForStandaloneConstruction();
		}));
	if (not IsValid(Outpost))
	{
		return;
	}
	Outpost->StartFieldDefenseConstruction(Site.GetLocation(), Site.Rotator());
	if (Outpost->GetBuildingExpansionStatus() != EBuildingExpansionStatus::BXS_BeingBuild)
	{
		Outpost->Destroy();
		return;
	}
	M_OutpostSlot.Building = Outpost;
	M_OutpostSlot.StartTime = Now;
	M_OutpostSlot.Duration = OutpostRecipe.Seconds;
	UE_LOG(LogSkirmishConstruction, Log, TEXT("SKIRMISH_EXPANSION_DEPLOY player=%d truck=%s at=%s outpost=%s"),
		Controller.GetControlledPlayer(), *Truck.GetName(), *Truck.GetActorLocation().ToCompactString(), *Outpost->GetName());
}

bool USkirmishConstructionComponent::UpdateConstructionSlot(FSkirmishConstructionSlot& Slot, const float Now,
                                                            const int32 Player)
{
	ABuildingExpansion* Building = Slot.Building.Get();
	if (not IsValid(Building) || not Building->IsUnitAlive())
	{
		Slot.Reset();
		return false;
	}
	const float Elapsed = Now - Slot.StartTime;
	Building->SyncFieldDefenseConstructionProgress(Slot.Duration, Elapsed, false);
	if (Elapsed < Slot.Duration)
	{
		return false;
	}
	Building->FinishFieldDefenseConstruction();
	bool bFinished = false;
	if (IsOwnedBuilding(*Building, Player) && Building->GetIsStanding())
	{
		bFinished = true;
		++M_ConstructedBuildingCount;
		const EBxp Type = Building->GetBuildingExpansionType();
		if (Type == EBxp::BTX_RusFactory || Type == EBxp::BTX_RusIndustrialRefinery)
		{
			SkirmishFuelRoute::Establish(*Building, FindRecipe(Type)->HalfExtent);
		}
		if (Slot.DefenseLineSlot.X != INDEX_NONE)
		{
			if (USkirmishDefenseLineComponent* DefenseLines = GetOwner()->FindComponentByClass<USkirmishDefenseLineComponent>())
			{
				DefenseLines->OnDefenseFinished(*Building);
			}
		}
		UE_LOG(LogSkirmishConstruction, Log, TEXT("SKIRMISH_CONSTRUCTION_COMPLETE player=%d building=%s location=%s yaw=%.1f queue=%s"),
		       Player, *GetNameSafe(Building), *Building->GetActorLocation().ToCompactString(),
		       Building->GetActorRotation().Yaw, &Slot == &M_CraneSlot ? TEXT("crane") : (&Slot == &M_OutpostSlot ? TEXT("outpost") : TEXT("base")));
	}
	else if (not Building->GetIsStanding())
	{
		UE_LOG(LogSkirmishConstruction, Warning, TEXT("Skirmish construction did not finish for %s"), *GetNameSafe(Building));
		Building->Destroy();
	}
	Slot.Reset();
	return bFinished;
}

int32 USkirmishConstructionComponent::TryStartNextBuilding(
	ASkirmishEnemyController& Controller, UEnemyStrategicAIComponent& Economy, const float Now)
{
	constexpr int32 NothingReserved = 0;
	const EBxp Type = ChooseNextBuilding(Controller);
	const FRecipe* Recipe = FindRecipe(Type);
	if (Recipe == nullptr)
	{
		return NothingReserved;
	}
	if (Economy.GetBuildingPoints() < Recipe->Cost)
	{
		return Recipe->Cost;
	}
	if (not TryStartBuilding(Controller, Economy, Type, Now, M_BaseSlot))
	{
		M_NextPlacementAttempt.Add(Type, Now + PlacementRetrySeconds);
	}
	return NothingReserved;
}

void USkirmishConstructionComponent::TryStartCraneDefense(const ASkirmishEnemyController& Controller,
	UEnemyStrategicAIComponent& Economy, const float Now, const int32 ReservedPoints)
{
	const FConstructionSurvey Survey = SurveyWorld(*GetWorld(), Controller);
	if (Survey.StandingCrane == nullptr || not HasDefenseRoom(Survey, Controller.GetActorLocation()))
	{
		return;
	}
	const EBxp Type = ChooseNextDefense(*GetWorld(), Survey, M_NextPlacementAttempt, Now,
	                                    Controller.FindComponentByClass<USkirmishDefenseLineComponent>());
	const FRecipe* Recipe = FindRecipe(Type);
	if (Recipe == nullptr || Economy.GetBuildingPoints() < ReservedPoints + Recipe->Cost)
	{
		return;
	}
	if (not TryStartBuilding(Controller, Economy, Type, Now, M_CraneSlot))
	{
		M_NextPlacementAttempt.Add(Type, Now + PlacementRetrySeconds);
		return;
	}
	M_WorkingCrane = Survey.StandingCrane;
	SetCraneWorking(true);
	UE_LOG(LogSkirmishConstruction, Log, TEXT("SKIRMISH_CRANE_QUEUE_START player=%d crane=%s defense=%s"),
	       Controller.GetControlledPlayer(), *GetNameSafe(Survey.StandingCrane), *GetNameSafe(M_CraneSlot.Building.Get()));
}

void USkirmishConstructionComponent::SetCraneWorking(const bool bWorking)
{
	const ABuildingExpansion* Crane = M_WorkingCrane.Get();
	if (not IsValid(Crane))
	{
		// The crane went down: its started defense still finishes, nothing is left to animate.
		M_WorkingCrane.Reset();
		return;
	}
	if (UBxpAnimatedCraneComponent* AnimatedCrane = Crane->FindComponentByClass<UBxpAnimatedCraneComponent>())
	{
		AnimatedCrane->SetWorking(bWorking);
	}
	if (not bWorking)
	{
		M_WorkingCrane.Reset();
	}
}

EBuildingExpansionType USkirmishConstructionComponent::ChooseNextBuilding(const ASkirmishEnemyController& Controller) const
{
	const FConstructionSurvey Survey = SurveyWorld(*GetWorld(), Controller);
	const float Now = GetWorld()->GetTimeSeconds();
	const FVector Home = Controller.GetActorLocation();
	const bool bCanBuildRefinery = Survey.HarvestFields.ContainsByPredicate([&Survey, &Home](const FHarvestField& Field)
		{
			return IsRefineryAnchor(Survey, Home, Field)
				&& (FVector::Dist2D(Field.Location, Home) < MinExpansionDistance
					|| HasPointWithin(Survey.Outposts, Field.Location, OutpostBuildRadius));
		});
	if (bCanBuildRefinery && not Survey.Outposts.IsEmpty() && M_NextPlacementAttempt.FindRef(EBxp::BTX_RusIndustrialRefinery) <= Now)
	{
		return EBxp::BTX_RusIndustrialRefinery;
	}
	const TArray<EBxp> Order = SkirmishConstruction::MakeBuildOrder(Controller.GetBuildFocus(), Controller.GetPersonality());
	for (const EBxp Type : Order)
	{
		if (M_NextPlacementAttempt.FindRef(Type) > Now)
		{
			continue;
		}
		if (Type == EBxp::BTX_RusIndustrialRefinery)
		{
			if (bCanBuildRefinery && Survey.Refineries.IsEmpty())
			{
				return Type;
			}
			continue;
		}
		if (Survey.BuildingCounts.FindRef(Type) == 0)
		{
			return Type;
		}
	}
	if (bCanBuildRefinery && M_NextPlacementAttempt.FindRef(EBxp::BTX_RusIndustrialRefinery) <= Now)
	{
		return EBxp::BTX_RusIndustrialRefinery;
	}
	const bool bUnguardedOutpost = Survey.Outposts.ContainsByPredicate([&Survey](const FVector& Outpost)
	{
		return GetDefenseCoverage(Survey, Outpost) == 0;
	});
	if ((bUnguardedOutpost || WantsExtraDefenses(Controller)) && HasDefenseRoom(Survey, Controller.GetActorLocation()))
	{
		return ChooseNextDefense(*GetWorld(), Survey, M_NextPlacementAttempt, Now,
		                         Controller.FindComponentByClass<USkirmishDefenseLineComponent>());
	}
	return EBxp::BXT_Invalid;
}

bool USkirmishConstructionComponent::TryStartBuilding(const ASkirmishEnemyController& Controller,
	UEnemyStrategicAIComponent& Economy, const EBxp Type, const float Now, FSkirmishConstructionSlot& Slot)
{
	const FRecipe* Recipe = FindRecipe(Type);
	if (Recipe == nullptr || Economy.GetBuildingPoints() < Recipe->Cost)
	{
		return false;
	}
	FIntPoint DefenseLineSlot(INDEX_NONE, INDEX_NONE);
	const TOptional<FTransform> Site = FindPlacement(Controller, Type, DefenseLineSlot);
	if (not Site.IsSet())
	{
		return false;
	}
	UClass* BuildingClass = LoadClass<ABuildingExpansion>(nullptr, *GetRecipeClassPath(*Recipe));
	if (not IsValid(BuildingClass) || not Economy.TrySpendBuildingPoints(Recipe->Cost))
	{
		return false;
	}
	ABuildingExpansion* Building = Cast<ABuildingExpansion>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*GetWorld(), BuildingClass, Site.GetValue(), static_cast<uint8>(Controller.GetControlledPlayer()),
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn, [](AActor& Actor)
		{
			if (ABuildingExpansion* Expansion = Cast<ABuildingExpansion>(&Actor))
			{
				Expansion->PrepareForStandaloneConstruction();
			}
		}));
	if (not IsValid(Building))
	{
		Economy.AddBuildingPoints(Recipe->Cost);
		return false;
	}
	Building->StartFieldDefenseConstruction(Site.GetValue().GetLocation(), Site.GetValue().Rotator());
	if (Building->GetBuildingExpansionStatus() != EBuildingExpansionStatus::BXS_BeingBuild)
	{
		Building->Destroy();
		Economy.AddBuildingPoints(Recipe->Cost);
		return false;
	}
	Slot.Building = Building;
	Slot.StartTime = Now;
	Slot.Duration = Recipe->Seconds;
	Slot.DefenseLineSlot = DefenseLineSlot;
	if (DefenseLineSlot.X != INDEX_NONE)
	{
		if (USkirmishDefenseLineComponent* DefenseLines = Controller.FindComponentByClass<USkirmishDefenseLineComponent>())
		{
			DefenseLines->ClaimSlot(DefenseLineSlot, *Building);
		}
		UE_LOG(LogSkirmishConstruction, Log, TEXT("SKIRMISH_DEFENSE_SLOT_START player=%d building=%s slot=%d,%d"),
		       Controller.GetControlledPlayer(), *GetNameSafe(Building), DefenseLineSlot.X, DefenseLineSlot.Y);
	}
	return true;
}

TOptional<FTransform> USkirmishConstructionComponent::FindPlacement(
	const ASkirmishEnemyController& Controller, const EBxp Type, FIntPoint& OutDefenseLineSlot) const
{
	const FRecipe* Recipe = FindRecipe(Type);
	if (Recipe == nullptr)
	{
		return {};
	}
	UWorld& World = *GetWorld();
	const FConstructionSurvey Survey = SurveyWorld(World, Controller);
	const FVector Home = Controller.GetActorLocation();
	const bool bRefinery = Type == EBxp::BTX_RusIndustrialRefinery;
	const bool bDefense = Recipe->bFacesThreat;
	const USkirmishDefenseLineComponent* DefenseLines = Controller.FindComponentByClass<USkirmishDefenseLineComponent>();
	if (bDefense)
	{
		for (const FVector& Outpost : Survey.Outposts)
		{
			if (GetDefenseCoverage(Survey, Outpost) > 0)
			{
				continue;
			}
			const auto Site = SearchAroundAnchor(World, Survey, *Recipe, Outpost, FindClosestThreat(Survey, Outpost), DefenseLines);
			if (Site.IsSet())
			{
				return Site;
			}
		}
	}
	// A pit goes on a dug defense line first, joined to its trench; the ring around the base takes the rest.
	if (bDefense && IsValid(DefenseLines))
	{
		const TOptional<FTransform> LineSite = TryDefenseLineSlot(World, Survey, *Recipe, *DefenseLines, OutDefenseLineSlot);
		if (LineSite.IsSet())
		{
			return LineSite;
		}
		// The slot of a pit that just died comes free once its wreck is gone: the replacement waits for it.
		UClass* PitClass = LoadClass<ABuildingExpansion>(nullptr, *GetRecipeClassPath(*Recipe));
		if (DefenseLines->GetIsWaitingForDeadPitSlot(Recipe->Type, PitClass))
		{
			return {};
		}
	}
	TArray<FVector> Anchors = bDefense ? GetDefenseAnchors(Survey, Home) : TArray<FVector>{Home};
	if (bDefense)
	{
		Anchors.StableSort([&Survey](const FVector& First, const FVector& Second)
		{
			return GetDefenseCoverage(Survey, First) < GetDefenseCoverage(Survey, Second);
		});
	}
	if (bRefinery)
	{
		Anchors = RankRefineryFields(Survey, Home);
	}
	for (const FVector& Anchor : Anchors)
	{
		if (bDefense && GetDefenseCoverage(Survey, Anchor) >= MaxDefensesPerSite)
		{
			continue;
		}
		if (bRefinery && FVector::Dist2D(Anchor, Home) >= MinExpansionDistance
			&& not HasPointWithin(Survey.Outposts, Anchor, OutpostBuildRadius))
		{
			continue;
		}
		const TOptional<FVector> Target = bDefense ? FindClosestThreat(Survey, Anchor)
			: TOptional<FVector>(Anchor);
		const TOptional<FTransform> Site = SearchAroundAnchor(World, Survey, *Recipe, Anchor, Target, DefenseLines);
		if (Site.IsSet())
		{
			return Site;
		}
	}
	return {};
}

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishProductionYardTest, "RTS.Skirmish.Construction.ProductionYard",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkirmishProductionYardTest::RunTest(const FString& Parameters)
{
	FConstructionSurvey Survey;
	Survey.HarvestFields.Add({FVector(1000, 0, 0), ERTSResourceType::Resource_Metal, 500});
	const FVector Home = FVector::ZeroVector;
	const FVector Barracks = FRotator(0, GetYardDirection(Survey, Home, EBxp::BTX_RusBarracks), 0).Vector();
	const FVector Factory = FRotator(0, GetYardDirection(Survey, Home, EBxp::BTX_RusFactory), 0).Vector();
	TestTrue(TEXT("Both production sites leave the resource approach open"), Barracks.X < 0 && Factory.X < 0);
	TestTrue(TEXT("The barracks and factory flank opposite sides of the yard"), Barracks.Y * Factory.Y < 0);
	TestTrue(TEXT("The factory exit faces the yard"), FRotator(0, FacingYaw(Factory, Home, false), 0)
		.RotateVector(FVector::RightVector).Equals(-Factory, KINDA_SMALL_NUMBER));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishRefineryExpansionTest, "RTS.Skirmish.Construction.RefineryExpansion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkirmishRefineryExpansionTest::RunTest(const FString& Parameters)
{
	const FVector Home = FVector::ZeroVector;
	const FVector HomeField(5200, 0, 0);
	const FVector ExhaustedField(1000, 0, 0);
	const FVector ThreatenedField(13000, 0, 0);
	const FVector ExpansionField(-16000, 0, 0);
	const FVector IsolatedField(0, -24000, 0);
	constexpr ERTSResourceType Radixite = ERTSResourceType::Resource_Radixite;
	constexpr ERTSResourceType Metal = ERTSResourceType::Resource_Metal;
	FConstructionSurvey Survey;
	Survey.HarvestFields = {{HomeField, Radixite, 2400}, {ExhaustedField, Metal, 0}, {ThreatenedField, Metal, 9000},
	                       {ExpansionField, Metal, 1700}, {IsolatedField, Radixite, 500}};
	Survey.HostileStructures = {ThreatenedField};

	const TArray<FVector> FirstFields = RankRefineryFields(Survey, Home);
	TestTrue(TEXT("The opening refinery serves a productive field near home"),
	         not FirstFields.IsEmpty() && FirstFields[0] == HomeField);
	TestFalse(TEXT("Depleted field is excluded"), FirstFields.Contains(ExhaustedField));
	TestFalse(TEXT("Observed hostile structure excludes its nearby field"), FirstFields.Contains(ThreatenedField));
	Survey.Refineries = {FVector(4000, 0, 0)};
	const TArray<FVector> SecondFields = RankRefineryFields(Survey, Home);
	TestTrue(TEXT("The expansion skips served fields and prioritizes a useful unserved field"),
	         SecondFields.Num() == 2 && SecondFields[0] == ExpansionField && SecondFields[1] == IsolatedField);
	Survey.Refineries.Add(ExpansionField);
	TestEqual(TEXT("A refinery alone cannot anchor an expansion"), GetDefenseAnchors(Survey, Home).Num(), 1);
	TestFalse(TEXT("Remote resource fields require a standing outpost"), CanBuildRefineryAt(Survey, ExpansionField, ExpansionField));
	Survey.Outposts.Add(ExpansionField);
	TestTrue(TEXT("The outpost opens its own resource field"), CanBuildRefineryAt(Survey, ExpansionField, ExpansionField));
	TestFalse(TEXT("A refinery cannot be placed outside the outpost radius"), CanBuildRefineryAt(Survey, ExpansionField, IsolatedField));
	TestEqual(TEXT("A deployed outpost opens another perimeter"), GetDefenseAnchors(Survey, Home).Num(), 2);
	const TArray<FVector> IsolatedFields = RankRefineryFields(Survey, Home);
	TestTrue(TEXT("A productive isolated deposit is a valid fallback"),
	         IsolatedFields.Num() == 1 && IsolatedFields[0] == IsolatedField);
	Survey.Refineries.Add(IsolatedField);
	TestTrue(TEXT("No new refinery is planned when safe fields are served"), RankRefineryFields(Survey, Home).IsEmpty());
	Survey.Defenses = {FVector(4000, 0, 0), FVector(0, 4000, 0)};
	TestEqual(TEXT("Existing pits cover the home anchor"), GetDefenseCoverage(Survey, Home), 2);
	TestEqual(TEXT("The expansion requires separate coverage"), GetDefenseCoverage(Survey, ExpansionField), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishRefineryYieldTest, "RTS.Skirmish.Construction.RefineryYield",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkirmishRefineryYieldTest::RunTest(const FString& Parameters)
{
	const FVector Home = FVector::ZeroVector;
	const FVector NearEmpty(1800, 0, 0);
	const FVector RichField(-8000, 0, 0);
	const FVector BalancedRadixite(0, 9000, 0);
	const FVector BalancedMetal(0, 10000, 0);
	FConstructionSurvey Survey;
	Survey.HarvestFields = {{NearEmpty, ERTSResourceType::Resource_Radixite, 10},
	                       {RichField, ERTSResourceType::Resource_Radixite, 1800}};
	const TArray<FVector> SingleResourceRanks = RankRefineryFields(Survey, Home);
	TestTrue(TEXT("A rich field outranks the closer field that is nearly depleted"),
	         SingleResourceRanks.Num() == 2 && SingleResourceRanks[0] == RichField);
	Survey.HarvestFields.Add({BalancedRadixite, ERTSResourceType::Resource_Radixite, 700});
	Survey.HarvestFields.Add({BalancedMetal, ERTSResourceType::Resource_Metal, 700});
	const TArray<FVector> MixedRanks = RankRefineryFields(Survey, Home);
	TestTrue(TEXT("Nearby metal and radixite together outrank one moderately richer source"),
	         not MixedRanks.IsEmpty() && MixedRanks[0] == BalancedRadixite);
	return true;
}

namespace SkirmishConstructionTests
{
	const UActorComponent* FindComponentTemplate(UClass* ActorClass, UClass* ComponentClass)
	{
		const AActor* Defaults = IsValid(ActorClass) ? Cast<AActor>(ActorClass->GetDefaultObject()) : nullptr;
		if (not IsValid(Defaults))
		{
			return nullptr;
		}
		if (const UActorComponent* Component = Defaults->GetComponentByClass(ComponentClass))
		{
			return Component;
		}
		for (UClass* Class = ActorClass; Class; Class = Class->GetSuperClass())
		{
			const UBlueprintGeneratedClass* Blueprint = Cast<UBlueprintGeneratedClass>(Class);
			if (not IsValid(Blueprint) || not IsValid(Blueprint->SimpleConstructionScript))
			{
				continue;
			}
			for (const USCS_Node* Node : Blueprint->SimpleConstructionScript->GetAllNodes())
			{
				if (IsValid(Node) && IsValid(Node->ComponentTemplate) && Node->ComponentTemplate->IsA(ComponentClass))
				{
					return Node->ComponentTemplate;
				}
			}
		}
		return nullptr;
	}

	bool HasBreakerSpawnRow(const UClass& SpawnerClass, const UClass* Breaker)
	{
		const FName Properties[] = {TEXT("SetupLightRusVehicles"), TEXT("SetupMediumRusVehicles"), TEXT("SetupHeavyRusVehicles")};
		for (const FName PropertyName : Properties)
		{
			const FArrayProperty* Property = FindFProperty<FArrayProperty>(&SpawnerClass, PropertyName);
			if (not Property)
			{
				continue;
			}
			const auto* Rows = Property->ContainerPtrToValuePtr<TArray<FTankTrainingOptionSetup>>(SpawnerClass.GetDefaultObject());
			if (Rows->ContainsByPredicate([Breaker](const FTankTrainingOptionSetup& Row)
			{
				return Row.TankSubtype == ETankSubtype::Tank_T34_Harvester && Row.UnitClass.LoadSynchronous() == Breaker;
			}))
			{
				return true;
			}
		}
		return false;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishConstructionAssetsTest, "RTS.Skirmish.Construction.SovietAssets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkirmishConstructionAssetsTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishConstructionTests;
	for (const FRecipe& Recipe : Recipes)
	{
		const FString ClassPath = GetRecipeClassPath(Recipe);
		UClass* BuildingClass = LoadClass<ABuildingExpansion>(nullptr, *ClassPath);
		TestNotNull(ClassPath, BuildingClass);
		TestTrue(TEXT("Every structure has a nonzero staged construction cost and duration"),
		         Recipe.Cost > 0 && Recipe.Seconds > 0.f);
		if (Recipe.Type == EBxp::BTX_RusIndustrialRefinery)
		{
			TestNotNull(TEXT("The refinery Blueprint includes the Soviet drop-off and training component"),
			            FindComponentTemplate(BuildingClass, USovietRefineryComponent::StaticClass()));
		}
		if (Recipe.Type == EBxp::BTX_RusBarracks || Recipe.Type == EBxp::BTX_RusFactory || Recipe.Type == EBxp::BTX_RusAssemblyYard)
		{
			TestNotNull(ClassPath + TEXT(" has a strategic unit trainer"),
			            FindComponentTemplate(BuildingClass, UEnemyBuildingTrainerComponent::StaticClass()));
		}
	}
	const TCHAR* BreakerPath = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Harvester/Rus_Harvester_T34Breaker.Rus_Harvester_T34Breaker_C");
	UClass* Breaker = LoadClass<AActor>(nullptr, BreakerPath);
	TestNotNull(TEXT("The T-34 Breaker Blueprint can harvest"), FindComponentTemplate(Breaker, UHarvester::StaticClass()));
	UClass* Spawner = LoadClass<ARTSAsyncSpawner>(nullptr,
		TEXT("/Game/RTS_Survival/Blueprints/Player/RTS_BP_RTSAsyncSpawner.RTS_BP_RTSAsyncSpawner_C"));
	TestTrue(TEXT("The registered Soviet harvester training option spawns the actual T-34 Breaker"),
	         IsValid(Breaker) && IsValid(Spawner) && HasBreakerSpawnRow(*Spawner, Breaker));
	return true;
}

#endif

