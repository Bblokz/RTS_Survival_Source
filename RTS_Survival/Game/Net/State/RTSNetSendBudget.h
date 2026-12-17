// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** What a send is for; decides which limits it counts against. */
enum class ERTSNetSendClass : uint8
{
	// Unit movement. Counts against the total and against its own lower limit, so that it can never use the
	// whole budget.
	Movement,
	// Things that happened (shots, deaths, orders). Counts against the total only.
	Events,
	// The clock stamp that goes out when nothing else does. Counts against the total only.
	Heartbeat
};

enum class ERTSNetSendBudgetResult : uint8
{
	// The bytes were taken from the budget: send.
	Taken,
	// The connection has no room this frame; an unreliable RPC sent now is dropped by the engine without a
	// word. Nothing was taken.
	ConnectionNotReady,
	// The total budget has too few bytes left. Nothing was taken.
	OverBudget,
	// The total has room, but the send's class has used up its own share. Nothing was taken.
	OverClassLimit
};

/**
 * @brief The host's one cap on what it sends to one client, in bytes per real second, with a lower cap inside it
 * for movement: whatever the units do, the difference between the two stays free for events and heartbeats.
 * Two buckets that fill at their rates and hold at most a short burst; a movement send must fit both.
 * Refill once per frame with a wall clock, then ask TryTake before every send; a send that is refused was not
 * sent and must not be recorded as sent.
 * Reads no clock and no connection: the time and the connection's answer are passed in.
 */
struct FRTSNetSendBudget
{
	static constexpr double DefaultBytesPerSecond = 90000.0;
	static constexpr double DefaultMovementBytesPerSecond = 60000.0;
	// The heartbeats alone take about 380 bytes a second (15 a second, counted as 25 bytes each).
	static constexpr double MinBytesPerSecond = 1000.0;
	// A bucket holds what its rate gives in this long, and at least the largest single send.
	static constexpr double BurstSeconds = 0.1;

	/**
	 * @brief Sets both rates and fills both buckets.
	 * @param TotalBytesPerSecond Zero or less: the default. Not finite or below MinBytesPerSecond:
	 * MinBytesPerSecond.
	 * @param MovementBytesPerSecond The share movement may use, by the same rules, and never above the total.
	 * @param LargestSendBytes The largest single send; no bucket is smaller than this.
	 */
	void SetRate(const double TotalBytesPerSecond, const double MovementBytesPerSecond, const int32 LargestSendBytes)
	{
		const double LargestSend = static_cast<double>(FMath::Max(0, LargestSendBytes));
		M_BytesPerSecond = GetUsableRate(TotalBytesPerSecond, DefaultBytesPerSecond);
		M_MovementBytesPerSecond = FMath::Min(
			GetUsableRate(MovementBytesPerSecond, DefaultMovementBytesPerSecond), M_BytesPerSecond);
		M_CapacityBytes = FMath::Max(M_BytesPerSecond * BurstSeconds, LargestSend);
		M_MovementCapacityBytes = FMath::Max(M_MovementBytesPerSecond * BurstSeconds, LargestSend);
		M_AvailableBytes = M_CapacityBytes;
		M_MovementAvailableBytes = M_MovementCapacityBytes;
	}

	/** @brief Adds what the rates give for the time since the last call. A time that ran back adds nothing. */
	void Refill(const double NowSeconds)
	{
		if (not FMath::IsFinite(NowSeconds))
		{
			return;
		}
		const double ElapsedSeconds = bM_HasRefilled ? NowSeconds - M_LastRefillSeconds : 0.0;
		M_LastRefillSeconds = bM_HasRefilled ? FMath::Max(M_LastRefillSeconds, NowSeconds) : NowSeconds;
		bM_HasRefilled = true;
		if (ElapsedSeconds <= 0.0)
		{
			return;
		}
		M_AvailableBytes = FMath::Min(M_CapacityBytes, M_AvailableBytes + ElapsedSeconds * M_BytesPerSecond);
		M_MovementAvailableBytes = FMath::Min(
			M_MovementCapacityBytes, M_MovementAvailableBytes + ElapsedSeconds * M_MovementBytesPerSecond);
	}

	/**
	 * @brief Asks for room for one send.
	 * @param bIsConnectionReady What UNetConnection::IsNetReady answered this frame.
	 * @return Taken when the bytes left the budget; otherwise why not, and the budget is as before. A send
	 * that fits neither the total nor its class is reported as OverBudget.
	 */
	ERTSNetSendBudgetResult TryTake(const ERTSNetSendClass SendClass, const int32 NumBytes,
	                                const bool bIsConnectionReady)
	{
		if (not bIsConnectionReady)
		{
			return ERTSNetSendBudgetResult::ConnectionNotReady;
		}
		const double WantedBytes = static_cast<double>(FMath::Max(0, NumBytes));
		if (WantedBytes > M_AvailableBytes)
		{
			return ERTSNetSendBudgetResult::OverBudget;
		}
		const bool bIsMovement = SendClass == ERTSNetSendClass::Movement;
		if (bIsMovement && WantedBytes > M_MovementAvailableBytes)
		{
			return ERTSNetSendBudgetResult::OverClassLimit;
		}
		M_AvailableBytes -= WantedBytes;
		M_MovementAvailableBytes -= bIsMovement ? WantedBytes : 0.0;
		return ERTSNetSendBudgetResult::Taken;
	}

	double GetBytesPerSecond() const { return M_BytesPerSecond; }
	double GetMovementBytesPerSecond() const { return M_MovementBytesPerSecond; }
	double GetCapacityBytes() const { return M_CapacityBytes; }
	double GetMovementCapacityBytes() const { return M_MovementCapacityBytes; }
	double GetAvailableBytes() const { return M_AvailableBytes; }
	double GetMovementAvailableBytes() const { return M_MovementAvailableBytes; }

private:
	static double GetUsableRate(const double BytesPerSecond, const double DefaultRate)
	{
		if (not FMath::IsFinite(BytesPerSecond))
		{
			return MinBytesPerSecond;
		}
		if (BytesPerSecond <= 0.0)
		{
			return DefaultRate;
		}
		return FMath::Max(BytesPerSecond, MinBytesPerSecond);
	}

	double M_BytesPerSecond = DefaultBytesPerSecond;
	double M_MovementBytesPerSecond = DefaultMovementBytesPerSecond;
	double M_CapacityBytes = DefaultBytesPerSecond * BurstSeconds;
	double M_MovementCapacityBytes = DefaultMovementBytesPerSecond * BurstSeconds;
	double M_AvailableBytes = DefaultBytesPerSecond * BurstSeconds;
	double M_MovementAvailableBytes = DefaultMovementBytesPerSecond * BurstSeconds;
	double M_LastRefillSeconds = 0.0;
	bool bM_HasRefilled = false;
};
