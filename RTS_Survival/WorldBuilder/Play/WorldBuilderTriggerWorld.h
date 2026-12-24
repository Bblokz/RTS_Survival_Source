// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilityType/EGlobalAbilityType.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveProgress.h"
#include "WorldBuilderCaptureWatch.h"
#include "WorldBuilderShownActions.h"
#include "WorldBuilderTriggerRunner.h"
#include "WorldBuilderWaitingAttack.h"

class ABuriedVehicleSite;
class ACaptureActor;
class UResourceComponent;
class UWorldBuilderMissionSubsystem;
struct FResourceDropSettings;

/** The match as the triggers see it, on the host. UWorldBuilderMissionSubsystem owns it. */
class FWorldBuilderTriggerWorld final : public IWorldBuilderTriggerWorld
{
public:
	/** @param Mission Must live as long as this. */
	explicit FWorldBuilderTriggerWorld(UWorldBuilderMissionSubsystem& Mission);

	virtual int32 CountUnitsIn(int32 PointKey, EWorldBuilderTriggerSide Side) const override;
	virtual int32 CountArrivals(int32 Key) const override;
	virtual int32 CountLiving(int32 Key) const override;
	virtual int32 GetObjectiveLeft(int32 Objective) const override;
	virtual int32 GetResource(EWorldBuilderTriggerResource Resource, EWorldBuilderTriggerSide Side) const override;
	virtual ERTSGameDifficulty GetDifficulty() const override;
	virtual bool GetIsBaseAttacked(uint8 Owners) const override;
	virtual int32 CountUnitsOf(EWorldBuilderTriggerSide Side) const override;
	virtual int32 CountUnitsOfKind(EWorldBuilderTriggerSide Side, FName UnitId) const override;
	virtual float GetPercentLeft(int32 Key) const override;
	virtual bool GetIsFighting(int32 Key) const override;
	virtual bool GetHoldsCrane(int32 PointKey, EWorldBuilderTriggerSide Side) const override;
	virtual bool GetHasSquadInBuilding(int32 PointKey, EWorldBuilderTriggerSide Side) const override;
	virtual float GetResourcesLeft(int32 PointKey) const override;
	virtual bool GetIsShortOfEnergy(EWorldBuilderTriggerSide Side) const override;
	virtual int32 CountDugOut(int32 PointKey, EWorldBuilderTriggerSide Side) const override;
	virtual int32 CountCaptures(int32 PointKey, EWorldBuilderTriggerSide Side) const override;
	virtual bool GetHoldsCapture(int32 PointKey, EWorldBuilderTriggerSide Side) const override;
	virtual int32 Execute(int32 Trigger, int32 Action, const FWorldBuilderStatement& Statement) override;
	virtual void Report(const FString& Text) override;
	virtual int32 NoteCause(const FWorldBuilderStatement& Event, int32 Known) override;
	virtual void ForgetCause(int32 Cause) override;

	/**
	 * Goes on with orders that wait for their units, and follows the units that set triggers off or have a mark; call after
	 * each look.
	 */
	void Advance();

	/** @return What an action has decided about the match, or Open. */
	EWorldBuilderOutcome GetOutcome() const { return M_Outcome; }
	/** @return The latest actions that players see, for the PC of the second one. */
	const TArray<FWorldBuilderShownAction>& GetShownActions() const { return M_ShownActions.GetAll(); }

private:
	/** What an event was about. Its units stand in the list of the mission, under a number like those of sent units. */
	struct FCause
	{
		// Of the first unit, as long as one was alive.
		FVector2D Place = FVector2D::ZeroVector;
		// A force that arrives can still get units for a while, or INDEX_NONE.
		int32 Force = INDEX_NONE;
		int32 NextUnit = 0;
		double LastUnitSeconds = 0.0;
		// No run needs it any more, but an order may still wait for its units, or a mark follow them.
		bool bIsForgotten = false;
	};

	/** An icon on the minimap that goes where its unit or force goes. */
	struct FMark
	{
		// The action that made it.
		int32 Trigger = INDEX_NONE;
		int32 Action = INDEX_NONE;
		int32 TargetKey = INDEX_NONE;
		EWorldBuilderMarkIcon Icon = EWorldBuilderMarkIcon::Warning;
	};

	/** Something with an end that the players see, for a second player who comes later. */
	struct FRunning
	{
		int32 Trigger = INDEX_NONE;
		int32 Action = INDEX_NONE;
		double EndSeconds = 0.0;
	};

	/** The resource fields that a trigger asks about, as they were at the start. */
	struct FResourceStock
	{
		TArray<TWeakObjectPtr<UResourceComponent>> Fields;
		int64 AtStart = 0;
	};

	/** A vehicle that was buried at the start. */
	struct FBuriedVehicle
	{
		TWeakObjectPtr<ABuriedVehicleSite> Site;
		FVector2D Place = FVector2D::ZeroVector;
		// Who has dug it out, or 0. The site forgets it when the vehicle is lost.
		uint8 Player = 0;
		TWeakObjectPtr<AActor> Vehicle;
	};

	/** Units that get their rank once they are there and have loaded. */
	struct FPromotion
	{
		int32 TargetKey = INDEX_NONE;
		int32 Rank = 1;
		double EndSeconds = 0.0;
		bool bHasUnits = false;
	};

	/** Vehicles that stand still for a while, also those of a force that is still coming. */
	struct FStop
	{
		int32 TargetKey = INDEX_NONE;
		double EndSeconds = 0.0;
	};

	/** A bunker, gun, tower or station that squads can capture. */
	struct FCapturePoint
	{
		TWeakObjectPtr<ACaptureActor> Actor;
		FVector2D Place = FVector2D::ZeroVector;
		FWorldBuilderCaptureWatch Watch;
		double CapturedSeconds = 0.0;
		// The working bunker or gun that has taken its place.
		TWeakObjectPtr<AActor> Replacement;
		bool bHasReplacement = false;
	};

	struct FCapture
	{
		FVector2D Place = FVector2D::ZeroVector;
		int32 Player = 0;
	};

	/** A strike that waits for a free place among the abilities of the player. */
	struct FGivenStrike
	{
		EGlobalAbility Ability = EGlobalAbility::GA_None;
		int32 Charges = 1;
	};

	/** Finds the resource fields and buried vehicles that triggers ask about; they are gone when it matters. */
	void RememberSupplies();
	void RememberResources(int32 PointKey);
	/** @return The vehicle that a side has dug out last in a region, or null. */
	AActor* FindDugOut(int32 PointKey, EWorldBuilderTriggerSide Side) const;
	/** Looks which vehicles were dug out since the last time. */
	void AdvanceBuriedVehicles();
	/** Finds the capture points when a trigger asks about one. */
	void RememberCapturePoints();
	/** Looks what was captured since the last time. */
	void AdvanceCapturePoints();
	/** Looks for the working bunker or gun in the place of one that was captured a moment ago. */
	void FindReplacementOf(FCapturePoint& Point, double Now) const;
	static bool GetIsHeldBy(const FCapturePoint& Point, const TArray<uint8>& Players);
	/** @return Where a unit is. A squad is where its first living soldier is. */
	static FVector2D GetPlaceOf(AActor& Unit);
	/** @return The units or the building that an event is about, as far as they are alive now. */
	TArray<AActor*> ListCause(const FWorldBuilderStatement& Event) const;
	/** @return Vehicles and whole squads of a side of which somebody is in the region. */
	TArray<AActor*> ListUnitsIn(int32 PointKey, EWorldBuilderTriggerSide Side) const;
	/** @return The units of the latest arrival of a force. */
	TArray<AActor*> ListArrived(int32 Force) const;
	/** @return What was hit in one of these bases, or null. */
	AActor* FindHitInBase(uint8 Owners) const;
	bool GetIsCauseOfEnemy(const FWorldBuilderStatement& Event) const;
	/** Follows the units of a cause, and adds those of the same arrival that come later. */
	void AdvanceCause(int32 Number, FCause& Cause);
	void AdvanceCauses();
	/** @param PointKey A point of the map, or a number of NoteCause. @return Where it is, or nothing. */
	TOptional<FVector2D> FindPlace(int32 PointKey) const;
	/** @return Where a building or force stands on the map. */
	FVector2D FindPlaceOnMap(int32 TargetKey) const;
	/** @return What both PCs need to show an action, besides the map: the values of variables in its text, or its place. */
	TArray<int32> ListNumbers(const FWorldBuilderStatement& Statement) const;
	/** @return The number of the player whose base is under attack, or 0. */
	uint8 FindAttackedPlayer(uint8 Owners) const;
	/** @return The numbers of the people that a side stands for; empty for the enemy and for a second player who is not there. */
	TArray<uint8> ListPeople(EWorldBuilderTriggerSide Side) const;
	/** @return The same, and the number of the enemy for the enemy. */
	TArray<uint8> ListPlayers(EWorldBuilderTriggerSide Side) const;
	/** @return The number of the player who has the base of an owner in this match, or 0 when there is no such base. */
	uint8 GetPlayerOfBase(EWorldBuilderOwner Owner) const;
	/** Does what changes the units on the map. @return Whether the action is one of these. */
	bool ExecuteOnUnits(const FWorldBuilderStatement& Statement);
	/** Does what is about the players, objectives and the end of the match. */
	void ExecuteOnMatch(const FWorldBuilderStatement& Statement);
	/** Texts of objectives, films and the end screen, with the numbers of the variables in them. */
	void ExecuteWithText(const FWorldBuilderStatement& Statement);
	/** @return The number of these units for the runner, or INDEX_NONE. */
	int32 SendForce(int32 Key);
	int32 CreateUnits(const FWorldBuilderStatement& Statement);
	/**
	 * @param Key Force of the enemy, or a number that Execute has returned.
	 * @param Place Not for an order to dig in.
	 */
	void OrderUnits(int32 Key, const FVector2D& Place, EWorldBuilderUnitOrder Order);
	/** Gives an order that waits to those of its units that can take it now. */
	void AdvanceOrder(FWorldBuilderWaitingAttack& Waiting) const;
	void GiveOrder(const TArray<AActor*>& Units, const FVector2D& Place, EWorldBuilderUnitOrder Order, bool bIsEnemy) const;
	/** Sends units of one side to a place, fighting on the way. */
	void SendToAttack(const TArray<AActor*>& Units, const FVector2D& Place, bool bIsEnemy) const;
	void SendBack(AActor& Unit, const FVector2D& Goal) const;
	/** Units of the enemy that march in a formation would soon follow it again. */
	void TakeFromFormations(const TArray<AActor*>& Units) const;
	/** Calls a strike, or flies in units or a building. */
	void SendByAir(const FWorldBuilderStatement& Statement, const FVector2D& Place);
	void CallStrike(const FWorldBuilderStatement& Statement, const FVector& Ground);
	void FlyInUnits(const FWorldBuilderStatement& Statement, uint8 Player, const FVector& Ground);
	void DeliverBuilding(EWorldBuilderBuilding Building, uint8 Player, const FVector& Ground);
	/** One crate for each person of the side. */
	void DropCrates(const FWorldBuilderStatement& Statement, const FVector2D& Place);
	void DropCrate(const FVector& Ground, const FResourceDropSettings& Settings);
	void GrantStrike(const FWorldBuilderStatement& Statement);
	/** Gives the next strike when there is a place for its button. */
	void AdvanceGivenStrikes();
	void DestroyTarget(int32 Key);
	void PromoteTarget(int32 Key, int32 Rank);
	void AdvancePromotions();
	void RepairTarget(int32 Key, int32 Percent) const;
	/** Holds vehicles where they are, with their orders. */
	void StopTarget(int32 Key, float Seconds);
	/** Stops who has arrived since the last time, and who was stopped for a shorter time before. */
	void AdvanceStops();
	/** Changes how the enemy base plays from now on. */
	void ChangeEnemyBase(const FWorldBuilderStatement& Statement) const;
	void AddObjectiveTime(int32 Objective, float Seconds);
	void FinishObjective(int32 Objective, bool bIsDone);
	void RevealRegion(const FWorldBuilderStatement& Statement) const;
	void ChangeResource(const FWorldBuilderStatement& Statement, bool bGives) const;
	/** Shows an action on this PC, or in co-op hands it to the director of both PCs. */
	void Show(int32 Trigger, int32 Action, const FWorldBuilderStatement& Statement);
	/** Makes or removes the mark that follows a unit or force. */
	void MarkTarget(int32 Trigger, int32 Action, const FWorldBuilderStatement& Statement);
	/** @return Where the unit of a mark is, as X and Y in centimetres; empty when nothing of it is on the map. */
	TArray<int32> FindMarkedPlace(int32 TargetKey) const;
	/** Tells this PC, or in co-op both, where a mark is now. @param Place Of FindMarkedPlace; empty takes it away. */
	void ShowMark(const FMark& Mark, const TArray<int32>& Place);
	void AdvanceMarks();
	/** Remembers a countdown or a change of the light that starts, and forgets the old one. */
	void NoteRunning(int32 Trigger, int32 Action, const FWorldBuilderStatement& Statement);
	/** Keeps the seconds that are left in the list for a second player who comes later. */
	void AdvanceRunning(TOptional<FRunning>& Running);
	/** @return X and Y of each stop on the way of a force, for the minimap; empty when it goes nowhere. */
	TArray<int32> ListRoute(int32 Force) const;

	UWorldBuilderMissionSubsystem& M_Mission;
	EWorldBuilderOutcome M_Outcome = EWorldBuilderOutcome::Open;
	FWorldBuilderShownActions M_ShownActions;
	// By the number that the runner knows them by, which counts down from below INDEX_NONE.
	TMap<int32, FWorldBuilderSentUnits> M_SentUnits;
	// By the same numbers.
	TMap<int32, FCause> M_Causes;
	int32 M_LastSent = INDEX_NONE;
	TArray<FWorldBuilderWaitingAttack> M_WaitingAttacks;
	TArray<FPromotion> M_Promotions;
	TArray<FStop> M_Stops;
	// By the key of their region.
	TMap<int32, FResourceStock> M_Stocks;
	// In the order in which they were dug out; those that still lie in the ground come last.
	TArray<FBuriedVehicle> M_BuriedVehicles;
	TArray<FCapturePoint> M_CapturePoints;
	TArray<FCapture> M_Captures;
	double M_CapturesSeenSeconds = 0.0;
	TArray<FMark> M_Marks;
	TArray<FGivenStrike> M_GivenStrikes;
	TOptional<FRunning> M_Countdown;
	TOptional<FRunning> M_LightChange;
	// Where trucks are on their way to by air, so that a second building does not come down on the first one. The planes hold
	// weak pointers to it, because they can outlive the triggers.
	TSharedRef<TArray<FVector2D>> M_ComingBuildings = MakeShared<TArray<FVector2D>>();
};
