// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/GameUI/MiniMap/CustomIcons/MinimapIconTypes.h"
#include "RTS_Survival/Missions/Warsaw/Rules/WarsawTypes.h"

struct FWarsawTruck;

/** Which half of the mission the plate shows; after the breach the food is frozen and only the vault counts. */
enum class EWarsawHudMode : uint8
{
	Hidden,
	Pockets,
	Vault
};

/** What the player reads about one pocket. */
struct FWarsawPocketRow
{
	EWarsawPocket Pocket = EWarsawPocket::None;
	EWarsawPocketLife Life = EWarsawPocketLife::Hungry;
	int32 FoodPercent = 0;
	int32 Trucks = 0;
	int32 TrucksToJoin = 0;
	bool bIsBlocked = false;
	bool bIsStarving = false;

	bool GetIsAlive() const { return Life != EWarsawPocketLife::Fallen; }
	bool operator==(const FWarsawPocketRow&) const = default;
};

enum class EWarsawTruckTrouble : uint8
{
	None,
	NoLanding,
	NoPocket,
	RoadBlocked,
	PurpleDeath
};

/** What the player reads about one captured truck on its way. */
struct FWarsawTruckRow
{
	int32 Number = 0;
	EWarsawPocket Pocket = EWarsawPocket::None;
	EWarsawTruckTrouble Trouble = EWarsawTruckTrouble::None;

	bool operator==(const FWarsawTruckRow&) const = default;
};

/** Everything on the plate, in whole numbers, so that equal models look the same and need no new drawing. */
struct FWarsawHudModel
{
	static constexpr int32 None = -1;

	EWarsawHudMode Mode = EWarsawHudMode::Hidden;
	// The food does not fall yet.
	bool bIsCalm = true;
	TArray<FWarsawPocketRow> Rows;
	// Captured trucks that have not arrived, oldest first.
	TArray<FWarsawTruckRow> Trucks;

	bool bShowsConvoys = false;
	int32 SecondsToConvoy = None;
	int32 ConvoysLeft = 0;
	// None unless the weigh station tells.
	EWarsawRoad NextRoad = EWarsawRoad::None;

	int32 SecondsToLateDivision = None;

	int32 VaultSeconds = 0;
	int32 VaultPercent = 0;
	// 0 whole, 1 burning, 2 burnt.
	TArray<int32> Silos;

	bool operator==(const FWarsawHudModel&) const = default;
};

/** What the model is made of. The seconds come from the rules. */
struct FWarsawHudInput
{
	const FWarsawState& State;
	const FWarsawNumbers& Numbers;
	const TArray<FWarsawTruck>& Trucks;
	float SecondsToConvoy = FWarsawState::NotYet;
	float SecondsToLateDivision = FWarsawState::NotYet;
};

/** One sign on the minimap. */
struct FWarsawMark
{
	FName Id;
	EMinimapIconType Icon = EMinimapIconType::None;
	// Layout point; None = Place counts.
	FName Point;
	FVector2D Place = FVector2D::ZeroVector;
};

/** Mission clock at which the last raid left for each target. */
using FWarsawRaidClocks = TMap<EWarsawRaidTarget, float>;

/** @brief Turns the state of the mission into what the player reads. No world and no widgets, so tests can run it. */
namespace WarsawHudModel
{
	RTS_SURVIVAL_API FWarsawHudModel Make(const FWarsawHudInput& Input);

	/**
	 * @brief Pockets, raids on the crossing and the side targets that still stand. Hidden places are not given away.
	 * @param RaidClocks A raid mark fades by the mission clock, so a time-lapse and a jump cannot leave one behind.
	 */
	RTS_SURVIVAL_API TArray<FWarsawMark> MakeMarks(const FWarsawState& State, const FWarsawNumbers& Numbers,
	                                               const FWarsawRaidClocks& RaidClocks);

	RTS_SURVIVAL_API FName GetPointOfPocket(EWarsawPocket Pocket);
	RTS_SURVIVAL_API FText GetPocketName(EWarsawPocket Pocket);
	/** @return One word where the full name has no room: "Power". */
	RTS_SURVIVAL_API FText GetShortPocketName(EWarsawPocket Pocket);
	RTS_SURVIVAL_API FText GetGiftText(EWarsawPocket Pocket);
	/** @return What is wrong at a living pocket; empty while nothing is. */
	RTS_SURVIVAL_API FText GetAlarmText(const FWarsawPocketRow& Row);
	/** @return "2/3 trucks" until the pocket joins, then "Joined"; "Fallen" at the end. */
	RTS_SURVIVAL_API FText GetProgressText(const FWarsawPocketRow& Row);
	/** @return Why this truck stands still, or that it drives. */
	RTS_SURVIVAL_API FText GetTruckText(const FWarsawTruckRow& Row);
	RTS_SURVIVAL_API FText GetConvoyText(const FWarsawHudModel& Model);
	RTS_SURVIVAL_API FText GetSiloText(int32 SiloState);
	/** @return Minutes and seconds, 1:05. */
	RTS_SURVIVAL_API FText GetTimeText(int32 Seconds);
}
