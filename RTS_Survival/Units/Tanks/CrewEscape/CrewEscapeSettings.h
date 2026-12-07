// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "CrewEscapeTypes.h"

#include "CrewEscapeSettings.generated.h"

class UAnimSequence;
class ASquadController;

/** The clips one escape can play; a random entry of each list is used. See VehicleCrewEscape.md for the poses. */
USTRUCT()
struct FCrewEscapeClips
{
	GENERATED_BODY()

	// Inside the turret roof hatch -> crouched on the roof.
	UPROPERTY(EditAnywhere, Category="Emerge")
	TArray<TSoftObjectPtr<UAnimSequence>> EmergeTurretTop;

	// Leaning out of the turret rear or side opening -> crouched on the deck.
	UPROPERTY(EditAnywhere, Category="Emerge")
	TArray<TSoftObjectPtr<UAnimSequence>> EmergeTurretRear;

	// Inside a hull roof hatch -> crouched on the glacis.
	UPROPERTY(EditAnywhere, Category="Emerge")
	TArray<TSoftObjectPtr<UAnimSequence>> EmergeHullTop;

	// In a hull side hatch -> lying on the ground.
	UPROPERTY(EditAnywhere, Category="Emerge")
	TArray<TSoftObjectPtr<UAnimSequence>> EmergeSide;

	// In a doorway -> stumbles out, lying on the ground.
	UPROPERTY(EditAnywhere, Category="Emerge")
	TArray<TSoftObjectPtr<UAnimSequence>> EmergeDoor;

	// Inside an open compartment -> crouched on top of the wall.
	UPROPERTY(EditAnywhere, Category="Emerge")
	TArray<TSoftObjectPtr<UAnimSequence>> EmergeOpenTop;

	// Lying under the hull -> crawls out, lying.
	UPROPERTY(EditAnywhere, Category="Emerge")
	TArray<TSoftObjectPtr<UAnimSequence>> EmergeCrawl;

	// Crouched -> pushes off, in the air.
	UPROPERTY(EditAnywhere, Category="Drop")
	TArray<TSoftObjectPtr<UAnimSequence>> JumpOff;

	// In the air, looping.
	UPROPERTY(EditAnywhere, Category="Drop")
	TArray<TSoftObjectPtr<UAnimSequence>> FallLoop;

	// In the air -> hits the ground and rolls, lying.
	UPROPERTY(EditAnywhere, Category="Drop")
	TArray<TSoftObjectPtr<UAnimSequence>> LandRoll;

	// In the air -> lands hard and drops flat, lying.
	UPROPERTY(EditAnywhere, Category="Drop")
	TArray<TSoftObjectPtr<UAnimSequence>> LandHard;

	// Lying -> one crawl cycle forward, lying.
	UPROPERTY(EditAnywhere, Category="Crawl")
	TArray<TSoftObjectPtr<UAnimSequence>> CrawlLoop;

	// Lying, looped on the real soldier's cover slot while he is shocked (prone cover has no clips of its own yet).
	UPROPERTY(EditAnywhere, Category="Shock")
	TArray<TSoftObjectPtr<UAnimSequence>> ShockLying;

	// Lying -> standing, played on the real soldier at the end of the shock (fitted to UBehSquadShocked's get-up time).
	UPROPERTY(EditAnywhere, Category="Shock")
	TArray<TSoftObjectPtr<UAnimSequence>> ShockStandUp;
};

/** Relative chance of each hatch kind for one size class; 0 never uses that kind. */
USTRUCT()
struct FCrewHatchKindWeights
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Weights", meta=(ClampMin="0"))
	float TurretTop = 1.f;

	UPROPERTY(EditAnywhere, Category="Weights", meta=(ClampMin="0"))
	float TurretRear = 1.f;

	UPROPERTY(EditAnywhere, Category="Weights", meta=(ClampMin="0"))
	float HullTop = 1.f;

	UPROPERTY(EditAnywhere, Category="Weights", meta=(ClampMin="0"))
	float Belly = 1.f;

	UPROPERTY(EditAnywhere, Category="Weights", meta=(ClampMin="0"))
	float Rear = 1.f;

	UPROPERTY(EditAnywhere, Category="Weights", meta=(ClampMin="0"))
	float Side = 1.f;

	UPROPERTY(EditAnywhere, Category="Weights", meta=(ClampMin="0"))
	float Door = 1.f;

	UPROPERTY(EditAnywhere, Category="Weights", meta=(ClampMin="0"))
	float OpenTop = 1.f;

	float GetWeight(ECrewHatchKind Kind) const;
};

/**
 * @brief Project-wide tuning of crews bailing out of vehicle wrecks (Project Settings > Game > Crew Escape).
 * Read by UVehicleCrewEscapeSubsystem; the C++ defaults are the shipped values, so no ini edit is needed.
 */
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Crew Escape"))
class RTS_SURVIVAL_API UCrewEscapeSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UCrewEscapeSettings();

	UPROPERTY(Config, EditAnywhere, Category="General")
	bool bEnabled = true;

	// Chance that nobody gets out of a regular or fuel death. The rest of the table is One, then an equal split.
	UPROPERTY(Config, EditAnywhere, Category="Survivors", meta=(ClampMin="0", ClampMax="1"))
	float ChanceNoSurvivors = 0.6f;

	// Chance of exactly one survivor; what is left after None and One is split equally over 2..Max.
	UPROPERTY(Config, EditAnywhere, Category="Survivors", meta=(ClampMin="0", ClampMax="1"))
	float ChanceOneSurvivor = 0.2f;

	// Very small vehicles can lose at most one man: this is their chance of him getting out. 0.4 keeps None at 60%,
	// as for every other size (there are no 2+ outcomes to share the rest).
	UPROPERTY(Config, EditAnywhere, Category="Survivors", meta=(ClampMin="0", ClampMax="1"))
	float VerySmallChanceOneSurvivor = 0.4f;

	// Ammo cook-off: chance of one man getting out of the burning turret.
	UPROPERTY(Config, EditAnywhere, Category="Survivors|Cook-off", meta=(ClampMin="0", ClampMax="1"))
	float CookOffTurretChance = 0.15f;

	// Ammo cook-off: chance per roll of one man getting out of the hull. Rolls: 1, medium and heavy 2, special heavy 3.
	UPROPERTY(Config, EditAnywhere, Category="Survivors|Cook-off", meta=(ClampMin="0", ClampMax="1"))
	float CookOffHullChancePerRoll = 0.12f;

	// Two men can use one hatch, one after the other.
	UPROPERTY(Config, EditAnywhere, Category="Hatches", meta=(ClampMin="1"))
	int32 MaxCrewPerHatch = 2;

	UPROPERTY(Config, EditAnywhere, Category="Hatches")
	FCrewHatchKindWeights SmallVehicleWeights;

	UPROPERTY(Config, EditAnywhere, Category="Hatches")
	FCrewHatchKindWeights MediumVehicleWeights;

	// The wreck's big fire covers most of a heavy hull's roof: heavy crews mostly crawl out underneath or behind.
	UPROPERTY(Config, EditAnywhere, Category="Hatches")
	FCrewHatchKindWeights HeavyVehicleWeights;

	UPROPERTY(Config, EditAnywhere, Category="Squads")
	TSoftClassPtr<ASquadController> GermanCrewSquad;

	UPROPERTY(Config, EditAnywhere, Category="Squads")
	TSoftClassPtr<ASquadController> SovietCrewSquad;

	UPROPERTY(Config, EditAnywhere, Category="Animation")
	FCrewEscapeClips Clips;

	// Seconds between the wreck spawning and the first man showing at a hatch.
	UPROPERTY(Config, EditAnywhere, Category="Timing", meta=(ClampMin="0"))
	FVector2D FirstEmergeDelaySeconds = FVector2D(1.2, 2.2);

	// Seconds between two men leaving through the same hatch.
	UPROPERTY(Config, EditAnywhere, Category="Timing", meta=(ClampMin="0"))
	FVector2D SameHatchDelaySeconds = FVector2D(1.2, 1.8);

	// Extra random seconds between men at different hatches, so they do not move in step.
	UPROPERTY(Config, EditAnywhere, Category="Timing", meta=(ClampMin="0"))
	FVector2D OtherHatchDelaySeconds = FVector2D(0.2, 0.9);

	// An unseen escape reveals its soldiers this long after their emerge delay.
	UPROPERTY(Config, EditAnywhere, Category="Timing", meta=(ClampMin="0"))
	float UnseenEscapeSeconds = 4.f;

	// A jumper lands this far outside the hull outline.
	UPROPERTY(Config, EditAnywhere, Category="Path", meta=(ClampMin="0", Units="Centimeters"))
	float LandingMarginCm = 70.f;

	// A man keeps crawling until he is this far outside the hull outline.
	UPROPERTY(Config, EditAnywhere, Category="Path", meta=(ClampMin="0", Units="Centimeters"))
	float SafeDistanceFromHullCm = 220.f;

	UPROPERTY(Config, EditAnywhere, Category="Path", meta=(ClampMin="1"))
	int32 MaxCrawlCycles = 5;

	// Height of the jump above its take-off point.
	UPROPERTY(Config, EditAnywhere, Category="Path", meta=(ClampMin="0", Units="Centimeters"))
	float JumpApexCm = 30.f;

	UPROPERTY(Config, EditAnywhere, Category="Path", meta=(ClampMin="1"))
	float GravityCmPerSecondSquared = 980.f;

	// A hatch is skipped when the navmesh near its rest point is further away than this (wall, water, cliff).
	UPROPERTY(Config, EditAnywhere, Category="Path", meta=(ClampMin="0", Units="Centimeters"))
	float MaxRestPointNavOffsetCm = 150.f;

	/** @return The weights for a size class. */
	const FCrewHatchKindWeights& GetWeights(ECrewEscapeSizeClass SizeClass) const;

	/** @return The clip list for an emerge from this kind of hatch. */
	const TArray<TSoftObjectPtr<UAnimSequence>>& GetEmergeClips(ECrewHatchKind Kind) const;

	/** @return Every soft reference the escape can need, to load them all once at the start of play. */
	TArray<FSoftObjectPath> GetAllAssetPaths() const;

	virtual FName GetCategoryName() const override { return TEXT("Game"); }
};
