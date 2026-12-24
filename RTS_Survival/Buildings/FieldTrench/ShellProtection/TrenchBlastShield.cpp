// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TrenchBlastShield.h"

#include "Engine/World.h"
#include "FieldTrenchShellProtectionSettings.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderWorldSubsystem.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace TrenchBlastShieldPrivate
{
	// A burst lies on the surface it hit: the trace ends this far before it and at least this far above the soldier's
	// feet, so the bags or the floor boards it lies on do not count as a wall in between.
	constexpr float LowestAimCm = 20.0f;
	constexpr float BurstStopShortCm = 15.0f;
	// Cover without a wall traces can find: a burst this far past the soldier's spot, on the side he faces, lies
	// behind the wall, unless it is this far above his feet.
	constexpr float WallDepthCm = 70.0f;
	constexpr float WallHeightCm = 130.0f;
	// Nothing of real trench walls is this close over a soldier's middle.
	constexpr float LidHeightCm = 200.0f;

	/**
	 * @return Whether the cover's collision closes over the soldier. That of the old map trenches is one block round
	 * him, so a trace would find a "wall" between him and every burst, even one overhead.
	 */
	bool GetIsCollisionClosedOverSoldier(const ASquadUnit& Soldier)
	{
		const UWorld* const World = Soldier.GetWorld();
		const FVector Start = Soldier.GetActorLocation();
		const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(RTS_TrenchBlastShieldLid), false, &Soldier);
		return IsValid(World) && World->LineTraceTestByChannel(
			Start, Start + FVector(0.0f, 0.0f, LidHeightCm), COLLISION_TRACE_LANDSCAPE, QueryParams);
	}

	bool GetIsWallBetween(const ASquadUnit& Soldier, const FVector& Epicenter)
	{
		const UWorld* const World = Soldier.GetWorld();
		if (not IsValid(World))
		{
			return false;
		}
		const FVector Start = Soldier.GetActorLocation();
		const double LowestAimZ = Start.Z - Soldier.GetSimpleCollisionHalfHeight() + LowestAimCm;
		const FVector ToBurst = FVector(Epicenter.X, Epicenter.Y, FMath::Max(Epicenter.Z, LowestAimZ)) - Start;
		const float DistanceCm = ToBurst.Size();
		if (DistanceCm <= BurstStopShortCm)
		{
			return false;
		}
		const FVector End = Start + ToBurst * ((DistanceCm - BurstStopShortCm) / DistanceCm);
		const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(RTS_TrenchBlastShield), false, &Soldier);
		// The landscape channel: every trench piece blocks it whoever owns the trench. The weapon channels do not, as
		// the human fires through his own trench.
		return World->LineTraceTestByChannel(Start, End, COLLISION_TRACE_LANDSCAPE, QueryParams);
	}

	bool GetIsBehindWallOfCoverPoint(const FRTSCoverPoint& CoverPoint, const FVector& Epicenter)
	{
		const FVector ToBurst = Epicenter - CoverPoint.GetHoldLocation();
		const FVector TowardWall = -CoverPoint.CoverNormal.GetSafeNormal2D();
		return ToBurst.Z < WallHeightCm && FVector::DotProduct(ToBurst, TowardWall) > WallDepthCm;
	}
}

bool FTrenchBlastShield::GetIsShielded(const ASquadUnit& Soldier, const FVector& Epicenter)
{
	using namespace TrenchBlastShieldPrivate;
	const FSquadUnitCoverRuntimeState& CoverState = Soldier.GetCoverRuntimeState();
	const FRTSCoverPoint& CoverPoint = CoverState.AssignedCoverPoint;
	if (not UFieldTrenchShellProtectionSettings::Get()->bWallsShieldFromSplash || not CoverState.GetIsOccupyingCover() ||
		CoverPoint.CoverType != ERTSCoverType::TrenchStandUp)
	{
		return false;
	}
	const UWorld* const World = Soldier.GetWorld();
	const URTSCoverFinderWorldSubsystem* const CoverSubsystem =
		IsValid(World) ? World->GetSubsystem<URTSCoverFinderWorldSubsystem>() : nullptr;
	if (not IsValid(CoverSubsystem))
	{
		return false;
	}
	const AActor* const CoverActor = CoverSubsystem->ResolveBlockingProvider(CoverPoint);
	if (IsValid(CoverActor) && CoverActor->IsA<ARTSFieldTrench>())
	{
		return GetIsWallBetween(Soldier, Epicenter);
	}
	return GetIsBehindWallOfCoverPoint(CoverPoint, Epicenter) ||
		(not GetIsCollisionClosedOverSoldier(Soldier) && GetIsWallBetween(Soldier, Epicenter));
}

float FTrenchBlastShield::GetSplashDamageMlt(const ASquadUnit& Soldier, const FVector& Epicenter)
{
	if (not GetIsShielded(Soldier, Epicenter))
	{
		return 1.0f;
	}
	const UFieldTrenchShellProtectionSettings* const Settings = UFieldTrenchShellProtectionSettings::Get();
	return Soldier.GetCoverRuntimeState().State == ESquadUnitCoverState::Exposed
		       ? Settings->StandingSplashDamageMlt
		       : Settings->DuckedSplashDamageMlt;
}
