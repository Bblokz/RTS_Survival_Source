// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "BattalionTestSubsystem.generated.h"

class AEnemyBattalionMuster;

/** One tank of the battalion on its way from the harbour. */
struct FBattalionTestTank
{
	FString Name;
	FVector LastMoved = FVector::ZeroVector;
	double SpawnedAt = 0.;
	double LastMovedAt = 0.;
	double LongestStill = 0.;
	double ArrivedAt = -1.;
	int32 Battalion = 1;
};

/** One tank on its attack: how near it got to the HQ, and how long it stood with no opponent near. */
struct FBattalionTestAttacker
{
	FString Name;
	FVector LastMoved = FVector::ZeroVector;
	FVector StoodAt = FVector::ZeroVector;
	double LastMovedAt = 0.;
	double LongestStill = 0.;
	double NearestHQ = 0.;
	double NearestOpponent = 0.;
};

/**
 * @brief -BattalionValidate on Ger_Berlin: lets the heavy tank battalion gather and attack, destroys it and checks that
 * a second one gathers 25% slower and attacks too. Every tank must get from the harbour to the muster. It also spawns
 * the Horten 229 and the Me 410 and reads their health. Logs RTS_BATTALION_TEST lines and quits.
 * Only built with RTS_WITH_MAP_TESTS.
 */
UCLASS()
class UBattalionTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual TStatId GetStatId() const override;
	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	enum class EStep : uint8 { Settle, FirstGathers, FirstAttacks, SecondGathers, SecondAttacks, Finished };

	EStep M_Step = EStep::Settle;
	int32 M_Failed = 0;
	int32 M_SpawnedAtLaunch = 0;
	double M_StepSeconds = 0.;
	double M_NextSample = 0.;
	TWeakObjectPtr<AEnemyBattalionMuster> M_Muster;
	TMap<TWeakObjectPtr<AActor>, FBattalionTestTank> M_Tanks;
	// Seconds at which each tank of a battalion appeared, by battalion.
	TArray<double> M_Spawns[2];
	TMap<int32, float> M_AircraftHealth;
	TMap<TWeakObjectPtr<AActor>, FBattalionTestAttacker> M_Attackers;
	TArray<FVector> M_PlayerPlaces;
	TArray<FBox> M_Water;
	// Tanks that got into the water by themselves: when, and the longest any of them stayed in.
	TMap<TWeakObjectPtr<AActor>, double> M_WetSince;
	double M_LongestWet = 0.;
	int32 M_WetCount = 0;

	void Begin();
	void SpawnAircraft();
	void CheckAircraft();
	void Sample();
	/** @brief The player's side must outlive the attack, or the map ends before the second battalion. */
	void ProtectPlayer();
	/** @brief Follows the battalion from the muster to the player's base. */
	void SampleAttack();
	/** @brief Any enemy tank on the map that stands in the river or the harbour, not only those of the battalion. */
	void SampleWater();
	void CheckAttack(int32 Battalion);
	/** @brief Puts two attacking tanks on the bed of the harbour and of the river: they must get out by themselves. */
	void SinkTanks();
	bool GetIsInWater(const FVector& Place) const;
	TArray<TWeakObjectPtr<AActor>> M_Sunk;
	TMap<TWeakObjectPtr<AActor>, double> M_OutAfter;
	double M_SunkAt = -1.;
	void DestroyBattalion();
	void CheckBattalion(int32 Battalion);
	void CheckPace();
	void SetStep(EStep Step, const TCHAR* Name);
	void Check(bool bCondition, const TCHAR* Name, const FString& Detail);
	void Finish();
};
