#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishPersonality.h"

namespace CoopEnemy
{
	constexpr uint8 Soviet = 3;
	constexpr uint8 Both = 3;
	constexpr int64 Horizon = 30000;
	constexpr int32 BankLimit = 40;
	constexpr int32 MaxDeparture = 20;
	constexpr int32 MaxShare = 10;
	constexpr int32 MaxPlanes = 5;
	constexpr int32 MaxRecipe = 64;
}

struct FCoopEnemyLimits
{
	ERTSGameDifficulty Difficulty = ERTSGameDifficulty::Normal;
	ESkirmishPersonality Personality = ESkirmishPersonality::Balanced;
	int32 Army(int64 PlayMs) const;
	int32 Pressure(int64 WarMs) const;
	int32 Positions() const;
};

struct FCoopCharge
{
	uint64 Ticket = 0;
	int32 CV = 0;
	uint8 Owner = 0;
};

struct FCoopCapacity
{
	int32 Count = CoopEnemy::MaxDeparture;
	int32 Share = CoopEnemy::MaxShare;
};

struct FCoopLoad
{
	int32 First = 0;
	int32 Second = 0;
	int32 Total() const
	{
		return First + Second;
	}
	void Add(const FCoopCharge& Charge);
};

/** @brief Keep one ticket across reservation, delivery and combat so a handoff cannot spend twice. */
class FCoopPressureLedger
{
public:
	FCoopLoad Used;
	int32 Limit = 0;
	uint8 Alive = CoopEnemy::Both;
	void Retarget(uint8 Mask);
	bool Admit(FCoopCharge Charge);
	void Absorb(FCoopCharge Charge);
	bool Release(uint64 Ticket);
	bool Contains(uint64 Ticket) const;
	/**
	 * @brief Reserve both sectors atomically while leaving a dispatchable remainder.
	 * @param Pending Stable resolver order including original sector assignment.
	 * @param Capacity Smallest applicable transport and formation limits.
	 * @return Reserved ticket IDs, empty when blocked.
	 */
	TArray<uint64> Reserve(const TArray<FCoopCharge>& Pending, FCoopCapacity Capacity);
private:
	TMap<uint64,FCoopCharge> M_Charged;
};
