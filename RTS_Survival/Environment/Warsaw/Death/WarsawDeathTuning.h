// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "WarsawDeathTuning.generated.h"

class AWarsawGrainBloom;

/** The main stages of the mission as the growth sees them. The mission passes the number: do not reorder. */
UENUM(BlueprintType)
enum class EWarsawDeathPhase : uint8
{
	Praga = 0,
	Vistula = 1,
	Pockets = 2,
	Citadel = 3,
	Count UMETA(Hidden)
};

/** @brief How far and how fast spilled grain grows in one stage of the mission. */
USTRUCT(BlueprintType)
struct FWarsawDeathPhaseNumbers
{
	GENERATED_BODY()

	// Off: grain that falls in this stage stays dead, and what still lives starves.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Purple Death")
	bool bGrainGrows = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Purple Death", meta = (ClampMin = "600"))
	float ReachCm = 1200.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Purple Death", meta = (ClampMin = "1"))
	float FrontCmPerSecond = 90.f;
};

/** @brief A circle in which spilled grain never grows. */
USTRUCT(BlueprintType)
struct FWarsawDeadGround
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Purple Death")
	FVector2D Centre = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Purple Death", meta = (ClampMin = "0"))
	float RadiusCm = 0.f;
};

/** @brief All numbers of the Purple Death on Ger_Warschau. The rule itself: Docs/Environment/WarsawPurpleDeath.md. */
UCLASS(BlueprintType)
class RTS_SURVIVAL_API UWarsawDeathTuning : public UDataAsset
{
	GENERATED_BODY()

public:
	UWarsawDeathTuning();

	const FWarsawDeathPhaseNumbers& GetPhase(EWarsawDeathPhase Phase) const;

	// What the player sees of a spill, from the first grain to the dry husk.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look")
	TSubclassOf<AWarsawGrainBloom> BloomClass;

	// Light in the vessels of the cover, and its own light in the shade. The growth's own look is 0.22 and 0.30; this map has
	// grey, dim light, in which that reads as neon.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look", meta = (ClampMin = "0"))
	float CoverGlow = 0.08f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look", meta = (ClampMin = "0"))
	float CoverShadeLight = 0.10f;

	// One entry per stage, in the order of EWarsawDeathPhase.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, EditFixedSize, Category = "Growth")
	TArray<FWarsawDeathPhaseNumbers> Phases;

	// Time between the truck's death and the first growth.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Growth", meta = (ClampMin = "0.1"))
	float WarnSeconds = 12.f;

	// Trucks that die this close to a spill that still ripens share it.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Growth", meta = (ClampMin = "0"))
	float MergeRadiusCm = 2500.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Growth", meta = (ClampMin = "0"))
	float ReachPerExtraTruckCm = 200.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Growth", meta = (ClampMin = "600"))
	float MaxReachCm = 1800.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Life", meta = (ClampMin = "1"))
	float LifeSeconds = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Life", meta = (ClampMin = "0"))
	float LifePerExtraTruck = 10.f;

	// The road has to be open again before the next convoy comes, 120 s after the last one.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Life", meta = (ClampMin = "1"))
	float MaxLifeSeconds = 80.f;

	// What still lives when the grain stops growing (the breach) starves within this time.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Life", meta = (ClampMin = "0.1"))
	float LastSecondsAfterStop = 10.f;

	// A bloom starves at once when a grain truck of a later convoy comes this close. A convoy that was held up for a while
	// before its trucks died would else leave a living bloom for the next one. Room for 12 s at 10 m/s and the lead guards.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Life", meta = (ClampMin = "0"))
	float ConvoyClearDistanceCm = 18000.f;

	// A captured truck stops this far in front of the edge of a bloom on its way.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Life", meta = (ClampMin = "500"))
	float CapturedTruckGapCm = 2000.f;

	// Direct hits of a Panzer IV that kill a bloom: the price in time for shooting a truck instead of capturing it.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Life", meta = (ClampMin = "1"))
	float BloomHits = 8.f;

	// A player expects fire to beat a plant: flame damage to a bloom counts this many times.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Life", meta = (ClampMin = "1"))
	float FlameDamageFactor = 5.f;

	// Nobody fires at the growth by himself while a vehicle or soldier of the player's enemies is this close to it; an
	// order still counts. Twice the longest reach of a direct gun (47 m), so an enemy in range of whoever could shoot at
	// the growth is always inside.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Life", meta = (ClampMin = "0"))
	float QuietRangeCm = 9500.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Limits", meta = (ClampMin = "1", ClampMax = "8"))
	int32 MaxLivingBlooms = 4;

	// The growth code has room for 32 sources in one match, the fixed sites included.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Limits", meta = (ClampMin = "1", ClampMax = "28"))
	int32 MaxBloomsPerMatch = 24;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Limits", meta = (TitleProperty = "Centre"))
	TArray<FWarsawDeadGround> DeadGround;
};
