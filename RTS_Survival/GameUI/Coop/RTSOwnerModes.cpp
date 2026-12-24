#include "RTSOwnerModes.h"

#include "RTS_Survival/Game/GameState/GameUnitManager/TargetPreference/TargetPreference.h"
#include "RTS_Survival/Game/Net/Players/RTSOwnerWire.h"
#include "RTS_Survival/GameUI/ActionUI/SelectedUnitInfo/W_SelectedUnitInfo.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectablePawnMaster.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/RTSTargetAcquisition.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/Weapons/AircraftWeapon/AircraftWeapon.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"

namespace RTSOwnerModesPrivate
{
	/** Asks only what a unit has: the units' own getters report an error for an unarmed aircraft. */
	ETargetPreference Preference(AActor& Unit)
	{
		if (auto* const Tank = Cast<ATankMaster>(&Unit))
		{
			return Tank->GetTargetPreference();
		}
		if (auto* const Squad = Cast<ASquadController>(&Unit))
		{
			return UW_SelectedUnitInfo::GetSquadOrTeamWeaponTargetPreference(Squad);
		}
		const auto* const Guns = Unit.IsA<AAircraftMaster>() ? Unit.FindComponentByClass<UAircraftWeapon>() : nullptr;
		return IsValid(Guns) ? Guns->GetTargetPreference() : ETargetPreference::None;
	}

	/** The squad's own setter expects a weapon in every hand; a soldier of the copy can still wait for its weapon. */
	void SetSquadPreference(ASquadController& Squad, const ETargetPreference NewPreference)
	{
		for (auto* const Soldier : Squad.GetSquadUnitsChecked())
		{
			if (auto* const Weapon = Soldier->GetInfantryWeapon(); IsValid(Weapon))
			{
				Weapon->SetTargetPreference(NewPreference);
			}
		}
		auto* const Crew = Cast<ATeamWeaponController>(&Squad);
		auto* const Gun = Crew ? Crew->GetControlledTeamWeaponNoReport() : nullptr;
		if (IsValid(Gun))
		{
			Gun->SetTargetPreference(NewPreference);
		}
	}

	void SetPreference(AActor& Unit, const ETargetPreference NewPreference)
	{
		if (auto* const Squad = Cast<ASquadController>(&Unit))
		{
			SetSquadPreference(*Squad, NewPreference);
			return;
		}
		if (auto* const Pawn = Cast<ASelectablePawnMaster>(&Unit))
		{
			Pawn->PropagateNewTargetPreference(NewPreference);
		}
	}
}

void FRTSOwnerModes::Capture(AActor& Unit, FOwnerValue& Row)
{
	const auto* const Acquisition = Unit.FindComponentByClass<URTSTargetAcquisition>();
	Row.Reserved = IsValid(Acquisition) ? int32(Acquisition->GetEngagementStance()) : 0;
	Row.Income = int32(RTSOwnerModesPrivate::Preference(Unit));
}

bool FRTSOwnerModes::Install(AActor& Unit, const FOwnerValue& Row)
{
	bool bChanged = false;
	auto* const Acquisition = Unit.FindComponentByClass<URTSTargetAcquisition>();
	const auto Stance = ERTSAggroBehaviour(Row.Reserved);
	if (Row.Reserved && IsValid(Acquisition) && Acquisition->GetEngagementStance() != Stance)
	{
		Acquisition->SetEngagementStance(Stance);
		bChanged = true;
	}
	// A squad reads its preference from its first soldier; while the copy has none there is nothing to install on.
	const auto NewPreference = ETargetPreference(Row.Income);
	if (RTSOwnerModesPrivate::Preference(Unit) != NewPreference)
	{
		RTSOwnerModesPrivate::SetPreference(Unit, NewPreference);
		bChanged |= RTSOwnerModesPrivate::Preference(Unit) == NewPreference;
	}
	return bChanged;
}
