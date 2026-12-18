#include "SkirmishFuelDepot.h"

#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "SkirmishSiteChecks.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Missions/MissionProps/FuelDelivery/FuelDeliveryDepotComponent.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace SkirmishFuelDepotPrivate
{
	// Trucks appear this far inside the playable edge.
	constexpr double EdgeInset = 1500.;
	// Points tried on one bearing, stepping in from the edge towards the base (a cliff or the sea at the very edge).
	constexpr double InwardStep = 2500.;
	constexpr int32 StepsPerBearing = 4;
	// Bearings tried, in degrees off the line from the map centre through the base: straight behind it first.
	constexpr double BearingOffsets[] = {0., 30., -30., 60., -60., 90., -90.};
	// Closer to the depot than this the truck would appear in plain sight inside the base.
	constexpr double MinRouteDistance = 6000.;
	const FVector2D TruckFootprint(350., 150.);
	const FVector NavProjectionExtent(300., 300., 500.);

	struct FPlayableSquare
	{
		FVector2D Centre;
		double HalfExtent;
	};

	TOptional<FPlayableSquare> GetPlayableSquare(const UWorld& World)
	{
		const AFowManager* const FowManager = FRTS_Statics::GetFowManager(&World);
		if (not IsValid(FowManager) || FowManager->GetMapExtent() <= 0.f)
		{
			return {};
		}
		return FPlayableSquare{FVector2D(FowManager->GetActorLocation()), FowManager->GetMapExtent()};
	}

	/** @return A clear, navigable spot at Candidate with a full path to Goal, facing the goal; unset otherwise. */
	TOptional<FTransform> TryTruckHome(UWorld& World, const FVector2D& Candidate, const FVector& Goal,
	                                   double& OutPathLength)
	{
		FHitResult Hit;
		if (not SkirmishSiteChecks::TraceGround(World, FVector(Candidate, Goal.Z), Hit))
		{
			return {};
		}
		const FRotator Heading(0., (Goal - Hit.ImpactPoint).GetSafeNormal2D().Rotation().Yaw, 0.);
		if (not SkirmishSiteChecks::IsSiteClear(World, FTransform(Heading, Hit.ImpactPoint), TruckFootprint,
		                                        {Hit.GetActor()}))
		{
			return {};
		}
		const UNavigationSystemV1* const Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		FNavLocation Projected;
		if (not IsValid(Nav) || not Nav->ProjectPointToNavigation(Hit.ImpactPoint, Projected, NavProjectionExtent))
		{
			return {};
		}
		const UNavigationPath* const Path = UNavigationSystemV1::FindPathToLocationSynchronously(
			&World, Projected.Location, Goal);
		if (not IsValid(Path) || not Path->IsValid() || Path->IsPartial())
		{
			return {};
		}
		OutPathLength = Path->GetPathLength();
		return FTransform(Heading, Projected.Location);
	}

	TOptional<FTransform> TryBearing(UWorld& World, const FPlayableSquare& Square, const FVector& BaseHome,
	                                 const FVector2D& Bearing, const FVector& Goal, const double BearingOffset)
	{
		const TOptional<FVector2D> Edge = SkirmishFuelDepot::GetEdgePoint(Square.Centre, Square.HalfExtent,
		                                                                  FVector2D(BaseHome), Bearing, EdgeInset);
		if (not Edge.IsSet())
		{
			return {};
		}
		for (int32 Step = 0; Step < StepsPerBearing; ++Step)
		{
			const FVector2D Candidate = Edge.GetValue() - Bearing * (InwardStep * Step);
			if (FVector2D::Distance(Candidate, FVector2D(Goal)) < MinRouteDistance)
			{
				return {};
			}
			double PathLength = 0.;
			const TOptional<FTransform> Home = TryTruckHome(World, Candidate, Goal, PathLength);
			if (Home.IsSet())
			{
				UE_LOG(LogTemp, Display, TEXT("SKIRMISH_FUEL_DEPOT_ROUTE home=%s bearing_offset=%.0f step=%d "
					       "path_length=%.0f straight=%.0f"), *Home->GetLocation().ToCompactString(), BearingOffset, Step,
				       PathLength, FVector::Dist2D(Home->GetLocation(), Goal));
				return Home;
			}
		}
		return {};
	}

	TOptional<FTransform> FindTruckHome(const UFuelDeliveryDepotComponent& Depot, const FVector& BaseHome)
	{
		UWorld* const World = Depot.GetWorld();
		const AActor* const Building = Depot.GetOwner();
		const TOptional<FVector> Goal = Depot.GetTruckRouteGoal();
		const TOptional<FPlayableSquare> Square = World != nullptr ? GetPlayableSquare(*World) : TOptional<FPlayableSquare>();
		if (not IsValid(Building) || not Goal.IsSet() || not Square.IsSet())
		{
			UE_LOG(LogTemp, Display, TEXT("SKIRMISH_FUEL_DEPOT_ROUTE none building=%s goal=%d map=%d (keeps the last home)"),
			       *GetNameSafe(Building), Goal.IsSet(), Square.IsSet());
			return {};
		}
		FVector2D Away = (FVector2D(BaseHome) - Square->Centre).GetSafeNormal();
		if (Away.IsNearlyZero())
		{
			// A base in the map centre: behind the depot.
			Away = -FVector2D(Building->GetActorForwardVector()).GetSafeNormal();
		}
		for (const double Offset : BearingOffsets)
		{
			const TOptional<FTransform> Home = TryBearing(*World, Square.GetValue(), BaseHome, Away.GetRotated(Offset),
			                                              Goal.GetValue(), Offset);
			if (Home.IsSet())
			{
				return Home;
			}
		}
		UE_LOG(LogTemp, Display, TEXT("SKIRMISH_FUEL_DEPOT_ROUTE none building=%s no reachable map edge (keeps the last "
			       "home)"), *GetNameSafe(Building));
		return {};
	}
}

TOptional<FVector2D> SkirmishFuelDepot::GetEdgePoint(const FVector2D& MapCentre, const double HalfExtent,
                                                     const FVector2D& Origin, const FVector2D& Direction,
                                                     const double Inset)
{
	if (Direction.IsNearlyZero() || HalfExtent <= 0.)
	{
		return {};
	}
	const auto DistanceToSide = [](const double Start, const double Step, const double Low, const double High)
	{
		if (FMath::IsNearlyZero(Step))
		{
			return TNumericLimits<double>::Max();
		}
		return ((Step > 0. ? High : Low) - Start) / Step;
	};
	const double ToEdge = FMath::Min(
		DistanceToSide(Origin.X, Direction.X, MapCentre.X - HalfExtent, MapCentre.X + HalfExtent),
		DistanceToSide(Origin.Y, Direction.Y, MapCentre.Y - HalfExtent, MapCentre.Y + HalfExtent));
	const double Along = ToEdge - Inset;
	if (Along <= 0.)
	{
		return {};
	}
	return Origin + Direction * Along;
}

void SkirmishFuelDepot::Establish(ABuildingExpansion& Depot, const FVector& BaseHome)
{
	UFuelDeliveryDepotComponent* const DepotComponent = Depot.FindComponentByClass<UFuelDeliveryDepotComponent>();
	if (not IsValid(DepotComponent))
	{
		UE_LOG(LogTemp, Warning, TEXT("SKIRMISH_FUEL_DEPOT building=%s has no FuelDeliveryDepot component: no trucks"),
		       *Depot.GetName());
		return;
	}
	DepotComponent->ConfigureAutonomousSupply([BaseHome](const UFuelDeliveryDepotComponent& Self)
	{
		return SkirmishFuelDepotPrivate::FindTruckHome(Self, BaseHome);
	});
	UE_LOG(LogTemp, Display, TEXT("SKIRMISH_FUEL_DEPOT ready building=%s at=%s"), *Depot.GetName(),
	       *Depot.GetActorLocation().ToCompactString());
}
