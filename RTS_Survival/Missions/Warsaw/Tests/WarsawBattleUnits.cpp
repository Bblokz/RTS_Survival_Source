// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawBattleUnits.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

TArray<FWarsawBody> WarsawBattleUnits::GetBodies(const UGameUnitManager& Manager, const int32 Player)
{
	TArray<FWarsawBody> Bodies;
	for (ASquadUnit* const Man : Manager.GetSquadUnitsOfPlayerView(static_cast<uint8>(Player)))
	{
		if (RTSFunctionLibrary::RTSIsValid(Man))
		{
			constexpr bool bIsVehicle = false;
			Bodies.Add({Man, Man->GetActorLocation(), GetNameSafe(Man->GetSquadControllerChecked().Get()), bIsVehicle});
		}
	}
	for (ATankMaster* const Tank : Manager.GetTanksOfPlayerView(static_cast<uint8>(Player)))
	{
		if (RTSFunctionLibrary::RTSIsValid(Tank))
		{
			constexpr bool bIsVehicle = true;
			Bodies.Add({Tank, Tank->GetActorLocation(), Tank->GetName(), bIsVehicle});
		}
	}
	return Bodies;
}
