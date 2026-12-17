// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSPathAdherenceDriver.h"

#if RTS_WITH_MAP_TESTS

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NavFilters/NavigationQueryFilter.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommand.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSPathAdherenceDriver, Log, All);

namespace RTSPathAdherenceDriverPrivate
{
	const TCHAR* const AnchorXSwitch = TEXT("PathAdherenceAnchorX=");
	const TCHAR* const AnchorYSwitch = TEXT("PathAdherenceAnchorY=");
	const TCHAR* const LoopRadiusSwitch = TEXT("PathAdherenceLoopRadius=");
	const TCHAR* const DriveSoloSwitch = TEXT("PathAdherenceDriveSolo");

	// The solo run: lane lengths, distances between lanes and lane directions that are tried, the wanted one
	// first.
	constexpr float SoloLaneLengthsCm[] = {3000.f, 2400.f, 1800.f};
	constexpr float SoloLaneSpacingsCm[] = {3000.f, 2000.f, 1200.f};
	constexpr float SoloLaneYawsDegrees[] = {0.f, 90.f, 45.f, 135.f};
	// Lanes as steps of the lane spacing beside the anchor. The first is on the anchor, which is in view of the
	// start camera, so the optimizer does not slow down the unit on it.
	constexpr int32 SoloLaneSteps[] = {0, -1, 1};
	// A unit that refused this many orders in a row is reported once.
	constexpr int32 SoloRefusalsBeforeReport = 20;
	// An end of a lane that the navigation mesh moves further than this is not on open ground.
	constexpr float SoloLaneEndToleranceCm = 150.f;
	constexpr double SoloOrderIntervalSeconds = 20.0;

	// Radius of each of the two rings of the figure of eight.
	constexpr float DefaultLoopRadiusCm = 1800.f;
	constexpr float MinLoopRadiusCm = 600.f;
	constexpr int32 PointsPerRing = 6;
	constexpr float DegreesPerRingPoint = 360.f / PointsPerRing;
	// Every second point of a ring lies this much closer to the ring's centre, so the loop has sharp turns.
	constexpr float InnerPointRadiusScale = 0.55f;
	constexpr int32 MinWaypoints = 4;
	// How far from a wanted spot the navigation mesh may be.
	const FVector NavigationSearchExtent(400.f, 400.f, 2000.f);
	constexpr float CameraTraceLengthCm = 100000.f;
	constexpr float GroundTraceHalfHeightCm = 100000.f;

	constexpr double OrderPassIntervalSeconds = 0.5;
	// A unit this close to its waypoint is sent to the next one.
	constexpr float WaypointReachedDistanceCm = 450.f;
	// One order sends a unit along this many waypoints; the later ones are queued behind the first.
	constexpr int32 LegsPerOrder = 3;
	// A unit that has not reached the last waypoint of its order after this long gets its next order anyway.
	constexpr double OrderTimeoutSeconds = 90.0;
	// A hostile unit that died is spawned again this long after it was last asked for.
	constexpr double HostileRespawnSeconds = 15.0;
	constexpr double ProgressLogIntervalSeconds = 10.0;
	// Every so many legs the order is an attack-move, so the unit stops to fight on its way.
	constexpr int32 AttackMoveEveryLegs = 3;
	// Units are spawned this far beside their first waypoint, so they do not spawn inside each other.
	constexpr float SpawnSideOffsetCm = 350.f;
	// The hostile units stand this far from the crossing in the middle of the loop.
	constexpr float HostileOffsetCm = 700.f;

	/** One unit the driver asks the game's spawner for. */
	struct FSpawnWish
	{
		EAllUnitType UnitType = EAllUnitType::UNType_None;
		uint8 Subtype = 0;
		int32 OwningPlayer = RTSPlayers::HumanPlayer;
	};

	FSpawnWish MakeTankWish(const ETankSubtype Subtype, const int32 OwningPlayer)
	{
		return FSpawnWish{EAllUnitType::UNType_Tank, static_cast<uint8>(Subtype), OwningPlayer};
	}

	FSpawnWish MakeSquadWish(const ESquadSubtype Subtype, const int32 OwningPlayer)
	{
		return FSpawnWish{EAllUnitType::UNType_Squad, static_cast<uint8>(Subtype), OwningPlayer};
	}

	TArray<FSpawnWish> GetSpawnWishes()
	{
		using namespace RTSPlayers;
		TArray<FSpawnWish> Wishes;
		Wishes.Add(MakeTankWish(ETankSubtype::Tank_PzIV_H, HumanPlayer));
		Wishes.Add(MakeTankWish(ETankSubtype::Tank_PantherD, HumanPlayer));
		Wishes.Add(MakeTankWish(ETankSubtype::Tank_PzII_Luchs, HumanPlayer));
		Wishes.Add(MakeTankWish(ETankSubtype::Tank_Puma, HumanPlayer));
		Wishes.Add(MakeTankWish(ETankSubtype::Tank_PzI_Harvester, HumanPlayer));
		Wishes.Add(MakeSquadWish(ESquadSubtype::Squad_Ger_PanzerGrenadiere, HumanPlayer));
		Wishes.Add(MakeSquadWish(ESquadSubtype::Squad_Ger_JagerTruppKar98k, HumanPlayer));
		Wishes.Add(MakeSquadWish(ESquadSubtype::Squad_Ger_PaK38, HumanPlayer));
		Wishes.Add(MakeTankWish(ETankSubtype::Tank_T26, FirstAIPlayer));
		Wishes.Add(MakeSquadWish(ESquadSubtype::Squad_Rus_Mosin, FirstAIPlayer));
		return Wishes;
	}

	/**
	 * @brief The units of the solo run, one per lane, the tank on the middle lane. The wheeled one is the armoured
	 * car the figure-of-eight run already drives: it is known to take a player's move orders.
	 */
	TArray<FSpawnWish> GetSoloWishes()
	{
		using namespace RTSPlayers;
		TArray<FSpawnWish> Wishes;
		Wishes.Add(MakeTankWish(ETankSubtype::Tank_PzIV_H, HumanPlayer));
		Wishes.Add(MakeTankWish(ETankSubtype::Tank_Puma, HumanPlayer));
		Wishes.Add(MakeSquadWish(ESquadSubtype::Squad_Ger_PanzerGrenadiere, HumanPlayer));
		return Wishes;
	}

	/** @return The option the spawner knows the wish under; a harvester may be keyed as a tank or as a harvester. */
	bool FindTrainingOption(const ARTSAsyncSpawner& Spawner, const FSpawnWish& Wish, FTrainingOption& OutOption)
	{
		OutOption = FTrainingOption(Wish.UnitType, Wish.Subtype);
		if (Spawner.GetHasClassForTrainingOption(OutOption))
		{
			return true;
		}
		if (Wish.UnitType != EAllUnitType::UNType_Tank)
		{
			return false;
		}
		OutOption = FTrainingOption(EAllUnitType::UNType_Harvester, Wish.Subtype);
		return Spawner.GetHasClassForTrainingOption(OutOption);
	}

	/** @return Whether the unit exists and, when it has health, has some left: a wreck stays in the world. */
	bool GetIsAlive(const AActor* UnitActor)
	{
		if (not IsValid(UnitActor))
		{
			return false;
		}
		const UHealthComponent* Health = UnitActor->FindComponentByClass<UHealthComponent>();
		return Health == nullptr || Health->GetCurrentHealth() > 0.f;
	}

	FVector GetDrivenUnitLocation(AActor& UnitActor)
	{
		// A squad's own actor is only moved to its soldiers now and then.
		ASquadController* Squad = Cast<ASquadController>(&UnitActor);
		return Squad != nullptr ? Squad->GetSquadLocation() : UnitActor.GetActorLocation();
	}
}

namespace RTSPathAdherence
{
	void FUnitDriver::Tick(ACPPController& Controller, const double NowSeconds)
	{
		using namespace RTSPathAdherenceDriverPrivate;
		if (M_Stage == EStage::Failed)
		{
			return;
		}
		if (M_Stage == EStage::NotStarted)
		{
			Start(Controller, NowSeconds);
			return;
		}
		if (NowSeconds - M_LastOrderPassSeconds < OrderPassIntervalSeconds)
		{
			return;
		}
		M_LastOrderPassSeconds = NowSeconds;
		OrderUnits(Controller, NowSeconds);
	}

	void FUnitDriver::Start(ACPPController& Controller, const double NowSeconds)
	{
		using namespace RTSPathAdherenceDriverPrivate;
		UNavigationSystemV1* NavigationSystem =
			FNavigationSystem::GetCurrent<UNavigationSystemV1>(Controller.GetWorld());
		if (NavigationSystem == nullptr)
		{
			Fail(TEXT("no_navigation_system"));
			return;
		}
		FVector Anchor = FVector::ZeroVector;
		if (not FindAnchor(Controller, *NavigationSystem, Anchor))
		{
			Fail(TEXT("no_ground_on_the_navigation_mesh_under_the_start_camera_or_the_given_anchor"));
			return;
		}
		bM_IsSolo = FParse::Param(FCommandLine::Get(), DriveSoloSwitch);
		if (bM_IsSolo)
		{
			StartSolo(Controller, *NavigationSystem, Anchor, NowSeconds);
			return;
		}
		BuildLoop(*NavigationSystem, Anchor);
		if (M_Waypoints.Num() < MinWaypoints)
		{
			Fail(TEXT("too_few_loop_waypoints_on_the_navigation_mesh"));
			return;
		}
		M_Units = MakeShared<TArray<FDrivenUnit>>();
		const int32 NumRequested = RequestSpawns(Controller, *NavigationSystem, Anchor, NowSeconds);
		if (NumRequested == 0)
		{
			Fail(TEXT("the_spawner_accepted_no_unit"));
			return;
		}
		M_Stage = EStage::Driving;
		M_LastProgressLogSeconds = NowSeconds;
		UE_LOG(LogRTSPathAdherenceDriver, Display,
		       TEXT("RTS_PATH_ADHERENCE DRIVER started anchor=(%.0f,%.0f,%.0f) waypoints=%d spawns_requested=%d"),
		       Anchor.X, Anchor.Y, Anchor.Z, M_Waypoints.Num(), NumRequested);
	}

	bool FUnitDriver::FindAnchor(const ACPPController& Controller, UNavigationSystemV1& NavigationSystem,
	                             FVector& OutAnchor) const
	{
		using namespace RTSPathAdherenceDriverPrivate;
		const UWorld* World = Controller.GetWorld();
		if (World == nullptr)
		{
			return false;
		}
		FVector TraceStart = FVector::ZeroVector;
		FVector TraceEnd = FVector::ZeroVector;
		float AnchorX = 0.f;
		float AnchorY = 0.f;
		if (FParse::Value(FCommandLine::Get(), AnchorXSwitch, AnchorX)
			&& FParse::Value(FCommandLine::Get(), AnchorYSwitch, AnchorY))
		{
			TraceStart = FVector(AnchorX, AnchorY, GroundTraceHalfHeightCm);
			TraceEnd = FVector(AnchorX, AnchorY, -GroundTraceHalfHeightCm);
		}
		else if (IsValid(Controller.PlayerCameraManager))
		{
			// The ground the start camera looks at: units in view are not slowed down by the optimizer.
			TraceStart = Controller.PlayerCameraManager->GetCameraLocation();
			TraceEnd = TraceStart + Controller.PlayerCameraManager->GetCameraRotation().Vector() * CameraTraceLengthCm;
		}
		else
		{
			return false;
		}
		FHitResult GroundHit;
		if (not World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, ECC_Visibility))
		{
			return false;
		}
		FNavLocation NavigationLocation;
		if (not NavigationSystem.ProjectPointToNavigation(GroundHit.Location, NavigationLocation,
		                                                  NavigationSearchExtent))
		{
			return false;
		}
		OutAnchor = NavigationLocation.Location;
		return true;
	}

	void FUnitDriver::BuildLoop(UNavigationSystemV1& NavigationSystem, const FVector& Anchor)
	{
		using namespace RTSPathAdherenceDriverPrivate;
		float LoopRadius = DefaultLoopRadiusCm;
		FParse::Value(FCommandLine::Get(), LoopRadiusSwitch, LoopRadius);
		LoopRadius = FMath::Max(LoopRadius, MinLoopRadiusCm);

		M_Waypoints.Reset();
		// Two rings that touch at the anchor: the first is walked one way round, the second the other way, which
		// makes a figure of eight that crosses itself at the anchor.
		for (int32 PointIndex = 0; PointIndex < 2 * PointsPerRing; ++PointIndex)
		{
			const bool bIsSecondRing = PointIndex >= PointsPerRing;
			const int32 RingPoint = PointIndex % PointsPerRing;
			const float RingCentreX = bIsSecondRing ? LoopRadius : -LoopRadius;
			const float AngleDegrees = bIsSecondRing
				                           ? 180.f - RingPoint * DegreesPerRingPoint
				                           : RingPoint * DegreesPerRingPoint;
			const float Radius = (RingPoint % 2 == 1) ? LoopRadius * InnerPointRadiusScale : LoopRadius;
			const float AngleRadians = FMath::DegreesToRadians(AngleDegrees);
			const FVector Wanted = Anchor + FVector(RingCentreX + Radius * FMath::Cos(AngleRadians),
			                                        Radius * FMath::Sin(AngleRadians), 0.f);
			FNavLocation NavigationLocation;
			if (NavigationSystem.ProjectPointToNavigation(Wanted, NavigationLocation, NavigationSearchExtent))
			{
				M_Waypoints.Add(NavigationLocation.Location);
			}
		}
	}

	int32 FUnitDriver::RequestSpawns(ACPPController& Controller, UNavigationSystemV1& NavigationSystem,
	                                 const FVector& Anchor, const double NowSeconds)
	{
		using namespace RTSPathAdherenceDriverPrivate;
		const ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(&Controller);
		if (not IsValid(Spawner) || not M_Units.IsValid())
		{
			return 0;
		}
		const TArray<FSpawnWish> Wishes = GetSpawnWishes();
		int32 NumRequested = 0;
		int32 NumHostiles = 0;
		for (int32 WishIndex = 0; WishIndex < Wishes.Num(); ++WishIndex)
		{
			const FSpawnWish& Wish = Wishes[WishIndex];
			FTrainingOption Option;
			if (not FindTrainingOption(*Spawner, Wish, Option))
			{
				UE_LOG(LogRTSPathAdherenceDriver, Display,
				       TEXT("RTS_PATH_ADHERENCE DRIVER skipped unit_type=%d subtype=%d reason=the_spawner_has_no_class"),
				       static_cast<int32>(Wish.UnitType), static_cast<int32>(Wish.Subtype));
				continue;
			}
			FDrivenUnit Unit;
			Unit.UnitTypeValue = static_cast<uint8>(Option.UnitType);
			Unit.Subtype = Option.SubtypeValue;
			Unit.OwningPlayer = Wish.OwningPlayer;
			// Spread over the loop; every second unit walks it the other way round.
			Unit.WaypointIndex = (WishIndex * 2) % M_Waypoints.Num();
			Unit.WaypointStep = (WishIndex % 2 == 0) ? 1 : -1;
			FVector Wanted = M_Waypoints[Unit.WaypointIndex] + FVector(0.f, SpawnSideOffsetCm, 0.f);
			if (Wish.OwningPlayer != RTSPlayers::HumanPlayer)
			{
				Wanted = Anchor + FVector(0.f, (NumHostiles % 2 == 0) ? HostileOffsetCm : -HostileOffsetCm, 0.f);
				++NumHostiles;
			}
			FNavLocation NavigationLocation;
			Unit.SpawnLocation = NavigationSystem.ProjectPointToNavigation(Wanted, NavigationLocation,
			                                                              NavigationSearchExtent)
				                     ? NavigationLocation.Location
				                     : M_Waypoints[Unit.WaypointIndex];
			const int32 Slot = M_Units->Add(Unit);
			NumRequested += RequestSpawn(Controller, Slot, NowSeconds) ? 1 : 0;
		}
		return NumRequested;
	}

	bool FUnitDriver::RequestSpawn(ACPPController& Controller, const int32 Slot, const double NowSeconds)
	{
		ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(&Controller);
		if (not IsValid(Spawner) || not M_Units.IsValid() || not M_Units->IsValidIndex(Slot))
		{
			return false;
		}
		FDrivenUnit& Unit = (*M_Units)[Slot];
		const FTrainingOption Option(static_cast<EAllUnitType>(Unit.UnitTypeValue), Unit.Subtype);
		const TSharedPtr<TArray<FDrivenUnit>> Units = M_Units;
		const auto OnUnitSpawned = [Units](const FTrainingOption&, AActor* SpawnedActor, const int32 SpawnedSlot)
		{
			if (not Units.IsValid() || not Units->IsValidIndex(SpawnedSlot))
			{
				return;
			}
			FDrivenUnit& SpawnedUnit = (*Units)[SpawnedSlot];
			SpawnedUnit.bIsSpawnPending = false;
			SpawnedUnit.bHasOrder = false;
			if (IsValid(SpawnedActor))
			{
				SpawnedUnit.Actor = SpawnedActor;
			}
		};
		Unit.LastSpawnRequestSeconds = NowSeconds;
		// Set first: the spawner may call back before it returns.
		Unit.bIsSpawnPending = true;
		const bool bRequested = Spawner->AsyncSpawnOptionAtLocation(
			Option, Unit.SpawnLocation, &Controller, Slot, OnUnitSpawned, Unit.SpawnRotation, Unit.OwningPlayer);
		if (not bRequested)
		{
			Unit.bIsSpawnPending = false;
		}
		return bRequested;
	}

	void FUnitDriver::OrderUnits(ACPPController& Controller, const double NowSeconds)
	{
		using namespace RTSPathAdherenceDriverPrivate;
		if (bM_IsSolo)
		{
			OrderSoloUnits(Controller, NowSeconds);
			return;
		}
		if (not M_Units.IsValid() || M_Waypoints.Num() == 0)
		{
			return;
		}
		for (int32 Slot = 0; Slot < M_Units->Num(); ++Slot)
		{
			// The hostile units are only there to be fought.
			if ((*M_Units)[Slot].OwningPlayer != RTSPlayers::HumanPlayer)
			{
				RespawnHostileWhenDead(Controller, Slot, NowSeconds);
				continue;
			}
			FDrivenUnit& Unit = (*M_Units)[Slot];
			AActor* UnitActor = Unit.Actor.Get();
			if (not GetIsAlive(UnitActor))
			{
				continue;
			}
			const FVector& Waypoint = M_Waypoints[Unit.WaypointIndex];
			const bool bHasReached =
				FVector::Dist2D(GetDrivenUnitLocation(*UnitActor), Waypoint) < WaypointReachedDistanceCm;
			const bool bHasTimedOut = NowSeconds - Unit.LastOrderSeconds > OrderTimeoutSeconds;
			if (Unit.bHasOrder && not bHasReached && not bHasTimedOut)
			{
				continue;
			}
			// A refused order (a squad whose soldiers are still loading) is given again on the next pass.
			Unit.bHasOrder = OrderUnitAlongLoop(Controller, *UnitActor, Unit);
			Unit.LastOrderSeconds = Unit.bHasOrder ? NowSeconds : Unit.LastOrderSeconds;
		}
		if (NowSeconds - M_LastProgressLogSeconds >= ProgressLogIntervalSeconds)
		{
			LogProgress(NowSeconds);
		}
	}

	void FUnitDriver::RespawnHostileWhenDead(ACPPController& Controller, const int32 Slot, const double NowSeconds)
	{
		using namespace RTSPathAdherenceDriverPrivate;
		const FDrivenUnit& Unit = (*M_Units)[Slot];
		const bool bMayRequest = NowSeconds - Unit.LastSpawnRequestSeconds > HostileRespawnSeconds;
		if (Unit.bIsSpawnPending || not bMayRequest || GetIsAlive(Unit.Actor.Get()))
		{
			return;
		}
		M_NumHostileRespawns += RequestSpawn(Controller, Slot, NowSeconds) ? 1 : 0;
	}

	bool FUnitDriver::OrderUnitAlongLoop(ACPPController& Controller, AActor& UnitActor, FDrivenUnit& Unit)
	{
		using namespace RTSPathAdherenceDriverPrivate;
		const int32 NumWaypoints = M_Waypoints.Num();
		int32 WaypointIndex = Unit.WaypointIndex;
		FVector LegStart = GetDrivenUnitLocation(UnitActor);
		for (int32 Leg = 0; Leg < LegsPerOrder; ++Leg)
		{
			WaypointIndex = (WaypointIndex + Unit.WaypointStep + NumWaypoints) % NumWaypoints;
			const FVector& Waypoint = M_Waypoints[WaypointIndex];
			FRTSPlayerCommand Command;
			Command.Type = ERTSPlayerCommandType::MoveUnits;
			Command.Location = Waypoint;
			Command.SetFlag(RTSPlayerCommandFlags::ResetQueue, Leg == 0);
			Command.SetFlag(RTSPlayerCommandFlags::AttackMove,
			                Unit.LegsOrdered % AttackMoveEveryLegs == AttackMoveEveryLegs - 1);
			FRTSPlayerCommandUnit& CommandUnit = Command.Units.AddDefaulted_GetRef();
			CommandUnit.Unit.Actor = &UnitActor;
			CommandUnit.Location = Waypoint;
			CommandUnit.Rotation = (Waypoint - LegStart).GetSafeNormal2D().Rotation();
			FRTSPlayerCommandResult Result;
			FRTSPlayerCommandRouter::Submit(Controller, Command, Result);
			if (Result.NumAccepted == 0)
			{
				// Without its first order the unit keeps the waypoint it had; a refused later one only shortens the run.
				return Leg > 0;
			}
			Unit.WaypointIndex = WaypointIndex;
			++Unit.LegsOrdered;
			++M_NumOrdersIssued;
			LegStart = Waypoint;
		}
		return true;
	}

	void FUnitDriver::StartSolo(ACPPController& Controller, UNavigationSystemV1& NavigationSystem,
	                            const FVector& Anchor, const double NowSeconds)
	{
		using namespace RTSPathAdherenceDriverPrivate;
		const ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(&Controller);
		if (not IsValid(Spawner))
		{
			Fail(TEXT("no_spawner"));
			return;
		}
		TArray<FSoloLane> Lanes;
		if (not FindSoloLanes(Controller, NavigationSystem, Anchor, Lanes))
		{
			Fail(TEXT("no_three_straight_lanes_on_the_navigation_mesh_around_the_anchor"));
			return;
		}
		M_Units = MakeShared<TArray<FDrivenUnit>>();
		const TArray<FSpawnWish> Wishes = GetSoloWishes();
		int32 NumRequested = 0;
		for (int32 LaneIndex = 0; LaneIndex < Lanes.Num() && LaneIndex < Wishes.Num(); ++LaneIndex)
		{
			const FSoloLane& Lane = Lanes[LaneIndex];
			FTrainingOption Option;
			const bool bHasClass = FindTrainingOption(*Spawner, Wishes[LaneIndex], Option);
			UE_LOG(LogRTSPathAdherenceDriver, Display,
			       TEXT("RTS_PATH_ADHERENCE DRIVER solo_lane lane=%d unit_type=%d subtype=%d has_class=%d start=(%.0f,%.0f,%.0f) end=(%.0f,%.0f,%.0f) length_cm=%.0f"),
			       LaneIndex, static_cast<int32>(Wishes[LaneIndex].UnitType),
			       static_cast<int32>(Wishes[LaneIndex].Subtype), bHasClass ? 1 : 0, Lane.Start.X, Lane.Start.Y,
			       Lane.Start.Z, Lane.End.X, Lane.End.Y, Lane.End.Z, FVector::Dist2D(Lane.Start, Lane.End));
			if (not bHasClass)
			{
				continue;
			}
			FDrivenUnit Unit;
			Unit.UnitTypeValue = static_cast<uint8>(Option.UnitType);
			Unit.Subtype = Option.SubtypeValue;
			Unit.OwningPlayer = Wishes[LaneIndex].OwningPlayer;
			Unit.SpawnLocation = Lane.Start;
			// Faces along its lane, so the first leg starts without a turn.
			Unit.SpawnRotation = (Lane.End - Lane.Start).GetSafeNormal2D().Rotation();
			Unit.SoloLaneEnds[0] = Lane.Start;
			Unit.SoloLaneEnds[1] = Lane.End;
			Unit.WaypointIndex = 0;
			const int32 Slot = M_Units->Add(Unit);
			NumRequested += RequestSpawn(Controller, Slot, NowSeconds) ? 1 : 0;
		}
		if (NumRequested == 0)
		{
			Fail(TEXT("the_spawner_accepted_no_unit"));
			return;
		}
		M_Stage = EStage::Driving;
		M_LastProgressLogSeconds = NowSeconds;
		UE_LOG(LogRTSPathAdherenceDriver, Display,
		       TEXT("RTS_PATH_ADHERENCE DRIVER started solo=1 anchor=(%.0f,%.0f,%.0f) lanes=%d spawns_requested=%d seconds_between_orders=%.0f hostile_units=0 attack_moves=0"),
		       Anchor.X, Anchor.Y, Anchor.Z, Lanes.Num(), NumRequested, SoloOrderIntervalSeconds);
	}

	bool FUnitDriver::FindSoloLanes(ACPPController& Controller, UNavigationSystemV1& NavigationSystem,
	                                const FVector& Anchor, TArray<FSoloLane>& OutLanes) const
	{
		using namespace RTSPathAdherenceDriverPrivate;
		for (const float LengthCm : SoloLaneLengthsCm)
		{
			for (const float SpacingCm : SoloLaneSpacingsCm)
			{
				for (const float YawDegrees : SoloLaneYawsDegrees)
				{
					if (not TryBuildSoloLanes(Controller, NavigationSystem, Anchor, LengthCm, SpacingCm, YawDegrees,
					                          OutLanes))
					{
						continue;
					}
					UE_LOG(LogRTSPathAdherenceDriver, Display,
					       TEXT("RTS_PATH_ADHERENCE DRIVER solo_lanes_chosen length_cm=%.0f spacing_cm=%.0f yaw_deg=%.0f wanted_length_cm=%.0f wanted_spacing_cm=%.0f"),
					       LengthCm, SpacingCm, YawDegrees, SoloLaneLengthsCm[0], SoloLaneSpacingsCm[0]);
					return true;
				}
			}
		}
		return false;
	}

	bool FUnitDriver::TryBuildSoloLanes(ACPPController& Controller, UNavigationSystemV1& NavigationSystem,
	                                    const FVector& Anchor, const float LengthCm, const float SpacingCm,
	                                    const float YawDegrees, TArray<FSoloLane>& OutLanes) const
	{
		using namespace RTSPathAdherenceDriverPrivate;
		OutLanes.Reset();
		const float YawRadians = FMath::DegreesToRadians(YawDegrees);
		const FVector Along(FMath::Cos(YawRadians), FMath::Sin(YawRadians), 0.f);
		const FVector Sideways(-Along.Y, Along.X, 0.f);
		for (const int32 LaneStep : SoloLaneSteps)
		{
			const FVector Centre = Anchor + Sideways * (static_cast<float>(LaneStep) * SpacingCm);
			const FVector WantedStart = Centre - Along * (LengthCm * 0.5f);
			const FVector WantedEnd = Centre + Along * (LengthCm * 0.5f);
			FNavLocation Start;
			FNavLocation End;
			if (not NavigationSystem.ProjectPointToNavigation(WantedStart, Start, NavigationSearchExtent)
				|| not NavigationSystem.ProjectPointToNavigation(WantedEnd, End, NavigationSearchExtent))
			{
				return false;
			}
			if (FVector::Dist2D(Start.Location, WantedStart) > SoloLaneEndToleranceCm
				|| FVector::Dist2D(End.Location, WantedEnd) > SoloLaneEndToleranceCm)
			{
				return false;
			}
			// Checked on the default navigation mesh; a vehicle's own mesh can still bend its path, which the
			// trace shows as a path of more than two points.
			FVector HitLocation = FVector::ZeroVector;
			const bool bIsLineBlocked = UNavigationSystemV1::NavigationRaycast(
				&Controller, Start.Location, End.Location, HitLocation);
			if (bIsLineBlocked)
			{
				return false;
			}
			FSoloLane& Lane = OutLanes.AddDefaulted_GetRef();
			Lane.Start = Start.Location;
			Lane.End = End.Location;
		}
		return true;
	}

	void FUnitDriver::OrderSoloUnits(ACPPController& Controller, const double NowSeconds)
	{
		using namespace RTSPathAdherenceDriverPrivate;
		if (not M_Units.IsValid())
		{
			return;
		}
		for (int32 Slot = 0; Slot < M_Units->Num(); ++Slot)
		{
			FDrivenUnit& Unit = (*M_Units)[Slot];
			AActor* UnitActor = Unit.Actor.Get();
			const bool bIsWaitingForNextOrder = Unit.bHasOrder
				&& NowSeconds - Unit.LastOrderSeconds < SoloOrderIntervalSeconds;
			if (not GetIsAlive(UnitActor) || bIsWaitingForNextOrder)
			{
				continue;
			}
			// The first order goes to the far end of the lane; every later one to the end the unit left.
			const int32 TargetEnd = Unit.bHasOrder ? 1 - Unit.WaypointIndex : 1;
			const FVector& From = Unit.SoloLaneEnds[1 - TargetEnd];
			const FVector& To = Unit.SoloLaneEnds[TargetEnd];
			FRTSPlayerCommand Command;
			Command.Type = ERTSPlayerCommandType::MoveUnits;
			Command.Location = To;
			Command.SetFlag(RTSPlayerCommandFlags::ResetQueue, true);
			FRTSPlayerCommandUnit& CommandUnit = Command.Units.AddDefaulted_GetRef();
			CommandUnit.Unit.Actor = UnitActor;
			CommandUnit.Location = To;
			// The lane's direction, so the unit does not turn once more when it arrives.
			CommandUnit.Rotation = (To - From).GetSafeNormal2D().Rotation();
			FRTSPlayerCommandResult Result;
			FRTSPlayerCommandRouter::Submit(Controller, Command, Result);
			if (Result.NumAccepted == 0)
			{
				// A squad whose soldiers are still loading refuses; it is asked again on the next pass.
				++Unit.NumRefusedOrders;
				if (Unit.NumRefusedOrders == SoloRefusalsBeforeReport)
				{
					UE_LOG(LogRTSPathAdherenceDriver, Warning,
					       TEXT("RTS_PATH_ADHERENCE DRIVER solo_order_refused unit=%s lane=%d t=%.2f refused=%d (the unit takes no move order; it is still asked every pass)"),
					       *UnitActor->GetName(), Slot, NowSeconds, Unit.NumRefusedOrders);
				}
				continue;
			}
			const FVector UnitLocation = GetDrivenUnitLocation(*UnitActor);
			UE_LOG(LogRTSPathAdherenceDriver, Display,
			       TEXT("RTS_PATH_ADHERENCE DRIVER solo_order unit=%s lane=%d t=%.2f leg=%d unit_at=(%.0f,%.0f) from=(%.0f,%.0f) to=(%.0f,%.0f) refused_before=%d"),
			       *UnitActor->GetName(), Slot, NowSeconds, Unit.LegsOrdered, UnitLocation.X, UnitLocation.Y, From.X,
			       From.Y, To.X, To.Y, Unit.NumRefusedOrders);
			Unit.bHasOrder = true;
			Unit.WaypointIndex = TargetEnd;
			Unit.LastOrderSeconds = NowSeconds;
			Unit.NumRefusedOrders = 0;
			++Unit.LegsOrdered;
			++M_NumOrdersIssued;
		}
		if (NowSeconds - M_LastProgressLogSeconds >= ProgressLogIntervalSeconds)
		{
			LogProgress(NowSeconds);
		}
	}

	void FUnitDriver::LogProgress(const double NowSeconds)
	{
		M_LastProgressLogSeconds = NowSeconds;
		int32 NumAlive = 0;
		for (const FDrivenUnit& Unit : *M_Units)
		{
			NumAlive += RTSPathAdherenceDriverPrivate::GetIsAlive(Unit.Actor.Get()) ? 1 : 0;
		}
		// Every order gives a unit a new path: this many of the measured path changes are the driver's own.
		UE_LOG(LogRTSPathAdherenceDriver, Display,
		       TEXT("RTS_PATH_ADHERENCE DRIVER progress game_seconds=%.1f units_alive=%d of=%d orders_issued=%d hostile_respawns=%d"),
		       NowSeconds, NumAlive, M_Units->Num(), M_NumOrdersIssued, M_NumHostileRespawns);
	}

	void FUnitDriver::Fail(const TCHAR* Reason)
	{
		M_Stage = EStage::Failed;
		UE_LOG(LogRTSPathAdherenceDriver, Warning, TEXT("RTS_PATH_ADHERENCE DRIVER FAIL reason=%s"), Reason);
	}
}

#endif // RTS_WITH_MAP_TESTS
