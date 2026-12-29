// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathAttackMoves.h"

#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"

namespace PurpleDeathAttackMoves
{
	constexpr float SecondsBetween = 3.f;
	// Longer than the pause of a gun between two targets.
	constexpr float SecondsWithoutTarget = 1.f;

	/** Only the main gun: a machine gun that finds its own targets does not follow the order of the vehicle. */
	const AActor* GetVehicleTarget(const ATankMaster& Vehicle)
	{
		const TArray<ACPPTurretsMaster*> Turrets = Vehicle.GetTurrets();
		if (not Turrets.IsEmpty() && IsValid(Turrets[0]))
		{
			return Turrets[0]->GetCurrentTargetActor();
		}
		const TArray<UHullWeaponComponent*> HullWeapons = Vehicle.GetHullWeapons();
		return not HullWeapons.IsEmpty() && IsValid(HullWeapons[0]) ? HullWeapons[0]->GetCurrentTargetActor() : nullptr;
	}

	/** Whether the main gun or any soldier of a squad has a target that passes. */
	bool GetHasTargetWhere(const AActor& Unit, const TFunctionRef<bool(const AActor*)> GetPasses)
	{
		if (const ATankMaster* const Vehicle = Cast<ATankMaster>(&Unit))
		{
			return GetPasses(GetVehicleTarget(*Vehicle));
		}
		const ASquadController* const Squad = Cast<ASquadController>(&Unit);
		return IsValid(Squad) && Squad->GetSquadUnitsForNetRoster().ContainsByPredicate([GetPasses](const ASquadUnit* const Soldier)
		{
			return IsValid(Soldier) && IsValid(Soldier->GetInfantryWeapon()) &&
				GetPasses(Soldier->GetInfantryWeapon()->GetCurrentTargetActor());
		});
	}

	bool GetAimsAt(const AActor& Unit, const AActor& Target)
	{
		return GetHasTargetWhere(Unit, [&Target](const AActor* const Current) { return Current == &Target; });
	}
}

bool FPurpleDeathAttackMoves::GetHasTarget(const AActor& Unit)
{
	return PurpleDeathAttackMoves::GetHasTargetWhere(Unit, [](const AActor* const Current) { return IsValid(Current); });
}

bool FPurpleDeathAttackMoves::GetIsBusy(const FObjectKey Unit, const bool bHasTarget, const float Time)
{
	if (bHasTarget)
	{
		M_Idles.Remove(Unit);
		return true;
	}
	FIdle& Idle = M_Idles.FindOrAdd(Unit, {Time, Time});
	// It was away: what it did there does not count.
	Idle.Since = Time - Idle.LastLook > PurpleDeathAttackMoves::SecondsWithoutTarget ? Time : Idle.Since;
	Idle.LastLook = Time;
	return Time - Idle.Since < PurpleDeathAttackMoves::SecondsWithoutTarget;
}

EPurpleDeathOrders FPurpleDeathAttackMoves::GetOrders(ICommands& Orders)
{
	const UCommandData* const Queue = Orders.GetIsValidCommandData();
	const EAbilityID Active = IsValid(Queue) ? Queue->GetCurrentlyActiveCommandType() : EAbilityID::IdIdle;
	if (Active == EAbilityID::IdIdle)
	{
		return EPurpleDeathOrders::None;
	}
	// A fight on the way of an attack move reads as an attack that still has the goal of a move.
	return Active == EAbilityID::IdAttack && not Queue->GetLastMoveGoal().IsSet() ? EPurpleDeathOrders::Attacks
		: EPurpleDeathOrders::Busy;
}

bool FPurpleDeathAttackMoves::HandBack(AActor& Unit, const AActor& Hidden, const float Time)
{
	ICommands* const Orders = Cast<ICommands>(&Unit);
	return Orders != nullptr && HandBack(*Orders, PurpleDeathAttackMoves::GetAimsAt(Unit, Hidden), Time);
}

bool FPurpleDeathAttackMoves::HandBack(ICommands& Orders, const bool bAimsAtHidden, const float Time)
{
	const UCommandData* const Queue = Orders.GetIsValidCommandData();
	if (not bAimsAtHidden || not IsValid(Queue) || Time < M_NextTimes.FindRef(Queue))
	{
		return false;
	}
	// A fight on the way of an attack move reads as an attack that still has the goal of a move.
	if (Queue->GetCurrentlyActiveCommandType() != EAbilityID::IdAttack || not Queue->GetLastMoveGoal().IsSet())
	{
		return false;
	}
	M_NextTimes.Add(Queue, Time + PurpleDeathAttackMoves::SecondsBetween);
	return Orders.TryDoneExecutingCommand(EAbilityID::IdAttack, Queue->GetCurrentCommandExecutionSerial());
}
