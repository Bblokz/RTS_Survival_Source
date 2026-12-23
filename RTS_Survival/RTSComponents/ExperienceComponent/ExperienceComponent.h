// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/RTSExperienceLevels.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"

#include "ExperienceComponent.generated.h"

enum class EAllUnitType : uint8;
enum class ESquadSubtype : uint8;
enum class ETankSubtype : uint8;
class ACPPGameState;
struct FTrainingOption;
class IExperienceInterface;
class UBehaviourComp;
class UBehaviour;

/** @brief Tracks promotions and supplies subtype-specific ranks to health bars and the selection UI. */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class RTS_SURVIVAL_API URTSExperienceComp : public UActorComponent
{
	GENERATED_BODY()

public:
	bool NetCopy_ApplyLevel(int32 Level);
	/** @brief Client: the fanfare and sparkle of a promotion, for a unit that shows its rank by itself. */
	void NetCopy_PlayPromotion() const { TryPlayVeterancyFX(); }
	URTSExperienceComp();

	void ReceiveExperience(const float Amount);

	/**
	 * @brief Raises the unit to at least this veterancy level at once, e.g. a skirmish AI's starting rank on high
	 * difficulty. Does nothing when the unit is already there or the level does not exist.
	 * @param LevelIndex Index into the experience levels (0 = first promotion).
	 */
	void GrantLevelsUpTo(const int32 LevelIndex);

	inline float GetExperienceWorth() const { return M_ExperienceWorth; };

	// -1 until the first promotion; index into the experience levels (and into LevelUpBehaviourPerLevel).
	int32 GetCurrentLevel() const { return M_UnitExperience.M_CurrentLevel; }
	int32 GetLevelCount() const { return M_UnitExperience.Levels.Num(); }
	int32 GetCumulativeExperienceNeededForLevel(const int32 LevelIndex) const
	{
		return M_UnitExperience.Levels.IsValidIndex(LevelIndex)
			       ? M_UnitExperience.Levels[LevelIndex].CumulativeExperienceNeeded
			       : INDEX_NONE;
	}
	EVeterancyIconSet GetVeterancyIconSet() const;

	/**
	 * @brief Allows copies without experience initialization to show the same ranks as the host.
	 * @param UnitType Determines which subtype enum to read.
	 * @param SubtypeValue Serialized subtype of the unit, independent of its controlling player.
	 * @return Row of DT_VeterancyIcons for this unit.
	 */
	static EVeterancyIconSet ResolveVeterancyIconSet(EAllUnitType UnitType, uint8 SubtypeValue);

	void InitExperienceComponent(const TScriptInterface<IExperienceInterface>& Owner,
	                             const FTrainingOption& UnitTypeAndSubtype, const int8 OwningPlayer);

	/**
	 * @brief Weapon pits and bunkers have no unit data in the game state: their expansion passes its levels and worth
	 * (FBxpVeterancy) and gets the project-wide default defense level-up behaviours.
	 * @param Owner The building expansion.
	 * @param Levels The cumulative experience levels of the expansion's veterancy class.
	 * @param ExperienceWorth What the unit that destroys the expansion receives.
	 * @param OwningPlayer The expansion's player.
	 */
	void InitBuildingExpansionExperience(const TScriptInterface<IExperienceInterface>& Owner,
	                                     const TArray<FExperienceLevel>& Levels, const int32 ExperienceWorth,
	                                     const int8 OwningPlayer);

	// Returns a lambda callback that safely calls ReceiveExperience.
	TFunction<void(float)> GetExperienceCallback();

	// Registers this component with a UI manager so that it can update the experience bar.
	void SetExperienceBarSelected(const bool bSetSelected, TObjectPtr<class UActionUIManager> ActionUIManager);

	//  Calculates and pushes the updated experience info to the UI.
	void UpdateExperienceUI() const;

	// Optional per-level behaviour classes that are applied when this unit reaches the corresponding level index.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Experience|LevelUp")
	TArray<TSubclassOf<UBehaviour>> LevelUpBehaviourPerLevel;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Experience|LevelUp")
	FVector M_VeterancyFXLocationOffset = FVector(0.f, 0.f, 120.f);

	// Overwrite what the unit is worth in xp.
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void SetExperienceWorth(const int32 NewExperienceWorth) { M_ExperienceWorth = NewExperienceWorth; };

private:
	friend struct FRTSExperienceLook;
	bool bM_HasNetLevel = false;
	// Rejoin reads back the received byte even when the local level table is unavailable.
	TOptional<uint8> M_NetExperience;
	uint8 PackExperience() const;
	void NetCopy_LoadDisplayLevels();
	void NetCopy_UpdateExperienceUI(bool bNewSelection = false) const;
	UPROPERTY()
	FUnitExperience M_UnitExperience;

	UPROPERTY(Transient)
	TScriptInterface<IExperienceInterface> M_Owner;

	// Pointer to the action UI manager (if registered).
	UPROPERTY()
	TObjectPtr<UActionUIManager> M_ActionUIManager;

	UPROPERTY()
	TWeakObjectPtr<UBehaviourComp> M_BehaviourComponent;

	int32 M_ExperienceWorth = 0;
	// If ever needed to update the experience settings from the game state.
	int8 M_OwningPlayer = 0;

	bool GetIsValidOwner() const;
	bool GetIsValidActionUIManager() const;
	bool GetIsValidOwnerActor() const;
	bool GetIsValidBehaviourComponent() const;
	bool GetIsPlayerOneOwnedUnit() const;
	void TryPlayVeterancyFX() const;
	void OnLevelUpOwner();
	void OnLevelUp_ApplyBehaviour();
	bool TryCacheBehaviourComponent();
	TSubclassOf<UBehaviour> GetLevelUpBehaviourClassForCurrentLevel() const;
	AActor* GetOwnerActor() const;

	float GetPercentageProgressToNextLevel(int32& OutExpNeededNextLevel, int32 InCumulativeExp) const;
	float GetPercentageProgressAtMaxLevel(int32& OutExpNeededNextLevel, int32 InCumulativeExp) const;

	void SetupExperienceLevels(const FTrainingOption& UnitTypeAndSubtype, const uint8 OwningPlayer);
	// Squads without their own LevelUpBehaviourPerLevel use the project-wide list in the Veterancy FX settings.
	void SetupDefaultSquadLevelUpBehaviours();
	// Fills LevelUpBehaviourPerLevel from a settings list unless the owner's Blueprint chose its own.
	void SetupDefaultLevelUpBehaviours(const TArray<TSoftClassPtr<UBehaviour>>& DefaultBehaviours);

	void SetupTankExp(const ACPPGameState* GameState, ETankSubtype TankSubType, const uint8 OwningPlayer);
	void SetupSquadExp(const ACPPGameState* GameState, ESquadSubtype SquadSubType, const uint8 OwningPlayer);
	void SetupAircraftExp(const ACPPGameState* GameState, EAircraftSubtype AircraftTypeSubtype, const uint8 OwningPlayer);
	void OnUnitTypeError(const FString& TypeAsString) const;

	void Debug_Experience(const FString& Message) const;
};
