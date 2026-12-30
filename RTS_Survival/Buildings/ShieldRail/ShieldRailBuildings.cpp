// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailBuildings.h"

#include "Magazine/ShieldRailMagazineLayout.h"

#include "Misc/Paths.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"

FString FShieldRailBuilding::GetClassPath() const
{
	const FString AssetPath(Asset);
	return FString::Printf(TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/%s.%s_C"), *AssetPath,
	                       *FPaths::GetCleanFilename(AssetPath));
}

FString FShieldRailBuilding::GetLoadPath() const
{
	const FString Folder = FPaths::GetPath(Asset);
	const FString Mesh = TEXT("SM_RailLoad_") + FPaths::GetCleanFilename(Folder);
	return FString::Printf(TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/%s/%s.%s"), *Folder, *Mesh, *Mesh);
}

FBox2D FShieldRailBuilding::GetPlate() const
{
	using namespace ShieldRailBuildings;
	FBox2D Plate(FootprintCentre - FootprintHalf - FVector2D(PlateMargin), FootprintCentre + FootprintHalf + FVector2D(PlateMargin));
	constexpr double ExtraForStrip = StripMargin - PlateMargin;
	const int32 Axis = StripSide % 2;
	if (StripSide < 2)
	{
		Plate.Max[Axis] += ExtraForStrip;
	}
	else
	{
		Plate.Min[Axis] -= ExtraForStrip;
	}
	return Plate;
}

FShieldRailRegion FShieldRailBuilding::MakeRegion(
	const int32 RegionId, const FVector2D& ActorLocation, const double ActorYawDegrees) const
{
	const FBox2D Plate = GetPlate();
	FShieldRailRegion Region;
	Region.Id = RegionId;
	Region.Centre = ActorLocation + Plate.GetCenter().GetRotated(ActorYawDegrees);
	Region.YawDegrees = ActorYawDegrees;
	Region.HalfExtent = Plate.GetExtent();
	Region.BuildingCentre = FootprintCentre - Plate.GetCenter();
	Region.BuildingHalfExtent = FootprintHalf;
	Region.SpurLength = SpurLength;
	Region.SpurOffset = SpurLength > 0.0 ? -Plate.GetCenter().Y : 0.0;
	Region.SecondSpur = SecondSpur;
	Region.bHasSupplyLine = GetHasSupplyLine();
	return Region;
}

FVector2D FShieldRailBuilding::GetActorLocation(const FVector2D& PlateCentre, const double ActorYawDegrees) const
{
	return PlateCentre - GetPlate().GetCenter().GetRotated(ActorYawDegrees);
}

const TArray<FShieldRailBuilding>& ShieldRailBuildings::GetAll()
{
	using EType = EBuildingExpansionType;
	constexpr double SpurLength = 1120.0;
	// The footprints are the bounds of the meshes, measured on the Blueprints without plateau.
	static const TArray<FShieldRailBuilding> Buildings = {
		{EType::BTX_RusBarracks, TEXT("RusBuildings/Rus_Building_Barracks"), {-75.0, 0.0}, {625.0, 450.0}, 2},
		{EType::BTX_RusFactory, TEXT("RusBuildings/Rus_Building_Factory"), {273.0, -181.0}, {1200.0, 1480.0}, 2},
		// With the crane platform. Harvesters dock past the open side.
		{EType::BTX_RusIndustrialRefinery, TEXT("RusBuildings/SovietRefinery/Rus_Building_SovietRefinery_G2"),
		 {1372.0, 75.0}, {2130.0, 1085.0}, 3},
		// Its track runs right through: the supply train comes in from the edge of the map, and the spur is the other half.
		{EType::BTX_RusResearchCenter, TEXT("RusBuildings/RailDishDrum/Rus_Building_RailDishDrum"),
		 {305.0, 0.0}, {1600.0, 1250.0}, 2, 2255.0},
		{EType::BTX_RusAssemblyYard, TEXT("RusBuildings/AssemblyYard/Rus_Building_AssemblyYard"),
		 {165.0, 0.0}, {2200.0, 1625.0}, 2},
		// With room for its boom.
		{EType::BTX_RusConstructionCrane, TEXT("RusBuildings/ConstructionCrane/Rus_Bxp_ConstructionCrane"),
		 {0.0, 200.0}, {650.0, 850.0}, 3},
		{EType::BTX_RusColdMortar, TEXT("RusBuildings/ColdMortar/Rus_Bxp_ColdMortar"), {0.0, 0.0}, {1115.0, 555.0}, 3},
		{EType::BTX_RusAirDropField, TEXT("RusBuildings/AirDropField/Rus_Bxp_AirDropField"),
		 {1157.0, 0.0}, {2000.0, 1055.0}, 3},
		// With the fuel crane, the barrels and the bay of the truck, as in the skirmish planner.
		{EType::BTX_RusFuelDepot, TEXT("RusBunkers/Rus_BXP_FuelDepot"), {-250.0, -400.0}, {1050.0, 1200.0}, 2},
		// The heavy guns: an ammunition car comes in over the strip and stops at the buffer, see ShieldRailSpur. Their origin
		// is the middle of the plate in X and the line of the track in Y.
		{EType::BTX_RusRailTurret180, TEXT("RusBuildings/RailDefenses/Turret180/Rus_Bxp_RailTurret180"),
		 {305.0, 0.0}, {945.0, 950.0}, 2, SpurLength, true},
		{EType::BTX_RusRailB4Mound, TEXT("RusBuildings/RailDefenses/B4Mound/Rus_Bxp_RailB4Mound"),
		 {305.0, 0.0}, {1125.0, 790.0}, 2, SpurLength, true},
		{EType::BTX_RusRailKatyusha, TEXT("RusBuildings/RailDefenses/KatyushaTurret/Rus_Bxp_RailKatyusha"),
		 {305.0, -50.0}, {1095.0, 1000.0}, 2, SpurLength, true},
		{EType::BTX_RusRailBarrelThrower, TEXT("RusBuildings/RailDefenses/BarrelThrower/Rus_Bxp_RailBarrelThrower"),
		 {305.0, 0.0}, {1445.0, 1050.0}, 2, SpurLength, true},
		// Its origin is the middle of the turntable and of the plate; the train leaves over the spur, or over the second one
		// where the loop runs along that edge too.
		{EType::BTX_RusRailRoundhouse, TEXT("RusBuildings/RailRoundhouse/Rus_Bxp_RailRoundhouse"),
		 {305.0, 0.0}, {1345.0, 1650.0}, 2, 1380.0, false, {FVector2D(0.0, 620.0), 90.0, 1380.0, true}},
		// With the lane of the harvesters; its crane reaches over the strip, see ShieldRailCraneYardLayout.
		{EType::BTX_RusRailCraneYard, TEXT("RusBuildings/RailCraneYard/Rus_Bxp_RailCraneYard"),
		 {0.0, 40.0}, {1100.0, 730.0}, 3},
		// Carts are filled on its dead end, see ShieldRailMagazineLayout; the bunker lies beside the track.
		{EType::BTX_RusRailMagazine, TEXT("RusBuildings/RailMagazine/Rus_Bxp_RailMagazine"),
		 {305.0, -600.0}, {995.0, 1100.0}, 2, ShieldRailMagazineLayout::SpurLength},
		{EType::BTX_RusRailGunWorks, TEXT("RusBuildings/RailGunWorks/Rus_Bxp_RailGunWorks"), {-7.0, -16.0}, {985.0, 702.0}, 2},
		{EType::BTX_RusRailGuardsHouse, TEXT("RusBuildings/RailGuardsHouse/Rus_Bxp_RailGuardsHouse"), {0.0, 0.0}, {800.0, 700.0}, 2}
	};
	return Buildings;
}

bool FShieldRailBuilding::GetHasOwnAmmoCar() const
{
	return GetHasSpur() && not GetHasSupplyLine() && Type != EBuildingExpansionType::BTX_RusRailMagazine &&
		Type != EBuildingExpansionType::BTX_RusRailRoundhouse;
}

bool FShieldRailBuilding::GetHasSupplyLine() const
{
	return Type == EBuildingExpansionType::BTX_RusResearchCenter;
}

const FShieldRailBuilding* ShieldRailBuildings::Find(const EBuildingExpansionType Type)
{
	return GetAll().FindByPredicate([Type](const FShieldRailBuilding& Building) { return Building.Type == Type; });
}

const FShieldRailBuilding& ShieldRailBuildings::GetEmptyPlate()
{
	static const FShieldRailBuilding Plate =
		{EBuildingExpansionType::BTX_RusRailPlate, TEXT(""), {0.0, 0.0}, {950.0, 950.0}, 2};
	return Plate;
}

FShieldRailRegion ShieldRailBuildings::MakeHQRegion(
	const int32 RegionId, const FVector2D& Location, const double YawDegrees)
{
	FShieldRailRegion Region;
	Region.Id = RegionId;
	Region.Centre = Location;
	Region.YawDegrees = YawDegrees;
	Region.HalfExtent = HQHalfExtent;
	Region.bIsHQ = true;
	return Region;
}
