// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

namespace WorldBuilderAttack30ObjectsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	const FName PropId(TEXT("Attack30_Crate"));
	const FName DoodadId(TEXT("Attack30_Doodad"));
	const FName TankId(TEXT("Attack30_Tank"));

	TSharedRef<FWorldBuilderDocument> MakeMap(const int32 Components = WorldBuilderLimits::SmallMapComponents)
	{
		return FWorldBuilderDocument::MakeNew(TEXT("Attack 30 objects"), TEXT("Attack30_Land"), Components);
	}

	FWorldBuilderRoad& AddRoad(FWorldBuilderDocument& Map, const TArray<FVector2D>& Points)
	{
		FWorldBuilderRoad& Road = Map.Roads.AddDefaulted_GetRef();
		Road.Key = Map.TakeKey();
		Road.Points = Points;
		return Road;
	}

	void FillPlacedAtLimits(FWorldBuilderDocument& Map)
	{
		constexpr double SpacingCm = 200.0;
		constexpr int32 Across = 128;
		for (int32 Index = 0; Index < WorldBuilderLimits::MaxPlaced; ++Index)
		{
			const bool bIsDoodad = Index >= WorldBuilderLimits::MaxObjects;
			FWorldBuilderObject Object;
			Object.CatalogId = bIsDoodad ? DoodadId : Index == 0 ? TankId : PropId;
			Object.Owner = Object.CatalogId == TankId ? EWorldBuilderOwner::Player2 : EWorldBuilderOwner::None;
			Object.Position = FVector2D(SpacingCm * (Index % Across), SpacingCm * (Index / Across));
			Map.AddObject(Object);
		}
	}

	void FillGroupsAtLimit(FWorldBuilderDocument& Map)
	{
		constexpr double PointGapCm = 500.0;
		constexpr int32 ExtraUnits = WorldBuilderMissionLimits::MaxUnitsPerGroup - WorldBuilderMissionLimits::MaxUnitKinds;
		TArray<FWorldBuilderUnits> Units;
		for (int32 Index = 0; Index < WorldBuilderMissionLimits::MaxUnitKinds; ++Index)
		{
			Units.Add({FName(*FString::Printf(TEXT("Attack30_GroupTank%d"), Index)), Index == 0 ? 1 + ExtraUnits : 1});
		}
		for (int32 Index = 0; Index < WorldBuilderMissionLimits::MaxGroups; ++Index)
		{
			FWorldBuilderGroup Group;
			Group.Position = FVector2D(-PointGapCm * Index, 0.0);
			Group.Type = EWorldBuilderGroupType::Patrol;
			Group.Units = Units;
			for (int32 Stop = 0; Stop < WorldBuilderMissionLimits::MaxRoutePoints; ++Stop)
			{
				Group.Route.Add({Group.Position + FVector2D(0.0, PointGapCm * Stop)});
			}
			Map.AddGroup(MoveTemp(Group));
		}
	}

	void FillRoadsAtLimit(FWorldBuilderDocument& Map)
	{
		constexpr double RoadGapCm = 200.0;
		constexpr double PointGapCm = 500.0;
		for (int32 Index = 0; Index < WorldBuilderRoadLimits::MaxRoads; ++Index)
		{
			FWorldBuilderRoad& Road = AddRoad(Map, {});
			Road.WidthCm = WorldBuilderRoadLimits::MaxWidthCm;
			for (int32 Point = 0; Point < WorldBuilderRoadLimits::MaxPoints; ++Point)
			{
				Road.Points.Emplace(PointGapCm * Point, RoadGapCm * Index);
			}
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack30ObjectsAllPlacementLimitsRoundTripTest,
	"RTS.WorldBuilder.Attack30.ObjectsAllPlacementLimitsRoundTrip", WorldBuilderAttack30ObjectsPrivate::Flags)

bool FWorldBuilderAttack30ObjectsAllPlacementLimitsRoundTripTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack30ObjectsPrivate;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap(WorldBuilderLimits::LargeMapComponents);
	Map->Header.Type = EWorldBuilderMapType::Coop;
	constexpr int32 Quads = WorldBuilderLimits::LargeMapComponents * WorldBuilderLimits::ComponentQuads;
	Map->Terrain.Initialise(FIntPoint(Quads, Quads), {FName(TEXT("Attack30_Grass"))});
	FillPlacedAtLimits(*Map);
	FillGroupsAtLimit(*Map);
	FillRoadsAtLimit(*Map);
	const TArray<uint8> File = Map->ToBytes();
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Opened = FWorldBuilderDocument::FromBytes(File, Error);
	if (not TestTrue(TEXT("A map at the simultaneous placement limits can be saved and reopened"), Opened.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("The full object list keeps every prop, doodad and unit with its owner"), Opened->Objects == Map->Objects);
	TestTrue(TEXT("The maximum number of full-size roads keeps every point and width"), Opened->Roads == Map->Roads);
	TestTrue(TEXT("All forces at their unit limit keep their units and full routes"), Opened->Mission.Groups == Map->Mission.Groups);
	return true;
}

#endif
