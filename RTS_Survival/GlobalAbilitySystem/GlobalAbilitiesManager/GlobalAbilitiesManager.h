// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GlobalAbility_SpawnSettings.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilityType/EGlobalAbilityType.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilityType/EGlobalAbilityTier.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilityType/MissionPlayerGlobalAbilitySettings.h"
#include "RTS_Survival/GlobalAbilitySystem/Tests/AllGlobalAbilities/AllGlobalAbilitiesUnlock.h"
#include "GlobalAbilitiesManager.generated.h"

USTRUCT(BlueprintType)
struct FEnemyGlobalAbilityAISettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float ThinkStepInterval = 8.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float TimeTillAllowHeavyCarpetBombing = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float TimeTillAllowBarrages = 0.0f;
};

USTRUCT(BlueprintType)
struct FEnemyGlobalAbilityLoadoutEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	EGlobalAbility AbilityType = EGlobalAbility::GA_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bStartOnCooldown = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 CooldownTimeOverride = 0;
};


// One built expansion making a manager's abilities recharge faster (FBxpData::GlobalAbilityCooldownMlt). Weak: an
// expansion that is gone without unregistering simply stops counting.
struct FGlobalAbilityCooldownSource
{
	TWeakObjectPtr<const AActor> Source;
	float CooldownMlt = 1.f;
};

class UW_GA_Description;
class UGlobalAbility;
enum class ERTSResourceType : uint8;

/**
 * A player executed an ability by clicking its target: a point (LineStart == LineEnd) or a strip. Broadcast after the
 * ability was paid for, before it executes; mission-scripted and enemy executions never broadcast.
 */
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnPlayerGlobalAbilityAimed, UGlobalAbility* /*Ability*/,
                                       const FVector& /*LineStart*/, const FVector& /*LineEnd*/);
/** A human player's commander kit was loaded; a match can add its own abilities now (AddMatchAbility). */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnPlayerGlobalAbilitiesLoaded, UGlobalAbilitiesManager& /*Manager*/);
class UW_GA_Item;
class UGameUnitManager;
struct FTrainingOption;
class UPlayerResourceManager;
class UPlayerTechManager;
class UGlobalAbility;
class UW_GlobalAbilityPanel;

/**
 * @brief Owns a controller's loaded global abilities and maintains their shared runtime state.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UGlobalAbilitiesManager : public UActorComponent
{
	GENERATED_BODY()

public:
	// Sets default values for this component's properties
	UGlobalAbilitiesManager();
	
	void InitGlobalAbilitiesManager(const int32 OwningPlayer,
	                                const TArray<EGlobalAbility>& GlobalAbilities,
	                                UW_GlobalAbilityPanel* W_GlobalAbilityPanel, TObjectPtr<UPlayerResourceManager> PlayerResourceMgr, TObjectPtr<
		                                UGameUnitManager> GameUnitMgr, TObjectPtr<UPlayerTechManager> PlayerTechMgr, const FVector& PlayerStartLocation, float
	                                AircraftHeight);
	
	void SetupSpawnSettings(const FVector& PlayerStart, float AircraftHeightStart);

	/**
	 * @brief Ability preview only (commander selection, UAbilityPreviewDirector): a player manager without panel,
	 * resources or requirements, whose aircraft come in around an explicit area instead of the fog manager's map
	 * (the hangar map has none). Mission managers never call this.
	 * @param PreviewCentre Ground location the previewed abilities target.
	 * @param AircraftApproachDirection Horizontal direction from the centre towards the edge the aircraft come from.
	 * @param PreviewExtent Distance from the centre to that edge, along which the aircraft spawn.
	 * @param AircraftHeight World Z the aircraft spawn and leave at.
	 * @param SpawnLineHalfLength How far to either side of the edge centre aircraft spawn; small keeps every run on the
	 * approach line, so the preview can place targets under it (missions use half the map extent).
	 */
	void SetupForAbilityPreview(const FVector& PreviewCentre, const FVector& AircraftApproachDirection,
	                            const float PreviewExtent, const float AircraftHeight, const float SpawnLineHalfLength);

	bool GetIsAbilityPreviewManager() const { return bM_IsAbilityPreviewManager; }

	/**
	 * @brief Missions hand the player an extra ability at a scripted moment. When the mission hid the commander's kit
	 * (collapsed panel), the panel comes back showing only the granted abilities; an ability with charges leaves the
	 * panel once they are used up.
	 * @param Grant Which ability, its charges, cooldown, cost and strafing overrides.
	 * @return The granted ability, or null when this is no player manager or the ability is not in the data asset.
	 */
	UGlobalAbility* GrantMissionGlobalAbility(const FMissionGrantedGlobalAbility& Grant);

	/**
	 * @brief Adds an ability that a networked match lends to a human player. Unlike a mission grant it also works for
	 * the seat of a guest, which has no panel on the host. Add it on every PC while the kit loads: a guest that comes
	 * back is refused when the host knows an ability that its own PC does not have.
	 * @param Grant Which ability, its charges, cooldown and cost; requirements and tier of the ability do not count.
	 * @param bNeedsSight Whether it may only be aimed at places that the player's team sees.
	 * @return The ability; null for an enemy manager, or when the player has this ability already.
	 */
	UGlobalAbility* AddMatchAbility(const FMissionGrantedGlobalAbility& Grant, bool bNeedsSight);

	/**
	 * @brief Takes an ability of AddMatchAbility away for a while. It stays on the panel, grey, and recharges as usual.
	 * @param Ability Type of the ability.
	 * @param bIsSuspended False gives it back.
	 * @param Reason What the tooltip says while it is away.
	 */
	void SetMatchAbilitySuspended(EGlobalAbility Ability, bool bIsSuspended, const FText& Reason);

	/** @return False for a place out of sight when the ability was added with bNeedsSight. Host only. */
	bool GetIsTargetInSight(const UGlobalAbility& Ability, const FVector& Target) const;

	/** Raised for every human player's manager in every world of this process. */
	static FOnPlayerGlobalAbilitiesLoaded& OnPlayerAbilitiesLoaded();

	// The side panel is shown (missions can hide it until they grant an ability).
	bool GetIsAbilityPanelVisible() const;
	int32 GetLoadedAbilityCount() const { return M_GlobalAbilities.Num(); }

	// Called when the game starts
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	
	bool IsPlayerAbilityManager() const;
	bool IsEnemyAbilityManager() const;
	/**
	 * @brief The mission decides which tiers of the commander's kit the player may use and whether they cost
	 * resources. Call before InitGlobalAbilitiesManager: abilities above the tier are not loaded, so the panel never
	 * shows them. Enemy managers ignore these settings.
	 * @param MissionSettings The mission manager's player global ability settings.
	 */
	void SetPlayerMissionSettings(const FMissionPlayerGlobalAbilitySettings& MissionSettings);
	bool GetAreResourceCostsDisabled() const;
	bool QueryRequirementForAbility(const UGlobalAbility* Ability) const;
	bool QueryTierAllowedForAbility(const UGlobalAbility* Ability) const;
	bool QueryUnitRequirementForAbility(const UGlobalAbility* Ability) const;
	bool QueryPlayerUnitRequirementForAbility(const FTrainingOption& RequiredUnit) const;
	bool QueryEnemyUnitRequirementForAbility(const FTrainingOption& RequiredUnit) const;
	bool QueryTechnologyRequirementForAbility(const UGlobalAbility* Ability) const;
	bool QueryCostsForAbility(const UGlobalAbility* Ability) const;
	bool QueryCooldownForAbility(const UGlobalAbility* Ability) const;
	void TickGlobalAbilityCooldowns();
	void ApplyCooldownOverride(UGlobalAbility* Ability, const FEnemyGlobalAbilityLoadoutEntry& LoadoutEntry);
	UGlobalAbility* FindLoadedAbilityByType(EGlobalAbility AbilityType) const;
	TArray<UGlobalAbility*> GetAvailableEnemyGlobalAbilities() const;
	bool TryExecuteAbilityAtLocation(UGlobalAbility* Ability, const FVector& TargetLocation);
	
	void OnHoveredAbilityButton(UGlobalAbility* HoveredAbility, const bool bIsHover);
	void OnClickedAbilityButton(UGlobalAbility* ClickedAbility);
	void OnAbilityFinishedExecuting(UGlobalAbility* Ability);

	// Missions listen to where the player aims (Berlin: a recon flight or air strike over the Reichstag raises the
	// alarm). Only player clicks broadcast.
	FOnPlayerGlobalAbilityAimed OnPlayerAbilityAimed;
	bool TryPayForAbility(UGlobalAbility* Ability) const;
	bool GetHasActiveAbility() const;
	FVector GetAircraftBombingSpawnLocation(const UObject* Requester, const FVector& TargetLocation) const;
	FVector GetAircraftBombingRetreatLocation(const UObject* Requester, const FVector& TargetLocation) const;

	/**
	 * @brief A straight flight has to start on its own line, so it cannot use the random edge spawn of the other
	 * aircraft: walks back along the line to the map edge.
	 * @param LineStart Ground location where the run starts.
	 * @param FlightDirection Horizontal direction of the run.
	 * @param MaxApproachDistance Longest approach; keeps a run from taking too long on large maps.
	 * @return Spawn location on the line at the aircraft height.
	 */
	FVector GetStraightFlightSpawnLocation(const FVector& LineStart, const FVector& FlightDirection,
	                                       float MaxApproachDistance) const;

	/**
	 * @brief Lets a built expansion (the Cipher room) make these abilities recharge faster while it stands. Each
	 * ability's CoolDownTime becomes the effective cooldown (button fill, tooltip) and running cooldowns are rescaled.
	 * @param Source The expansion granting the bonus; registering it again only updates its multiplier.
	 * @param CooldownMlt The fraction of their cooldown the abilities take to recharge (0..1).
	 */
	void RegisterCooldownMlt(const AActor* Source, const float CooldownMlt);
	void UnregisterCooldownMlt(const AActor* Source);
	// 1 without a bonus; otherwise the lowest registered multiplier (bonuses do not stack).
	float GetCooldownMlt() const;

#if RTS_WITH_ALL_GLOBAL_ABILITIES
	// RTS_SurvivalShippingGlobalAbilityTests only: the player has every ability, more than the panel's 8 slots, so
	// the panel shows one page of them at a time. Wraps around; refreshes the shown items' availability.
	void ShowAbilityPanelPage(int32 PageIndex);
	int32 GetAbilityPanelPage() const;
	int32 GetAbilityPanelPageCount() const;
#endif

	// The abilities this manager loaded; the skirmish AI's loadout scales their cooldowns once they are in.
	const TArray<TObjectPtr<UGlobalAbility>>& GetLoadedAbilities() const { return M_GlobalAbilities; }

private:
	friend struct FRTSOwnerView;
	friend class FGlobalAirRosterTest;
	// Built expansions that make the abilities recharge faster; the lowest multiplier counts.
	TArray<FGlobalAbilityCooldownSource> M_CooldownSources;

	// The multiplier the cooldowns were last scaled with, so a change rescales them exactly once.
	float M_AppliedCooldownMlt = 1.f;

	// Each loaded ability's cooldown without any bonus; CoolDownTime itself holds the effective (scaled) cooldown.
	UPROPERTY()
	TMap<TObjectPtr<UGlobalAbility>, int32> M_BaseCooldownTimes;

	void OnCooldownMltChanged();
	void ApplyCooldownMltToAbility(UGlobalAbility* Ability, const float CooldownMlt);

	FGlobalAbility_SpawnSettings M_SpawnSetings;

	// Set by SetupForAbilityPreview: abilities of this manager skip player controller feedback silently.
	bool bM_IsAbilityPreviewManager = false;

	// Preview managers only: half length of the aircraft spawn line (missions use half the map extent).
	float M_PreviewSpawnLineHalfLength = 0.f;

	// Abilities above the tier cap are never loaded for the player: they are hidden from the panel, not greyed out.
	UPROPERTY()
	FMissionPlayerGlobalAbilitySettings M_PlayerMissionSettings;
	// Player manager only: the template's tier is above the mission's cap, so the ability is not loaded.
	bool GetIsAbilityTierHiddenForPlayer(const UGlobalAbility* AbilityTemplate) const;
	UPROPERTY()
	int32 M_OwningPlayer;
	
	UPROPERTY()
	TWeakObjectPtr<UW_GlobalAbilityPanel> M_GlobalAbilityPanel;
	[[nodiscard]] bool EnsureIsValidGlobalAbilityPanel()const;
	
	UPROPERTY()
	TWeakObjectPtr<UW_GA_Description> M_GA_Description;
	[[nodiscard]] bool EnsureIsValidGlobalAbilityDescription()const;

	// The ability whose description is open; the requirement timer refreshes it so costs turn from red to normal
	// while the player keeps hovering.
	UPROPERTY()
	TWeakObjectPtr<UGlobalAbility> M_HoveredAbility;
	void ShowHoverDescription(UGlobalAbility* Ability);
	void HideHoverDescription();
	void RefreshHoveredAbilityDescription();
	bool GetIsAbilityItemHovered(const UGlobalAbility* Ability) const;
	// Player manager only: the cost resources the player cannot pay right now. Empty when costs are not charged.
	TSet<ERTSResourceType> GetMissingResourcesForAbility(const UGlobalAbility* Ability) const;
	
	UPROPERTY()
	TWeakObjectPtr<UPlayerTechManager> M_PlayerTechManager;
	[[nodiscard]] bool EnsureIsValidPlayerTechManager()const;
	
	UPROPERTY()
	TWeakObjectPtr<UPlayerResourceManager> M_PlayerResourceManager;
	[[nodiscard]] bool EnsureIsValidPlayerResourceManager()const;
	
	UPROPERTY()
	TWeakObjectPtr<UGameUnitManager> M_GameUnitManager;
	[[nodiscard]] bool EnsureIsValidGameUnitManager()const;
	
	void LoadGlobalAbilities(TArray<EGlobalAbility> AbilityEnums);
	void OnLoadedAbilities(TArray<TObjectPtr<UGlobalAbility>> AbilitiesLoadedCopyUObjects);
	
	void InitAbilityPanel(TArray<TObjectPtr<UGlobalAbility>> LoadedAbilities);

	void CheckRequirements();
	void StartPlayerRequirementTimer();
	void ClearPlayerRequirementTimer();
	void StartCooldownTimer();
	void ClearCooldownTimer();
	void ReleaseLoadedAbilities();
	void UpdateAbilityAvailability(UGlobalAbility* Ability);
	void UpdateAbilityItemAvailability(const UGlobalAbility* Ability, const bool bIsEnabled, const bool bUseGreyTint) const;
	FText GetHoverDescriptionForAbility(const UGlobalAbility* Ability) const;
	FString GetUnitRequirementDisplayName(const FTrainingOption& UnitId) const;
	// Returns true if the player has this unit.
	bool CheckDoesPlayerHaveUnit(const FTrainingOption& UnitId)const;
	bool CheckDoesEnemyHaveUnit(const FTrainingOption& UnitId) const;
	// The AI player whose units satisfy the "enemy" unit requirements: the owner of an AI manager, the first AI
	// player for any other owner.
	uint8 GetEnemyUnitRequirementPlayer() const;
	bool CheckDoesPlayerHaveSquad(const FTrainingOption& UnitId) const;
	bool CheckDoesPlayerHaveTank(const FTrainingOption& UnitId) const;
	bool CheckDoesPlayerHaveNomadic(const FTrainingOption& UnitId) const;
	bool CheckDoesPlayerHaveBuildingExpansion(const FTrainingOption& UnitId) const;
	bool CheckDoesPlayerHaveAircraft(const FTrainingOption& UnitId) const;
	bool CheckDoesEnemyHaveSquad(const FTrainingOption& UnitId) const;
	bool CheckDoesEnemyHaveTank(const FTrainingOption& UnitId) const;
	bool CheckDoesEnemyHaveNomadic(const FTrainingOption& UnitId) const;
	bool CheckDoesEnemyHaveBuildingExpansion(const FTrainingOption& UnitId) const;
	bool CheckDoesEnemyHaveAircraft(const FTrainingOption& UnitId) const;
	
	UPROPERTY()
	TArray<TObjectPtr<UGlobalAbility>> M_GlobalAbilities;

	// Mission grants whose charges ran out: off the panel, but kept alive while their last strike may still fly.
	UPROPERTY()
	TArray<TObjectPtr<UGlobalAbility>> M_SpentMissionAbilities;

	// The mission hid the kit before its first grant, so the panel shows the mission's grants only.
	bool bM_PanelShowsOnlyMissionGrants = false;

	// Abilities of AddMatchAbility that are away at the moment, with the reason for the tooltip.
	TMap<EGlobalAbility, FText> M_SuspendedMatchAbilities;
	// Abilities of AddMatchAbility that need sight of their target.
	TSet<EGlobalAbility> M_SightedMatchAbilities;

	// The seat of a guest has no panel, and only the timer of the panel recharges the abilities of a human player.
	void StartCooldownTimerWithoutPanel();

	UGlobalAbility* CreateMissionGrantedAbilityCopy(const FMissionGrantedGlobalAbility& Grant);
	void ApplyMissionGrantOverrides(UGlobalAbility* Ability, const FMissionGrantedGlobalAbility& Grant);
	void AddMissionGrantToPanel(UGlobalAbility* Ability);
	// Takes one charge after a use; a spent ability leaves the panel (which collapses again when it was its last).
	void ConsumeMissionCharge(UGlobalAbility* Ability);
	void RefreshPanelAfterMissionGrantChange();
	// "Charges left: N" under the tooltip text of an ability with charges; the text unchanged otherwise.
	FText AppendChargesToDescription(const UGlobalAbility* Ability, const FText& Description) const;

	FTimerHandle M_CheckRequirementsTimerHandle;
	FTimerHandle M_CooldownTimerHandle;

	// Half length of the line aircraft spawn and retreat along: half the map extent, or the preview's own value.
	float GetAircraftSpawnLineHalfLength() const;

	bool TryGenerateLocationOnAircraftEdgeLine(const FVector& AircraftEdgeCenterLocation,
													const FVector& FowManagerPosition, const FVector& PlayerStart,
													float SpawnLineHalfLength, float AircraftHeightStart,
													FVector& OutSpawnLocation) const;
	
};
