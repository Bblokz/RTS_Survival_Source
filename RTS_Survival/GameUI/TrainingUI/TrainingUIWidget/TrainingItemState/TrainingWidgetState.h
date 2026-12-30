#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/Units/Variants/UnitVariantTypes.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"

#include "TrainingWidgetState.generated.h"


enum class ETechnology : uint8;

UENUM(Blueprintable)
enum class ETrainingItemStatus : uint8
{
	TS_LockedByTech,
	TS_LockedByUnit,
	TS_LockedByNeedVacantAircraftPad,
	TS_LockedByExpansion,
	TS_Unlocked,
	// A mission (tutorial) does not allow this option yet, see UMissionTrainingRestrictionSubsystem.
	TS_LockedByMission
};

// What the trainer's queue does with an option right now; the training item shows it over its icon.
UENUM(BlueprintType)
enum class ETrainingItemQueueStatus : uint8
{
	// Training, or not queued.
	QS_Normal,
	// The player put the option on hold; its queued items wait while the other options train.
	QS_OnHold,
	// The option trains now but the player cannot pay its next second; ShortResource says what is missing.
	QS_ShortOfResources,
	// The option is queued and released, but an item of another option trains first.
	QS_Waiting
};

UENUM()
enum class ERequirementCount : uint8
{
	SingleRequirement,
	DoubleAndRequirement,
	DoubleOrRequirement
};



USTRUCT(BlueprintType, Blueprintable)
struct FTrainingWidgetState
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, VisibleDefaultsOnly)
	FTrainingOption ItemID = FTrainingOption();
	UPROPERTY(BlueprintReadOnly, VisibleDefaultsOnly)
	int TotalTrainingTime = 0;
	UPROPERTY(BlueprintReadOnly, VisibleDefaultsOnly)
	ETrainingItemStatus TrainingStatus = ETrainingItemStatus::TS_Unlocked;
	// How many of this item are in the queue.
	UPROPERTY(BlueprintReadOnly, VisibleDefaultsOnly)
	int Count = 0;
	UPROPERTY(BlueprintReadOnly)
	ERequirementCount RequirementCount = ERequirementCount::SingleRequirement;
	UPROPERTY(BlueprintReadOnly)
	FTrainingOption RequiredUnit;
	UPROPERTY(BlueprintReadOnly)
	ETechnology RequiredTech = ETechnology::Tech_NONE;
	// Only used when a requirement has a second condition.
	UPROPERTY(BlueprintReadOnly, VisibleDefaultsOnly)
	ETrainingItemStatus TrainingStatusSecondRequirement = ETrainingItemStatus::TS_Unlocked;
	UPROPERTY(BlueprintReadOnly)
	FTrainingOption SecondaryRequiredUnit;
	// Only used when a requirement has a second condition.
	UPROPERTY(BlueprintReadOnly)
	ETechnology SecondaryRequiredTech = ETechnology::Tech_NONE;
	// Only used when a requirement has a second condition, on a single requirement we let the TrainingStatus drive this.
	UPROPERTY(BlueprintReadOnly)
	bool bIsFirstRequirementMet = false;
	// Only used when a requirement has a second condition.
	UPROPERTY(BlueprintReadOnly)
	bool bIsSecondRequirementMet = false;
	// Variant overrides of the DT_TrainingOptions row for this slot; all off when the player keeps the base unit.
	// Holds the variant brush asset as a UPROPERTY so every widget copy of this state keeps it alive for GC.
	UPROPERTY(BlueprintReadOnly, VisibleDefaultsOnly)
	FUnitVariantTrainingPresentation VariantPresentation;
	// On hold or stalled by a shortage; set by the training menu from the primary selected trainer's queue.
	UPROPERTY(BlueprintReadOnly, VisibleDefaultsOnly)
	ETrainingItemQueueStatus QueueStatus = ETrainingItemQueueStatus::QS_Normal;
	// The resource the player is short of while QueueStatus is QS_ShortOfResources.
	UPROPERTY(BlueprintReadOnly, VisibleDefaultsOnly)
	ERTSResourceType ShortResource = ERTSResourceType::Resource_None;

	// The requirement panel shows while such an option is hovered.
	bool GetIsLockedByRequirement() const
	{
		return TrainingStatus != ETrainingItemStatus::TS_Unlocked
			|| TrainingStatusSecondRequirement != ETrainingItemStatus::TS_Unlocked;
	}
};
