// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"

#include "EnemyDirectorUnitOverrideSettings.generated.h"

class UEnemyDirectorUnitOverridesDataAsset;
enum class EEnemyDirector : uint8;
struct FEnemyDirectorUnitOverrides;

/**
 * @brief Project settings point enemy-director spawning to its centrally configured override Data Asset.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Enemy Director Unit Overrides"))
class RTS_SURVIVAL_API UEnemyDirectorUnitOverrideSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UEnemyDirectorUnitOverrideSettings();

	const UEnemyDirectorUnitOverridesDataAsset* GetUnitOverridesDataAsset() const;

	/**
	 * @brief The one place both the mission swap and the skirmish per-player lookup read a director's rows from.
	 * @param EnemyDirector Shield has no rows by design and returns null without an error.
	 * @return The director's rows, or null (reported) when the settings or the asset are missing.
	 */
	static const FEnemyDirectorUnitOverrides* FindDirectorUnitOverrides(const EEnemyDirector EnemyDirector);

	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category = "Unit Overrides")
	TSoftObjectPtr<UEnemyDirectorUnitOverridesDataAsset> M_UnitOverridesDataAsset;
};
