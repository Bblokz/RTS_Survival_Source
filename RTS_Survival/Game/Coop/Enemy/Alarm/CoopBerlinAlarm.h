#pragma once

#include "CoreMinimal.h"

class UGlobalAbility;

enum class ECoopEnemyPhase : uint8
{
	Undetected, AlarmRaised, ActiveWar
};

enum class ECoopDiscovery : uint8
{
	None, Forecourt, Survivor, Aircraft, Strike
};

struct FCoopDiscoveryFact
{
	ECoopDiscovery Cause = ECoopDiscovery::None;
	FVector Location = FVector::ZeroVector;
	int64 Ms = 0;
	uint64 Tick = 0;
	uint8 Seat = 0;
};

struct FCoopBerlinAlarm
{
	FVector2D Centre = FVector2D(-2167, -3000);
	double Radius = 9000;
	double North = -3000;
	TArray<TWeakObjectPtr<UClass>> Overrides;
	int64 Watch = -1;
	int64 NextPoll = 0;
	bool bChecked = false;
	FCoopDiscoveryFact Fact;
	ECoopEnemyPhase Phase = ECoopEnemyPhase::Undetected;

	bool Aircraft(const UGlobalAbility* Ability) const;
	bool Strip(const FVector& Start, const FVector& End, FVector& Hit) const;
	bool Survived(int64 Now, int64 FirstFlee) const;
	bool CheckDue(int64 Now);
	bool Raise(const FCoopDiscoveryFact& Evidence);
};

/** @brief Keep the survivor clock tied to sustained travel, allowing brief pauses between orders. */
struct FCoopRunnerProgress
{
	FVector LastPosition = FVector::ZeroVector;
	int64 LastMove = -1;
	int64 RunningSince = -1;

	bool Sample(const FVector& Position, int64 Now);
};

struct FCoopPatrolChoice
{
	FName Id;
	TArray<uint64> Tickets;
	TArray<int32> Values;
	double First = 0;
	double Second = 0;
	int32 CV = 0;
};

struct FCoopQuietOrders
{
	TArray<uint64> First;
	TArray<uint64> Second;
	static FCoopQuietOrders Choose(TArray<FCoopPatrolChoice> Groups, uint8 Alive, uint8 LessThreatened);
};
