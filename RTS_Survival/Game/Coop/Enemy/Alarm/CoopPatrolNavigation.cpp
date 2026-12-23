#include "../Policy/CoopEnemyPolicy.h"
#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "NavigationSystem.h"
#include "NavigationData.h"
#include "NavFilters/NavigationQueryFilter.h"
#include "RTS_Survival/Enemy/TrainingAndUnitCreation/EnemyBuildingTrainer/EnemyTrainedUnitStandSpots.h"
#include "RTS_Survival/Navigation/RTSNavigationHelpers/FRTSNavigationHelpers.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace CoopPatrolNavigation
{
	struct FSearch
	{
		UNavigationSystemV1& Navigation;
		const ANavigationData& Data;
		AAIController& Controller;
		FSharedConstNavQueryFilter Filter;
		TArray<FVector> Goals;

		bool AddGoal(const FVector& Point)
		{
			// Like SkirmishSiteChecks::FindStagedPath, allow for an HQ's footprint at the destination only.
			FNavLocation Goal;
			if (not Navigation.ProjectPointToNavigation(Point, Goal, FVector(3000., 3000., 1500.), &Data, Filter))
			{
				return false;
			}
			Goals.AddUnique(Goal.Location);
			return true;
		}

		bool Connected(const FVector& Start) const
		{
			for (const FVector& Goal : Goals)
			{
				FPathFindingQuery Query(&Controller, Data, Start, Goal, Filter);
				Query.SetAllowPartialPaths(true);
				const auto Result = Navigation.FindPathSync(Query);
				if (not Result.IsSuccessful() || not Result.Path.IsValid())
				{
					return false;
				}
				FRTSNavigationHelpers::ContinueSearchLimitedPath(Navigation, Query, *Result.Path);
				if (Result.Path->IsPartial())
				{
					return false;
				}
			}
			return true;
		}

		bool ValidStart(const FVector& Feet, const TCHAR*& Reason) const
		{
			FNavLocation Start;
			const FVector Tight(2., 2., 65.);
			if (not Navigation.ProjectPointToNavigation(Feet, Start, Tight, &Data, Filter))
			{
				Reason = TEXT("projection");
				if (Navigation.ProjectPointToNavigation(Feet, Start, Tight, &Data))
				{
					Reason = TEXT("filter");
				}
				else if (Navigation.ProjectPointToNavigation(Feet, Start, FVector(2., 2., 1500.), &Data, Filter))
				{
					Reason = TEXT("height");
				}
				return false;
			}
			Reason = TEXT("path");
			return Connected(Start.Location);
		}

		bool TryPlace(ASquadUnit& Soldier, const UCapsuleComponent& Capsule, const FVector& Probe) const
		{
			FNavLocation Start;
			// Deep enough to bring a soldier down from a roof or a crate stack (about 3 m in Coop_Berlin).
			const FVector Extent(145., 145., 500.);
			if (not Navigation.ProjectPointToNavigation(Probe, Start, Extent, &Data, Filter))
			{
				return false;
			}
			const FVector Centre = Start.Location + FVector::UpVector * (Capsule.GetScaledCapsuleHalfHeight() + 3.);
			const FCollisionQueryParams Params(SCENE_QUERY_STAT(CoopPatrolPlacement), false, &Soldier);
			if (Soldier.GetWorld()->OverlapBlockingTestByChannel(Centre, FQuat::Identity,
				Capsule.GetCollisionObjectType(), Capsule.GetCollisionShape(), Params,
				FCollisionResponseParams(Capsule.GetCollisionResponseToChannels())))
			{
				return false;
			}
			return Connected(Start.Location)
				&& Soldier.SetActorLocation(Centre, false, nullptr, ETeleportType::TeleportPhysics);
		}
	};

	bool Place(ASquadUnit& Soldier, const TArray<FVector>& Goals, const bool bRetreat, const TCHAR*& Reason)
	{
		auto* Navigation = UNavigationSystemV1::GetCurrent(Soldier.GetWorld());
		auto* Controller = Cast<AAIController>(Soldier.GetController());
		const auto* Capsule = Soldier.GetCapsuleComponent();
		if (not IsValid(Navigation) || not IsValid(Controller) || not IsValid(Capsule))
		{
			return false;
		}
		const auto* Data = EnemyTrainedUnitStandSpots::GetNavDataForUnit(Soldier.GetWorld(), &Soldier);
		if (not IsValid(Data))
		{
			return false;
		}
		const auto Filter = UNavigationQueryFilter::GetQueryFilter(*Data, Controller,
			Controller->GetDefaultNavigationFilterClass());
		FSearch Search{*Navigation, *Data, *Controller, Filter, {}};
		for (const FVector& Goal : Goals)
		{
			if (not Search.AddGoal(Goal))
			{
				Reason = TEXT("goal");
				return false;
			}
		}
		const FVector Feet = Soldier.GetActorLocation() - FVector::UpVector * Capsule->GetScaledCapsuleHalfHeight();
		if (Search.ValidStart(Feet, Reason) || Search.TryPlace(Soldier, *Capsule, Feet))
		{
			return true;
		}
		// Probe beyond the nearest polygon too, since that can be the very island we need to leave.
		constexpr int32 Directions = 8;
		const int32 Rings = bRetreat ? 1 : 3;
		for (int32 Index = 0; Index < Directions * Rings; ++Index)
		{
			const double Radius = 180. * (1 + Index / Directions);
			const FVector Offset = FRotator(0., 360. * (Index % Directions) / Directions, 0.).Vector() * Radius;
			if (Search.TryPlace(Soldier, *Capsule, Feet + Offset))
			{
				return true;
			}
		}
		return false;
	}

	void Validate(ASquadUnit& Soldier, const TArray<FVector>& Goals, const bool bRetreat)
	{
		const FVector Old = Soldier.GetActorLocation();
		const TCHAR* Reason = TEXT("setup");
		const bool bReachable = Place(Soldier, Goals, bRetreat, Reason);
		const FVector NewLocation = Soldier.GetActorLocation();
		if (not bReachable || not NewLocation.Equals(Old))
		{
			UE_LOG(LogTemp, Warning, TEXT("RTS_COOP_SOLDIER_NAV phase=%s result=%s name=%s old=%s new=%s reason=%s"),
				bRetreat ? TEXT("retreat") : TEXT("spawn"), bReachable ? TEXT("corrected") : TEXT("unreachable"),
				*Soldier.GetName(), *Old.ToString(), *NewLocation.ToString(), Reason);
		}
	}
}

void FCoopEnemyPolicy::PreparePatrol(AActor* Unit, const bool bDelivered)
{
	auto* Squad = Cast<ASquadController>(Unit);
	const auto* Claim = M_Claims.Find(Unit);
	if (not IsValid(Squad) || not Claim || not Quiet()
		|| (Claim->Issuer != ECoopIssuer::FixedPost && Claim->Issuer != ECoopIssuer::ScriptPatrol))
	{
		return;
	}
	if (bDelivered)
	{
		// ReleaseBatch owns the first order. The shared spawn timer would send an idle post back to the raw anchor.
		Squad->SetSpawnRallyOrder([](ASquadController&)
		{
			return true;
		});
	}
	if (Squad->GetIsSquadFullyLoadedAndInitialized())
	{
		PlacePatrol(Squad);
		return;
	}
	Squad->OnSquadFullyLoaded.AddSP(AsShared(), &FCoopEnemyPolicy::PlacePatrol);
}

void FCoopEnemyPolicy::PlacePatrol(ASquadController* Squad)
{
	if (not bM_Running || not Watched(Squad))
	{
		return;
	}
	const auto* Claim = M_Claims.Find(Squad);
	TArray<FVector> Goals = {M_Map.Home.GetLocation(), M_Map.Fallback.RallyLocation};
	const auto* Source = M_Map.Sources.FindByPredicate([Claim](const FCoopSourceSpec& Spec)
	{
		return Spec.Id == Claim->Source;
	});
	if (Source && not Source->Movement.Waypoints.IsEmpty() && Claim->Issuer == ECoopIssuer::ScriptPatrol)
	{
		const FVector Origin = Squad->GetActorLocation();
		double Best = TNumericLimits<double>::Max();
		FVector Entry = Origin;
		for (const FVector& Point : Source->Movement.Waypoints)
		{
			const double Distance = FVector::DistSquared2D(Origin, Point);
			if (Distance < Best)
			{
				Best = Distance;
				Entry = Point;
			}
		}
		// A random first point is chosen later by the formation. Use its nearest route entry without
		// consuming a random draw or changing the formation's choice.
		const auto& Move = Source->Movement;
		const int32 First = Move.PatrolSettings.OverrideFirstPatrolPointIndex;
		Goals.Add(Move.Waypoints.IsValidIndex(First) ? Move.Waypoints[First] : Entry);
	}
	const auto Members = Squad->GetSquadUnitsForNetRoster();
	for (auto* Member : Members)
	{
		if (IsValid(Member) && Member->IsUnitAlive())
		{
			CoopPatrolNavigation::Validate(*Member, Goals, false);
		}
	}
}

void FCoopEnemyPolicy::FreeSoldiers(ASquadController& Squad, const FVector& Goal) const
{
	const auto Members = Squad.GetSquadUnitsForNetRoster();
	for (auto* Member : Members)
	{
		if (IsValid(Member) && Member->IsUnitAlive())
		{
			CoopPatrolNavigation::Validate(*Member, {Goal}, false);
		}
	}
}

void FCoopEnemyPolicy::PrepareRetreat(AActor& Unit)
{
	auto* Squad = Cast<ASquadController>(&Unit);
	if (not Squad)
	{
		M_Progress.Add(&Unit, FCoopRunnerProgress{Unit.GetActorLocation(), M_Now, M_Now});
		return;
	}
	const TArray<FVector> Goals = {M_Map.Fallback.RallyLocation};
	const auto Members = Squad->GetSquadUnitsForNetRoster();
	for (auto* Member : Members)
	{
		if (not IsValid(Member) || not Member->IsUnitAlive())
		{
			continue;
		}
		CoopPatrolNavigation::Validate(*Member, Goals, true);
		M_Progress.Add(Member, FCoopRunnerProgress{Member->GetActorLocation(), M_Now, M_Now});
	}
}
