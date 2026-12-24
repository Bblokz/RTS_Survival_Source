// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "TeamChevronSettings.generated.h"

class UTeamChevronData;

/** @brief Names the data asset with the chevron placement per mesh; set once in the project settings. */
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Team Chevron"))
class RTS_SURVIVAL_API UTeamChevronSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UTeamChevronSettings()
	{
		CategoryName = TEXT("Game");
		SectionName = TEXT("Team Chevron");
	}

	UPROPERTY(EditAnywhere, Config, Category="Team Chevron")
	TSoftObjectPtr<UTeamChevronData> M_TeamChevronData;
};
