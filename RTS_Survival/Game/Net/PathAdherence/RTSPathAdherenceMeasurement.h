// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTSPathAdherenceSampler.h"
#include "RTSPathAdherenceStats.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "UObject/ObjectKey.h"

#if RTS_WITH_MAP_TESTS

class AActor;
class ACPPController;
class APawn;
class ASquadController;
class ASquadUnit;
class ATankMaster;
class FArrayProperty;
class UPathFollowingComponent;
class UWorld;

namespace RTSPathAdherence
{
	class FSampleRecorder;
	class FUnitDriver;

	/** One unit the measurement follows, with what it remembers about it between samples. */
	struct FMeasuredUnit
	{
		// A vehicle, a soldier, or for the kinds SquadCentre and TeamWeaponGun the squad's controller actor.
		TWeakObjectPtr<AActor> Actor;
		EUnitKind Kind = EUnitKind::TrackedVehicle;
		// Soldiers: index of their squad's entry in the unit list; INDEX_NONE while the squad is not known.
		int32 GroupIndex = INDEX_NONE;

		// Squad entries only.
		// The soldier whose path stands in for the squad's: the first of the squad, which gets the squad path
		// without a formation offset.
		TWeakObjectPtr<ASquadUnit> ReferenceSoldier;
		FVector2D MemberLocationSum = FVector2D::ZeroVector;
		int32 NumMembers = 0;
		int32 LastNumMembers = 0;
		bool bIsPushedGunMove = false;

		FUnitTrack Track;
	};

	/**
	 * @brief The host-only measurement behind URTSPathAdherenceSubsystem: finds the ground units of the world,
	 * samples them every tenth of a game second and logs how well they keep to their own paths.
	 * It only reads the game. Three switches make it write: -PathAdherenceStartGame (press the start button and
	 * unpause, as a headless run needs), -PathAdherenceDriveUnits and -PathAdherenceDriveSolo (FUnitDriver).
	 * -PathAdherenceTrace and -PathAdherenceDumpCsv write single samples out (FSampleRecorder).
	 */
	class FMeasurement
	{
	public:
		FMeasurement();
		~FMeasurement();

		void Tick(UWorld& World);
		/** @brief Logs the lines of the end of the run when the run did not get to them itself. */
		void LogEndOfRunOnce();

	private:
		/** @brief Starts and unpauses the game as the player's start button does. */
		void KeepGameRunning(ACPPController& Controller) const;
		/** @return Whether the run is over because the game did not start in time. */
		bool EndRunWhenGameDoesNotStart();
		void Start(double NowSeconds);
		void Finish();

		void ScanUnits(UWorld& World);
		void ScanVehicles(UWorld& World);
		void ScanSoldiers(UWorld& World);
		void RefreshSquads();
		/** @return Index of the squad's entry in the unit list; the entry is made when the squad is new. */
		int32 FindOrAddSquad(ASquadController& Squad);
		EUnitKind GetVehicleKind(const ATankMaster& Tank) const;
		/** @return The first soldier of the squad's own list, or null when the list cannot be read. */
		ASquadUnit* FindFirstSoldier(const ASquadController& Squad) const;

		void SampleUnits(float DeltaSeconds, double NowSeconds);
		void PrepareSquadForSample(FMeasuredUnit& Unit) const;
		void SampleVehicle(FMeasuredUnit& Unit, float DeltaSeconds, double NowSeconds);
		void SampleSoldier(FMeasuredUnit& Unit, float DeltaSeconds, double NowSeconds);
		void SampleSquad(FMeasuredUnit& Unit, float DeltaSeconds, double NowSeconds);
		/**
		 * @brief Hands a sample to the recorder, when there is one.
		 * @param Unit The entry of the unit list that was sampled.
		 * @param Pawn The unit itself when it is a pawn; null for a squad's centre and a team weapon's gun.
		 * @param Follower The path follower the sample's path was read from; may be null.
		 */
		void RecordSample(const FMeasuredUnit& Unit, const APawn* Pawn, const UPathFollowingComponent* Follower,
		                  const FUnitSample& Sample, const FSampleResult& Result, double NowSeconds) const;

		void LogStats(bool bIsFinal) const;
		void LogResult() const;
		double GetElapsedSeconds() const { return M_LastSampleSeconds - M_StartSeconds; }

		// Settings read from the command line.
		int32 M_RunSeconds = 0;
		int32 M_StartTimeoutSeconds = 300;
		bool bM_StartsGame = false;
		// With a run length the measurement ends the process itself, as the launch script expects.
		bool bM_EndsProcess = false;

		bool bM_HasStarted = false;
		bool bM_IsFinished = false;
		bool bM_HasLoggedEndOfRun = false;
		double M_FirstTickRealSeconds = 0.0;
		double M_StartSeconds = 0.0;
		double M_LastSampleSeconds = 0.0;
		double M_LastScanSeconds = 0.0;
		double M_LastLogSeconds = 0.0;
		int32 M_NumSamples = 0;

		// Entries are only ever added, so the indices soldiers hold of their squads stay valid.
		TArray<FMeasuredUnit> M_Units;
		TSet<FObjectKey> M_KnownActors;
		TMap<FObjectKey, int32> M_SquadIndices;
		FKindStats M_Stats[NumUnitKinds];
		// ASquadController's own list of soldiers, read by reflection: it has no public accessor that only reads.
		const FArrayProperty* M_SquadUnitsProperty = nullptr;

		// Owned; only with -PathAdherenceDriveUnits or -PathAdherenceDriveSolo.
		FUnitDriver* M_Driver = nullptr;
		// Owned; only with -PathAdherenceTrace or -PathAdherenceDumpCsv.
		FSampleRecorder* M_Recorder = nullptr;
	};
}

#endif // RTS_WITH_MAP_TESTS
