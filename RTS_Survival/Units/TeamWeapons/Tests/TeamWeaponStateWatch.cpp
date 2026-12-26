// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TeamWeaponStateWatch.h"

#if RTS_WITH_MAP_TESTS

#include "EngineUtils.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSGunState, Log, All);

void FTeamWeaponStateWatch::Step(const UWorld& World, const double Seconds)
{
	constexpr double LookSeconds = 1.0;
	if (Seconds < M_NextLook)
	{
		return;
	}
	M_NextLook = Seconds + LookSeconds;
	for (TActorIterator<ATeamWeaponController> It(&World); It; ++It)
	{
		if (RTSFunctionLibrary::RTSIsValid(*It))
		{
			Look(**It, Seconds);
		}
	}
}

void FTeamWeaponStateWatch::Look(const ATeamWeaponController& Gun, const double Seconds)
{
	// A pushed gun covers twice this between two looks; one that settles or turns covers far less.
	constexpr double TravelsCm = 100.0;
	FSample& Sample = M_Samples.FindOrAdd(&Gun);
	const FVector Place = Gun.GetActorLocation();
	const ETeamWeaponState State = Gun.GetTeamWeaponState();
	const double MovedCm = Sample.bIsKnown ? FVector::Dist2D(Place, Sample.Place) : 0.0;
	const bool bIsFaulty = State == ETeamWeaponState::Ready_Deployed && Sample.State == State && MovedCm > TravelsCm;
	if (not Sample.bIsKnown || Sample.State != State || bIsFaulty != Sample.bIsFaulty)
	{
		UE_LOG(LogRTSGunState, Display, TEXT("RTS_GUN_STATE t=%.0f %s owner=%d state=%d before=%d moved=%.0f at=(%.0f,%.0f,%.0f) %s"), Seconds,
		       *Gun.GetName(), FRTSPlayers::GetOwningPlayerOfActor(&Gun), static_cast<int32>(State), static_cast<int32>(Sample.State),
		       MovedCm, Place.X, Place.Y, Place.Z, bIsFaulty ? TEXT("DEPLOYED_ON_THE_MOVE") : TEXT("ok"));
	}
	M_Faults += bIsFaulty && not Sample.bIsFaulty ? 1 : 0;
	Sample = {Place, State, true, bIsFaulty};
}

#endif
