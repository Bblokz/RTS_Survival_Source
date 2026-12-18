// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "SkirmishAbilityLoadoutRules.h"
#include "SkirmishAbilityLoadoutSettings.h"
#include "TimerManager.h"

#include "SkirmishAbilityLoadoutComponent.generated.h"

class ASkirmishEnemyController;
class UGameUnitManager;
class UGlobalAbilitiesManager;
class UGlobalAbility;

/**
 * @brief Gives a Soviet skirmish AI its global abilities. Once the match difficulty is known it draws one ability
 * per slot the difficulty gets (DA_SkirmishAbilityLoadouts, else the code defaults) and loads them into the AI's
 * ability manager, with the difficulty's cooldown multiplier. After that it only filters what the strategic AI
 * wants to send: a slot's ability waits for its unlock minute and building, keeps to the target kinds it may hit
 * (no base strikes on the easy difficulties) and to the gap between strikes; recon is also aimed at the hostile
 * structures this AI knows. The Strike Division gets no loadout.
 * @note Created by ASkirmishEnemyController; the strategic AI asks it through the controller's
 * FilterEnemyGlobalAbilityOptions and OnEnemyGlobalAbilityExecuted.
 */
UCLASS(ClassGroup=(Custom))
class USkirmishAbilityLoadoutComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	USkirmishAbilityLoadoutComponent();

	/**
	 * @brief Keeps only the options this AI may use now and adds recon targets.
	 * @param AvailableAbilities Loaded abilities that are off cooldown.
	 * @param InOutOptions Ability and target pairs the strategic AI picks one of.
	 */
	void FilterOptions(const TArray<UGlobalAbility*>& AvailableAbilities,
	                   TArray<TTuple<UGlobalAbility*, FVector>>& InOutOptions) const;

	/** @brief Remembers a sent ability for the gaps between strikes and logs it. */
	void OnAbilityExecuted(const UGlobalAbility& Ability, const FVector& TargetLocation);

	bool GetIsLoadoutDrawn() const { return bM_IsLoadoutDrawn; }
	const TArray<FSkirmishDrawnAbility>& GetDrawnAbilities() const { return M_Drawn; }
	const FSkirmishAbilityLoadoutTuning& GetTuning() const { return M_Tuning; }
	ERTSGameDifficulty GetDifficulty() const { return M_Difficulty; }
	/** @return Game seconds since this AI's match started. */
	double GetMatchSeconds() const;
	/** @return Game time of this AI's last strike; a large negative number before its first. */
	double GetLastStrikeTime() const { return M_LastStrikeTime; }
	int32 GetAbilitiesExecuted() const { return M_Executions.Num(); }
	const TArray<FSkirmishAbilityExecution>& GetExecutions() const { return M_Executions; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// Unset or missing: the code defaults of FSkirmishAbilityLoadoutTuning apply.
	UPROPERTY(EditAnywhere, Category = "Skirmish|Abilities")
	TSoftObjectPtr<USkirmishAbilityLoadoutSettings> Settings;

private:
	/** Why the strategic AI's ability options were taken out, for one look. */
	struct FRejectedOptions
	{
		int32 Offered = 0;
		int32 Locked = 0;
		int32 StrikeGap = 0;
		int32 Repeat = 0;
		int32 Target = 0;
	};

	void LogRejectedOptions(const FRejectedOptions& Rejected, int32 Kept) const;
	bool GetIsRepeatAllowed(int32 SlotIndex, const FSkirmishAbilitySlot& Slot) const;

	void BeginPlay_LoadTuning();
	void BeginPlay_RemoveCandidatesWithoutTemplate();
	/** Retried every second until the difficulty is known; then draws and loads the loadout once. */
	void TryDrawLoadout();
	bool TryGetDifficulty(ERTSGameDifficulty& OutDifficulty) const;
	void LoadDrawnAbilities(ASkirmishEnemyController& Controller);
	void ApplyCooldownMultiplier(UGlobalAbilitiesManager& Manager) const;
	int32 GetDrawSeed() const;

	const FSkirmishDrawnAbility* FindDrawn(EGlobalAbility Ability) const;
	/** @return Whether the drawn ability's slot is unlocked: its minute has come and the AI has its building. */
	bool GetIsUnlocked(const FSkirmishDrawnAbility& Drawn, const UGameUnitManager& UnitManager, int32 Player) const;
	/** @return Whether a strike is held back by this AI's own gap or by another skirmish AI's recent strike. */
	bool GetIsStrikeGapOpen() const;
	void AddReconTargets(const TArray<UGlobalAbility*>& AvailableAbilities,
	                     TArray<TTuple<UGlobalAbility*, FVector>>& InOutOptions) const;
	TArray<FVector> GetKnownHostileStructureLocations() const;
	void GatherStructures(const UGameUnitManager& UnitManager, int32 Player, TArray<FVector>& OutHostile,
	                      TArray<FVector>& OutOwn) const;

	ASkirmishEnemyController* GetController() const;

	FSkirmishAbilityLoadoutTuning M_Tuning;
	TArray<FSkirmishDrawnAbility> M_Drawn;
	ERTSGameDifficulty M_Difficulty = ERTSGameDifficulty::Normal;
	bool bM_IsLoadoutDrawn = false;
	double M_MatchStartTime = 0.0;
	double M_LastStrikeTime = -1.0e9;
	// Match seconds of the next options log line; the filter is const and only logs.
	mutable double M_NextRejectLogTime = 0.0;
	TArray<FSkirmishAbilityExecution> M_Executions;
	// Match seconds each slot's ability was last sent, by slot index.
	TMap<int32, double> M_LastSlotUseTime;
	FTimerHandle M_DrawTimer;
};
