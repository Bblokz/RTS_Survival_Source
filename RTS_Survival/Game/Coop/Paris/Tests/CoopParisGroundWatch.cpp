// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisGroundWatch.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#if RTS_WITH_MAP_TESTS

#include "EngineUtils.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Enemy/Skirmish/AirDropField/AirDropFieldComponent.h"
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisSetDown.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogCoopParisGround, Log, All);

void FCoopParisGroundWatch::Step(const UWorld& World, const FVector& Goal, const double Seconds)
{
	constexpr double LookSeconds = 5.0;
	if (Seconds < M_NextLook)
	{
		return;
	}
	M_NextLook = Seconds + LookSeconds;
	M_WaysThisLook = 0;
	constexpr bool bIsOnFoot = true;
	const FCoopParisSetDown Ground(World, bIsOnFoot, Goal);
	for (TActorIterator<ASquadController> It(&World); It; ++It)
	{
		Look(**It, Ground, Seconds);
	}
	LookAtFields(World, Ground, Seconds);
}

void FCoopParisGroundWatch::Look(ASquadController& Squad, const FCoopParisSetDown& Ground, const double Seconds)
{
	constexpr double StandsStillCm = 10.0;
	// Each one searches a way across the map.
	constexpr int32 MostWaysPerLook = 2;
	for (ASquadUnit* const Soldier : Squad.GetSquadUnitsForNetRoster())
	{
		if (not RTSFunctionLibrary::RTSIsValid(Soldier) || Soldier->GetIsSquadInsideCargo())
		{
			continue;
		}
		const FVector Place = Soldier->GetActorLocation();
		const FVector* const LastPlace = M_Places.Find(Soldier);
		// Who still hangs on a parachute or walks is looked at later.
		const bool bStands = LastPlace != nullptr && FVector::Dist(*LastPlace, Place) < StandsStillCm;
		M_Places.Add(Soldier, Place);
		if (not bStands || M_Reported.Contains(Soldier))
		{
			continue;
		}
		const bool bIsOnGround = Ground.CountClosedPlaces(Place, 0.0) == 0;
		const bool bAsksWay = bIsOnGround && not M_SquadsWithWay.Contains(&Squad) && M_WaysThisLook < MostWaysPerLook;
		M_WaysThisLook += bAsksWay ? 1 : 0;
		const bool bHasWay = not bAsksWay || Ground.GetHasWay(Place);
		if (bAsksWay && bHasWay)
		{
			M_SquadsWithWay.Add(&Squad);
		}
		if (bIsOnGround && bHasWay)
		{
			continue;
		}
		M_Reported.Add(Soldier);
		// The places of a crew belong to its gun, not to the place where the mission set the squad down.
		const bool bIsCrew = Squad.IsA<ATeamWeaponController>();
		M_Count += bIsCrew ? 0 : 1;
		UE_LOG(LogCoopParisGround, Display, TEXT("RTS_PARIS_OFF_GROUND t=%.0f %s of %s player=%d at=(%.0f,%.0f,%.0f) on_ground=%d has_way=%d crew=%d"),
		       Seconds, *Soldier->GetName(), *Squad.GetName(), FRTSPlayers::GetOwningPlayerOfActor(&Squad), Place.X, Place.Y, Place.Z,
		       bIsOnGround ? 1 : 0, bAsksWay ? (bHasWay ? 1 : 0) : INDEX_NONE, bIsCrew ? 1 : 0);
	}
}

void FCoopParisGroundWatch::LookAtFields(const UWorld& World, const FCoopParisSetDown& Ground, const double Seconds)
{
	// The widest ring of a parachute drop.
	constexpr double DropRadiusCm = 750.0;
	for (TActorIterator<ABuildingExpansion> It(&World); It; ++It)
	{
		const UAirDropFieldComponent* const Field = It->FindComponentByClass<UAirDropFieldComponent>();
		if (not IsValid(Field) || not Field->GetIsActive() || M_Fields.Contains(*It))
		{
			continue;
		}
		M_Fields.Add(*It);
		const FVector Landing = Field->GetLandingPoint();
		UE_LOG(LogCoopParisGround, Display, TEXT("RTS_PARIS_DROP_FIELD t=%.0f at=(%.0f,%.0f) closed_places=%d of 8"), Seconds, Landing.X,
		       Landing.Y, Ground.CountClosedPlaces(Landing, DropRadiusCm));
	}
}

#endif
