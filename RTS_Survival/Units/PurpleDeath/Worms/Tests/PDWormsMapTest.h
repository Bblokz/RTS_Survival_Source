// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PDWormsMapTest.generated.h"

class APDWorm;
class AScavengeableObject;

UENUM()
enum class EPDWormsStep : uint8
{
	WaitingForStart,
	Spawning,
	// Drives past an enemy that is ordered to shoot it.
	Passing,
	// Waits until its victim stands there.
	MeetingVictim,
	Attacking,
	// Goes away from its victim and comes back.
	Leaving,
	Returning,
	Dying,
	// The Reclaimer with the wreck of its victim, before it dies.
	FindingWreck,
	Scavenging,
	Finished
};

/**
 * @brief -PDWormsTest: spawns each worm for player 1 and for player 2, lets it drive past an enemy tank, attack it, go
 * away and die. -PDWormsAnchorX= -PDWormsAnchorY= choose the place, -PDWormsOnly=Burrower one worm, -PDWormsStay does
 * not quit. Logs PD_WORMS_TEST; not in shipping.
 */
UCLASS()
class UPDWormsMapTest : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	EPDWormsStep M_Step = EPDWormsStep::WaitingForStart;
	double M_StepStart = 0.0;
	// Where the Reclaimer brings its wreck.
	TWeakObjectPtr<AActor> M_DropOff;
	double M_StartTime = -1.0;
	double M_NextLog = 0.0;
	int32 M_Case = INDEX_NONE;
	int32 M_NumPassed = 0;
	int32 M_NumFailed = 0;
	FVector M_Anchor = FVector::ZeroVector;
	FVector M_Goal = FVector::ZeroVector;
	bool bM_HasOrders = false;

	TWeakObjectPtr<APDWorm> M_Worm;
	TWeakObjectPtr<AActor> M_Victim;

	float M_WormHealth = 0.f;
	float M_VictimHealth = 0.f;
	// While it passes: how long something of it was out of the ground.
	float M_SecondsOut = 0.f;
	// Nearest that its mouth came to the surface of the victim.
	float M_NearestMouth = 0.f;
	double M_WentBelowAt = -1.0;
	float M_HealthBelow = 0.f;
	bool bM_HasLainDead = false;
	// When both of a case were there, and when the victim was hurt for the first time.
	double M_BothSince = -1.0;
	double M_HurtAt = -1.0;
	// When its mouth was last on the victim.
	double M_TouchedAt = -1.0;
	// Since when it stands near enough to bite.
	double M_BesideSince = -1.0;
	// The Lasher took hold of its victim, and where.
	bool bM_WasHeld = false;
	// Of the Lasher once it is wound round its victim, when the last shot at it has landed.
	float M_HealthCoiled = -1.f;
	FVector M_HeldAt = FVector::ZeroVector;

	TWeakObjectPtr<AScavengeableObject> M_Wreck;
	FVector M_WreckStart = FVector::ZeroVector;
	float M_WreckMoved = 0.f;
	bool bM_WreckWasClaimed = false;

	double GetNow() const;
	double GetStepSeconds() const { return GetNow() - M_StepStart; }
	void Enter(EPDWormsStep Step);
	void Check(bool bPassed, const FString& What, const FString& Details = FString());
	void Finish();
	void LogState();

	void TickWaitingForStart();
	/** Lets the test run before the spawner Blueprint has the rows. */
	void AddMissingRows() const;
	void ClearOthers() const;
	void ClearLeftOvers() const;
	void NextCase();
	void TickSpawning();
	void CheckSpawned();
	void TickPassing();
	void TickMeetingVictim();
	void TickAttacking();
	void TickLeaving();
	void TickReturning();
	void TickDying();
	void TickFindingWreck();
	void TickScavenging();

	bool GetIsBurrower() const;
	bool GetIsWormOut() const;
	void WatchMouth();
	void CheckTouchesWhenItHurts();
	void WatchHold();
	/** While it goes away: whether it obeys is asked then, not whether it survives the way. */
	void SetVictimMayShoot(bool bMay);
	void HealWorm() const;
	void OrderMove(const FVector& Goal);
	void OrderAttack(AActor* Unit, AActor* Target) const;
	void Spawn(uint8 Subtype, int32 Owner, const FVector& Location, int32 Slot);
	/** A nest for the side that owns the growth, a drop-off for the other. */
	void MakeHome(const FVector& Location);
	void SpawnDropOff(const FVector& Location, int32 Seat);
	void SpawnVictim(const FVector& Beside);
	/** How the path to its goal looks, for a move that ends early. */
	void LogPath() const;
	void OnSpawned(AActor* Actor, int32 Slot);
	FVector PutOnGround(const FVector& Location) const;
};
