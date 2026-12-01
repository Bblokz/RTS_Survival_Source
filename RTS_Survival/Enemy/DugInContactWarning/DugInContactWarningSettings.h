// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "RTS_Survival/GameUI/Portrait/RTSPortraitTypes.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"

#include "DugInContactWarningSettings.generated.h"

class USoundBase;

/** One portrait line of the dug-in contact warning; one of the voice lines is picked at random. */
USTRUCT(BlueprintType)
struct FDugInContactWarningLine
{
	GENERATED_BODY()

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Dug-In Contact Warning")
	ERTSPortraitTypes PortraitType = ERTSPortraitTypes::GermanAnnouncer;

	// Sound waves (not cues): only waves get word-timed subtitles under the portrait. Empty skips this line.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Dug-In Contact Warning")
	TArray<TSoftObjectPtr<USoundBase>> VoiceLines;
};

/**
 * @brief Project settings for the one-time warning when the player first fights an enemy dug-in tank destroyer.
 * Read by UDugInContactWarningSubsystem; edit under Project Settings > RTS Dug-In Contact Warning.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "RTS Dug-In Contact Warning"))
class RTS_SURVIVAL_API UDugInContactWarningSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UDugInContactWarningSettings();

	// Enemy tanks of these subtypes report contact while they are dug in.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Units")
	TArray<ETankSubtype> WatchedTankSubtypes;

	// Plays first: the intercepted radio of the dug-in crew.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Lines")
	FDugInContactWarningLine EnemyCrewLine;

	// Queued after the crew line: the advisor names the threat and tells the player to flank.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Lines")
	FDugInContactWarningLine AnnouncerLine;
};
