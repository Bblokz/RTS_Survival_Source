// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilityType/EGlobalAbilityType.h"
#include "RTS_Survival/TechTree/Technologies/Technologies.h"
#include "Subsystems/WorldSubsystem.h"

#include "RTSMatchEventSubsystem.generated.h"

enum class ERTSMatchEventKind : uint8
{
	UnitLost,
	UnitHit,
	Building,
	Training,
	Research,
	Scavenging,
	Strike
};

enum class ERTSMatchEventStage : uint8
{
	Started,
	Finished,
	Cancelled
};

/** Something that has just happened in the match. Its actors can be on their way out: use them during the call only. */
struct FRTSMatchEvent
{
	ERTSMatchEventKind Kind = ERTSMatchEventKind::UnitLost;
	ERTSMatchEventStage Stage = ERTSMatchEventStage::Finished;
	// The unit or building that it is about; for training that is not finished the building that trains, and for scavenging who does it.
	AActor* Unit = nullptr;
	int32 Player = INDEX_NONE;
	FVector Place = FVector::ZeroVector;
	// Of training.
	FTrainingOption Option;
	ETechnology Technology = ETechnology::Tech_NONE;
	EGlobalAbility Ability = EGlobalAbility::GA_None;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnRTSMatchEvent, const FRTSMatchEvent&);

/**
 * @brief Tells listeners on the host what happens to any unit and what players do in their base. The code that does these
 * things calls the static functions; without a listener they do nothing.
 */
UCLASS()
class RTS_SURVIVAL_API URTSMatchEventSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	/** @param Unit A vehicle, plane, building or whole squad. @param Place Where it was; a squad without soldiers does not know. */
	static void ReportLost(AActor& Unit, const FVector& Place);
	/** Call for every hit; listeners hear at most one in a while for each unit. @param Unit Also a soldier, for the squad. */
	static void ReportHit(AActor& Unit);
	/**
	 * A building counts once: not when it packs up and unfolds again, and nothing is finished or cancelled that did not start in the
	 * match.
	 */
	static void ReportBuilding(AActor& Building, ERTSMatchEventStage Stage);
	/** @param Trainer The building that trains. @param Unit The new unit when it is finished. */
	static void ReportTraining(AActor* Trainer, const FTrainingOption& Option, ERTSMatchEventStage Stage, AActor* Unit = nullptr);
	static void ReportResearch(const UObject& Context, ETechnology Technology, ERTSMatchEventStage Stage, int32 Player);
	/** @param Find The wreck or crate. @param Scavenger The squad or harvester, or null when it is gone. */
	static void ReportScavenging(const AActor& Find, AActor* Scavenger, ERTSMatchEventStage Stage, int32 Player);
	/** @param Place Where the player wants it. */
	static void ReportStrike(const UObject& Context, EGlobalAbility Ability, int32 Player, const FVector& Place);

	/** A squad goes on as another actor; hits on it count on from the last one. */
	void HandleReplaced(const AActor& Old, const AActor& New);

	FOnRTSMatchEvent OnMatchEvent;

private:
	/** @return The subsystem when this PC is not that of a guest, or null. */
	static URTSMatchEventSubsystem* FindOnHost(const UObject* Context);
	/** @return The subsystem when somebody listens on this PC and it is not that of a guest, or null. */
	static URTSMatchEventSubsystem* FindHeard(const UObject* Context);
	/** @return Whether this stage of a building counts. */
	bool GetIsNewStage(const AActor& Building, ERTSMatchEventStage Stage);
	/** @return Whether the last hit that counted was long enough ago. */
	bool GetIsNewHit(const AActor& Unit);

	// Under construction for the first time.
	TSet<TObjectKey<AActor>> M_InConstruction;
	TSet<TObjectKey<AActor>> M_Built;
	TMap<TObjectKey<AActor>, double> M_LastHitSeconds;
};
