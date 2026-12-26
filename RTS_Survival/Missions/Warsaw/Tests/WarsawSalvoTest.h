// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"

class AActor;
class AProjectile;
class AWarsawDirector;

/**
 * @brief Test runs only: puts three tanks close together under the fire of the Citadel battery, again and again, and counts what
 * the first salvo destroys. Script word: Salvo <Stand|Move> <trials> <layout point>. Move = they drive off after the first warning.
 */
struct FWarsawSalvoTest
{
public:
	FString Start(const AWarsawDirector& Director, const TArray<FString>& Words);
	void Step(AWarsawDirector& Director);
	bool GetIsRunning() const { return M_Phase != EPhase::Off; }

private:
	enum class EPhase : uint8
	{
		Off,
		Clearing,
		Waiting,
		Flying
	};

	using FTanks = TArray<TWeakObjectPtr<AActor>>;

	void Step_Clearing(AWarsawDirector& Director, double Now);
	void Step_Waiting(AWarsawDirector& Director, double Now);
	void Step_Flying(const AWarsawDirector& Director, double Now);
	void SpawnTanks(AWarsawDirector& Director);
	/** @brief Nobody but the battery may shoot at the tanks. */
	void RemoveOthers(const AWarsawDirector& Director) const;
	void DriveOff(const AWarsawDirector& Director) const;
	void Judge(double Now);

	// Shared with the answers of the spawner, which may come after this test has ended.
	TSharedPtr<FTanks> M_Tanks;
	TSet<TWeakObjectPtr<AProjectile>> M_Shells;
	FVector M_Place = FVector::ZeroVector;
	FVector M_Away = FVector::ZeroVector;
	EPhase M_Phase = EPhase::Off;
	double M_PhaseAt = 0.0;
	double M_WarnedAt = -1.0;
	int32 M_Trials = 0;
	int32 M_Trial = 0;
	int32 M_DeadCounts[4] = {};
	bool bM_DrivesOff = false;
	bool bM_HasOrdered = false;
};
