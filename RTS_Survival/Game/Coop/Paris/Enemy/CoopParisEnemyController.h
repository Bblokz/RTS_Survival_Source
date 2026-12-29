// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
// The enemy controller headers are not self-contained: these engine types must come first.
#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "TimerManager.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Game/Coop/Paris/CoopParisTypes.h"
#include "RTS_Survival/Game/Coop/Paris/Data/CoopParisData.h"
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisBaseYard.h"
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisEnemyPlan.h"
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisGrowthWalkout.h"
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisRaids.h"
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisRetreat.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"

#include "CoopParisEnemyController.generated.h"

struct FCoopParisMap;
class UCoopParisCrownKeeper;
enum class ESkirmishPersonality : uint8;

/** What the Soviets know about the match, refreshed every second. Masks hold a bit per ECoopParisCrown. */
struct FCoopParisEnemyView
{
	uint8 SovietFlags = CoopParis::AllCrowns;
	uint8 PlayerFlags = 0;
	uint8 Swallowed = 0;
	// Entrances that shake or have a living nest; nobody is sent within reach of them without need.
	uint8 Nests = 0;
	// Nests that have burst so far: every one weakens the counterattacks.
	int32 NestsOpened = 0;
	// Players that hold fewer than two crowns are left some air.
	int32 PlayerCrowns = 0;
	// The players have held two crowns before: the race for the hold is on.
	bool bHasHoldFallen = false;
};

/** @brief The Soviet player of Coop_Paris: a Harvest base that keeps the three crowns garrisoned and takes them back. */
UCLASS()
class ACoopParisEnemyController : public ASkirmishEnemyController
{
	GENERATED_BODY()

public:
	explicit ACoopParisEnemyController(const FObjectInitializer& ObjectInitializer);

	/**
	 * @brief Brings the Soviets into the running match on the host, with a headquarters at the base of the map.
	 * @param World World of the host.
	 * @param Map Places of the match.
	 * @param Level Strength for the chosen difficulty.
	 * @param Personality Personality from the lobby.
	 * @return Null when the base could not be made.
	 */
	static ACoopParisEnemyController* Join(UWorld& World, const FCoopParisMap& Map, const FCoopParisLevel& Level,
	                                       ESkirmishPersonality Personality);

	/** Call once a second while the match runs. */
	void Observe(const FCoopParisEnemyView& View);

	/** @return Whether the Soviets had a headquarters and have lost it; false while the first one still unpacks. */
	bool GetHasLostHeadquarters() const;

	/** The hold is gone: training ends and every unit leaves to the west. Units that arrive there are removed. */
	void BeginRetreat();

	/** @return Units that left the map since BeginRetreat; a squad counts as one. */
	int32 GetRetreatedUnits() const { return M_Retreat.GetRemovedUnits(); }

	/** @return How many fresh units may come now. None after the headquarters is lost or while the army is full. */
	int32 GetFreePlaces() const;

	/**
	 * @brief The answer to a crown that is spared: a raid on the base of the player who holds it, so that the other one is
	 * free to win a crown back.
	 * @return False when nobody left; a usual raid on that base is under way or due then, or no unit is free.
	 */
	bool TrySendRaidInstead(ECoopParisCrown Spared);

	const FCoopParisRaids& GetRaids() const { return M_Raids; }

	/** For the callback of the spawner. */
	void OnRaiderCalledIn(int32 Bank, AActor& Unit);

	/** Adds the classes this side spawns by path, which no soft class property names. For the list of the net layer. */
	static void AddClasses(TArray<FString>& Paths);

	virtual bool GetMayAttack() const override;
	/** The skirmish waves would all go to the nearest base; FCoopParisRaids treats both players alike. */
	virtual bool GetSendsWaves() const override { return false; }
	virtual void ApplyDifficultyBonus(const FSkirmishDifficultyBonus& Bonus) override;
	virtual void FilterEnemyGlobalAbilityOptions(const TArray<UGlobalAbility*>& AvailableAbilities,
	                                             TArray<TTuple<UGlobalAbility*, FVector>>& InOutOptions) const override;

private:
	void StartMatch(const FCoopParisMap& Map);
	void ObserveHeadquarters();
	/** The strategy keeps a copy of the mission settings, so both change. */
	void SetArmyLimit(int32 MostUnits);
	void StepRetreat();

	UPROPERTY()
	TObjectPtr<UCoopParisCrownKeeper> M_CrownKeeper;
	bool GetIsValidCrownKeeper() const;

	FCoopParisLevel M_Level;
	FCoopParisSovietNumbers M_Numbers;
	FCoopParisEnemyPlaces M_Places;
	FCoopParisEnemyPace M_Pace;
	FCoopParisGrowthWalkout M_GrowthWalkout;
	FCoopParisRetreat M_Retreat;
	FCoopParisRaids M_Raids;
	FCoopParisBaseYard M_BaseYard;
	FTimerHandle M_RetreatTimer;
	double M_FirstAttackAt = 0.0;
	int32 M_ChecksWithoutHeadquarters = 0;
	bool bM_HasSeenHeadquarters = false;
	bool bM_HasLostHeadquarters = false;
};
