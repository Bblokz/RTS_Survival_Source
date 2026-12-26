// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilityType/EGlobalAbilityType.h"
#include "Subsystems/WorldSubsystem.h"

#include "CoopParisStrike.generated.h"

class UGlobalAbilitiesManager;
class UGlobalAbility;

/** Notices when a strike has finished charging, so the radio can say it. */
struct FCoopParisRecharge
{
	/** @param RemainingSeconds Of the cooldown. @param bIsUsable A strike that is ready while it is away is no news. */
	void See(int32 RemainingSeconds, bool bIsUsable);
	/** @return Whether it finished since the last call. */
	bool Take();

private:
	bool bM_IsCharging = false;
	bool bM_HasFinished = false;
};

namespace CoopParisStrike
{
	/**
	 * @brief The game finds abilities by their type, so the strike must be one that the commander does not have.
	 * @return GA_None when the commander has every candidate.
	 */
	EGlobalAbility Choose(const TArray<EGlobalAbility>& Kit);
}

/**
 * @brief Puts the strike of the Arc de Triomphe on the panel of each player while the commander's abilities load, grey
 * until the crown is held. It cannot wait for the match to run: a guest who comes back must know the same abilities as
 * the host before the host lets them in.
 */
UCLASS()
class UCoopParisStrikeSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** @return The strike of this player; null when it could not be added. */
	UGlobalAbility* FindStrike(const UGlobalAbilitiesManager* Manager) const;

	/** @param bIsUsable Whether the players hold the Arc. */
	void SetIsUsable(UGlobalAbilitiesManager& Manager, bool bIsUsable) const;

private:
	void OnAbilitiesLoaded(UGlobalAbilitiesManager& Manager);

	FDelegateHandle M_LoadedHandle;
	TMap<TWeakObjectPtr<const UGlobalAbilitiesManager>, EGlobalAbility> M_Strikes;
};
