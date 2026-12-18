// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetSmokeVehicleDrive.h"

#if RTS_WITH_MAP_TESTS

#include "Camera/PlayerCameraManager.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeAttachCase.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeClientTracks.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeSquadLines.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostPawnRegistry.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommand.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSNetSmokeDrive, Log, All);

namespace RTSNetSmokeVehicleDrivePrivate
{
	const TCHAR* const DriveSwitch = TEXT("NetSmokeDriveVehicles");
	const TCHAR* const AircraftSwitch = TEXT("NetSmokeDriveAircraft");
	// The switch of the removal drive (RTSNetSmokeRuntimeDrive.h): one more vehicle, which that drive destroys.
	const TCHAR* const RemovalsSwitch = TEXT("NetSmokeDriveRemovals");
	const TCHAR* const NoAttachSwitch = TEXT("NetSmokeNoAttachCase");

	// The vehicles are spawned this long after the client joined: at runtime, not with the map.
	constexpr double StartDelaySeconds = 6.0;
	constexpr double TrackIntervalSeconds = 0.1;
	constexpr double OrderPassIntervalSeconds = 0.5;
	// A vehicle that arrived waits this long before it is sent back; one that never arrives is sent anyway.
	constexpr double ArrivedWaitSeconds = 2.0;
	constexpr double OrderTimeoutSeconds = 25.0;
	constexpr float ArrivedDistanceCm = 450.f;
	// A spawned vehicle whose net id is still unknown after this long is logged without one.
	constexpr double NetIdWaitSeconds = 5.0;

	constexpr float LaneLengthsCm[] = {3000.f, 2400.f, 1800.f};
	constexpr float LaneYawsDegrees[] = {0.f, 90.f, 45.f, 135.f};
	constexpr float LaneSpacingCm = 1200.f;
	constexpr int32 LaneSteps[] = {0, -1, 1, -2};
	constexpr int32 NumNearLanes = UE_ARRAY_COUNT(LaneSteps);
	constexpr float LaneEndToleranceCm = 150.f;
	// The engine's default cull distance of a pawn is 150 m. A far vehicle stands further from the joined
	// player's view than that with a margin, so only "always relevant" can have brought it to the client.
	constexpr float FarDistancesCm[] = {30000.f, 24000.f, 18000.f};
	constexpr float MinFarViewDistanceCm = 16000.f;
	constexpr int32 NumFarDirections = 8;
	constexpr float FarSecondLaneOffsetCm = 1000.f;
	const FVector NavigationSearchExtent(400.f, 400.f, 2000.f);
	constexpr float CameraTraceLengthCm = 100000.f;
	constexpr float GroundTraceHalfHeightCm = 100000.f;
	constexpr float ParkedSpawnLiftCm = 50.f;
	constexpr float AircraftSideOffsetCm = 3000.f;

	enum class ELane : uint8
	{
		Near,
		Far,
		// Far from the joined player's view on ground without navigation: it arrives but does not drive.
		ParkedFar,
		// Parked beside the first near lane: hung on that lane's vehicle for a while (RTSNetSmokeAttachCase).
		Carried,
		// Parked two lanes beside the first near lane, outside every lane: only there to be destroyed.
		Spare,
		Aircraft
	};

	const TCHAR* GetLaneName(const ELane Lane)
	{
		switch (Lane)
		{
		case ELane::Near: return TEXT("near");
		case ELane::Far: return TEXT("far");
		case ELane::ParkedFar: return TEXT("parked_far");
		case ELane::Carried: return TEXT("carried");
		case ELane::Spare: return TEXT("spare");
		default: return TEXT("aircraft");
		}
	}

	struct FDrivenVehicle
	{
		TWeakObjectPtr<AActor> Actor;
		FTrainingOption Option;
		FVector LaneEnds[2] = {FVector::ZeroVector, FVector::ZeroVector};
		int32 OwningPlayer = RTSPlayers::HumanPlayer;
		ELane Lane = ELane::Near;
		// The lane end the last order went to.
		int32 TargetEnd = 0;
		double SpawnedSeconds = 0.0;
		double LastOrderSeconds = 0.0;
		float ViewDistanceAtSpawnCm = 0.f;
		int32 NumOrders = 0;
		int32 NumRefusedOrders = 0;
		bool bIsSpawnPending = false;
		bool bWasSpawned = false;
		bool bWasSpawnLogged = false;
		bool bHasOrder = false;
	};

	enum class EStage : uint8
	{
		Waiting,
		Driving,
		Off
	};

	struct FDriveState
	{
		TWeakObjectPtr<UWorld> World;
		// Shared with the spawn callbacks, which may come after the world went away.
		TSharedPtr<TArray<FDrivenVehicle>> Vehicles;
		double FirstTickSeconds = 0.0;
		double LastTrackSeconds = 0.0;
		double LastOrderPassSeconds = 0.0;
		// The zero of the host's stamps, kept for the lines after the channel went away with the client.
		double HostClockStartSeconds = 0.0;
		EStage Stage = EStage::Waiting;
		bool bHasHostClockStart = false;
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

	const ARTSNetStateChannel* FindChannel(UWorld& World, const bool bIsHost)
	{
		for (TActorIterator<ARTSNetStateChannel> Iterator(&World); Iterator; ++Iterator)
		{
			const ARTSNetStateChannel* const Channel = *Iterator;
			if (IsValid(Channel) && Channel->GetIsHostSide() == bIsHost)
			{
				return Channel;
			}
		}
		return nullptr;
	}

	/** @return Where the first joined player looks from, which is what the engine measures relevancy from. */
	bool GetJoinedViewLocation(const UWorld& World, FVector& OutLocation)
	{
		const UNetDriver* const NetDriver = World.GetNetDriver();
		if (NetDriver == nullptr)
		{
			return false;
		}
		for (const UNetConnection* Connection : NetDriver->ClientConnections)
		{
			if (not IsValid(Connection) || not IsValid(Connection->PlayerController))
			{
				continue;
			}
			FRotator ViewRotation = FRotator::ZeroRotator;
			Connection->PlayerController->GetPlayerViewPoint(OutLocation, ViewRotation);
			return true;
		}
		return false;
	}

	bool FindGround(const UWorld& World, const FVector& Above, FVector& OutGround)
	{
		FHitResult GroundHit;
		const FVector TraceStart(Above.X, Above.Y, GroundTraceHalfHeightCm);
		const FVector TraceEnd(Above.X, Above.Y, -GroundTraceHalfHeightCm);
		if (not World.LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, ECC_Visibility))
		{
			return false;
		}
		OutGround = GroundHit.Location;
		return true;
	}

	/** @return Whether the spot lies on the navigation mesh within the lane tolerance; OutOnNavigation is it then. */
	bool ProjectLaneEnd(UNavigationSystemV1& NavigationSystem, const FVector& Wanted, FVector& OutOnNavigation)
	{
		FNavLocation NavigationLocation;
		if (not NavigationSystem.ProjectPointToNavigation(Wanted, NavigationLocation, NavigationSearchExtent))
		{
			return false;
		}
		OutOnNavigation = NavigationLocation.Location;
		return FVector::Dist2D(OutOnNavigation, Wanted) <= LaneEndToleranceCm;
	}

	/** @return Whether both ends of a lane from Start along Yaw lie on the navigation mesh. */
	bool MakeLane(UNavigationSystemV1& NavigationSystem, const FVector& Start, const float YawDegrees,
	              const float LengthCm, FVector OutEnds[2])
	{
		const FVector Along = FRotator(0.f, YawDegrees, 0.f).Vector();
		return ProjectLaneEnd(NavigationSystem, Start, OutEnds[0])
			&& ProjectLaneEnd(NavigationSystem, Start + Along * LengthCm, OutEnds[1]);
	}

	/** The ground under the host's start camera, on the navigation mesh: where the near lanes lie. */
	bool FindAnchor(const ACPPController& Controller, UNavigationSystemV1& NavigationSystem, FVector& OutAnchor)
	{
		const UWorld* const World = Controller.GetWorld();
		if (World == nullptr || not IsValid(Controller.PlayerCameraManager))
		{
			return false;
		}
		const FVector TraceStart = Controller.PlayerCameraManager->GetCameraLocation();
		const FVector TraceEnd = TraceStart + Controller.PlayerCameraManager->GetCameraRotation().Vector() * CameraTraceLengthCm;
		FHitResult GroundHit;
		if (not World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, ECC_Visibility))
		{
			return false;
		}
		FNavLocation NavigationLocation;
		if (not NavigationSystem.ProjectPointToNavigation(GroundHit.Location, NavigationLocation, NavigationSearchExtent))
		{
			return false;
		}
		OutAnchor = NavigationLocation.Location;
		return true;
	}

	/** The lanes beside the anchor, for the first direction and length that give the most of them. */
	struct FNearLanes
	{
		FVector Ends[NumNearLanes][2];
		int32 Num = 0;
	};

	FNearLanes FindNearLanes(UNavigationSystemV1& NavigationSystem, const FVector& Anchor)
	{
		FNearLanes Best;
		for (const float LengthCm : LaneLengthsCm)
		{
			for (const float YawDegrees : LaneYawsDegrees)
			{
				FNearLanes Found;
				const FVector Side = FRotator(0.f, YawDegrees + 90.f, 0.f).Vector();
				for (const int32 Step : LaneSteps)
				{
					const FVector Start = Anchor + Side * (LaneSpacingCm * Step);
					Found.Num += MakeLane(NavigationSystem, Start, YawDegrees, LengthCm, Found.Ends[Found.Num]) ? 1 : 0;
				}
				if (Found.Num > Best.Num)
				{
					Best = Found;
				}
				if (Best.Num == NumNearLanes)
				{
					return Best;
				}
			}
		}
		return Best;
	}

	/** Where the far vehicles go: a lane, or only ground, further from the joined player's view than the cull distance. */
	struct FFarPlace
	{
		FVector LaneEnds[2] = {FVector::ZeroVector, FVector::ZeroVector};
		FVector SecondLaneEnds[2] = {FVector::ZeroVector, FVector::ZeroVector};
		FVector ParkedGround = FVector::ZeroVector;
		bool bHasLane = false;
		bool bHasSecondLane = false;
		bool bHasParkedGround = false;
	};

	FFarPlace FindFarPlace(const UWorld& World, UNavigationSystemV1& NavigationSystem, const FVector& ViewLocation)
	{
		FFarPlace Place;
		for (const float DistanceCm : FarDistancesCm)
		{
			for (int32 Direction = 0; Direction < NumFarDirections; ++Direction)
			{
				const float YawDegrees = 360.f * Direction / NumFarDirections;
				const FVector Away = FRotator(0.f, YawDegrees, 0.f).Vector();
				FVector Ground = FVector::ZeroVector;
				if (not FindGround(World, ViewLocation + Away * DistanceCm, Ground))
				{
					continue;
				}
				if (not Place.bHasParkedGround && FVector::Dist(Ground, ViewLocation) > MinFarViewDistanceCm)
				{
					Place.ParkedGround = Ground;
					Place.bHasParkedGround = true;
				}
				// The lane runs on away from the view, so both ends are far.
				if (not MakeLane(NavigationSystem, Ground, YawDegrees, LaneLengthsCm[0], Place.LaneEnds))
				{
					continue;
				}
				const bool bBothEndsFar = FVector::Dist(Place.LaneEnds[0], ViewLocation) > MinFarViewDistanceCm
					&& FVector::Dist(Place.LaneEnds[1], ViewLocation) > MinFarViewDistanceCm;
				if (not bBothEndsFar)
				{
					continue;
				}
				Place.bHasLane = true;
				const FVector Side = FRotator(0.f, YawDegrees + 90.f, 0.f).Vector();
				Place.bHasSecondLane = MakeLane(NavigationSystem, Ground + Side * FarSecondLaneOffsetCm, YawDegrees,
				                                LaneLengthsCm[0], Place.SecondLaneEnds);
				return Place;
			}
		}
		return Place;
	}

	void AddVehicle(TArray<FDrivenVehicle>& Vehicles, const ARTSAsyncSpawner& Spawner, const EAllUnitType UnitType,
	                const uint8 Subtype, const int32 OwningPlayer, const ELane Lane, const FVector Ends[2])
	{
		const FTrainingOption Option(UnitType, Subtype);
		if (not Spawner.GetHasClassForTrainingOption(Option))
		{
			UE_LOG(LogRTSNetSmokeDrive, Display,
			       TEXT("RTS_NET_SMOKE DRIVE no_class unit_type=%d subtype=%d owner=%d lane=%s"),
			       static_cast<int32>(UnitType), static_cast<int32>(Subtype), OwningPlayer, GetLaneName(Lane));
			return;
		}
		FDrivenVehicle& Vehicle = Vehicles.AddDefaulted_GetRef();
		Vehicle.Option = Option;
		Vehicle.OwningPlayer = OwningPlayer;
		Vehicle.Lane = Lane;
		Vehicle.LaneEnds[0] = Ends[0];
		Vehicle.LaneEnds[1] = Ends[1];
	}

	void AddTank(TArray<FDrivenVehicle>& Vehicles, const ARTSAsyncSpawner& Spawner, const ETankSubtype Subtype,
	             const int32 OwningPlayer, const ELane Lane, const FVector Ends[2])
	{
		AddVehicle(Vehicles, Spawner, EAllUnitType::UNType_Tank, static_cast<uint8>(Subtype), OwningPlayer, Lane, Ends);
	}

	/**
	 * @brief Up to four vehicles of player 1 beside the anchor and up to two of player 2 far away. The two
	 * players are kept apart: vehicles that shoot each other to wrecks drive nowhere. Only on a map without
	 * far ground does player 2 get the last near lane.
	 */
	void PlanVehicles(TArray<FDrivenVehicle>& Vehicles, const ARTSAsyncSpawner& Spawner, const FNearLanes& Near,
	                  const FFarPlace& Far, const FVector& Anchor)
	{
		using namespace RTSPlayers;
		const ETankSubtype NearTanks[NumNearLanes] = {ETankSubtype::Tank_PzIV_H, ETankSubtype::Tank_Puma,
			ETankSubtype::Tank_PzII_Luchs, ETankSubtype::Tank_PantherD};
		const bool bHasFarPlace = Far.bHasLane || Far.bHasParkedGround;
		for (int32 Lane = 0; Lane < Near.Num; ++Lane)
		{
			const bool bIsPlayerTwoLane = not bHasFarPlace && Lane == NumNearLanes - 1;
			AddTank(Vehicles, Spawner, bIsPlayerTwoLane ? ETankSubtype::Tank_T26 : NearTanks[Lane],
			        bIsPlayerTwoLane ? FirstAIPlayer : HumanPlayer, ELane::Near, Near.Ends[Lane]);
		}
		if (Near.Num > 0 && not FParse::Param(FCommandLine::Get(), NoAttachSwitch))
		{
			// Half a lane beside the start of the first lane, facing along it.
			const FVector Along = (Near.Ends[0][1] - Near.Ends[0][0]).GetSafeNormal2D();
			const FVector Parked = Near.Ends[0][0] + FVector(-Along.Y, Along.X, 0.f) * (LaneSpacingCm * 0.5f)
				+ FVector(0.f, 0.f, ParkedSpawnLiftCm);
			const FVector Ends[2] = {Parked, Parked + Along};
			AddTank(Vehicles, Spawner, ETankSubtype::Tank_PzII_Luchs, HumanPlayer, ELane::Carried, Ends);
		}
		if (Near.Num > 0 && FParse::Param(FCommandLine::Get(), RemovalsSwitch))
		{
			// The lanes lie 0, -1, 1 and -2 spacings beside the anchor: two spacings is beside the last of them.
			const FVector Along = (Near.Ends[0][1] - Near.Ends[0][0]).GetSafeNormal2D();
			const FVector Parked = Near.Ends[0][0] + FVector(-Along.Y, Along.X, 0.f) * (LaneSpacingCm * 2.f)
				+ FVector(0.f, 0.f, ParkedSpawnLiftCm);
			const FVector Ends[2] = {Parked, Parked + Along};
			AddTank(Vehicles, Spawner, ETankSubtype::Tank_PzII_Luchs, HumanPlayer, ELane::Spare, Ends);
		}
		if (Far.bHasLane)
		{
			AddTank(Vehicles, Spawner, ETankSubtype::Tank_T34_76, FirstAIPlayer, ELane::Far, Far.LaneEnds);
		}
		if (Far.bHasSecondLane)
		{
			AddTank(Vehicles, Spawner, ETankSubtype::Tank_T26, FirstAIPlayer, ELane::Far, Far.SecondLaneEnds);
		}
		if (not Far.bHasLane && Far.bHasParkedGround)
		{
			const FVector Parked = Far.ParkedGround + FVector(0.f, 0.f, ParkedSpawnLiftCm);
			const FVector Ends[2] = {Parked, Parked};
			AddTank(Vehicles, Spawner, ETankSubtype::Tank_T34_76, FirstAIPlayer, ELane::ParkedFar, Ends);
		}
		if (FParse::Param(FCommandLine::Get(), AircraftSwitch))
		{
			const FVector Beside = Anchor + FVector(0.f, -AircraftSideOffsetCm, 0.f);
			const FVector Ends[2] = {Beside, Beside};
			AddVehicle(Vehicles, Spawner, EAllUnitType::UNType_Aircraft, static_cast<uint8>(EAircraftSubtype::Aircraft_Bf109),
			           HumanPlayer, ELane::Aircraft, Ends);
		}
	}

	int32 RequestSpawns(ACPPController& Controller, ARTSAsyncSpawner& Spawner,
	                    const TSharedPtr<TArray<FDrivenVehicle>>& Vehicles, const FVector& ViewLocation,
	                    const bool bHasViewLocation, const double NowSeconds)
	{
		int32 NumRequested = 0;
		for (int32 Slot = 0; Slot < Vehicles->Num(); ++Slot)
		{
			FDrivenVehicle& Vehicle = (*Vehicles)[Slot];
			const auto OnSpawned = [Vehicles](const FTrainingOption&, AActor* SpawnedActor, const int32 SpawnedSlot)
			{
				if (not Vehicles.IsValid() || not Vehicles->IsValidIndex(SpawnedSlot))
				{
					return;
				}
				FDrivenVehicle& SpawnedVehicle = (*Vehicles)[SpawnedSlot];
				SpawnedVehicle.bIsSpawnPending = false;
				if (not IsValid(SpawnedActor))
				{
					UE_LOG(LogRTSNetSmokeDrive, Display, TEXT("RTS_NET_SMOKE DRIVE spawn_failed slot=%d"), SpawnedSlot);
					return;
				}
				SpawnedVehicle.Actor = SpawnedActor;
				SpawnedVehicle.bWasSpawned = true;
				SpawnedVehicle.SpawnedSeconds = FPlatformTime::Seconds();
			};
			const FRotator SpawnRotation = (Vehicle.LaneEnds[1] - Vehicle.LaneEnds[0]).GetSafeNormal2D().Rotation();
			Vehicle.ViewDistanceAtSpawnCm = bHasViewLocation
				                                ? static_cast<float>(FVector::Dist(Vehicle.LaneEnds[0], ViewLocation))
				                                : -1.f;
			// Set first: the spawner may call back before it returns.
			Vehicle.bIsSpawnPending = true;
			Vehicle.SpawnedSeconds = NowSeconds;
			const bool bRequested = Spawner.AsyncSpawnOptionAtLocation(
				Vehicle.Option, Vehicle.LaneEnds[0], &Controller, Slot, OnSpawned, SpawnRotation, Vehicle.OwningPlayer);
			Vehicle.bIsSpawnPending = Vehicle.bIsSpawnPending && bRequested;
			NumRequested += bRequested ? 1 : 0;
		}
		return NumRequested;
	}

	void Fail(FDriveState& State, const TCHAR* Reason)
	{
		State.Stage = EStage::Off;
		// The comparison fails the vehicle checks on this line: a drive that did not start proves nothing.
		UE_LOG(LogRTSNetSmokeDrive, Display, TEXT("RTS_NET_SMOKE DRIVE failed reason=%s"), Reason);
	}

	void StartDrive(UWorld& World, FDriveState& State, const double NowSeconds)
	{
		ACPPController* const Controller = FRTS_Statics::GetRTSController(&World);
		UNavigationSystemV1* const NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(&World);
		if (not IsValid(Controller) || NavigationSystem == nullptr || not IsValid(Spawner))
		{
			Fail(State, TEXT("no_controller_navigation_or_spawner"));
			return;
		}
		FVector Anchor = FVector::ZeroVector;
		if (not FindAnchor(*Controller, *NavigationSystem, Anchor))
		{
			Fail(State, TEXT("no_ground_on_the_navigation_mesh_under_the_host_camera"));
			return;
		}
		FVector ViewLocation = FVector::ZeroVector;
		const bool bHasViewLocation = GetJoinedViewLocation(World, ViewLocation);
		const FNearLanes Near = FindNearLanes(*NavigationSystem, Anchor);
		const FFarPlace Far = bHasViewLocation ? FindFarPlace(World, *NavigationSystem, ViewLocation) : FFarPlace();
		State.Vehicles = MakeShared<TArray<FDrivenVehicle>>();
		PlanVehicles(*State.Vehicles, *Spawner, Near, Far, Anchor);
		const int32 NumRequested = RequestSpawns(*Controller, *Spawner, State.Vehicles, ViewLocation, bHasViewLocation,
		                                         NowSeconds);
		UE_LOG(LogRTSNetSmokeDrive, Display,
		       TEXT("RTS_NET_SMOKE DRIVE started lt=%.3f anchor=(%.0f,%.0f,%.0f) has_view=%d view=(%.0f,%.0f,%.0f) "
			       "near_lanes=%d far_lane=%d far_second_lane=%d far_parked_ground=%d planned=%d requested=%d"),
		       NowSeconds, Anchor.X, Anchor.Y, Anchor.Z, bHasViewLocation ? 1 : 0, ViewLocation.X, ViewLocation.Y,
		       ViewLocation.Z, Near.Num, Far.bHasLane ? 1 : 0, Far.bHasSecondLane ? 1 : 0, Far.bHasParkedGround ? 1 : 0,
		       State.Vehicles->Num(), NumRequested);
		if (NumRequested == 0)
		{
			Fail(State, TEXT("the_spawner_accepted_no_vehicle"));
			return;
		}
		State.Stage = EStage::Driving;
	}

	/** @return Whether the vehicle took the order: player 1's through the command router, as a click would. */
	bool OrderVehicle(ACPPController& Controller, AActor& Actor, const FDrivenVehicle& Vehicle, const FVector& From,
	                  const FVector& To)
	{
		const FRotator ArrivalRotation = (To - From).GetSafeNormal2D().Rotation();
		if (Vehicle.OwningPlayer != RTSPlayers::HumanPlayer)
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

	void OrderVehicles(UWorld& World, FDriveState& State, const double NowSeconds)
	{
		ACPPController* const Controller = FRTS_Statics::GetRTSController(&World);
		if (not IsValid(Controller) || not State.Vehicles.IsValid())
		{
			return;
		}
		for (FDrivenVehicle& Vehicle : *State.Vehicles)
		{
			AActor* const Actor = Vehicle.Actor.Get();
			const bool bDrives = Vehicle.Lane == ELane::Near || Vehicle.Lane == ELane::Far;
			if (not IsValid(Actor) || not bDrives)
			{
				continue;
			}
			const double SinceOrder = NowSeconds - Vehicle.LastOrderSeconds;
			const bool bHasArrived = FVector::Dist2D(Actor->GetActorLocation(), Vehicle.LaneEnds[Vehicle.TargetEnd])
				<= ArrivedDistanceCm;
			const bool bIsDue = not Vehicle.bHasOrder || SinceOrder >= OrderTimeoutSeconds
				|| (bHasArrived && SinceOrder >= ArrivedWaitSeconds);
			if (not bIsDue)
			{
				continue;
			}
			// The first order goes to the far end of the lane; every later one to the end the vehicle left.
			const int32 TargetEnd = Vehicle.bHasOrder ? 1 - Vehicle.TargetEnd : 1;
			const FVector& To = Vehicle.LaneEnds[TargetEnd];
			if (not OrderVehicle(*Controller, *Actor, Vehicle, Vehicle.LaneEnds[1 - TargetEnd], To))
			{
				// Asked again on the next pass.
				++Vehicle.NumRefusedOrders;
				continue;
			}
			Vehicle.bHasOrder = true;
			Vehicle.TargetEnd = TargetEnd;
			Vehicle.LastOrderSeconds = NowSeconds;
			++Vehicle.NumOrders;
			UE_LOG(LogRTSNetSmokeDrive, Display,
			       TEXT("RTS_NET_SMOKE DRIVE order lt=%.3f unit=%s owner=%d lane=%s to=(%.0f,%.0f) orders=%d refused=%d"),
			       NowSeconds, *Actor->GetName(), Vehicle.OwningPlayer, GetLaneName(Vehicle.Lane), To.X, To.Y,
			       Vehicle.NumOrders, Vehicle.NumRefusedOrders);
		}
	}

	/** Host: the vehicle parked beside the first near lane is hung on that lane's vehicle and taken off again. */
	void TickAttach(UWorld& World, const FDriveState& State, const double NowSeconds)
	{
		if (not State.Vehicles.IsValid())
		{
			return;
		}
		AActor* Carrier = nullptr;
		AActor* Carried = nullptr;
		for (const FDrivenVehicle& Vehicle : *State.Vehicles)
		{
			Carrier = Carrier == nullptr && Vehicle.Lane == ELane::Near ? Vehicle.Actor.Get() : Carrier;
			Carried = Carried == nullptr && Vehicle.Lane == ELane::Carried ? Vehicle.Actor.Get() : Carried;
		}
		if (Carried == nullptr)
		{
			return;
		}
		RTSNetSmoke::TickAttachCase(World, Carrier, Carrier != nullptr ? RTSNetSmoke::GetNetIdOfActor(World, *Carrier) : 0, Carried,
		                            RTSNetSmoke::GetNetIdOfActor(World, *Carried), NowSeconds);
	}

	/** Host: one TRACK line per driven vehicle, and once per vehicle the line that says it was spawned. */
	void LogHostTracks(UWorld& World, FDriveState& State, const double NowSeconds)
	{
		if (not State.Vehicles.IsValid())
		{
			return;
		}
		const ARTSNetStateChannel* const Channel = FindChannel(World, true);
		if (Channel != nullptr)
		{
			State.HostClockStartSeconds = Channel->GetStats().HostClockStartSeconds;
			State.bHasHostClockStart = true;
		}
		// The time the channel stamped this frame's keyframes with. Before it sends movement, and after it went
		// away with the client, this frame's time on the same clock; -1 only while that clock is not known.
		double HostSeconds = State.bHasHostClockStart ? NowSeconds - State.HostClockStartSeconds : -1.0;
		if (Channel != nullptr && Channel->GetFrameHostSeconds() > 0.0)
		{
			HostSeconds = Channel->GetFrameHostSeconds();
		}
		FVector ViewLocation = FVector::ZeroVector;
		const bool bHasViewLocation = GetJoinedViewLocation(World, ViewLocation);
		for (FDrivenVehicle& Vehicle : *State.Vehicles)
		{
			const AActor* const Actor = Vehicle.Actor.Get();
			if (not Vehicle.bWasSpawned || not IsValid(Actor))
			{
				continue;
			}
			const uint64 NetId = RTSNetSmoke::GetNetIdOfActor(World, *Actor);
			const FVector Location = Actor->GetActorLocation();
			const float ViewDistance = bHasViewLocation ? static_cast<float>(FVector::Dist(Location, ViewLocation)) : -1.f;
			const bool bGaveUpOnNetId = NowSeconds - Vehicle.SpawnedSeconds >= NetIdWaitSeconds;
			if (not Vehicle.bWasSpawnLogged && (NetId != 0 || bGaveUpOnNetId))
			{
				Vehicle.bWasSpawnLogged = true;
				UE_LOG(LogRTSNetSmokeDrive, Display,
				       TEXT("RTS_NET_SMOKE DRIVE spawned lt=%.3f key=N:%llu unit=%s class=%s owner=%d lane=%s "
					       "view_dist=%.0f view_dist_planned=%.0f id_after=%.2f"),
				       Vehicle.SpawnedSeconds, NetId, *Actor->GetName(), *Actor->GetClass()->GetName(),
				       Vehicle.OwningPlayer, GetLaneName(Vehicle.Lane), ViewDistance, Vehicle.ViewDistanceAtSpawnCm,
				       NowSeconds - Vehicle.SpawnedSeconds);
			}
			if (NetId == 0)
			{
				continue;
			}
			UE_LOG(LogRTSNetSmokeDrive, Display,
			       TEXT("RTS_NET_SMOKE TRACK side=host lt=%.3f t=%.4f channel=%d key=N:%llu x=%.1f y=%.1f z=%.1f yaw=%.2f "
				       "spd=%.1f attached=%d repl_move=%d view_dist=%.0f %s"),
			       NowSeconds, HostSeconds, Channel != nullptr ? 1 : 0, NetId, Location.X, Location.Y, Location.Z, Actor->GetActorRotation().Yaw,
			       Actor->GetVelocity().Size(), Actor->GetAttachParentActor() != nullptr ? 1 : 0,
			       Actor->IsReplicatingMovement() ? 1 : 0, ViewDistance,
			       *RTSNetSmoke::DescribeHostOptimizer(World, Channel, *Actor));
		}
	}
}

AActor* RTSNetSmoke::FindSpareDriveVehicle(UWorld& World, const double NowSeconds)
{
	using namespace RTSNetSmokeVehicleDrivePrivate;
	const FDriveState& State = GetState(World, NowSeconds);
	if (not State.Vehicles.IsValid())
	{
		return nullptr;
	}
	for (const FDrivenVehicle& Vehicle : *State.Vehicles)
	{
		if (Vehicle.Lane == ELane::Spare && IsValid(Vehicle.Actor.Get()))
		{
			return Vehicle.Actor.Get();
		}
	}
	return nullptr;
}

void RTSNetSmoke::TickVehicleDrive(UWorld* World, const bool bIsHost, const double NowSeconds)
{
	using namespace RTSNetSmokeVehicleDrivePrivate;
	if (not IsValid(World))
	{
		return;
	}
	FDriveState& State = GetState(*World, NowSeconds);
	if (State.Stage == EStage::Off)
	{
		return;
	}
	if (bIsHost && State.Stage == EStage::Waiting)
	{
		if (not FParse::Param(FCommandLine::Get(), DriveSwitch))
		{
			State.Stage = EStage::Off;
			return;
		}
		if (NowSeconds - State.FirstTickSeconds < StartDelaySeconds)
		{
			return;
		}
		StartDrive(*World, State, NowSeconds);
		return;
	}
	if (bIsHost)
	{
		TickAttach(*World, State, NowSeconds);
	}
	if (bIsHost && NowSeconds - State.LastOrderPassSeconds >= OrderPassIntervalSeconds)
	{
		State.LastOrderPassSeconds = NowSeconds;
		OrderVehicles(*World, State, NowSeconds);
	}
	if (NowSeconds - State.LastTrackSeconds < TrackIntervalSeconds)
	{
		return;
	}
	State.LastTrackSeconds = NowSeconds;
	if (bIsHost)
	{
		LogHostTracks(*World, State, NowSeconds);
		return;
	}
	RTSNetSmoke::LogClientTracks(*World, NowSeconds);
}

#endif // RTS_WITH_MAP_TESTS
