// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SquadTargetAcquisition.h"

#include "DrawDebugHelpers.h"

#include "RTS_Survival/RTSComponents/CargoMechanic/CargoSquad/CargoSquad.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace SquadTargetAcquisitionDebug
{
	constexpr float CannotAggroCargoZOffset = 760.f;
	constexpr float DebugStringDuration = 6.f;
}

void USquadTargetAcquisition::BeginPlay()
{
	M_OwningSquad = Cast<ASquadController>(GetOwner());
	(void)GetIsValidOwningSquad();
	Super::BeginPlay();
}

void USquadTargetAcquisition::IssueAttackClosestVisibleTargetInAggroRange(AActor* TargetActor)
{
	if (not GetIsValidOwningSquad())
	{
		return;
	}
	const bool bFiresFromCargo = GetIsInsideCargoWithOwnTargets();
	if (bFiresFromCargo && not GetIsInWeaponRange(TargetActor))
	{
		return;
	}
	// Marks the attack as the stance's own choice instead of an order.
	M_OwningSquad->IssueAutonomousAttack(TargetActor);
	ICommands* const Commands = M_OwningSquad.Get();
	const UCommandData* const CommandData = Commands->GetIsValidCommandData();
	if (not bFiresFromCargo || not IsValid(CommandData))
	{
		return;
	}
	M_OwnCargoTarget = TargetActor;
	M_OwnCargoAttackSerial = CommandData->GetCurrentCommandExecutionSerial();
	bM_HasOwnCargoAttack = true;
}

void USquadTargetAcquisition::OnEnteredCargoWithOwnTargets()
{
	StartAggroTimer();
}

bool USquadTargetAcquisition::GetIsInsideCargoWithOwnTargets() const
{
	const UCargoSquad* const CargoSquad =
		M_OwningSquad.IsValid() ? M_OwningSquad->FindComponentByClass<UCargoSquad>() : nullptr;
	return IsValid(CargoSquad) && CargoSquad->GetIsInsideCargoWithOwnTargets();
}

bool USquadTargetAcquisition::IsAggroTimerAllowed() const
{
	return Super::IsAggroTimerAllowed() || GetIsInsideCargoWithOwnTargets();
}

bool USquadTargetAcquisition::GetIsInWeaponRange(const AActor* TargetActor) const
{
	return IsValid(TargetActor) && GetIsValidOwningSquad()
		&& FVector::Dist2D(TargetActor->GetActorLocation(), M_OwningSquad->GetActorLocation()) <= GetOwnerRange();
}

void USquadTargetAcquisition::OnTargetsFound(const TArray<AActor*>& Targets)
{
	StopOwnAttackOutOfRange();
	if (not GetIsInsideCargoWithOwnTargets())
	{
		Super::OnTargetsFound(Targets);
		return;
	}
	// The search also covers the aggro range; the base takes the first target, which has to be one they can hit.
	Super::OnTargetsFound(Targets.FilterByPredicate([this](const AActor* const Target)
	{
		return GetIsInWeaponRange(Target);
	}));
}

void USquadTargetAcquisition::StopOwnAttackOutOfRange()
{
	if (not bM_HasOwnCargoAttack || not GetIsValidOwningSquad())
	{
		return;
	}
	ICommands* const Commands = M_OwningSquad.Get();
	const bool bIsStillThatAttack =
		Commands->GetDoesCurrentCommandExecutionMatch(EAbilityID::IdAttack, M_OwnCargoAttackSerial);
	if (bIsStillThatAttack && GetIsInsideCargoWithOwnTargets() && GetIsInWeaponRange(M_OwnCargoTarget.Get()))
	{
		return;
	}
	bM_HasOwnCargoAttack = false;
	// Any other order, or the same attack outside the vehicle, goes on.
	if (bIsStillThatAttack && GetIsInsideCargoWithOwnTargets())
	{
		Commands->SetUnitToIdle();
	}
}

ETargetPreference USquadTargetAcquisition::GetOwnerTargetPreference() const
{
	if (not GetIsValidOwningSquad())
	{
		return ETargetPreference::None;
	}
	return M_OwningSquad->GetSquadTargetPreference();

}

bool USquadTargetAcquisition::CanAggroEnemies() const
{
	if (not GetIsValidOwningSquad() || not M_OwningSquad->GetIsUnitIdle())
	{
		return false;
	}
	const UCargoSquad* CargoSquad = M_OwningSquad->FindComponentByClass<UCargoSquad>();
	if (IsValid(CargoSquad) && CargoSquad->GetIsInsideCargoWithOwnTargets())
	{
		return true;
	}
	if (IsValid(CargoSquad) && CargoSquad->GetIsInsideCargo())
	{
		if constexpr (DeveloperSettings::Debugging::GTargetAcquisition_Compile_DebugSymbols)
		{
			OnCargo_Debugging();
		}
		return false;
	}
	return Super::CanAggroEnemies();
}

float USquadTargetAcquisition::GetOwnerRange() const
{
	if (not GetIsValidOwningSquad())
	{
		return 0.f;
	}
	return M_OwningSquad->GetSquadRange();
}

bool USquadTargetAcquisition::GetIsValidOwningSquad() const
{
	if (M_OwningSquad.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("No valid owning squad for squad target acquisition component: " + GetName());
	return false;
}

void USquadTargetAcquisition::OnCargo_Debugging() const
{
	const AActor* OwnerActor = GetOwner();
	if (not IsValid(OwnerActor))
	{
		return;
	}

	DrawDebugString(
		GetWorld(),
		OwnerActor->GetActorLocation()
			+ FVector(0.f, 0.f, SquadTargetAcquisitionDebug::CannotAggroCargoZOffset),
		TEXT("Cannot aggro due to cargo"),
		nullptr,
		FColor::Orange,
		SquadTargetAcquisitionDebug::DebugStringDuration,
		false
	);
}
