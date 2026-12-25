// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/TechTree/Technologies/Technologies.h"
#include "UObject/Object.h"
#include "PlayerTechManager.generated.h"

class AAircraftMaster;
class ABuildingExpansion;
class ACPPController;
class ANomadicVehicle;
class ASquadController;
class ATankMaster;
class UPlayerResourceManager;
class UResearchTechnologyAbilityComp;
class UTechnologyEffect;
enum class ERTSResourceType : uint8;

/** Fired on every research timer step, before a possible completion: technology, elapsed seconds, total seconds. */
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnTechResearchProgress, ETechnology, float, float);

/** Fired after a timed research has finished and the technology has been handed to OnTechResearched. */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnTechResearchCompleted, ETechnology);

/** One timed research that the tech manager is running. */
struct FTechResearchInProgress
{
	// Total time required for the research, in seconds.
	float M_ResearchTime = 0.0f;

	// Time counted so far, in steps of the research timer interval.
	float M_ElapsedResearchTime = 0.0f;

	// Looping timer on the world timer manager that steps this research.
	FTimerHandle M_ResearchTimerHandle;
};

/**
 * @brief Owned by the player controller to track researched technologies and apply their effects.
 *
 * Gameplay systems query this manager before allowing tech-gated actions or displaying tech requirements.
 */
UCLASS()
class UPlayerTechManager : public UActorComponent
{
	GENERATED_BODY()

public:
	inline bool HasTechResearched(const ETechnology Tech) const { return M_ResearchedTechs.Contains(Tech); }

	/**
	 * @brief Blocks duplicate commands while a researched tech is still loading its effect asset.
	 * @param Tech Technology to check against completed and pending registrations.
	 * @return True when the tech should no longer be offered or queued.
	 */
	bool GetIsTechnologyResearchedOrPending(ETechnology Tech) const;

	TArray<ETechnology> GetMissingRequiredTechnologies(const TArray<ETechnology>& RequiredTechnologies) const;
	bool HasAllRequiredTechnologies(const TArray<ETechnology>& RequiredTechnologies) const;

	/**
	 * @brief Commits a newly researched tech and fans out command-card updates from one authority.
	 * @param Tech Technology accepted from command execution or profile loading.
	 */
	void OnTechResearched(const ETechnology Tech);

	/**
	 * @brief Pays for a technology and starts its research timer in one step, so the player state owns the research
	 * and not the widget that asked for it.
	 * @param Tech Technology to research.
	 * @param ResourceCosts Resources taken from the owning player's resource manager.
	 * @param ResearchTime Seconds until the technology is handed to OnTechResearched.
	 * @return True when the costs were paid and the research timer runs. False (nothing paid) when the technology
	 * is already researched or in research, or the player cannot pay.
	 * @note Requirement checks are done by the caller.
	 */
	bool TryPayAndStartResearch(ETechnology Tech, const TMap<ERTSResourceType, int32>& ResourceCosts,
	                            float ResearchTime);

	/** @return Whether a timed research for this technology is running. */
	bool GetIsResearchInProgress(ETechnology Tech) const;

	/** @return Elapsed / total time of the running research; 0 when the technology is not in research. */
	float GetResearchProgress(ETechnology Tech) const;

	/** @return Seconds left of the running research; 0 when the technology is not in research. */
	float GetRemainingResearchTime(ETechnology Tech) const;

	FOnTechResearchProgress& OnResearchProgress() { return M_OnResearchProgress; }
	FOnTechResearchCompleted& OnResearchCompleted() { return M_OnResearchCompleted; }

	/**
	 * @brief Registers a command-card tech source after it resolves its faction-specific tech chain.
	 * @param ResearchTechnologyAbilityComp Component that must be replayed against existing tech state.
	 */
	void RegisterResearchTechnologyAbilityComp(UResearchTechnologyAbilityComp* ResearchTechnologyAbilityComp);
	static constexpr uint8 PlayerTechOwnerIndex = 1;
	friend struct FRTSOwnerView;

	void CheckTechsToApplyToTank(ATankMaster* Tank) const;
	void CheckTechsToApplyToNomadic(ANomadicVehicle* Nomadic) const;
	void CheckTechsToApplyToSquad(ASquadController* Squad) const;
	void CheckTechsToApplyToBuildingExpansion(ABuildingExpansion* BuildingExpansion) const;
	void CheckTechsToApplyToAircraft(AAircraftMaster* Aircraft) const;

	void InitTechsInManager(ACPPController* Controller);

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TSet<ETechnology> M_ResearchedTechs;

	UPROPERTY()
	TSet<ETechnology> M_TechnologiesWaitingForEffectLoad;

	UPROPERTY()
	TSet<TObjectPtr<UTechnologyEffect>> M_ResearchedTechnologyEffects;

	// Weak registrations let destroyed units disappear without keeping their research components alive.
	UPROPERTY()
	TArray<TWeakObjectPtr<UResearchTechnologyAbilityComp>> M_ResearchTechnologyAbilityComps;

	UPROPERTY()
	TMap<ETechnology, TSoftClassPtr<UTechnologyEffect>> M_TechnologyEffectsMap;

	// Timed researches that are running, by technology.
	TMap<ETechnology, FTechResearchInProgress> M_ResearchesInProgress;

	FOnTechResearchProgress M_OnResearchProgress;
	FOnTechResearchCompleted M_OnResearchCompleted;

	// Interval of the looping research timer; the elapsed time is counted in steps of this size.
	static constexpr float ResearchTimerInterval = 0.1f;

	/** @return The resource manager of the controller that owns this tech manager, null when there is none. */
	UPlayerResourceManager* GetOwnerResourceManager() const;

	/**
	 * @brief Starts the looping research timer for a technology that has been paid for.
	 * @param Tech Technology to research.
	 * @param ResearchTime Seconds until the technology is handed to OnTechResearched.
	 */
	void StartResearchTimer(ETechnology Tech, float ResearchTime);

	/**
	 * @brief Steps one research: counts the interval, reports progress and completes the research when its time is up.
	 * @param Tech Technology whose timer fired.
	 */
	void OnResearchTimerStep(ETechnology Tech);

	/**
	 * @brief Finishes async effect registration before registered command cards are notified.
	 * @param Tech Technology whose soft effect class has completed loading.
	 */
	void OnTechnologyEffectLoaded(ETechnology Tech);

	/**
	 * @brief Broadcasts researched techs so every registered command-card slot prunes itself.
	 * @param Tech Technology that is no longer available to research.
	 */
	void NotifyResearchTechnologyAbilityComps(ETechnology Tech);

	// Purge dead weak registrations before broadcast/replay to avoid stale UObject access.
	void RemoveInvalidResearchTechnologyAbilityComps();

	/**
	 * @brief Replays current manager state into late-spawned research components.
	 * @return Researched and pending techs that should already be absent from command cards.
	 */
	TArray<ETechnology> GetResearchedAndPendingTechnologies() const;

	/**
	 * @brief Stores the loaded effect before units and research components are told the tech exists.
	 * @param Tech Technology represented by the loaded effect object.
	 * @param TechEffect Runtime effect instance owned by this manager.
	 */
	void RegisterAndApplyLoadedTechnology(ETechnology Tech, UTechnologyEffect* TechEffect);
	void ApplyTechnologyToCurrentUnits(UTechnologyEffect* TechEffect) const;
	/** @return The player that this manager researches for. */
	uint8 GetTechOwner() const;
};
