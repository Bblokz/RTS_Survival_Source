// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "VelbertTypes.h"

/** Where a spotter comes nearest to a place. */
struct FVelbertPass
{
	float AlongCm = 0.f;
	float DistanceCm = TNumericLimits<float>::Max();
};

/** Who stands in the ring of a lie at the moment. */
struct FVelbertRing
{
	bool bHasPlayer = false;
	bool bHasShield = false;
};

/**
 * @brief The mission clock of Ger_Velbert without a world: glow, flights, targets, conviction, column and the end.
 * The director tells it what happened (Note..., Set...), lets time pass (Advance) and carries out the events it returns.
 * @note Advance walks in fixed steps, so a time-lapse gives the same events in the same order as playing.
 */
class RTS_SURVIVAL_API FVelbertRules
{
public:
	/** @brief Starts from any state: a new mission or a checkpoint. No events are made for what the state already holds. */
	void Start(const FVelbertNumbers& Numbers, const FVelbertState& State);

	void Advance(float Seconds);

	/** @return What was decided since the last call, in order. */
	TArray<FVelbertEvent> TakeEvents();

	const FVelbertState& GetState() const { return M_State; }
	const FVelbertNumbers& GetNumbers() const { return M_Numbers; }

	// ----- What the player decides -----

	void OrderBlackout(bool bIsDark);
	bool GetCanSwitchLie(int32 Lie) const;
	/** @return False when the switch does not work now. */
	bool SwitchLie(int32 Lie, bool bIsLit);
	bool GetCanRaiseDummy(int32 Lie, int32 Dummy) const;
	/** @return False when nothing can be raised there; the price is the business of the caller. */
	bool RaiseDummy(int32 Lie, int32 Dummy);

	// ----- What happened in the world -----

	void NoteHqDeployed();
	void NoteHqLost();
	void NoteSiteDone(EVelbertSite Site);
	void NoteBridgeMended();
	void NoteMillLost(int32 Mill);
	void NoteDummyBurnt(int32 Lie, int32 Dummy);
	/** @brief A destroyed howitzer reaches nothing any more. @param Gun From 0, in the order of the pads of a place. */
	void NoteGunLost(int32 Gun);
	/** @brief A vehicle of either side died inside the ring. */
	void NoteWreck(int32 Lie);
	void SetRing(int32 Lie, const FVelbertRing& Ring);
	void SetBasketLit(int32 Basket, bool bIsLit);
	void NoteGunsReady();
	void NoteGunsDestroyed();
	void NoteTruckLost();
	void NoteColumnAttacked();
	/** @param bSeesUnit Whether a unit of the player stands in sight beside the road of the column. */
	void SetColumnSees(bool bSeesUnit);
	void NoteColumnGone();

	// ----- Questions -----

	float GetGlow(EVelbertPlace Place) const;
	float GetSecondsToFlight() const;
	/** @return What this line would report if the plane flew it now. */
	TMap<EVelbertPlace, float> PredictReports(int32 Line) const;
	/** @return What the guns would take of these reports from the place they stand at; None = nothing in reach. */
	EVelbertPlace ChooseTarget(const TMap<EVelbertPlace, float>& Reports) const;
	int32 GetShellsOfNextSalvo() const;
	/** @return True while a finished tank may drive out: not in the sight of the column. It stays owed until then. */
	static bool GetMayTankLeave(const FVelbertState& State);
	/** @return Repair points per second now; 0 = nobody works, or it is over. */
	float GetRepairRate() const;
	/** @return How far the next tank is, 0-1. */
	float GetRepairShare() const;
	/** @return True when no tank comes any more: all are out, or the workshop packs up for the drive home. */
	bool GetIsRepairOver() const;
	/** @return Whether the guns of this place reach a target there; of the workshop, at least one mill that stands. */
	bool GetIsInReach(EVelbertPlace Place, int32 GunPlace) const;
	/** @return Whether at least one howitzer of this gun place reaches the spot. */
	bool GetIsSpotInReach(const FVector2D& Spot, int32 GunPlace) const;
	static FVelbertPass FindPass(const TArray<FVector2D>& Line, const FVector2D& Place);
	static float GetLength(const TArray<FVector2D>& Line);

	// ----- Developer shortcuts; they use the same paths as play -----

	void FlyNow(int32 Line);
	void AimNow(EVelbertPlace Place);
	void SetConviction(int32 Lie, float Conviction);
	void SendAttackNow();
	void SendTruckNow();
	void AddClueNow();
	void SetHoldLeft(float Seconds);
	void AddRepair(float Points);
	/** @brief Fulfils what the running stage waits for. */
	void FinishStage();

private:
	void Step(float Seconds);
	void Step_Blackout(float Seconds);
	void Step_Flight(float Seconds);
	void Step_Fly(float Seconds);
	void Step_Guns(float Seconds);
	void Step_Trucks();
	void Step_Conviction(float Seconds);
	void Step_Attacks();
	void Step_Column(float Seconds);
	void Step_Hold(float Seconds);
	void Step_Repair(float Seconds);

	void StartStage(EVelbertStageId Stage);
	void EndFlight();
	void PlanNextFlight();
	int32 PickLine() const;
	const TArray<FVector2D>& GetLinePoints(int32 Line) const;
	void Aim(EVelbertPlace Place);
	void SendGunsTo(int32 Place);
	void Fall(int32 Lie);
	float GetConvictionRate(int32 Lie) const;
	void AddClues(EVelbertClue Clue, int32 Count);
	void BreakLie();
	void End(bool bIsWon);
	bool GetIsLieStage() const { return M_State.GetActiveLie() != INDEX_NONE; }
	FVelbertEvent& Tell(EVelbertEventType Type);

	FVelbertNumbers M_Numbers;
	FVelbertState M_State;
	TArray<FVelbertEvent> M_Events;
	// Looked at anew by the director twice a second, so it belongs in no checkpoint.
	FVelbertRing M_Rings[FVelbertState::LieCount];
	bool bM_ColumnSeesUnit = false;
	// Time that did not fill a whole step yet.
	float M_Rest = 0.f;
};
