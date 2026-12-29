// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.


#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Subsystems/FireSubsystem/FRTSFireEffectParams.h"
#include "RTS_Survival/CardSystem/ERTSCard/ERTSCard.h"
#include "RTS_Survival/Game/GameState/GameDecalManager/GameDecalManager.h"
#include "RTS_Survival/Game/RTSGameInstance/GameInstPreGameLaunchRequest/RTSPreGameLaunchRequest.h"
#include "RTS_Survival/GameUI/MiniMap/CustomIcons/MinimapIconTypes.h"
#include "RTS_Survival/Resources/ResourceSceneSetup/ResourceSceneSetup.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/VehicleModules/VehicleModuleTypes.h"
#include "RTS_Survival/UnitData/AircraftData.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTSBlueprintFunctionLibrary.generated.h"


class ANomadicVehicle;
enum class EVeterancyIconSet : uint8;
class AMissionManager;
enum class ERTSRadiusType : uint8;
enum class ERTSDamageType : uint8;
enum class ERTSFireType : uint8;
class UPlayerPortraitManager;
class UNavigationPath;
struct FTrainingOption;
enum class ERTSProgressBarType : uint8;
struct FRTSVerticalAnimTextSettings;
class AActor;
class ABuildingExpansion;
class ATankMaster;
enum class ERTSArchiveItem : uint8;
class UMainGameUI;
class ACPPController;
enum class ENomadicLayoutBuildingType : uint8;
enum class ERTSCardRarity : uint8;
enum class ERTSCard : uint8;
struct FBxpData;
struct FSquadData;
struct FNomadicData;
struct FTankData;
enum class ETechnology : uint8;
enum class ERTSInfantryBalanceSetting : uint8;
enum class EGameBalanceHealthTypes : uint8;
enum class EWeaponName : uint32;
enum class EAbilityID : uint8;
enum class EBuildingExpansionType : uint8;
enum class ENomadicSubtype : uint8;

USTRUCT(BlueprintType)
struct FHeAmmoProperties
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly)
	float ArmorPenNegPercentage = 100 - DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt * 100;
	UPROPERTY(BlueprintReadOnly)
	float TNTExplosiveGramsPercentage = DeveloperSettings::GameBalance::Weapons::Projectiles::HE_TNTExplosiveGramsMlt *
		100 - 100;
	UPROPERTY(BlueprintReadOnly)
	float DamagePercentage = DeveloperSettings::GameBalance::Weapons::Projectiles::HE_DamageMlt * 100 - 100;
	UPROPERTY(BlueprintReadOnly)
	float ShrapnelDamagePercentage = DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelDamageMlt * 100 -
		100;
	UPROPERTY(BlueprintReadOnly)
	float ShrapnelRangePercentage = DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelRangeMlt * 100 -
		100;
	UPROPERTY(BlueprintReadOnly)
	float ShrapnelPenPercentage = DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelPenMlt * 100 - 100;
};

USTRUCT(BlueprintType)
struct FAPCRAmmoProperties
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly)
	float ArmorPenPercentage = DeveloperSettings::GameBalance::Weapons::Projectiles::APCR_ArmorPenMlt * 100 - 100;
	UPROPERTY(BlueprintReadOnly)
	float DamageNegPercentage = 100 - DeveloperSettings::GameBalance::Weapons::Projectiles::APCR_DamageMlt * 100;
	UPROPERTY(BlueprintReadOnly)
	bool bHasNoHeFiller = true;
};

USTRUCT(BlueprintType)
struct FHeatAmmoProperties
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	float ArmorPenPercentage = DeveloperSettings::GameBalance::Weapons::Projectiles::HEAT_ArmorPenMlt * 100 - 100;
	UPROPERTY(BlueprintReadOnly)
	bool bArmorPenIsSameAtAllRanges = true;
};

USTRUCT(BlueprintType)
struct FAPHEBCAmmoProperties
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly)
	float PercentageDecreaseMaxMinArmorPen =
		DeveloperSettings::GameBalance::Weapons::Projectiles::APHEBC_ArmorPenLerpFactor * 100;
};

/** @brief Provides shared gameplay conversions and lookups to Blueprint graphs. */
UCLASS()
class URTSBlueprintFunctionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// --- Damage actors
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Subtypes")
	static void ApplyRTSDamage(AActor* ActorToDamage, ERTSDamageType DamageType, float DamageAmount);
	// ------------------------------------------------------------
	// --------- RTS Card System ------------ ------
	// ------------------------------------------------------------
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "RTSCard")
	static FString BP_GetRTSCardAsString(const ERTSCard Card);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "RTSCard")
	static FString BP_GetNomadicBuildingLayoutTypeString(const ENomadicLayoutBuildingType Type);

	// ------------------------------------------------------------
	//  -------------- Sub types string translations --------------
	// ------------------------------------------------------------

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Subtypes")
	static FString BP_GetTrainingOptionDisplayName(const FTrainingOption TrainingOption);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Subtypes")
	static FString BP_GetNomadicSubtypeString(const ENomadicSubtype NomadicSubtype);

	// FName because EWeaponName is uint32 and so cannot be used by Blueprints.
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Get weapon enum string")
	static FString BP_GetWeaponEnumAsString(const FName WeaponName);

	// Options for meta=(GetOptions="RTSBlueprintFunctionLibrary.GetWeaponNameOptions") on FName weapon fields.
	UFUNCTION()
	static TArray<FName> GetWeaponNameOptions();

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "BuildingExpansionType")
	static FString BP_GetBxpTypeString(const EBuildingExpansionType BuildingExpansionType);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "BuildingExpansionType")
	static FString BP_GetBxpDisplayNameString(const EBuildingExpansionType BuildingExpansionType);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "TankSubtype")
	static FString BP_GetTankSubtypeString(ETankSubtype TankSubtype);

	UFUNCTION(BlueprintCallable, BlueprintPure, NotBlueprintable, Category = "TankSubtype")
	static EVehicleModuleProfile BP_GetVehicleModuleProfileForTankSubtype(ETankSubtype TankSubtype);

	/**
	 * @brief Feeds UArmorCalculation::SetupMountedModules in the tank Blueprints' module setup.
	 * @param TankSubtype Vehicle type.
	 * @return Hull positions of its transmission and fuel tanks; all Unspecified for types without them.
	 */
	UFUNCTION(BlueprintCallable, BlueprintPure, NotBlueprintable, Category = "TankSubtype")
	static FVehicleModuleMountLayout BP_GetVehicleModuleMountLayoutForTankSubtype(ETankSubtype TankSubtype);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "AircraftSubtype")
	static FString BP_GetAircraftSubtypeString(EAircraftSubtype AircraftSubtype);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "SquadSubtype")
	static FString BP_GetSquadSubtypeString(ESquadSubtype SquadSubtype);

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category = "TankSubtype")
	static uint8 BP_GetTankSubtypeRawValue(const ETankSubtype TankSubtype);

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category = "TankSubtype")
	static uint8 BP_GetNomadicSubtypeRawValue(const ENomadicSubtype NomadicSubtype);

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category = "SquadSubtype")
	static uint8 BP_GetSquadSubtypeRawValue(const ESquadSubtype SquadSubtype);

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category = "BuildingExpansionType")
	static uint8 BP_GetBxpTypeRawValue(const EBuildingExpansionType BuildingExpansionType);

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category = "ArchiveItem")
	static FName BP_GetArchiveItemName(const ERTSArchiveItem ArchiveItem);

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	static UPlayerPortraitManager* BP_GetPlayerPortraitManager(const UObject* WorldContextObject);
	
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	static ERTSFaction GetPlayerFactionFromGameInst(const UObject* WorldContextObject);


	/** 
	 * Ensures that every `<Text_Armor>-</>` tag (after the first) is preceded by an empty line.
	 */
	UFUNCTION(BlueprintCallable, BlueprintPure, NotBlueprintable, Category="Utilities|Text")
	static FText BP_FixArmorTagSpacing(const FText& SourceText);

	/**
	 * @brief Appends two navigation results into one path so AI can continue movement without recalculating
	 * the already known sections.
	 * @param WorldContextObject Context used as outer for the created navigation path object.
	 * @param PathA First path section to keep at the front.
	 * @param PathB Second path section appended after PathA.
	 * @return A new UNavigationPath containing merged points, or nullptr when inputs are invalid.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Utilities|Navigation", meta=(WorldContext="WorldContextObject"))
	static UNavigationPath* BP_CombineNavigationPath(UObject* WorldContextObject, const UNavigationPath* PathA,
	                                                 const UNavigationPath* PathB);

	// ------------------------------------------------------------
	// ------------ Tech Tree and Abilities string translations ------------
	// ------------------------------------------------------------

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "TechTree")
	static FString BP_GetTechString(const ETechnology Tech);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "TechTree")
	static FString BP_GetTechDisplayNameString(const ETechnology Tech);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "TrainingOptions")
	static FString BP_GetAbilityIDString(const EAbilityID AbilityID);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "TrainingOptions")
	static FString BP_GetWeaponDisplayNameString(const FName WeaponName);

	UFUNCTION(BlueprintCallable, BlueprintPure, NotBlueprintable, Category="GameBalance")
	static float BP_GetHealthGameBalanceValue(const EGameBalanceHealthTypes HealthType);

	UFUNCTION(BlueprintCallable, BlueprintPure, NotBlueprintable, Category="GameBalance")
	static float BP_GetInfantryGameBalanceValue(const ERTSInfantryBalanceSetting InfantryBalanceSetting);
	
	UFUNCTION(BlueprintCallable, BlueprintPure, NotBlueprintable, Category="Veterancy")
	static FString BP_GetVeterancyIconSetAsString(const EVeterancyIconSet IconSet) ;

	// ------------------------------------------------------------
	// --------------- Ammo Properties ----------------------------
	// ------------------------------------------------------------

	UFUNCTION(BlueprintCallable, BlueprintPure, NotBlueprintable, Category="GameBalance")
	static FHeAmmoProperties BP_GetHeAmmoProperties() { return FHeAmmoProperties(); };

	UFUNCTION(BlueprintCallable, BlueprintPure, NotBlueprintable, Category="GameBalance")
	static FAPCRAmmoProperties BP_GetAPCRAmmoProperties() { return FAPCRAmmoProperties(); };

	UFUNCTION(BlueprintCallable, BlueprintPure, NotBlueprintable, Category="GameBalance")
	static FHeatAmmoProperties BP_GetHeatAmmoProperties() { return FHeatAmmoProperties(); };

	UFUNCTION(blueprintCallable, BlueprintPure, NotBlueprintable, Category="GameBalance")
	static FAPHEBCAmmoProperties BP_GetAPHEBCAmmoProperties() { return FAPHEBCAmmoProperties(); };

	//
	// ---------------------- Unit Data ----------------------
	//
	UFUNCTION(BlueprintCallable, BlueprintPure, NotBlueprintable, Category="UnitData")
	static FTankData BP_GetTankDataOfPlayer(const int32 PlayerOwningTank, const ETankSubtype TankSubtype,
	                                        UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, BlueprintPure, NotBlueprintable, Category="UnitData")
	static FNomadicData BP_GetNomadicDataOfPlayer(const int32 PlayerOwningNomadic, const ENomadicSubtype NomadicSubtype,
	                                              UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, BlueprintPure, NotBlueprintable, Category="UnitData")
	static FSquadData BP_GetSquadDataOfPlayer(const int32 PlayerOwningSquad, const ESquadSubtype SquadSubtype,
	                                          UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, BlueprintPure, NotBlueprintable, Category="UnitData")
	static FBxpData BP_GetPlayerBxpData(const EBuildingExpansionType BxpType, UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, BlueprintPure, NotBlueprintable, Category="UnitData")
	static FAircraftData BP_GetAircraftDataOfPlayer(const int32 PlayerOwningAircraft,
	                                                const EAircraftSubtype AircraftSubtype,
	                                                UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="UnitData")
	static void BP_DebugNomadicData(const FNomadicData NomadicData);


	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="UnitData")
	static float GetDestroyedTankHealth(UObject* WorldContextObject, ETankSubtype TankSubtype);

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="UnitData")
	static float GetDestroyedTankVehiclePartsRewardAndScavTime(UObject* WorldContextObject, ETankSubtype TankSubtype,
	                                                           float& TimeToScavenge);

	/**
	 * @brief Uses team weapon costs to compute scav rewards and duration for destroyed variants.
	 * @param WorldContextObject Context used to access the game state.
	 * @param SquadSubtype Team weapon squad subtype whose costs are used.
	 * @param OutMetalReward Scavenge reward in metal after destroyed-team-weapon multiplier.
	 * @param OutVehiclePartsReward Scavenge reward in vehicle parts after multiplier.
	 * @param OutRadixiteReward Scavenge reward in radixite when team weapon has no metal or vehicle parts cost.
	 * @param TimeToScavenge Final scavenging time scaled by total reward amount.
	 * @return Sum of the computed rewards.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="UnitData")
	static float GetDestroyedTeamWeaponRewardAndScavTime(
		UObject* WorldContextObject,
		ESquadSubtype SquadSubtype,
		float& OutMetalReward,
		float& OutVehiclePartsReward,
		float& OutRadixiteReward,
		float& TimeToScavenge);

	/**
	 * @brief Uses nomadic building costs to compute scavenge rewards with per-resource downscaling.
	 * @param WorldContextObject Context used to access the game state.
	 * @param NomadicSubtype Nomadic subtype whose build costs are used as the reward source.
	 * @param OutMetalReward Scavenge reward in metal after nomadic-metal multiplier.
	 * @param OutRadixiteReward Scavenge reward in radixite after nomadic-radixite multiplier.
	 * @param TimeToScavenge Final scavenging time scaled by total reward amount.
	 * @return Sum of metal and radixite rewards.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="UnitData")
	static float GetDestroyedNomadicRewardAndScavTime(
		UObject* WorldContextObject,
		ENomadicSubtype NomadicSubtype,
		float& OutMetalReward,
		float& OutRadixiteReward,
		float& TimeToScavenge);


	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="RTSDecal")
	static void RTSSpawnDecal(const UObject* WorldContextObject,
	                          const ERTS_DecalType DecalType,
	                          const FVector& SpawnLocation,
	                          const FVector2D& MinMaxSize, const float LifeTime, const FVector2D& MinMaxXYOffset);


	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="WorldSubsystem|ExplosionManager")
	static void RTSSpawnExplosionAtLocation(
		const UObject* WorldContextObject,
		const ERTS_ExplosionType ExplosionType,
		const FVector& SpawnLocation,
		const bool bPlaySound,
		const float Delay);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="WorldSubsystem|ExplosionManager")
	static void RTSSpawnExplosionAtRandomSocket(
		const UObject* WorldContextObject,
		const ERTS_ExplosionType ExplosionType,
		UMeshComponent* MeshComp,
		const bool bPlaySound,
		const float Delay);


	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="WorldSubsystem|ExplosionManager")
	static void RTSSpawnExplosionAtRandomSocketContaining(
		const UObject* WorldContextObject,
		const ERTS_ExplosionType ExplosionType,
		UMeshComponent* MeshComp,
		const FString StringToContain,
		const bool bPlaySound,
		const float Delay);

	/**
	 * @brief Wrapper so designers can spawn pooled fire without directly resolving the world subsystem.
	 * @param WorldContextObject Object whose world owns the fire subsystem.
	 * @param FireType Fire pool to use.
	 * @param LifeTimeSeconds Duration before recycling; nonpositive values require manual stopping.
	 * @param Location World location for the fire.
	 * @param Scale Component world scale.
	 * @param EffectParams Niagara scale and color multipliers for this activation.
	 * @return Handle used to stop this specific fire later; INDEX_NONE when spawn fails.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="WorldSubsystem|FireManager")
	static int32 RTSSpawnFireAtLocation(
		const UObject* WorldContextObject,
		ERTSFireType FireType,
		float LifeTimeSeconds,
		const FVector& Location,
		const FVector& Scale,
		const FRTSFireEffectParams& EffectParams);

	/**
	 * @brief Wrapper so designers can attach pooled fire to actors without directly resolving the subsystem.
	 * @param WorldContextObject Object whose world owns the fire subsystem.
	 * @param AttachActor Actor to attach the fire to.
	 * @param FireType Fire pool to use.
	 * @param LifeTimeSeconds Duration before recycling; nonpositive values require manual stopping.
	 * @param AttachOffset Offset from the actor root while attached.
	 * @param Scale Component world scale.
	 * @param EffectParams Niagara scale and color multipliers for this activation.
	 * @return Handle used to stop this specific fire later; INDEX_NONE when spawn fails.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="WorldSubsystem|FireManager")
	static int32 RTSSpawnFireAttached(
		const UObject* WorldContextObject,
		AActor* AttachActor,
		ERTSFireType FireType,
		float LifeTimeSeconds,
		const FVector& AttachOffset,
		const FVector& Scale,
		const FRTSFireEffectParams& EffectParams);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="WorldSubsystem|FireManager")
	static bool RTSStopFireByHandle(const UObject* WorldContextObject, int32 FireHandle);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="WorldSubsystem|VerticalAnimatedTextManager")
	static void RTSSpawnVerticalAnimatedTextAtLocation(
		const UObject* WorldContextObject,
		const FString& InText,
		const FVector& InWorldStartLocation,
		const bool bInAutoWrap,
		const float InWrapAt,
		const TEnumAsByte<ETextJustify::Type> InJustification,
		const FRTSVerticalAnimTextSettings& InSettings
	);
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="WorldSubsystem|VerticalAnimatedTextManager")
	static void RTSSpawnVerticalAnimatedTextAttachedToActor(
		const UObject* WorldContextObject,
		const FString& InText,
		AActor* InAttachActor,
		const FVector& InAttachOffset,
		const bool bInAutoWrap,
		const float InWrapAt,
		const TEnumAsByte<ETextJustify::Type> InJustification,
		const FRTSVerticalAnimTextSettings& InSettings
	);


	/** @return The the ID that identifies this progress bar instance */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="WorldSubsystem|TimedProgressBarManager")
	static int RTSActivatedTimedProgressBar(
		const UObject* WorldContextObject,
		float RatioStart,
		float TimeTillFull,
		bool bUsePercentageText,
		ERTSProgressBarType BarType,
		const bool bUseDescriptionText,
		const FString& InText,
		const FVector& Location,
		const float ScaleMlt);


	/** @return The the ID that identifies this progress bar instance */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="WorldSubsystem|TimedProgressBarManager")
	static int ActivateTimedProgressBarAnchored(
		const UObject* WorldContextObject,
		USceneComponent* AnchorComponent,
		const FVector AttachOffset,
		float RatioStart,
		float TimeTillFull,
		bool bUsePercentageText,
		ERTSProgressBarType BarType,
		const bool bUseDescriptionText,
		const FString& InText,
		const float ScaleMlt);

	/**
	 * @brief Show a radius ring.
	 * @param WorldContextObject Context object to get the world.
	 * @param Location World-space center for the ring.
	 * @param Radius   Radius in units.
	 * @param Type     Which logical type (drives the material).
	 * @param LifeTime If > 0, auto-hide after this many seconds.
	 * @return Unique runtime id for later HideRTSRadiusById; negative on error.
	 */
	UFUNCTION(BlueprintCallable, Category="RTS|RadiusPool")
	static int32 CreateRTSRadius(const UObject* WorldContextObject, const FVector& Location, float Radius,
	                             ERTSRadiusType Type, float LifeTime = 0.0f);

    /**
     * @brief Attach an active pooled radius actor to another actor with a relative offset.
     * @param ID           The id returned by CreateRTSRadius.
     * @param TargetActor  Actor to attach to.
     * @param RelativeOffset Offset applied as relative location while attached.
     *
     * @note The pooled actor is detached automatically when hidden or reclaimed.
     */
	UFUNCTION(BlueprintCallable, Category="RTS|RadiusPool")
    static void AttachRTSRadiusToActor(const UObject* WorldContextObject, int32 ID, AActor* TargetActor, FVector RelativeOffset);

	/**
	 * @brief Attach a radius while keeping it upright; only target yaw is inherited.
	 * @param WorldContextObject Context object to get the world.
	 * @param ID The id returned by CreateRTSRadius.
	 * @param TargetActor Actor to follow for location and yaw.
	 * @param RelativeOffset Offset applied as relative location while attached.
	 */
	UFUNCTION(BlueprintCallable, Category="RTS|RadiusPool")
	static void AttachRTSRadiusToActorYawOnly(
		const UObject* WorldContextObject,
		int32 ID,
		AActor* TargetActor,
		FVector RelativeOffset);
	
	/**
	 * @brief Hide and return the pooled actor with a given id to the pool.
	 * @param WorldContextObject Context object to get the world.
	 * @param ID The id returned by CreateRTSRadius.
	 */
	UFUNCTION(BlueprintCallable, Category="RTS|RadiusPool")
	static void HideRTSRadiusById(const UObject* WorldContextObject, int32 ID);

	UFUNCTION(BlueprintCallable, Category="RTS|RadiusPool")
	static void UpdateRTSRadiusArc(const UObject* WorldContextObject, int32 ID, float ArcAngle);

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="UnitData")
	static bool RTSIsValid(AActor* ActorToCheck);

	// ------------------------------- Game Architecture Utils -------------------------------
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="RTS_Statics")
	static ACPPController* GetPlayerController(const UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="RTS_Statics")
	static UMainGameUI* GetMainGameUI(const UObject* WorldContextObject);
	
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="RTS_Statics")
	static AMissionManager*  GetMissionManager(const UObject* WorldContextObject);

	// ------------------------------- ------------------------ -------------------------------


	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="UnitData")
	static FVector RTSGetLocationAtRandomOffsetProjected(
		const UObject* WorldContext,
		const FVector& OriginalLocation,
		const FVector2D MinMaxXYOffset, bool& bWasSuccessful);

	/**
	 * @brief Projects caller-chosen payload points with explicit extent so gameplay code can avoid hard-coded nav settings.
	 * @param WorldContext Context used to locate the active navigation system.
	 * @param Location Desired world location before projection.
	 * @param ProjectionExtent Navigation query extent to use for projection.
	 * @param bWasSuccessful Whether the returned location came from the navmesh.
	 * @return Projected location when successful; otherwise the original desired location.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="UnitData")
	static FVector RTSProjectLocationToNavigation(
		const UObject* WorldContext,
		const FVector& Location,
		const FVector& ProjectionExtent,
		bool& bWasSuccessful);


	/**
	 * Appends two arrays of UMaterialInterface pointers and returns the merged array.
	 */
	UFUNCTION(BlueprintCallable, Category="ArrayHelpers", meta=(DisplayName="Append Material Array"))
	static TArray<UMaterialInterface*> BP_AppendMaterialArray(
		const TArray<UMaterialInterface*>& ArrayA,
		const TArray<UMaterialInterface*>& ArrayB
	);

	UFUNCTION(BlueprintCallable, Category="ArrayHelpers", meta=(DisplayName="Append Weighted Material Array"))
	static TArray<FWeightedDecalMaterial> BP_AppendDecalMaterialArray(
		const TArray<FWeightedDecalMaterial>& ArrayA,
		const TArray<FWeightedDecalMaterial>& ArrayB
	);

	// -------------------------------------------------------------------------
	//  ------------------------ Actor Utilities -------------------------
	// -------------------------------------------------------------------------


	UFUNCTION(BlueprintCallable, Category="Utilities|Array")
	static void PickRandomActor(TArray<AActor*>& ActorArray, AActor*& PickedActor, int32& PickedIndex);

	/** 
	   * Destroy all ATankMaster‐derived actors within Range of Origin.
	   */
	UFUNCTION(BlueprintCallable, Category = "Utilities|Array")
	static void DestroyAllTankMastersInRange(const FVector& Origin, float Range, const UObject* WorldContext);

	/** 
	 * Destroy all ABuildingExpansion‐derived actors within Range of Origin.
	 */
	UFUNCTION(BlueprintCallable, Category = "Utilities|Array")
	static void DestroyAllBxpsInRange(const FVector& Origin, float Range, const UObject* WorldContext);

	// -------------------------------------------------------------------------
	//  ------------------------ TrainingOptions Utilities -------------------------
	// -------------------------------------------------------------------------
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetLightTank_T26();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetLightTank_T26_OxTeam();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetLightTank_T26_Weevils();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetLightTank_Ba12();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetLightTank_Ba14();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetArmoredCar_BM13();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetArmoredCar_BTR152A();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetArmoredCar_GAZMM72K();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHalftrack_ZiS42();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHalftrack_ZiS42AA();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHalftrack_M3Halftrack();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHalftrack_SU57();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHalftrack_M17();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetLightTank_BT7();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetLightTank_BT7_4();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetLightTank_BT7_Runner();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetLightTank_MS1();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetLightTank_T70();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetLightTank_T70CropDuster();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetLightTank_T70SeedDrill();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetLightTank_SU_76();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetLightTank_SU_76_Burdock();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetLightTank_SU_76_Stork();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetLightTank_T50();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetMediumTank_T34_85();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetMediumTank_T34_100();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetMediumTank_T34_76();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetMediumTank_T34_76_Pastukh();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetMediumTank_T34_AA();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetMediumTank_T34_76_L();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetMediumTank_T34E();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetMediumTank_SU_85();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetMediumTank_SU_85_L();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetMediumTank_SU_100();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetMediumTank_SU_122();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetMediumTank_SU_122_Rezak();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetMediumTank_SU_122_Kovsh();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetMediumTank_T44_100L();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetMediumTank_T44_155();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHeavyTank_T35();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHeavyTank_KV_1();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHeavyTank_KV_2();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHeavyTank_KV_2_Kletka();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHeavyTank_KV_2_Kuvalda();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHeavyTank_KV_1E();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHeavyTank_KV_1_Arc();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHeavyTank_KV_1_Garden();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHeavyTank_KV_1_Homestead();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHeavyTank_T28();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHeavyTank_T28_Cheshuya();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHeavyTank_T28_Domna();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHeavyTank_T28_Harvest_ThreeSisters();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHeavyTank_T28_Harvest_ColdStore();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHeavyTank_IS_1();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHeavyTank_KV_IS();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHeavyTank_IS_2();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHeavyTank_IS_3();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHeavyTank_KV_5();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHeavyTank_IS6();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHeavyTank_SMK();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHeavyTank_KV3();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHeavyTank_SU_152();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHeavyTank_ISU_152();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetHeavyTank_ISU_130();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetSquad_HazmatEngineers();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetSquad_Mosin();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetSquad_Dyakonov();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetSquad_KorovinAssault();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetSquad_ROKS3_PPSH();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetSquad_Okhotnik();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetSquad_LargePTRS();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetSquad_LargeMixBasic();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetSquad_RedHammer();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetSquad_RedHamerPTRS();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetSquad_LargeMixT2();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetSquad_ToxicGuard();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetSquad_GhostsOfStalingrad();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetSquad_Kvarc77();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetSquad_Tucha12T();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetSquad_CortexOfficer();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetTeamWeapon_Zis_57MM();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetTeamWeapon_Zis_76MM();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetTeamWeapon_Bofors();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetTeamWeapon_KS30_130MM();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetTeamWeapon_80mm_Mortar();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetTeamWeapon_120mm_Mortar();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetTeamWeapon_M1938_122mm();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetTeamWeapon_B4_203mm();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetTeamWeapon_ML20_152mm();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetTeamWeapon_53K_45mm();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetTeamWeapon_BS3_100mm();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetTeamWeapon_Maxim();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="Soviet")
	static FTrainingOption GetTeamWeapon_DShK();

	// PZ IV for breakthrough; PZ III for strike division.
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="German")
	static FTrainingOption GetGerPlayerCommandVehicle(UObject* WorldContext);
	// PZ IV for breakthrough; PZ III for strike division.
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="German")
	static FTrainingOption GetPlayerGerCommandVehicle(UObject* WorldContext);

	// Sdkfz 22 with 75mm or up-armored puma for strike division
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="German")
	static FTrainingOption GetPlayerSpecialArmoredCar(UObject* WorldContext);
	// Sdkfz with rockets for break through; sdkfz 250 for strike division.
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="German")
	static FTrainingOption GetPlayerGerArmored_Transport_251_Or_250(UObject* WorldContext);
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="German")
	static FTrainingOption GetPlayerArmoredCarTankDestroyer_251_75mm_250_37mm(UObject* WorldContext);
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="German")
	static FTrainingOption GetPlayerLightMediumTank_PZIII_J_Or_PZIV_F1(UObject* WorldContext);
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="German")
	static FTrainingOption GetPlayerTankDestroyerOrRail_PzjagerL_Or_PZ38Rail(UObject* WorldContext);
	// Returns panzer IV H rockets for break through; panzer III M otherwise.
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="German")
	static FTrainingOption GetGerPlayerMediumTank_IIIM_Or_PZIV_Rail(UObject* WorldContext);
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="German")
	static FTrainingOption GetGerPlayerMediumTank_38Rockets_PZIVRockets(UObject* WorldContext);
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="German")
	static FTrainingOption GetPlayerPanzerIIIAAOrRail38T(UObject* WorldContext);
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="German")
	static FTrainingOption GetPlayerGerPanzerIIIAAOrRail38T(UObject* WorldContext);
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="German")
	static FTrainingOption GetPlayerJaguarOrPanzerIVG(UObject* WorldContext);
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="German")
	static FTrainingOption GetPlayerGerJaguarOrPanzerIVG(UObject* WorldContext);
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="German")
	static FTrainingOption GetPlayerGerMediumTankDestroyer_StugIII_OrMarder(UObject* WorldContext);
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="German")
	static FTrainingOption GetPlayerPuma_Or_Flakvierling(UObject* WorldContext);
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="German")
	static FTrainingOption GetPlayerPanzerII_F_Or_PanzerII_Luchs(UObject* WorldContext);
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="German")
	static FTrainingOption GetPlayerHetzer_Or_JagdpanzerIV(UObject* WorldContext);
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="German")
	static FTrainingOption GetPlayerSdkfz234_75mm_Or_PanzerI_Bison_150mm(UObject* WorldContext);
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="German")
	static FTrainingOption GetPlayerWespe_Or_Brummbar(UObject* WorldContext);
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="German")
	static FTrainingOption GetPlayerFlak88_Or_PanzerIV_Rail(UObject* WorldContext);
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="German")
	static FTrainingOption GetPlayerLightTankDestroyer_PZjager_PzJagerLaser(UObject* WorldContext);
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="German")
	static FTrainingOption GetPlayerHeavyTank_Tiger_Panther(UObject* WorldContext);
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category="German")
	static FTrainingOption GetPlayerAdvancedHeavyTank_TigerII_PantherII(UObject* WorldContext);


	// Game instance helpers.
	UFUNCTION(
		BlueprintPure,
		Category = "RTS|Pre-Game Setup",
		meta = (WorldContext = "WorldContextObject"))
	static FRTSPreGameLaunchRequest GetRTSPreGameLaunchRequest(const UObject* WorldContextObject);

	UFUNCTION(
		BlueprintCallable,
		Category = "RTS|Pre-Game Setup",
		meta = (WorldContext = "WorldContextObject"))
	static void SetRTSPreGameLaunchRequest(
		const UObject* WorldContextObject,
		const ERTSPreGameSetupFlow SetupFlow,
		const TSoftObjectPtr<UWorld> DestinationMap);
	
	// 

	/**
	 * @brief Adds an always-visible minimap texture icon through the active FOW manager.
	 *
	 * @param WorldContextObject Object used to find the active world and FOW manager.
	 * @param IconId Stable ID used to remove or swap this icon later.
	 * @param IconType Data asset key deciding which custom texture and size to draw.
	 * @param WorldLocation World-space location represented by this icon.
	 * @param WorldRotation World-space rotation projected onto minimap 2D space for this icon.
	 * @param TextPayload Optional text rendered at the same minimap location as the icon.
	 * @return The added ID on success; NAME_None if the icon could not be added.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "MiniMap",
		meta = (WorldContext = "WorldContextObject", AdvancedDisplay = "TextPayload"))
	static FName BP_AddCustomMiniMapIcon(const UObject* WorldContextObject,
	                                     FName IconId,
	                                     EMinimapIconType IconType,
	                                     FVector WorldLocation,
	                                     FRotator WorldRotation,
	                                     FMinimapIconTextPayload TextPayload);

	/**
	 * @brief Adds an always-visible minimap texture icon that follows an actor while valid.
	 *
	 * @param WorldContextObject Object used to find the active world and FOW manager.
	 * @param IconId Stable ID used to remove or swap this icon later.
	 * @param IconType Data asset key deciding which custom texture and size to draw.
	 * @param WorldLocation Initial world-space location cached before the actor location is refreshed.
	 * @param AttachedActor Actor whose location and optionally rotation drives this icon until it becomes invalid.
	 * @param StaticWorldRotation Rotation used when the icon should not follow actor rotation.
	 * @param bUseStaticRotation True when the supplied static rotation should be used at all times.
	 * @param TextPayload Optional text rendered at the same actor-driven minimap location as the icon.
	 * @return The added ID on success; NAME_None if the icon could not be added.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "MiniMap",
		meta = (WorldContext = "WorldContextObject", AdvancedDisplay = "TextPayload"))
	static FName BP_AddCustomMiniMapIconAttachedToActor(const UObject* WorldContextObject,
	                                                    FName IconId,
	                                                    EMinimapIconType IconType,
	                                                    FVector WorldLocation,
	                                                    AActor* AttachedActor,
	                                                    FRotator StaticWorldRotation,
	                                                    bool bUseStaticRotation,
	                                                    FMinimapIconTextPayload TextPayload);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "MiniMap", meta = (WorldContext = "WorldContextObject"))
	static bool BP_RemoveCustomMiniMapIcon(const UObject* WorldContextObject, FName IconId);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "MiniMap", meta = (WorldContext = "WorldContextObject"))
	static bool BP_SwapCustomMiniMapIcon(const UObject* WorldContextObject, FName IconId, EMinimapIconType NewIconType);

	// String Utils
	UFUNCTION(BlueprintPure, Category = "RTS_StringUtils")
	static FString BP_GetRichTextStringFromDataTableString(const FString& DataTableString);

	UFUNCTION(BlueprintPure, Category = "RTS_StringUtils")
	static FText BP_GetRichTextFromDataTableText(const FText& DataTableText);

	
	UFUNCTION(BlueprintPure, Category = "RTS_StringUtils")
	static FText BP_GetRichTextTextFromDataTableString(const FString& DataTableString);

	UFUNCTION(BlueprintPure, Category = "RTS_StringUtils")
	static FText BP_GetRichTextTextFromDataTableText(const FText& DataTableText);

	
	UFUNCTION(BlueprintPure, Category = "PlayerUtility")
	static ATankMaster* GetPlayerCommandVehicle(const UObject* WorldContextObject);
	UFUNCTION(BlueprintPure, Category = "PlayerUtility")
	static ANomadicVehicle* GetPlayerHQ(const UObject* WorldContextObject);

private:
	

};
