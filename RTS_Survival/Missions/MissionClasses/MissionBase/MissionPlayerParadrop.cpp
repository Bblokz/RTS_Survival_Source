// Copyright (C) Bas Blokzijl - All rights reserved.

// The paradrop part of UMissionBase: squads parachuted in beside the player's tanks (a repair crew before its field
// manual), with a callback once every man is down.

#include "MissionBase.h"
#include "RTS_Survival/Missions/EnemyMissionPlayers.h"

#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Missions/PlayerAirDrop/PlayerAirDropSubsystem.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace MissionPlayerParadropPrivate
{
	// Behind the tank's hull, clear of the gun, so no paratrooper lands on the tank or in front of its muzzle.
	constexpr float LandingDistanceBehindTank = 900.f;
	// The navmesh query box is this much larger than the default one: the point behind a tank on a slope may sit off
	// the walkable surface.
	constexpr float NavProjectionScale = 4.f;
}

bool UMissionBase::ParadropPlayerSquadsNearPlayerTanks(const TArray<ESquadSubtype>& Squads,
                                                       const FMissionScheduledCallback& OnLanded)
{
	if (Squads.IsEmpty())
	{
		RTSFunctionLibrary::ReportError("Mission " + GetName() + ": ParadropPlayerSquadsNearPlayerTanks got no squads.");
		return false;
	}
	FVector LandingPoint = FVector::ZeroVector;
	if (not GetParadropPointNearPlayerTanks(LandingPoint))
	{
		RTSFunctionLibrary::ReportError("Mission " + GetName() + ": ParadropPlayerSquadsNearPlayerTanks found no "
			"living player tank to drop beside; nothing is dropped.");
		return false;
	}
	UPlayerAirDropSubsystem* const AirDrop = UPlayerAirDropSubsystem::Get(this);
	if (not IsValid(AirDrop))
	{
		RTSFunctionLibrary::ReportError("Mission " + GetName() + ": no player air drop subsystem for the paradrop.");
		return false;
	}
	FPlayerAirDropPayload Payload;
	Payload.Squads = Squads;
	Payload.bParachuteSquads = true;
	// The mission may have completed by the time the men are down; the delegate then holds a stale object and the
	// bound check skips it.
	return AirDrop->DeliverPlayerUnitsByAirThen(LandingPoint, Payload, [OnLanded]()
	{
		OnLanded.ExecuteIfBound();
	});
}

bool UMissionBase::GetParadropPointNearPlayerTanks(FVector& OutLandingPoint) const
{
	using namespace MissionPlayerParadropPrivate;
	const UGameUnitManager* const GameUnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(GameUnitManager))
	{
		RTSFunctionLibrary::ReportError("Mission " + GetName() + ": no game unit manager for the paradrop point.");
		return false;
	}
	TArray<const ATankMaster*> LivingTanks;
	FVector TankCentre = FVector::ZeroVector;
	TArray<ATankMaster*> MatchUnits;
	if (FRTSPlayers::HasMatchRoles())
	{
		MatchUnits = GameUnitManager->GetTanksOfPlayers(EnemyMissionPlayers::Humans());
	}
	for (ATankMaster* const Tank : FRTSPlayers::HasMatchRoles()
		? TConstArrayView<ATankMaster*>(MatchUnits) : GameUnitManager->GetTanksOfPlayerView(static_cast<uint8>(RTSPlayers::HumanPlayer)))
	{
		if (not RTSFunctionLibrary::RTSIsValid(Tank))
		{
			continue;
		}
		LivingTanks.Add(Tank);
		TankCentre += Tank->GetActorLocation();
	}
	if (LivingTanks.IsEmpty())
	{
		return false;
	}
	TankCentre /= LivingTanks.Num();
	const ATankMaster* NearestTank = LivingTanks[0];
	for (const ATankMaster* const Tank : LivingTanks)
	{
		if (FVector::DistSquared2D(Tank->GetActorLocation(), TankCentre)
			< FVector::DistSquared2D(NearestTank->GetActorLocation(), TankCentre))
		{
			NearestTank = Tank;
		}
	}
	const FVector BehindTank = NearestTank->GetActorLocation()
		- NearestTank->GetActorForwardVector().GetSafeNormal2D() * LandingDistanceBehindTank;
	bool bProjected = false;
	OutLandingPoint = RTSFunctionLibrary::GetLocationProjected(this, BehindTank, true, bProjected,
	                                                           NavProjectionScale);
	if (not bProjected)
	{
		// The tank itself stands on the navmesh; its own spot is still a safe drop.
		OutLandingPoint = NearestTank->GetActorLocation();
	}
	return true;
}
