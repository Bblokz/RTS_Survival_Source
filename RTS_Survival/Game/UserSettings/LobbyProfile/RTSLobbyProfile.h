#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "RTS_Survival/CardSystem/ERTSCard/ERTSCard.h"
#include "RTS_Survival/FactionSystem/Factions/Factions.h"
#include "RTS_Survival/GlobalAbilitySystem/RTSCommanders/RTSCommander.h"
#include "RTS_Survival/Units/Variants/UnitVariantTypes.h"
#include "RTSLobbyProfile.generated.h"

/** @brief What this player brings into every new skirmish and co-op lobby. */
USTRUCT()
struct FRTSLobbyProfile
{
	GENERATED_BODY()

	UPROPERTY()
	ERTSFaction Faction = ERTSFaction::GerBreakthroughDoctrine;

	UPROPERTY()
	ERTSCommander Commander = ERTSCommander::BalancedCommander;

	// Index into FactionTeamColorPickerLayout::GetTeamColorOptions; zero keeps the camo.
	UPROPERTY()
	uint8 Palette = 0;

	UPROPERTY()
	ERTSCard Support = ERTSCard::Card_Train_Scavengers;

	// One entry per changed unit of any faction, keyed as the spawner keys it; a missing unit is the standard one.
	UPROPERTY()
	TArray<FUnitVariantSelection> Variants;

	EUnitVariant Variant(const FTrainingOption& Unit) const;
	void Choose(const FTrainingOption& Unit, EUnitVariant Variant);
};

/** @brief File form of the profile; kept apart from PlayerProfile.sav, which the campaign and survival also read. */
UCLASS()
class URTSLobbyProfileSave final : public USaveGame
{
	GENERATED_BODY()
public:
	// Raise it when a field changes its meaning, and convert older files in RTSLobbyProfile.cpp.
	static constexpr int32 CurrentVersion = 1;

	// Zero when the file does not say, so it is never mistaken for the current one.
	UPROPERTY()
	int32 Version = 0;

	UPROPERTY()
	FRTSLobbyProfile Profile;
};

namespace RTSLobbyProfile
{
	// The stored profile with everything this version of the game does not know set back to the standard.
	const FRTSLobbyProfile& Get();

	// Writes the file and its backup at once, so a crash or a closed game loses nothing.
	void Save(const FRTSLobbyProfile& Profile);

	// False in unattended network tests, which must not depend on what the player of this PC chose.
	bool IsStored();

	// Units of a faction that have more than one version, in the order of its training buildings.
	TArray<FTrainingOption> Units(ERTSFaction Faction);

	// The changed units of one faction, sorted, for the match setup both PCs compare byte by byte.
	TArray<FUnitVariantSelection> Variants(const FRTSLobbyProfile& Profile, ERTSFaction Faction);

	FLinearColor Colour(const FRTSLobbyProfile& Profile);

	// Camo when the colour is not one of the picker's.
	uint8 PaletteOf(const FLinearColor& Colour);
}
