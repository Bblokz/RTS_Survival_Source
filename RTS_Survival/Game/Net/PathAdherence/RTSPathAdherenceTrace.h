// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTSPathAdherenceSampler.h"
#include "RTSPathAdherenceStats.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

class AActor;
class APawn;
class FArchive;
class UPathFollowingComponent;

namespace RTSPathAdherence
{
	/** The unit one sample is recorded for. */
	struct FRecordedUnit
	{
		// Index of the unit in the measurement's unit list; stays the same for the whole run.
		int32 UnitId = INDEX_NONE;
		EUnitKind Kind = EUnitKind::TrackedVehicle;
		// Names the unit in the trace.
		const AActor* Actor = nullptr;
		// The unit itself when it is a pawn; null for a squad's centre and a team weapon's gun.
		const APawn* Pawn = nullptr;
		// The path follower the sample's path was read from; may be null.
		const UPathFollowingComponent* Follower = nullptr;
	};

	/**
	 * @brief Writes single samples out, next to the sums the measurement logs:
	 * -PathAdherenceTrace=N logs every sample of the first N units of each traced kind that start moving as a
	 * "RTS_PATH_ADHERENCE TRACE" line, and their path as a "TRACE_PATH" line each time it changes.
	 * -PathAdherenceTraceKind=<kind name or all> picks the kinds; without it the two vehicle kinds are traced.
	 * -PathAdherenceDumpCsv=<file> writes one row per moving unit per sample, and one more when it stops, with
	 * the motion a keyframe send rule can be replayed on afterwards.
	 * Both are bounded: the trace by a number of lines, the dump by a number of rows.
	 */
	class FSampleRecorder
	{
	public:
		FSampleRecorder();
		~FSampleRecorder();

		/** @return Whether the command line asks for a trace or a dump. */
		static bool GetIsWanted();

		/**
		 * @param Unit The unit that was sampled.
		 * @param Sample What was read about it; its path points are still valid.
		 * @param Result What the sample worked out.
		 * @param NowSeconds Game time of the sample.
		 */
		void Record(const FRecordedUnit& Unit, const FUnitSample& Sample, const FSampleResult& Result,
		            double NowSeconds);

		/** @brief Writes what the dump still holds in memory to its file. */
		void Flush();

	private:
		enum class ETraceState : uint8
		{
			Undecided,
			Traced,
			NotTraced
		};

		/** @return Whether the unit is traced; decided at the first sample in which it moves. */
		bool UpdateIsTraced(const FRecordedUnit& Unit, const FSampleResult& Result);
		void LogTraceLine(const FRecordedUnit& Unit, const FUnitSample& Sample, const FSampleResult& Result,
		                  double NowSeconds);
		void LogTracePath(const FRecordedUnit& Unit, const FUnitSample& Sample, double NowSeconds);
		void WriteCsvRow(const FRecordedUnit& Unit, const FUnitSample& Sample, const FSampleResult& Result,
		                 double NowSeconds);
		void WriteCsvText(const FString& Text);
		void CloseCsv();

		// Units of each traced kind that are traced; 0 without -PathAdherenceTrace.
		int32 M_TracedUnitsPerKind = 0;
		bool bM_IsKindTraced[NumUnitKinds] = {};
		int32 M_NumTracedOfKind[NumUnitKinds] = {};
		// Indexed by unit id.
		TArray<ETraceState> M_TraceStates;
		int32 M_NumTraceLines = 0;
		bool bM_HasLoggedTraceLimit = false;

		// Owned; null without -PathAdherenceDumpCsv or after the row limit.
		FArchive* M_CsvFile = nullptr;
		int32 M_NumCsvRows = 0;
	};
}

#endif // RTS_WITH_MAP_TESTS
