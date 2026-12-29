// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertGroup.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertPart.h"

#include "VelbertEnemyPart.generated.h"

struct FVelbertGarrison;

/**
 * @brief Shield on the ground: garrisons, the attacks on the lies and the division that comes when the lie broke. Units of
 * this part are never in the pool of the skirmish AI.
 * @note Everything starts with the first Step, because a checkpoint names the dead garrisons after Match.
 */
UCLASS()
class RTS_SURVIVAL_API UVelbertEnemyPart : public UVelbertPart
{
	GENERATED_BODY()

public:
	virtual void Hear(const FVelbertEvent& Event) override;
	virtual void Step(float Seconds) override;
	virtual void ApplyCheckpoint(const FVelbertCheckpoint& Checkpoint) override;

	/** @brief Removes a garrison without a fight (checkpoints, console). @param Point Its layout point, for example g_control. */
	void KillGarrison(FName Point);
	/** @brief Kills every unit of the attacks and of the division (console). @return How many. */
	int32 KillAttacks();
	/** @return Units of garrisons, attacks and the division on the map or on their way. */
	int32 CountUnits() const;
	/** @return Units of the attacks on the lies. */
	int32 CountAttackers() const;
	/** @return Per group its units, what each does and how many metres it is from its post. */
	FString Describe() const;

private:
	// ----- Start -----
	void StartEnemy();
	void AddGarrison(const FVelbertGarrison& Row);
	/** @brief Keeps Shield out of the pictures that the tactical map takes in the first seconds. */
	void StepMapPicture();

	// ----- Attacks -----
	void SendAttack(int32 Lie, int32 Number);
	/** @brief Puts an attack on its road. @return False when it must wait, because the player's units see every start. */
	bool TryStartAttack(int32 Lie, int32 Number, bool bMayWait);
	void StepWaitingAttacks(float Seconds);
	/** @brief The rest of the attack on a fallen lie goes on to the next one, to the workshop, or home. */
	void MoveOn(int32 Lie);
	/** @brief Sends the division once the lie broke, and its reserves. Asks the state, so a checkpoint needs no event. */
	void StepDivision();
	void SendDivision(float SecondsAgo);
	void SendReserve();
	/**
	 * @brief Two groups on two roads: one for the workshop, one for the headquarters.
	 * @param DrivenCm How far they have come already (checkpoints).
	 */
	void SendAgainstBase(const TArray<FEnemyPlacementUnit>& Units, bool bMustCome, double DrivenCm);
	void SendEverybodyToWorkshop();
	/** @brief The mission is over: every attacker goes home, nobody new comes. */
	void EndAttacks();
	void SendHome(FVelbertGroup& Group);

	// ----- Groups -----
	FVelbertGroup& AddGroup(FName Name, EVelbertGroupJob Job);
	/**
	 * @return The road of this name, or its second one (name_b) when the player would see the start of the first. None when
	 * the player's units see both and the attack may wait.
	 */
	FName ChooseRoad(FName PathName, bool bMayWait) const;
	/**
	 * @brief Adds a group that drives a path of the layout.
	 * @return Null (reported) when units or path are missing.
	 */
	FVelbertGroup* AddAttackers(FName PathName, EVelbertGroupJob Job, const FVector& Place,
	                            const TArray<FEnemyPlacementUnit>& Units, double DrivenCm);
	/** @return The path to Place without the points that vehicles cannot reach. */
	TArray<FVector> MakeWay(FName PathName, const FVector& Place) const;
	/** @return The nearest end of a road at the edge of the map. */
	FVector FindEdge(const FVector& From) const;
	FVector GetHeadquartersPlace() const;
	TArray<FEnemyPlacementUnit> Scale(const TArray<FEnemyPlacementUnit>& Units) const;
	bool GetIsMapFull() const;
	void ForgetGoneGroups();

	// ----- Spawning -----
	void SpawnSome();
	/** @return How many units it asked for, at most Most. */
	int32 SpawnOfGroup(FVelbertGroup& Group, int32 Most);
	void RequestFighter(FVelbertGroup& Group, int32 Index);
	void OnFighterArrived(int32 GroupId, int32 Index, AActor* Unit);

	TArray<FVelbertGroup> M_Groups;

	/** An attack whose time has come, but whose starts the player's units see. */
	struct FWaitingAttack
	{
		int32 Lie = INDEX_NONE;
		int32 Number = 0;
		float Waited = 0.f;
	};
	TArray<FWaitingAttack> M_WaitingAttacks;

	int32 M_LastGroupId = 0;
	int32 M_ReservesSent = 0;

	// Garrisons that died before they were made.
	TSet<FName> M_DeadPoints;

	bool bM_HasStarted = false;
	bool bM_IsMapPictureOver = false;
	bool bM_IsDivisionSent = false;
	bool bM_AreAttacksOver = false;
};
