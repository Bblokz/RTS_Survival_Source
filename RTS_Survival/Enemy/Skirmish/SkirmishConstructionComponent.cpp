#include "SkirmishConstructionComponent.h"
#include "RTS_Survival/Game/Coop/Enemy/Policy/CoopEnemyPolicy.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "SkirmishEnemyController.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "SkirmishDefenseLineComponent.h"
#include "SkirmishScoutingComponent.h"
#include "SkirmishSiteChecks.h"
#include "SkirmishFuelRoute.h"
#include "SkirmishFuelDepot.h"
#include "Perception/SkirmishPerceptionComponent.h"
#include "ShieldRail/SkirmishShieldRailComponent.h"
#include "Walls/SkirmishWallComponent.h"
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
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBuildings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSupplyComponent.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackRoute/EnemyAttackRoute.h"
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
	constexpr float MinExpansionDistance = 8500.f;
	constexpr float YieldDistanceScale = 32000.f;
	constexpr float ResourceServiceRadius = 6500.f;
	constexpr float MinimumEnemySeparation = 3500.f;
	// Start positions are no secret in a skirmish: no outpost, refinery or pit goes this close to where a hostile side
	// began. On SK_Leitungsbruch the AI expanded 25 m from the human HQ and lost a pit there every minute.
	constexpr float HostileStartSeparation = 9000.f;
	constexpr float DefenseSpacing = 2350.f;
	constexpr float DefenseCoverage = 6900.f;
	constexpr float PlacementRetrySeconds = 20.f;
	constexpr double OutpostBuildRadius = 6000.;
	// A refinery for a field near home may stand this far past MinExpansionDistance: on SK_Domruine the pool lies 68 to
	// 100 m from the start, and every site on its open side was a few metres too far out.
	constexpr float HomeRefineryReachMargin = 2500.f;
	// Crystals of one deposit closer than this share one search anchor: 115 single crystals each searched the same
	// crowded ground and none the open ground further out.
	constexpr double RefineryAnchorMergeRadius = 2500.;
	// A refinery searches out to the harvest reach of its field, on twice the usual ring density.
	constexpr float RefinerySearchRadius = 6500.f;
	constexpr int32 RefinerySitesPerRing = 24;
	constexpr float ExpansionReviewInterval = 15.f;
	constexpr float TruckArrivalDistance = 550.f;
	const TCHAR* const ExpansionTruckClass = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_ArmoredCar/ZilRadio/Rus_ArmoredCar_ZilRadio.Rus_ArmoredCar_ZilRadio_C");
	constexpr int32 MaxDefensesPerSite = 7;
	// A standing crane raises the cap: its outer trench lines bring more slots, and its bunkers stand beside the pits.
	constexpr int32 CraneExtraDefensesPerSite = 5;
	// The crane queue's bunkers: at most this many per perimeter, and one for every this many pits.
	constexpr int32 CraneBunkersPerSite = 3;
	constexpr int32 PitsPerCraneBunker = 2;
	// Bunkers already this close (degrees, seen from the base) to an approach count as guarding it.
	constexpr float BunkerApproachDegrees = 45.f;
	// Attack routes are read where they reach this ring around an anchor (between the pit ring's inner and outer
	// radius); a defense this close to such an entry guards that route.
	constexpr float RouteEntryRadius = 4500.f;
	// A defense guards a route when it stands this close to the route's stretch near the anchor: inside the shortest
	// defense weapon range (MG bunker, 30 m) with room to spare. Aimed defenses look for sites this close first, about
	// the preferred offset from the road (off it, but not far).
	constexpr float RouteGuardReach = 2600.f;
	// The 120 mm mortar reaches 74 m: it guards a road from further off, where the band beside the road is not full.
	constexpr float MortarRouteGuardReach = 5500.f;
	constexpr float RouteGuardPreferredOffset = 1200.f;
	constexpr float RouteStretchRadius = 9000.f;
	// Route guards may stand this far out along the road, past DefenseCoverage; they count toward their perimeter's cap.
	constexpr float RouteGuardMaxRadius = 8000.f;
	// A route guard faces this far up the road from the point of the road nearest to it: where the attack comes from.
	constexpr float RouteAimAhead = 3000.f;
	constexpr float DefaultYaw = 0.f;
	// The second barracks stands beside the first, turned the same way: its centre this far along the first one's
	// local Y. Footprints (1060 wide) must keep the 100 cm own-building margin; the concrete plateaus (1009 wide) then
	// leave a strip of about 2 m between them.
	constexpr double TwinBarracksSpacing = 1200.;
	// A structure lost this soon after it stood marks its spot; the planner builds nothing within the clearance of it
	// for the hold time. Pits beside a placed enemy Flak stood up to 113 s, a refinery 140 s.
	constexpr float EarlyLossSeconds = 180.f;
	constexpr float LostSpotHoldSeconds = 480.f;
	constexpr float LostSpotClearance = 4000.f;
	// A structure lost away from home reveals the hostile structures this close to it (it saw what shot it). The planner
	// keeps this far from them while they are remembered: a placed Flak 88 killed a refinery 37 m away.
	constexpr float RevealRadius = 5000.f;
	constexpr float RevealedThreatClearance = 6000.f;
	constexpr float RevealedThreatSeconds = 900.f;
	struct FRecipe
	{
		EBxp Type;
		const TCHAR* Asset;
		int32 Cost;
		float Seconds;
		FVector2D HalfExtent;
		bool bFacesThreat;
		// Local XY of the footprint centre: the site checks run on a box centred there, so a building whose mesh
		// sits off its actor origin (the air drop field's pad beside its tower, the refinery's crane platform) gets
		// an even footprint.
		FVector2D FootprintOffset = FVector2D::ZeroVector;
	};
	const FRecipe Recipes[] =
	{
		{EBxp::BTX_RusRepairPost, TEXT("RusBuildings/RepairPost/Rus_Bxp_RepairPost"), 10, 15.f, {700, 350}, false},
		// The barracks on its concrete plateau (child of Rus_Building_Barracks: same exit and trainer). The plateau
		// (no collision) runs x -759..1199, y -507..502 with the drill square in front of the door: the footprint
		// covers all of it so no neighbour stands on the square.
		{EBxp::BTX_RusBarracks, TEXT("RusBuildings/Rus_Building_Barracks_Concrete"), 10, 12.f, {1000, 530}, false,
		 {220, 0}},
		// Footprints are the mesh bounds (SkirmishBaseLayout test boxes): too small a box lets neighbours overlap.
		// The non-defensive buildings are the _Concrete children on their plateaus (_AssetSource/BuildingPlateaus): the
		// plateau and its props have no collision, so each footprint covers the building mesh plus the whole plateau
		// (ramps and flush lanes included) and its props. On SK_Leitungsbruch a dome bunker was built on the refinery's
		// flush dock lane while the footprint stopped at the raised slab.
		// War factory mesh x -924..1470, y -1658..1296, plateau with sandbag back wall, exit ramp and gate
		// x -1370..2400, y -2070..1490; its exit is at +X.
		{EBxp::BTX_RusFactory, TEXT("RusBuildings/Rus_Building_Factory_Concrete"), 18, 18.f, {1885, 1780}, false,
		 {515, -290}},
		// Refinery x -754..1421 plus the 4 m crane platform to x 3498; y -1008..1158. The bunded slab, its sandbags and
		// the flush dock lane on +Y (harvesters dock at 2375, 1935) reach x -970..3800, y -1470..2800.
		{EBxp::BTX_RusIndustrialRefinery, TEXT("RusBuildings/SovietRefinery/Rus_Building_SovietRefinery_G2_Concrete"), 15,
		 16.f, {2385, 2135}, false, {1415, 665}},
		// Research center mesh x -1501..1381, y -1442..1478; three-tier podium x -1850..1730, y -1790..1830.
		{EBxp::BTX_RusResearchCenter, TEXT("RusBuildings/Rus_Building_ResearchCenter_Concrete"), 25, 22.f, {1790, 1810},
		 false, {-60, 20}},
		// Assembly yard mesh x -2030..2361, y -1621..1621; stepped plinth and its apron ramp x -2300..3800,
		// y -1890..1890.
		{EBxp::BTX_RusAssemblyYard, TEXT("RusBuildings/AssemblyYard/Rus_Building_AssemblyYard_Concrete"), 38, 28.f,
		 {3050, 1890}, false, {750, 0}},
		{EBxp::BTX_RusDShKPit, TEXT("RusDShKPit/Rus_BXP_DShKPit"), 8, 10.f, {500, 500}, true},
		{EBxp::BTX_Rus53KPit, TEXT("Rus53KPit/Rus_BXP_53KPit"), 10, 12.f, {550, 550}, true},
		{EBxp::BTX_Rus120MortarPit, TEXT("RusMortarPit/Rus_BXP_120MortarPit"), 15, 14.f, {600, 600}, true},
		{EBxp::BTX_RusBS3Pit, TEXT("RusBS3Pit/Rus_BXP_BS3Pit"), 22, 18.f, {700, 700}, true},
		// Bunkers come only from the crane queue. Mesh ~6.6 x 5.9 m (pivot off-centre); IS-3 MG turret on +X.
		{EBxp::BTX_RusBunkerMG, TEXT("RusBunkers/Rus_BXP_MGBunker"), 12, 14.f, {450, 400}, true},
		// Mesh ~13.6 x 10.7 m; NS-37 hull gun on +X. Needs the research center, like the player's T2 bunkers.
		{EBxp::BTX_RusDomeBunker, TEXT("RusBunkers/Rus_BXP_DomeBunker"), 22, 20.f, {820, 650}, true},
		// The pedestal is ~9 x 8.5 m; the extra room keeps the swinging boom and grab clear of the neighbours. The
		// builder's yard plateau (pallets, blocks, sandbag corner) reaches x -1070..1080, y -1020..1100.
		{EBxp::BTX_RusConstructionCrane, TEXT("RusBuildings/ConstructionCrane/Rus_Bxp_ConstructionCrane_Concrete"), 20,
		 18.f, {1075, 1060}, false, {5, 40}},
		// Rail carriage on 20 m of track on a track-bed slab with buffer stops (x +-1300, y +-660);
		// USkirmishColdMortarComponent fires it once it stands.
		{EBxp::BTX_RusColdMortar, TEXT("RusBuildings/ColdMortar/Rus_Bxp_ColdMortar_Concrete"), 40, 30.f, {1300, 660},
		 false},
		// Tower (x -840..880, on a kerbed slab x -960..960) with the 21 m pad centred 2100 cm along +X:
		// x -960..3150, y +-1050, plus room. UAirDropFieldComponent brings its drops once it stands.
		{EBxp::BTX_RusAirDropField, TEXT("RusBuildings/AirDropField/Rus_Bxp_AirDropField_Concrete"), 30, 24.f,
		 {2085, 1150}, false, {1120, 0}},
		// Fuel depot: the long camo bunker (mesh x -417..291, y -603..748) with its fuel crane to the west (mast at
		// -487, -98, the barrel stack beside it) and the truck bay to the east: parked at (503, 35) heading +Y after a
		// 15 m straight run-in from y -1465. Covers x -1300..800, y -1600..800 (Rus_BXP_FuelDepot, built by
		// Tools/FuelDelivery/build_skirmish_fuel_depot_bp.py). Its UFuelDeliveryDepotComponent starts once it stands.
		{EBxp::BTX_RusFuelDepot, TEXT("RusBunkers/Rus_BXP_FuelDepot"), 15, 16.f, {1050, 1200}, false, {-250, -400}},
		// Anti-air: built only when the perception component asks for it (air attacks perceived), never by the build
		// order. The round sandbagged position is ~10 x 10 m. No defense in the planner's sense: it takes no pit slot,
		// counts toward no defense cap and stands inside the base, not on its perimeter.
		{EBxp::BTX_RusBoforsPosition, TEXT("RusBunkers/Rus_BXP_Bofors"), 15, 14.f, {560, 560}, false}
	};
	const FRecipe OutpostRecipe = {EBxp::BTX_RusLongCamoBunker, TEXT("RusBunkers/Rus_BXP_LongCamoBunker"),
		10, 12.f, {1300, 780}, false};
	const EBxp DefenseOptions[] = {EBxp::BTX_Rus53KPit, EBxp::BTX_RusDShKPit, EBxp::BTX_Rus120MortarPit, EBxp::BTX_RusBS3Pit};
	const EBxp BunkerOptions[] = {EBxp::BTX_RusBunkerMG, EBxp::BTX_RusDomeBunker};
	bool IsBunker(const EBxp Type)
	{
		return Type == EBxp::BTX_RusBunkerMG || Type == EBxp::BTX_RusDomeBunker;
	}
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
	/** @return The recipe with the plain building of a rail base: its platform replaces the plateau. */
	FRecipe MakeRailRecipe(const FRecipe& Recipe, const FShieldRailBuilding& Building)
	{
		FRecipe RailRecipe = Recipe;
		RailRecipe.Asset = Building.Asset;
		RailRecipe.HalfExtent = Building.FootprintHalf;
		RailRecipe.FootprintOffset = Building.FootprintCentre;
		return RailRecipe;
	}

	/** @return The recipe a standing building was built by. */
	FRecipe GetRecipeAsBuilt(const ABuildingExpansion& Building, const FRecipe& Recipe)
	{
		const FShieldRailBuilding* RailBuilding = IsValid(Building.FindComponentByClass<UShieldRailSupplyComponent>())
			? ShieldRailBuildings::Find(Recipe.Type) : nullptr;
		return RailBuilding ? MakeRailRecipe(Recipe, *RailBuilding) : Recipe;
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
		TOptional<FBox> QuietHome;
		TArray<FHarvestField> HarvestFields;
		TArray<FVector> Refineries;
		TArray<FVector> Outposts;
		TArray<FVector> ProductionAprons;
		// The ground in front of each training exit: no building may stand on it.
		TArray<SkirmishSiteChecks::FExitLane> ExitLanes;
		// The planner's own footprint of each building, standing or still under construction: a building being raised
		// has parts (the refinery's crane platform) that block nothing yet, and a bunker was built into one.
		TArray<SkirmishSiteChecks::FExitLane> OwnFootprints;
		// Refinery to each deposit it serves: harvesters drive these straight lines.
		TArray<TPair<FVector2D, FVector2D>> HarvestLanes;
		// Pits and bunkers alike.
		TArray<FVector> Defenses;
		TArray<FVector> Bunkers;
		TArray<FVector> HostileStructures;
		// Hostile skirmish controllers and the human HQ.
		TArray<FVector> HostileStarts;
		// Where this AI's structures were lost soon after standing; see USkirmishConstructionComponent::UpdateLostStructures.
		TArray<FVector> LostStructureSpots;
		// Hostile structures revealed by a structure lost beside them; also counted as hostile structures.
		TArray<FVector> RevealedThreats;
		TMap<EBxp, int32> BuildingCounts;
		// This player's barracks, standing or being built: the second goes beside one of them. Read within one planner
		// turn only.
		TArray<const ABuildingExpansion*> Barracks;
		// Set while the first barracks is placed: a site counts only with room for its twin beside it.
		bool bNeedsTwinRoom = false;
		// A finished construction crane of this player (one under construction opens no queue).
		ABuildingExpansion* StandingCrane = nullptr;
		// The wall ring around the base: nothing is built on its line.
		const USkirmishWallComponent* Walls = nullptr;
		// The rail base of the Director of Shield (Rails): what is no part of it keeps off its platforms and track.
		const USkirmishShieldRailComponent* Rails = nullptr;
	};
	FConstructionSurvey SurveyWorld(UWorld& World, const ASkirmishEnemyController& Controller)
	{
		FConstructionSurvey Survey;
		Survey.Home = Controller.GetActorLocation();
		Survey.Walls = Controller.FindComponentByClass<USkirmishWallComponent>();
		Survey.Rails = USkirmishShieldRailComponent::FindActive(&Controller);
		const int32 Player = Controller.GetControlledPlayer();
		if (const USkirmishScoutingComponent* Scouting = Controller.FindComponentByClass<USkirmishScoutingComponent>())
		{
			Survey.HostileStructures = Scouting->GetKnownHostileStructureLocations();
		}
		if (const USkirmishConstructionComponent* Construction = Controller.FindComponentByClass<USkirmishConstructionComponent>())
		{
			Survey.LostStructureSpots = Construction->GetLostStructureSpots();
			Survey.RevealedThreats = Construction->GetRevealedThreats();
			Survey.HostileStructures.Append(Survey.RevealedThreats);
		}
		for (TActorIterator<ASkirmishEnemyController> Other(&World); Other; ++Other)
		{
			if (*Other != &Controller && FRTSPlayers::AreHostile(Player, Other->GetControlledPlayer()))
			{
				Survey.HostileStarts.Add(Other->GetActorLocation());
			}
		}
		if (FCoopEnemyPolicy::AppliesTo(&Controller))
		{
			Survey.QuietHome = FCoopEnemyPolicy::Active->QuietConstructionBounds();
			Survey.HostileStarts.Append(FCoopEnemyPolicy::Active->DefenceOrigins());
		}
		else
		{
			FEnemyAttackRoute::ForEachHostileHQ(&Controller, Player, [&](const FVector& HumanHQ)
			{
				Survey.HostileStarts.Add(HumanHQ);
			});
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
			if (Type == EBxp::BTX_RusBarracks)
			{
				Survey.Barracks.Add(*Building);
			}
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
			const FRecipe* PlannedRecipe = Type == OutpostRecipe.Type ? &OutpostRecipe : FindRecipe(Type);
			const FRecipe BuiltRecipe = PlannedRecipe ? GetRecipeAsBuilt(**Building, *PlannedRecipe) : OutpostRecipe;
			const FRecipe* Recipe = PlannedRecipe ? &BuiltRecipe : nullptr;
			if (Recipe)
			{
				// An oriented box like a lane: centre, forward and half extents.
				const FTransform Actor = Building->GetActorTransform();
				SkirmishSiteChecks::FExitLane& Footprint = Survey.OwnFootprints.AddDefaulted_GetRef();
				Footprint.Centre = FVector2D(Actor.TransformPosition(FVector(Recipe->FootprintOffset, 0.)));
				Footprint.Forward = FVector2D(Actor.GetRotation().GetForwardVector()).GetSafeNormal();
				Footprint.HalfLength = Recipe->HalfExtent.X;
				Footprint.HalfWidth = Recipe->HalfExtent.Y;
			}
			if (const TOptional<SkirmishSiteChecks::FTrainingExitPose> Exit = SkirmishSiteChecks::FindBuiltTrainingExit(**Building))
			{
				// Units leave along the trainer's exit (the factory's +X), not along the dock side.
				Survey.ExitLanes.Add(SkirmishSiteChecks::MakeExitLane(Exit->Transform, Exit->bVehicle));
			}
			else if (Recipe && not Recipe->bFacesThreat)
			{
				constexpr double ApronDepth = 650.;
				Survey.ProductionAprons.Add(Building->GetActorTransform().TransformPosition(FVector(
					Recipe->FootprintOffset.X, Recipe->FootprintOffset.Y + Recipe->HalfExtent.Y + ApronDepth, 0.)));
			}
			if (Recipe && Recipe->bFacesThreat)
			{
				Survey.Defenses.Add(Building->GetActorLocation());
			}
			if (IsBunker(Type))
			{
				Survey.Bunkers.Add(Building->GetActorLocation());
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
		for (const FVector& Refinery : Survey.Refineries)
		{
			for (const FHarvestField& Field : Survey.HarvestFields)
			{
				if (FVector::DistSquared2D(Refinery, Field.Location) < FMath::Square(ResourceServiceRadius))
				{
					Survey.HarvestLanes.Emplace(FVector2D(Refinery), FVector2D(Field.Location));
				}
			}
		}
		return Survey;
	}
	/** @return Whether the segment passes through the oriented box (centre, forward, half extents) grown by Margin. */
	bool DoesSegmentCrossBox(const FVector2D& Start, const FVector2D& End, const SkirmishSiteChecks::FExitLane& Box,
	                         const double Margin)
	{
		const FVector2D Side(-Box.Forward.Y, Box.Forward.X);
		const auto ToLocal = [&](const FVector2D& Point)
		{
			const FVector2D Offset = Point - Box.Centre;
			return FVector2D(FVector2D::DotProduct(Offset, Box.Forward), FVector2D::DotProduct(Offset, Side));
		};
		const FVector2D A = ToLocal(Start);
		const FVector2D Delta = ToLocal(End) - A;
		const FVector2D Half(Box.HalfLength + Margin, Box.HalfWidth + Margin);
		// Slab clipping of the segment against the box.
		double Enter = 0.;
		double Exit = 1.;
		for (int32 Axis = 0; Axis < 2; ++Axis)
		{
			const double From = A[Axis];
			const double Step = Delta[Axis];
			if (FMath::IsNearlyZero(Step))
			{
				if (FMath::Abs(From) > Half[Axis])
				{
					return false;
				}
				continue;
			}
			double T0 = (-Half[Axis] - From) / Step;
			double T1 = (Half[Axis] - From) / Step;
			if (T0 > T1)
			{
				Swap(T0, T1);
			}
			Enter = FMath::Max(Enter, T0);
			Exit = FMath::Min(Exit, T1);
			if (Enter > Exit)
			{
				return false;
			}
		}
		return true;
	}
	SkirmishSiteChecks::FExitLane MakeFootprintBox(const FTransform& FootprintSite, const FVector2D& HalfExtent)
	{
		SkirmishSiteChecks::FExitLane Box;
		Box.Centre = FVector2D(FootprintSite.GetLocation());
		Box.Forward = FVector2D(FootprintSite.GetRotation().GetForwardVector()).GetSafeNormal();
		Box.HalfLength = HalfExtent.X;
		Box.HalfWidth = HalfExtent.Y;
		return Box;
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
			&& not HasPointWithin(Survey.HostileStarts, Field.Location, HostileStartSeparation)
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
	/** @return The best-ranked crystal of each deposit: one search anchor per cluster, in rank order. */
	TArray<FVector> MergeRefineryAnchors(const TArray<FVector>& RankedFields)
	{
		TArray<FVector> Anchors;
		for (const FVector& Field : RankedFields)
		{
			if (not HasPointWithin(Anchors, Field, RefineryAnchorMergeRadius))
			{
				Anchors.Add(Field);
			}
		}
		return Anchors;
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
	// The base's buildings stand square to one grid (world axes): turned each to face the base centre, every one stood at
	// its own angle and the base looked strewn about. Defenses and refineries keep their aimed facing.
	constexpr float BaseGridYaw = 0.f;

	float SnapToBaseGrid(const float Yaw)
	{
		constexpr float GridStep = 90.f;
		return BaseGridYaw + FMath::RoundToFloat(FRotator::NormalizeAxis(Yaw - BaseGridYaw) / GridStep) * GridStep;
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

	/**
	 * @return The defenses counted against this perimeter's cap: those within DefenseCoverage, and the route guards
	 * further out (to RouteGuardMaxRadius) that stand nearer this perimeter than any other. Never fewer than
	 * GetDefenseCoverage, so the cap is not loosened by guards standing out along a road.
	 */
	int32 GetPerimeterDefenseCount(const FConstructionSurvey& Survey, const FVector& Anchor, const TArray<FVector>& Anchors)
	{
		return Survey.Defenses.FilterByPredicate([&](const FVector& Position)
		{
			const double Own = FVector::DistSquared2D(Position, Anchor);
			if (Own < FMath::Square(DefenseCoverage))
			{
				return true;
			}
			return Own < FMath::Square(RouteGuardMaxRadius) && not Anchors.ContainsByPredicate([&](const FVector& Other)
			{
				return FVector::DistSquared2D(Position, Other) < Own;
			});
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

	int32 GetMaxDefensesPerSite(const FConstructionSurvey& Survey)
	{
		return MaxDefensesPerSite + (Survey.StandingCrane != nullptr ? CraneExtraDefensesPerSite : 0);
	}

	bool HasDefenseRoom(const FConstructionSurvey& Survey, const FVector& Home)
	{
		return Survey.Defenses.Num() < GetDefenseAnchors(Survey, Home).Num() * GetMaxDefensesPerSite(Survey);
	}

	/**
	 * @return The bunker type the crane queue builds next: the least built one it may place now, while the base has
	 * fewer than its cap and at least two pits for every bunker; invalid otherwise. The dome bunker waits for the
	 * research center.
	 */
	EBxp ChooseCraneBunker(const FConstructionSurvey& Survey, const FVector& Home,
	                       const TMap<EBxp, float>& NextPlacementAttempt, const float Now)
	{
		const int32 Bunkers = Survey.Bunkers.Num();
		const int32 Pits = Survey.Defenses.Num() - Bunkers;
		if (Bunkers >= GetDefenseAnchors(Survey, Home).Num() * CraneBunkersPerSite || Bunkers * PitsPerCraneBunker > Pits)
		{
			return EBxp::BXT_Invalid;
		}
		EBxp BestType = EBxp::BXT_Invalid;
		int32 LowestCount = MAX_int32;
		for (const EBxp Option : BunkerOptions)
		{
			const int32 Count = Survey.BuildingCounts.FindRef(Option);
			const bool bTechReady = Option != EBxp::BTX_RusDomeBunker
				|| Survey.BuildingCounts.FindRef(EBxp::BTX_RusResearchCenter) > 0;
			if (bTechReady && Count < LowestCount && NextPlacementAttempt.FindRef(Option) <= Now)
			{
				BestType = Option;
				LowestCount = Count;
			}
		}
		return BestType;
	}

	/**
	 * @return Where a bunker at this anchor should face: the defense line approach with the fewest bunkers on it
	 * (most threatened first on a tie); the closest known hostile structure while the lines know no approach.
	 */
	TOptional<FVector> FindBunkerTarget(const FConstructionSurvey& Survey, const FVector& Anchor,
	                                    const USkirmishDefenseLineComponent* DefenseLines)
	{
		const TArray<FVector> Approaches = IsValid(DefenseLines) ? DefenseLines->GetApproachTargets(Anchor) : TArray<FVector>();
		TOptional<FVector> Best;
		int32 FewestBunkers = MAX_int32;
		const float CosineLimit = FMath::Cos(FMath::DegreesToRadians(BunkerApproachDegrees));
		for (const FVector& Approach : Approaches)
		{
			const FVector2D Direction = FVector2D(Approach - Anchor).GetSafeNormal();
			const int32 Guarding = Survey.Bunkers.FilterByPredicate([&](const FVector& Bunker)
			{
				return FVector2D::DotProduct(FVector2D(Bunker - Anchor).GetSafeNormal(), Direction) >= CosineLimit;
			}).Num();
			if (Guarding < FewestBunkers)
			{
				FewestBunkers = Guarding;
				Best = Approach;
			}
		}
		return Best.IsSet() ? Best : FindClosestThreat(Survey, Anchor);
	}

	/**
	 * @return Where the next defense at this anchor should face: the entry of the attack route (from a hostile start)
	 * with the fewest guards near it, the shortest route on a tie; unset while no route is traced.
	 * @param Guards The defenses that count as guarding (all defenses for a pit, the bunkers for a bunker).
	 */
	/** @return The 2D distance from the point to the route's stretch within RouteStretchRadius of the anchor. */
	double DistanceToRouteStretch(const FVector& Point, const TArray<FVector>& Route, const FVector& Anchor)
	{
		double Best = TNumericLimits<double>::Max();
		const double StretchSquared = FMath::Square(RouteStretchRadius);
		for (int32 Index = 1; Index < Route.Num(); ++Index)
		{
			if (FVector::DistSquared2D(Route[Index - 1], Anchor) > StretchSquared && FVector::DistSquared2D(Route[Index], Anchor) > StretchSquared)
			{
				continue;
			}
			const FVector2D Closest = FMath::ClosestPointOnSegment2D(FVector2D(Point), FVector2D(Route[Index - 1]), FVector2D(Route[Index]));
			Best = FMath::Min(Best, FVector2D::Distance(FVector2D(Point), Closest));
		}
		return Best;
	}

	/** @return The point RouteAimAhead up the route (toward its origin, Route[0]) from the route point nearest to Site. */
	FVector AimUpRoute(const FVector& Site, const TArray<FVector>& Route)
	{
		int32 NearestSegment = 1;
		double NearestDistance = TNumericLimits<double>::Max();
		FVector2D Nearest(Route[0]);
		for (int32 Index = 1; Index < Route.Num(); ++Index)
		{
			const FVector2D Closest = FMath::ClosestPointOnSegment2D(FVector2D(Site), FVector2D(Route[Index - 1]), FVector2D(Route[Index]));
			const double Distance = FVector2D::Distance(FVector2D(Site), Closest);
			if (Distance < NearestDistance)
			{
				NearestDistance = Distance;
				NearestSegment = Index;
				Nearest = Closest;
			}
		}
		double Left = RouteAimAhead;
		FVector2D Current = Nearest;
		for (int32 Index = NearestSegment - 1; Index >= 0; --Index)
		{
			const FVector2D Next(Route[Index]);
			const double Length = FVector2D::Distance(Current, Next);
			if (Length >= Left)
			{
				return FVector(FMath::Lerp(Current, Next, Left / FMath::Max(Length, 1.)), Site.Z);
			}
			Left -= Length;
			Current = Next;
		}
		return FVector(Current, Site.Z);
	}

	/**
	 * @return Where a defense at XY guarding this route faces: up the road, unless that points back over the anchor
	 * (the road reaches the base from the other side), then straight out.
	 */
	FVector GetRouteGuardFacing(const FVector& XY, const FVector& Anchor, const TArray<FVector>& Route)
	{
		constexpr float MaxInwardDegrees = 100.f;
		const FVector Aim = AimUpRoute(XY, Route);
		const FVector2D Outward = FVector2D(XY - Anchor).GetSafeNormal();
		const FVector2D Facing = FVector2D(Aim - XY).GetSafeNormal();
		if (Outward.IsNearlyZero() || Facing.IsNearlyZero()
			|| FVector2D::DotProduct(Outward, Facing) >= FMath::Cos(FMath::DegreesToRadians(MaxInwardDegrees)))
		{
			return Aim;
		}
		return XY + (XY - Anchor);
	}

	/**
	 * @return The attack route (from a hostile start) the next defense at this anchor should guard: the one with the
	 * fewest guards along its stretch near the anchor, the shortest route on a tie; unset while no route is traced.
	 * @param Guards The defenses that count as guarding (all defenses for a pit, the bunkers for a bunker).
	 */
	TOptional<FSkirmishRouteEntry> FindRouteTarget(const TArray<FVector>& Guards, const FVector& Anchor,
	                                               const USkirmishDefenseLineComponent* DefenseLines)
	{
		if (not IsValid(DefenseLines) || not SkirmishSiteChecks::GetIsRoutePlanningEnabled())
		{
			return {};
		}
		TOptional<FSkirmishRouteEntry> Best;
		int32 FewestGuards = MAX_int32;
		for (FSkirmishRouteEntry& Entry : DefenseLines->GetRouteEntries(Anchor, RouteEntryRadius))
		{
			const int32 Guarding = Guards.FilterByPredicate([&Entry, &Anchor](const FVector& Guard)
			{
				return DistanceToRouteStretch(Guard, Entry.Points, Anchor) <= RouteGuardReach;
			}).Num();
			if (Guarding < FewestGuards)
			{
				FewestGuards = Guarding;
				Best = MoveTemp(Entry);
			}
		}
		return Best;
	}

	/** @return The side of the anchor away from the attack routes, weighted to the shorter ones; unset without routes. */
	TOptional<float> GetShelterYaw(const FVector& Anchor, const USkirmishDefenseLineComponent* DefenseLines)
	{
		if (not IsValid(DefenseLines) || not SkirmishSiteChecks::GetIsRoutePlanningEnabled())
		{
			return {};
		}
		// Route weights are 1 / length (about 1e-5): compared with their own sum, not with a fixed tolerance. Routes that
		// come in from opposite sides cancel out and leave no sheltered side.
		FVector2D Towards = FVector2D::ZeroVector;
		double TotalWeight = 0.;
		for (const FSkirmishRouteEntry& Entry : DefenseLines->GetRouteEntries(Anchor, RouteEntryRadius))
		{
			Towards += FVector2D(Entry.Entry - Anchor).GetSafeNormal() * Entry.Weight;
			TotalWeight += Entry.Weight;
		}
		constexpr double MinShelterBias = 0.2;
		if (TotalWeight <= 0. || Towards.Size() < MinShelterBias * TotalWeight)
		{
			return {};
		}
		return FMath::RadiansToDegrees(FMath::Atan2(-Towards.Y, -Towards.X));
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

	/** @return Where units of this recipe leave the building, in its own frame; unset when it trains nothing. */
	TOptional<SkirmishSiteChecks::FTrainingExitPose> GetRecipeExitPose(const FRecipe& Recipe)
	{
		if (Recipe.bFacesThreat)
		{
			return {};
		}
		UClass* BuildingClass = LoadClass<ABuildingExpansion>(nullptr, *GetRecipeClassPath(Recipe));
		return SkirmishSiteChecks::FindTrainingExitPose(BuildingClass, Recipe.FootprintOffset.X + Recipe.HalfExtent.X);
	}

	/** @return Whether the footprint stands on another building's exit lane or dock apron. */
	bool BlocksExits(const FConstructionSurvey& Survey, const FTransform& FootprintSite, const FVector2D& HalfExtent)
	{
		constexpr double LaneHalfWidth = 450.;
		const bool bOnApron = Survey.ProductionAprons.ContainsByPredicate([&](const FVector& Apron)
		{
			const FVector Local = FootprintSite.InverseTransformPosition(Apron);
			return FMath::Abs(Local.X) < HalfExtent.X + LaneHalfWidth && FMath::Abs(Local.Y) < HalfExtent.Y + LaneHalfWidth;
		});
		constexpr double LaneMargin = 150.;
		return bOnApron || Survey.ExitLanes.ContainsByPredicate([&](const SkirmishSiteChecks::FExitLane& Lane)
		{
			return SkirmishSiteChecks::DoesFootprintCoverLane(FootprintSite, HalfExtent, Lane, LaneMargin);
		});
	}

	/**
	 * @return Whether the lane in front of a planned training exit is open ground: nothing built or reserved on it, no
	 * deposit under it, and navmesh where units come out.
	 */
	bool IsOwnExitLaneOpen(UWorld& World, const FConstructionSurvey& Survey, const SkirmishSiteChecks::FExitLane& Lane,
	                       const FHitResult& Ground, const USkirmishDefenseLineComponent* DefenseLines)
	{
		const double GroundZ = Ground.Location.Z;
		const FTransform LaneSite = Lane.ToTransform(GroundZ);
		const FVector2D LaneHalf(Lane.HalfLength, Lane.HalfWidth);
		if (CoversHarvestField(Survey, LaneSite, LaneHalf)
			|| (IsValid(DefenseLines) && DefenseLines->GetIsSiteReserved(LaneSite, LaneHalf))
			|| not SkirmishSiteChecks::IsLaneClear(World, Lane, GroundZ, {Ground.GetActor()}))
		{
			return false;
		}
		// The near half of the lane, where units appear, must be on the navmesh.
		const double NearDistance = Lane.HalfLength * 0.5;
		const FVector Near(Lane.Centre - Lane.Forward * NearDistance, GroundZ);
		return HasNavigableApron(World, FTransform::Identity, Near);
	}

	// Why sites were turned down while one refinery search ran: logged when it finds none. Game thread only.
	struct FSkirmishRefinerySiteRejections
	{
		TMap<FString, int32> Counts;
		// Where each rejected site stood: printed once per match so a picture of the base can show them.
		FString Sites;
		bool bRecording = false;
		bool bCountsOnly = false;
		bool bSitesPrinted = false;

		void Add(const TCHAR* Reason, const FVector& Where)
		{
			if (not bRecording)
			{
				return;
			}
			++Counts.FindOrAdd(Reason);
			if (not bSitesPrinted && not bCountsOnly)
			{
				Sites += FString::Printf(TEXT("%.0f,%.0f,%s;"), Where.X, Where.Y, Reason);
			}
		}

		FString ToString() const
		{
			FString Text;
			for (const TPair<FString, int32>& Count : Counts)
			{
				Text += FString::Printf(TEXT("%s=%d "), *Count.Key, Count.Value);
			}
			return Text.IsEmpty() ? TEXT("none") : Text;
		}
	};

	FSkirmishRefinerySiteRejections GSkirmishRefinerySiteRejections;

	void LogRefineryNoSite(const ASkirmishEnemyController& Controller, const FConstructionSurvey& Survey,
		const TArray<FVector>& Anchors)
	{
		FString AnchorText;
		for (const FVector& Anchor : Anchors)
		{
			AnchorText += FString::Printf(TEXT("(%.0f,%.0f d=%.0fm) "), Anchor.X, Anchor.Y,
			                              FVector::Dist2D(Anchor, Survey.Home) / 100.);
		}
		UE_LOG(LogSkirmishConstruction, Log,
		       TEXT("SKIRMISH_REFINERY_NO_SITE player=%d fields=%d anchors=%d outposts=%d refineries=%d anchor_list=%s rejections=%s"),
		       Controller.GetControlledPlayer(), Survey.HarvestFields.Num(), Anchors.Num(), Survey.Outposts.Num(),
		       Survey.Refineries.Num(), *AnchorText, *GSkirmishRefinerySiteRejections.ToString());
		if (not GSkirmishRefinerySiteRejections.bSitesPrinted)
		{
			GSkirmishRefinerySiteRejections.bSitesPrinted = true;
			FString Footprints;
			for (const SkirmishSiteChecks::FExitLane& Own : Survey.OwnFootprints)
			{
				Footprints += FString::Printf(TEXT("%.0f,%.0f,%.0f,%.0f,%.0f;"), Own.Centre.X, Own.Centre.Y,
				                              FMath::RadiansToDegrees(FMath::Atan2(Own.Forward.Y, Own.Forward.X)), Own.HalfLength, Own.HalfWidth);
			}
			FString Fields;
			for (const FHarvestField& Field : Survey.HarvestFields)
			{
				Fields += FString::Printf(TEXT("%.0f,%.0f;"), Field.Location.X, Field.Location.Y);
			}
			UE_LOG(LogSkirmishConstruction, Log, TEXT("SKIRMISH_REFINERY_SITES home=%.0f,%.0f sites=%s"), Survey.Home.X,
			       Survey.Home.Y, *GSkirmishRefinerySiteRejections.Sites);
			UE_LOG(LogSkirmishConstruction, Log, TEXT("SKIRMISH_REFINERY_FOOTPRINTS own=%s fields=%s"), *Footprints, *Fields);
		}
	}

	const TCHAR* GetEarlySiteRejection(UWorld& World, const FConstructionSurvey& Survey, const FRecipe& Recipe,
		const FVector& XY, FHitResult& OutGround)
	{
		if (HasPointWithin(Survey.HostileStructures, XY, MinimumEnemySeparation))
		{
			return TEXT("hostile_structure");
		}
		if (HasPointWithin(Survey.LostStructureSpots, XY, LostSpotClearance))
		{
			return TEXT("lost_spot");
		}
		if (HasPointWithin(Survey.RevealedThreats, XY, RevealedThreatClearance))
		{
			return TEXT("revealed_threat");
		}
		if (HasPointWithin(Survey.HostileStarts, XY, HostileStartSeparation))
		{
			return TEXT("hostile_start");
		}
		if (Recipe.bFacesThreat && HasPointWithin(Survey.Defenses, XY, DefenseSpacing))
		{
			return TEXT("defense_spacing");
		}
		return TraceGround(World, XY, OutGround) ? nullptr : TEXT("no_ground");
	}

	// AllowSite checks the actor pivot. A different yaw at the same footprint can bring that pivot home.
	TOptional<FTransform> AcceptConstructionPose(const FConstructionSurvey& Survey, const FTransform& ActorSite)
	{
		if (Survey.QuietHome.IsSet() && not Survey.QuietHome->IsInsideOrOn(ActorSite.GetLocation()))
		{
			GSkirmishRefinerySiteRejections.Add(TEXT("outside_home"), ActorSite.GetLocation());
			return TOptional<FTransform>();
		}
		return ActorSite;
	}

	/**
	 * The checks of one site at one facing. Ground is the trace at the footprint centre; returns the actor's transform
	 * (its offset footprint centred on the ground point), or nothing when the site is rejected.
	 */
	TOptional<FTransform> TryPlacementYaw(UWorld& World, const FConstructionSurvey& Survey, const FRecipe& Recipe,
		const FHitResult& Ground, const float Yaw, const TOptional<SkirmishSiteChecks::FTrainingExitPose>& ExitPose,
		const USkirmishDefenseLineComponent* DefenseLines, const AActor* Partner = nullptr)
	{
		const FVector Offset(Recipe.FootprintOffset, 0.);
		// Site is the footprint centre; the actor goes where its offset footprint lands on it.
		const FTransform Site(FRotator(0.f, Yaw, 0.f), Ground.Location);
		FTransform ActorSite = Site;
		ActorSite.SetLocation(Site.TransformPosition(-Offset));
		// A bunker or building set down an approach would stand on the road the base's own units drive out on. Pits
		// flank the roads on purpose (their lines leave the road open). A building planned before the roads (the
		// core the roads are routed around) is never tested; one planned later (the crane on SK_Leitungsbruch) is.
		const bool bPit = Recipe.bFacesThreat && not IsBunker(Recipe.Type);
		const bool bOnApproachRoad = not bPit && IsValid(DefenseLines)
			&& DefenseLines->GetIsOnApproachRoad(Site, Recipe.HalfExtent);
		constexpr double OwnFootprintMargin = 100.;
		const bool bOnOwnBuilding = Survey.OwnFootprints.ContainsByPredicate([&](const SkirmishSiteChecks::FExitLane& Own)
		{
			return SkirmishSiteChecks::DoesFootprintCoverLane(Site, Recipe.HalfExtent, Own, OwnFootprintMargin);
		});
		// Harvesters drive straight from refinery to deposit: nothing is built across those lanes, and a new
		// refinery needs its own lanes clear of what already stands.
		constexpr double HarvestLaneMargin = 250.;
		const SkirmishSiteChecks::FExitLane SiteBox = MakeFootprintBox(Site, Recipe.HalfExtent);
		bool bBlocksHarvest = Survey.HarvestLanes.ContainsByPredicate([&](const TPair<FVector2D, FVector2D>& Lane)
		{
			return DoesSegmentCrossBox(Lane.Key, Lane.Value, SiteBox, HarvestLaneMargin);
		});
		if (not bBlocksHarvest && Recipe.Type == EBxp::BTX_RusIndustrialRefinery)
		{
			const FVector2D Dock(ActorSite.GetLocation());
			for (const FHarvestField& Field : Survey.HarvestFields)
			{
				if (FVector2D::DistSquared(Dock, FVector2D(Field.Location)) < FMath::Square(ResourceServiceRadius)
					&& Survey.OwnFootprints.ContainsByPredicate([&](const SkirmishSiteChecks::FExitLane& Own)
					{
						return DoesSegmentCrossBox(Dock, FVector2D(Field.Location), Own, HarvestLaneMargin);
					}))
				{
					bBlocksHarvest = true;
					break;
				}
			}
		}
		// A building on the wall ring's line would be walled in or block a piece; one just outside it moves the
		// side out when the ring next grows.
		constexpr double WallLineMargin = 400.;
		const bool bOnWallLine = IsValid(Survey.Walls) && Survey.Walls->GetIsNearWallLine(Site, Recipe.HalfExtent, WallLineMargin);
		const bool bOnRails = IsValid(Survey.Rails) && Survey.Rails->GetIsSiteReserved(Site, Recipe.HalfExtent);
		// The defense lines' trenches, planned lines and pit slots are kept free for them.
		const TCHAR* const Rejection = bOnOwnBuilding ? TEXT("own_building")
			: bOnWallLine ? TEXT("wall_line")
			: bOnRails ? TEXT("rail_base")
			: bBlocksHarvest ? TEXT("harvest_lane")
			: BlocksExits(Survey, Site, Recipe.HalfExtent) ? TEXT("blocks_exit")
			: bOnApproachRoad ? TEXT("approach_road")
			: CoversHarvestField(Survey, Site, Recipe.HalfExtent) ? TEXT("covers_field")
			: IsValid(DefenseLines) && DefenseLines->GetIsSiteReserved(Site, Recipe.HalfExtent) ? TEXT("line_reserved")
			: not SkirmishSiteChecks::IsSiteClear(World, Site, Recipe.HalfExtent, {Ground.GetActor(), Partner}) ? TEXT("not_clear")
			: not CanSeatBuilding(World, Site, Recipe.HalfExtent) ? TEXT("cannot_seat")
			: nullptr;
		if (Rejection != nullptr)
		{
			GSkirmishRefinerySiteRejections.Add(Rejection, Site.GetLocation());
			return {};
		}
		if (ExitPose.IsSet())
		{
			const SkirmishSiteChecks::FExitLane Lane = SkirmishSiteChecks::MakeExitLane(
				ExitPose->Transform * ActorSite, ExitPose->bVehicle);
			if (not IsOwnExitLaneOpen(World, Survey, Lane, Ground, DefenseLines))
			{
				GSkirmishRefinerySiteRejections.Add(TEXT("exit_lane"), Site.GetLocation());
				return {};
			}
			return AcceptConstructionPose(Survey, ActorSite);
		}
		constexpr double ApronDepth = 400.;
		if (not HasNavigableApron(World, Site, FVector(0., Recipe.HalfExtent.Y + ApronDepth, 0.)))
		{
			GSkirmishRefinerySiteRejections.Add(TEXT("no_apron"), Site.GetLocation());
			return {};
		}
		return AcceptConstructionPose(Survey, ActorSite);
	}

	/**
	 * A site for a barracks right beside an existing one (First, its actor transform), turned the same way with the
	 * plateaus side by side: the two read as one planned row. Either side of First; nothing when both are taken.
	 * Partner is First's actor once it stands (null while the first is still being placed): the clearance probe, which
	 * keeps 2.6 m round every site, ignores it; the footprint check keeps the pair its 1 m apart.
	 */
	TOptional<FTransform> FindTwinBarracksSite(UWorld& World, const FConstructionSurvey& Survey, const FRecipe& Recipe,
		const FTransform& First, const AActor* Partner, const USkirmishDefenseLineComponent* DefenseLines)
	{
		const TOptional<SkirmishSiteChecks::FTrainingExitPose> ExitPose = GetRecipeExitPose(Recipe);
		const FVector Side = First.GetRotation().GetRightVector();
		const float Yaw = First.Rotator().Yaw;
		for (const double Direction : {1.0, -1.0})
		{
			const FTransform TwinActor(First.GetRotation(), First.GetLocation() + Side * (Direction * TwinBarracksSpacing));
			const FVector FootprintCentre = TwinActor.TransformPosition(FVector(Recipe.FootprintOffset, 0.));
			FHitResult Ground;
			if (const TCHAR* const EarlyRejection = GetEarlySiteRejection(World, Survey, Recipe, FootprintCentre, Ground))
			{
				GSkirmishRefinerySiteRejections.Add(EarlyRejection, FootprintCentre);
				continue;
			}
			const TOptional<FTransform> Site = TryPlacementYaw(World, Survey, Recipe, Ground, Yaw, ExitPose, DefenseLines,
			                                                   Partner);
			if (Site.IsSet())
			{
				return Site;
			}
		}
		return {};
	}

	TOptional<FTransform> TryPlacementSite(UWorld& World, const FConstructionSurvey& Survey,
		const FRecipe& Recipe, const FVector& XY, const TOptional<FVector>& Target,
		const USkirmishDefenseLineComponent* DefenseLines)
	{
		FHitResult Ground;
		if (const TCHAR* const EarlyRejection = GetEarlySiteRejection(World, Survey, Recipe, XY, Ground))
		{
			GSkirmishRefinerySiteRejections.Add(EarlyRejection, XY);
			return {};
		}
		const TOptional<SkirmishSiteChecks::FTrainingExitPose> ExitPose = GetRecipeExitPose(Recipe);
		// A training building turns its exit to open ground: away from the anchor first, then along the ring, and
		// only then toward the anchor. Anything else keeps its fixed facing (threat, or dock toward the anchor).
		TArray<float, TInlineAllocator<4>> Yaws;
		if (ExitPose.IsSet() && Target.IsSet() && FVector::DistSquared2D(XY, Target.GetValue()) > KINDA_SMALL_NUMBER)
		{
			const float ExitLocalYaw = ExitPose->Transform.Rotator().Yaw;
			// Square to the base grid, the exit as near outward as the grid allows.
			const float Outward = SnapToBaseGrid((XY - Target.GetValue()).Rotation().Yaw - ExitLocalYaw);
			Yaws = {Outward, Outward + 90.f, Outward - 90.f, Outward + 180.f};
		}
		else if (not Recipe.bFacesThreat && Recipe.Type != EBxp::BTX_RusIndustrialRefinery)
		{
			// Square to the base grid; the other three grid turns when the first does not fit.
			const float Facing = SnapToBaseGrid(FacingYaw(XY, Target, false));
			Yaws = {Facing, Facing + 90.f, Facing - 90.f, Facing + 180.f};
		}
		else
		{
			Yaws = {FacingYaw(XY, Target, Recipe.bFacesThreat)};
		}
		for (const float Yaw : Yaws)
		{
			const TOptional<FTransform> ActorSite = TryPlacementYaw(World, Survey, Recipe, Ground, Yaw, ExitPose, DefenseLines);
			// The first barracks takes a site only with room for its twin beside it (see FindPlacement).
			if (ActorSite.IsSet() && (not Survey.bNeedsTwinRoom
				|| FindTwinBarracksSite(World, Survey, Recipe, ActorSite.GetValue(), nullptr, DefenseLines).IsSet()))
			{
				return ActorSite;
			}
		}
		return {};
	}

	constexpr int32 RepairPostSlot = 0;

	ANomadicVehicle* FindRepairHeadquarters(UWorld& World, const int32 Player)
	{
		for (TActorIterator<ANomadicVehicle> Truck(&World); Truck; ++Truck)
		{
			if (not Truck->IsUnitAlive() || not Truck->IsBuildingAbleToExpand()
				|| FRTSPlayers::GetOwningPlayerOfActor(*Truck) != Player)
			{
				continue;
			}
			const URTSComponent* Identity = Truck->FindComponentByClass<URTSComponent>();
			if (IsValid(Identity) && Identity->GetSubtypeAsNomadicSubtype() == ENomadicSubtype::Nomadic_RusHq
				&& Truck->GetBuildingExpansionItemAtIndex(RepairPostSlot)
				&& not Truck->GetBuildingExpansionAtIndex(RepairPostSlot)
				&& not Truck->HasBxpItemOfType(EBxp::BTX_RusRepairPost))
			{
				return *Truck;
			}
		}
		return nullptr;
	}

	TOptional<FTransform> FindRepairPostSite(UWorld& World, const FConstructionSurvey& Survey,
		const FRecipe& Recipe, const ANomadicVehicle& HQ, const USkirmishDefenseLineComponent* Lines)
	{
		const FVector Centre = HQ.GetBxpOwnerLocation();
		constexpr float MinDistance = 1500.f;
		constexpr float RingStep = 300.f;
		constexpr int32 Directions = 24;
		constexpr float AngleStep = 360.f / Directions;
		for (float Radius = MinDistance; Radius <= HQ.GetBxpExpansionRange(); Radius += RingStep)
		{
			for (int32 Index = 0; Index < Directions; ++Index)
			{
				const FVector Site = Centre + FRotator(0.f, HQ.GetActorRotation().Yaw + AngleStep * Index, 0.f).Vector() * Radius;
				const auto Placement = TryPlacementSite(World, Survey, Recipe, Site, Centre, Lines);
				if (Placement.IsSet())
				{
					return Placement;
				}
			}
		}
		return {};
	}

	bool AttachRepairPost(UWorld& World, const int32 Player, ABuildingExpansion& Post)
	{
		ANomadicVehicle* HQ = FindRepairHeadquarters(World, Player);
		if (not IsValid(HQ) || FVector::Dist2D(HQ->GetBxpOwnerLocation(), Post.GetActorLocation()) > HQ->GetBxpExpansionRange())
		{
			return false;
		}
		const auto Options = HQ->GetUnlockedBuildingExpansionTypes();
		const FBxpOptionData* Option = Options.FindByPredicate([](const FBxpOptionData& Entry)
		{
			return Entry.ExpansionType == EBxp::BTX_RusRepairPost;
		});
		if (not Option)
		{
			return false;
		}
		HQ->OnBuildingExpansionCreated(&Post, RepairPostSlot, *Option, false, TScriptInterface<IBuildingExpansionOwner>(HQ));
		return HQ->GetBuildingExpansionAtIndex(RepairPostSlot) == &Post;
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
			return FVector::Dist2D(Position, Survey.Home) < MinExpansionDistance + HomeRefineryReachMargin;
		}
		return Survey.Outposts.ContainsByPredicate([&](const FVector& Outpost)
		{
			return FVector::Dist2D(Field, Outpost) < OutpostBuildRadius && FVector::Dist2D(Position, Outpost) < OutpostBuildRadius;
		});
	}

	TOptional<FTransform> SearchAroundAnchor(UWorld& World, const FConstructionSurvey& Survey, const FRecipe& Recipe,
		const FVector& Anchor, const TOptional<FVector>& Target, const USkirmishDefenseLineComponent* DefenseLines,
		const TArray<FVector>* GuardRoute = nullptr, const TCHAR** OutSource = nullptr,
		const TOptional<float>& PreferredYaw = TOptional<float>())
	{
		const auto SetSource = [OutSource](const TCHAR* Source)
		{
			if (OutSource != nullptr)
			{
				*OutSource = Source;
			}
		};
		const bool bDefense = Recipe.bFacesThreat;
		const float StartRadius = bDefense ? 3300.f : 1800.f;
		const bool bRefinery = Recipe.Type == EBxp::BTX_RusIndustrialRefinery;
		const float MaxRadius = bDefense ? DefenseCoverage : (bRefinery ? RefinerySearchRadius : HomeSearchRadius);
		constexpr float RadiusStep = 1150.f;
		constexpr int32 DefaultSitesPerRing = 12;
		const int32 SitesPerRing = bRefinery ? RefinerySitesPerRing : DefaultSitesPerRing;
		const float SiteAngle = 360.f / SitesPerRing;
		const bool bAimed = bDefense && Target.IsSet();
		// Production shares a yard away from the resource traffic. Everything else of the core (research, air field,
		// crane, depots) starts on the side away from the attack routes, so an attack meets the defenses and the
		// production first. A refinery goes by its field.
		const bool bProduction = Recipe.Type == EBxp::BTX_RusBarracks || Recipe.Type == EBxp::BTX_RusFactory;
		// A caller that knows which side its building belongs on (an anti-air position, toward the air attacks) names
		// it; that side is then searched like a sheltered one.
		const TOptional<float> ShelterYaw = PreferredYaw.IsSet() ? PreferredYaw
			: (bDefense || bProduction || Recipe.Type == EBxp::BTX_RusIndustrialRefinery
				? TOptional<float>() : GetShelterYaw(Anchor, DefenseLines));
		const float StartAngle = bAimed ? (Target.GetValue() - Anchor).Rotation().Yaw
			: (ShelterYaw.IsSet() ? ShelterYaw.GetValue() : GetYardDirection(Survey, Anchor, Recipe.Type));
		// A defense stands nearer the perimeter it guards than any other: one placed for home but beside an outpost
		// faces home's routes across that outpost.
		const TArray<FVector> OtherAnchors = bDefense ? GetDefenseAnchors(Survey, Survey.Home).FilterByPredicate(
			[&Anchor](const FVector& Other) { return FVector::DistSquared2D(Other, Anchor) > FMath::Square(100.f); }) : TArray<FVector>();
		const auto IsNearerOtherAnchor = [&OtherAnchors, &Anchor](const FVector& XY)
		{
			const double Own = FVector::DistSquared2D(XY, Anchor);
			return OtherAnchors.ContainsByPredicate([&](const FVector& Other) { return FVector::DistSquared2D(XY, Other) < Own; });
		};
		// A defense guarding an attack route first takes a site beside that route, within reach of its road.
		if (bAimed && GuardRoute != nullptr && GuardRoute->Num() >= 2)
		{
			// Beside the road the band is narrow: guards may also stand further out along it than the all-round ring,
			// as pickets the attack passes before it reaches the base.
			constexpr int32 RouteSitesPerRing = 36;
			TArray<TPair<double, FVector>> Candidates;
			for (float Radius = StartRadius; Radius <= FMath::Max(MaxRadius, RouteGuardMaxRadius); Radius += RadiusStep * 0.5f)
			{
				for (int32 Index = 0; Index < RouteSitesPerRing; ++Index)
				{
					const FVector XY = Anchor + FRotator(0.f, 360.f / RouteSitesPerRing * Index, 0.f).Vector() * Radius;
					const double Distance = DistanceToRouteStretch(XY, *GuardRoute, Anchor);
					const float Reach = Recipe.Type == EBxp::BTX_Rus120MortarPit ? MortarRouteGuardReach : RouteGuardReach;
					if (Distance <= Reach && not IsNearerOtherAnchor(XY))
					{
						// Outer sites first: the attack should meet the guard before it reaches the core.
						Candidates.Add({FMath::Abs(Distance - RouteGuardPreferredOffset) - Radius * 0.3, XY});
					}
				}
			}
			Candidates.Sort([](const TPair<double, FVector>& First, const TPair<double, FVector>& Second) { return First.Key < Second.Key; });
			for (const TPair<double, FVector>& Candidate : Candidates)
			{
				// Faced up the road: the ring entry point can lie beside or behind an outer site.
				const TOptional<FVector> Aim = GetRouteGuardFacing(Candidate.Value, Anchor, *GuardRoute);
				const TOptional<FTransform> Site = TryPlacementSite(World, Survey, Recipe, Candidate.Value, Aim, DefenseLines);
				if (Site.IsSet())
				{
					SetSource(TEXT("route"));
					return Site;
				}
			}
			UE_LOG(LogSkirmishConstruction, Verbose, TEXT("SKIRMISH_ROUTE_GUARD_NO_SITE type=%d anchor=%s candidates=%d"),
			       static_cast<int32>(Recipe.Type), *Anchor.ToCompactString(), Candidates.Num());
		}
		// An aimed defense stands on the side of the base it faces first. Only when that arc is full does it go
		// elsewhere on the ring, and then it faces out: aimed across the base, it would fire over its own buildings.
		constexpr float FrontArcDegrees = 100.f;
		// A sheltered building likewise tries its whole side (every radius) before the side facing the routes: swept ring
		// by ring, a crowded inner ring sent the research center on SK_Leitungsbruch round to the attack side.
		const bool bPrefersArc = bAimed || ShelterYaw.IsSet();
		TOptional<FTransform> RefineryFallbackSite;
		for (const bool bFrontPass : {true, false})
		{
			if (not bFrontPass && not bPrefersArc)
			{
				break;
			}
			for (float Radius = StartRadius; Radius <= MaxRadius; Radius += RadiusStep)
			{
				for (int32 Index = 0; Index < SitesPerRing; ++Index)
				{
					// Out from the preferred angle both ways (0, +1, -1, +2, ...): the sites nearest it are tried first.
					// Only for a preferred angle that means something (aimed or sheltered); production and refineries keep the
					// one-way sweep their yards and docks were tuned with.
					const bool bBothWays = SkirmishSiteChecks::GetIsRoutePlanningEnabled() && (bAimed || ShelterYaw.IsSet());
					const int32 Step = bBothWays ? (Index + 1) / 2 * (Index % 2 == 1 ? 1 : -1) : Index;
					const float RingOffset = FMath::RoundToInt((Radius - StartRadius) / RadiusStep) % 2 * SiteAngle * 0.5f;
					const float Angle = StartAngle + RingOffset + SiteAngle * Step;
					const bool bInFront = FMath::Abs(FRotator::NormalizeAxis(Angle - StartAngle)) <= FrontArcDegrees;
					if (bPrefersArc && bInFront != bFrontPass)
					{
						continue;
					}
					const FVector XY = Anchor + FRotator(0.f, Angle, 0.f).Vector() * Radius;
					if ((Recipe.Type == EBxp::BTX_RusIndustrialRefinery && not CanBuildRefineryAt(Survey, Anchor, XY))
						|| (bDefense && IsNearerOtherAnchor(XY)))
					{
						GSkirmishRefinerySiteRejections.Add(TEXT("outside_refinery_reach"), XY);
						continue;
					}
					TOptional<FVector> FacingTarget = bDefense && (not Target.IsSet() || not bInFront)
						? TOptional<FVector>(XY + (XY - Anchor)) : Target;
					if (bDefense && bInFront && GuardRoute != nullptr && GuardRoute->Num() >= 2)
					{
						// Off the road band, still faced along the attack: the ring entry can lie beside or behind the site.
						FacingTarget = GetRouteGuardFacing(XY, Anchor, *GuardRoute);
					}
					const TOptional<FTransform> Site = TryPlacementSite(World, Survey, Recipe, XY, FacingTarget, DefenseLines);
					// XY is the footprint centre; the refinery itself stands up to its footprint offset (~16 m) further
					// out. A site with the refinery itself inside the outpost's radius comes first (one on the plateau's
					// far side stood 60.5 m from its outpost); the first other site is kept in case there is none.
					if (Site.IsSet() && Recipe.Type == EBxp::BTX_RusIndustrialRefinery
						&& not CanBuildRefineryAt(Survey, Anchor, Site->GetLocation()))
					{
						if (not RefineryFallbackSite.IsSet())
						{
							RefineryFallbackSite = Site;
						}
						continue;
					}
					if (Site.IsSet())
					{
						SetSource(bFrontPass && bAimed ? TEXT("front") : TEXT("ring"));
						return Site;
					}
				}
			}
		}
		if (RefineryFallbackSite.IsSet())
		{
			SetSource(TEXT("ring_far"));
		}
		return RefineryFallbackSite;
	}

	/**
	 * Barracks come in pairs, side by side and turned the same way. The second goes beside the first; the first takes
	 * a site with room for its twin. Nothing when no such site is found: the caller then searches as for any building.
	 */
	TOptional<FTransform> FindPairedBarracksSite(UWorld& World, const FConstructionSurvey& Survey, const FRecipe& Recipe,
		const USkirmishDefenseLineComponent* DefenseLines, const TCHAR*& OutSource, FString& OutTwinRejections)
	{
		// Why each twin site was turned down, for the log: the refinery's rejection recorder, borrowed.
		GSkirmishRefinerySiteRejections.Counts.Reset();
		GSkirmishRefinerySiteRejections.bRecording = true;
		TOptional<FTransform> Twin;
		for (const ABuildingExpansion* Standing : Survey.Barracks)
		{
			Twin = FindTwinBarracksSite(World, Survey, Recipe, Standing->GetActorTransform(), Standing, DefenseLines);
			if (Twin.IsSet())
			{
				break;
			}
		}
		GSkirmishRefinerySiteRejections.bRecording = false;
		OutTwinRejections = GSkirmishRefinerySiteRejections.ToString();
		GSkirmishRefinerySiteRejections.Counts.Reset();
		GSkirmishRefinerySiteRejections.Sites.Reset();
		if (Twin.IsSet())
		{
			OutSource = TEXT("twin");
			return Twin;
		}
		if (not Survey.Barracks.IsEmpty())
		{
			return {};
		}
		FConstructionSurvey PairSurvey = Survey;
		PairSurvey.bNeedsTwinRoom = true;
		return SearchAroundAnchor(World, PairSurvey, Recipe, Survey.Home, TOptional<FVector>(Survey.Home), DefenseLines,
		                          nullptr, &OutSource);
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
		// The slots nearest an attack route first: a pit by the road fires on the attack, one at a line's far end may not.
		if (SkirmishSiteChecks::GetIsRoutePlanningEnabled())
		{
			const auto RoadDistance = [&DefenseLines](const FSkirmishDefenseSlotSite& Slot)
			{
				const FVector Location = Slot.Site.GetLocation();
				double Best = TNumericLimits<double>::Max();
				for (const FSkirmishRouteEntry& Entry : DefenseLines.GetRouteEntries(Location, RouteEntryRadius))
				{
					Best = FMath::Min(Best, DistanceToRouteStretch(Location, Entry.Points, Location));
				}
				return Best;
			};
			Slots.StableSort([&RoadDistance](const FSkirmishDefenseSlotSite& First, const FSkirmishDefenseSlotSite& Second)
			{
				return RoadDistance(First) < RoadDistance(Second);
			});
		}
		for (const FSkirmishDefenseSlotSite& Slot : Slots)
		{
			FHitResult Ground;
			const FVector SlotLocation = Slot.Site.GetLocation();
			if (HasPointWithin(Survey.HostileStructures, SlotLocation, MinimumEnemySeparation)
				|| HasPointWithin(Survey.LostStructureSpots, SlotLocation, LostSpotClearance)
				|| HasPointWithin(Survey.RevealedThreats, SlotLocation, RevealedThreatClearance)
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
			// A line planned before a training building stood can run across its exit lane.
			const SkirmishSiteChecks::FExitLane SiteBox = MakeFootprintBox(Site, Recipe.HalfExtent);
			const bool bBlocksExit = BlocksExits(Survey, Site, Recipe.HalfExtent)
				|| (IsValid(Survey.Rails) && Survey.Rails->GetIsSiteReserved(Site, Recipe.HalfExtent))
				|| Survey.HarvestLanes.ContainsByPredicate([&SiteBox](const TPair<FVector2D, FVector2D>& Lane)
				{
					constexpr double HarvestLaneMargin = 250.;
					return DoesSegmentCrossBox(Lane.Key, Lane.Value, SiteBox, HarvestLaneMargin);
				});
			if (bCoversField || not bIsClear || not bCanSeat || bBlocksExit)
			{
				UE_LOG(LogSkirmishConstruction, Verbose,
				       TEXT("SKIRMISH_DEFENSE_SLOT_REFUSED type=%d slot=%d,%d site=%s covers_field=%d clear=%d can_seat=%d blocks_exit=%d"),
				       static_cast<int32>(Recipe.Type), Slot.SlotId.X, Slot.SlotId.Y, *Site.GetLocation().ToCompactString(),
				       bCoversField, bIsClear, bCanSeat, bBlocksExit);
				continue;
			}
			OutSlotId = Slot.SlotId;
			return Site;
		}
		return {};
	}

	/** @return The least built pit type that fits a free defense line slot now; invalid when none does. */
	EBxp ChooseLineSlotDefense(UWorld& World, const FConstructionSurvey& Survey,
	                           const TMap<EBxp, float>& NextPlacementAttempt, const float Now,
	                           const USkirmishDefenseLineComponent* DefenseLines)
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
		return BestType;
	}

	/**
	 * @brief Picks the next defense so that a dug defense line does not stay without a pit.
	 * A base that only ever replaced its least built pit type could rebuild a type that does not fit the free
	 * slot, time after time, while the line stayed empty.
	 * @param bWithBunkers The crane queue's choice: with no line slot waiting, a bunker comes before more ring pits
	 * while the base has room for one (ChooseCraneBunker).
	 * @return The least built defense type that fits a free line slot now; when no line waits for a pit,
	 * a bunker (crane queue only) or the least built pit type of all. Invalid while the slot of a pit that just died
	 * is not clear yet: the replacement waits for it.
	 */
	EBxp ChooseNextDefense(UWorld& World, const FConstructionSurvey& Survey, const TMap<EBxp, float>& NextPlacementAttempt,
	                       const float Now, const USkirmishDefenseLineComponent* DefenseLines, const bool bWithBunkers = false)
	{
		const EBxp LineDefense = ChooseLineSlotDefense(World, Survey, NextPlacementAttempt, Now, DefenseLines);
		if (LineDefense != EBxp::BXT_Invalid)
		{
			return LineDefense;
		}
		if (IsValid(DefenseLines) && DefenseLines->GetIsAnySlotComingFree())
		{
			return EBxp::BXT_Invalid;
		}
		if (bWithBunkers)
		{
			const EBxp Bunker = ChooseCraneBunker(Survey, Survey.Home, NextPlacementAttempt, Now);
			if (Bunker != EBxp::BXT_Invalid)
			{
				return Bunker;
			}
		}
		return ChooseLeastBuiltDefense(Survey, NextPlacementAttempt, Now);
	}

	/**
	 * @brief Finds the site of an anti-air position the perception component asked for.
	 * The first stands on the side of the base the air attacks fell on; each further one a third of a turn on, so the
	 * positions cover the base all round instead of standing in one cluster.
	 * @param HotSpot Where the recent air attacks fell; unset when none is remembered.
	 * @param StandingPositions Anti-air positions the AI already has, under construction included.
	 * @return The site, around the base or outpost nearest the attacks, else around home; unset when nothing fits.
	 */
	TOptional<FTransform> FindAntiAirSite(UWorld& World, const FConstructionSurvey& Survey, const FRecipe& Recipe,
		const TOptional<FVector>& HotSpot, const int32 StandingPositions, const USkirmishDefenseLineComponent* DefenseLines)
	{
		FVector Anchor = Survey.Home;
		for (const FVector& Outpost : Survey.Outposts)
		{
			if (HotSpot.IsSet() && FVector::DistSquared2D(Outpost, HotSpot.GetValue()) < FVector::DistSquared2D(Anchor, HotSpot.GetValue()))
			{
				Anchor = Outpost;
			}
		}
		// Attacks that fell on the anchor itself point nowhere: the sheltered side is as good as any then.
		constexpr double MinimumDirectionDistance = 800.;
		constexpr float SpreadDegrees = 120.f;
		const bool bHasDirection = HotSpot.IsSet()
			&& FVector::DistSquared2D(Anchor, HotSpot.GetValue()) > FMath::Square(MinimumDirectionDistance);
		const float FirstYaw = bHasDirection ? static_cast<float>((HotSpot.GetValue() - Anchor).Rotation().Yaw)
			: GetShelterYaw(Anchor, DefenseLines).Get(DefaultYaw);
		const TOptional<float> PreferredYaw(FirstYaw + SpreadDegrees * static_cast<float>(StandingPositions));
		const TOptional<FTransform> Site = SearchAroundAnchor(World, Survey, Recipe, Anchor, TOptional<FVector>(Anchor),
		                                                      DefenseLines, nullptr, nullptr, PreferredYaw);
		if (Site.IsSet() || Anchor.Equals(Survey.Home))
		{
			return Site;
		}
		return SearchAroundAnchor(World, Survey, Recipe, Survey.Home, TOptional<FVector>(Survey.Home), DefenseLines,
		                          nullptr, nullptr, PreferredYaw);
	}

	/** @return The planned defense lines, for the rail base to stay clear of. */
	TArray<FShieldRailObstacle> GetAreasOfDefenseLines(const USkirmishDefenseLineComponent* DefenseLines)
	{
		constexpr double HalfWidth = 350.;
		TArray<FShieldRailObstacle> Areas;
		if (not IsValid(DefenseLines))
		{
			return Areas;
		}
		for (const FSkirmishDefenseSite& Site : DefenseLines->GetSites())
		{
			for (const FSkirmishDefenseLine& Line : Site.Lines)
			{
				for (int32 Index = 1; Index < Line.Path.Num(); ++Index)
				{
					const FVector2D From = Line.Path[Index - 1];
					const FVector2D Along = Line.Path[Index] - From;
					const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Along.Y, Along.X));
					Areas.Add(FShieldRailObstacle::MakeBox(From + Along * 0.5, Yaw,
					                                       FVector2D(Along.Size() * 0.5 + HalfWidth, HalfWidth)));
				}
			}
		}
		return Areas;
	}

	/** @return The deposits a refinery of a rail base may serve: near home, or near an outpost. */
	TArray<FVector2D> GetRailRefineryFields(const FConstructionSurvey& Survey)
	{
		TArray<FVector2D> Fields;
		for (const FVector& Field : MergeRefineryAnchors(RankRefineryFields(Survey, Survey.Home)))
		{
			if (FVector::Dist2D(Field, Survey.Home) < MinExpansionDistance
				|| HasPointWithin(Survey.Outposts, Field, OutpostBuildRadius))
			{
				Fields.Add(FVector2D(Field));
			}
		}
		return Fields;
	}

	/** @return Whether the rail base needs another think to find a place; until then there is no place without rails either. */
	bool GetIsRailSearchUnfinished(const ASkirmishEnemyController& Controller, const EBxp Type)
	{
		const USkirmishShieldRailComponent* Rails = USkirmishShieldRailComponent::FindActive(&Controller);
		return Rails && Rails->GetIsSearching(Type);
	}

	/**
	 * A place in the rail base of the Director of Shield (Rails). Every place it proposes passes the same checks as any
	 * other building. Unset for all other AIs, for defenses, and when nothing fits: then the usual search goes on.
	 */
	TOptional<FTransform> FindRailPlacement(UWorld& World, const ASkirmishEnemyController& Controller,
		const FConstructionSurvey& Survey, const FRecipe& Recipe)
	{
		USkirmishShieldRailComponent* Rails = USkirmishShieldRailComponent::FindActive(&Controller);
		const FShieldRailBuilding* Building = Rails ? Rails->FindBuilding(Recipe.Type) : nullptr;
		if (Building == nullptr)
		{
			return {};
		}
		const USkirmishDefenseLineComponent* DefenseLines = Controller.FindComponentByClass<USkirmishDefenseLineComponent>();
		const FRecipe RailRecipe = MakeRailRecipe(Recipe, *Building);
		const TOptional<SkirmishSiteChecks::FTrainingExitPose> ExitPose = GetRecipeExitPose(RailRecipe);
		// The rail base itself keeps its platforms and tracks apart.
		FConstructionSurvey RailSurvey = Survey;
		RailSurvey.Rails = nullptr;
		FSkirmishRailSiteRequest Request;
		Request.Type = Recipe.Type;
		Request.ReservedAreas = GetAreasOfDefenseLines(DefenseLines);
		if (Recipe.Type == EBxp::BTX_RusIndustrialRefinery)
		{
			Request.LargestFieldDistance = ResourceServiceRadius;
			Request.Fields = GetRailRefineryFields(Survey);
			if (Request.Fields.IsEmpty())
			{
				return {};
			}
		}
		return Rails->FindSite(Request, [&](const FTransform& ActorSite)
		{
			const FVector FootprintCentre = ActorSite.TransformPosition(FVector(RailRecipe.FootprintOffset, 0.));
			FHitResult Ground;
			return GetEarlySiteRejection(World, RailSurvey, RailRecipe, FootprintCentre, Ground) == nullptr
				&& TryPlacementYaw(World, RailSurvey, RailRecipe, Ground, ActorSite.Rotator().Yaw, ExitPose, DefenseLines).IsSet();
		});
	}

	ABuildingExpansion* SpawnConstructionBuilding(UWorld& World, UClass* BuildingClass, const FTransform& Site,
		const int32 Player)
	{
		return Cast<ABuildingExpansion>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			World, BuildingClass, Site, static_cast<uint8>(Player),
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn, [](AActor& Actor)
			{
				if (ABuildingExpansion* Expansion = Cast<ABuildingExpansion>(&Actor))
				{
					Expansion->PrepareForStandaloneConstruction();
				}
			}));
	}

	const TCHAR* BeginConstructionAtSite(UWorld& World, ABuildingExpansion& Building, const FTransform& Site,
		const EBxp Type, const int32 Player)
	{
		if (Building.GetBuildingExpansionType() != Type)
		{
			// The planner counts buildings by their type: a Blueprint that reports another one is rebuilt endlessly.
			UE_LOG(LogSkirmishConstruction, Warning, TEXT("SKIRMISH_CONSTRUCTION_TYPE_MISMATCH building=%s wanted=%d reports=%d"),
			       *GetNameSafe(&Building), static_cast<int32>(Type), static_cast<int32>(Building.GetBuildingExpansionType()));
		}
		if (Type == EBxp::BTX_RusRepairPost && not AttachRepairPost(World, Player, Building))
		{
			return TEXT("repair_attachment");
		}
		Building.StartFieldDefenseConstruction(Site.GetLocation(), Site.Rotator());
		if (Building.GetBuildingExpansionStatus() != EBuildingExpansionStatus::BXS_BeingBuild)
		{
			return TEXT("construction_status");
		}
		return nullptr;
	}

	void CommitConstructionSlot(FSkirmishConstructionSlot& Slot, ABuildingExpansion& Building, const FRecipe& Recipe,
		const float Now, const FIntPoint DefenseLineSlot, const AActor* Owner, const int32 Player)
	{
		Slot.Building = &Building;
		Slot.StartTime = Now;
		Slot.Duration = Recipe.Seconds;
		Slot.DefenseLineSlot = DefenseLineSlot;
		if (DefenseLineSlot.X != INDEX_NONE && IsValid(Owner))
		{
			if (USkirmishDefenseLineComponent* DefenseLines = Owner->FindComponentByClass<USkirmishDefenseLineComponent>())
			{
				DefenseLines->ClaimSlot(DefenseLineSlot, Building);
			}
			UE_LOG(LogSkirmishConstruction, Log, TEXT("SKIRMISH_DEFENSE_SLOT_START player=%d building=%s slot=%d,%d"),
			       Player, *GetNameSafe(&Building), DefenseLineSlot.X, DefenseLineSlot.Y);
		}
	}
}
#include "CoopConstructionAssets.inl"

#if RTS_WITH_MAP_TESTS
// Use the planner's site, class, owner slot and construction path on the empty unit-test map.
ABuildingExpansion* MapTest_BuildSovietRepairPost(UWorld& World, const int32 Player)
{
	ANomadicVehicle* HQ = FindRepairHeadquarters(World, Player);
	const FRecipe* Recipe = FindRecipe(EBxp::BTX_RusRepairPost);
	if (not IsValid(HQ) || not Recipe)
	{
		return nullptr;
	}
	FConstructionSurvey Survey;
	Survey.Home = HQ->GetBxpOwnerLocation();
	const auto Site = FindRepairPostSite(World, Survey, *Recipe, *HQ, nullptr);
	UClass* Type = LoadClass<ABuildingExpansion>(nullptr, *GetRecipeClassPath(*Recipe));
	if (not Site.IsSet() || not Type)
	{
		return nullptr;
	}
	ABuildingExpansion* Post = Cast<ABuildingExpansion>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		World, Type, Site.GetValue(), Player, ESpawnActorCollisionHandlingMethod::AlwaysSpawn, [](AActor& Actor)
		{
			CastChecked<ABuildingExpansion>(&Actor)->PrepareForStandaloneConstruction();
		}));
	if (not IsValid(Post) || not AttachRepairPost(World, Player, *Post))
	{
		return nullptr;
	}
	Post->StartFieldDefenseConstruction(Site->GetLocation(), Site->Rotator());
	Post->FinishFieldDefenseConstruction();
	return Post;
}
#endif

TArray<EBuildingExpansionType> SkirmishConstruction::MakeBuildOrder(
	const ESkirmishBuildFocus Focus, const ESkirmishPersonality Personality)
{
	const bool bDefendsEarly = Focus == ESkirmishBuildFocus::Turtle || Personality == ESkirmishPersonality::Defensive;
	const bool bHeavy = Focus == ESkirmishBuildFocus::HeavyTankRoller || Personality == ESkirmishPersonality::Steamroller;
	// Two barracks, one beside the other on their plateaus (FindPairedBarracksSite): the base opens with a tidy row.
	TArray<EBxp> Order = {EBxp::BTX_RusBarracks, EBxp::BTX_RusBarracks};
	if (bDefendsEarly)
	{
		Order.Add(EBxp::BTX_RusDShKPit);
	}
	Order.Add(EBxp::BTX_RusFactory);
	Order.Add(EBxp::BTX_RusIndustrialRefinery);
	// Fuel trucks from the map edge behind the base: a steady trickle of training points that runs by itself.
	Order.Add(EBxp::BTX_RusFuelDepot);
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
	// Reinforcements by air: every profile, once the research center stands.
	Order.Add(EBxp::BTX_RusAirDropField);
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
	if (not IsValid(Controller) || not IsValid(World) || not Controller->HasAuthority() || FRTSNetRole::GetIsConnectedClient(*this) || Controller->GetIsStrikeDivision())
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
		M_PassivePointRemainder += (Now - M_PreviousThinkTime) * M_BuildingPointsPerMinute
			* Economy->GetPassiveIncomeMultiplier() / SecondsPerMinute;
		const int32 EarnedPoints = FMath::FloorToInt(M_PassivePointRemainder);
		M_PassivePointRemainder -= EarnedPoints;
		Economy->AddBuildingPoints(EarnedPoints);
	}
	M_PreviousThinkTime = Now;
	if (not FCoopEnemyPolicy::AppliesTo(this) || FCoopEnemyPolicy::Active->War())
	{
		UpdateLostStructures(Now);
	}
	const int32 Player = Controller->GetControlledPlayer();
	UpdateConstructionSlot(M_BaseSlot, Now, Player);
	if (not FCoopEnemyPolicy::AppliesTo(this) || FCoopEnemyPolicy::Active->War())
	{
		UpdateExpansion(*Controller, *Economy, Now);
	}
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
	M_ReservedBuildingPoints = ReservedPoints;
	if (not M_CraneSlot.GetIsBusy())
	{
		TryStartCraneDefense(*Controller, *Economy, Now, ReservedPoints);
	}
}

bool USkirmishConstructionComponent::GetRecipeFootprint(const EBuildingExpansionType Type, FVector2D& OutHalfExtent,
                                                        FVector2D& OutOffset, bool& bOutFacesThreat)
{
	const FRecipe* Recipe = Type == OutpostRecipe.Type ? &OutpostRecipe : FindRecipe(Type);
	if (Recipe == nullptr)
	{
		return false;
	}
	OutHalfExtent = Recipe->HalfExtent;
	OutOffset = Recipe->FootprintOffset;
	bOutFacesThreat = Recipe->bFacesThreat;
	return true;
}

TArray<FVector> USkirmishConstructionComponent::GetLostStructureSpots() const
{
	TArray<FVector> Spots;
	for (const FLostStructureSpot& Spot : M_LostStructureSpots)
	{
		Spots.Add(Spot.Location);
	}
	return Spots;
}

bool USkirmishConstructionComponent::IsNearestAnchorHome(const ABuildingExpansion& Building, const int32 Player) const
{
	// Keyed on the nearest anchor, not a radius: home line pits stand up to ~81 m out, outposts from 85 m.
	const AActor* Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return true;
	}
	const FVector Location = Building.GetActorLocation();
	const double HomeDistanceSquared = FVector::DistSquared2D(Location, Owner->GetActorLocation());
	for (TActorIterator<ABuildingExpansion> Outpost(GetWorld()); Outpost; ++Outpost)
	{
		if (*Outpost != &Building && Outpost->GetBuildingExpansionType() == OutpostRecipe.Type
			&& IsOwnedBuilding(**Outpost, Player) && Outpost->IsUnitAlive()
			&& FVector::DistSquared2D(Location, Outpost->GetActorLocation()) < HomeDistanceSquared)
		{
			return false;
		}
	}
	// An outpost itself counts as away when it stands beyond the expansion distance.
	return Building.GetBuildingExpansionType() != OutpostRecipe.Type || HomeDistanceSquared < FMath::Square(MinExpansionDistance);
}

TArray<FVector> USkirmishConstructionComponent::GetRevealedThreats() const
{
	TArray<FVector> Threats;
	for (const FLostStructureSpot& Threat : M_RevealedThreats)
	{
		Threats.Add(Threat.Location);
	}
	return Threats;
}

void USkirmishConstructionComponent::UpdateLostStructures(const float Now)
{
	M_LostStructureSpots.RemoveAll([Now](const FLostStructureSpot& Spot) { return Spot.ClearUntil <= Now; });
	M_RevealedThreats.RemoveAll([Now](const FLostStructureSpot& Threat) { return Threat.ClearUntil <= Now; });
	const ASkirmishEnemyController* Controller = Cast<ASkirmishEnemyController>(GetOwner());
	const auto RevealAttackers = [this, Controller, Now](const FVector& Spot)
	{
		if (not IsValid(Controller))
		{
			return;
		}
		for (TActorIterator<ABuildingExpansion> Hostile(GetWorld()); Hostile; ++Hostile)
		{
			if (not Hostile->IsUnitAlive() || not FRTSPlayers::IsActorHostileToPlayer(*Hostile, Controller->GetControlledPlayer())
				|| FVector::DistSquared2D(Hostile->GetActorLocation(), Spot) > FMath::Square(RevealRadius))
			{
				continue;
			}
			const FVector Location = Hostile->GetActorLocation();
			constexpr float SameThreatDistance = 300.f;
			FLostStructureSpot* Known = M_RevealedThreats.FindByPredicate([&Location](const FLostStructureSpot& Threat)
			{
				return FVector::DistSquared2D(Threat.Location, Location) < FMath::Square(SameThreatDistance);
			});
			if (Known)
			{
				Known->ClearUntil = Now + RevealedThreatSeconds;
				continue;
			}
			M_RevealedThreats.Add({Location, Now + RevealedThreatSeconds});
			UE_LOG(LogSkirmishConstruction, Log, TEXT("SKIRMISH_THREAT_REVEALED by_loss_at=%s threat=%s at=%s"),
			       *Spot.ToCompactString(), *Hostile->GetName(), *Location.ToCompactString());
		}
	};
	for (int32 Index = M_WatchedStructures.Num() - 1; Index >= 0; --Index)
	{
		const FWatchedStructure& Watched = M_WatchedStructures[Index];
		const bool bLost = not Watched.Building.IsValid() || not Watched.Building->IsUnitAlive();
		const float Stood = Now - Watched.FinishedAt;
		// The home base is rebuilt where it stood: losses there are attacks the base must answer, not ground to avoid.
		const bool bAwayFromHome = not Watched.bAtHome;
		if (not bLost)
		{
			continue;
		}
		if (bAwayFromHome)
		{
			RevealAttackers(Watched.Location);
		}
		if (Stood < EarlyLossSeconds && bAwayFromHome)
		{
			M_LostStructureSpots.Add({Watched.Location, Now + LostSpotHoldSeconds});
			UE_LOG(LogSkirmishConstruction, Log, TEXT("SKIRMISH_STRUCTURE_LOST_EARLY location=%s stood=%.0f hold=%.0f"),
			       *Watched.Location.ToCompactString(), Stood, LostSpotHoldSeconds);
		}
		M_WatchedStructures.RemoveAtSwap(Index);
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
	if (USkirmishShieldRailComponent* Rails = USkirmishShieldRailComponent::FindActive(GetOwner()))
	{
		Slot.StartTime -= Rails->TakeCraneSeconds(*Building, Now);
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
		M_WatchedStructures.Add({Building, Building->GetActorLocation(), Now, IsNearestAnchorHome(*Building, Player)});
		if (Type == EBxp::BTX_RusFactory || Type == EBxp::BTX_RusIndustrialRefinery)
		{
			const FRecipe Recipe = GetRecipeAsBuilt(*Building, *FindRecipe(Type));
			SkirmishFuelRoute::Establish(*Building, Recipe.HalfExtent, Recipe.FootprintOffset);
		}
		if (Type == EBxp::BTX_RusFuelDepot)
		{
			SkirmishFuelDepot::Establish(*Building, GetOwner()->GetActorLocation());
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
	// What the AI perceived may ask for a building of its own (an anti-air position). The build order gets the next
	// turn after each: a player who keeps bombing the positions cannot stop the base from growing.
	const EBxp Reaction = M_Reactions.bBaseQueueTookLastTurn ? EBxp::BXT_Invalid : ChooseReactionBuilding(Controller, Now);
	const bool bReaction = Reaction != EBxp::BXT_Invalid;
	const EBxp Type = bReaction ? Reaction : ChooseNextBuilding(Controller);
	const FRecipe* Recipe = FindRecipe(Type);
	if (Recipe == nullptr)
	{
		M_Reactions.bBaseQueueTookLastTurn = false;
		return NothingReserved;
	}
	if (Economy.GetBuildingPoints() < Recipe->Cost)
	{
		return Recipe->Cost;
	}
	const bool bStarted = TryStartBuilding(Controller, Economy, Type, Now, M_BaseSlot);
	if (not bStarted && GetIsRailSearchUnfinished(Controller, Type))
	{
		return Recipe->Cost;
	}
	if (not bStarted)
	{
		M_NextPlacementAttempt.Add(Type, Now + PlacementRetrySeconds);
		UE_LOG(LogSkirmishConstruction, Log, TEXT("SKIRMISH_CONSTRUCTION_PLACEMENT_FAILED player=%d type=%d queue=base"),
		       Controller.GetControlledPlayer(), static_cast<int32>(Type));
	}
	M_Reactions.bBaseQueueTookLastTurn = bReaction && bStarted;
	if (bReaction && bStarted)
	{
		OnReactionBuildingStarted(Controller, M_BaseSlot, TEXT("base"));
	}
	return NothingReserved;
}

EBuildingExpansionType USkirmishConstructionComponent::ChooseReactionBuilding(
	const ASkirmishEnemyController& Controller, const float Now) const
{
	const USkirmishPerceptionComponent* Perception = Controller.FindComponentByClass<USkirmishPerceptionComponent>();
	if (not IsValid(Perception) || M_NextPlacementAttempt.FindRef(EBxp::BTX_RusBoforsPosition) > Now)
	{
		return EBxp::BXT_Invalid;
	}
	// Nothing perceived: the planner decides exactly as it does without the perception component.
	const int32 WantedPositions = Perception->GetWantedAntiAirPositions();
	if (WantedPositions <= 0)
	{
		return EBxp::BXT_Invalid;
	}
	const FConstructionSurvey Survey = SurveyWorld(*GetWorld(), Controller);
	// The barracks is the base: no reaction comes before it.
	const bool bHasBase = Survey.BuildingCounts.FindRef(EBxp::BTX_RusBarracks) > 0;
	return bHasBase && GetAntiAirPositionCount(Survey.BuildingCounts.FindRef(EBxp::BTX_RusBoforsPosition)) < WantedPositions
		? EBxp::BTX_RusBoforsPosition
		: EBxp::BXT_Invalid;
}

int32 USkirmishConstructionComponent::GetAntiAirPositionCount(const int32 SurveyedPositions) const
{
	int32 StartedAndAlive = 0;
	for (const TWeakObjectPtr<ABuildingExpansion>& Position : M_Reactions.AntiAirPositions)
	{
		ABuildingExpansion* const Building = Position.Get();
		StartedAndAlive += IsValid(Building) && Building->IsUnitAlive() ? 1 : 0;
	}
	// The planner's own list as well as the survey by type: a Blueprint that reported another type would otherwise
	// be built again and again.
	return FMath::Max(SurveyedPositions, StartedAndAlive);
}

void USkirmishConstructionComponent::OnReactionBuildingStarted(const ASkirmishEnemyController& Controller,
	const FSkirmishConstructionSlot& Slot, const TCHAR* Queue)
{
	ABuildingExpansion* const Building = Slot.Building.Get();
	const USkirmishPerceptionComponent* Perception = Controller.FindComponentByClass<USkirmishPerceptionComponent>();
	if (not IsValid(Building) || not IsValid(Perception))
	{
		return;
	}
	M_Reactions.AntiAirPositions.RemoveAll([](const TWeakObjectPtr<ABuildingExpansion>& Position)
	{
		return not Position.IsValid();
	});
	M_Reactions.AntiAirPositions.Add(Building);
	++M_Reactions.AntiAirPositionsStarted;
	UE_LOG(LogSkirmishConstruction, Display,
	       TEXT("RTS_SKIRMISH_PERCEPTION player=%d reaction=anti_air_position queue=%s building=%s site=%s wanted=%d have=%d started=%d score=%.2f"),
	       Controller.GetControlledPlayer(), Queue, *GetNameSafe(Building), *Building->GetActorLocation().ToCompactString(),
	       Perception->GetWantedAntiAirPositions(), GetAntiAirPositionCount(0), M_Reactions.AntiAirPositionsStarted,
	       Perception->GetNeedScore(ESkirmishPerceivedNeed::AntiAir));
}

bool USkirmishConstructionComponent::TryStartCraneReaction(const ASkirmishEnemyController& Controller,
	UEnemyStrategicAIComponent& Economy, const float Now, const int32 ReservedPoints, ABuildingExpansion* Crane)
{
	// The crane's own defenses get the turn after each reaction, like the base queue's build order.
	if (M_Reactions.bCraneQueueTookLastTurn)
	{
		M_Reactions.bCraneQueueTookLastTurn = false;
		return false;
	}
	const EBxp Type = ChooseReactionBuilding(Controller, Now);
	const FRecipe* Recipe = FindRecipe(Type);
	if (Recipe == nullptr || Economy.GetBuildingPoints() < ReservedPoints + Recipe->Cost)
	{
		return false;
	}
	if (not TryStartBuilding(Controller, Economy, Type, Now, M_CraneSlot))
	{
		M_NextPlacementAttempt.Add(Type, Now + PlacementRetrySeconds);
		UE_LOG(LogSkirmishConstruction, Log, TEXT("SKIRMISH_CONSTRUCTION_PLACEMENT_FAILED player=%d type=%d queue=crane"),
		       Controller.GetControlledPlayer(), static_cast<int32>(Type));
		return false;
	}
	M_Reactions.bCraneQueueTookLastTurn = true;
	M_WorkingCrane = Crane;
	SetCraneWorking(true);
	OnReactionBuildingStarted(Controller, M_CraneSlot, TEXT("crane"));
	return true;
}

void USkirmishConstructionComponent::TryStartCraneDefense(const ASkirmishEnemyController& Controller,
	UEnemyStrategicAIComponent& Economy, const float Now, const int32 ReservedPoints)
{
	const FConstructionSurvey Survey = SurveyWorld(*GetWorld(), Controller);
	if (Survey.StandingCrane == nullptr)
	{
		return;
	}
	// An anti-air position the base queue has no turn for is no perimeter defense: it needs no defense room.
	if (TryStartCraneReaction(Controller, Economy, Now, ReservedPoints, Survey.StandingCrane)
		|| not HasDefenseRoom(Survey, Controller.GetActorLocation()))
	{
		return;
	}
	constexpr bool bWithBunkers = true;
	const EBxp Type = ChooseNextDefense(*GetWorld(), Survey, M_NextPlacementAttempt, Now,
	                                    Controller.FindComponentByClass<USkirmishDefenseLineComponent>(), bWithBunkers);
	const FRecipe* Recipe = FindRecipe(Type);
	if (Recipe == nullptr || Economy.GetBuildingPoints() < ReservedPoints + Recipe->Cost)
	{
		return;
	}
	if (not TryStartBuilding(Controller, Economy, Type, Now, M_CraneSlot))
	{
		M_NextPlacementAttempt.Add(Type, Now + PlacementRetrySeconds);
		UE_LOG(LogSkirmishConstruction, Log, TEXT("SKIRMISH_CONSTRUCTION_PLACEMENT_FAILED player=%d type=%d queue=crane"),
		       Controller.GetControlledPlayer(), static_cast<int32>(Type));
		return;
	}
	M_WorkingCrane = Survey.StandingCrane;
	SetCraneWorking(true);
	UE_LOG(LogSkirmishConstruction, Log, TEXT("SKIRMISH_CRANE_QUEUE_START player=%d crane=%s defense=%s bunker=%d line_slot=%d"),
	       Controller.GetControlledPlayer(), *GetNameSafe(Survey.StandingCrane), *GetNameSafe(M_CraneSlot.Building.Get()),
	       IsBunker(Type) ? 1 : 0, M_CraneSlot.DefenseLineSlot.X != INDEX_NONE ? 1 : 0);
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
	TArray<EBxp> Order = SkirmishConstruction::MakeBuildOrder(Controller.GetBuildFocus(), Controller.GetPersonality());
	// Only lobby bases with a deployed HQ have this slot. A base without a truck keeps its normal build order.
	if (Survey.BuildingCounts.FindRef(EBxp::BTX_RusRepairPost) == 0
		&& FindRepairHeadquarters(*GetWorld(), Controller.GetControlledPlayer()))
	{
		Order.Insert(EBxp::BTX_RusRepairPost, Order.Find(EBxp::BTX_RusIndustrialRefinery) + 1);
	}
	// A type the order names twice (the barracks) is wanted twice: counted up as the order is read.
	TMap<EBxp, int32> WantedCounts;
	for (const EBxp Type : Order)
	{
		const int32 Wanted = ++WantedCounts.FindOrAdd(Type);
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
		if (Survey.BuildingCounts.FindRef(Type) < Wanted)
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
	USkirmishShieldRailComponent* Rails = USkirmishShieldRailComponent::FindActive(&Controller);
	if (Rails)
	{
		Rails->DropPlan();
	}
	FIntPoint DefenseLineSlot(INDEX_NONE, INDEX_NONE);
	const TOptional<FTransform> Site = FindPlacement(Controller, Type, DefenseLineSlot);
	if (not Site.IsSet())
	{
		return false;
	}
	const int32 Player = Controller.GetControlledPlayer();
	const bool bCoop = FCoopEnemyPolicy::AppliesTo(this);
	const auto Refused = [&](const TCHAR* Reason)
	{
		if (bCoop)
		{
			UE_LOG(LogSkirmishConstruction, Log, TEXT("SKIRMISH_SITE_REFUSED player=%d type=%d site=%s rule=%s"),
			       Player, static_cast<int32>(Type), *Site->GetLocation().ToCompactString(), Reason);
		}
		return false;
	};
	const TCHAR* Rule = bCoop ? FCoopEnemyPolicy::Active->SiteRejection(Site->GetLocation(), static_cast<int32>(Type)) : nullptr;
	if (Rule != nullptr)
	{
		return Refused(Rule);
	}
	// On rails: the plain building, and its track is paid with it.
	const bool bOnRails = Rails && Rails->GetHasPlan(Type);
	const int32 Cost = Recipe->Cost + (bOnRails ? Rails->GetPlanSurcharge(Type) : 0);
	UClass* BuildingClass = LoadClass<ABuildingExpansion>(nullptr,
		*(bOnRails ? Rails->FindBuilding(Type)->GetClassPath() : GetRecipeClassPath(*Recipe)));
	if (not IsValid(BuildingClass))
	{
		return Refused(TEXT("building_class"));
	}
	if (not Economy.TrySpendBuildingPoints(Cost))
	{
		return Refused(TEXT("building_points"));
	}
	ABuildingExpansion* Building = SpawnConstructionBuilding(*GetWorld(), BuildingClass, Site.GetValue(), Player);
	if (not IsValid(Building))
	{
		Economy.AddBuildingPoints(Cost);
		return Refused(TEXT("spawn"));
	}
	if (const TCHAR* Failure = BeginConstructionAtSite(*GetWorld(), *Building, Site.GetValue(), Type, Player))
	{
		Building->Destroy();
		Economy.AddBuildingPoints(Cost);
		return Refused(Failure);
	}
	if (FCoopEnemyPolicy::AppliesTo(this))
	{
		FCoopEnemyPolicy::Active->RecordBuilding(*Building);
	}
	if (bOnRails)
	{
		Rails->CommitPlan(*Building);
	}
	CommitConstructionSlot(Slot, *Building, *Recipe, Now, DefenseLineSlot, GetOwner(), Player);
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
	if (Type == EBxp::BTX_RusRepairPost)
	{
		ANomadicVehicle* HQ = FindRepairHeadquarters(World, Controller.GetControlledPlayer());
		return IsValid(HQ) ? FindRepairPostSite(World, Survey, *Recipe, *HQ, DefenseLines) : TOptional<FTransform>();
	}
	if (const TOptional<FTransform> RailSite = FindRailPlacement(World, Controller, Survey, *Recipe);
		RailSite.IsSet() || GetIsRailSearchUnfinished(Controller, Type))
	{
		return RailSite;
	}
	if (Type == EBxp::BTX_RusBoforsPosition)
	{
		const USkirmishPerceptionComponent* Perception = Controller.FindComponentByClass<USkirmishPerceptionComponent>();
		return FindAntiAirSite(World, Survey, *Recipe, IsValid(Perception) ? Perception->GetAirAttackHotSpot() : TOptional<FVector>(),
		                       GetAntiAirPositionCount(Survey.BuildingCounts.FindRef(Type)), DefenseLines);
	}
	// Where each defense went and how near an attack route: the base layout test reads these.
	const auto LogDefense = [&](const TCHAR* Source, const FVector& Anchor, const FTransform& Site)
	{
		double RouteDistance = -1.;
		if (IsValid(DefenseLines))
		{
			for (const FSkirmishRouteEntry& Entry : DefenseLines->GetRouteEntries(Anchor, RouteEntryRadius))
			{
				const double Distance = DistanceToRouteStretch(Site.GetLocation(), Entry.Points, Anchor);
				RouteDistance = RouteDistance < 0. ? Distance : FMath::Min(RouteDistance, Distance);
			}
		}
		UE_LOG(LogSkirmishConstruction, Log, TEXT("SKIRMISH_DEFENSE_PLACED player=%d type=%d source=%s site=%s route_m=%.0f"),
		       Controller.GetControlledPlayer(), static_cast<int32>(Type), Source, *Site.GetLocation().ToCompactString(),
		       RouteDistance < 0. ? -1. : RouteDistance / 100.);
	};
	if (bDefense)
	{
		for (const FVector& Outpost : Survey.Outposts)
		{
			if (GetDefenseCoverage(Survey, Outpost) > 0)
			{
				continue;
			}
			const TOptional<FSkirmishRouteEntry> OutpostRoute = FindRouteTarget(Survey.Defenses, Outpost, DefenseLines);
			const TOptional<FVector> OutpostTarget = OutpostRoute.IsSet()
				? TOptional<FVector>(OutpostRoute->Entry) : FindClosestThreat(Survey, Outpost);
			const TCHAR* Source = TEXT("none");
			const auto Site = SearchAroundAnchor(World, Survey, *Recipe, Outpost, OutpostTarget, DefenseLines,
			                                     OutpostRoute.IsSet() ? &OutpostRoute->Points : nullptr, &Source);
			if (Site.IsSet())
			{
				LogDefense(*FString::Printf(TEXT("outpost_%s"), Source), Outpost, Site.GetValue());
				return Site;
			}
		}
	}
	// A pit goes on a dug defense line first, joined to its trench; the ring around the base takes the rest.
	// Bunkers have no trench port: they stand behind the lines, facing an approach.
	const bool bBunker = IsBunker(Type);
	if (bDefense && not bBunker && IsValid(DefenseLines))
	{
		const TOptional<FTransform> LineSite = TryDefenseLineSlot(World, Survey, *Recipe, *DefenseLines, OutDefenseLineSlot);
		if (LineSite.IsSet())
		{
			LogDefense(TEXT("line"), LineSite->GetLocation(), LineSite.GetValue());
			return LineSite;
		}
		// The slot of a pit that just died comes free once its wreck is gone: the replacement waits for it.
		UClass* PitClass = LoadClass<ABuildingExpansion>(nullptr, *GetRecipeClassPath(*Recipe));
		if (DefenseLines->GetIsWaitingForDeadPitSlot(Recipe->Type, PitClass))
		{
			return {};
		}
	}
	if (Type == EBxp::BTX_RusBarracks)
	{
		const TCHAR* Source = TEXT("none");
		FString TwinRejections;
		const TOptional<FTransform> Paired = FindPairedBarracksSite(World, Survey, *Recipe, DefenseLines, Source, TwinRejections);
		UE_LOG(LogSkirmishConstruction, Log, TEXT("SKIRMISH_BARRACKS_PAIR player=%d standing=%d source=%s site=%s twin_rejections=%s"),
		       Controller.GetControlledPlayer(), Survey.Barracks.Num(), Paired.IsSet() ? Source : TEXT("unpaired"),
		       Paired.IsSet() ? *Paired->GetLocation().ToCompactString() : TEXT("-"), *TwinRejections);
		if (Paired.IsSet())
		{
			return Paired;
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
		Anchors = MergeRefineryAnchors(RankRefineryFields(Survey, Home));
	}
	const bool bRecordCoopSites = not bDefense && not bRefinery && FCoopEnemyPolicy::AppliesTo(this);
	if (bRefinery || bRecordCoopSites)
	{
		GSkirmishRefinerySiteRejections.bCountsOnly = bRecordCoopSites;
		GSkirmishRefinerySiteRejections.Counts.Reset();
		GSkirmishRefinerySiteRejections.Sites.Reset();
		GSkirmishRefinerySiteRejections.bRecording = true;
	}
	ON_SCOPE_EXIT
	{
		GSkirmishRefinerySiteRejections.bRecording = false;
		GSkirmishRefinerySiteRejections.bCountsOnly = false;
	};
	for (const FVector& Anchor : Anchors)
	{
		if (bDefense && GetPerimeterDefenseCount(Survey, Anchor, Anchors) >= GetMaxDefensesPerSite(Survey))
		{
			continue;
		}
		if (bRefinery && FVector::Dist2D(Anchor, Home) >= MinExpansionDistance
			&& not HasPointWithin(Survey.Outposts, Anchor, OutpostBuildRadius))
		{
			GSkirmishRefinerySiteRejections.Add(TEXT("field_without_outpost"), Anchor);
			continue;
		}
		// A defense faces the attack route least guarded so far; scouted structures only while no route is known.
		TOptional<FVector> Target = TOptional<FVector>(Anchor);
		TOptional<FSkirmishRouteEntry> GuardRoute;
		if (bDefense)
		{
			GuardRoute = FindRouteTarget(bBunker ? Survey.Bunkers : Survey.Defenses, Anchor, DefenseLines);
			Target = GuardRoute.IsSet() ? TOptional<FVector>(GuardRoute->Entry)
				: (bBunker ? FindBunkerTarget(Survey, Anchor, DefenseLines) : FindClosestThreat(Survey, Anchor));
		}
		const TCHAR* Source = TEXT("none");
		const TOptional<FTransform> Site = SearchAroundAnchor(World, Survey, *Recipe, Anchor, Target, DefenseLines,
		                                                      GuardRoute.IsSet() ? &GuardRoute->Points : nullptr, &Source);
		if (Site.IsSet())
		{
			if (bDefense)
			{
				LogDefense(Source, Anchor, Site.GetValue());
			}
			else
			{
				const TOptional<float> Shelter = GetShelterYaw(Anchor, DefenseLines);
				UE_LOG(LogSkirmishConstruction, Log, TEXT("SKIRMISH_BUILDING_PLACED player=%d type=%d source=%s shelter_yaw=%.0f site_yaw=%.0f entries=%d"),
				       Controller.GetControlledPlayer(), static_cast<int32>(Type), Source, Shelter.IsSet() ? Shelter.GetValue() : 999.f,
				       (Site->GetLocation() - Anchor).Rotation().Yaw,
				       IsValid(DefenseLines) ? DefenseLines->GetRouteEntries(Anchor, RouteEntryRadius).Num() : -1);
			}
			return Site;
		}
	}
	if (bRefinery)
	{
		LogRefineryNoSite(Controller, Survey, Anchors);
	}
	else if (bRecordCoopSites)
	{
		UE_LOG(LogSkirmishConstruction, Log, TEXT("SKIRMISH_SITE_REFUSED player=%d type=%d rejections=%s"),
		       Controller.GetControlledPlayer(), static_cast<int32>(Type), *GSkirmishRefinerySiteRejections.ToString());
	}
	return {};
}

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopConstructionPoseTest, "RTS.Coop.Enemy.ConstructionPose",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopConstructionPoseTest::RunTest(const FString& Parameters)
{
	FConstructionSurvey Survey;
	const FBox Home(FVector(5000., -28200., -2000.), FVector(13900., -21350., 2000.));
	Survey.QuietHome = Home;
	const FVector Centre(8500., Home.Min.Y, 0.);
	const FTransform Outside(Centre - FVector::YAxisVector);
	const FTransform Boundary(Centre);
	TestFalse(TEXT("Skip an outside pivot"), AcceptConstructionPose(Survey, Outside).IsSet());
	TestTrue(TEXT("Keep the next legal pose on the boundary"), AcceptConstructionPose(Survey, Boundary).IsSet());
	Survey.QuietHome.Reset();
	TestTrue(TEXT("Unrestricted placement after the alarm"), AcceptConstructionPose(Survey, Outside).IsSet());
	return true;
}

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
	// Training buildings turn their exit (read from the Blueprint) out to open ground instead; see TryPlacementSite.
	TestTrue(TEXT("A dock building turns its +Y dock towards its anchor"), FRotator(0, FacingYaw(Factory, Home, false), 0)
		.RotateVector(FVector::RightVector).Equals(-Factory, KINDA_SMALL_NUMBER));
	SkirmishSiteChecks::FExitLane Lane = SkirmishSiteChecks::MakeExitLane(FTransform(FVector(1000, 0, 0)), true);
	TestTrue(TEXT("The exit lane runs out in front of the exit"), Lane.Centre.X > 1000. && FMath::IsNearlyZero(Lane.Centre.Y));
	TestTrue(TEXT("A footprint on the lane blocks it"),
	         SkirmishSiteChecks::DoesFootprintCoverLane(FTransform(FVector(Lane.Centre, 0.)), FVector2D(300, 300), Lane, 0.));
	TestFalse(TEXT("A footprint beside the lane leaves it open"), SkirmishSiteChecks::DoesFootprintCoverLane(
		FTransform(FVector(Lane.Centre + FVector2D(0., Lane.HalfWidth + 400.), 0.)), FVector2D(300, 300), Lane, 0.));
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

