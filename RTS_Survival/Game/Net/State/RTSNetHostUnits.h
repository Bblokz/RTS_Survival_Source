// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSKeyframeSendDecision.h"
#include "RTS_Survival/Game/Net/State/RTSNetUnitId.h"

class AActor;
class UNetConnection;
class UWorld;
struct FRTSNetMoveSender;

/** Counters of the host's unit list for one client, for logs and the net smoke test. */
struct FRTSNetHostUnitsStats
{
	int32 NumPawns = 0;
	// Pawns the client can know by id: their actor channel to it is open.
	int32 NumWithId = 0;
	// Pawns the engine's movement replication carries now: attached to another actor, or just detached.
	int32 NumEngineMoved = 0;
	int32 NumMoving = 0;
	// Summed over the frames: seconds of wall time times the units that moved in them. Bytes sent over this
	// gives the bytes a moving unit costs per second.
	double MovingUnitSeconds = 0.0;
	// Times a pawn was handed to the engine's movement replication (attached) or taken back from it.
	int64 AttachSwitches = 0;
	// Reads in which a pawn's speed was measured from its positions because it reported none, and jumps sent
	// as teleports.
	int64 MeasuredVelocityReads = 0;
	int64 Teleports = 0;
};

/**
 * @brief While a pawn is attached to another actor the engine's movement replication carries it: only that
 * sends what an actor is attached to. It stays on for HoldSeconds after the pawn came loose, because the engine
 * must still tell the client that the pawn has no parent any more; switched off in the same frame, that would
 * never be sent. Pure.
 */
struct FRTSNetAttachHold
{
	static constexpr double HoldSeconds = 1.0;

	/**
	 * @param bIsAttached Whether the pawn has an attach parent now.
	 * @param NowSeconds Wall time.
	 * @return Whether the engine's movement replication must be on for the pawn now.
	 */
	bool Update(bool bIsAttached, double NowSeconds);

	bool GetIsAttached() const { return bM_IsAttached; }

private:
	double M_DetachedAtSeconds = 0.0;
	bool bM_IsAttached = false;
	bool bM_IsHolding = false;
};

/**
 * @brief Host side, one per client: the vehicle and aircraft pawns that client is sent, read once per frame into
 * the move sender. Gives a pawn its unit id once the client can know it (the pawn's actor channel to that client
 * is open), reads where it is and how fast it goes, and hands a pawn that is attached to another actor to the
 * engine's movement replication (FRTSNetAttachHold). Keyframes go out again from the frame the pawn came loose,
 * so the client has them when the engine lets go.
 * Only ever used by the host's ARTSNetStateChannel.
 */
class FRTSNetHostUnits
{
	friend struct FRTSResumeStream;
public:
	/** @brief Adds a vehicle or aircraft pawn; anything else and a pawn that is held already are left out. */
	void AddPawn(AActor* Actor);
	void AddAllOf(UWorld& World);

	/**
	 * @brief Reads every pawn into the sender: drops the ones that are gone, switches attached ones over, names
	 * the ones the client knows by now and sets the state of each for this frame.
	 * @param Connection The client this list is for.
	 * @param HostNowSeconds Host time of this frame, the time base of the stamps.
	 * @param WallSpeedScale See FRTSNetWallTimeRule.
	 * @param RoundTripSeconds The connection's round trip as far as known, for units that are new to the sender.
	 */
	void ReadInto(UNetConnection& Connection, FRTSNetMoveSender& Sender, double HostNowSeconds, double WallSpeedScale,
	              double RoundTripSeconds);

	void PollPresentation(class FRTSNetStateSender& Sender);
	const FRTSNetHostUnitsStats& GetStats() const { return M_Stats; }

	/** @return The unit id an actor has in the stream of a connection; an id that names no unit when it has none. */
	static FRTSNetUnitId GetUnitIdOfActor(const UNetConnection& Connection, const AActor& Actor);
	/** @return Where the pawn is and how fast it says it goes, in game time. */
	static FRTSUnitMoveState ReadMoveState(const AActor& Actor, double HostNowSeconds);

private:
	struct FPawnRow
	{
		TWeakObjectPtr<AActor> Actor;
		FRTSNetUnitId UnitId;
		FRTSNetAttachHold AttachHold;
		// Where the pawn was at the last read and when, to measure the speed of a pawn that reports none.
		FVector LastPosition = FVector::ZeroVector;
		double LastReadSeconds = 0.0;
		bool bHasLastPosition = false;
		// The turn rate of a pawn without a simulating chassis, measured over stretches of wall time.
		double YawSampleSeconds = 0.0;
		float YawSampleDegrees = 0.f;
		float YawRateDegreesPerSecond = 0.f;
		bool bHasYawSample = false;
	};

	/**
	 * @brief The turn rate handed to the send rule, whose own measurement needs decisions at least 0.05 s apart
	 * and so never happens on a host that decides every frame. A simulating chassis says how fast it turns;
	 * anything else (trains, kinematic pawns, aircraft) is measured from its yaw.
	 * @param WallSpeedScale Zero: a paused pawn does not turn.
	 */
	static void FillInYawRate(const AActor& Actor, FRTSUnitMoveState& InOutState, FPawnRow& Row, double WallSpeedScale);
	/** @brief Keeps the engine's movement replication of the pawn as the attach rule says. */
	void UpdateEngineMovement(AActor& Actor, FPawnRow& Row, FRTSNetMoveSender& Sender, double HostNowSeconds);

	TArray<FPawnRow> M_Pawns;
	FRTSNetHostUnitsStats M_Stats;
	double M_LastReadHostSeconds = 0.0;
	bool bM_HasRead = false;
};
