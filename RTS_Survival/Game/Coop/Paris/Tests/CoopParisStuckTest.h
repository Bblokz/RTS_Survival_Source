// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "CoreMinimal.h"
#include "RTS_Survival/Units/TeamWeapons/Tests/TeamWeaponStateWatch.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/WeakObjectPtrTemplates.h"

class AActor;
struct FMapTestDamageReport;
class ASquadUnit;
class UCoopParisDirector;

namespace CoopParisLineOfFire
{
	/**
	 * @brief Follows the way of a shot from about gun height to the target, on the channel of the unit's own weapons.
	 * @return What stands in between, empty when the way is clear; allies do not count, as for real shots.
	 */
	FString FindBlocker(AActor& Unit, const AActor& Target);
}

/**
 * @brief Finds out what holds an attack move for ever (-RTSParisTest=Held, host only). A squad, a Panzer IV and a Pak 38 go
 * from Invalides to the Arc, and the same three from the north base; then all again without the metro guards. A unit is held
 * when it stands still for long while its target loses no health, or while it has none. A long fight is no fault. Logs RTS_PARIS_HELDTEST.
 */
class FCoopParisStuckTest
{
public:
	FCoopParisStuckTest() = default;
	~FCoopParisStuckTest();
	FCoopParisStuckTest(const FCoopParisStuckTest&) = delete;
	FCoopParisStuckTest& operator=(const FCoopParisStuckTest&) = delete;
	void Step(UWorld& World, const UCoopParisDirector& Director, double Seconds);
	bool GetIsDone() const { return M_Round >= RoundCount; }
	/** @return Whether no unit was ever held in both rounds, also not before it died. Death in a fight is no fault. */
	bool GetHasPassed() const { return GetIsDone() && M_Failed == 0; }

private:
	enum class EEnd : uint8
	{
		Runs,
		Arrived,
		Held,
		Lost
	};

	struct FHit
	{
		double Seconds = 0.0;
		float Damage = 0.f;
		FString Text;
	};

	struct FRunner
	{
		FString Name;
		TWeakObjectPtr<AActor> Unit;
		TWeakObjectPtr<AActor> Target;
		// Where it stood and what health the target had when the present standstill began.
		FVector HeldAt = FVector::ZeroVector;
		float TargetHealth = 0.f;
		double HeldSince = 0.0;
		TMap<TWeakObjectPtr<UObject>, int32> Magazines;
		int32 Shots = 0;
		int32 ShotsAtTarget = 0;
		bool bIsOrdered = false;
		bool bWasHeld = false;
		// Where it stands now and since when, whatever it does there.
		FVector StoodAt = FVector::ZeroVector;
		double StoodSince = 0.0;
		// What hit it in the last moments: the test heals it all the time, so a death needs an explanation.
		TArray<FHit> Hits;
		EEnd End = EEnd::Runs;
	};

	static constexpr int32 RoundCount = 2;

	void BeginRound(UWorld& World, const UCoopParisDirector& Director, double Seconds);
	void AddRunners(UWorld& World, const TCHAR* Side, const FVector& From, const FVector& Goal);
	void ClearSoviets(const UWorld& World, const FVector& Place, double RadiusCm) const;
	void StepRunner(FRunner& Runner, const FVector& Goal, double Seconds) const;
	/** @return False while its soldiers still load or no order was accepted yet. */
	bool TryOrder(FRunner& Runner, const FVector& Goal) const;
	void StrandOne(const FRunner& Runner) const;
	void CountShots(FRunner& Runner) const;
	void RecordHit(const FMapTestDamageReport& Report);
	void LogDeath(const FRunner& Runner, double Seconds) const;
	void LogRunner(const FRunner& Runner, const FVector& Goal, double Seconds, const TCHAR* Moment) const;
	/** @brief Tells whether the Soviets near a held unit have the same trouble: who they fire at, and what is in the way. */
	void LogSoviets(const UWorld& World, double Seconds) const;
	void EndRound(const FVector& Goal, double Seconds);

	TArray<FRunner> M_Runners;
	int32 M_Round = 0;
	int32 M_Failed = 0;
	bool bM_IsRunning = false;
	double M_RoundSeconds = 0.0;
	double M_Now = 0.0;
	FDelegateHandle M_DamageHandle;
	FTeamWeaponStateWatch M_GunStates;
	double M_NextLogSeconds = 0.0;
	double M_NextSovietLogSeconds = 0.0;
};

/** @brief On the guest of the Held case: a soldier whom the host puts beside his squad must be there at once, not slide there. */
class FCoopParisJumpWatch
{
public:
	/** @param Near Where the host strands the soldier; the shafts of the metro, where everybody drops, are far from there. */
	void Step(const UWorld& World, const FVector& Near);
	int32 GetJumps() const { return M_Jumps; }
	int32 GetSlideFrames() const { return M_SlideFrames; }

private:
	TMap<TWeakObjectPtr<const ASquadUnit>, FVector> M_Places;
	int32 M_Jumps = 0;
	int32 M_SlideFrames = 0;
};

#endif
