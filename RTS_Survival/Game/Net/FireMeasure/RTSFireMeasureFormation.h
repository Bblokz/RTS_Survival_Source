// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTSFireMeasureTypes.h"
#include "RTS_Survival/Game/Net/PathAdherence/RTSPathAdherenceStats.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "UObject/ObjectKey.h"

#if RTS_WITH_MAP_TESTS

class ASquadController;
class ASquadUnit;
class FArrayProperty;
class UWorld;

namespace RTSFireMeasure
{
	/** The places a soldier is compared with: "squad reference plus the soldier's formation offset". */
	enum class EFormationReference : uint8
	{
		// The squad's centre plus the offset the soldier had from it when the current move started, turned with
		// the direction the centre moves in.
		CentreRotated,
		// The same without the turn.
		CentreFixed,
		// The squad's first soldier plus the offset the soldier had from that one when the current move started.
		FirstSoldier,
		// The squad's first soldier plus the game's own fixed offset for the soldier's place in the squad list
		// (ASquadController::M_SqPath_Offsets): needs no offset message at all.
		FirstSoldierGameTable,
		Count
	};

	inline constexpr int32 NumFormationReferences = static_cast<int32>(EFormationReference::Count);

	/** What a soldier is doing while it is compared; the first that applies, in the order cover, combat, the rest. */
	enum class ESoldierActivity : uint8
	{
		// Follows a path of a squad that is on an ordered move, further than ArrivingDistanceCm from the path's end.
		Marching,
		// The squad is on the move or stopped less than ArrivingHoldSeconds ago, and the soldier is near the end of
		// its path or already stands.
		Arriving,
		// The game's combat flag of the soldier is set and it holds no cover.
		Combat,
		// The soldier holds a cover point: assigned, on its way in, in it or leaving it.
		Cover,
		// The squad stands.
		Standing,
		Count
	};

	inline constexpr int32 NumSoldierActivities = static_cast<int32>(ESoldierActivity::Count);

	inline constexpr int32 NumFormationLimits = 3;
	inline constexpr float FormationLimitsCm[NumFormationLimits] = {25.f, 50.f, 100.f};
	// A soldier within this limit of its reference place is "in formation".
	inline constexpr int32 InFormationLimitIndex = 1;
	inline constexpr float ArrivingDistanceCm = 300.f;
	inline constexpr double ArrivingHoldSeconds = 2.0;

	/** Why the offsets of a squad were taken anew. */
	enum class EOffsetCause : uint8
	{
		// The squad stood and one of its soldiers started on an ordered move.
		MoveStart,
		// The end of the first soldier's path moved while the squad was on the move: a new order.
		Redirect,
		// A soldier fell, joined, or the order of the squad's list changed.
		Membership,
		Count
	};

	inline constexpr int32 NumOffsetCauses = static_cast<int32>(EOffsetCause::Count);

	/** @brief Everything that is summed up for one group of squads; seconds are soldier-seconds of game time. */
	struct FFormationStats
	{
		FFormationStats();

		int32 SquadsSeen = 0;
		int32 SquadsMeasured = 0;
		// Squad-seconds since the squad's first move, and the part of it in which a soldier of the squad moved.
		double SquadSeconds = 0.0;
		double SquadMovingSeconds = 0.0;
		// Living soldiers of measured squads, throttled ones included.
		double AllSoldierSeconds = 0.0;
		// Part of AllSoldierSeconds: the optimizer ticked the soldier's movement less often than it was sampled;
		// these samples are in no other number.
		double ThrottledSoldierSeconds = 0.0;
		double MeasuredSoldierSeconds = 0.0;
		// Part of MeasuredSoldierSeconds: the squad was on an ordered move or stopped less than
		// ArrivingHoldSeconds ago. The distances and the "within" shares are of this time only.
		double OnTheMoveSoldierSeconds = 0.0;
		// Part of MeasuredSoldierSeconds: the soldier moved.
		double MovingSoldierSeconds = 0.0;
		double ActivitySeconds[NumSoldierActivities] = {};

		// Distance between the soldier and its reference place.
		RTSPathAdherence::FHistogram ErrorCm[NumFormationReferences];
		double WithinSeconds[NumFormationReferences][NumFormationLimits] = {};
		double InFormationActivitySeconds[NumFormationReferences][NumSoldierActivities] = {};
		// The soldier moved and was out of formation: the time it would be sent as keyframes of its own.
		double MovingOutOfFormationSeconds[NumFormationReferences] = {};
		// The soldier came to rest out of formation: one keyframe says where.
		int64 RestsOutOfFormation[NumFormationReferences] = {};

		int64 OffsetCaptures[NumOffsetCauses] = {};
		// Soldier offsets handed out by all captures together.
		int64 OffsetsAssigned = 0;
	};

	/** One soldier of a measured squad. */
	struct FFormationSoldier
	{
		TWeakObjectPtr<ASquadUnit> Soldier;
		FVector2D OffsetFromCentre = FVector2D::ZeroVector;
		FVector2D OffsetFromFirst = FVector2D::ZeroVector;
		bool bWasMoving = false;
	};

	/** One squad the measurement follows. */
	struct FFormationSquad
	{
		TWeakObjectPtr<ASquadController> Squad;
		bool bIsTeamWeapon = false;
		// The living soldiers in the order of the squad's own list, as of the last sample.
		TArray<FFormationSoldier> Soldiers;
		// Set by the first move: only from then on the soldiers have offsets to be compared with.
		bool bHasOffsets = false;
		float OffsetYawDegrees = 0.f;
		float MoveYawDegrees = 0.f;
		FVector2D LastCentre = FVector2D::ZeroVector;
		bool bHasLastCentre = false;
		bool bWasOnTheMove = false;
		FVector2D LastGoal = FVector2D::ZeroVector;
		bool bHasLastGoal = false;
		double LastOnTheMoveSeconds = -1000.0;
	};

	/**
	 * @brief Part 2 of the fire measurement: every tenth of a game second it compares every soldier of every squad
	 * with the place a client could work out for it from the squad alone, for the references of
	 * EFormationReference. Reads only.
	 */
	class FFormationMeasure
	{
	public:
		FFormationMeasure();

		/** @brief Once a second: finds the squads that are new. */
		void ScanSquads(UWorld& World);
		void Sample(double NowSeconds, float DeltaSeconds);
		void LogStats(bool bIsFinal, double ElapsedSeconds) const;
		double GetMeasuredSoldierSeconds() const;

	private:
		/** Where the living soldiers of a squad are at one sample. */
		struct FSquadSample
		{
			TArray<ASquadUnit*, TInlineAllocator<12>> Soldiers;
			TArray<FVector2D, TInlineAllocator<12>> Locations;
			FVector2D Centre = FVector2D::ZeroVector;
			// Soldiers that follow a path of a move the squad was ordered to make.
			int32 NumOnOrderedMove = 0;
			bool bHasGoal = false;
			// The end of the first soldier's path.
			FVector2D Goal = FVector2D::ZeroVector;
		};

		/** @return Whether the squad has living soldiers on the ground; fills the sample with them. */
		bool ReadSquad(const ASquadController& Squad, FSquadSample& OutSample) const;
		void SampleSquad(FFormationSquad& Squad, double NowSeconds, float DeltaSeconds);
		/** @return Whether the soldiers of the sample differ from the squad's soldiers of the sample before. */
		bool UpdateMembers(FFormationSquad& Squad, const FSquadSample& Sample) const;
		void CaptureOffsets(FFormationSquad& Squad, const FSquadSample& Sample, EOffsetCause Cause, float FallbackYawDegrees);
		void UpdateMoveDirection(FFormationSquad& Squad, const FSquadSample& Sample, float DeltaSeconds,
		                         bool bMembersChanged) const;
		/**
		 * @brief Compares one soldier with its reference places and books the result.
		 * @param Squad The soldier's squad.
		 * @param Sample Where the squad's soldiers are now.
		 * @param SoldierIndex Index of the soldier in the squad's soldiers and in the sample.
		 * @param bIsSquadArriving Whether the squad is on the move or stopped a moment ago.
		 */
		void SampleSoldier(FFormationSquad& Squad, const FSquadSample& Sample, int32 SoldierIndex,
		                   bool bIsSquadArriving, float DeltaSeconds);
		ESoldierActivity GetActivity(const ASquadUnit& Soldier, bool bIsSquadArriving) const;
		void LogGroup(const TCHAR* GroupName, const FFormationStats& Stats, bool bIsFinal, double ElapsedSeconds) const;

		TArray<FFormationSquad> M_Squads;
		TSet<FObjectKey> M_KnownSquads;
		// Index 0: infantry squads, index 1: team weapon crews.
		FFormationStats M_Stats[2];
		// ASquadController's own list of soldiers, read by reflection: it has no public accessor that only reads.
		const FArrayProperty* M_SquadUnitsProperty = nullptr;
	};
}

#endif // RTS_WITH_MAP_TESTS
