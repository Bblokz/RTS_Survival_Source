// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/GameUI/MiniMap/CustomIcons/MinimapIconTypes.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertCommandsPart.h"
#include "RTS_Survival/Missions/Velbert/Rules/VelbertRules.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"

/** The buttons of the control panel in the tactical map. */
enum class EVelbertPlateButton : uint8
{
	Blackout,
	SwitchLie,
	RaiseDummy,
	Basket,
	MendBridge,
	Count
};

/** Who stands in the ring of the lie. */
enum class EVelbertRingHolder : uint8
{
	Nobody,
	Player,
	Shield,
	Both
};

/** What comes of the next flight when nothing changes. */
enum class EVelbertForecast : uint8
{
	// Its line is not known yet.
	Unknown,
	NothingSeen,
	GunsMoving,
	TooFar,
	Target,
	// Last stage: the workshop would be reported, which is one more clue.
	Clue
};

/** What the last part of the mission waits for. */
enum class EVelbertEndPart : uint8
{
	None,
	ColumnComes,
	ColumnHere,
	HoldWorkshop
};

/** Why the workshop repairs nothing. */
enum class EVelbertRepairPause : uint8
{
	None,
	Blackout,
	NoMill
};

/** How a sign on the map is meant; VelbertHudLook has the colours. */
enum class EVelbertTone : uint8
{
	Plain,
	// Something is lit there.
	Lit,
	Safe,
	Alarm
};

struct FVelbertPrice
{
	ERTSResourceType Kind = ERTSResourceType::Resource_None;
	int32 Amount = 0;

	bool operator==(const FVelbertPrice&) const = default;
};

struct FVelbertWorkshopRow
{
	bool bIsDark = false;
	// What the player asked for; the lamps follow a few seconds later.
	bool bWantsDark = false;
	int32 Glow = 0;
	int32 MillsStanding = 0;

	bool operator==(const FVelbertWorkshopRow&) const = default;
};

/** The next tank of the workshop. */
struct FVelbertRepairRow
{
	// False when no more tanks come.
	bool bIsShown = false;
	int32 Percent = 0;
	int32 TanksDone = 0;
	int32 MostTanks = 0;
	EVelbertRepairPause Pause = EVelbertRepairPause::None;

	bool operator==(const FVelbertRepairRow&) const = default;
};

/** The lie of this stage. */
struct FVelbertLieRow
{
	// INDEX_NONE = this stage has none, or the control bunker is not ours.
	int32 Lie = INDEX_NONE;
	bool bIsLit = false;
	bool bCanSwitch = false;
	int32 Glow = 0;
	int32 ConvictionPercent = 0;
	EVelbertRingHolder Ring = EVelbertRingHolder::Nobody;
	TArray<EVelbertDummy> Dummies;

	bool bHasEmptyPlot = false;
	EVelbertRefusal RaiseRefusal = EVelbertRefusal::None;
	TArray<FVelbertPrice> DummyPrice;

	// False also when the map has no basket or it is used up: then there is no button.
	bool bHasBasket = false;
	bool bIsBasketLit = false;

	bool GetIsShown() const { return Lie != INDEX_NONE; }
	bool operator==(const FVelbertLieRow&) const = default;
};

struct FVelbertFlightRow
{
	bool bIsShown = false;
	bool bIsFlying = false;
	int32 Seconds = 0;
	// Workshop and lies under its line, lit or not. Empty while the line is unknown.
	TArray<EVelbertPlace> Over;
	EVelbertForecast Forecast = EVelbertForecast::Unknown;
	EVelbertPlace Target = EVelbertPlace::None;

	bool operator==(const FVelbertFlightRow&) const = default;
};

struct FVelbertSalvoRow
{
	bool bIsShown = false;
	// None = no salvo is on its way.
	EVelbertPlace Target = EVelbertPlace::None;
	int32 Seconds = 0;
	int32 Shells = 0;

	bool operator==(const FVelbertSalvoRow&) const = default;
};

struct FVelbertBridgeRow
{
	bool bIsShown = false;
	EVelbertRefusal Refusal = EVelbertRefusal::None;
	TArray<FVelbertPrice> Price;

	bool operator==(const FVelbertBridgeRow&) const = default;
};

struct FVelbertEndRow
{
	EVelbertEndPart Part = EVelbertEndPart::None;
	int32 Seconds = 0;
	int32 Clues = 0;
	int32 CluesToBreak = 0;

	bool operator==(const FVelbertEndRow&) const = default;
};

/** Everything on the control panel, in whole numbers, so that equal models look the same and need no new drawing. */
struct FVelbertHudModel
{
	bool bIsShown = false;
	// The control bunker is ours.
	bool bHasPanel = false;
	FVelbertWorkshopRow Workshop;
	FVelbertRepairRow Repair;
	FVelbertLieRow Lie;
	FVelbertFlightRow Flight;
	FVelbertSalvoRow Salvo;
	FVelbertBridgeRow Bridge;
	FVelbertEndRow End;

	bool operator==(const FVelbertHudModel&) const = default;
};

/** The salvo as the guns part sees it: the rules forget a target with the first shot. */
struct FVelbertSalvoFacts
{
	// Negative when unknown.
	float SecondsToImpact = FVelbertState::NotYet;
	// Where shells are falling or about to fall; None while the guns only aim.
	EVelbertPlace InAirOn = EVelbertPlace::None;
	int32 ShellsInAir = 0;
};

/** @brief Remembers what the running salvo is fired at, from the order to fire until its last shell is down. */
class RTS_SURVIVAL_API FVelbertSalvoWatch
{
public:
	void NoteFired(EVelbertPlace Target, int32 Shells);
	/** @param bIsInAir What the guns part says now. @param Seconds Since the last look. */
	void Look(bool bIsInAir, float SecondsToImpact, float Seconds);
	const FVelbertSalvoFacts& GetFacts() const { return M_Facts; }

private:
	FVelbertSalvoFacts M_Facts;
	bool bM_HasBegun = false;
	float M_WaitedSeconds = 0.f;
};

/** What the clock does not know: read from the map and from the commands part. */
struct FVelbertHudFacts
{
	FVelbertRing Ring;
	EVelbertRefusal RaiseRefusal = EVelbertRefusal::None;
	EVelbertRefusal BridgeRefusal = EVelbertRefusal::None;
	TArray<FVelbertPrice> DummyPrice;
	TArray<FVelbertPrice> BridgePrice;
	bool bHasBasket = false;
	bool bIsBasketLit = false;
	FVelbertSalvoFacts Salvo;
};

/** What moves on the map and may be shown. */
struct FVelbertMapFacts
{
	FVelbertSalvoFacts Salvo;
	// Set while the player sees them or they fire.
	TOptional<FVector2D> Guns;
	// Only those that the player sees.
	TArray<FVector2D> Trucks;
	// First vehicle first.
	TArray<FVector2D> Column;
	// The unit of the player that the column sees now.
	TOptional<FVector2D> SeenUnit;
	TOptional<FVector2D> Plane;
	float PlaneYaw = 0.f;
};

/** One sign: an icon on both maps, and a named ring in the tactical map. */
struct FVelbertMark
{
	FName Id;
	EMinimapIconType Icon = EMinimapIconType::None;
	// Layout point; None = Place counts.
	FName Point;
	FVector2D Place = FVector2D::ZeroVector;
	float Yaw = 0.f;
	// Empty = no ring.
	FText Name;
	EVelbertTone Tone = EVelbertTone::Plain;
};

/** @brief Turns the state of the mission into what the player reads. No world and no widgets, so tests can run it. */
namespace VelbertHudModel
{
	RTS_SURVIVAL_API FVelbertHudModel Make(const FVelbertRules& Rules, const FVelbertHudFacts& Facts);
	RTS_SURVIVAL_API TArray<FVelbertMark> MakeMarks(const FVelbertRules& Rules, const FVelbertMapFacts& Facts);

	/** @return Workshop and lies within sight of this line, lit or not, in the order of EVelbertPlace. */
	RTS_SURVIVAL_API TArray<EVelbertPlace> FindPlacesUnder(const FVelbertNumbers& Numbers, int32 Line);
	/** @return What the announced or running flight reports in the end: what it has seen, and what glows ahead of it now. */
	RTS_SURVIVAL_API TMap<EVelbertPlace, float> PredictFlight(const FVelbertRules& Rules);
	/** @return True when this flight sees the lie of the stage and the workshop, and the guns take the workshop because it is brighter. */
	RTS_SURVIVAL_API bool GetIsLieOutshone(const FVelbertRules& Rules);
	/** @return How many of so many equal parts are full; a part that has only begun does not count. */
	RTS_SURVIVAL_API int32 CountFull(float Share, int32 Parts);
	/** @return Index of the first plot where a dummy can be raised, or INDEX_NONE. */
	RTS_SURVIVAL_API int32 FindEmptyPlot(const FVelbertLieState& Lie);
	/** @return True when one of the units stands this near. */
	RTS_SURVIVAL_API bool GetIsSeen(const FVector& Place, const TArray<FVector>& Units, float SightCm);
	/** @return The price in a fixed order; resources that cost nothing are left out. */
	RTS_SURVIVAL_API TArray<FVelbertPrice> MakePrice(const TMap<ERTSResourceType, int32>& Cost);

	RTS_SURVIVAL_API FText GetPlaceName(EVelbertPlace Place);
	RTS_SURVIVAL_API FText GetGlowText(bool bIsLit, int32 Glow);
	/** @return What the switch does to production, or that the lamps are still changing. */
	RTS_SURVIVAL_API FText GetBlackoutNote(const FVelbertWorkshopRow& Row);
	RTS_SURVIVAL_API FText GetRepairTitle(const FVelbertRepairRow& Row);
	/** @return How many tanks have come out of how many. */
	RTS_SURVIVAL_API FText GetRepairCount(const FVelbertRepairRow& Row);
	/** @return Why nothing is repaired; empty while somebody works. */
	RTS_SURVIVAL_API FText GetRepairNote(const FVelbertRepairRow& Row);
	RTS_SURVIVAL_API FText GetDummyText(EVelbertDummy Dummy);
	RTS_SURVIVAL_API FText GetRingText(EVelbertRingHolder Holder);
	/** @return Why no dummy can be raised; empty when one can. */
	RTS_SURVIVAL_API FText GetRaiseNote(const FVelbertLieRow& Row);
	RTS_SURVIVAL_API FText GetRefusalText(EVelbertRefusal Refusal);
	RTS_SURVIVAL_API FText GetPriceText(const TArray<FVelbertPrice>& Price);
	/** @return "Over workshop, lies 1, 2", or that nobody knows the line yet. */
	RTS_SURVIVAL_API FText GetCourseText(const FVelbertFlightRow& Row);
	RTS_SURVIVAL_API FText GetForecastText(const FVelbertFlightRow& Row);
	RTS_SURVIVAL_API FText GetSalvoTitle(const FVelbertSalvoRow& Row);
	/** @return Seconds left of a salvo on its way, otherwise the shells of the next one. */
	RTS_SURVIVAL_API FText GetSalvoValue(const FVelbertSalvoRow& Row);
	RTS_SURVIVAL_API FText GetEndTitle(const FVelbertEndRow& Row);
	RTS_SURVIVAL_API FText GetEndValue(const FVelbertEndRow& Row);
	/** @param bIsDark Whether the valley is dark; the column must not see it lit. */
	RTS_SURVIVAL_API FText GetEndNote(const FVelbertEndRow& Row, bool bIsDark);
	/** @return Minutes and seconds, 1:05. */
	RTS_SURVIVAL_API FText GetTimeText(int32 Seconds);
}
