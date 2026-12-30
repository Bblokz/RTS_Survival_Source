// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.
#include "CPPGameState.h"
#include "RTS_Survival/GameUI/Coop/RTSOwnerView.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Players/RTSMatchStatTables.h"
#include "AI/NavigationSystemBase.h"
#include "EngineUtils.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
// used in distance calculation
#include "GameResourceManager/GameResourceManager.h"
#include "GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptionLibrary/TrainingOptionLibrary.h"
#include "RTS_Survival/Game/GameState/GameExplosionManager/ExplosionManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/UnitData/BuildingExpansionData.h"
#include "RTS_Survival/UnitData/NomadicVehicleData.h"
#include "RTS_Survival/UnitData/SquadData.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
// To setup experience levels for units.
#include "BxpDataHelpers/BxpConstructionRulesHelpers.h"
#include "BxpDataHelpers/BxpDataHelpers.h"
#include "GameDecalManager/GameDecalManager.h"
#include "GameExplosionManager/ExplosionManager.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Components/AudioComponent.h"
#include "RTS_Survival/FactionSystem/Factions/Factions.h"
#include "RTS_Survival/Game/GameSettings/VeterancyFXSettings.h"
#include "RTS_Survival/GameUI/MiniMap/MinimapTerrainCaptureComponent.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Game/Net/Start/RTSStartGate.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AttachedRockets/AttachedRocketsData/AttachedRocketsData.h"
#include "RTS_Survival/Weapons/WeaponData/VariantBatchThree/VariantBatchThreeWeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/ShieldRail/ShieldRailWeaponData.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnitData.h"
#include "RTS_Survival/Buildings/PurpleDeath/PDBaseData.h"
#include "RTS_Survival/Weapons/WeaponData/VariantBatchFour/VariantBatchFourWeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/FieldKits/FieldKitWeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/GermanFactionVariants/GermanFactionVariantWeaponData.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInType/DigInType.h"
#include "RTS_Survival/UnitData/AircraftData.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RTS_Survival/Utils/RTS_Statics/SubSystems/DecalManagerSubsystem/DecalManagerSubsystem.h"
#include "RTS_Survival/Utils/RTS_Statics/SubSystems/ExplosionManagerSubsystem/ExplosionManagerSubsystem.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/SmallArmsProjectileManager.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "UnitDataHelpers/UnitDataHelpers.h"
namespace
{
	constexpr float TankTurnRateMultiplier = 1.33f;
	constexpr float TankTurretTurnRateMultiplier = 1.1f;
	// Harvesters shuttle short legs between fields and drop-offs and pivot at both ends (owner QA 2026-12-04: was 40).
	constexpr float HarvesterBaseTurnRate = 60.f;
	// Nomadic trucks turn like harvesters (owner QA 2026-12-09: was a flat 40 deg/s without the tank multiplier).
	constexpr float NomadicTruckBaseTurnRate = 60.f;
}


/*--------------------------------- BUILDINGS ---------------------------------*/
ACPPGameState::ACPPGameState()
	: M_GameTimeDays(0),
	  M_GameTimeHours(0),
	  M_GameTimeMinutes(0),
	  M_GameTimeSeconds(0),
	  bM_IsClockRunning(false)
{
	// Init default fallback weapon.
	DefaultWeapon.BaseDamage = 7 * DeveloperSettings::GameBalance::Weapons::DamagePerMM;
	DefaultWeapon.DamageFlux = 10;
	DefaultWeapon.Range = 7000 * DeveloperSettings::GameBalance::Ranges::DirectFireRangeMlt;
	DefaultWeapon.ArmorPen = 12;
	DefaultWeapon.MagCapacity = 80;
	DefaultWeapon.ReloadSpeed = 7;
	DefaultWeapon.BaseCooldown = 1.5;
	DefaultWeapon.CooldownFlux = 10;
	DefaultWeapon.Accuracy = 80;
	DefaultWeapon.ShrapnelRange = 0;
	DefaultWeapon.ShrapnelDamage = 0;
	DefaultWeapon.ShrapnelParticles = 0;
	DefaultWeapon.ShrapnelPen = 0;

	InitAllGameWeaponData();
	InitAllGameTankData();
	InitAllGameStandaloneTurretData();
	InitAllGameAircraftData();
	InitAllGameNomadicData();
	InitAllGameSquadData();
	InitAllGameBxpData();
	InitAllGameDigInData();
	InitAllGameRocketData();
	M_RTSGameSettings = CreateDefaultSubobject<URTSGameSettingsHandler>(TEXT("GameUpdateComponent"));
	M_GameResourceManager = CreateDefaultSubobject<UGameResourceManager>(TEXT("GameResourceManager"));
	M_GameUnitManager = CreateDefaultSubobject<UGameUnitManager>(TEXT("GameUnitManager"));
	M_GameExplosionsManager = CreateDefaultSubobject<UGameExplosionsManager>(TEXT("GameExplosionsManager"));
	M_GameDecalManager = CreateDefaultSubobject<UGameDecalManager>(TEXT("GameDecalManager"));
	M_MinimapTerrainCaptureComponent = CreateDefaultSubobject<UMinimapTerrainCaptureComponent>(
		TEXT("MinimapTerrainCaptureComponent"));
}

UMinimapTerrainCaptureComponent* ACPPGameState::GetMinimapTerrainCaptureComponent() const
{
	if (not GetIsValidMinimapTerrainCaptureComponent())
	{
		return nullptr;
	}

	return M_MinimapTerrainCaptureComponent;
}

bool ACPPGameState::GetIsValidMinimapTerrainCaptureComponent() const
{
	if (IsValid(M_MinimapTerrainCaptureComponent))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_MinimapTerrainCaptureComponent",
		"GetIsValidMinimapTerrainCaptureComponent",
		this);
	return false;
}

void ACPPGameState::RegisterCallbackForSmallArmsProjectileMgr(
	const TFunction<void(const TObjectPtr<ASmallArmsProjectileManager>&)>& Callback,
	const TWeakObjectPtr<UObject> WeakCallbackOwner)
{
	M_ProjectileManagerCallbacks.CallbackOnProjectileMgrReady(Callback, WeakCallbackOwner);
}

void ACPPGameState::SetGameSetting(
	ERTSGameSetting Setting,
	bool bValue,
	float fValue,
	int iValue)
{
}


void ACPPGameState::StartClock()
{
	M_GameTimeSeconds = 0;
	M_GameTimeMinutes = 0;
	M_GameTimeHours = 0;
	M_GameTimeDays = 0;
	bM_IsClockRunning = true;
}

namespace StatTableSets
{
	// Set 0 = the M_TPlayer... maps, set 1 = the M_TEnemy... maps, from FirstExtraSet on = M_ExtraStatTableSets.
	constexpr uint8 PlayerSet = 0;
	constexpr uint8 SharedSet = 1;
	constexpr uint8 FirstExtraSet = 2;
	constexpr uint8 ExtraSetCount = 2;

	static_assert(RTSPlayers::HumanPlayer == 1 && RTSPlayers::PlayerArraySize == 5,
	              "The initial values of ACPPGameState::M_StatTableSetOfSlot are written out for players 0-4.");
	// The last AI player still on the shared set keeps it, so one extra set fewer than AI players is enough.
	static_assert(RTSPlayers::MaxPlayers - RTSPlayers::FirstAIPlayer == ExtraSetCount,
	              "ACPPGameState::M_ExtraStatTableSets needs one set per AI player but one.");

	/** @return The word the stat table error reports use for this owner. */
	const TCHAR* GetOwnerLabel(const int32 Player)
	{
		return Player == RTSPlayers::HumanPlayer ? TEXT("player") : TEXT("enemy");
	}
}

/**
 * @brief Picks the stat table map a player reads, per kind of table, and gives a player its own set before a write.
 * A friend of ACPPGameState that lives in this file only; the Get...Map functions take a const or a mutable game
 * state and return the map with the same constness.
 */
struct FCPPGameStateStatTableAccess
{
	static_assert(sizeof(ACPPGameState::M_ExtraStatTableSets) / sizeof(FGameStateStatTableSet)
	              == StatTableSets::ExtraSetCount, "StatTableSets::ExtraSetCount must match M_ExtraStatTableSets.");

	static uint8 GetSetOfPlayer(const ACPPGameState& GameState, const int32 Player)
	{
		// Neutral, unset and any other owner outside 1..MaxPlayers reads the shared set, whatever the players did.
		return FRTSPlayers::IsValidPlayer(Player) ? GameState.M_StatTableSetOfSlot[Player] : StatTableSets::SharedSet;
	}

	template <typename GameStateType>
	static auto& GetWeaponDataMap(GameStateType& GameState, const int32 Player)
	{
		return PickMap(GameState, Player, GameState.M_TPlayerWeaponDataHashMap, GameState.M_TEnemyWeaponDataHashMap,
		               &FGameStateStatTableSet::WeaponData);
	}

	template <typename GameStateType>
	static auto& GetTankDataMap(GameStateType& GameState, const int32 Player)
	{
		return PickMap(GameState, Player, GameState.M_TPlayerTankDataHashMap, GameState.M_TEnemyTankDataHashMap,
		               &FGameStateStatTableSet::TankData);
	}

	template <typename GameStateType>
	static auto& GetStandaloneTurretDataMap(GameStateType& GameState, const int32 Player)
	{
		return PickMap(GameState, Player, GameState.M_TPlayerStandaloneTurretDataHashMap,
		               GameState.M_TEnemyStandaloneTurretDataHashMap, &FGameStateStatTableSet::StandaloneTurretData);
	}

	template <typename GameStateType>
	static auto& GetAircraftDataMap(GameStateType& GameState, const int32 Player)
	{
		return PickMap(GameState, Player, GameState.M_TPlayerAircraftDataHashMap,
		               GameState.M_TEnemyAircraftDataHashMap, &FGameStateStatTableSet::AircraftData);
	}

	template <typename GameStateType>
	static auto& GetNomadicDataMap(GameStateType& GameState, const int32 Player)
	{
		return PickMap(GameState, Player, GameState.M_TPlayerNomadicDataHashMap, GameState.M_TEnemyNomadicDataHashMap,
		               &FGameStateStatTableSet::NomadicData);
	}

	template <typename GameStateType>
	static auto& GetSquadDataMap(GameStateType& GameState, const int32 Player)
	{
		return PickMap(GameState, Player, GameState.M_TPlayerSquadDataHashMap, GameState.M_TEnemySquadDataHashMap,
		               &FGameStateStatTableSet::SquadData);
	}

	template <typename GameStateType>
	static auto& GetBxpDataMap(GameStateType& GameState, const int32 Player)
	{
		return PickMap(GameState, Player, GameState.M_TPlayerBxpDataHashMap, GameState.M_TEnemyBxpDataHashMap,
		               &FGameStateStatTableSet::BxpData);
	}

	template <typename GameStateType>
	static auto& GetDigInDataMap(GameStateType& GameState, const int32 Player)
	{
		return PickMap(GameState, Player, GameState.M_TPlayerDigInDataHashMap, GameState.M_TEnemyDigInDataHashMap,
		               &FGameStateStatTableSet::DigInData);
	}

	template <typename GameStateType>
	static auto& GetAttachedRocketDataMap(GameStateType& GameState, const int32 Player)
	{
		return PickMap(GameState, Player, GameState.M_TPlayerAttachedRocketDataHashMap,
		               GameState.M_EnemyAttachedRocketDataHashMap, &FGameStateStatTableSet::AttachedRocketData);
	}

	static bool GetIsExtraSetInUse(const ACPPGameState& GameState, const uint8 SetIndex)
	{
		for (int32 Slot = RTSPlayers::FirstAIPlayer; Slot <= RTSPlayers::MaxPlayers; ++Slot)
		{
			if (GameState.M_StatTableSetOfSlot[Slot] == SetIndex)
			{
				return true;
			}
		}
		return false;
	}

	/**
	 * @brief Makes sure a write to the stat tables of this player changes nobody else's stats: a player that still
	 * shares its set with another player gets a copy of all nine maps in a free extra set.
	 * @param GameState Game state whose tables are about to be written.
	 * @param Slot Owner about to be written. Player 1 owns its set from the start; owners outside 1..MaxPlayers
	 * never get a set of their own and keep writing the shared set.
	 * @return False only when no extra set is left, which the number of players rules out.
	 */
	static bool EnsureOwnStatTables(ACPPGameState& GameState, const int32 Slot)
	{
		if (not FRTSPlayers::IsValidAIPlayer(Slot) || not GetIsSetSharedWithOtherPlayer(GameState, Slot))
		{
			return true;
		}
		const uint8 FreeSet = FindFreeExtraSet(GameState);
		if (FreeSet == StatTableSets::SharedSet)
		{
			RTSFunctionLibrary::ReportError(
				"No free stat table set left to give player " + FString::FromInt(Slot) + " its own stats."
				"\n At function FCPPGameStateStatTableAccess::EnsureOwnStatTables");
			return false;
		}
		// Read through the selectors before the slot is repointed: they still give the set the player shares.
		FGameStateStatTableSet& OwnSet = GameState.M_ExtraStatTableSets[FreeSet - StatTableSets::FirstExtraSet];
		OwnSet.WeaponData = GetWeaponDataMap(GameState, Slot);
		OwnSet.TankData = GetTankDataMap(GameState, Slot);
		OwnSet.StandaloneTurretData = GetStandaloneTurretDataMap(GameState, Slot);
		OwnSet.AircraftData = GetAircraftDataMap(GameState, Slot);
		OwnSet.NomadicData = GetNomadicDataMap(GameState, Slot);
		OwnSet.SquadData = GetSquadDataMap(GameState, Slot);
		OwnSet.BxpData = GetBxpDataMap(GameState, Slot);
		OwnSet.DigInData = GetDigInDataMap(GameState, Slot);
		OwnSet.AttachedRocketData = GetAttachedRocketDataMap(GameState, Slot);
		GameState.M_StatTableSetOfSlot[Slot] = FreeSet;
		return true;
	}

private:
	template <typename GameStateType, typename MapType, typename ExtraMapType>
	static MapType& PickMap(GameStateType& GameState, const int32 Player, MapType& PlayerMap, MapType& SharedMap,
	                        ExtraMapType FGameStateStatTableSet::* const ExtraMap)
	{
		const uint8 SetIndex = GetSetOfPlayer(GameState, Player);
		if (SetIndex == StatTableSets::PlayerSet)
		{
			return PlayerMap;
		}
		if (SetIndex == StatTableSets::SharedSet)
		{
			return SharedMap;
		}
		return GameState.M_ExtraStatTableSets[SetIndex - StatTableSets::FirstExtraSet].*ExtraMap;
	}

	// Only the players that can get a set of their own count: the neutral owner reads the shared set for good, so
	// the last AI player left on it writes it without a copy.
	static bool GetIsSetSharedWithOtherPlayer(const ACPPGameState& GameState, const int32 Slot)
	{
		for (int32 OtherSlot = RTSPlayers::FirstAIPlayer; OtherSlot <= RTSPlayers::MaxPlayers; ++OtherSlot)
		{
			if (OtherSlot != Slot && GameState.M_StatTableSetOfSlot[OtherSlot] == GameState.M_StatTableSetOfSlot[Slot])
			{
				return true;
			}
		}
		return false;
	}

	/** @return Index of an extra set no player reads, or StatTableSets::SharedSet when all are taken. */
	static uint8 FindFreeExtraSet(const ACPPGameState& GameState)
	{
		for (uint8 ExtraIndex = 0; ExtraIndex < StatTableSets::ExtraSetCount; ++ExtraIndex)
		{
			const uint8 SetIndex = static_cast<uint8>(StatTableSets::FirstExtraSet + ExtraIndex);
			if (not GetIsExtraSetInUse(GameState, SetIndex))
			{
				return SetIndex;
			}
		}
		return StatTableSets::SharedSet;
	}
};

FWeaponData* ACPPGameState::GetWeaponDataOfPlayer(const int32 PlayerOwningWeapon,
                                                  const EWeaponName WeaponName)
{
	return FCPPGameStateStatTableAccess::GetWeaponDataMap(*this, PlayerOwningWeapon).Find(WeaponName);
}

const FWeaponData* ACPPGameState::GetDefaultFallBackWeapon() const
{
	return &DefaultWeapon;
}

bool ACPPGameState::UpgradeWeaponDataForPlayer(const int32 PlayerOwningWeapon, const EWeaponName WeaponName,
                                               const FWeaponData& NewWeaponData)
{
	if (not FCPPGameStateStatTableAccess::GetWeaponDataMap(*this, PlayerOwningWeapon).Contains(WeaponName))
	{
		return false;
	}
	// Players 2-4 share one set of tables until one of them is written: the write must not reach the others.
	if (not FCPPGameStateStatTableAccess::EnsureOwnStatTables(*this, PlayerOwningWeapon))
	{
		return false;
	}
	// Assigned in place: weapons may hold a pointer to their entry (see GetWeaponDataOfPlayer).
	FWeaponData* const StoredData =
		FCPPGameStateStatTableAccess::GetWeaponDataMap(*this, PlayerOwningWeapon).Find(WeaponName);
	if (StoredData == nullptr)
	{
		return false;
	}
	*StoredData = NewWeaponData;
	return true;
}

FTankData ACPPGameState::GetTankDataOfPlayer(const int32 PlayerOwningTank,
                                             const ETankSubtype TankSubtype) const
{
	if (const FTankData* const StoredData =
		FCPPGameStateStatTableAccess::GetTankDataMap(*this, PlayerOwningTank).Find(TankSubtype))
	{
		return *StoredData;
	}
	FString TankName = Global_GetTankSubtypeEnumAsString(TankSubtype);
	RTSFunctionLibrary::ReportError(FString::Printf(
		TEXT("Could not find tank data for %s tank: %s"), StatTableSets::GetOwnerLabel(PlayerOwningTank), *TankName));
	return FTankData();
}

FStandaloneTurretData ACPPGameState::GetStandaloneTurretDataOfPlayer(
	const int32 PlayerOwningTurret,
	const EStandaloneTurretSubtype StandaloneTurretSubtype) const
{
	const TMap<EStandaloneTurretSubtype, FStandaloneTurretData>& TurretDataMap =
		FCPPGameStateStatTableAccess::GetStandaloneTurretDataMap(*this, PlayerOwningTurret);
	if (const FStandaloneTurretData* StandaloneTurretData = TurretDataMap.Find(StandaloneTurretSubtype))
	{
		return *StandaloneTurretData;
	}

	RTSFunctionLibrary::ReportError(
		"Could not find standalone turret data for subtype: "
		+ UEnum::GetValueAsString(StandaloneTurretSubtype));
	return FStandaloneTurretData();
}

bool ACPPGameState::UpgradeTankDataForPlayer(const int32 PlayerOwningTank, const ETankSubtype TankSubtype,
                                             const FTankData& NewTankData)
{
	if (not FCPPGameStateStatTableAccess::GetTankDataMap(*this, PlayerOwningTank).Contains(TankSubtype))
	{
		return false;
	}
	// Players 2-4 share one set of tables until one of them is written: the write must not reach the others.
	if (not FCPPGameStateStatTableAccess::EnsureOwnStatTables(*this, PlayerOwningTank))
	{
		return false;
	}
	FTankData* const StoredData =
		FCPPGameStateStatTableAccess::GetTankDataMap(*this, PlayerOwningTank).Find(TankSubtype);
	if (StoredData == nullptr)
	{
		return false;
	}
	*StoredData = NewTankData;
	return true;
}

FNomadicData ACPPGameState::GetNomadicDataOfPlayer(const int32 PlayerOwningNomadic,
                                                   const ENomadicSubtype NomadicSubtype) const
{
	if (const FNomadicData* const StoredData =
		FCPPGameStateStatTableAccess::GetNomadicDataMap(*this, PlayerOwningNomadic).Find(NomadicSubtype))
	{
		return *StoredData;
	}
	FString NomadicName = Global_GetNomadicSubtypeEnumAsString(NomadicSubtype);
	RTSFunctionLibrary::ReportError(FString::Printf(
		TEXT("Could not find nomadic data for %s nomadic: %s"), StatTableSets::GetOwnerLabel(PlayerOwningNomadic), *NomadicName));
	return FNomadicData();
}

FSquadData ACPPGameState::GetSquadDataOfPlayer(const int32 PlayerOwningSquad, const ESquadSubtype SquadSubtype) const
{
	if (const FSquadData* const StoredData =
		FCPPGameStateStatTableAccess::GetSquadDataMap(*this, PlayerOwningSquad).Find(SquadSubtype))
	{
		return *StoredData;
	}
	const FString SquadName = Global_GetSquadSubtypeEnumAsString(SquadSubtype);
	RTSFunctionLibrary::ReportError(FString::Printf(
		TEXT("Could not find squad data for %s squad: %s"), StatTableSets::GetOwnerLabel(PlayerOwningSquad), *SquadName));
	return FSquadData();
}

FDigInData ACPPGameState::GetDigInDataOfPlayer(const int32 PlayerOwningDigIn, const EDigInType DigInType) const
{
	if (const FDigInData* const StoredData =
		FCPPGameStateStatTableAccess::GetDigInDataMap(*this, PlayerOwningDigIn).Find(DigInType))
	{
		return *StoredData;
	}
	const FString DigInName = Global_GetDigInTypeEnumAsString(DigInType);
	RTSFunctionLibrary::ReportError(FString::Printf(
		TEXT("Could not find dig in data for %s dig in: %s"), StatTableSets::GetOwnerLabel(PlayerOwningDigIn), *DigInName));
	return FDigInData();
}

FAttachedRocketsData ACPPGameState::GetAttachedRocketDataOfPlayer(const int32 PlayerOwningRocket,
                                                                  const ERocketAbility RocketType) const
{
	if (const FAttachedRocketsData* const StoredData =
		FCPPGameStateStatTableAccess::GetAttachedRocketDataMap(*this, PlayerOwningRocket).Find(RocketType))
	{
		return *StoredData;
	}
	const FString RocketAbilityString = Global_RocketAbilityEnumString(RocketType);
	RTSFunctionLibrary::ReportError(FString::Printf(
		TEXT("Could not find AttachedRocket data for %s with: %s"), StatTableSets::GetOwnerLabel(PlayerOwningRocket), *RocketAbilityString));
	return FAttachedRocketsData();
}

FBxpData ACPPGameState::GetBxpDataOfPlayer(const int32 PlayerOwningBxp, const EBuildingExpansionType BxpType,
                                           ABuildingExpansion* BxpRequesting) const
{
	const bool bIsHumanPlayer = FRTSPlayers::IsHumanPlayer(PlayerOwningBxp);
	if (const FBxpData* BxpData = FCPPGameStateStatTableAccess::GetBxpDataMap(*this, PlayerOwningBxp).Find(BxpType))
	{
		// The field defense discount comes from the human player's own expansions and is theirs alone.
		if (not bIsHumanPlayer || not Global_GetIsFieldDefenseBxpType(BxpType))
		{
			return *BxpData;
		}
		// Every price reader (tooltips, the can-pay check, the queue item, the trench's per-piece price) comes here.
		FBxpData DiscountedData = *BxpData;
		ApplyFieldDefenseCostMlt(DiscountedData, GetPlayerFieldDefenseCostMlt(PlayerOwningBxp));
		return DiscountedData;
	}
	const FString SafeName = IsValid(BxpRequesting) ? BxpRequesting->GetName() : "NULL";
	RTSFunctionLibrary::ReportError(
		FString("Could not find bxp data for ") + StatTableSets::GetOwnerLabel(PlayerOwningBxp) + " bxp: "
		+ Global_GetBxpTypeEnumAsString(BxpType) + "\n" + SafeName);
	return FBxpData();
}

FBxpData ACPPGameState::GetPlayerBxpData(const EBuildingExpansionType BxpType, ABuildingExpansion* BxpRequesting) const
{
	return GetBxpDataOfPlayer(FRTSPlayerStates::GetLocalPlayer(this), BxpType, BxpRequesting);
}

void ACPPGameState::RegisterPlayerFieldDefenseCostMlt(const AActor* Source, const float CostMlt)
{
	if (not IsValid(Source))
	{
		RTSFunctionLibrary::ReportError("Tried to register a field defense discount without a source."
			"\n At function ACPPGameState::RegisterPlayerFieldDefenseCostMlt");
		return;
	}
	RemoveStaleFieldDefenseCostSources();
	const float ClampedCostMlt = FMath::Clamp(CostMlt, 0.f, 1.f);
	for (FFieldDefenseCostSource& EachSource : M_PlayerFieldDefenseCostSources)
	{
		if (EachSource.Source.Get() == Source)
		{
			EachSource.CostMlt = ClampedCostMlt;
			return;
		}
	}
	FFieldDefenseCostSource NewSource;
	NewSource.Source = Source;
	NewSource.CostMlt = ClampedCostMlt;
	M_PlayerFieldDefenseCostSources.Add(NewSource);
}

void ACPPGameState::UnregisterPlayerFieldDefenseCostMlt(const AActor* Source)
{
	// A source that is not registered (never built, or already taken back) is not an error.
	M_PlayerFieldDefenseCostSources.RemoveAll([Source](const FFieldDefenseCostSource& EachSource)
	{
		return EachSource.Source.Get() == Source;
	});
	RemoveStaleFieldDefenseCostSources();
}

#include "RTS_Survival/Game/Net/Players/RTSOwnerDiscount.inl"

void ACPPGameState::RemoveStaleFieldDefenseCostSources()
{
	M_PlayerFieldDefenseCostSources.RemoveAll([](const FFieldDefenseCostSource& EachSource)
	{
		return not EachSource.Source.IsValid();
	});
}

void ACPPGameState::ApplyFieldDefenseCostMlt(FBxpData& InOutBxpData, const float CostMlt)
{
	if (CostMlt >= 1.f)
	{
		return;
	}
	// Prices from this value on are rounded to 5 like every other price; the per-piece prices of trench and wire stay exact.
	constexpr int32 RoundToFiveFromPrice = 50;
	constexpr int32 MinRoundedPrice = 5;
	constexpr int32 MinExactPrice = 1;
	for (TPair<ERTSResourceType, int32>& EachCost : InOutBxpData.Cost.ResourceCosts)
	{
		if (EachCost.Value <= 0)
		{
			continue;
		}
		const int32 DiscountedPrice = FMath::RoundToInt32(EachCost.Value * CostMlt);
		EachCost.Value = EachCost.Value >= RoundToFiveFromPrice
			                 ? FMath::Max(MinRoundedPrice, DeveloperSettings::RoundToNearestMultipleOfFive(DiscountedPrice))
			                 : FMath::Max(MinExactPrice, DiscountedPrice);
	}
}

FAircraftData ACPPGameState::GetAircraftDataOfPlayer(const EAircraftSubtype AircraftSubtype,
                                                     const uint8 PlayerOwningAircraft) const
{
	if (const FAircraftData* const StoredData =
		FCPPGameStateStatTableAccess::GetAircraftDataMap(*this, PlayerOwningAircraft).Find(AircraftSubtype))
	{
		return *StoredData;
	}
	const FString AircraftName = Global_GetAircraftDisplayName(AircraftSubtype);
	RTSFunctionLibrary::ReportError(FString::Printf(
		TEXT("Could not find aircraft data for %s aircraft: %s"), StatTableSets::GetOwnerLabel(PlayerOwningAircraft), *AircraftName));
	return FAircraftData();
}

FBxpData ACPPGameState::GetEnemyBxpData(const EBuildingExpansionType BxpType, ABuildingExpansion* BxpRequesting) const
{
	return GetBxpDataOfPlayer(FRTSPlayers::EnemySeat(), BxpType, BxpRequesting);
}

FTankData ACPPGameState::GetTankData(const ETankSubtype TankSubtype) const
{
	if (M_TPlayerTankDataHashMap.Contains(TankSubtype))
	{
		return M_TPlayerTankDataHashMap[TankSubtype];
	}
	return {};
}

bool ACPPGameState::UpgradeSquadDataForPlayer(const int32 PlayerOwningSquad, const ESquadSubtype SquadSubtype,
                                              const FSquadData& NewSquadData)
{
	if (not FCPPGameStateStatTableAccess::GetSquadDataMap(*this, PlayerOwningSquad).Contains(SquadSubtype))
	{
		return false;
	}
	// Players 2-4 share one set of tables until one of them is written: the write must not reach the others.
	if (not FCPPGameStateStatTableAccess::EnsureOwnStatTables(*this, PlayerOwningSquad))
	{
		return false;
	}
	FSquadData* const StoredData =
		FCPPGameStateStatTableAccess::GetSquadDataMap(*this, PlayerOwningSquad).Find(SquadSubtype);
	if (StoredData == nullptr)
	{
		return false;
	}
	*StoredData = NewSquadData;
	return true;
}

bool ACPPGameState::UpgradeNomadicDataForPlayer(const int32 PlayerOwningNomadic, const ENomadicSubtype NomadicSubtype,
                                                const FNomadicData& NewNomadicData)
{
	if (not FCPPGameStateStatTableAccess::GetNomadicDataMap(*this, PlayerOwningNomadic).Contains(NomadicSubtype))
	{
		return false;
	}
	// Players 2-4 share one set of tables until one of them is written: the write must not reach the others.
	if (not FCPPGameStateStatTableAccess::EnsureOwnStatTables(*this, PlayerOwningNomadic))
	{
		return false;
	}
	FNomadicData* const StoredData =
		FCPPGameStateStatTableAccess::GetNomadicDataMap(*this, PlayerOwningNomadic).Find(NomadicSubtype);
	if (StoredData == nullptr)
	{
		return false;
	}
	*StoredData = NewNomadicData;
	return true;
}

TArray<FUnitAbilityEntry> ACPPGameState::GetNomadicAbilities(const ENomadicSubtype NomadicSubtype) const
{
	if (M_TPlayerNomadicDataHashMap.Contains(NomadicSubtype))
	{
		return M_TPlayerNomadicDataHashMap[NomadicSubtype].Abilities;
	}
	return {};
}

TArray<FUnitAbilityEntry> ACPPGameState::GetSquadAbilities(const ESquadSubtype SquadSubtype) const
{
	if (M_TPlayerSquadDataHashMap.Contains(SquadSubtype))
	{
		return M_TPlayerSquadDataHashMap[SquadSubtype].Abilities;
	}
	return {};
}

TArray<FUnitAbilityEntry> ACPPGameState::GetTankAbilities(const ETankSubtype TankSubtype) const
{
	if (M_TPlayerTankDataHashMap.Contains(TankSubtype))
	{
		return M_TPlayerTankDataHashMap[TankSubtype].Abilities;
	}
	return {};
}

TArray<FUnitAbilityEntry> ACPPGameState::GetBxpAbilities(const EBuildingExpansionType BxpType) const
{
	if (M_TPlayerBxpDataHashMap.Contains(BxpType))
	{
		return M_TPlayerBxpDataHashMap[BxpType].Abilities;
	}
	return {};
}

int ACPPGameState::GetGameTime(const EGameTimeUnit GameTimeUnit) const
{
	switch (GameTimeUnit)
	{
	case EGameTimeUnit::Seconds:
		// Round up to 1 decimal
		return M_GameTimeSeconds;
	case EGameTimeUnit::Minutes:
		return M_GameTimeHours;
	case EGameTimeUnit::Hours:
		return M_GameTimeHours;
	case EGameTimeUnit::Days:
		return M_GameTimeDays;
	default:
		return EGameTimeUnit::Seconds;
	}
}

FString ACPPGameState::GetGameTimeAsString(const EGameTimeUnit GameTimeUnit) const
{
	// get seconds, minutes and hours in 00
	switch (GameTimeUnit)
	{
	case EGameTimeUnit::Seconds:
		if (M_GameTimeSeconds < 10)
		{
			// only get the first digit of the float
			return "0" + FString::FromInt(M_GameTimeSeconds);
		}
		return FString::FromInt(M_GameTimeSeconds);
	case EGameTimeUnit::Minutes:
		if (M_GameTimeMinutes < 10)
		{
			return "0" + FString::FromInt(M_GameTimeMinutes);
		}
	case EGameTimeUnit::Hours:
		if (M_GameTimeHours < 10)
		{
			return "0" + FString::FromInt(M_GameTimeHours);
		}
		return FString::FromInt(M_GameTimeHours);
	case EGameTimeUnit::Days:
		return FString::FromInt(M_GameTimeDays);
	default:
		return "00";
	}
}

void ACPPGameState::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bM_IsClockRunning)
	{
		M_GameTimeSeconds += DeltaSeconds;
		if (M_GameTimeSeconds >= 60)
		{
			M_GameTimeSeconds = 0;
			M_GameTimeMinutes++;
			if (M_GameTimeMinutes >= 60)
			{
				M_GameTimeMinutes = 0;
				M_GameTimeHours++;
				if (M_GameTimeHours >= 24)
				{
					M_GameTimeHours = 0;
					M_GameTimeDays++;
				}
			}
		}
	}
	if (M_MPC_Time_Instance.IsValid())
	{
		M_MPC_Time_Instance->SetScalarParameterValue("WorldTime", UGameplayStatics::GetTimeSeconds(this));
	}
}

void ACPPGameState::BeginPlay()
{
	Super::BeginPlay();
	NotifyPlayerGameSettingsLoaded();
	InitializeSmallArmsProjectileManager();
	InitializeWeaponVFXSettings();
	BeginPlay_InitVeterancyFXCache();

	SetActorTickEnabled(true);
	StartClock();
	if (GEngine)
	{
		// GEngine->Exec(GetWorld(), TEXT("stat fps"));
		// Cap the FPS to 60
		// GEngine->Exec(GetWorld(), TEXT("t.MaxFPS 60"));
	}
}

void ACPPGameState::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_VeterancySoundStopTimerHandle);
	}

	Super::EndPlay(EndPlayReason);
}

void ACPPGameState::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	// Initialize the explosion manager on the subsystem.
	InitExplMgrOnSubsystem();
	InitDecalMgrOnSubSystem();
	PostInitializeComponents_SetupNomadicTrainingOptionsByFaction();
	// Marked worlds install the host selection before Ready.
	if (not FRTSStartGate::Matches || not FRTSStartGate::Marked(GetWorld()))
	{
		PostInitializeComponents_ApplyVehicleBalance();
	}
}

void ACPPGameState::PostInitializeComponents_ApplyVehicleBalance()
{
	const URTSGameInstance* const GameInstance = Cast<URTSGameInstance>(GetGameInstance());
	if (not IsValid(GameInstance))
	{
		return;
	}
	SetVehicleBalance(GameInstance->GetVehicleBalance());
}

bool ACPPGameState::GetIsRealisticVehicleBalance(const UObject* WorldContextObject)
{
	const UWorld* const World = IsValid(WorldContextObject) ? WorldContextObject->GetWorld() : nullptr;
	const ACPPGameState* const GameState = IsValid(World) ? World->GetGameState<ACPPGameState>() : nullptr;
	return IsValid(GameState) && GameState->GetVehicleBalance() == ERTSVehicleBalance::Realistic;
}

void ACPPGameState::SetVehicleBalance(const ERTSVehicleBalance NewVehicleBalance)
{
	if (NewVehicleBalance == M_AppliedVehicleBalance)
	{
		return;
	}
	// Every set of tables exactly once, however many players read it.
	ScaleTankDataHealthToVehicleBalance(M_TPlayerTankDataHashMap, NewVehicleBalance);
	ScaleTankDataHealthToVehicleBalance(M_TEnemyTankDataHashMap, NewVehicleBalance);
	for (uint8 ExtraIndex = 0; ExtraIndex < StatTableSets::ExtraSetCount; ++ExtraIndex)
	{
		// A set no player reads holds nothing, or tables that are copied over before their next use.
		const uint8 SetIndex = static_cast<uint8>(StatTableSets::FirstExtraSet + ExtraIndex);
		if (FCPPGameStateStatTableAccess::GetIsExtraSetInUse(*this, SetIndex))
		{
			ScaleTankDataHealthToVehicleBalance(M_ExtraStatTableSets[ExtraIndex].TankData, NewVehicleBalance);
		}
	}
	M_AppliedVehicleBalance = NewVehicleBalance;
	ApplyTankDataHealthToLiveVehicles();
}

namespace HarvestTankVersions
{
	/** A Director of Harvest version of a Soviet tank: the base tank's data with its own health, mobility and price. */
	struct FVersion
	{
		ETankSubtype Base;
		ETankSubtype Version;
		int32 Radixite;
		int32 VehicleParts;
		float HealthMlt;
		float SpeedMlt;
		float TurnRateMlt;
	};

	// Prices and multipliers are untested proposals.
	const FVersion Versions[] = {
		{ETankSubtype::Tank_T34_85, ETankSubtype::Tank_T34_85_Karusel, 640, 370, 1.2f, 1.f, 1.f},
		{ETankSubtype::Tank_T34_85, ETankSubtype::Tank_T34_85_Yozh, 620, 360, 1.35f, 0.9f, 1.f},
		{ETankSubtype::Tank_T34_85, ETankSubtype::Tank_T34_85_Rubin, 665, 330, 1.2f, 1.f, 1.f},
		{ETankSubtype::Tank_T34_100, ETankSubtype::Tank_T34_100_Yozh, 725, 400, 1.35f, 0.9f, 1.f},
		{ETankSubtype::Tank_T34_100, ETankSubtype::Tank_T34_100_Nakal, 850, 325, 1.2f, 1.f, 1.f},
		{ETankSubtype::Tank_SU_100, ETankSubtype::Tank_SU_100_Thresher, 550, 325, 1.2f, 1.f, 0.75f},
		{ETankSubtype::Tank_SU_100, ETankSubtype::Tank_SU_100_RedSickle, 750, 325, 1.2f, 1.f, 1.f},
	};

	const FVersion* Find(const ETankSubtype TankSubtype)
	{
		for (const FVersion& Version : Versions)
		{
			if (Version.Version == TankSubtype)
			{
				return &Version;
			}
		}
		return nullptr;
	}
}

namespace VehicleBalanceHealth
{
	/** @return The fixed health this subtype adds to its base, which VehicleHealthMlt never scaled. */
	float GetFixedHealthOffset(const ETankSubtype TankSubtype)
	{
		using namespace DeveloperSettings::GameBalance::UnitHealth::FixedVehicleHealthOffsets;
		switch (TankSubtype)
		{
		case ETankSubtype::Tank_Sdkfz251_22:
		case ETankSubtype::Tank_Sdkfz251_Mortar:
		case ETankSubtype::Tank_Sdkfz251_Transport:
			return Sdkfz251;
		case ETankSubtype::Tank_Sdkfz251_PZIV:
			return Sdkfz251PzIV;
		case ETankSubtype::Tank_BT7:
			return BT7;
		case ETankSubtype::Tank_MS1:
			return MS1;
		case ETankSubtype::Tank_T70:
		case ETankSubtype::Tank_T70F:
		case ETankSubtype::Tank_T70_CropDuster:
		case ETankSubtype::Tank_T70_SeedDrill:
			return T70;
		case ETankSubtype::Tank_PzIII_AA:
			return PzIIIAA;
		case ETankSubtype::Tank_PzIV_F1:
			return PzIVF1;
		case ETankSubtype::Tank_Brumbar:
			return Brumbar;
		case ETankSubtype::Tank_SturmTiger:
			return SturmTiger;
		default:
			return 0.f;
		}
	}
}

void ACPPGameState::ScaleTankDataHealthToVehicleBalance(TMap<ETankSubtype, FTankData>& TankDataMap,
                                                        const ERTSVehicleBalance NewVehicleBalance) const
{
	using namespace DeveloperSettings::GameBalance::UnitHealth;
	const bool bToArcade = NewVehicleBalance == ERTSVehicleBalance::Arcade;
	const float HealthScale = bToArcade ? 1.f / VehicleHealthMlt : VehicleHealthMlt;
	for (TPair<ETankSubtype, FTankData>& TankDataPair : TankDataMap)
	{
		FTankData& TankData = TankDataPair.Value;
		if (not TankData.bScalesWithVehicleBalance)
		{
			continue;
		}
		// A version keeps its health multiplier over its base in both balances.
		const HarvestTankVersions::FVersion* const Version = HarvestTankVersions::Find(TankDataPair.Key);
		const ETankSubtype BalanceSubtype = Version ? Version->Base : TankDataPair.Key;
		const float VersionMlt = Version ? Version->HealthMlt : 1.f;
		const float FixedOffset = VersionMlt * VehicleBalanceHealth::GetFixedHealthOffset(BalanceSubtype);
		// Arcade restores the T-34/85's untrimmed medium step; its trim only exists for the realistic breakpoint.
		const float BreakpointTrim = BalanceSubtype == ETankSubtype::Tank_T34_85
			                             ? VersionMlt * T34_85BreakpointTrim
			                             : 0.f;
		const float NewMaxHealth = bToArcade
			                           ? (TankData.MaxHealth - FixedOffset + BreakpointTrim) * HealthScale + FixedOffset
			                           : (TankData.MaxHealth - FixedOffset) * HealthScale + FixedOffset - BreakpointTrim;
		const float HealthRatio = NewMaxHealth / FMath::Max(TankData.MaxHealth, KINDA_SMALL_NUMBER);
		TankData.MaxHealth = NewMaxHealth;
		TankData.ResistancesAndDamageMlt.FireResistanceData.MaxFireThreshold *= HealthRatio;
	}
}

void ACPPGameState::ApplyTankDataHealthToLiveVehicles() const
{
	UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	for (TActorIterator<ATankMaster> TankIterator(World); TankIterator; ++TankIterator)
	{
		ATankMaster* const Tank = *TankIterator;
		// Tanks that have not begun play read the scaled data themselves.
		if (not IsValid(Tank) || not Tank->HasActorBegunPlay() || not Tank->IsUnitAlive())
		{
			continue;
		}
		URTSComponent* const RTSComponent = Tank->GetRTSComponent();
		UHealthComponent* const HealthComponent = Tank->GetHealthComponent();
		if (not IsValid(RTSComponent) || not IsValid(HealthComponent)
			|| RTSComponent->GetUnitType() == EAllUnitType::UNType_Nomadic)
		{
			continue;
		}
		const TMap<ETankSubtype, FTankData>& TankDataMap =
			FCPPGameStateStatTableAccess::GetTankDataMap(*this, RTSComponent->GetOwningPlayer());
		const FTankData* const TankData = TankDataMap.Find(RTSComponent->GetSubtypeAsTankSubtype());
		if (TankData == nullptr || not TankData->bScalesWithVehicleBalance)
		{
			continue;
		}
		HealthComponent->SetMaxHealth(TankData->MaxHealth);
	}
}

void ACPPGameState::PostInitializeComponents_SetupNomadicTrainingOptionsByFaction()
{
	if (FRTSPlayers::HasMatchRoles() && FRTSMatchStatTables::Install(*this))
	{
		return;
	}
	SetupNomadicTrainingOptionsForFaction();
}

void ACPPGameState::SetupMPCTime(UMaterialParameterCollection* MPC_Time)
{
	UMaterialParameterCollectionInstance* MPCInstance = GetWorld()->GetParameterCollectionInstance(MPC_Time);
	M_MPC_Time_Instance = MPCInstance;
}

void ACPPGameState::InitExplMgrOnSubsystem()
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	UExplosionManagerSubsystem* ExplosionManagerSubsystem = World->GetSubsystem<UExplosionManagerSubsystem>();
	if (not IsValid(ExplosionManagerSubsystem))
	{
		RTSFunctionLibrary::ReportError("Could not find valid subsystem in world to set explosion manager.");
		return;
	}
	ExplosionManagerSubsystem->SetExplosionManager(M_GameExplosionsManager);
}

void ACPPGameState::InitDecalMgrOnSubSystem()
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	UDecalManagerSubsystem* DecalMgrSubsystem = World->GetSubsystem<UDecalManagerSubsystem>();
	if (not IsValid(DecalMgrSubsystem))
	{
		RTSFunctionLibrary::ReportError("Could not find valid subsystem in world to set decal manager.");
		return;
	}
	DecalMgrSubsystem->SetDecalManager(M_GameDecalManager);
}

void ACPPGameState::SetupNomadicTrainingOptionsForFaction()
{
	const URTSGameInstance* GameInstance = Cast<URTSGameInstance>(GetGameInstance());
	if (not IsValid(GameInstance))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "GameInstance",
			"SetupNomadicTrainingOptionsForFaction", this);
		return;
	}
	const ERTSFaction PlayerFaction = GameInstance->GetPlayerFaction();
	switch (PlayerFaction)
	{
	case ERTSFaction::GerBreakthroughDoctrine:
		SetupBreakThroughTrainingOptions();
		break;
	case ERTSFaction::GerStrikeDivision:
	case ERTSFaction::GerItalianFaction:
		SetupStrikeDivisionTrainingOptions();
		break;
	default:
		SetupStrikeDivisionTrainingOptions();
		break;
	}
	// Every German faction deploys the same nomadic building blueprints, so all of them get the same expansions.
	AddGerBuildingBxpOptions();
}

void ACPPGameState::SetupBreakThroughTrainingOptions()
{
	M_TPlayerNomadicDataHashMap[ENomadicSubtype::Nomadic_GerBarracks].TrainingOptions = {
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_Scavengers)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_JagerTruppKar98k)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_SteelFistAssaultSquad)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_Gebirgsjagerin)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_SturmPionieren)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_IronStorm)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_PanzerGrenadiere)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_37mmFlak)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_Vultures)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_SniperTeam)),
		FTrainingOption(),
		FTrainingOption(),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_LightBringers)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_SturmKommandos)),
		FTrainingOption(),
		FTrainingOption()
	};
	M_TPlayerNomadicDataHashMap[ENomadicSubtype::Nomadic_GerMechanizedDepot].TrainingOptions = {
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Sdkfz250)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Pz38t)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Sdkfz_221)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Sdkfz250_37mm)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_PaK38)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_LefH18)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_PaK40))
	};
	M_TPlayerNomadicDataHashMap[ENomadicSubtype::Nomadic_GerLightSteelForge].TrainingOptions = {
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzII_Luchs)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Sdkfz_7_Flakvierling)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzJager)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzI_15cm)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzIV_F1)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Pz38t_RailGun))
	};
	M_TPlayerNomadicDataHashMap[ENomadicSubtype::Nomadic_GerMedTankFactory].TrainingOptions = {
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Marder)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzIV_G)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzIV_70)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Brumbar)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzIV_H)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PZIV_Rockets))
	};
	M_TPlayerNomadicDataHashMap[ENomadicSubtype::Nomadic_GerAirbase].TrainingOptions = {
		FTrainingOption(EAllUnitType::UNType_Aircraft, static_cast<uint8>(EAircraftSubtype::Aircraft_Bf109)),
		FTrainingOption(EAllUnitType::UNType_Aircraft, static_cast<uint8>(EAircraftSubtype::Aircraft_Ju87)),
		FTrainingOption(EAllUnitType::UNType_Aircraft, static_cast<uint8>(EAircraftSubtype::Aircraft_Me410)),
		FTrainingOption(EAllUnitType::UNType_Aircraft, static_cast<uint8>(EAircraftSubtype::Aircraft_Ju390B)),
		FTrainingOption(EAllUnitType::UNType_Aircraft, static_cast<uint8>(EAircraftSubtype::Aircraft_Horten229)),
		FTrainingOption(EAllUnitType::UNType_Aircraft, static_cast<uint8>(EAircraftSubtype::Aircraft_Yak)),
		FTrainingOption(),
		FTrainingOption()
	};

	M_TPlayerNomadicDataHashMap[ENomadicSubtype::Nomadic_GerExperimentalUnitsFactory].TrainingOptions = {
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_E25)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_TigerH1)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_JagdTiger)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_TigerRail)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_SturmTiger)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_KingTiger)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Tiger105)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_E75)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_E50)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_210MM_Morser)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Maus)),
		FTrainingOption()
	};
}

void ACPPGameState::SetupStrikeDivisionTrainingOptions()
{
	M_TPlayerNomadicDataHashMap[ENomadicSubtype::Nomadic_GerBarracks].TrainingOptions = {
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_Scavengers)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_JagerTruppKar98k)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_SteelFistAssaultSquad)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_Gebirgsjagerin)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_SturmPionieren)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_FeuerSturm)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_PanzerGrenadiere)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_37mmFlak)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_Vultures)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_SniperTeam)),
		FTrainingOption(),
		FTrainingOption(),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_LightBringers)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_SturmKommandos)),
		FTrainingOption(),
		FTrainingOption()
	};
	M_TPlayerNomadicDataHashMap[ENomadicSubtype::Nomadic_GerMechanizedDepot].TrainingOptions = {
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Sdkfz251_Transport)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Sdkfz_140)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Sdkfz_221)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Sdkfz251_Mortar)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Sdkfz251_22)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_PaK38)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_SFH18_150mm)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_88mmFlak))
	};

	M_TPlayerNomadicDataHashMap[ENomadicSubtype::Nomadic_GerLightSteelForge].TrainingOptions = {
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzII_F)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Puma)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzJagerLaser)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Sdkfz_232_3)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzIII_J)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzIII_AA)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Pz38t_R))
	};

	M_TPlayerNomadicDataHashMap[ENomadicSubtype::Nomadic_GerMedTankFactory].TrainingOptions = {
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Stug)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Jaguar)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Hetzer)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Wespe)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzIII_M)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzIII_FLamm))
	};

	M_TPlayerNomadicDataHashMap[ENomadicSubtype::Nomadic_GerAirbase].TrainingOptions = {
		FTrainingOption(EAllUnitType::UNType_Aircraft, static_cast<uint8>(EAircraftSubtype::Aircraft_Bf109)),
		FTrainingOption(EAllUnitType::UNType_Aircraft, static_cast<uint8>(EAircraftSubtype::Aircraft_Ju87)),
		FTrainingOption(EAllUnitType::UNType_Aircraft, static_cast<uint8>(EAircraftSubtype::Aircraft_Me410)),
		FTrainingOption(EAllUnitType::UNType_Aircraft, static_cast<uint8>(EAircraftSubtype::Aircraft_Ju390B)),
		FTrainingOption(EAllUnitType::UNType_Aircraft, static_cast<uint8>(EAircraftSubtype::Aircraft_Horten229)),
		FTrainingOption(EAllUnitType::UNType_Aircraft, static_cast<uint8>(EAircraftSubtype::Aircraft_Yak)),
		FTrainingOption(),
		FTrainingOption()
	};

	M_TPlayerNomadicDataHashMap[ENomadicSubtype::Nomadic_GerExperimentalUnitsFactory].TrainingOptions = {
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_E25)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PantherD)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_JagdPanther)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PanzerV_III)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_SturmTiger)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PantherII)),
		/* todo: panther II Howitzer */ FTrainingOption(),
		FTrainingOption(),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_210MM_Morser)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_E100)),
		FTrainingOption(),
		FTrainingOption()
	};
}

void ACPPGameState::AddGerBuildingBxpOptions()
{
	auto AddOptions = [this](const ENomadicSubtype Subtype, const TArray<FBxpOptionData>& StrikeDivisionOptions)
	{
		FNomadicData* NomadicData = M_TPlayerNomadicDataHashMap.Find(Subtype);
		if (not NomadicData)
		{
			RTSFunctionLibrary::ReportError(FString::Printf(
				TEXT("No player nomadic data for %s; cannot add its building mesh expansion options."
					"\n At function ACPPGameState::AddGerBuildingBxpOptions"), *UEnum::GetValueAsString(Subtype)));
			return;
		}
		for (const FBxpOptionData& Option : StrikeDivisionOptions)
		{
			const bool bHasOption = NomadicData->BuildingExpansionOptions.ContainsByPredicate(
				[&Option](const FBxpOptionData& Existing)
				{
					return Existing.ExpansionType == Option.ExpansionType;
				});
			if (not bHasOption)
			{
				NomadicData->BuildingExpansionOptions.Add(Option);
			}
		}
	};
	// Offer the crew as an alternative in the same expansion slots, including the T2 buildings.
	for (auto& Building : M_TPlayerNomadicDataHashMap)
	{
		auto& Options = Building.Value.BuildingExpansionOptions;
		const bool bOffersFlak = Options.ContainsByPredicate([](const FBxpOptionData& Option)
		{
			return Option.ExpansionType == EBuildingExpansionType::BTX_37mmFlak;
		});
		if (bOffersFlak)
		{
			AddOptions(Building.Key, InitBxpOptions({AsEconomic(EBuildingExpansionType::BTX_GerRepairPost)}));
		}
	}
	// The flak stand replaces the plain 37mm Flak on the refinery.
	if (FNomadicData* RefineryData = M_TPlayerNomadicDataHashMap.Find(ENomadicSubtype::Nomadic_GerRefinery))
	{
		RefineryData->BuildingExpansionOptions.RemoveAll([](const FBxpOptionData& Existing)
		{
			return Existing.ExpansionType == EBuildingExpansionType::BTX_37mmFlak;
		});
	}
	// The Kaskade, the flak stand, the Schreck frame, the smelter, the radio van, the Wurfrahmen shop, the sniper loft and
	// the Schuerzen rack are drawn on the German nomadic building meshes, which every German faction (Strike Division,
	// Breakthrough, Italian) deploys, so all of them offer these.
	AddOptions(ENomadicSubtype::Nomadic_GerRefinery, InitBxpOptions({
		           AsEconomic(EBuildingExpansionType::BTX_RefKaskade),
		           AsDefense(EBuildingExpansionType::BTX_RefFlakStand)
	           }));
	AddOptions(ENomadicSubtype::Nomadic_GerLightSteelForge, InitBxpOptions({
		           AsDefense(EBuildingExpansionType::BTX_GerForgeSchreckFrame)
	           }));
	AddOptions(ENomadicSubtype::Nomadic_GerMetalVault, InitBxpOptions({
		           AsEconomic(EBuildingExpansionType::BTX_GerMetalVaultSmelter)
	           }));
	AddOptions(ENomadicSubtype::Nomadic_GerMechanizedDepot, InitBxpOptions({
		           AsTech(EBuildingExpansionType::BTX_GerMechDepotRadioVan),
		           AsTech(EBuildingExpansionType::BTX_GerMechDepotWurfrahmenShop)
	           }));
	AddOptions(ENomadicSubtype::Nomadic_GerBarracks, InitBxpOptions({
		           AsDefense(EBuildingExpansionType::BTX_GerBarracksSniperLoft)
	           }));
	// The Schuerzen rack sits on the Strike Division factory mesh's hall roof.
	AddOptions(ENomadicSubtype::Nomadic_GerMedTankFactory, InitBxpOptions({
		           AsTech(EBuildingExpansionType::BTX_GerMedFactorySchuerzenRack)
	           }));
	// The Pantherturm sits on the Strike Division experimental factory's left trench wall; with the 37mm Flak the
	// factory's two expansion slots are both used.
	AddOptions(ENomadicSubtype::Nomadic_GerExperimentalUnitsFactory, InitBxpOptions({
		           AsDefense(EBuildingExpansionType::BTX_GerExperimentalPantherturm)
	           }));
	// The Radixite cannon stands on a bridge over the Gamma Facility's truck cab.
	AddOptions(ENomadicSubtype::Nomadic_GerGammaFacility, InitBxpOptions({
		           AsDefense(EBuildingExpansionType::BTX_GerGammaRadixiteCannon)
	           }));
}


namespace VariantBatchTwoWeapons
{
	/**
	 * @brief Unit variant batch 2 weapons. Each entry is its own struct; clones copy their source entry from the map, so
	 * none of them inherit carry-over values from the shared WeaponData struct of the category initializers.
	 * All numbers are TUNABLE (user's balance call). Stored values are before the shell-type multipliers that
	 * GLOBAL_GetWeaponDataForShellType applies when firing.
	 * @param WeaponDataMap The player weapon map, already filled by the category initializers.
	 */
	void AddWeapons(TMap<EWeaponName, FWeaponData>& WeaponDataMap)
	{
		using DeveloperSettings::GameBalance::Weapons::DamagePerMM;
		using DeveloperSettings::GameBalance::Weapons::DamagePerMM_FireProjectileBonus;
		using DeveloperSettings::GameBalance::Weapons::DamagePerTNTEquivalentGrams;
		using DeveloperSettings::GameBalance::Weapons::GetCannonDamageTNTGrams;
		using DeveloperSettings::GameBalance::Weapons::GetCannonShrapnelDamage;
		using DeveloperSettings::GameBalance::Weapons::DamageFluxPercentage;
		using DeveloperSettings::GameBalance::Weapons::CooldownFluxPercentage;
		using DeveloperSettings::GameBalance::Weapons::ShrapnelAmountPerMM;
		using DeveloperSettings::GameBalance::Weapons::ShrapnelRangePerMM;
		using DeveloperSettings::GameBalance::Weapons::ShrapnelPenPerMM;
		using DeveloperSettings::GameBalance::Weapons::ShrapnelDamagePerTNTGram;
		using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
		using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_DamageMlt;
		using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_TNTExplosiveGramsMlt;
		using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelRangeMlt;
		using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelDamageMlt;
		using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelPenMlt;
		using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelParticlesMlt;
		using DeveloperSettings::GamePlay::Projectile::BaseProjectileSpeed;
		using DeveloperSettings::GamePlay::Projectile::HighVelocityProjectileSpeed;
		using DeveloperSettings::GameBalance::Ranges::LightCannonRange;
		using DeveloperSettings::GameBalance::Ranges::LightArtilleryRange;
		using DeveloperSettings::GameBalance::Ranges::MediumCannonRange;
		using DeveloperSettings::GameBalance::Ranges::MediumAssaultCannonRange;
		using DeveloperSettings::GameBalance::Ranges::HeavyCannonRange;
		using DeveloperSettings::GameBalance::Ranges::HeavyAssaultCannonRange;

		// Brummbar Direct Siege: the StuH 43 scaled to 200mm and fired direct; HE stays the default (HEAT kept as on
		// the StuH 43). The stored pen is divided by HE_ArmorPenMlt, so the fired HE pen is 80.
		if (const FWeaponData* const StuH43Data = WeaponDataMap.Find(EWeaponName::Stu_H_43_L_12_150MM))
		{
			constexpr float SiegeGunTntGrams = 1100.f;
			constexpr float SiegeGunEffectiveArmorPen = 80.f;
			constexpr float SiegeGunReloadSpeed = 23.f;
			FWeaponData SiegeGunData = *StuH43Data;
			SiegeGunData.WeaponName = EWeaponName::StuH_200MM_DirectSiege;
			SiegeGunData.WeaponCalibre = 200;
			SiegeGunData.TNTExplosiveGrams = SiegeGunTntGrams;
			SiegeGunData.BaseDamage = DamagePerMM * SiegeGunData.WeaponCalibre
				+ GetCannonDamageTNTGrams(SiegeGunData.TNTExplosiveGrams) * DamagePerTNTEquivalentGrams;
			// Direct fire now (the turret is no longer artillery), so a direct-fire range instead of the arch range.
			SiegeGunData.Range = HeavyAssaultCannonRange;
			SiegeGunData.ArmorPen = SiegeGunEffectiveArmorPen / HE_ArmorPenMlt;
			SiegeGunData.ArmorPenMaxRange = SiegeGunEffectiveArmorPen / HE_ArmorPenMlt;
			SiegeGunData.ReloadSpeed = SiegeGunReloadSpeed;
			SiegeGunData.ShrapnelRange = SiegeGunData.WeaponCalibre * ShrapnelRangePerMM;
			SiegeGunData.ShrapnelDamage = GetCannonShrapnelDamage(SiegeGunData.TNTExplosiveGrams);
			SiegeGunData.ShrapnelParticles = SiegeGunData.WeaponCalibre * ShrapnelAmountPerMM;
			SiegeGunData.ShrapnelPen = SiegeGunData.WeaponCalibre * ShrapnelPenPerMM;
			WeaponDataMap.Add(EWeaponName::StuH_200MM_DirectSiege, SiegeGunData);
		}

		// Pz IV H Ostwind: the Flak 36 with the Flak 43's 8-round clip and faster fire; the clip drill was authored
		// for a 2 s reload.
		if (const FWeaponData* const Flak36Data = WeaponDataMap.Find(EWeaponName::Flak36_37MM))
		{
			constexpr int32 OstwindClipSize = 8;
			constexpr float OstwindReloadSpeed = 5.f;
			constexpr float OstwindCooldown = 0.12f;
			constexpr int32 OstwindAccuracy = 62;
			constexpr float OstwindProjectileSpeedMlt = 0.95f;
			FWeaponData OstwindData = *Flak36Data;
			OstwindData.WeaponName = EWeaponName::Flak43_37MM_Ostwind;
			OstwindData.MagCapacity = OstwindClipSize;
			OstwindData.ReloadSpeed = OstwindReloadSpeed;
			OstwindData.BaseCooldown = OstwindCooldown;
			OstwindData.Accuracy = OstwindAccuracy;
			OstwindData.ArmorPen = 46;
			OstwindData.ArmorPenMaxRange = 32;
			OstwindData.ProjectileMovementSpeed = BaseProjectileSpeed * OstwindProjectileSpeedMlt;
			WeaponDataMap.Add(EWeaponName::Flak43_37MM_Ostwind, OstwindData);
		}

		// Pz IV Rockets Incendiary Salvo: three large incendiary rockets, 0.8 s apart, then a long reload. Fire damage
		// as the Ampulomet (fire shells skip the shell multipliers when fired), almost no armour pen, wide splash.
		{
			constexpr float IncendiaryCalibreDamageMlt = 0.6f;
			constexpr float IncendiaryShrapnelRangeMlt = 1.5f;
			constexpr float IncendiaryShrapnelDamage = 40.f;
			constexpr float IncendiaryProjectileSpeedMlt = 0.9f * 0.8f;
			FWeaponData IncendiaryData = {};
			IncendiaryData.WeaponName = EWeaponName::Rocket_320mm_Incendiary;
			IncendiaryData.DamageType = ERTSDamageType::Fire;
			IncendiaryData.ShellType = EWeaponShellType::Shell_Fire;
			IncendiaryData.ShellTypes = {EWeaponShellType::Shell_Fire};
			IncendiaryData.WeaponCalibre = 320;
			IncendiaryData.TNTExplosiveGrams = 0;
			IncendiaryData.BaseDamage = DamagePerMM * IncendiaryData.WeaponCalibre * IncendiaryCalibreDamageMlt
				+ DamagePerMM_FireProjectileBonus * IncendiaryData.WeaponCalibre;
			IncendiaryData.DamageFlux = DamageFluxPercentage;
			IncendiaryData.Range = LightArtilleryRange;
			IncendiaryData.ArmorPen = 20;
			IncendiaryData.ArmorPenMaxRange = 20;
			// The vertical rocket state overwrites the magazine with the launcher's socket count.
			IncendiaryData.MagCapacity = 3;
			IncendiaryData.ReloadSpeed = 45.f;
			IncendiaryData.BaseCooldown = 0.8f;
			IncendiaryData.CooldownFlux = CooldownFluxPercentage;
			IncendiaryData.Accuracy = 25;
			IncendiaryData.ShrapnelRange = IncendiaryData.WeaponCalibre * ShrapnelRangePerMM * IncendiaryShrapnelRangeMlt;
			IncendiaryData.ShrapnelDamage = IncendiaryShrapnelDamage;
			IncendiaryData.ShrapnelParticles = IncendiaryData.WeaponCalibre * ShrapnelAmountPerMM;
			IncendiaryData.ShrapnelPen = 0;
			IncendiaryData.ProjectileMovementSpeed = BaseProjectileSpeed * IncendiaryProjectileSpeedMlt;
			// Lingering ground fire (fire subsystem, GroundFire pool). TUNABLE: a unit that stays in the fire for the
			// whole 9 s takes 225 fire damage (vs 390 for a direct hit); the rocket's own splash is 960 cm wide, the
			// burning patch 450 cm. Rear armor up to 20 burns fully, 40 not at all (molotov: 10 / 20).
			IncendiaryData.GroundFire.RadiusCm = 450.f;
			IncendiaryData.GroundFire.DurationSeconds = 9.f;
			IncendiaryData.GroundFire.DamagePerSecond = 25.f;
			IncendiaryData.GroundFire.DamageFalloffExponent = 0.f;
			IncendiaryData.GroundFire.FullArmorPen = 20.f;
			IncendiaryData.GroundFire.ArmorPenFallOff = 5.f;
			IncendiaryData.GroundFire.MaxArmorPen = 40.f;
			IncendiaryData.GroundFire.VfxScale = 2.f;
			WeaponDataMap.Add(EWeaponName::Rocket_320mm_Incendiary, IncendiaryData);
		}

		// Pz IV Rockets Radixite Hail: a ripple of small HE rockets (one per socket, 0.15 s apart). Damage, TNT, pen and
		// shrapnel are divided by the HE multipliers here, so the fired values are the plain calibre formulas and each
		// rocket hits softer than one Rocket_50mm.
		{
			constexpr float HailFiredTntGrams = 15.f;
			constexpr float HailEffectiveArmorPen = 20.f;
			constexpr float HailProjectileSpeedMlt = 0.9f;
			FWeaponData HailData = {};
			HailData.WeaponName = EWeaponName::RadixiteHail_Rocket_76MM;
			HailData.DamageType = ERTSDamageType::Kinetic;
			HailData.ShellType = EWeaponShellType::Shell_HE;
			HailData.ShellTypes = {EWeaponShellType::Shell_HE};
			HailData.WeaponCalibre = 76;
			HailData.TNTExplosiveGrams = HailFiredTntGrams / HE_TNTExplosiveGramsMlt;
			HailData.BaseDamage = (DamagePerMM * HailData.WeaponCalibre
				+ HailFiredTntGrams * DamagePerTNTEquivalentGrams) / HE_DamageMlt;
			HailData.DamageFlux = DamageFluxPercentage;
			HailData.Range = LightArtilleryRange;
			HailData.ArmorPen = HailEffectiveArmorPen / HE_ArmorPenMlt;
			HailData.ArmorPenMaxRange = HailEffectiveArmorPen / HE_ArmorPenMlt;
			// Informational: the vertical rocket state overwrites it with the socket count (36).
			HailData.MagCapacity = 36;
			HailData.ReloadSpeed = 30.f;
			HailData.BaseCooldown = 0.15f;
			HailData.CooldownFlux = CooldownFluxPercentage;
			HailData.Accuracy = 25;
			HailData.ShrapnelRange = HailData.WeaponCalibre * ShrapnelRangePerMM / HE_ShrapnelRangeMlt;
			HailData.ShrapnelDamage = HailFiredTntGrams * ShrapnelDamagePerTNTGram / HE_ShrapnelDamageMlt;
			HailData.ShrapnelParticles = HailData.WeaponCalibre * ShrapnelAmountPerMM / HE_ShrapnelParticlesMlt;
			HailData.ShrapnelPen = HailData.WeaponCalibre * ShrapnelPenPerMM / HE_ShrapnelPenMlt;
			HailData.ProjectileMovementSpeed = BaseProjectileSpeed * HailProjectileSpeedMlt;
			WeaponDataMap.Add(EWeaponName::RadixiteHail_Rocket_76MM, HailData);
		}

		// E25 Hunter: a precise, long 60mm firing APCR only. Pen is the base value (APCR multiplies it when firing);
		// the x2.6 damage bonus follows the railgun damage bonus precedent (user-approved).
		{
			constexpr float HunterDamageBonusMlt = 2.6f;
			constexpr float HunterRangeMlt = 1.15f;
			constexpr float HunterProjectileSpeedMlt = 1.15f;
			FWeaponData HunterData = {};
			HunterData.WeaponName = EWeaponName::E25_Hunter_60MM_APCR;
			HunterData.DamageType = ERTSDamageType::Kinetic;
			HunterData.ShellType = EWeaponShellType::Shell_APCR;
			HunterData.ShellTypes = {EWeaponShellType::Shell_APCR};
			HunterData.WeaponCalibre = 60;
			HunterData.TNTExplosiveGrams = 0;
			HunterData.BaseDamage = DamagePerMM * HunterData.WeaponCalibre * HunterDamageBonusMlt;
			HunterData.DamageFlux = DamageFluxPercentage;
			HunterData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(MediumAssaultCannonRange * HunterRangeMlt, 10);
			HunterData.ArmorPen = 150;
			HunterData.ArmorPenMaxRange = 140;
			HunterData.MagCapacity = 1;
			HunterData.ReloadSpeed = 6.f;
			HunterData.BaseCooldown = 1;
			HunterData.CooldownFlux = CooldownFluxPercentage;
			HunterData.Accuracy = 98;
			HunterData.ShrapnelRange = 0;
			HunterData.ShrapnelDamage = 0;
			HunterData.ShrapnelParticles = 0;
			HunterData.ShrapnelPen = 0;
			HunterData.ProjectileMovementSpeed = HighVelocityProjectileSpeed * HunterProjectileSpeedMlt;
			WeaponDataMap.Add(EWeaponName::E25_Hunter_60MM_APCR, HunterData);
		}

		// E25 Assault: a short 90mm firing HE only (Sd.Kfz. 250 Howitzer pattern): the stored pen is divided by
		// HE_ArmorPenMlt so the fired pen is 25; big HE splash (shrapnel range and damage x1.25).
		{
			constexpr float AssaultEffectiveArmorPen = 25.f;
			constexpr float AssaultEffectiveArmorPenMaxRange = 22.f;
			constexpr float AssaultShrapnelMlt = 1.25f;
			constexpr float AssaultProjectileSpeedMlt = 0.8f;
			FWeaponData AssaultData = {};
			AssaultData.WeaponName = EWeaponName::E25_Assault_90MM_HE;
			AssaultData.DamageType = ERTSDamageType::Kinetic;
			AssaultData.ShellType = EWeaponShellType::Shell_HE;
			AssaultData.ShellTypes = {EWeaponShellType::Shell_HE};
			AssaultData.WeaponCalibre = 90;
			AssaultData.TNTExplosiveGrams = 120;
			AssaultData.BaseDamage = DamagePerMM * AssaultData.WeaponCalibre
				+ AssaultData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
			AssaultData.DamageFlux = DamageFluxPercentage;
			AssaultData.Range = LightCannonRange;
			AssaultData.ArmorPen = AssaultEffectiveArmorPen / HE_ArmorPenMlt;
			AssaultData.ArmorPenMaxRange = AssaultEffectiveArmorPenMaxRange / HE_ArmorPenMlt;
			AssaultData.MagCapacity = 1;
			AssaultData.ReloadSpeed = 6.5f;
			AssaultData.BaseCooldown = 1;
			AssaultData.CooldownFlux = CooldownFluxPercentage;
			AssaultData.Accuracy = 74;
			AssaultData.ShrapnelRange = AssaultData.WeaponCalibre * ShrapnelRangePerMM * AssaultShrapnelMlt;
			AssaultData.ShrapnelDamage = AssaultData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram * AssaultShrapnelMlt;
			AssaultData.ShrapnelParticles = AssaultData.WeaponCalibre * ShrapnelAmountPerMM;
			AssaultData.ShrapnelPen = AssaultData.WeaponCalibre * ShrapnelPenPerMM;
			AssaultData.ProjectileMovementSpeed = BaseProjectileSpeed * AssaultProjectileSpeedMlt;
			WeaponDataMap.Add(EWeaponName::E25_Assault_90MM_HE, AssaultData);
		}

		// Tiger H1 Twin Gun: each gun is its own weapon with the KwK 40's stats, HEAT by default and HE selectable;
		// two guns, so each reloads slower than the KwK 40.
		if (const FWeaponData* const KwK40Data = WeaponDataMap.Find(EWeaponName::KwK40_L48_75MM))
		{
			constexpr float TwinGunReloadSpeed = 11.f;
			FWeaponData TwinGunData = *KwK40Data;
			TwinGunData.WeaponName = EWeaponName::KwK40_L48_75MM_HEAT_TigerTwin;
			TwinGunData.ShellType = EWeaponShellType::Shell_HEAT;
			TwinGunData.ShellTypes = {EWeaponShellType::Shell_HEAT, EWeaponShellType::Shell_HE};
			TwinGunData.ReloadSpeed = TwinGunReloadSpeed;
			WeaponDataMap.Add(EWeaponName::KwK40_L48_75MM_HEAT_TigerTwin, TwinGunData);
		}

		// Tiger Rail Bunker: the 80mm rail cannon scaled to 100mm, longer barrel (+10% range), slower reload.
		if (const FWeaponData* const RailGun80Data = WeaponDataMap.Find(EWeaponName::RailGun80MM))
		{
			using DeveloperSettings::GameBalance::Weapons::RailGun::RangeBonusPercentage;
			constexpr float BunkerRangeMlt = 1.1f;
			const float RailGunRangeMultiplier = 1.f + RangeBonusPercentage / 100.f;
			FWeaponData RailBunkerData = *RailGun80Data;
			RailBunkerData.WeaponName = EWeaponName::TigerRail_100MM_Railgun;
			RailBunkerData.WeaponCalibre = 100;
			RailBunkerData.BaseDamage = 440.f;
			RailBunkerData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
				MediumCannonRange * RailGunRangeMultiplier * BunkerRangeMlt, 10);
			RailBunkerData.ArmorPen = 460;
			RailBunkerData.ArmorPenMaxRange = 430;
			RailBunkerData.ReloadSpeed = 14.f;
			RailBunkerData.Accuracy = 92;
			RailBunkerData.ShrapnelRange = RailBunkerData.WeaponCalibre * ShrapnelRangePerMM;
			RailBunkerData.ShrapnelParticles = RailBunkerData.WeaponCalibre * ShrapnelAmountPerMM;
			RailBunkerData.ShrapnelPen = RailBunkerData.WeaponCalibre * ShrapnelPenPerMM;
			WeaponDataMap.Add(EWeaponName::TigerRail_100MM_Railgun, RailBunkerData);
		}

		// Tiger II Rocketeer: two twin 35mm mounts fired through one multi projectile weapon on 4 sockets, so all
		// stats are per projectile and one shot (one magazine round) fires all four barrels. Damage as the
		// T-34-AA twin 35mm (flak ammo bonus included).
		{
			constexpr float FlakCannonBonusDamageFactor = 1 +
				DeveloperSettings::GameBalance::Weapons::DamageBonusFlakAmmoPercentage / 100.f;
			FWeaponData QuadThirtyFiveData = {};
			QuadThirtyFiveData.WeaponName = EWeaponName::Ger_2xTwin35MM_TigerII;
			QuadThirtyFiveData.DamageType = ERTSDamageType::Kinetic;
			QuadThirtyFiveData.ShellType = EWeaponShellType::Shell_AP;
			QuadThirtyFiveData.ShellTypes = {EWeaponShellType::Shell_AP};
			QuadThirtyFiveData.WeaponCalibre = 35;
			QuadThirtyFiveData.TNTExplosiveGrams = 15.6f;
			QuadThirtyFiveData.BaseDamage = (DamagePerMM * QuadThirtyFiveData.WeaponCalibre
				+ QuadThirtyFiveData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams) * FlakCannonBonusDamageFactor;
			QuadThirtyFiveData.DamageFlux = DamageFluxPercentage;
			QuadThirtyFiveData.Range = MediumAssaultCannonRange;
			QuadThirtyFiveData.ArmorPen = 70;
			QuadThirtyFiveData.ArmorPenMaxRange = 58;
			QuadThirtyFiveData.MagCapacity = 8;
			QuadThirtyFiveData.ReloadSpeed = 6.f;
			// Not below the 0.4 s recoil take of the four barrels.
			QuadThirtyFiveData.BaseCooldown = 0.4f;
			QuadThirtyFiveData.CooldownFlux = CooldownFluxPercentage;
			QuadThirtyFiveData.Accuracy = 75;
			QuadThirtyFiveData.ShrapnelRange = QuadThirtyFiveData.WeaponCalibre * ShrapnelRangePerMM;
			QuadThirtyFiveData.ShrapnelDamage = QuadThirtyFiveData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
			QuadThirtyFiveData.ShrapnelParticles = QuadThirtyFiveData.WeaponCalibre * ShrapnelAmountPerMM;
			QuadThirtyFiveData.ShrapnelPen = QuadThirtyFiveData.WeaponCalibre * ShrapnelPenPerMM;
			QuadThirtyFiveData.ProjectileMovementSpeed = HighVelocityProjectileSpeed;
			WeaponDataMap.Add(EWeaponName::Ger_2xTwin35MM_TigerII, QuadThirtyFiveData);
		}

		// Maus AA: the Flak 37 as a Flak 41 (longer L/74 barrel: more range, pen and speed) with a 3-round magazine;
		// dual purpose, so APHE and HE.
		if (const FWeaponData* const Flak37Data = WeaponDataMap.Find(EWeaponName::Flak37_88MM))
		{
			constexpr float Flak41RangeMlt = 1.1f;
			constexpr float Flak41ProjectileSpeedMlt = 1.1f;
			constexpr int32 Flak41MagazineSize = 3;
			FWeaponData Flak41Data = *Flak37Data;
			Flak41Data.WeaponName = EWeaponName::Maus_AA_88MM_Flak;
			Flak41Data.ShellType = EWeaponShellType::Shell_APHE;
			Flak41Data.ShellTypes = {EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_HE};
			Flak41Data.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(HeavyCannonRange * Flak41RangeMlt, 10);
			Flak41Data.ArmorPen = 175;
			Flak41Data.ArmorPenMaxRange = 160;
			Flak41Data.MagCapacity = Flak41MagazineSize;
			Flak41Data.BaseCooldown = 1.2f;
			// The magazine change; the Reload_L / Reload_R anims are stretched to it.
			Flak41Data.ReloadSpeed = 15.f;
			Flak41Data.ProjectileMovementSpeed = HighVelocityProjectileSpeed * Flak41ProjectileSpeedMlt;
			WeaponDataMap.Add(EWeaponName::Maus_AA_88MM_Flak, Flak41Data);
		}
	}
}

void ACPPGameState::InitAllGameWeaponData()
{
	// Pen values equal to 100m - 500m war thunder wiki: https://wiki.warthunder.com/Panther_G
	// for mg we use the pen values in 100m
	//
	// reload time is set to the time of an aced crew.
	// turret rotation set to realistic aced crew.

	// Orchestrate category initializers; each adds to M_TPlayerWeaponDataHashMap
	InitAllGameLaserWeapons();
	InitAllGameFlameWeapons();
	InitAllGameBombWeapons();
	InitAllGameSmallArmsWeapons();
	InitAllGameMortarRocketWeapons();
	InitAllGameRailGunData();
	InitAllGameLightWeapons();
	InitAllGameMediumWeapons();
	InitAllGameHeavyWeapons();
	// Clones of entries above, so it runs after every category initializer.
	VariantBatchTwoWeapons::AddWeapons(M_TPlayerWeaponDataHashMap);
	// Batch 3 clones entries of the category initializers too (VariantBatchThreeWeaponData.cpp).
	VariantBatchThreeWeapons::AddWeapons(M_TPlayerWeaponDataHashMap);
	// Batch 4 (Wespe, Pz III M, Hetzer, JagdPanther) clones entries above (VariantBatchFourWeaponData.cpp).
	VariantBatchFourWeapons::AddWeapons(M_TPlayerWeaponDataHashMap);
	// Field modification kit weapons clone the batches above (FieldKitWeaponData.cpp).
	FieldKitWeapons::AddWeapons(M_TPlayerWeaponDataHashMap);
	// Strike and Breakthrough variants clone entries above (GermanFactionVariantWeaponData.cpp).
	GermanFactionVariantWeapons::AddWeapons(M_TPlayerWeaponDataHashMap);
	// The guns of the Soviet Shield rail base clone entries above (ShieldRailWeaponData.cpp).
	ShieldRailWeapons::AddWeapons(M_TPlayerWeaponDataHashMap);
	// The Purple Death's creatures clone entries above (PDUnitData.cpp).
	PDUnitData::AddWeapons(M_TPlayerWeaponDataHashMap);

	// Artillery splash bonus, after every initializer and clone so it applies exactly once per weapon.
	ApplyArtilleryAoeBonus();

	// Global projectile speed scale, after every initializer and clone so it applies exactly once per weapon.
	for (TPair<EWeaponName, FWeaponData>& WeaponEntry : M_TPlayerWeaponDataHashMap)
	{
		WeaponEntry.Value.ProjectileMovementSpeed *=
			DeveloperSettings::GamePlay::Projectile::GlobalProjectileSpeedMlt;
	}

	// Set the enemy weapons to the same base data.
	M_TEnemyWeaponDataHashMap = M_TPlayerWeaponDataHashMap;
}

void ACPPGameState::ApplyArtilleryAoeBonus()
{
	using DeveloperSettings::GameBalance::Weapons::ArtilleryShrapnelRangeMlt;
	using DeveloperSettings::GameBalance::Weapons::ArtilleryShrapnelVsInfantryMlt;
	// Indirect-fire howitzers, gun-howitzers and siege guns; mortars and rocket artillery keep MortarAOEMlt instead.
	static const EWeaponName ArtilleryWeapons[] = {
		EWeaponName::LeFH_18_105MM,
		EWeaponName::LeFH_18_105MM_TW,
		EWeaponName::LeFH_Radixite_200MM,
		EWeaponName::Radixite_150MM_GammaCannon,
		EWeaponName::sIG_33_150MM,
		EWeaponName::sFH18_150MM_TW,
		EWeaponName::sFH18_150MM_Bollwerk,
		EWeaponName::Stu_H_43_L_12_150MM,
		EWeaponName::Morser_18_210MM_TW,
		EWeaponName::M1938_122MM,
		EWeaponName::L_14_122MM_Arc,
		EWeaponName::T44_155MM_Howitzer,
		EWeaponName::ML20_152MM_TW,
		EWeaponName::Mortar_305MM_Millstone,
		EWeaponName::ML20_152MM_Pit,
		EWeaponName::B4_203MM_TW,
		EWeaponName::B4_203MM_Pit,
		EWeaponName::Rail_180MM,
		EWeaponName::E25_Howitzer_150MM_HE,
		EWeaponName::LeFH_18_105MM_Sdkfz251,
		// A rocket, but its warhead is the 21 cm Moerser shell and has to splash as far.
		EWeaponName::Rocket_210MM_Trommel,
		// Fired straight at the target, but with the shell and the splash of the howitzer they come from.
		EWeaponName::sIG_33_150MM_Direct,
		EWeaponName::StuH42_105MM,
	};
	for (const EWeaponName WeaponName : ArtilleryWeapons)
	{
		FWeaponData* const ArtilleryData = M_TPlayerWeaponDataHashMap.Find(WeaponName);
		if (not ArtilleryData)
		{
			RTSFunctionLibrary::ReportError(
				"ApplyArtilleryAoeBonus: artillery weapon missing from the weapon map: "
				+ Global_GetWeaponDisplayName(WeaponName));
			continue;
		}
		ArtilleryData->ShrapnelRange *= ArtilleryShrapnelRangeMlt;
		ArtilleryData->ShrapnelVsInfantryMlt = ArtilleryShrapnelVsInfantryMlt;
	}
}

void ACPPGameState::InitAllGameLaserWeapons()
{
	// -------------------------------------------------------------
	// --------------------- Laser Weapons -------------------------
	// -------------------------------------------------------------

	FWeaponData WeaponData;
	using DeveloperSettings::GameBalance::Weapons::DamagePerTNTEquivalentGrams;
	using DeveloperSettings::GameBalance::Weapons::DamageFluxPercentage;
	using DeveloperSettings::GameBalance::Weapons::CooldownFluxPercentage;
	using namespace DeveloperSettings::GameBalance::Weapons::LaserWeapons;


	// Range Settings.
	using DeveloperSettings::GameBalance::Ranges::MediumLaserWeaponRange;

	// Projectile Settings.
	using DeveloperSettings::GamePlay::Projectile::BaseProjectileSpeed;

	// Note: laser uses iterations (configurable in the BP that uses this weapon)
	WeaponData.WeaponName = EWeaponName::PzJagerLaser35;
	WeaponData.DamageType = ERTSDamageType::Laser;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE};
	WeaponData.WeaponCalibre = 35.f;
	WeaponData.TNTExplosiveGrams = 0;
	WeaponData.BaseDamage = Strahlkanone39BaseDamage * LaserWeaponDamageMlt;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = MediumLaserWeaponRange;
	WeaponData.ArmorPen = 0;
	WeaponData.ArmorPenMaxRange = 0;
	WeaponData.MagCapacity = 3;
	WeaponData.ReloadSpeed = 7.5f;
	WeaponData.BaseCooldown = 0.25;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 100;
	WeaponData.ShrapnelRange = 0;
	WeaponData.ShrapnelDamage = 0;
	WeaponData.ShrapnelParticles = 0;
	WeaponData.ShrapnelPen = 0;
	WeaponData.ProjectileMovementSpeed = 0;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::PzJagerLaser35, WeaponData);

	WeaponData.WeaponName = EWeaponName::Strahlkanone39;
	WeaponData.DamageType = ERTSDamageType::Laser;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE};
	WeaponData.WeaponCalibre = 50.f;
	WeaponData.TNTExplosiveGrams = 0;
	WeaponData.BaseDamage = Strahlkanone39BaseDamage * LaserWeaponDamageMlt;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = MediumLaserWeaponRange;
	WeaponData.ArmorPen = 0;
	WeaponData.ArmorPenMaxRange = 0;
	WeaponData.MagCapacity = 3;
	WeaponData.ReloadSpeed = 5;
	WeaponData.BaseCooldown = 0.25;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 100;
	WeaponData.ShrapnelRange = 0;
	WeaponData.ShrapnelDamage = 0;
	WeaponData.ShrapnelParticles = 0;
	WeaponData.ShrapnelPen = 0;
	WeaponData.ProjectileMovementSpeed = 0;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Strahlkanone39, WeaponData);

	WeaponData.WeaponName = EWeaponName::LB14;
	WeaponData.DamageType = ERTSDamageType::Laser;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE};
	WeaponData.WeaponCalibre = 30.f;
	WeaponData.TNTExplosiveGrams = 0;
	WeaponData.BaseDamage = LB14BaseDamage * LaserWeaponDamageMlt;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = MediumLaserWeaponRange;
	WeaponData.ArmorPen = 0;
	WeaponData.ArmorPenMaxRange = 0;
	WeaponData.MagCapacity = 3;
	WeaponData.ReloadSpeed = 2;
	WeaponData.BaseCooldown = 0.5;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 100;
	WeaponData.ShrapnelRange = 0;
	WeaponData.ShrapnelDamage = 0;
	WeaponData.ShrapnelParticles = 0;
	WeaponData.ShrapnelPen = 0;
	WeaponData.ProjectileMovementSpeed = 0;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::LB14, WeaponData);


	WeaponData.WeaponName = EWeaponName::SPEKTR_V;
	WeaponData.DamageType = ERTSDamageType::Laser;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE};
	WeaponData.WeaponCalibre = 30.f;
	WeaponData.TNTExplosiveGrams = 0;
	WeaponData.BaseDamage = SpektrVBaseDamage * LaserWeaponDamageMlt;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = MediumLaserWeaponRange;
	WeaponData.ArmorPen = 0;
	WeaponData.ArmorPenMaxRange = 0;
	WeaponData.MagCapacity = 3;
	WeaponData.ReloadSpeed = 2;
	WeaponData.BaseCooldown = 0.5;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 100;
	WeaponData.ShrapnelRange = 0;
	WeaponData.ShrapnelDamage = 0;
	WeaponData.ShrapnelParticles = 0;
	WeaponData.ShrapnelPen = 0;
	WeaponData.ProjectileMovementSpeed = 0;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::SPEKTR_V, WeaponData);

	WeaponData.WeaponName = EWeaponName::LightStorm;
	WeaponData.DamageType = ERTSDamageType::Laser;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE};
	WeaponData.WeaponCalibre = 30.f;
	WeaponData.TNTExplosiveGrams = 0;
	WeaponData.BaseDamage = LightStormBaseDamage * LaserWeaponDamageMlt;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = MediumLaserWeaponRange;
	WeaponData.ArmorPen = 0;
	WeaponData.ArmorPenMaxRange = 0;
	WeaponData.MagCapacity = 8;
	WeaponData.ReloadSpeed = 6;
	WeaponData.BaseCooldown = 0.1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 100;
	WeaponData.ShrapnelRange = 0;
	WeaponData.ShrapnelDamage = 0;
	WeaponData.ShrapnelParticles = 0;
	WeaponData.ShrapnelPen = 0;
	WeaponData.ProjectileMovementSpeed = 0;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::LightStorm, WeaponData);

	const float T34LuchDamage = Luch50LBaseDamage * LaserWeaponDamageMlt;
	const float LuchDamage = Luch85LBaseDamage * LaserWeaponDamageMlt;
	const float ZaryaDamage = Zarya100LBaseDamage * LaserWeaponDamageMlt;
	constexpr float JagdtigerSonnensturmBaseDamage = 48.f;

	WeaponData.WeaponName = EWeaponName::Luch_50L;
	WeaponData.DamageType = ERTSDamageType::Laser;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE};
	WeaponData.WeaponCalibre = 50.f;
	WeaponData.TNTExplosiveGrams = 0;
	WeaponData.BaseDamage = T34LuchDamage;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = MediumLaserWeaponRange;
	WeaponData.ArmorPen = 0;
	WeaponData.ArmorPenMaxRange = 0;
	WeaponData.MagCapacity = 3;
	WeaponData.ReloadSpeed = 5;
	WeaponData.BaseCooldown = 0.25;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 100;
	WeaponData.ShrapnelRange = 0;
	WeaponData.ShrapnelDamage = 0;
	WeaponData.ShrapnelParticles = 0;
	WeaponData.ShrapnelPen = 0;
	WeaponData.ProjectileMovementSpeed = 0;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Luch_50L, WeaponData);

	WeaponData.WeaponName = EWeaponName::Luch_85L;
	WeaponData.DamageType = ERTSDamageType::Laser;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE};
	WeaponData.WeaponCalibre = 85.f;
	WeaponData.TNTExplosiveGrams = 0;
	WeaponData.BaseDamage = LuchDamage;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = MediumLaserWeaponRange;
	WeaponData.ArmorPen = 0;
	WeaponData.ArmorPenMaxRange = 0;
	WeaponData.MagCapacity = 3;
	WeaponData.ReloadSpeed = 5;
	WeaponData.BaseCooldown = 0.25;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 100;
	WeaponData.ShrapnelRange = 0;
	WeaponData.ShrapnelDamage = 0;
	WeaponData.ShrapnelParticles = 0;
	WeaponData.ShrapnelPen = 0;
	WeaponData.ProjectileMovementSpeed = 0;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Luch_85L, WeaponData);

	WeaponData.WeaponName = EWeaponName::Zarya_100L;
	WeaponData.DamageType = ERTSDamageType::Laser;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE};
	WeaponData.WeaponCalibre = 100.f;
	WeaponData.TNTExplosiveGrams = 0;
	WeaponData.BaseDamage = ZaryaDamage;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = MediumLaserWeaponRange;
	WeaponData.ArmorPen = 0;
	WeaponData.ArmorPenMaxRange = 0;
	WeaponData.MagCapacity = 3;
	WeaponData.ReloadSpeed = 6;
	WeaponData.BaseCooldown = 0.25;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 100;
	WeaponData.ShrapnelRange = 0;
	WeaponData.ShrapnelDamage = 0;
	WeaponData.ShrapnelParticles = 0;
	WeaponData.ShrapnelPen = 0;
	WeaponData.ProjectileMovementSpeed = 0;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Zarya_100L, WeaponData);

	{
		// Director of Forge SU-122 "Rezak": one long beam that burns on one spot, then cools down.
		// TUNABLE, untested balance numbers. The damage ramp of the beam belongs to the laser settings of the turret.
		constexpr float RezakCalibreMM = 122.f;
		constexpr float RezakDamagePerHit = 10.f;
		constexpr float RezakReloadSeconds = 10.f;
		FWeaponData RezakData = WeaponData;
		RezakData.WeaponName = EWeaponName::Rezak_CuttingLaser;
		RezakData.WeaponCalibre = RezakCalibreMM;
		RezakData.BaseDamage = RezakDamagePerHit;
		RezakData.MagCapacity = 1;
		RezakData.ReloadSpeed = RezakReloadSeconds;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::Rezak_CuttingLaser, RezakData);
	}

	WeaponData.WeaponName = EWeaponName::JagdtigerSonnensturm128L;
	WeaponData.DamageType = ERTSDamageType::Laser;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE};
	WeaponData.WeaponCalibre = 128.f;
	WeaponData.TNTExplosiveGrams = 0;
	WeaponData.BaseDamage = JagdtigerSonnensturmBaseDamage * LaserWeaponDamageMlt;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = MediumLaserWeaponRange;
	WeaponData.ArmorPen = 0;
	WeaponData.ArmorPenMaxRange = 0;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 8;
	WeaponData.BaseCooldown = 0.25;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 100;
	WeaponData.ShrapnelRange = 0;
	WeaponData.ShrapnelDamage = 0;
	WeaponData.ShrapnelParticles = 0;
	WeaponData.ShrapnelPen = 0;
	WeaponData.ProjectileMovementSpeed = 0;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::JagdtigerSonnensturm128L, WeaponData);
}

void ACPPGameState::InitAllGameFlameWeapons()
{
	FWeaponData WeaponData;
	using DeveloperSettings::GameBalance::Weapons::DamageFluxPercentage;
	using DeveloperSettings::GameBalance::Weapons::CooldownFluxPercentage;
	using DeveloperSettings::GameBalance::Ranges::LightFlameRange;
	using DeveloperSettings::GameBalance::Ranges::MediumFlameRange;
	using DeveloperSettings::GameBalance::Weapons::FlameWeapons::FlameConeAngleUnit;
	constexpr float Is3FlameRangeMultiplier = 2.0f;
	constexpr float Is3FlameDamageMultiplier = 3.0f;


	WeaponData.WeaponName = EWeaponName::Ashmaker05;
	WeaponData.DamageType = ERTSDamageType::Fire;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 8.f;
	WeaponData.TNTExplosiveGrams = 0;
	WeaponData.BaseDamage = 20;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = LightFlameRange;
	WeaponData.ArmorPen = 0;
	WeaponData.ArmorPenMaxRange = 0;
	WeaponData.MagCapacity = 5;
	WeaponData.ReloadSpeed = 1.5;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 100;
	WeaponData.ShrapnelRange = 0;
	WeaponData.ShrapnelDamage = 0;
	WeaponData.ShrapnelParticles = 0;
	WeaponData.ShrapnelPen = 0;
	WeaponData.ProjectileMovementSpeed = 0;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Ashmaker05, WeaponData);

	WeaponData.WeaponName = EWeaponName::Flamm09;
	WeaponData.DamageType = ERTSDamageType::Fire;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 12.f;
	WeaponData.TNTExplosiveGrams = 0;
	WeaponData.BaseDamage = 25;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = LightFlameRange;
	WeaponData.ArmorPen = 0;
	WeaponData.ArmorPenMaxRange = 0;
	WeaponData.MagCapacity = 5;
	WeaponData.ReloadSpeed = 1.5;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 100;
	WeaponData.ShrapnelRange = 0;
	WeaponData.ShrapnelDamage = 0;
	WeaponData.ShrapnelParticles = 0;
	WeaponData.ShrapnelPen = 0;
	WeaponData.ProjectileMovementSpeed = 0;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Flamm09, WeaponData);


	WeaponData.WeaponName = EWeaponName::Ashmaker11;
	WeaponData.DamageType = ERTSDamageType::Fire;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 40.f;
	WeaponData.TNTExplosiveGrams = 0;
	WeaponData.BaseDamage = 18;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = MediumFlameRange;
	WeaponData.ArmorPen = 0;
	WeaponData.ArmorPenMaxRange = 0;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 2.25;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 100;
	WeaponData.ShrapnelRange = 0;
	WeaponData.ShrapnelDamage = 0;
	WeaponData.ShrapnelParticles = 0;
	WeaponData.ShrapnelPen = 0;
	WeaponData.ProjectileMovementSpeed = 0;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Ashmaker11, WeaponData);

	WeaponData.WeaponName = EWeaponName::Flamm15;
	WeaponData.DamageType = ERTSDamageType::Fire;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 50;
	WeaponData.TNTExplosiveGrams = 0;
	WeaponData.BaseDamage = 25;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = MediumFlameRange;
	WeaponData.ArmorPen = 0;
	WeaponData.ArmorPenMaxRange = 0;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 2.25;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 100;
	WeaponData.ShrapnelRange = 0;
	WeaponData.ShrapnelDamage = 0;
	WeaponData.ShrapnelParticles = 0;
	WeaponData.ShrapnelPen = 0;
	WeaponData.ProjectileMovementSpeed = 0;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Flamm15, WeaponData);

	{
		// Director of Forge T-28 "Domna": two of these on one tank, so each burns weaker than the T-28F's single flamer.
		// TUNABLE, untested balance numbers.
		constexpr float DomnaNozzleDamageMlt = 0.7f;
		FWeaponData DomnaData = WeaponData;
		DomnaData.WeaponName = EWeaponName::Flamm_Domna;
		DomnaData.BaseDamage *= DomnaNozzleDamageMlt;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::Flamm_Domna, DomnaData);

		// Director of Harvest T-28 "Cold Store": cold spray; Kinetic, because Fire damage would run the burn rules.
		constexpr float CryoSprayDamage = 5.f;
		FWeaponData CryoData = WeaponData;
		CryoData.WeaponName = EWeaponName::Cryo_ColdStore;
		CryoData.DamageType = ERTSDamageType::Kinetic;
		CryoData.BaseDamage = CryoSprayDamage;
		CryoData.Chill.ChillSeconds = 5.f;
		CryoData.Chill.VehicleSpeedMlt = 0.6f;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::Cryo_ColdStore, CryoData);
	}

	WeaponData.WeaponName = EWeaponName::FlammIS3;
	WeaponData.DamageType = ERTSDamageType::Fire;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 50;
	WeaponData.TNTExplosiveGrams = 0;
	WeaponData.BaseDamage = 25 * Is3FlameDamageMultiplier;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = MediumFlameRange * Is3FlameRangeMultiplier;
	WeaponData.ArmorPen = 0;
	WeaponData.ArmorPenMaxRange = 0;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 2.25;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 100;
	WeaponData.ShrapnelRange = 0;
	WeaponData.ShrapnelDamage = 0;
	WeaponData.ShrapnelParticles = 0;
	WeaponData.ShrapnelPen = 0;
	WeaponData.ProjectileMovementSpeed = 0;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::FlammIS3, WeaponData);

	FWeaponData Shrapnel;
	Shrapnel.WeaponName = EWeaponName::WallShrapnel;
	Shrapnel.DamageType = ERTSDamageType::Kinetic;
	Shrapnel.ShellType = EWeaponShellType::Shell_AP;
	Shrapnel.ShellTypes.AddUnique(Shrapnel.ShellType);
	Shrapnel.BaseDamage = 105.f;
	Shrapnel.Range = 2100.f;
	Shrapnel.Accuracy = 100;
	Shrapnel.MagCapacity = 1;
	Shrapnel.ReloadSpeed = 4.f;
	Shrapnel.BaseCooldown = .1f;
	M_TPlayerWeaponDataHashMap.Add(Shrapnel.WeaponName, Shrapnel);
	// The smaller passenger station has its own balance entry and never sets the host's range.
	FWeaponData RoofShrapnel = Shrapnel;
	RoofShrapnel.WeaponName = EWeaponName::RoofShrapnel;
	RoofShrapnel.Range = 1050.f;
	RoofShrapnel.BaseDamage = 38.f;
	RoofShrapnel.ReloadSpeed = 5.f;
	M_TPlayerWeaponDataHashMap.Add(RoofShrapnel.WeaponName, RoofShrapnel);
	// Twin roof cannon (King Tiger, Jagdpanther): longer reach; the two barrels fire in turn, so a volley every 2.5 s.
	// Placeholder balance, not yet agreed with the owner.
	FWeaponData HeavyRoofShrapnel = RoofShrapnel;
	HeavyRoofShrapnel.WeaponName = EWeaponName::HeavyRoofShrapnel;
	HeavyRoofShrapnel.Range = 1250.f;
	HeavyRoofShrapnel.ReloadSpeed = 2.5f;
	M_TPlayerWeaponDataHashMap.Add(HeavyRoofShrapnel.WeaponName, HeavyRoofShrapnel);

	// ROKS-3: Soviet backpack flamethrower; reaches a little further than the Flamm 15, slightly less damage.
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::ROKS3_Flamethrower;
	WeaponData.DamageType = ERTSDamageType::Fire;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 45.f;
	WeaponData.TNTExplosiveGrams = 0;
	WeaponData.BaseDamage = 23;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(MediumFlameRange * 1.15f, 5);
	WeaponData.ArmorPen = 0;
	WeaponData.ArmorPenMaxRange = 0;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 2.5;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 100;
	WeaponData.ShrapnelRange = 0;
	WeaponData.ShrapnelDamage = 0;
	WeaponData.ShrapnelParticles = 0;
	WeaponData.ShrapnelPen = 0;
	WeaponData.ProjectileMovementSpeed = 0;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::ROKS3_Flamethrower, WeaponData);
}

void ACPPGameState::InitAllGameBombWeapons()
{
	// -------------------------------------------------------------
	// --------------------- AIRCRAFT BOMBS ------------------------
	// -------------------------------------------------------------

	FWeaponData WeaponData;
	using DeveloperSettings::GameBalance::Weapons::DamagePerMM;
	using DeveloperSettings::GameBalance::Weapons::DamagePerTNTEquivalentGrams;
	using DeveloperSettings::GameBalance::Weapons::DamageFluxPercentage;
	using DeveloperSettings::GameBalance::Weapons::CooldownFluxPercentage;

	// Shrapnel settings.
	using DeveloperSettings::GameBalance::Weapons::ShrapnelAmountPerMM;
	using DeveloperSettings::GameBalance::Weapons::ShrapnelRangePerMM;
	using DeveloperSettings::GameBalance::Weapons::ShrapnelPenPerMM;
	using DeveloperSettings::GameBalance::Weapons::ShrapnelDamagePerTNTGram;

	// Projectile Settings.
	using DeveloperSettings::GamePlay::Projectile::HighVelocityProjectileSpeed;

	// Range Settings.
	using DeveloperSettings::GameBalance::Ranges::HeavyCannonRange;


	// ======================================================
	// Balance functions for bomb weapon data
	// Designers can adjust these to tweak scaling behavior.
	// ======================================================

	/** Weapon calibre scales roughly with explosive mass.
	 *  Adjust divisor to make weapons "thicker" or "thinner".
	 */
	auto GetWeaponCalibre = [](int TNTGrams)
	{
		return TNTGrams / 10;
	};

	/** Armor penetration grows sub-linearly with TNT mass.
	 *  Adjust multiplier or power to make bombs pierce more/less armor.
	 */
	auto GetArmorPen = [](int TNTGrams)
	{
		return static_cast<int>(100 * pow(TNTGrams / 250.0, 0.75));
	};

	/** Shrapnel range = direct function of explosive mass.
	 *  Adjust multiplier to make fragments reach further/shorter.
	 */
	auto GetShrapnelRange = [](int TNTGrams)
	{
		return TNTGrams;
	};

	/** Shrapnel particles scale ~20% of TNT grams.
	 *  Adjust ratio to make bombs fragment more/less.
	 */
	auto GetShrapnelParticles = [](int TNTGrams)
	{
		return TNTGrams / 15;
	};

	/** Shrapnel penetration tied to calibre.
	 *  Adjust multiplier to make fragments penetrate more/less armor.
	 */
	auto GetShrapnelPen = [&](int TNTGrams)
	{
		int calibre = GetWeaponCalibre(TNTGrams);
		return calibre * 5 * ShrapnelPenPerMM;
	};


	/** Reload speed increases slightly with bomb size.
	 *  Adjust divisor to slow/speed up heavy bomb reloads.
	 */
	auto GetReloadSpeed = [](int TNTGrams)
	{
		return 8 + (TNTGrams / 1000);
	};

	/** Accuracy drops slightly with bomb size.
	 *  Adjust rate to make larger bombs harder/easier to aim.
	 */
	auto GetAccuracy = [](int TNTGrams)
	{
		int penalty = TNTGrams / 1000 * 5;
		return std::max(70, 90 - penalty);
	};
	
	// Bomb splash is scaled up from the per-bomb base values: 3.5x damage over a 1.35x wider radius.
	const float BombAOEDmgMlt = 3.5f;
	const float BombAOERangeMlt = 1.35f;

	// ======================================================
	// Bomb weapon data declarations
	// ======================================================

	WeaponData.WeaponName = EWeaponName::Bomb_250Gr;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE};
	WeaponData.WeaponCalibre = GetWeaponCalibre(250);
	WeaponData.TNTExplosiveGrams = 250;
	WeaponData.BaseDamage = 300;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = HeavyCannonRange;
	WeaponData.ArmorPen = GetArmorPen(250);
	WeaponData.ArmorPenMaxRange = WeaponData.ArmorPen;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = GetReloadSpeed(250);
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = GetAccuracy(250);
	WeaponData.ShrapnelRange = 500 * BombAOERangeMlt;
	WeaponData.ShrapnelDamage = 110 * BombAOEDmgMlt;
	WeaponData.ShrapnelParticles = GetShrapnelParticles(250);
	WeaponData.ShrapnelPen = 60;
	WeaponData.ProjectileMovementSpeed = HighVelocityProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Bomb_250Gr, WeaponData);

	WeaponData.WeaponName = EWeaponName::Bomb_500Gr;
	WeaponData.WeaponCalibre = GetWeaponCalibre(500);
	WeaponData.TNTExplosiveGrams = 500;
	WeaponData.BaseDamage = 500;
	WeaponData.ArmorPen = GetArmorPen(500);
	WeaponData.ArmorPenMaxRange = WeaponData.ArmorPen;
	WeaponData.ReloadSpeed = GetReloadSpeed(500);
	WeaponData.Accuracy = GetAccuracy(500);
	WeaponData.ShrapnelRange = 800 * BombAOERangeMlt;
	WeaponData.ShrapnelDamage = 200 * BombAOEDmgMlt;
	WeaponData.ShrapnelParticles = GetShrapnelParticles(500);
	WeaponData.ShrapnelPen = 70;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Bomb_500Gr, WeaponData);

	WeaponData.WeaponName = EWeaponName::Bomb_400Gr;
	WeaponData.WeaponCalibre = GetWeaponCalibre(400);
	WeaponData.TNTExplosiveGrams = 400;
	WeaponData.BaseDamage = 400;
	WeaponData.ArmorPen = GetArmorPen(400);
	WeaponData.ArmorPenMaxRange = WeaponData.ArmorPen;
	WeaponData.ReloadSpeed = GetReloadSpeed(400);
	WeaponData.Accuracy = GetAccuracy(400);
	WeaponData.ShrapnelRange = 600 * BombAOERangeMlt;
	WeaponData.ShrapnelDamage = 180 * BombAOEDmgMlt;
	WeaponData.ShrapnelParticles = GetShrapnelParticles(400);
	WeaponData.ShrapnelPen = 70;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Bomb_400Gr, WeaponData);

	WeaponData.WeaponName = EWeaponName::Bomb_1000Gr;
	WeaponData.WeaponCalibre = GetWeaponCalibre(1000);
	WeaponData.TNTExplosiveGrams = 1000;
	WeaponData.BaseDamage = 1000;
	WeaponData.ArmorPen = GetArmorPen(1000);
	WeaponData.ArmorPenMaxRange = WeaponData.ArmorPen;
	WeaponData.ReloadSpeed = GetReloadSpeed(1000);
	WeaponData.Accuracy = GetAccuracy(1000);
	WeaponData.ShrapnelRange = 1500 * BombAOERangeMlt;
	WeaponData.ShrapnelDamage = 400 * BombAOEDmgMlt;
	WeaponData.ShrapnelParticles = GetShrapnelParticles(1000);
	WeaponData.ShrapnelPen = 70;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Bomb_1000Gr, WeaponData);

	WeaponData.WeaponName = EWeaponName::BombRocket_700Gr;
	WeaponData.WeaponCalibre = GetWeaponCalibre(700);
	WeaponData.TNTExplosiveGrams = 700;
	WeaponData.BaseDamage = 850;
	WeaponData.ArmorPen = GetArmorPen(700);
	WeaponData.ArmorPenMaxRange = WeaponData.ArmorPen;
	WeaponData.ReloadSpeed = GetReloadSpeed(700);
	WeaponData.Accuracy = GetAccuracy(700);
	WeaponData.ShrapnelRange = 1100 * BombAOERangeMlt;
	WeaponData.ShrapnelDamage = 250 * BombAOEDmgMlt;
	WeaponData.ShrapnelParticles = GetShrapnelParticles(700);
	WeaponData.ShrapnelPen = 70;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::BombRocket_700Gr, WeaponData);

	WeaponData.WeaponName = EWeaponName::BombRocket_800Gr;
	WeaponData.WeaponCalibre = GetWeaponCalibre(800);
	WeaponData.TNTExplosiveGrams = 800;
	WeaponData.BaseDamage = 900;
	WeaponData.ArmorPen = GetArmorPen(800);
	WeaponData.ArmorPenMaxRange = WeaponData.ArmorPen;
	WeaponData.ReloadSpeed = GetReloadSpeed(800);
	WeaponData.Accuracy = GetAccuracy(800);
	WeaponData.ShrapnelRange = 1000 * BombAOERangeMlt;
	WeaponData.ShrapnelDamage = 300 * BombAOEDmgMlt;
	WeaponData.ShrapnelParticles = GetShrapnelParticles(800);
	WeaponData.ShrapnelPen = 70;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::BombRocket_800Gr, WeaponData);

	WeaponData.WeaponName = EWeaponName::BombRocket_1500Gr;
	WeaponData.WeaponCalibre = GetWeaponCalibre(1500);
	WeaponData.TNTExplosiveGrams = 1500;
	WeaponData.BaseDamage = 1500;
	WeaponData.ArmorPen = GetArmorPen(1500);
	WeaponData.ArmorPenMaxRange = WeaponData.ArmorPen;
	WeaponData.ReloadSpeed = GetReloadSpeed(1500);
	WeaponData.Accuracy = GetAccuracy(1500);
	WeaponData.ShrapnelRange = 1800 * BombAOERangeMlt;
	WeaponData.ShrapnelDamage = 600 * BombAOEDmgMlt;
	WeaponData.ShrapnelParticles = GetShrapnelParticles(1500);
	WeaponData.ShrapnelPen = 95;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::BombRocket_1500Gr, WeaponData);

	WeaponData.WeaponName = EWeaponName::BombRocket_2000Gr;
	WeaponData.WeaponCalibre = GetWeaponCalibre(2000);
	WeaponData.TNTExplosiveGrams = 2000;
	WeaponData.BaseDamage = 2000;
	WeaponData.ArmorPen = GetArmorPen(2000);
	WeaponData.ArmorPenMaxRange = WeaponData.ArmorPen;
	WeaponData.ReloadSpeed = GetReloadSpeed(2000);
	WeaponData.Accuracy = GetAccuracy(2000);
	WeaponData.ShrapnelRange = 1800 * BombAOERangeMlt;
	WeaponData.ShrapnelDamage = 1000 * BombAOEDmgMlt;
	WeaponData.ShrapnelParticles = GetShrapnelParticles(2000);
	WeaponData.ShrapnelPen = GetShrapnelPen(2000);
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::BombRocket_2000Gr, WeaponData);

	WeaponData.WeaponName = EWeaponName::BombRocket_3000Gr;
	WeaponData.WeaponCalibre = GetWeaponCalibre(3000);
	WeaponData.TNTExplosiveGrams = 3000;
	WeaponData.BaseDamage = 2500;
	WeaponData.ArmorPen = GetArmorPen(3000);
	WeaponData.ArmorPenMaxRange = WeaponData.ArmorPen;
	WeaponData.ReloadSpeed = GetReloadSpeed(3000);
	WeaponData.Accuracy = GetAccuracy(3000);
	WeaponData.ShrapnelRange = 2500 * BombAOERangeMlt;
	WeaponData.ShrapnelDamage = 1000 * BombAOEDmgMlt;
	WeaponData.ShrapnelParticles = GetShrapnelParticles(3000);
	WeaponData.ShrapnelPen = GetShrapnelPen(3000);
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::BombRocket_3000Gr, WeaponData);

	WeaponData.WeaponName = EWeaponName::BombRocket_5000Gr;
	WeaponData.WeaponCalibre = GetWeaponCalibre(5000);
	WeaponData.TNTExplosiveGrams = 5000;
	WeaponData.BaseDamage = 5000;
	WeaponData.ArmorPen = GetArmorPen(5000);
	WeaponData.ArmorPenMaxRange = WeaponData.ArmorPen;
	WeaponData.ReloadSpeed = GetReloadSpeed(5000);
	WeaponData.Accuracy = GetAccuracy(5000);
	WeaponData.ShrapnelRange = 3000 * BombAOERangeMlt;
	WeaponData.ShrapnelDamage = 1500 * BombAOEDmgMlt;
	WeaponData.ShrapnelParticles = GetShrapnelParticles(5000);
	WeaponData.ShrapnelPen = GetShrapnelPen(5000);
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::BombRocket_5000Gr, WeaponData);
}

void ACPPGameState::InitAllGameMortarRocketWeapons()
{
	FWeaponData WeaponData;
	using DeveloperSettings::GameBalance::Weapons::DamagePerMM;
	using DeveloperSettings::GameBalance::Weapons::DamagePerTNTEquivalentGrams;
	using DeveloperSettings::GameBalance::Weapons::GetCannonDamageTNTGrams;
	using DeveloperSettings::GameBalance::Weapons::DamageFluxPercentage;
	using DeveloperSettings::GameBalance::Weapons::CooldownFluxPercentage;

	// Shrapnel settings.
	using DeveloperSettings::GameBalance::Weapons::ShrapnelAmountPerMM;
	using DeveloperSettings::GameBalance::Weapons::ShrapnelRangePerMM;
	using DeveloperSettings::GameBalance::Weapons::ShrapnelPenPerMM;
	using DeveloperSettings::GameBalance::Weapons::ShrapnelDamagePerTNTGram;
	using DeveloperSettings::GameBalance::Weapons::MortarAOEMlt;

	// Projectile settings.
	using DeveloperSettings::GamePlay::Projectile::BaseProjectileSpeed;
	using DeveloperSettings::GamePlay::Projectile::HEProjectileSpeed;

	constexpr float PanzerSchreckTntPerMM = 55.f / 88.f;
	constexpr float PanzerSchreckArmorPenPerMM = 150.f / 88.f;
	constexpr float PanzerSchreckArmorPenMaxRangePerMM = 100.f / 88.f;
	constexpr float PanzerwerferProjectileSpeedMultiplier = 0.9f;

	// Mortar 40mm (HE)
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::Mortar_40MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_HE;
	WeaponData.ShellTypes = { EWeaponShellType::Shell_HE };
	WeaponData.WeaponCalibre = 40;
	WeaponData.TNTExplosiveGrams = 60 / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_TNTExplosiveGramsMlt;
	WeaponData.BaseDamage = (DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams) /  DeveloperSettings::GameBalance::Weapons::Projectiles::HE_DamageMlt;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
		DeveloperSettings::GameBalance::Ranges::MediumArtilleryRange, 100);
	WeaponData.ArmorPen = (DeveloperSettings::GameBalance::Weapons::Mortars::MortarArmorPenPerMM * WeaponData.WeaponCalibre)
		/ DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
	WeaponData.ArmorPenMaxRange = (DeveloperSettings::GameBalance::Weapons::Mortars::MortarArmorPenPerMM * WeaponData.WeaponCalibre)
		/ DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
	WeaponData.MagCapacity = 4;
	WeaponData.ReloadSpeed = 10.f;
	WeaponData.BaseCooldown = 1.f;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = DeveloperSettings::GameBalance::Weapons::MortarAccuracy;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM * MortarAOEMlt;
	WeaponData.ShrapnelDamage = 1.45*WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram
		/ DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelRangeMlt;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM
		/ DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelParticlesMlt;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM
		/ DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelPenMlt;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Mortar_40MM, WeaponData);

	// Mortar 120mm (HE)
	WeaponData.WeaponName = EWeaponName::Mortar_120MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_HE;
	WeaponData.ShellTypes = { EWeaponShellType::Shell_HE };
	WeaponData.WeaponCalibre = 120;
	WeaponData.TNTExplosiveGrams = 100 / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_TNTExplosiveGramsMlt;
	WeaponData.BaseDamage = (DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams) /  DeveloperSettings::GameBalance::Weapons::Projectiles::HE_DamageMlt;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
		DeveloperSettings::GameBalance::Ranges::MediumArtilleryRange, 100);
	WeaponData.ArmorPen = (DeveloperSettings::GameBalance::Weapons::Mortars::MortarArmorPenPerMM * WeaponData.WeaponCalibre)
		/ DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
	WeaponData.ArmorPenMaxRange = (DeveloperSettings::GameBalance::Weapons::Mortars::MortarArmorPenPerMM * WeaponData.WeaponCalibre)
		/ DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
	WeaponData.MagCapacity = 1.f;
	WeaponData.ReloadSpeed = 12.f;
	WeaponData.BaseCooldown = 1.f;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = DeveloperSettings::GameBalance::Weapons::MortarAccuracy - 2;
	WeaponData.ShrapnelRange = (WeaponData.WeaponCalibre * ShrapnelRangePerMM * MortarAOEMlt) / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelRangeMlt;
	WeaponData.ShrapnelDamage = 1.45* WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelDamageMlt;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelParticlesMlt;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = HEProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Mortar_120MM, WeaponData);

	WeaponData.WeaponName = EWeaponName::Mortar_120MM_TW;
	WeaponData.MagCapacity = 3;
	WeaponData.BaseCooldown = 1.f;
	WeaponData.ReloadSpeed = 14.f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Mortar_120MM_TW, WeaponData);

	// Jagdpanzer IV/70 Siege: 100mm HE siege mortar, the Mortar 120mm formulas scaled to 100mm.
	// HE is applied when firing, so TNT, damage, pen and shrapnel are divided by the HE multipliers here.
	{
		using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_TNTExplosiveGramsMlt;
		using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_DamageMlt;
		using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
		using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelRangeMlt;
		using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelDamageMlt;
		using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelParticlesMlt;
		constexpr float SiegeMortarTntGrams = 90.f;
		constexpr float SiegeMortarFiredDamage = 300.f;
		constexpr float SiegeMortarShrapnelDamageMlt = 1.45f;
		constexpr float SiegeMortarReloadSpeed = 11.5f;
		FWeaponData SiegeMortarData = {};
		SiegeMortarData.WeaponName = EWeaponName::Mortar_100MM_JPzIVSiege;
		SiegeMortarData.DamageType = ERTSDamageType::Kinetic;
		SiegeMortarData.ShellType = EWeaponShellType::Shell_HE;
		SiegeMortarData.ShellTypes = {EWeaponShellType::Shell_HE};
		SiegeMortarData.WeaponCalibre = 100;
		SiegeMortarData.TNTExplosiveGrams = SiegeMortarTntGrams / HE_TNTExplosiveGramsMlt;
		SiegeMortarData.BaseDamage = SiegeMortarFiredDamage / HE_DamageMlt;
		SiegeMortarData.DamageFlux = DamageFluxPercentage;
		SiegeMortarData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
			DeveloperSettings::GameBalance::Ranges::MediumArtilleryRange, 100);
		SiegeMortarData.ArmorPen = (DeveloperSettings::GameBalance::Weapons::Mortars::MortarArmorPenPerMM
			* SiegeMortarData.WeaponCalibre) / HE_ArmorPenMlt;
		SiegeMortarData.ArmorPenMaxRange = SiegeMortarData.ArmorPen;
		SiegeMortarData.MagCapacity = 1;
		SiegeMortarData.ReloadSpeed = SiegeMortarReloadSpeed;
		SiegeMortarData.BaseCooldown = 1.f;
		SiegeMortarData.CooldownFlux = CooldownFluxPercentage;
		SiegeMortarData.Accuracy = DeveloperSettings::GameBalance::Weapons::MortarAccuracy;
		SiegeMortarData.ShrapnelRange = (SiegeMortarData.WeaponCalibre * ShrapnelRangePerMM * MortarAOEMlt)
			/ HE_ShrapnelRangeMlt;
		SiegeMortarData.ShrapnelDamage = SiegeMortarShrapnelDamageMlt * SiegeMortarData.TNTExplosiveGrams
			* ShrapnelDamagePerTNTGram / HE_ShrapnelDamageMlt;
		SiegeMortarData.ShrapnelParticles = SiegeMortarData.WeaponCalibre * ShrapnelAmountPerMM / HE_ShrapnelParticlesMlt;
		SiegeMortarData.ShrapnelPen = SiegeMortarData.WeaponCalibre * ShrapnelPenPerMM;
		SiegeMortarData.ProjectileMovementSpeed = HEProjectileSpeed;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::Mortar_100MM_JPzIVSiege, SiegeMortarData);
	}

	// Mortar 80mm (HE)
	WeaponData.WeaponName = EWeaponName::Mortar_80MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_HE;
	WeaponData.ShellTypes = { EWeaponShellType::Shell_HE };
	WeaponData.WeaponCalibre = 80;
	WeaponData.TNTExplosiveGrams = 80 / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_TNTExplosiveGramsMlt;
	WeaponData.BaseDamage = (DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams) /  DeveloperSettings::GameBalance::Weapons::Projectiles::HE_DamageMlt;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
		DeveloperSettings::GameBalance::Ranges::LightArtilleryRange, 100);
	WeaponData.ArmorPen = (DeveloperSettings::GameBalance::Weapons::Mortars::MortarArmorPenPerMM * WeaponData.WeaponCalibre)
		/ DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
	WeaponData.ArmorPenMaxRange = (DeveloperSettings::GameBalance::Weapons::Mortars::MortarArmorPenPerMM * WeaponData.WeaponCalibre)
		/ DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
	WeaponData.MagCapacity = 1.f;
	WeaponData.ReloadSpeed = 10.f;
	WeaponData.BaseCooldown = 1.f;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = DeveloperSettings::GameBalance::Weapons::MortarAccuracy;
	WeaponData.ShrapnelRange = (WeaponData.WeaponCalibre * ShrapnelRangePerMM * MortarAOEMlt) / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelRangeMlt;
	WeaponData.ShrapnelDamage = 1.45*WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelDamageMlt;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelParticlesMlt;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = HEProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Mortar_80MM, WeaponData);

	WeaponData.WeaponName = EWeaponName::Mortar_80MM_TW;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Mortar_80MM_TW, WeaponData);

	// https://old-wiki.warthunder.com/Brummbar
	WeaponData.WeaponName = EWeaponName::RW61_Mortar_380MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_HE;
	WeaponData.ShellTypes = { EWeaponShellType::Shell_HE };
	WeaponData.WeaponCalibre = 380;
	WeaponData.TNTExplosiveGrams = 3400;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ GetCannonDamageTNTGrams(WeaponData.TNTExplosiveGrams) * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
		DeveloperSettings::GameBalance::Ranges::LightArtilleryRange * 1.33, 100);
	// He is the only shell used for this gun but the projectile multiplies with this factor so we neutralize it.
	WeaponData.ArmorPen = 320 / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
	WeaponData.ArmorPenMaxRange = 320 / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 30.f;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 80;
	WeaponData.ShrapnelRange = 700;
	WeaponData.ShrapnelDamage = 800;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM * 2;
	WeaponData.ShrapnelPen = 82;
	WeaponData.ProjectileMovementSpeed = HEProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::RW61_Mortar_380MM, WeaponData);

	// Panzerwerfer small (40mm rocket, HEAT)
	WeaponData.WeaponName = EWeaponName::Panzerwerfer_Small;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_HEAT;
	WeaponData.ShellTypes = { EWeaponShellType::Shell_HEAT };
	WeaponData.WeaponCalibre = 40;
	WeaponData.TNTExplosiveGrams = PanzerSchreckTntPerMM * WeaponData.WeaponCalibre;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = DeveloperSettings::GameBalance::Ranges::LightArtilleryRange;
	WeaponData.ArmorPen = (PanzerSchreckArmorPenPerMM * WeaponData.WeaponCalibre)
		/ DeveloperSettings::GameBalance::Weapons::Projectiles::HEAT_ArmorPenMlt;
	WeaponData.ArmorPenMaxRange = (PanzerSchreckArmorPenMaxRangePerMM * WeaponData.WeaponCalibre)
		/ DeveloperSettings::GameBalance::Weapons::Projectiles::HEAT_ArmorPenMlt;
	WeaponData.MagCapacity = 10;
	WeaponData.ReloadSpeed = 10.f;
	WeaponData.BaseCooldown = 0.5f;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 20.f;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * PanzerwerferProjectileSpeedMultiplier;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Panzerwerfer_Small, WeaponData);

	// Mounted on top of the skdfz 140 rocket barrage vehicle.
	WeaponData.WeaponName = EWeaponName::Rocket_30mm;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_HEAT;
	WeaponData.ShellTypes = { EWeaponShellType::Shell_HEAT };
	WeaponData.WeaponCalibre = 30;
	WeaponData.TNTExplosiveGrams = PanzerSchreckTntPerMM * WeaponData.WeaponCalibre;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = DeveloperSettings::GameBalance::Ranges::LightArtilleryRange;
	WeaponData.ArmorPen = (PanzerSchreckArmorPenPerMM * WeaponData.WeaponCalibre)
		/ DeveloperSettings::GameBalance::Weapons::Projectiles::HEAT_ArmorPenMlt;
	WeaponData.ArmorPenMaxRange = (PanzerSchreckArmorPenMaxRangePerMM * WeaponData.WeaponCalibre)
		/ DeveloperSettings::GameBalance::Weapons::Projectiles::HEAT_ArmorPenMlt;
	WeaponData.MagCapacity = 9;
	WeaponData.ReloadSpeed = 15.f;
	WeaponData.BaseCooldown = 0.5f;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 33.f;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * PanzerwerferProjectileSpeedMultiplier;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Rocket_30mm, WeaponData);

	// Used on panzer IV rocket; has 3 rockets on top of the turret.
	WeaponData.WeaponName = EWeaponName::Rocket_50mm;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_HEAT;
	WeaponData.ShellTypes = { EWeaponShellType::Shell_HEAT };
	WeaponData.WeaponCalibre = 50;
	WeaponData.TNTExplosiveGrams = PanzerSchreckTntPerMM * WeaponData.WeaponCalibre + 40.f;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = DeveloperSettings::GameBalance::Ranges::LightArtilleryRange;
	WeaponData.ArmorPen = (PanzerSchreckArmorPenPerMM * WeaponData.WeaponCalibre)
		/ DeveloperSettings::GameBalance::Weapons::Projectiles::HEAT_ArmorPenMlt;
	WeaponData.ArmorPenMaxRange = (PanzerSchreckArmorPenMaxRangePerMM * WeaponData.WeaponCalibre)
		/ DeveloperSettings::GameBalance::Weapons::Projectiles::HEAT_ArmorPenMlt;
	WeaponData.MagCapacity = 3;
	WeaponData.ReloadSpeed = 15.f;
	WeaponData.BaseCooldown = 2.f;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 33.f;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * PanzerwerferProjectileSpeedMultiplier;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Rocket_50mm, WeaponData);

	// Dyakonov rifle grenade launcher: 41mm VKG-40 HE grenades lobbed from a Mosin cup discharger.
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::Dyakonov_RGL_41MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_HE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_HE};
	WeaponData.WeaponCalibre = 41;
	WeaponData.TNTExplosiveGrams = 50;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
		DeveloperSettings::GameBalance::Ranges::LightArtilleryRange, 100);
	WeaponData.ArmorPen = (DeveloperSettings::GameBalance::Weapons::Mortars::MortarArmorPenPerMM * WeaponData.WeaponCalibre)
		/ DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
	WeaponData.ArmorPenMaxRange = WeaponData.ArmorPen;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 5.f;
	WeaponData.BaseCooldown = 1.f;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = DeveloperSettings::GameBalance::Weapons::MortarAccuracy + 15;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM * MortarAOEMlt;
	WeaponData.ShrapnelDamage = 5 + WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram
		/ DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelRangeMlt;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM
		/ DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelParticlesMlt;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM
		/ DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelPenMlt;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Dyakonov_RGL_41MM, WeaponData);

	// Ampulomet M1941: 125mm incendiary ampoules (KS liquid); fire damage with a wide splash, no armour penetration.
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::Ampulomet_125MM;
	WeaponData.DamageType = ERTSDamageType::Fire;
	WeaponData.ShellType = EWeaponShellType::Shell_Fire;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_Fire};
	WeaponData.WeaponCalibre = 125;
	WeaponData.TNTExplosiveGrams = 0;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre * 0.6f
		+ DeveloperSettings::GameBalance::Weapons::DamagePerMM_FireProjectileBonus * WeaponData.WeaponCalibre;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
		DeveloperSettings::GameBalance::Ranges::MediumCannonRange, 100);
	WeaponData.ArmorPen = 15;
	WeaponData.ArmorPenMaxRange = 15;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 6.f;
	WeaponData.BaseCooldown = 1.f;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	// A direct-fire launcher: the Bazooka's accuracy, so the ampoules do not scatter past their target.
	constexpr int32 AmpulometAccuracy = 70;
	WeaponData.Accuracy = AmpulometAccuracy;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM * MortarAOEMlt;
	WeaponData.ShrapnelDamage = 15;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = 0;
	// Fired straight at its target like the Bazooka and Panzerschreck rockets, so it flies as fast as they do.
	constexpr float AmpulometProjectileSpeedMlt = 0.9f;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * AmpulometProjectileSpeedMlt;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Ampulomet_125MM, WeaponData);

	// BM-13 Katyusha: sixteen M-13 132mm HE rockets rippled off the rails (the Nebelwerfer / Panzerwerfer rocket
	// family, but HE instead of HEAT). Each rocket is a heavy mortar bomb: more blast and splash than the 120mm mortar,
	// with the mortar AOE multiplier for a wide shrapnel ring. Area fire: low accuracy, long reload of the whole rack.
	// HE is applied when firing, so TNT, damage, pen and shrapnel are divided by the HE multipliers here
	// (Jagdpanzer IV/70 Siege pattern) and the fired rocket carries the plain formulas.
	{
		using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_TNTExplosiveGramsMlt;
		using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_DamageMlt;
		using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
		using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelRangeMlt;
		using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelDamageMlt;
		using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelParticlesMlt;
		constexpr int32 KatyushaCalibre = 132;
		// Game-scale warhead of the rocket/mortar family (the 120mm mortar fires 100 g), not the real 4.9 kg.
		constexpr float KatyushaFiredTntGrams = 300.f;
		constexpr float KatyushaShrapnelDamageMlt = 1.45f;
		// The real BM-13 carried 16 rockets; one per launch socket.
		constexpr int32 KatyushaMagCapacity = 16;
		// Ripple fire: a full salvo leaves the rails in about seven seconds.
		constexpr float KatyushaRippleCooldown = 0.45f;
		// Reloading sixteen rails by hand takes the crew a long time.
		constexpr float KatyushaReloadSpeed = 35.f;
		// Area fire: about the howitzers' spread (they use 24-26).
		constexpr int32 KatyushaAccuracy = 22;
		FWeaponData KatyushaData = {};
		KatyushaData.WeaponName = EWeaponName::Katyusha_M13_132MM;
		KatyushaData.DamageType = ERTSDamageType::Kinetic;
		KatyushaData.ShellType = EWeaponShellType::Shell_HE;
		KatyushaData.ShellTypes = {EWeaponShellType::Shell_HE};
		KatyushaData.WeaponCalibre = KatyushaCalibre;
		KatyushaData.TNTExplosiveGrams = KatyushaFiredTntGrams / HE_TNTExplosiveGramsMlt;
		KatyushaData.BaseDamage = (DamagePerMM * KatyushaData.WeaponCalibre
			+ KatyushaData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams) / HE_DamageMlt;
		KatyushaData.DamageFlux = DamageFluxPercentage;
		// Between the Nebelwerfer (medium artillery) and the T-44/155 howitzer (howitzer artillery).
		KatyushaData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
			DeveloperSettings::GameBalance::Ranges::HeavyArtilleryRange, 100);
		KatyushaData.ArmorPen = (DeveloperSettings::GameBalance::Weapons::Mortars::MortarArmorPenPerMM
			* KatyushaData.WeaponCalibre) / HE_ArmorPenMlt;
		KatyushaData.ArmorPenMaxRange = KatyushaData.ArmorPen;
		KatyushaData.MagCapacity = KatyushaMagCapacity;
		KatyushaData.ReloadSpeed = KatyushaReloadSpeed;
		KatyushaData.BaseCooldown = KatyushaRippleCooldown;
		KatyushaData.CooldownFlux = CooldownFluxPercentage;
		KatyushaData.Accuracy = KatyushaAccuracy;
		KatyushaData.ShrapnelRange = (KatyushaData.WeaponCalibre * ShrapnelRangePerMM * MortarAOEMlt)
			/ HE_ShrapnelRangeMlt;
		KatyushaData.ShrapnelDamage = KatyushaShrapnelDamageMlt * KatyushaData.TNTExplosiveGrams
			* ShrapnelDamagePerTNTGram / HE_ShrapnelDamageMlt;
		KatyushaData.ShrapnelParticles = KatyushaData.WeaponCalibre * ShrapnelAmountPerMM / HE_ShrapnelParticlesMlt;
		KatyushaData.ShrapnelPen = KatyushaData.WeaponCalibre * ShrapnelPenPerMM;
		// The rocket family speed (Panzerwerfer); the rail rocket state solves its own arc speed from this.
		KatyushaData.ProjectileMovementSpeed = BaseProjectileSpeed * PanzerwerferProjectileSpeedMultiplier;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::Katyusha_M13_132MM, KatyushaData);
	}
}



void ACPPGameState::InitAllGameSmallArmsWeapons()
{
	// ---------------- Small arms: all weapons with calibre < 20mm ----------------

	FWeaponData WeaponData;
	using DeveloperSettings::GameBalance::Weapons::DamagePerMM;
	using DeveloperSettings::GameBalance::Weapons::DamagePerTNTEquivalentGrams;
	using DeveloperSettings::GameBalance::Weapons::DamageFluxPercentage;
	using DeveloperSettings::GameBalance::Weapons::CooldownFluxPercentage;
	using DeveloperSettings::GameBalance::Weapons::BaseTankMGReloadTime;

	// Small arms settings
	constexpr float SmallArmsDamageMlt = DeveloperSettings::GameBalance::Weapons::DamageBonusSmallArmsMlt;
	constexpr float SniperDamage = DeveloperSettings::GameBalance::Weapons::SniperDamage;

	// Shrapnel settings.
	using DeveloperSettings::GameBalance::Weapons::ShrapnelAmountPerMM;
	using DeveloperSettings::GameBalance::Weapons::ShrapnelRangePerMM;
	using DeveloperSettings::GameBalance::Weapons::ShrapnelPenPerMM;
	using DeveloperSettings::GameBalance::Weapons::ShrapnelDamagePerTNTGram;

	using namespace DeveloperSettings::GameBalance::Weapons::SmallArmsAccuracy;
	// Projectile Settings.
	using DeveloperSettings::GamePlay::Projectile::BaseProjectileSpeed;
	// weapon cooldown multipliers
	using DeveloperSettings::GameBalance::Weapons::SmallArmsCooldownMlt;
	using DeveloperSettings::GameBalance::Weapons::SmallArmsCooldownFluxMlt;

	// Range Settings.
	using DeveloperSettings::GameBalance::Ranges::BasicSmallArmsRange;
	using DeveloperSettings::GameBalance::Ranges::SmallArmsRifleRange;

	// Order used for every weapon below:
	// WeaponName, ShellType, ShellTypes, WeaponCalibre, TNTExplosiveGrams,
	// BaseDamage, DamageFlux, Range, ArmorPen, ArmorPenMaxRange,
	// MagCapacity, ReloadSpeed, BaseCooldown, CooldownFlux, Accuracy,
	// ShrapnelRange, ShrapnelDamage, ShrapnelParticles, ShrapnelPen,
	// ProjectileMovementSpeed

	auto SetSmallArmsCooldown = [](FWeaponData& Data, float BaseCooldown)
	{
		Data.BaseCooldown = BaseCooldown * SmallArmsCooldownMlt;
		Data.CooldownFlux = CooldownFluxPercentage * SmallArmsCooldownFluxMlt;
	};

	// FG-42
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::FG_42_7_92MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 8.f;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = SmallArmsDamageMlt * DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf( BasicSmallArmsRange* 1.33, 10);
	WeaponData.ArmorPen = 10.f;
	WeaponData.ArmorPenMaxRange = 8.f;
	WeaponData.MagCapacity = 20;
	WeaponData.ReloadSpeed = 4.f;
	SetSmallArmsCooldown(WeaponData, 0.25f);
	WeaponData.Accuracy = SmgAccuracy + 20.f;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::FG_42_7_92MM, WeaponData);

	// STG44
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::STG44_7_92MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 8.f;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = SmallArmsDamageMlt * DamagePerMM * WeaponData.WeaponCalibre;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf( BasicSmallArmsRange* 1.15, 10);
	WeaponData.ArmorPen = 12.f;
	WeaponData.ArmorPenMaxRange = 8.f;
	WeaponData.MagCapacity = 30;
	WeaponData.ReloadSpeed = 5.f;
	SetSmallArmsCooldown(WeaponData, 0.6f);
	WeaponData.Accuracy = SmgAccuracy + 10.f;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 1.1f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::STG44_7_92MM, WeaponData);

	// Ripper Gun
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::RipperGun_7_62MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 8.f;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = SmallArmsDamageMlt * DamagePerMM * WeaponData.WeaponCalibre;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = BasicSmallArmsRange;
	WeaponData.ArmorPen = 12.f;
	WeaponData.ArmorPenMaxRange = 8.f;
	WeaponData.MagCapacity = 50;
	WeaponData.ReloadSpeed = 4.f;
	SetSmallArmsCooldown(WeaponData, 0.2f);
	WeaponData.Accuracy = SmgAccuracy;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 1.1f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::RipperGun_7_62MM, WeaponData);

	// SVT-40
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::SVT_40_7_62MM;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 8.f;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = SmallArmsDamageMlt * DamagePerMM * WeaponData.WeaponCalibre;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = BasicSmallArmsRange;
	WeaponData.ArmorPen = 12.f;
	WeaponData.ArmorPenMaxRange = 8.f;
	WeaponData.MagCapacity = 10;
	WeaponData.ReloadSpeed = 5.f;
	SetSmallArmsCooldown(WeaponData, 0.8f);
	WeaponData.Accuracy = SmgAccuracy + 15.f;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 1.1f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::SVT_40_7_62MM, WeaponData);

	// PTRS-41 anti-tank rifle (14.5mm) — KEEP ORIGINAL COOLDOWN
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::PTRS_41_14_5MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 14.5f;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre + 10.f;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = BasicSmallArmsRange;
	WeaponData.ArmorPen = 53.f;
	WeaponData.ArmorPenMaxRange = 45.f;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 4.f;
	WeaponData.BaseCooldown = 1.f;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	// Low accuracy to make it worse vs infantry.
	WeaponData.Accuracy = RifleAccuracy - 30.f;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::PTRS_41_14_5MM, WeaponData);
	WeaponData.WeaponName = EWeaponName::PTRS_41_14_5MM;


	// M920 special AT rifle.
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::M920_AtSniper;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 14.5f;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre + 15.f;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = BasicSmallArmsRange;
	WeaponData.ArmorPen = 120.f;
	WeaponData.ArmorPenMaxRange = 110.f;
	WeaponData.MagCapacity = 10;
	WeaponData.ReloadSpeed = 6.f;
	SetSmallArmsCooldown(WeaponData, 1.67f);
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	// Low accuracy to make it worse vs infantry.
	WeaponData.Accuracy = SniperAccuracy - 20.f;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::M920_AtSniper, WeaponData);

	WeaponData.WeaponName = EWeaponName::PTRS_X_Tishina;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 14.5f;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre + 10.f;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = BasicSmallArmsRange;
	WeaponData.ArmorPen = 120.f;
	WeaponData.ArmorPenMaxRange = 95.f;
	WeaponData.MagCapacity = 8;
	WeaponData.ReloadSpeed = 4.f;
	WeaponData.BaseCooldown = 1.f;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = RifleAccuracy + 10;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::PTRS_X_Tishina, WeaponData);

	WeaponData.WeaponName = EWeaponName::PTRS_50MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {
		EWeaponShellType::Shell_APHE,
	};
	WeaponData.WeaponCalibre = 50;
	WeaponData.TNTExplosiveGrams = 23;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
		SmallArmsRifleRange + 500 * DeveloperSettings::GameBalance::Ranges::DirectFireRangeMlt, 5);
	WeaponData.ArmorPen = 143;
	WeaponData.ArmorPenMaxRange = 130;
	WeaponData.MagCapacity = 3;
	WeaponData.ReloadSpeed = 4.f;
	WeaponData.BaseCooldown = 3;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 75;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::PTRS_50MM, WeaponData);

	// Kar 98k
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::Kar_98k;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 8.f;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = SmallArmsDamageMlt * DamagePerMM * WeaponData.WeaponCalibre + 10.f;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = SmallArmsRifleRange;
	WeaponData.ArmorPen = 14.f;
	WeaponData.ArmorPenMaxRange = 11.f;
	WeaponData.MagCapacity = 5;
	WeaponData.ReloadSpeed = 6.f;
	SetSmallArmsCooldown(WeaponData, 1.5f);
	WeaponData.Accuracy = RifleAccuracy;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 1.2f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Kar_98k, WeaponData);

	// Kar Sniper
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::Kar_Sniper;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 8.f;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = SniperDamage;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = DeveloperSettings::GameBalance::Ranges::SmallArmsSniperRange;
	WeaponData.ArmorPen = 14.f;
	WeaponData.ArmorPenMaxRange = 11.f;
	WeaponData.MagCapacity = 5;
	WeaponData.ReloadSpeed = 6.f;
	SetSmallArmsCooldown(WeaponData, 1.5f);
	WeaponData.Accuracy = SniperAccuracy;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 1.2f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Kar_Sniper, WeaponData);

	// Mosin Sniper
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::Mosin_Snip;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 8.f;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = SniperDamage;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = SmallArmsRifleRange;
	WeaponData.ArmorPen = 14.f;
	WeaponData.ArmorPenMaxRange = 11.f;
	WeaponData.MagCapacity = 5;
	WeaponData.ReloadSpeed = 6.f;
	SetSmallArmsCooldown(WeaponData, 1.5f);
	WeaponData.Accuracy = SniperAccuracy;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 1.2f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Mosin_Snip, WeaponData);

	// SKS 
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::SKS;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 8.f;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = SmallArmsDamageMlt * DamagePerMM * WeaponData.WeaponCalibre + 20.f;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf( SmallArmsRifleRange * 1.1, 10);
	WeaponData.ArmorPen = 18.f;
	WeaponData.ArmorPenMaxRange = 15.f;
	WeaponData.MagCapacity = 10;
	WeaponData.ReloadSpeed = 6.f;
	SetSmallArmsCooldown(WeaponData, 1.5f);
	WeaponData.Accuracy = RifleAccuracy + 15;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 1.2f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::SKS, WeaponData);

	// Mosin
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::Mosin;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 8.f;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = SmallArmsDamageMlt * DamagePerMM * WeaponData.WeaponCalibre + 10.f;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = SmallArmsRifleRange;
	WeaponData.ArmorPen = 14.f;
	WeaponData.ArmorPenMaxRange = 11.f;
	WeaponData.MagCapacity = 5;
	WeaponData.ReloadSpeed = 6.f;
	SetSmallArmsCooldown(WeaponData, 1.5f);
	WeaponData.Accuracy = RifleAccuracy;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 1.2f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Mosin, WeaponData);

	// Mauser
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::Mauser;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 8.f;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = SmallArmsDamageMlt * DamagePerMM * WeaponData.WeaponCalibre - 5.f;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = BasicSmallArmsRange;
	WeaponData.ArmorPen = 9.f;
	WeaponData.ArmorPenMaxRange = 6.f;
	WeaponData.MagCapacity = 10;
	WeaponData.ReloadSpeed = 3.f;
	SetSmallArmsCooldown(WeaponData, 0.25f);
	WeaponData.Accuracy = 50.f;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 0.9f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Mauser, WeaponData);

	// M1895 Nagant
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::M1895_Nagant;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 8.f;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = SmallArmsDamageMlt * DamagePerMM * WeaponData.WeaponCalibre - 5.f;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf( SmallArmsRifleRange * 1.1, 10);
	WeaponData.ArmorPen = 9.f;
	WeaponData.ArmorPenMaxRange = 6.f;
	WeaponData.MagCapacity = 7;
	WeaponData.ReloadSpeed = 3.f;
	SetSmallArmsCooldown(WeaponData, 1.5f);
	WeaponData.Accuracy = 50.f;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 0.9f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::M1895_Nagant, WeaponData);

	// MP40
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::MP40;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 9.f;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = SmallArmsDamageMlt * DamagePerMM * WeaponData.WeaponCalibre - 5.f;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = BasicSmallArmsRange;
	WeaponData.ArmorPen = 9.f;
	WeaponData.ArmorPenMaxRange = 6.f;
	WeaponData.MagCapacity = 32;
	WeaponData.ReloadSpeed = 4.f;
	SetSmallArmsCooldown(WeaponData, 0.6f);
	WeaponData.Accuracy = SmgAccuracy;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::MP40, WeaponData);

	// Older loadouts still reference this ID. Keep its upgrades independent of the current entry.
	WeaponData.WeaponName = EWeaponName::MP40_9MM;
	M_TPlayerWeaponDataHashMap.Add(WeaponData.WeaponName, WeaponData);

	// Blyskawica: the MP40's numbers, a little less accurate because it is built in a cellar.
	constexpr float BlyskawicaAccuracyLoss = 5.f;
	FWeaponData BlyskawicaData = WeaponData;
	BlyskawicaData.WeaponName = EWeaponName::Blyskawica_9MM;
	BlyskawicaData.Accuracy = SmgAccuracy - BlyskawicaAccuracyLoss;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Blyskawica_9MM, BlyskawicaData);

	// MP46
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::MP46;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 9.f;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = SmallArmsDamageMlt * DamagePerMM * WeaponData.WeaponCalibre + 4;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf( BasicSmallArmsRange* 1.33, 10);
	WeaponData.ArmorPen = 11.f;
	WeaponData.ArmorPenMaxRange = 9.f;
	WeaponData.MagCapacity = 40;
	WeaponData.ReloadSpeed = 4.f;
	SetSmallArmsCooldown(WeaponData, 0.6f);
	WeaponData.Accuracy = SmgAccuracy;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::MP46, WeaponData);

	// Fedorov Avtomat
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::Fedrov_Avtomat;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 9.f;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = SmallArmsDamageMlt * DamagePerMM * WeaponData.WeaponCalibre - 5.f;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = BasicSmallArmsRange;
	WeaponData.ArmorPen = 9.f;
	WeaponData.ArmorPenMaxRange = 6.f;
	WeaponData.MagCapacity = 25;
	WeaponData.ReloadSpeed = 4.f;
	SetSmallArmsCooldown(WeaponData, 0.6f);
	WeaponData.Accuracy = SmgAccuracy + 10;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Fedrov_Avtomat, WeaponData);

	// pps-43
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::PPS_43_7_62MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 8;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = SmallArmsDamageMlt * DamagePerMM * WeaponData.WeaponCalibre + 3.f;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = BasicSmallArmsRange;
	WeaponData.ArmorPen = 10.f;
	WeaponData.ArmorPenMaxRange = 8.f;
	WeaponData.MagCapacity = 30;
	WeaponData.ReloadSpeed = 3.5f;
	SetSmallArmsCooldown(WeaponData, 0.6f);
	WeaponData.Accuracy = SmgAccuracy + 15;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::PPS_43_7_62MM, WeaponData);
	// PPSh-41
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::PPSh_41_7_62MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 8;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = SmallArmsDamageMlt * DamagePerMM * WeaponData.WeaponCalibre - 5.f;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = BasicSmallArmsRange;
	WeaponData.ArmorPen = 9.f;
	WeaponData.ArmorPenMaxRange = 6.f;
	WeaponData.MagCapacity = 71;
	WeaponData.ReloadSpeed = 7.f;
	SetSmallArmsCooldown(WeaponData, 0.6f);
	WeaponData.Accuracy = SmgAccuracy;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::PPSh_41_7_62MM, WeaponData);

	// MG-34 — KEEP ORIGINAL
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::MG_34;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 8.f;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = SmallArmsDamageMlt * DamagePerMM * WeaponData.WeaponCalibre;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf( BasicSmallArmsRange* 1.2, 10);
	WeaponData.ArmorPen = 12.f;
	WeaponData.ArmorPenMaxRange = 8.f;
	WeaponData.MagCapacity = 50;
	WeaponData.ReloadSpeed = 6.f;
	WeaponData.BaseCooldown = 0.4f;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = HMGAccuracy;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 0.9f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::MG_34, WeaponData);

	// MG-15 — KEEP ORIGINAL
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::MG_15;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 8.f;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = SmallArmsDamageMlt * DamagePerMM * WeaponData.WeaponCalibre;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = BasicSmallArmsRange;
	WeaponData.ArmorPen = 12.f;
	WeaponData.ArmorPenMaxRange = 8.f;
	WeaponData.MagCapacity = 500;
	WeaponData.ReloadSpeed = 6.f;
	WeaponData.BaseCooldown = 0.4f;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = HMGAccuracy;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 0.9f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::MG_15, WeaponData);

	// T-26 hull MG — KEEP ORIGINAL
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::T26_Mg;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 7.6f;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = 7.f * DamagePerMM;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = BasicSmallArmsRange;
	WeaponData.ArmorPen = 13.f;
	WeaponData.ArmorPenMaxRange = 7.f;
	WeaponData.MagCapacity = 80;
	WeaponData.ReloadSpeed = BaseTankMGReloadTime;
	WeaponData.BaseCooldown = 1.5f;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = HMGAccuracy;
	WeaponData.ShrapnelRange = 0.f;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = 0.f;
	WeaponData.ShrapnelPen = 0.f;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 0.9f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::T26_Mg, WeaponData);

	// DShK 12.7mm — KEEP ORIGINAL
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::DShk_12_7MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 12.7f;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = 13.f * DamagePerMM;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf( BasicSmallArmsRange* 1.2, 10);
	WeaponData.ArmorPen = 27.f;
	WeaponData.ArmorPenMaxRange = 20.f;
	WeaponData.MagCapacity = 200;
	WeaponData.ReloadSpeed = 6.f;
	WeaponData.BaseCooldown = 3.f;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = HMGAccuracy - 10.f;
	WeaponData.ShrapnelRange = 0.f;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = 0.f;
	WeaponData.ShrapnelPen = 0.f;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::DShk_12_7MM, WeaponData);

	// Maxim M1910 7.62mm: the Maxim team weapon's gun. The DShK's belt and fire rhythm (the team weapon was set up
	// with it) with a rifle-calibre round: less damage and penetration per bullet.
	WeaponData.WeaponName = EWeaponName::Maxim_M1910_7_62MM_TW;
	WeaponData.WeaponCalibre = 7.62f;
	WeaponData.BaseDamage = 8.f * DamagePerMM;
	WeaponData.ArmorPen = 13.f;
	WeaponData.ArmorPenMaxRange = 7.f;
	WeaponData.MagCapacity = 250;
	WeaponData.Accuracy = HMGAccuracy;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Maxim_M1910_7_62MM_TW, WeaponData);

	// German tank MG 7.6mm — KEEP ORIGINAL
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::Ger_TankMG_7_6MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 7.6f;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = WeaponData.WeaponCalibre * DamagePerMM;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = BasicSmallArmsRange;
	WeaponData.ArmorPen = 12.f;
	WeaponData.ArmorPenMaxRange = 12.f;
	WeaponData.MagCapacity = 100;
	WeaponData.ReloadSpeed = BaseTankMGReloadTime;
	WeaponData.BaseCooldown = 3.f;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = HMGAccuracy;
	WeaponData.ShrapnelRange = 0.f;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = 0.f;
	WeaponData.ShrapnelPen = 0.f;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Ger_TankMG_7_6MM, WeaponData);

	WeaponData.WeaponName = EWeaponName::Ger_TankMG_34B;
	WeaponData.BaseCooldown = 2.f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Ger_TankMG_34B, WeaponData);
	
	
	WeaponData.WeaponName = EWeaponName::Ger_TankMG_13;
	WeaponData.MagCapacity = 100;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Ger_TankMG_13, WeaponData);

	// MG 42 on the field mounts (HQ MG, twin MG42 pit, comm centre MG42 nests, hatch gunner kit). The turret BPs fire
	// it in SingleBurst mode to match S_FireWeapon_MG42_Long, which plays once per burst: its four waves hold 43-48
	// rounds 0.048 s apart (~1250 rpm) over 2.1-2.4 s. 42 rounds 0.048 s apart = 1.97 s of fire, which stays inside
	// the shortest wave even with the 10% cooldown flux applied to the round spacing. The 3.7 s cooldown starts after
	// the last round, so a burst lands every ~5.7 s (~70 damage/s, owner pick 2026-12-02) and the 2.5 s sound never
	// overlaps itself. 5 bursts per belt; the 6 s reload matches the pit loader's ammo-box drill.
	WeaponData.WeaponName = EWeaponName::Ger_PitMG42_7_92MM;
	WeaponData.WeaponCalibre = 7.92f;
	WeaponData.BaseDamage = WeaponData.WeaponCalibre * DamagePerMM;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(BasicSmallArmsRange * 1.1, 10);
	WeaponData.ArmorPen = 13.f;
	WeaponData.ArmorPenMaxRange = 10.f;
	WeaponData.MagCapacity = 210;
	WeaponData.ReloadSpeed = 6.f;
	WeaponData.BaseCooldown = 3.7f;
	WeaponData.Accuracy = HMGAccuracy;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Ger_PitMG42_7_92MM, WeaponData);

	// Hull and coaxial MG 42s use the HQ belt and balance, with their own identifier for upgrades and UI.
	WeaponData.WeaponName = EWeaponName::Ger_TankMG_42;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Ger_TankMG_42, WeaponData);

	// Korovin M1941: 7.62 Tokarev SMG with a 35-round box magazine; slower cyclic rate than the PPSh, steadier.
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::Korovin_M1941_7_62MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 8;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = SmallArmsDamageMlt * DamagePerMM * WeaponData.WeaponCalibre;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = BasicSmallArmsRange;
	WeaponData.ArmorPen = 10.f;
	WeaponData.ArmorPenMaxRange = 7.f;
	WeaponData.MagCapacity = 35;
	WeaponData.ReloadSpeed = 4.f;
	SetSmallArmsCooldown(WeaponData, 0.6f);
	WeaponData.Accuracy = SmgAccuracy + 12;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Korovin_M1941_7_62MM, WeaponData);

	// DS-39: belt-fed heavy machine gun; longer belt and range than the MG 34, heavier to reload.
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::DS39_7_62MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 8.f;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = SmallArmsDamageMlt * DamagePerMM * WeaponData.WeaponCalibre;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(BasicSmallArmsRange * 1.25, 10);
	WeaponData.ArmorPen = 13.f;
	WeaponData.ArmorPenMaxRange = 9.f;
	WeaponData.MagCapacity = 75;
	WeaponData.ReloadSpeed = 7.5f;
	WeaponData.BaseCooldown = 0.4f;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = HMGAccuracy + 5;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::DS39_7_62MM, WeaponData);

	// Use the adjacent Soviet squad MG preset for this legacy card instead of the generic fallback.
	WeaponData.WeaponName = EWeaponName::DP_28_7_62MM;
	M_TPlayerWeaponDataHashMap.Add(WeaponData.WeaponName, WeaponData);
}

void ACPPGameState::InitAllGameRailGunData()
{
	FWeaponData WeaponData;
	using DeveloperSettings::GameBalance::Weapons::DamagePerMM;
	using DeveloperSettings::GameBalance::Weapons::DamagePerTNTEquivalentGrams;
	using DeveloperSettings::GameBalance::Weapons::DamageFluxPercentage;
	using DeveloperSettings::GameBalance::Weapons::CooldownFluxPercentage;
	using DeveloperSettings::GameBalance::Weapons::ShrapnelAmountPerMM;
	using DeveloperSettings::GameBalance::Weapons::ShrapnelRangePerMM;
	using DeveloperSettings::GameBalance::Weapons::ShrapnelPenPerMM;
	using namespace DeveloperSettings::GameBalance::Weapons::RailGun;
	using DeveloperSettings::GameBalance::Ranges::LightCannonRange;
	using DeveloperSettings::GameBalance::Ranges::MediumCannonRange;
	using DeveloperSettings::GameBalance::Ranges::BasicSmallArmsRange;
	using DeveloperSettings::GamePlay::Projectile::BaseProjectileSpeed;

	const float RailGunRangeMultiplier = 1.f + RangeBonusPercentage / 100.f;

	// Handheld railgun
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::GerRailGun30MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_Railgun;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_Railgun};
	WeaponData.WeaponCalibre = 30;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = 140.f;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = MediumCannonRange * RailGunRangeMultiplier;
	WeaponData.ArmorPen = 240.f;
	WeaponData.ArmorPenMaxRange = 212.f;
	WeaponData.MagCapacity = 3;
	WeaponData.ReloadSpeed = 10.f;
	WeaponData.BaseCooldown = 2.f;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 85;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::GerRailGun30MM, WeaponData);

	// Pz 38(t) railgun cannon.
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::GerRailgun20MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_Railgun;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_Railgun};
	WeaponData.WeaponCalibre = 20;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = 120.f;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = LightCannonRange * RailGunRangeMultiplier;
	WeaponData.ArmorPen = 150.f;
	WeaponData.ArmorPenMaxRange = 134.f;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 6.5f;
	WeaponData.BaseCooldown = 11.f;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 85;
	WeaponData.ShrapnelRange = 0.f;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = 0;
	WeaponData.ShrapnelPen = 0.f;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::GerRailgun20MM, WeaponData);

	// Pz 38(t) Railgun Sniper: APCR-only rail rifle. Pen and damage are base values; APCR multiplies pen and
	// projectile speed up and damage down when firing: the best pen of its class, with little falloff, for a slow reload.
	{
		constexpr float SniperFiredDamage = 100.f;
		constexpr float SniperRange = 5900.f * DeveloperSettings::GameBalance::Ranges::DirectFireRangeMlt;
		FWeaponData RailSniperData = {};
		RailSniperData.WeaponName = EWeaponName::GerRailSniper20MM;
		RailSniperData.DamageType = ERTSDamageType::Kinetic;
		RailSniperData.ShellType = EWeaponShellType::Shell_APCR;
		RailSniperData.ShellTypes = {EWeaponShellType::Shell_APCR};
		// Stays at 20mm so the >= 20mm behaviour and tech rules keep applying.
		RailSniperData.WeaponCalibre = 20;
		RailSniperData.TNTExplosiveGrams = 0.f;
		RailSniperData.BaseDamage = SniperFiredDamage / DeveloperSettings::GameBalance::Weapons::Projectiles::APCR_DamageMlt;
		RailSniperData.DamageFlux = DamageFluxPercentage;
		RailSniperData.Range = SniperRange;
		RailSniperData.ArmorPen = 150.f;
		RailSniperData.ArmorPenMaxRange = 140.f;
		RailSniperData.MagCapacity = 1;
		RailSniperData.ReloadSpeed = 12.f;
		RailSniperData.BaseCooldown = 11.f;
		RailSniperData.CooldownFlux = CooldownFluxPercentage;
		RailSniperData.Accuracy = 95;
		RailSniperData.ShrapnelRange = 0.f;
		RailSniperData.ShrapnelDamage = 0.f;
		RailSniperData.ShrapnelParticles = 0;
		RailSniperData.ShrapnelPen = 0.f;
		RailSniperData.ProjectileMovementSpeed = BaseProjectileSpeed;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::GerRailSniper20MM, RailSniperData);
	}

	// Handheld railgun with radixite rounds.
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::RailGunY;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_Railgun;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_Railgun};
	WeaponData.WeaponCalibre = 40;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre * DamageBonusMlt;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = BasicSmallArmsRange;
	WeaponData.ArmorPen = 190.f;
	WeaponData.ArmorPenMaxRange = 170.f;
	WeaponData.MagCapacity = 2;
	WeaponData.ReloadSpeed = 4.5f;
	WeaponData.BaseCooldown = 2.2f;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 88;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::RailGunY, WeaponData);

	// 50MM railgun.
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::RailGun50MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_Railgun;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_Railgun};
	WeaponData.WeaponCalibre = 50;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre * DamageBonusMlt;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = MediumCannonRange * RailGunRangeMultiplier;
	WeaponData.ArmorPen = 260.f;
	WeaponData.ArmorPenMaxRange = 240.f;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 10.f;
	WeaponData.BaseCooldown = 2.5f;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 88;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::RailGun50MM, WeaponData);

	// 80MM railgun.
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::RailGun80MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_Railgun;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_Railgun};
	WeaponData.WeaponCalibre = 80;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = 360.f;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = MediumCannonRange * RailGunRangeMultiplier;
	WeaponData.ArmorPen = 380.f;
	WeaponData.ArmorPenMaxRange = 350.f;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 12.f;
	WeaponData.BaseCooldown = 3.0f;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 90;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::RailGun80MM, WeaponData);

	// Prototype coilgun: handheld electromagnetic rifle. The weapon blueprint sets a charge-up time on the railgun
	// state; that time is added to the cooldown at init, so the base cooldown here is the time between charges.
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::ProtoCoilgun_20MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_Railgun;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_Railgun};
	WeaponData.WeaponCalibre = 20;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre * DamageBonusMlt;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = MediumCannonRange * RailGunRangeMultiplier;
	WeaponData.ArmorPen = 135.f;
	WeaponData.ArmorPenMaxRange = 120.f;
	WeaponData.MagCapacity = 5;
	WeaponData.ReloadSpeed = 9.f;
	WeaponData.BaseCooldown = 1.f;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 90;
	WeaponData.ShrapnelRange = 0.f;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = 0;
	WeaponData.ShrapnelPen = 0.f;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 1.2f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::ProtoCoilgun_20MM, WeaponData);
}

void ACPPGameState::InitAllGameLightWeapons()
{
	// ---------------- Light: 20mm–49mm (inclusive) ----------------

	FWeaponData WeaponData;
	using DeveloperSettings::GameBalance::Weapons::DamagePerMM;
	using DeveloperSettings::GameBalance::Weapons::DamagePerTNTEquivalentGrams;
	using DeveloperSettings::GameBalance::Weapons::DamageFluxPercentage;
	using DeveloperSettings::GameBalance::Weapons::CooldownFluxPercentage;

	constexpr float FlakCannonBonusDamageFactor = 1 +
		DeveloperSettings::GameBalance::Weapons::DamageBonusFlakAmmoPercentage / 100.f;

	// Shrapnel settings.
	using DeveloperSettings::GameBalance::Weapons::ShrapnelAmountPerMM;
	using DeveloperSettings::GameBalance::Weapons::ShrapnelRangePerMM;
	using DeveloperSettings::GameBalance::Weapons::ShrapnelPenPerMM;
	using DeveloperSettings::GameBalance::Weapons::ShrapnelDamagePerTNTGram;
	using DeveloperSettings::GameBalance::Weapons::MortarAOEMlt;

	// Projectile Settings.
	using DeveloperSettings::GamePlay::Projectile::BaseProjectileSpeed;
	using DeveloperSettings::GamePlay::Projectile::HighVelocityProjectileSpeed;

	// Range Settings.
	using DeveloperSettings::GameBalance::Ranges::LightCannonRange;
	using DeveloperSettings::GameBalance::Ranges::LightAssaultCannonRange;
	using DeveloperSettings::GameBalance::Ranges::BasicSmallArmsRange;
	using DeveloperSettings::GameBalance::Ranges::MediumArtilleryRange;



	// Panzerfaust (44mm; HEAT)
	WeaponData.WeaponName = EWeaponName::PanzerFaust;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_HEAT;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_HEAT};
	WeaponData.WeaponCalibre = 44;
	WeaponData.TNTExplosiveGrams = 32;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = BasicSmallArmsRange;
	// Gets multiplied with 1.2 for heat rounds.
	WeaponData.ArmorPen = 100 * 0.8f;
	WeaponData.ArmorPenMaxRange = 100 * 0.8f;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 5;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 70;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = DeveloperSettings::GamePlay::Projectile::BaseProjectileSpeed * 0.6f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::PanzerFaust, WeaponData);





	// MG 151 (20mm aircraft)
	WeaponData.WeaponName = EWeaponName::MG_151;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 20;
	WeaponData.TNTExplosiveGrams = 10;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = DeveloperSettings::GameBalance::Ranges::AircraftSmallArmsRange;
	WeaponData.ArmorPen = 24;
	WeaponData.ArmorPenMaxRange = 14;
	WeaponData.MagCapacity = 600;
	WeaponData.ReloadSpeed = 6;
	WeaponData.BaseCooldown = 0.2;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 60;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::MG_151, WeaponData);

	// shVAK 20mm
	WeaponData.WeaponName = EWeaponName::shVAK_20MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 20;
	WeaponData.TNTExplosiveGrams = 0;
	WeaponData.BaseDamage = 20 * DamagePerMM;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
		BasicSmallArmsRange + 250 * DeveloperSettings::GameBalance::Ranges::DirectFireRangeMlt, 5);
	WeaponData.ArmorPen = 28;
	WeaponData.ArmorPenMaxRange = 14;
	WeaponData.MagCapacity = 24;
	WeaponData.ReloadSpeed = 6;
	WeaponData.BaseCooldown = 0.22;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 20;
	WeaponData.ShrapnelRange = 0;
	WeaponData.ShrapnelDamage = 0;
	WeaponData.ShrapnelParticles = 0;
	WeaponData.ShrapnelPen = 0;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::shVAK_20MM, WeaponData);

	// MK 108 30mm (Horten Ho 229; both wing-root cannons share this entry). Kills a T-34 in one strafing run: the pen
	// is far above the real gun on purpose, the strafe gun fires it at its real 600 rounds a minute per barrel
	// (UWeaponStateAircraftStrafeGun::ApplyTankKillerFireMode) and the magazine lasts several runs.
	{
		FWeaponData Mk108WeaponData = WeaponData;
		Mk108WeaponData.WeaponName = EWeaponName::MK108_30MM_Horten;
		Mk108WeaponData.ShellType = EWeaponShellType::Shell_AP;
		Mk108WeaponData.ShellTypes = {EWeaponShellType::Shell_AP, EWeaponShellType::Shell_HE};
		Mk108WeaponData.WeaponCalibre = 30;
		Mk108WeaponData.TNTExplosiveGrams = 25;
		Mk108WeaponData.BaseDamage = DamagePerMM * Mk108WeaponData.WeaponCalibre
			+ Mk108WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
		Mk108WeaponData.Range = DeveloperSettings::GameBalance::Ranges::AircraftSmallArmsRange;
		Mk108WeaponData.ArmorPen = 150;
		Mk108WeaponData.ArmorPenMaxRange = 140;
		Mk108WeaponData.MagCapacity = 90;
		Mk108WeaponData.ReloadSpeed = 6;
		Mk108WeaponData.BaseCooldown = 0.45f;
		Mk108WeaponData.Accuracy = 85;
		Mk108WeaponData.ShrapnelRange = Mk108WeaponData.WeaponCalibre * ShrapnelRangePerMM;
		Mk108WeaponData.ShrapnelDamage = Mk108WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
		Mk108WeaponData.ShrapnelParticles = Mk108WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
		Mk108WeaponData.ShrapnelPen = Mk108WeaponData.WeaponCalibre * ShrapnelPenPerMM;
		Mk108WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 0.75f;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::MK108_30MM_Horten, Mk108WeaponData);
	}

	// VYa-23 23mm (Il-2 Sturmovik; both wing cannons share this entry), fired as a strafe cannon. Pen is far above the
	// real gun on purpose (design: a Sturmovik pass must hurt heavy tanks through their side armour); the small HE
	// share gives each landed round the strafe cannon splash against infantry.
	{
		FWeaponData Vya23WeaponData = WeaponData;
		Vya23WeaponData.WeaponName = EWeaponName::VYa_23MM_Il2;
		Vya23WeaponData.DamageType = ERTSDamageType::Kinetic;
		Vya23WeaponData.ShellType = EWeaponShellType::Shell_AP;
		Vya23WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
		Vya23WeaponData.WeaponCalibre = 23;
		Vya23WeaponData.TNTExplosiveGrams = 10;
		Vya23WeaponData.BaseDamage = DamagePerMM * Vya23WeaponData.WeaponCalibre
			+ Vya23WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
		Vya23WeaponData.DamageFlux = DamageFluxPercentage;
		Vya23WeaponData.Range = DeveloperSettings::GameBalance::Ranges::AircraftSmallArmsRange;
		// 130, not 100: strafe dives hit side plates 30-37 deg down, where the angle raises a Tiger's 82 mm side to
		// about 100 mm and cuts pen by about 13 % (measured 2026-12-01, 100 pen bounced every time).
		Vya23WeaponData.ArmorPen = 130;
		Vya23WeaponData.ArmorPenMaxRange = 115;
		// The whole dive is one burst of 8 volleys a second: enough for several dives.
		Vya23WeaponData.MagCapacity = 150;
		Vya23WeaponData.ReloadSpeed = 6;
		Vya23WeaponData.BaseCooldown = 0.4f;
		Vya23WeaponData.CooldownFlux = CooldownFluxPercentage;
		Vya23WeaponData.Accuracy = 78;
		Vya23WeaponData.ShrapnelRange = Vya23WeaponData.WeaponCalibre * ShrapnelRangePerMM;
		Vya23WeaponData.ShrapnelDamage = Vya23WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
		Vya23WeaponData.ShrapnelParticles = Vya23WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
		Vya23WeaponData.ShrapnelPen = Vya23WeaponData.WeaponCalibre * ShrapnelPenPerMM;
		Vya23WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::VYa_23MM_Il2, Vya23WeaponData);
	}

	// RS-132, the rockets under the Il-2's wings (UBombComponent in rocket mode; values are per rocket). They go through
	// a medium tank, a Panzer IV's 80 mm front included when it is hit square on, not through a heavy tank's side: from
	// the dive a Tiger's 82 mm count as 89 or more. A hit that bounces does a quarter (GetRocketDamageShare).
	{
		FWeaponData Rs132Data = WeaponData;
		Rs132Data.WeaponName = EWeaponName::RS132_132MM_Il2;
		Rs132Data.DamageType = ERTSDamageType::Kinetic;
		Rs132Data.ShellType = EWeaponShellType::Shell_HE;
		Rs132Data.ShellTypes = {EWeaponShellType::Shell_HE};
		Rs132Data.WeaponCalibre = 132;
		Rs132Data.TNTExplosiveGrams = 900;
		Rs132Data.BaseDamage = 130;
		Rs132Data.DamageFlux = DamageFluxPercentage;
		Rs132Data.Range = DeveloperSettings::GameBalance::Ranges::AircraftSmallArmsRange;
		Rs132Data.ArmorPen = 88;
		Rs132Data.ArmorPenMaxRange = Rs132Data.ArmorPen;
		Rs132Data.MagCapacity = 1;
		// For all six together, on the ground.
		Rs132Data.ReloadSpeed = 24;
		Rs132Data.BaseCooldown = 1;
		Rs132Data.CooldownFlux = CooldownFluxPercentage;
		Rs132Data.Accuracy = 75;
		Rs132Data.ShrapnelRange = 350;
		Rs132Data.ShrapnelDamage = 100;
		Rs132Data.ShrapnelParticles = Rs132Data.WeaponCalibre * ShrapnelAmountPerMM;
		Rs132Data.ShrapnelPen = 30;
		Rs132Data.ProjectileMovementSpeed = BaseProjectileSpeed;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::RS132_132MM_Il2, Rs132Data);
	}

	// ---- Soviet airstrike aircraft (2026-12-12): Yak-3 "Yastreb", MiG-21 "Molniya", Su-2 "Ivanov". ----
	// Aircraft never reload in the air: each magazine is the sortie's ammunition.
	const float AircraftGunRange = DeveloperSettings::GameBalance::Ranges::AircraftSmallArmsRange;
	const float AircraftMgDamageMlt = DeveloperSettings::GameBalance::Weapons::DamageBonusSmallArmsMlt;
	const auto SetShrapnelFromCalibre = [&](FWeaponData& Data)
	{
		Data.ShrapnelRange = Data.WeaponCalibre * ShrapnelRangePerMM;
		Data.ShrapnelDamage = Data.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
		Data.ShrapnelParticles = Data.WeaponCalibre * ShrapnelAmountPerMM;
		Data.ShrapnelPen = Data.WeaponCalibre * ShrapnelPenPerMM;
	};

	// ShVAK 20mm through the Yak-3's propeller hub, fired as a strafe cannon: a light HE-fragmentation cannon that
	// shreds infantry, trucks and aircraft but only scratches medium armour.
	{
		FWeaponData ShVakData = WeaponData;
		ShVakData.WeaponName = EWeaponName::ShVAK_20MM_Yak3;
		ShVakData.DamageType = ERTSDamageType::Kinetic;
		ShVakData.ShellType = EWeaponShellType::Shell_AP;
		ShVakData.ShellTypes = {EWeaponShellType::Shell_AP};
		ShVakData.WeaponCalibre = 20;
		ShVakData.TNTExplosiveGrams = 6;
		ShVakData.BaseDamage = DamagePerMM * ShVakData.WeaponCalibre
			+ ShVakData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
		ShVakData.DamageFlux = DamageFluxPercentage;
		ShVakData.Range = AircraftGunRange;
		ShVakData.ArmorPen = 40;
		ShVakData.ArmorPenMaxRange = 28;
		ShVakData.MagCapacity = 120;
		ShVakData.ReloadSpeed = 6;
		ShVakData.BaseCooldown = 0.3f;
		ShVakData.CooldownFlux = CooldownFluxPercentage;
		ShVakData.Accuracy = 60;
		SetShrapnelFromCalibre(ShVakData);
		ShVakData.ProjectileMovementSpeed = BaseProjectileSpeed;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::ShVAK_20MM_Yak3, ShVakData);
	}

	// UBS 12.7mm, the Yak-3's two cowling machine guns: heavy MG rounds with enough pen for light vehicles.
	{
		FWeaponData UbsData = WeaponData;
		UbsData.WeaponName = EWeaponName::UBS_12_7MM_Yak3;
		UbsData.DamageType = ERTSDamageType::Kinetic;
		UbsData.ShellType = EWeaponShellType::Shell_AP;
		UbsData.ShellTypes = {EWeaponShellType::Shell_AP};
		UbsData.WeaponCalibre = 12.7f;
		UbsData.TNTExplosiveGrams = 0;
		UbsData.BaseDamage = AircraftMgDamageMlt * DamagePerMM * UbsData.WeaponCalibre;
		UbsData.DamageFlux = DamageFluxPercentage;
		UbsData.Range = AircraftGunRange;
		UbsData.ArmorPen = 22;
		UbsData.ArmorPenMaxRange = 14;
		UbsData.MagCapacity = 300;
		UbsData.ReloadSpeed = 6;
		UbsData.BaseCooldown = 0.3f;
		UbsData.CooldownFlux = CooldownFluxPercentage;
		UbsData.Accuracy = 60;
		SetShrapnelFromCalibre(UbsData);
		UbsData.ShrapnelDamage = 0;
		UbsData.ProjectileMovementSpeed = BaseProjectileSpeed;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::UBS_12_7MM_Yak3, UbsData);
	}

	// GSh-23 23mm, the MiG-21's twin-barrel gun pod (one entry per barrel), fired as a strafe cannon: the fastest
	// aircraft cannon in the game with jet-era AP-I rounds; above the Yak's ShVAK, below the Il-2's anti-tank VYa.
	{
		FWeaponData Gsh23Data = WeaponData;
		Gsh23Data.WeaponName = EWeaponName::GSh_23MM_MiG21;
		Gsh23Data.DamageType = ERTSDamageType::Kinetic;
		Gsh23Data.ShellType = EWeaponShellType::Shell_AP;
		Gsh23Data.ShellTypes = {EWeaponShellType::Shell_AP};
		Gsh23Data.WeaponCalibre = 23;
		Gsh23Data.TNTExplosiveGrams = 12;
		Gsh23Data.BaseDamage = DamagePerMM * Gsh23Data.WeaponCalibre
			+ Gsh23Data.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
		Gsh23Data.DamageFlux = DamageFluxPercentage;
		Gsh23Data.Range = AircraftGunRange;
		Gsh23Data.ArmorPen = 70;
		Gsh23Data.ArmorPenMaxRange = 55;
		Gsh23Data.MagCapacity = 100;
		Gsh23Data.ReloadSpeed = 6;
		Gsh23Data.BaseCooldown = 0.2f;
		Gsh23Data.CooldownFlux = CooldownFluxPercentage;
		Gsh23Data.Accuracy = 60;
		SetShrapnelFromCalibre(Gsh23Data);
		Gsh23Data.ProjectileMovementSpeed = BaseProjectileSpeed * 1.2f;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::GSh_23MM_MiG21, Gsh23Data);
	}

	// ShKAS 7.62mm, the Su-2's four wing machine guns: the fastest-firing MG of the war, made for infantry.
	{
		FWeaponData ShkasData = WeaponData;
		ShkasData.WeaponName = EWeaponName::ShKAS_7_62MM_Su2;
		ShkasData.DamageType = ERTSDamageType::Kinetic;
		ShkasData.ShellType = EWeaponShellType::Shell_AP;
		ShkasData.ShellTypes = {EWeaponShellType::Shell_AP};
		ShkasData.WeaponCalibre = 7.62f;
		ShkasData.TNTExplosiveGrams = 0;
		ShkasData.BaseDamage = AircraftMgDamageMlt * DamagePerMM * ShkasData.WeaponCalibre;
		ShkasData.DamageFlux = DamageFluxPercentage;
		ShkasData.Range = AircraftGunRange;
		ShkasData.ArmorPen = 11;
		ShkasData.ArmorPenMaxRange = 7;
		ShkasData.MagCapacity = 650;
		ShkasData.ReloadSpeed = 6;
		ShkasData.BaseCooldown = 0.25f;
		ShkasData.CooldownFlux = CooldownFluxPercentage;
		ShkasData.Accuracy = 55;
		SetShrapnelFromCalibre(ShkasData);
		ShkasData.ShrapnelDamage = 0;
		ShkasData.ProjectileMovementSpeed = BaseProjectileSpeed;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::ShKAS_7_62MM_Su2, ShkasData);
	}

	// NS-37 37mm, the Su-2 attack variant's two underwing pods (fired by UAircraftCannonPodsComponent as projectile
	// cannons, APCR by default): slow aimed rounds that go through medium tank side and top armour.
	{
		FWeaponData Ns37Data = WeaponData;
		Ns37Data.WeaponName = EWeaponName::NS37_37MM_Su2;
		Ns37Data.DamageType = ERTSDamageType::Kinetic;
		Ns37Data.ShellType = EWeaponShellType::Shell_APCR;
		Ns37Data.ShellTypes = {EWeaponShellType::Shell_APCR, EWeaponShellType::Shell_AP, EWeaponShellType::Shell_HE};
		Ns37Data.WeaponCalibre = 37;
		Ns37Data.TNTExplosiveGrams = 20;
		Ns37Data.BaseDamage = DamagePerMM * Ns37Data.WeaponCalibre
			+ Ns37Data.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
		Ns37Data.DamageFlux = DamageFluxPercentage;
		Ns37Data.Range = AircraftGunRange;
		// Raw AP pen; APCR adds its 1.5x at launch (about 90/72 mm fired).
		Ns37Data.ArmorPen = 60;
		Ns37Data.ArmorPenMaxRange = 48;
		Ns37Data.MagCapacity = 24;
		Ns37Data.ReloadSpeed = 6;
		Ns37Data.BaseCooldown = 0.3f;
		Ns37Data.CooldownFlux = CooldownFluxPercentage;
		Ns37Data.Accuracy = 80;
		SetShrapnelFromCalibre(Ns37Data);
		Ns37Data.ProjectileMovementSpeed = BaseProjectileSpeed * 0.9f;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::NS37_37MM_Su2, Ns37Data);
	}


	// Ba 12 23mm
	WeaponData.WeaponName = EWeaponName::Ba12_23MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 23;
	WeaponData.TNTExplosiveGrams = 0;
	WeaponData.BaseDamage = 23 * DamagePerMM + 4;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
		BasicSmallArmsRange + 250 * DeveloperSettings::GameBalance::Ranges::DirectFireRangeMlt, 5);
	WeaponData.ArmorPen = 45;
	WeaponData.ArmorPenMaxRange = 38;
	WeaponData.MagCapacity = 10;
	WeaponData.ReloadSpeed = 4.5;
	WeaponData.BaseCooldown = 0.22;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 65;
	WeaponData.ShrapnelRange = 0;
	WeaponData.ShrapnelDamage = 0;
	WeaponData.ShrapnelParticles = 0;
	WeaponData.ShrapnelPen = 0;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Ba12_23MM, WeaponData);

	// AM-23 23mm autocannon, using APCR only.
	WeaponData = {};
	WeaponData.WeaponName = EWeaponName::AM_23;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APCR;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APCR};
	WeaponData.WeaponCalibre = 23.f;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = 30.f;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
		BasicSmallArmsRange + 250 * DeveloperSettings::GameBalance::Ranges::DirectFireRangeMlt, 5);
	WeaponData.ArmorPen = 90.f;
	WeaponData.ArmorPenMaxRange = 80.f;
	WeaponData.MagCapacity = 12;
	WeaponData.ReloadSpeed = 6.f;
	WeaponData.BaseCooldown = 0.15f;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 65.f;
	WeaponData.ShrapnelRange = 0.f;
	WeaponData.ShrapnelDamage = 0.f;
	WeaponData.ShrapnelParticles = 0.f;
	WeaponData.ShrapnelPen = 0.f;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::AM_23, WeaponData);

	// NS-37 (37mm flak/aircraft)
	WeaponData.WeaponName = EWeaponName::NS_37MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 37;
	WeaponData.TNTExplosiveGrams = 18.2f;
	WeaponData.BaseDamage = (DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams) * FlakCannonBonusDamageFactor;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = LightCannonRange;
	WeaponData.ArmorPen = 68;
	WeaponData.ArmorPenMaxRange = 57;
	WeaponData.MagCapacity = 15;
	WeaponData.ReloadSpeed = 4;
	WeaponData.BaseCooldown = 0.25;
	WeaponData.CooldownFlux = 10;
	WeaponData.Accuracy = 50;
	WeaponData.ShrapnelRange = 0;
	WeaponData.ShrapnelDamage = 0;
	WeaponData.ShrapnelParticles = 0;
	WeaponData.ShrapnelPen = 0;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 1.1;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::NS_37MM, WeaponData);

	// T-34-AA twin 35mm autocannon (AA)
	{
		const float RusTwin35MmArmorPen = 54.f;

		WeaponData.WeaponName = EWeaponName::RusTwin35MM;
		WeaponData.DamageType = ERTSDamageType::Kinetic;
		WeaponData.ShellType = EWeaponShellType::Shell_AP;
		WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
		WeaponData.WeaponCalibre = 35;
		WeaponData.TNTExplosiveGrams = 15.6f;
		WeaponData.BaseDamage = (DamagePerMM * WeaponData.WeaponCalibre
			+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams) * FlakCannonBonusDamageFactor;
		WeaponData.DamageFlux = DamageFluxPercentage;
		WeaponData.Range = LightCannonRange;
		WeaponData.ArmorPen = RusTwin35MmArmorPen;
		WeaponData.ArmorPenMaxRange = RusTwin35MmArmorPen - 11.f;
		WeaponData.MagCapacity = 6;
		WeaponData.ReloadSpeed = 4;
		WeaponData.BaseCooldown = 3.f;
		WeaponData.CooldownFlux = 10;
		WeaponData.Accuracy = 55;
		WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
		WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
		WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
		WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
		WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 1.05f;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::RusTwin35MM, WeaponData);
	}

	// KwK30 20mm
	WeaponData.WeaponName = EWeaponName::KwK30_20MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 20;
	WeaponData.TNTExplosiveGrams = 0;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = LightCannonRange;
	WeaponData.ArmorPen = 45;
	WeaponData.ArmorPenMaxRange = 31;
	WeaponData.MagCapacity = 10;
	WeaponData.ReloadSpeed = 5;
	WeaponData.BaseCooldown = 0.8;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 75;
	WeaponData.ShrapnelRange = 0;
	WeaponData.ShrapnelDamage = 0;
	WeaponData.ShrapnelParticles = 0;
	WeaponData.ShrapnelPen = 0;
	WeaponData.ProjectileMovementSpeed = HighVelocityProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::KwK30_20MM, WeaponData);

	// KwK30 20mm (Sd.Kfz.231)
	WeaponData.WeaponName = EWeaponName::Kwk30_20MM_sdkfz231;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Kwk30_20MM_sdkfz231, WeaponData);

	// KwK30 20mm (Sd.Kfz.221): same stats as the Sd.Kfz.231, own name for its own weapon icon.
	WeaponData.WeaponName = EWeaponName::Kwk30_20MM_sdkfz221;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Kwk30_20MM_sdkfz221, WeaponData);

	// KwK38 20mm (Pz II Luchs): same stats as the Pz II F's KwK30, own name for its own weapon icon.
	WeaponData.WeaponName = EWeaponName::KwK38_20MM_Luchs;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::KwK38_20MM_Luchs, WeaponData);

	// KwK37 20mm (same as previous block, preserved)
	WeaponData.WeaponName = EWeaponName::Kwk37_20MM;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Kwk37_20MM, WeaponData);

	// 30mm autocannon
	WeaponData.WeaponName = EWeaponName::Kwk31_30MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.WeaponCalibre = 30;
	WeaponData.TNTExplosiveGrams = 0;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre;
	WeaponData.ArmorPen = 73;
	WeaponData.ArmorPenMaxRange = 59;
	WeaponData.MagCapacity = 4;
	WeaponData.ReloadSpeed = 5;
	WeaponData.BaseCooldown = 0.5;
	WeaponData.Accuracy = 80;
	WeaponData.ProjectileMovementSpeed = HighVelocityProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Kwk31_30MM, WeaponData);

	// 37mm autocannon Jaguar
	WeaponData.WeaponName = EWeaponName::Kwk32_35MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.WeaponCalibre = 35;
	WeaponData.TNTExplosiveGrams = 0;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre;
	WeaponData.ArmorPen = 88;
	WeaponData.ArmorPenMaxRange = 70;
	WeaponData.MagCapacity = 5;
	WeaponData.ReloadSpeed = 5;
	WeaponData.BaseCooldown = 0.2;
	WeaponData.Accuracy = 80;
	WeaponData.ProjectileMovementSpeed = HighVelocityProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Kwk32_35MM, WeaponData);
	// 30mm twin autocannon
	WeaponData.WeaponName = EWeaponName::Kwk34_Twin30MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.WeaponCalibre = 30;
	WeaponData.TNTExplosiveGrams = 0;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre;
	WeaponData.ArmorPen = 60;
	WeaponData.ArmorPenMaxRange = 52;
	WeaponData.MagCapacity = 3;
	WeaponData.ReloadSpeed = 5;
	WeaponData.BaseCooldown = 0.3;
	WeaponData.Accuracy = 80;
	WeaponData.ProjectileMovementSpeed = HighVelocityProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Kwk34_Twin30MM, WeaponData);

	// Marder Dual Barrel: twin 40mm fired through a multi projectile weapon on 2 sockets, so all stats are per
	// projectile and one shot (one magazine round) fires both barrels. Trades the Pak 40's pen for volume.
	{
		FWeaponData TwinFortyData = {};
		TwinFortyData.WeaponName = EWeaponName::Ger_Twin40MM_Marder;
		TwinFortyData.DamageType = ERTSDamageType::Kinetic;
		TwinFortyData.ShellType = EWeaponShellType::Shell_AP;
		TwinFortyData.ShellTypes = {EWeaponShellType::Shell_AP};
		TwinFortyData.WeaponCalibre = 40;
		TwinFortyData.TNTExplosiveGrams = 0;
		TwinFortyData.BaseDamage = DamagePerMM * TwinFortyData.WeaponCalibre;
		TwinFortyData.DamageFlux = DamageFluxPercentage;
		TwinFortyData.Range = DeveloperSettings::GameBalance::Ranges::MediumAssaultCannonRange;
		TwinFortyData.ArmorPen = 75;
		TwinFortyData.ArmorPenMaxRange = 62;
		TwinFortyData.MagCapacity = 4;
		// Keep >= 4.48 s: under the HEAT Overload (-33% reload) the Marder loader drill still needs >= 3.0 s.
		TwinFortyData.ReloadSpeed = 4.5f;
		TwinFortyData.BaseCooldown = 0.35f;
		TwinFortyData.CooldownFlux = CooldownFluxPercentage;
		TwinFortyData.Accuracy = 85;
		TwinFortyData.ShrapnelRange = 0;
		TwinFortyData.ShrapnelDamage = 0;
		TwinFortyData.ShrapnelParticles = 0;
		TwinFortyData.ShrapnelPen = 0;
		TwinFortyData.ProjectileMovementSpeed = HighVelocityProjectileSpeed;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::Ger_Twin40MM_Marder, TwinFortyData);
	}

	// https://wiki.warthunder.com/Pz.38(t)_F
	WeaponData.WeaponName = EWeaponName::KwK38_T_37MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE};
	WeaponData.WeaponCalibre = 37;
	WeaponData.TNTExplosiveGrams = 22;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = LightCannonRange;
	WeaponData.ArmorPen = 59;
	WeaponData.ArmorPenMaxRange = 45;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 3.3;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 80;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 0.95f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::KwK38_T_37MM, WeaponData);

	// Pz 38(t) AT Ammo Stock: 25mm autocannon firing 3-round APCR clips. Pen is the base value; the APCR
	// multipliers are applied when firing (high pen up close that falls off fast with range).
	{
		FWeaponData ApcrAutocannonData = {};
		ApcrAutocannonData.WeaponName = EWeaponName::KwK_25MM_APCR_Pz38t;
		ApcrAutocannonData.DamageType = ERTSDamageType::Kinetic;
		ApcrAutocannonData.ShellType = EWeaponShellType::Shell_APCR;
		ApcrAutocannonData.ShellTypes = {EWeaponShellType::Shell_APCR};
		ApcrAutocannonData.WeaponCalibre = 25;
		ApcrAutocannonData.TNTExplosiveGrams = 0;
		ApcrAutocannonData.BaseDamage = DamagePerMM * ApcrAutocannonData.WeaponCalibre;
		ApcrAutocannonData.DamageFlux = DamageFluxPercentage;
		ApcrAutocannonData.Range = LightCannonRange;
		ApcrAutocannonData.ArmorPen = 62;
		ApcrAutocannonData.ArmorPenMaxRange = 30;
		ApcrAutocannonData.MagCapacity = 3;
		ApcrAutocannonData.ReloadSpeed = 4.5f;
		ApcrAutocannonData.BaseCooldown = 0.35f;
		ApcrAutocannonData.CooldownFlux = CooldownFluxPercentage;
		ApcrAutocannonData.Accuracy = 80;
		ApcrAutocannonData.ShrapnelRange = 0;
		ApcrAutocannonData.ShrapnelDamage = 0;
		ApcrAutocannonData.ShrapnelParticles = 0;
		ApcrAutocannonData.ShrapnelPen = 0;
		ApcrAutocannonData.ProjectileMovementSpeed = HighVelocityProjectileSpeed;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::KwK_25MM_APCR_Pz38t, ApcrAutocannonData);
	}

	// https://wiki.warthunder.com/Panzerjager_I
	WeaponData.WeaponName = EWeaponName::Pak_t_L_43_47MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	// Pz jager type uses only APCR shells.
	WeaponData.ShellType = EWeaponShellType::Shell_APCR;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APCR};
	WeaponData.WeaponCalibre = 47;
	WeaponData.TNTExplosiveGrams = 15;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = LightAssaultCannonRange;
	WeaponData.ArmorPen = 82;
	WeaponData.ArmorPenMaxRange = 66;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 3;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 95;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 1.2f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Pak_t_L_43_47MM, WeaponData);

	// https://wiki.warthunder.com/T-26
	WeaponData.WeaponName = EWeaponName::T26_45MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE};
	WeaponData.WeaponCalibre = 45;
	WeaponData.TNTExplosiveGrams = 29;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = LightCannonRange;
	WeaponData.ArmorPen = 67;
	WeaponData.ArmorPenMaxRange = 58;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 4;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 80;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 0.9f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::T26_45MM, WeaponData);

	// 53-K 45mm anti-tank gun: the 20-K's gun on a towed carriage, with the crew's loading drill.
	WeaponData.WeaponName = EWeaponName::M53K_45MM_TW;
	WeaponData.ReloadSpeed = 4.5f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::M53K_45MM_TW, WeaponData);
	WeaponData.ReloadSpeed = 4;

	// BT-7 20K (same stats)
	WeaponData.WeaponName = EWeaponName::BT_7_20K_45MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::BT_7_20K_45MM, WeaponData);

	// MS-1: the short 37mm Hotchkiss (PS-1) of 1928. A low-velocity infantry-support gun: a smaller, slower shell than
	// the 20-K's that penetrates far less (below the Pz 38(t)'s 37mm), with a quicker reload and a shorter reach.
	{
		FWeaponData Ms1WeaponData = WeaponData;
		Ms1WeaponData.WeaponName = EWeaponName::Hotchkiss_37MM_MS1;
		Ms1WeaponData.WeaponCalibre = 37;
		Ms1WeaponData.TNTExplosiveGrams = 20;
		Ms1WeaponData.BaseDamage = DamagePerMM * Ms1WeaponData.WeaponCalibre
			+ Ms1WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
		Ms1WeaponData.ArmorPen = 38;
		Ms1WeaponData.ArmorPenMaxRange = 26;
		Ms1WeaponData.ReloadSpeed = 3.0f;
		Ms1WeaponData.Accuracy = 75;
		Ms1WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(WeaponData.Range * 0.85f, 10);
		Ms1WeaponData.ShrapnelRange = Ms1WeaponData.WeaponCalibre * ShrapnelRangePerMM;
		Ms1WeaponData.ShrapnelDamage = Ms1WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
		Ms1WeaponData.ShrapnelParticles = Ms1WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
		Ms1WeaponData.ShrapnelPen = Ms1WeaponData.WeaponCalibre * ShrapnelPenPerMM;
		Ms1WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 0.7f;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::Hotchkiss_37MM_MS1, Ms1WeaponData);
	}

	// T-70 20K (faster reload & more accurate)
	WeaponData.WeaponName = EWeaponName::T_70_20k_45MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ReloadSpeed = 3.2f;
	WeaponData.Accuracy = 85;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::T_70_20k_45MM, WeaponData);

	// Flak 38 20mm
	// https://wiki.warthunder.com/Flakpanzer_38
	WeaponData.WeaponName = EWeaponName::Flak38_20MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP};
	WeaponData.WeaponCalibre = 20;
	WeaponData.TNTExplosiveGrams = 10.2f;
	WeaponData.BaseDamage = (DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams) * FlakCannonBonusDamageFactor;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = LightCannonRange;
	WeaponData.ArmorPen = 45;
	WeaponData.ArmorPenMaxRange = 31;
	WeaponData.MagCapacity = 20;
	WeaponData.ReloadSpeed = 10;
	WeaponData.BaseCooldown = 0.5;
	WeaponData.CooldownFlux = 0;
	WeaponData.Accuracy = 90;
	WeaponData.ShrapnelRange = 0;
	WeaponData.ShrapnelDamage = 0;
	WeaponData.ShrapnelParticles = 0;
	WeaponData.ShrapnelPen = 0;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 0.9f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Flak38_20MM, WeaponData);

	// Each stream pulse consumes one AP shell. Keep the Flak 38's per-shell damage and 45 to 31 mm penetration.
	{
		constexpr int32 BarrelCount = 4;
		constexpr float EmplacedBurstPause = 2.6f;
		FWeaponData Flakvierling = WeaponData;
		Flakvierling.MagCapacity *= BarrelCount;
		Flakvierling.bPlayFireAnimationPerBurstRound = true;
		Flakvierling.WeaponName = EWeaponName::Flakvierling38_20MM;
		M_TPlayerWeaponDataHashMap.Add(Flakvierling.WeaponName, Flakvierling);

		Flakvierling.WeaponName = EWeaponName::Flakvierling38_20MM_Emplaced;
		Flakvierling.BaseCooldown = EmplacedBurstPause;
		M_TPlayerWeaponDataHashMap.Add(Flakvierling.WeaponName, Flakvierling);
	}

	// GAZ-MM 72-K 25mm: the Flak 38 setup (anti-aircraft autocannon, AP, light cannon range) with a heavier round
	// (about +20% damage and penetration) fired from 7-round clips: a faster cycle and a short clip swap (about 1.4x
	// a Flak 38's sustained output: 7 rounds per 2.1 s + 4 s).
	{
		constexpr float Gun72KDamageMlt = 1.2f;
		constexpr float Gun72KPenMlt = 1.2f;
		FWeaponData Gun72KData = WeaponData;
		Gun72KData.WeaponName = EWeaponName::Gun72K_25MM;
		Gun72KData.WeaponCalibre = 25;
		Gun72KData.BaseDamage = WeaponData.BaseDamage * Gun72KDamageMlt;
		Gun72KData.ArmorPen = FMath::RoundToFloat(WeaponData.ArmorPen * Gun72KPenMlt);
		Gun72KData.ArmorPenMaxRange = FMath::RoundToFloat(WeaponData.ArmorPenMaxRange * Gun72KPenMlt);
		Gun72KData.MagCapacity = 7;
		Gun72KData.ReloadSpeed = 4.f;
		Gun72KData.BaseCooldown = 0.3f;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::Gun72K_25MM, Gun72KData);
	}

	// Flak Luchs: twin MG 151/15 fired through a multi projectile weapon on 2 sockets, so all stats are per
	// projectile and one shot (one magazine round) fires both barrels. Damage formula as the Flak 38.
	{
		constexpr float TwinMg151ProjectileSpeedMlt = 0.95f;
		FWeaponData TwinMg151Data = {};
		TwinMg151Data.WeaponName = EWeaponName::MG151_15MM_Twin;
		TwinMg151Data.DamageType = ERTSDamageType::Kinetic;
		TwinMg151Data.ShellType = EWeaponShellType::Shell_AP;
		TwinMg151Data.ShellTypes = {EWeaponShellType::Shell_AP};
		TwinMg151Data.WeaponCalibre = 15;
		TwinMg151Data.TNTExplosiveGrams = 3.f;
		TwinMg151Data.BaseDamage = (DamagePerMM * TwinMg151Data.WeaponCalibre
			+ TwinMg151Data.TNTExplosiveGrams * DamagePerTNTEquivalentGrams) * FlakCannonBonusDamageFactor;
		TwinMg151Data.DamageFlux = DamageFluxPercentage;
		TwinMg151Data.Range = LightCannonRange;
		TwinMg151Data.ArmorPen = 30;
		TwinMg151Data.ArmorPenMaxRange = 20;
		TwinMg151Data.MagCapacity = 24;
		// The crew drill and the drum swap are authored for 8 s; the pit crew skips its drill below 6 s.
		TwinMg151Data.ReloadSpeed = 8.f;
		TwinMg151Data.BaseCooldown = 0.35f;
		TwinMg151Data.CooldownFlux = 0;
		TwinMg151Data.Accuracy = 85;
		TwinMg151Data.ShrapnelRange = 0;
		TwinMg151Data.ShrapnelDamage = 0;
		TwinMg151Data.ShrapnelParticles = 0;
		TwinMg151Data.ShrapnelPen = 0;
		TwinMg151Data.ProjectileMovementSpeed = BaseProjectileSpeed * TwinMg151ProjectileSpeedMlt;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::MG151_15MM_Twin, TwinMg151Data);
	}

	// BTR-152A ZPTU-2: twin 14.5mm KPV fired through a multi projectile weapon on 2 sockets, so all stats are per
	// projectile and one shot (one magazine round) fires both barrels. The PTRS round out of a heavy machine gun:
	// it outranges and outpenetrates the DShK, but has no explosive filler like the 15mm MG 151.
	{
		constexpr float TwinKpvRangeMlt = 1.3f;
		constexpr float TwinKpvProjectileSpeedMlt = 1.1f;
		FWeaponData TwinKpvData = {};
		TwinKpvData.WeaponName = EWeaponName::KPV_14_5MM_Twin;
		TwinKpvData.DamageType = ERTSDamageType::Kinetic;
		TwinKpvData.ShellType = EWeaponShellType::Shell_AP;
		TwinKpvData.ShellTypes = {EWeaponShellType::Shell_AP};
		TwinKpvData.WeaponCalibre = 14.5f;
		TwinKpvData.TNTExplosiveGrams = 0.f;
		TwinKpvData.BaseDamage = DamagePerMM * TwinKpvData.WeaponCalibre * FlakCannonBonusDamageFactor;
		TwinKpvData.DamageFlux = DamageFluxPercentage;
		TwinKpvData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(BasicSmallArmsRange * TwinKpvRangeMlt, 10);
		TwinKpvData.ArmorPen = 40;
		TwinKpvData.ArmorPenMaxRange = 32;
		TwinKpvData.MagCapacity = 30;
		TwinKpvData.ReloadSpeed = 6.f;
		TwinKpvData.BaseCooldown = 0.3f;
		TwinKpvData.CooldownFlux = CooldownFluxPercentage;
		TwinKpvData.Accuracy = 82;
		TwinKpvData.ShrapnelRange = 0;
		TwinKpvData.ShrapnelDamage = 0;
		TwinKpvData.ShrapnelParticles = 0;
		TwinKpvData.ShrapnelPen = 0;
		TwinKpvData.ProjectileMovementSpeed = BaseProjectileSpeed * TwinKpvProjectileSpeedMlt;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::KPV_14_5MM_Twin, TwinKpvData);
	}

	// T-34/76 Pastukh: four DShKs on one mount; stats per projectile, one shot fires all four barrels. The anti-air
	// damage factor of the flak mounts is left out, because this turret also fires at infantry.
	// TUNABLE, untested balance numbers.
	{
		constexpr float QuadDshkRangeMlt = 1.2f;
		FWeaponData QuadDshkData = {};
		QuadDshkData.WeaponName = EWeaponName::DShK_12_7MM_Quad;
		QuadDshkData.DamageType = ERTSDamageType::Kinetic;
		QuadDshkData.ShellType = EWeaponShellType::Shell_AP;
		QuadDshkData.ShellTypes = {EWeaponShellType::Shell_AP};
		QuadDshkData.WeaponCalibre = 12.7f;
		QuadDshkData.TNTExplosiveGrams = 0.f;
		QuadDshkData.BaseDamage = DamagePerMM * QuadDshkData.WeaponCalibre;
		QuadDshkData.DamageFlux = DamageFluxPercentage;
		QuadDshkData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(BasicSmallArmsRange * QuadDshkRangeMlt, 10);
		QuadDshkData.ArmorPen = 27;
		QuadDshkData.ArmorPenMaxRange = 20;
		QuadDshkData.MagCapacity = 25;
		QuadDshkData.ReloadSpeed = 7.f;
		QuadDshkData.BaseCooldown = 0.35f;
		QuadDshkData.CooldownFlux = CooldownFluxPercentage;
		QuadDshkData.Accuracy = 75;
		QuadDshkData.ShrapnelRange = 0;
		QuadDshkData.ShrapnelDamage = 0;
		QuadDshkData.ShrapnelParticles = 0;
		QuadDshkData.ShrapnelPen = 0;
		QuadDshkData.ProjectileMovementSpeed = BaseProjectileSpeed;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::DShK_12_7MM_Quad, QuadDshkData);

		// M17: four Browning M2s. A little less punch than the DShK, a longer belt and flak ammunition against aircraft.
		// TUNABLE, untested balance numbers.
		FWeaponData QuadM2Data = QuadDshkData;
		QuadM2Data.WeaponName = EWeaponName::M2_12_7MM_Quad;
		QuadM2Data.ArmorPen = 25;
		QuadM2Data.ArmorPenMaxRange = 18;
		QuadM2Data.MagCapacity = 32;
		QuadM2Data.ReloadSpeed = 8.f;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::M2_12_7MM_Quad, QuadM2Data);

		// M3 carrier: one of those guns on its ring, in short bursts.
		FWeaponData SingleM2Data = QuadM2Data;
		SingleM2Data.WeaponName = EWeaponName::M2_12_7MM;
		SingleM2Data.MagCapacity = 40;
		SingleM2Data.ReloadSpeed = 6.f;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::M2_12_7MM, SingleM2Data);
	}

	// Flak 36 37mm
	WeaponData.WeaponName = EWeaponName::Flak36_37MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.WeaponCalibre = 37;
	WeaponData.TNTExplosiveGrams = 18.2f;
	WeaponData.BaseDamage = (DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams) * FlakCannonBonusDamageFactor;
	WeaponData.ArmorPen = 45;
	WeaponData.ArmorPenMaxRange = 31;
	WeaponData.MagCapacity = 6;
	WeaponData.ReloadSpeed = 5;
	WeaponData.BaseCooldown = 0.15f;
	WeaponData.CooldownFlux = 10;
	WeaponData.Accuracy = 60;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 0.9f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Flak36_37MM, WeaponData);

	WeaponData.WeaponName = EWeaponName::Flak36_37MM_TW;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Flak36_37MM_TW, WeaponData);

	// The pit's clip change is a handover drill: a man passes each 6-round clip up to the loader on the gun.
	constexpr float Flak37PitReloadSpeed = 4.5f;
	const float Flak36ReloadSpeed = WeaponData.ReloadSpeed;
	WeaponData.WeaponName = EWeaponName::Flak36_37MM_Pit;
	WeaponData.ReloadSpeed = Flak37PitReloadSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Flak36_37MM_Pit, WeaponData);
	WeaponData.ReloadSpeed = Flak36ReloadSpeed;

	// ZiS-42 with the 37mm 61-K: the Flak 36 with 5-round clips and a quicker change, so the same sustained fire.
	// TUNABLE, untested balance numbers.
	{
		FWeaponData Gun61KData = WeaponData;
		Gun61KData.WeaponName = EWeaponName::Gun61K_37MM;
		Gun61KData.MagCapacity = 5;
		Gun61KData.ReloadSpeed = 4.2f;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::Gun61K_37MM, Gun61KData);
	}

	// Bofors 40mm
	WeaponData.WeaponName = EWeaponName::Bofors_40MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.WeaponCalibre = 40;
	WeaponData.TNTExplosiveGrams = 24;
	WeaponData.BaseDamage = (DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams) * FlakCannonBonusDamageFactor;
	WeaponData.ArmorPen = 50;
	WeaponData.ArmorPenMaxRange = 40;
	WeaponData.MagCapacity = 4;
	WeaponData.ReloadSpeed = 3.f;
	WeaponData.BaseCooldown = 0.25f;
	WeaponData.CooldownFlux = 10;
	WeaponData.Accuracy = 60;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 0.9f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Bofors_40MM, WeaponData);

	WeaponData.WeaponName = EWeaponName::Bofors_40MM_TW;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Bofors_40MM_TW, WeaponData);
}

void ACPPGameState::InitAllGameMediumWeapons()
{
	// ---------------- Medium: 50mm–79mm (inclusive) ----------------

	FWeaponData WeaponData;
	using DeveloperSettings::GameBalance::Weapons::DamagePerMM;
	using DeveloperSettings::GameBalance::Weapons::DamagePerMM_FireProjectileBonus;
	using DeveloperSettings::GameBalance::Weapons::DamagePerTNTEquivalentGrams;
	using DeveloperSettings::GameBalance::Weapons::GetCannonDamageTNTGrams;
	using DeveloperSettings::GameBalance::Weapons::LowVelocityDamageMlt;
	using DeveloperSettings::GameBalance::Weapons::HighVelocityDamageMlt;
	using DeveloperSettings::GameBalance::Weapons::DamageFluxPercentage;
	using DeveloperSettings::GameBalance::Weapons::CooldownFluxPercentage;

	// Shrapnel settings.
	using DeveloperSettings::GameBalance::Weapons::ShrapnelAmountPerMM;
	using DeveloperSettings::GameBalance::Weapons::ShrapnelRangePerMM;
	using DeveloperSettings::GameBalance::Weapons::ShrapnelPenPerMM;
	using DeveloperSettings::GameBalance::Weapons::ShrapnelDamagePerTNTGram;

	// Projectile Settings.
	using DeveloperSettings::GamePlay::Projectile::BaseProjectileSpeed;
	using DeveloperSettings::GamePlay::Projectile::HighVelocityProjectileSpeed;
	using DeveloperSettings::GamePlay::Projectile::HEProjectileSpeed;

	// Range Settings.
	using DeveloperSettings::GameBalance::Ranges::LightCannonRange;
	using DeveloperSettings::GameBalance::Ranges::MediumCannonRange;
	using DeveloperSettings::GameBalance::Ranges::MediumAssaultCannonRange;

	// BK 5, 50mm (aircraft cannon)
	WeaponData.WeaponName = EWeaponName::BK_5_50MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_AP;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_AP, EWeaponShellType::Shell_HE};
	WeaponData.WeaponCalibre = 50;
	WeaponData.TNTExplosiveGrams = 24;
	WeaponData.BaseDamage = DeveloperSettings::GameBalance::Weapons::DamageBonusSmallArmsMlt * DamagePerMM * WeaponData.
		WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = DeveloperSettings::GameBalance::Ranges::AircraftSmallArmsRange;
	WeaponData.ArmorPen = 101;
	WeaponData.ArmorPenMaxRange = 83;
	WeaponData.MagCapacity = 22;
	WeaponData.ReloadSpeed = 1.2f;
	WeaponData.BaseCooldown = 1.2f;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 100;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::BK_5_50MM, WeaponData);

	// https://wiki.warthunder.com/Pz.III_J
	WeaponData.WeaponName = EWeaponName::KwK42_L_50MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {
		EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_HE, EWeaponShellType::Shell_Radixite
	};
	WeaponData.WeaponCalibre = 50;
	WeaponData.TNTExplosiveGrams = 36;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = MediumCannonRange;
	WeaponData.ArmorPen = 76;
	WeaponData.ArmorPenMaxRange = 62;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 4;
	WeaponData.BaseCooldown = 0.5;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 80;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 0.9f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::KwK42_L_50MM, WeaponData);

	// Pz IV G Double Turret rear gun: a short 50mm lobbing HE as light artillery; APHE stays selectable.
	// The pen values are the APHE ones; HE scales them down when firing, as on the KwK 37 75mm.
	{
		constexpr float ArtilleryProjectileSpeedMlt = 0.8f;
		FWeaponData DoubleTurretArtilleryData = {};
		DoubleTurretArtilleryData.WeaponName = EWeaponName::PzIVG_DT_50MM_Artillery;
		DoubleTurretArtilleryData.DamageType = ERTSDamageType::Kinetic;
		DoubleTurretArtilleryData.ShellType = EWeaponShellType::Shell_HE;
		DoubleTurretArtilleryData.ShellTypes = {EWeaponShellType::Shell_HE, EWeaponShellType::Shell_APHE};
		DoubleTurretArtilleryData.WeaponCalibre = 50;
		DoubleTurretArtilleryData.TNTExplosiveGrams = 36;
		DoubleTurretArtilleryData.BaseDamage = DamagePerMM * DoubleTurretArtilleryData.WeaponCalibre
			+ DoubleTurretArtilleryData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
		DoubleTurretArtilleryData.DamageFlux = DamageFluxPercentage;
		DoubleTurretArtilleryData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
			DeveloperSettings::GameBalance::Ranges::LightArtilleryRange, 100);
		DoubleTurretArtilleryData.ArmorPen = 45;
		DoubleTurretArtilleryData.ArmorPenMaxRange = 38;
		DoubleTurretArtilleryData.MagCapacity = 1;
		DoubleTurretArtilleryData.ReloadSpeed = 4.5f;
		DoubleTurretArtilleryData.BaseCooldown = 0.5;
		DoubleTurretArtilleryData.CooldownFlux = CooldownFluxPercentage;
		DoubleTurretArtilleryData.Accuracy = 70;
		DoubleTurretArtilleryData.ShrapnelRange = DoubleTurretArtilleryData.WeaponCalibre * ShrapnelRangePerMM;
		DoubleTurretArtilleryData.ShrapnelDamage = DoubleTurretArtilleryData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
		DoubleTurretArtilleryData.ShrapnelParticles = DoubleTurretArtilleryData.WeaponCalibre * ShrapnelAmountPerMM;
		DoubleTurretArtilleryData.ShrapnelPen = DoubleTurretArtilleryData.WeaponCalibre * ShrapnelPenPerMM;
		DoubleTurretArtilleryData.ProjectileMovementSpeed = BaseProjectileSpeed * ArtilleryProjectileSpeedMlt;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::PzIVG_DT_50MM_Artillery, DoubleTurretArtilleryData);
	}

	WeaponData.WeaponName = EWeaponName::KwK37_F_50MM;
	WeaponData.DamageType = ERTSDamageType::Fire;
	WeaponData.ShellType = EWeaponShellType::Shell_Fire;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_Fire};
	WeaponData.WeaponCalibre = 50;
	WeaponData.TNTExplosiveGrams = 36;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre + DamagePerMM_FireProjectileBonus * WeaponData.
		WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = MediumCannonRange;
	WeaponData.ArmorPen = 76;
	WeaponData.ArmorPenMaxRange = 62;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 4;
	WeaponData.BaseCooldown = 0.5;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 80;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 0.9f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::KwK37_F_50MM, WeaponData);


	// https://wiki.warthunder.com/Pz.III_M
	WeaponData.WeaponName = EWeaponName::KwK39_1_50MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_HE};
	WeaponData.WeaponCalibre = 50.f;
	WeaponData.TNTExplosiveGrams = 38;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = MediumCannonRange;
	WeaponData.ArmorPen = 101;
	WeaponData.ArmorPenMaxRange = 83;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 3.7f;
	WeaponData.BaseCooldown = 0.5;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 80;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::KwK39_1_50MM, WeaponData);

	// Pz I Bison Direct Fire: a long 50mm with a faster reload, more range and more pen than the Pz III M's KwK 39/1.
	{
		constexpr float BisonRangeMlt = 1.1f;
		constexpr float BisonLongBarrelSpeedMlt = 1.1f;
		FWeaponData BisonData = {};
		BisonData.WeaponName = EWeaponName::PzI_Bison_L60_50MM;
		BisonData.DamageType = ERTSDamageType::Kinetic;
		BisonData.ShellType = EWeaponShellType::Shell_APHE;
		BisonData.ShellTypes = {EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_HE};
		BisonData.WeaponCalibre = 50.f;
		BisonData.TNTExplosiveGrams = 38;
		BisonData.BaseDamage = DamagePerMM * BisonData.WeaponCalibre
			+ BisonData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
		BisonData.DamageFlux = DamageFluxPercentage;
		BisonData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(MediumCannonRange * BisonRangeMlt, 10);
		BisonData.ArmorPen = 110;
		BisonData.ArmorPenMaxRange = 90;
		BisonData.MagCapacity = 1;
		BisonData.ReloadSpeed = 3.f;
		BisonData.BaseCooldown = 0.5;
		BisonData.CooldownFlux = CooldownFluxPercentage;
		BisonData.Accuracy = 85;
		BisonData.ShrapnelRange = BisonData.WeaponCalibre * ShrapnelRangePerMM;
		BisonData.ShrapnelDamage = BisonData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
		BisonData.ShrapnelParticles = BisonData.WeaponCalibre * ShrapnelAmountPerMM;
		BisonData.ShrapnelPen = BisonData.WeaponCalibre * ShrapnelPenPerMM;
		BisonData.ProjectileMovementSpeed = BaseProjectileSpeed * BisonLongBarrelSpeedMlt;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::PzI_Bison_L60_50MM, BisonData);
	}

	WeaponData.WeaponName = EWeaponName::KwK39_Rockets;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_HEAT;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_HEAT};
	WeaponData.WeaponCalibre = 20.f;
	WeaponData.TNTExplosiveGrams = 0.f;
	WeaponData.BaseDamage = 50.f;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = MediumCannonRange;
	WeaponData.ArmorPen = 75.f;
	WeaponData.ArmorPenMaxRange = 65.f;
	WeaponData.MagCapacity = 4;
	WeaponData.ReloadSpeed = 8.f;
	WeaponData.BaseCooldown = 0.25f;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 80;
	WeaponData.ShrapnelRange = 180.f;
	WeaponData.ShrapnelDamage = 20.f;
	WeaponData.ShrapnelParticles = 35;
	WeaponData.ShrapnelPen = 0.f;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::KwK39_Rockets, WeaponData);

	WeaponData.WeaponName = EWeaponName::PanzerRifle_50mm;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE};
	WeaponData.WeaponCalibre = 50.f;
	WeaponData.TNTExplosiveGrams = 38;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = MediumCannonRange;
	WeaponData.ArmorPen = 101;
	WeaponData.ArmorPenMaxRange = 83;
	WeaponData.MagCapacity = 3;
	WeaponData.ReloadSpeed = 5.f;
	WeaponData.BaseCooldown = 0.5;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 60;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::PanzerRifle_50mm, WeaponData);

	// Puma has faster reload.
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 3.3f;
	WeaponData.WeaponName = EWeaponName::KwK39_1_50MM_Puma;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::KwK39_1_50MM_Puma, WeaponData);

	// Pak 38 bxp has fast reload and higher accuracy.
	WeaponData.WeaponName = EWeaponName::Pak38_50MM;
	WeaponData.ReloadSpeed = 3.3f;
	WeaponData.Accuracy = 90;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Pak38_50MM, WeaponData);

	WeaponData.WeaponName = EWeaponName::Pak38_50MM_TW;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Pak38_50MM_TW, WeaponData);

	// SU-57: the American 57mm M1, between the 5 cm Pak 38 and the 76mm ZiS-3 in every value.
	// TUNABLE, untested balance numbers.
	{
		FWeaponData M1Data = WeaponData;
		M1Data.WeaponName = EWeaponName::M1_57MM;
		M1Data.WeaponCalibre = 57;
		M1Data.TNTExplosiveGrams = 40;
		M1Data.BaseDamage = DamagePerMM * M1Data.WeaponCalibre
			+ M1Data.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
		M1Data.ArmorPen = 122;
		M1Data.ArmorPenMaxRange = 104;
		M1Data.ReloadSpeed = 4.f;
		M1Data.Accuracy = 85;
		M1Data.ShrapnelRange = M1Data.WeaponCalibre * ShrapnelRangePerMM;
		M1Data.ShrapnelDamage = M1Data.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
		M1Data.ShrapnelParticles = M1Data.WeaponCalibre * ShrapnelAmountPerMM;
		M1Data.ShrapnelPen = M1Data.WeaponCalibre * ShrapnelPenPerMM;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::M1_57MM, M1Data);
	}

	// Panzer IV F1, short barrel 75mm
	// https://old-wiki.warthunder.com/KwK37_(75_mm)
	WeaponData.WeaponName = EWeaponName::KwK37_75MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {
		EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_HE
	};
	WeaponData.WeaponCalibre = 75;
	WeaponData.TNTExplosiveGrams = 73;
	WeaponData.BaseDamage = (DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams) * LowVelocityDamageMlt;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
		DeveloperSettings::GameBalance::Ranges::LightArtilleryRange * 1.1, 100);
	WeaponData.ArmorPen = 51;
	WeaponData.ArmorPenMaxRange = 45;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 4.3;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 76;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM
		* DeveloperSettings::GameBalance::Weapons::KwK37ShrapnelRangeMlt;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram
		* DeveloperSettings::GameBalance::Weapons::KwK37ShrapnelDamageMlt;
	WeaponData.ShrapnelVsInfantryMlt = DeveloperSettings::GameBalance::Weapons::KwK37ShrapnelVsInfantryMlt;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::KwK37_75MM, WeaponData);
	// Reset so the weapons that reuse WeaponData below do not inherit the KwK 37's infantry splash bonus.
	WeaponData.ShrapnelVsInfantryMlt = 1.f;

	// Sd.Kfz. 250 Howitzer: the KwK 37's short 75mm firing HE only; slower to load and weak against armour.
	{
		using DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
		constexpr float HowitzerRangeMlt = 1.1f;
		constexpr float HowitzerProjectileSpeedMlt = 0.85f;
		// Effective HE pen; HE is the only shell and the projectile multiplies pen with HE_ArmorPenMlt, so we
		// neutralize it here (as the mortars do). Under HE the max range pen equals the base pen.
		constexpr float HowitzerEffectiveArmorPen = 20.f;
		constexpr float HowitzerEffectiveArmorPenMaxRange = 18.f;
		FWeaponData HowitzerData = {};
		HowitzerData.WeaponName = EWeaponName::KwK37_75MM_HE_Sdkfz250;
		HowitzerData.DamageType = ERTSDamageType::Kinetic;
		HowitzerData.ShellType = EWeaponShellType::Shell_HE;
		HowitzerData.ShellTypes = {EWeaponShellType::Shell_HE};
		HowitzerData.WeaponCalibre = 75;
		HowitzerData.TNTExplosiveGrams = 73;
		HowitzerData.BaseDamage = (DamagePerMM * HowitzerData.WeaponCalibre
			+ HowitzerData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams) * LowVelocityDamageMlt;
		HowitzerData.DamageFlux = DamageFluxPercentage;
		HowitzerData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
			DeveloperSettings::GameBalance::Ranges::LightArtilleryRange * HowitzerRangeMlt, 100);
		HowitzerData.ArmorPen = HowitzerEffectiveArmorPen / HE_ArmorPenMlt;
		HowitzerData.ArmorPenMaxRange = HowitzerEffectiveArmorPenMaxRange / HE_ArmorPenMlt;
		HowitzerData.MagCapacity = 1;
		HowitzerData.ReloadSpeed = 5.5f;
		HowitzerData.BaseCooldown = 1;
		HowitzerData.CooldownFlux = CooldownFluxPercentage;
		HowitzerData.Accuracy = 72;
		// Same gun as the Pz IV F1: same anti-infantry splash.
		HowitzerData.ShrapnelRange = HowitzerData.WeaponCalibre * ShrapnelRangePerMM
			* DeveloperSettings::GameBalance::Weapons::KwK37ShrapnelRangeMlt;
		HowitzerData.ShrapnelDamage = HowitzerData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram
			* DeveloperSettings::GameBalance::Weapons::KwK37ShrapnelDamageMlt;
		HowitzerData.ShrapnelVsInfantryMlt = DeveloperSettings::GameBalance::Weapons::KwK37ShrapnelVsInfantryMlt;
		HowitzerData.ShrapnelParticles = HowitzerData.WeaponCalibre * ShrapnelAmountPerMM;
		HowitzerData.ShrapnelPen = HowitzerData.WeaponCalibre * ShrapnelPenPerMM;
		HowitzerData.ProjectileMovementSpeed = BaseProjectileSpeed * HowitzerProjectileSpeedMlt;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::KwK37_75MM_HE_Sdkfz250, HowitzerData);
	}

	// https://wiki.warthunder.com/Pz.Bef.Wg.IV_J
	// Also used on Hetzer.
	WeaponData.WeaponName = EWeaponName::KwK40_L48_75MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {
		EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_HE, EWeaponShellType::Shell_APCR,
		EWeaponShellType::Shell_HEAT, EWeaponShellType::Shell_APHEBC
	};
	WeaponData.WeaponCalibre = 75;
	WeaponData.TNTExplosiveGrams = 73;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = MediumCannonRange;
	WeaponData.ArmorPen = 143;
	WeaponData.ArmorPenMaxRange = 130;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 5.9f;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 85;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::KwK40_L48_75MM, WeaponData);

	WeaponData.Range = MediumAssaultCannonRange;
	WeaponData.ReloadSpeed = 6.2f;
	WeaponData.WeaponName = EWeaponName::Pak39_L_48_75MM;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Pak39_L_48_75MM, WeaponData);

	// Stug has better reload.
	WeaponData.WeaponName = EWeaponName::StuK40_L48_75MM;
	WeaponData.ReloadSpeed = 5.0f;
	WeaponData.Range = MediumAssaultCannonRange;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::StuK40_L48_75MM, WeaponData);

	// Marder cannon.
	WeaponData.WeaponName = EWeaponName::Pak40_3_L46_75MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	// Pz jager type uses only APCR shells.
	WeaponData.ShellType = EWeaponShellType::Shell_APCR;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APCR};
	WeaponData.WeaponCalibre = 75;
	WeaponData.TNTExplosiveGrams = 73;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(MediumAssaultCannonRange * 1.2, 10);
	WeaponData.ArmorPen = 148;
	WeaponData.ArmorPenMaxRange = 135;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 5.9f;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 94;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Pak40_3_L46_75MM, WeaponData);

	WeaponData.WeaponName = EWeaponName::Pak40_3_L46_75MM_TW;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Pak40_3_L46_75MM_TW, WeaponData);

	WeaponData.WeaponName = EWeaponName::Pak40_3_L46_75MM_Sdkfz251;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ReloadSpeed = 5.9f;
	WeaponData.Accuracy = 88;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Pak40_3_L46_75MM_Sdkfz251, WeaponData);

	// https://wiki.warthunder.com/Maus
	WeaponData.WeaponName = EWeaponName::KwK44_L_36_5_75MM;
	WeaponData.ShellType = EWeaponShellType::Shell_HEAT;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_HEAT};
	// Note: calibre/TNT carry from previous block in original; preserved
	WeaponData.ArmorPen = 80;
	WeaponData.ArmorPenMaxRange = 80;
	WeaponData.ReloadSpeed = 4.0f;
	WeaponData.Accuracy = 85;
	WeaponData.Range = MediumCannonRange;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::KwK44_L_36_5_75MM, WeaponData);
	// E100 has same secondary.
	WeaponData.WeaponName = EWeaponName::KwK44_L_36_5_75MM_E100;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::KwK44_L_36_5_75MM_E100, WeaponData);

	// https://wiki.warthunder.com/Panther_G
	// Special; take 10 m pen
	WeaponData.WeaponName = EWeaponName::KwK42_75MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {
		EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_APCR, EWeaponShellType::Shell_HE,
		EWeaponShellType::Shell_HEAT,
		EWeaponShellType::Shell_APHEBC
	};
	WeaponData.WeaponCalibre = 75;
	WeaponData.TNTExplosiveGrams = 86;
	WeaponData.BaseDamage = (DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams) * HighVelocityDamageMlt;
	WeaponData.DamageFlux = DamageFluxPercentage;
	// Range left as HeavyCannonRange in original; calibre puts it in Medium category by your spec
	WeaponData.Range = DeveloperSettings::GameBalance::Ranges::HeavyCannonRange;
	WeaponData.ArmorPen = 192;
	WeaponData.ArmorPenMaxRange = 188;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 7.8f;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 98;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = HighVelocityProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::KwK42_75MM, WeaponData);
	WeaponData.WeaponName = EWeaponName::KWK42_75MM_PantherD;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::KWK42_75MM_PantherD, WeaponData);

	// Pak42 L/70 (Jagdpanzer IV/70): the Panther's gun, less accurate in the cramped medium casemate.
	{
		const int32 Pak42Accuracy = 95;
		WeaponData.WeaponName = EWeaponName::Pak42_L70_75MM;
		// No APCR: that shell is what the Ambush variant is for.
		WeaponData.ShellTypes = {
			EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_HE, EWeaponShellType::Shell_HEAT,
			EWeaponShellType::Shell_APHEBC
		};
		WeaponData.Accuracy = Pak42Accuracy;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::Pak42_L70_75MM, WeaponData);

		// Jagdpanzer IV/70 Ambush: the same Pak 42 with APCR as its only shell, so the ammo picker cannot switch it
		// back. The APCR multipliers are applied when firing, so every stat stays the Pak 42's.
		FWeaponData Pak42ApcrData = WeaponData;
		Pak42ApcrData.WeaponName = EWeaponName::Pak42_L70_75MM_APCR;
		Pak42ApcrData.ShellType = EWeaponShellType::Shell_APCR;
		Pak42ApcrData.ShellTypes = {EWeaponShellType::Shell_APCR};
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::Pak42_L70_75MM_APCR, Pak42ApcrData);
	}

	// F-34 76mm family
	WeaponData.WeaponName = EWeaponName::F_34_76MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_HE};
	WeaponData.WeaponCalibre = 76;
	WeaponData.TNTExplosiveGrams = 79;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = MediumCannonRange;
	// BR-350SP solid shot: 96 mm at 100 m, 87 mm at 500 m.
	WeaponData.ArmorPen = 96;
	WeaponData.ArmorPenMaxRange = 87;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 6.9f;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 80;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::F_34_76MM, WeaponData);

	// F-34 76mm for T34E.
	WeaponData.WeaponName = EWeaponName::F_34_T34E;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::F_34_T34E, WeaponData);

	WeaponData.WeaponName = EWeaponName::ZIS_3_76MM;
	WeaponData.TNTExplosiveGrams = 89;
	WeaponData.ArmorPen = 142;
	WeaponData.ArmorPenMaxRange = 128;
	WeaponData.ReloadSpeed = 5;
	WeaponData.Accuracy = 80;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::ZIS_3_76MM, WeaponData);

	WeaponData.WeaponName = EWeaponName::ZIS_3_76MM_TW;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::ZIS_3_76MM_TW, WeaponData);

	// SU-76 gun
	{
		const float Su76HeArmorPen = 61.f;
		const int32 Su76Accuracy = 85;

		FWeaponData Su76WeaponData = WeaponData;
		Su76WeaponData.WeaponName = EWeaponName::ZIS_3_76MM_SU76;
		Su76WeaponData.DamageType = ERTSDamageType::Kinetic;
		Su76WeaponData.ShellType = EWeaponShellType::Shell_HE;
		Su76WeaponData.ShellTypes = {EWeaponShellType::Shell_HE, EWeaponShellType::Shell_HEAT};
		Su76WeaponData.WeaponCalibre = 76;
		Su76WeaponData.TNTExplosiveGrams = 89;
		Su76WeaponData.BaseDamage = DamagePerMM * Su76WeaponData.WeaponCalibre
			+ Su76WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
		Su76WeaponData.DamageFlux = DamageFluxPercentage;
		Su76WeaponData.Range = MediumCannonRange;
		// HE is the starting shell for this gun but the projectile multiplies with this factor so we neutralize it.
		Su76WeaponData.ArmorPen = Su76HeArmorPen / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
		Su76WeaponData.ArmorPenMaxRange = Su76HeArmorPen /
			DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
		Su76WeaponData.MagCapacity = 1;
		Su76WeaponData.ReloadSpeed = 5.0f;
		Su76WeaponData.BaseCooldown = 1;
		Su76WeaponData.CooldownFlux = CooldownFluxPercentage;
		Su76WeaponData.Accuracy = Su76Accuracy;
		Su76WeaponData.ShrapnelRange = Su76WeaponData.WeaponCalibre * ShrapnelRangePerMM;
		Su76WeaponData.ShrapnelDamage = Su76WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
		Su76WeaponData.ShrapnelParticles = Su76WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
		Su76WeaponData.ShrapnelPen = Su76WeaponData.WeaponCalibre * ShrapnelPenPerMM;
		Su76WeaponData.ProjectileMovementSpeed = HEProjectileSpeed;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::ZIS_3_76MM_SU76, Su76WeaponData);
	}

	// L-10 T-28
	WeaponData.WeaponName = EWeaponName::L_10_76MM;
	WeaponData.TNTExplosiveGrams = 90;
	WeaponData.ArmorPen = 85;
	WeaponData.ArmorPenMaxRange = 77;
	WeaponData.ReloadSpeed = 5;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::L_10_76MM, WeaponData);

	{
		// Director of Forge T-28 "Cheshuya": HEAT keeps its penetration at any range; the shell type raises it further.
		// TUNABLE, untested balance numbers.
		constexpr float CheshuyaHeatArmorPen = 85.f;
		FWeaponData HeatData = WeaponData;
		HeatData.WeaponName = EWeaponName::L_10_76MM_HEAT;
		HeatData.ShellType = EWeaponShellType::Shell_HEAT;
		HeatData.ShellTypes = {EWeaponShellType::Shell_HEAT, EWeaponShellType::Shell_HE};
		HeatData.ArmorPen = CheshuyaHeatArmorPen;
		HeatData.ArmorPenMaxRange = CheshuyaHeatArmorPen;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::L_10_76MM_HEAT, HeatData);
	}

	// https://wiki.warthunder.com/KV-1_(L-11)
	// Cramped turret; stock reload.
	WeaponData.WeaponName = EWeaponName::L_11_76MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.TNTExplosiveGrams = 79;
	WeaponData.ArmorPen = 76;
	WeaponData.ArmorPenMaxRange = 70;
	WeaponData.ReloadSpeed = 7.1f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::L_11_76MM, WeaponData);

	// SMK main gun: the same L-11 shell in the big barbette turret (roomier, two loaders): faster reload, a
	// little more range from the raised gun.
	{
		FWeaponData SmkWeaponData = WeaponData;
		SmkWeaponData.WeaponName = EWeaponName::L_11_76MM_SMK;
		SmkWeaponData.ReloadSpeed = 6.0f;
		SmkWeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(WeaponData.Range * 1.05f, 10);
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::L_11_76MM_SMK, SmkWeaponData);
	}

	{
		const float Kv1ArcArmorPen = 76.f;

		FWeaponData Kv1ArcWeaponData = WeaponData;
		Kv1ArcWeaponData.WeaponName = EWeaponName::L_14_122MM_Arc;
		Kv1ArcWeaponData.DamageType = ERTSDamageType::Kinetic;
		Kv1ArcWeaponData.ShellType = EWeaponShellType::Shell_HE;
		Kv1ArcWeaponData.ShellTypes = {EWeaponShellType::Shell_HE};
		Kv1ArcWeaponData.WeaponCalibre = 122;
		Kv1ArcWeaponData.TNTExplosiveGrams = 140;
		Kv1ArcWeaponData.BaseDamage = DamagePerMM * Kv1ArcWeaponData.WeaponCalibre
			+ Kv1ArcWeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
		Kv1ArcWeaponData.DamageFlux = DamageFluxPercentage;
		Kv1ArcWeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
			DeveloperSettings::GameBalance::Ranges::HeavyArtilleryRange * 0.92, 100);
		// He is the only shell used for this gun but the projectile multiplies with this factor so we neutralize it.
		Kv1ArcWeaponData.ArmorPen = Kv1ArcArmorPen /
			DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
		Kv1ArcWeaponData.ArmorPenMaxRange = Kv1ArcArmorPen /
			DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
		Kv1ArcWeaponData.MagCapacity = 1;
		Kv1ArcWeaponData.ReloadSpeed = 10.5f;
		Kv1ArcWeaponData.BaseCooldown = 1;
		Kv1ArcWeaponData.CooldownFlux = CooldownFluxPercentage;
		Kv1ArcWeaponData.Accuracy = 50;
		Kv1ArcWeaponData.ShrapnelRange = Kv1ArcWeaponData.WeaponCalibre * ShrapnelRangePerMM;
		Kv1ArcWeaponData.ShrapnelDamage = Kv1ArcWeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
		Kv1ArcWeaponData.ShrapnelParticles = Kv1ArcWeaponData.WeaponCalibre * ShrapnelAmountPerMM;
		Kv1ArcWeaponData.ShrapnelPen = Kv1ArcWeaponData.WeaponCalibre * ShrapnelPenPerMM;
		Kv1ArcWeaponData.ProjectileMovementSpeed = HEProjectileSpeed;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::L_14_122MM_Arc, Kv1ArcWeaponData);
	}

	// https://wiki.warthunder.com/KV-1E
	// Faster reload than L_11.
	WeaponData.WeaponName = EWeaponName::F_35_76MM;
	WeaponData.ReloadSpeed = 6.0f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::F_35_76MM, WeaponData);

	// https://wiki.warthunder.com/KV-1S
	// Reload between F-35 and L-11 and better pen
	WeaponData.WeaponName = EWeaponName::ZIS_5_76MM;
	WeaponData.ReloadSpeed = 6.9f;
	WeaponData.ArmorPen = 94;
	WeaponData.ArmorPenMaxRange = 84;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::ZIS_5_76MM, WeaponData);

	// https://wiki.warthunder.com/T-28_(1938)
	// Cramped turret; stock reload.
	WeaponData.WeaponName = EWeaponName::KT_28_76MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_HE};
	WeaponData.WeaponCalibre = 76;
	WeaponData.TNTExplosiveGrams = 75;
	WeaponData.BaseDamage = (DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams) * LowVelocityDamageMlt;
	WeaponData.Range = MediumCannonRange;
	WeaponData.ArmorPen = 37;
	WeaponData.ArmorPenMaxRange = 34;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 4.0f;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = DamageFluxPercentage; // preserved original naming pattern
	WeaponData.Accuracy = 80;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = HEProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::KT_28_76MM, WeaponData);

	// Longer reload for cramped turrets
	WeaponData.ReloadSpeed = 6.0f;
	WeaponData.WeaponName = EWeaponName::KT_28_76MM_T24;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::KT_28_76MM_T24, WeaponData);
	WeaponData.WeaponName = EWeaponName::KT_28_76MM_BT;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::KT_28_76MM_BT, WeaponData);
}

void ACPPGameState::InitAllGameHeavyWeapons()
{
	// ---------------- Heavy: calibre >= 80mm ----------------

	FWeaponData WeaponData;
	using DeveloperSettings::GameBalance::Weapons::DamagePerMM;
	using DeveloperSettings::GameBalance::Weapons::DamagePerTNTEquivalentGrams;
	using DeveloperSettings::GameBalance::Weapons::GetCannonDamageTNTGrams;
	using DeveloperSettings::GameBalance::Weapons::GetCannonShrapnelDamage;
	using DeveloperSettings::GameBalance::Weapons::HighVelocityDamageMlt;
	using DeveloperSettings::GameBalance::Weapons::DamageFluxPercentage;
	using DeveloperSettings::GameBalance::Weapons::CooldownFluxPercentage;

	// Shrapnel settings.
	using DeveloperSettings::GameBalance::Weapons::ShrapnelAmountPerMM;
	using DeveloperSettings::GameBalance::Weapons::ShrapnelRangePerMM;
	using DeveloperSettings::GameBalance::Weapons::ShrapnelPenPerMM;
	using DeveloperSettings::GameBalance::Weapons::ShrapnelDamagePerTNTGram;

	// Projectile Settings.
	using DeveloperSettings::GamePlay::Projectile::BaseProjectileSpeed;
	using DeveloperSettings::GamePlay::Projectile::HighVelocityProjectileSpeed;
	using DeveloperSettings::GamePlay::Projectile::HEProjectileSpeed;

	// Range Settings.
	using DeveloperSettings::GameBalance::Ranges::HeavyCannonRange;
	using DeveloperSettings::GameBalance::Ranges::MediumArtilleryRange;
	using DeveloperSettings::GameBalance::Ranges::LightCannonRange;

	using DeveloperSettings::GameBalance::Weapons::MortarAOEMlt;

	const float PanzerSchreckTNTPerMM = 55.f / 88.f;
	const int32 PanzerwerferMagCapacity = 10;
	const float PanzerwerferReloadSpeed = 30.f;
	const float PanzerwerferBaseCooldown = 0.5f;
	const float PanzerwerferFiredArmorPen = 120.f;


	// PanzerSchreck (88mm; HEAT)
	WeaponData.WeaponName = EWeaponName::PanzerSchreck;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_HEAT;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_HEAT};
	WeaponData.WeaponCalibre = 88;
	WeaponData.TNTExplosiveGrams = 55;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = DeveloperSettings::GameBalance::Ranges::BasicSmallArmsRange;
	// Gets multiplied with 1.2 for heat rounds.
	WeaponData.ArmorPen = 150 * 0.8f;
	WeaponData.ArmorPenMaxRange = 100 * 0.8f;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 8;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 70;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = DeveloperSettings::GamePlay::Projectile::BaseProjectileSpeed * 0.9f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::PanzerSchreck, WeaponData);

	// The Panzerschreck foxhole: the same rocket at the same short range; its own entry so the emplacement is balanced
	// apart from the infantry weapon.
	WeaponData.WeaponName = EWeaponName::PanzerSchreck_Pit;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::PanzerSchreck_Pit, WeaponData);

	// Raketenwerfer 43 "Puppchen" (88mm; HEAT): the Panzerschreck's rocket with a cartridge base, fired from a small
	// carriage through a breech: steadier and further than from the shoulder, and a quicker drill.
	constexpr float PuppchenArmorPenMlt = 1.1f;
	constexpr float PuppchenReloadSpeed = 6.f;
	constexpr float PuppchenAccuracy = 78.f;
	WeaponData.WeaponName = EWeaponName::Raketenwerfer43_88MM;
	WeaponData.Range = DeveloperSettings::GameBalance::Ranges::LightCannonRange;
	WeaponData.ArmorPen *= PuppchenArmorPenMlt;
	WeaponData.ArmorPenMaxRange *= PuppchenArmorPenMlt;
	WeaponData.ReloadSpeed = PuppchenReloadSpeed;
	WeaponData.Accuracy = PuppchenAccuracy;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Raketenwerfer43_88MM, WeaponData);

	// Panzerwerfer (150mm; HEAT)
	WeaponData.WeaponName = EWeaponName::Panzerwerfer;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_HEAT;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_HEAT};
	WeaponData.WeaponCalibre = 150;
	WeaponData.TNTExplosiveGrams = PanzerSchreckTNTPerMM * WeaponData.WeaponCalibre;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = MediumArtilleryRange;
	WeaponData.ArmorPen = PanzerwerferFiredArmorPen
		/ DeveloperSettings::GameBalance::Weapons::Projectiles::HEAT_ArmorPenMlt;
	WeaponData.ArmorPenMaxRange = PanzerwerferFiredArmorPen
		/ DeveloperSettings::GameBalance::Weapons::Projectiles::HEAT_ArmorPenMlt;
	WeaponData.MagCapacity = PanzerwerferMagCapacity;
	WeaponData.ReloadSpeed = PanzerwerferReloadSpeed;
	WeaponData.BaseCooldown = PanzerwerferBaseCooldown;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 30;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = DeveloperSettings::GamePlay::Projectile::BaseProjectileSpeed * 0.9f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Panzerwerfer, WeaponData);

	// Nebelwerfer 41 (150mm; the Panzerwerfer's rocket from six towed tubes). The smaller magazine reloads quicker, so the
	// sustained rate of fire stays that of the Panzerwerfer; two loaders carry three rockets each in this time.
	constexpr int32 NebelwerferMagCapacity = 6;
	constexpr float NebelwerferReloadSpeed = 18.f;
	WeaponData.WeaponName = EWeaponName::Nebelwerfer_150MM_TW;
	WeaponData.MagCapacity = NebelwerferMagCapacity;
	WeaponData.ReloadSpeed = NebelwerferReloadSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Nebelwerfer_150MM_TW, WeaponData);

	// Bazooka (50mm; HEAT)
	WeaponData.WeaponName = EWeaponName::Bazooka_50MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_HEAT;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_HEAT};
	WeaponData.WeaponCalibre = 50;
	WeaponData.TNTExplosiveGrams = 40;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = DeveloperSettings::GameBalance::Ranges::BasicSmallArmsRange;
	// Gets multiplied with 1.2 for heat rounds.
	WeaponData.ArmorPen = 110 * 0.8f;
	WeaponData.ArmorPenMaxRange = 80 * 0.8f;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 5;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 70;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = DeveloperSettings::GamePlay::Projectile::BaseProjectileSpeed * 0.9f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Bazooka_50MM, WeaponData);

	// PIAT: the Bazooka's damage and penetration, a slower reload because the spring is cocked by hand.
	constexpr float PiatCalibre = 83.f;
	constexpr float PiatReloadSpeed = 6.f;
	FWeaponData PiatData = WeaponData;
	PiatData.WeaponName = EWeaponName::PIAT_83MM;
	PiatData.WeaponCalibre = PiatCalibre;
	PiatData.ReloadSpeed = PiatReloadSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::PIAT_83MM, PiatData);

	// https://wiki.warthunder.com/T-34-85
	// Cramped turret; stock reload.
	WeaponData.WeaponName = EWeaponName::ZIS_S_53_85MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_HE};
	WeaponData.WeaponCalibre = 85;
	WeaponData.TNTExplosiveGrams = 88;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = HeavyCannonRange;
	WeaponData.ArmorPen = 143;
	WeaponData.ArmorPenMaxRange = 126;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 9.6f;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 80;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::ZIS_S_53_85MM, WeaponData);

	{
		// Director of Harvest T-28 "Three Sisters": the 85 mm in a roomy turret with two loaders.
		// TUNABLE, untested balance numbers.
		constexpr float ThreeSistersReloadSeconds = 5.f;
		FWeaponData ThreeSistersData = WeaponData;
		ThreeSistersData.WeaponName = EWeaponName::ZIS_S_53_85MM_T28;
		ThreeSistersData.ArmorPen = 120;
		ThreeSistersData.ArmorPenMaxRange = 105;
		ThreeSistersData.ReloadSpeed = ThreeSistersReloadSeconds;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::ZIS_S_53_85MM_T28, ThreeSistersData);
	}

	{
		// Faster reload for TD.
		const float Su85ReloadSpeedMlt = 0.67f;

		WeaponData.WeaponName = EWeaponName::D_5S_85MM_SU85;
		WeaponData.DamageType = ERTSDamageType::Kinetic;
		WeaponData.ShellType = EWeaponShellType::Shell_APHE;
		WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_HE};
		WeaponData.ReloadSpeed = 9.6f * Su85ReloadSpeedMlt;
		WeaponData.Accuracy = 85;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::D_5S_85MM_SU85, WeaponData);
	}

	// https://wiki.warthunder.com/Tiger_E
	WeaponData.WeaponName = EWeaponName::QF_37In_94MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_HE};
	// 3.7 inch gun is 94 mm 
	WeaponData.WeaponCalibre = 94;
	WeaponData.TNTExplosiveGrams = 95;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = HeavyCannonRange;
	WeaponData.ArmorPen = 162;
	WeaponData.ArmorPenMaxRange = 151;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 8;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 90;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = HighVelocityProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::QF_37In_94MM, WeaponData);

	// KS-30 130mm: fires the ISU-130's S-26 shell, so it shares that gun's filler, pen and reload.
	WeaponData.WeaponName = EWeaponName::KS30_130MM_TW;
	WeaponData.WeaponCalibre = 130;
	WeaponData.TNTExplosiveGrams = 640;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ GetCannonDamageTNTGrams(WeaponData.TNTExplosiveGrams) * DamagePerTNTEquivalentGrams;
	WeaponData.ArmorPen = 215;
	WeaponData.ArmorPenMaxRange = 200;
	WeaponData.ReloadSpeed = 13;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = GetCannonShrapnelDamage(WeaponData.TNTExplosiveGrams);
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::KS30_130MM_TW, WeaponData);

	// https://wiki.warthunder.com/IS-1#:~:text=...
	// Better reload than the zis variant and better explosive filler.	
	WeaponData.WeaponName = EWeaponName::DT_5_85MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_HE};
	WeaponData.WeaponCalibre = 85;
	WeaponData.TNTExplosiveGrams = 92;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = HeavyCannonRange;
	WeaponData.ArmorPen = 143;
	WeaponData.ArmorPenMaxRange = 126;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 7.4f;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 90;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::DT_5_85MM, WeaponData);

	// https://wiki.warthunder.com/Tiger_E
	WeaponData.WeaponName = EWeaponName::KwK36_88MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {
		EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_APHEBC, EWeaponShellType::Shell_APCR,
		EWeaponShellType::Shell_HE, EWeaponShellType::Shell_HEAT
	};
	WeaponData.WeaponCalibre = 88;
	WeaponData.TNTExplosiveGrams = 109;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.Range = HeavyCannonRange;
	WeaponData.ArmorPen = 162;
	WeaponData.ArmorPenMaxRange = 151;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 8;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 90;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = HighVelocityProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::KwK36_88MM, WeaponData);
	WeaponData.WeaponName = EWeaponName::Kwk36_88MM_TigerH1;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Kwk36_88MM_TigerH1, WeaponData);

	WeaponData.WeaponName = EWeaponName::Flak37_88MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_APCR, EWeaponShellType::Shell_HE};
	WeaponData.WeaponCalibre = 88;
	WeaponData.TNTExplosiveGrams = 109;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.Range = HeavyCannonRange;
	WeaponData.ArmorPen = 151;
	WeaponData.ArmorPenMaxRange = 151;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 5;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 90;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = HighVelocityProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Flak37_88MM, WeaponData);

	WeaponData.WeaponName = EWeaponName::Flak37_88MM_TW;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Flak37_88MM_TW, WeaponData);

	// https://wiki.warthunder.com/Jagdpanther_G1
	WeaponData.WeaponName = EWeaponName::Pak43_88MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_HE};
	WeaponData.WeaponCalibre = 88;
	WeaponData.TNTExplosiveGrams = 109;
	WeaponData.BaseDamage = (DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams) * HighVelocityDamageMlt;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
		DeveloperSettings::GameBalance::Ranges::HeavyAssaultCannonRange * 1.2, 10);
	WeaponData.ArmorPen = 232;
	WeaponData.ArmorPenMaxRange = 222;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 7.5f;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 95;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = HighVelocityProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Pak43_88MM, WeaponData);

	// https://wiki.warthunder.com/Panther_II
	WeaponData.WeaponName = EWeaponName::KwK43_88MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_APCR, EWeaponShellType::Shell_HE};
	WeaponData.WeaponCalibre = 88;
	WeaponData.TNTExplosiveGrams = 109;
	WeaponData.BaseDamage = (DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams) * HighVelocityDamageMlt;
	WeaponData.Range = HeavyCannonRange;
	WeaponData.ArmorPen = 232;
	WeaponData.ArmorPenMaxRange = 222;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 8;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 95;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = HighVelocityProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::KwK43_88MM, WeaponData);
	WeaponData.WeaponName = EWeaponName::KwK43_88MM_PantherII;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::KwK43_88MM_PantherII, WeaponData);

	// E-50 Ausf. F: the long 8.8 cm KwK 44 L/100 (King Tiger shell, longer barrel).
	// More pen, range and accuracy than the KwK 43, and a faster reload in the roomier turret.
	WeaponData.WeaponName = EWeaponName::KwK44_88MM_E50;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_APCR, EWeaponShellType::Shell_HE};
	WeaponData.WeaponCalibre = 88;
	WeaponData.TNTExplosiveGrams = 109;
	WeaponData.BaseDamage = (DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams) * HighVelocityDamageMlt;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(HeavyCannonRange * 1.1, 10);
	WeaponData.ArmorPen = 256;
	WeaponData.ArmorPenMaxRange = 245;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 7;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 97;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = HighVelocityProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::KwK44_88MM_E50, WeaponData);

	// https://wiki.warthunder.com/Tiger_II_(10.5_cm_Kw.K)
	// Cramped turret; stock reload.
	WeaponData.WeaponName = EWeaponName::KwKL_68_105MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_APCR, EWeaponShellType::Shell_HE};
	WeaponData.WeaponCalibre = 105;
	WeaponData.TNTExplosiveGrams = 343;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ GetCannonDamageTNTGrams(WeaponData.TNTExplosiveGrams) * DamagePerTNTEquivalentGrams;
	WeaponData.Range = HeavyCannonRange;
	WeaponData.ArmorPen = 248;
	WeaponData.ArmorPenMaxRange = 234;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 10.5f;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 95;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = GetCannonShrapnelDamage(WeaponData.TNTExplosiveGrams);
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = HighVelocityProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::KwKL_68_105MM, WeaponData);

	// LeFH 18 105mm howitzer
	WeaponData.WeaponName = EWeaponName::LeFH_18_105MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_HE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_HE};
	WeaponData.WeaponCalibre = 105;
	WeaponData.TNTExplosiveGrams = 343;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ GetCannonDamageTNTGrams(WeaponData.TNTExplosiveGrams) * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = DeveloperSettings::GameBalance::Ranges::HowitzerArtilleryRange;
	WeaponData.ArmorPen = 46 / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
	WeaponData.ArmorPenMaxRange = 46 / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
	WeaponData.MagCapacity = 1;
	// WeaponData.ReloadSpeed = 16.2;
	WeaponData.ReloadSpeed = 8;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 25;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = GetCannonShrapnelDamage(WeaponData.TNTExplosiveGrams);
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = 0.5f * HEProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::LeFH_18_105MM, WeaponData);

	WeaponData.WeaponName = EWeaponName::LeFH_18_105MM_TW;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::LeFH_18_105MM_TW, WeaponData);

	WeaponData.WeaponName = EWeaponName::Morser_18_210MM_TW;
	WeaponData.WeaponCalibre = 210;
	WeaponData.TNTExplosiveGrams = 17200;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ GetCannonDamageTNTGrams(WeaponData.TNTExplosiveGrams) * DamagePerTNTEquivalentGrams;
	WeaponData.Range = DeveloperSettings::GameBalance::Ranges::HowitzerArtilleryRange;
	WeaponData.ArmorPen = 35 / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
	WeaponData.ArmorPenMaxRange = 35 / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
	WeaponData.ReloadSpeed = 15;
	WeaponData.Accuracy = 22;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = GetCannonShrapnelDamage(WeaponData.TNTExplosiveGrams);
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Morser_18_210MM_TW, WeaponData);

	// B-4 203mm: a 100 kg HE shell with about 15 kg of TNT. Local copies so the weapons below keep their values.
	FWeaponData B4WeaponData = WeaponData;
	B4WeaponData.WeaponName = EWeaponName::B4_203MM_TW;
	B4WeaponData.WeaponCalibre = 203;
	B4WeaponData.TNTExplosiveGrams = 15300;
	B4WeaponData.BaseDamage = DamagePerMM * B4WeaponData.WeaponCalibre
		+ GetCannonDamageTNTGrams(B4WeaponData.TNTExplosiveGrams) * DamagePerTNTEquivalentGrams;
	B4WeaponData.Range = DeveloperSettings::GameBalance::Ranges::HowitzerArtilleryRange;
	B4WeaponData.ArmorPen = 40 / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
	B4WeaponData.ArmorPenMaxRange = 40 / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
	B4WeaponData.ReloadSpeed = 15;
	B4WeaponData.Accuracy = 24;
	B4WeaponData.ShrapnelRange = B4WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	B4WeaponData.ShrapnelDamage = GetCannonShrapnelDamage(B4WeaponData.TNTExplosiveGrams);
	B4WeaponData.ShrapnelParticles = B4WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	B4WeaponData.ShrapnelPen = B4WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::B4_203MM_TW, B4WeaponData);

	// The gun pit loads every shell with its crane and shell tray (the reload is the crew animation), but
	// the fixed, surveyed position reaches further and lands closer.
	B4WeaponData.WeaponName = EWeaponName::B4_203MM_Pit;
	B4WeaponData.ReloadSpeed = 12;
	B4WeaponData.Accuracy = 34;
	B4WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
		DeveloperSettings::GameBalance::Ranges::HowitzerArtilleryRange * 1.25f, 100);
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::B4_203MM_Pit, B4WeaponData);

	// ML-20 152mm gun-howitzer: a 43.6 kg OF-540 HE shell with about 5.9 kg of TNT; faster to load than the B-4.
	FWeaponData ML20WeaponData = B4WeaponData;
	ML20WeaponData.WeaponName = EWeaponName::ML20_152MM_TW;
	ML20WeaponData.WeaponCalibre = 152;
	ML20WeaponData.TNTExplosiveGrams = 5860;
	ML20WeaponData.BaseDamage = DamagePerMM * ML20WeaponData.WeaponCalibre
		+ GetCannonDamageTNTGrams(ML20WeaponData.TNTExplosiveGrams) * DamagePerTNTEquivalentGrams;
	ML20WeaponData.Range = DeveloperSettings::GameBalance::Ranges::HowitzerArtilleryRange;
	ML20WeaponData.ArmorPen = 30 / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
	ML20WeaponData.ArmorPenMaxRange = 30 / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
	ML20WeaponData.ReloadSpeed = 14.4f;
	ML20WeaponData.Accuracy = 26;
	ML20WeaponData.ShrapnelRange = ML20WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	ML20WeaponData.ShrapnelDamage = GetCannonShrapnelDamage(ML20WeaponData.TNTExplosiveGrams);
	ML20WeaponData.ShrapnelParticles = ML20WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	ML20WeaponData.ShrapnelPen = ML20WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::ML20_152MM_TW, ML20WeaponData);

	// The ML-20 pit loads with the B-4 pit's crane drill: faster than the crew's hand loading, and surveyed in.
	ML20WeaponData.WeaponName = EWeaponName::ML20_152MM_Pit;
	ML20WeaponData.ReloadSpeed = 12;
	ML20WeaponData.Accuracy = 34;
	ML20WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
		DeveloperSettings::GameBalance::Ranges::HowitzerArtilleryRange * 1.2f, 100);
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::ML20_152MM_Pit, ML20WeaponData);

	// T-44/155: a 155mm howitzer in the T-44 turret, with the KV-2 M-10T's filler. The cramped turret and
	// separate loading make it slow to reload and the short barrel less accurate.
	FWeaponData T44HowitzerData = ML20WeaponData;
	T44HowitzerData.WeaponName = EWeaponName::T44_155MM_Howitzer;
	T44HowitzerData.WeaponCalibre = 155;
	T44HowitzerData.TNTExplosiveGrams = 1062;
	T44HowitzerData.BaseDamage = DamagePerMM * T44HowitzerData.WeaponCalibre
		+ GetCannonDamageTNTGrams(T44HowitzerData.TNTExplosiveGrams) * DamagePerTNTEquivalentGrams;
	T44HowitzerData.Range = DeveloperSettings::GameBalance::Ranges::HowitzerArtilleryRange;
	T44HowitzerData.ReloadSpeed = 20;
	T44HowitzerData.Accuracy = 24;
	T44HowitzerData.ShrapnelRange = T44HowitzerData.WeaponCalibre * ShrapnelRangePerMM;
	T44HowitzerData.ShrapnelDamage = GetCannonShrapnelDamage(T44HowitzerData.TNTExplosiveGrams);
	T44HowitzerData.ShrapnelParticles = T44HowitzerData.WeaponCalibre * ShrapnelAmountPerMM;
	T44HowitzerData.ShrapnelPen = T44HowitzerData.WeaponCalibre * ShrapnelPenPerMM;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::T44_155MM_Howitzer, T44HowitzerData);

	// Cramped turret; stock reload.
	WeaponData.WeaponName = EWeaponName::sIG_33_150MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_HE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_HE};
	WeaponData.WeaponCalibre = 150;
	WeaponData.TNTExplosiveGrams = 630;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ GetCannonDamageTNTGrams(WeaponData.TNTExplosiveGrams) * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
		DeveloperSettings::GameBalance::Ranges::MediumArtilleryRange * 0.92, 100);
	// He is the only shell used for this gun but the projectile multiplies with this factor so we neutralize it.
	WeaponData.ArmorPen = 61 / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
	WeaponData.ArmorPenMaxRange = 61 / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 14.4f;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 80;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = GetCannonShrapnelDamage(WeaponData.TNTExplosiveGrams);
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = HEProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::sIG_33_150MM, WeaponData);

	// Towed sFH 18 (team weapon and the sFH 18 pit): the sIG 33's 15 cm shell from a long barrel. It outranges the
	// leFH 18 (HowitzerArtilleryRange, 9680) like the real guns (about 13.3 km against 10.7 km), by the same 20% as
	// the ML-20 pit: 10600. Only the range differs from the sIG 33; the JagdPanther Bollwerk sets its own range.
	constexpr float Sfh18RangeOverLeFH18 = 1.2f;
	FWeaponData Sfh18TowedData = WeaponData;
	Sfh18TowedData.WeaponName = EWeaponName::sFH18_150MM_TW;
	Sfh18TowedData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
		DeveloperSettings::GameBalance::Ranges::HowitzerArtilleryRange * Sfh18RangeOverLeFH18, 100);
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::sFH18_150MM_TW, Sfh18TowedData);

	// https://old-wiki.warthunder.com/Brummbar
	WeaponData.WeaponName = EWeaponName::Stu_H_43_L_12_150MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_HE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_HE, EWeaponShellType::Shell_HEAT};
	WeaponData.WeaponCalibre = 150;
	WeaponData.TNTExplosiveGrams = 630;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ GetCannonDamageTNTGrams(WeaponData.TNTExplosiveGrams) * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
		DeveloperSettings::GameBalance::Ranges::HeavyArtilleryRange * 1.1, 100);
	// He is the only shell used for this gun but the projectile multiplies with this factor so we neutralize it.
	WeaponData.ArmorPen = 61 / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
	WeaponData.ArmorPenMaxRange = 61 / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 17.2f;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 94;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = GetCannonShrapnelDamage(WeaponData.TNTExplosiveGrams);
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = HEProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::Stu_H_43_L_12_150MM, WeaponData);



	// https://wiki.warthunder.com/Maus
	WeaponData.WeaponName = EWeaponName::KwK44_128MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_HE};
	WeaponData.WeaponCalibre = 128;
	WeaponData.TNTExplosiveGrams = 786;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ GetCannonDamageTNTGrams(WeaponData.TNTExplosiveGrams) * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = HeavyCannonRange;
	WeaponData.ArmorPen = 269;
	WeaponData.ArmorPenMaxRange = 257;
	WeaponData.MagCapacity = 1;
	// WeaponData.ReloadSpeed = 18.2;
	WeaponData.ReloadSpeed = 14;
	WeaponData.BaseCooldown = 1;
	// WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.CooldownFlux = CooldownFluxPercentage * 2;
	WeaponData.Accuracy = 95;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = GetCannonShrapnelDamage(WeaponData.TNTExplosiveGrams);
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = HighVelocityProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::KwK44_128MM, WeaponData);
	// E100 Uses the same gun
	WeaponData.WeaponName = EWeaponName::KwK44_128MM_E100;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::KwK44_128MM_E100, WeaponData);

	// https://wiki.warthunder.com/T-34-100
	// Cramped turret; stock reload.
	WeaponData.WeaponName = EWeaponName::LB_1_100MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_HE};
	WeaponData.WeaponCalibre = 100;
	WeaponData.TNTExplosiveGrams = 124;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = HeavyCannonRange;
	WeaponData.ArmorPen = 212;
	WeaponData.ArmorPenMaxRange = 189;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 15.0f;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 90;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 0.95f;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::LB_1_100MM, WeaponData);

	// Faster reload for TD.
	WeaponData.ReloadSpeed *= 0.67;
	WeaponData.WeaponName = EWeaponName::D_10S_100MM_SU100;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_HE};
	WeaponData.Accuracy = 95;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::D_10S_100MM_SU100, WeaponData);

	// Director of Harvest guns, copied from the guns they are built on. TUNABLE, untested balance numbers.
	{
		FWeaponData Karusel = M_TPlayerWeaponDataHashMap.FindRef(EWeaponName::ZIS_S_53_85MM);
		Karusel.WeaponName = EWeaponName::Karusel_85MM;
		Karusel.MagCapacity = 8;
		Karusel.BaseCooldown = 2.f;
		Karusel.ReloadSpeed = 48.f;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::Karusel_85MM, Karusel);

		const auto AddCoilGun = [this](const EWeaponName Base, const EWeaponName Name, const float ArmorPenMlt,
		                               const float BurnSeconds)
		{
			FWeaponData Data = M_TPlayerWeaponDataHashMap.FindRef(Base);
			Data.WeaponName = Name;
			Data.ArmorPen *= ArmorPenMlt;
			Data.ArmorPenMaxRange *= ArmorPenMlt;
			if (BurnSeconds > 0.f)
			{
				Data.GroundFire.RadiusCm = 220.f;
				Data.GroundFire.DurationSeconds = BurnSeconds;
				Data.GroundFire.DamagePerSecond = 15.f;
				Data.GroundFire.FullArmorPen = 20.f;
				Data.GroundFire.ArmorPenFallOff = 5.f;
				Data.GroundFire.MaxArmorPen = 40.f;
				Data.GroundFire.FlameColorMlt = FVector(0.55, 0.015, 0.02);
				Data.GroundFire.SmokeColorMlt = FVector(0.9, 0.35, 0.35);
			}
			M_TPlayerWeaponDataHashMap.Add(Name, Data);
		};
		AddCoilGun(EWeaponName::ZIS_S_53_85MM, EWeaponName::Rubin_85MM, 2.f, 6.f);
		AddCoilGun(EWeaponName::LB_1_100MM, EWeaponName::Nakal_100MM, 1.8f, 0.f);
		AddCoilGun(EWeaponName::D_10S_100MM_SU100, EWeaponName::RedSickle_100MM, 1.4f, 0.f);
		// Charge plus reload gives about 14 seconds between the Red Sickle's shots.
		M_TPlayerWeaponDataHashMap[EWeaponName::RedSickle_100MM].ReloadSpeed = 11.f;
	}

	// BS-3 100mm field gun: the SU-100's D-10 on a towed carriage, loaded by its crew's handover drill.
	constexpr float BS3ReloadSpeed = 9.0f;
	const float D10SReloadSpeed = WeaponData.ReloadSpeed;
	WeaponData.WeaponName = EWeaponName::BS3_100MM_TW;
	WeaponData.ReloadSpeed = BS3ReloadSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::BS3_100MM_TW, WeaponData);
	WeaponData.ReloadSpeed = D10SReloadSpeed;


	WeaponData.WeaponName = EWeaponName::ZIS_6_107MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_HE};
	WeaponData.WeaponCalibre = 107;
	WeaponData.TNTExplosiveGrams = 144;
	WeaponData.BaseDamage = (DamagePerMM * WeaponData.WeaponCalibre
		+ WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams) * HighVelocityDamageMlt;
	WeaponData.DamageFlux = DamageFluxPercentage;
	WeaponData.Range = HeavyCannonRange;
	WeaponData.ArmorPen = 302;
	WeaponData.ArmorPenMaxRange = 280;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 9.0f;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 90;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::ZIS_6_107MM, WeaponData);

	// KV-3 gun: the same ZiS-6 and shell at a penetration that fits its ballistics. De Marre puts its 18.8 kg shell at
	// 800 m/s at 97% of the D-25T's 25 kg at 781 m/s, so it takes that share of the D-25T's 201 / 182.
	// One-piece rounds and two loaders set the reload.
	{
		constexpr float Kv3ArmorPen = 195.f;
		constexpr float Kv3ArmorPenMaxRange = 175.f;
		constexpr float Kv3ReloadSpeed = 12.0f;

		FWeaponData Kv3WeaponData = WeaponData;
		Kv3WeaponData.WeaponName = EWeaponName::ZIS_6_107MM_KV3;
		Kv3WeaponData.ArmorPen = Kv3ArmorPen;
		Kv3WeaponData.ArmorPenMaxRange = Kv3ArmorPenMaxRange;
		Kv3WeaponData.ReloadSpeed = Kv3ReloadSpeed;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::ZIS_6_107MM_KV3, Kv3WeaponData);

		// Director of Harvest T-28 "Cold Store": the KV-3's gun and shell, far deadlier against what its spray chilled.
		constexpr float ColdStoreBrittleDamageMlt = 1.75f;
		FWeaponData ColdStoreData = Kv3WeaponData;
		ColdStoreData.WeaponName = EWeaponName::ZIS_6_107MM_ColdStore;
		ColdStoreData.BrittleTargetDamageMlt = ColdStoreBrittleDamageMlt;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::ZIS_6_107MM_ColdStore, ColdStoreData);
	}

	WeaponData.WeaponName = EWeaponName::D_25T_122MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_HE};
	WeaponData.WeaponCalibre = 122;
	WeaponData.TNTExplosiveGrams = 562;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ GetCannonDamageTNTGrams(WeaponData.TNTExplosiveGrams) * DamagePerTNTEquivalentGrams;
	WeaponData.Range = HeavyCannonRange;
	WeaponData.ArmorPen = 201;
	WeaponData.ArmorPenMaxRange = 182;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 14;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 90;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = GetCannonShrapnelDamage(WeaponData.TNTExplosiveGrams);
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 1;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::D_25T_122MM, WeaponData);

	{
		const float Su122HeArmorPen = 80.f;

		WeaponData.WeaponName = EWeaponName::M_30S_122MM_SU122;
		WeaponData.DamageType = ERTSDamageType::Kinetic;
		WeaponData.ShellType = EWeaponShellType::Shell_HE;
		WeaponData.ShellTypes = {EWeaponShellType::Shell_HE, EWeaponShellType::Shell_HEAT};
		WeaponData.WeaponCalibre = 122;
		WeaponData.TNTExplosiveGrams = 562;
		WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
			+ GetCannonDamageTNTGrams(WeaponData.TNTExplosiveGrams) * DamagePerTNTEquivalentGrams;
		WeaponData.DamageFlux = DamageFluxPercentage;
		WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
			DeveloperSettings::GameBalance::Ranges::MediumArtilleryRange * 1, 100);
		// He is the starting shell for this gun but the projectile multiplies with this factor so we neutralize it.
		WeaponData.ArmorPen = Su122HeArmorPen / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
		WeaponData.ArmorPenMaxRange = Su122HeArmorPen /
			DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
		WeaponData.MagCapacity = 1;
		WeaponData.ReloadSpeed = 16;
		WeaponData.BaseCooldown = 1;
		WeaponData.CooldownFlux = CooldownFluxPercentage;
		WeaponData.Accuracy = 60;
		WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
		WeaponData.ShrapnelDamage = GetCannonShrapnelDamage(WeaponData.TNTExplosiveGrams);
		WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
		WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
		WeaponData.ProjectileMovementSpeed = HEProjectileSpeed;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::M_30S_122MM_SU122, WeaponData);

		{
			// Director of Harvest "Seyatel": a weaker direct hit, but each shell sows a burning Radixite patch.
			// TUNABLE, untested balance numbers.
			constexpr float SeyatelDirectDamageMlt = 0.65f;
			FWeaponData SeyatelData = WeaponData;
			SeyatelData.WeaponName = EWeaponName::M_30S_122MM_Seyatel;
			SeyatelData.BaseDamage *= SeyatelDirectDamageMlt;
			SeyatelData.ShrapnelDamage *= SeyatelDirectDamageMlt;
			SeyatelData.GroundFire.RadiusCm = 350.f;
			SeyatelData.GroundFire.DurationSeconds = 10.f;
			SeyatelData.GroundFire.DamagePerSecond = 20.f;
			SeyatelData.GroundFire.FullArmorPen = 20.f;
			SeyatelData.GroundFire.ArmorPenFallOff = 5.f;
			SeyatelData.GroundFire.MaxArmorPen = 40.f;
			SeyatelData.GroundFire.VfxScale = 1.5f;
			SeyatelData.GroundFire.FlameColorMlt = FVector(0.55, 0.015, 0.02);
			SeyatelData.GroundFire.SmokeColorMlt = FVector(0.9, 0.35, 0.35);
			M_TPlayerWeaponDataHashMap.Add(EWeaponName::M_30S_122MM_Seyatel, SeyatelData);
		}

		{
			// Director of Forge "Kovsh": a slower gun with a weaker direct hit that throws molten metal.
			// TUNABLE, untested balance numbers.
			constexpr float KovshDirectDamageMlt = 0.8f;
			constexpr float KovshReloadSeconds = 18.f;
			constexpr float KovshBurnTotalDamage = 160.f;
			constexpr float KovshBurnSeconds = 8.f;
			constexpr float KovshBurnArmorMlt = 0.75f;
			FWeaponData KovshData = WeaponData;
			KovshData.WeaponName = EWeaponName::M_30S_122MM_Kovsh;
			KovshData.BaseDamage *= KovshDirectDamageMlt;
			KovshData.ReloadSpeed = KovshReloadSeconds;
			KovshData.MoltenMetal.TotalDamage = KovshBurnTotalDamage;
			KovshData.MoltenMetal.DurationSeconds = KovshBurnSeconds;
			KovshData.MoltenMetal.ArmorMlt = KovshBurnArmorMlt;
			M_TPlayerWeaponDataHashMap.Add(EWeaponName::M_30S_122MM_Kovsh, KovshData);
		}

		WeaponData.WeaponName = EWeaponName::M1938_122MM;
		WeaponData.ShellTypes = {EWeaponShellType::Shell_HE};
		WeaponData.Range = DeveloperSettings::GameBalance::Ranges::HowitzerArtilleryRange;
		WeaponData.ReloadSpeed = 8.0f;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::M1938_122MM, WeaponData);
	}

	WeaponData.WeaponName = EWeaponName::D_25T_122MM_IS3;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_HEAT;
	WeaponData.ShellTypes = { EWeaponShellType::Shell_HEAT, EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_HE};
	WeaponData.WeaponCalibre = 122;
	WeaponData.TNTExplosiveGrams = 562;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ GetCannonDamageTNTGrams(WeaponData.TNTExplosiveGrams) * DamagePerTNTEquivalentGrams;
	WeaponData.Range = HeavyCannonRange;
	WeaponData.ArmorPen = 227;
	WeaponData.ArmorPenMaxRange = 215;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 14;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 90;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = GetCannonShrapnelDamage(WeaponData.TNTExplosiveGrams);
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 1;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::D_25T_122MM_IS3, WeaponData);

	WeaponData.WeaponName = EWeaponName::M_10T_152MM;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_HE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_HE};
	WeaponData.WeaponCalibre = 152;
	WeaponData.TNTExplosiveGrams = 1062;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ GetCannonDamageTNTGrams(WeaponData.TNTExplosiveGrams) * DamagePerTNTEquivalentGrams;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
		DeveloperSettings::GameBalance::Ranges::HeavyArtilleryRange * 1.33, 100);
	// He is the only shell used for this gun but the projectile multiplies with this factor so we neutralize it.
	WeaponData.ArmorPen = 66 / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
	WeaponData.ArmorPenMaxRange = 66 / DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 22.0f;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 80;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = GetCannonShrapnelDamage(WeaponData.TNTExplosiveGrams);
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed * 1;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::M_10T_152MM, WeaponData);

	{
		// Director of Harvest KV-2 "Millstone": one huge shell against buildings. TUNABLE, untested balance numbers.
		constexpr float MillstoneCalibreMM = 305.f;
		constexpr float MillstoneFillerGrams = 6000.f;
		constexpr float MillstoneRangeMlt = 0.9f;
		constexpr float MillstoneReloadSeconds = 45.f;
		constexpr int32 MillstoneAccuracy = 60;
		FWeaponData MillstoneData = WeaponData;
		MillstoneData.WeaponName = EWeaponName::Mortar_305MM_Millstone;
		MillstoneData.ShellTypes = {EWeaponShellType::Shell_HE};
		MillstoneData.WeaponCalibre = MillstoneCalibreMM;
		MillstoneData.TNTExplosiveGrams = MillstoneFillerGrams;
		MillstoneData.BaseDamage = DamagePerMM * MillstoneCalibreMM
			+ GetCannonDamageTNTGrams(MillstoneFillerGrams) * DamagePerTNTEquivalentGrams;
		MillstoneData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
			DeveloperSettings::GameBalance::Ranges::HeavyArtilleryRange * MillstoneRangeMlt, 100);
		MillstoneData.ReloadSpeed = MillstoneReloadSeconds;
		MillstoneData.Accuracy = MillstoneAccuracy;
		MillstoneData.ShrapnelRange = MillstoneCalibreMM * ShrapnelRangePerMM;
		MillstoneData.ShrapnelDamage = GetCannonShrapnelDamage(MillstoneFillerGrams);
		MillstoneData.ShrapnelParticles = MillstoneCalibreMM * ShrapnelAmountPerMM;
		MillstoneData.ShrapnelPen = MillstoneCalibreMM * ShrapnelPenPerMM;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::Mortar_305MM_Millstone, MillstoneData);
	}

	WeaponData.WeaponName = EWeaponName::ML_20S_152MM_SU152;
	WeaponData.DamageType = ERTSDamageType::Kinetic;
	WeaponData.ShellType = EWeaponShellType::Shell_APHE;
	WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_HE};
	WeaponData.WeaponCalibre = 152;
	WeaponData.TNTExplosiveGrams = 1062;
	WeaponData.BaseDamage = DamagePerMM * WeaponData.WeaponCalibre
		+ GetCannonDamageTNTGrams(WeaponData.TNTExplosiveGrams) * DamagePerTNTEquivalentGrams;
	WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
		DeveloperSettings::GameBalance::Ranges::HeavyArtilleryRange * 1.2, 100);
	WeaponData.ArmorPen = 161;
	WeaponData.ArmorPenMaxRange = 152;
	WeaponData.MagCapacity = 1;
	WeaponData.ReloadSpeed = 19.0f;
	WeaponData.BaseCooldown = 1;
	WeaponData.CooldownFlux = CooldownFluxPercentage;
	WeaponData.Accuracy = 82;
	WeaponData.ShrapnelRange = WeaponData.WeaponCalibre * ShrapnelRangePerMM;
	WeaponData.ShrapnelDamage = GetCannonShrapnelDamage(WeaponData.TNTExplosiveGrams);
	WeaponData.ShrapnelParticles = WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
	WeaponData.ShrapnelPen = WeaponData.WeaponCalibre * ShrapnelPenPerMM;
	WeaponData.ProjectileMovementSpeed = BaseProjectileSpeed;
	M_TPlayerWeaponDataHashMap.Add(EWeaponName::ML_20S_152MM_SU152, WeaponData);

	// ISU-152 gun: the SU-152's ML-20S fired as a direct-fire heavy tank destroyer gun.
	{
		const float Isu152RangeMlt = 1.1f;
		const float Isu152ArmorPen = 165.f;
		const float Isu152ArmorPenMaxRange = 155.f;
		const float Isu152ReloadSpeed = 18.0f;
		const int32 Isu152Accuracy = 85;

		FWeaponData Isu152WeaponData = WeaponData;
		Isu152WeaponData.WeaponName = EWeaponName::ML_20S_152MM_ISU152;
		Isu152WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
			DeveloperSettings::GameBalance::Ranges::HeavyCannonRange * Isu152RangeMlt, 100);
		Isu152WeaponData.ArmorPen = Isu152ArmorPen;
		Isu152WeaponData.ArmorPenMaxRange = Isu152ArmorPenMaxRange;
		Isu152WeaponData.ReloadSpeed = Isu152ReloadSpeed;
		Isu152WeaponData.Accuracy = Isu152Accuracy;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::ML_20S_152MM_ISU152, Isu152WeaponData);
	}

	// ISU-130 gun: the S-26, a B-13 naval 130mm with a muzzle brake. Flatter and longer ranged than the ISU-152's ML-20S
	// with more penetration than the IS-2's D-25T and a faster reload, but a smaller shell.
	{
		const float Isu130Calibre = 130.f;
		// Bore-area step between the 122mm (562 g) and 152mm (1062 g) shells.
		const float Isu130TNTGrams = 640.f;
		const float Isu130RangeMlt = 1.25f;
		const float Isu130ArmorPen = 215.f;
		const float Isu130ArmorPenMaxRange = 200.f;
		const float Isu130ReloadSpeed = 13.0f;
		const int32 Isu130Accuracy = 92;

		FWeaponData Isu130WeaponData = WeaponData;
		Isu130WeaponData.WeaponName = EWeaponName::S_26_130MM_ISU130;
		Isu130WeaponData.DamageType = ERTSDamageType::Kinetic;
		Isu130WeaponData.ShellType = EWeaponShellType::Shell_APHE;
		Isu130WeaponData.ShellTypes = {EWeaponShellType::Shell_APHE, EWeaponShellType::Shell_HE};
		Isu130WeaponData.WeaponCalibre = Isu130Calibre;
		Isu130WeaponData.TNTExplosiveGrams = Isu130TNTGrams;
		Isu130WeaponData.BaseDamage = DamagePerMM * Isu130WeaponData.WeaponCalibre
			+ GetCannonDamageTNTGrams(Isu130WeaponData.TNTExplosiveGrams) * DamagePerTNTEquivalentGrams;
		Isu130WeaponData.Range = RTSFunctionLibrary::RoundToNearestMultipleOf(
			DeveloperSettings::GameBalance::Ranges::HeavyCannonRange * Isu130RangeMlt, 100);
		Isu130WeaponData.ArmorPen = Isu130ArmorPen;
		Isu130WeaponData.ArmorPenMaxRange = Isu130ArmorPenMaxRange;
		Isu130WeaponData.MagCapacity = 1;
		Isu130WeaponData.ReloadSpeed = Isu130ReloadSpeed;
		Isu130WeaponData.Accuracy = Isu130Accuracy;
		Isu130WeaponData.ShrapnelRange = Isu130WeaponData.WeaponCalibre * ShrapnelRangePerMM;
		Isu130WeaponData.ShrapnelDamage = GetCannonShrapnelDamage(Isu130WeaponData.TNTExplosiveGrams);
		Isu130WeaponData.ShrapnelParticles = Isu130WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
		Isu130WeaponData.ShrapnelPen = Isu130WeaponData.WeaponCalibre * ShrapnelPenPerMM;
		Isu130WeaponData.ProjectileMovementSpeed = HighVelocityProjectileSpeed;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::S_26_130MM_ISU130, Isu130WeaponData);
	}

	{
		constexpr float TM312CalibreMM = 305.f;
		// Produces roughly 8.5k base damage, following the bore-area progression of the 128mm and 152mm cannons.
		constexpr float TM312ExplosiveFillerGrams = 4500.f;
		constexpr float TM312MinRangeArmorPenMM = 520.f;
		constexpr float TM312MaxRangeArmorPenMM = 480.f;
		constexpr int32 TM312MagazineCapacity = 1;
		constexpr float TM312ReloadSpeedSeconds = 60.f;
		constexpr float TM312ShotCooldownSeconds = 1.f;
		constexpr int32 TM312Accuracy = 95;

		FWeaponData TM312WeaponData;
		TM312WeaponData.WeaponName = EWeaponName::TM_3_12_305MM;
		TM312WeaponData.DamageType = ERTSDamageType::Kinetic;
		TM312WeaponData.ShellType = EWeaponShellType::Shell_AP;
		TM312WeaponData.ShellTypes = {EWeaponShellType::Shell_AP, EWeaponShellType::Shell_HE};
		TM312WeaponData.WeaponCalibre = TM312CalibreMM;
		TM312WeaponData.TNTExplosiveGrams = TM312ExplosiveFillerGrams;
		TM312WeaponData.BaseDamage = DamagePerMM * TM312WeaponData.WeaponCalibre
			+ TM312WeaponData.TNTExplosiveGrams * DamagePerTNTEquivalentGrams;
		TM312WeaponData.DamageFlux = DamageFluxPercentage;
		TM312WeaponData.Range = DeveloperSettings::GameBalance::Ranges::RailwayArtilleryRange;
		TM312WeaponData.ArmorPen = TM312MinRangeArmorPenMM;
		TM312WeaponData.ArmorPenMaxRange = TM312MaxRangeArmorPenMM;
		TM312WeaponData.MagCapacity = TM312MagazineCapacity;
		TM312WeaponData.ReloadSpeed = TM312ReloadSpeedSeconds;
		TM312WeaponData.BaseCooldown = TM312ShotCooldownSeconds;
		TM312WeaponData.CooldownFlux = CooldownFluxPercentage;
		TM312WeaponData.Accuracy = TM312Accuracy;
		TM312WeaponData.ShrapnelRange = TM312WeaponData.WeaponCalibre * ShrapnelRangePerMM;
		TM312WeaponData.ShrapnelDamage = TM312WeaponData.TNTExplosiveGrams * ShrapnelDamagePerTNTGram;
		TM312WeaponData.ShrapnelParticles = TM312WeaponData.WeaponCalibre * ShrapnelAmountPerMM;
		TM312WeaponData.ShrapnelPen = TM312WeaponData.WeaponCalibre * ShrapnelPenPerMM;
		TM312WeaponData.ProjectileMovementSpeed = HighVelocityProjectileSpeed;
		M_TPlayerWeaponDataHashMap.Add(EWeaponName::TM_3_12_305MM, TM312WeaponData);
	}
}

TArray<FBxpOptionData> ACPPGameState::InitBxpOptions(
	const TArray<TPair<EBuildingExpansionType, EBxpOptionSection>>& TypedOptions) const
{
	TArray<FBxpOptionData> Options;
	Options.Reserve(TypedOptions.Num());
	for (const TPair<EBuildingExpansionType, EBxpOptionSection>& Each : TypedOptions)
	{
		Options.Add(InitBxpOptionEntry(Each.Key, Each.Value));
	}
	return Options;
}


FBxpOptionData ACPPGameState::InitBxpOptionEntry(const EBuildingExpansionType Type,
                                                 const EBxpOptionSection Section) const
{
	FBxpConstructionRules ConstructionRules = BxpConstructionRules::FreeConstructionRules;
	if (not BxpConstructionRules::TGameBxpConstructionRules.Contains(Type))
	{
		RTSFunctionLibrary::ReportError("No construction rules for BXP type: " + UEnum::GetValueAsString(Type));
	}
	else
	{
		ConstructionRules = BxpConstructionRules::TGameBxpConstructionRules[Type];
	}

	FBxpOptionData Data;
	Data.BxpConstructionRules = ConstructionRules;
	Data.ExpansionType = Type;
	Data.Section = Section;
	return Data;
}


void ACPPGameState::InitAllGameDigInData()
{
	using namespace DeveloperSettings::GameBalance::UnitHealth;
	using namespace DeveloperSettings::GameBalance::BuildingTime;
	FDigInData DigInData;

	DigInData.DigInTime = LightTankDigInWallBuildingTime;
	DigInData.DigInWallHealth = LightTankDigInWallHealth;
	M_TPlayerDigInDataHashMap.Add(EDigInType::GerLightTankWall, DigInData);
	M_TPlayerDigInDataHashMap.Add(EDigInType::RusLightTankWall, DigInData);

	DigInData.DigInTime = MediumTankDigInWallBuildingTime;
	DigInData.DigInWallHealth = MediumTankDigInWallHealth;
	M_TPlayerDigInDataHashMap.Add(EDigInType::GerMediumTankWall, DigInData);
	M_TPlayerDigInDataHashMap.Add(EDigInType::RusMediumTankWall, DigInData);

	DigInData.DigInTime = HeavyTankDigInWallBuildingTime;
	DigInData.DigInWallHealth = HeavyTankDigInWallHealth;
	M_TPlayerDigInDataHashMap.Add(EDigInType::GerHeavyTankWall, DigInData);
	M_TPlayerDigInDataHashMap.Add(EDigInType::RusHeavyTankWall, DigInData);

	DigInData.DigInTime = AATruckRingDigInWallBuildingTime;
	DigInData.DigInWallHealth = AATruckRingDigInWallHealth;
	M_TPlayerDigInDataHashMap.Add(EDigInType::RusAATruckRingWall, DigInData);
	// The flak half-track octagon ring: same health and build time as the GAZ-MM ring.
	M_TPlayerDigInDataHashMap.Add(EDigInType::GerFlakTruckRingWall, DigInData);

	// The SU-76 Zaslon's own folding armour screen: up almost at once and as strong as a medium tank's sandbag wall.
	DigInData.DigInTime = Su76ScreenDeployTime;
	DigInData.DigInWallHealth = Su76ScreenHealth;
	M_TPlayerDigInDataHashMap.Add(EDigInType::RusSu76Screen, DigInData);

	// Strike and Breakthrough variants that unfold their own armour.
	const auto AddUnfoldingScreen = [this](const EDigInType Type, const float DeployTime, const float Health)
	{
		FDigInData ScreenData;
		ScreenData.DigInTime = DeployTime;
		ScreenData.DigInWallHealth = Health;
		M_TPlayerDigInDataHashMap.Add(Type, ScreenData);
	};
	AddUnfoldingScreen(EDigInType::GerPz3MSkirtScreen, Pz3MSkirtScreenDeployTime, Pz3MSkirtScreenHealth);
	AddUnfoldingScreen(EDigInType::GerRoadBoltShields, RoadBoltShieldsDeployTime, RoadBoltShieldsHealth);
	AddUnfoldingScreen(EDigInType::GerMoebelwagenWalls, MoebelwagenWallsDeployTime, MoebelwagenWallsHealth);
	AddUnfoldingScreen(EDigInType::GerAssaultDoorsScreen, AssaultDoorsDeployTime, AssaultDoorsHealth);
	AddUnfoldingScreen(EDigInType::GerTentPostScreen, TentPostDeployTime, TentPostHealth);
	AddUnfoldingScreen(EDigInType::GerSturmtorGate, SturmtorGateDeployTime, SturmtorGateHealth);

	M_TEnemyDigInDataHashMap = M_TPlayerDigInDataHashMap;
}

void ACPPGameState::InitAllGameRocketData()
{
	using DeveloperSettings::GameBalance::Weapons::DamageFluxPercentage;
	using DeveloperSettings::GameBalance::Weapons::ArmorPenFluxPercentage;
	using DeveloperSettings::GameBalance::Weapons::CooldownFluxPercentage;

	FAttachedRocketsData RocketData;

	RocketData.DamageType = ERTSDamageType::Kinetic;
	RocketData.Cooldown = 2.5f;
	RocketData.Damage = 300.f;
	RocketData.Range = 10000.f * DeveloperSettings::GameBalance::Ranges::DirectFireRangeMlt;
	RocketData.ArmorPen = 110.f;
	RocketData.ProjectileSpeed = 5000.f;
	RocketData.ProjectileAccelerationFactor = 1.f;
	RocketData.ReloadSpeed = 30.f;
	RocketData.Accuracy = 80.f;
	RocketData.DamageFluxMlt = DamageFluxPercentage / 100;
	RocketData.CoolDownFluxMlt = CooldownFluxPercentage / 100;
	RocketData.ArmorPenFluxMlt = ArmorPenFluxPercentage / 100;
	RocketData.WeaponCalibre = 88;
	M_TPlayerAttachedRocketDataHashMap.Add(ERocketAbility::HetzerRockets, RocketData);


	RocketData.DamageType = ERTSDamageType::Kinetic;
	RocketData.Cooldown = 0.33f;
	RocketData.Damage = 150.f;
	RocketData.Range = 10000.f * DeveloperSettings::GameBalance::Ranges::DirectFireRangeMlt;
	RocketData.ArmorPen = 100.f;
	RocketData.ProjectileSpeed = 5000.f;
	RocketData.ProjectileAccelerationFactor = 2.f;
	RocketData.ReloadSpeed = 40.f;
	RocketData.Accuracy = 60.f;
	RocketData.DamageFluxMlt = DamageFluxPercentage / 100;
	RocketData.CoolDownFluxMlt = CooldownFluxPercentage / 100;
	RocketData.ArmorPenFluxMlt = ArmorPenFluxPercentage / 100;
	RocketData.WeaponCalibre = 50;
	M_TPlayerAttachedRocketDataHashMap.Add(ERocketAbility::JagdPantherRockets, RocketData);

	// Pz 38(t) Rocketeer: 11cm rockets with a small warhead; a long 120 s reload between salvos.
	RocketData = {};
	RocketData.DamageType = ERTSDamageType::Kinetic;
	RocketData.Cooldown = 0.33f;
	RocketData.Damage = 120.f;
	RocketData.Range = 10000.f * DeveloperSettings::GameBalance::Ranges::DirectFireRangeMlt;
	RocketData.ArmorPen = 80.f;
	RocketData.ProjectileSpeed = 5000.f;
	RocketData.ProjectileAccelerationFactor = 2.f;
	RocketData.ReloadSpeed = 120.f;
	RocketData.Accuracy = 60.f;
	RocketData.DamageFluxMlt = DamageFluxPercentage / 100;
	RocketData.CoolDownFluxMlt = CooldownFluxPercentage / 100;
	RocketData.ArmorPenFluxMlt = ArmorPenFluxPercentage / 100;
	RocketData.WeaponCalibre = 40;
	M_TPlayerAttachedRocketDataHashMap.Add(ERocketAbility::Pz38tRockets, RocketData);

	// Tiger II Rocketeer: 7 big 20 cm rockets fired one by one (Cooldown = the gap inside the salvo), 75 s between
	// salvos. TUNABLE.
	RocketData = {};
	RocketData.DamageType = ERTSDamageType::Kinetic;
	RocketData.Cooldown = 0.45f;
	RocketData.Damage = 260.f;
	RocketData.Range = 10000.f * DeveloperSettings::GameBalance::Ranges::DirectFireRangeMlt;
	RocketData.ArmorPen = 160.f;
	RocketData.ProjectileSpeed = 4500.f;
	RocketData.ProjectileAccelerationFactor = 2.f;
	RocketData.ReloadSpeed = 75.f;
	RocketData.Accuracy = 65.f;
	RocketData.DamageFluxMlt = DamageFluxPercentage / 100;
	RocketData.CoolDownFluxMlt = CooldownFluxPercentage / 100;
	RocketData.ArmorPenFluxMlt = ArmorPenFluxPercentage / 100;
	RocketData.WeaponCalibre = 150;
	M_TPlayerAttachedRocketDataHashMap.Add(ERocketAbility::TigerIIRockets, RocketData);

	// Unit variant batch 3: the Sd.Kfz. 251 Mortar rockets (Incendiary, Guided Missile). TUNABLE.
	VariantBatchThreeWeapons::AddRocketData(M_TPlayerAttachedRocketDataHashMap);

	M_EnemyAttachedRocketDataHashMap = M_TPlayerAttachedRocketDataHashMap;
}

void ACPPGameState::InitAllGameStandaloneTurretData()
{
	constexpr float BallTurret100mmMaxHealth = 1000.0f;
	constexpr float BallTurret50mmMaxHealth = 400.0f;
	constexpr float BallTurret85mmMaxHealth = 550.0f;
	constexpr float RocketTurretMaxHealth = 550.0f;
	constexpr float BallTurretRotationSpeedDegreesPerSecond = 20.0f;
	const TArray<FUnitAbilityEntry> StandaloneTurretAbilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdNoAbility, EAbilityID::IdStop, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility,
	});
	M_TPlayerStandaloneTurretDataHashMap.Reset();
	M_TEnemyStandaloneTurretDataHashMap.Reset();

	FStandaloneTurretData BallTurretData;
	BallTurretData.MaxHealth = BallTurret100mmMaxHealth;
	BallTurretData.TurretRotationSpeedDegreesPerSecond = BallTurretRotationSpeedDegreesPerSecond;
	BallTurretData.VisionRadius = DeveloperSettings::GameBalance::VisionRadii::UnitVision::T3TankVisionRadius;
	BallTurretData.Abilities = StandaloneTurretAbilities;
	BallTurretData.ResistancesAndDamageMlt =
		FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(BallTurretData.MaxHealth);
	M_TPlayerStandaloneTurretDataHashMap.Add(EStandaloneTurretSubtype::BallTurret_100mm, BallTurretData);

	BallTurretData.MaxHealth = BallTurret50mmMaxHealth;
	BallTurretData.ResistancesAndDamageMlt =
		FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(BallTurretData.MaxHealth);
	M_TPlayerStandaloneTurretDataHashMap.Add(EStandaloneTurretSubtype::BallTurret_50mm, BallTurretData);
	M_TPlayerStandaloneTurretDataHashMap.Add(EStandaloneTurretSubtype::SovietFlame, BallTurretData);
	M_TPlayerStandaloneTurretDataHashMap.Add(EStandaloneTurretSubtype::SovietShrapnel, BallTurretData);

	BallTurretData.MaxHealth = BallTurret85mmMaxHealth;
	BallTurretData.ResistancesAndDamageMlt =
		FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(BallTurretData.MaxHealth);
	M_TPlayerStandaloneTurretDataHashMap.Add(EStandaloneTurretSubtype::BallTurret_85mm, BallTurretData);

	BallTurretData.MaxHealth = RocketTurretMaxHealth;
	BallTurretData.ResistancesAndDamageMlt =
		FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(BallTurretData.MaxHealth);
	M_TPlayerStandaloneTurretDataHashMap.Add(EStandaloneTurretSubtype::RocketTurret, BallTurretData);
	M_TEnemyStandaloneTurretDataHashMap = M_TPlayerStandaloneTurretDataHashMap;
}

void ACPPGameState::InitAllGameTankData()
{
	// If you may call this multiple times, preventing duplicates is wise:
	M_TPlayerTankDataHashMap.Reset();
	M_TEnemyTankDataHashMap.Reset();

	InitAllGameArmoredCarData();
	InitAllGameLightTankData();
	InitAllGameMediumTankData();
	InitAllGameHeavyTankData();
	InitAllGameTrainData();

	// The Purple Death's creatures clone entries above (PDUnitData.cpp).
	PDUnitData::AddTanks(M_TPlayerTankDataHashMap);

	// VERY IMPORTANT; SET ENEMY DATA TOO.
	M_TEnemyTankDataHashMap = M_TPlayerTankDataHashMap;
}

// -----------------------------------------------------------------------------
// Armored Cars
// -----------------------------------------------------------------------------
void ACPPGameState::InitAllGameArmoredCarData()
{
	// --- bring developer settings into scope via using (no local constexpr mirrors)
	using namespace DeveloperSettings::GameBalance::UnitCosts;
	using namespace DeveloperSettings::GameBalance::UnitCosts::ArmoredCars;
	using namespace DeveloperSettings::GameBalance::VisionRadii::UnitVision;
	using namespace DeveloperSettings::GameBalance::Experience;

	using DeveloperSettings::GameBalance::UnitHealth::LightTankHealthBase;
	using DeveloperSettings::GameBalance::UnitHealth::ArmoredCarHealthBase;
	using DeveloperSettings::GameBalance::UnitHealth::MediumTankHealthBase;

	// Abilities 
	const TArray<FUnitAbilityEntry> BasicTankAbilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdReverseMove,
		EAbilityID::IdNoAbility,
		EAbilityID::IdDigIn, EAbilityID::IdRotateTowards, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility
	});
	const TArray<FUnitAbilityEntry> TankAbilitiesWithRockets = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdReverseMove,
		EAbilityID::IdNoAbility,
		EAbilityID::IdDigIn, EAbilityID::IdRotateTowards, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround,
		EAbilityID::IdFireRockets, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility
	});

	const TArray<FUnitAbilityEntry> BasicHarvesterTankAbilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdReverseMove,
		EAbilityID::IdNoAbility,
		EAbilityID::IdHarvestResource, EAbilityID::IdRotateTowards, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility
	});


	FTankData TankData;

	// ------------------------------- GER Armored Cars -------------------------------

	// Puma
	const float PumaMaxHealth = LightTankHealthBase;
	const float PumaVehicleRotationSpeed = 50.0f;
	const float PumaTurretRotationSpeed = 14.0f;
	const float PumaVehicleSpeedKmh = 60.0f;

	TankData.MaxHealth = PumaMaxHealth;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = PumaVehicleRotationSpeed * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = PumaTurretRotationSpeed * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = PumaVehicleSpeedKmh;
	TankData.VehicleReverseSpeedKmh = PumaVehicleSpeedKmh;
	TankData.VisionRadius = ArmoredCarVisionRadius;
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseArmoredCarExp * 1.2f, 5);
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Puma_Radixite},
		{ERTSResourceType::Resource_VehicleParts, Puma_VehicleParts}
	});
	TankData.ExperienceLevels = GetArmoredCarExpLevels();
	TankData.ExperienceMultiplier = 1.0f;
	TankData.Abilities = BasicTankAbilities;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Puma, TankData);

	// Flame Puma
	const float FlamePumaHealthMultiplier = 2.0f;
	const float FlamePumaTurretRotationMultiplier = 3.0f;
	const float FlamePumaTopSpeedMultiplier = 0.75f;

	TankData.MaxHealth = PumaMaxHealth * FlamePumaHealthMultiplier;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = PumaVehicleRotationSpeed * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = PumaTurretRotationSpeed * FlamePumaTurretRotationMultiplier * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = PumaVehicleSpeedKmh * FlamePumaTopSpeedMultiplier;
	TankData.VehicleReverseSpeedKmh = PumaVehicleSpeedKmh * FlamePumaTopSpeedMultiplier;
	TankData.VisionRadius = ArmoredCarVisionRadius;
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseArmoredCarExp * 1.8f, 5);
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, FlamePuma_Radixite},
		{ERTSResourceType::Resource_VehicleParts, FlamePuma_VehicleParts}
	});
	TankData.ExperienceLevels = GetArmoredCarExpLevels();
	TankData.ExperienceMultiplier = 1.0f;
	TankData.Abilities = BasicTankAbilities;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_FlamePuma, TankData);

	// Panzerwerfer
	{
		TankData.MaxHealth = LightTankHealthBase;
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = 30 * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = 14 * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = 40;
		TankData.VehicleReverseSpeedKmh = 40;
		TankData.VisionRadius = ArmoredCarVisionRadius;
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseArmoredCarExp * 2.f, 5);
		TankData.Cost = FUnitCost({
			{
				ERTSResourceType::Resource_Radixite, Panzerwerfer_Radixite
			},
			{
				ERTSResourceType::Resource_VehicleParts, Panzerwerfer_VehicleParts
			}
		});
		TankData.ExperienceLevels = GetLightArtillerySpecialVehicleExpLevels();
		TankData.ExperienceMultiplier = 1.0f;
		// The launcher turret is the rocket weapon (no UAttachedRockets), so no Fire Rockets card; the Blueprint's
		// rocket barrage aim ability adds its own card.
		TankData.Abilities = BasicTankAbilities;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Panzerwerfer, TankData);
	}

	// Sd.Kfz. 232/3
	TankData.MaxHealth = LightTankHealthBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 50 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 20 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 60;
	TankData.VehicleReverseSpeedKmh = 60;
	TankData.VisionRadius = ArmoredCarVisionRadius;
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseArmoredCarExp * 1.2f, 5);
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Sdkfz232_3_Radixite},
		{ERTSResourceType::Resource_VehicleParts, Sdkfz232_3_VehicleParts}
	});
	TankData.ExperienceLevels = GetArmoredCarExpLevels();
	TankData.ExperienceMultiplier = 1.0f;
	TankData.Abilities = BasicTankAbilities;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Sdkfz_232_3, TankData);

	// Sd.Kfz. 250
	TankData.MaxHealth = ArmoredCarHealthBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 40 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 40;
	TankData.VehicleReverseSpeedKmh = 15;
	TankData.VisionRadius = ArmoredCarVisionRadius;
	TankData.ExperienceWorth = BaseArmoredCarExp;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Sdkfz250_Radixite},
		{ERTSResourceType::Resource_VehicleParts, Sdkfz250_VehicleParts}
	});
	TankData.ExperienceLevels = GetArmoredCarExpLevels();
	TankData.ExperienceMultiplier = 1.0f;
	TankData.Abilities = BasicTankAbilities;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Sdkfz250, TankData);

	// Sd.Kfz. 250 with 37mm gun
	{
		const float Sdkfz250_37mmTurretRotationSpeed = 30.f;
		const float Sdkfz250_37mmExpWorthMlt = 1.1f;

		TankData.MaxHealth = ArmoredCarHealthBase;
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = Sdkfz250_37mmTurretRotationSpeed * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = 40;
		TankData.VehicleReverseSpeedKmh = 15;
		TankData.VisionRadius = ArmoredCarVisionRadius;
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(
			BaseArmoredCarExp * Sdkfz250_37mmExpWorthMlt, 5);
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, Sdkfz250_37mm_Radixite},
			{ERTSResourceType::Resource_VehicleParts, Sdkfz250_37mm_VehicleParts}
		});
		TankData.ExperienceLevels = GetArmoredCarExpLevels();
		TankData.ExperienceMultiplier = 1.0f;
		TankData.Abilities = BasicTankAbilities;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Sdkfz250_37mm, TankData);
	}


	// Sd.Kfz. 9 with 37mm AA cannon
	TankData.MaxHealth = MediumTankHealthBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 30 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 40;
	TankData.VehicleReverseSpeedKmh = 40;
	TankData.VisionRadius = ArmoredCarVisionRadius;
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseArmoredCarExp * 1.2f, 5);
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Sdkfz9_37mm_Radixite},
		{ERTSResourceType::Resource_VehicleParts, Sdkfz9_37mm_VehicleParts}
	});
	TankData.ExperienceLevels = GetArmoredCarExpLevels();
	TankData.ExperienceMultiplier = 1.0f;
	TankData.Abilities = BasicTankAbilities;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Sdkfz9_37mm, TankData);

	// Sd.Kfz. 7/1 with the quad 20mm Flakvierling 38: a lighter half-track than the Sd.Kfz. 9.
	{
		const float FlakvierlingTurretRotationSpeed = 40.f;
		const float FlakvierlingExpWorthMlt = 1.2f;

		TankData.MaxHealth = LightTankHealthBase;
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = FlakvierlingTurretRotationSpeed * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = 45;
		TankData.VehicleReverseSpeedKmh = 20;
		TankData.VisionRadius = ArmoredCarVisionRadius;
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(
			BaseArmoredCarExp * FlakvierlingExpWorthMlt, 5);
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, Sdkfz7Flakvierling_Radixite},
			{ERTSResourceType::Resource_VehicleParts, Sdkfz7Flakvierling_VehicleParts}
		});
		TankData.ExperienceLevels = GetArmoredCarExpLevels();
		TankData.ExperienceMultiplier = 1.0f;
		TankData.Abilities = BasicTankAbilities;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Sdkfz_7_Flakvierling, TankData);
	}

	// Kubelwagen with MG34: fast, unarmoured scout car.
	TankData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(ArmoredCarHealthBase * 0.6f, 5);
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 60 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 60 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 70;
	TankData.VehicleReverseSpeedKmh = 25;
	TankData.VisionRadius = ArmoredCarVisionRadius;
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseArmoredCarExp * 0.6f, 5);
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Keubel_Radixite},
		{ERTSResourceType::Resource_VehicleParts, Keubel_VehicleParts}
	});
	TankData.ExperienceLevels = GetArmoredCarExpLevels();
	TankData.ExperienceMultiplier = 1.0f;
	TankData.Abilities = BasicTankAbilities;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Keubel, TankData);

	// Kettenkrad (Sd.Kfz. 2) with MG42: small half-track tractor, can tow.
	TankData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(ArmoredCarHealthBase * 0.7f, 5);
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 55 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 60 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 60;
	TankData.VehicleReverseSpeedKmh = 20;
	TankData.VisionRadius = ArmoredCarVisionRadius;
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseArmoredCarExp * 0.7f, 5);
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Kettenkrad_Radixite},
		{ERTSResourceType::Resource_VehicleParts, Kettenkrad_VehicleParts}
	});
	TankData.ExperienceLevels = GetArmoredCarExpLevels();
	TankData.ExperienceMultiplier = 1.0f;
	TankData.Abilities = BasicTankAbilities;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Kettenkrad, TankData);

	// Sd.Kfz. 251/22
	TankData.MaxHealth = ArmoredCarHealthBase + DeveloperSettings::GameBalance::UnitHealth::FixedVehicleHealthOffsets::Sdkfz251;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 14 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 40;
	TankData.VehicleReverseSpeedKmh = 40;
	TankData.VisionRadius = ArmoredCarVisionRadius;
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseArmoredCarExp * 1.3f, 5);
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Sdkfz251_22_Radixite},
		{ERTSResourceType::Resource_VehicleParts, Sdkfz251_22_VehicleParts}
	});
	TankData.ExperienceLevels = GetArmoredCarExpLevels();
	TankData.ExperienceMultiplier = 1.0f;
	TankData.Abilities = BasicTankAbilities;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Sdkfz251_22, TankData);

	// Sd.Kfz. 251 (Mortar)
	{
		TankData.MaxHealth = ArmoredCarHealthBase + DeveloperSettings::GameBalance::UnitHealth::FixedVehicleHealthOffsets::Sdkfz251;
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = 14 * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = 40;
		TankData.VehicleReverseSpeedKmh = 40;
		TankData.VisionRadius = ArmoredCarVisionRadius;
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseArmoredCarExp * 1.3f, 5);
		TankData.Cost = FUnitCost({
			{
				ERTSResourceType::Resource_Radixite, Sdkfz251_Mortar_Radixite
			},
			{
				ERTSResourceType::Resource_VehicleParts, Sdkfz251_Mortar_VehicleParts
			}
		});
		TankData.ExperienceLevels = GetArmoredCarExpLevels();
		TankData.ExperienceMultiplier = 1.0f;
		TankData.Abilities = BasicTankAbilities;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Sdkfz251_Mortar, TankData);
	}

	// Sd.Kfz. 251 (Transport)
	{
		TankData.MaxHealth = ArmoredCarHealthBase + DeveloperSettings::GameBalance::UnitHealth::FixedVehicleHealthOffsets::Sdkfz251;
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = 14 * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = 40;
		TankData.VehicleReverseSpeedKmh = 40;
		TankData.VisionRadius = ArmoredCarVisionRadius;
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseArmoredCarExp * 1.1f, 5);
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, Sdkfz251_Transport_Radixite},
			{ERTSResourceType::Resource_VehicleParts, Sdkfz251_Transport_VehicleParts}
		});
		TankData.ExperienceLevels = GetArmoredCarExpLevels();
		TankData.ExperienceMultiplier = 1.0f;
		TankData.Abilities = BasicTankAbilities;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Sdkfz251_Transport, TankData);
	}

	// Sd.Kfz. 231
	TankData.MaxHealth = ArmoredCarHealthBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 50 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 40 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 60;
	TankData.VehicleReverseSpeedKmh = 60;
	TankData.VisionRadius = ArmoredCarVisionRadius;
	TankData.ExperienceWorth = BaseArmoredCarExp;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Sdkfz231_Radixite},
		{ERTSResourceType::Resource_VehicleParts, Sdkfz231_VehicleParts}
	});
	TankData.ExperienceLevels = GetArmoredCarExpLevels();
	TankData.ExperienceMultiplier = 1.0f;
	TankData.Abilities = BasicTankAbilities;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Sdkfz_231, TankData);

	// Sd.Kfz. 221 with 20mm: smaller and more nimble than the 8-rad Sd.Kfz. 231, but less durable.
	{
		const float Sdkfz221HealthMlt = 0.85f;
		const float Sdkfz221VehicleRotationSpeed = 60.f;
		const float Sdkfz221MaxSpeedKmh = 70.f;

		TankData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(ArmoredCarHealthBase * Sdkfz221HealthMlt, 5);
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = Sdkfz221VehicleRotationSpeed * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = 40 * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = Sdkfz221MaxSpeedKmh;
		TankData.VehicleReverseSpeedKmh = Sdkfz221MaxSpeedKmh;
		TankData.VisionRadius = ArmoredCarVisionRadius;
		TankData.ExperienceWorth = BaseArmoredCarExp;
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, Sdkfz221_Radixite},
			{ERTSResourceType::Resource_VehicleParts, Sdkfz221_VehicleParts}
		});
		TankData.ExperienceLevels = GetArmoredCarExpLevels();
		TankData.ExperienceMultiplier = 1.0f;
		TankData.Abilities = BasicTankAbilities;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Sdkfz_221, TankData);
	}

	// Sd.Kfz. 251 (Pz IV)
	TankData.MaxHealth = ArmoredCarHealthBase + DeveloperSettings::GameBalance::UnitHealth::FixedVehicleHealthOffsets::Sdkfz251PzIV;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 30 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 14 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 40;
	TankData.VehicleReverseSpeedKmh = 40;
	TankData.VisionRadius = ArmoredCarVisionRadius;
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseArmoredCarExp * 1.3f, 5);
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Sdkfz251_PzIV_Radixite},
		{ERTSResourceType::Resource_VehicleParts, Sdkfz251_PzIV_VehicleParts}
	});
	TankData.ExperienceLevels = GetArmoredCarExpLevels();
	TankData.ExperienceMultiplier = 1.0f;
	TankData.Abilities = BasicTankAbilities;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Sdkfz251_PZIV, TankData);


	// ------------------------------- RUS Armored Cars -------------------------------

	// BA-12 
	TankData.MaxHealth = LightTankHealthBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 14 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 60;
	TankData.VehicleReverseSpeedKmh = 60;
	TankData.VisionRadius = ArmoredCarVisionRadius;
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseArmoredCarExp * 1.2f, 5);
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Puma_Radixite},
		{ERTSResourceType::Resource_VehicleParts, Puma_VehicleParts}
	});
	TankData.ExperienceLevels = GetArmoredCarExpLevels();
	TankData.ExperienceMultiplier = 1.0f;
	TankData.Abilities = BasicTankAbilities;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Ba12, TankData);

	// BA-14 
	TankData.MaxHealth = LightTankHealthBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 30 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 60;
	TankData.VehicleReverseSpeedKmh = 60;
	TankData.VisionRadius = ArmoredCarVisionRadius;
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseArmoredCarExp * 1.2f, 5);
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Puma_Radixite},
		{ERTSResourceType::Resource_VehicleParts, Puma_VehicleParts}
	});
	TankData.ExperienceLevels = GetArmoredCarExpLevels();
	TankData.ExperienceMultiplier = 1.0f;
	TankData.Abilities = BasicTankAbilities;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Ba14, TankData);

	// BTR-152A: thin open-topped hull, but a full-circle twin KPV mount that tracks aircraft quickly.
	{
		constexpr float BTR152AHealthMlt = 0.9f;
		constexpr float BTR152ARotationSpeed = 38.f;
		constexpr float BTR152AMountRotationSpeed = 45.f;
		constexpr float BTR152AMaxSpeedKmh = 65.f;
		constexpr float BTR152AReverseSpeedKmh = 25.f;
		constexpr float BTR152AExpWorthMlt = 1.2f;

		TankData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(ArmoredCarHealthBase * BTR152AHealthMlt, 5);
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = BTR152ARotationSpeed * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = BTR152AMountRotationSpeed * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = BTR152AMaxSpeedKmh;
		TankData.VehicleReverseSpeedKmh = BTR152AReverseSpeedKmh;
		TankData.VisionRadius = ArmoredCarVisionRadius;
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseArmoredCarExp * BTR152AExpWorthMlt, 5);
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, Puma_Radixite},
			{ERTSResourceType::Resource_VehicleParts, Puma_VehicleParts}
		});
		TankData.ExperienceLevels = GetArmoredCarExpLevels();
		TankData.ExperienceMultiplier = 1.0f;
		TankData.Abilities = BasicTankAbilities;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_BTR152A, TankData);
	}

	// Zil ammo truck: unarmed supply truck carrying ammo crates.
	TankData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(ArmoredCarHealthBase * 0.8f, 5);
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 35 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 30 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 55;
	TankData.VehicleReverseSpeedKmh = 20;
	TankData.VisionRadius = ArmoredCarVisionRadius;
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseArmoredCarExp * 0.8f, 5);
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, ZilAmmo_Radixite},
		{ERTSResourceType::Resource_VehicleParts, ZilAmmo_VehicleParts}
	});
	TankData.ExperienceLevels = GetArmoredCarExpLevels();
	TankData.ExperienceMultiplier = 1.0f;
	TankData.Abilities = BasicTankAbilities;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_ZilAmmo, TankData);

	// Zil fuel truck: unarmed supply truck carrying fuel barrels.
	TankData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(ArmoredCarHealthBase * 0.8f, 5);
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 35 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 30 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 55;
	TankData.VehicleReverseSpeedKmh = 20;
	TankData.VisionRadius = ArmoredCarVisionRadius;
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseArmoredCarExp * 0.8f, 5);
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, ZilFuel_Radixite},
		{ERTSResourceType::Resource_VehicleParts, ZilFuel_VehicleParts}
	});
	TankData.ExperienceLevels = GetArmoredCarExpLevels();
	TankData.ExperienceMultiplier = 1.0f;
	TankData.Abilities = BasicTankAbilities;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_ZilFuel, TankData);

	// Soviet fuel tanker: unarmed tanker truck.
	TankData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(ArmoredCarHealthBase * 0.85f, 5);
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 35 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 30 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 50;
	TankData.VehicleReverseSpeedKmh = 20;
	TankData.VisionRadius = ArmoredCarVisionRadius;
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseArmoredCarExp * 0.8f, 5);
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, SovietTanker_Radixite},
		{ERTSResourceType::Resource_VehicleParts, SovietTanker_VehicleParts}
	});
	TankData.ExperienceLevels = GetArmoredCarExpLevels();
	TankData.ExperienceMultiplier = 1.0f;
	TankData.Abilities = BasicTankAbilities;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_SovietTanker, TankData);

	// BM-13 Katyusha: the Zil truck with a 16-rail rocket rack on the bed. Unarmoured like the supply trucks but a
	// little sturdier (cab and rack bracing); the rack traverses slowly and the loaded truck is a bit slower.
	// The rockets are its main weapon, so it keeps the basic abilities (attack ground included) and the artillery
	// experience levels of the Panzerwerfer.
	{
		constexpr float BM13HealthMlt = 1.0f;
		constexpr float BM13RotationSpeed = 35.f;
		constexpr float BM13RackRotationSpeed = 20.f;
		constexpr float BM13MaxSpeedKmh = 50.f;
		constexpr float BM13ReverseSpeedKmh = 20.f;
		constexpr float BM13ExpWorthMlt = 1.8f;

		TankData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(ArmoredCarHealthBase * BM13HealthMlt, 5);
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = BM13RotationSpeed * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = BM13RackRotationSpeed * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = BM13MaxSpeedKmh;
		TankData.VehicleReverseSpeedKmh = BM13ReverseSpeedKmh;
		TankData.VisionRadius = ArmoredCarVisionRadius;
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseArmoredCarExp * BM13ExpWorthMlt, 5);
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, BM13_Radixite},
			{ERTSResourceType::Resource_VehicleParts, BM13_VehicleParts}
		});
		TankData.ExperienceLevels = GetLightArtillerySpecialVehicleExpLevels();
		TankData.ExperienceMultiplier = 1.0f;
		TankData.Abilities = BasicTankAbilities;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_BM13, TankData);
	}

	// GAZ-MM 72-K: the light GAZ-MM truck with a 25mm 72-K on a full-traverse pedestal. Unarmoured like the Zil
	// trucks and a little lighter; the hand-cranked pedestal traverses faster than the BTR-152A's ZPTU-2.
	{
		constexpr float GAZMM72KHealthMlt = 0.8f;
		constexpr float GAZMM72KRotationSpeed = 38.f;
		constexpr float GAZMM72KMountRotationSpeed = 50.f;
		constexpr float GAZMM72KMaxSpeedKmh = 60.f;
		constexpr float GAZMM72KReverseSpeedKmh = 20.f;
		constexpr float GAZMM72KExpWorthMlt = 1.1f;

		TankData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(ArmoredCarHealthBase * GAZMM72KHealthMlt, 5);
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = GAZMM72KRotationSpeed * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = GAZMM72KMountRotationSpeed * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = GAZMM72KMaxSpeedKmh;
		TankData.VehicleReverseSpeedKmh = GAZMM72KReverseSpeedKmh;
		TankData.VisionRadius = ArmoredCarVisionRadius;
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseArmoredCarExp * GAZMM72KExpWorthMlt, 5);
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, GAZMM72K_Radixite},
			{ERTSResourceType::Resource_VehicleParts, GAZMM72K_VehicleParts}
		});
		TankData.ExperienceLevels = GetArmoredCarExpLevels();
		TankData.ExperienceMultiplier = 1.0f;
		TankData.Abilities = BasicTankAbilities;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_GAZMM_72K, TankData);
	}

	// ZiS-42 tractor: unarmed, carries twelve men and pulls guns. TUNABLE, untested balance numbers for all five half-tracks.
	{
		constexpr float ZiS42HealthMlt = 0.9f;
		constexpr float ZiS42RotationSpeed = 32.f;
		constexpr float ZiS42MountRotationSpeed = 30.f;
		constexpr float ZiS42MaxSpeedKmh = 42.f;
		constexpr float ZiS42ReverseSpeedKmh = 15.f;
		constexpr float ZiS42ExpWorthMlt = 0.8f;

		TankData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(ArmoredCarHealthBase * ZiS42HealthMlt, 5);
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = ZiS42RotationSpeed * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = ZiS42MountRotationSpeed * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = ZiS42MaxSpeedKmh;
		TankData.VehicleReverseSpeedKmh = ZiS42ReverseSpeedKmh;
		TankData.VisionRadius = ArmoredCarVisionRadius;
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseArmoredCarExp * ZiS42ExpWorthMlt, 5);
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, ZiS42_Radixite},
			{ERTSResourceType::Resource_VehicleParts, ZiS42_VehicleParts}
		});
		TankData.ExperienceLevels = GetArmoredCarExpLevels();
		TankData.ExperienceMultiplier = 1.0f;
		TankData.Abilities = BasicTankAbilities;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_ZiS42, TankData);
	}

	// ZiS-42 with the 37mm 61-K: the GAZ-MM 72-K in larger, slower and tougher.
	{
		constexpr float ZiS42AAHealthMlt = 0.85f;
		constexpr float ZiS42AARotationSpeed = 32.f;
		constexpr float ZiS42AAMountRotationSpeed = 45.f;
		constexpr float ZiS42AAMaxSpeedKmh = 42.f;
		constexpr float ZiS42AAReverseSpeedKmh = 15.f;
		constexpr float ZiS42AAExpWorthMlt = 1.2f;

		TankData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(ArmoredCarHealthBase * ZiS42AAHealthMlt, 5);
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = ZiS42AARotationSpeed * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = ZiS42AAMountRotationSpeed * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = ZiS42AAMaxSpeedKmh;
		TankData.VehicleReverseSpeedKmh = ZiS42AAReverseSpeedKmh;
		TankData.VisionRadius = ArmoredCarVisionRadius;
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseArmoredCarExp * ZiS42AAExpWorthMlt, 5);
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, ZiS42AA_Radixite},
			{ERTSResourceType::Resource_VehicleParts, ZiS42AA_VehicleParts}
		});
		TankData.ExperienceLevels = GetArmoredCarExpLevels();
		TankData.ExperienceMultiplier = 1.0f;
		TankData.Abilities = BasicTankAbilities;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_ZiS42_AA, TankData);
	}

	// M3 carrier: armoured sides, twelve men in the back.
	{
		constexpr float M3HalftrackHealthMlt = 1.f;
		constexpr float M3HalftrackRotationSpeed = 38.f;
		constexpr float M3HalftrackMountRotationSpeed = 40.f;
		constexpr float M3HalftrackMaxSpeedKmh = 55.f;
		constexpr float M3HalftrackReverseSpeedKmh = 20.f;
		constexpr float M3HalftrackExpWorthMlt = 1.f;

		TankData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(ArmoredCarHealthBase * M3HalftrackHealthMlt, 5);
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = M3HalftrackRotationSpeed * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = M3HalftrackMountRotationSpeed * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = M3HalftrackMaxSpeedKmh;
		TankData.VehicleReverseSpeedKmh = M3HalftrackReverseSpeedKmh;
		TankData.VisionRadius = ArmoredCarVisionRadius;
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseArmoredCarExp * M3HalftrackExpWorthMlt, 5);
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, M3Halftrack_Radixite},
			{ERTSResourceType::Resource_VehicleParts, M3Halftrack_VehicleParts}
		});
		TankData.ExperienceLevels = GetArmoredCarExpLevels();
		TankData.ExperienceMultiplier = 1.0f;
		TankData.Abilities = BasicTankAbilities;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_M3_Halftrack, TankData);
	}

	// SU-57: the 57mm gun behind a shield, which only traverses in a narrow arc to the front.
	{
		constexpr float SU57HealthMlt = 1.f;
		constexpr float SU57RotationSpeed = 36.f;
		constexpr float SU57MountRotationSpeed = 14.f;
		constexpr float SU57MaxSpeedKmh = 55.f;
		constexpr float SU57ReverseSpeedKmh = 20.f;
		constexpr float SU57ExpWorthMlt = 1.3f;

		TankData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(ArmoredCarHealthBase * SU57HealthMlt, 5);
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = SU57RotationSpeed * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = SU57MountRotationSpeed * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = SU57MaxSpeedKmh;
		TankData.VehicleReverseSpeedKmh = SU57ReverseSpeedKmh;
		TankData.VisionRadius = ArmoredCarVisionRadius;
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseArmoredCarExp * SU57ExpWorthMlt, 5);
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, SU57_Radixite},
			{ERTSResourceType::Resource_VehicleParts, SU57_VehicleParts}
		});
		TankData.ExperienceLevels = GetArmoredCarExpLevels();
		TankData.ExperienceMultiplier = 1.0f;
		TankData.Abilities = BasicTankAbilities;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_SU_57, TankData);
	}

	// M17: the powered quad mount turns faster than any hand-cranked one.
	{
		constexpr float M17HealthMlt = 1.f;
		constexpr float M17RotationSpeed = 38.f;
		constexpr float M17MountRotationSpeed = 55.f;
		constexpr float M17MaxSpeedKmh = 55.f;
		constexpr float M17ReverseSpeedKmh = 20.f;
		constexpr float M17ExpWorthMlt = 1.2f;

		TankData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(ArmoredCarHealthBase * M17HealthMlt, 5);
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = M17RotationSpeed * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = M17MountRotationSpeed * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = M17MaxSpeedKmh;
		TankData.VehicleReverseSpeedKmh = M17ReverseSpeedKmh;
		TankData.VisionRadius = ArmoredCarVisionRadius;
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseArmoredCarExp * M17ExpWorthMlt, 5);
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, M17_Radixite},
			{ERTSResourceType::Resource_VehicleParts, M17_VehicleParts}
		});
		TankData.ExperienceLevels = GetArmoredCarExpLevels();
		TankData.ExperienceMultiplier = 1.0f;
		TankData.Abilities = BasicTankAbilities;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_M17, TankData);
	}

	// Opel supply truck: unarmed and not controllable; it only needs to move, so no card beyond the basics.
	{
		constexpr float OpelSupplyTruckHealthMlt = 0.9f;
		constexpr float OpelSupplyTruckRotationSpeed = 35.f;
		constexpr float OpelSupplyTruckMaxSpeedKmh = 50.f;
		constexpr float OpelSupplyTruckReverseSpeedKmh = 20.f;
		constexpr float OpelSupplyTruckExpWorthMlt = 0.8f;

		TankData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(
			ArmoredCarHealthBase * OpelSupplyTruckHealthMlt, 5);
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = OpelSupplyTruckRotationSpeed * TankTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = OpelSupplyTruckMaxSpeedKmh;
		TankData.VehicleReverseSpeedKmh = OpelSupplyTruckReverseSpeedKmh;
		TankData.VisionRadius = ArmoredCarVisionRadius;
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(
			BaseArmoredCarExp * OpelSupplyTruckExpWorthMlt, 5);
		// Never trained: the HQ sends it for free.
		TankData.Cost = FUnitCost();
		TankData.ExperienceLevels = GetArmoredCarExpLevels();
		TankData.ExperienceMultiplier = 1.0f;
		TankData.Abilities = BasicTankAbilities;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_OpelSupplyTruck, TankData);
	}
}

void ACPPGameState::InitAllGameLightTankData()
{
	using namespace DeveloperSettings::GameBalance::UnitCosts;
	using namespace DeveloperSettings::GameBalance::UnitCosts::LightTanks;
	using namespace DeveloperSettings::GameBalance::VisionRadii::UnitVision;
	using namespace DeveloperSettings::GameBalance::Experience;
	using namespace DeveloperSettings::GameBalance::UnitHealth;

	const TArray<FUnitAbilityEntry> BasicTankAbilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdReverseMove,
		EAbilityID::IdNoAbility,
		EAbilityID::IdDigIn, EAbilityID::IdRotateTowards, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility
	});
	const TArray<FUnitAbilityEntry> TankAbilitiesWithRockets = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdReverseMove,
		EAbilityID::IdNoAbility,
		EAbilityID::IdDigIn, EAbilityID::IdRotateTowards, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround,
		EAbilityID::IdFireRockets, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility,
	});
	const TArray<FUnitAbilityEntry> BasicHarvesterTankAbilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdReverseMove,
		EAbilityID::IdNoAbility,
		EAbilityID::IdHarvestResource, EAbilityID::IdRotateTowards, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility,
	});
	const TArray<FUnitAbilityEntry> BasicTankDestroyerAbilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdReverseMove,
		EAbilityID::IdNoAbility,
		EAbilityID::IdDigIn, EAbilityID::IdRotateTowards, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility,
	});

	FTankData TankData;

	// ------------------------------- GER Light Tanks -------------------------------

	// Pz 38(t)
	TankData.MaxHealth = LightTankHealthBase + OneLightTankShotHp;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 14 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 20;
	TankData.VehicleReverseSpeedKmh = 8;
	TankData.VisionRadius = T1TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Pz38t_Radixite},
		{ERTSResourceType::Resource_VehicleParts, PzIIF_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetLightTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseLightTankExp * 1.2f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Pz38t, TankData);

	// Pz 38(t) R
	{
		TankData.MaxHealth = LightTankHealthBase + OneLightTankShotHp;
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = 30 * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = 20;
		TankData.VehicleReverseSpeedKmh = 8;
		TankData.VisionRadius = T1TankVisionRadius;
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, Pz38t_R_Radixite},
			{ERTSResourceType::Resource_VehicleParts, Pz38t_R_VehicleParts}
		});
		TankData.Abilities = BasicTankAbilities;
		// Special vehicle
		TankData.ExperienceLevels = GetLightArtillerySpecialVehicleExpLevels();
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseLightTankExp * 2.f, 5);
		TankData.ExperienceMultiplier = 1.0f;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Pz38t_R, TankData);
	}


	// Pz 38(t) Railgun
	TankData.MaxHealth = LightTankHealthBase + OneLightTankShotHp;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 20 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 20;
	TankData.VehicleReverseSpeedKmh = 8;
	TankData.VisionRadius = T1TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Pz38t_RailGun_Radixite},
		{ERTSResourceType::Resource_VehicleParts, Pz38t_RailGun_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetLightTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseLightTankExp * 1.25f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Pz38t_RailGun, TankData);

	// Pz II F
	TankData.MaxHealth = LightTankHealthBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 14 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 20;
	TankData.VehicleReverseSpeedKmh = 7;
	TankData.VisionRadius = T1TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PzIIF_Radixite},
		{ERTSResourceType::Resource_VehicleParts, PzIIF_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetLightTankExpLevels();
	TankData.ExperienceWorth = BaseLightTankExp;
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_PzII_F, TankData);

	// Pz II Luchs: the Pz II F's gun on a sturdier, more expensive hull.
	{
		const float LuchsHealthMlt = 1.15f;
		const float LuchsExpWorthMlt = 1.1f;
		// Recon tank: backs out of contact faster than the other Pz II hulls (7 km/h).
		const float LuchsReverseSpeedKmh = 12.f;

		TankData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(LightTankHealthBase * LuchsHealthMlt, 10);
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = 14 * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = 22;
		TankData.VehicleReverseSpeedKmh = LuchsReverseSpeedKmh;
		TankData.VisionRadius = T1TankVisionRadius;
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, PzIILuchs_Radixite},
			{ERTSResourceType::Resource_VehicleParts, PzIILuchs_VehicleParts}
		});
		TankData.Abilities = BasicTankAbilities;
		TankData.ExperienceLevels = GetLightTankExpLevels();
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseLightTankExp * LuchsExpWorthMlt, 5);
		TankData.ExperienceMultiplier = 1.0f;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_PzII_Luchs, TankData);
	}

	// Pz II Flame
	TankData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(LightTankHealthBase * 1.3f, 10);
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 24 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 20;
	TankData.VehicleReverseSpeedKmh = 7;
	TankData.VisionRadius = T1TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PzIIF_Radixite},
		{ERTSResourceType::Resource_VehicleParts, PzIIFlame_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetLightTankExpLevels();
	TankData.ExperienceWorth = BaseLightTankExp;
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_PZII_Flame, TankData);

	// Pz I Harvester
	TankData.MaxHealth = LightTankHealthBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = HarvesterBaseTurnRate * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 14 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 25;
	TankData.VehicleReverseSpeedKmh = 15;
	TankData.VisionRadius = T1TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PzIHarvester_Radixite}
	});
	TankData.Abilities = BasicHarvesterTankAbilities;
	TankData.ExperienceLevels = GetLightTankExpLevels();
	TankData.ExperienceWorth = BaseLightTankExp;
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_PzI_Harvester, TankData);

	// Sd.Kfz. 140 (open top)
	TankData.MaxHealth = LightTankHealthBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 40 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 25;
	TankData.VehicleReverseSpeedKmh = 11;
	TankData.VisionRadius = OpenTopVehicleVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Sdkfz140_Radixite},
		{ERTSResourceType::Resource_VehicleParts, Sdkfz140_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetArmoredCarExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseLightTankExp * 1.25f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Sdkfz_140, TankData);

	// Pz Jäger (light TD)
	TankData.MaxHealth = LightTankHealthBase - OneLightTankShotHp;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 25 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 12 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 18;
	TankData.VehicleReverseSpeedKmh = 6;
	TankData.VisionRadius = OpenTopVehicleVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PzJager_Radixite},
		{ERTSResourceType::Resource_VehicleParts, PzJager_VehicleParts}
	});
	TankData.Abilities = BasicTankDestroyerAbilities;
	TankData.ExperienceLevels = GetLightTankDestroyerExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseLightTankExp * 1.1f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_PzJager, TankData);

	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PzJagerLaser_Radixite},
		{ERTSResourceType::Resource_VehicleParts, PzJagerLaser_VehicleParts}
	});
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_PzJagerLaser, TankData);

	// Marder (light TD)
	TankData.MaxHealth = LightMediumTankBase - OneLightTankShotHp;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 25 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 12 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 20;
	TankData.VehicleReverseSpeedKmh = 8;
	TankData.VisionRadius = OpenTopVehicleVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Marder_Radixite},
		{ERTSResourceType::Resource_VehicleParts, Marder_VehicleParts}
	});
	TankData.Abilities = BasicTankDestroyerAbilities;
	TankData.ExperienceLevels = GetLightTankDestroyerExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseLightTankExp * 1.25f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Marder, TankData);

	// Pz I 15cm (SPG)
	TankData.MaxHealth = LightTankHealthBase - OneLightTankShotHp;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 6 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 18;
	TankData.VehicleReverseSpeedKmh = 6;
	TankData.VisionRadius = OpenTopVehicleVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PzI15cm_Radixite},
		{ERTSResourceType::Resource_VehicleParts, PzI15cm_VehicleParts}
	});
	TankData.Abilities = BasicTankDestroyerAbilities;
	TankData.ExperienceLevels = GetLightArtillerySpecialVehicleExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseLightTankExp * 1.5f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_PzI_15cm, TankData);

	// Wespe (105mm SPG on the Pz II chassis): open top like the Pz I 15cm, but a full light tank hull.
	{
		const float WespeTurretRotationSpeed = 10.f;
		const float WespeExpWorthMlt = 1.75f;

		TankData.MaxHealth = LightTankHealthBase;
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = WespeTurretRotationSpeed * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = 20;
		TankData.VehicleReverseSpeedKmh = 7;
		TankData.VisionRadius = OpenTopVehicleVisionRadius;
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, Wespe_Radixite},
			{ERTSResourceType::Resource_VehicleParts, Wespe_VehicleParts}
		});
		TankData.Abilities = BasicTankDestroyerAbilities;
		TankData.ExperienceLevels = GetLightArtillerySpecialVehicleExpLevels();
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseLightTankExp * WespeExpWorthMlt, 5);
		TankData.ExperienceMultiplier = 1.0f;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Wespe, TankData);
	}

	// Hetzer (light TD with rockets ability per original)
	TankData.MaxHealth = LightMediumTankBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 6 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 25;
	TankData.VehicleReverseSpeedKmh = 8;
	TankData.VisionRadius = T1TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Hetzer_Radixite},
		{ERTSResourceType::Resource_VehicleParts, Hetzer_VehicleParts}
	});
	TankData.Abilities = TankAbilitiesWithRockets;
	TankData.ExperienceLevels = GetLightTankDestroyerExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseLightTankExp * 2.f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Hetzer, TankData);

	// ------------------------------- RUS Light Tanks -------------------------------

	// BT-7
	TankData.MaxHealth = LightTankHealthBase - OneLightTankShotHp + DeveloperSettings::GameBalance::UnitHealth::FixedVehicleHealthOffsets::BT7;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 16 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 50;
	TankData.VehicleReverseSpeedKmh = 30;
	TankData.VisionRadius = T1TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PzIIF_Radixite - 50},
		{ERTSResourceType::Resource_VehicleParts, PzIIF_VehicleParts - 10}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetLightTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseLightTankExp * 0.9f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_BT7, TankData);

	// BT-7 (4)
	TankData.MaxHealth = LightTankHealthBase - OneLightTankShotHp;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 16 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 50;
	TankData.VehicleReverseSpeedKmh = 30;
	TankData.VisionRadius = T1TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PzIIF_Radixite - 25},
		{ERTSResourceType::Resource_VehicleParts, PzIIF_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetLightTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseLightTankExp * 0.9f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_BT7_4, TankData);

	// T-26
	TankData.MaxHealth = LightTankHealthBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 35 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 14 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 15;
	TankData.VehicleReverseSpeedKmh = 7;
	TankData.VisionRadius = T1TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PzIIF_Radixite},
		{ERTSResourceType::Resource_VehicleParts, PzIIF_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetLightTankExpLevels();
	TankData.ExperienceWorth = BaseLightTankExp;
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_T26, TankData);

	// MS-1 (T-18): the weakest Soviet tank. Thin riveted plates (fewer hit points than the BT-7), as slow as the T-26
	// with a slower hand-cranked turret, and cheap.
	TankData.MaxHealth = LightTankHealthBase - OneLightTankShotHp + DeveloperSettings::GameBalance::UnitHealth::FixedVehicleHealthOffsets::MS1;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 35 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 12 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 16;
	TankData.VehicleReverseSpeedKmh = 6;
	TankData.VisionRadius = T1TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, MS1_Radixite},
		{ERTSResourceType::Resource_VehicleParts, MS1_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetLightTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseLightTankExp * 0.7f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_MS1, TankData);

	// T-70
	TankData.MaxHealth = LightTankHealthBase + OneLightTankShotHp + DeveloperSettings::GameBalance::UnitHealth::FixedVehicleHealthOffsets::T70;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 55 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 15 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 45;
	TankData.VehicleReverseSpeedKmh = 20;
	TankData.VisionRadius = T1TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Pz38t_Radixite},
		{ERTSResourceType::Resource_VehicleParts, PzIIF_VehicleParts + 25}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetLightTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseLightTankExp * 1.2f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_T70, TankData);

	// T-70F (same combat stats as T-70, higher metal cost)
	{
		const float T70FMetalCostMultiplier = 1.3f;
		const int32 T70FVehiclePartsCost =
			FMath::RoundToInt((PzIIF_VehicleParts + 25) * T70FMetalCostMultiplier);

		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, Pz38t_Radixite},
			{ERTSResourceType::Resource_VehicleParts, T70FVehiclePartsCost}
		});
		TankData.ExperienceLevels = GetLightArtillerySpecialVehicleExpLevels();
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseLightTankExp * 2.f, 5);
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_T70F, TankData);
	}

	// T-50: a scaled-down T-34 with sloped 37mm plates; one light tank shot tougher than the T-70, as fast as the BT-7
	// and with the T-70's 20-K 45mm gun. Placeholder balance derived from the T-70; the owner has not tuned it.
	{
		const float T50ExpWorthMlt = 1.4f;
		const int32 T50RadixiteCostOffset = 25;
		const int32 T50VehiclePartsCostOffset = 50;

		TankData.MaxHealth = LightTankHealthBase + 2 * OneLightTankShotHp;
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = 50 * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = 16 * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = 50;
		TankData.VehicleReverseSpeedKmh = 22;
		TankData.VisionRadius = T1TankVisionRadius;
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, Pz38t_Radixite + T50RadixiteCostOffset},
			{ERTSResourceType::Resource_VehicleParts, PzIIF_VehicleParts + T50VehiclePartsCostOffset}
		});
		TankData.Abilities = BasicTankAbilities;
		TankData.ExperienceLevels = GetLightTankExpLevels();
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseLightTankExp * T50ExpWorthMlt, 5);
		TankData.ExperienceMultiplier = 1.0f;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_T50, TankData);
	}

	// BT-7 Steppe Runner (Director of Harvest): the BT-7 driving on its road wheels, very fast but thinly armoured.
	// TUNABLE, untested balance numbers.
	{
		constexpr int32 RunnerRadixiteCost = 325;
		constexpr int32 RunnerVehiclePartsCost = 125;
		constexpr float RunnerExpWorthMlt = 1.2f;

		FTankData RunnerData = TankData;
		RunnerData.MaxHealth = LightTankHealthBase - OneLightTankShotHp;
		RunnerData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(RunnerData.MaxHealth);
		RunnerData.VehicleRotationSpeed = 32 * TankTurnRateMultiplier;
		RunnerData.TurretRotationSpeed = 16 * TankTurretTurnRateMultiplier;
		RunnerData.VehicleMaxSpeedKmh = 68;
		RunnerData.VehicleReverseSpeedKmh = 35;
		RunnerData.VisionRadius = T1TankVisionRadius;
		RunnerData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, RunnerRadixiteCost},
			{ERTSResourceType::Resource_VehicleParts, RunnerVehiclePartsCost}
		});
		RunnerData.Abilities = BasicTankAbilities;
		RunnerData.ExperienceLevels = GetLightTankExpLevels();
		RunnerData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseLightTankExp * RunnerExpWorthMlt, 5);
		RunnerData.ExperienceMultiplier = 1.0f;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_BT7_Runner, RunnerData);
	}

	// SU-76 (light TD)
	{
		const float Su76HealthMlt = 1.2f;
		const float Su76Health = RTSFunctionLibrary::RoundToNearestMultipleOf(LightTankHealthBase * Su76HealthMlt, 10);
		const float Su76VehicleRotationSpeed = 50.f;
		const float Su76TurretRotationSpeed = 12.f;
		const float Su76MaxSpeedKmh = 25.f;
		const float Su76ReverseSpeedKmh = 10.f;
		const int32 Su76RadixiteCostOffset = 100;
		const int32 Su76VehiclePartsCostOffset = 90;
		const float Su76ExpWorthMlt = 1.5f;

		TankData.MaxHealth = Su76Health;
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = Su76VehicleRotationSpeed * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = Su76TurretRotationSpeed * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = Su76MaxSpeedKmh;
		TankData.VehicleReverseSpeedKmh = Su76ReverseSpeedKmh;
		TankData.VisionRadius = OpenTopVehicleVisionRadius;
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, PzJager_Radixite + Su76RadixiteCostOffset},
			{ERTSResourceType::Resource_VehicleParts, PzJager_VehicleParts + Su76VehiclePartsCostOffset}
		});
		TankData.Abilities = BasicTankDestroyerAbilities;
		TankData.ExperienceLevels = GetLightTankDestroyerExpLevels();
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseLightTankExp * Su76ExpWorthMlt, 5);
		TankData.ExperienceMultiplier = 1.0f;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_SU_76, TankData);
	}

	// Director of Harvest versions: the base tank's data with its own price (untested proposals). Health and speed
	// are only changed below the lambda where a version needs it.
	const auto AddLightHarvestVersion = [this](const ETankSubtype Base, const ETankSubtype Version,
	                                           const int32 Radixite, const int32 VehicleParts) -> FTankData&
	{
		FTankData Data = M_TPlayerTankDataHashMap.FindRef(Base);
		Data.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, Radixite},
			{ERTSResourceType::Resource_VehicleParts, VehicleParts}
		});
		return M_TPlayerTankDataHashMap.Add(Version, Data);
	};
	using ETank = ETankSubtype;
	AddLightHarvestVersion(ETank::Tank_T26, ETank::Tank_T26_OxTeam, 350, 125).VehicleMaxSpeedKmh = 14;
	AddLightHarvestVersion(ETank::Tank_T26, ETank::Tank_T26_Weevils, 375, 125);
	AddLightHarvestVersion(ETank::Tank_T70, ETank::Tank_T70_CropDuster, 375, 150);
	AddLightHarvestVersion(ETank::Tank_T70, ETank::Tank_T70_SeedDrill, 375, 160);
	AddLightHarvestVersion(ETank::Tank_SU_76, ETank::Tank_SU_76_Stork, 400, 210);
	{
		// Burdock carries hedgehog plates: tougher and slower than the SU-76.
		constexpr float BurdockHealthMlt = 1.35f;
		constexpr int32 BurdockMaxSpeedKmh = 22;
		FTankData& BurdockData = AddLightHarvestVersion(ETank::Tank_SU_76, ETank::Tank_SU_76_Burdock, 325, 200);
		BurdockData.MaxHealth *= BurdockHealthMlt;
		BurdockData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(BurdockData.MaxHealth);
		BurdockData.VehicleMaxSpeedKmh = BurdockMaxSpeedKmh;
	}
}

void ACPPGameState::InitAllGameMediumTankData()
{
	using namespace DeveloperSettings::GameBalance::UnitCosts;
	using namespace DeveloperSettings::GameBalance::UnitCosts::MediumTanks;
	using namespace DeveloperSettings::GameBalance::VisionRadii::UnitVision;
	using namespace DeveloperSettings::GameBalance::Experience;

	using DeveloperSettings::GameBalance::UnitHealth::LightMediumTankBase;
	using DeveloperSettings::GameBalance::UnitHealth::MediumTankHealthBase;
	using DeveloperSettings::GameBalance::UnitHealth::T3MediumTankBase;
	using DeveloperSettings::GameBalance::UnitHealth::OneLightTankShotHp;
	using DeveloperSettings::GameBalance::UnitHealth::OneMediumTankShotHp;

	const TArray<FUnitAbilityEntry> BasicTankAbilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdReverseMove,
		EAbilityID::IdNoAbility,
		EAbilityID::IdDigIn, EAbilityID::IdRotateTowards, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility,
	});
	const TArray<FUnitAbilityEntry> TankAbilitiesWithRockets = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdReverseMove,
		EAbilityID::IdNoAbility,
		EAbilityID::IdDigIn, EAbilityID::IdRotateTowards, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround,
		EAbilityID::IdFireRockets, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility,
	});
	const TArray<FUnitAbilityEntry> BasicTankDestroyerAbilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdReverseMove,
		EAbilityID::IdNoAbility,
		EAbilityID::IdDigIn, EAbilityID::IdRotateTowards, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility,
	});
	const TArray<FUnitAbilityEntry> BasicHarvesterTankAbilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdReverseMove,
		EAbilityID::IdNoAbility,
		EAbilityID::IdHarvestResource, EAbilityID::IdRotateTowards, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility,
	});

	FTankData TankData;

	// ------------------------------- GER Medium Tanks -------------------------------

	// Pz III J
	TankData.MaxHealth = LightMediumTankBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 14 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 25;
	TankData.VehicleReverseSpeedKmh = 15;
	TankData.VisionRadius = T2TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PzIIIJ_Radixite},
		{ERTSResourceType::Resource_VehicleParts, PzIIIJ_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetLightMediumTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseMediumTankExp * 0.9f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_PzIII_J, TankData);

	// Pz III AA
	TankData.MaxHealth = LightMediumTankBase + DeveloperSettings::GameBalance::UnitHealth::FixedVehicleHealthOffsets::PzIIIAA;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 35 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 25;
	TankData.VehicleReverseSpeedKmh = 15;
	TankData.VisionRadius = T2TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PzIIIAA_Radixite},
		{ERTSResourceType::Resource_VehicleParts, PzIIIAA_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetLightMediumTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseMediumTankExp * 0.9f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_PzIII_AA, TankData);

	// Pz III J Commander (rockets)
	TankData.MaxHealth = DeveloperSettings::GameBalance::UnitHealth::CommandVehicleHp;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 20 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 25;
	TankData.VehicleReverseSpeedKmh = 15;
	TankData.VisionRadius = T2TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PzIIIJCommander_Radixite},
		{ERTSResourceType::Resource_VehicleParts, PzIIIJCommander_VehicleParts}
	});
	TankData.Abilities = TankAbilitiesWithRockets;
	TankData.ExperienceLevels = GetCommandTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseMediumTankExp * 3.f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_PzIII_J_Commander, TankData);

	// Pz III M
	TankData.MaxHealth = MediumTankHealthBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 14 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 22;
	TankData.VehicleReverseSpeedKmh = 15;
	TankData.VisionRadius = T2TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PzIIIM_Radixite},
		{ERTSResourceType::Resource_VehicleParts, PzIIIM_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetMediumTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseMediumTankExp * 1.f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_PzIII_M, TankData);


	// Pz III FLAMM
	TankData.MaxHealth = MediumTankHealthBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 20 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 24;
	TankData.VehicleReverseSpeedKmh = 15;
	TankData.VisionRadius = T2TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PzIIIFlamm_Radixite},
		{ERTSResourceType::Resource_VehicleParts, PzIIIFlamm_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetMediumArtillerySpecialVehicleExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseMediumTankExp * 2.f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_PzIII_FLamm, TankData);

	// Pz IV G
	TankData.MaxHealth = MediumTankHealthBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 14 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 26;
	TankData.VehicleReverseSpeedKmh = 15;
	TankData.VisionRadius = T2TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PzIVG_Radixite},
		{ERTSResourceType::Resource_VehicleParts, PzIVG_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetMediumTankExpLevels();
	TankData.ExperienceWorth = BaseMediumTankExp;
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_PzIV_G, TankData);


	// PZ IV H; railgun vehicle.
	TankData.TurretRotationSpeed = 18 * TankTurretTurnRateMultiplier;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PzIVH_Radixite},
		{ERTSResourceType::Resource_VehicleParts, PzIVH_VehicleParts}
	});
	TankData.ExperienceLevels = GetMediumArtillerySpecialVehicleExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseMediumTankExp * 2.f, 5);
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_PzIV_H, TankData);

	// PZ IV Rockets
	TankData.TurretRotationSpeed = 18 * TankTurretTurnRateMultiplier;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PzIVRockets_Radixite},
		{ERTSResourceType::Resource_VehicleParts, PzIVRockets_VehicleParts}
	});
	TankData.Abilities = TankAbilitiesWithRockets;
	TankData.ExperienceLevels = GetMediumArtillerySpecialVehicleExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseMediumTankExp * 2.f, 5);
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_PZIV_Rockets, TankData);

	// Pz IV F1
	TankData.MaxHealth = MediumTankHealthBase + DeveloperSettings::GameBalance::UnitHealth::FixedVehicleHealthOffsets::PzIVF1;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 14 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 26;
	TankData.VehicleReverseSpeedKmh = 15;
	TankData.VisionRadius = T2TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PzIVF1_Radixite},
		{ERTSResourceType::Resource_VehicleParts, PzIVF1_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetLightMediumTankExpLevels();
	TankData.ExperienceWorth = BxpHelpers::RoundToNearestMultipleOfFive(BaseMediumTankExp * 0.9f);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_PzIV_F1, TankData);

	// Pz IV F1 Commander
	TankData.MaxHealth = DeveloperSettings::GameBalance::UnitHealth::CommandVehicleHp;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 14 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 26;
	TankData.VehicleReverseSpeedKmh = 15;
	TankData.VisionRadius = T2TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PzIVF1Commander_Radixite},
		{ERTSResourceType::Resource_VehicleParts, PzIVF1Commander_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetCommandTankExpLevels();
	TankData.ExperienceWorth = BxpHelpers::RoundToNearestMultipleOfFive(BaseMediumTankExp * 3.f);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_PzIV_F1_Commander, TankData);

	// Jaguar 
	TankData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(MediumTankHealthBase * 1.2f, 10);
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 55 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 35 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 35;
	TankData.VehicleReverseSpeedKmh = 20;
	TankData.VisionRadius = T2TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Jaguar_Radixite},
		{ERTSResourceType::Resource_VehicleParts, Jaguar_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetLightMediumTankExpLevels();
	TankData.ExperienceWorth = BxpHelpers::RoundToNearestMultipleOfFive(BaseMediumTankExp * 1.5f);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Jaguar, TankData);

	// Brummbär
	TankData.MaxHealth = MediumTankHealthBase + DeveloperSettings::GameBalance::UnitHealth::FixedVehicleHealthOffsets::Brumbar;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 30 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 14 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 22;
	TankData.VehicleReverseSpeedKmh = 15;
	TankData.VisionRadius = T2TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Brumbar_Radixite},
		{ERTSResourceType::Resource_VehicleParts, Brumbar_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetMediumArtillerySpecialVehicleExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseMediumTankExp * 2.5f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Brumbar, TankData);

	// StuG (medium TD) 
	TankData.MaxHealth = MediumTankHealthBase - OneLightTankShotHp;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 45 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 15 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 26;
	TankData.VehicleReverseSpeedKmh = 15;
	TankData.VisionRadius = T2TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Stug_Radixite},
		{ERTSResourceType::Resource_VehicleParts, Stug_VehicleParts}
	});
	TankData.Abilities = BasicTankDestroyerAbilities;
	TankData.ExperienceLevels = GetMediumTankDestroyerExpLevels();
	TankData.ExperienceWorth = BaseMediumTankExp;
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Stug, TankData);

	// Jagdpanzer IV/70 (medium TD): thicker sloped front than the StuG and the Panther's gun.
	{
		const float PzIV70ExpWorthMlt = 1.3f;

		TankData.MaxHealth = MediumTankHealthBase;
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = 12 * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = 24;
		TankData.VehicleReverseSpeedKmh = 12;
		TankData.VisionRadius = T2TankVisionRadius;
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, PzIV70_Radixite},
			{ERTSResourceType::Resource_VehicleParts, PzIV70_VehicleParts}
		});
		TankData.Abilities = BasicTankDestroyerAbilities;
		TankData.ExperienceLevels = GetMediumTankDestroyerExpLevels();
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseMediumTankExp * PzIV70ExpWorthMlt, 5);
		TankData.ExperienceMultiplier = 1.0f;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_PzIV_70, TankData);
	}
	
	// E-25 T3 tank destroyer: a light, fast, low-profile casemate TD. It used to inherit health, armour, speeds,
	// vision and abilities from the Jagdpanzer IV/70 block above; these are its own values now (TUNABLE): less health
	// and lighter armour than the JP IV/70, much faster. Weak Spot Aim is a component on the base BP, not in Abilities.
	{
		constexpr float E25HealthMlt = 0.8f;
		TankData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(MediumTankHealthBase * E25HealthMlt, 10);
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = 55 * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = 15 * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = 38;
		TankData.VehicleReverseSpeedKmh = 20;
		TankData.VisionRadius = T2TankVisionRadius;
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, E25_Radixite},
			{ERTSResourceType::Resource_VehicleParts, E25_VehicleParts}
		});
		TankData.Abilities = BasicTankDestroyerAbilities;
		TankData.ExperienceLevels = GetHeavyTankDestroyerExpLevels();
		TankData.ExperienceWorth = BaseHeavyTankExp;
		TankData.ExperienceMultiplier = 1.0f;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_E25, TankData);
	}

	// ------------------------------- RUS Medium Tanks -------------------------------

	// T-34/76
	TankData.MaxHealth = MediumTankHealthBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 49 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 25 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 26;
	TankData.VehicleReverseSpeedKmh = 18;
	TankData.VisionRadius = T2TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PzIIIM_Radixite - 50},
		{ERTSResourceType::Resource_VehicleParts, PzIIIM_VehicleParts - 10}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetMediumTankExpLevels();
	TankData.ExperienceWorth = BaseMediumTankExp;
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_T34_76, TankData);

	// T-34/76 Pastukh (Director of Harvest): a second crewed turret with four 12.7 mm guns.
	// TUNABLE, untested balance numbers.
	{
		constexpr float PastukhHealthMlt = 1.2f;
		constexpr float PastukhRadixiteMlt = 1.3f;
		constexpr float PastukhPartsMlt = 1.4f;
		FTankData PastukhData = TankData;
		PastukhData.MaxHealth = TankData.MaxHealth * PastukhHealthMlt;
		PastukhData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(PastukhData.MaxHealth);
		PastukhData.Cost = FUnitCost({
			{
				ERTSResourceType::Resource_Radixite,
				BxpHelpers::RoundToNearestMultipleOfFive((PzIIIM_Radixite - 50) * PastukhRadixiteMlt)
			},
			{
				ERTSResourceType::Resource_VehicleParts,
				BxpHelpers::RoundToNearestMultipleOfFive((PzIIIM_VehicleParts - 10) * PastukhPartsMlt)
			}
		});
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_T34_76_Pastukh, PastukhData);
	}

	// T-34-AA
	{
		const int32 T34AaVehiclePartsCostOffset = -25;
		const int32 T34AaRadixiteCostOffset = -20;

		TankData.MaxHealth = MediumTankHealthBase;
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = 49 * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = 25 * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = 26;
		TankData.VehicleReverseSpeedKmh = 18;
		TankData.VisionRadius = T2TankVisionRadius;
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, PzIIIM_Radixite + T34AaRadixiteCostOffset},
			{ERTSResourceType::Resource_VehicleParts, PzIIIM_VehicleParts + T34AaVehiclePartsCostOffset}
		});
		TankData.Abilities = BasicTankAbilities;
		TankData.ExperienceLevels = GetMediumTankExpLevels();
		TankData.ExperienceWorth = BxpHelpers::RoundToNearestMultipleOfFive(BaseMediumTankExp * 1.33f);
		TankData.ExperienceMultiplier = 1.0f;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_T34_AA, TankData);
	}

	// T-34/76L
	{
		const int32 T34_76_L_RadixiteCostOffset = 25;
		const int32 T34_76_L_VehiclePartsCostOffset = 120;
		const float T34_76_L_ExpWorthMlt = 1.67f;

		TankData.MaxHealth = MediumTankHealthBase;
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = 49 * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = 25 * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = 26;
		TankData.VehicleReverseSpeedKmh = 18;
		TankData.VisionRadius = T2TankVisionRadius;
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, PzIIIM_Radixite + T34_76_L_RadixiteCostOffset},
			{ERTSResourceType::Resource_VehicleParts, PzIIIM_VehicleParts + T34_76_L_VehiclePartsCostOffset}
		});
		TankData.Abilities = BasicTankAbilities;
		TankData.ExperienceLevels = GetMediumArtillerySpecialVehicleExpLevels();
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(
			BaseMediumTankExp * T34_76_L_ExpWorthMlt, 5);
		TankData.ExperienceMultiplier = 1.0f;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_T34_76_L, TankData);
	}

	// T-34E
	TankData.MaxHealth = MediumTankHealthBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 49 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 25 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 26;
	TankData.VehicleReverseSpeedKmh = 18;
	TankData.VisionRadius = T2TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PzIVH_Radixite},
		{ERTSResourceType::Resource_VehicleParts, PzIIIM_VehicleParts + 50}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetMediumTankExpLevels();
	TankData.ExperienceWorth = BxpHelpers::RoundToNearestMultipleOfFive(BaseMediumTankExp * 1.33f);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_T34E, TankData);

	// T-34/85
	TankData.MaxHealth = MediumTankHealthBase + OneMediumTankShotHp
		- DeveloperSettings::GameBalance::UnitHealth::T34_85BreakpointTrim;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 20 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 22;
	TankData.VehicleReverseSpeedKmh = 18;
	TankData.VisionRadius = T2TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PzIIIM_Radixite + 75},
		{ERTSResourceType::Resource_VehicleParts, PzIIIM_VehicleParts + 75}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetMediumTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(
		MediumTankHealthBase / DeveloperSettings::GameBalance::UnitHealth::VehicleHealthMlt * 1.45f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_T34_85, TankData);

	// T-34/100
	TankData.MaxHealth = MediumTankHealthBase + OneMediumTankShotHp;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 15 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 22;
	TankData.VehicleReverseSpeedKmh = 8;
	TankData.VisionRadius = T2TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PzIIIM_Radixite + 175},
		{ERTSResourceType::Resource_VehicleParts, PzIIIM_VehicleParts + 75}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetMediumTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(
		MediumTankHealthBase / DeveloperSettings::GameBalance::UnitHealth::VehicleHealthMlt * 2.2f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_T34_100, TankData);

	// T-34 Harvester (pile-driver breaker): medium armour, slower than a T-34 with the mast and hopper.
	TankData.MaxHealth = MediumTankHealthBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = HarvesterBaseTurnRate * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 14 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 22;
	TankData.VehicleReverseSpeedKmh = 12;
	TankData.VisionRadius = T1TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, T34Harvester_Radixite}
	});
	TankData.Abilities = BasicHarvesterTankAbilities;
	TankData.ExperienceLevels = GetMediumTankExpLevels();
	TankData.ExperienceWorth = BaseMediumTankExp;
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_T34_Harvester, TankData);

	// Pz IV Harvester (twin saws + conveyor): medium armour, slower than a Pz IV with the saw frame and hopper.
	TankData.MaxHealth = MediumTankHealthBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = HarvesterBaseTurnRate * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 14 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 22;
	TankData.VehicleReverseSpeedKmh = 12;
	TankData.VisionRadius = T1TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PzIVHarvester_Radixite}
	});
	TankData.Abilities = BasicHarvesterTankAbilities;
	TankData.ExperienceLevels = GetMediumTankExpLevels();
	TankData.ExperienceWorth = BaseMediumTankExp;
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_PzIV_Harvester, TankData);

	// SU-85
	{
		const float SuMediumTankDestroyerBaseHealth = MediumTankHealthBase + OneLightTankShotHp;
		const float SuMediumTankDestroyerHealthMlt = 1.2f;
		const float SuMediumTankDestroyerHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(
			SuMediumTankDestroyerBaseHealth * SuMediumTankDestroyerHealthMlt, 10);
		const float SuMediumTankDestroyerRotationSpeed = 35.f;
		const float SuMediumTankDestroyerTurretRotationSpeed = 15.f;
		const float SuMediumTankDestroyerMaxSpeedKmh = 22.f;
		const float SuMediumTankDestroyerReverseSpeedKmh = 12.f;
		const int32 Su85RadixiteCostOffset = 100;
		const int32 Su85VehiclePartsCostOffset = 50;
		const float Su85LaserHealthMlt = 1.1f;
		const int32 Su85LaserRadixiteCostOffset = 250;
		const int32 Su85LaserVehiclePartsCostOffset = 150;
		const float Su85LaserExpWorthMlt = 2.25f;
		const int32 Su100RadixiteCostOffset = 100;
		const int32 Su100VehiclePartsCostOffset = 75;
		const float Su100ExpWorthMlt = 1.1f;
		const int32 Su122RadixiteCostOffset = 150;
		const int32 Su122VehiclePartsCostOffset = 120;
		const float Su122ExpWorthMlt = 1.5f;
		const float Su122MaxSpeedKmh = 20.f;
		const float Su122ReverseSpeedKmh = 10.f;

		TankData.MaxHealth = SuMediumTankDestroyerHealth;
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = SuMediumTankDestroyerRotationSpeed * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = SuMediumTankDestroyerTurretRotationSpeed * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = SuMediumTankDestroyerMaxSpeedKmh;
		TankData.VehicleReverseSpeedKmh = SuMediumTankDestroyerReverseSpeedKmh;
		TankData.VisionRadius = T2TankVisionRadius;
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, Stug_Radixite + Su85RadixiteCostOffset},
			{ERTSResourceType::Resource_VehicleParts, Stug_VehicleParts + Su85VehiclePartsCostOffset}
		});
		TankData.Abilities = BasicTankDestroyerAbilities;
		TankData.ExperienceLevels = GetMediumTankDestroyerExpLevels();
		TankData.ExperienceWorth = BxpHelpers::RoundToNearestMultipleOfFive(BaseMediumTankExp * 1.33f);
		TankData.ExperienceMultiplier = 1.0f;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_SU_85, TankData);

		TankData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(
			SuMediumTankDestroyerHealth * Su85LaserHealthMlt, 10);
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = SuMediumTankDestroyerRotationSpeed * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = SuMediumTankDestroyerTurretRotationSpeed * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = SuMediumTankDestroyerMaxSpeedKmh;
		TankData.VehicleReverseSpeedKmh = SuMediumTankDestroyerReverseSpeedKmh;
		TankData.VisionRadius = T2TankVisionRadius;
		TankData.Cost = FUnitCost({
			{
				ERTSResourceType::Resource_Radixite,
				Stug_Radixite + Su85LaserRadixiteCostOffset
			},
			{
				ERTSResourceType::Resource_VehicleParts,
				Stug_VehicleParts + Su85LaserVehiclePartsCostOffset
			}
		});
		TankData.Abilities = BasicTankDestroyerAbilities;
		TankData.ExperienceLevels = GetMediumArtillerySpecialVehicleExpLevels();
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(
			BaseMediumTankExp * Su85LaserExpWorthMlt, 5);
		TankData.ExperienceMultiplier = 1.0f;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_SU_85_L, TankData);

		TankData.MaxHealth = SuMediumTankDestroyerHealth;
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = SuMediumTankDestroyerRotationSpeed * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = SuMediumTankDestroyerTurretRotationSpeed * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = SuMediumTankDestroyerMaxSpeedKmh;
		TankData.VehicleReverseSpeedKmh = SuMediumTankDestroyerReverseSpeedKmh;
		TankData.VisionRadius = T2TankVisionRadius;
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, Stug_Radixite + Su100RadixiteCostOffset},
			{ERTSResourceType::Resource_VehicleParts, Stug_VehicleParts + Su100VehiclePartsCostOffset}
		});
		TankData.Abilities = BasicTankDestroyerAbilities;
		TankData.ExperienceLevels = GetMediumTankDestroyerExpLevels();
		TankData.ExperienceWorth =
			RTSFunctionLibrary::RoundToNearestMultipleOf(BaseMediumTankExp * Su100ExpWorthMlt, 5);
		TankData.ExperienceMultiplier = 1.0f;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_SU_100, TankData);

		TankData.MaxHealth = SuMediumTankDestroyerHealth;
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = SuMediumTankDestroyerRotationSpeed * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = SuMediumTankDestroyerTurretRotationSpeed * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = Su122MaxSpeedKmh;
		TankData.VehicleReverseSpeedKmh = Su122ReverseSpeedKmh;
		TankData.VisionRadius = T2TankVisionRadius;
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, Stug_Radixite + Su122RadixiteCostOffset},
			{ERTSResourceType::Resource_VehicleParts, Stug_VehicleParts + Su122VehiclePartsCostOffset}
		});
		TankData.Abilities = BasicTankDestroyerAbilities;
		TankData.ExperienceLevels = GetMediumArtillerySpecialVehicleExpLevels();
		TankData.ExperienceWorth =
			RTSFunctionLibrary::RoundToNearestMultipleOf(BaseMediumTankExp * Su122ExpWorthMlt, 5);
		TankData.ExperienceMultiplier = 1.0f;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_SU_122, TankData);

		// Director of Forge versions: the SU-122 with another gun and its own price. Untested proposals.
		FTankData ForgeSu122Data = TankData;
		ForgeSu122Data.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, 565},
			{ERTSResourceType::Resource_VehicleParts, 305}
		});
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_SU_122_Rezak, ForgeSu122Data);
		ForgeSu122Data.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, 540},
			{ERTSResourceType::Resource_VehicleParts, 295}
		});
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_SU_122_Kovsh, ForgeSu122Data);
	}

	// T-44/100L
	{
		const float T44LaserRotationSpeed = 60.f;
		const float T44LaserTurretRotationSpeed = 30.f;
		const float T44LaserMaxSpeedKmh = 30.f;
		const float T44LaserReverseSpeedKmh = 20.f;
		const float T44LaserCostMlt = 2.0f;
		const float T44LaserExpWorthMlt = 3.5f;
		const int32 T44LaserCost = RTSFunctionLibrary::RoundToNearestMultipleOf(
			HeavyTanks::PantherG_Radixite * T44LaserCostMlt, 10);
		const int32 T44LaserVehiclePartsCost = RTSFunctionLibrary::RoundToNearestMultipleOf(
			HeavyTanks::PantherG_VehicleParts * T44LaserCostMlt, 10);

		TankData.MaxHealth = T3MediumTankBase;
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyArmorResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = T44LaserRotationSpeed * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = T44LaserTurretRotationSpeed * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = T44LaserMaxSpeedKmh;
		TankData.VehicleReverseSpeedKmh = T44LaserReverseSpeedKmh;
		TankData.VisionRadius = T2TankVisionRadius;
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, T44LaserCost},
			{ERTSResourceType::Resource_VehicleParts, T44LaserVehiclePartsCost}
		});
		TankData.Abilities = BasicTankAbilities;
		TankData.ExperienceLevels = GetHeavyTankExpLevels();
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(
			BaseMediumTankExp * T44LaserExpWorthMlt, 5);
		TankData.ExperienceMultiplier = 1.0f;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_T44_100L, TankData);
	}

	// T-44/155: the T-44/100L hull carrying a 155mm howitzer; the heavier turret turns slower.
	{
		const float T44HowitzerRotationSpeed = 55.f;
		const float T44HowitzerTurretRotationSpeed = 16.f;
		const float T44HowitzerMaxSpeedKmh = 28.f;
		const float T44HowitzerReverseSpeedKmh = 18.f;
		const float T44HowitzerExpWorthMlt = 3.0f;
		const int32 T44HowitzerCost = 700;
		const int32 T44HowitzerVehiclePartsCost = 400;

		TankData.MaxHealth = T3MediumTankBase;
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyArmorResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = T44HowitzerRotationSpeed * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = T44HowitzerTurretRotationSpeed * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = T44HowitzerMaxSpeedKmh;
		TankData.VehicleReverseSpeedKmh = T44HowitzerReverseSpeedKmh;
		TankData.VisionRadius = T3TankVisionRadius;
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, T44HowitzerCost},
			{ERTSResourceType::Resource_VehicleParts, T44HowitzerVehiclePartsCost}
		});
		TankData.Abilities = BasicTankAbilities;
		TankData.ExperienceLevels = GetHeavyArtillerySpecialVehicleExpLevels();
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(
			BaseMediumTankExp * T44HowitzerExpWorthMlt, 5);
		TankData.ExperienceMultiplier = 1.0f;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_T44_155, TankData);
	}

	// Director of Harvest versions, see HarvestTankVersions.
	for (const HarvestTankVersions::FVersion& Version : HarvestTankVersions::Versions)
	{
		FTankData Data = M_TPlayerTankDataHashMap.FindRef(Version.Base);
		Data.MaxHealth *= Version.HealthMlt;
		Data.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(Data.MaxHealth);
		Data.VehicleMaxSpeedKmh =
			static_cast<decltype(Data.VehicleMaxSpeedKmh)>(Data.VehicleMaxSpeedKmh * Version.SpeedMlt);
		Data.VehicleRotationSpeed =
			static_cast<decltype(Data.VehicleRotationSpeed)>(Data.VehicleRotationSpeed * Version.TurnRateMlt);
		Data.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, Version.Radixite},
			{ERTSResourceType::Resource_VehicleParts, Version.VehicleParts}
		});
		M_TPlayerTankDataHashMap.Add(Version.Version, Data);
	}
}

void ACPPGameState::InitAllGameHeavyTankData()
{
	using namespace DeveloperSettings::GameBalance::UnitCosts;
	using namespace DeveloperSettings::GameBalance::UnitCosts::HeavyTanks;
	using namespace DeveloperSettings::GameBalance::VisionRadii::UnitVision;
	using namespace DeveloperSettings::GameBalance::Experience;

	using DeveloperSettings::GameBalance::UnitHealth::MediumTankHealthBase;
	using DeveloperSettings::GameBalance::UnitHealth::T3MediumTankBase;
	using DeveloperSettings::GameBalance::UnitHealth::T2HeavyTankBase;
	using DeveloperSettings::GameBalance::UnitHealth::T3HeavyTankBase;
	using DeveloperSettings::GameBalance::UnitHealth::OneMediumTankShotHp;
	using DeveloperSettings::GameBalance::UnitHealth::OneHeavyTankShotHp;

	const TArray<FUnitAbilityEntry> BasicTankAbilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdReverseMove,
		EAbilityID::IdNoAbility,
		EAbilityID::IdDigIn, EAbilityID::IdRotateTowards, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility,
	});
	const TArray<FUnitAbilityEntry> TankAbilitiesWithRockets = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdReverseMove,
		EAbilityID::IdNoAbility,
		EAbilityID::IdDigIn, EAbilityID::IdRotateTowards, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround,
		EAbilityID::IdFireRockets, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility,
	});
	const TArray<FUnitAbilityEntry> BasicTankDestroyerAbilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdReverseMove,
		EAbilityID::IdNoAbility,
		EAbilityID::IdDigIn, EAbilityID::IdRotateTowards, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility
	});

	FTankData TankData;

	// ------------------------------- GER Heavy Tanks -------------------------------

	// Jagdpanther (heavy TD tier per original)
	TankData.MaxHealth = T3MediumTankBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 25 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 8 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 28;
	TankData.VehicleReverseSpeedKmh = 11;
	TankData.VisionRadius = T3TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, JagdPanther_Radixite},
		{ERTSResourceType::Resource_VehicleParts, JagdPanther_VehicleParts}
	});
	TankData.Abilities = FAbilityHelpers::SwapAtIdForNewEntry(TankAbilitiesWithRockets, EAbilityID::IdFireRockets,
	                                                          FAbilityHelpers::GetRocketAbilityEntry(
		                                                          EAttachedRocketAbilityType::SmallRockets));
	TankData.ExperienceLevels = GetHeavyTankDestroyerExpLevels();
	TankData.ExperienceWorth = BxpHelpers::RoundToNearestMultipleOfFive(BaseHeavyTankExp * 1.33f);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_JagdPanther, TankData);

	// Maus.
	TankData.MaxHealth = DeveloperSettings::GameBalance::UnitHealth::SuperHeavyTankBase + 2 * OneHeavyTankShotHp;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetISuperHeavyArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 15 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 8 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 8;
	TankData.VehicleReverseSpeedKmh = 5;
	TankData.VisionRadius = SuperHeavyTankVision;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Maus_Radixite},
		{ERTSResourceType::Resource_VehicleParts, Maus_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetSuperHeavyTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseSuperHeavyTankExp * 1.5f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Maus, TankData);
	// E100 less health but more speed than Maus
	TankData.MaxHealth = DeveloperSettings::GameBalance::UnitHealth::SuperHeavyTankBase;
	TankData.VehicleRotationSpeed = 20 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 12 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 12;
	TankData.VehicleReverseSpeedKmh = 8;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, E100_Radixite},
		{ERTSResourceType::Resource_VehicleParts, E100_VehicleParts}
	});
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_E100, TankData);

	// Panther G
	TankData.MaxHealth = T3MediumTankBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 20 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 30;
	TankData.VehicleReverseSpeedKmh = 8;
	TankData.VisionRadius = T3TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PantherG_Radixite},
		{ERTSResourceType::Resource_VehicleParts, PantherG_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetHeavyTankExpLevels();
	TankData.ExperienceWorth = BaseHeavyTankExp;
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_PantherG, TankData);

	// Panzer V/IV (hybrid) — increased cost *1.5 and *2 per original
	{
		FTankData PzV_IV = TankData;
		PzV_IV.Cost = FUnitCost({
			{
				ERTSResourceType::Resource_Radixite,
				PanzerV_IV_Radixite
			},
			{
				ERTSResourceType::Resource_VehicleParts,
				PanzerV_IV_VehicleParts
			}
		});
		TankData.ExperienceLevels = GetHeavyArtillerySpecialVehicleExpLevels();
		TankData.ExperienceWorth = BxpHelpers::RoundToNearestMultipleOfFive(BaseHeavyTankExp * 2.f);
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_PanzerV_IV, PzV_IV);

		FTankData PzV_III = PzV_IV;
		PzV_III.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, PanzerV_III_Radixite},
			{ERTSResourceType::Resource_VehicleParts, PanzerV_III_VehicleParts}
		});
		PzV_III.TurretRotationSpeed = 25;
		TankData.ExperienceLevels = GetHeavyArtillerySpecialVehicleExpLevels();
		TankData.ExperienceWorth = BxpHelpers::RoundToNearestMultipleOfFive(BaseHeavyTankExp * 2.f);
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_PanzerV_III, PzV_III);

		FTankData PantherD = PzV_IV;
		PantherD.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, PantherD_Radixite},
			{ERTSResourceType::Resource_VehicleParts, PantherD_VehicleParts}
		});
		PantherD.TurretRotationSpeed = 12;
		TankData.ExperienceLevels = GetHeavyTankExpLevels();
		TankData.ExperienceWorth = BaseHeavyTankExp;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_PantherD, PantherD);
	}

	// Panther II
	TankData.MaxHealth = T3MediumTankBase + OneHeavyTankShotHp;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetISuperHeavyArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 40 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 25 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 40;
	TankData.VehicleReverseSpeedKmh = 20;
	TankData.VisionRadius = T3TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PantherII_Radixite},
		{ERTSResourceType::Resource_VehicleParts, PantherII_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetHeavyTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseHeavyTankExp * 1.33f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_PantherII, TankData);

	// Tiger / Tiger H1
	TankData.MaxHealth = T3HeavyTankBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 25 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 12 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 26;
	TankData.VehicleReverseSpeedKmh = 15;
	TankData.VisionRadius = T3TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Tiger_Radixite},
		{ERTSResourceType::Resource_VehicleParts, Tiger_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetHeavyTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseHeavyTankExp * 1.1f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Tiger, TankData);
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_TigerH1, TankData);

	// Tiger Rail (same as Tiger H1 with increased metal cost)
	{
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, Tiger_Radixite},
			{ERTSResourceType::Resource_VehicleParts, TigerRail_VehicleParts}
		});

		TankData.ExperienceLevels = GetHeavyArtillerySpecialVehicleExpLevels();
		TankData.ExperienceWorth = BxpHelpers::RoundToNearestMultipleOfFive(BaseHeavyTankExp * 2.f);

		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_TigerRail, TankData);
	}


	// Sturm Tiger
	TankData.MaxHealth = T3HeavyTankBase + DeveloperSettings::GameBalance::UnitHealth::FixedVehicleHealthOffsets::SturmTiger;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 25 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 12 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 26;
	TankData.VehicleReverseSpeedKmh = 15;
	TankData.VisionRadius = T3TankVisionRadius;
	TankData.Cost = FUnitCost({
		{
			ERTSResourceType::Resource_Radixite,
			SturmTiger_Radixite
		},
		{
			ERTSResourceType::Resource_VehicleParts,
			SturmTiger_VehicleParts
		}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetSuperHeavyArtillerySpecialVehicleExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseSuperHeavyTankExp* 2.5, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_SturmTiger, TankData);

	// King Tiger
	TankData.MaxHealth = T3HeavyTankBase + OneHeavyTankShotHp;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetISuperHeavyArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 15 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 19 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 15;
	TankData.VehicleReverseSpeedKmh = 8;
	TankData.VisionRadius = T3TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, KingTiger_Radixite},
		{ERTSResourceType::Resource_VehicleParts, KingTiger_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetHeavyTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseHeavyTankExp * 1.5f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_KingTiger, TankData);
	
	// JagdTiger Tiger
	TankData.MaxHealth = T3HeavyTankBase + OneHeavyTankShotHp;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetISuperHeavyArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 20 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 19 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 15;
	TankData.VehicleReverseSpeedKmh = 8;
	TankData.VisionRadius = T3TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, KingTiger_Radixite},
		{ERTSResourceType::Resource_VehicleParts, JagdTiger_VehicleParts}
	});
	TankData.Abilities = BasicTankDestroyerAbilities;
	TankData.ExperienceLevels = GetHeavyTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseHeavyTankExp * 2.f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_JagdTiger, TankData);

	// Tiger 105 (same as King Tiger with higher cost and exp)
	TankData.MaxHealth = T3HeavyTankBase + OneHeavyTankShotHp;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetISuperHeavyArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 15 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 19 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 15;
	TankData.VehicleReverseSpeedKmh = 8;
	TankData.VisionRadius = T3TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Tiger105_Radixite},
		{ERTSResourceType::Resource_VehicleParts, Tiger105_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetHeavyTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseHeavyTankExp * 1.75f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_Tiger105, TankData);

	// E-75 (King Tiger hull with heavier armor and the 128mm: one more shot of health, slower hull and turret)
	TankData.MaxHealth = T3HeavyTankBase + 2 * OneHeavyTankShotHp;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetISuperHeavyArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 14 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 15 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 14;
	TankData.VehicleReverseSpeedKmh = 8;
	TankData.VisionRadius = T3TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, E75_Radixite},
		{ERTSResourceType::Resource_VehicleParts, E75_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetHeavyTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseHeavyTankExp * 2.f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_E75, TankData);

	// E-50 Ausf. F (King Tiger hull, 50 t class: one shot less health than the King Tiger, faster hull and turret)
	TankData.MaxHealth = T3HeavyTankBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetISuperHeavyArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 19 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 22 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 20;
	TankData.VehicleReverseSpeedKmh = 9;
	TankData.VisionRadius = T3TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, E50_Radixite},
		{ERTSResourceType::Resource_VehicleParts, E50_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetHeavyTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseHeavyTankExp * 1.5f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_E50, TankData);

	// ------------------------------- RUS Heavy Tanks -------------------------------

	// T-28 (uses Medium exp levels per original)
	TankData.MaxHealth = T2HeavyTankBase - OneMediumTankShotHp;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 15 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 12 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 20;
	TankData.VehicleReverseSpeedKmh = 10;
	TankData.VisionRadius = T2TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, T2HeavyTankRadixiteCost - 175},
		{ERTSResourceType::Resource_VehicleParts, T2HeavyTankVehiclePartsCost - 50}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetMediumTankExpLevels();
	TankData.ExperienceWorth = MediumTankHealthBase / DeveloperSettings::GameBalance::UnitHealth::VehicleHealthMlt;
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_T28, TankData);

	// Director of Forge and Director of Harvest versions: the T-28 with other weapons and kit at its own price.
	// TUNABLE, untested balance numbers.
	{
		constexpr float DomnaFireThresholdMlt = 3.f;
		const auto AddT28Version = [this, &TankData](const ETankSubtype Version, const int32 Radixite,
		                                             const int32 VehicleParts) -> FTankData&
		{
			FTankData VersionData = TankData;
			VersionData.Cost = FUnitCost({
				{ERTSResourceType::Resource_Radixite, Radixite},
				{ERTSResourceType::Resource_VehicleParts, VehicleParts}
			});
			return M_TPlayerTankDataHashMap.Add(Version, VersionData);
		};
		AddT28Version(ETankSubtype::Tank_T28_Cheshuya, 430, 230);
		// The Domna carries a furnace behind heat shields: it is much harder to set on fire.
		AddT28Version(ETankSubtype::Tank_T28_Domna, 470, 260)
			.ResistancesAndDamageMlt.FireResistanceData.MaxFireThreshold *= DomnaFireThresholdMlt;
		AddT28Version(ETankSubtype::Tank_T28_Harvest_ThreeSisters, 650, 350);
		AddT28Version(ETankSubtype::Tank_T28_Harvest_ColdStore, 750, 350);
	}

	// T-28F (same combat stats as T-28, higher metal cost)
	{
		const float T28FMetalCostMultiplier = 1.3f;
		const int32 T28FVehiclePartsCost = FMath::RoundToInt(
			(T2HeavyTankVehiclePartsCost - 50) * T28FMetalCostMultiplier);

		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, T2HeavyTankRadixiteCost - 175},
			{ERTSResourceType::Resource_VehicleParts, T28FVehiclePartsCost}
		});
	TankData.ExperienceLevels = GetMediumArtillerySpecialVehicleExpLevels();
	TankData.ExperienceWorth = MediumTankHealthBase / DeveloperSettings::GameBalance::UnitHealth::VehicleHealthMlt * 2;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_T28F, TankData);
	}

	// T-35 (super large)
	TankData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(T3HeavyTankBase * 2.0f, 10);
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 15 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 12 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 12;
	TankData.VehicleReverseSpeedKmh = 6;
	TankData.VisionRadius = T3TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, 1100},
		{ERTSResourceType::Resource_VehicleParts, 400}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetT2HeavyTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseHeavyTankExp * 2.f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_T35, TankData);

	// KV-1 (uses  T2 heavy tank as not as powerful as regular heavies)
	TankData.MaxHealth = T2HeavyTankBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 15 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 12 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 12;
	TankData.VehicleReverseSpeedKmh = 6;
	TankData.VisionRadius = T2TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, T2HeavyTankRadixiteCost},
		{ERTSResourceType::Resource_VehicleParts, T2HeavyTankVehiclePartsCost}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetT2HeavyTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseT2HeavyTankExp* 1.0f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_KV_1, TankData);

	// Director of Harvest versions: the KV-1 at its own price (Garden 850 / 375, Homestead 700 / 325). Untested proposals.
	{
		FTankData HarvestKv1Data = TankData;
		HarvestKv1Data.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, T2HeavyTankRadixiteCost + 300},
			{ERTSResourceType::Resource_VehicleParts, T2HeavyTankVehiclePartsCost + 125}
		});
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_KV_1_Garden, HarvestKv1Data);
		HarvestKv1Data.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, T2HeavyTankRadixiteCost + 150},
			{ERTSResourceType::Resource_VehicleParts, T2HeavyTankVehiclePartsCost + 75}
		});
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_KV_1_Homestead, HarvestKv1Data);
	}

	// KV-2 (heavy exp levels; T3 vision; higher cost)
	TankData.MaxHealth = T2HeavyTankBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 15 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 12 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 12;
	TankData.VehicleReverseSpeedKmh = 6;
	TankData.VisionRadius = T3TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, T2HeavyTankRadixiteCost + 250},
		{ERTSResourceType::Resource_VehicleParts, T2HeavyTankVehiclePartsCost + 125}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetHeavyArtillerySpecialVehicleExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseT2HeavyTankExp* 2.5f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_KV_2, TankData);

	// Director of Forge versions: the KV-2 at its own price; the Kletka is also a little slower. Untested proposals.
	{
		constexpr int32 KletkaMaxSpeedKmh = 11;
		FTankData ForgeKv2Data = TankData;
		ForgeKv2Data.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, T2HeavyTankRadixiteCost + 375},
			{ERTSResourceType::Resource_VehicleParts, T2HeavyTankVehiclePartsCost + 175}
		});
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_KV_2_Kuvalda, ForgeKv2Data);
		ForgeKv2Data.VehicleMaxSpeedKmh = KletkaMaxSpeedKmh;
		ForgeKv2Data.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, T2HeavyTankRadixiteCost + 325},
			{ERTSResourceType::Resource_VehicleParts, T2HeavyTankVehiclePartsCost + 200}
		});
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_KV_2_Kletka, ForgeKv2Data);
	}

	// KV-1E (inherits KV-2 vision/speeds in your original — made explicit)
	TankData.MaxHealth = T2HeavyTankBase + 2.0f * OneMediumTankShotHp;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetISuperHeavyArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 22 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 12 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 12;
	TankData.VehicleReverseSpeedKmh = 6;
	TankData.VisionRadius = T3TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, T2HeavyTankRadixiteCost + 200},
		{ERTSResourceType::Resource_VehicleParts, T2HeavyTankVehiclePartsCost + 125}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetT2HeavyTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseT2HeavyTankExp* 1.33f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_KV_1E, TankData);
	TankData.ExperienceLevels = GetHeavyArtillerySpecialVehicleExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseHeavyTankExp* 2.5f, 5);
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_KV_1_Arc, TankData);

	// KV-IS (same speeds/vision as KV-1E per inheritance; health uses +2 * OneLightTankShot)
	TankData.MaxHealth = T2HeavyTankBase + 2.0f * DeveloperSettings::GameBalance::UnitHealth::OneLightTankShotHp;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 25 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 12 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 12;
	TankData.VehicleReverseSpeedKmh = 6;
	TankData.VisionRadius = T3TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, T2HeavyTankRadixiteCost + 200},
		{ERTSResourceType::Resource_VehicleParts, T2HeavyTankVehiclePartsCost + 125}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetT2HeavyTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseT2HeavyTankExp* 1.8f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_KV_IS, TankData);

	// IS-1
	TankData.MaxHealth = T3HeavyTankBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 25 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 14 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 20;
	TankData.VehicleReverseSpeedKmh = 10;
	TankData.VisionRadius = T3TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Tiger_Radixite},
		{ERTSResourceType::Resource_VehicleParts, Tiger_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetHeavyTankExpLevels();
	TankData.ExperienceWorth = BaseHeavyTankExp;
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_IS_1, TankData);

	// IS-2
	TankData.MaxHealth = T3HeavyTankBase + OneHeavyTankShotHp;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetISuperHeavyArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 25 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 14 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 20;
	TankData.VehicleReverseSpeedKmh = 10;
	TankData.VisionRadius = T3TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Tiger_Radixite + 200},
		{ERTSResourceType::Resource_VehicleParts, KingTiger_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetHeavyTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseHeavyTankExp * 1.33f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_IS_2, TankData);

	// IS-3 (super heavy)
	TankData.MaxHealth = DeveloperSettings::GameBalance::UnitHealth::SuperHeavyTankBase;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetISuperHeavyArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 25 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 14 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 17;
	TankData.VehicleReverseSpeedKmh = 9;
	TankData.VisionRadius = T3TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, IS3_Radixite},
		{ERTSResourceType::Resource_VehicleParts, IS3_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetSuperHeavyTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseSuperHeavyTankExp*  1.0f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_IS_3, TankData);

	// IS-3 Flame (super heavy variant)
	constexpr float Is3FlameHealthMultiplier = 1.5f;
	constexpr float Is3FlameTurretRotationMultiplier = 4.0f / 3.0f;
	TankData.MaxHealth = DeveloperSettings::GameBalance::UnitHealth::SuperHeavyTankBase * Is3FlameHealthMultiplier;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetISuperHeavyArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 25 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = FMath::RoundToInt(14.0f * Is3FlameTurretRotationMultiplier) * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 17;
	TankData.VehicleReverseSpeedKmh = 9;
	TankData.VisionRadius = T3TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Maus_Radixite},
		{ERTSResourceType::Resource_VehicleParts, Maus_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetSuperHeavyTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseSuperHeavyTankExp*  1.0f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_IS_3_Flame, TankData);

	// KV-5 (super heavy)
	TankData.MaxHealth = DeveloperSettings::GameBalance::UnitHealth::SuperHeavyTankBase + 2 * OneHeavyTankShotHp;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetISuperHeavyArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 20 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 12 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 12;
	TankData.VehicleReverseSpeedKmh = 8;
	TankData.VisionRadius = T3TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Maus_Radixite},
		{ERTSResourceType::Resource_VehicleParts, Maus_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetSuperHeavyTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseSuperHeavyTankExp* 1.67f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_KV_5, TankData);

	// IS-6 (heavy): tougher than the IS-2, below the IS-3, and the fastest of the IS line.
	TankData.MaxHealth = T3HeavyTankBase + 2 * OneHeavyTankShotHp;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetISuperHeavyArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 28 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 15 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 24;
	TankData.VehicleReverseSpeedKmh = 11;
	TankData.VisionRadius = T3TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, IS6_Radixite},
		{ERTSResourceType::Resource_VehicleParts, IS6_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetHeavyTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseHeavyTankExp * 1.5f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_IS6, TankData);

	// SMK (heavy): two turrets on a very long hull; KV-class armour, more hit points, slow and wide-turning.
	TankData.MaxHealth = T3HeavyTankBase + OneHeavyTankShotHp;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 16 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 13 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 15;
	TankData.VehicleReverseSpeedKmh = 7;
	TankData.VisionRadius = T3TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, SMK_Radixite},
		{ERTSResourceType::Resource_VehicleParts, SMK_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetHeavyTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseHeavyTankExp * 1.4f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_SMK, TankData);

	// KV-3 (heavy): IS-2 hit points and protection class from 120mm frontal plates, but 68 t on a 30 km/h design: slower
	// than the IS line and wider turning, with a heavier turret traverse than the IS-2.
	TankData.MaxHealth = T3HeavyTankBase + OneHeavyTankShotHp;
	TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetISuperHeavyArmorResistances(TankData.MaxHealth);
	TankData.VehicleRotationSpeed = 20 * TankTurnRateMultiplier;
	TankData.TurretRotationSpeed = 13 * TankTurretTurnRateMultiplier;
	TankData.VehicleMaxSpeedKmh = 16;
	TankData.VehicleReverseSpeedKmh = 8;
	TankData.VisionRadius = T3TankVisionRadius;
	TankData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, KV3_Radixite},
		{ERTSResourceType::Resource_VehicleParts, KV3_VehicleParts}
	});
	TankData.Abilities = BasicTankAbilities;
	TankData.ExperienceLevels = GetHeavyTankExpLevels();
	TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseHeavyTankExp * 1.33f, 5);
	TankData.ExperienceMultiplier = 1.0f;
	M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_KV3, TankData);

	// SU-152 (heavy tank destroyer)
	{
		const int32 Su152RadixiteCost = RTSFunctionLibrary::RoundToNearestMultipleOf(
			(JagdPanther_Radixite + MediumTanks::Stug_Radixite) * 0.5f, 10);
		const int32 Su152VehiclePartsCost = RTSFunctionLibrary::RoundToNearestMultipleOf(
			(JagdPanther_VehicleParts + MediumTanks::Stug_VehicleParts) * 0.5f, 10);

		TankData.MaxHealth = T3MediumTankBase;
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyArmorResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = 25 * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = 8 * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = 16;
		TankData.VehicleReverseSpeedKmh = 7;
		TankData.VisionRadius = T3TankVisionRadius;
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, Su152RadixiteCost},
			{ERTSResourceType::Resource_VehicleParts, Su152VehiclePartsCost}
		});
		TankData.Abilities = BasicTankDestroyerAbilities;
		TankData.ExperienceLevels = GetHeavyTankDestroyerExpLevels();
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseHeavyTankExp * 1.4f, 5);
		TankData.ExperienceMultiplier = 1.0f;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_SU_152, TankData);
	}

	// ISU-152 (heavy tank destroyer on the IS chassis)
	{
		const int32 Isu152RadixiteCost = RTSFunctionLibrary::RoundToNearestMultipleOf(
			(JagdPanther_Radixite + Tiger_Radixite) * 0.5f, 10);
		const int32 Isu152VehiclePartsCost = RTSFunctionLibrary::RoundToNearestMultipleOf(
			(JagdPanther_VehicleParts + Tiger_VehicleParts) * 0.5f, 10);
		const float Isu152VehicleRotationSpeed = 22.f;
		const float Isu152TurretRotationSpeed = 8.f;
		const float Isu152MaxSpeedKmh = 18.f;
		const float Isu152ReverseSpeedKmh = 8.f;
		const float Isu152ExpWorthMlt = 1.5f;

		TankData.MaxHealth = T3HeavyTankBase;
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyArmorResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = Isu152VehicleRotationSpeed * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = Isu152TurretRotationSpeed * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = Isu152MaxSpeedKmh;
		TankData.VehicleReverseSpeedKmh = Isu152ReverseSpeedKmh;
		TankData.VisionRadius = T3TankVisionRadius;
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, Isu152RadixiteCost},
			{ERTSResourceType::Resource_VehicleParts, Isu152VehiclePartsCost}
		});
		TankData.Abilities = BasicTankDestroyerAbilities;
		TankData.ExperienceLevels = GetHeavyTankDestroyerExpLevels();
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseHeavyTankExp * Isu152ExpWorthMlt, 5);
		TankData.ExperienceMultiplier = 1.0f;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_ISU_152, TankData);
	}

	// ISU-130 (heavy tank destroyer): the ISU-152's hull and armour; the long S-26 is slower to lay and costs more.
	{
		const float Isu130CostMlt = 1.1f;
		const int32 Isu130RadixiteCost = RTSFunctionLibrary::RoundToNearestMultipleOf(
			(JagdPanther_Radixite + Tiger_Radixite) * 0.5f * Isu130CostMlt, 10);
		const int32 Isu130VehiclePartsCost = RTSFunctionLibrary::RoundToNearestMultipleOf(
			(JagdPanther_VehicleParts + Tiger_VehicleParts) * 0.5f * Isu130CostMlt, 10);
		const float Isu130VehicleRotationSpeed = 21.f;
		const float Isu130TurretRotationSpeed = 7.f;
		const float Isu130MaxSpeedKmh = 18.f;
		const float Isu130ReverseSpeedKmh = 8.f;
		const float Isu130ExpWorthMlt = 1.6f;

		TankData.MaxHealth = T3HeavyTankBase;
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyArmorResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = Isu130VehicleRotationSpeed * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = Isu130TurretRotationSpeed * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = Isu130MaxSpeedKmh;
		TankData.VehicleReverseSpeedKmh = Isu130ReverseSpeedKmh;
		TankData.VisionRadius = T3TankVisionRadius;
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, Isu130RadixiteCost},
			{ERTSResourceType::Resource_VehicleParts, Isu130VehiclePartsCost}
		});
		TankData.Abilities = BasicTankDestroyerAbilities;
		TankData.ExperienceLevels = GetHeavyTankDestroyerExpLevels();
		TankData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(BaseHeavyTankExp * Isu130ExpWorthMlt, 5);
		TankData.ExperienceMultiplier = 1.0f;
		M_TPlayerTankDataHashMap.Add(ETankSubtype::Tank_ISU_130, TankData);
	}
}

void ACPPGameState::InitAllGameTrainData()
{
	using namespace DeveloperSettings::GameBalance::UnitHealth;
	using namespace DeveloperSettings::GameBalance::VisionRadii::UnitVision;
	using namespace DeveloperSettings::GameBalance::Experience;

	const TArray<FUnitAbilityEntry> BasicTrainAbilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdReverseMove,
		EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility
	});

	constexpr float TrainExperienceMultiplier = 1.0f;
	constexpr int32 RoundExperienceTo = 5;

	auto AddTrainData = [this, &BasicTrainAbilities](
		const ETankSubtype TankSubtype,
		const float TrainHealth,
		const int32 TrainRotationSpeed,
		const int32 TurretRotationSpeed,
		const int32 TrainMaxSpeedKmh,
		const int32 TrainReverseSpeedKmh,
		const int32 RadixiteCost,
		const int32 MetalCost,
		const TArray<FExperienceLevel>& TrainExperienceLevels,
		const int32 ExperienceWorth)
	{
		FTankData TankData;
		TankData.MaxHealth = TrainHealth;
		TankData.bScalesWithVehicleBalance = false;
		TankData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIMediumArmorResistances(TankData.MaxHealth);
		TankData.VehicleRotationSpeed = TrainRotationSpeed * TankTurnRateMultiplier;
		TankData.TurretRotationSpeed = TurretRotationSpeed * TankTurretTurnRateMultiplier;
		TankData.VehicleMaxSpeedKmh = TrainMaxSpeedKmh;
		TankData.VehicleReverseSpeedKmh = TrainReverseSpeedKmh;
		TankData.VisionRadius = TrainVisionRadius;
		TankData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, RadixiteCost},
			{ERTSResourceType::Resource_Metal, MetalCost}
		});
		TankData.Abilities = BasicTrainAbilities;
		TankData.ExperienceLevels = TrainExperienceLevels;
		TankData.ExperienceWorth = ExperienceWorth;
		TankData.ExperienceMultiplier = TrainExperienceMultiplier;
		M_TPlayerTankDataHashMap.Add(TankSubtype, TankData);
	};

	AddTrainData(
		ETankSubtype::Tank_LightTrain,
		LightTrainHealth,
		7,
		6,
		18,
		8,
		700,
		300,
		GetHeavyTankExpLevels(),
		RTSFunctionLibrary::RoundToNearestMultipleOf(BaseHeavyTankExp * 1.5f, RoundExperienceTo)
	);
	AddTrainData(
		ETankSubtype::Tank_FuelTrain,
		MediumTrainHealth,
		6,
		5,
		16,
		7,
		1000,
		500,
		GetSuperHeavyTankExpLevels(),
		RTSFunctionLibrary::RoundToNearestMultipleOf(BaseSuperHeavyTankExp * 1.5f, RoundExperienceTo)
	);
	AddTrainData(
		ETankSubtype::Tank_MediumTrain,
		MediumTrainHealth,
		6,
		6,
		15,
		7,
		1100,
		600,
		GetSuperHeavyTankExpLevels(),
		RTSFunctionLibrary::RoundToNearestMultipleOf(BaseSuperHeavyTankExp * 1.67f, RoundExperienceTo)
	);
	AddTrainData(
		ETankSubtype::Tank_HeavyTrain,
		HeavyTrainHealth,
		5,
		4,
		12,
		6,
		1400,
		800,
		GetSuperHeavyTankExpLevels(),
		RTSFunctionLibrary::RoundToNearestMultipleOf(BaseSuperHeavyTankExp * 2.0f, RoundExperienceTo)
	);
}

void ACPPGameState::InitAllGameAircraftData()
{
	using namespace DeveloperSettings::GameBalance::UnitCosts::Aircraft;
	using DeveloperSettings::GameBalance::VisionRadii::UnitVision::AircraftVisionRadius;
	using DeveloperSettings::GameBalance::UnitHealth::AttackAircraftHealth;
	using DeveloperSettings::GameBalance::UnitHealth::FighterHealth;
	using DeveloperSettings::GameBalance::UnitHealth::HeavyBomberHealth;
	using DeveloperSettings::GameBalance::UnitHealth::ToughAttackAircraftHealthMlt;
	using DeveloperSettings::GameBalance::Experience::BaseAircraftExp;


	// Start with ability no owner; when the owner is set the return to base ability will automatically be swapped with it.
	TArray<FUnitAbilityEntry> BasicAircraftAbilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdAircraftOwnerNotExpanded,
		EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility,
	});

	const auto AddAircraftData = [&](
		const EAircraftSubtype AircraftSubtype,
		const int32 RadixiteCost,
		const int32 VehiclePartsCost,
		const float MaxHealth)
	{
		FAircraftData AircraftData;
		AircraftData.Abilities = BasicAircraftAbilities;
		AircraftData.Cost = FUnitCost({
			{ERTSResourceType::Resource_Radixite, RadixiteCost},
			{ERTSResourceType::Resource_VehicleParts, VehiclePartsCost}
		});
		AircraftData.MaxHealth = MaxHealth;
		AircraftData.ResistancesAndDamageMlt =
			FUnitResistanceDataHelpers::GetILightArmorResistances(AircraftData.MaxHealth);
		AircraftData.ExperienceLevels = GetFighterExpLevels();
		AircraftData.ExperienceWorth = BaseAircraftExp;
		AircraftData.ExperienceMultiplier = 1.0;
		AircraftData.VisionRadius = AircraftVisionRadius;
		M_TPlayerAircraftDataHashMap.Add(AircraftSubtype, AircraftData);
	};

	const float FighterAttackAircraftHealth = (FighterHealth + AttackAircraftHealth) / 2.0f;

	AddAircraftData(EAircraftSubtype::Aircraft_Bf109, Bf109_Radixite, Bf109_VehicleParts, FighterHealth);
	AddAircraftData(EAircraftSubtype::Aircraft_Ju87, Ju87_Radixite, Ju87_VehicleParts, AttackAircraftHealth);
	AddAircraftData(EAircraftSubtype::Aircraft_Me410, Me410_Radixite, Me410_VehicleParts,
	                AttackAircraftHealth * ToughAttackAircraftHealthMlt);
	AddAircraftData(EAircraftSubtype::Aircraft_Ju390B, Ju390B_Radixite, Ju390B_VehicleParts, HeavyBomberHealth);
	AddAircraftData(EAircraftSubtype::Aircraft_PE8, PE8_Radixite, PE8_VehicleParts, HeavyBomberHealth);
	AddAircraftData(EAircraftSubtype::Aircraft_PE8_4x1000, PE8_Radixite, PE8_VehicleParts, HeavyBomberHealth);
	AddAircraftData(EAircraftSubtype::Aircraft_PE8_1x3000, PE8_Radixite, PE8_VehicleParts, HeavyBomberHealth);
	AddAircraftData(EAircraftSubtype::Aircraft_PE2, PE2_Radixite, PE2_VehicleParts, AttackAircraftHealth);
	AddAircraftData(
		EAircraftSubtype::Aircraft_Horten229,
		Horten229_Radixite,
		Horten229_VehicleParts,
		FighterAttackAircraftHealth * ToughAttackAircraftHealthMlt);
	AddAircraftData(
		EAircraftSubtype::Aircraft_Sturmovic,
		Sturmovic_Radixite,
		Sturmovic_VehicleParts,
		FighterAttackAircraftHealth);
	// Yak-3 "Yastreb" light fighter (Rus_Yak3_Aircraft).
	AddAircraftData(EAircraftSubtype::Aircraft_Yak, Yak_Radixite, Yak_VehicleParts, FighterHealth);
	// Soviet airstrike aircraft, 2026-12-12: MiG-21 "Molniya" interceptor, Su-2 "Ivanov" light bomber and its
	// cannon-pod attack variant (Blueprints under Blueprints/Aircraft/RusAircraft/Molniya and /Ivanov).
	AddAircraftData(EAircraftSubtype::Aircraft_MiG21, MiG21_Radixite, MiG21_VehicleParts, FighterAttackAircraftHealth);
	AddAircraftData(EAircraftSubtype::Aircraft_Su2, Su2_Radixite, Su2_VehicleParts, AttackAircraftHealth);
	AddAircraftData(EAircraftSubtype::Aircraft_Su2Attack, Su2Attack_Radixite, Su2Attack_VehicleParts,
	                AttackAircraftHealth);

	// Ensure the enemy has the same aircraft data.
	M_TEnemyAircraftDataHashMap = M_TPlayerAircraftDataHashMap;
}

TArray<FExperienceLevel> ACPPGameState::GetLightTankExpLevels() const
{
	using DeveloperSettings::GameBalance::Experience::GlobalExpNeededMlt;
	TArray<FExperienceLevel> Levels;
	float CulumativeExp = 0;
	// Level 1
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(175 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 2
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(300 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 3
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(450 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 4
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(600 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 5
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(900 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));

	return Levels;
}

TArray<FExperienceLevel> ACPPGameState::GetLightTankDestroyerExpLevels() const
{
	using DeveloperSettings::GameBalance::Experience::GlobalExpNeededMlt;
	TArray<FExperienceLevel> Levels;
	float CulumativeExp = 0;
	// Level 1
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(200 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 2
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(350 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 3
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(475 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 4
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(650 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 5
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(1000 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));

	return Levels;
}

TArray<FExperienceLevel> ACPPGameState::GetLightArtillerySpecialVehicleExpLevels() const
{
	using DeveloperSettings::GameBalance::Experience::GlobalExpNeededMlt;
	TArray<FExperienceLevel> Levels;
	float CulumativeExp = 0;
	// Level 1
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(260 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 2
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(460 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 3
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(650 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 4
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(900 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 5
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(1400 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));

	return Levels;
}

TArray<FExperienceLevel> ACPPGameState::GetArmoredCarExpLevels() const
{
	using DeveloperSettings::GameBalance::Experience::GlobalExpNeededMlt;
	TArray<FExperienceLevel> Levels;
	float CulumativeExp = 0;
	// Level 1
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(100 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 2
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(250 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 3
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(375 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 4
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(500 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 5
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(750 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));

	return Levels;
}

TArray<FExperienceLevel> ACPPGameState::GetLightMediumTankExpLevels() const
{
	using DeveloperSettings::GameBalance::Experience::GlobalExpNeededMlt;
	TArray<FExperienceLevel> Levels;
	float CulumativeExp = 0;
	// Level 1
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(250 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 2
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(550 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 3
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(750 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 4
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(900 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 5
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(1400 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));

	return Levels;
}

TArray<FExperienceLevel> ACPPGameState::GetMediumTankExpLevels() const
{
	using DeveloperSettings::GameBalance::Experience::GlobalExpNeededMlt;
	TArray<FExperienceLevel> Levels;
	float CulumativeExp = 0;
	// Level 1
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(400 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 2
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(700 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 3
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(850 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 4
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(1300 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 5
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(2000 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));

	return Levels;
}

TArray<FExperienceLevel> ACPPGameState::GetMediumArtillerySpecialVehicleExpLevels() const
{
	using DeveloperSettings::GameBalance::Experience::GlobalExpNeededMlt;
	TArray<FExperienceLevel> Levels;
	float CulumativeExp = 0;
	// Level 1
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(600 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 2
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(980 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 3
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(1225 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 4
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(1800 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 5
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(2900 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));

	return Levels;
}

TArray<FExperienceLevel> ACPPGameState::GetCommandTankExpLevels() const
{
	using DeveloperSettings::GameBalance::Experience::GlobalExpNeededMlt;
	TArray<FExperienceLevel> Levels;
	float CulumativeExp = 0;
	// Level 1
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(280 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 2
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(600 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 3
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(850 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 4
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(1100 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 5
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(1600 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 6
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(2100 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));

	return Levels;
}

TArray<FExperienceLevel> ACPPGameState::GetMediumTankDestroyerExpLevels() const
{
	using DeveloperSettings::GameBalance::Experience::GlobalExpNeededMlt;
	TArray<FExperienceLevel> Levels;
	float CulumativeExp = 0;
	// Level 1
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(450 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 2
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(800 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 3
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(950 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 4
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(1400 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 5
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(2200 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));


	return Levels;
}

TArray<FExperienceLevel> ACPPGameState::GetHeavyTankExpLevels() const
{
	using DeveloperSettings::GameBalance::Experience::GlobalExpNeededMlt;
	TArray<FExperienceLevel> Levels;
	float CulumativeExp = 0;
	// Level 1
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(800 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 2
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(1450 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 3
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(1700 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 4
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(2500 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 5
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(4000 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));


	return Levels;
}

TArray<FExperienceLevel> ACPPGameState::GetT2HeavyTankExpLevels() const
{
	
	using DeveloperSettings::GameBalance::Experience::GlobalExpNeededMlt;
	TArray<FExperienceLevel> Levels;
	float CulumativeExp = 0;
	// Level 1
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(600 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 2
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(1100 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 3
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(1300 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 4
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(2000 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 5
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(3000 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	return Levels;

}

TArray<FExperienceLevel> ACPPGameState::GetHeavyTankDestroyerExpLevels() const
{
	using DeveloperSettings::GameBalance::Experience::GlobalExpNeededMlt;
	TArray<FExperienceLevel> Levels;
	float CulumativeExp = 0;
	// Level 1
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(900 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 2
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(1500 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 3
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(1800 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 4
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(2700 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 5
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(4250 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));


	return Levels;
}

TArray<FExperienceLevel> ACPPGameState::GetHeavyArtillerySpecialVehicleExpLevels() const
{
	using DeveloperSettings::GameBalance::Experience::GlobalExpNeededMlt;
	TArray<FExperienceLevel> Levels;
	float CulumativeExp = 0;
	// Level 1
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(1170 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 2
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(1900 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 3
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(2350 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 4
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(3500 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 5
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(5500 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));

	return Levels;
}

TArray<FExperienceLevel> ACPPGameState::GetSuperHeavyTankExpLevels() const
{
	using DeveloperSettings::GameBalance::Experience::GlobalExpNeededMlt;
	TArray<FExperienceLevel> Levels;
	float CulumativeExp = 0;
	// Level 1
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(1200 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 2
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(1900 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 3
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(2400 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 4
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(3500 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 5
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(5700 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));

	return Levels;
}

TArray<FExperienceLevel> ACPPGameState::GetSuperHeavyTankDestroyerExpLevels() const
{
	using DeveloperSettings::GameBalance::Experience::GlobalExpNeededMlt;
	TArray<FExperienceLevel> Levels;
	float CulumativeExp = 0;
	// Level 1
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(1500 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 2
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(2300 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 3
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(2800 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 4
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(3900 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 5
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(6000 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));

	return Levels;
}

TArray<FExperienceLevel> ACPPGameState::GetSuperHeavyArtillerySpecialVehicleExpLevels() const
{
	using DeveloperSettings::GameBalance::Experience::GlobalExpNeededMlt;
	TArray<FExperienceLevel> Levels;
	float CulumativeExp = 0;
	// Level 1
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(1950 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 2
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(2990 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 3
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(3580 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 4
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(5070 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 5
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(7800 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));

	return Levels;
}

TArray<FExperienceLevel> ACPPGameState::GetNomadicTruckExpLevels() const
{
	TArray<FExperienceLevel> Levels;
	float CulumativeExp = 0;
	// Level 1
	CulumativeExp += 100;
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 2
	CulumativeExp += 250;
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 3
	CulumativeExp += 450;
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 4
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 5
	CulumativeExp += 600;
	Levels.Add(FExperienceLevel(CulumativeExp));

	return Levels;
}

TArray<FExperienceLevel> ACPPGameState::GetTier1InfantryExpLevels() const
{
	TArray<FExperienceLevel> Levels;
	float CulumativeExp = 0;
	// Level 1
	CulumativeExp += 70;
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 2
	CulumativeExp += 150;
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 3
	CulumativeExp += 275;
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 4 (had no increment, so levels 3 and 4 were reached at once and rank 3 was skipped).
	CulumativeExp += 350;
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 5
	CulumativeExp += 425;
	Levels.Add(FExperienceLevel(CulumativeExp));
	return Levels;
}

TArray<FExperienceLevel> ACPPGameState::GetTier2InfantryExpLevels() const
{
	using DeveloperSettings::GameBalance::Experience::GlobalExpNeededMlt;
	TArray<FExperienceLevel> Levels;
	float CulumativeExp = 0;
	// Level 1
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(100 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 2
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(250 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 3
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(375 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 4
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(500 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 5
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(750 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));

	return Levels;
}

TArray<FExperienceLevel> ACPPGameState::GetEliteInfantryExpLevels() const
{
	using DeveloperSettings::GameBalance::Experience::GlobalExpNeededMlt;
	TArray<FExperienceLevel> Levels;
	float CulumativeExp = 0;
	// Level 1
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(450 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 2
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(800 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 3
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(950 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 4
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(1400 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 5
	CulumativeExp += RTSFunctionLibrary::RoundToNearestMultipleOf(2200 * GlobalExpNeededMlt, 5);
	Levels.Add(FExperienceLevel(CulumativeExp));

	return Levels;
}

TArray<FExperienceLevel> ACPPGameState::GetFighterExpLevels() const
{
	TArray<FExperienceLevel> Levels;
	float CulumativeExp = 0;
	// Level 1
	CulumativeExp += 400;
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 2
	CulumativeExp += 700;
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 3
	CulumativeExp += 1200;
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 4
	CulumativeExp += 1400;
	Levels.Add(FExperienceLevel(CulumativeExp));
	// Level 5
	CulumativeExp += 2100;
	Levels.Add(FExperienceLevel(CulumativeExp));

	return Levels;
}

void ACPPGameState::InitAllGameBxpData()
{
	using namespace DeveloperSettings::GameBalance::TrainingTime;
	using namespace DeveloperSettings::GameBalance::UnitCosts;
	using namespace DeveloperSettings::GameBalance::UnitCosts::Bxps;
	using namespace DeveloperSettings::GameBalance::VisionRadii::BxpVision;
	using namespace DeveloperSettings::GameBalance::UnitHealth;
	namespace SovietBuildingShotHealth = DeveloperSettings::GameBalance::SovietBuildingShotHealth;


	TArray<FUnitAbilityEntry> ArmedBxpAbilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdNoAbility, EAbilityID::IdStop, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility,
	});
	TArray<FUnitAbilityEntry> NotArmedBxpAbilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdStop, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility,
	});

	FBxpData BxpData;

	BxpHelpers::GerBxpData::InitGerHQBxpData(M_TPlayerBxpDataHashMap);
	BxpHelpers::GerBxpData::InitGerLFactoryBxpData(M_TPlayerBxpDataHashMap);
	BxpHelpers::GerBxpData::InitRefineryBxpData(M_TPlayerBxpDataHashMap);
	BxpHelpers::GerBxpData::InitGerMetalVaultBxpData(M_TPlayerBxpDataHashMap);
	BxpHelpers::GerBxpData::InitGerMechDepotBxpData(M_TPlayerBxpDataHashMap);
	BxpHelpers::GerBxpData::InitGerMedFactoryBxpData(M_TPlayerBxpDataHashMap);
	BxpHelpers::GerBxpData::InitGerExperimentalBxpData(M_TPlayerBxpDataHashMap);
	BxpHelpers::GerBxpData::InitGerGammaBxpData(M_TPlayerBxpDataHashMap);
	BxpHelpers::GerBxpData::InitGerCaptureBunkersBxpData(M_TPlayerBxpDataHashMap);
	BxpHelpers::GerBxpData::InitGerBarracksBxpData(M_TPlayerBxpDataHashMap);
	BxpHelpers::GerBxpData::InitGerCommCenterBxpData(M_TPlayerBxpDataHashMap);
	BxpHelpers::RusBxpData::InitRusIndustrialBxpData(M_TPlayerBxpDataHashMap);

	BxpData.ConstructionTime = T1BxpBuildTime;
	BxpData.Health = T1BxpHealth;
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(BxpData.Health);
	BxpData.VisionRadius = T1BxpVisionRadius;
	BxpData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Ger37mmFlak_Radixite},
		{ERTSResourceType::Resource_Metal, Ger37mmFlak_Metal}
	});
	BxpData.Abilities = ArmedBxpAbilities;
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_37mmFlak, BxpData);
	FBxpData RepairPost = BxpData;
	RepairPost.Abilities = NotArmedBxpAbilities;
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_GerRepairPost, RepairPost);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusRepairPost, RepairPost);

	BxpData.ConstructionTime = T1BxpBuildTime * 2;
	BxpData.Health = RTSFunctionLibrary::RoundToNearestMultipleOf(T1BxpHealth * 1.5, 10);
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(BxpData.Health);
	BxpData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Ger88mmFlak_Radixite},
		{ERTSResourceType::Resource_Metal, Ger88mmFlak_Metal}
	});
	BxpData.Abilities = ArmedBxpAbilities;
	BxpData.VisionRadius = T2BxpVisionRadius;
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BXT_88mmFlak, BxpData);

	BxpData.ConstructionTime = T1BxpBuildTime;
	BxpData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, SolarSmall_Radixite},
		{ERTSResourceType::Resource_Metal, SolarSmall_Metal}
	});
	BxpData.Abilities = NotArmedBxpAbilities;
	BxpData.VisionRadius = T1BxpVisionRadius;
	BxpData.Health = T1BxpHealth;
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(BxpData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BXT_SolarSmall, BxpData);

	BxpData.ConstructionTime = T1BxpBuildTime * 2;
	BxpData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, SolarLarge_Radixite},
		{ERTSResourceType::Resource_Metal, SolarLarge_Metal}
	});
	BxpData.Abilities = NotArmedBxpAbilities;
	BxpData.Health = RTSFunctionLibrary::RoundToNearestMultipleOf(T1BxpHealth * 1.25, 10);
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(BxpData.Health);
	BxpData.VisionRadius = T1BxpVisionRadius;
	BxpData.EnergySupply = 10;
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BXT_SolarLarge, BxpData);
	// Reset so the expansions configured after the solar trailer do not inherit its supply.
	BxpData.EnergySupply = 0;

	BxpData.ConstructionTime = BxpT2BuildTime;
	BxpData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, GerPak38_Radixite},
		{ERTSResourceType::Resource_Metal, GerPak38_Metal}
	});
	BxpData.Abilities = ArmedBxpAbilities;
	BxpData.VisionRadius = T2BxpVisionRadius;
	BxpData.Health = RTSFunctionLibrary::RoundToNearestMultipleOf(T1BxpHealth * 1.75, 10);
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(BxpData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_Pak38, BxpData);

	// FLAK BUNKER
	BxpData.ConstructionTime = BxpT2BuildTime;
	BxpData.Cost = FUnitCost({
		{
			ERTSResourceType::Resource_Radixite,
			GerFlakBunker_Radixite
		},
		{ERTSResourceType::Resource_Metal, GerFlakBunker_Metal}
	});
	BxpData.Abilities = ArmedBxpAbilities;
	BxpData.VisionRadius = T2BxpVisionRadius;
	BxpData.Health = RTSFunctionLibrary::RoundToNearestMultipleOf(BxpHeavyBunkerHealth * 2.5, 10);
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(BxpData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BXT_GerFLakBunker, BxpData);

	BxpData.ConstructionTime = BxpT2BuildTime;
	BxpData.VisionRadius = T2BxpVisionRadius;
	BxpData.Health = RTSFunctionLibrary::RoundToNearestMultipleOf(T1BxpHealth * 1.75, 10);
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(BxpData.Health);
	BxpData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, GerLeFH150mm_Radixite},
		{ERTSResourceType::Resource_Metal, GerLeFH150mm_Metal}
	});
	BxpData.Abilities = ArmedBxpAbilities;
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_LeFH_150mm, BxpData);

	// todo later fix the prices of these russian buildings when we have their counter parts for the player.
	// -----------------------------------------------------------------------
	// ----------------------------- RUS FACTORY ----------------------------
	// -----------------------------------------------------------------------
	constexpr int32 GerMarderStugFactoryHealth = 7000;

	BxpData.ConstructionTime = T1BxpBuildTime;
	BxpData.VisionRadius = 3 * T1BxpVisionRadius;
	BxpData.Cost = FUnitCost({
		{
			ERTSResourceType::Resource_Radixite,
			RusFactory_Radixite
		},
		{
			ERTSResourceType::Resource_Metal,
			RusFactory_Metal
		},
	});
	BxpData.Abilities = ArmedBxpAbilities;
	BxpData.Health = SovietBuildingShotHealth::ReinforcedHealthForShots(SovietBuildingShotHealth::FactoryShots);
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(BxpData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusFactory, BxpData);

	// -----------------------------------------------------------------------
	// ---------------------- GER MARDER STUG FACTORY -----------------------
	// -----------------------------------------------------------------------
	BxpData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, GerMarderStugFactory_Radixite},
		{ERTSResourceType::Resource_Metal, GerMarderStugFactory_Metal}
	});
	BxpData.Abilities = NotArmedBxpAbilities;
	BxpData.Health = GerMarderStugFactoryHealth;
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(BxpData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_GerMarderStugFactory, BxpData);

	// -----------------------------------------------------------------------
	// ------------------------- RUS PLATFORM FACTORY -----------------------
	// -----------------------------------------------------------------------
	BxpData.ConstructionTime = T1BxpBuildTime;
	BxpData.VisionRadius = 3 * T1BxpVisionRadius;
	BxpData.Cost = FUnitCost({
		{
			ERTSResourceType::Resource_Radixite,
			RusPlatformFactory_Radixite
		},
		{
			ERTSResourceType::Resource_Metal,
			RusPlatformFactory_Metal
		},
	});
	BxpData.Abilities = ArmedBxpAbilities;
	BxpData.Health = SovietBuildingShotHealth::ReinforcedHealthForShots(SovietBuildingShotHealth::PlatformFactoryShots);
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(BxpData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusPlatformFactory, BxpData);

	// -----------------------------------------------------------------------
	// ------------------------- RUS ASSEMBLY YARD --------------------------
	// -----------------------------------------------------------------------
	// The same role as the platform factory (large vehicles, armed with a 53-K in its casemate), so the same data.
	FBxpData AssemblyYardData = BxpData;
	AssemblyYardData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, RusAssemblyYard_Radixite},
		{ERTSResourceType::Resource_Metal, RusAssemblyYard_Metal},
	});
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusAssemblyYard, AssemblyYardData);

	// -----------------------------------------------------------------------
	// ------------------------- RUS RESEARCH CENTER ------------------------
	// -----------------------------------------------------------------------
	BxpData.ConstructionTime = T1BxpBuildTime;
	BxpData.VisionRadius = 2 * T1BxpVisionRadius;
	BxpData.Cost = FUnitCost({
		{
			ERTSResourceType::Resource_Radixite,
			RusResearchCenter_Radixite
		},
		{
			ERTSResourceType::Resource_Metal,
			RusResearchCenter_Metal
		},
	});
	BxpData.Abilities = ArmedBxpAbilities;
	BxpData.Health = SovietBuildingShotHealth::ReinforcedHealthForShots(SovietBuildingShotHealth::ResearchCenterShots);
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(BxpData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusResearchCenter, BxpData);

	// -----------------------------------------------------------------------
	// ----------------------- RUS INDUSTRIAL REFINERY -----------------------
	// -----------------------------------------------------------------------
	BxpData.ConstructionTime = T1BxpBuildTime;
	BxpData.VisionRadius = 2 * T1BxpVisionRadius;
	BxpData.Cost = FUnitCost({
		{
			ERTSResourceType::Resource_Radixite,
			RusResearchCenter_Radixite
		},
		{
			ERTSResourceType::Resource_Metal,
			RusResearchCenter_Metal
		},
	});
	BxpData.Abilities = ArmedBxpAbilities;
	BxpData.Health = SovietBuildingShotHealth::ReinforcedHealthForShots(SovietBuildingShotHealth::IndustrialRefineryShots);
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(BxpData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusIndustrialRefinery, BxpData);

	// -----------------------------------------------------------------------
	// ------------------------- RUS COOLING TOWERS -------------------------
	// -----------------------------------------------------------------------
	BxpData.ConstructionTime = T1BxpBuildTime;
	BxpData.VisionRadius = 2 * T1BxpVisionRadius;
	BxpData.Cost = FUnitCost({
		{
			ERTSResourceType::Resource_Radixite,
			RusCoolingTowers_Radixite
		},
		{
			ERTSResourceType::Resource_Metal,
			RusCoolingTowers_Metal
		},
	});
	BxpData.Abilities = ArmedBxpAbilities;
	BxpData.Health = SovietBuildingShotHealth::BasicHealthForShots(SovietBuildingShotHealth::CoolingTowersShots);
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(BxpData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusCoolingTowers, BxpData);

	// -----------------------------------------------------------------------
	// ----------------------------- RUS BARRACKS ---------------------------
	// -----------------------------------------------------------------------
	BxpData.ConstructionTime = T1BxpBuildTime;
	BxpData.VisionRadius = T1BxpVisionRadius;
	BxpData.Cost = FUnitCost({
		{
			ERTSResourceType::Resource_Radixite,
			RusBarracks_Radixite
		},
		{
			ERTSResourceType::Resource_Metal,
			RusBarracks_Metal
		},
	});
	BxpData.Abilities = ArmedBxpAbilities;
	BxpData.Health = SovietBuildingShotHealth::BasicHealthForShots(SovietBuildingShotHealth::BarracksShots);
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(BxpData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusBarracks, BxpData);

	// -----------------------------------------------------------------------
	// --------------------------- RUS BUNKER MG ----------------------------
	// -----------------------------------------------------------------------
	BxpData.ConstructionTime = T1BxpBuildTime;
	BxpData.VisionRadius = T1BxpVisionRadius;
	BxpData.Cost = FUnitCost({
		{
			ERTSResourceType::Resource_Radixite,
			RusBunkerMG_Radixite
		},
		{
			ERTSResourceType::Resource_Metal,
			RusBunkerMG_Metal
		},
	});
	BxpData.Abilities = ArmedBxpAbilities;
	BxpData.Health = RTSFunctionLibrary::RoundToNearestMultipleOf(T1BxpHealth * 1.2, 10);
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(BxpData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusBunkerMG, BxpData);

	// -----------------------------------------------------------------------
	// --------------------------- RUS GUARD TOWER --------------------------
	// -----------------------------------------------------------------------
	BxpData.ConstructionTime = T1BxpBuildTime;
	BxpData.VisionRadius = T1BxpVisionRadius;
	BxpData.Cost = FUnitCost({
		{
			ERTSResourceType::Resource_Radixite,
			RusGuardTower_Radixite
		},
		{
			ERTSResourceType::Resource_Metal,
			RusGuardTower_Metal
		},
	});
	BxpData.Abilities = ArmedBxpAbilities;
	BxpData.Health = RTSFunctionLibrary::RoundToNearestMultipleOf(T1BxpHealth * 1.45, 10);
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(BxpData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusGuardTower, BxpData);


	// -----------------------------------------------------------------------
	// ----------------------------- RUS BOFORS POSITION ---------------------
	// -----------------------------------------------------------------------
	BxpData.ConstructionTime = BxpT2BuildTime;
	BxpData.VisionRadius = T2BxpVisionRadius;
	BxpData.Cost = FUnitCost({
		{
			ERTSResourceType::Resource_Radixite,
			RusBoforsPosition_Radixite
		},
		{
			ERTSResourceType::Resource_Metal,
			RusBoforsPosition_Metal
		},
	});
	BxpData.Abilities = ArmedBxpAbilities;
	BxpData.Health = RTSFunctionLibrary::RoundToNearestMultipleOf(T2BxpHealth * 1.33, 10);
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(BxpData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusBoforsPosition, BxpData);

	// -----------------------------------------------------------------------
	// --------------------------- RUS WALL AND GATE -------------------------
	// -----------------------------------------------------------------------
	BxpData.ConstructionTime = BxpT2BuildTime;
	BxpData.VisionRadius = T2BxpVisionRadius;
	BxpData.Cost = FUnitCost({
		{
			ERTSResourceType::Resource_Radixite,
			RusWall_Radixite
		},
		{
			ERTSResourceType::Resource_Metal,
			RusWall_Metal
		},
	});
	BxpData.Abilities = NotArmedBxpAbilities;
	BxpData.Health = RTSFunctionLibrary::RoundToNearestMultipleOf(BxpWallHealth, 10);
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(BxpData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusWall, BxpData);
	BxpData.Health = RTSFunctionLibrary::RoundToNearestMultipleOf(BxpGateHealth, 10);
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(BxpData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusGate, BxpData);

	// -----------------------------------------------------------------------
	// --------------------------- RUS AMMO STORAGE -------------------------
	// -----------------------------------------------------------------------


	BxpData.ConstructionTime = T1BxpBuildTime;
	BxpData.VisionRadius = T1BxpVisionRadius;
	BxpData.Cost = FUnitCost({
		{
			ERTSResourceType::Resource_Radixite,
			RusAmmoStorage_Radixite
		},
		{
			ERTSResourceType::Resource_Metal,
			RusAmmoStorage_Metal
		},
	});
	BxpData.Abilities = ArmedBxpAbilities;
	BxpData.Health = SovietBuildingShotHealth::BasicHealthForShots(SovietBuildingShotHealth::AmmoStorageShots);
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(BxpData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusAmmoStorage, BxpData);

	// -----------------------------------------------------------------------
	// ------------------------- RUS FUEL STORAGE 1 -------------------------
	// -----------------------------------------------------------------------
	BxpData.ConstructionTime = T1BxpBuildTime;
	BxpData.VisionRadius = T1BxpVisionRadius;
	BxpData.Cost = FUnitCost({
		{
			ERTSResourceType::Resource_Radixite,
			RusFuelStorage1_Radixite
		},
		{
			ERTSResourceType::Resource_Metal,
			RusFuelStorage1_Metal
		},
	});
	BxpData.Abilities = ArmedBxpAbilities;
	BxpData.Health = SovietBuildingShotHealth::BasicHealthForShots(SovietBuildingShotHealth::FuelStorageSmallShots);
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(BxpData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusFuelStorage1, BxpData);


	// -----------------------------------------------------------------------
	// ------------- RUS FUEL STORAGE 2, Supplies Storage -----------------
	// -----------------------------------------------------------------------
	BxpData.ConstructionTime = T1BxpBuildTime;
	BxpData.VisionRadius = T1BxpVisionRadius;
	BxpData.Cost = FUnitCost({
		{
			ERTSResourceType::Resource_Radixite,
			RusFuelStorage2_Radixite
		},
		{
			ERTSResourceType::Resource_Metal,
			RusFuelStorage2_Metal
		},
	});
	BxpData.Abilities = ArmedBxpAbilities;
	BxpData.Health = SovietBuildingShotHealth::BasicHealthForShots(SovietBuildingShotHealth::FuelStorageLargeShots);
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(BxpData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusFuelStorage2, BxpData);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_Rus_SuppliesStorage, BxpData);


	BxpData.ConstructionTime = BxpT2BuildTime;
	BxpData.VisionRadius = T2BxpVisionRadius;
	BxpData.Cost = FUnitCost({
		{
			ERTSResourceType::Resource_Radixite,
			RusBunker05_Radixite
		},
		{
			ERTSResourceType::Resource_Metal,
			RusBunker05_Metal
		},
	});
	BxpData.Abilities = ArmedBxpAbilities;
	BxpData.Health = RTSFunctionLibrary::RoundToNearestMultipleOf(BxpHeavyBunkerHealth + 250, 10);
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(BxpData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_Bunker05, BxpData);

	// -----------------------------------------------------------------------
	// ------------------------- RUS BUNKER 05 Turrets ----------------------
	// -----------------------------------------------------------------------
	BxpData.Cost = FUnitCost({
		{
			ERTSResourceType::Resource_Radixite,
			RusBunker05WithTurrets_Radixite
		},
		{
			ERTSResourceType::Resource_Metal,
			RusBunker05WithTurrets_Metal
		},
	});
	BxpData.Health = RTSFunctionLibrary::RoundToNearestMultipleOf(BxpHeavyBunkerHealth, 10);
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(BxpData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_Bunker05_WithTurrets, BxpData);

	// -----------------------------------------------------------------------
	// ------------------------- RUS MEGA BUNKER -----------------------------
	// -----------------------------------------------------------------------

	BxpData.ConstructionTime = BxpT2BuildTime;
	BxpData.VisionRadius = MegaBunkerVisionRadius;
	BxpData.Cost = FUnitCost({
		{
			ERTSResourceType::Resource_Radixite,
			RusBunker02_204MM_Radixite
		},
		{
			ERTSResourceType::Resource_Metal,
			RusBunker02_204MM_Metal
		},
	});
	BxpData.EnergySupply = 0;
	BxpData.Abilities = ArmedBxpAbilities;
	BxpData.Health = BxpMegaBunkerHealth;
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(BxpData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusMegaBunker, BxpData);

	// -----------------------------------------------------------------------
	// ------------------------- RUS B-4 HOWITZER PIT ------------------------
	// -----------------------------------------------------------------------
	FBxpData B4PitData = BxpData;
	B4PitData.ConstructionTime = BxpT2BuildTime;
	B4PitData.VisionRadius = MegaBunkerVisionRadius;
	B4PitData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, RusB4HowitzerPit_Radixite},
		{ERTSResourceType::Resource_Metal, RusB4HowitzerPit_Metal},
	});
	B4PitData.EnergySupply = 0;
	B4PitData.Abilities = ArmedBxpAbilities;
	B4PitData.Health = RTSFunctionLibrary::RoundToNearestMultipleOf(BxpHeavyBunkerHealth * 1.5f, 10);
	B4PitData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(B4PitData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusB4HowitzerPit, B4PitData);
	// The player's captured pit is the same emplacement, built from the German HQ.
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_GerCapturedB4Pit, B4PitData);

	// The ML-20 pit: the B-4 emplacement with the lighter gun-howitzer on its turntable.
	FBxpData ML20PitData = B4PitData;
	ML20PitData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, RusML20Pit_Radixite},
		{ERTSResourceType::Resource_Metal, RusML20Pit_Metal},
	});
	ML20PitData.Health = RTSFunctionLibrary::RoundToNearestMultipleOf(BxpHeavyBunkerHealth * 1.3f, 10);
	ML20PitData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(ML20PitData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusML20Pit, ML20PitData);

	// The heavy guns of the Shield rail base: walls like the pits, but each needs its ammunition car.
	FBxpData RailTurretData = B4PitData;
	RailTurretData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, RusRailTurret180_Radixite},
		{ERTSResourceType::Resource_Metal, RusRailTurret180_Metal},
	});
	RailTurretData.Health = RTSFunctionLibrary::RoundToNearestMultipleOf(BxpHeavyBunkerHealth * 1.5f, 10);
	RailTurretData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(RailTurretData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusRailTurret180, RailTurretData);
	FBxpData RailMoundData = B4PitData;
	RailMoundData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, RusRailB4Mound_Radixite},
		{ERTSResourceType::Resource_Metal, RusRailB4Mound_Metal},
	});
	RailMoundData.Health = RTSFunctionLibrary::RoundToNearestMultipleOf(BxpHeavyBunkerHealth * 1.2f, 10);
	RailMoundData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(RailMoundData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusRailB4Mound, RailMoundData);
	FBxpData RailKatyushaData = B4PitData;
	RailKatyushaData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, RusRailKatyusha_Radixite},
		{ERTSResourceType::Resource_Metal, RusRailKatyusha_Metal},
	});
	RailKatyushaData.Health = RTSFunctionLibrary::RoundToNearestMultipleOf(BxpHeavyBunkerHealth * 1.1f, 10);
	RailKatyushaData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(RailKatyushaData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusRailKatyusha, RailKatyushaData);
	FBxpData RailThrowerData = B4PitData;
	RailThrowerData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, RusRailBarrelThrower_Radixite},
		{ERTSResourceType::Resource_Metal, RusRailBarrelThrower_Metal},
	});
	RailThrowerData.Health = RTSFunctionLibrary::RoundToNearestMultipleOf(BxpHeavyBunkerHealth * 0.8f, 10);
	RailThrowerData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(RailThrowerData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusRailBarrelThrower, RailThrowerData);
	// Where carts and harvesters leave radixite: as strong as the refinery. Its price comes from the rail settings.
	FBxpData RailCraneYardData = B4PitData;
	RailCraneYardData.Cost = FUnitCost();
	RailCraneYardData.VisionRadius = T1BxpVisionRadius;
	RailCraneYardData.Health = SovietBuildingShotHealth::ReinforcedHealthForShots(
		SovietBuildingShotHealth::IndustrialRefineryShots);
	RailCraneYardData.ResistancesAndDamageMlt =
		FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(RailCraneYardData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusRailCraneYard, RailCraneYardData);
	// The hardest of the shell works; its hatches decide how much gets through, see UShieldRailMagazineSettings.
	FBxpData RailMagazineData = RailCraneYardData;
	RailMagazineData.Health = RTSFunctionLibrary::RoundToNearestMultipleOf(BxpHeavyBunkerHealth, 10);
	RailMagazineData.ResistancesAndDamageMlt =
		FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(RailMagazineData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusRailMagazine, RailMagazineData);
	// Unreviewed: as strong as the crane yard. Its price comes from the rail settings.
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusRailRoundhouse, RailCraneYardData);
	// Unreviewed: a factory like the crane yard, and a small fortress like the magazine.
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusRailGunWorks, RailCraneYardData);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusRailGuardsHouse, RailMagazineData);
	// Unreviewed: a good deal lighter than a building of its own. Their prices come from the rail settings.
	FBxpData RailBayData = RailCraneYardData;
	RailBayData.Health = RTSFunctionLibrary::RoundToNearestMultipleOf(BxpHeavyBunkerHealth * 0.6f, 10);
	RailBayData.ResistancesAndDamageMlt =
		FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(RailBayData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusRailRepairBay, RailBayData);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusRailMedBay, RailBayData);

	// -----------------------------------------------------------------------
	// ------------------------- RUS DSHK PIT --------------------------------
	// -----------------------------------------------------------------------
	// A heavy machine gun behind sandbags: light emplacement, tough for its size.
	FBxpData DShKPitData = BxpData;
	DShKPitData.ConstructionTime = BxpT2BuildTime;
	DShKPitData.VisionRadius = T1BxpVisionRadius;
	DShKPitData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, RusDShKPit_Radixite},
		{ERTSResourceType::Resource_Metal, RusDShKPit_Metal},
	});
	DShKPitData.EnergySupply = 0;
	DShKPitData.Abilities = ArmedBxpAbilities;
	DShKPitData.Health = T2BxpBunkerHealth;
	DShKPitData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(DShKPitData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusDShKPit, DShKPitData);

	// -----------------------------------------------------------------------
	// ----------------------- RUS AMPULOMET PIT -----------------------------
	// -----------------------------------------------------------------------
	// The MG pit's emplacement with an incendiary ampoule launcher: same build and toughness, a little dearer.
	FBxpData AmpulometPitData = DShKPitData;
	AmpulometPitData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, RusAmpulometPit_Radixite},
		{ERTSResourceType::Resource_Metal, RusAmpulometPit_Metal},
	});
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusAmpulometPit, AmpulometPitData);

	// -----------------------------------------------------------------------
	// ---------------------- RUS 120MM MORTAR PIT ---------------------------
	// -----------------------------------------------------------------------
	// A heavy mortar in a compact square sandbag pit: tougher and more valuable than the light weapon pits.
	FBxpData Mortar120PitData = DShKPitData;
	Mortar120PitData.VisionRadius = T2BxpVisionRadius;
	Mortar120PitData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Rus120MortarPit_Radixite},
		{ERTSResourceType::Resource_Metal, Rus120MortarPit_Metal},
	});
	Mortar120PitData.Health = T3BxpBunkerHealth;
	Mortar120PitData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(
		Mortar120PitData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_Rus120MortarPit, Mortar120PitData);

	// -----------------------------------------------------------------------
	// ------------------------- RUS 53-K PIT --------------------------------
	// -----------------------------------------------------------------------
	// A 45mm anti-tank gun behind a thick bag wall: more health than the MG pit, the same light emplacement.
	FBxpData Pit53KData = DShKPitData;
	Pit53KData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Rus53KPit_Radixite},
		{ERTSResourceType::Resource_Metal, Rus53KPit_Metal},
	});
	Pit53KData.Health = T3BxpBunkerHealth;
	Pit53KData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(Pit53KData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_Rus53KPit, Pit53KData);

	// -----------------------------------------------------------------------
	// ---------------------- RUS WALL GUN PLATFORM --------------------------
	// -----------------------------------------------------------------------
	// Skirmish AI only: a concrete deck on a wall straight with a 53-K, a 120 mm mortar and DShKs (five designs, one
	// type). Placeholder values, the 53-K pit's: the AI pays for it in wall points (USkirmishWallComponent).
	FBxpData WallPlatformData = Pit53KData;
	WallPlatformData.VisionRadius = T2BxpVisionRadius;
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusWallPlatform, WallPlatformData);

	// -----------------------------------------------------------------------
	// ---------------------- RUS 53-K SECTOR PIT ----------------------------
	// -----------------------------------------------------------------------
	// The same gun and wall in a smaller pit that only covers a 90 degree arc: as tough, cheaper.
	FBxpData Pit53KSectorData = Pit53KData;
	Pit53KSectorData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Rus53KSectorPit_Radixite},
		{ERTSResourceType::Resource_Metal, Rus53KSectorPit_Metal},
	});
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_Rus53KSectorPit, Pit53KSectorData);

	FBxpData TripleCrownData = B4PitData;
	TripleCrownData.Health = B4PitData.Health * 2.f;
	TripleCrownData.ConstructionTime = 90.f;
	TripleCrownData.VisionRadius = 14000.f;
	TripleCrownData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, 1500},
		{ERTSResourceType::Resource_Metal, 1500},
	});
	TripleCrownData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(
		TripleCrownData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusTripleCrownBunker, TripleCrownData);

	// -----------------------------------------------------------------------
	// ------------------------- RUS BS-3 PIT --------------------------------
	// -----------------------------------------------------------------------
	// A 100mm gun behind a square bag wall: a heavier emplacement than the 53-K pit.
	constexpr float BS3PitHealthMlt = 1.25f;
	constexpr int32 HealthRoundingMultiple = 10;
	FBxpData PitBS3Data = Pit53KData;
	PitBS3Data.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, RusBS3Pit_Radixite},
		{ERTSResourceType::Resource_Metal, RusBS3Pit_Metal},
	});
	PitBS3Data.Health = RTSFunctionLibrary::RoundToNearestMultipleOf(T3BxpBunkerHealth * BS3PitHealthMlt,
	                                                                 HealthRoundingMultiple);
	PitBS3Data.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(PitBS3Data.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusBS3Pit, PitBS3Data);

	// -----------------------------------------------------------------------
	// ------------------------- RUS TURRET PILLBOX --------------------------
	// -----------------------------------------------------------------------
	// A tank turret dug in on concrete: tougher than the tank it came from, armed like it.
	FBxpData TurretPillboxData = BxpData;
	TurretPillboxData.ConstructionTime = BxpT2BuildTime;
	TurretPillboxData.Abilities = ArmedBxpAbilities;
	TurretPillboxData.EnergySupply = 0;
	TurretPillboxData.Health = BxpHeavyBunkerHealth;
	TurretPillboxData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(
		TurretPillboxData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusTurretPillbox, TurretPillboxData);

	// -----------------------------------------------------------------------
	// ---------------------------- GER GUN PITS -----------------------------
	// -----------------------------------------------------------------------
	// Sandbagged pits for the team weapons' guns, worked by a crew that hands the rounds to the loader.
	BxpHelpers::GerBxpData::InitGerGunPitBxpData(M_TPlayerBxpDataHashMap);


	// -----------------------------------------------------------------------
	// ------------------------- RUS BUNKER 02 ZIS ----------------------
	// -----------------------------------------------------------------------
	BxpData.Cost = FUnitCost({
		{
			ERTSResourceType::Resource_Radixite,
			RusBunker02ZIS_Radixite
		},
		{
			ERTSResourceType::Resource_Metal,
			RusBunker02ZIS_Metal
		},
	});
	BxpData.Health = RTSFunctionLibrary::RoundToNearestMultipleOf(BxpHeavyBunkerHealth, 10);
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(BxpData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_Bunker02_ZIS, BxpData);

	// -----------------------------------------------------------------------
	// ------------------------- RUS BUNKER 02 204MM CANNON ----------------------
	// -----------------------------------------------------------------------
	BxpData.Cost = FUnitCost({
		{
			ERTSResourceType::Resource_Radixite,
			RusBunker02_204MM_Radixite
		},
		{
			ERTSResourceType::Resource_Metal,
			RusBunker02_204MM_Metal
		},
	});
	BxpData.Health = RTSFunctionLibrary::RoundToNearestMultipleOf(BxpHeavyBunkerHealth + 200, 10);
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(BxpData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_Bunker02_204MM, BxpData);

	// -----------------------------------------------------------------------
	// ----------------------------- RUS Long Camo Bunker---------------------
	// -----------------------------------------------------------------------
	BxpData.ConstructionTime = BxpT2BuildTime;
	BxpData.VisionRadius = T2BxpVisionRadius;
	BxpData.Cost = FUnitCost({
		{
			ERTSResourceType::Resource_Radixite,
			RusLongCamoBunker_Radixite
		},
		{
			ERTSResourceType::Resource_Metal,
			RusLongCamoBunker_Metal
		},
	});
	BxpData.Abilities = ArmedBxpAbilities;
	BxpData.Health = RTSFunctionLibrary::RoundToNearestMultipleOf(T2BxpBunkerHealth, 10);
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(BxpData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusLongCamoBunker, BxpData);
	// The skirmish AI's fuel depot is the same bunker with a fuel crane beside it.
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusFuelDepot, BxpData);


	// -----------------------------------------------------------------------
	// ----------------------------- RUS Dome Bunker---------------------
	// -----------------------------------------------------------------------
	BxpData.ConstructionTime = BxpT2BuildTime;
	BxpData.VisionRadius = T2BxpVisionRadius;
	BxpData.Cost = FUnitCost({
		{
			ERTSResourceType::Resource_Radixite,
			RusDomeBunker_Radixite
		},
		{
			ERTSResourceType::Resource_Metal,
			RusDomeBunker_Metal
		},
	});
	BxpData.Abilities = ArmedBxpAbilities;
	BxpData.Health = RTSFunctionLibrary::RoundToNearestMultipleOf(T2BxpBunkerHealth * 1.33, 10);
	BxpData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(BxpData.Health);
	M_TPlayerBxpDataHashMap.Add(EBuildingExpansionType::BTX_RusDomeBunker, BxpData);


	PDBaseData::AddBuildings(M_TPlayerBxpDataHashMap);

	// Important set the enemy data too.
	M_TEnemyBxpDataHashMap = M_TPlayerBxpDataHashMap;
}

void ACPPGameState::InitAllGameNomadicData()
{
	TArray<FUnitAbilityEntry> BasicNomadicAbilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdNoAbility, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdReverseMove,
		EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility, EAbilityID::IdRotateTowards, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility,
	});

	TArray<FUnitAbilityEntry> NomadicWithWeaponsAbilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdReverseMove,
		EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility, EAbilityID::IdRotateTowards, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility,
	});

	using namespace DeveloperSettings::GameBalance::UnitCosts;
	using namespace DeveloperSettings::GameBalance::UnitCosts::Nomadics;
	using namespace DeveloperSettings::GameBalance::BuildingRadii;
	using namespace DeveloperSettings::GameBalance::BuildingTime;
	using namespace DeveloperSettings::GameBalance::VisionRadii::BuildingVision;
	using namespace DeveloperSettings::GameBalance::VisionRadii::UnitVision;
	using namespace DeveloperSettings::GameBalance::Resources;
	using namespace DeveloperSettings::GameBalance::UnitHealth;
	using namespace DeveloperSettings::GameBalance::Experience;
	using namespace DeveloperSettings::GameBalance::UnitCosts::EnergySupplies;

	FNomadicData NomadicData;

	// --------------------------------------------------
	//                     Ger Nomadic
	// --------------------------------------------------

	// ---------------------------------Nomadic Ger HQ----------------------------
	NomadicData.Abilities = NomadicWithWeaponsAbilities;
	NomadicData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, GerHq_Radixite},
		{ERTSResourceType::Resource_VehicleParts, GerHq_VehicleParts}
	});
	NomadicData.EnergySupply = HqEnergySupply;
	// Expansion radius is for BXPs that are freely placed, building radius is for other buildings.
	NomadicData.ExpansionRadius = HQExpansionRadius;
	NomadicData.BuildRadius = HQBuildingRadius;
	// The German gun pits are not expansions of the HQ: they are field defenses of its training menu.
	NomadicData.BuildingExpansionOptions = InitBxpOptions({
		AsDefense(EBuildingExpansionType::BTX_37mmFlak),
		AsDefense(EBuildingExpansionType::BTX_LeFH_150mm),
		AsDefense(EBuildingExpansionType::BTX_GerCapturedB4Pit),
		AsTech(EBuildingExpansionType::BTX_GerHQRadar),
		AsDefense(EBuildingExpansionType::BTX_GerHQPlatform),
		AsEconomic(EBuildingExpansionType::BTX_GerHQHarvester),
		AsEconomic(EBuildingExpansionType::BTX_GerHQRepairBay),
		AsDefense(EBuildingExpansionType::BTX_GerHQTower),
		AsDefense(EBuildingExpansionType::BTX_GerHQLaser),
	});

	NomadicData.MaxAmountBuildingExpansions = 5;
	NomadicData.ExperienceLevels = GetNomadicTruckExpLevels();
	NomadicData.ExperienceMultiplier = 1.0;
	NomadicData.ExperienceWorth = HQNomadicExp;
	NomadicData.TrainingOptions = {
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzI_Harvester)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_Scavengers)),
		FTrainingOption(),
		FTrainingOption(),
		FTrainingOption(EAllUnitType::UNType_Nomadic, static_cast<uint8>(ENomadicSubtype::Nomadic_GerGammaFacility)),
		FTrainingOption(EAllUnitType::UNType_Nomadic, static_cast<uint8>(ENomadicSubtype::Nomadic_GerRefinery)),
		FTrainingOption(EAllUnitType::UNType_Nomadic, static_cast<uint8>(ENomadicSubtype::Nomadic_GerMetalVault)),
		FTrainingOption(),
		FTrainingOption(EAllUnitType::UNType_Nomadic, static_cast<uint8>(ENomadicSubtype::Nomadic_GerBarracks)),
		FTrainingOption(EAllUnitType::UNType_Nomadic, static_cast<uint8>(ENomadicSubtype::Nomadic_GerMechanizedDepot)),
		FTrainingOption(),
		FTrainingOption(EAllUnitType::UNType_Nomadic, static_cast<uint8>(ENomadicSubtype::Nomadic_GerLightSteelForge)),
		FTrainingOption(EAllUnitType::UNType_Nomadic, static_cast<uint8>(ENomadicSubtype::Nomadic_GerArmory)),
		FTrainingOption(EAllUnitType::UNType_Nomadic,
		                static_cast<uint8>(ENomadicSubtype::Nomadic_GerCommunicationCenter)),
		FTrainingOption(EAllUnitType::UNType_Nomadic,
		                static_cast<uint8>(ENomadicSubtype::Nomadic_GerAirbase)),
		FTrainingOption(EAllUnitType::UNType_Nomadic, static_cast<uint8>(ENomadicSubtype::Nomadic_GerMedTankFactory)),
		FTrainingOption(EAllUnitType::UNType_Nomadic,
		                static_cast<uint8>(ENomadicSubtype::Nomadic_GerExperimentalUnitsFactory)),
	};
	// BuildingAnimationTime with vehicle expansion time is total deployment time.
	NomadicData.BuildingAnimationTime = HQBuildingAnimationTime;
	NomadicData.VehicleExpansionTime = HQVehicleConversionTime;
	NomadicData.VehiclePackUpTime = HQPackUpTime;
	// Health and vehicle settings.
	NomadicData.MaxHealthBuilding = NomadicHQBuildingHealth;
	NomadicData.Building_ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(
		NomadicData.MaxHealthBuilding);
	NomadicData.MaxHealthVehicle = NomadicHQTruckHealth;
	NomadicData.Vehicle_ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetILightArmorResistances(
		NomadicData.MaxHealthVehicle);
	NomadicData.VisionRadiusAsBuilding = HQVisionRadius;
	NomadicData.VisionRadiusAsTruck = T2TankVisionRadius;
	NomadicData.VehicleRotationSpeed = NomadicTruckBaseTurnRate * TankTurnRateMultiplier;
	NomadicData.VehicleMaxSpeedKmh = 20;
	NomadicData.ResourceDropOffCapacity = {
		{ERTSResourceType::Resource_Radixite, HQBaseRadixiteStorage},
		{ERTSResourceType::Resource_Metal, HQBaseMetalStorage},
		{ERTSResourceType::Resource_VehicleParts, HQBaseVehiclePartsStorage}
	};
	M_TPlayerNomadicDataHashMap.Add(ENomadicSubtype::Nomadic_GerHq, NomadicData);

	// ---------------------------------Nomadic Ger Gamma Facility----------------------------
	NomadicData.Abilities = BasicNomadicAbilities;
	NomadicData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, GerGammaFacility_Radixite},
		{ERTSResourceType::Resource_Metal, GerGammaFacility_Metal}
	});
	NomadicData.EnergySupply = T1EnergyBuildingSupply;
	NomadicData.ExpansionRadius = T1BuildingRadius - 200;
	NomadicData.BuildRadius = GammaFacilityBuildRadius;
	NomadicData.BuildingExpansionOptions = InitBxpOptions({
		AsDefense(EBuildingExpansionType::BTX_37mmFlak),
		AsEconomic(EBuildingExpansionType::BXT_SolarLarge),
	});

	NomadicData.MaxAmountBuildingExpansions = 2;
	NomadicData.ExperienceLevels = GetNomadicTruckExpLevels();
	NomadicData.ExperienceMultiplier = 1.0;
	NomadicData.ExperienceWorth = T1NomadicExp;
	NomadicData.TrainingOptions = {};
	NomadicData.BuildingAnimationTime = BarracksBuildingAnimationTime;
	NomadicData.VehicleExpansionTime = T1TruckVehicleConversionTime;
	NomadicData.VehiclePackUpTime = T1TruckVehiclePackUpTime;
	NomadicData.MaxHealthBuilding = T1NomadicBuildingHealth;
	NomadicData.Building_ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(
		NomadicData.MaxHealthBuilding);
	NomadicData.MaxHealthVehicle = T1NomadicTruckHealth;
	NomadicData.Vehicle_ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(
		NomadicData.MaxHealthVehicle);
	NomadicData.VisionRadiusAsBuilding = T1BuildingVisionRadius - 200;
	NomadicData.VisionRadiusAsTruck = T1TankVisionRadius;
	NomadicData.VehicleRotationSpeed = NomadicTruckBaseTurnRate * TankTurnRateMultiplier;
	NomadicData.VehicleMaxSpeedKmh = 20;
	NomadicData.ResourceDropOffCapacity = {};
	M_TPlayerNomadicDataHashMap.Add(ENomadicSubtype::Nomadic_GerGammaFacility, NomadicData);

	// ---------------------------------Nomadic Ger Refinery----------------------------
	NomadicData.Abilities = BasicNomadicAbilities;
	NomadicData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, GerRefinery_Radixite},
		{ERTSResourceType::Resource_Metal, GerRefinery_Metal}
	});
	NomadicData.EnergySupply = T1ResourceStorageBuildingSupply;
	NomadicData.ExpansionRadius = T1BuildingRadius - 200;
	NomadicData.BuildRadius = 0;
	NomadicData.BuildingExpansionOptions = InitBxpOptions({
		AsDefense(EBuildingExpansionType::BTX_37mmFlak),
		AsEconomic(EBuildingExpansionType::BTX_RefConverter)
	});

	// Flak and Converter; AddGerBuildingBxpOptions swaps the Flak for the flak stand and adds the Kaskade distillation.
	NomadicData.MaxAmountBuildingExpansions = 3;
	NomadicData.ExperienceLevels = GetNomadicTruckExpLevels();
	NomadicData.ExperienceMultiplier = 1.0;
	NomadicData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(T1NomadicExp * 1.2, 5);
	NomadicData.TrainingOptions = {};
	NomadicData.BuildingAnimationTime = T1ResourceStorageAnimationTime;
	NomadicData.VehicleExpansionTime = T1TruckVehicleConversionTime;
	NomadicData.VehiclePackUpTime = T1TruckVehiclePackUpTime;
	NomadicData.MaxHealthBuilding = T1NomadicBuildingHealth + 150;
	NomadicData.Building_ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(
		NomadicData.MaxHealthBuilding);
	NomadicData.MaxHealthVehicle = T1NomadicTruckHealth;
	NomadicData.Vehicle_ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(
		NomadicData.MaxHealthVehicle);
	NomadicData.VisionRadiusAsBuilding = T1BuildingVisionRadius - 200;
	NomadicData.VisionRadiusAsTruck = T1TankVisionRadius;
	NomadicData.VehicleRotationSpeed = NomadicTruckBaseTurnRate * TankTurnRateMultiplier;
	NomadicData.VehicleMaxSpeedKmh = 20;
	NomadicData.ResourceDropOffCapacity = {
		{ERTSResourceType::Resource_Radixite, RefineryRadixiteStorage}
	};
	M_TPlayerNomadicDataHashMap.Add(ENomadicSubtype::Nomadic_GerRefinery, NomadicData);

	// ---------------------------------Nomadic Ger Metal Vault----------------------------
	NomadicData.Abilities = BasicNomadicAbilities;
	NomadicData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, GerMetalVault_Radixite},
		{ERTSResourceType::Resource_Metal, GerMetalVault_Metal}
	});
	NomadicData.EnergySupply = T1ResourceStorageBuildingSupply;
	NomadicData.ExpansionRadius = T1BuildingRadius - 200;
	NomadicData.BuildRadius = 0;
	NomadicData.BuildingExpansionOptions = InitBxpOptions({
		AsDefense(EBuildingExpansionType::BTX_37mmFlak),
	});

	NomadicData.MaxAmountBuildingExpansions = 2;
	NomadicData.ExperienceLevels = GetNomadicTruckExpLevels();
	NomadicData.ExperienceMultiplier = 1.0;
	NomadicData.ExperienceWorth = T1NomadicExp;
	NomadicData.TrainingOptions = {};
	NomadicData.BuildingAnimationTime = T1ResourceStorageAnimationTime;
	NomadicData.VehicleExpansionTime = T1TruckVehicleConversionTime;
	NomadicData.VehiclePackUpTime = T1TruckVehiclePackUpTime;
	NomadicData.MaxHealthBuilding = T1NomadicBuildingHealth + 150;
	NomadicData.Building_ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(
		NomadicData.MaxHealthBuilding);
	NomadicData.MaxHealthVehicle = T1NomadicTruckHealth;
	NomadicData.Vehicle_ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(
		NomadicData.MaxHealthVehicle);
	NomadicData.VisionRadiusAsBuilding = T1BuildingVisionRadius - 200;
	NomadicData.VisionRadiusAsTruck = T1TankVisionRadius;
	NomadicData.VehicleRotationSpeed = NomadicTruckBaseTurnRate * TankTurnRateMultiplier;
	NomadicData.VehicleMaxSpeedKmh = 20;
	NomadicData.ResourceDropOffCapacity = {
		{ERTSResourceType::Resource_Metal, MetalVaultMetalStorage},
		{ERTSResourceType::Resource_VehicleParts, MetalVaultVehiclePartsStorage}
	};
	M_TPlayerNomadicDataHashMap.Add(ENomadicSubtype::Nomadic_GerMetalVault, NomadicData);

	// ---------------------------------Nomadic Ger Barracks----------------------------
	NomadicData.Abilities = BasicNomadicAbilities;
	NomadicData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, GerBarracks_Radixite},
		{ERTSResourceType::Resource_Metal, GerBarracks_Metal}
	});
	NomadicData.EnergySupply = T1BarracksSupply;
	NomadicData.ExpansionRadius = T1ExpansionRadius;
	NomadicData.BuildRadius = 0;
	NomadicData.BuildingExpansionOptions = InitBxpOptions({
		AsDefense(EBuildingExpansionType::BTX_37mmFlak),
		AsTech(EBuildingExpansionType::BTX_GerBarrackFuelCell),
		AsTech(EBuildingExpansionType::BTX_GerBarracksRadixReactor)
	});
	// Flak, fuel cell, reactor and (added in AddGerBuildingBxpOptions) the sniper loft.
	NomadicData.MaxAmountBuildingExpansions = 3;
	NomadicData.ExperienceLevels = GetNomadicTruckExpLevels();
	NomadicData.ExperienceMultiplier = 1.0;
	NomadicData.ExperienceWorth = T1NomadicExp;
	NomadicData.TrainingOptions = {
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_Scavengers)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_JagerTruppKar98k)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_SteelFistAssaultSquad)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_Gebirgsjagerin)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_Vultures)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_SniperTeam)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_SturmPionieren)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_PanzerGrenadiere)),
		FTrainingOption(),
		FTrainingOption(),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_LightBringers)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_FeuerSturm)),
		FTrainingOption(),
		FTrainingOption(),
		FTrainingOption(),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_SturmKommandos)),
	};
	NomadicData.BuildingAnimationTime = BarracksBuildingAnimationTime;
	NomadicData.VehicleExpansionTime = T1TruckVehicleConversionTime;
	NomadicData.VehiclePackUpTime = T1TruckVehiclePackUpTime;
	NomadicData.MaxHealthBuilding = T1NomadicBuildingHealth;
	NomadicData.Building_ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(
		NomadicData.MaxHealthBuilding);
	NomadicData.MaxHealthVehicle = T1NomadicTruckHealth;
	NomadicData.Vehicle_ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(
		NomadicData.MaxHealthVehicle);
	NomadicData.VisionRadiusAsBuilding = T1BuildingVisionRadius;
	NomadicData.VisionRadiusAsTruck = T1TankVisionRadius;
	NomadicData.VehicleRotationSpeed = NomadicTruckBaseTurnRate * TankTurnRateMultiplier;
	NomadicData.VehicleMaxSpeedKmh = 20;
	NomadicData.ResourceDropOffCapacity = {};
	M_TPlayerNomadicDataHashMap.Add(ENomadicSubtype::Nomadic_GerBarracks, NomadicData);

	// ---------------------------------Nomadic Ger Mechanized Depot----------------------------
	NomadicData.Abilities = NomadicWithWeaponsAbilities;
	NomadicData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, GerMechanizedDepot_Radixite},
		{ERTSResourceType::Resource_Metal, GerMechanizedDepot_Metal}
	});
	NomadicData.EnergySupply = T1MechanizedDepotSupply;
	NomadicData.ExpansionRadius = T1ExpansionRadius;
	NomadicData.BuildRadius = 0;
	NomadicData.BuildingExpansionOptions = InitBxpOptions({
		AsDefense(EBuildingExpansionType::BTX_37mmFlak),
	});
	// Flak and (added in AddGerBuildingBxpOptions) the radio van and the Wurfrahmen shop.
	NomadicData.MaxAmountBuildingExpansions = 3;
	NomadicData.ExperienceLevels = GetNomadicTruckExpLevels();
	NomadicData.ExperienceMultiplier = 1.0;
	NomadicData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(T1NomadicExp * 1.2, 5);
	NomadicData.TrainingOptions = {
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Puma)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_FlamePuma)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Panzerwerfer)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Sdkfz251)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Sdkfz251_Mortar)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Sdkfz251_Transport)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Sdkfz9_37mm))
	};
	NomadicData.BuildingAnimationTime = MechanizedDepotAnimationTime;
	NomadicData.VehicleExpansionTime = T1TruckVehicleConversionTime;
	NomadicData.VehiclePackUpTime = T1TruckVehiclePackUpTime;
	NomadicData.MaxHealthBuilding = T1NomadicBuildingHealth + 100;
	NomadicData.Building_ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(
		NomadicData.MaxHealthBuilding);
	NomadicData.MaxHealthVehicle = T1NomadicTruckHealth;
	NomadicData.Vehicle_ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(
		NomadicData.MaxHealthVehicle);
	NomadicData.VisionRadiusAsBuilding = T1BuildingVisionRadius;
	NomadicData.VisionRadiusAsTruck = T1TankVisionRadius;
	NomadicData.VehicleRotationSpeed = NomadicTruckBaseTurnRate * TankTurnRateMultiplier;
	NomadicData.VehicleMaxSpeedKmh = 20;
	NomadicData.ResourceDropOffCapacity = {};
	M_TPlayerNomadicDataHashMap.Add(ENomadicSubtype::Nomadic_GerMechanizedDepot, NomadicData);

	// ---------------------------------Nomadic Ger Light Steel Forge----------------------------
	NomadicData.Abilities = BasicNomadicAbilities;
	NomadicData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, GerLightSteelForge_Radixite},
		{ERTSResourceType::Resource_Metal, GerLightSteelForge_Metal}
	});
	NomadicData.EnergySupply = T1VehicleFactorySupply;
	NomadicData.ExpansionRadius = T1ExpansionRadius + 100;
	NomadicData.BuildRadius = 0;
	NomadicData.BuildingExpansionOptions = InitBxpOptions({
		AsDefense(EBuildingExpansionType::BTX_37mmFlak),
		AsEconomic(EBuildingExpansionType::BTX_GerLFactoryRadixiteReactor),
		AsEconomic(EBuildingExpansionType::BTX_GerLFactoryFuelStorage),
	});

	// Flak, reactor, fuel storage and (added in AddGerBuildingBxpOptions) the Schreck frame.
	NomadicData.MaxAmountBuildingExpansions = 3;
	NomadicData.ExperienceLevels = GetNomadicTruckExpLevels();
	NomadicData.ExperienceMultiplier = 1.0;
	NomadicData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(T1NomadicExp * 1.2, 5);
	NomadicData.TrainingOptions = {
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzII_F)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PZII_Flame)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Pz38t)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Pz38t_R)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Pz38t_RailGun)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzI_15cm)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzJager)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzJagerLaser))
	};
	NomadicData.BuildingAnimationTime = LightTankFactoryBuildingAnimationTime;
	NomadicData.VehicleExpansionTime = T1TruckVehicleConversionTime;
	NomadicData.VehiclePackUpTime = T1TruckVehiclePackUpTime;
	NomadicData.MaxHealthBuilding = T1NomadicBuildingHealth + 300;
	NomadicData.Building_ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(
		NomadicData.MaxHealthBuilding);
	NomadicData.MaxHealthVehicle = T1NomadicTruckHealth;
	NomadicData.Vehicle_ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(
		NomadicData.MaxHealthVehicle);
	NomadicData.VisionRadiusAsBuilding = T1BuildingVisionRadius + 500;
	NomadicData.VisionRadiusAsTruck = T1TankVisionRadius;
	NomadicData.VehicleRotationSpeed = NomadicTruckBaseTurnRate * TankTurnRateMultiplier;
	NomadicData.VehicleMaxSpeedKmh = 20;
	NomadicData.ResourceDropOffCapacity = {};
	M_TPlayerNomadicDataHashMap.Add(ENomadicSubtype::Nomadic_GerLightSteelForge, NomadicData);

	// ------------------------------------ Tier II -----------------------------------------------

	// ---------------------------------Nomadic Ger Communication Center----------------------------
	NomadicData.Abilities = BasicNomadicAbilities;
	NomadicData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, GerCommunicationCenter_Radixite},
		{ERTSResourceType::Resource_Metal, GerCommunicationCenter_Metal}
	});
	NomadicData.EnergySupply = T2CommunicationCenterSupply;
	// Expansion radius is for BXPs that are freely placed, building radius is for other buildings.
	NomadicData.ExpansionRadius = T2ExpansionRadius;
	NomadicData.BuildRadius = 0;
	// The observation post goes on either sandbag-wing end socket; the MG42 nests sit on both wing ends at once; the
	// requisition office hangs on the tower and makes the player's field defenses cheaper while it stands; the cipher
	// room hangs over the inner yard and makes the player's commander abilities recharge faster. The nests, the office
	// and the cipher room are all origin expansions and are meant as a one-of choice, but nothing enforces that yet
	// (IBuildingExpansionOwner::GetUnlockedBuildingExpansionTypes has its origin check commented out).
	NomadicData.BuildingExpansionOptions = InitBxpOptions({
		AsDefense(EBuildingExpansionType::BTX_37mmFlak),
		AsTech(EBuildingExpansionType::BTX_GerCommObservationPost),
		AsDefense(EBuildingExpansionType::BTX_GerCommMG42Nests),
		AsEconomic(EBuildingExpansionType::BTX_GerCommRequisitionOffice),
		AsTech(EBuildingExpansionType::BTX_GerCommCipherRoom),
	});

	// Two observation posts and the nests (or the office, or the cipher room).
	NomadicData.MaxAmountBuildingExpansions = 3;
	NomadicData.ExperienceLevels = GetNomadicTruckExpLevels();
	NomadicData.ExperienceMultiplier = 1.0;
	NomadicData.ExperienceWorth = T2NomadicExp;
	NomadicData.TrainingOptions = {};
	NomadicData.BuildingAnimationTime = T2CommunicationCenterBuildingAnimationTime;
	NomadicData.VehicleExpansionTime = T2TruckVehicleConversionTime;
	NomadicData.VehiclePackUpTime = T2TruckVehiclePackUpTime;
	NomadicData.MaxHealthBuilding = RTSFunctionLibrary::RoundToNearestMultipleOf(T2NomadicBuildingHealth + 500, 10);
	NomadicData.Building_ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(
		NomadicData.MaxHealthBuilding);
	NomadicData.MaxHealthVehicle = T2NomadicTruckHealth;
	NomadicData.Vehicle_ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(
		NomadicData.MaxHealthVehicle);
	NomadicData.VisionRadiusAsBuilding = T2BuildingRadius;
	NomadicData.VisionRadiusAsTruck = T2BuildingVisionRadius;
	NomadicData.VehicleRotationSpeed = NomadicTruckBaseTurnRate * TankTurnRateMultiplier;
	NomadicData.VehicleMaxSpeedKmh = 20;
	NomadicData.ResourceDropOffCapacity = {};
	M_TPlayerNomadicDataHashMap.Add(ENomadicSubtype::Nomadic_GerCommunicationCenter, NomadicData);

	// ---------------------------------Nomadic Ger Armory----------------------------
	NomadicData.Abilities = BasicNomadicAbilities;
	NomadicData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, GerArmory_Radixite},
		{ERTSResourceType::Resource_Metal, GerArmory_Metal}
	});
	NomadicData.EnergySupply = T2ArmorySupply;
	NomadicData.ExpansionRadius = T2ExpansionRadius;
	NomadicData.BuildRadius = 0;
	NomadicData.BuildingExpansionOptions = InitBxpOptions({
		AsDefense(EBuildingExpansionType::BTX_37mmFlak),
	});

	NomadicData.MaxAmountBuildingExpansions = 2;
	NomadicData.ExperienceLevels = GetNomadicTruckExpLevels();
	NomadicData.ExperienceMultiplier = 1.0;
	NomadicData.ExperienceWorth = T2NomadicExp;
	NomadicData.TrainingOptions = {};
	NomadicData.BuildingAnimationTime = T2CommunicationCenterBuildingAnimationTime;
	NomadicData.VehicleExpansionTime = T2TruckVehicleConversionTime;
	NomadicData.VehiclePackUpTime = T2TruckVehiclePackUpTime;
	NomadicData.MaxHealthBuilding = T2NomadicBuildingHealth;
	NomadicData.Building_ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(
		NomadicData.MaxHealthBuilding);
	NomadicData.MaxHealthVehicle = T2NomadicTruckHealth;
	NomadicData.Vehicle_ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(
		NomadicData.MaxHealthVehicle);
	NomadicData.VisionRadiusAsBuilding = T2BuildingRadius;
	NomadicData.VisionRadiusAsTruck = T2BuildingVisionRadius;
	NomadicData.VehicleRotationSpeed = NomadicTruckBaseTurnRate * TankTurnRateMultiplier;
	NomadicData.VehicleMaxSpeedKmh = 20;
	NomadicData.ResourceDropOffCapacity = {};
	M_TPlayerNomadicDataHashMap.Add(ENomadicSubtype::Nomadic_GerArmory, NomadicData);

	// ---------------------------------T2 Nomadic Ger Medium Tank Factory----------------------------
	NomadicData.Abilities = BasicNomadicAbilities;
	NomadicData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, GerMedTankFactory_Radixite},
		{ERTSResourceType::Resource_Metal, GerMedTankFactory_Metal}
	});
	NomadicData.EnergySupply = T2VehicleFactorySupply;
	NomadicData.ExpansionRadius = T2ExpansionRadius;
	NomadicData.BuildRadius = 0;
	NomadicData.BuildingExpansionOptions = InitBxpOptions({
		AsDefense(EBuildingExpansionType::BTX_37mmFlak),
		AsTech(EBuildingExpansionType::BTX_GerMarderStugFactory),
	});

	// 3: AddGerBuildingBxpOptions adds the Schuerzen rack to the Flak and the Marder/StuG factory.
	NomadicData.MaxAmountBuildingExpansions = 3;
	NomadicData.ExperienceLevels = GetNomadicTruckExpLevels();
	NomadicData.ExperienceMultiplier = 1.0;
	NomadicData.ExperienceWorth = T2NomadicExp;
	NomadicData.TrainingOptions = {
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzIV_G)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PZIV_Rockets)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzIV_F1)),
	};

	NomadicData.BuildingAnimationTime = T2MedTankFactoryBuildingAnimationTime;
	NomadicData.VehicleExpansionTime = T2TruckVehicleConversionTime;
	NomadicData.VehiclePackUpTime = T2TruckVehiclePackUpTime;
	NomadicData.MaxHealthBuilding = RTSFunctionLibrary::RoundToNearestMultipleOf(T2NomadicBuildingHealth + 800, 10);
	NomadicData.Building_ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(
		NomadicData.MaxHealthBuilding);
	NomadicData.MaxHealthVehicle = T2NomadicTruckHealth;
	NomadicData.Vehicle_ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(
		NomadicData.MaxHealthVehicle);
	NomadicData.VisionRadiusAsBuilding = T2BuildingRadius;
	NomadicData.VisionRadiusAsTruck = T2BuildingVisionRadius;
	NomadicData.VehicleRotationSpeed = NomadicTruckBaseTurnRate * TankTurnRateMultiplier;
	NomadicData.VehicleMaxSpeedKmh = 20;
	NomadicData.ResourceDropOffCapacity = {};
	M_TPlayerNomadicDataHashMap.Add(ENomadicSubtype::Nomadic_GerMedTankFactory, NomadicData);

	// ---------------------------------Nomadic Ger Training Centre----------------------------
	NomadicData.Abilities = BasicNomadicAbilities;
	NomadicData.Cost = FUnitCost({}); // Missing before, using default
	NomadicData.EnergySupply = T2TrainingCenterSupply;
	NomadicData.ExpansionRadius = 0; // Missing before, using default
	NomadicData.BuildRadius = 0; // Missing before, using default
	NomadicData.BuildingExpansionOptions = InitBxpOptions({
		AsDefense(EBuildingExpansionType::BTX_37mmFlak),
	});

	NomadicData.MaxAmountBuildingExpansions = 2;
	NomadicData.ExperienceLevels = GetNomadicTruckExpLevels();
	NomadicData.ExperienceMultiplier = 1.0;
	NomadicData.ExperienceWorth = T2NomadicExp;
	NomadicData.TrainingOptions = {
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzIV_G))
	};
	NomadicData.BuildingAnimationTime = 3.f;
	NomadicData.VehicleExpansionTime = 3.f;
	NomadicData.VehiclePackUpTime = 0; // Missing before, using default
	NomadicData.MaxHealthBuilding = T2NomadicBuildingHealth - 100;
	NomadicData.Building_ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(
		NomadicData.MaxHealthBuilding);
	NomadicData.MaxHealthVehicle = T2NomadicTruckHealth - 50;
	NomadicData.Vehicle_ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(
		NomadicData.MaxHealthVehicle);
	NomadicData.VisionRadiusAsBuilding = 0; // Missing before, using default
	NomadicData.VisionRadiusAsTruck = 0; // Missing before, using default
	NomadicData.VehicleRotationSpeed = NomadicTruckBaseTurnRate * TankTurnRateMultiplier;
	NomadicData.VehicleMaxSpeedKmh = 20;
	NomadicData.ResourceDropOffCapacity = {};
	M_TPlayerNomadicDataHashMap.Add(ENomadicSubtype::Nomadic_GerTrainingCentre, NomadicData);

	// ---------------------------------T2 Nomadic Ger Airbase----------------------------
	NomadicData.Abilities = BasicNomadicAbilities;
	NomadicData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, GerAirbase_Radixite},
		{ERTSResourceType::Resource_Metal, GerAirbase_Metal}
	});
	NomadicData.EnergySupply = T2AirPadSupply;
	NomadicData.ExpansionRadius = T2ExpansionRadius;
	NomadicData.BuildRadius = 0;
	NomadicData.BuildingExpansionOptions = InitBxpOptions({
		AsDefense(EBuildingExpansionType::BTX_37mmFlak),
		AsDefense(EBuildingExpansionType::BTX_GerHQPlatform),
	});

	NomadicData.MaxAmountBuildingExpansions = 2;
	NomadicData.ExperienceLevels = GetNomadicTruckExpLevels();
	NomadicData.ExperienceMultiplier = 1.0;
	NomadicData.ExperienceWorth = T2NomadicExp;
	NomadicData.TrainingOptions = {
		FTrainingOption(EAllUnitType::UNType_Aircraft, static_cast<uint8>(EAircraftSubtype::Aircraft_Ju87)),
		FTrainingOption(EAllUnitType::UNType_Aircraft, static_cast<uint8>(EAircraftSubtype::Aircraft_Me410)),
		FTrainingOption(EAllUnitType::UNType_Aircraft, static_cast<uint8>(EAircraftSubtype::Aircraft_Bf109)),
		FTrainingOption(EAllUnitType::UNType_Aircraft, static_cast<uint8>(EAircraftSubtype::Aircraft_PE8)),
		FTrainingOption(EAllUnitType::UNType_Aircraft, static_cast<uint8>(EAircraftSubtype::Aircraft_PE8_4x1000)),
		FTrainingOption(EAllUnitType::UNType_Aircraft, static_cast<uint8>(EAircraftSubtype::Aircraft_PE8_1x3000)),
		FTrainingOption(EAllUnitType::UNType_Aircraft, static_cast<uint8>(EAircraftSubtype::Aircraft_PE2)),
		FTrainingOption(EAllUnitType::UNType_Aircraft, static_cast<uint8>(EAircraftSubtype::Aircraft_Sturmovic)),
	};

	NomadicData.BuildingAnimationTime = T2MedTankFactoryBuildingAnimationTime;
	NomadicData.VehicleExpansionTime = T2TruckVehicleConversionTime;
	NomadicData.VehiclePackUpTime = T2TruckVehiclePackUpTime;
	NomadicData.MaxHealthBuilding = RTSFunctionLibrary::RoundToNearestMultipleOf(T2NomadicBuildingHealth + 1200, 10);
	NomadicData.Building_ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicBuildingArmorResistances(
		NomadicData.MaxHealthBuilding);
	NomadicData.MaxHealthVehicle = T2NomadicTruckHealth;
	NomadicData.Vehicle_ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(
		NomadicData.MaxHealthVehicle);
	NomadicData.VisionRadiusAsBuilding = T2BuildingRadius;
	NomadicData.VisionRadiusAsTruck = T2BuildingVisionRadius;
	NomadicData.VehicleRotationSpeed = NomadicTruckBaseTurnRate * TankTurnRateMultiplier;
	NomadicData.VehicleMaxSpeedKmh = 20;
	NomadicData.ResourceDropOffCapacity = {};
	NomadicData.RepairPowerMlt = 2.f;
	M_TPlayerNomadicDataHashMap.Add(ENomadicSubtype::Nomadic_GerAirbase, NomadicData);

	// ---------------------------------T3 Nomadic Ger Experimental Units Factory----------------------------
	NomadicData.Abilities = BasicNomadicAbilities;
	NomadicData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, GerExperimentalUnitsFactory_Radixite},
		{ERTSResourceType::Resource_Metal, GerExperimentalUnitsFactory_Metal}
	});
	NomadicData.EnergySupply = T3ExperimentalUnitsFactorySupply;
	NomadicData.ExpansionRadius = T2ExpansionRadius;
	NomadicData.BuildRadius = 0;
	NomadicData.BuildingExpansionOptions = InitBxpOptions({
		AsDefense(EBuildingExpansionType::BTX_37mmFlak),
	});

	NomadicData.MaxAmountBuildingExpansions = 2;
	NomadicData.ExperienceLevels = GetNomadicTruckExpLevels();
	NomadicData.ExperienceMultiplier = 1.0;
	NomadicData.ExperienceWorth = T3NomadicExp;
	NomadicData.TrainingOptions = {
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PantherD)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_TigerH1)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_TigerRail)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Tiger105)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_JagdPanther)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_SturmTiger)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_Maus)),
	};
	NomadicData.BuildingAnimationTime = T3ExperimentalUnitsFactoryBuildingAnimationTime;
	NomadicData.VehicleExpansionTime = T3TruckVehicleConversionTime;
	NomadicData.VehiclePackUpTime = T3TruckVehiclePackUpTime;
	NomadicData.MaxHealthBuilding = T3NomadicBuildingHealth;
	NomadicData.Building_ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIReinforcedArmorResistances(
		NomadicData.MaxHealthBuilding);
	NomadicData.MaxHealthVehicle = T3NomadicTruckHealth;
	NomadicData.Vehicle_ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIArmoredCarResistances(
		NomadicData.MaxHealthVehicle);
	NomadicData.VisionRadiusAsBuilding = T2BuildingRadius;
	NomadicData.VisionRadiusAsTruck = T2BuildingVisionRadius;
	NomadicData.VehicleRotationSpeed = NomadicTruckBaseTurnRate * TankTurnRateMultiplier;
	NomadicData.VehicleMaxSpeedKmh = 20;
	NomadicData.ResourceDropOffCapacity = {};
	M_TPlayerNomadicDataHashMap.Add(ENomadicSubtype::Nomadic_GerExperimentalUnitsFactory, NomadicData);

	// The Soviet HQ truck inherits the Light Forge chassis but has its own expansion list.
	FNomadicData SovietHQ = M_TPlayerNomadicDataHashMap.FindChecked(ENomadicSubtype::Nomadic_GerLightSteelForge);
	SovietHQ.BuildingExpansionOptions = InitBxpOptions({AsEconomic(EBuildingExpansionType::BTX_RusRepairPost)});
	SovietHQ.ExpansionRadius = HQExpansionRadius;
	SovietHQ.MaxAmountBuildingExpansions = 1;
	SovietHQ.TrainingOptions.Reset();
	M_TPlayerNomadicDataHashMap.Add(ENomadicSubtype::Nomadic_RusHq, SovietHQ);

	M_TEnemyNomadicDataHashMap = M_TPlayerNomadicDataHashMap;
}


void ACPPGameState::InitAllGameSquadData()
{
	using namespace DeveloperSettings::GameBalance::UnitHealth;
	using namespace DeveloperSettings::GameBalance::UnitCosts::Infantry;
	using namespace DeveloperSettings::GameBalance::UnitCosts::InfantryCosts;

	using DeveloperSettings::GameBalance::InfantrySettings::BasicInfantrySpeed;
	using DeveloperSettings::GameBalance::InfantrySettings::BasicInfantryAcceleration;
	using DeveloperSettings::GameBalance::InfantrySettings::FastInfantrySpeed;
	using DeveloperSettings::GameBalance::InfantrySettings::FastInfantryAcceleration;
	using DeveloperSettings::GameBalance::InfantrySettings::SlowInfantrySpeed;
	using DeveloperSettings::GameBalance::InfantrySettings::SlowInfantryAcceleration;

	using namespace DeveloperSettings::GameBalance::UnitCosts;
	using namespace DeveloperSettings::GameBalance::VisionRadii::UnitVision;
	using namespace DeveloperSettings::GameBalance::Experience;
	TArray<FUnitAbilityEntry> BasicSquadAbilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdPatrol, EAbilityID::IdRetreat,
		EAbilityID::IdSwitchWeapon, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround,
		EAbilityID::IdPickupItem, EAbilityID::IdEnterCargo, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility
	});

	TArray<FUnitAbilityEntry> BasicScavengerAbilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdPatrol, EAbilityID::IdRetreat,
		EAbilityID::IdSwitchWeapon, EAbilityID::IdScavenge, EAbilityID::IdRepair, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround,
		EAbilityID::IdPickupItem, EAbilityID::IdEnterCargo, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility,
	});
	// Medic squads: the regular squad card with the heal button on index 5; switch weapon moves up one slot.
	constexpr int32 MedicHealAbilityIndex = 5;
	TArray<FUnitAbilityEntry> MedicSquadAbilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdPatrol, EAbilityID::IdRetreat,
		EAbilityID::IdHeal, EAbilityID::IdSwitchWeapon, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround,
		EAbilityID::IdPickupItem, EAbilityID::IdEnterCargo, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility
	});
	// The button starts out asking for a patient; the squad swaps it to the cancel entry while it heals on order.
	MedicSquadAbilities[MedicHealAbilityIndex].CustomType = static_cast<int32>(EHealAbilityType::HealingActive);

	FSquadData SquadData;
	// --------------------------------------------------
	//                     Ger Infantry
	// --------------------------------------------------
	SquadData.MaxHealth = BasicInfantryHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicInfantryResistances(SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = BasicInfantrySpeed;
	SquadData.MaxAcceleration = BasicInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Scavengers_Radixite}
	});
	SquadData.Abilities = BasicScavengerAbilities;
	SquadData.ExperienceWorth = BaseInfantryExp;
	SquadData.ExperienceLevels = GetTier1InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Untrained;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_Scavengers, SquadData);

	SquadData.MaxHealth = BasicInfantryHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicInfantryResistances(SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = BasicInfantrySpeed;
	SquadData.MaxAcceleration = BasicInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Jager_Radixite}
	});
	SquadData.Abilities = BasicSquadAbilities;
	SquadData.ExperienceLevels = GetTier1InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.ExperienceWorth = BaseInfantryExp;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Regular;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_JagerTruppKar98k, SquadData);

	SquadData.MaxHealth = BasicInfantryHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicInfantryResistances(SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = BasicInfantrySpeed;
	SquadData.MaxAcceleration = BasicInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Jager_Radixite}
	});
	SquadData.Abilities = MedicSquadAbilities;
	SquadData.ExperienceLevels = GetTier1InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.ExperienceWorth = BaseInfantryExp;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Regular;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_Medic, SquadData);

	SquadData.MaxHealth = ArmoredInfantryHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyInfantryArmorResistances(
		SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = SlowInfantrySpeed;
	SquadData.MaxAcceleration = SlowInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, SteelFistAssaultSquad_Radixite},
		{ERTSResourceType::Resource_Metal, SteelFistAssaultSquad_Metal}
	});
	SquadData.Abilities = BasicSquadAbilities;
	SquadData.ExperienceWorth = BaseInfantryExp + 5;
	SquadData.ExperienceLevels = GetTier1InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Hardened;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_SteelFistAssaultSquad, SquadData);


	SquadData.MaxHealth = RTSFunctionLibrary::RoundToNearestMultipleOf(BasicInfantryHealth * 1.67, 10);
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicInfantryResistances(SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = BasicInfantrySpeed;
	SquadData.MaxAcceleration = BasicInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Gebirgsjagerin_Radixite}
	});
	SquadData.Abilities = BasicScavengerAbilities;
	SquadData.ExperienceWorth = BaseInfantryExp;
	SquadData.ExperienceLevels = GetTier1InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Regular;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_Gebirgsjagerin, SquadData);

	// ----------------------------
	// -------- Ger Armory Infantry
	// -----------------------------

	SquadData.Abilities = BasicSquadAbilities;
	SquadData.MaxHealth = DeveloperSettings::GameBalance::UnitHealth::ArmoredHazmatInfantryHealth + 40;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetArmoredIHazmatInfantryResistances(
		SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = BasicInfantrySpeed;
	SquadData.MaxAcceleration = BasicInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Vultures_Radixite},
		{ERTSResourceType::Resource_Metal, Vultures_Metal}
	});
	SquadData.ExperienceLevels = GetTier2InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.ExperienceWorth = HazmatInfantryExp;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Veteran;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_Vultures, SquadData);

	SquadData.MaxHealth = DeveloperSettings::GameBalance::UnitHealth::ArmoredHazmatInfantryHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicInfantryResistances(SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = FastInfantrySpeed;
	SquadData.MaxAcceleration = FastInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, SniperTeam_Radixite},
		{ERTSResourceType::Resource_Metal, SniperTeam_Metal}
	});
	SquadData.ExperienceLevels = GetTier2InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.ExperienceWorth = HazmatInfantryExp;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Veteran;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_SniperTeam, SquadData);

	// --------------------------------------------
	// ---------------- T2 Infantry ---------------
	// --------------------------------------------
	SquadData.MaxHealth = T2InfantryHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyInfantryArmorResistances(
		SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = BasicInfantrySpeed;
	SquadData.MaxAcceleration = BasicInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, FeuerSturm_Radixite},
		{ERTSResourceType::Resource_Metal, FeuerSturm_Metal},
	});
	SquadData.Abilities = BasicSquadAbilities;
	SquadData.ExperienceLevels = GetTier2InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.ExperienceWorth = T2InfantryExp;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Veteran;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_FeuerSturm, SquadData);


	SquadData.MaxHealth = T2InfantryHealth - 25;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyInfantryArmorResistances(
		SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = BasicInfantrySpeed;
	SquadData.MaxAcceleration = BasicInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, SturmPionieren_Radixite},
		{ERTSResourceType::Resource_Metal, SturmPionieren_Metal},
	});
	SquadData.Abilities = BasicScavengerAbilities;
	SquadData.ExperienceLevels = GetTier2InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.ExperienceWorth = T2InfantryExp;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Veteran;
	constexpr int32 GrappleSlot = 8;
	auto AddGrappleSquad = [this, &SquadData](const ESquadSubtype Type)
	{
		FSquadData WithGrapple = SquadData;
		WithGrapple.Abilities[GrappleSlot].AbilityId = EAbilityID::IdGrapple;
		M_TPlayerSquadDataHashMap.Add(Type, MoveTemp(WithGrapple));
	};
	AddGrappleSquad(ESquadSubtype::Squad_Ger_SturmPionieren);


	// --------------------------------------------
	// ---------------- Elite Infantry ---------------
	// --------------------------------------------
	SquadData.MaxHealth = EliteInfantryHealth + 100;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyInfantryArmorResistances(
		SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = SlowInfantrySpeed;
	SquadData.MaxAcceleration = SlowInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PanzerGrenadiere_Radixite},
		{ERTSResourceType::Resource_Metal, PanzerGrenadiere_Metal}
	});
	SquadData.Abilities = BasicSquadAbilities;
	SquadData.ExperienceLevels = GetTier2InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.ExperienceWorth = EliteInfantryExp;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Elite;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_PanzerGrenadiere, SquadData);


	SquadData.MaxHealth = CommandoInfantryHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetCommandoInfantryArmorResistances(
		SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = FastInfantrySpeed;
	SquadData.MaxAcceleration = FastInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{
			{ERTSResourceType::Resource_Radixite, SturmKommandos_Radixite},
			{ERTSResourceType::Resource_Metal, SturmKommandos_Metal}
		}
	});
	SquadData.Abilities = BasicSquadAbilities;
	SquadData.ExperienceLevels = GetTier2InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.ExperienceWorth = RTSFunctionLibrary::RoundToNearestMultipleOf(EliteInfantryExp * 1.33, 5);
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Commando;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_SturmKommandos, SquadData);


	SquadData.MaxHealth = EliteInfantryHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyInfantryArmorResistances(
		SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = BasicInfantrySpeed;
	SquadData.MaxAcceleration = BasicInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, LightBringers_Radixite},
		{ERTSResourceType::Resource_Metal, LightBringers_Metal}
	});
	SquadData.Abilities = BasicSquadAbilities;
	SquadData.ExperienceLevels = GetTier2InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.ExperienceWorth = EliteInfantryExp;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Elite;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_LightBringers, SquadData);


	SquadData.MaxHealth = EliteInfantryHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyInfantryArmorResistances(
		SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = BasicInfantrySpeed;
	SquadData.MaxAcceleration = BasicInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, IronStorm_Radixite},
		{ERTSResourceType::Resource_Metal, IronStorm_Metal}
	});
	SquadData.Abilities = BasicSquadAbilities;
	SquadData.ExperienceLevels = GetTier2InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.ExperienceWorth = EliteInfantryExp;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Elite;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_IronStorm, SquadData);

	// Rail Troopers: heavy armour on the scavenger body, slow, anti-tank rail rifles.
	SquadData.MaxHealth = EliteInfantryHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyInfantryArmorResistances(
		SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = SlowInfantrySpeed;
	SquadData.MaxAcceleration = SlowInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, RailTroopers_Radixite},
		{ERTSResourceType::Resource_Metal, RailTroopers_Metal}
	});
	SquadData.Abilities = BasicSquadAbilities;
	SquadData.ExperienceLevels = GetTier2InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.ExperienceWorth = EliteInfantryExp;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Elite;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_RailTroopers, SquadData);

	// Elite Scavengers: the scavenger squad with 33% more health per soldier, STG 44s and Panzerfausts. Same body,
	// speed and resistances as the scavengers; they keep the scavenge and repair buttons.
	SquadData.MaxHealth = EliteScavengersHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicInfantryResistances(SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = BasicInfantrySpeed;
	SquadData.MaxAcceleration = BasicInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, EliteScavengers_Radixite},
		{ERTSResourceType::Resource_Metal, EliteScavengers_Metal}
	});
	SquadData.Abilities = BasicScavengerAbilities;
	SquadData.ExperienceLevels = GetTier2InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.ExperienceWorth = EliteInfantryExp;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Elite;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_EliteScavengers, SquadData);

	// Burrowers (Berlin cellar miners, Docs/Campaign/BerlinBurrowers.md): the Scavenger body and stats; they repair
	// but do not scavenge (the Scavengers stay the harvesters). Their own abilities (tunnel move, listening post,
	// clearing cave-ins) are still open with the owner and fill the free slots later.
	TArray<FUnitAbilityEntry> BurrowerAbilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdPatrol, EAbilityID::IdRetreat,
		EAbilityID::IdSwitchWeapon, EAbilityID::IdNoAbility, EAbilityID::IdRepair, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround,
		EAbilityID::IdPickupItem, EAbilityID::IdEnterCargo, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility,
	});
	SquadData.MaxHealth = BasicInfantryHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicInfantryResistances(SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = BasicInfantrySpeed;
	SquadData.MaxAcceleration = BasicInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Burrowers_Radixite}
	});
	SquadData.Abilities = BurrowerAbilities;
	SquadData.ExperienceWorth = BaseInfantryExp;
	SquadData.ExperienceLevels = GetTier1InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Untrained;
	AddGrappleSquad(ESquadSubtype::Squad_Ger_Burrowers);

	// The Poles of the Warsaw pockets: Jager Trupp stats; the support squad stands its ground like a machine gun crew.
	FSquadData PolishSquadData = SquadData;
	PolishSquadData.Abilities = BasicSquadAbilities;
	PolishSquadData.Cost = FUnitCost({{ERTSResourceType::Resource_Radixite, PolRifles_Radixite}});
	PolishSquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Regular;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Pol_Rifles, PolishSquadData);
	PolishSquadData.Cost = FUnitCost({{ERTSResourceType::Resource_Radixite, PolSupport_Radixite}});
	PolishSquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Hardened;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Pol_Support, PolishSquadData);

	// Red Spine: three light mech walkers on the infantry skeleton, heavy infantry armour, MP46s, normal pace.
	SquadData.MaxHealth = RedSpineWalkerHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyInfantryArmorResistances(
		SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = BasicInfantrySpeed;
	SquadData.MaxAcceleration = BasicInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, RedSpine_Radixite},
		{ERTSResourceType::Resource_Metal, RedSpine_Metal}
	});
	SquadData.Abilities = BasicSquadAbilities;
	SquadData.ExperienceLevels = GetTier2InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.ExperienceWorth = EliteInfantryExp;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Elite;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_RedSpine, SquadData);

	// Fels Krieger: three medium mech walkers (Etasphere07) on the infantry skeleton, heavy infantry armour,
	// Ripper Guns, the slower pace of the heavier infantry.
	SquadData.MaxHealth = FelsKriegerWalkerHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyInfantryArmorResistances(
		SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = SlowInfantrySpeed;
	SquadData.MaxAcceleration = SlowInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, FelsKrieger_Radixite},
		{ERTSResourceType::Resource_Metal, FelsKrieger_Metal}
	});
	SquadData.Abilities = BasicSquadAbilities;
	SquadData.ExperienceLevels = GetTier2InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.ExperienceWorth = EliteInfantryExp;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Elite;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_FelsKrieger, SquadData);

	// --------------------------------------------------
	//                     Rus Infantry
	// --------------------------------------------------

	// --------------------------------------------------
	//                     Basic Rus Infantry
	// --------------------------------------------------

	SquadData.MaxHealth = DeveloperSettings::GameBalance::UnitHealth::HazmatInfantryHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHazmatInfantryResistances(SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = BasicInfantrySpeed;
	SquadData.MaxAcceleration = BasicInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, HazmatEngineersRadixiteCost}
	});
	SquadData.Abilities = BasicSquadAbilities;
	SquadData.ExperienceWorth = HazmatInfantryExp;
	SquadData.ExperienceLevels = GetTier1InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Regular;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_HazmatEngineers, SquadData);
	AddGrappleSquad(ESquadSubtype::Squad_Rus_HazmatBazooka);

	SquadData.MaxHealth = BasicInfantryHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicInfantryResistances(SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = BasicInfantrySpeed;
	SquadData.MaxAcceleration = BasicInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, MosinSquadRadixiteCost}
	});
	SquadData.Abilities = BasicSquadAbilities;
	SquadData.ExperienceWorth = BaseInfantryExp;
	SquadData.ExperienceLevels = GetTier1InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Untrained;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_Mosin, SquadData);

	// Tank crews that bailed out of a wreck (UVehicleCrewEscapeSubsystem): the Mosin squad's health and pace with the
	// plain squad card; not trainable, so the cost only matters to refunds and score screens.
	FSquadData TankCrewSquadData = SquadData;
	// Bailed-out crews can patch up vehicles and buildings, but they have nothing to build with.
	TankCrewSquadData.Abilities = BasicSquadAbilities;
	constexpr int32 CrewRepairCardSlot = 7;
	TankCrewSquadData.Abilities[CrewRepairCardSlot].AbilityId = EAbilityID::IdRepair;
	TankCrewSquadData.ExperienceWorth = BaseInfantryExp;
	TankCrewSquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Untrained;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_TankCrew, TankCrewSquadData);
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_TankCrew, TankCrewSquadData);

	constexpr float ArmoredMosinHealthMultiplier = 1.25f;
	FSquadData ArmoredMosinSquadData = SquadData;
	ArmoredMosinSquadData.MaxHealth *= ArmoredMosinHealthMultiplier;
	ArmoredMosinSquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicInfantryResistances(
		ArmoredMosinSquadData.MaxHealth);
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_ArmoredMosin, ArmoredMosinSquadData);

	InitAllGameSovietAssaultSquadData(SquadData);

	SquadData.MaxHealth = BasicInfantryHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicInfantryResistances(SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = BasicInfantrySpeed;
	SquadData.MaxAcceleration = BasicInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, MosinSquadRadixiteCost}
	});
	SquadData.Abilities = MedicSquadAbilities;
	SquadData.ExperienceWorth = BaseInfantryExp;
	SquadData.ExperienceLevels = GetTier1InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Regular;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_Medic, SquadData);

	SquadData.MaxHealth = BasicInfantryHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicInfantryResistances(SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = BasicInfantrySpeed;
	SquadData.MaxAcceleration = BasicInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PTRS_SquadRadixiteCost}
	});
	SquadData.Abilities = BasicSquadAbilities;
	SquadData.ExperienceWorth = BaseInfantryExp;
	SquadData.ExperienceLevels = GetTier1InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Regular;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_Okhotnik, SquadData);
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_LargePTRS, SquadData);
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_LargeMixBasic, SquadData);


	// --------------------------------------------------
	//                     T2 Rus Infantry
	// --------------------------------------------------
	SquadData.MaxHealth = ArmoredInfantryHealth + 75;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyInfantryArmorResistances(
		SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = SlowInfantrySpeed;
	SquadData.MaxAcceleration = SlowInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, T2RedHammerRadixiteCosts},
		{ERTSResourceType::Resource_Metal, T2RedHammerMetalCosts}
	});
	SquadData.Abilities = BasicSquadAbilities;
	SquadData.ExperienceWorth = ArmoredInfantryExp + 8;
	SquadData.ExperienceLevels = GetTier2InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Veteran;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_RedHammer, SquadData);
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_RedHamerPTRS, SquadData);
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_LargeMixT2, SquadData);

	// uses same armor as T1 hazmat but has more health.
	SquadData.MaxHealth = DeveloperSettings::GameBalance::UnitHealth::HazmatInfantryHealth + 50;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHazmatInfantryResistances(SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = BasicInfantrySpeed;
	SquadData.MaxAcceleration = BasicInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, T2ToxicGuardRadixiteCosts},
	});
	SquadData.ExperienceLevels = GetTier2InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.ExperienceWorth = HazmatInfantryExp;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Veteran;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_ToxicGuard, SquadData);

	// --------------------------------------------
	// --------- Russian Elite Infantry
	// --------------------------------------------

	SquadData.MaxHealth = EliteInfantryHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyInfantryArmorResistances(
		SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = BasicInfantrySpeed;
	SquadData.MaxAcceleration = BasicInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, EliteRusCyborgAtRadixiteCost},
		{ERTSResourceType::Resource_Metal, EliteRusCyborgAtMetalCost}
	});
	SquadData.Abilities = BasicSquadAbilities;
	SquadData.ExperienceLevels = GetTier2InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.ExperienceWorth = EliteInfantryExp;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Elite;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_Kvarc77, SquadData);


	SquadData.MaxHealth = EliteInfantryHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyInfantryArmorResistances(
		SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = BasicInfantrySpeed;
	SquadData.MaxAcceleration = BasicInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, EliteRusCyborgFedrovRadixiteCost},
		{ERTSResourceType::Resource_Metal, EliteRusCyborgFedrovMetalCost}
	});
	SquadData.Abilities = BasicSquadAbilities;
	SquadData.ExperienceLevels = GetTier2InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.ExperienceWorth = EliteInfantryExp;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Elite;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_Tucha12T, SquadData);

	SquadData.MaxHealth = EliteInfantryHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicInfantryResistances(
		SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = BasicInfantrySpeed;
	SquadData.MaxAcceleration = BasicInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, GhostOfStalingradRadixiteCost}
	});
	SquadData.Abilities = BasicSquadAbilities;
	SquadData.ExperienceLevels = GetTier2InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.ExperienceWorth = EliteInfantryExp;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Elite;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_GhostsOfStalingrad, SquadData);

	SquadData.MaxHealth = CommandoInfantryHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyInfantryArmorResistances(
		SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = BasicInfantrySpeed;
	SquadData.MaxAcceleration = BasicInfantryAcceleration;
	SquadData.VisionRadius = InfantryVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, CortextOfficerRadixiteCost},
		{ERTSResourceType::Resource_Metal, CortextOfficerMetalCost}
	});
	SquadData.Abilities = BasicSquadAbilities;
	SquadData.ExperienceLevels = GetTier2InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0;
	SquadData.ExperienceWorth = EliteInfantryExp;
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Commando;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_CortexOfficer, SquadData);

	InitAllGameAntiTankGunTWSquadData();
	InitAllGameMortarTWSquadData();
	InitAllGameFlakTWSquadData();
	InitAllGameArtilleryTWSquadData();
	InitAllGameMachineGunTWSquadData();

	// The Purple Death's creatures clone entries above (PDUnitData.cpp).
	PDUnitData::AddSquads(M_TPlayerSquadDataHashMap);
	M_TEnemySquadDataHashMap = M_TPlayerSquadDataHashMap;
}


void ACPPGameState::InitAllGameSovietAssaultSquadData(const FSquadData& MosinSquadData)
{
	using namespace DeveloperSettings::GameBalance::UnitCosts::InfantryCosts;
	using namespace DeveloperSettings::GameBalance::InfantrySettings;
	constexpr float DyakonovHealthMultiplier = 1.25f;
	constexpr float AssaultHealthMultiplier = 1.33f;

	FSquadData DyakonovSquadData = MosinSquadData;
	DyakonovSquadData.MaxHealth = MosinSquadData.MaxHealth * DyakonovHealthMultiplier;
	DyakonovSquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicInfantryResistances(
		DyakonovSquadData.MaxHealth);
	DyakonovSquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, DyakonovSquadRadixiteCost}
	});
	DyakonovSquadData.StressTolerance = StressTolerance::Regular;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_Dyakonov, DyakonovSquadData);

	FSquadData KorovinSquadData = MosinSquadData;
	KorovinSquadData.MaxHealth = MosinSquadData.MaxHealth * AssaultHealthMultiplier;
	KorovinSquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyInfantryArmorResistances(
		KorovinSquadData.MaxHealth);
	KorovinSquadData.MaxWalkSpeedCms = SlowInfantrySpeed;
	KorovinSquadData.MaxAcceleration = SlowInfantryAcceleration;
	KorovinSquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, KorovinAssaultSquadRadixiteCost},
		{ERTSResourceType::Resource_Metal, KorovinAssaultSquadMetalCost}
	});
	KorovinSquadData.ExperienceWorth = DeveloperSettings::GameBalance::Experience::ArmoredInfantryExp;
	KorovinSquadData.StressTolerance = StressTolerance::Hardened;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_KorovinAssault, KorovinSquadData);

	FSquadData ROKS3PPSHSquadData = MosinSquadData;
	ROKS3PPSHSquadData.MaxHealth = MosinSquadData.MaxHealth * AssaultHealthMultiplier;
	ROKS3PPSHSquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicInfantryResistances(
		ROKS3PPSHSquadData.MaxHealth);
	ROKS3PPSHSquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, ROKS3PPSHSquadRadixiteCost}
	});
	ROKS3PPSHSquadData.StressTolerance = StressTolerance::Regular;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_ROKS3_PPSH, ROKS3PPSHSquadData);
}

void ACPPGameState::InitAllGameAntiTankGunTWSquadData()
{
	using namespace DeveloperSettings::GameBalance::UnitHealth;
	using namespace DeveloperSettings::GameBalance::UnitCosts::TeamWeapons;
	using namespace DeveloperSettings::GameBalance::UnitCosts::InfantryCosts;
	using namespace DeveloperSettings::GameBalance::VisionRadii::UnitVision;
	using namespace DeveloperSettings::GameBalance::Experience;
	using DeveloperSettings::GameBalance::InfantrySettings::SlowInfantrySpeed;
	using DeveloperSettings::GameBalance::InfantrySettings::SlowInfantryAcceleration;

	const TArray<FUnitAbilityEntry> TeamWeaponAbilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdDigIn, EAbilityID::IdRotateTowards, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround, EAbilityID::IdTowActor, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility
	});

	FSquadData SquadData;
	SquadData.MaxHealth = ArmoredInfantryHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyInfantryArmorResistances(
		SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = SlowInfantrySpeed;
	SquadData.MaxAcceleration = SlowInfantryAcceleration;
	SquadData.VisionRadius = AntiTankGunTeamWeaponVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PaK38_Radixite},
		{ERTSResourceType::Resource_Metal, PaK38_Metal}
	});
	SquadData.Abilities = TeamWeaponAbilities;
	SquadData.ExperienceWorth = ArmoredInfantryExp;
	SquadData.ExperienceLevels = GetTier2InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0f;

	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Veteran;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_PaK38, SquadData);
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Rus53K_45mm_Radixite},
		{ERTSResourceType::Resource_Metal, Rus53K_45mm_Metal}
	});
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_53K_45MM, SquadData);
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, PaK40_Radixite},
		{ERTSResourceType::Resource_Metal, PaK40_Metal}
	});
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Veteran;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_PaK40, SquadData);
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_Zis_57MM, SquadData);
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_Zis_76MM, SquadData);
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, RusBS3_100mm_Radixite},
		{ERTSResourceType::Resource_Metal, RusBS3_100mm_Metal}
	});
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_BS3_100MM, SquadData);
}

void ACPPGameState::InitAllGameMortarTWSquadData()
{
	using namespace DeveloperSettings::GameBalance::UnitHealth;
	using namespace DeveloperSettings::GameBalance::UnitCosts::TeamWeapons;
	using namespace DeveloperSettings::GameBalance::UnitCosts::InfantryCosts;
	using namespace DeveloperSettings::GameBalance::VisionRadii::UnitVision;
	using namespace DeveloperSettings::GameBalance::Experience;
	using DeveloperSettings::GameBalance::InfantrySettings::SlowInfantrySpeed;
	using DeveloperSettings::GameBalance::InfantrySettings::SlowInfantryAcceleration;

	const TArray<FUnitAbilityEntry> TeamWeaponAbilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdDigIn, EAbilityID::IdRotateTowards, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround, EAbilityID::IdTowActor, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility
	});

	FSquadData SquadData;
	SquadData.MaxHealth = BasicInfantryHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicInfantryResistances(SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = SlowInfantrySpeed;
	SquadData.MaxAcceleration = SlowInfantryAcceleration;
	SquadData.VisionRadius = MortarTeamWeaponVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, GrW42_80mm_Radixite},
		{ERTSResourceType::Resource_Metal, GrW42_80mm_Metal}
	});
	SquadData.Abilities = TeamWeaponAbilities;
	SquadData.ExperienceWorth = BaseInfantryExp;
	SquadData.ExperienceLevels = GetTier1InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0f;

	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Regular;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_GrW42_80mm, SquadData);
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, RusMortar_Radixite},
		{ERTSResourceType::Resource_Metal, RusMortar_Metal}
	});
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_80mm_Mortar, SquadData);
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_120mm_Mortar, SquadData);
}

void ACPPGameState::InitAllGameFlakTWSquadData()
{
	using namespace DeveloperSettings::GameBalance::UnitHealth;
	using namespace DeveloperSettings::GameBalance::UnitCosts::TeamWeapons;
	using namespace DeveloperSettings::GameBalance::UnitCosts::InfantryCosts;
	using namespace DeveloperSettings::GameBalance::VisionRadii::UnitVision;
	using namespace DeveloperSettings::GameBalance::Experience;
	using DeveloperSettings::GameBalance::InfantrySettings::SlowInfantrySpeed;
	using DeveloperSettings::GameBalance::InfantrySettings::SlowInfantryAcceleration;

	const TArray<FUnitAbilityEntry> TeamWeaponAbilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdDigIn, EAbilityID::IdRotateTowards, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround, EAbilityID::IdTowActor, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility
	});

	FSquadData SquadData;
	SquadData.MaxHealth = ArmoredInfantryHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyInfantryArmorResistances(
		SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = SlowInfantrySpeed;
	SquadData.MaxAcceleration = SlowInfantryAcceleration;
	SquadData.VisionRadius = FlakTeamWeaponVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Flak37mm_Radixite},
		{ERTSResourceType::Resource_Metal, Flak37mm_Metal}
	});
	SquadData.Abilities = TeamWeaponAbilities;
	SquadData.ExperienceWorth = ArmoredInfantryExp;
	SquadData.ExperienceLevels = GetTier2InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0f;

	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Veteran;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_37mmFlak, SquadData);
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Flak88mm_Radixite},
		{ERTSResourceType::Resource_Metal, Flak88mm_Metal}
	});
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Veteran;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_88mmFlak, SquadData);
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_KS30_130MM, SquadData);
	// The Bofors has no wheels: its crew lifts and carries it, so there is nothing for a truck to hook.
	SquadData.Abilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdDigIn, EAbilityID::IdRotateTowards, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility
	});
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_Bofors, SquadData);
}

void ACPPGameState::InitAllGameArtilleryTWSquadData()
{
	using namespace DeveloperSettings::GameBalance::UnitHealth;
	using namespace DeveloperSettings::GameBalance::UnitCosts::TeamWeapons;
	using namespace DeveloperSettings::GameBalance::UnitCosts::InfantryCosts;
	using namespace DeveloperSettings::GameBalance::VisionRadii::UnitVision;
	using namespace DeveloperSettings::GameBalance::Experience;
	using DeveloperSettings::GameBalance::InfantrySettings::SlowInfantrySpeed;
	using DeveloperSettings::GameBalance::InfantrySettings::SlowInfantryAcceleration;

	const TArray<FUnitAbilityEntry> TeamWeaponAbilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdDigIn, EAbilityID::IdRotateTowards, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround, EAbilityID::IdTowActor, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility
	});

	FSquadData SquadData;
	SquadData.MaxHealth = ArmoredInfantryHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIHeavyInfantryArmorResistances(
		SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = SlowInfantrySpeed;
	SquadData.MaxAcceleration = SlowInfantryAcceleration;
	SquadData.VisionRadius = ArtilleryTeamWeaponVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, LefH18_Radixite},
		{ERTSResourceType::Resource_Metal, LefH18_Metal}
	});
	SquadData.Abilities = TeamWeaponAbilities;
	SquadData.ExperienceWorth = EliteInfantryExp;
	SquadData.ExperienceLevels = GetTier2InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0f;

	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Veteran;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_LefH18, SquadData);

	FSquadData MorserSquadData = SquadData;
	MorserSquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Morser210mm_Radixite},
		{ERTSResourceType::Resource_Metal, Morser210mm_Metal}
	});
	MorserSquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Veteran;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_210MM_Morser, MorserSquadData);

	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, SFH18_150mm_Radixite},
		{ERTSResourceType::Resource_Metal, SFH18_150mm_Metal}
	});
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Veteran;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_SFH18_150mm, SquadData);
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, Nebelwerfer_Radixite},
		{ERTSResourceType::Resource_Metal, Nebelwerfer_Metal}
	});
	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Veteran;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_Nebelwerfer, SquadData);
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_M1938_122mm, SquadData);

	FSquadData B4SquadData = SquadData;
	B4SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, RusB4_203mm_Radixite},
		{ERTSResourceType::Resource_Metal, RusB4_203mm_Metal}
	});
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_B4_203mm, B4SquadData);

	FSquadData ML20SquadData = B4SquadData;
	ML20SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, RusML20_152mm_Radixite},
		{ERTSResourceType::Resource_Metal, RusML20_152mm_Metal}
	});
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_ML20_152mm, ML20SquadData);
}

void ACPPGameState::InitAllGameMachineGunTWSquadData()
{
	using namespace DeveloperSettings::GameBalance::UnitHealth;
	using namespace DeveloperSettings::GameBalance::UnitCosts::TeamWeapons;
	using namespace DeveloperSettings::GameBalance::UnitCosts::InfantryCosts;
	using namespace DeveloperSettings::GameBalance::VisionRadii::UnitVision;
	using namespace DeveloperSettings::GameBalance::Experience;
	using DeveloperSettings::GameBalance::InfantrySettings::BasicInfantrySpeed;
	using DeveloperSettings::GameBalance::InfantrySettings::BasicInfantryAcceleration;

	const TArray<FUnitAbilityEntry> TeamWeaponAbilities = FAbilityHelpers::ConvertAbilityIdsToEntries({
		EAbilityID::IdAttack, EAbilityID::IdMove, EAbilityID::IdStop, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdDigIn, EAbilityID::IdRotateTowards, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdAttackGround, EAbilityID::IdTowActor, EAbilityID::IdNoAbility, EAbilityID::IdNoAbility,
		EAbilityID::IdNoAbility, EAbilityID::IdNoAbility
	});

	FSquadData SquadData;
	SquadData.MaxHealth = BasicInfantryHealth;
	SquadData.ResistancesAndDamageMlt = FUnitResistanceDataHelpers::GetIBasicInfantryResistances(SquadData.MaxHealth);
	SquadData.MaxWalkSpeedCms = BasicInfantrySpeed;
	SquadData.MaxAcceleration = BasicInfantryAcceleration;
	SquadData.VisionRadius = MachineGunTeamWeaponVisionRadius;
	SquadData.Cost = FUnitCost({
		{ERTSResourceType::Resource_Radixite, LmgSquad_Radixite}
	});
	SquadData.Abilities = TeamWeaponAbilities;
	SquadData.ExperienceWorth = BaseInfantryExp;
	SquadData.ExperienceLevels = GetTier1InfantryExpLevels();
	SquadData.ExperienceMultiplier = 1.0f;

	SquadData.StressTolerance = DeveloperSettings::GameBalance::InfantrySettings::StressTolerance::Hardened;
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Ger_LMGSquad, SquadData);
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_Maxim, SquadData);
	M_TPlayerSquadDataHashMap.Add(ESquadSubtype::Squad_Rus_DShK, SquadData);
}

void ACPPGameState::NotifyPlayerGameSettingsLoaded()
{
	// Get player controller of player one.
	const UWorld* World = GetWorld();
	if (IsValid(World) && IsValid(M_RTSGameSettings))
	{
		APlayerController* PlayerController = UGameplayStatics::GetPlayerController(World, 0);
		if (IsValid(PlayerController))
		{
			if (ACPPController* RTSController = Cast<ACPPController>(PlayerController))
			{
				RTSController->OnRTSGameSettingsLoaded(M_RTSGameSettings);
			}
			else
			{
				RTSFunctionLibrary::ReportFailedCastError(
					"PlayerController",
					"ACPPController",
					"ACPPGameState::NotifyPlayerGameSettingsLoaded");
			}
		}
		else
		{
			RTSFunctionLibrary::ReportError("player controller not found for player 0");
		}
	}
}

void ACPPGameState::InitializeSmallArmsProjectileManager()
{
	UWorld* World = GetWorld();
	if (not IsValid(ProjectileManagerClass) || not IsValid(World))
	{
		RTSFunctionLibrary::ReportError("ProjectileManagerClass is not valid or Invalid world"
			"\n In ACPPGameState::InitializeSmallArmsProjectileManager");
		return;
	}
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	M_ProjectileManagerCallbacks.ProjectileManager = World->SpawnActor<ASmallArmsProjectileManager>(
		ProjectileManagerClass, FVector::ZeroVector, FRotator::ZeroRotator,
		SpawnParams);
	if (not IsValid(M_ProjectileManagerCallbacks.ProjectileManager))
	{
		RTSFunctionLibrary::ReportError("attempted but failed to spawn projectile manager of class: + "
			+ ProjectileManagerClass->GetName() + " in ACPPGameState::InitializeSmallArmsProjectileManager");
		return;
	}
	// Notify any weapon that was waiting that the projectile manager is loaded.
	M_ProjectileManagerCallbacks.OnProjectileManagerLoaded.Broadcast(M_ProjectileManagerCallbacks.ProjectileManager);
	M_ProjectileManagerCallbacks.OnProjectileManagerLoaded.Clear();
}

void ACPPGameState::InitializeWeaponVFXSettings()
{
	GLOBAL_RefreshShellColorsFromSettings();
}

void ACPPGameState::BeginPlay_InitVeterancyFXCache()
{
	const UVeterancyFXSettings* VeterancyFXSettings = UVeterancyFXSettings::Get();
	if (not IsValid(VeterancyFXSettings))
	{
		RTSFunctionLibrary::ReportError(
			"VeterancyFXSettings is invalid in ACPPGameState::BeginPlay_InitVeterancyFXCache.");
		return;
	}

	M_VeterancyNiagaraSystem = VeterancyFXSettings->M_VeterancyNiagaraSystem.LoadSynchronous();
	if (not IsValid(M_VeterancyNiagaraSystem))
	{
		RTSFunctionLibrary::ReportError("M_VeterancyNiagaraSystem is not set in project settings.");
	}

	// The sound is set up also without the effect, and the effect plays also without the sound.
	BeginPlay_InitVeterancySound(*VeterancyFXSettings);
}

void ACPPGameState::BeginPlay_InitVeterancySound(const UVeterancyFXSettings& VeterancyFXSettings)
{
	USoundBase* VeterancySound = VeterancyFXSettings.M_VeterancySound.LoadSynchronous();
	if (not IsValid(VeterancySound))
	{
		RTSFunctionLibrary::ReportError("M_VeterancySound is not set in project settings.");
		return;
	}

	M_VeterancyAudioComponent = NewObject<UAudioComponent>(this, TEXT("M_VeterancyAudioComponent"));
	if (not GetIsValidVeterancyAudioComponent())
	{
		return;
	}

	M_VeterancyAudioComponent->SetAutoActivate(false);
	M_VeterancyAudioComponent->SetSound(VeterancySound);
	M_VeterancyAudioComponent->SetAbsolute(true, true, true);

	USoundAttenuation* SoundAttenuation = VeterancyFXSettings.M_VeterancySoundAttenuation.LoadSynchronous();
	if (IsValid(SoundAttenuation))
	{
		M_VeterancyAudioComponent->AttenuationSettings = SoundAttenuation;
	}

	USoundConcurrency* SoundConcurrency = VeterancyFXSettings.M_VeterancySoundConcurrency.LoadSynchronous();
	if (IsValid(SoundConcurrency))
	{
		M_VeterancyAudioComponent->ConcurrencySet.Reset();
		M_VeterancyAudioComponent->ConcurrencySet.Add(SoundConcurrency);
	}

	M_VeterancyAudioComponent->RegisterComponent();
	StopVeterancySound();
}

void ACPPGameState::PlayVeterancyFX(const FVector& VeterancyWorldLocation, const bool bIsPlayerOneOwnedUnit)
{
	if (not bIsPlayerOneOwnedUnit)
	{
		return;
	}

	const UVeterancyFXSettings* VeterancyFXSettings = UVeterancyFXSettings::Get();
	if (not IsValid(VeterancyFXSettings))
	{
		RTSFunctionLibrary::ReportError("VeterancyFXSettings is invalid in ACPPGameState::PlayVeterancyFX.");
		return;
	}

	const float ActiveDuration = VeterancyFXSettings->M_VeterancyFXActiveDuration;
	PlayPooledVeterancyNiagara(VeterancyWorldLocation, ActiveDuration);
	PlayVeterancySound(VeterancyWorldLocation, ActiveDuration);
}

void ACPPGameState::PlayPooledVeterancyNiagara(const FVector& VeterancyWorldLocation, const float ActiveDuration)
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || not GetIsValidVeterancyNiagaraSystem())
	{
		return;
	}

	// Manual release: the effect is handed back after its active duration, also when its system loops.
	constexpr bool bAutoDestroy = false;
	constexpr bool bAutoActivate = true;
	UNiagaraComponent* VeterancyNiagaraComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
		World,
		M_VeterancyNiagaraSystem,
		VeterancyWorldLocation,
		FRotator::ZeroRotator,
		FVector::OneVector,
		bAutoDestroy,
		bAutoActivate,
		ENCPoolMethod::ManualRelease
	);
	if (not IsValid(VeterancyNiagaraComponent))
	{
		// Nothing is made where nothing can be drawn (a dedicated server, a run without a renderer).
		return;
	}

	M_ActiveVeterancyNiagaraComponents.Add(VeterancyNiagaraComponent);

	TWeakObjectPtr<ACPPGameState> WeakThis(this);
	TWeakObjectPtr<UNiagaraComponent> WeakVeterancyNiagaraComponent(VeterancyNiagaraComponent);
	FTimerDelegate ReleaseDelegate;
	ReleaseDelegate.BindLambda([WeakThis, WeakVeterancyNiagaraComponent]()
	{
		if (not WeakThis.IsValid())
		{
			return;
		}

		WeakThis->ReleaseVeterancyNiagaraComponent(WeakVeterancyNiagaraComponent.Get());
	});
	FTimerHandle ReleaseTimerHandle;
	World->GetTimerManager().SetTimer(ReleaseTimerHandle, ReleaseDelegate, ActiveDuration, false);
}

void ACPPGameState::ReleaseVeterancyNiagaraComponent(UNiagaraComponent* VeterancyNiagaraComponent)
{
	if (not IsValid(VeterancyNiagaraComponent))
	{
		// Destroyed by someone else; drop what is left of it in the list.
		M_ActiveVeterancyNiagaraComponents.RemoveAllSwap([](const TObjectPtr<UNiagaraComponent>& ActiveComponent)
		{
			return not IsValid(ActiveComponent);
		});
		return;
	}

	M_ActiveVeterancyNiagaraComponents.RemoveSingleSwap(VeterancyNiagaraComponent);

	// Stops the emitters; the pool takes the component back when its last particles are gone.
	VeterancyNiagaraComponent->ReleaseToPool();
}

void ACPPGameState::StopVeterancySound()
{
	if (not GetIsValidVeterancyAudioComponent())
	{
		return;
	}

	M_VeterancyAudioComponent->Stop();
	M_VeterancyAudioComponent->SetPaused(false);
}

void ACPPGameState::PlayVeterancySound(const FVector& VeterancyWorldLocation, const float ActiveDuration)
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || not GetIsValidVeterancyAudioComponent())
	{
		return;
	}

	World->GetTimerManager().ClearTimer(M_VeterancySoundStopTimerHandle);
	StopVeterancySound();
	M_VeterancyAudioComponent->SetWorldLocation(VeterancyWorldLocation);
	M_VeterancyAudioComponent->Play(0.f);

	TWeakObjectPtr<ACPPGameState> WeakThis(this);
	FTimerDelegate TimerDelegate;
	TimerDelegate.BindLambda([WeakThis]()
	{
		if (not WeakThis.IsValid())
		{
			return;
		}

		WeakThis->StopVeterancySound();
	});
	World->GetTimerManager().SetTimer(M_VeterancySoundStopTimerHandle, TimerDelegate, ActiveDuration, false);
}

bool ACPPGameState::GetIsValidVeterancyNiagaraSystem() const
{
	if (IsValid(M_VeterancyNiagaraSystem))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_VeterancyNiagaraSystem",
		"GetIsValidVeterancyNiagaraSystem",
		this
	);
	return false;
}

bool ACPPGameState::GetIsValidVeterancyAudioComponent() const
{
	if (IsValid(M_VeterancyAudioComponent))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_VeterancyAudioComponent",
		"GetIsValidVeterancyAudioComponent",
		this
	);
	return false;
}
