// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetSmokeSquadDrive.h"

#if RTS_WITH_MAP_TESTS

#include "Camera/PlayerCameraManager.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NavigationSystem.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeDriveSite.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeSquadCamera.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeSquadHideShow.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeSquadLines.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommand.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSNetSmokeSquads, Log, All);

namespace RTSNetSmokeSquadDrivePrivate
{
	const TCHAR* const DriveSwitch = TEXT("NetSmokeDriveSquads");
	const TCHAR* const TeamWeaponSwitch = TEXT("NetSmokeDriveTeamWeapon");
	const TCHAR* const HostViewLaneName = TEXT("host_view");

	// The squads are spawned this long after the host's first tick of the drive, and not before a client
	// joined: at runtime, and after the vehicle drive's vehicles, which stand nearer to the anchor.
	constexpr double StartDelaySeconds = 8.0;
	constexpr double TrackIntervalSeconds = 0.2;
	constexpr double SquadLineIntervalSeconds = 1.0;
	constexpr double OrderPassIntervalSeconds = 0.5;
	// A squad that arrived waits this long before it is sent back; one that never arrives is sent anyway.
	// Long enough to walk the last stretch (ArrivedDistanceCm at walking pace) and stand for a while.
	constexpr double ArrivedWaitSeconds = 3.0;
	constexpr double OrderTimeoutSeconds = 25.0;
	constexpr float ArrivedDistanceCm = 500.f;
	// One soldier of the first squad is killed this long after the squad got its first order.
	constexpr double KillAfterFirstOrderSeconds = 12.0;
	// Late enough for the squad to have given the position check its rows; the client must then be rid of it.
	constexpr double WipeAfterFirstOrderSeconds = 45.0;
	// A squad that is alone with one soldier destroys itself with it: no soldier of a smaller squad is killed.
	constexpr int32 MinSoldiersToKillOne = 3;

	// The near lanes lie this far to the sides of the anchor: outside the lanes of the vehicle drive, whose
	// vehicles would run the soldiers over.
	// The side of negative Y first: on the test map the other side lies beside the player's flak position, which
	// the map's enemy bombers attack (fourth run: they killed the squad there in both runs).
	constexpr float NearSideOffsetsCm[] = {-5200.f, -6600.f, 5200.f, 6600.f};
	constexpr int32 NumNearSquads = 2;
	// One squad stands this far behind the anchor, seen from the host's camera: beside nothing the drives move,
	// and so close under the host's camera that the host's optimizer takes it to be in view (within
	// DeveloperSettings::Optimization::DistanceAlwaysConsiderUnitInFOV of a camera at its start height).
	constexpr float HostViewSpotBehindAnchorCm = 2600.f;
	constexpr float LaneLengthsCm[] = {1800.f, 1200.f};
	constexpr float LaneYawsDegrees[] = {0.f, 90.f, 45.f, 135.f};
	constexpr float LaneEndToleranceCm = 150.f;
	// Player 2's squad stands far from the joined player's view, where no unit of player 1 sees it.
	constexpr float MinFarViewDistanceCm = 15000.f;
	const FVector NavigationSearchExtent(400.f, 400.f, 2000.f);

	struct FDrivenSquad
	{
		TWeakObjectPtr<AActor> Actor;
		FTrainingOption Option;
		FVector LaneEnds[2] = {FVector::ZeroVector, FVector::ZeroVector};
		int32 OwningPlayer = RTSPlayers::HumanPlayer;
		const TCHAR* LaneName = TEXT("near");
		// The lane end the last order went to.
		int32 TargetEnd = 0;
		double SpawnedSeconds = 0.0;
		double FirstOrderSeconds = 0.0;
		double LastOrderSeconds = 0.0;
		// When the squad was first seen at the end its last order went to; zero while it is under way.
		double ArrivedSeconds = 0.0;
		int32 NumOrders = 0;
		int32 NumRefusedOrders = 0;
		bool bMarches = true;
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
		TSharedPtr<TArray<FDrivenSquad>> Squads;
		double FirstTickSeconds = 0.0;
		double LastTrackSeconds = 0.0;
		double LastSquadLineSeconds = 0.0;
		double LastOrderPassSeconds = 0.0;
		EStage Stage = EStage::Waiting;
		bool bHasKilled = false;
		bool bHasWiped = false;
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

#include "RTSNetSmokeSquadSpawn.inl"

	/** @return Whether a lane from Start lies on the navigation mesh, for the first length and direction that do. */
	bool FindLane(UNavigationSystemV1& NavigationSystem, const FVector& Start, FVector OutEnds[2])
	{
		if (not ProjectLaneEnd(NavigationSystem, Start, OutEnds[0]) || not HasSpawnRoom(NavigationSystem, OutEnds[0]))
		{
			return false;
		}
		for (const float LengthCm : LaneLengthsCm)
		{
			for (const float YawDegrees : LaneYawsDegrees)
			{
				const FVector Along = FRotator(0.f, YawDegrees, 0.f).Vector();
				if (ProjectLaneEnd(NavigationSystem, Start + Along * LengthCm, OutEnds[1]))
				{
					return true;
				}
			}
		}
		return false;
	}

	/** @return Whether a lane was found whose ends are both far from where the joined player looks from. */
	bool FindFarLane(UNavigationSystemV1& NavigationSystem, const FVector& ViewLocation, const FVector& Anchor,
	                 const TArray<FVector>& FarSites, FVector OutEnds[2])
	{
		// The far sites of the small drives (RTSNetSmokeDriveSite.h): safe ground of the map, the safe distance
		// from the anchor, from the view and from the far place of the vehicle drive.
		for (const FVector& Ground : FarSites)
		{
			const bool bHasLane = FindLane(NavigationSystem, Ground, OutEnds);
			// Also far from the anchor: the squads beside it must stay outside the view of the client's camera,
			// which is put above this lane.
			const bool bIsFarFromAnchor = bHasLane && FVector::Dist2D(OutEnds[0], Anchor) > MinFarViewDistanceCm
				&& FVector::Dist2D(OutEnds[1], Anchor) > MinFarViewDistanceCm;
			if (bHasLane && bIsFarFromAnchor && FVector::Dist(OutEnds[0], ViewLocation) > MinFarViewDistanceCm
				&& FVector::Dist(OutEnds[1], ViewLocation) > MinFarViewDistanceCm)
			{
				return true;
			}
		}
		return false;
	}

	void AddSquad(TArray<FDrivenSquad>& Squads, const ARTSAsyncSpawner& Spawner, const ESquadSubtype Subtype,
	              const int32 OwningPlayer, const TCHAR* LaneName, const FVector Ends[2], const bool bMarches)
	{
		const FTrainingOption Option(EAllUnitType::UNType_Squad, static_cast<uint8>(Subtype));
		if (not Spawner.GetHasClassForTrainingOption(Option))
		{
			UE_LOG(LogRTSNetSmokeSquads, Display, TEXT("RTS_NET_SMOKE SQUADDRIVE no_class subtype=%d owner=%d lane=%s"),
			       static_cast<int32>(Subtype), OwningPlayer, LaneName);
			return;
		}
		FDrivenSquad& Squad = Squads.AddDefaulted_GetRef();
		Squad.Option = Option;
		Squad.OwningPlayer = OwningPlayer;
		Squad.LaneName = LaneName;
		Squad.LaneEnds[0] = Ends[0];
		Squad.LaneEnds[1] = Ends[1];
		Squad.bMarches = bMarches;
	}

	/** A squad of player 1 that stands in the host's own view: what the host shows of it follows the host's camera. */
	void PlanHostViewSquad(TArray<FDrivenSquad>& Squads, const ARTSAsyncSpawner& Spawner,
	                       UNavigationSystemV1& NavigationSystem, const FVector& Wanted)
	{
		FVector Spot = FVector::ZeroVector;
		if (not ProjectLaneEnd(NavigationSystem, Wanted, Spot))
		{
			UE_LOG(LogRTSNetSmokeSquads, Display,
			       TEXT("RTS_NET_SMOKE SQUADDRIVE no_host_view_spot wanted=(%.0f,%.0f,%.0f) reason=not_on_the_navigation_mesh"),
			       Wanted.X, Wanted.Y, Wanted.Z);
			return;
		}
		const FVector Ends[2] = {Spot, Spot + FVector(1.f, 0.f, 0.f)};
		AddSquad(Squads, Spawner, ESquadSubtype::Squad_Ger_JagerTruppKar98k, RTSPlayers::HumanPlayer, HostViewLaneName,
		         Ends, false);
	}

	/**
	 * @brief Two squads of player 1 to the sides of the anchor, one of player 2 far away, kept apart so none shoots.
	 * @param OutFarLaneStart Where the far squad starts, when the return value says it has a lane.
	 * @return Whether the far squad got its lane; true without a joined player, who the lane is kept away from.
	 */
	bool PlanSquads(TArray<FDrivenSquad>& Squads, const ARTSAsyncSpawner& Spawner, UNavigationSystemV1& NavigationSystem,
	                const FVector& Anchor, const FVector* ViewLocation, const TArray<FVector>& FarSites,
	                FVector& OutFarLaneStart)
	{
		using namespace RTSPlayers;
		const ESquadSubtype NearSubtypes[NumNearSquads] = {ESquadSubtype::Squad_Ger_JagerTruppKar98k,
			ESquadSubtype::Squad_Ger_LMGSquad};
		FVector Ends[2];
		int32 NumNear = 0;
		FVector FreeNearSpot = FVector::ZeroVector;
		bool bHasFreeNearSpot = false;
		for (const float SideOffsetCm : NearSideOffsetsCm)
		{
			constexpr float InsetCm = 500.f;
			const float InsetOffset = SideOffsetCm - FMath::Sign(SideOffsetCm) * InsetCm;
			if (not FindLane(NavigationSystem, Anchor + FVector(0.f, SideOffsetCm, 0.f), Ends)
				&& not FindLane(NavigationSystem, Anchor + FVector(0.f, InsetOffset, 0.f), Ends))
			{
				continue;
			}
			if (NumNear < NumNearSquads)
			{
				AddSquad(Squads, Spawner, NearSubtypes[NumNear], HumanPlayer, TEXT("near"), Ends, true);
				++NumNear;
				continue;
			}
			FreeNearSpot = Ends[0];
			bHasFreeNearSpot = true;
		}
		const bool bHasFarLane = ViewLocation != nullptr
			&& FindFarLane(NavigationSystem, *ViewLocation, Anchor, FarSites, Ends);
		if (bHasFarLane)
		{
			AddSquad(Squads, Spawner, ESquadSubtype::Squad_Rus_Mosin, FirstAIPlayer, TEXT("far"), Ends, true);
			OutFarLaneStart = Ends[0];
		}
		if (bHasFreeNearSpot && FParse::Param(FCommandLine::Get(), TeamWeaponSwitch))
		{
			const FVector CrewEnds[2] = {FreeNearSpot, FreeNearSpot + FVector(1.f, 0.f, 0.f)};
			AddSquad(Squads, Spawner, ESquadSubtype::Squad_Ger_PaK38, HumanPlayer, TEXT("team_weapon"), CrewEnds, false);
		}
		return bHasFarLane || ViewLocation == nullptr;
	}

	int32 RequestSpawns(ACPPController& Controller, ARTSAsyncSpawner& Spawner,
	                    const TSharedPtr<TArray<FDrivenSquad>>& Squads, const double NowSeconds)
	{
		int32 NumRequested = 0;
		for (int32 Slot = 0; Slot < Squads->Num(); ++Slot)
		{
			FDrivenSquad& Squad = (*Squads)[Slot];
			const auto OnSpawned = [Squads](const FTrainingOption&, AActor* SpawnedActor, const int32 SpawnedSlot)
			{
				if (not Squads.IsValid() || not Squads->IsValidIndex(SpawnedSlot))
				{
					return;
				}
				if (not IsValid(SpawnedActor))
				{
					UE_LOG(LogRTSNetSmokeSquads, Display, TEXT("RTS_NET_SMOKE SQUADDRIVE spawn_failed slot=%d"), SpawnedSlot);
					return;
				}
				FDrivenSquad& SpawnedSquad = (*Squads)[SpawnedSlot];
				SpawnedSquad.Actor = SpawnedActor;
				SpawnedSquad.bWasSpawned = true;
				SpawnedSquad.SpawnedSeconds = FPlatformTime::Seconds();
			};
			const FRotator SpawnRotation = (Squad.LaneEnds[1] - Squad.LaneEnds[0]).GetSafeNormal2D().Rotation();
			Squad.SpawnedSeconds = NowSeconds;
			NumRequested += Spawner.AsyncSpawnOptionAtLocation(Squad.Option, Squad.LaneEnds[0], &Controller, Slot,
			                                                   OnSpawned, SpawnRotation, Squad.OwningPlayer) ? 1 : 0;
		}
		return NumRequested;
	}

	void Fail(FDriveState& State, const TCHAR* Reason)
	{
		State.Stage = EStage::Off;
		// The comparison fails the squad checks on this line: a drive that did not start proves nothing.
		UE_LOG(LogRTSNetSmokeSquads, Display, TEXT("RTS_NET_SMOKE SQUADDRIVE failed reason=%s"), Reason);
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
		// The one site of the small drives, with the host's camera on it: see the vehicle drive.
		const RTSNetSmoke::FSmallDriveSite& Site = RTSNetSmoke::GetSmallDriveSite(World, *NavigationSystem, NowSeconds);
		if (not Site.bIsFound)
		{
			Fail(State, Site.FailReason);
			return;
		}
		const FVector Anchor = Site.Anchor;
		FVector ViewLocation = FVector::ZeroVector;
		FRotator ViewRotation = FRotator::ZeroRotator;
		const UNetConnection* const Connection = RTSNetSmoke::FindJoinedConnection(World);
		if (Connection != nullptr)
		{
			Connection->PlayerController->GetPlayerViewPoint(ViewLocation, ViewRotation);
		}
		State.Squads = MakeShared<TArray<FDrivenSquad>>();
		const FVector* const ViewOfJoined = Connection != nullptr ? &ViewLocation : nullptr;
		TArray<FVector> FarSites;
		RTSNetSmoke::GetSmallDriveFarSites(World, *NavigationSystem, ViewOfJoined, FarSites);
		FVector FarLaneStart = FVector::ZeroVector;
		if (not PlanSquads(*State.Squads, *Spawner, *NavigationSystem, Anchor, ViewOfJoined, FarSites, FarLaneStart))
		{
			// Not a drive with a squad less: the checks on the second player's squad and on the client's camera,
			// which is put above it, would then fail for a reason nobody names.
			UE_LOG(LogRTSNetSmokeSquads, Display, TEXT("RTS_NET_SMOKE SQUADDRIVE no_far_lane lt=%.3f far_sites=%d"),
			       NowSeconds, FarSites.Num());
			Fail(State, TEXT("far_lane_not_placed"));
			return;
		}
		if (ViewOfJoined != nullptr)
		{
			RTSNetSmoke::NoteSmallDriveFarPlaceTaken(World, FarLaneStart);
		}
		// Last: the squads planned before keep their order, which the kill and the wipe go by.
		const FVector CameraForward = Controller->PlayerCameraManager->GetCameraRotation().Vector().GetSafeNormal2D();
		PlanHostViewSquad(*State.Squads, *Spawner, *NavigationSystem, Anchor - CameraForward * HostViewSpotBehindAnchorCm);
		const int32 NumRequested = RequestSpawns(*Controller, *Spawner, State.Squads, NowSeconds);
		UE_LOG(LogRTSNetSmokeSquads, Display,
		       TEXT("RTS_NET_SMOKE SQUADDRIVE started lt=%.3f anchor=(%.0f,%.0f,%.0f) has_view=%d planned=%d requested=%d "
			       "site_hostile_cm=%.0f site_safe_cm=%.0f site_spots=%d host_camera_placed=%d far_sites=%d "
			       "far_lane=(%.0f,%.0f,%.0f)"),
		       NowSeconds, Anchor.X, Anchor.Y, Anchor.Z, Connection != nullptr ? 1 : 0, State.Squads->Num(), NumRequested,
		       Site.HostileCm, RTSNetSmoke::DriveSiteSafeDistanceCm, Site.NumSpots, Site.bIsCameraPlaced ? 1 : 0,
		       FarSites.Num(), FarLaneStart.X, FarLaneStart.Y, FarLaneStart.Z);
		if (NumRequested == 0)
		{
			Fail(State, TEXT("the_spawner_accepted_no_squad"));
			return;
		}
		State.Stage = EStage::Driving;
	}

	/** @return The middle of the squad's living soldiers; false for a squad without any. */
	bool GetSquadCentre(const ASquadController& Squad, FVector& OutCentre)
	{
		FVector Sum = FVector::ZeroVector;
		int32 NumSoldiers = 0;
		for (const ASquadUnit* const Soldier : Squad.GetSquadUnitsForNetRoster())
		{
			if (IsValid(Soldier))
			{
				Sum += Soldier->GetActorLocation();
				++NumSoldiers;
			}
		}
		OutCentre = NumSoldiers > 0 ? Sum / NumSoldiers : FVector::ZeroVector;
		return NumSoldiers > 0;
	}

	/** @return Whether the squad took the order: player 1's through the command router, as a click would. */
	bool OrderSquad(ACPPController& Controller, AActor& Actor, const FDrivenSquad& Squad, const FVector& From,
	                const FVector& To)
	{
		const FRotator ArrivalRotation = (To - From).GetSafeNormal2D().Rotation();
		if (Squad.OwningPlayer != RTSPlayers::HumanPlayer)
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

	void OrderSquads(UWorld& World, FDriveState& State, const double NowSeconds)
	{
		ACPPController* const Controller = FRTS_Statics::GetRTSController(&World);
		if (not IsValid(Controller) || not State.Squads.IsValid())
		{
			return;
		}
		for (FDrivenSquad& Squad : *State.Squads)
		{
			ASquadController* const Actor = Cast<ASquadController>(Squad.Actor.Get());
			FVector Centre = FVector::ZeroVector;
			// A squad whose soldiers are still loading has nobody to march.
			if (not IsValid(Actor) || not Squad.bMarches
				|| (not Squad.bHasOrder && not IsReadyForFirstOrder(*Actor)) || not GetSquadCentre(*Actor, Centre))
			{
				continue;
			}
			const double SinceOrder = NowSeconds - Squad.LastOrderSeconds;
			const bool bHasArrived = Squad.bHasOrder
				&& FVector::Dist2D(Centre, Squad.LaneEnds[Squad.TargetEnd]) <= ArrivedDistanceCm;
			// The wait counts from the arrival, so the squad walks to its end and stands before it is sent back:
			// counted from the order, a squad on a short lane was turned around at full run every time.
			Squad.ArrivedSeconds = not bHasArrived ? 0.0 : (Squad.ArrivedSeconds > 0.0 ? Squad.ArrivedSeconds : NowSeconds);
			const bool bIsDue = not Squad.bHasOrder || SinceOrder >= OrderTimeoutSeconds
				|| (bHasArrived && NowSeconds - Squad.ArrivedSeconds >= ArrivedWaitSeconds);
			if (not bIsDue)
			{
				continue;
			}
			// The first order goes to the far end of the lane; every later one to the end the squad left.
			const int32 TargetEnd = Squad.bHasOrder ? 1 - Squad.TargetEnd : 1;
			const FVector& To = Squad.LaneEnds[TargetEnd];
			if (not OrderSquad(*Controller, *Actor, Squad, Squad.LaneEnds[1 - TargetEnd], To))
			{
				// Asked again on the next pass.
				++Squad.NumRefusedOrders;
				continue;
			}
			Squad.FirstOrderSeconds = Squad.bHasOrder ? Squad.FirstOrderSeconds : NowSeconds;
			Squad.bHasOrder = true;
			Squad.TargetEnd = TargetEnd;
			Squad.LastOrderSeconds = NowSeconds;
			Squad.ArrivedSeconds = 0.0;
			++Squad.NumOrders;
			UE_LOG(LogRTSNetSmokeSquads, Display,
			       TEXT("RTS_NET_SMOKE SQUADDRIVE order lt=%.3f unit=%s owner=%d lane=%s to=(%.0f,%.0f) orders=%d refused=%d"),
			       NowSeconds, *Actor->GetName(), Squad.OwningPlayer, Squad.LaneName, To.X, To.Y, Squad.NumOrders,
			       Squad.NumRefusedOrders);
		}
	}

	/** @return The first marching squad of the host's player that has this many soldiers or more; else null. */
	const FDrivenSquad* FindOwnSquadWithSoldiers(const FDriveState& State, const int32 MinSoldiers, const double NowSeconds,
	                                            const double MinSecondsAfterFirstOrder)
	{
		for (const FDrivenSquad& Squad : *State.Squads)
		{
			const ASquadController* const Actor = Cast<ASquadController>(Squad.Actor.Get());
			const bool bFits = IsValid(Actor) && Squad.bMarches && Squad.bHasOrder
				&& Squad.OwningPlayer == RTSPlayers::HumanPlayer
				&& NowSeconds - Squad.FirstOrderSeconds >= MinSecondsAfterFirstOrder
				&& Actor->GetSquadUnitsCount() >= MinSoldiers;
			if (bFits)
			{
				return &Squad;
			}
		}
		return nullptr;
	}

	/** Host, once: one soldier of a marching squad dies, so its slot must leave the client's roster. */
	void KillOneSoldier(UWorld& World, FDriveState& State, const double NowSeconds)
	{
		const ARTSNetStateChannel* const Channel = RTSNetSmoke::FindSquadDriveChannel(World, true);
		if (State.bHasKilled || not State.Squads.IsValid() || Channel == nullptr)
		{
			return;
		}
		// Not always the first squad: the map's own enemies may have cut it down before its turn.
		const FDrivenSquad* const Squad = FindOwnSquadWithSoldiers(State, MinSoldiersToKillOne, NowSeconds,
		                                                         KillAfterFirstOrderSeconds);
		const ASquadController* const Actor = Squad != nullptr ? Cast<ASquadController>(Squad->Actor.Get()) : nullptr;
		if (Actor == nullptr)
		{
			return;
		}
		for (ASquadUnit* const Soldier : Actor->GetSquadUnitsForNetRoster())
		{
			FRTSNetSquadSlotId SlotId;
			bool bIsSent = false;
			// Only a soldier the client was told of: the death must take something away there.
			if (not IsValid(Soldier) || not Channel->GetHostSquads().FindSlotOfSoldier(Soldier, SlotId, bIsSent) || not bIsSent)
			{
				continue;
			}
			State.bHasKilled = true;
			UE_LOG(LogRTSNetSmokeSquads, Display, TEXT("RTS_NET_SMOKE SQUADDRIVE kill lt=%.3f squad=%u slot=%d unit=%s"),
			       NowSeconds, SlotId.SquadId, static_cast<int32>(SlotId.Slot), *Soldier->GetName());
			Soldier->TakeFatalDamage();
			return;
		}
	}

	/** Host, once, late in the drive: every soldier of one squad dies, so the whole squad must leave the client. */
	void WipeOneSquad(UWorld& World, FDriveState& State, const double NowSeconds)
	{
		const ARTSNetStateChannel* const Channel = RTSNetSmoke::FindSquadDriveChannel(World, true);
		if (State.bHasWiped || not State.bHasKilled || not State.Squads.IsValid() || Channel == nullptr)
		{
			return;
		}
		const FDrivenSquad* const Squad = FindOwnSquadWithSoldiers(State, 1, NowSeconds, WipeAfterFirstOrderSeconds);
		const ASquadController* const Actor = Squad != nullptr ? Cast<ASquadController>(Squad->Actor.Get()) : nullptr;
		const uint32 SquadId = Actor != nullptr ? Channel->GetHostSquads().FindSquadId(Actor) : 0;
		if (SquadId == 0)
		{
			return;
		}
		State.bHasWiped = true;
		// A copy: the squad's own list shrinks with every death.
		const TArray<ASquadUnit*> Soldiers = Actor->GetSquadUnitsForNetRoster();
		UE_LOG(LogRTSNetSmokeSquads, Display, TEXT("RTS_NET_SMOKE SQUADDRIVE wipe lt=%.3f squad=%u unit=%s soldiers=%d"),
		       NowSeconds, SquadId, *Actor->GetName(), Soldiers.Num());
		for (ASquadUnit* const Soldier : Soldiers)
		{
			if (IsValid(Soldier))
			{
				Soldier->TakeFatalDamage();
			}
		}
	}

	/** Host: the SQUAD and TRACK lines of one driven squad, and once the line that says the client can know it. */
	void LogHostLinesOfSquad(UWorld& World, const ARTSNetStateChannel& Channel, FDrivenSquad& Squad,
	                         const bool bIsSquadLineDue, const bool bIsTrackDue, const double NowSeconds)
	{
		const ASquadController* const Actor = Cast<ASquadController>(Squad.Actor.Get());
		if (not IsValid(Actor))
		{
			return;
		}
		const uint32 SquadId = bIsSquadLineDue ? RTSNetSmoke::LogHostSquad(Channel, *Actor, NowSeconds) : 0;
		if (SquadId != 0 && not Squad.bWasSpawnLogged)
		{
			Squad.bWasSpawnLogged = true;
			UE_LOG(LogRTSNetSmokeSquads, Display,
			       TEXT("RTS_NET_SMOKE SQUADDRIVE spawned lt=%.3f squad=%u unit=%s class=%s owner=%d lane=%s "
				       "marches=%d replicates=%d of_the_map=%d id_after=%.2f"),
			       NowSeconds, SquadId, *Actor->GetName(), *Actor->GetClass()->GetName(), Squad.OwningPlayer,
			       Squad.LaneName, Squad.bMarches ? 1 : 0, Actor->GetIsReplicated() ? 1 : 0,
			       Actor->IsNetStartupActor() ? 1 : 0, NowSeconds - Squad.SpawnedSeconds);
		}
		if (bIsTrackDue)
		{
			RTSNetSmoke::LogHostSquadTracks(World, Channel, *Actor, NowSeconds);
		}
	}

	/** @return The squad that stands in the host's own view, or null when it was not spawned. */
	const ASquadController* FindStandingSquadInHostView(const FDriveState& State)
	{
		if (not State.Squads.IsValid())
		{
			return nullptr;
		}
		for (const FDrivenSquad& Squad : *State.Squads)
		{
			if (FCString::Strcmp(Squad.LaneName, HostViewLaneName) == 0)
			{
				return Cast<ASquadController>(Squad.Actor.Get());
			}
		}
		return nullptr;
	}

	void TickHost(UWorld& World, FDriveState& State, const double NowSeconds)
	{
		if (NowSeconds - State.LastOrderPassSeconds >= OrderPassIntervalSeconds)
		{
			State.LastOrderPassSeconds = NowSeconds;
			OrderSquads(World, State, NowSeconds);
			KillOneSoldier(World, State, NowSeconds);
			WipeOneSquad(World, State, NowSeconds);
		}
		const ARTSNetStateChannel* const Channel = RTSNetSmoke::FindSquadDriveChannel(World, true);
		RTSNetSmoke::TickSquadHideShow(Channel, FindStandingSquadInHostView(State), NowSeconds);
		const bool bIsSquadLineDue = NowSeconds - State.LastSquadLineSeconds >= SquadLineIntervalSeconds;
		const bool bIsTrackDue = NowSeconds - State.LastTrackSeconds >= TrackIntervalSeconds;
		State.LastSquadLineSeconds = bIsSquadLineDue ? NowSeconds : State.LastSquadLineSeconds;
		State.LastTrackSeconds = bIsTrackDue ? NowSeconds : State.LastTrackSeconds;
		if (bIsSquadLineDue)
		{
			RTSNetSmoke::LogHostSoldierTotals(World, Channel, NowSeconds);
			RTSNetSmoke::LogSmokeView(World, Channel, true, NowSeconds);
		}
		if (Channel == nullptr || not State.Squads.IsValid() || not (bIsSquadLineDue || bIsTrackDue))
		{
			return;
		}
		for (FDrivenSquad& Squad : *State.Squads)
		{
			LogHostLinesOfSquad(World, *Channel, Squad, bIsSquadLineDue, bIsTrackDue, NowSeconds);
		}
	}

	void TickClient(UWorld& World, FDriveState& State, const double NowSeconds)
	{
		const ARTSNetStateChannel* const Channel = RTSNetSmoke::FindSquadDriveChannel(World, false);
		if (Channel == nullptr)
		{
			return;
		}
		RTSNetSmoke::TickClientSquadCamera(World, *Channel, NowSeconds);
		if (NowSeconds - State.LastSquadLineSeconds >= SquadLineIntervalSeconds)
		{
			State.LastSquadLineSeconds = NowSeconds;
			RTSNetSmoke::LogClientSquads(World, *Channel, NowSeconds);
			RTSNetSmoke::LogSmokeView(World, Channel, false, NowSeconds);
		}
		if (NowSeconds - State.LastTrackSeconds >= TrackIntervalSeconds)
		{
			State.LastTrackSeconds = NowSeconds;
			RTSNetSmoke::LogClientSquadTracks(*Channel, NowSeconds);
		}
	}
}

void RTSNetSmoke::TickSquadDrive(UWorld* World, const bool bIsHost, const double NowSeconds)
{
	using namespace RTSNetSmokeSquadDrivePrivate;
	if (not IsValid(World))
	{
		return;
	}
	FDriveState& State = GetState(*World, NowSeconds);
	if (State.Stage == EStage::Off)
	{
		return;
	}
	if (State.Stage == EStage::Waiting && not FParse::Param(FCommandLine::Get(), DriveSwitch))
	{
		// Both sides get the switch: a client without it writes no squad lines.
		State.Stage = EStage::Off;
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
		// Not before a client joined: the far squad is placed by where that player looks from.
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
