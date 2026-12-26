// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveProgress.h"
#include "WorldBuilderCaptureWatch.h"
#include "WorldBuilderHappened.h"
#include "WorldBuilderShownActions.h"
#include "WorldBuilderTriggerRunner.h"
#include "WorldBuilderUnitOrders.h"
#include "WorldBuilderWaitingAttack.h"

class ABuriedVehicleSite;
class ACaptureActor;
class UResourceComponent;
class URTSMatchEventSubsystem;
class UWorldBuilderMissionSubsystem;
struct FResourceDropSettings;
struct FRTSMatchEvent;

/** The match as the triggers see it, on the host. UWorldBuilderMissionSubsystem owns it. */
class FWorldBuilderTriggerWorld final : public IWorldBuilderTriggerWorld
{
public:
	/** @param Mission Must live as long as this. */
	explicit FWorldBuilderTriggerWorld(UWorldBuilderMissionSubsystem& Mission);
	virtual ~FWorldBuilderTriggerWorld() override;
	// The match calls it by its address.
	FWorldBuilderTriggerWorld(const FWorldBuilderTriggerWorld&) = delete;
	FWorldBuilderTriggerWorld& operator=(const FWorldBuilderTriggerWorld&) = delete;

	virtual int32 CountUnitsIn(int32 PointKey, EWorldBuilderTriggerSide Side) const override;
	virtual int32 CountArrivals(int32 Key) const override;
	virtual int32 CountLiving(int32 Key) const override;
	virtual int32 GetObjectiveLeft(int32 Objective) const override;
	virtual int32 GetResource(EWorldBuilderTriggerResource Resource, EWorldBuilderTriggerSide Side) const override;
	virtual ERTSGameDifficulty GetDifficulty() const override;
	virtual int32 CountMatching(int32 PointKey, const FWorldBuilderPlace& Search) const override;
	virtual TArray<int32> HoldMatching(int32 PointKey, const FWorldBuilderPlace& Search) override;
	virtual TArray<int32> ListHappened(const FWorldBuilderStatement& Event, bool bNotes) override;
	virtual bool GetDoesFit(int32 Units, const FWorldBuilderPlace& Search) const override;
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
	virtual int32 HoldMade(int32 Units) override;
	virtual EWorldBuilderUnitsState GetStateOf(int32 Units) const override;
	virtual void ForgetCause(int32 Cause) override;
	virtual int32 GetAttackerOf(int32 Cause) const override;
	virtual TOptional<FString> GetNameOf(int32 Key) const override;
	virtual bool GetIsPoint(int32 Key) const override;
	virtual void SetWords(const TArray<FString>& Words) override { M_Words = Words; }
	virtual void NoteBegin(int32 Trigger, EWorldBuilderTriggerPart Part) override;

	/** A squad goes on as another actor, for example with a gun that it has manned. For the triggers it stays the same one. */
	void HandleReplaced(const AActor& Old, AActor& New);
	/** Gathers what has happened to any unit since the last time; call before each look. */
	void BeginLook();
	/**
	 * Goes on with orders that wait for their units, and follows the units that set triggers off or have a mark; call after
	 * each look.
	 */
	void Advance();

	/** @return Where a unit is. A squad is where its first living soldier is. */
	static FVector2D GetPlaceOf(AActor& Unit);
	/** @return Whether what holds a squad is no vehicle. A base building is one that has unfolded. */
	static bool GetIsBuilding(const AActor& Holder);
	/** @return What an action has decided about the match, or Open. */
	EWorldBuilderOutcome GetOutcome() const { return M_Outcome; }
	/** @return Where the last action with a place of this trigger was, or nothing; of its main part only. */
	TOptional<FVector2D> FindLastPlace(int32 Trigger) const;
	/** @return The latest actions that players see, for the PC of the second one. */
	const TArray<FWorldBuilderShownAction>& GetShownActions() const { return M_ShownActions.GetAll(); }

private:
	// For what each action writes.
	FWorldBuilderLogLimit M_LogLimit;

	using FSeenUnit = FWorldBuilderSeenUnit;
	using FHappened = FWorldBuilderHappened;

	/**
	 * What an event was about, who attacked that, or what a variable holds. Its units stand in the list of the mission, under a
	 * number like those of sent units.
	 */
	struct FCause
	{
		// Of the first unit, as long as one was alive; nothing when nobody has seen it.
		TOptional<FVector2D> Place;
		// The place is not that of the unit but of the building or post that the event was about.
		bool bIsPlaceFixed = false;
		// Of the first unit, also after it is lost.
		FString Name;
		TOptional<FSeenUnit> Seen;
		// The number of who attacked it, or INDEX_NONE.
		int32 Attacker = INDEX_NONE;
		// What could have been attacked.
		TArray<TObjectKey<AActor>> Victims;
		// A force that arrives can still get units for a while, or INDEX_NONE.
		int32 Force = INDEX_NONE;
		int32 NextUnit = 0;
		double LastUnitSeconds = 0.0;
		// How many units the force has, as far as the map tells.
		int32 Expected = 0;
		// How often in a row all units that have come were loaded.
		int32 ReadyLooks = 0;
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
	/** @return The units or the building that an event is about, as far as they are alive now. */
	TArray<AActor*> ListCause(const FWorldBuilderStatement& Event) const;
	/** @return Vehicles and whole squads of a side of which somebody is in the region. */
	TArray<AActor*> ListUnitsIn(int32 PointKey, EWorldBuilderTriggerSide Side) const;
	/** @return The units of the latest arrival of a force. */
	TArray<AActor*> ListArrived(int32 Force) const;
	/** @return What was hit in one of these bases, or null. */
	AActor* FindHitInBase(uint8 Owners) const;
	bool GetIsCauseOfEnemy(const FWorldBuilderStatement& Event) const;
	/** @return Whether a unit or force of the map belongs to the enemy. */
	bool GetIsOfEnemy(int32 TargetKey) const;
	/** @return Where an event was that gives a place but no unit, or no unit that is alive. */
	TOptional<FVector2D> FindPlaceOfEvent(const FWorldBuilderStatement& Event) const;
	/** Puts living units under a number, new or not. */
	void NoteUnits(int32 Number, const TArray<AActor*>& Units, bool bIsEnemy);
	/** Asks the match for what the events of the map are about. */
	void ListenToMatch();
	void NoteMatchEvent(const FRTSMatchEvent& Event);
	/** Looks who has come into the regions of the events about any unit, and who has left them. */
	void LookAtRegions();
	/** @return Whether a squad of the map still loads: until then nobody knows where it stands. */
	bool GetIsStillLoading();
	void NoteCrossing(EWorldBuilderStatementKind Kind, int32 RegionKey, AActor& Unit);
	/** @return Which events of this map are about what, in this match. */
	FWorldBuilderHappenedRules MakeRules() const;
	/** @return A number like that of NoteCause, or INDEX_NONE for what is no unit and has no place. */
	int32 NoteHappened(const FHappened& Happened);
	static FSeenUnit See(AActor& Unit);
	/** @return The same for a unit of which only its type is known: one that is trained, or that is gone. */
	static FSeenUnit SeeType(const FTrainingOption& Option);
	/** Looks at the units of the map that conditions ask about, for when they are destroyed. */
	void AdvanceSeen();
	/** @return Whether it fits a search, also its side and region. */
	bool GetFits(const FSeenUnit& Seen, const FWorldBuilderPlace& Search) const;
	/** Remembers who attacked the units of a cause last. */
	void NoteAttacker(int32 Number);
	/** @return A new number for units that a variable will hold, or INDEX_NONE. @param Key A number of units that were sent or noted. */
	int32 HoldUnits(int32 Key);
	/** @return A new number for where a point or unit is now, which does not go with it, or INDEX_NONE. */
	int32 HoldPlace(int32 Key);
	/** @return Where a side has captured something last in a region, or nothing. */
	TOptional<FVector2D> FindLastCapture(int32 PointKey, EWorldBuilderTriggerSide Side) const;
	/** @return The supply crane that a side holds in a region, or null. */
	AActor* FindHeldCrane(int32 PointKey, EWorldBuilderTriggerSide Side) const;
	/** @return What holds a squad of the side in a region, and the squad; or nulls. */
	TPair<AActor*, AActor*> FindSquadInBuilding(int32 PointKey, EWorldBuilderTriggerSide Side) const;
	/** @return The name of a unit in the game, or nothing. */
	static FString GetNameOfUnit(const AActor& Unit);
	/** Follows the units of a cause, and adds those of the same arrival that come later. */
	void AdvanceCause(int32 Number, FCause& Cause);
	void AdvanceCauses();
	/** @return Whether a unit can do what actions ask; also for one that is lost. */
	static bool GetHasLoaded(const AActor* Unit);
	/**
	 * @brief Finds where an action is, once, so that all it does is at the same place; also remembers it for the next action.
	 * @return The action with a PointKey that FindPlace knows until the next action, or nothing when there is no such place.
	 */
	TOptional<FWorldBuilderStatement> ResolvePlace(int32 Trigger, int32 Action, const FWorldBuilderStatement& Statement);
	/** @param Last Where the action before was, if it had a place. */
	TOptional<FVector2D> ChoosePlace(const TOptional<FVector2D>& Last, const FWorldBuilderStatement& Statement);
	/** @return What the place on a line has to be closest to. */
	TOptional<FVector2D> FindNear(const FWorldBuilderPlace& Place);
	/** @return A random place where units can stand, or any when it finds none. */
	FVector2D ThrowPlace(TFunctionRef<FVector2D()> Throw) const;
	bool GetCanStandAt(const FVector2D& Place) const;
	/** @return Where a unit, building or the first unit alive of a force is now. */
	TOptional<FVector2D> FindPlaceOfUnit(int32 UnitKey) const;
	/** @return Where the unit is that the search takes, or nothing when none fits. */
	TOptional<FVector2D> SearchUnit(const FWorldBuilderPlace& Search);
	/** @return Every living unit of the side of a search. */
	TArray<FWorldBuilderFoundUnit> ListForSearch(const FWorldBuilderPlace& Search) const;
	/** @return The squads, vehicles and planes of the sides of a search, whether they fit it or not. */
	TArray<AActor*> ListActorsForSearch(const FWorldBuilderPlace& Search) const;
	/** @param PointKey A point or unit of the map, a number of NoteCause or ChosenPlaceKey. @return Where it is, or nothing. */
	TOptional<FVector2D> FindPlace(int32 PointKey) const;
	/** @return Where a building or force stands on the map. */
	TOptional<FVector2D> FindPlaceOnMap(int32 TargetKey) const;
	/** @return FWorldBuilderShownAction::Numbers for the action. */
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
	/** Texts of objectives and the end screen, with the numbers of the variables in them. */
	void ExecuteWithText(const FWorldBuilderStatement& Statement);
	/** @return The number of these units for the runner, or INDEX_NONE. */
	int32 SendForce(int32 Key);
	int32 CreateUnits(const FWorldBuilderStatement& Statement);
	/** Gives an order to units. @return Whether the action is one. */
	bool TryOrder(const FWorldBuilderStatement& Statement);
	/** @param Key Something of the map, or a number that Execute has returned. */
	void OrderUnits(int32 Key, const FWorldBuilderGivenOrder& Given);
	/** @return A force of the map of which nobody has arrived yet, but that comes by itself; or nothing. */
	TOptional<FWorldBuilderSentUnits> FindComing(int32 Force) const;
	/** @return The place of the first unit of the same force that was sent later, or MAX_int32. */
	int32 FindEndOf(const FWorldBuilderSentUnits& Sent) const;
	/** Gives an order that waits to those of its units that can take it now. */
	void AdvanceOrder(FWorldBuilderWaitingAttack& Waiting);
	/** Flies in units or a building. @return The number of these units for the runner, or INDEX_NONE. */
	int32 BringByAir(const FWorldBuilderStatement& Statement);
	void CallStrike(const FWorldBuilderStatement& Statement, const FVector& Ground);
	/** @param Number What the mission lists the units by. @return Whether a plane is on its way. */
	bool FlyInUnits(const FWorldBuilderStatement& Statement, uint8 Player, const FVector& Ground, int32 Number);
	bool DeliverBuilding(EWorldBuilderBuilding Building, uint8 Player, const FVector& Ground, int32 Number);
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

	// Stands for M_ChosenPlace; far below the numbers of sent units.
	static constexpr int32 ChosenPlaceKey = MIN_int32;

	UWorldBuilderMissionSubsystem& M_Mission;
	EWorldBuilderOutcome M_Outcome = EWorldBuilderOutcome::Open;
	FWorldBuilderShownActions M_ShownActions;
	// By the number that the runner knows them by, which counts down from below INDEX_NONE.
	TMap<int32, FWorldBuilderSentUnits> M_SentUnits;
	// By the same numbers.
	TMap<int32, FCause> M_Causes;
	int32 M_LastSent = INDEX_NONE;
	// The units and forces of the map that a condition asks about, as they were when the first was seen alive last.
	TMap<int32, TOptional<FSeenUnit>> M_LastSeen;
	// Counts the orders in which they were given: they can reach the units in another one.
	int32 M_LastOrder = 0;
	TWeakObjectPtr<URTSMatchEventSubsystem> M_MatchEvents;
	FDelegateHandle M_MatchEventHandle;
	// The kinds of the events about any unit and what players do that the map has.
	TSet<EWorldBuilderStatementKind> M_AskedKinds;
	// Since the last look, and what the triggers look at now.
	TArray<FHappened> M_Coming;
	TArray<FHappened> M_Happened;
	FWorldBuilderRegionWatch M_Regions;
	// Until when the first look at the regions waits for squads that load; 0 when it has not begun to wait.
	double M_LoadingEndSeconds = 0.0;
	bool bM_HasLoaded = false;
	// For the marks in the text of the action that runs now.
	TArray<FString> M_Words;
	// Of the action that runs now.
	FVector2D M_ChosenPlace = FVector2D::ZeroVector;
	// By trigger and part: where its last action with a place was since it began, or nothing when that found none.
	TMap<FIntPoint, TOptional<FVector2D>> M_LastPlaces;
	FRandomStream M_PlaceRandom;
	TArray<FWorldBuilderWaitingAttack> M_WaitingAttacks;
	FWorldBuilderUnitOrders M_UnitOrders;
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
