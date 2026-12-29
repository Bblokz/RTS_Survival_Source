// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "PurpleDeathDevourTypes.h"
#include "PurpleDeathGrowthSettings.h"
#include "PurpleDeathTuning.generated.h"

/** @brief What happens to vehicles and guns that stay in the cover, on every difficulty. */
USTRUCT()
struct FPurpleDeathSwallowNumbers
{
	GENERATED_BODY()

	// Part of its own health that a nest or the mother nest gets back for each vehicle it swallows. 0.05 = 5 %, on the mother nest on
	// Normal 12 direct hits of a Panzer IV. Never more than full health. 0 = none. Higher = harder.
	UPROPERTY(EditAnywhere, Category = "2 Swallowed vehicles", meta = (DisplayName = "Healing Per Vehicle", ClampMin = "0", ClampMax = "1"))
	float HealShare = PurpleDeathDevour::HealShare;

	// Seconds until a light vehicle or a gun that stands in the cover is swallowed. Lower = harder.
	UPROPERTY(EditAnywhere, Category = "2 Swallowed vehicles", meta = (DisplayName = "Seconds For Light Vehicles", ClampMin = "3"))
	float LightSeconds = PurpleDeathDevour::LightSeconds;

	// Seconds until a medium tank that stands in the cover is swallowed. Lower = harder.
	UPROPERTY(EditAnywhere, Category = "2 Swallowed vehicles", meta = (DisplayName = "Seconds For Medium Tanks", ClampMin = "3"))
	float MediumSeconds = PurpleDeathDevour::MediumSeconds;

	// Seconds until a heavy tank that stands in the cover is swallowed. Lower = harder.
	UPROPERTY(EditAnywhere, Category = "2 Swallowed vehicles", meta = (DisplayName = "Seconds For Heavy Tanks", ClampMin = "3"))
	float HeavySeconds = PurpleDeathDevour::HeavySeconds;

	// How fast a vehicle is swallowed while it drives in the cover, compared with standing. 0.333 = it lasts three times as long, 0 = never
	// while it drives, 1 = no difference. Higher = harder.
	UPROPERTY(EditAnywhere, Category = "2 Swallowed vehicles", meta = (DisplayName = "Swallowing While Driving", ClampMin = "0", ClampMax = "1"))
	float DrivingRate = PurpleDeathDevour::DrivingRate;

	// How fast a vehicle outside the cover shakes the growth off, compared with being swallowed. 2 = twice as fast: a medium tank after 20
	// seconds in the cover is clean 10 seconds after it left. Higher = easier.
	UPROPERTY(EditAnywhere, Category = "2 Swallowed vehicles", meta = (DisplayName = "Shaking It Off Outside", ClampMin = "0.1"))
	float RecoverRate = PurpleDeathDevour::RecoverRate;

	// From this part of its time on a vehicle is stuck: slow, its doors shut, and spines no longer kill it. 0.6 = a medium tank after 27 of
	// its 45 seconds. 1 = never. Lower = harder.
	UPROPERTY(EditAnywhere, Category = "2 Swallowed vehicles", meta = (DisplayName = "Stuck From", ClampMin = "0.15", ClampMax = "1"))
	float SlowedShare = PurpleDeathDevour::SlowedShare;

	// Part of its speed that a stuck vehicle keeps. 0.6 = 60 %, 1 = full speed. Lower = harder.
	UPROPERTY(EditAnywhere, Category = "2 Swallowed vehicles", meta = (DisplayName = "Speed When Stuck", ClampMin = "0.1", ClampMax = "1"))
	float SlowedSpeed = PurpleDeathDevour::SlowedSpeed;

	FPurpleDeathVehiclePace GetPace() const;
};

/** @brief The cover itself, the growth of the mother nest and the boils, on every difficulty. */
USTRUCT()
struct FPurpleDeathCoverNumbers
{
	GENERATED_BODY()

	// Seconds that a basic soldier lives in full cover, not counting the softer first two seconds. Lower = harder.
	UPROPERTY(EditAnywhere, Category = "5 Cover and boils", meta = (ClampMin = "0.5"))
	float SecondsToKillInfantry = 5.f;

	// Seconds that the growth keeps eating at a unit after it left the cover. Higher = harder.
	UPROPERTY(EditAnywhere, Category = "5 Cover and boils", meta = (DisplayName = "Seconds It Clings After Leaving", ClampMin = "0"))
	float ExposureSeconds = 2.5f;

	// How fast the growth of the mother nest spreads over open ground, in cm per second. 100 = 1 metre. Higher = harder. The speed of the
	// other nests is Front Cm Per Second in DA_CoopParis.
	UPROPERTY(EditAnywhere, Category = "5 Cover and boils", meta = (DisplayName = "Mother Nest Front Cm Per Second", ClampMin = "1"))
	float HeartFrontCmPerSecond = 100.f;

	// Most boils in the cover of one nest at once. A dead boil tears a hole in the cover, so more boils = easier.
	UPROPERTY(EditAnywhere, Category = "5 Cover and boils", meta = (ClampMin = "0", ClampMax = "8"))
	int32 MaxBoilsPerNest = 2;

	// Most boils in the cover of the mother nest at once. More = easier.
	UPROPERTY(EditAnywhere, Category = "5 Cover and boils", meta = (DisplayName = "Max Boils Of Mother Nest", ClampMin = "0", ClampMax = "8"))
	int32 MaxBoilsOfHeart = 4;

	// Seconds after the death of a boil until the next one grows. Lower = easier.
	UPROPERTY(EditAnywhere, Category = "5 Cover and boils", meta = (ClampMin = "1"))
	float BoilRegrowSeconds = 45.f;

	// Radius of the hole that a dead boil tears, in cm. 900 = 9 m. Higher = easier.
	UPROPERTY(EditAnywhere, Category = "5 Cover and boils", meta = (ClampMin = "0", ClampMax = "2500"))
	float BoilHoleRadiusCm = 900.f;
};

/** @brief All numbers that decide the fight against a growth, ready to use: multipliers are already in them. */
struct FPurpleDeathBalance
{
	FPurpleDeathDifficulty NewToRTS;
	FPurpleDeathDifficulty Normal;
	FPurpleDeathDifficulty Hard;
	FPurpleDeathDifficulty Brutal;
	FPurpleDeathSpineNumbers Spines;
	FPurpleDeathSwallowNumbers Swallow;
	FPurpleDeathCoverNumbers Cover;

	/** @return The balance of every map without a tuning asset. */
	static FPurpleDeathBalance FromSettings();
	const FPurpleDeathDifficulty& GetDifficulty(ERTSGameDifficulty Difficulty) const;
};

/**
 * @brief The balance of the Purple Death on one map, to be changed without code. The multipliers on top are the quick way; they
 * multiply the detailed numbers below them. Read once when the match starts, so a change counts from the next Play on.
 * In a match over the network both PCs need the same version of the asset, so the same package.
 */
UCLASS()
class RTS_SURVIVAL_API UPurpleDeathTuning : public UDataAsset
{
	GENERATED_BODY()

public:
	UPurpleDeathTuning();

	// Health of the three nests, on every difficulty. 0.5 = half, 2 = double. Higher = harder. Their roots add health and take damage away
	// on top; that is under Spines.
	UPROPERTY(EditAnywhere, Category = "1 Start here", meta = (ClampMin = "0.1", ClampMax = "10"))
	float NestHealth = 1.f;

	// Health of the mother nest, on every difficulty. 0.5 = half, 2 = double. Higher = harder.
	UPROPERTY(EditAnywhere, Category = "1 Start here", meta = (ClampMin = "0.1", ClampMax = "10"))
	float MotherNestHealth = 1.f;

	// Health that a nest or the mother nest gets back for each vehicle it swallows. 1 = 5 % of its own health, 0.5 = 2.5 %, 0 = none.
	// Higher = harder.
	UPROPERTY(EditAnywhere, Category = "1 Start here", meta = (ClampMin = "0", ClampMax = "10"))
	float HealingPerSwallowedVehicle = 1.f;

	// Time until a vehicle in the cover is swallowed. 1 = light 30, medium 45, heavy 60 seconds while standing; 2 = twice as long.
	// Higher = easier.
	UPROPERTY(EditAnywhere, Category = "1 Start here", meta = (ClampMin = "0.1", ClampMax = "10"))
	float TimeUntilSwallowed = 1.f;

	// Damage of every spine to soldiers and vehicles. 0.5 = half, 2 = double. Higher = harder.
	UPROPERTY(EditAnywhere, Category = "1 Start here", meta = (ClampMin = "0", ClampMax = "10"))
	float SpineDamage = 1.f;

	// How many free standing spines there are and how often lancets and tusks come. 0.5 = about half. Higher = harder, up to 14 standing
	// ones for each nest. The roots round a nest do not change with it: Root Spines under each difficulty.
	UPROPERTY(EditAnywhere, Category = "1 Start here", meta = (ClampMin = "0.1", ClampMax = "3"))
	float NumberOfSpines = 1.f;

	UPROPERTY(EditAnywhere, Category = "2 Swallowed vehicles", meta = (ShowOnlyInnerProperties))
	FPurpleDeathSwallowNumbers Swallow;

	// The easiest difficulty, New to RTS.
	UPROPERTY(EditAnywhere, Category = "3 Difficulties", meta = (DisplayName = "New To RTS"))
	FPurpleDeathDifficulty NewToRTS;

	// The difficulty Normal.
	UPROPERTY(EditAnywhere, Category = "3 Difficulties")
	FPurpleDeathDifficulty Normal;

	// The difficulty Hard.
	UPROPERTY(EditAnywhere, Category = "3 Difficulties")
	FPurpleDeathDifficulty Hard;

	// Also used on Ironman.
	UPROPERTY(EditAnywhere, Category = "3 Difficulties", meta = (DisplayName = "Brutal And Ironman"))
	FPurpleDeathDifficulty Brutal;

	// The spines on every difficulty; Spine Damage Mlt and Spine Number Mlt of the difficulty come on top.
	UPROPERTY(EditAnywhere, Category = "4 Spines")
	FPurpleDeathSpineNumbers Spines;

	UPROPERTY(EditAnywhere, Category = "5 Cover and boils", meta = (ShowOnlyInnerProperties))
	FPurpleDeathCoverNumbers Cover;

	/** @return The detailed numbers with the multipliers in them. */
	FPurpleDeathBalance MakeBalance() const;
	/** @return The multipliers and a stamp of all values, for the log: two PCs with the same values have the same stamp. */
	FString Describe() const;

private:
	void Multiply(FPurpleDeathDifficulty& Difficulty) const;
};
