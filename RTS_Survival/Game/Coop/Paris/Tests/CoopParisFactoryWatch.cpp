// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisFactoryWatch.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "EngineUtils.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogCoopParisFactoryWatch, Log, All);

namespace CoopParisFactoryWatchPrivate
{
	// A new tank must not have left the yard before it is seen.
	constexpr double LookSeconds = 1.0;
	constexpr double CmPerMetre = 100.0;
	constexpr double NoFactory = -1.0;
	const TCHAR* const FactoryName = TEXT("Rus_Building_Factory");
}

void FCoopParisFactoryWatch::Step(const UWorld& World, const double Seconds)
{
	using namespace CoopParisFactoryWatchPrivate;
	if (Seconds < M_NextLook)
	{
		return;
	}
	M_NextLook = Seconds + LookSeconds;
	const TOptional<FVector> Factory = FindFactory(World);
	for (TActorIterator<ATankMaster> It(&World); It; ++It)
	{
		const bool bIsNews = FRTSPlayers::GetOwningPlayerOfActor(*It) == FRTSMatchSlots::Soviet && not M_Known.Contains(*It);
		if (not bIsNews || not RTSFunctionLibrary::RTSIsValid(*It))
		{
			continue;
		}
		M_Known.Add(*It);
		const FVector Place = It->GetActorLocation();
		const double Metres = Factory.IsSet() ? FVector::Dist2D(Place, Factory.GetValue()) / CmPerMetre : NoFactory;
		UE_LOG(LogCoopParisFactoryWatch, Display, TEXT("RTS_PARIS_VEHICLE t=%.0f %s factory=%.0fm at=(%.0f,%.0f)"), Seconds,
		       *It->GetName(), Metres, Place.X, Place.Y);
	}
}

TOptional<FVector> FCoopParisFactoryWatch::FindFactory(const UWorld& World)
{
	for (TActorIterator<ABuildingExpansion> It(&World); It; ++It)
	{
		if (It->GetName().StartsWith(CoopParisFactoryWatchPrivate::FactoryName) && It->IsUnitAlive() && It->GetIsStanding())
		{
			return It->GetActorLocation();
		}
	}
	return {};
}

#endif
