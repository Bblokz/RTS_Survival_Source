// Copyright (C) Bas Blokzijl - All rights reserved.

#include "EnemyAttackRoute.h"
#include "RTS_Survival/Missions/EnemyMissionPlayers.h"

#include "EngineUtils.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace EnemyAttackRoutePrivate
{
	const FVector ProjectionExtent(1500.f, 1500.f, 1000.f);
	// The HQ stands on its own footprint: project it from further away to find where the base's ground starts.
	const FVector TargetProjectionExtent(4000.f, 4000.f, 1500.f);
	// Sideways nudges (cm) tried when a leg point is not open or has no full path from the previous point.
	const TArray<float> LateralNudges = {1500.f, -1500.f, 3000.f, -3000.f, 4500.f, -4500.f, 6000.f, -6000.f};
	// A leg point is open ground when every navmesh (infantry to heavy tank) lies within this of it, so it is not
	// the floor of a ruin or a rubble island that only infantry can stand on (Ger_Berlin 2026-11-30).
	constexpr float OpenGroundTolerance = 300.f;
	// Shifts along the route tried with every sideways nudge.
	const TArray<float> AlongNudges = {0.f, 2500.f, -2500.f};
	// A mission attack formation (three wide, rows behind the point) needs this much open ground round a route point:
	// a slot on a ruin's edge leaves a tank circling and the whole group waiting (Ger_Berlin PIE 2026-11-30).
	constexpr float FormationHalfWidth = 900.f;
	const TArray<float> FormationDepths = {0.f, 1000.f, 2000.f, 3000.f};
	constexpr uint8 HumanPlayer = 1;
}

TArray<FVector> FEnemyAttackRoute::BuildLeggedRoute(const UObject* WorldContext, const FVector& From,
                                                    const FVector& To, const float MaxLegLength,
                                                    const float StagingDistanceBeforeTarget)
{
	const float Distance = FVector::Dist2D(From, To);
	const float LegLength = FMath::Max(MaxLegLength, 1000.f);
	const int32 LegCount = FMath::Max(1, FMath::CeilToInt(Distance / LegLength));
	TArray<FVector> Waypoints;
	FVector Previous = From;
	for (int32 Leg = 1; Leg < LegCount; ++Leg)
	{
		const FVector Desired = FMath::Lerp(From, To, static_cast<float>(Leg) / LegCount);
		FVector Point;
		if (ProjectLegPoint(WorldContext, Previous, Desired, Point))
		{
			Waypoints.Add(Point);
			Previous = Point;
		}
	}
	const bool bAddStaging = StagingDistanceBeforeTarget > 0.f && Distance > StagingDistanceBeforeTarget * 1.5f;
	if (bAddStaging)
	{
		// Points past the staging point are dropped so the group never turns back.
		while (not Waypoints.IsEmpty() && FVector::Dist2D(Waypoints.Last(), To) < StagingDistanceBeforeTarget)
		{
			Waypoints.Pop();
		}
		const FVector LastBeforeStaging = Waypoints.IsEmpty() ? From : Waypoints.Last();
		const FVector Desired = To - (To - From).GetSafeNormal2D() * StagingDistanceBeforeTarget;
		// The group regroups here, so it must also be able to go on to the target from it.
		FVector ProjectedTarget;
		const bool bHasTarget = ProjectOntoNavigation(WorldContext, To,
		                                              EnemyAttackRoutePrivate::TargetProjectionExtent,
		                                              ProjectedTarget);
		FVector Staging;
		if (ProjectLegPoint(WorldContext, LastBeforeStaging, Desired, Staging,
		                    bHasTarget ? &ProjectedTarget : nullptr))
		{
			Waypoints.Add(Staging);
		}
	}
	Waypoints.Add(To);
	return Waypoints;
}

bool FEnemyAttackRoute::ProjectLegPoint(const UObject* WorldContext, const FVector& Previous, const FVector& Desired,
                                        FVector& OutPoint, const FVector* OnwardTarget)
{
	using namespace EnemyAttackRoutePrivate;
	const FVector Forward = (Desired - Previous).GetSafeNormal2D();
	const FVector Side = FVector::CrossProduct(Forward, FVector::UpVector);
	TArray<FVector> Candidates = {Desired};
	for (const float Along : AlongNudges)
	{
		for (const float Nudge : LateralNudges)
		{
			Candidates.Add(Desired + Forward * Along + Side * Nudge);
		}
	}
	TArray<FVector> Projected;
	for (const FVector& Candidate : Candidates)
	{
		FVector Point;
		if (ProjectOntoNavigation(WorldContext, Candidate, ProjectionExtent, Point))
		{
			Projected.Add(Point);
		}
	}
	if (Projected.IsEmpty())
	{
		return false;
	}
	// Best: room for the whole formation; else at least an open spot; else (the previous point may itself be off the
	// main mesh) the plain projection.
	for (const bool bNeedFormationRoom : {true, false})
	{
		for (const FVector& Point : Projected)
		{
			const bool bRoomy = bNeedFormationRoom
				                    ? GetHasRoomForFormation(WorldContext, Point, Forward)
				                    : GetIsOpenGround(WorldContext, Point);
			if (not bRoomy || not GetHasFullPath(WorldContext, Previous, Point))
			{
				continue;
			}
			if (OnwardTarget != nullptr && not GetHasFullPath(WorldContext, Point, *OnwardTarget))
			{
				continue;
			}
			OutPoint = Point;
			return true;
		}
	}
	OutPoint = Projected[0];
	return true;
}

bool FEnemyAttackRoute::GetHasRoomForFormation(const UObject* WorldContext, const FVector& Point,
                                               const FVector& Forward)
{
	using namespace EnemyAttackRoutePrivate;
	const FVector Side = FVector::CrossProduct(Forward, FVector::UpVector);
	for (const float Depth : FormationDepths)
	{
		for (const float Lateral : {-FormationHalfWidth, 0.f, FormationHalfWidth})
		{
			if (not GetIsOpenGround(WorldContext, Point - Forward * Depth + Side * Lateral))
			{
				return false;
			}
		}
	}
	return true;
}

bool FEnemyAttackRoute::ProjectOntoNavigation(const UObject* WorldContext, const FVector& Point, const FVector& Extent,
                                              FVector& OutProjected)
{
	const UWorld* World = IsValid(WorldContext) ? WorldContext->GetWorld() : nullptr;
	const UNavigationSystemV1* NavSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	FNavLocation Projected;
	if (not IsValid(NavSystem) || not NavSystem->ProjectPointToNavigation(Point, Projected, Extent))
	{
		return false;
	}
	OutProjected = Projected.Location;
	return true;
}

bool FEnemyAttackRoute::GetIsOpenGround(const UObject* WorldContext, const FVector& Point)
{
	using namespace EnemyAttackRoutePrivate;
	const UWorld* World = IsValid(WorldContext) ? WorldContext->GetWorld() : nullptr;
	const UNavigationSystemV1* NavSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (not IsValid(NavSystem))
	{
		return false;
	}
	const FVector Extent(OpenGroundTolerance, OpenGroundTolerance, ProjectionExtent.Z);
	for (const ANavigationData* NavData : NavSystem->NavDataSet)
	{
		FNavLocation Projected;
		if (IsValid(NavData) && not NavData->ProjectPoint(Point, Projected, Extent))
		{
			return false;
		}
	}
	return true;
}

bool FEnemyAttackRoute::GetHasFullPath(const UObject* WorldContext, const FVector& Start, const FVector& End)
{
	UWorld* World = IsValid(WorldContext) ? WorldContext->GetWorld() : nullptr;
	UNavigationSystemV1* NavSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (not IsValid(NavSystem))
	{
		return false;
	}
	// Every unit size has its own navmesh (infantry, light, medium, heavy tank); the leg must work for all of them.
	bool bCheckedAny = false;
	for (const ANavigationData* NavData : NavSystem->NavDataSet)
	{
		if (not IsValid(NavData))
		{
			continue;
		}
		FPathFindingQuery Query(nullptr, *NavData, Start, End);
		Query.SetAllowPartialPaths(false);
		const FPathFindingResult Result = NavSystem->FindPathSync(Query);
		if (not Result.IsSuccessful() || not Result.Path.IsValid() || Result.IsPartial())
		{
			return false;
		}
		bCheckedAny = true;
	}
	return bCheckedAny;
}

bool FEnemyAttackRoute::FindPlayerHQLocation(const UObject* WorldContext, FVector& OutLocation,
	const int32 Wave, const int32 Attacker)
{
	const bool bMatch = FRTSPlayers::HasMatchRoles();
	const int32 Enemy = Attacker == INDEX_NONE ? FRTSPlayers::EnemySeat() : Attacker;
	const ACPPController* PlayerController = bMatch ? nullptr : FRTS_Statics::GetRTSController(WorldContext);
	ANomadicVehicle* HQ = bMatch ? EnemyMissionPlayers::TargetHQ(WorldContext, Enemy, EnemyMissionPlayers::Preferred(Wave))
		: IsValid(PlayerController) ? PlayerController->GetPlayerHq() : nullptr;
	if (RTSFunctionLibrary::RTSIsValid(HQ))
	{
		OutLocation = HQ->GetActorLocation();
		return true;
	}
	// The controller may not know the HQ (map without profile units): look for a deployed or moving one.
	const UWorld* World = IsValid(WorldContext) ? WorldContext->GetWorld() : nullptr;
	if (not IsValid(World))
	{
		return false;
	}
	for (TActorIterator<ANomadicVehicle> It(World); It; ++It)
	{
		ANomadicVehicle* Nomadic = *It;
		const URTSComponent* RTSComponent = IsValid(Nomadic) ? Nomadic->GetRTSComponent() : nullptr;
		if (not IsValid(RTSComponent) || not RTSFunctionLibrary::RTSIsValid(Nomadic))
		{
			continue;
		}
		const int32 Owner = RTSComponent->GetOwningPlayer();
		const bool bEligible = bMatch ? FRTSPlayers::IsHumanPlayer(Owner) && FRTSPlayers::AreHostile(Enemy, Owner)
			: Owner == EnemyAttackRoutePrivate::HumanPlayer;
		if (not bEligible)
		{
			continue;
		}
		const auto Type = RTSComponent->GetSubtypeAsNomadicSubtype();
		if (Type == ENomadicSubtype::Nomadic_GerHq || (bMatch && Type == ENomadicSubtype::Nomadic_RusHq))
		{
			OutLocation = Nomadic->GetActorLocation();
			return true;
		}
	}
	return false;
}

void FEnemyAttackRoute::ForEachHostileHQ(const UObject* Context, const int32 Player,
	TFunctionRef<void(const FVector&)> Visit)
{
	if (not FRTSPlayers::HasMatchRoles())
	{
		FVector Location;
		if (FRTSPlayers::AreHostile(Player, RTSPlayers::HumanPlayer) && FindPlayerHQLocation(Context, Location))
		{
			Visit(Location);
		}
		return;
	}
	for (uint8 Owner = FRTSMatchSlots::Host; Owner <= FRTSMatchSlots::Guest; ++Owner)
	{
		if (not FRTSPlayers::AreHostile(Player, Owner))
		{
			continue;
		}
		if (const ANomadicVehicle* HQ = EnemyMissionPlayers::LivingHQ(Context, Owner))
		{
			Visit(HQ->GetActorLocation());
		}
	}
}

#include "CoopRouteWork.inl"
