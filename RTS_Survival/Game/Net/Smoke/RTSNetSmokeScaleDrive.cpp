// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeScaleDrive.h"

#if RTS_WITH_MAP_TESTS

#include "Camera/PlayerCameraManager.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeEvInfantryDrive.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeEvWeaponsDrive.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeEvDeathsStatesDrive.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeEvWorldAudioDrive.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeFight.h"
#include "Engine/NetConnection.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeDriveSite.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeScaleLines.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeScalePlan.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeSquadLines.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommand.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSNetSmokeScale, Log, All);

namespace RTSNetSmokeScaleDrivePrivate
{
	const TCHAR* const DriveSwitch = TEXT("NetSmokeDriveScale");

	// The units are spawned this long after the host's first tick of the drive, and not before a client joined.
	constexpr double StartDelaySeconds = 8.0;
	// A few per pass, so the host does not load and spawn a hundred units in one frame.
	constexpr int32 SpawnRequestsPerPass = 6;
	constexpr double PassIntervalSeconds = 0.1;
	// How many soldiers a squad has is only known once it stands: the rounds after the first plan add squads
	// until the soldiers asked for are there.
	constexpr double TopUpRoundSeconds[] = {5.0, 9.0, 13.0};
	// Once, this long into the march, every unit is ordered in the same frame: what a player does who selects
	// everything and clicks.
	constexpr double VolleyAfterMarchStartSeconds = 20.0;
	// The host's track is what the client's rows are measured against, straight between its points: 10 a second,
	// as in the other drives. The client's rows are samples: 5 a second are plenty.
	constexpr double HostTrackIntervalSeconds = 0.1;
	constexpr double ClientTrackIntervalSeconds = 0.2;
	constexpr double TotalsIntervalSeconds = 1.0;
	const FVector TargetSearchExtent(400.f, 400.f, 2000.f);
	constexpr int32 TargetTries = 4;

	// Client: the camera goes above the near block once this many units are drawn and their number stood still
	// for a moment, or this long after the first; and once more later, when the last have arrived.
	constexpr int32 MinPlacesForCamera = 30;
	constexpr double CameraSettleSeconds = 2.0;
	constexpr double CameraMaxWaitSeconds = 8.0;
	constexpr double CameraSecondPlacementSeconds = 9.0;
	// Units further than this from the middle of all units belong to the far block.
	constexpr double NearBlockRadiusCm = 12000.0;
	// Under the host's limit for a client's camera (FRTSNetViewRule::MaxHeightAboveGroundCm).
	constexpr float CameraHeightCm = 5500.f;
	// Not exactly straight down: the engine's camera limits stop just short of it.
	constexpr float CameraPitchDegrees = -89.f;

	enum class EStage : uint8
	{
		Waiting,
		Driving,
		Off
	};

	struct FDriveState
	{
		TWeakObjectPtr<UWorld> World;
		FRTSNetSmokeScalePlan Plan;
		FRTSNetSmokeScaleCounters Counters;
		FRandomStream Random = FRandomStream(20261218);
		double FirstTickSeconds = 0.0;
		double LastPassSeconds = 0.0;
		double LastTrackSeconds = 0.0;
		double LastTotalsSeconds = 0.0;
		int32 NumSpawnsRequested = 0;
		int32 NumTopUpRoundsDone = 0;
		EStage Stage = EStage::Waiting;
		bool bHasVolleyed = false;
		double LastAttack = 0;
		// Client: the camera.
		double FirstPlacesSeconds = 0.0;
		double LastPlacesChangeSeconds = 0.0;
		double CameraPlacedSeconds = 0.0;
		int32 LastNumPlaces = 0;
		int32 NumCameraPlacements = 0;
	};

	FDriveState& GetState(UWorld& World, const double NowSeconds)
	{
		static FDriveState State;
		if (State.World.Get() != &World)
		{
			State = FDriveState();
			State.World = &World;
			State.FirstTickSeconds = NowSeconds;
		}
		return State;
	}

	void RequestSpawns(ACPPController& Controller, ARTSAsyncSpawner& Spawner, FDriveState& State)
	{
		const TSharedPtr<TArray<FRTSNetSmokeScaleUnit>> Units = State.Plan.Units;
		// Spread initial actor channels over the staging period. Keep the same army and fight start.
		constexpr int32 FightRequestsPerPass = 2;
		const int32 Requests = FRTSNetSmokeFight::Enabled() ? FightRequestsPerPass : SpawnRequestsPerPass;
		for (int32 Request = 0; Request < Requests && State.NumSpawnsRequested < Units->Num(); ++Request)
		{
			const int32 Slot = State.NumSpawnsRequested++;
			const FRTSNetSmokeScaleUnit& Unit = (*Units)[Slot];
			const auto OnSpawned = [Units](const FTrainingOption&, AActor* SpawnedActor, const int32 SpawnedSlot)
			{
				if (not Units.IsValid() || not Units->IsValidIndex(SpawnedSlot) || not IsValid(SpawnedActor))
				{
					return;
				}
				(*Units)[SpawnedSlot].Actor = SpawnedActor;
				(*Units)[SpawnedSlot].bWasSpawned = true;
			};
			Spawner.AsyncSpawnOptionAtLocation(Unit.Option, Unit.Spot, &Controller, Slot, OnSpawned, FRotator::ZeroRotator,
			                                   Unit.OwningPlayer);
		}
	}

	/** @return Where the unit is: a vehicle itself, a squad the middle of its soldiers; false for one that is gone. */
	bool GetUnitPlace(const FRTSNetSmokeScaleUnit& Unit, FVector& OutPlace)
	{
		const AActor* const Actor = Unit.Actor.Get();
		if (not IsValid(Actor))
		{
			return false;
		}
		if (Unit.bIsVehicle)
		{
			OutPlace = Actor->GetActorLocation();
			return true;
		}
		const ASquadController* const Squad = Cast<ASquadController>(Actor);
		if (Squad == nullptr)
		{
			return false;
		}
		FVector Sum = FVector::ZeroVector;
		int32 NumSoldiers = 0;
		for (const ASquadUnit* const Soldier : Squad->GetSquadUnitsForNetRoster())
		{
			if (IsValid(Soldier))
			{
				Sum += Soldier->GetActorLocation();
				++NumSoldiers;
			}
		}
		OutPlace = NumSoldiers > 0 ? Sum / NumSoldiers : FVector::ZeroVector;
		return NumSoldiers > 0;
	}

	/** @return Whether the unit took the order: player 1's through the command router, as a click would. */
	bool OrderUnit(ACPPController& Controller, AActor& Actor, const FRTSNetSmokeScaleUnit& Unit, const FVector& From,
	               const FVector& To)
	{
		const FRotator ArrivalRotation = (To - From).GetSafeNormal2D().Rotation();
		if (Unit.OwningPlayer != RTSPlayers::HumanPlayer)
		{
			ICommands* const Commands = Cast<ICommands>(&Actor);
			return Commands != nullptr && Commands->MoveToLocation(To, true, ArrivalRotation) == ECommandQueueError::NoError;
		}
		FRTSPlayerCommand Command;
		Command.Type = ERTSPlayerCommandType::MoveUnits;
		Command.Location = To;
		Command.SetFlag(RTSPlayerCommandFlags::ResetQueue, true);
		FRTSPlayerCommandUnit& CommandUnit = Command.Units.AddDefaulted_GetRef();
		CommandUnit.Unit.Actor = &Actor;
		CommandUnit.Location = To;
		CommandUnit.Rotation = ArrivalRotation;
		FRTSPlayerCommandResult Result;
		FRTSPlayerCommandRouter::Submit(Controller, Command, Result);
		return Result.NumAccepted > 0;
	}

	/**
	 * @return Whether the unit took the stop order, the one the player's stop key gives (ICommands::StopCommand:
	 * the running move is ended and the queue emptied). Not a move to where it stands: that is a march of its
	 * own, to the spots of a formation around that place.
	 */
	bool StopUnit(ACPPController& Controller, AActor& Actor, const FRTSNetSmokeScaleUnit& Unit)
	{
		if (Unit.OwningPlayer != RTSPlayers::HumanPlayer)
		{
			ICommands* const Commands = Cast<ICommands>(&Actor);
			return Commands != nullptr && Commands->StopCommand() == ECommandQueueError::NoError;
		}
		FRTSPlayerCommand Command;
		Command.Type = ERTSPlayerCommandType::UnitOrder;
		Command.UnitOrderKind = ERTSUnitOrderKind::StopCommand;
		FRTSPlayerCommandUnit& CommandUnit = Command.Units.AddDefaulted_GetRef();
		CommandUnit.Unit.Actor = &Actor;
		FRTSPlayerCommandResult Result;
		FRTSPlayerCommandRouter::Submit(Controller, Command, Result);
		return Result.NumAccepted > 0;
	}

	/** A random place of the unit's part of its block, on the navigation mesh. */
	bool FindTarget(UNavigationSystemV1& NavigationSystem, FDriveState& State, const FRTSNetSmokeScaleUnit& Unit,
	                FVector& OutTarget)
	{
		for (int32 Try = 0; Try < TargetTries; ++Try)
		{
			const double OffsetX = State.Random.FRandRange(-Unit.AreaHalfSize.X, Unit.AreaHalfSize.X);
			const double OffsetY = State.Random.FRandRange(-Unit.AreaHalfSize.Y, Unit.AreaHalfSize.Y);
			FNavLocation NavigationLocation;
			if (NavigationSystem.ProjectPointToNavigation(Unit.AreaMiddle + FVector(OffsetX, OffsetY, 0.0),
			                                              NavigationLocation, TargetSearchExtent))
			{
				OutTarget = NavigationLocation.Location;
				return true;
			}
		}
		return false;
	}

	enum class EOrderKind : uint8
	{
		// The units whose own moment has come.
		Due,
		// Every unit in this frame; their own moments stay as they are.
		Volley,
		// Every unit gets the stop order where it is: the end of the march.
		Stand
	};

	int32 OrderUnits(UWorld& World, FDriveState& State, const double NowSeconds, const EOrderKind Kind)
	{
		ACPPController* const Controller = FRTS_Statics::GetRTSController(&World);
		UNavigationSystemV1* const NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		if (not IsValid(Controller) || NavigationSystem == nullptr)
		{
			return 0;
		}
		const double Period = FRTSNetSmokeScalePlan::OrderPeriodSeconds;
		int32 NumOrdered = 0;
		for (FRTSNetSmokeScaleUnit& Unit : *State.Plan.Units)
		{
			const bool bIsDue = Kind != EOrderKind::Due || NowSeconds >= Unit.NextOrderSeconds;
			AActor* const Actor = Unit.Actor.Get();
			FVector Place = FVector::ZeroVector;
			if (not bIsDue || not IsValid(Actor) || not GetUnitPlace(Unit, Place))
			{
				continue;
			}
			if (Kind == EOrderKind::Due)
			{
				// From its own moment, not from now: a pass that came late does not shift the unit's rhythm.
				const double PeriodsBehind = FMath::CeilToDouble((NowSeconds - Unit.NextOrderSeconds) / Period);
				Unit.NextOrderSeconds += Period * FMath::Max(PeriodsBehind, 1.0);
			}
			FVector Target = Place;
			if (Kind != EOrderKind::Stand && not FindTarget(*NavigationSystem, State, Unit, Target))
			{
				++State.Counters.NumOrdersWithoutTarget;
				continue;
			}
			const bool bWasTaken = Kind == EOrderKind::Stand
				                       ? StopUnit(*Controller, *Actor, Unit)
				                       : OrderUnit(*Controller, *Actor, Unit, Place, Target);
			++Unit.NumOrders;
			Unit.NumRefusedOrders += bWasTaken ? 0 : 1;
			++State.Counters.NumOrders;
			State.Counters.NumRefusedOrders += bWasTaken ? 0 : 1;
			NumOrdered += bWasTaken ? 1 : 0;
		}
		return NumOrdered;
	}

	void TickPass(UWorld& World, FDriveState& State, const double NowSeconds)
	{
		ACPPController* const Controller = FRTS_Statics::GetRTSController(&World);
		ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(&World);
		if (not IsValid(Controller) || not IsValid(Spawner))
		{
			return;
		}
		FRTSNetSmokeScalePlan& Plan = State.Plan;
		const int32 NumRounds = UE_ARRAY_COUNT(TopUpRoundSeconds);
		if (State.NumTopUpRoundsDone < NumRounds
			&& NowSeconds - Plan.StartSeconds >= TopUpRoundSeconds[State.NumTopUpRoundsDone])
		{
			Plan.TopUpSquads(*Spawner, State.NumTopUpRoundsDone, NowSeconds);
			++State.NumTopUpRoundsDone;
		}
		RequestSpawns(*Controller, *Spawner, State);
		if (NowSeconds < Plan.MarchStartSeconds || State.Counters.Phase == 2)
		{
			return;
		}
		if (Plan.bFight)
		{
			FRTSNetSmokeFight::Attack(Plan, NowSeconds, State.LastAttack);
			return;
		}
		if (State.Counters.Phase == 0)
		{
			State.Counters.Phase = 1;
			UE_LOG(LogRTSNetSmokeScale, Display, TEXT("RTS_NET_SMOKE SCALEDRIVE marching lt=%.3f units=%d"), NowSeconds,
			       Plan.Units->Num());
		}
		if (NowSeconds >= Plan.MarchEndSeconds)
		{
			State.Counters.Phase = 2;
			const int32 NumOrdered = OrderUnits(World, State, NowSeconds, EOrderKind::Stand);
			UE_LOG(LogRTSNetSmokeScale, Display, TEXT("RTS_NET_SMOKE SCALEDRIVE halted lt=%.3f ordered_to_stand=%d"),
			       NowSeconds, NumOrdered);
			return;
		}
		if (not State.bHasVolleyed && NowSeconds >= Plan.MarchStartSeconds + VolleyAfterMarchStartSeconds)
		{
			State.bHasVolleyed = true;
			++State.Counters.NumVolleys;
			const int32 NumOrdered = OrderUnits(World, State, NowSeconds, EOrderKind::Volley);
			UE_LOG(LogRTSNetSmokeScale, Display, TEXT("RTS_NET_SMOKE SCALEDRIVE volley lt=%.3f ordered=%d"), NowSeconds,
			       NumOrdered);
			return;
		}
		OrderUnits(World, State, NowSeconds, EOrderKind::Due);
	}

	void StartDrive(UWorld& World, FDriveState& State, const double NowSeconds)
	{
		const ACPPController* const Controller = FRTS_Statics::GetRTSController(&World);
		UNavigationSystemV1* const NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		const ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(&World);
		const TCHAR* FailReason = TEXT("no_controller_navigation_or_spawner");
		if (State.Plan.bFight)
		{
			FRTSPlayers::SetPlayerTeam(RTSPlayers::FirstAIPlayer, FRTSPlayers::GetPlayerTeam(RTSPlayers::HumanPlayer));
		}
		const bool bHasPlan = IsValid(Controller) && NavigationSystem != nullptr && IsValid(Spawner)
			&& State.Plan.Make(World, *Controller, *NavigationSystem, *Spawner, NowSeconds, FailReason);
		if (not bHasPlan)
		{
			State.Stage = EStage::Off;
			// The comparison fails the scale checks on this line: a drive that did not start proves nothing.
			UE_LOG(LogRTSNetSmokeScale, Display, TEXT("RTS_NET_SMOKE SCALEDRIVE failed reason=%s"), FailReason);
			return;
		}
		State.Stage = EStage::Driving;
	}

	void TickHost(UWorld& World, FDriveState& State, const double NowSeconds)
	{
		// First host frame crossing the shared stand stamp. Do not wait for a periodic
		// attack pass or issue more spawn, top-up or attack requests during settlement.
		const bool bStand = State.Plan.bFight && FRTSNetSmokeFight::CeaseFire();
		if (bStand && State.Counters.Phase != 2 && State.Plan.Units.IsValid())
		{
			State.Counters.Phase = 2;
			const int32 Stopped = OrderUnits(World, State, NowSeconds, EOrderKind::Stand);
			UE_LOG(LogRTSNetSmokeScale, Display, TEXT("RTS_NET_SMOKE FIGHT_STOP ordered=%d stamp=%.6f"),
				Stopped, FRTSNetSmokeFight::RenderStamp());
		}
		if (not bStand && NowSeconds - State.LastPassSeconds >= PassIntervalSeconds)
		{
			State.LastPassSeconds = NowSeconds;
			TickPass(World, State, NowSeconds);
		}
		const ARTSNetStateChannel* const Channel = RTSNetSmoke::FindSquadDriveChannel(World, true);
		if (Channel == nullptr || not State.Plan.Units.IsValid())
		{
			return;
		}
		if (not State.Plan.bFight && NowSeconds - State.LastTotalsSeconds >= TotalsIntervalSeconds)
		{
			State.LastTotalsSeconds = NowSeconds;
			RTSNetSmoke::LogScaleHostTotals(World, *Channel, RTSNetSmoke::FindJoinedConnection(World), *State.Plan.Units,
			                                State.Counters, NowSeconds);
		}
		if (NowSeconds - State.LastTrackSeconds >= HostTrackIntervalSeconds)
		{
			State.LastTrackSeconds = NowSeconds;
			RTSNetSmoke::LogScaleHostTracks(World, *Channel, *State.Plan.Units, NowSeconds);
		}
	}

	double GetMedian(TArray<double>& Values)
	{
		Values.Sort();
		return Values.Num() > 0 ? Values[Values.Num() / 2] : 0.0;
	}

	/** Puts the client's camera above the middle of the near block, looking straight down. */
	void PlaceCamera(UWorld& World, FDriveState& State, const TArray<FVector>& Places, const double NowSeconds)
	{
		APlayerController* const Controller = World.GetFirstPlayerController();
		APawn* const ViewPawn = IsValid(Controller) ? Controller->GetPawnOrSpectator() : nullptr;
		if (not IsValid(ViewPawn))
		{
			// The comparison fails the scale checks on this line: the client then looks at none of the units.
			UE_LOG(LogRTSNetSmokeScale, Display, TEXT("RTS_NET_SMOKE SCALECAMERA failed lt=%.3f reason=no_view_pawn"), NowSeconds);
			State.NumCameraPlacements = MAX_int32;
			return;
		}
		// Three quarters of the units are of the near block: the median of all lies in it.
		TArray<double> AllX;
		TArray<double> AllY;
		for (const FVector& Place : Places)
		{
			AllX.Add(Place.X);
			AllY.Add(Place.Y);
		}
		const FVector Median(GetMedian(AllX), GetMedian(AllY), 0.0);
		FBox NearBox(ForceInit);
		int32 NumNear = 0;
		for (const FVector& Place : Places)
		{
			if (FVector::DistSquared2D(Place, Median) <= NearBlockRadiusCm * NearBlockRadiusCm)
			{
				NearBox += Place;
				++NumNear;
			}
		}
		// No unit near the median: the two medians were of units far apart. The first unit's place then.
		const FVector Middle = NumNear > 0 ? NearBox.GetCenter() : Places[0];
		const FVector CameraLocation(Middle.X, Middle.Y, (NumNear > 0 ? NearBox.Min.Z : Middle.Z) + CameraHeightCm);
		if (State.Plan.bFight)
		{
			FRTSNetSmokeFight::Watch(CameraLocation);
		}
		ViewPawn->SetActorLocation(CameraLocation, false, nullptr, ETeleportType::TeleportPhysics);
		Controller->SetControlRotation(FRotator(CameraPitchDegrees, 0.f, 0.f));
		++State.NumCameraPlacements;
		State.CameraPlacedSeconds = NowSeconds;
		UE_LOG(LogRTSNetSmokeScale, Display,
		       TEXT("RTS_NET_SMOKE SCALECAMERA %s lt=%.3f x=%.1f y=%.1f z=%.1f pitch=%.1f units=%d near=%d"),
		       State.NumCameraPlacements == 1 ? TEXT("placed") : TEXT("moved"), NowSeconds, CameraLocation.X,
		       CameraLocation.Y, CameraLocation.Z, CameraPitchDegrees, Places.Num(), NumNear);
	}

	void TickClientCamera(UWorld& World, FDriveState& State, const ARTSNetStateChannel& Channel, const double NowSeconds)
	{
		if (State.NumCameraPlacements >= 2)
		{
			return;
		}
		TArray<FVector> Places;
		const int32 NumPlaces = RTSNetSmoke::GetScaleClientUnitPlaces(World, Channel, Places);
		if (NumPlaces == 0)
		{
			return;
		}
		State.FirstPlacesSeconds = State.FirstPlacesSeconds > 0.0 ? State.FirstPlacesSeconds : NowSeconds;
		if (NumPlaces != State.LastNumPlaces)
		{
			State.LastNumPlaces = NumPlaces;
			State.LastPlacesChangeSeconds = NowSeconds;
		}
		if (State.NumCameraPlacements == 1)
		{
			if (NowSeconds - State.CameraPlacedSeconds >= CameraSecondPlacementSeconds)
			{
				PlaceCamera(World, State, Places, NowSeconds);
			}
			return;
		}
		const bool bHasSettled = NumPlaces >= MinPlacesForCamera
			&& NowSeconds - State.LastPlacesChangeSeconds >= CameraSettleSeconds;
		if (bHasSettled || NowSeconds - State.FirstPlacesSeconds >= CameraMaxWaitSeconds)
		{
			PlaceCamera(World, State, Places, NowSeconds);
		}
	}

	void TickClient(UWorld& World, FDriveState& State, const double NowSeconds)
	{
		const ARTSNetStateChannel* const Channel = RTSNetSmoke::FindSquadDriveChannel(World, false);
		if (Channel == nullptr)
		{
			return;
		}
		if (NowSeconds - State.LastPassSeconds >= PassIntervalSeconds)
		{
			State.LastPassSeconds = NowSeconds;
			TickClientCamera(World, State, *Channel, NowSeconds);
		}
		if (not State.Plan.bFight && NowSeconds - State.LastTotalsSeconds >= TotalsIntervalSeconds)
		{
			State.LastTotalsSeconds = NowSeconds;
			RTSNetSmoke::LogScaleClientTotals(World, *Channel, NowSeconds);
			RTSNetSmoke::LogSmokeView(World, Channel, false, NowSeconds);
		}
		if (NowSeconds - State.LastTrackSeconds >= ClientTrackIntervalSeconds)
		{
			State.LastTrackSeconds = NowSeconds;
			RTSNetSmoke::LogScaleClientTracks(World, *Channel, NowSeconds);
		}
	}
}

bool RTSNetSmoke::StandaloneFight()
{
	static const bool bRequested = FParse::Param(FCommandLine::Get(), TEXT("NetSmokeStandaloneFight"));
	return bRequested;
}

bool RTSNetSmoke::TickStandaloneFight(UWorld* World)
{
	if (not StandaloneFight())
	{
		return false;
	}
	if (not IsValid(World) || World->GetNetDriver() || not World->HasBegunPlay())
	{
		return true;
	}
	using namespace RTSNetSmokeScaleDrivePrivate;
	const double Now = FPlatformTime::Seconds();
	auto& State = GetState(*World, Now);
	State.Plan.bFight = true;
	const double Elapsed = Now - State.FirstTickSeconds;
	if (State.Stage == EStage::Waiting && Elapsed >= StartDelaySeconds)
	{
		StartDrive(*World, State, Now);
	}
	if (State.Stage == EStage::Driving)
	{
		TickDriveSiteCamera(*World, Now);
		TickHost(*World, State, Now);
		FRTSNetSmokeFight::StandaloneSample(*World, Elapsed);
	}
	return true;
}

void RTSNetSmoke::TickScaleDrive(UWorld* World, const bool bIsHost, const double NowSeconds)
{
	using namespace RTSNetSmokeScaleDrivePrivate;
	TickEvInfantryDrive(World, bIsHost, NowSeconds);
	TickEvWeaponsDrive(World, bIsHost, NowSeconds);
	TickEvDeathsStatesDrive(World, bIsHost, NowSeconds);
	TickEvWorldAudioDrive(World, bIsHost, NowSeconds);
	// Asked once per process: every frame of every run without the switch costs this one test.
	static const bool bHasSwitch = FParse::Param(FCommandLine::Get(), DriveSwitch);
	if ((not bHasSwitch && not FRTSNetSmokeFight::Enabled()) || not IsValid(World))
	{
		return;
	}
	FDriveState& State = GetState(*World, NowSeconds);
	State.Plan.bFight = FRTSNetSmokeFight::Enabled();
	if (State.Plan.bFight)
	{
		FRTSNetSmokeFight::Tick(*World, bIsHost, NowSeconds);
	}
	if (State.Stage == EStage::Off)
	{
		return;
	}
	if (not bIsHost)
	{
		State.Stage = EStage::Driving;
		TickClient(*World, State, NowSeconds);
		return;
	}
	if (State.Stage == EStage::Waiting)
	{
		// Not before a client joined: the run measures what that client is sent.
		if (NowSeconds - State.FirstTickSeconds >= StartDelaySeconds && RTSNetSmoke::FindJoinedConnection(*World) != nullptr)
		{
			StartDrive(*World, State, NowSeconds);
		}
		return;
	}
	RTSNetSmoke::TickDriveSiteCamera(*World, NowSeconds);
	TickHost(*World, State, NowSeconds);
}

#endif // RTS_WITH_MAP_TESTS
