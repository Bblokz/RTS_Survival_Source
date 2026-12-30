// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "RTS_Survival/Environment/Warsaw/Death/WarsawDeathFireRule.h"
#include "Subsystems/WorldSubsystem.h"
#include "VelbertDeathWarmUp.h"
#include "VelbertDeathSubsystem.generated.h"

class AVelbertDemeterSite;
class UPurpleDeathGrowthSubsystem;
class UVelbertDeathCover;
struct FStreamableHandle;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnVelbertDeathFreed, FVector, Location);

/**
 * @brief The mission talks to the fire baskets of Ger_Velbert here: it asks which places glow, reports every salvo that
 * lands, and ends everything before the inspection column comes. Nothing runs before the first canister is torn.
 */
UCLASS()
class RTS_SURVIVAL_API UVelbertDeathSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	void RegisterSite(AVelbertDemeterSite* Site);
	void NoteGrowthOpened(const AVelbertDemeterSite& Site);

	/** @return The sites of the map, by their number. */
	UFUNCTION(BlueprintPure, Category = "Velbert|Purple Death")
	TArray<AVelbertDemeterSite*> GetSites() const;

	/** @param Number 1 to 3, the hill it belongs to. @return Null when the map has no such site. */
	UFUNCTION(BlueprintPure, Category = "Velbert|Purple Death")
	AVelbertDemeterSite* FindSite(int32 Number) const;

	/** @return The skin of the growth at this site, null when none lies there or the map has no skin of its own. */
	const UVelbertDeathCover* FindCover(int32 Number) const;

	/**
	 * @brief Decides whether the skins may take the place of the growth's own tiles.
	 * @param Growth The growth, with all its sources.
	 * @param Covers The skins that are ready.
	 * @return Whether every growth that hurts lies under one of them.
	 */
	static bool GetIsAllUnder(const UPurpleDeathGrowthSubsystem& Growth, TConstArrayView<UVelbertDeathCover*> Covers);

	/**
	 * @brief Call it once for every howitzer salvo, when its first shell lands; a salvo on a lie does nothing here.
	 * @param Centre Middle of the salvo.
	 * @return The site whose canister burst, or null.
	 */
	UFUNCTION(BlueprintCallable, Category = "Velbert|Purple Death")
	AVelbertDemeterSite* NoteSalvo(const FVector& Centre);

	/** @brief Dries every growth, puts out and locks every basket. @param bInstant For the skip-forward. */
	UFUNCTION(BlueprintCallable, Category = "Velbert|Purple Death")
	void EndAll(bool bInstant);

	// Once per match, when the first growth opens: the moment for the one line of explanation.
	UPROPERTY(BlueprintAssignable, Category = "Velbert|Purple Death")
	FOnVelbertDeathFreed OnDeathFreed;

private:
	UPROPERTY()
	TArray<TWeakObjectPtr<AVelbertDemeterSite>> M_Sites;

	// By the number of the site.
	UPROPERTY()
	TMap<int32, TObjectPtr<UVelbertDeathCover>> M_Covers;

	// Holds the models of the skin, so that the first salvo does not wait for the disk.
	TSharedPtr<FStreamableHandle> M_LooksLoad;

	FVelbertDeathWarmUp M_WarmUp;
	FTimerHandle M_WarmUpTimer;
	FTimerHandle M_CoverTimer;
	FTimerHandle M_FireRuleTimer;
	FWarsawDeathFireRule M_FireRule;
	bool bM_HasOpenedOne = false;

	void LoadLooks(const AVelbertDemeterSite& Site);
	void StartWarmUp();
	void UpdateWarmUp();
	void UpdateFireRule();
	/** @return The skin of this site, made when it is not there yet; null when the map has none. */
	UVelbertDeathCover* FindOrMakeCover(int32 Number);
	void OpenCover(int32 Number);
	void UpdateCovers();
};
