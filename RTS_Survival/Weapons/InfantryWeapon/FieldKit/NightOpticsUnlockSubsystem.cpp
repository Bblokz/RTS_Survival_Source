// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "NightOpticsUnlockSubsystem.h"

#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"

namespace NightOpticsUnlock
{
	constexpr EBuildingExpansionType UnlockingExpansion = EBuildingExpansionType::BTX_RusResearchCenter;
}

void UNightOpticsUnlockSubsystem::NotifyExpansionBuilt(ABuildingExpansion* BuildingExpansion)
{
	if (not IsValid(BuildingExpansion)
		|| BuildingExpansion->GetBuildingExpansionType() != NightOpticsUnlock::UnlockingExpansion)
	{
		return;
	}
	UNightOpticsUnlockSubsystem* Subsystem = GetSubsystem(BuildingExpansion);
	if (not IsValid(Subsystem))
	{
		return;
	}
	Subsystem->UnlockPlayer(FRTSPlayers::GetOwningPlayerOfActor(BuildingExpansion));
}

void UNightOpticsUnlockSubsystem::UnlockNightOpticsForPlayer(const UObject* WorldContextObject, const int32 Player)
{
	UNightOpticsUnlockSubsystem* Subsystem = GetSubsystem(WorldContextObject);
	if (not IsValid(Subsystem))
	{
		return;
	}
	Subsystem->UnlockPlayer(Player);
}

void UNightOpticsUnlockSubsystem::UnlockNightOpticsForSquad(ASquadController* Squad)
{
	UNightOpticsUnlockSubsystem* Subsystem = GetSubsystem(Squad);
	if (not IsValid(Subsystem))
	{
		return;
	}
	Subsystem->M_UnlockedSquads.Add(Squad);
	RefreshWeaponsOfSquad(Squad);
}

bool UNightOpticsUnlockSubsystem::GetIsNightOpticsUnlockedForSquad(const ASquadController* Squad)
{
	const UNightOpticsUnlockSubsystem* Subsystem = GetSubsystem(Squad);
	if (not IsValid(Subsystem))
	{
		return false;
	}
	const URTSComponent* SquadRTSComponent = Squad->GetRTSComponent();
	if (IsValid(SquadRTSComponent) && Subsystem->GetIsPlayerUnlocked(SquadRTSComponent->GetOwningPlayer()))
	{
		return true;
	}
	return Subsystem->M_UnlockedSquads.Contains(TWeakObjectPtr<const ASquadController>(Squad));
}

UNightOpticsUnlockSubsystem* UNightOpticsUnlockSubsystem::GetSubsystem(const UObject* WorldContextObject)
{
	if (not IsValid(WorldContextObject))
	{
		return nullptr;
	}
	const UWorld* World = WorldContextObject->GetWorld();
	return IsValid(World) ? World->GetSubsystem<UNightOpticsUnlockSubsystem>() : nullptr;
}

void UNightOpticsUnlockSubsystem::UnlockPlayer(const int32 Player)
{
	if (M_UnlockedPlayers.Contains(Player))
	{
		return;
	}
	M_UnlockedPlayers.Add(Player);
	RefreshWeaponsOfPlayer(Player);
}

void UNightOpticsUnlockSubsystem::RefreshWeaponsOfPlayer(const int32 Player) const
{
	const UGameUnitManager* GameUnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(GameUnitManager) || Player < 0 || Player > MAX_uint8)
	{
		return;
	}
	// Copy: a weapon swap must not change the list while it is walked.
	const TArray<ASquadUnit*> SquadUnits = GameUnitManager->GetSquadUnitsOfPlayer(static_cast<uint8>(Player));
	for (const ASquadUnit* SquadUnit : SquadUnits)
	{
		AInfantryWeaponMaster* InfantryWeapon = IsValid(SquadUnit) ? SquadUnit->GetInfantryWeapon() : nullptr;
		if (IsValid(InfantryWeapon))
		{
			InfantryWeapon->ApplyFieldKitWeaponMesh();
		}
	}
}

void UNightOpticsUnlockSubsystem::RefreshWeaponsOfSquad(ASquadController* Squad)
{
	if (not IsValid(Squad))
	{
		return;
	}
	const TArray<ASquadUnit*> SquadUnits = Squad->GetSquadUnitsChecked();
	for (const ASquadUnit* SquadUnit : SquadUnits)
	{
		AInfantryWeaponMaster* InfantryWeapon = IsValid(SquadUnit) ? SquadUnit->GetInfantryWeapon() : nullptr;
		if (IsValid(InfantryWeapon))
		{
			InfantryWeapon->ApplyFieldKitWeaponMesh();
		}
	}
}
