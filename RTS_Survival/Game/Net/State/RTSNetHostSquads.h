// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once
#include "UObject/ObjectKey.h"

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSKeyframeSendDecision.h"
#include "RTS_Survival/Game/Net/State/RTSNetSquadRoster.h"
#include "RTS_Survival/Game/Net/State/RTSNetSquadSlotId.h"

class AActor;
class ASquadController;
class ASquadUnit;
class UNetConnection;
class UWorld;
struct FRTSNetMoveSender;
struct FRTSNetUnitId;

/**
 * @brief Host side of a networked match: how squads, their soldiers and team weapon guns take part in the
 * engine's replication, set from outside the unit classes.
 * - A soldier stops replicating: a client builds its own puppets from the squad's roster, the engine never
 *   sends the soldier.
 * - A squad controller the host spawned during the match starts replicating, always relevant and at a low
 *   rate, so the engine creates and removes the client's copy. It replicates nothing but that it exists.
 * - A squad controller placed in the map is left alone: the client loaded its own copy with the map, and the
 *   roster names it by its actor name.
 * - A soldier placed in the map is left alone too: the client loaded its own copy, which the engine keeps
 *   moving as before, and such a soldier gets no slot in a roster.
 * - A team weapon gun the host spawned during the match starts replicating with its movement, so the client
 *   sees the gun where the crew pushed it. Only with -RTSNetTeamWeaponGuns: the client's copy of a gun runs
 *   its whole start-up, which nothing holds back on a client yet.
 * Never called in a standalone game.
 */
struct FRTSNetHostSquadSetup
{
	// Updates per second the engine sends for a squad controller: it has nothing that changes.
	static constexpr float SquadNetUpdateFrequency = 1.f;
	// A gun moves at walking pace while it is pushed and stands for the rest of the match.
	static constexpr float GunNetUpdateFrequency = 10.f;
	// The send rule's tolerances for a soldier, wider than a vehicle's: a soldier is small, its movement may
	// tick less often than the host's frames, and it snaps its facing to what it aims at.
	static constexpr float SoldierPositionToleranceCm = 30.f;
	static constexpr float SoldierStandingPositionToleranceCm = 60.f;
	static constexpr float SoldierYawToleranceDegrees = 10.f;
	// A standing soldier only counts as moving again above this speed: a squad that settles into its formation
	// shuffles at 10 to 50 cm/s inside the standing tolerance, and every shuffle would start a prediction.
	static constexpr float SoldierMovingSpeedCmPerSecond = 50.f;

	/** @return The settings of the move sender that carries the soldiers. */
	static FRTSKeyframeSendSettings MakeSoldierSendSettings();

	/** @return Whether the actor is a soldier, a squad controller or a team weapon gun. */
	static bool GetIsSquadActor(const AActor& Actor);
	/**
	 * @brief Sets the replication of one soldier, squad controller or gun as the struct says.
	 * @return False when the actor must be handed in again later: it is not initialized yet, and the engine
	 * only takes a change of its replication after that.
	 */
	static bool TrySetUp(AActor& Actor);
	/**
	 * @return Whether a client must not see the soldier through the roster: a soldier placed in the map (the
	 * client has its own copy), and one that is hidden from the client.
	 */
	static bool GetIsSoldierLeftOut(const ASquadUnit& Soldier);
	/**
	 * @return Whether the soldier is hidden and collides with nothing: held for training, inside a vehicle or a
	 * building. Such a soldier keeps its slot in the roster, marked as hidden, and no movement is sent for it.
	 */
	static bool GetIsSoldierHiddenFromClient(const ASquadUnit& Soldier);
};

/**
 * @brief Pure. Which yaw the client is told for a soldier.
 * A soldier that moves faces along its course; when it sets off or turns about, its body takes about half a
 * second to turn there, and every 10 degrees of that turn would be a correction to send (fourth run: 13 to 15
 * entries per soldier per start, against none on the march). So a moving soldier is sent as facing its
 * course from the start of the turn: the client turns the puppet between two keyframes, as the host's soldier
 * turns. A soldier that keeps moving another way than it faces (it backs off, it is pushed) is sent as it
 * really faces once that lasted longer than a turn takes. A soldier that stands is always sent as it faces.
 */
struct FRTSNetSoldierFacing
{
	// Slower than this a soldier has no course worth facing: it stands, creeps, shuffles into its formation or
	// is nudged, and the direction of such a speed changes from frame to frame.
	static constexpr double MinCourseSpeedCmPerSecond = 150.0;
	// Closer to its course than this the soldier faces it; the yaw tolerance of the soldiers' send rule.
	static constexpr float OnCourseDegrees = 10.f;
	// A soldier off its course for longer than this is not turning towards it; a turn-about takes 0.5 s.
	static constexpr double MaxTurnSeconds = 0.8;
	// A soldier that was off its course counts as on it again only after facing it for this long without a
	// break: one that sways about the 10 degree line would else start the turn allowance anew with every sway.
	static constexpr double BackOnCourseSeconds = 0.3;
	// Faster than this a soldier has left its stand. Well under the speed at which the send rule counts it as
	// moving (FRTSNetHostSquadSetup's moving speed, 50): a soldier begins to turn as it sets off, and by 50 cm/s
	// it has turned further than the yaw tolerance, which sent its half-turned yaw first and its course after.
	static constexpr double StartSpeedCmPerSecond = 10.0;
	// A soldier that sets off from a stand has its course from its first moving read, for this long: it runs up
	// to its marching speed in about 0.4 s while it turns, and sent as it faces meanwhile every read of that
	// turn would be another yaw to send. One that is still slower than MinCourseSpeedCmPerSecond afterwards
	// only shuffles.
	static constexpr double StartSeconds = 0.5;

	/** What the rule remembers of one soldier between two reads. */
	struct FState
	{
		// When the soldier last went from standing to moving; only read while bWasMoving.
		double StartedSeconds = 0.0;
		bool bWasMoving = false;
		// Since when the soldier moves without facing its course; only read while bIsOffCourse.
		double OffCourseSinceSeconds = 0.0;
		// Since when an off-course soldier faces its course again; only read while bIsBackOnCourse.
		double BackOnCourseSinceSeconds = 0.0;
		bool bIsOffCourse = false;
		bool bIsBackOnCourse = false;
	};

	static bool GetHasCourse(const FVector& Velocity)
	{
		return Velocity.SizeSquared2D() > FMath::Square(MinCourseSpeedCmPerSecond);
	}

	static float GetCourseYawDegrees(const FVector& Velocity)
	{
		return static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Velocity.Y, Velocity.X)));
	}

	/** @return Whether a soldier with a course faces away from it by more than OnCourseDegrees. */
	static bool GetIsOffCourse(const float YawDegrees, const FVector& Velocity)
	{
		return GetHasCourse(Velocity)
			&& FMath::Abs(FRotator3f::NormalizeAxis(YawDegrees - GetCourseYawDegrees(Velocity))) > OnCourseDegrees;
	}

	/**
	 * @param SecondsOffCourse For how long GetIsOffCourse held without a break; zero when it does not hold.
	 * @return The yaw to send: the course of a moving soldier that faces it or is still turning to it, else
	 * the yaw the soldier has.
	 */
	static float GetYawToSend(const float YawDegrees, const FVector& Velocity, const double SecondsOffCourse)
	{
		if (not GetHasCourse(Velocity) || SecondsOffCourse > MaxTurnSeconds)
		{
			return YawDegrees;
		}
		return GetCourseYawDegrees(Velocity);
	}

	/**
	 * @brief One read of a soldier: brings the state up to date and answers the yaw to send.
	 * A soldier without a course starts anew. The off-course time runs on through moments on course shorter
	 * than BackOnCourseSeconds.
	 */
	static float Update(FState& InOutState, const float YawDegrees, const FVector& Velocity, const double NowSeconds)
	{
		if (not UpdateHasCourse(InOutState, Velocity, NowSeconds))
		{
			ResetTurn(InOutState);
			return YawDegrees;
		}
		const float CourseYawDegrees = GetCourseYawDegrees(Velocity);
		const bool bFacesAway = FMath::Abs(FRotator3f::NormalizeAxis(YawDegrees - CourseYawDegrees)) > OnCourseDegrees;
		if (bFacesAway && not InOutState.bIsOffCourse)
		{
			InOutState.bIsOffCourse = true;
			InOutState.OffCourseSinceSeconds = NowSeconds;
		}
		if (not bFacesAway && InOutState.bIsOffCourse && not InOutState.bIsBackOnCourse)
		{
			InOutState.BackOnCourseSinceSeconds = NowSeconds;
		}
		InOutState.bIsBackOnCourse = InOutState.bIsOffCourse && not bFacesAway;
		if (InOutState.bIsBackOnCourse && NowSeconds - InOutState.BackOnCourseSinceSeconds >= BackOnCourseSeconds)
		{
			ResetTurn(InOutState);
		}
		const double SecondsOffCourse = InOutState.bIsOffCourse ? NowSeconds - InOutState.OffCourseSinceSeconds : 0.0;
		return SecondsOffCourse > MaxTurnSeconds ? YawDegrees : CourseYawDegrees;
	}

private:
	/**
	 * @return Whether the soldier has a course at this read: it is faster than MinCourseSpeedCmPerSecond, or it
	 * left its stand less than StartSeconds ago and still moves. Notes when it leaves a stand.
	 */
	static bool UpdateHasCourse(FState& InOutState, const FVector& Velocity, const double NowSeconds)
	{
		const bool bIsMoving = Velocity.SizeSquared2D() > FMath::Square(StartSpeedCmPerSecond);
		if (bIsMoving && not InOutState.bWasMoving)
		{
			InOutState.StartedSeconds = NowSeconds;
		}
		InOutState.bWasMoving = bIsMoving;
		return GetHasCourse(Velocity) || (bIsMoving && NowSeconds - InOutState.StartedSeconds <= StartSeconds);
	}

	static void ResetTurn(FState& InOutState)
	{
		InOutState.bIsOffCourse = false;
		InOutState.bIsBackOnCourse = false;
	}
};

/**
 * @brief Pure. Where the host takes a soldier to be between two ticks of its movement.
 * A soldier out of the host's view moves in steps: its movement component ticks every 0.2 or 0.5 s
 * (URTSSquadUnitOptimizer) and the soldier stands in between while it reports its walking speed. Read as it is,
 * every frame of such a wait looks like a soldier that fell behind its own prediction: the send rule corrects
 * the client back to the step, and the client shows the steps. So between two ticks the soldier is taken to walk
 * on from its last step at the speed it reports; at the next tick its real place is read again.
 */
struct FRTSNetSteppedMotion
{
	// A soldier whose movement did not tick for this many of its tick intervals is where it stands, whatever
	// speed it reports: it is blocked, or its interval changed.
	static constexpr double MaxWaitInTickIntervals = 1.5;
	// The soldier is never taken further than one tick interval of walking from its last step: its next step
	// cannot be longer, so a soldier that turns out to be blocked was fed at most one step ahead.
	static constexpr double MaxWalkInTickIntervals = 1.0;

	/**
	 * @param PositionAtLastTick Where the soldier was read when it last stood somewhere new.
	 * @param Velocity What the soldier reports now, in wall time.
	 * @param SecondsSinceLastTick Host seconds (wall time) since that read.
	 * @param TickIntervalSeconds The tick interval the soldier's movement had when it made that step, in game
	 * time as the engine counts it; zero or less: every frame.
	 * @param MovingSpeedCmPerSecond Below this speed a soldier stands.
	 * @param WallSpeedScale Game seconds per wall second (FRTSNetWallTimeRule): the wait is compared with the
	 * interval in game time. Zero: the game stands, and so does the soldier.
	 * @return PositionAtLastTick for a soldier that ticks every frame, stands or waited too long.
	 */
	static FVector GetPositionBetweenTicks(const FVector& PositionAtLastTick, const FVector& Velocity,
	                                       const double SecondsSinceLastTick, const double TickIntervalSeconds,
	                                       const double MovingSpeedCmPerSecond, const double WallSpeedScale = 1.0)
	{
		const double GameSecondsSinceLastTick = SecondsSinceLastTick * WallSpeedScale;
		const bool bIsBetweenTicks = TickIntervalSeconds > 0.0 && GameSecondsSinceLastTick > 0.0
			&& GameSecondsSinceLastTick <= TickIntervalSeconds * MaxWaitInTickIntervals
			&& Velocity.SizeSquared() > FMath::Square(MovingSpeedCmPerSecond);
		if (not bIsBetweenTicks)
		{
			return PositionAtLastTick;
		}
		const double WalkedGameSeconds = FMath::Min(GameSecondsSinceLastTick, TickIntervalSeconds * MaxWalkInTickIntervals);
		// The velocity is per wall second.
		return PositionAtLastTick + Velocity * (WalkedGameSeconds / WallSpeedScale);
	}

	/** The last read that found a soldier somewhere new: one step of its movement. */
	struct FStep
	{
		FVector Position = FVector::ZeroVector;
		double AtSeconds = 0.0;
		// The tick interval the movement showed at that read: the wait that began with the step. The optimizer
		// may write another interval while the wait runs; that one only counts from the next step on, as in the
		// engine, unless the co-op viewer explicitly resets the movement cooldown.
		double TickIntervalSeconds = 0.0;
		bool bIsKnown = false;
	};

	/**
	 * @brief Discard an off-screen walk estimate when the co-op viewer restores continuous movement.
	 * @param Sender Host soldier stream for this connection.
	 * @param UnitId Registered squad slot.
	 * @param Step Last observed movement, updated on a new step.
	 * @param State Wall-time observation, adjusted between movement ticks.
	 * @param TickIntervalSeconds Current movement component interval.
	 * @param WallSpeedScale Game seconds per wall second.
	 * @param bCoop Enables recovery for the co-op stream.
	 */
	static void FeedObservation(FRTSNetMoveSender& Sender, FRTSNetUnitId UnitId, FStep& Step, FRTSUnitMoveState& State,
	                            double TickIntervalSeconds, double WallSpeedScale, bool bCoop);

	static bool GetIsNewStep(const FStep& Step, const FVector& ReadPosition)
	{
		return not Step.bIsKnown || not ReadPosition.Equals(Step.Position, UE_KINDA_SMALL_NUMBER);
	}

	static void SetStep(FStep& OutStep, const FVector& ReadPosition, const double NowSeconds,
	                    const double TickIntervalSecondsNow)
	{
		OutStep.Position = ReadPosition;
		OutStep.AtSeconds = NowSeconds;
		OutStep.TickIntervalSeconds = TickIntervalSecondsNow;
		OutStep.bIsKnown = true;
	}

	/** @return Where a soldier that still stands on its last step is taken to be now. */
	static FVector GetPositionAfterStep(const FStep& Step, const FVector& Velocity, const double NowSeconds,
	                                    const double MovingSpeedCmPerSecond, const double WallSpeedScale)
	{
		return GetPositionBetweenTicks(Step.Position, Velocity, NowSeconds - Step.AtSeconds, Step.TickIntervalSeconds,
		                               MovingSpeedCmPerSecond, WallSpeedScale);
	}
};

/** Counters of the host's squad list for one client, for logs and the net smoke test. */
struct FRTSNetHostSquadsStats
{
	int32 NumSquads = 0;
	// Squads the roster holds: map squads at once, spawned squads once their actor channel to the client is open.
	int32 NumSquadsNamed = 0;
	int32 NumSoldiers = 0;
	// Soldiers whose movement is sent: the client was told of their slot.
	int32 NumSoldiersSent = 0;
	int32 NumMoving = 0;
	// Summed over the frames: seconds of wall time times the soldiers that moved in them.
	double MovingSoldierSeconds = 0.0;
	int64 Teleports = 0;
	int64 SoldiersAdded = 0;
	int64 SoldiersRemoved = 0;
	// Soldiers that went out of sight (into a vehicle or building, held for training) and that came back.
	int64 SoldiersHidden = 0;
	int64 SoldiersShownAgain = 0;
	// Soldiers that replicated again (a new controller took them) and were stopped again.
	int64 SoldiersSetUpAgain = 0;
	// Soldiers given to the soldier sender again after they had left it: their new record carries the epoch on.
	int64 SoldiersAddedWithCarriedEpoch = 0;
};

/**
 * @brief Host side, one per client: the squads that client is told of. Once per frame it compares the soldiers
 * each squad holds with the ones it knew, gives new soldiers a slot in the roster and frees the slots of
 * soldiers that left, and reads where every soldier is into the soldier move sender. A soldier's movement is
 * only sent once the roster message with its slot went out, so the client can always tell whose it is.
 * The squad classes know nothing of this: slot numbers live here, per client.
 * Only ever used by the host's ARTSNetStateChannel.
 */
class FRTSNetHostSquads
{
	friend struct FRTSResumeStream;
	friend class FRTSNetReviewWorldTest;
public:
	/** @brief Sets a soldier, squad controller or gun up for the stream and lists a squad controller. */
	void AddActor(AActor* Actor);
	void AddAllOf(UWorld& World);
	/**
	 * @brief Sets up the actors that were not initialized when they were handed in. Every frame, also before the
	 * client answered: a soldier must stop replicating before the engine first looks at it.
	 */
	void SetUpPendingActors();

	/**
	 * @brief Once per frame: brings the roster up to date and sets the state of every sent soldier in the sender.
	 * @param Connection The client this list is for.
	 * @param HostNowSeconds Host time of this frame, the time base of the stamps.
	 * @param WallSpeedScale See FRTSNetWallTimeRule.
	 * @param RoundTripSeconds The connection's round trip as far as known, for soldiers that are new to the sender.
	 */
	void Update(UNetConnection& Connection, FRTSNetMoveSender& SoldierSender, double HostNowSeconds,
	            double WallSpeedScale, double RoundTripSeconds);

	/**
	 * @brief The client lost track of the roster and asked for it again: everything is sent anew, and every
	 * soldier's movement starts again once its slot went out.
	 */
	void ResendEverything(FRTSNetMoveSender& SoldierSender);

	FRTSNetHostRoster& GetRoster() { return M_Roster; }
	const FRTSNetHostRoster& GetRoster() const { return M_Roster; }
	void PollPresentation(class FRTSNetStateSender& Sender, UNetConnection& Connection);
	const FRTSNetHostSquadsStats& GetStats() const { return M_Stats; }

	/** @return The id the squad has for this client; zero while it has none. */
	uint32 FindSquadId(const AActor* Squad) const;
	const FRTSNetSquadSlotId* FindEventSlot(const AActor& Actor) const
	{
		return M_EventSlots.Find(FObjectKey(&Actor));
	}
	/** @return Whether the soldier has a slot for this client; OutSlotId and bOutIsSent are set then. */
	bool FindSlotOfSoldier(const AActor* Soldier, FRTSNetSquadSlotId& OutSlotId, bool& bOutIsSent) const;
	/**
	 * @brief What the last read made of a soldier with a slot, for the net smoke test.
	 * @param OutLastTickHostSeconds The host time of the read that last found the soldier somewhere new.
	 * @param OutFedPosition Where the sender was told the soldier is (FRTSNetSteppedMotion).
	 * @return Whether the soldier has a slot and was read.
	 */
	bool FindLastReadOfSoldier(const AActor* Soldier, double& OutLastTickHostSeconds, FVector& OutFedPosition) const;

private:
	TMap<FObjectKey, FRTSNetSquadSlotId> M_EventSlots;
	struct FMember
	{
		FObjectKey Identity;
		TWeakObjectPtr<ASquadUnit> Soldier;
		FRTSNetSoldierFacing::FState Facing;
		// Where the soldier was at the last read that found it somewhere else, and when that was: a soldier whose
		// movement ticks rarely stands still between two ticks, and its step is measured over the whole wait.
		FRTSNetSteppedMotion::FStep Step;
		// Where the sender was last told the soldier is: the step, or further along between two ticks.
		FVector FedPosition = FVector::ZeroVector;
		uint8 Slot = 0;
		bool bIsInSender = false;
		bool bSeated = false;
		bool bSeatAnchored = false;
		// The epoch the soldier's next record in the sender starts with: one after its last record's. The slot
		// keeps its timeline on the client when the soldier leaves the sender and enters it again with no roster
		// message in between (out of sight and back within a frame or two).
		uint8 NextStayEpoch = 0;
		// As the roster was last told: see FRTSNetHostSquadSetup::GetIsSoldierHiddenFromClient.
		bool bIsHidden = false;
	};

	struct FSquadRow
	{
		TWeakObjectPtr<ASquadController> Squad;
		TArray<FMember> Members;
		uint32 SquadId = 0;
		// The reliable roster already resolved the controller GUID for this stay.
		uint64 ControllerNetId = 0;
		// Host time before which a soldier that got no slot is not offered to the roster again.
		double NextAddTrySeconds = 0.0;
		bool bHasLoggedFull = false;
	};

	/** @brief Gives the squad its id once the client can find it. */
	void TryNameSquad(UNetConnection& Connection, FSquadRow& Row, double HostNowSeconds);
	void RemoveSquadRow(int32 RowIndex, FRTSNetMoveSender& SoldierSender, double HostNowSeconds);
	/** @brief Frees the slots of soldiers that left the squad and gives a slot to the ones that joined. */
	void SyncMembers(FSquadRow& Row, FRTSNetMoveSender& SoldierSender, double HostNowSeconds);
	void RemoveMember(FSquadRow& Row, int32 MemberIndex, FRTSNetMoveSender& SoldierSender, double HostNowSeconds);
	/** @brief Tells the roster of members that went out of sight or came back, and stops the movement of the first. */
	void SyncHiddenMembers(FSquadRow& Row, FRTSNetMoveSender& SoldierSender);
	/** @brief A soldier that got no slot: the squad waits before it offers one again, and says so once when full. */
	void OnSoldierRefused(FSquadRow& Row, double HostNowSeconds);
	void TakeOutOfSender(const FSquadRow& Row, FMember& Member, FRTSNetMoveSender& SoldierSender);
	/** @return Whether the soldier moves now. */
	bool ReadMember(const FSquadRow& Row, FMember& Member, FRTSNetMoveSender& SoldierSender, double HostNowSeconds,
	                double WallSpeedScale, double RoundTripSeconds, bool bCoop);

	TArray<FSquadRow> M_Squads;
	TArray<TWeakObjectPtr<AActor>> M_Guns;
	// Actors that were not initialized when they were handed in.
	TArray<TWeakObjectPtr<AActor>> M_PendingSetUp;
	FRTSNetHostRoster M_Roster;
	FRTSNetHostSquadsStats M_Stats;
	double M_LastUpdateHostSeconds = 0.0;
	bool bM_HasUpdated = false;
};
