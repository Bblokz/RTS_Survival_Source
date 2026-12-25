#pragma once

#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "SkirmishPersonality.h"
#include "SkirmishPersonalitySettings.h"
#include "RTS_Survival/Enemy/EnemyDirector/EnemyDirector.h"
#include "RTS_Survival/FactionSystem/Factions/Factions.h"
#include "Difficulty/SkirmishDifficultyBonusSettings.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "SkirmishEnemyController.generated.h"

class UEnemyBaseTrenchComponent;
class USkirmishPersonalitySettings;
class USkirmishDifficultyBonusComponent;

/** @brief Place one per skirmish AI player to run that side's strategy through the existing enemy controller. */
UCLASS(Blueprintable)
class RTS_SURVIVAL_API ASkirmishEnemyController : public AEnemyController
{
	GENERATED_BODY()
	friend class FCoopEnemyPolicy;
public:
	ASkirmishEnemyController(const FObjectInitializer& ObjectInitializer);

	/** Applies the opening doctrine before the inherited strategic component copies its mission settings. */
	static void ApplySkirmishProfile(FEnemyAIMissionSettings& Settings, const FEnemyLevelTraining& Roster,
		ESkirmishPersonality Personality, ESkirmishBuildFocus BuildFocus, bool bStrikeDivision);

	ESkirmishPersonality GetPersonality() const { return Personality; }
	ESkirmishBuildFocus GetBuildFocus() const { return BuildFocus; }
	bool GetIsStrikeDivision() const { return bStrikeDivision; }
	EEnemyDirector GetEnemyDirector() const { return EnemyDirector; }

	/** Which units a German side trains; call before it begins play. The lobby's own matches keep the Strike Division. */
	void SetGermanFaction(const ERTSFaction Faction) { M_GermanFaction = Faction; }
	ERTSFaction GetGermanFaction() const { return M_GermanFaction; }
	/** @return Most living units that a German side trains. @param UsualLimit What it has when nothing else decides. */
	virtual int32 GetGermanUnitLimit(const int32 UsualLimit) const { return UsualLimit; }

	/** @return The picked personality option's attack style, or null when the personality's own one applies. */
	const FSkirmishAttackStyle* GetAttackStyleOverride() const
	{
		return bM_HasAttackStyleOverride ? &M_AttackStyleOverride : nullptr;
	}

	/** @return The match difficulty's bonus; the no-bonus defaults until the difficulty is known. */
	const FSkirmishDifficultyBonus& GetDifficultyBonus() const;

	/**
	 * @brief Called once by USkirmishDifficultyBonusComponent when the difficulty is known: harvesters per refinery,
	 * training batch size and the extra starting points. Income multipliers are set on the strategic AI by the component.
	 * @param Bonus The difficulty's bonus.
	 */
	virtual void ApplyDifficultyBonus(const FSkirmishDifficultyBonus& Bonus);

	/** @return Whether this side may already attack and scout. False keeps its army at home while it builds up. */
	virtual bool GetMayAttack() const { return true; }

	/**
	 * @brief The units a Soviet skirmish AI starts a lobby match with, next to its base anchor.
	 * - New to RTS: a harvester, a T-34 and one Mosin squad.
	 * - Normal: a harvester, a T-34 and two Mosin squads.
	 * - Hard: a harvester, a T-34, a T-70 and two Mosin squads.
	 * - Brutal and Ironman: as Hard with two harvesters.
	 * @param Difficulty The match difficulty.
	 * @return The base unit options; the spawner swaps in the director's classes (Forge).
	 */
	static TArray<FTrainingOption> GetSovietStartingForce(ERTSGameDifficulty Difficulty);

	/**
	 * @brief Spawns GetSovietStartingForce once, on a line in front of the base facing the enemy starts. Only in a
	 * skirmish launched from the lobby and only for the Soviet side; maps that place controllers directly (tests,
	 * PIE) start as authored. Combat units join the AI's direct-control pool; harvesters wait for the first refinery.
	 * @param Difficulty The match difficulty.
	 */
	void SpawnStartingForce(ERTSGameDifficulty Difficulty);

	// Global abilities go through USkirmishAbilityLoadoutComponent: unlock minutes, target kinds, recon targets.
	virtual void FilterEnemyGlobalAbilityOptions(const TArray<UGlobalAbility*>& AvailableAbilities,
	                                             TArray<TTuple<UGlobalAbility*, FVector>>& InOutOptions) const override;
	virtual void OnEnemyGlobalAbilityExecuted(const UGlobalAbility& Ability, const FVector& TargetLocation) override;

	/** Configures a deferred spawn before the controller registers with the world. */
	void ConfigureSkirmishPlayer(int32 Player, bool bUseStrikeDivision, ESkirmishPersonality NewPersonality,
		ESkirmishBuildFocus NewFocus, EEnemyDirector NewEnemyDirector = EEnemyDirector::DirectorOfShield);

protected:
	UPROPERTY(EditAnywhere, Category="Skirmish")
	bool bStrikeDivision = false;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, Category="Skirmish")
	ESkirmishPersonality Personality = ESkirmishPersonality::Balanced;

	UPROPERTY(EditAnywhere, Category="Skirmish")
	ESkirmishBuildFocus BuildFocus = ESkirmishBuildFocus::Normal;

	// Soviet side only: registered with UEnemyDirectorPlayersSubsystem at BeginPlay, so this player's units spawn as
	// the director's override classes. The Strike Division always registers Shield.
	UPROPERTY(EditAnywhere, Category="Skirmish")
	EEnemyDirector EnemyDirector = EEnemyDirector::DirectorOfShield;

	// The ways each personality can play on top of its fixed core (extra actions, units, attack tempo). At BeginPlay
	// this AI picks one option of its Personality at random by weight. Unset or no options: the code defaults.
	UPROPERTY(EditAnywhere, Category="Skirmish|Personality")
	TSoftObjectPtr<USkirmishPersonalitySettings> PersonalitySettings;

	// -1 = random by weight every match. 0 or more = always that option of the personality (tests, fixed maps).
	UPROPERTY(EditAnywhere, Category="Skirmish|Personality", meta=(ClampMin="-1"))
	int32 PersonalityOptionIndex = -1;

	// Off: the personality's fixed core plus the picked option's extra actions replace whatever tree is set on this
	// controller. On: keep the tree set on this controller (a map's own authored tree); the option's units and attack
	// style still apply. The lobby
	// copies the tree to every AI of the match when this controller is the spawn template.
	UPROPERTY(EditAnywhere, Category="Skirmish|Personality")
	bool bUseAuthoredDecisionTree = false;

private:
	void BeginPlay_RegisterEnemyDirector() const;
	/**
	 * @brief Picks one option of the personality at random (asset, else code defaults) and applies its decision
	 * tree, unit rules and attack style. Runs before Super::BeginPlay hands the tree and settings to the strategic AI.
	 */
	void BeginPlay_ApplyPersonalityOption();
	/** @brief Turns the option's only/never unit lists into the mission's training restriction for this roster. */
	void ApplyPersonalityUnitRules(const FSkirmishPersonalityOption& Option);

	// Set from the picked personality option when it overrides the attack style; read by the scouting component.
	bool bM_HasAttackStyleOverride = false;
	FSkirmishAttackStyle M_AttackStyleOverride;
	/** @brief Skirmish sides pay building points for their trench positions; the German side digs German trenches. */
	void BeginPlay_SetupTrenchPositions(UEnemyBaseTrenchComponent* BaseTrenches);
	void ApplyTrainingPreference();
	FTimerHandle M_TrainingPreferenceTimer;

	// Gives this AI the match difficulty's bonus once the difficulty is known.
	UPROPERTY()
	TObjectPtr<USkirmishDifficultyBonusComponent> M_DifficultyBonusComponent;
	bool GetIsValidDifficultyBonusComponent() const;

	ERTSFaction M_GermanFaction = ERTSFaction::GerStrikeDivision;

	bool bM_HasSpawnedStartingForce = false;
	/**
	 * @brief Spawns the Soviet HQ truck (Rus_HQ_Truck: the Light Forge in Soviet dress, Nomadic_RusHq) just behind the
	 * base anchor and orders it to deploy on the anchor, square to the base grid and facing the enemy starts as near
	 * as the grid allows. USkirmishWallComponent rings the deployed HQ with the keep.
	 * @param Facing The direction to the enemy starts.
	 */
	void SpawnHeadquarters(const FRotator& Facing);
	/** @return Where each unit of the starting force stands: a line across the direction to the enemy starts. */
	TArray<FVector> GetStartingForceLocations(int32 NumUnits, FRotator& OutFacing) const;
	void OnStartingUnitSpawned(const FTrainingOption& Option, AActor* SpawnedActor);
	void ApplyDifficultyBonus_StartingPoints(UEnemyStrategicAIComponent& Strategy, float StartingPointsMultiplier) const;
};



