// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RallyPointAction.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderExecutor.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"

#include "Kismet/KismetMathLibrary.h"
#include "RTS_Survival/CaptureMechanic/CaptureMechanicHelpers.h"
#include "RTS_Survival/CaptureMechanic/CaptureInterface/CaptureInterface.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalIcons/AnimatedIconTypes.h"
#include "RTS_Survival/GameUI/TrainingUI/Interface/Trainer.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectablePawnMaster.h"
#include "RTS_Survival/PickupItems/Items/ItemsMaster.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace
{
	// Each check mirrors the controller's click dispatch for the same command, so a trained unit does what the same
	// unit would do if the player right-clicked the target with it.

	bool GetCanHarvest(AActor* Unit, ICommands& Commands)
	{
		return Unit->IsA(ASelectablePawnMaster::StaticClass())
			&& Commands.GetIsHarvester() != nullptr
			&& Commands.HasAbility(EAbilityID::IdHarvestResource);
	}

	bool GetCanPickup(ASquadController* Squad)
	{
		return IsValid(Squad) && Squad->CanSquadPickupWeapon() && Squad->HasAbility(EAbilityID::IdPickupItem);
	}

	bool GetCanCapture(AActor* Target, ASquadController* Squad)
	{
		const ICaptureInterface* CaptureInterface = FCaptureMechanicHelpers::GetValidCaptureInterface(Target);
		if (CaptureInterface == nullptr || not IsValid(Squad))
		{
			return false;
		}
		ICommands* SquadCommands = Squad;
		return SquadCommands->GetCanCaptureUnits()
			&& Squad->GetSquadUnitAmount() >= CaptureInterface->GetCaptureUnitAmountNeeded();
	}

	bool GetCanScavenge(ASquadController* Squad)
	{
		return IsValid(Squad) && Squad->GetIsScavenger() && Squad->HasAbility(EAbilityID::IdScavenge);
	}

	bool GetCanManTeamWeapon(AActor* Target, ASquadController* Squad)
	{
		const ATeamWeapon* TeamWeapon = Cast<ATeamWeapon>(Target);
		return IsValid(TeamWeapon) && IsValid(Squad)
			&& FAbilityHelpers::GetCanSquadRemanAbandonedTeamWeapon(Squad, TeamWeapon);
	}

	bool GetCanEnterCargo(ASquadController* Squad)
	{
		return IsValid(Squad) && Squad->HasAbility(EAbilityID::IdEnterCargo);
	}

	/** @return Whether this unit may get the action at all; nothing is issued or cleared here. */
	bool GetCanDoAction(const ERallyPointAction Action, AActor* Target, AActor* Unit, ICommands& Commands)
	{
		ASquadController* Squad = Cast<ASquadController>(Unit);
		switch (Action)
		{
		case ERallyPointAction::HarvestResource:
			return GetCanHarvest(Unit, Commands);
		case ERallyPointAction::PickupItem:
			return GetCanPickup(Squad);
		case ERallyPointAction::Capture:
			return GetCanCapture(Target, Squad);
		case ERallyPointAction::Scavenge:
			return GetCanScavenge(Squad);
		case ERallyPointAction::ManTeamWeapon:
			return GetCanManTeamWeapon(Target, Squad);
		case ERallyPointAction::EnterCargo:
			return GetCanEnterCargo(Squad);
		default:
			return false;
		}
	}

	ECommandQueueError IssueAction(const ERallyPointAction Action, AActor* Target, ICommands& Commands)
	{
		constexpr bool bSetUnitToIdle = true;
		switch (Action)
		{
		case ERallyPointAction::HarvestResource:
			return Commands.HarvestResource(Target, bSetUnitToIdle);
		case ERallyPointAction::PickupItem:
			return Commands.PickupItem(Cast<AItemsMaster>(Target), bSetUnitToIdle);
		case ERallyPointAction::Capture:
			return Commands.CaptureActor(Target, bSetUnitToIdle);
		case ERallyPointAction::Scavenge:
			return Commands.ScavengeObject(Target, bSetUnitToIdle);
		case ERallyPointAction::ManTeamWeapon:
			return Commands.ManAbandonedTeamWeapon(Target, bSetUnitToIdle);
		case ERallyPointAction::EnterCargo:
			return Commands.EnterCargo(Target, bSetUnitToIdle);
		default:
			return ECommandQueueError::AbilityNotAllowed;
		}
	}
}

ERallyPointAction FRallyPointActionHelpers::GetActionForCommand(const ECommandType CommandType)
{
	switch (CommandType)
	{
	case ECommandType::HarvestResource:
		return ERallyPointAction::HarvestResource;
	case ECommandType::PickupItem:
		return ERallyPointAction::PickupItem;
	case ECommandType::CaptureActor:
		return ERallyPointAction::Capture;
	case ECommandType::ScavengeObject:
		return ERallyPointAction::Scavenge;
	case ECommandType::ManAbandonedTeamWeapon:
		return ERallyPointAction::ManTeamWeapon;
	case ECommandType::EnterCargo:
		return ERallyPointAction::EnterCargo;
	default:
		return ERallyPointAction::None;
	}
}

ERTSVerticalAnimatedIcon FRallyPointActionHelpers::GetIconForAction(const ERallyPointAction Action,
                                                                   const AActor* Target)
{
	switch (Action)
	{
	case ERallyPointAction::HarvestResource:
		return GetHarvestIconForResource(Target);
	case ERallyPointAction::PickupItem:
		return ERTSVerticalAnimatedIcon::Command_PickupItem;
	case ERallyPointAction::Capture:
		return ERTSVerticalAnimatedIcon::Command_Capture;
	case ERallyPointAction::Scavenge:
		return ERTSVerticalAnimatedIcon::Command_Scavenge;
	case ERallyPointAction::ManTeamWeapon:
		return ERTSVerticalAnimatedIcon::Command_ManTeamWeapon;
	case ERallyPointAction::EnterCargo:
		return ERTSVerticalAnimatedIcon::Command_EnterCargo;
	default:
		return ERTSVerticalAnimatedIcon::None;
	}
}

ERTSVerticalAnimatedIcon FRallyPointActionHelpers::GetHarvestIconForResource(const AActor* Resource)
{
	const ACPPResourceMaster* ResourceMaster = Cast<ACPPResourceMaster>(Resource);
	if (not IsValid(ResourceMaster))
	{
		return ERTSVerticalAnimatedIcon::Command_HarvestResource;
	}
	const UResourceComponent* ResourceComponent = ResourceMaster->GetResourceComponent();
	const bool bIsMetal = IsValid(ResourceComponent)
		&& ResourceComponent->GetResourceType() == ERTSResourceType::Resource_Metal;
	return bIsMetal ? ERTSVerticalAnimatedIcon::Command_HarvestMetal : ERTSVerticalAnimatedIcon::Command_HarvestResource;
}

bool FRallyPointActionHelpers::GetIsTargetUsable(const ERallyPointAction Action, AActor* Target)
{
	if (Action == ERallyPointAction::None || not RTSFunctionLibrary::RTSIsValid(Target))
	{
		return false;
	}
	switch (Action)
	{
	case ERallyPointAction::Capture:
		return FCaptureMechanicHelpers::GetValidCaptureInterface(Target) != nullptr;
	case ERallyPointAction::Scavenge:
		{
			const AScavengeableObject* ScavengeObject = Cast<AScavengeableObject>(Target);
			return IsValid(ScavengeObject) && ScavengeObject->GetCanScavenge()
				&& not ScavengeObject->GetIsScavengedOrDestroyed();
		}
	case ERallyPointAction::ManTeamWeapon:
		{
			const ATeamWeapon* TeamWeapon = Cast<ATeamWeapon>(Target);
			return IsValid(TeamWeapon) && TeamWeapon->GetIsAbandoned();
		}
	default:
		return true;
	}
}

bool FRallyPointActionHelpers::GetIsEnabledTrainer(AActor* Actor)
{
	if (not IsValid(Actor) || not Actor->GetClass()->ImplementsInterface(UTrainer::StaticClass()))
	{
		return false;
	}
	ITrainer* Trainer = Cast<ITrainer>(Actor);
	if (Trainer == nullptr)
	{
		return false;
	}
	const UTrainerComponent* TrainerComponent = Trainer->GetTrainerComponent();
	return IsValid(TrainerComponent) && TrainerComponent->GetIsAbleToTrain() && TrainerComponent->GetUsesRallyPoint();
}

bool FRallyPointActionHelpers::TryIssueAction(const ERallyPointAction Action, AActor* Target, AActor* Unit,
                                              const FVector& FallbackLocation)
{
	if (not GetIsTargetUsable(Action, Target) || not RTSFunctionLibrary::RTSIsValid(Unit)
		|| (FRTSPlayers::HasMatchRoles() && not FRTSOrderExecutor::RallyAllowed(*Unit, Target, uint8(Action), true)))
	{
		return false;
	}
	ICommands* Commands = Cast<ICommands>(Unit);
	if (Commands == nullptr || not GetCanDoAction(Action, Target, Unit, *Commands))
	{
		return false;
	}
	if (IssueAction(Action, Target, *Commands) == ECommandQueueError::NoError)
	{
		return true;
	}
	// Some orders clear the queue before they refuse; walk to the rally point so the unit does not idle at the exit.
	const FRotator FacingTarget = UKismetMathLibrary::FindLookAtRotation(Unit->GetActorLocation(), FallbackLocation);
	constexpr bool bSetUnitToIdle = true;
	Commands->MoveToLocation(FallbackLocation, bSetUnitToIdle, FacingTarget);
	return true;
}
