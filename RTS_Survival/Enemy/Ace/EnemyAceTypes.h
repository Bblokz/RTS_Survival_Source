// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

#include "EnemyAceTypes.generated.h"

/** Where an enemy ace stands in one meeting; Escaped and Killed are final. */
UENUM(BlueprintType)
enum class EEnemyAceState : uint8
{
	Fighting,
	// Badly hurt and driving for her exit; still killable.
	Escaping,
	// Reached her exit and left the map.
	Escaped,
	Killed
};

/** When an ace breaks off, when she counts as gone, and how kill rings fit the barrel. */
USTRUCT(BlueprintType)
struct FEnemyAceSettings
{
	GENERATED_BODY()

	// She drives for her exit once her health is at or below this fraction. Zero: she fights to the end.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ace", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BreakOffHealthRatio = 0.35f;

	// She leaves the map this close to her exit point.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ace", meta = (ClampMin = "100.0", Units = "cm"))
	float ExitArrivalRadius = 800.f;

	// Has to be a little more than the barrel's thickness. The KV-5 barrel is about 25 cm thick near the muzzle.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ace|Kill rings", meta = (ClampMin = "1.0", Units = "cm"))
	float RingDiameter = 31.f;

	// From the muzzle socket to the middle of the barrel, to the right (X) and up (Y) as the gunner looks. On the
	// KV-5 the socket sits beside the middle, which sank the rings into one side of the barrel.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ace|Kill rings")
	FVector2D RingCentreOffset = FVector2D(-2.8, -1.0);
};

/** What the player reads about an ace; radio lines are text until voices are recorded. An empty line stays silent. */
USTRUCT(BlueprintType)
struct FEnemyAceTexts
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ace")
	FText DisplayName = NSLOCTEXT("EnemyAce", "WidowName", "The Widow");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ace")
	FText TankName = NSLOCTEXT("EnemyAce", "WidowTank", "KV-5");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ace|Radio")
	FText SightedLine = NSLOCTEXT("EnemyAce", "WidowSighted", "Germans. You burned my country. Come closer.");

	// One is picked per tank she destroys.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ace|Radio")
	TArray<FText> KillLines = {
		NSLOCTEXT("EnemyAce", "WidowKillA", "Paint another ring on the barrel."),
		NSLOCTEXT("EnemyAce", "WidowKillB", "One more. I am still counting."),
	};

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ace|Radio")
	FText BreakOffLine = NSLOCTEXT("EnemyAce", "WidowBreakOff", "Hull is breached. Pull back! Escort, hold them here!");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ace|Radio")
	FText EscapedLine = NSLOCTEXT("EnemyAce", "WidowEscaped", "I will remember you.");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ace|Radio")
	FText KilledLine = NSLOCTEXT("EnemyAce", "WidowKilled", "So. It ends here...");
};
