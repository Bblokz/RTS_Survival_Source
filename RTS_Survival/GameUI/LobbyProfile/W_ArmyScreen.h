#pragma once

#include "RTS_Survival/FactionSystem/FactionSelection/CommanderSelection/CommanderSelectionData.h"
#include "RTS_Survival/Game/Net/Lobby/UI/W_CoopScreen.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTSVariantCatalogue.h"
#include "W_ArmyScreen.generated.h"

/**
 * @brief What the co-op lobby and the player profile share: the faction, commander and infantry lists, and the unit
 * pictures. Both change the saved profile, and the lobby service carries that to the seat.
 */
UCLASS(Abstract)
class UW_ArmyScreen : public UW_CoopScreen
{
	GENERATED_BODY()
protected:
	// Once per screen: the options are rebuilt on every change and every hovered row.
	void LoadArmy();

	TArray<FRTSCoopOption> ArmyOptions(ERTSCoopButton Kind) const;

	/**
	 * @brief Save one picked value of the profile, and send it along when a lobby is open.
	 * @param Action Any button; only the settings of the profile are taken.
	 * @param Value The picked option.
	 * @return False when the button is not a profile setting.
	 */
	bool TryChangeProfile(ERTSCoopButton Action, int32 Value);
	void StoreProfile(const struct FRTSLobbyProfile& Profile) const;

	/**
	 * @brief A unit picture sunk in a steel rim.
	 * @param Unit Keyed as the spawner keys it.
	 * @param Variant Which version.
	 * @param Size Drawn size with the rim.
	 * @param bLit False draws it dark, for a version that is not chosen.
	 */
	UWidget* MakePicture(const FTrainingOption& Unit, EUnitVariant Variant, const FVector2D& Size, bool bLit);

	/**
	 * @brief Small pictures of the units a player changed from their standard version.
	 * @param Changed Sorted list; only the first ones are drawn.
	 * @param Seat Ends the name for the tests.
	 */
	UWidget* MakeChangedUnits(const TArray<FUnitVariantSelection>& Changed, uint8 Seat);

	// Heads shown beside the commander names.
	UPROPERTY()
	TMap<ERTSCommander, TObjectPtr<UTexture2D>> M_Faces;

	// Commander texts with the names, icons and descriptions of their abilities.
	UPROPERTY()
	TArray<FCommanderSelectionEntryData> M_Commanders;

	UPROPERTY()
	FRTSVariantCatalogue M_Catalogue;
};

namespace RTSArmy
{
	FLinearColor PaletteColour(uint8 Index);
	FText FactionName(ERTSFaction Faction);
	FText DifficultyName(ERTSGameDifficulty Difficulty);
}
