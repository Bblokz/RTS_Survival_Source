// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/WorldCampaign/PlayerProfile/PlayerCardData/PlayerCardData.h"


struct FCardSaveData;
struct FNomadicBuildingLayoutData;
enum class ERTSCard : uint8;
class USavePlayerProfile;


class RTS_SURVIVAL_API FRTS_Profile
{
	FRTS_Profile();
	~FRTS_Profile();

public:
	/**
     * @brief Loads the player profile from the main save slot or backup if necessary.
     * @return A pointer to the loaded USavePlayerProfile, or the test profile if loading fails.
     */
	static USavePlayerProfile* LoadPlayerProfile();

	/**
     * @brief Builds a pure-data snapshot of the card menu state for persistence by an external save system.
     *
     * This avoids any SaveGame object creation or disk IO. The caller owns where/how the returned data is stored.
     *
     * @param PlayerAvailableCards Cards remaining in the picker/scroll box (inventory).
     * @param SelectedCards        Flattened selection snapshot used by gameplay (units/tech/resources/training options).
     * @param MaxCardsInUnits      Slot capacity for the unit holder.
     * @param MaxCardsInTechResources Slot capacity for the tech/resource holder.
     * @param NomadicBuildingLayouts Per-building training layout state.
     * @param CardsInUnits         Current cards placed in the unit holder.
     * @param CardsInTechResources Current cards placed in the tech/resource holder.
     * @param UnitVariantSelections The variant picked per unit type; empty until the variant UI exists.
     * @return A packed and normalized FPlayerCardSaveData snapshot.
     */
	static FPlayerCardSaveData BuildPlayerCardSaveData(
		TArray<ERTSCard> PlayerAvailableCards,
		TArray<FCardSaveData> SelectedCards,
		int32 MaxCardsInUnits,
		int32 MaxCardsInTechResources,
		TArray<FNomadicBuildingLayoutData> NomadicBuildingLayouts,
		TArray<ERTSCard> CardsInUnits,
		TArray<ERTSCard> CardsInTechResources,
		TArray<FUnitVariantSelection> UnitVariantSelections = TArray<FUnitVariantSelection>());

	/**
    * @brief Validates and cleans up the player profile by removing duplicate cards and ensuring consistency.
    * @param Profile The player profile to validate.
    */
	static void ProfileValidator(USavePlayerProfile* Profile);

	static USavePlayerProfile* GetTestProfile();

	static bool SaveNewPlayerProfile(
		const TArray<ERTSCard>& PlayerAvailableCards,
		const TArray<FCardSaveData>& SelectedCards,
		int32 MaxCardsInUnits,
		int32 MaxCardsInTechResources,
		const TArray<FNomadicBuildingLayoutData>& TNomadicBuildingLayouts,
		const TArray<ERTSCard>& CardsInUnits,
		const TArray<ERTSCard>& CardsInTechResources,
		const TArray<FUnitVariantSelection>& UnitVariantSelections = TArray<FUnitVariantSelection>());

	static void DebugPrintProfile(const USavePlayerProfile* InPlayerProfile, bool bUseErrorFunction = false);

	/**
	 * @brief Replaces only the unit variant choices of the saved profile, keeping its cards and layouts.
	 * @param UnitVariantSelections Every non-Base choice; units missing from it are saved as Base.
	 * @return False when the profile could not be saved.
	 */
	static bool SaveUnitVariantSelections(const TArray<FUnitVariantSelection>& UnitVariantSelections);

	/**
	 * @brief Replaces only the team colour of the saved profile. Without a saved profile nothing is written: the colour
	 * then lasts for this session only, and no test profile gets saved as the player's.
	 * @param TeamColor Alpha 0 keeps the vehicles' camo.
	 * @return False when there is no saved profile or it could not be saved.
	 */
	static bool SavePlayerTeamColor(const FLinearColor& TeamColor);

	/**
	 * @brief Reads the saved team colour without reporting errors when the player has no profile yet.
	 * @param OutTeamColor Untouched when there is no saved profile.
	 * @return True when a saved profile was read.
	 */
	static bool LoadSavedPlayerTeamColor(FLinearColor& OutTeamColor);

private:
	/** Reads real saves only. Callers changing a single setting must never overwrite unreadable saves with defaults. */
	static USavePlayerProfile* LoadStoredProfile();

	/**
 * @brief Attempts to load the player profile from the specified save slot.
 * @param SlotName The name of the save slot.
 * @param UserIndex The user index.
 * @return A pointer to the loaded USavePlayerProfile, or nullptr if loading fails.
 */
	static USavePlayerProfile* LoadProfileFromSlot(const FString& SlotName, int32 UserIndex);

	/**
	 * @brief Attempts to restore the backup save to the main save location.
	 * @param BackupSavePath The path to the backup save file.
	 * @param MainSavePath The path to the main save file.
	 * @return True if the restore operation succeeded, false otherwise.
	 */
	static bool RestoreBackupSave(const FString& BackupSavePath, const FString& MainSavePath);

	/** The name of the backup save slot */
	static FString M_BackupSaveSlotName;

	// Update the CreateBackupSave function signature
	/**
	 * @brief Creates a backup of the player profile by saving it to a backup slot.
	 * @param InPlayerProfile The player profile to save as a backup.
	 * @return True if the backup operation succeeded, false otherwise.
	 */
	static bool CreateBackupSave(USavePlayerProfile* InPlayerProfile);
	/**
	 * @brief Ensures that the backup directory exists, creating it if necessary.
	 * @param BackupDirectory The path to the backup directory.
	 * @return True if the directory exists or was created successfully, false otherwise.
	 */
	static bool EnsureBackupDirectoryExists(const FString& BackupDirectory);

	static FString M_SaveSlotName;
	static int32 M_UserIndex;

	static TStrongObjectPtr<USavePlayerProfile> M_TestPlayerProfile;

	static void InitializeTestProfile();

	// Keeps the last selection per unit and drops unit types that cannot have variants.
	static void ValidateUnitVariantSelections(TArray<FUnitVariantSelection>& InOutSelections);


	static bool SavePlayerProfile(USavePlayerProfile* InPlayerProfile);
};
