// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderLogLimit.h"
#include "WorldBuilderWaitingAttack.h"

class ICommands;
enum class EAbilityID : uint8;
class UCargo;
class UWorldBuilderMissionSubsystem;

/** What comes after an order that a unit is busy with, or was. */
enum class EWorldBuilderOrderStep : uint8
{
	Wait,
	// The order is done: the next one, or for a patrol without a next one the way back.
	Next,
	// The same order once more.
	Again,
	// Somebody else gives the unit its orders now.
	GiveUp
};

/** All that decides about the next step of a unit that has nothing to do at the moment. */
struct FWorldBuilderOrderState
{
	EWorldBuilderUnitOrder Kind = EWorldBuilderUnitOrder::Attack;
	// Nobody else gives it orders. A person can stop or send away their own units at any time.
	bool bIsEnemy = false;
	// It goes with others in a formation, which can stop on the way.
	bool bIsMarch = false;
	bool bIsThere = false;
	// Much closer than that: it can have no other reason to be busy with moving.
	bool bIsAtGoal = false;
	// What it attacks now is destroyed.
	bool bIsFoeGone = false;
	// Something is left that it has to attack.
	bool bHasFoe = false;
	// Nothing is there yet, but it is on its way.
	bool bIsFoeComing = false;
	bool bHasNext = false;
	double IdleSeconds = 0.0;

	EWorldBuilderOrderStep Decide() const;
	/**
	 * @param Active What the unit is busy with.
	 * @return Whether the order is done and only turning or jostling keeps the unit busy. A gun that cannot turn by itself
	 * keeps its vehicle turning for as long as there is something to shoot at.
	 */
	bool GetIsHeldUp(EAbilityID Active) const;
};

/**
 * @brief The orders that triggers have given to units, one after the other for each unit. The queue of the game cannot do it: it
 * has room for 16 orders, nothing can come after a patrol, and an attack on something that is destroyed by then never ends.
 */
class FWorldBuilderUnitOrders
{
public:
	/** @param Mission Must live as long as this. */
	explicit FWorldBuilderUnitOrders(UWorldBuilderMissionSubsystem& Mission);

	void Give(const TArray<AActor*>& Units, const FWorldBuilderGivenOrder& Order, bool bIsEnemy);
	/** Lets units that are done go on with their next order; call after each look. */
	void Advance();
	/** @return Whether an order is about these units as what has to be attacked. */
	bool GetIsAttacked(int32 FoeKey) const;
	/** A squad goes on as another actor; it keeps the orders that are still to come. */
	void Replace(const AActor& Old, AActor& New);

private:
	struct FUnit
	{
		TWeakObjectPtr<AActor> Actor;
		// The first is the one that it carries out.
		TArray<FWorldBuilderGivenOrder> Orders;
		bool bHasStarted = false;
		bool bIsEnemy = false;
		bool bIsMarch = false;
		// Of a patrol: where it began, and whether it is on its way back there.
		FVector2D PatrolStart = FVector2D::ZeroVector;
		bool bGoesBack = false;
		TWeakObjectPtr<AActor> Foe;
		// Since when it has nothing to do.
		TOptional<double> IdleSince;
		// Since when it is only held up.
		TOptional<double> HeldUpSince;
	};

	/** Gives one unit an order, as far as it has no later one. @return Whether the unit begins with it. */
	bool TakeOrder(AActor& Actor, const FWorldBuilderGivenOrder& Order, bool bIsEnemy, bool bIsMarch);
	/** @return Whether the unit still has something to do. */
	bool AdvanceUnit(FUnit& Unit);
	/** @return Whether the unit is busy with an order from here or from somebody else. */
	bool GetIsBusy(FUnit& Unit, ICommands& Commands) const;
	FWorldBuilderOrderState GetState(const FUnit& Unit, double IdleSeconds) const;
	/** Begins the first order of the unit. */
	void Start(FUnit& Unit);
	/** Sends units of the enemy away together, fighting on the way. */
	void March(const TArray<AActor*>& Units, const FVector2D& Place) const;
	/** Units of the enemy that march in a formation would soon follow it again. */
	void TakeFromFormations(AActor& Unit) const;
	/** Sends one unit to a place: to attack, move or retreat. */
	void Send(AActor& Unit, const FVector2D& Goal, EWorldBuilderUnitOrder Kind) const;
	/** Attacks what is closest of the units and buildings with a key. @return What that is, or null. */
	AActor* AttackFoe(AActor& Unit, int32 FoeKey) const;
	/** @return Everything of a key that is alive and hostile to the unit, soldiers instead of their squads. */
	TArray<AActor*> ListFoes(const AActor& Unit, int32 FoeKey) const;
	void EnterBuilding(AActor& Unit, const FVector2D& Place);
	/** @return The closest building with room for the squad, or null. */
	UCargo* FindRoom(AActor& Squad, const FVector2D& Place) const;

	UWorldBuilderMissionSubsystem& M_Mission;
	FWorldBuilderLogLimit M_LogLimit;
	TArray<FUnit> M_Units;
	// Squads that are still on their way to a building, so that others choose another one.
	TMap<TWeakObjectPtr<AActor>, TWeakObjectPtr<UCargo>> M_Entering;
};
