// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PurpleDeathField.h"

namespace PurpleDeathDevour
{
	// ---- Houses ----
	constexpr float ClimbCmPerSecond = 30.f;
	// The coat hangs back by this much per metre away from the side it came from.
	constexpr float ClimbLag = 0.5f;
	// The ragged front and its strings reach this far below and above the middle of the front.
	constexpr float ClimbRaggedCm = 150.f;
	// The shader reads the front as world height plus this, so that 0 means no coat.
	constexpr float CoatHeightBias = 100000.f;
	// Health of a whole house lasts this long. Measured in a played nest: 0.75 of this speed took 168 to 194 s.
	constexpr float EatHouseSeconds = 130.f;
	constexpr float StrainSeconds = 4.f;
	constexpr float DrySeconds = 12.f;

	// ---- Vehicles: of a map without a tuning asset, see UPurpleDeathTuning ----
	constexpr float LightSeconds = 30.f;
	constexpr float MediumSeconds = 45.f;
	constexpr float HeavySeconds = 60.f;
	constexpr float DrivingRate = 1.f / 3.f;
	constexpr float RecoverRate = 2.f;
	constexpr float CaughtShare = 0.1f;
	constexpr float SlowedShare = 0.6f;
	constexpr float SlowedSpeed = 0.6f;
	constexpr float HealShare = 0.05f;
	// Until then a slowed vehicle still turns at full speed, or one with its nose to the nest never gets away.
	constexpr float TurnSlowedShare = 0.8f;
	constexpr float SinkSeconds = 5.f;
	constexpr int32 MaxMounds = 24;
}

/** On the wire as one byte; never renumber. */
enum class EPurpleDeathVehicleSize : uint8
{
	Light = 0,
	Medium = 1,
	Heavy = 2,
	Count
};

/** On the wire as one byte; never renumber. */
enum class EPurpleDeathVehicleState : uint8
{
	// Out of the cover: the coat falls off.
	Free = 0,
	// Or on its way out, see FPurpleDeathWayOut.
	Driving = 1,
	Standing = 2,
	Count
};

/** @brief How fast the cover takes vehicles. Host and guest need the same, for each runs the clocks itself. */
struct RTS_SURVIVAL_API FPurpleDeathVehiclePace
{
	// Seconds that a standing vehicle of each size lasts.
	float LightSeconds = PurpleDeathDevour::LightSeconds;
	float MediumSeconds = PurpleDeathDevour::MediumSeconds;
	float HeavySeconds = PurpleDeathDevour::HeavySeconds;
	// Compared with standing: while driving in the cover, and back outside.
	float DrivingRate = PurpleDeathDevour::DrivingRate;
	float RecoverRate = PurpleDeathDevour::RecoverRate;

	float GetStandingSeconds(EPurpleDeathVehicleSize Size) const;
};

/** @brief How far a vehicle is on the way to being taken, 0 to 1. Runs by itself between two changes of state. */
struct RTS_SURVIVAL_API FPurpleDeathVehicleClock
{
	EPurpleDeathVehicleSize Size = EPurpleDeathVehicleSize::Light;
	EPurpleDeathVehicleState State = EPurpleDeathVehicleState::Free;
	float ShareThen = 0.f;
	float Since = 0.f;
	// Not in the rows and the state: every PC sets it from its own balance.
	FPurpleDeathVehiclePace Pace;

	/** @return Seconds that a standing vehicle of this size lasts in the cover of a map without a tuning asset. */
	static float GetStandingSeconds(EPurpleDeathVehicleSize Size);
	float GetShare(float Time) const;
	void SetState(EPurpleDeathVehicleState NewState, float Time);
	/**
	 * @brief Whether the cover holds the vehicle: from 10 % on, until it was out of the cover for a second. So a share that
	 * runs back, or a vehicle on the edge of the cover, is not caught and freed over and over.
	 */
	bool GetIsHeld(bool bWasHeld, float Time) const;
};

/**
 * @brief Keeps the state of a vehicle steady on a wavering edge of the cover: a new state counts when it has held for a
 * second, and then from the moment it began. So a guest is told once, and the clock is exact.
 */
struct RTS_SURVIVAL_API FPurpleDeathSteadyState
{
	/** @return True when the clock has changed its state. */
	bool Look(FPurpleDeathVehicleClock& Clock, EPurpleDeathVehicleState Seen, float Time);
	bool GetIsWaiting() const { return bM_IsWaiting; }

private:
	EPurpleDeathVehicleState M_Next = EPurpleDeathVehicleState::Free;
	float M_NextSince = 0.f;
	bool bM_IsWaiting = false;
};

/**
 * @brief A vehicle that was ordered out of the cover counts as driving also while it turns or waits for its path. Only for a
 * while at one place, so that a blocked one is taken, and so that new orders alone win no time.
 */
struct RTS_SURVIVAL_API FPurpleDeathWayOut
{
	/**
	 * @brief To be asked at every look at the vehicle, also without an order.
	 * @param bIsOrderedOut It carries out a move whose goal lies outside the cover.
	 * @return Whether it counts as driving.
	 */
	bool Look(bool bIsOrderedOut, const FVector2D& Place, float Time);

private:
	FVector2D M_Place = FVector2D::ZeroVector;
	float M_LastLook = 0.f;
	// Spent at this place under such an order.
	float M_WaitedSeconds = 0.f;
	bool bM_HasPlace = false;
	bool bM_WasOrderedOut = false;
};

/** @brief The front of the coat on one house: lowest where the cover came from last. Heights in world cm. */
struct RTS_SURVIVAL_API FPurpleDeathClimb
{
	float FootZ = 0.f;
	float TopZ = 0.f;
	// Reach of the house from its pivot along the direction in which the cover moved: behind the pivot and in front of it.
	float NearCm = 0.f;
	float FarCm = 0.f;

	/** @return Height of the front above the pivot after climbing for so long; never higher than needed. */
	float GetFrontZ(float Seconds) const;
	/** @return Height of the front on a wall this far from the pivot. */
	static float GetHeightAt(const float FrontZ, const float AlongCm) { return FrontZ - PurpleDeathDevour::ClimbLag * AlongCm; }
	/** @return Seconds after which the whole house is under the coat. */
	float GetWrapSeconds() const;
};

/** @brief A vehicle in the cover, or on its way out of it. */
struct FPurpleDeathVehicleEntry
{
	uint16 Key = 0;
	// FRTSNetAddress::Key; 0 outside a networked match.
	uint64 Address = 0;
	FPurpleDeathVehicleClock Clock;
};

/** @brief A vehicle that is lost to the cover; first it sinks, then it is a mound. */
struct FPurpleDeathTakenEntry
{
	uint16 Key = 0;
	uint64 Address = 0;
	EPurpleDeathVehicleSize Size = EPurpleDeathVehicleSize::Light;
	float Time = 0.f;
	// On the ground.
	FVector Location = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
};

/** @brief A house under the coat. Houses stand in the map, so the place names them on both sides. */
struct FPurpleDeathHouseEntry
{
	FVector Location = FVector::ZeroVector;
	// Direction in which the cover went into the house, 256 steps to the turn.
	uint8 Direction = 0;
	float ClimbTime = 0.f;
	// The growth around it died: the coat stops and dries. PurpleDeath::Never while it lives.
	float StopTime = PurpleDeath::Never;

	bool GetIsStopped() const { return StopTime < PurpleDeath::Never; }
	float GetClimbedSeconds(const float Time) const { return FMath::Max(FMath::Min(Time, StopTime) - ClimbTime, 0.f); }
	float GetDryness(const float Time) const { return FMath::Clamp((Time - StopTime) / PurpleDeathDevour::DrySeconds, 0.f, 1.f); }
};

/** @brief A section that is about to fall: what is heard before. */
struct FPurpleDeathStrainEntry
{
	FVector Location = FVector::ZeroVector;
	float Time = 0.f;
};

namespace PurpleDeathDevour
{
	/**
	 * @brief The cover's own damage never finishes a vehicle that stands in it: the cover takes that one at its time.
	 * One that drives gets all of it, or driving through half dead would be safer than before.
	 * @return The damage to do; never more than Damage.
	 */
	float LimitDamage(float Health, float MaxHealth, float Damage, bool bIsDriving);

	/**
	 * @brief A spine may kill a vehicle that can still leave. From SlowedShare on it is stuck, and the cover gets it.
	 * @param ClockShare How far the cover is with it, 0 to 1.
	 * @param StuckFrom SlowedShare of the balance.
	 * @return The damage to do; never more than Damage.
	 */
	float LimitSpineDamage(float Health, float MaxHealth, float Damage, float ClockShare, float StuckFrom = SlowedShare);

	/**
	 * @brief How much of a wrapped house is eaten, for its coat only; the host alone decides what falls.
	 * @param WrappedSeconds Time since it was wrapped; below 0 it is still climbed.
	 * @param StandingShare Share of the walls that stand.
	 * @return 0 to 1 in even steps, so that a coat is not painted anew all the time.
	 */
	float GetWeakness(float WrappedSeconds, float StandingShare);

	/** @param Slowed SlowedSpeed of the balance. @return Part of its turning speed that a slowed vehicle keeps. */
	float GetTurnSpeed(float ClockShare, float Slowed = SlowedSpeed);
}

/** @brief What happened on this PC so far, for tests and measurements. */
struct FPurpleDeathDevourStats
{
	int32 NumClimbed = 0;
	int32 NumWrapped = 0;
	int32 NumSectionsFallen = 0;
	int32 NumHousesGone = 0;
	int32 NumCaught = 0;
	int32 NumFreed = 0;
	int32 NumTaken = 0;
	int32 NumGone = 0;
	// Host only.
	int32 NumStreetPieces = 0;
	// Most rows about one vehicle in one minute: sent by the host, received by the guest.
	int32 MostRowsPerMinute = 0;
	// Game thread time of this part of the growth alone.
	double SumMs = 0.0;
	double WorstMs = 0.0;
	int32 NumTicks = 0;

	void NoteTick(const double Ms)
	{
		SumMs += Ms;
		WorstMs = FMath::Max(WorstMs, Ms);
		++NumTicks;
	}
	double GetMeanMs() const { return SumMs / FMath::Max(NumTicks, 1); }
};

/** @brief News of the host about houses and vehicles; the whole picture for a guest who joins uses the same form. */
struct RTS_SURVIVAL_API FPurpleDeathDevourNews
{
	// Of one row, which may not pass 1024 bytes.
	static constexpr int32 MaxEntriesPerRow = 24;

	TArray<FPurpleDeathVehicleEntry> Vehicles;
	TArray<FPurpleDeathTakenEntry> Taken;
	TArray<FPurpleDeathHouseEntry> Houses;
	TArray<FPurpleDeathStrainEntry> Strains;

	bool GetIsEmpty() const { return CountEntries() == 0; }
	int32 CountEntries() const { return Vehicles.Num() + Taken.Num() + Houses.Num() + Strains.Num(); }
	/** @brief Moves as many entries as one row takes from Rest into this. */
	void TakeRowFrom(FPurpleDeathDevourNews& Rest);

	/** @param Time Growth time of the row or state: the shares of the clocks are those of that moment. */
	void Encode(TArray<uint8>& Out, float Time) const;
	/** @return False for another version, impossible values or bytes that end too early. */
	static bool Decode(TConstArrayView<uint8> Bytes, float Time, FPurpleDeathDevourNews& Out);

private:
	void Serialize(FArchive& Ar, float Time);
};
