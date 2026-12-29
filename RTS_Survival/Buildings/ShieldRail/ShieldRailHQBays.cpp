// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailHQBays.h"

#include "GameFramework/Actor.h"
#include "ShieldRailHQBay.h"

#include "Misc/Paths.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Navigation/VehicleNavFootprint/RTSVehicleNavFootprintGeometry.h"

namespace ShieldRailHQBaysPrivate
{
	// A tank stands with its middle in the bay; what is blocked behind it, grown by 200 cm, stays off its rear.
	constexpr double LaneBehindMiddle = 500.0;
	// Over the edge of the plate and the track along it.
	constexpr double LaneBeforeMiddle = 1700.0;
	constexpr float LaneHalfWidth = 400.f;
}

FString FShieldRailHQBayPlace::GetClassPath() const
{
	const FString Path = FString(TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/")) + Asset;
	return Path + TEXT(".") + FPaths::GetCleanFilename(Path) + TEXT("_C");
}

FTransform FShieldRailHQBayPlace::GetSite(const FTransform& Building) const
{
	const FTransform Frame(Building.GetRotation(), Building.GetLocation());
	return FTransform(FRotator(0.0, YawDegrees, 0.0), Middle) * Frame;
}

FRTSNavKeepClearLane FShieldRailHQBayPlace::GetWayIn(const FTransform& Building) const
{
	using namespace ShieldRailHQBaysPrivate;
	const FTransform Site = GetSite(Building);
	FRTSNavKeepClearLane Lane;
	Lane.Start = FVector2D(Site.TransformPosition(FVector(-LaneBehindMiddle, 0.0, 0.0)));
	Lane.End = FVector2D(Site.TransformPosition(FVector(LaneBeforeMiddle, 0.0, 0.0)));
	Lane.HalfWidth = LaneHalfWidth;
	return Lane;
}

const TArray<FShieldRailHQBayPlace>& ShieldRailHQBays::GetPlaces()
{
	using EType = EBuildingExpansionType;
	static const TArray<FShieldRailHQBayPlace> Places = {
		{EType::BTX_RusRailRepairBay, TEXT("RusBuildings/RailRepairBay/Rus_Bxp_RailRepairBay"),
		 FVector(1320.0, -1380.0, 12.0), -90.0, FVector2D(1100.0, 1200.0), true},
		{EType::BTX_RusRailMedBay, TEXT("RusBuildings/RailMedBay/Rus_Bxp_RailMedBay"),
		 FVector(-100.0, -1530.0, 12.0), -90.0, FVector2D(800.0, 900.0), false}
	};
	return Places;
}

const FShieldRailHQBayPlace* ShieldRailHQBays::Find(const EBuildingExpansionType Type)
{
	return GetPlaces().FindByPredicate([Type](const FShieldRailHQBayPlace& Place) { return Place.Type == Type; });
}

IShieldRailHQBay* ShieldRailHQBays::FindWorks(const AActor& Building)
{
	for (UActorComponent* Component : Building.GetComponents())
	{
		if (IShieldRailHQBay* Bay = Cast<IShieldRailHQBay>(Component))
		{
			return Bay;
		}
	}
	return nullptr;
}

bool ShieldRailHQBays::GetIsServing(const AActor& Building)
{
	const IShieldRailHQBay* Bay = FindWorks(Building);
	return Bay != nullptr && Bay->GetIsWorking();
}

TArray<FRTSNavKeepClearLane> ShieldRailHQBays::GetWaysIn(const FTransform& Building)
{
	TArray<FRTSNavKeepClearLane> Lanes;
	for (const FShieldRailHQBayPlace& Place : GetPlaces())
	{
		if (Place.bTakesVehicles)
		{
			Lanes.Add(Place.GetWayIn(Building));
		}
	}
	return Lanes;
}

TArray<FRTSNavKeepClearLane> ShieldRailHQBays::GetWayIntoBay(const EBuildingExpansionType Type, const FTransform& Bay)
{
	const FShieldRailHQBayPlace* Place = Find(Type);
	if (Place == nullptr || not Place->bTakesVehicles)
	{
		return {};
	}
	FShieldRailHQBayPlace AtOrigin = *Place;
	AtOrigin.Middle = FVector::ZeroVector;
	AtOrigin.YawDegrees = 0.0;
	return {AtOrigin.GetWayIn(Bay)};
}
