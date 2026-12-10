// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "CrowRoostTestSubsystem.generated.h"

class ACrowRoost;

enum class ECrowRoostTestStep : uint8
{
	StartGame,
	WaitPerched,
	WaitScatter,
	WatchRealFire,
	Done
};

/**
 * @brief -CrowRoostTest (optionally -CrowRoostTestAt=X,Y): takes the crow roost of the map nearest the given spot
 * (the first one without a spot), or spawns a plain one (no meshes) there when the map has none, checks that its
 * crows sit, puts a Pz IV H of player 1
 * next to it and checks that the crows scatter, that a flying crow can be clicked and takes an attack order from the
 * vehicle, then hits that crow through the human weapon trace channel and checks that exactly that crow dies. Last it
 * orders the vehicle onto another crow and measures for half a minute how many crows its real fire kills (logged, not
 * judged: crows are meant to be hard to hit). Scatter sound checks on the way: one caw when the crows take off, none
 * while the unit stays, none for a hit inside the roost cooldown, none from a second roost inside the world gap, and
 * no more caws during the real-fire watch than the cooldown allows. Logs RTS_CROW_ROOST lines and quits with RTS_CROW_ROOST RESULT PASS|FAIL.
 * Map tests only: compiles to nothing without RTS_WITH_MAP_TESTS.
 */
UCLASS()
class RTS_SURVIVAL_API UCrowRoostTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual bool IsTickableInEditor() const override { return false; }

#if RTS_WITH_MAP_TESTS

private:
	ECrowRoostTestStep M_Step = ECrowRoostTestStep::StartGame;
	TWeakObjectPtr<ACrowRoost> M_Roost;
	// The vehicle put next to the roost; it also takes the attack order on a crow.
	TWeakObjectPtr<AActor> M_Unit;
	double M_StartRealSeconds = -1.0;
	float M_StepStartSeconds = 0.f;
	// Living crows when the real-fire watch began.
	int32 M_LivingAtRealFireStart = 0;
	// When the vehicle was last (re)ordered onto a crow during the real-fire watch.
	float M_LastRealFireOrderSeconds = 0.f;
	int32 M_RealFireOrders = 0;
	// Whether the tested roost came from the map (a spawned plain roost has no sounds).
	bool bM_RoostFromMap = false;
	// Game time of the roost's first scatter sound; below zero = none yet.
	float M_FirstSoundSeconds = -1.f;
	int32 M_Passed = 0;
	int32 M_Failed = 0;

	bool TryStartGame() const;
	void KeepGameRunning() const;
	void FindOrSpawnRoost();
	void PlaceUnitNextToRoost();
	void TickWaitScatter();
	/** Scatter sound checks right after the crows took off: one caw, and a second roost stays silent. */
	void CheckScatterSounds();
	/** @return Whether the world gap since the last crow sound of any roost has passed, so the roost may caw. */
	bool GetIsWorldSoundGapClear() const;
	void ShootFlyingCrow(int32 CrowIndex);
	void StartRealFireWatch();
	void TickWatchRealFire();
	/** @return Whether the vehicle took an attack order on any living crow (found through the click trace). */
	bool OrderUnitOntoAnyLivingCrow();
	void Finish(const FString& Reason);
	void Check(bool bCondition, const FString& Name, const FString& Detail);
	float GetGameSeconds() const;

#endif
};
