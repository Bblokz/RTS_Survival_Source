// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/SquadController.h"
#include "PDCrawlerSquad.generated.h"

/**
 * @brief A pack of Crawlers. Orders, selection, health bar and co-op are those of any squad; the pack takes no cover and
 * looks further than its sting reaches when it attacks on the move.
 * @note Setup in Blueprint: SquadUnitClasses = six times the Crawler.
 */
UCLASS()
class RTS_SURVIVAL_API APDCrawlerSquad : public ASquadController
{
	GENERATED_BODY()

public:
	virtual float GetSquadRange() override;
	/** A Crawler hooks its legs into a Carrier; it can sit in no vehicle or house. */
	virtual ECommandQueueError EnterCargo(AActor* CarrierActor, const bool bSetUnitToIdle) override;

protected:
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	/** A pack that hunts does not wait where its last prey fell. */
	virtual void OnUnitIdleAndNoNewCommands() override;

	/** Soldiers end a move twice as far apart as they walk; the pack keeps the same room all the way. */
	virtual FVector GetFinalPathPointOffset(const FVector& UnitOffset) const override { return UnitOffset; }
	/** The plan of the move preview puts soldiers shoulder to shoulder or behind walls. */
	virtual bool TryTakePlannedMove(const FVector& MoveToLocation, FSquadPlannedMove& OutPlannedMove) override;
	virtual void StartGeneratingSpawnLocations(const FVector& GridOriginLocation) override;

private:
	// When it may look for its next prey, so that prey it cannot get does not make it ask every frame.
	double M_NextHuntTime = 0.0;

	bool GetIsCarried() const;
	void HuntNextPrey();
	void AttackIfStillIdle(AActor* Prey);

	/** The construction script of the copied squad Blueprint writes the type of the squad it was copied from. */
	void SetSubtypeOfPack() const;
};
