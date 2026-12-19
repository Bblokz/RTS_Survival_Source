// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/Game/GameSettings/RTSGameSettings.h"
#include "RTS_Survival/Game/GameUpdateComponent/RTSGameSettingsHandler.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AttachedRockets/RocketAbilityTypes.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AttachedRockets/AttachedRocketsData/AttachedRocketsData.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/RTSExperienceLevels.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RTS_Survival/UnitData/VehicleData.h"
#include "RTS_Survival/UnitData/NomadicVehicleData.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/UnitData/SquadData.h"
#include "RTS_Survival/UnitData/BuildingExpansionData.h"
#include "RTS_Survival/UnitData/AircraftData.h"
#include "RTS_Survival/UnitData/DigInData.h"
#include "RTS_Survival/UnitData/StandaloneTurretData.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/ProjectileManagerCallbacks/ProjectileManagerCallBacks.h"

#include "CPPGameState.generated.h"

enum class EDigInType : uint8;
class UGameDecalManager;
class UGameExplosionsManager;
class UMinimapTerrainCaptureComponent;
class ASmallArmsProjectileManager;
class UAudioComponent;
enum class ETankSubtype : uint8;
class UGameUnitManager;
class UGameResourceManager;
class UNiagaraComponent;
class UNiagaraSystem;
class UVeterancyFXSettings;
class UResourceComponent;
class UResourceDropOff;
class URTSGameSettingsHandler;
class URTSGameInstance;
enum class EWeaponName : uint32;
enum class ERTSFaction : uint8;
// Forward Declaration
class ACPPResourceMaster;
class RTS_SURVIVAL_API ATankMaster;
/**
 * @brief Contains all living actors on the map relevant for gameplay logic.
 *
 * Player 0 has neutral / not s
 * Only player 1 and 2 have tanks and infantry units.
 * 0 Are neutral units.
 * Player 3 has all mutated units and other hostiles.
 */

UENUM(Blueprintable)
enum EGameTimeUnit
{
	Seconds,
	Minutes,
	Hours,
	Days
};

// One built expansion lowering the player's field-defense prices (FBxpData::FieldDefenseCostMlt). Weak: an expansion
// that is gone without unregistering simply stops counting.
struct FFieldDefenseCostSource
{
	TWeakObjectPtr<const AActor> Source;
	float CostMlt = 1.f;
};

/**
 * @brief One set of the unit stat tables ACPPGameState keeps per kind, for a player whose stats went their own way.
 * The game state's player and enemy maps are the first two sets; this holds the same nine maps for a further one.
 */
USTRUCT()
struct FGameStateStatTableSet
{
	GENERATED_BODY()

	// Copied from another set at runtime only; never saved, like the game state's own weapon maps.
	UPROPERTY(SkipSerialization)
	TMap<EWeaponName, FWeaponData> WeaponData;

	UPROPERTY()
	TMap<ETankSubtype, FTankData> TankData;

	UPROPERTY()
	TMap<EStandaloneTurretSubtype, FStandaloneTurretData> StandaloneTurretData;

	UPROPERTY()
	TMap<EAircraftSubtype, FAircraftData> AircraftData;

	UPROPERTY()
	TMap<ENomadicSubtype, FNomadicData> NomadicData;

	UPROPERTY()
	TMap<ESquadSubtype, FSquadData> SquadData;

	UPROPERTY()
	TMap<EBuildingExpansionType, FBxpData> BxpData;

	UPROPERTY()
	TMap<EDigInType, FDigInData> DigInData;

	UPROPERTY()
	TMap<ERocketAbility, FAttachedRocketsData> AttachedRocketData;
};

/** @brief Supplies shared unit and weapon balance data and coordinates match-wide gameplay managers. */
UCLASS()
class RTS_SURVIVAL_API ACPPGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	ACPPGameState();

	inline UGameResourceManager* GetGameResourceManager() const { return M_GameResourceManager; };

	inline UGameUnitManager* GetGameUnitManager() const { return M_GameUnitManager; };

	/** @return The game state's minimap terrain capture component, or nullptr after reporting invalid setup. */
	UMinimapTerrainCaptureComponent* GetMinimapTerrainCaptureComponent() const;

	// BP callable so we can call init on it with the explosions mapping.
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	inline UGameExplosionsManager* GetGameExplosionManager() const { return M_GameExplosionsManager; };

	// Bp callable so we can init the decals mapping in bp reference casts.
		UFUNCTION(BlueprintCallable, NotBlueprintable)
	inline UGameDecalManager* GetGameDecalManager() const { return M_GameDecalManager; };

	void RegisterCallbackForSmallArmsProjectileMgr(
		const TFunction<void(const TObjectPtr<ASmallArmsProjectileManager>&)>& Callback, TWeakObjectPtr<UObject> WeakCallbackOwner);

	/**
	 * @brief Updates the provided gamesetting. Non templated as blueprints do not support templates
	 * @param Setting Enum value of the setting to update.
	 * @param bValue The new value of the setting.
	 */
	UFUNCTION(BlueprintCallable, Category="GameSettings")
	void SetGameSetting(ERTSGameSetting Setting, bool bValue = false, float fValue = 0, int iValue = 0);

	/**
	 * 
	 * @tparam SettingType The type of setting to obtain.
	 * @param Setting The enum that identifies the setting.
	 * @return The value of the requested setting.
	 */
	template <typename SettingType>
	SettingType GetGameSetting(const ERTSGameSetting Setting) const;

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="GameTime")
	void StartClock();

	FWeaponData* GetWeaponDataOfPlayer(const int32 PlayerOwningWeapon, const EWeaponName WeaponName);
	const FWeaponData* GetDefaultFallBackWeapon() const;
	/**
	 * @brief Update a weapon with the new weapon data struct.
	 * @param PlayerOwningWeapon For which player we update the weapon.
	 * @param WeaponName Enum identifying the weapon.
	 * @param NewWeaponData The new weapon data to update the weapon with.
	 * @return Whether the upgrade completed, if there is no WeaponData entry for the specified enum the function will return false.
	 */
	bool UpgradeWeaponDataForPlayer(const int32 PlayerOwningWeapon, const EWeaponName WeaponName,
	                                const FWeaponData& NewWeaponData);

	/**
	 * @param PlayerOwningTank Which player owns the tank; specifies in which data hashmap to look.
	 * @param TankSubtype THe subtype of the tank to get the data for.
	 * @return The tank data for the specified player and tank subtype.
	 * @note May return null if map does not contain the type, check always before using.
	 */
	FTankData GetTankDataOfPlayer(const int32 PlayerOwningTank, const ETankSubtype TankSubtype) const;

	/**
	 * @brief Keeps standalone turret balance lookup consistent with the owning player's unit data.
	 * @param PlayerOwningTurret Player index that selects player or enemy data.
	 * @param StandaloneTurretSubtype Subtype whose balance data is requested.
	 * @return Configured data, or an empty struct after reporting a missing subtype.
	 */
	FStandaloneTurretData GetStandaloneTurretDataOfPlayer(
		int32 PlayerOwningTurret,
		EStandaloneTurretSubtype StandaloneTurretSubtype) const;

	/**
	 * @brief Updates tankdata with the new data struct provided.
	 * @param PlayerOwningTank For which player we update the tank.
	 * @param TankSubtype What tank subtype to update.
	 * @param NewTankData The new tank data to update the tank with.
	 * @return Whether the upgrade completed, if there is no TankData entry for the specified enum the function will return false.
	 */
	bool UpgradeTankDataForPlayer(const int32 PlayerOwningTank, const ETankSubtype TankSubtype,
	                              const FTankData& NewTankData);

	/**
	 * @brief Switches armored-vehicle health between the realistic and the arcade balance. Safe to call mid-mission:
	 * vehicles that already began play keep their health percentage.
	 * @param NewVehicleBalance Balance the player picked beside the difficulty.
	 */
	void SetVehicleBalance(const ERTSVehicleBalance NewVehicleBalance);
	ERTSVehicleBalance GetVehicleBalance() const { return M_AppliedVehicleBalance; }

	/** @return Whether this world's match runs the realistic vehicle balance; false without a game state, as Arcade
	 * is the default. */
	static bool GetIsRealisticVehicleBalance(const UObject* WorldContextObject);

	FNomadicData GetNomadicDataOfPlayer(const int32 PlayerOwningNomadic, const ENomadicSubtype NomadicSubtype) const;

	FSquadData GetSquadDataOfPlayer(const int32 PlayerOwningSquad, const ESquadSubtype SquadSubtype) const;

	FDigInData GetDigInDataOfPlayer(const int32 PlayerOwningDigIn, const EDigInType DigInType) const;

	FAttachedRocketsData GetAttachedRocketDataOfPlayer(const int32 PlayerOwningRocket,
		const ERocketAbility RocketType) const;

	/**
	 * @brief Expansion data from the stat tables of the owning player, so every player slot can be asked the same way.
	 * @param PlayerOwningBxp Owner of the expansion; only player 1 gets the field defense discount.
	 * @param BxpType Expansion whose data is requested.
	 * @param BxpRequesting Only named in the error report; may be null.
	 * @return Configured data, or an empty struct after reporting a missing type.
	 */
	FBxpData GetBxpDataOfPlayer(const int32 PlayerOwningBxp, const EBuildingExpansionType BxpType,
	                            ABuildingExpansion* BxpRequesting) const;

	// Field defenses come back at the price the player pays right now (see GetPlayerFieldDefenseCostMlt).
	FBxpData GetPlayerBxpData(const EBuildingExpansionType BxpType, ABuildingExpansion* BxpRequesting) const;

	/**
	 * @brief Lets a built player expansion (the Requisition office) make field defenses cheaper while it stands.
	 * @param Source The expansion granting the discount; registering it again only updates its multiplier.
	 * @param CostMlt The fraction of their price field defenses cost (0..1).
	 */
	void RegisterPlayerFieldDefenseCostMlt(const AActor* Source, const float CostMlt);
	void UnregisterPlayerFieldDefenseCostMlt(const AActor* Source);
	// 1 without a discount; otherwise the lowest registered multiplier (discounts do not stack).
	float GetPlayerFieldDefenseCostMlt(int32 OwningPlayer = 1) const;

	FAircraftData GetAircraftDataOfPlayer(const EAircraftSubtype AircraftSubtype, const uint8 PlayerOwningAircraft) const;
	FBxpData GetEnemyBxpData(const EBuildingExpansionType BxpType, ABuildingExpansion* BxpRequesting) const;

	FTankData GetTankData(const ETankSubtype TankSubtype) const;

	bool UpgradeSquadDataForPlayer(const int32 PlayerOwningSquad, const ESquadSubtype SquadSubtype,
	                               const FSquadData& NewSquadData);

	bool UpgradeNomadicDataForPlayer(const int32 PlayerOwningNomadic, const ENomadicSubtype NomadicSubtype,
	                                 const FNomadicData& NewNomadicData);

	inline const FRTSGameSettings& GetGameSettings() const { return M_RTSGameSettings->GetGameSettings(); }

        TArray<FUnitAbilityEntry> GetNomadicAbilities(const ENomadicSubtype NomadicSubtype) const;
        TArray<FUnitAbilityEntry> GetSquadAbilities(const ESquadSubtype SquadSubtype) const;
        TArray<FUnitAbilityEntry> GetTankAbilities(const ETankSubtype TankSubtype) const;
        TArray<FUnitAbilityEntry> GetBxpAbilities(const EBuildingExpansionType BxpType) const;

	/**
	 * For the given GameTimeUnit, returns the current game time (time survived on map)
	 * @param GameTimeUnit Seconds, Minutes, Hours, Days
	 * @return The current game time in the given GameTimeUnit.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="GameTime")
	int GetGameTime(const EGameTimeUnit GameTimeUnit) const;

	/**
	 * To provide the string format of the global game clock.
	 * @param GameTimeUnit The unit of time to return the game time in.
	 * @return Returns the game time as days, hours, minutes, seconds in xxxx xx:xx:xx format.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="GameTime")
	FString GetGameTimeAsString(const EGameTimeUnit GameTimeUnit) const;

	/**
	 * @brief Plays the promotion effect at the unit: a Niagara component from the engine's pool per promoted unit,
	 * so units promoted together each show theirs, and the one cached sound. For player one only.
	 * @param VeterancyWorldLocation The location where the effect should be played.
	 * @param bIsPlayerOneOwnedUnit Whether the promoted unit is owned by player one.
	 */
	void PlayVeterancyFX(const FVector& VeterancyWorldLocation, const bool bIsPlayerOneOwnedUnit);

	// blueprint class derived from ASmallArmsProjectileManager to spawn to handle projectiles.
	UPROPERTY(EditDefaultsOnly, Category="Projectile")
	TSubclassOf<ASmallArmsProjectileManager> ProjectileManagerClass;

protected:
	virtual void Tick(float DeltaSeconds) override;

	virtual void BeginPlay() override;
	virtual void OnRep_ReplicatedHasBegunPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void PostInitializeComponents() override;
	void PostInitializeComponents_SetupNomadicTrainingOptionsByFaction();
	// Runs before level actors begin play, so placed vehicles read the chosen balance.
	void PostInitializeComponents_ApplyVehicleBalance();

	// Call at begin play; will ini the MPC time material collection to save world time.
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void SetupMPCTime(UMaterialParameterCollection* MPC_Time);

	
private:
	// Picks the stat table set of a player and gives a player its own set; defined in the .cpp so it adds no
	// exported functions to this class.
	friend struct FCPPGameStateStatTableAccess;
	friend struct FRTSMatchStatTables;

	// For when regular weapon data is not found.
	FWeaponData DefaultWeapon;

	// Which set of stat tables each owner reads, indexed by player number. Set 0 = the M_TPlayer... maps, set 1 = the
	// M_TEnemy... maps, sets 2 and 3 = M_ExtraStatTableSets. Player 1 owns set 0; players 2-4 and the neutral owner
	// start on set 1. Owners outside this array (unset 222) always read set 1.
	uint8 M_StatTableSetOfSlot[RTSPlayers::PlayerArraySize] = {1, 0, 1, 1, 1};

	// Empty until one of players 2-4 gets stats that differ from the set it shares (see M_StatTableSetOfSlot). Runtime
	// data only: never saved.
	UPROPERTY(SkipSerialization)
	FGameStateStatTableSet M_ExtraStatTableSets[2];

	// Contains the arrays of resource components on the map and the resource
	// drop off components of the player.
	UPROPERTY()
	TObjectPtr<UGameResourceManager> M_GameResourceManager;

	// Keeps track of all the playable units of both the player and the enemies.
	UPROPERTY()
	TObjectPtr<UGameUnitManager> M_GameUnitManager;

	// Pools explosions for the game.
	UPROPERTY()
	TObjectPtr<UGameExplosionsManager> M_GameExplosionsManager;

	UPROPERTY()
	TObjectPtr<UGameDecalManager> M_GameDecalManager;

	UPROPERTY(VisibleAnywhere, Category = "MiniMap")
	TObjectPtr<UMinimapTerrainCaptureComponent> M_MinimapTerrainCaptureComponent;

	bool GetIsValidMinimapTerrainCaptureComponent() const;

	// Sets the reference on the ExplosionManagerSubsystem.
	void InitExplMgrOnSubsystem();
	void InitDecalMgrOnSubSystem();
	void SetupNomadicTrainingOptionsForFaction();
	void SetupBreakThroughTrainingOptions();
	void SetupStrikeDivisionTrainingOptions();
	// Expansion options drawn on the German nomadic building meshes, for every German faction
	// (the base lists are set in InitAllGameNomadicData).
	void AddGerBuildingBxpOptions();

	int M_GameTimeDays;
	int M_GameTimeHours;
	int M_GameTimeMinutes;
	float M_GameTimeSeconds;

	bool bM_IsClockRunning;

	// Fills the WeaponDataHasMap of M_TWeaponDataHashMap with the data for each weapon name.
	void InitAllGameWeaponData();
	void InitAllGameSmallArmsWeapons();
	void InitAllGameRailGunData();
	/** @brief Widens howitzer splash and adds the infantry splash bonus; runs once after every weapon initializer. */
	void ApplyArtilleryAoeBonus();

	void InitAllGameLaserWeapons();
	void InitAllGameFlameWeapons();
	void InitAllGameBombWeapons();
	void InitAllGameMortarRocketWeapons();
	void InitAllGameLightWeapons();
	void InitAllGameMediumWeapons();
	void InitAllGameHeavyWeapons();

	// Filled by the constructor only. SkipSerialization keeps a Blueprint game state from saving a copy of the map
	// that would override changed C++ weapon data on load (Transient does not skip a class default object).
	UPROPERTY(SkipSerialization)
	TMap<EWeaponName, FWeaponData> M_TPlayerWeaponDataHashMap;

	UPROPERTY(SkipSerialization)
	TMap<EWeaponName, FWeaponData> M_TEnemyWeaponDataHashMap;

	UPROPERTY()
	TMap<ETankSubtype, FTankData> M_TPlayerTankDataHashMap;

	UPROPERTY()
	TMap<ETankSubtype, FTankData> M_TEnemyTankDataHashMap;

	// The tank data maps are built for Realistic; this tracks which balance their vehicle health currently holds.
	ERTSVehicleBalance M_AppliedVehicleBalance = ERTSVehicleBalance::Realistic;

	void ScaleTankDataHealthToVehicleBalance(TMap<ETankSubtype, FTankData>& TankDataMap,
	                                         const ERTSVehicleBalance NewVehicleBalance) const;
	void ApplyTankDataHealthToLiveVehicles() const;

	UPROPERTY()
	TMap<EStandaloneTurretSubtype, FStandaloneTurretData> M_TPlayerStandaloneTurretDataHashMap;

	UPROPERTY()
	TMap<EStandaloneTurretSubtype, FStandaloneTurretData> M_TEnemyStandaloneTurretDataHashMap;

	UPROPERTY()
	TMap<EAircraftSubtype, FAircraftData> M_TPlayerAircraftDataHashMap;

	UPROPERTY()
	TMap<EAircraftSubtype, FAircraftData> M_TEnemyAircraftDataHashMap;

	UPROPERTY()
	TMap<ENomadicSubtype, FNomadicData> M_TPlayerNomadicDataHashMap;

	UPROPERTY()
	TMap<ENomadicSubtype, FNomadicData> M_TEnemyNomadicDataHashMap;

	// NEW: Pair helper for easy section assignment when initializing BXP options.
static FORCEINLINE TPair<EBuildingExpansionType, EBxpOptionSection> AsTech(const EBuildingExpansionType Type)
{
	return TPair<EBuildingExpansionType, EBxpOptionSection>(Type, EBxpOptionSection::BOS_Tech);
}

static FORCEINLINE TPair<EBuildingExpansionType, EBxpOptionSection> AsEconomic(const EBuildingExpansionType Type)
{
	return TPair<EBuildingExpansionType, EBxpOptionSection>(Type, EBxpOptionSection::BOS_Economic);
}

static FORCEINLINE TPair<EBuildingExpansionType, EBxpOptionSection> AsDefense(const EBuildingExpansionType Type)
{
	return TPair<EBuildingExpansionType, EBxpOptionSection>(Type, EBxpOptionSection::BOS_Defense);
}

/**
 * @brief Builds FBxpOptionData array with explicit section per option.
 * @param TypedOptions Array of (Type, Section) pairs (see AsTech/AsEconomic/AsDefense helpers).
 */
TArray<FBxpOptionData> InitBxpOptions(
	const TArray<TPair<EBuildingExpansionType, EBxpOptionSection>>& TypedOptions) const;
FBxpOptionData InitBxpOptionEntry(const EBuildingExpansionType Type,
                                  const EBxpOptionSection Section) const;


	UPROPERTY()
	TMap<EDigInType, FDigInData> M_TPlayerDigInDataHashMap;
	
	UPROPERTY()
	TMap<EDigInType, FDigInData> M_TEnemyDigInDataHashMap;

	UPROPERTY()
	TMap<ERocketAbility, FAttachedRocketsData> M_TPlayerAttachedRocketDataHashMap;

	UPROPERTY()
	TMap<ERocketAbility, FAttachedRocketsData> M_EnemyAttachedRocketDataHashMap;
	
	void InitAllGameDigInData();

	void InitAllGameRocketData();
	// Fills the TankDataHashMap of M_TPlayerTankDataHashMap with the data for each tank subtype.
	void InitAllGameTankData();
	void InitAllGameStandaloneTurretData();
	void InitAllGameArmoredCarData();
	void InitAllGameLightTankData();
	void InitAllGameMediumTankData();
	void InitAllGameHeavyTankData();
	void InitAllGameTrainData();
	void InitAllGameAircraftData();

	// ---- Experience Data ----
	TArray<FExperienceLevel> GetLightTankExpLevels() const;
	TArray<FExperienceLevel> GetLightTankDestroyerExpLevels() const;
	// 30% on top of tank destroyer of this tank class.
	TArray<FExperienceLevel> GetLightArtillerySpecialVehicleExpLevels() const;
	TArray<FExperienceLevel> GetArmoredCarExpLevels() const;
	TArray<FExperienceLevel> GetLightMediumTankExpLevels() const;
	TArray<FExperienceLevel> GetMediumTankExpLevels() const;
	// 30% on top of tank destroyer of this tank class.
	TArray<FExperienceLevel> GetMediumArtillerySpecialVehicleExpLevels() const;
	TArray<FExperienceLevel> GetCommandTankExpLevels() const;
	TArray<FExperienceLevel> GetMediumTankDestroyerExpLevels() const;
	TArray<FExperienceLevel> GetHeavyTankExpLevels() const;
	TArray<FExperienceLevel> GetT2HeavyTankExpLevels() const;
	TArray<FExperienceLevel> GetHeavyTankDestroyerExpLevels() const;
	// 30% on top of tank destroyer of this tank class.
	TArray<FExperienceLevel> GetHeavyArtillerySpecialVehicleExpLevels() const;
	TArray<FExperienceLevel> GetSuperHeavyTankExpLevels() const;
	TArray<FExperienceLevel> GetSuperHeavyTankDestroyerExpLevels() const;
	TArray<FExperienceLevel> GetSuperHeavyArtillerySpecialVehicleExpLevels() const;
	TArray<FExperienceLevel> GetNomadicTruckExpLevels() const;

	TArray<FExperienceLevel> GetTier1InfantryExpLevels() const;
	// todo update when exp is properly implemented.
	TArray<FExperienceLevel> GetTier2InfantryExpLevels() const;
	// todo update when exp is properly implemented.
	TArray<FExperienceLevel> GetEliteInfantryExpLevels() const;

	TArray<FExperienceLevel> GetFighterExpLevels() const;
	// ---- End Experience Data ----
	
	UPROPERTY()
	TMap<EBuildingExpansionType, FBxpData> M_TPlayerBxpDataHashMap;

	UPROPERTY()
	TMap<EBuildingExpansionType, FBxpData> M_TEnemyBxpDataHashMap;

	// The player's built expansions that make field defenses cheaper; GetBxpDataOfPlayer applies the lowest multiplier
	// for player 1.
	TArray<FFieldDefenseCostSource> M_PlayerFieldDefenseCostSources;

	void RemoveStaleFieldDefenseCostSources();
	static void ApplyFieldDefenseCostMlt(FBxpData& InOutBxpData, const float CostMlt);

	void InitAllGameBxpData();

	// FIlls the NomadicDataHashMap of M_TPlayerNomadicDataHashMap with the data for each nomadic subtype.
	void InitAllGameNomadicData();

	UPROPERTY()
	TMap<ESquadSubtype, FSquadData> M_TPlayerSquadDataHashMap;

	UPROPERTY()
	TMap<ESquadSubtype, FSquadData> M_TEnemySquadDataHashMap;

	void InitAllGameSquadData();
	void InitAllGameSovietAssaultSquadData(const FSquadData& MosinSquadData);
	void InitAllGameAntiTankGunTWSquadData();
	void InitAllGameMortarTWSquadData();
	void InitAllGameFlakTWSquadData();
	void InitAllGameArtilleryTWSquadData();
	void InitAllGameMachineGunTWSquadData();

	// Handels all game updates and settings.
	UPROPERTY()
	URTSGameSettingsHandler* M_RTSGameSettings;

	void NotifyPlayerGameSettingsLoaded();

	UPROPERTY()
	FProjectileManagerCallBacks M_ProjectileManagerCallbacks;
	
	void InitializeSmallArmsProjectileManager();
	void InitializeWeaponVFXSettings();
	void BeginPlay_InitVeterancyFXCache();
	void BeginPlay_InitVeterancySound(const UVeterancyFXSettings& VeterancyFXSettings);
	void StopVeterancySound();
	void PlayVeterancySound(const FVector& VeterancyWorldLocation, const float ActiveDuration);
	void PlayPooledVeterancyNiagara(const FVector& VeterancyWorldLocation, const float ActiveDuration);
	void ReleaseVeterancyNiagaraComponent(UNiagaraComponent* VeterancyNiagaraComponent);
	bool GetIsValidVeterancyNiagaraSystem() const;
	bool GetIsValidVeterancyAudioComponent() const;

	// Loaded at begin play and kept, so a promotion never waits on a load.
	UPROPERTY()
	TObjectPtr<UNiagaraSystem> M_VeterancyNiagaraSystem;

	// The promotion effects playing now. They belong to the engine's Niagara pool and not to this actor: a game
	// state is a hidden actor, and a component owned by a hidden actor is never drawn.
	UPROPERTY()
	TArray<TObjectPtr<UNiagaraComponent>> M_ActiveVeterancyNiagaraComponents;

	UPROPERTY()
	TObjectPtr<UAudioComponent> M_VeterancyAudioComponent;

	FTimerHandle M_VeterancySoundStopTimerHandle;

	 TWeakObjectPtr<UMaterialParameterCollectionInstance> M_MPC_Time_Instance;

};

template <typename SettingType>
SettingType ACPPGameState::GetGameSetting(const ERTSGameSetting Setting) const
{
	return M_RTSGameSettings->GetGameSetting<SettingType>(Setting);
}
