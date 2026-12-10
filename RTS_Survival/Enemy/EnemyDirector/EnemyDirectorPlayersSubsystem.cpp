// Copyright (C) Bas Blokzijl - All rights reserved.

#include "EnemyDirectorPlayersSubsystem.h"

#include "EnemyDirector.h"
#include "EnemyDirectorUnitOverrideSettings.h"
#include "EnemyDirectorUnitOverridesDataAsset.h"

void UEnemyDirectorPlayersSubsystem::SetPlayerEnemyDirector(const int32 Player, const EEnemyDirector EnemyDirector)
{
	M_PlayerDirectors.Remove(Player);
	if (EnemyDirector == EEnemyDirector::DirectorOfShield)
	{
		return;
	}

	FPlayerEnemyDirector PlayerDirector;
	PlayerDirector.Director = EnemyDirector;
	// A missing asset is reported inside; the player then keeps the Shield classes but still reports its director.
	if (const FEnemyDirectorUnitOverrides* const UnitOverrides =
		UEnemyDirectorUnitOverrideSettings::FindDirectorUnitOverrides(EnemyDirector))
	{
		UnitOverrides->CollectUnitClasses(PlayerDirector.UnitClasses);
	}

	UE_LOG(LogTemp, Display, TEXT("RTS_ENEMY_DIRECTOR player=%d director=%s replacements=%d"), Player,
	       *UEnum::GetValueAsString(EnemyDirector), PlayerDirector.UnitClasses.Num());
	M_PlayerDirectors.Add(Player, MoveTemp(PlayerDirector));
}

EEnemyDirector UEnemyDirectorPlayersSubsystem::GetPlayerEnemyDirector(const int32 Player) const
{
	const FPlayerEnemyDirector* const PlayerDirector = M_PlayerDirectors.Find(Player);
	return PlayerDirector != nullptr ? PlayerDirector->Director : EEnemyDirector::DirectorOfShield;
}

TSoftClassPtr<AActor> UEnemyDirectorPlayersSubsystem::FindPlayerDirectorUnitClass(
	const int32 Player,
	const FTrainingOption& TrainingOption) const
{
	const FPlayerEnemyDirector* const PlayerDirector = M_PlayerDirectors.Find(Player);
	if (PlayerDirector == nullptr)
	{
		return TSoftClassPtr<AActor>();
	}
	return PlayerDirector->UnitClasses.FindRef(TrainingOption);
}
