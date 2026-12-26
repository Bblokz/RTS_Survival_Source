#include "CoopVehicleRescue.h"

#include "AIController.h"
#include "EngineUtils.h"
#include "NavFilters/NavigationQueryFilter.h"
#include "NavigationSystem.h"
#include "NavMesh/RecastNavMesh.h"
#include "RTS_Survival/Enemy/BattalionMuster/EnemyBattalionMuster.h"
#include "RTS_Survival/Enemy/TrainingAndUnitCreation/EnemyBuildingTrainer/EnemyTrainedUnitStandSpots.h"
#include "RTS_Survival/Navigation/RTSNavigationHelpers/FRTSNavigationHelpers.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/PathFollowingComponent/TrackPathFollowingComponent.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleAvoidanceSubsystem.h"

namespace CoopVehicleRescue
{
	struct FGround
	{
		UNavigationSystemV1& Navigation;
		const ANavigationData& Data;
		const UObject* Asker;
		FSharedConstNavQueryFilter Filter;

		bool Project(const FVector& Point, const FVector& Extent, FVector& Out) const
		{
			FNavLocation Spot;
			if (not Navigation.ProjectPointToNavigation(Point, Spot, Extent, &Data, Filter))
			{
				return false;
			}
			Out = Spot.Location;
			return true;
		}

		FNavPathSharedPtr Path(const FVector& From, const FVector& To) const
		{
			FPathFindingQuery Query(Asker, Data, From, To, Filter);
			Query.SetAllowPartialPaths(true);
			const FPathFindingResult Result = Navigation.FindPathSync(Query);
			if (not Result.IsSuccessful() || not Result.Path.IsValid())
			{
				return nullptr;
			}
			FRTSNavigationHelpers::ContinueSearchLimitedPath(Navigation, Query, *Result.Path);
			return Result.Path;
		}

		bool Leads(const FVector& From, const FVector& To) const
		{
			const FNavPathSharedPtr Way = Path(From, To);
			return Way.IsValid() && not Way->IsPartial();
		}
	};

	// Goals can lie in the navmesh hole of an HQ or under an obstacle.
	const FVector GoalExtent(3000., 3000., 1500.);

	bool Place(ATankMaster& Tank, const FVector& From, const FVector& Spot)
	{
		// Lifted a little, or the tracks start inside a slope.
		constexpr double Lift = 40.;
		const FVector Centre = Spot + (Tank.GetActorLocation() - From) + FVector::UpVector * Lift;
		const auto* Vehicles = Tank.GetWorld()->GetSubsystem<URTSVehicleAvoidanceSubsystem>();
		if (IsValid(Vehicles) && not Vehicles->GetIsLocationFreeForVehicle(Centre, &Tank))
		{
			return false;
		}
		const FRotator Upright(0., Tank.GetActorRotation().Yaw, 0.);
		return FCoopVehicleRescue::Move(Tank, Centre, Upright);
	}

	/** @brief Past whatever holds it: the first free place further along its own way. */
	bool StepOn(ATankMaster& Tank, const FGround& Ground, const FVector& From, const FNavigationPath& Way)
	{
		constexpr double Nearest = 800.;
		constexpr double Farthest = 3000.;
		constexpr double Step = 200.;
		const TArray<FNavPathPoint>& Points = Way.GetPathPoints();
		double Passed = 0.;
		double Next = Nearest;
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			const FVector& Start = Points[Index - 1].Location;
			const FVector& End = Points[Index].Location;
			const double Length = FVector::Dist(Start, End);
			for (; Next <= FMath::Min(Farthest, Passed + Length); Next += Step)
			{
				FVector Spot;
				const FVector Wanted = FMath::Lerp(Start, End, (Next - Passed) / FMath::Max(Length, 1.));
				if (Ground.Project(Wanted, FVector(100., 100., 300.), Spot) && Place(Tank, From, Spot))
				{
					return true;
				}
			}
			Passed += Length;
		}
		return false;
	}

	/** @brief Out of a dead end, like the bed of the Spree: the nearest ground around it with a way to the goal. */
	bool ClimbOut(ATankMaster& Tank, const FGround& Ground, const FVector& From, const FVector& Goal, const int32 Try,
	              const double MinHeight = -UE_BIG_NUMBER)
	{
		constexpr int32 Directions = 8;
		constexpr int32 Rings = 6;
		constexpr double RingStep = 700.;
		// Each search costs time on the game thread; the next try goes on where this one stopped, then all over again.
		constexpr int32 SearchesPerTry = 12;
		constexpr int32 Rounds = Directions * Rings / SearchesPerTry;
		const FVector Extent(150., 150., 1200.);
		int32 Skip = (Try % Rounds) * SearchesPerTry;
		int32 Searches = 0;
		for (int32 Index = 0; Index < Directions * Rings && Searches < SearchesPerTry; ++Index)
		{
			const double Radius = RingStep * (1 + Index / Directions);
			const FVector Offset = FRotator(0., 360. * (Index % Directions) / Directions, 0.).Vector() * Radius;
			FVector Spot;
			if (not Ground.Project(From + Offset, Extent, Spot) || Spot.Z < MinHeight || Skip-- > 0)
			{
				continue;
			}
			++Searches;
			if (Ground.Leads(Spot, Goal) && Place(Tank, From, Spot))
			{
				return true;
			}
		}
		return false;
	}

	const ANavigationData* FindHeavyTankData(UWorld& World)
	{
		static const FName Agent(TEXT("HeavyTank"));
		for (TActorIterator<ARecastNavMesh> Mesh(&World); Mesh; ++Mesh)
		{
			if (Mesh->GetConfig().Name == Agent)
			{
				return *Mesh;
			}
		}
		return nullptr;
	}
}

void FCoopVehicleRescue::KeepClearOfParked(const AActor& Unit)
{
	const auto* Tank = Cast<ATankMaster>(&Unit);
	const auto* Controller = Tank ? Cast<AAIController>(Tank->GetController()) : nullptr;
	auto* Follower = Controller ? Cast<UTrackPathFollowingComponent>(Controller->GetPathFollowingComponent()) : nullptr;
	if (IsValid(Follower))
	{
		Follower->SetIsKeepingClearOfStandingHulls(true);
	}
}

bool FCoopVehicleRescue::Move(AActor& Vehicle, const FVector& Location, const FRotator& Rotation)
{
	// ResetPhysics leaves the simulated bodies of a skeletal mesh behind, and they pull the vehicle straight back.
	return Vehicle.SetActorLocationAndRotation(Location, Rotation, false, nullptr, ETeleportType::TeleportPhysics);
}

const TCHAR* FCoopVehicleRescue::Free(ATankMaster& Tank, const FVector& Goal, const bool bStepOn, const int32 Try)
{
	using namespace CoopVehicleRescue;
	auto* Navigation = UNavigationSystemV1::GetCurrent(Tank.GetWorld());
	auto* Controller = Cast<AAIController>(Tank.GetController());
	const auto* Data = EnemyTrainedUnitStandSpots::GetNavDataForUnit(Tank.GetWorld(), &Tank);
	if (not IsValid(Navigation) || not IsValid(Controller) || not IsValid(Data))
	{
		return TEXT("no_navigation");
	}
	const FGround Ground{*Navigation, *Data, Controller, UNavigationQueryFilter::GetQueryFilter(*Data, Controller,
		Controller->GetDefaultNavigationFilterClass())};
	const FVector From = Tank.GetNavAgentLocation();
	FVector Start;
	FVector End;
	if (not Ground.Project(Goal, GoalExtent, End))
	{
		return TEXT("no_goal");
	}
	const bool bOnGround = Ground.Project(From, FVector(200., 200., 300.), Start);
	const FNavPathSharedPtr Way = bOnGround ? Ground.Path(Start, End) : nullptr;
	// A closed gate also cuts a way short, but far ahead: then the tank can still drive up to it.
	constexpr double DeadEndCm = 1500.;
	const bool bDeadEnd = not Way.IsValid()
		|| (Way->IsPartial() && FVector::Dist2D(Way->GetEndLocation(), Start) < DeadEndCm);
	if (bDeadEnd)
	{
		return ClimbOut(Tank, Ground, From, End, Try) ? TEXT("climbed_out") : TEXT("dead_end");
	}
	if (not bStepOn)
	{
		return TEXT("way_open");
	}
	return StepOn(Tank, Ground, From, *Way) ? TEXT("stepped_on") : TEXT("hemmed_in");
}

bool FCoopVehicleRescue::LiftOut(ATankMaster& Tank, const FVector& Goal, const double MinHeight, const int32 Try)
{
	using namespace CoopVehicleRescue;
	auto* Navigation = UNavigationSystemV1::GetCurrent(Tank.GetWorld());
	auto* Controller = Cast<AAIController>(Tank.GetController());
	const auto* Data = EnemyTrainedUnitStandSpots::GetNavDataForUnit(Tank.GetWorld(), &Tank);
	if (not IsValid(Navigation) || not IsValid(Controller) || not IsValid(Data))
	{
		return false;
	}
	const FGround Ground{*Navigation, *Data, Controller, UNavigationQueryFilter::GetQueryFilter(*Data, Controller,
		Controller->GetDefaultNavigationFilterClass())};
	FVector End;
	return Ground.Project(Goal, GoalExtent, End)
		&& ClimbOut(Tank, Ground, Tank.GetNavAgentLocation(), End, Try, MinHeight);
}

FVector FCoopVehicleRescue::FindMusterSpawn(AEnemyBattalionMuster& Muster)
{
	using namespace CoopVehicleRescue;
	const FVector Plain = Muster.GetNextSpawnLocation();
	UWorld* World = Muster.GetWorld();
	auto* Navigation = UNavigationSystemV1::GetCurrent(World);
	const auto* Data = World ? FindHeavyTankData(*World) : nullptr;
	if (not IsValid(Navigation) || not IsValid(Data) || Muster.SpawnPoints.IsEmpty())
	{
		return Plain;
	}
	const FGround Ground{*Navigation, *Data, &Muster, Data->GetDefaultQueryFilter()};
	FVector Goal;
	if (not Ground.Project(Muster.GetActorTransform().TransformPosition(Muster.MusterPoint), GoalExtent, Goal))
	{
		return Plain;
	}
	// First the point itself, then around it; never far, so the tanks still appear on the quay.
	constexpr int32 Directions = 8;
	constexpr double Spread = 900.;
	constexpr double TankRadius = 450.;
	const FVector Extent(300., 300., 200.);
	const FVector Point = Muster.GetActorTransform().TransformPosition(Muster.SpawnPoints[0]);
	const auto* Vehicles = World->GetSubsystem<URTSVehicleAvoidanceSubsystem>();
	for (int32 Index = 0; Index <= Directions; ++Index)
	{
		const FVector Offset = Index == 0 ? FVector::ZeroVector
			: FRotator(0., 360. * Index / Directions, 0.).Vector() * Spread;
		FVector Spot;
		if (Ground.Project(Point + Offset, Extent, Spot)
			&& (not IsValid(Vehicles) || Vehicles->GetIsLocationFreeOfVehicles(Spot, TankRadius, nullptr))
			&& Ground.Leads(Spot, Goal))
		{
			return Spot;
		}
	}
	return Plain;
}
