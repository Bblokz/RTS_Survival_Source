// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"

class AActor;
class AWarsawDirector;
struct FWarsawBody;

/**
 * @brief Test runs only: attacks about as a person does. Tanks go first and shoot together at the nearest enemy they see, from the
 * edge of their range; infantry follows and closes in on what is near; guns stay behind. The group waits for its stragglers
 * between two steps, and a reserve comes when the gate is open or half of the front is lost.
 * Enemies behind a wall, to whom only a long way round leads, are left alone, and the group drives past them without stopping.
 * A target that nobody can hurt is left alone for a while, with its whole squad. A howitzer shells guns and vehicles first while the rest holds. When a leading tank is badly hit the whole group drops back.
 * With half of the front gone it goes back to where it came from and waits for the units that are still to come.
 * Script words: Fight <layout point> [layout point]... [Groups=N], and Join for N groups that arrive later. The guard at the
 * headquarters and the Polish posts take no part.
 */
struct FWarsawBattlePlayer
{
public:
	FString Start(AWarsawDirector& Director, const TArray<FString>& Words);
	void Step(AWarsawDirector& Director);
	/** @brief Takes in the units that came since the last call; they drive to the group by themselves. */
	FString Join(AWarsawDirector& Director);

private:
	enum class ERole : uint8 { Tank, Gun, Infantry };

	struct FFighter
	{
		TWeakObjectPtr<AActor> Unit;
		ERole Role = ERole::Infantry;
		bool bIsReserve = false;
		bool bIsHurt = false;
		// On its way to the group; it does not lead and nobody waits for it on the march.
		bool bIsComing = false;
		// One tank calls the group back once only.
		bool bHasCalledBack = false;
		// What it was told last, so that a running order is not given again.
		TWeakObjectPtr<AActor> Target;
		FVector Goal = FVector::ZeroVector;
		double OrderedAt = -1000.0;
		bool bStopsToShoot = false;
	};

	/** What the last search said about the way to a squad or vehicle of the enemy. */
	struct FWay
	{
		bool bIsShort = false;
		double KnownUntil = 0.0;
	};

	/** @return Your fighting units that neither guard the headquarters, nor are Poles, nor fight for this group already. */
	TArray<AActor*> FindNewUnits(const AWarsawDirector& Director) const;
	void AddFighter(AActor& Unit, bool bIsComing);
	int32 CountFront() const;
	void LeadComers();
	/** @return Is the group dropping back or waiting for the next one; then nobody attacks. */
	bool GetIsHoldingOff(const AWarsawDirector& Director);
	void DropBack(const AWarsawDirector& Director, const FVector& Centre);
	/** @return Should the howitzer have this target alone for a while. */
	bool GetIsForHowitzer(AActor& Target, double Distance);
	void Shell(AActor& Target, const FVector& Centre);
	void KeepReserve();
	void DropDead();
	void SendHurtBack();
	void MayBringReserve(const AWarsawDirector& Director);
	/** @return The tanks that lead, or the infantry when no tank is left. */
	TArray<AActor*> GetLeaders() const;
	static FVector GetCentre(const TArray<AActor*>& Units);
	/** @return The nearest enemy of the leaders that they can see and drive to, or null. */
	AActor* FindTarget(const AWarsawDirector& Director, const TArray<AActor*>& Leaders, double& OutDistance);
	/** @return Does the enemy stand at the current goal, or does a way lead there that is not much longer than the straight line. */
	bool GetIsWithinReach(const AWarsawDirector& Director, const FWarsawBody& Enemy, const FVector& From);
	/** @brief Leaves a target alone for a while when shooting at it brings nothing, for example because a wall stands between. */
	void MayGiveUp(AActor& Target);
	void Shoot(AActor& Target, double Distance, const FVector& Centre);
	void Advance(const AWarsawDirector& Director, const FVector& Centre);
	bool GetIsTogether(const FVector& Centre) const;
	/** @return The next place on the way, one step from the centre. */
	static FVector GetStep(const AWarsawDirector& Director, const FVector& Centre, const FVector& Goal, double StepCm);
	void OrderAttack(FFighter& Fighter, AActor& Target);
	/** @param bIsFighting Stops to shoot on the way. */
	void OrderMove(FFighter& Fighter, const FVector& Goal, bool bIsFighting = true);
	void Tell(const TCHAR* Deed, const FVector& Centre, const FString& What);

	TArray<FFighter> M_Fighters;
	TArray<FName> M_Goals;
	FVector M_Rally = FVector::ZeroVector;
	int32 M_FrontAtStart = 0;
	TSet<TWeakObjectPtr<AActor>> M_Guard;
	// Second groups that the script still announces with Join.
	int32 M_GroupsToCome = 0;
	double M_BackUntil = -1.0;
	FVector M_BackPlace = FVector::ZeroVector;
	double M_WaitsForGroupSince = -1.0;
	// When the howitzer began with a target.
	TMap<TWeakObjectPtr<AActor>, double> M_Shelled;
	// What everybody shoots at now, its health when it was last hurt, and when that was.
	TWeakObjectPtr<AActor> M_Target;
	float M_TargetHealth = 0.0f;
	double M_TargetHurtAt = 0.0;
	FString M_TargetName;
	// By squad or vehicle, as the ways are.
	TMap<FString, double> M_GivenUpUntil;
	TMap<FString, FWay> M_Ways;
	int32 M_SearchesLeft = 0;
	// Enemies stand near whom the group cannot get to: an attack move would stop at the wall between.
	bool bM_PassesWall = false;
	double M_OnwardUntil = -1.0;
	double M_Now = 0.0;
	double M_NextStepAt = 0.0;
	double M_NextTellAt = 0.0;
	double M_WaitsSince = -1.0;
};
