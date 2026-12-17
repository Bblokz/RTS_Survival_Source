// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSFireMeasureDriver.h"

#if RTS_WITH_MAP_TESTS

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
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
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSFireMeasureDriver, Log, All);

namespace RTSFireMeasureDriverPrivate
{
	const TCHAR* const AnchorXSwitch = TEXT("FireMeasureAnchorX=");
	const TCHAR* const AnchorYSwitch = TEXT("FireMeasureAnchorY=");

	// Each side stands this far from the ground the start camera looks at, so both are in view and the optimizer
	// does not slow them down.
	constexpr float SideOffsetCm = 900.f;
	// An arched weapon cannot fire at a target that is too close: the mortar stands this much further back and stays
	// there.
	constexpr float MortarExtraBackCm = 2000.f;
	// Units of one side stand this far apart.
	constexpr float UnitSpacingCm = 350.f;
	// How far from a wanted spot the navigation mesh may be.
	const FVector NavigationSearchExtent(400.f, 400.f, 2000.f);
	constexpr float CameraTraceLengthCm = 100000.f;
	constexpr float GroundTraceHalfHeightCm = 100000.f;

	constexpr double OrderPassIntervalSeconds = 0.5;
	constexpr double AttackMoveIntervalSeconds = 20.0;
	// A team weapon has to set up before it fires: it is sent on less often.
	constexpr double TeamWeaponAttackMoveIntervalSeconds = 60.0;
	constexpr double AttackGroundIntervalSeconds = 30.0;
	// The tank that shells the ground gets no attack-move for this long.
	constexpr double AttackGroundHoldSeconds = 10.0;
	// A hostile unit that died is spawned again this long after it was last asked for.
	constexpr double HostileRespawnSeconds = 15.0;
	constexpr double ProgressLogIntervalSeconds = 10.0;
	// A unit that refused this many orders in a row is reported once.
	constexpr int32 RefusalsBeforeReport = 20;

	/** One unit the driver asks the game's spawner for. */
	struct FSpawnWish
	{
		EAllUnitType UnitType = EAllUnitType::UNType_None;
		uint8 Subtype = 0;
		int32 OwningPlayer = RTSPlayers::HumanPlayer;
		// Further from the middle of the fight than the rest of its side; a unit with it holds its position.
		float ExtraBackCm = 0.f;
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
		Wishes.Add(MakeSquadWish(ESquadSubtype::Squad_Ger_PaK40, HumanPlayer));
		Wishes.Add(MakeSquadWish(ESquadSubtype::Squad_Ger_LMGSquad, HumanPlayer));
		Wishes.Add(MakeSquadWish(ESquadSubtype::Squad_Ger_JagerTruppKar98k, HumanPlayer));
		Wishes.Add(MakeSquadWish(ESquadSubtype::Squad_Ger_PanzerGrenadiere, HumanPlayer));
		FSpawnWish Mortar = MakeSquadWish(ESquadSubtype::Squad_Ger_GrW42_80mm, HumanPlayer);
		Mortar.ExtraBackCm = MortarExtraBackCm;
		Wishes.Add(Mortar);
		Wishes.Add(MakeTankWish(ETankSubtype::Tank_T34_76, FirstAIPlayer));
		Wishes.Add(MakeTankWish(ETankSubtype::Tank_T26, FirstAIPlayer));
		Wishes.Add(MakeTankWish(ETankSubtype::Tank_BT7, FirstAIPlayer));
		Wishes.Add(MakeSquadWish(ESquadSubtype::Squad_Rus_Mosin, FirstAIPlayer));
		Wishes.Add(MakeSquadWish(ESquadSubtype::Squad_Rus_Mosin, FirstAIPlayer));
		Wishes.Add(MakeSquadWish(ESquadSubtype::Squad_Rus_LargeMixBasic, FirstAIPlayer));
		return Wishes;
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
}

namespace RTSFireMeasure
{
	void FBattleDriver::Tick(ACPPController& Controller, const double NowSeconds)
	{
		using namespace RTSFireMeasureDriverPrivate;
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

	void FBattleDriver::Start(ACPPController& Controller, const double NowSeconds)
	{
		using namespace RTSFireMeasureDriverPrivate;
		UNavigationSystemV1* NavigationSystem =
			FNavigationSystem::GetCurrent<UNavigationSystemV1>(Controller.GetWorld());
		if (NavigationSystem == nullptr)
		{
			Fail(TEXT("no_navigation_system"));
			return;
		}
		if (not FindAnchor(Controller, *NavigationSystem, M_Anchor))
		{
			Fail(TEXT("no_ground_on_the_navigation_mesh_under_the_start_camera_or_the_given_anchor"));
			return;
		}
		M_AttackGroundPoint = M_Anchor + FVector(SideOffsetCm, 0.f, 0.f);
		M_Units = MakeShared<TArray<FBattleUnit>>();
		const int32 NumRequested = RequestSpawns(Controller, *NavigationSystem, NowSeconds);
		if (NumRequested == 0)
		{
			Fail(TEXT("the_spawner_accepted_no_unit"));
			return;
		}
		M_Stage = EStage::Driving;
		M_LastProgressLogSeconds = NowSeconds;
		M_LastAttackGroundSeconds = NowSeconds;
		UE_LOG(LogRTSFireMeasureDriver, Display,
		       TEXT("RTS_FIRE_MEASURE DRIVER started anchor=(%.0f,%.0f,%.0f) spawns_requested=%d attack_ground_point=(%.0f,%.0f,%.0f) seconds_between_attack_moves=%.0f seconds_between_attack_ground_orders=%.0f"),
		       M_Anchor.X, M_Anchor.Y, M_Anchor.Z, NumRequested, M_AttackGroundPoint.X, M_AttackGroundPoint.Y,
		       M_AttackGroundPoint.Z, AttackMoveIntervalSeconds, AttackGroundIntervalSeconds);
	}

	bool FBattleDriver::FindAnchor(const ACPPController& Controller, UNavigationSystemV1& NavigationSystem,
	                               FVector& OutAnchor) const
	{
		using namespace RTSFireMeasureDriverPrivate;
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

	int32 FBattleDriver::RequestSpawns(ACPPController& Controller, UNavigationSystemV1& NavigationSystem,
	                                   const double NowSeconds)
	{
		using namespace RTSFireMeasureDriverPrivate;
		const ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(&Controller);
		if (not IsValid(Spawner) || not M_Units.IsValid())
		{
			return 0;
		}
		const TArray<FSpawnWish> Wishes = GetSpawnWishes();
		int32 NumRequested = 0;
		// Units of each side so far: index 0 player 1, index 1 the hostile player.
		int32 NumOfSide[2] = {0, 0};
		for (const FSpawnWish& Wish : Wishes)
		{
			const FTrainingOption Option(Wish.UnitType, Wish.Subtype);
			if (not Spawner->GetHasClassForTrainingOption(Option))
			{
				UE_LOG(LogRTSFireMeasureDriver, Display,
				       TEXT("RTS_FIRE_MEASURE DRIVER skipped unit_type=%d subtype=%d reason=the_spawner_has_no_class"),
				       static_cast<int32>(Wish.UnitType), static_cast<int32>(Wish.Subtype));
				continue;
			}
			const bool bIsHostile = Wish.OwningPlayer != RTSPlayers::HumanPlayer;
			int32& NumOfThisSide = NumOfSide[bIsHostile ? 1 : 0];
			// A line across the direction of the fight, filled from its middle outwards.
			const int32 StepsFromMiddle = (NumOfThisSide + 1) / 2;
			const float SideStep = (NumOfThisSide % 2 == 0 ? 1.f : -1.f) * static_cast<float>(StepsFromMiddle) * UnitSpacingCm;
			++NumOfThisSide;
			const float DistanceFromMiddle = SideOffsetCm + Wish.ExtraBackCm;
			const FVector Wanted = M_Anchor + FVector(bIsHostile ? DistanceFromMiddle : -DistanceFromMiddle, SideStep, 0.f);
			FNavLocation NavigationLocation;
			FBattleUnit Unit;
			Unit.UnitTypeValue = static_cast<uint8>(Option.UnitType);
			Unit.Subtype = Option.SubtypeValue;
			Unit.OwningPlayer = Wish.OwningPlayer;
			Unit.bHoldsPosition = Wish.ExtraBackCm > 0.f;
			Unit.SpawnLocation = NavigationSystem.ProjectPointToNavigation(Wanted, NavigationLocation,
			                                                              NavigationSearchExtent)
				                     ? NavigationLocation.Location
				                     : M_Anchor;
			// Both sides face each other.
			Unit.SpawnRotation = FRotator(0.f, bIsHostile ? 180.f : 0.f, 0.f);
			// The first attack-moves are spread over the interval, so not every unit starts at once.
			Unit.NextOrderSeconds = NowSeconds + 2.0 * static_cast<double>(NumOfThisSide);
			const int32 Slot = M_Units->Add(Unit);
			NumRequested += RequestSpawn(Controller, Slot, NowSeconds) ? 1 : 0;
		}
		return NumRequested;
	}

	bool FBattleDriver::RequestSpawn(ACPPController& Controller, const int32 Slot, const double NowSeconds)
	{
		ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(&Controller);
		if (not IsValid(Spawner) || not M_Units.IsValid() || not M_Units->IsValidIndex(Slot))
		{
			return false;
		}
		FBattleUnit& Unit = (*M_Units)[Slot];
		const FTrainingOption Option(static_cast<EAllUnitType>(Unit.UnitTypeValue), Unit.Subtype);
		const TSharedPtr<TArray<FBattleUnit>> Units = M_Units;
		const auto OnUnitSpawned = [Units](const FTrainingOption&, AActor* SpawnedActor, const int32 SpawnedSlot)
		{
			if (not Units.IsValid() || not Units->IsValidIndex(SpawnedSlot))
			{
				return;
			}
			FBattleUnit& SpawnedUnit = (*Units)[SpawnedSlot];
			SpawnedUnit.bIsSpawnPending = false;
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

	void FBattleDriver::OrderUnits(ACPPController& Controller, const double NowSeconds)
	{
		using namespace RTSFireMeasureDriverPrivate;
		if (not M_Units.IsValid())
		{
			return;
		}
		if (NowSeconds - M_LastAttackGroundSeconds >= AttackGroundIntervalSeconds)
		{
			M_LastAttackGroundSeconds = NowSeconds;
			OrderAttackGround(Controller, NowSeconds);
		}
		for (int32 Slot = 0; Slot < M_Units->Num(); ++Slot)
		{
			// The hostile units are only there to be fought.
			if ((*M_Units)[Slot].OwningPlayer != RTSPlayers::HumanPlayer)
			{
				RespawnHostileWhenDead(Controller, Slot, NowSeconds);
				continue;
			}
			FBattleUnit& Unit = (*M_Units)[Slot];
			AActor* UnitActor = Unit.Actor.Get();
			if (Unit.bHoldsPosition || not GetIsAlive(UnitActor) || NowSeconds < Unit.NextOrderSeconds)
			{
				continue;
			}
			// A refused order (a squad whose soldiers are still loading) is given again on the next pass.
			if (not OrderAttackMove(Controller, *UnitActor, Unit))
			{
				continue;
			}
			Unit.NextOrderSeconds = NowSeconds + (UnitActor->IsA<ATeamWeaponController>()
				                                      ? TeamWeaponAttackMoveIntervalSeconds
				                                      : AttackMoveIntervalSeconds);
		}
		if (NowSeconds - M_LastProgressLogSeconds >= ProgressLogIntervalSeconds)
		{
			LogProgress(NowSeconds);
		}
	}

	void FBattleDriver::RespawnHostileWhenDead(ACPPController& Controller, const int32 Slot, const double NowSeconds)
	{
		using namespace RTSFireMeasureDriverPrivate;
		const FBattleUnit& Unit = (*M_Units)[Slot];
		const bool bMayRequest = NowSeconds - Unit.LastSpawnRequestSeconds > HostileRespawnSeconds;
		if (Unit.bIsSpawnPending || not bMayRequest || GetIsAlive(Unit.Actor.Get()))
		{
			return;
		}
		M_NumHostileRespawns += RequestSpawn(Controller, Slot, NowSeconds) ? 1 : 0;
	}

	bool FBattleDriver::OrderAttackMove(ACPPController& Controller, AActor& UnitActor, FBattleUnit& Unit)
	{
		using namespace RTSFireMeasureDriverPrivate;
		// Forward: to the unit's place in the hostile line, mirrored across the anchor. Back: to where it spawned.
		const FVector Forward(2.f * M_Anchor.X - Unit.SpawnLocation.X, Unit.SpawnLocation.Y, Unit.SpawnLocation.Z);
		const FVector Destination = Unit.bIsNextOrderForward ? Forward : Unit.SpawnLocation;
		FRTSPlayerCommand Command;
		Command.Type = ERTSPlayerCommandType::MoveUnits;
		Command.Location = Destination;
		Command.SetFlag(RTSPlayerCommandFlags::ResetQueue, true);
		Command.SetFlag(RTSPlayerCommandFlags::AttackMove, true);
		FRTSPlayerCommandUnit& CommandUnit = Command.Units.AddDefaulted_GetRef();
		CommandUnit.Unit.Actor = &UnitActor;
		CommandUnit.Location = Destination;
		// Always facing the hostile side.
		CommandUnit.Rotation = Unit.SpawnRotation;
		FRTSPlayerCommandResult Result;
		FRTSPlayerCommandRouter::Submit(Controller, Command, Result);
		if (Result.NumAccepted == 0)
		{
			++Unit.NumRefusedOrders;
			if (Unit.NumRefusedOrders == RefusalsBeforeReport)
			{
				UE_LOG(LogRTSFireMeasureDriver, Warning,
				       TEXT("RTS_FIRE_MEASURE DRIVER order_refused unit=%s refused=%d (the unit takes no attack-move; it is still asked every pass)"),
				       *UnitActor.GetName(), Unit.NumRefusedOrders);
			}
			return false;
		}
		Unit.NumRefusedOrders = 0;
		Unit.bIsNextOrderForward = not Unit.bIsNextOrderForward;
		++M_NumAttackMoves;
		return true;
	}

	void FBattleDriver::OrderAttackGround(ACPPController& Controller, const double NowSeconds)
	{
		using namespace RTSFireMeasureDriverPrivate;
		for (FBattleUnit& Unit : *M_Units)
		{
			AActor* UnitActor = Unit.Actor.Get();
			if (Unit.OwningPlayer != RTSPlayers::HumanPlayer || not GetIsAlive(UnitActor)
				|| not UnitActor->IsA<ATankMaster>())
			{
				continue;
			}
			FRTSPlayerCommand Command;
			Command.Type = ERTSPlayerCommandType::UnitOrder;
			Command.UnitOrderKind = ERTSUnitOrderKind::AttackGround;
			Command.Location = M_AttackGroundPoint;
			Command.SetFlag(RTSPlayerCommandFlags::ResetQueue, true);
			FRTSPlayerCommandUnit& CommandUnit = Command.Units.AddDefaulted_GetRef();
			CommandUnit.Unit.Actor = UnitActor;
			CommandUnit.Location = M_AttackGroundPoint;
			FRTSPlayerCommandResult Result;
			FRTSPlayerCommandRouter::Submit(Controller, Command, Result);
			UE_LOG(LogRTSFireMeasureDriver, Display,
			       TEXT("RTS_FIRE_MEASURE DRIVER attack_ground unit=%s t=%.1f accepted=%d point=(%.0f,%.0f,%.0f)"),
			       *UnitActor->GetName(), NowSeconds, static_cast<int32>(Result.NumAccepted), M_AttackGroundPoint.X,
			       M_AttackGroundPoint.Y, M_AttackGroundPoint.Z);
			if (Result.NumAccepted == 0)
			{
				// The next tank is asked.
				continue;
			}
			Unit.NextOrderSeconds = FMath::Max(Unit.NextOrderSeconds, NowSeconds + AttackGroundHoldSeconds);
			++M_NumAttackGroundOrders;
			return;
		}
	}

	void FBattleDriver::LogProgress(const double NowSeconds)
	{
		M_LastProgressLogSeconds = NowSeconds;
		int32 NumAlive = 0;
		for (const FBattleUnit& Unit : *M_Units)
		{
			NumAlive += RTSFireMeasureDriverPrivate::GetIsAlive(Unit.Actor.Get()) ? 1 : 0;
		}
		UE_LOG(LogRTSFireMeasureDriver, Display,
		       TEXT("RTS_FIRE_MEASURE DRIVER progress game_seconds=%.1f units_alive=%d of=%d attack_moves=%d attack_ground_orders=%d hostile_respawns=%d"),
		       NowSeconds, NumAlive, M_Units->Num(), M_NumAttackMoves, M_NumAttackGroundOrders, M_NumHostileRespawns);
	}

	void FBattleDriver::Fail(const TCHAR* Reason)
	{
		M_Stage = EStage::Failed;
		UE_LOG(LogRTSFireMeasureDriver, Warning, TEXT("RTS_FIRE_MEASURE DRIVER FAIL reason=%s"), Reason);
	}
}

#endif // RTS_WITH_MAP_TESTS
