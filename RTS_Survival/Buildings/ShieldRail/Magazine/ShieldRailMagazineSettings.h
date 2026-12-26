// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailCar.h"
#include "RTS_Survival/Subsystems/FireSubsystem/GroundFire/RTSGroundFireSettings.h"
#include "ShieldRailMagazineSettings.generated.h"

class UMaterialInterface;
class UStaticMesh;

/** @brief What one kind of shell looks like. In the order of EShieldRailShellKind. */
USTRUCT()
struct FShieldRailShellLook
{
	GENERATED_BODY()

	UPROPERTY(Config, EditAnywhere, Category = "Shells")
	TSoftObjectPtr<UStaticMesh> Tray;

	// On the hatch of its shaft.
	UPROPERTY(Config, EditAnywhere, Category = "Shells")
	TSoftObjectPtr<UMaterialInterface> Paint;

	// On the lamp of the magazine while this kind is chosen.
	UPROPERTY(Config, EditAnywhere, Category = "Shells")
	TSoftObjectPtr<UMaterialInterface> Lamp;
};

/**
 * @brief The sunken magazine of a Shield rail base, its carts and what their shells do. First values that the owner has not
 * looked at yet. Project Settings > RTS Shield Rail Magazine.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "RTS Shield Rail Magazine"))
class RTS_SURVIVAL_API UShieldRailMagazineSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UShieldRailMagazineSettings();

	/** @return Every asset of the magazine and its carts, so that it is cooked and loaded before a match. */
	TArray<FSoftObjectPath> GetAssets() const;

	// How fast hatches, lifts and crane move; 1 fills a cart in about 25 s.
	UPROPERTY(Config, EditAnywhere, Category = "Magazine (unreviewed)", meta = (ClampMin = "0.1"))
	float SpeedFactor = 1.f;

	// It opens when the cart is this near.
	UPROPERTY(Config, EditAnywhere, Category = "Magazine (unreviewed)", meta = (ClampMin = "0"))
	float OpenMetres = 30.f;

	// Of the damage that gets through while every hatch is shut.
	UPROPERTY(Config, EditAnywhere, Category = "Magazine (unreviewed)", meta = (ClampMin = "0.05"))
	float DamageFactorClosed = 0.5f;

	UPROPERTY(Config, EditAnywhere, Category = "Magazine (unreviewed)", meta = (ClampMin = "0.05"))
	float DamageFactorOpen = 1.25f;

	// Round each hatch when the magazine is destroyed. The loop always lies further away.
	UPROPERTY(Config, EditAnywhere, Category = "Explosion (unreviewed)", meta = (ClampMin = "0", ClampMax = "8"))
	float BlastRadiusMetres = 8.f;

	UPROPERTY(Config, EditAnywhere, Category = "Explosion (unreviewed)", meta = (ClampMin = "0"))
	float BlastDamage = 350.f;

	UPROPERTY(Config, EditAnywhere, Category = "Explosion (unreviewed)", meta = (ClampMin = "0"))
	float FireSeconds = 25.f;

	UPROPERTY(Config, EditAnywhere, Category = "Cart (unreviewed)")
	FShieldRailCarDesign CartCar;

	UPROPERTY(Config, EditAnywhere, Category = "Cart (unreviewed)", meta = (ClampMin = "0"))
	int32 CartRadixite = 100;

	UPROPERTY(Config, EditAnywhere, Category = "Cart (unreviewed)", meta = (ClampMin = "0"))
	int32 CartMetal = 150;

	UPROPERTY(Config, EditAnywhere, Category = "Cart (unreviewed)", meta = (ClampMin = "0"))
	int32 LargestCartCount = 2;

	UPROPERTY(Config, EditAnywhere, Category = "Cart (unreviewed)", meta = (ClampMin = "0.5"))
	float UnloadSeconds = 15.f;

	// A gun beside the track gets its shells from a cart that is no further away.
	UPROPERTY(Config, EditAnywhere, Category = "Cart (unreviewed)", meta = (ClampMin = "12"))
	float ReachMetres = 40.f;

	// A cart that does not get to its gun in this time gives it up.
	UPROPERTY(Config, EditAnywhere, Category = "Cart (unreviewed)", meta = (ClampMin = "10"))
	float LongestTripSeconds = 120.f;

	// A cannon keeps its own ammunition car at the HQ this long for a shell cart; then that car comes after all.
	UPROPERTY(Config, EditAnywhere, Category = "Cart (unreviewed)", meta = (ClampMin = "20"))
	float CannonWaitSeconds = 75.f;

	// While a cannon still gets a load from its own car, a full cart waits this long for it before it serves another gun.
	UPROPERTY(Config, EditAnywhere, Category = "Cart (unreviewed)", meta = (ClampMin = "0"))
	float CannonPatienceSeconds = 25.f;

	// One load is one magazine of the gun, but at least and at most so many shots.
	UPROPERTY(Config, EditAnywhere, Category = "Salvo (unreviewed)", meta = (ClampMin = "1"))
	int32 FewestShots = 3;

	UPROPERTY(Config, EditAnywhere, Category = "Salvo (unreviewed)", meta = (ClampMin = "1"))
	int32 MostShots = 48;

	// Smaller guns take no shells from the magazine.
	UPROPERTY(Config, EditAnywhere, Category = "Salvo (unreviewed)", meta = (ClampMin = "0"))
	float SmallestCalibre = 20.f;

	// More damage, as a share of the normal damage: armour-piercing, high-explosive, Radixite. The kind of the shell changes the
	// rest: more penetration, a wider blast, or fire on the ground.
	UPROPERTY(Config, EditAnywhere, Category = "Salvo (unreviewed)")
	TArray<float> ExtraDamage = {0.6f, 0.25f, 0.25f};

	// Instead, for a gun that always fires this kind.
	UPROPERTY(Config, EditAnywhere, Category = "Salvo (unreviewed)", meta = (ClampMin = "0"))
	float ExtraDamageOfSameKind = 0.6f;

	// Of the radius of the blast, for such a gun.
	UPROPERTY(Config, EditAnywhere, Category = "Salvo (unreviewed)", meta = (ClampMin = "0"))
	float ExtraBlastOfSameKind = 0.3f;

	UPROPERTY(Config, EditAnywhere, Category = "Salvo (unreviewed)")
	FRTSGroundFireSettings RadixiteFire;

	// In the order of EShieldRailShellKind.
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TArray<FShieldRailShellLook> Shells;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UMaterialInterface> LampOff;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Closed;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Bunker;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Wreck;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> WellLeaf;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> PitLeaf;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Lift;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> MastLow;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> MastHigh;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Jib;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Trolley;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Rope;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Spreader;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> KindLamp;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Beacon;
};
