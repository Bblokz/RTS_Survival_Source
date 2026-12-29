// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisBaseYard.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "Components/BoxComponent.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "NavFilters/NavigationQueryFilter.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishConstructionComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishSiteChecks.h"
#include "RTS_Survival/Game/Coop/Paris/CoopParisTypes.h"
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisClosedGround.h"
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisYardClearing.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

/**
 * The fixed places of the Soviet base on the finished map. Give the map with -ParisYardMap=/Game/...; use a copy, because the
 * test puts boxes into the open map. Saved/Paris/mission/base_ground/yard_map.sh does both.
 */
namespace CoopParisYardMapTestPrivate
{
	using EBxp = EBuildingExpansionType;
	constexpr double PlayableHalfX = 22500.0;
	constexpr double PlayableHalfY = 35000.0;
	// The planner's own margins.
	constexpr double SpacingCm = 260.0;
	constexpr double FieldMarginCm = 450.0;
	constexpr double ApronCm = 400.0;
	constexpr double HarvestReachCm = 6500.0;
	constexpr double NavigationBoxHalfHeightCm = 300.0;

	struct FFootprint
	{
		FString Name;
		FTransform Place;
		FVector2D HalfExtent = FVector2D::ZeroVector;

		bool Covers(const FVector& Point, const double Margin) const
		{
			const FVector Local = Place.InverseTransformPosition(Point);
			return FMath::Abs(Local.X) < HalfExtent.X + Margin && FMath::Abs(Local.Y) < HalfExtent.Y + Margin;
		}

		bool Overlaps(const FFootprint& Other, const double Margin) const
		{
			// Every building of this base stands square to the world.
			const auto Bounds = [](const FFootprint& Footprint, const double Grow)
			{
				const FVector Extent = Footprint.Place.TransformVector(FVector(Footprint.HalfExtent, 0.0)).GetAbs() + FVector(Grow, Grow, 1.0);
				return FBox::BuildAABB(FVector(FVector2D(Footprint.Place.GetLocation()), 0.0), Extent);
			};
			return Bounds(*this, Margin).Intersect(Bounds(Other, 0.0));
		}
	};

	/** @return Where the planner may put these when the fixed places are closed: seen in a match, and by the offline model. */
	TArray<FFootprint> GetPlannerBuildings()
	{
		const TTuple<EBxp, FVector2D, double> Recorded[] = {
			{EBxp::BTX_RusBarracks, FVector2D(7514.3, -31348.9), 0.0}, {EBxp::BTX_RusBarracks, FVector2D(7514.3, -32548.9), 0.0},
			{EBxp::BTX_RusRepairPost, FVector2D(7956.0, -26472.0), -90.0},
			{EBxp::BTX_RusRepairPost, FVector2D(7956.0, -30528.0), 90.0}};
		TArray<FFootprint> Buildings;
		for (const auto& [Type, Location, Yaw] : Recorded)
		{
			FFootprint& Building = Buildings.AddDefaulted_GetRef();
			FVector2D Offset;
			bool bFacesThreat = false;
			USkirmishConstructionComponent::GetRecipeFootprint(Type, Building.HalfExtent, Offset, bFacesThreat);
			const FTransform Actor(FRotator(0.0, Yaw, 0.0), FVector(Location, 0.0));
			Building.Name = StaticEnum<EBxp>()->GetNameStringByValue(static_cast<int64>(Type));
			Building.Place = FTransform(Actor.GetRotation(), Actor.TransformPosition(FVector(Offset, 0.0)));
		}
		return Buildings;
	}

	/**
	 * @brief Ground of the unpacked headquarters. Its Blueprint sets walls and box only in play, so a match writes them into its
	 * log ("RTS_PARIS yard: headquarters") and yard_map.sh hands them over.
	 * @param Switch Names the four world coordinates: smallest and largest X, smallest and largest Y, with slashes between.
	 * @param Usual Used without the switch.
	 */
	FFootprint ReadGround(const TCHAR* const Switch, const FBox2D& Usual)
	{
		constexpr int32 Coordinates = 4;
		FString Text;
		TArray<FString> Numbers;
		FParse::Value(FCommandLine::Get(), Switch, Text);
		Text.ParseIntoArray(Numbers, TEXT("/"));
		const FBox2D Ground = Numbers.Num() == Coordinates
			? FBox2D(FVector2D(FCString::Atod(*Numbers[0]), FCString::Atod(*Numbers[2])), FVector2D(FCString::Atod(*Numbers[1]), FCString::Atod(*Numbers[3])))
			: Usual;
		return {TEXT("Headquarters"), FTransform(FVector(Ground.GetCenter(), 0.0)), Ground.GetExtent()};
	}

	FFootprint GetHeadquarters()
	{
		return ReadGround(TEXT("ParisHeadquartersWalls="), FBox2D(FVector2D(7620.0, -30000.0), FVector2D(8780.0, -27000.0)));
	}

	/**
	 * @brief The headquarters truck where the match puts it, in the box that it lays round itself when it unpacks. That box closes
	 * ground for the navigation only; in a match it once kept the factory from ever rising.
	 * @return Null without the Blueprint.
	 */
	ANomadicVehicle* SpawnHeadquarters(UWorld& World)
	{
		const TCHAR* const Path = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/RusHQ/Rus_HQ_Truck.Rus_HQ_Truck_C");
		UClass* const Class = LoadClass<ANomadicVehicle>(nullptr, Path);
		FActorSpawnParameters Parameters;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Parameters.ObjectFlags = RF_Transient;
		ANomadicVehicle* const Truck = Class
			? World.SpawnActor<ANomadicVehicle>(Class, FVector(8500.0, -28500.0, 0.0), FRotator(0.0, 90.0, 0.0), Parameters) : nullptr;
		if (not Truck)
		{
			return nullptr;
		}
		// It reached over the place of the factory in a match.
		const FFootprint Closed = ReadGround(TEXT("ParisHeadquartersBox="), FBox2D(FVector2D(7000.0, -30000.0), FVector2D(10000.0, -27000.0)));
		UBoxComponent* const Box = NewObject<UBoxComponent>(Truck);
		Box->SetBoxExtent(FVector(Closed.HalfExtent, NavigationBoxHalfHeightCm));
		Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Box->SetCollisionResponseToAllChannels(ECR_Ignore);
		Box->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		Box->SetCanEverAffectNavigation(true);
		Box->bDynamicObstacle = true;
		Box->SetWorldLocation(Closed.Place.GetLocation());
		Box->RegisterComponent();
		return Truck;
	}

	/** @brief Every place beside the real truck: its walls stay apart, and its box refuses no building. */
	void CheckHeadquarters(FAutomationTestBase& Test, UWorld& World, const TArray<FFootprint>& Fixed)
	{
		const FFootprint Walls = GetHeadquarters();
		for (const FFootprint& Building : Fixed)
		{
			Test.TestFalse(Building.Name + TEXT(": apart from the headquarters"), Building.Overlaps(Walls, SpacingCm));
		}
		const ANomadicVehicle* const Truck = SpawnHeadquarters(World);
		if (not Test.TestNotNull(TEXT("the headquarters truck"), Truck))
		{
			return;
		}
		int32 InBox = 0;
		for (const FCoopParisYardPlace& Place : FCoopParisBaseYard::GetPlaces())
		{
			const TOptional<FCoopParisYardSite> Site = FCoopParisBaseYard::FindSite(World, Place);
			const FCoopParisYardHindrance Hindrance = Site.IsSet() ? FCoopParisYardClearing::Find(World, *Site, nullptr) : FCoopParisYardHindrance();
			Test.TestTrue(FString::Printf(TEXT("%s: free beside the headquarters (%s)"), Place.Asset, *Hindrance.Names),
			              Site.IsSet() && Hindrance.GetIsFree());
			InBox += Site.IsSet() && not SkirmishSiteChecks::IsSiteClear(World, Site->Footprint, Site->HalfExtent, {Site->Ground.Get()}) ? 1 : 0;
		}
		Test.TestTrue(TEXT("the box of the headquarters lies on a place, as in a match"), InBox > 0);
	}

	/** @brief Ground that a harvester reaches from the refinery with all buildings standing, in squares of one metre. */
	class FTankGround
	{
	public:
		FTankGround(UWorld& World, const TArray<FFootprint>& Solid)
		{
			constexpr double TankRadius = 160.0;
			const ANavigationData* const Nav = SkirmishSiteChecks::FindAttackNavData(World);
			const UNavigationSystemV1* const System = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
			M_Open.Init(false, CountX * CountY);
			M_Reached.Init(false, CountX * CountY);
			for (int32 Cell = 0; Nav && System && Cell < M_Open.Num(); ++Cell)
			{
				const FVector2D Middle(FirstX + (Cell % CountX + 0.5) * StepCm, FirstY + (Cell / CountX + 0.5) * StepCm);
				FHitResult Ground;
				FNavLocation Found;
				M_Open[Cell] = SkirmishSiteChecks::TraceGround(World, FVector(Middle, 0.0), Ground)
					&& not Solid.ContainsByPredicate([&](const FFootprint& Building) { return Building.Covers(Ground.Location, TankRadius); })
					&& System->ProjectPointToNavigation(Ground.Location, Found, FVector(StepCm / 2.0, StepCm / 2.0, 250.0), Nav);
				M_OpenCount += M_Open[Cell] ? 1 : 0;
			}
		}

		void Flood(const FVector& From)
		{
			TArray<int32> Edge;
			ForNear(From, 1, [&](const int32 Cell) { Visit(Cell, Edge); });
			while (not Edge.IsEmpty())
			{
				const int32 Cell = Edge.Pop(EAllowShrinking::No);
				const FVector Middle(FirstX + (Cell % CountX + 0.5) * StepCm, FirstY + (Cell / CountX + 0.5) * StepCm, 0.0);
				ForNear(Middle, 1, [&](const int32 Near) { Visit(Near, Edge); });
			}
		}

		bool GetIsReached(const FVector& Point, const double Within) const
		{
			bool bIsReached = false;
			ForNear(Point, FMath::CeilToInt32(Within / StepCm), [&](const int32 Cell) { bIsReached |= M_Reached[Cell]; });
			return bIsReached;
		}

		int32 GetOpenCount() const { return M_OpenCount; }

	private:
		static constexpr double FirstX = -5000.0;
		static constexpr double FirstY = -35000.0;
		static constexpr double StepCm = 100.0;
		static constexpr int32 CountX = 270;
		static constexpr int32 CountY = 210;

		template <typename FunctionType>
		void ForNear(const FVector& Point, const int32 Cells, FunctionType&& Do) const
		{
			const int32 X = FMath::FloorToInt32((Point.X - FirstX) / StepCm);
			const int32 Y = FMath::FloorToInt32((Point.Y - FirstY) / StepCm);
			for (int32 Row = FMath::Max(Y - Cells, 0); Row <= FMath::Min(Y + Cells, CountY - 1); ++Row)
			{
				for (int32 Column = FMath::Max(X - Cells, 0); Column <= FMath::Min(X + Cells, CountX - 1); ++Column)
				{
					Do(Row * CountX + Column);
				}
			}
		}

		void Visit(const int32 Cell, TArray<int32>& Edge)
		{
			if (M_Open[Cell] && not M_Reached[Cell])
			{
				M_Reached[Cell] = true;
				Edge.Add(Cell);
			}
		}

		TArray<bool> M_Open;
		TArray<bool> M_Reached;
		int32 M_OpenCount = 0;
	};

	UWorld* OpenMap(FAutomationTestBase& Test, const FString& Package)
	{
		FString File;
		TArray<UPackage*> Dirty;
		FEditorFileUtils::GetDirtyWorldPackages(Dirty);
		if (not Test.TestTrue(TEXT("the map is there"), FPackageName::DoesPackageExist(Package, &File))
			|| not Test.TestTrue(TEXT("a clean editor"), GEditor && not GEditor->PlayWorld && Dirty.IsEmpty())
			|| not Test.TestTrue(TEXT("the map loads"), FEditorFileUtils::LoadMap(File, false, false)))
		{
			return nullptr;
		}
		UWorld* const World = GEditor->GetEditorWorldContext().World();
		World->FlushLevelStreaming(EFlushLevelStreamingType::Full);
		// The editor throws the saved navigation away on loading and builds it again; this waits for it.
		if (UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
		{
			Navigation->Build();
		}
		return World;
	}

	TArray<FVector> GetFields(UWorld& World)
	{
		TArray<FVector> Fields;
		for (TActorIterator<ACPPResourceMaster> It(&World); It; ++It)
		{
			Fields.Add(It->GetActorLocation());
		}
		return Fields;
	}

	/** @brief One place alone: ground, houses, solid things, fields, the edge of the map and the way out. */
	void CheckPlace(FAutomationTestBase& Test, UWorld& World, const FFootprint& Building, const FCoopParisYardSite& Site,
	                const TArray<FVector>& Fields)
	{
		const TCHAR* const Problem = FCoopParisBaseYard::FindProblem(World, Site, nullptr);
		Test.TestTrue(FString::Printf(TEXT("%s: level ground, no house and nothing solid (%s)"), *Building.Name, Problem ? Problem : TEXT("ok")),
		              Problem == nullptr);
		Test.TestFalse(Building.Name + TEXT(": covers no resource field"), Fields.ContainsByPredicate([&](const FVector& Field)
		{
			return Building.Covers(Field, FieldMarginCm);
		}));
		const FVector Extent = Building.Place.TransformVector(FVector(Building.HalfExtent, 0.0)).GetAbs();
		const FVector Centre = Building.Place.GetLocation().GetAbs();
		Test.TestTrue(Building.Name + TEXT(": inside the playable ground"),
		              Centre.X + Extent.X < PlayableHalfX && Centre.Y + Extent.Y < PlayableHalfY);
		// The gate of the factory is at the front, that of the others on the right side.
		const FVector Exit = Building.Name.Contains(TEXT("Factory")) ? FVector(Building.HalfExtent.X + ApronCm, 0.0, 0.0)
			: FVector(0.0, Building.HalfExtent.Y + ApronCm, 0.0);
		Test.TestTrue(Building.Name + TEXT(": free ground at its exit"), SkirmishSiteChecks::HasNavigableApron(World, Site.Footprint, Exit));
	}

	/** @brief The site of a barracks or the factory passes the same checks, so that the planner can take it. */
	void CheckPlannerSite(FAutomationTestBase& Test, UWorld& World, const FFootprint& Building)
	{
		FHitResult Ground;
		if (not Test.TestTrue(Building.Name + TEXT(": there is ground"), SkirmishSiteChecks::TraceGround(World, Building.Place.GetLocation(), Ground)))
		{
			return;
		}
		FCoopParisYardSite Site;
		Site.Footprint = FTransform(Building.Place.GetRotation(), Ground.Location);
		Site.HalfExtent = Building.HalfExtent;
		Site.Ground = Ground.GetActor();
		Test.TestTrue(Building.Name + TEXT(": free ground for the planner"),
		              SkirmishSiteChecks::IsSiteClear(World, Site.Footprint, Site.HalfExtent, {Site.Ground.Get()}));
		Test.TestTrue(Building.Name + TEXT(": level ground for the planner"),
		              SkirmishSiteChecks::CanSeatBuilding(World, Site.Footprint, Site.HalfExtent));
	}

	/** @brief From the refinery's dock to the fields, to every other building and out of the base, with all of them standing. */
	const AActor* FindTagged(UWorld& World, const FName Tag)
	{
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			if (It->ActorHasTag(Tag))
			{
				return *It;
			}
		}
		return nullptr;
	}

	/** @return Length of the road in metres, or unset when there is none all the way. */
	TOptional<double> MeasureRoad(const UNavigationSystemV1& System, const ANavigationData& Nav, const FVector& From, const FVector& To)
	{
		// As far beside the goal as the orders of a raid allow, on whatever height the ground has there.
		constexpr double GoalExtentCm = 3000.0;
		constexpr int32 MostNodes = 65535;
		FNavLocation Start;
		FNavLocation End;
		const FSharedConstNavQueryFilter Usual = Nav.GetDefaultQueryFilter();
		if (not Usual.IsValid() || not System.ProjectPointToNavigation(From, Start, FVector(GoalExtentCm), &Nav)
			|| not System.ProjectPointToNavigation(To, End, FVector(GoalExtentCm), &Nav))
		{
			return {};
		}
		const FSharedNavQueryFilter Filter = Usual->GetCopy();
		Filter->SetMaxSearchNodes(MostNodes);
		FPathFindingQuery Query(nullptr, Nav, Start.Location, End.Location, Filter);
		Query.SetAllowPartialPaths(false);
		const FPathFindingResult Road = Nav.FindPath(Nav.GetConfig(), Query);
		constexpr double CmPerMetre = 100.0;
		return Road.IsSuccessful() && Road.Path.IsValid() && not Road.IsPartial()
			? TOptional<double>(Road.Path->GetLength() / CmPerMetre) : TOptional<double>();
	}

	/** @brief The streets between the ruins: every raid and counterattack needs a road all the way, on foot and with tanks. */
	void CheckRoads(FAutomationTestBase& Test, UWorld& World)
	{
		const FVector Avenue(9300.0, -22000.0, 0.0);
		TArray<TPair<FString, const AActor*>> Goals = {
			{TEXT("base south"), FindTagged(World, CoopParis::StartTag(1))}, {TEXT("base north"), FindTagged(World, CoopParis::StartTag(2))}};
		for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
		{
			Goals.Add({CoopParis::Name(CoopParis::CrownAt(Index)), FindTagged(World, CoopParis::CrownTag(CoopParis::CrownAt(Index)))});
		}
		const UNavigationSystemV1* const System = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		int32 Checked = 0;
		for (TActorIterator<ANavigationData> It(&World); System && It; ++It)
		{
			const FName Agent = It->GetConfig().Name;
			if (Agent != TEXT("Character") && Agent != TEXT("LightTank") && Agent != TEXT("MediumTank"))
			{
				continue;
			}
			++Checked;
			for (const TPair<FString, const AActor*>& Goal : Goals)
			{
				const TOptional<double> Metres = IsValid(Goal.Value) ? MeasureRoad(*System, **It, Avenue, Goal.Value->GetActorLocation()) : TOptional<double>();
				Test.TestTrue(FString::Printf(TEXT("%s: a road to %s"), *Agent.ToString(), *Goal.Key), Metres.IsSet());
				Test.AddInfo(FString::Printf(TEXT("%s to %s: %.0f m"), *Agent.ToString(), *Goal.Key, Metres.Get(-1.0)));
			}
		}
		constexpr int32 Agents = 3;
		Test.TestEqual(TEXT("foot, light and medium tanks were checked"), Checked, Agents);
	}

	void CheckWays(FAutomationTestBase& Test, UWorld& World, const TArray<FFootprint>& All, const FTransform& Refinery,
	               const TArray<FVector>& Fields)
	{
		TArray<FFootprint> Solid = All;
		// Harvesters drive over the slab of the refinery; its house and crane are solid (x -754..3498, y -1008..1158).
		FFootprint& House = *Solid.FindByPredicate([](const FFootprint& One) { return One.Name.Contains(TEXT("SovietRefinery")); });
		House.Place = FTransform(Refinery.GetRotation(), Refinery.TransformPosition(FVector(1372.0, 75.0, 0.0)));
		House.HalfExtent = FVector2D(2126.0, 1083.0);
		Solid.Add(GetHeadquarters());
		FTankGround Ground(World, Solid);
		Test.TestTrue(TEXT("the navigation of the map is there"), Ground.GetOpenCount() > 0);
		Ground.Flood(Refinery.TransformPosition(FVector(2375.0, 1935.0, 0.0)));
		int32 Served = 0;
		for (const FVector& Field : Fields)
		{
			if (FVector::Dist2D(Field, Refinery.GetLocation()) >= HarvestReachCm)
			{
				continue;
			}
			++Served;
			Test.TestTrue(FString::Printf(TEXT("a harvester's way between the dock and the field at %.0f, %.0f"), Field.X, Field.Y),
			              Ground.GetIsReached(Field, 700.0));
		}
		constexpr int32 LeastFields = 3;
		Test.AddInfo(FString::Printf(TEXT("%d open squares; %d fields within reach of the refinery"), Ground.GetOpenCount(), Served));
		Test.TestTrue(TEXT("the refinery has fields"), Served >= LeastFields);
		Test.TestTrue(TEXT("the avenue north is open"), Ground.GetIsReached(FVector(9300.0, -22000.0, 0.0), 300.0));
		Test.TestTrue(TEXT("a way to the starting units"), Ground.GetIsReached(FVector(7800.0, -24600.0, 0.0), 300.0));
		Test.TestTrue(TEXT("a way to the point of the retreat"), Ground.GetIsReached(FVector(8000.0, -33800.0, 0.0), 300.0));
		for (int32 Index = 0; Index < All.Num(); ++Index)
		{
			if (All[Index].Name.Contains(TEXT("SovietRefinery")))
			{
				continue;
			}
			const FVector Apron = All[Index].Place.TransformPosition(FVector(0.0, All[Index].HalfExtent.Y + ApronCm, 0.0));
			const FVector Front = All[Index].Place.TransformPosition(FVector(All[Index].HalfExtent.X + ApronCm, 0.0, 0.0));
			// Units leave a barracks and the factory at the front.
			const bool bTrains = All[Index].Name.Contains(TEXT("Barracks")) || All[Index].Name.Contains(TEXT("Factory"));
			Test.TestTrue(All[Index].Name + TEXT(": a way to it"), Ground.GetIsReached(bTrains ? Front : Apron, 300.0));
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisYardMapTest, "RTS.ParisMap.BaseYard",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCoopParisYardMapTest::RunTest(const FString&)
{
	using namespace CoopParisYardMapTestPrivate;
	FString Package;
	if (not FParse::Value(FCommandLine::Get(), TEXT("ParisYardMap="), Package))
	{
		AddWarning(TEXT("SKIPPED: no map given with -ParisYardMap="));
		return true;
	}
	UWorld* const World = OpenMap(*this, Package);
	if (not World)
	{
		return false;
	}
	FCoopParisClosedGround Houses;
	Houses.Start(*World);
	TestTrue(TEXT("the houses are closed"), Houses.GetCount() > 0);
	const TArray<FVector> Fields = GetFields(*World);
	TArray<FFootprint> All;
	FTransform Refinery;
	for (const FCoopParisYardPlace& Place : FCoopParisBaseYard::GetPlaces())
	{
		const TOptional<FCoopParisYardSite> Site = FCoopParisBaseYard::FindSite(*World, Place);
		if (not TestTrue(FString(Place.Asset) + TEXT(": there is ground"), Site.IsSet()))
		{
			return false;
		}
		All.Add({FPaths::GetCleanFilename(Place.Asset), Site->Footprint, Site->HalfExtent});
		CheckPlace(*this, *World, All.Last(), *Site, Fields);
		Refinery = Place.Type == EBxp::BTX_RusIndustrialRefinery ? Site->Building : Refinery;
	}
	const int32 Fixed = All.Num();
	All.Append(GetPlannerBuildings());
	for (const FFootprint& Building : TArray<FFootprint>(All).FilterByPredicate([](const FFootprint& One)
	{
		return One.Name.Contains(TEXT("BTX_RusBarracks"));
	}))
	{
		CheckPlannerSite(*this, *World, Building);
	}
	for (int32 First = 0; First < Fixed; ++First)
	{
		for (int32 Second = First + 1; Second < All.Num(); ++Second)
		{
			TestFalse(FString::Printf(TEXT("%s and %s stand apart"), *All[First].Name, *All[Second].Name), All[First].Overlaps(All[Second], SpacingCm));
		}
	}
	CheckWays(*this, *World, All, Refinery, Fields);
	CheckRoads(*this, *World);
	// Last: the truck stays in the open map.
	CheckHeadquarters(*this, *World, TArray<FFootprint>(All.GetData(), Fixed));
	return true;
}

#endif
