#pragma once

#include "CoreMinimal.h"

#include "HarvesterStatus.generated.h"


UENUM()
enum EHarvesterAIAction : uint8
{
	NoHarvestingAction,
	MoveToResource,
	PlayHarvestAnimation,
	HarvestResource,
	AsyncFindDropOff,
	MoveToDropOff,
	DropOff,
	AsyncFindResource,
	FinishHarvestCommand,
	UnstuckTowardsResource,
	UnstuckTowardsDropOff,
	// Crane unload at a drop-off with an unload station: line up ahead of the reserved bay, reverse in, wait.
	MoveToUnloadBayApproach,
	ReverseIntoUnloadBay,
	CraneUnloading,
	// Every bay of the drop-off's crane is taken: wait in the station's queue near the bays until one frees up. A crane
	// drop-off never takes cargo the instant way.
	WaitForUnloadBay
};

static FString GetStringHarvesterAIStatus(EHarvesterAIAction Status)
{
	switch (Status)
	{
	case EHarvesterAIAction::NoHarvestingAction:
		return "NoHarvestingAction";
	case EHarvesterAIAction::MoveToResource:
		return "MoveToResource";
	case EHarvesterAIAction::PlayHarvestAnimation:
		return "PlayHarvestAnimation";
	case EHarvesterAIAction::HarvestResource:
		return "HarvestResource";
	case EHarvesterAIAction::AsyncFindDropOff:
		return "AsyncFindDropOff";
	case EHarvesterAIAction::MoveToDropOff:
		return "HarvestAIAction_MoveToDropOff";
	case EHarvesterAIAction::DropOff:
		return "DropOff";
	case EHarvesterAIAction::AsyncFindResource:
		return "AsyncFindResource";
	case EHarvesterAIAction::FinishHarvestCommand:
		return "FinishHarvestCommand";
	case EHarvesterAIAction::MoveToUnloadBayApproach:
		return "MoveToUnloadBayApproach";
	case EHarvesterAIAction::ReverseIntoUnloadBay:
		return "ReverseIntoUnloadBay";
	case EHarvesterAIAction::CraneUnloading:
		return "CraneUnloading";
	case EHarvesterAIAction::WaitForUnloadBay:
		return "WaitForUnloadBay";
	case EHarvesterAIAction::UnstuckTowardsResource:
		return "UnstuckTowardsResource";
	case EHarvesterAIAction::UnstuckTowardsDropOff:
		return "UnstuckTowardsDropOff";
	default:
		return "Unknown";
	}
}

UENUM()
enum EResourceValidation : uint8
{
	IsValidForHarvest,
	ResourceNotValid,
	ResourceEmpty,
	CargoFull
};

static FString GetStringResourceValidation(EResourceValidation Validation)
{
	switch (Validation)
	{
	case IsValidForHarvest:
		return "IsValidForHarvest";
	case ResourceNotValid:
		return "ResourceNotValid";
	case ResourceEmpty:
		return "ResourceEmpty";
	case CargoFull:
		return "CargoFull";
	default:
		return "Unknown";
	}
}
