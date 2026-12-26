// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisBaseYard.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "Editor.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishConstructionComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishSiteChecks.h"
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisClosedGround.h"
#include "RTS_Survival/Resources/Resource.h"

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

	/** @return Where the planner put these in every match so far. */
	TArray<FFootprint> GetPlannerBuildings()
	{
		const TTuple<EBxp, FVector2D, double> Recorded[] = {
			{EBxp::BTX_RusBarracks, FVector2D(9838.0, -29401.0), 0.0}, {EBxp::BTX_RusBarracks, FVector2D(9838.0, -28201.0), 0.0},
			{EBxp::BTX_RusFactory, FVector2D(5851.0, -27726.0), -90.0}, {EBxp::BTX_RusRepairPost, FVector2D(7956.0, -26472.0), -90.0},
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
		Test.TestTrue(Building.Name + TEXT(": free ground at its exit"), SkirmishSiteChecks::HasNavigableApron(
			World, Site.Footprint, FVector(0.0, Building.HalfExtent.Y + ApronCm, 0.0)));
	}

	/** @brief From the refinery's dock to the fields, to every other building and out of the base, with all of them standing. */
	void CheckWays(FAutomationTestBase& Test, UWorld& World, const TArray<FFootprint>& All, const FTransform& Refinery,
	               const TArray<FVector>& Fields)
	{
		TArray<FFootprint> Solid = All;
		// Harvesters drive over the slab of the refinery; its house and crane are solid (x -754..3498, y -1008..1158).
		FFootprint& House = Solid[0];
		House.Place = FTransform(Refinery.GetRotation(), Refinery.TransformPosition(FVector(1372.0, 75.0, 0.0)));
		House.HalfExtent = FVector2D(2126.0, 1083.0);
		FFootprint& Headquarters = Solid.AddDefaulted_GetRef();
		Headquarters.Place = FTransform(FVector(8200.0, -28500.0, 0.0));
		Headquarters.HalfExtent = FVector2D(580.0, 1500.0);
		FTankGround Ground(World, Solid);
		Test.TestTrue(TEXT("the navigation of the map is there"), Ground.GetOpenCount() > 0);
		Ground.Flood(Refinery.TransformPosition(FVector(2375.0, 1935.0, 0.0)));
		int32 Reached = 0;
		for (const FVector& Field : Fields)
		{
			const bool bIsServed = FVector::Dist2D(Field, Refinery.GetLocation()) < HarvestReachCm;
			Reached += bIsServed && Ground.GetIsReached(Field, 700.0) ? 1 : 0;
		}
		constexpr int32 LeastFields = 3;
		Test.AddInfo(FString::Printf(TEXT("%d open squares; a harvester reaches %d fields from the dock"), Ground.GetOpenCount(), Reached));
		Test.TestTrue(TEXT("a harvester's way from the dock to its fields"), Reached >= LeastFields);
		Test.TestTrue(TEXT("a way out of the base"), Ground.GetIsReached(FVector(8500.0, -20500.0, 0.0), 1000.0));
		for (int32 Index = 1; Index < All.Num(); ++Index)
		{
			const FVector Apron = All[Index].Place.TransformPosition(FVector(0.0, All[Index].HalfExtent.Y + ApronCm, 0.0));
			const FVector Front = All[Index].Place.TransformPosition(FVector(All[Index].HalfExtent.X + ApronCm, 0.0, 0.0));
			Test.TestTrue(All[Index].Name + TEXT(": a way to it"), Ground.GetIsReached(Apron, 300.0) || Ground.GetIsReached(Front, 300.0));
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
	for (int32 First = 0; First < Fixed; ++First)
	{
		for (int32 Second = First + 1; Second < All.Num(); ++Second)
		{
			TestFalse(FString::Printf(TEXT("%s and %s stand apart"), *All[First].Name, *All[Second].Name), All[First].Overlaps(All[Second], SpacingCm));
		}
	}
	CheckWays(*this, *World, All, Refinery, Fields);
	return true;
}

#endif
