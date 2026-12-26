// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisRepair.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace CoopParisRepairPrivate
{
	template <typename UnitType>
	void HealUnit(const FCoopParisRepair& Repair, UnitType* const Unit)
	{
		if (not RTSFunctionLibrary::RTSIsValid(Unit))
		{
			return;
		}
		UHealthComponent* const Health = Unit->GetHealthComponent();
		const URTSComponent* const Unity = Unit->GetRTSComponent();
		// Also true for a whole hull with broken tracks, which needs the same work.
		if (not IsValid(Health) || not IsValid(Unity) || not Health->GetHasDamageToRepair())
		{
			return;
		}
		const float Amount = Repair.GetHealing(FVector::Dist2D(Unit->GetActorLocation(), Repair.Centre),
		                                       Unity->GetSecondsSinceLastCombatEvent(), Health->GetMaxHealth());
		if (Amount > 0.f)
		{
			(void)Health->Heal(Amount);
		}
	}

	/** @return Whether this is a base building that has unfolded; those are no vehicles. */
	bool GetIsBuilding(ATankMaster* const Tank)
	{
		const ANomadicVehicle* const Truck = Cast<ANomadicVehicle>(Tank);
		return IsValid(Truck) && not Truck->GetIsInTruckMode();
	}
}

float FCoopParisRepair::GetHealing(const double DistanceCm, const float SecondsSinceCombat, const float MaxHealth) const
{
	if (DistanceCm > RadiusCm || SecondsSinceCombat < SecondsOutOfCombat)
	{
		return 0.f;
	}
	return FMath::Max(0.f, MaxHealth * Share);
}

void FCoopParisRepair::Run(const UWorld& World) const
{
	using namespace CoopParisRepairPrivate;
	const UGameUnitManager* const Units = FRTS_Statics::GetGameUnitManager(&World);
	if (not IsValid(Units))
	{
		return;
	}
	for (const uint8 Player : {FRTSMatchSlots::Host, FRTSMatchSlots::Guest})
	{
		for (ASquadUnit* const Soldier : Units->GetSquadUnitsOfPlayer(Player))
		{
			HealUnit(*this, Soldier);
		}
		for (ATankMaster* const Tank : Units->GetPlayerTanks(Player))
		{
			if (not GetIsBuilding(Tank))
			{
				HealUnit(*this, Tank);
			}
		}
	}
}
