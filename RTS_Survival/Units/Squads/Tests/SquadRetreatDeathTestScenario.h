#pragma once

#include "CoreMinimal.h"

class ASquadController;
class ASquadUnit;
class URTSCoverFinderWorldSubsystem;
class UWorld;

enum class ESquadRetreatDeathTestPhase : uint8
{
	Inactive,
	WaitingForCoverScan,
	FindingSquad,
	WaitingForCover,
	RetreatBeforeDeath,
	RetreatAfterDeath,
	RetreatInPlace,
	RetreatBeforeSquadDies,
	WaitingForSquadRemoval
};

/**
 * @brief Soldiers that died while their squad fell back from cover (2026-12-05 crash report). Puts a player squad
 * in cover, orders it to fall back and kills one soldier on the way: the body must stay unselectable, the retreat
 * must wait for every living soldier, and the squad must be selectable again at the end. Then a retreat to where
 * the squad already stands must end, and a retreat during which the whole squad dies must take the squad away.
 * Started with -SquadRetreatDeathValidate on TestCover; logs RTS_RETREAT_DEATH_TEST lines. Not part of a shipping
 * build.
 */
struct FSquadRetreatDeathTestScenario
{
	void Start();
	void Tick(URTSCoverFinderWorldSubsystem& CoverSubsystem);

private:
	TWeakObjectPtr<ASquadController> M_Squad;
	TWeakObjectPtr<ASquadUnit> M_Victim;
	TArray<TWeakObjectPtr<ASquadUnit>> M_Bodies;
	FVector M_Destination = FVector::ZeroVector;
	float M_PhaseStartWorldSeconds = 0.0f;
	float M_PhaseDeadlineWorldSeconds = 0.0f;
	int32 M_FailedCheckCount = 0;
	ESquadRetreatDeathTestPhase M_Phase = ESquadRetreatDeathTestPhase::Inactive;

	void Check(bool bCondition, const TCHAR* Description, const FString& Details = FString());
	void EnterPhase(const UWorld& World, ESquadRetreatDeathTestPhase NewPhase, float TimeoutSeconds);
	bool GetHasPhaseTimedOut(const UWorld& World) const;
	float GetPhaseSeconds(const UWorld& World) const;
	void Finish(const UWorld& World);

	void TickFindingSquad(UWorld& World);
	void TickWaitingForCover(UWorld& World);
	void TickRetreatBeforeDeath(UWorld& World);
	void TickRetreatAfterDeath(UWorld& World);
	void TickRetreatInPlace(UWorld& World);
	void TickRetreatBeforeSquadDies(UWorld& World);
	void TickWaitingForSquadRemoval(UWorld& World);

	bool OrderRetreat(const FVector& Destination, const TCHAR* Description);
	bool FindRetreatDestination(UWorld& World);
	TArray<ASquadUnit*> GetLivingSoldiers() const;
	FVector GetSoldierCentre() const;
	void CheckBodiesStayUnselectable(const TCHAR* When);
};
