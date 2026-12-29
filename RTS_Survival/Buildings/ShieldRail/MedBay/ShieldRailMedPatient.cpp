// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailMedPatient.h"

// The health and damage headers are not self-contained: these engine types must come first.
#include "Components/SlateWrapperTypes.h"
#include "GameFramework/DamageType.h"

#include "Algo/Transform.h"
#include "Engine/World.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/CargoSquad/CargoSquad.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/RTSEngagementStance/RTSAggroBehaviour.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnitPlannedPosition.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "ShieldRailMedPlaces.h"

namespace ShieldRailMedPatientPrivate
{
	// A gun and its crew stand wider than their goal.
	constexpr double TeamWeaponTolerance = 700.0;
	constexpr float FullHealthTolerance = 0.5f;

	UHealthComponent* GetHealth(const ASquadUnit* Soldier)
	{
		return IsValid(Soldier) ? Soldier->FindComponentByClass<UHealthComponent>() : nullptr;
	}
}

TArray<ASquadUnit*> ShieldRailMedSquad::GetLiving(const ASquadController& Squad)
{
	TArray<ASquadUnit*> Living;
	for (ASquadUnit* Soldier : const_cast<ASquadController&>(Squad).GetSquadUnitsChecked())
	{
		const UHealthComponent* Health = ShieldRailMedPatientPrivate::GetHealth(Soldier);
		if (RTSFunctionLibrary::RTSIsValid(Soldier) && IsValid(Health) && Health->GetCurrentHealth() > 0.f)
		{
			Living.Add(Soldier);
		}
	}
	return Living;
}

bool ShieldRailMedSquad::GetIsHurt(const ASquadController& Squad, const double Share)
{
	return GetLiving(Squad).ContainsByPredicate([Share](const ASquadUnit* Soldier)
	{
		const UHealthComponent* Health = ShieldRailMedPatientPrivate::GetHealth(Soldier);
		return Health->GetCurrentHealth() < Health->GetMaxHealth() * Share;
	});
}

bool ShieldRailMedSquad::GetIsWhole(const ASquadController& Squad)
{
	return not GetLiving(Squad).ContainsByPredicate([](const ASquadUnit* Soldier)
	{
		const UHealthComponent* Health = ShieldRailMedPatientPrivate::GetHealth(Soldier);
		return Health->GetCurrentHealth() < Health->GetMaxHealth() - ShieldRailMedPatientPrivate::FullHealthTolerance;
	});
}

void ShieldRailMedSquad::Heal(const ASquadController& Squad, const float HealthPerSoldier)
{
	for (const ASquadUnit* Soldier : GetLiving(Squad))
	{
		ShieldRailMedPatientPrivate::GetHealth(Soldier)->Heal(HealthPerSoldier);
	}
}

bool ShieldRailMedSquad::GetIsInCargo(const ASquadController& Squad)
{
	const UCargoSquad* Cargo = Squad.FindComponentByClass<UCargoSquad>();
	return IsValid(Cargo) && Cargo->GetIsInsideCargo();
}

FVector ShieldRailMedSquad::GetMiddle(const ASquadController& Squad)
{
	const TArray<ASquadUnit*> Living = GetLiving(Squad);
	FVector Sum = FVector::ZeroVector;
	for (const ASquadUnit* Soldier : Living)
	{
		Sum += Soldier->GetActorLocation();
	}
	return Living.IsEmpty() ? Squad.GetActorLocation() : Sum / Living.Num();
}

bool FShieldRailMedPatient::Send(
	ASquadController& Squad, const TArray<FVector>& Places, const FVector& Middle, const FVector& Facing)
{
	Reset();
	const TArray<ASquadUnit*> Living = ShieldRailMedSquad::GetLiving(Squad);
	UCommandData* Commands = Squad.GetIsValidCommandData();
	if (Living.IsEmpty() || not IsValid(Commands) || ShieldRailMedSquad::GetIsInCargo(Squad))
	{
		return false;
	}
	M_CameFrom = ShieldRailMedSquad::GetMiddle(Squad);
	if (not Squad.GetSquadAlreadyHasTeamWeapon())
	{
		TArray<FVector> Men;
		Algo::Transform(Living, Men, [](const ASquadUnit* Soldier) { return Soldier->GetActorLocation(); });
		const TArray<int32> Chosen = ShieldRailMedPlaces::Assign(Men, Places);
		TArray<FSquadUnitPlannedDestination> Destinations;
		for (int32 Man = 0; Man < Living.Num(); ++Man)
		{
			if (not Places.IsValidIndex(Chosen[Man]))
			{
				continue;
			}
			FSquadUnitPlannedDestination& Destination = Destinations.AddDefaulted_GetRef();
			Destination.SquadUnit = Living[Man];
			Destination.Position.Location = Places[Chosen[Man]];
			Destination.Position.Facing = Facing;
			Destination.Position.Type = ESquadPlannedPositionType::RegularStanding;
			M_Places.Emplace(Living[Man], Places[Chosen[Man]]);
		}
		Squad.SetPlannedMoveDestinations(Middle, MoveTemp(Destinations));
	}
	const uint64 SerialBefore = Commands->GetCurrentCommandExecutionSerial();
	const ECommandQueueError Error = Squad.MoveToLocation(Middle, true, Facing.Rotation());
	const uint64 Serial = Commands->GetCurrentCommandExecutionSerial();
	// An order that has to wait for something else is no order the bay can follow.
	if (Error != ECommandQueueError::NoError || Serial == SerialBefore)
	{
		M_Places.Reset();
		return false;
	}
	M_Squad = &Squad;
	M_Middle = Middle;
	M_OrderSerial = Serial;
	M_SentAt = Squad.GetWorld()->GetTimeSeconds();
	return true;
}

void FShieldRailMedPatient::Hold()
{
	ASquadController* Squad = GetSquad();
	if (not IsValid(Squad) || bM_IsHeld)
	{
		return;
	}
	bM_IsHeld = true;
	bM_WasCoverBlocked = Squad->GetIsAutomaticCoverBlocked();
	bM_WasAggressive = Squad->GetEngagementStance() == ERTSAggroBehaviour::Stance_Aggressive;
	Squad->SetAutomaticCoverBlocked(true);
	if (bM_WasAggressive)
	{
		Squad->SetAggroStance(ERTSAggroBehaviour::Stance_HoldPosition);
	}
}

void FShieldRailMedPatient::Free()
{
	ASquadController* Squad = GetSquad();
	if (bM_IsHeld && IsValid(Squad))
	{
		Squad->SetAutomaticCoverBlocked(bM_WasCoverBlocked);
		if (bM_WasAggressive && Squad->GetEngagementStance() == ERTSAggroBehaviour::Stance_HoldPosition)
		{
			Squad->SetAggroStance(ERTSAggroBehaviour::Stance_Aggressive);
		}
	}
	bM_IsHeld = false;
}

void FShieldRailMedPatient::Reset()
{
	Free();
	*this = FShieldRailMedPatient();
}

bool FShieldRailMedPatient::GetIsAlive() const
{
	const ASquadController* Squad = GetSquad();
	return IsValid(Squad) && not Squad->IsActorBeingDestroyed() && not ShieldRailMedSquad::GetLiving(*Squad).IsEmpty();
}

bool FShieldRailMedPatient::GetIsOrderOurs() const
{
	ASquadController* Squad = GetSquad();
	const UCommandData* Commands = IsValid(Squad) ? Squad->GetIsValidCommandData() : nullptr;
	return IsValid(Commands) && Commands->GetCurrentCommandExecutionSerial() == M_OrderSerial;
}

bool FShieldRailMedPatient::GetHasStopped() const
{
	ASquadController* Squad = GetSquad();
	return not IsValid(Squad) || Squad->GetIsUnitIdle();
}

bool FShieldRailMedPatient::GetIsInPlace(const double Tolerance) const
{
	const ASquadController* Squad = GetSquad();
	if (not IsValid(Squad))
	{
		return false;
	}
	if (M_Places.IsEmpty())
	{
		return FVector::Dist2D(ShieldRailMedSquad::GetMiddle(*Squad), M_Middle)
			< ShieldRailMedPatientPrivate::TeamWeaponTolerance;
	}
	return not M_Places.ContainsByPredicate([Tolerance](const TPair<TWeakObjectPtr<ASquadUnit>, FVector>& Place)
	{
		ASquadUnit* Soldier = Place.Key.Get();
		return RTSFunctionLibrary::RTSIsValid(Soldier) &&
			FVector::Dist2D(Soldier->GetActorLocation(), Place.Value) > Tolerance;
	});
}

bool FShieldRailMedPatient::GetHasNewcomer() const
{
	const ASquadController* Squad = GetSquad();
	return IsValid(Squad) && not M_Places.IsEmpty() &&
		ShieldRailMedSquad::GetLiving(*Squad).ContainsByPredicate([this](const ASquadUnit* Soldier)
		{
			return not M_Places.ContainsByPredicate([Soldier](const TPair<TWeakObjectPtr<ASquadUnit>, FVector>& Place)
			{
				return Place.Key.Get() == Soldier;
			});
		});
}

bool FShieldRailMedPatient::GetHasTeamWeapon() const
{
	const ASquadController* Squad = GetSquad();
	return IsValid(Squad) && Squad->GetSquadAlreadyHasTeamWeapon();
}
