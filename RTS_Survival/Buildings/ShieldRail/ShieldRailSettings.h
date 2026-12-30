// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "ShieldRailCar.h"

#include "ShieldRailSettings.generated.h"

enum class EBuildingExpansionType : uint8;
enum class ETankSubtype : uint8;
class ACPPTurretsMaster;
class UDataTable;
class UMaterialInterface;
class UShieldRailPieceSet;

/** When a cut switches a building off. Both are kept, because the owner wants to try them. */
UENUM(BlueprintType)
enum class EShieldRailOutageRule : uint8
{
	// Only without any route over the track to the HQ.
	NoRouteToHQ,
	// By every cut in the track round or into its own platform.
	AnyCutAtRegion,
	// Never; cars still cannot pass a cut.
	Never
};

/** @brief What a player pays for a building that has no price of its own in the game state, and how long any takes. */
USTRUCT(BlueprintType)
struct FShieldRailPlayerPrice
{
	GENERATED_BODY()

	UPROPERTY(Config, EditAnywhere, Category = "Buying")
	EBuildingExpansionType Building = static_cast<EBuildingExpansionType>(0);

	// Both zero: the price of the game state counts.
	UPROPERTY(Config, EditAnywhere, Category = "Buying", meta = (ClampMin = "0"))
	int32 Radixite = 0;

	UPROPERTY(Config, EditAnywhere, Category = "Buying", meta = (ClampMin = "0"))
	int32 Metal = 0;

	// Without a crane at the site.
	UPROPERTY(Config, EditAnywhere, Category = "Buying", meta = (ClampMin = "1"))
	float BuildSeconds = 30.f;
};

/**
 * @brief The numbers of the Shield rail base, for the AI and for the player. All of them are first values that the owner has
 * not looked at yet. Project Settings > RTS Shield Rails.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "RTS Shield Rails"))
class RTS_SURVIVAL_API UShieldRailSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UShieldRailSettings();

	/** @return Every class and mesh a rail base may need, so that a co-op match loads them before it starts. */
	TArray<FSoftObjectPath> GetAssets() const;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UShieldRailPieceSet> PieceSet;

	// The HQ of a rail base, with the socket names of the building it replaces, and what moves on it.
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> ShedBuilding;

	// Closed, in the axes of the building.
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> ShedDoorLeft;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> ShedDoorRight;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> ShedLamps;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UMaterialInterface> ShedLampOpen;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UMaterialInterface> ShedLampClosed;

	// The crane on the dome of the HQ, in its own axes: X along the boom, the origin on the drum it stands on.
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> HQDerrickBoom;

	// One metre long.
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> HQDerrickRope;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> HQDerrickLoad;

	// In the sandbagged hatch of the HQ, up to four; the first two look to the front.
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TArray<TSoftClassPtr<ACPPTurretsMaster>> HQHatchSoldiers;

	// Lies on the ground where a player can add a plate or go on with track; its middle is the place.
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> MarkerSign;

	// Pictures and texts of what a player of this side can buy, with the rows of DT_TrainingOptions.
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UDataTable> MenuTexts;

	// Pictures and texts of the rail buildings for the panel of a selected building, with the rows of DT_Items.
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UDataTable> BuildingItems;

	// Vehicles the menus sell that the shared spawner may not list; added for the match when it does not.
	TMap<ETankSubtype, TSoftClassPtr<AActor>> ExtraVehicles;

	// Metres of new track that come free with a building; attaching to the base then costs little or nothing extra.
	UPROPERTY(Config, EditAnywhere, Category = "Buying", meta = (ClampMin = "0"))
	float FreeTrackMetres = 60.f;

	// For the AI, per hundred metres above that.
	UPROPERTY(Config, EditAnywhere, Category = "Buying", meta = (ClampMin = "0"))
	float BuildingPointsPer100Metres = 4.f;

	// For a player, in metal per hundred metres above that.
	UPROPERTY(Config, EditAnywhere, Category = "Buying", meta = (ClampMin = "0"))
	float MetalPer100Metres = 60.f;

	// And in Radixite.
	UPROPERTY(Config, EditAnywhere, Category = "Buying", meta = (ClampMin = "0"))
	float RadixitePer100Metres = 30.f;

	// Track that is laid by hand has no free metres and costs this much more.
	UPROPERTY(Config, EditAnywhere, Category = "Buying", meta = (ClampMin = "1"))
	float HandLaidCostFactor = 1.25f;

	// The longest link a player can buy with a building; zero is without a limit.
	UPROPERTY(Config, EditAnywhere, Category = "Buying", meta = (ClampMin = "0"))
	float LargestPlayerLinkMetres = 250.f;

	// For a player: a plate without a building, for guns.
	UPROPERTY(Config, EditAnywhere, Category = "Buying", meta = (ClampMin = "0"))
	int32 EmptyPlateMetal = 80;

	UPROPERTY(Config, EditAnywhere, Category = "Buying")
	TArray<FShieldRailPlayerPrice> PlayerPrices;

	/** @return The player's entry of a building; null when it has none. */
	const FShieldRailPlayerPrice* FindPlayerPrice(EBuildingExpansionType Building) const;

	// For a player, per gun car, in the order of GunCars; the last goes on for the rest.
	UPROPERTY(Config, EditAnywhere, Category = "Buying")
	TArray<int32> GunCarMetal = {180, 220, 300};

	// In the same order.
	UPROPERTY(Config, EditAnywhere, Category = "Buying")
	TArray<int32> GunCarRadixite = {90, 110, 150};

	UPROPERTY(Config, EditAnywhere, Category = "Buying", meta = (ClampMin = "0.5"))
	float TrackMetresPerSecond = 8.f;

	UPROPERTY(Config, EditAnywhere, Category = "Damage")
	EShieldRailOutageRule OutageRule = EShieldRailOutageRule::NoRouteToHQ;

	// Of one section of about eight metres.
	UPROPERTY(Config, EditAnywhere, Category = "Damage", meta = (ClampMin = "1"))
	float SectionHealth = 700.f;

	// Explosions with less base damage than this never hurt track.
	UPROPERTY(Config, EditAnywhere, Category = "Damage", meta = (ClampMin = "0"))
	float SmallestBlastDamage = 60.f;

	// A section forgets its damage after this long without a hit.
	UPROPERTY(Config, EditAnywhere, Category = "Damage", meta = (ClampMin = "0"))
	float ForgetDamageSeconds = 45.f;

	// Track this near to the plate of an HQ is destroyed with it.
	UPROPERTY(Config, EditAnywhere, Category = "Damage", meta = (ClampMin = "0"))
	float LostHQTrackMetres = 10.f;

	UPROPERTY(Config, EditAnywhere, Category = "Repair", meta = (ClampMin = "0"))
	int32 RepairBuildingPoints = 3;

	UPROPERTY(Config, EditAnywhere, Category = "Repair", meta = (ClampMin = "0"))
	int32 RepairMetal = 40;

	UPROPERTY(Config, EditAnywhere, Category = "Repair", meta = (ClampMin = "0.1"))
	float RepairSeconds = 6.f;

	// A repair cannot start this soon after the last hit, or the owner pays over and over.
	UPROPERTY(Config, EditAnywhere, Category = "Repair", meta = (ClampMin = "0"))
	float RepairAfterHitSeconds = 4.f;

	// How long the AI leaves a cut open, so that cutting it is worth something.
	UPROPERTY(Config, EditAnywhere, Category = "Repair", meta = (ClampMin = "0"))
	float AIRepairDelaySeconds = 25.f;

	// While a crane car stands at the site.
	UPROPERTY(Config, EditAnywhere, Category = "Cars", meta = (ClampMin = "1"))
	float CraneBuildSpeedFactor = 1.6f;

	// Before the HQ sends a new crane, for free, when the old one is lost. The first comes with the first track.
	UPROPERTY(Config, EditAnywhere, Category = "Cars", meta = (ClampMin = "0"))
	float CraneReturnSeconds = 60.f;

	UPROPERTY(Config, EditAnywhere, Category = "Cars")
	FShieldRailCarDesign CraneCar;

	// The AI buys them in turn.
	UPROPERTY(Config, EditAnywhere, Category = "Cars")
	TArray<FShieldRailCarDesign> GunCars;

	// Brings ammunition from the HQ to a heavy gun; what lies on it belongs to the gun.
	UPROPERTY(Config, EditAnywhere, Category = "Ammunition")
	FShieldRailCarDesign AmmoCar;

	// How long it stands at the HQ for its load.
	UPROPERTY(Config, EditAnywhere, Category = "Ammunition", meta = (ClampMin = "0"))
	float AmmoLoadSeconds = 5.f;

	// So long after the reload began the load leaves the car, when the crane or crew of the gun has it.
	UPROPERTY(Config, EditAnywhere, Category = "Ammunition", meta = (ClampMin = "0"))
	float AmmoLiftSeconds = 1.5f;

	// The free place where it loads is at most this far from the plate of the HQ.
	UPROPERTY(Config, EditAnywhere, Category = "Ammunition", meta = (ClampMin = "5"))
	float AmmoLoadingReachMetres = 40.f;

	// One gun car for every so many metres of track, up to the largest number.
	UPROPERTY(Config, EditAnywhere, Category = "Cars", meta = (ClampMin = "10"))
	float TrackMetresPerGunCar = 160.f;

	UPROPERTY(Config, EditAnywhere, Category = "Cars", meta = (ClampMin = "0"))
	int32 LargestGunCarCount = 4;

	UPROPERTY(Config, EditAnywhere, Category = "Cars", meta = (ClampMin = "0"))
	int32 GunCarBuildingPoints = 14;

	UPROPERTY(Config, EditAnywhere, Category = "Cars", meta = (ClampMin = "0"))
	float GunCarBuildSeconds = 25.f;

	// For a player, per gun car or cart in the queue of the HQ; the AI has GunCarBuildSeconds.
	UPROPERTY(Config, EditAnywhere, Category = "Cars", meta = (ClampMin = "3"))
	float PlayerCarBuildSeconds = 15.f;

	// For the AI. Unreviewed.
	UPROPERTY(Config, EditAnywhere, Category = "Buying", meta = (ClampMin = "0"))
	int32 RepairBayBuildingPoints = 14;

	UPROPERTY(Config, EditAnywhere, Category = "Buying", meta = (ClampMin = "0"))
	int32 MedBayBuildingPoints = 10;
};
