// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSPathAdherenceTrace.h"

#if RTS_WITH_MAP_TESTS

#include "AI/Navigation/NavigationTypes.h"
#include "Containers/StringConv.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/NavMovementComponent.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationData.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/PathFollowingComponent/TrackPathFollowingComponent.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleAvoidanceTypes.h"
#include "Serialization/Archive.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSPathAdherenceTrace, Log, All);

namespace RTSPathAdherenceTracePrivate
{
	const TCHAR* const TraceSwitch = TEXT("PathAdherenceTrace=");
	const TCHAR* const TraceKindSwitch = TEXT("PathAdherenceTraceKind=");
	const TCHAR* const DumpCsvSwitch = TEXT("PathAdherenceDumpCsv=");
	const TCHAR* const AllKindsName = TEXT("all");

	// The trace stops after this many sample lines: three units for a little over half an hour.
	constexpr int32 MaxTraceLines = 60000;
	// A TRACE_PATH line shows this many points of a path at most.
	constexpr int32 MaxTracePathPoints = 40;
	constexpr int32 MaxCsvRows = 200000;
	// Path points after the one the unit steers at that a dump row carries, that one included.
	constexpr int32 CsvPathPoints = 6;

	const TCHAR* GetStatusName(const UPathFollowingComponent* Follower)
	{
		if (Follower == nullptr)
		{
			return TEXT("none");
		}
		switch (Follower->GetStatus())
		{
		case EPathFollowingStatus::Idle: return TEXT("idle");
		case EPathFollowingStatus::Waiting: return TEXT("waiting");
		case EPathFollowingStatus::Paused: return TEXT("paused");
		case EPathFollowingStatus::Moving: return TEXT("moving");
		default: return TEXT("unknown");
		}
	}

	FString FormatPoint(const FVector& Point)
	{
		return FString::Printf(TEXT("(%.0f,%.0f)"), Point.X, Point.Y);
	}

	FString FormatPoint(const FVector2D& Point)
	{
		return FString::Printf(TEXT("(%.0f,%.0f)"), Point.X, Point.Y);
	}

	/** @return The part of a trace line that is read from the path follower itself, not from the sample. */
	FString FormatFollower(const UPathFollowingComponent* Follower)
	{
		const TCHAR* const NoPoint = TEXT("none");
		if (Follower == nullptr)
		{
			return FString::Printf(
				TEXT(" status=none path_ptr_id=0 request_id=0 cur_idx=-1 next_idx=-1 n_points=0 seg_a=%s seg_b=%s")
				TEXT(" target=%s"), NoPoint, NoPoint, NoPoint);
		}
		// The path object the follower holds, whatever its status: a path kept after the move ended shows here.
		const FNavPathSharedPtr HeldPath = Follower->GetPath();
		const int32 CurrentIndex = static_cast<int32>(Follower->GetCurrentPathIndex());
		const int32 NextIndex = static_cast<int32>(Follower->GetNextPathIndex());
		int32 NumPoints = 0;
		FString SegmentStart = NoPoint;
		FString SegmentEnd = NoPoint;
		if (HeldPath.IsValid())
		{
			const TArray<FNavPathPoint>& PathPoints = HeldPath->GetPathPoints();
			NumPoints = PathPoints.Num();
			SegmentStart = PathPoints.IsValidIndex(CurrentIndex) ? FormatPoint(PathPoints[CurrentIndex].Location) : SegmentStart;
			SegmentEnd = PathPoints.IsValidIndex(NextIndex) ? FormatPoint(PathPoints[NextIndex].Location) : SegmentEnd;
		}
		// The follower's target is only set while it moves along a path.
		const bool bHasTarget = Follower->GetStatus() == EPathFollowingStatus::Moving && HeldPath.IsValid();
		const FString Target = bHasTarget ? FormatPoint(Follower->GetCurrentTargetLocation()) : FString(NoPoint);
		return FString::Printf(
			TEXT(" status=%s path_ptr_id=%u request_id=%u cur_idx=%d next_idx=%d n_points=%d seg_a=%s seg_b=%s")
			TEXT(" target=%s"),
			GetStatusName(Follower), HeldPath.IsValid() ? PointerHash(HeldPath.Get()) : 0u,
			Follower->GetCurrentRequestId().GetID(), CurrentIndex, NextIndex, NumPoints, *SegmentStart, *SegmentEnd,
			*Target);
	}

	/** @return The part of a trace line only a vehicle's path follower can give. */
	FString FormatVehicleFollower(const UPathFollowingComponent* Follower)
	{
		// IsReversing is not const; nothing is changed through this pointer.
		UTrackPathFollowingComponent* VehicleFollower =
			Cast<UTrackPathFollowingComponent>(const_cast<UPathFollowingComponent*>(Follower));
		if (VehicleFollower == nullptr)
		{
			return TEXT(" driving_dest=none stuck=0 follower_reversing=0 avoid_mode=none avoid_push=0.00 backoff_s=0.0");
		}
		const FVehicleAvoidanceState& Avoidance = VehicleFollower->GetVehicleAvoidanceState();
		const bool bIsFlocking = Avoidance.Mode == EVehicleAvoidanceMode::Flocking;
		return FString::Printf(
			TEXT(" driving_dest=%s stuck=%d follower_reversing=%d avoid_mode=%s avoid_push=%.2f backoff_s=%.1f"),
			*FormatPoint(VehicleFollower->GetCurrentDrivingDestination()), VehicleFollower->GetIsStuck() ? 1 : 0,
			VehicleFollower->IsReversing() ? 1 : 0, bIsFlocking ? TEXT("flocking") : TEXT("driving"),
			Avoidance.LastPush, FMath::Max(Avoidance.BackOffSecondsLeft, 0.f));
	}
}

namespace RTSPathAdherence
{
	FSampleRecorder::FSampleRecorder()
	{
		using namespace RTSPathAdherenceTracePrivate;
		const TCHAR* const CommandLine = FCommandLine::Get();
		FParse::Value(CommandLine, TraceSwitch, M_TracedUnitsPerKind);
		M_TracedUnitsPerKind = FMath::Max(M_TracedUnitsPerKind, 0);

		FString KindName;
		const bool bHasKindName = FParse::Value(CommandLine, TraceKindSwitch, KindName);
		for (int32 KindIndex = 0; KindIndex < NumUnitKinds; ++KindIndex)
		{
			const EUnitKind Kind = static_cast<EUnitKind>(KindIndex);
			const bool bIsVehicle = Kind == EUnitKind::TrackedVehicle || Kind == EUnitKind::WheeledVehicle;
			bM_IsKindTraced[KindIndex] = bHasKindName
				                             ? (KindName.Equals(AllKindsName, ESearchCase::IgnoreCase)
					                             || KindName.Equals(GetKindName(Kind), ESearchCase::IgnoreCase))
				                             : bIsVehicle;
		}

		FString CsvPath;
		// A path may hold a comma or a bracket: only a space ends it.
		if (FParse::Value(CommandLine, DumpCsvSwitch, CsvPath, false) && not CsvPath.IsEmpty())
		{
			if (FPaths::IsRelative(CsvPath))
			{
				CsvPath = FPaths::Combine(FPaths::ProjectSavedDir(), CsvPath);
			}
			M_CsvFile = IFileManager::Get().CreateFileWriter(*CsvPath);
			FString Header = TEXT("unit_id,kind,t,x,y,z,yaw,vx,vy,has_path,cur_idx,moving,reversing,points_left");
			for (int32 PointNumber = 1; PointNumber <= CsvPathPoints; ++PointNumber)
			{
				Header += FString::Printf(TEXT(",p%d_x,p%d_y"), PointNumber, PointNumber);
			}
			WriteCsvText(Header + TEXT("\n"));
		}
		UE_LOG(LogRTSPathAdherenceTrace, Display,
		       TEXT("RTS_PATH_ADHERENCE NOTE recorder trace_units_per_kind=%d trace_line_limit=%d csv_open=%d csv_row_limit=%d csv_file=%s"),
		       M_TracedUnitsPerKind, MaxTraceLines, M_CsvFile != nullptr ? 1 : 0, MaxCsvRows,
		       CsvPath.IsEmpty() ? TEXT("none") : *CsvPath);
	}

	FSampleRecorder::~FSampleRecorder()
	{
		CloseCsv();
	}

	bool FSampleRecorder::GetIsWanted()
	{
		using namespace RTSPathAdherenceTracePrivate;
		const TCHAR* const CommandLine = FCommandLine::Get();
		int32 TracedUnits = 0;
		FString CsvPath;
		return (FParse::Value(CommandLine, TraceSwitch, TracedUnits) && TracedUnits > 0)
			|| FParse::Value(CommandLine, DumpCsvSwitch, CsvPath, false);
	}

	void FSampleRecorder::Record(const FRecordedUnit& Unit, const FUnitSample& Sample, const FSampleResult& Result,
	                             const double NowSeconds)
	{
		if (Unit.UnitId < 0 || not Result.bIsMeasured)
		{
			return;
		}
		if (M_CsvFile != nullptr && (Result.bIsMoving || Result.bHasStopped))
		{
			WriteCsvRow(Unit, Sample, Result, NowSeconds);
		}
		if (M_TracedUnitsPerKind <= 0 || not UpdateIsTraced(Unit, Result))
		{
			return;
		}
		if (M_NumTraceLines >= RTSPathAdherenceTracePrivate::MaxTraceLines)
		{
			if (not bM_HasLoggedTraceLimit)
			{
				bM_HasLoggedTraceLimit = true;
				UE_LOG(LogRTSPathAdherenceTrace, Display,
				       TEXT("RTS_PATH_ADHERENCE NOTE trace_stopped reason=line_limit lines=%d"), M_NumTraceLines);
			}
			return;
		}
		if (Result.bHasPathChanged)
		{
			LogTracePath(Unit, Sample, NowSeconds);
		}
		LogTraceLine(Unit, Sample, Result, NowSeconds);
	}

	void FSampleRecorder::Flush()
	{
		if (M_CsvFile != nullptr)
		{
			M_CsvFile->Flush();
		}
	}

	bool FSampleRecorder::UpdateIsTraced(const FRecordedUnit& Unit, const FSampleResult& Result)
	{
		if (not M_TraceStates.IsValidIndex(Unit.UnitId))
		{
			M_TraceStates.SetNumZeroed(Unit.UnitId + 1);
		}
		ETraceState& State = M_TraceStates[Unit.UnitId];
		if (State != ETraceState::Undecided)
		{
			return State == ETraceState::Traced;
		}
		const int32 KindIndex = static_cast<int32>(Unit.Kind);
		if (KindIndex < 0 || KindIndex >= NumUnitKinds || not bM_IsKindTraced[KindIndex])
		{
			State = ETraceState::NotTraced;
			return false;
		}
		if (not Result.bIsMoving)
		{
			return false;
		}
		const bool bHasFreeSlot = M_NumTracedOfKind[KindIndex] < M_TracedUnitsPerKind;
		State = bHasFreeSlot ? ETraceState::Traced : ETraceState::NotTraced;
		M_NumTracedOfKind[KindIndex] += bHasFreeSlot ? 1 : 0;
		return bHasFreeSlot;
	}

	void FSampleRecorder::LogTraceLine(const FRecordedUnit& Unit, const FUnitSample& Sample,
	                                   const FSampleResult& Result, const double NowSeconds)
	{
		using namespace RTSPathAdherenceTracePrivate;
		++M_NumTraceLines;
		const float YawRadians = FMath::DegreesToRadians(Sample.YawDegrees);
		const FVector2D Forward(FMath::Cos(YawRadians), FMath::Sin(YawRadians));
		// Negative while the hull really moves backwards, whatever the follower's reverse flag says.
		const double SpeedAlongHull = Sample.bHasYaw ? FVector2D::DotProduct(Result.Velocity, Forward) : 0.0;
		// Where the movement component is: differs from the actor's location when the hull's pivot is not its root.
		const UNavMovementComponent* Movement = Unit.Pawn != nullptr
			                                        ? Unit.Pawn->FindComponentByClass<UNavMovementComponent>()
			                                        : nullptr;
		const FString AgentLocation = Movement != nullptr ? FormatPoint(Movement->GetActorLocation()) : FString(TEXT("none"));
		const FString Closest = Result.bHasPath ? FormatPoint(Result.Closest.Point) : FString(TEXT("none"));
		UE_LOG(LogRTSPathAdherenceTrace, Display,
		       TEXT("RTS_PATH_ADHERENCE TRACE unit=%s kind=%s unit_id=%d t=%.2f x=%.0f y=%.0f yaw=%.1f speed=%.0f%s%s")
		       TEXT(" closest=%s closest_seg=%d lateral=%.0f lateral_to_pursuit_line=%.0f progress=%.0f reversing=%d")
		       TEXT(" moving=%d has_path=%d path_changed=%d paused_or_waiting=%d throttled=%d speed_along_hull=%.0f")
		       TEXT(" agent=%s"),
		       Unit.Actor != nullptr ? *Unit.Actor->GetName() : TEXT("none"), GetKindName(Unit.Kind), Unit.UnitId,
		       NowSeconds, Sample.Location.X, Sample.Location.Y, Sample.YawDegrees, Result.SpeedCmPerSecond,
		       *FormatFollower(Unit.Follower), *FormatVehicleFollower(Unit.Follower), *Closest,
		       Result.bHasPath ? Result.Closest.SegmentIndex : -1, Result.bHasPath ? Result.Closest.LateralCm : 0.f,
		       Result.bHasPath ? Result.LateralToPursuitLineCm : 0.f,
		       Result.bHasPath ? Result.Closest.DistanceAlongCm : 0.f, Result.bIsReversing ? 1 : 0,
		       Result.bIsMoving ? 1 : 0, Result.bHasPath ? 1 : 0, Result.bHasPathChanged ? 1 : 0,
		       Sample.bIsPausedOrWaiting ? 1 : 0, Sample.bIsTickThrottled ? 1 : 0, SpeedAlongHull, *AgentLocation);
	}

	void FSampleRecorder::LogTracePath(const FRecordedUnit& Unit, const FUnitSample& Sample, const double NowSeconds)
	{
		using namespace RTSPathAdherenceTracePrivate;
		if (Sample.PathPoints == nullptr)
		{
			return;
		}
		const TArray<FNavPathPoint>& PathPoints = *Sample.PathPoints;
		const int32 NumShown = FMath::Min(PathPoints.Num(), MaxTracePathPoints);
		FString Points;
		for (int32 PointIndex = 0; PointIndex < NumShown; ++PointIndex)
		{
			Points += PointIndex > 0 ? TEXT(";") : TEXT("");
			Points += FormatPoint(PathPoints[PointIndex].Location);
		}
		UE_LOG(LogRTSPathAdherenceTrace, Display,
		       TEXT("RTS_PATH_ADHERENCE TRACE_PATH unit=%s unit_id=%d t=%.2f request_id=%u partial=%d n_points=%d shown=%d points=%s"),
		       Unit.Actor != nullptr ? *Unit.Actor->GetName() : TEXT("none"), Unit.UnitId, NowSeconds,
		       Sample.MoveRequestId, Sample.bIsPartialPath ? 1 : 0, PathPoints.Num(), NumShown, *Points);
	}

	void FSampleRecorder::WriteCsvRow(const FRecordedUnit& Unit, const FUnitSample& Sample,
	                                  const FSampleResult& Result, const double NowSeconds)
	{
		using namespace RTSPathAdherenceTracePrivate;
		const TArray<FNavPathPoint>* PathPoints = Result.bHasPath ? Sample.PathPoints : nullptr;
		// The first point of the row is the one the unit steers at.
		const int32 FirstPoint = Sample.SegmentIndex + 1;
		const int32 PointsLeft = PathPoints != nullptr ? FMath::Max(PathPoints->Num() - FirstPoint, 0) : 0;
		FString Row = FString::Printf(
			TEXT("%d,%s,%.3f,%.1f,%.1f,%.1f,%.2f,%.1f,%.1f,%d,%d,%d,%d,%d"),
			Unit.UnitId, GetKindName(Unit.Kind), NowSeconds, Sample.Location.X, Sample.Location.Y, Sample.LocationZ,
			Sample.YawDegrees, Result.Velocity.X, Result.Velocity.Y, Result.bHasPath ? 1 : 0,
			Result.bHasPath ? Sample.SegmentIndex : -1, Result.bIsMoving ? 1 : 0, Result.bIsReversing ? 1 : 0,
			PointsLeft);
		for (int32 PointOffset = 0; PointOffset < CsvPathPoints; ++PointOffset)
		{
			const int32 PointIndex = FirstPoint + PointOffset;
			if (PathPoints == nullptr || not PathPoints->IsValidIndex(PointIndex))
			{
				Row += TEXT(",,");
				continue;
			}
			const FVector& Point = (*PathPoints)[PointIndex].Location;
			Row += FString::Printf(TEXT(",%.0f,%.0f"), Point.X, Point.Y);
		}
		WriteCsvText(Row + TEXT("\n"));
		++M_NumCsvRows;
		if (M_NumCsvRows < MaxCsvRows)
		{
			return;
		}
		UE_LOG(LogRTSPathAdherenceTrace, Display,
		       TEXT("RTS_PATH_ADHERENCE NOTE csv_stopped reason=row_limit rows=%d game_seconds=%.1f (the dump does not cover the rest of the run)"),
		       M_NumCsvRows, NowSeconds);
		CloseCsv();
	}

	void FSampleRecorder::WriteCsvText(const FString& Text)
	{
		if (M_CsvFile == nullptr)
		{
			return;
		}
		const FTCHARToUTF8 Utf8Text(*Text);
		// Serialize takes a pointer it may write through; a file writer only reads from it.
		M_CsvFile->Serialize(const_cast<void*>(static_cast<const void*>(Utf8Text.Get())), Utf8Text.Length());
	}

	void FSampleRecorder::CloseCsv()
	{
		if (M_CsvFile == nullptr)
		{
			return;
		}
		M_CsvFile->Close();
		delete M_CsvFile;
		M_CsvFile = nullptr;
	}
}

#endif // RTS_WITH_MAP_TESTS
