// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSPathAdherenceMeasurement.h"

#if RTS_WITH_MAP_TESTS

#include "AIController.h"
#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationData.h"
#include "RTSPathAdherenceDriver.h"
#include "RTSPathAdherenceTrace.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/PathFollowingComponent/TrackPathFollowingComponent.h"
#include "RTS_Survival/Units/Tanks/TrainUnit/TrainUnit.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/WheeledAnimationInstance/WheeledAnimationInstance.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponMover.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSPathAdherence, Log, All);

namespace RTSPathAdherencePrivate
{
	const TCHAR* const DriveUnitsSwitch = TEXT("PathAdherenceDriveUnits");
	const TCHAR* const DriveSoloSwitch = TEXT("PathAdherenceDriveSolo");
	const TCHAR* const StartGameSwitch = TEXT("PathAdherenceStartGame");
	const TCHAR* const RunSecondsSwitch = TEXT("PathAdherenceSeconds=");
	const TCHAR* const StartTimeoutSwitch = TEXT("PathAdherenceStartTimeout=");
	const FName SquadUnitsPropertyName(TEXT("M_TSquadUnits"));

	// The HUD and the start-game gate need this much game time before the match counts as running.
	constexpr double StartDelayGameSeconds = 5.0;
	constexpr double SampleIntervalSeconds = 0.1;
	// A frame that ends just short of the interval still samples, or every sample would wait a frame longer.
	constexpr double SampleIntervalSlackSeconds = 0.005;
	constexpr double ScanIntervalSeconds = 1.0;
	constexpr double LogIntervalSeconds = 10.0;
	constexpr float ExitDelaySeconds = 2.f;
	constexpr int32 ExitCodePass = 0;
	constexpr int32 ExitCodeFail = 1;
	// A unit whose movement ticks at a longer interval than this is throttled by the optimizer.
	constexpr float ThrottledTickIntervalSeconds = 0.15f;
	// The centre of a squad lags its first soldier, so the search of that soldier's path starts further back.
	constexpr int32 SquadSegmentsSearchedBehind = 2;

	/** @brief Ends the process after a delay, so the last log lines are written; needs no world. */
	void RequestProcessExit(const int32 Status)
	{
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Status](float)
		{
			FPlatformMisc::RequestExitWithStatus(false, static_cast<uint8>(Status));
			return false;
		}), ExitDelaySeconds);
	}

	/**
	 * @param UnitActor The unit.
	 * @param Health Its health component, or null when it has none.
	 * @return Whether the unit moves by itself: alive (a wreck stays in the world and can be shoved), shown and not
	 * carried, towed or mounted.
	 */
	bool GetIsMeasurable(const AActor* UnitActor, const UHealthComponent* Health)
	{
		if (not IsValid(UnitActor) || UnitActor->IsHidden() || UnitActor->GetAttachParentActor() != nullptr)
		{
			return false;
		}
		return not IsValid(Health) || Health->GetCurrentHealth() > 0.f;
	}

	UPathFollowingComponent* GetPathFollower(const APawn* Pawn)
	{
		const AAIController* AIController = IsValid(Pawn) ? Cast<AAIController>(Pawn->GetController()) : nullptr;
		return IsValid(AIController) ? AIController->GetPathFollowingComponent() : nullptr;
	}

	void FillLocationOfSample(const AActor& UnitActor, RTSPathAdherence::FUnitSample& OutSample)
	{
		const FVector Location = UnitActor.GetActorLocation();
		const FVector Velocity = UnitActor.GetVelocity();
		OutSample.Location = FVector2D(Location.X, Location.Y);
		OutSample.LocationZ = Location.Z;
		OutSample.Velocity = FVector2D(Velocity.X, Velocity.Y);
		OutSample.YawDegrees = static_cast<float>(UnitActor.GetActorRotation().Yaw);
		OutSample.bHasYaw = true;
	}

	/**
	 * @brief Reads the path a path follower moves along into the sample. A follower that is paused keeps its path
	 * but does not steer along it, and one that waits for its path has none yet: both are only flagged.
	 * @param Follower The path following component of the unit, or of the soldier that stands in for a squad.
	 * @param OutPath Keeps the path alive while the sample points into it.
	 * @param OutSample Gets the path points, the segment the follower is on and the id of its move request.
	 */
	void FillPathOfSample(const UPathFollowingComponent* Follower, FNavPathSharedPtr& OutPath,
	                      RTSPathAdherence::FUnitSample& OutSample)
	{
		if (not IsValid(Follower))
		{
			return;
		}
		const EPathFollowingStatus::Type Status = Follower->GetStatus();
		OutSample.bIsPausedOrWaiting = Status == EPathFollowingStatus::Paused
			|| Status == EPathFollowingStatus::Waiting;
		if (Status != EPathFollowingStatus::Moving)
		{
			return;
		}
		OutPath = Follower->GetPath();
		if (not OutPath.IsValid())
		{
			return;
		}
		const FNavigationPath& Path = *OutPath;
		OutSample.PathPoints = &Path.GetPathPoints();
		OutSample.SegmentIndex = static_cast<int32>(Follower->GetCurrentPathIndex());
		OutSample.MoveRequestId = Follower->GetCurrentRequestId().GetID();
		OutSample.bIsPartialPath = Path.IsPartial();
	}
}

namespace RTSPathAdherence
{
	FMeasurement::FMeasurement()
	{
		using namespace RTSPathAdherencePrivate;
		const TCHAR* const CommandLine = FCommandLine::Get();
		FParse::Value(CommandLine, RunSecondsSwitch, M_RunSeconds);
		FParse::Value(CommandLine, StartTimeoutSwitch, M_StartTimeoutSeconds);
		M_RunSeconds = FMath::Max(M_RunSeconds, 0);
		bM_EndsProcess = M_RunSeconds > 0;
		const bool bDrivesUnits = FParse::Param(CommandLine, DriveUnitsSwitch)
			|| FParse::Param(CommandLine, DriveSoloSwitch);
		bM_StartsGame = bDrivesUnits || FParse::Param(CommandLine, StartGameSwitch);
		if (bDrivesUnits)
		{
			M_Driver = new FUnitDriver();
		}
		if (FSampleRecorder::GetIsWanted())
		{
			M_Recorder = new FSampleRecorder();
		}
		if (bM_EndsProcess)
		{
			// An unattended run: error reports become one log line each instead of a dialog.
			RTSFunctionLibrary::PushModalDialogSuppression();
		}
		M_SquadUnitsProperty = FindFProperty<FArrayProperty>(ASquadController::StaticClass(), SquadUnitsPropertyName);
		UE_LOG(LogRTSPathAdherence, Display,
		       TEXT("RTS_PATH_ADHERENCE NOTE created run_seconds=%d starts_game=%d drives_units=%d squad_list_readable=%d"),
		       M_RunSeconds, bM_StartsGame ? 1 : 0, bDrivesUnits ? 1 : 0, M_SquadUnitsProperty != nullptr ? 1 : 0);
	}

	FMeasurement::~FMeasurement()
	{
		delete M_Driver;
		M_Driver = nullptr;
		delete M_Recorder;
		M_Recorder = nullptr;
		if (bM_EndsProcess)
		{
			RTSFunctionLibrary::PopModalDialogSuppression();
		}
	}

	void FMeasurement::Tick(UWorld& World)
	{
		using namespace RTSPathAdherencePrivate;
		if (bM_IsFinished)
		{
			return;
		}
		if (M_FirstTickRealSeconds <= 0.0)
		{
			M_FirstTickRealSeconds = FPlatformTime::Seconds();
		}
		ACPPController* Controller = FRTS_Statics::GetRTSController(&World);
		if (bM_StartsGame && IsValid(Controller))
		{
			KeepGameRunning(*Controller);
		}
		const double NowSeconds = World.GetTimeSeconds();
		if (not bM_HasStarted)
		{
			if (NowSeconds < StartDelayGameSeconds)
			{
				EndRunWhenGameDoesNotStart();
				return;
			}
			Start(NowSeconds);
		}
		if (M_Driver != nullptr && IsValid(Controller))
		{
			M_Driver->Tick(*Controller, NowSeconds);
		}
		if (NowSeconds - M_LastScanSeconds >= ScanIntervalSeconds)
		{
			M_LastScanSeconds = NowSeconds;
			ScanUnits(World);
		}
		const double DeltaSeconds = NowSeconds - M_LastSampleSeconds;
		if (DeltaSeconds >= SampleIntervalSeconds - SampleIntervalSlackSeconds)
		{
			M_LastSampleSeconds = NowSeconds;
			++M_NumSamples;
			SampleUnits(static_cast<float>(DeltaSeconds), NowSeconds);
		}
		if (NowSeconds - M_LastLogSeconds >= LogIntervalSeconds)
		{
			M_LastLogSeconds = NowSeconds;
			LogStats(false);
		}
		if (M_RunSeconds > 0 && NowSeconds - M_StartSeconds >= M_RunSeconds)
		{
			Finish();
		}
	}

	void FMeasurement::LogEndOfRunOnce()
	{
		if (bM_HasLoggedEndOfRun || not bM_HasStarted)
		{
			return;
		}
		bM_HasLoggedEndOfRun = true;
		LogStats(true);
		LogResult();
	}

	void FMeasurement::KeepGameRunning(ACPPController& Controller) const
	{
		// The map boots paused behind the start-game widget; start it as the player's "Press To Start" does.
		UPlayerStartGameControl* StartGameControl = Controller.FindComponentByClass<UPlayerStartGameControl>();
		if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
		{
			StartGameControl->PlayerStartedGame();
		}
		if (Controller.GetIsGameOnPause())
		{
			Controller.PauseGame(ERTSPauseGameOptions::ForceUnpause);
		}
	}

	bool FMeasurement::EndRunWhenGameDoesNotStart()
	{
		using namespace RTSPathAdherencePrivate;
		if (not bM_EndsProcess || FPlatformTime::Seconds() - M_FirstTickRealSeconds < M_StartTimeoutSeconds)
		{
			return false;
		}
		bM_IsFinished = true;
		UE_LOG(LogRTSPathAdherence, Error,
		       TEXT("RTS_PATH_ADHERENCE RESULT FAIL reason=the_game_did_not_run_for_%.0f_game_seconds_within_%d_real_seconds"),
		       StartDelayGameSeconds, M_StartTimeoutSeconds);
		RequestProcessExit(ExitCodeFail);
		return true;
	}

	void FMeasurement::Start(const double NowSeconds)
	{
		bM_HasStarted = true;
		M_StartSeconds = NowSeconds;
		M_LastSampleSeconds = NowSeconds;
		M_LastLogSeconds = NowSeconds;
		// The first tick scans.
		M_LastScanSeconds = NowSeconds - RTSPathAdherencePrivate::ScanIntervalSeconds;
		UE_LOG(LogRTSPathAdherence, Display, TEXT("RTS_PATH_ADHERENCE NOTE started game_seconds=%.1f"), NowSeconds);
	}

	void FMeasurement::Finish()
	{
		bM_IsFinished = true;
		LogEndOfRunOnce();
		if (M_Recorder != nullptr)
		{
			M_Recorder->Flush();
		}
		if (bM_EndsProcess)
		{
			RTSPathAdherencePrivate::RequestProcessExit(RTSPathAdherencePrivate::ExitCodePass);
		}
	}

	void FMeasurement::ScanUnits(UWorld& World)
	{
		ScanVehicles(World);
		ScanSoldiers(World);
		RefreshSquads();
	}

	void FMeasurement::ScanVehicles(UWorld& World)
	{
		for (TActorIterator<ATankMaster> TankIterator(&World); TankIterator; ++TankIterator)
		{
			ATankMaster* Tank = *TankIterator;
			// A train runs on its rails, not on a navigation path.
			if (not IsValid(Tank) || Tank->IsA<ATrainUnit>() || M_KnownActors.Contains(FObjectKey(Tank)))
			{
				continue;
			}
			M_KnownActors.Add(FObjectKey(Tank));
			FMeasuredUnit& Unit = M_Units.AddDefaulted_GetRef();
			Unit.Actor = Tank;
			Unit.Kind = GetVehicleKind(*Tank);
		}
	}

	void FMeasurement::ScanSoldiers(UWorld& World)
	{
		for (TActorIterator<ASquadUnit> SoldierIterator(&World); SoldierIterator; ++SoldierIterator)
		{
			ASquadUnit* Soldier = *SoldierIterator;
			if (not IsValid(Soldier) || M_KnownActors.Contains(FObjectKey(Soldier)))
			{
				continue;
			}
			M_KnownActors.Add(FObjectKey(Soldier));
			FMeasuredUnit& Unit = M_Units.AddDefaulted_GetRef();
			Unit.Actor = Soldier;
			Unit.Kind = EUnitKind::Soldier;
		}
	}

	void FMeasurement::RefreshSquads()
	{
		// Soldiers find their squad here and not when they are first seen: a soldier can exist before its squad
		// has taken it in.
		for (int32 UnitIndex = 0; UnitIndex < M_Units.Num(); ++UnitIndex)
		{
			const bool bIsSoldier = M_Units[UnitIndex].Kind == EUnitKind::Soldier
				|| M_Units[UnitIndex].Kind == EUnitKind::TeamWeaponCrew;
			const ASquadUnit* Soldier = bIsSoldier ? Cast<ASquadUnit>(M_Units[UnitIndex].Actor.Get()) : nullptr;
			if (M_Units[UnitIndex].GroupIndex != INDEX_NONE || not IsValid(Soldier)
				|| not Soldier->GetHasSquadController())
			{
				continue;
			}
			ASquadController* Squad = Soldier->GetSquadControllerChecked().Get();
			if (not IsValid(Squad))
			{
				continue;
			}
			// Adding the squad can move the unit list: no reference to an entry is held across it.
			const int32 SquadIndex = FindOrAddSquad(*Squad);
			M_Units[UnitIndex].GroupIndex = SquadIndex;
			M_Units[UnitIndex].Kind = M_Units[SquadIndex].Kind == EUnitKind::TeamWeaponGun
				                          ? EUnitKind::TeamWeaponCrew
				                          : EUnitKind::Soldier;
		}
		for (FMeasuredUnit& Unit : M_Units)
		{
			if (Unit.Kind == EUnitKind::TrackedVehicle || Unit.Kind == EUnitKind::WheeledVehicle)
			{
				// A vehicle's animation instance, which tells wheels from tracks, can come after the vehicle.
				const ATankMaster* Tank = Cast<ATankMaster>(Unit.Actor.Get());
				Unit.Kind = IsValid(Tank) ? GetVehicleKind(*Tank) : Unit.Kind;
				continue;
			}
			const ASquadController* Squad = Cast<ASquadController>(Unit.Actor.Get());
			if (not IsValid(Squad))
			{
				continue;
			}
			ASquadUnit* FirstSoldier = FindFirstSoldier(*Squad);
			if (IsValid(FirstSoldier))
			{
				Unit.ReferenceSoldier = FirstSoldier;
			}
		}
	}

	int32 FMeasurement::FindOrAddSquad(ASquadController& Squad)
	{
		if (const int32* KnownIndex = M_SquadIndices.Find(FObjectKey(&Squad)))
		{
			return *KnownIndex;
		}
		const int32 SquadIndex = M_Units.AddDefaulted();
		M_Units[SquadIndex].Actor = &Squad;
		M_Units[SquadIndex].Kind = Squad.IsA<ATeamWeaponController>()
			                           ? EUnitKind::TeamWeaponGun
			                           : EUnitKind::SquadCentre;
		M_SquadIndices.Add(FObjectKey(&Squad), SquadIndex);
		return SquadIndex;
	}

	EUnitKind FMeasurement::GetVehicleKind(const ATankMaster& Tank) const
	{
		const URTSComponent* RTSComponent = Tank.GetRTSComponent();
		const bool bIsHarvester = (IsValid(RTSComponent) && RTSComponent->GetUnitType() == EAllUnitType::UNType_Harvester)
			|| Tank.FindComponentByClass<UHarvester>() != nullptr;
		if (bIsHarvester || Tank.IsA<ANomadicVehicle>())
		{
			return EUnitKind::WheeledVehicle;
		}
		const USkeletalMeshComponent* TankMesh = Tank.GetTankMesh();
		const bool bHasWheels = IsValid(TankMesh) && Cast<UWheeledAnimationInstance>(TankMesh->GetAnimInstance()) != nullptr;
		return bHasWheels ? EUnitKind::WheeledVehicle : EUnitKind::TrackedVehicle;
	}

	ASquadUnit* FMeasurement::FindFirstSoldier(const ASquadController& Squad) const
	{
		if (M_SquadUnitsProperty == nullptr)
		{
			return nullptr;
		}
		const FObjectPropertyBase* const SoldierProperty = CastField<FObjectPropertyBase>(M_SquadUnitsProperty->Inner);
		if (SoldierProperty == nullptr)
		{
			return nullptr;
		}
		FScriptArrayHelper SquadUnits(M_SquadUnitsProperty, M_SquadUnitsProperty->ContainerPtrToValuePtr<void>(&Squad));
		for (int32 SoldierIndex = 0; SoldierIndex < SquadUnits.Num(); ++SoldierIndex)
		{
			ASquadUnit* Soldier = Cast<ASquadUnit>(
				SoldierProperty->GetObjectPropertyValue(SquadUnits.GetRawPtr(SoldierIndex)));
			if (IsValid(Soldier))
			{
				return Soldier;
			}
		}
		return nullptr;
	}

	void FMeasurement::SampleUnits(const float DeltaSeconds, const double NowSeconds)
	{
		for (FMeasuredUnit& Unit : M_Units)
		{
			if (Unit.Kind == EUnitKind::SquadCentre || Unit.Kind == EUnitKind::TeamWeaponGun)
			{
				PrepareSquadForSample(Unit);
			}
		}
		// The soldiers come before their squads: a squad's centre is the mean of the soldiers sampled now.
		for (FMeasuredUnit& Unit : M_Units)
		{
			if (Unit.Kind == EUnitKind::TrackedVehicle || Unit.Kind == EUnitKind::WheeledVehicle)
			{
				SampleVehicle(Unit, DeltaSeconds, NowSeconds);
			}
			else if (Unit.Kind == EUnitKind::Soldier || Unit.Kind == EUnitKind::TeamWeaponCrew)
			{
				SampleSoldier(Unit, DeltaSeconds, NowSeconds);
			}
		}
		for (FMeasuredUnit& Unit : M_Units)
		{
			if (Unit.Kind == EUnitKind::SquadCentre || Unit.Kind == EUnitKind::TeamWeaponGun)
			{
				SampleSquad(Unit, DeltaSeconds, NowSeconds);
			}
		}
	}

	void FMeasurement::PrepareSquadForSample(FMeasuredUnit& Unit) const
	{
		Unit.MemberLocationSum = FVector2D::ZeroVector;
		Unit.NumMembers = 0;
		Unit.bIsPushedGunMove = false;
		const ATeamWeaponController* GunController = Cast<ATeamWeaponController>(Unit.Actor.Get());
		const ATeamWeapon* Gun = IsValid(GunController) ? GunController->GetControlledTeamWeaponNoReport() : nullptr;
		const UTeamWeaponMover* Mover = IsValid(Gun) ? Gun->GetTeamWeaponMover() : nullptr;
		Unit.bIsPushedGunMove = IsValid(Mover) && Mover->GetIsPushedFollowingPath();
	}

	void FMeasurement::SampleVehicle(FMeasuredUnit& Unit, const float DeltaSeconds, const double NowSeconds)
	{
		using namespace RTSPathAdherencePrivate;
		const ATankMaster* Tank = Cast<ATankMaster>(Unit.Actor.Get());
		if (not GetIsMeasurable(Tank, IsValid(Tank) ? Tank->GetHealthComponent() : nullptr))
		{
			Unit.Track.Interrupt();
			return;
		}
		FUnitSample Sample;
		FillLocationOfSample(*Tank, Sample);
		Sample.bHasVelocity = true;
		Sample.TurnRateDegPerSecond = Tank->GetTurnRate();
		Sample.bIsTickThrottled = Tank->GetActorTickInterval() > ThrottledTickIntervalSeconds;
		UPathFollowingComponent* Follower = GetPathFollower(Tank);
		FNavPathSharedPtr Path;
		FillPathOfSample(Follower, Path, Sample);
		UTrackPathFollowingComponent* VehicleFollower = Cast<UTrackPathFollowingComponent>(Follower);
		if (IsValid(VehicleFollower))
		{
			Sample.bIsStuck = VehicleFollower->GetIsStuck();
			// Only up to date while the vehicle drives a path.
			Sample.bHasReverseIntent = Sample.PathPoints != nullptr;
			Sample.bWantsReverse = Sample.bHasReverseIntent && VehicleFollower->IsReversing();
		}
		FSampleResult Result;
		Unit.Track.AddSample(Sample, DeltaSeconds, NowSeconds, M_Stats[static_cast<int32>(Unit.Kind)], Result);
		RecordSample(Unit, Tank, Follower, Sample, Result, NowSeconds);
	}

	void FMeasurement::SampleSoldier(FMeasuredUnit& Unit, const float DeltaSeconds, const double NowSeconds)
	{
		using namespace RTSPathAdherencePrivate;
		const ASquadUnit* Soldier = Cast<ASquadUnit>(Unit.Actor.Get());
		if (not GetIsMeasurable(Soldier, IsValid(Soldier) ? Soldier->GetHealthComponent() : nullptr)
			|| Soldier->GetIsSquadInsideCargo())
		{
			Unit.Track.Interrupt();
			return;
		}
		FUnitSample Sample;
		FillLocationOfSample(*Soldier, Sample);
		Sample.bHasVelocity = true;
		const UCharacterMovementComponent* Movement = Soldier->GetCharacterMovement();
		Sample.TurnRateDegPerSecond = IsValid(Movement) ? static_cast<float>(Movement->RotationRate.Yaw) : 0.f;
		Sample.bIsTickThrottled = IsValid(Movement)
			&& Movement->GetComponentTickInterval() > ThrottledTickIntervalSeconds;
		FNavPathSharedPtr Path;
		const UPathFollowingComponent* Follower = GetPathFollower(Soldier);
		FillPathOfSample(Follower, Path, Sample);
		// A soldier without a controller is dead or being carried off: it is not part of its squad's centre.
		if (M_Units.IsValidIndex(Unit.GroupIndex) && IsValid(Soldier->GetController()))
		{
			FMeasuredUnit& Squad = M_Units[Unit.GroupIndex];
			Squad.MemberLocationSum += Sample.Location;
			++Squad.NumMembers;
			Sample.bIsPushedGunMove = Squad.bIsPushedGunMove;
		}
		FSampleResult Result;
		Unit.Track.AddSample(Sample, DeltaSeconds, NowSeconds, M_Stats[static_cast<int32>(Unit.Kind)], Result);
		RecordSample(Unit, Soldier, Follower, Sample, Result, NowSeconds);
	}

	void FMeasurement::SampleSquad(FMeasuredUnit& Unit, const float DeltaSeconds, const double NowSeconds)
	{
		using namespace RTSPathAdherencePrivate;
		FUnitSample Sample;
		Sample.SegmentsSearchedBehind = SquadSegmentsSearchedBehind;
		if (Unit.Kind == EUnitKind::TeamWeaponGun)
		{
			const ATeamWeaponController* GunController = Cast<ATeamWeaponController>(Unit.Actor.Get());
			const ATeamWeapon* Gun = IsValid(GunController) ? GunController->GetControlledTeamWeaponNoReport() : nullptr;
			if (not GetIsMeasurable(Gun, nullptr))
			{
				Unit.Track.Interrupt();
				return;
			}
			FillLocationOfSample(*Gun, Sample);
			Sample.bIsPushedGunMove = Unit.bIsPushedGunMove;
		}
		else
		{
			const int32 LastNumMembers = Unit.LastNumMembers;
			Unit.LastNumMembers = Unit.NumMembers;
			if (Unit.NumMembers == 0)
			{
				Unit.Track.Interrupt();
				return;
			}
			Sample.Location = Unit.MemberLocationSum / static_cast<double>(Unit.NumMembers);
			// A soldier that joins or falls moves the centre without anyone walking.
			Sample.bIsDiscontinuity = Unit.NumMembers != LastNumMembers;
		}
		FNavPathSharedPtr Path;
		// A pushed gun slides along a path of its own that cannot be read; its crew holds none.
		const UPathFollowingComponent* Follower = Sample.bIsPushedGunMove
			                                          ? nullptr
			                                          : GetPathFollower(Unit.ReferenceSoldier.Get());
		FillPathOfSample(Follower, Path, Sample);
		FSampleResult Result;
		Unit.Track.AddSample(Sample, DeltaSeconds, NowSeconds, M_Stats[static_cast<int32>(Unit.Kind)], Result);
		RecordSample(Unit, nullptr, Follower, Sample, Result, NowSeconds);
	}

	void FMeasurement::RecordSample(const FMeasuredUnit& Unit, const APawn* Pawn,
	                                const UPathFollowingComponent* Follower, const FUnitSample& Sample,
	                                const FSampleResult& Result, const double NowSeconds) const
	{
		if (M_Recorder == nullptr)
		{
			return;
		}
		FRecordedUnit RecordedUnit;
		// The unit is an entry of the unit list.
		RecordedUnit.UnitId = static_cast<int32>(&Unit - M_Units.GetData());
		RecordedUnit.Kind = Unit.Kind;
		RecordedUnit.Actor = Unit.Actor.Get();
		RecordedUnit.Pawn = Pawn;
		RecordedUnit.Follower = Follower;
		M_Recorder->Record(RecordedUnit, Sample, Result, NowSeconds);
	}

	void FMeasurement::LogStats(const bool bIsFinal) const
	{
		const double ElapsedSeconds = GetElapsedSeconds();
		FKindStats Overall;
		for (int32 KindIndex = 0; KindIndex < NumUnitKinds; ++KindIndex)
		{
			const EUnitKind Kind = static_cast<EUnitKind>(KindIndex);
			const FKindStats& Stats = M_Stats[KindIndex];
			// The centre of a squad is a second look at its soldiers, not a unit of its own.
			if (Kind != EUnitKind::SquadCentre)
			{
				Overall.Merge(Stats);
			}
			UE_LOG(LogRTSPathAdherence, Display, TEXT("%s"),
			       *FormatKindLine(GetKindName(Kind), Stats, bIsFinal, ElapsedSeconds));
			UE_LOG(LogRTSPathAdherence, Display, TEXT("%s"),
			       *FormatDetailLine(GetKindName(Kind), Stats, bIsFinal, ElapsedSeconds));
		}
		UE_LOG(LogRTSPathAdherence, Display, TEXT("%s"),
		       *FormatKindLine(TEXT("overall"), Overall, bIsFinal, ElapsedSeconds));
		UE_LOG(LogRTSPathAdherence, Display, TEXT("%s"),
		       *FormatDetailLine(TEXT("overall"), Overall, bIsFinal, ElapsedSeconds));
	}

	void FMeasurement::LogResult() const
	{
		FKindStats Overall;
		for (int32 KindIndex = 0; KindIndex < NumUnitKinds; ++KindIndex)
		{
			if (static_cast<EUnitKind>(KindIndex) != EUnitKind::SquadCentre)
			{
				Overall.Merge(M_Stats[KindIndex]);
			}
		}
		const double Moving = Overall.MovingSeconds;
		const double PathBytesPerSecond = Moving > 0.0 ? static_cast<double>(Overall.PathBytes) / Moving : 0.0;
		const double ProgressBytesPerSecond = Moving > 0.0
			                                      ? static_cast<double>(Overall.ProgressUpdates[1]) * ProgressUpdateBytes / Moving
			                                      : 0.0;
		const int32 KeyframeBytesPerSecond = KeyframeBytes * KeyframesPerSecond;
		UE_LOG(LogRTSPathAdherence, Display,
		       TEXT("RTS_PATH_ADHERENCE RESULT %s seconds=%.1f samples=%d units_seen=%d units_moved=%d")
		       TEXT(" moving_unit_seconds=%.1f d9_bytes_per_moving_unit_s_tol25=%.1f tol50=%.1f tol100=%.1f")
		       TEXT(" of_which_tol50_path=%.2f progress=%.2f keyframe_fallback=%.2f fallback_pct=%.2f")
		       TEXT(" naive_keyframe_every_tick_bytes_per_moving_unit_s=%d")
		       TEXT(" assumptions=path_message_%d_bytes_plus_%d_per_point,progress_update_%d_bytes,")
		       TEXT("keyframe_%d_bytes_%d_per_s,keyframes_while_further_than_%.0f_cm_from_the_path_or_moving_without_one,")
		       TEXT("no_packet_or_unit_addressing_overhead,overall_is_every_kind_but_squad_centre,")
		       TEXT("naive_keyframe_every_tick_is_one_keyframe_per_sample_and_not_the_comparator,")
		       TEXT("the_keyframe_fallback_part_is_priced_at_that_naive_rate_too,")
		       TEXT("the_real_comparator_is_the_keyframe_send_rule_replayed_on_the_csv_dump_which_is_not_done_here"),
		       Moving > 0.0 ? TEXT("PASS") : TEXT("NO_MOVEMENT"), GetElapsedSeconds(), M_NumSamples,
		       M_Units.Num() - M_SquadIndices.Num(), Overall.UnitsThatMoved, Moving,
		       Overall.GetPathPlusProgressBytesPerSecond(0), Overall.GetPathPlusProgressBytesPerSecond(1),
		       Overall.GetPathPlusProgressBytesPerSecond(2), PathBytesPerSecond, ProgressBytesPerSecond,
		       Overall.GetFallbackShare() * KeyframeBytesPerSecond, 100.0 * Overall.GetFallbackShare(),
		       KeyframeBytesPerSecond, PathMessageHeaderBytes, PathPointBytes, ProgressUpdateBytes, KeyframeBytes,
		       KeyframesPerSecond, OffPathLimitsCm[FallbackOffPathLimitIndex]);
	}
}

#endif // RTS_WITH_MAP_TESTS
