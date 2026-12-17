// Copyright (C) Bas Blokzijl - All rights reserved.

#include "HostVisibilityGridValidateSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/Visibility/RTSHostVisibilitySubsystem.h"
#include "RTS_Survival/Game/Players/Visibility/RTSVisibilityGrid.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Player/Tests/PlayerInput/PlayerInputTestPrivate.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSHostVisTest, Log, All);

#if RTS_WITH_MAP_TESTS

namespace HostVisibilityValidatePrivate
{
	const TCHAR* const ValidateSwitch = TEXT("HostVisibilityGridValidate");
	constexpr int32 ExitFrames = 30;
	constexpr float StartDelayGameSeconds = 5.f;
	constexpr double StartTimeoutRealSeconds = 240.0;
	// A tank joins the fog only after the start delay of its fog component.
	constexpr double SourcesTimeoutRealSeconds = 90.0;
	constexpr double ChangeTimeoutRealSeconds = 30.0;
	constexpr float TankSpawnLiftCm = 100.f;
	constexpr int32 PlayerOwner = RTSPlayers::HumanPlayer;
	constexpr int32 EnemyOwner = RTSPlayers::FirstAIPlayer;

	// A change in the world is in the grid after the next rebuild; the second one is the allowance.
	constexpr int32 RebuildsToFollow = 2;
	constexpr float InsideRadiusFraction = 0.5f;
	constexpr float OutsideRadiusFraction = 1.5f;
	constexpr int32 ProbeDirections = 16;
	// A spot is free of a source when it lies this many cells past its radius: the grid is exact to under a cell.
	constexpr float SourceMarginCells = 2.f;
	// Below this the half and the one-and-a-half radius spots do not tell the cells apart.
	constexpr float MinRadiusCells = 4.f;
	// Where on the map ground spots for the tanks are looked for, as fractions of the map's half extent.
	constexpr float SpotFractions[] = {-0.75f, -0.5f, -0.25f, 0.f, 0.25f, 0.5f, 0.75f};
	constexpr int32 FarPointSteps = 20;
	constexpr float FarPointMaxFraction = 0.9f;
	constexpr float OffMapExtents = 3.f;
	constexpr float SameSpotToleranceCm = 1.f;
	// No source stands here; used where no source is to be left out.
	inline const FVector2D NoIgnoredSource(TNumericLimits<float>::Max(), TNumericLimits<float>::Max());

	FVector2D To2D(const FVector& Location)
	{
		return FVector2D(Location.X, Location.Y);
	}

	FVector To3D(const FVector2D& Location)
	{
		return FVector(Location.X, Location.Y, 0.0);
	}
}

bool UHostVisibilityGridValidateSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), HostVisibilityValidatePrivate::ValidateSwitch);
}

void UHostVisibilityGridValidateSubsystem::Tick(const float DeltaTime)
{
	if (M_Stage == EHostVisibilityValidateStage::Finished)
	{
		return;
	}
	if (M_Stage == EHostVisibilityValidateStage::ExitPending)
	{
		TickExitPending();
		return;
	}
	KeepGameRunning();
	switch (M_Stage)
	{
	case EHostVisibilityValidateStage::WaitingForStart:
		TickWaitingForStart();
		return;
	case EHostVisibilityValidateStage::WaitingForSources:
		TickWaitingForSources();
		return;
	case EHostVisibilityValidateStage::WaitingForMove:
		TickWaitingForMove();
		return;
	case EHostVisibilityValidateStage::WaitingForDestroy:
		TickWaitingForDestroy();
		return;
	default:
		return;
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Bookkeeping
// ---------------------------------------------------------------------------------------------------------------

void UHostVisibilityGridValidateSubsystem::Check(const bool bCondition, const FString& Description,
                                                 const FString& Details)
{
	if (bCondition)
	{
		++M_PassedChecks;
		UE_LOG(LogRTSHostVisTest, Display, TEXT("RTS_HOST_VIS_TEST CHECK PASS %s %s"), *Description, *Details);
		return;
	}
	++M_FailedChecks;
	UE_LOG(LogRTSHostVisTest, Error, TEXT("RTS_HOST_VIS_TEST CHECK FAIL %s %s"), *Description, *Details);
}

void UHostVisibilityGridValidateSubsystem::FailSetup(const FString& Reason, const FString& Details)
{
	++M_FailedChecks;
	UE_LOG(LogRTSHostVisTest, Error, TEXT("RTS_HOST_VIS_TEST SETUP FAIL %s %s"), *Reason, *Details);
}

void UHostVisibilityGridValidateSubsystem::LogNote(const FString& Text) const
{
	UE_LOG(LogRTSHostVisTest, Display, TEXT("RTS_HOST_VIS_TEST NOTE %s"), *Text);
}

void UHostVisibilityGridValidateSubsystem::EnterStage(const EHostVisibilityValidateStage NewStage)
{
	M_Stage = NewStage;
	M_StageStartRealSeconds = FPlatformTime::Seconds();
}

void UHostVisibilityGridValidateSubsystem::Finish()
{
	UE_LOG(LogRTSHostVisTest, Display, TEXT("RTS_HOST_VIS_TEST RESULT %s passed=%d failed=%d"),
	       M_FailedChecks == 0 && M_PassedChecks > 0 ? TEXT("PASS") : TEXT("FAIL"), M_PassedChecks, M_FailedChecks);
	M_ExitFramesLeft = HostVisibilityValidatePrivate::ExitFrames;
	M_Stage = EHostVisibilityValidateStage::ExitPending;
}

void UHostVisibilityGridValidateSubsystem::TickExitPending()
{
	if (--M_ExitFramesLeft > 0)
	{
		return;
	}
	M_Stage = EHostVisibilityValidateStage::Finished;
	FPlatformMisc::RequestExit(false, HostVisibilityValidatePrivate::ValidateSwitch);
}

double UHostVisibilityGridValidateSubsystem::GetStageRealSeconds() const
{
	return FPlatformTime::Seconds() - M_StageStartRealSeconds;
}

bool UHostVisibilityGridValidateSubsystem::KeepGameRunning() const
{
	ACPPController* Controller = FRTS_Statics::GetRTSController(this);
	if (not IsValid(Controller))
	{
		return false;
	}
	// The map boots paused behind the start-game widget; start it as the player's "Press To Start" does.
	UPlayerStartGameControl* StartGameControl = Controller->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	if (Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------
// World readers
// ---------------------------------------------------------------------------------------------------------------

AFowManager* UHostVisibilityGridValidateSubsystem::GetFowManager() const
{
	return FRTS_Statics::GetFowManager(this);
}

const URTSHostVisibilitySubsystem* UHostVisibilityGridValidateSubsystem::GetGrid() const
{
	return URTSHostVisibilitySubsystem::GetIfActive(this);
}

UFowComp* UHostVisibilityGridValidateSubsystem::GetParticipatingFowComp(const AActor* Tank) const
{
	const AFowManager* FowManager = GetFowManager();
	UFowComp* FowComponent = IsValid(Tank) ? Tank->FindComponentByClass<UFowComp>() : nullptr;
	if (not IsValid(FowManager) || not IsValid(FowComponent) || not FowManager->GetIsFowParticipant(FowComponent))
	{
		return nullptr;
	}
	return FowComponent;
}

void UHostVisibilityGridValidateSubsystem::ReadVisionSources(TArray<FRTSVisionSource>& OutSources) const
{
	OutSources.Reset();
	if (const AFowManager* FowManager = GetFowManager())
	{
		FowManager->AppendVisionSources(OutSources);
	}
}

bool UHostVisibilityGridValidateSubsystem::GetIsNearOtherSource(const TArray<FRTSVisionSource>& Sources,
                                                                const FVector2D& Location, const uint8 PlayerBits,
                                                                const FVector2D& IgnoredSourceLocation) const
{
	using namespace HostVisibilityValidatePrivate;
	const URTSHostVisibilitySubsystem* Grid = GetGrid();
	const float Margin = Grid != nullptr ? Grid->GetCellSize() * SourceMarginCells : 0.f;
	for (const FRTSVisionSource& EachSource : Sources)
	{
		if ((FRTSPlayers::GetPlayerBit(EachSource.Owner) & PlayerBits) == 0)
		{
			continue;
		}
		if (FVector2D::Distance(EachSource.Location, IgnoredSourceLocation) <= SameSpotToleranceCm)
		{
			continue;
		}
		if (FVector2D::Distance(EachSource.Location, Location) <= EachSource.Radius + Margin)
		{
			return true;
		}
	}
	return false;
}

bool UHostVisibilityGridValidateSubsystem::GetIsOnMap(const FVector2D& Location) const
{
	const AFowManager* FowManager = GetFowManager();
	const URTSHostVisibilitySubsystem* Grid = GetGrid();
	if (not IsValid(FowManager) || Grid == nullptr)
	{
		return false;
	}
	// Kept off the outermost cells, where a circle is cut by the map's edge.
	const float UsableExtent = FowManager->GetMapExtent()
		- Grid->GetCellSize() * HostVisibilityValidatePrivate::SourceMarginCells;
	const FVector2D FromCenter = Location - HostVisibilityValidatePrivate::To2D(FowManager->GetActorLocation());
	return FMath::Abs(FromCenter.X) < UsableExtent && FMath::Abs(FromCenter.Y) < UsableExtent;
}

void UHostVisibilityGridValidateSubsystem::CollectGroundSpots(const AFowManager& FowManager,
                                                              TArray<FVector>& OutSpots) const
{
	using namespace HostVisibilityValidatePrivate;
	const FVector MapCenter = FowManager.GetActorLocation();
	const float MapExtent = FowManager.GetMapExtent();
	for (const float FractionX : SpotFractions)
	{
		for (const float FractionY : SpotFractions)
		{
			const FVector Spot = MapCenter + FVector(FractionX * MapExtent, FractionY * MapExtent, 0.f);
			FVector Ground;
			if (GlobalAbilityHelpers::TryFindGroundLocation(this, Spot, Ground))
			{
				OutSpots.Add(Ground);
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Stages
// ---------------------------------------------------------------------------------------------------------------

void UHostVisibilityGridValidateSubsystem::TickWaitingForStart()
{
	using namespace HostVisibilityValidatePrivate;
	if (M_StageStartRealSeconds <= 0.0)
	{
		M_StageStartRealSeconds = FPlatformTime::Seconds();
	}
	if (GetStageRealSeconds() > StartTimeoutRealSeconds)
	{
		Check(false, TEXT("game_started"), TEXT("no running game with a player controller in time"));
		Finish();
		return;
	}
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not IsValid(FRTS_Statics::GetRTSController(this))
		|| World->GetTimeSeconds() < StartDelayGameSeconds)
	{
		return;
	}
	const URTSHostVisibilitySubsystem* Grid = GetGrid();
	Check(Grid != nullptr, TEXT("grid_active"), TEXT("the validate switch turns the host visibility grid on"));
	if (Grid == nullptr)
	{
		Finish();
		return;
	}
	const AFowManager* FowManager = GetFowManager();
	if (not IsValid(FowManager))
	{
		FailSetup(TEXT("no_fog_manager"), TEXT("this map has no fog manager, so the grid has no sources and no size"));
		Finish();
		return;
	}
	LogNote(FString::Printf(TEXT("fog manager found map_extent=%.0f center=%s"), FowManager->GetMapExtent(),
	                        *FowManager->GetActorLocation().ToCompactString()));
	if (not SpawnTanks(*FowManager))
	{
		Finish();
		return;
	}
	EnterStage(EHostVisibilityValidateStage::WaitingForSources);
}

bool UHostVisibilityGridValidateSubsystem::SpawnTanks(const AFowManager& FowManager)
{
	using namespace HostVisibilityValidatePrivate;
	TArray<FVector> GroundSpots;
	CollectGroundSpots(FowManager, GroundSpots);
	TArray<FRTSVisionSource> Sources;
	ReadVisionSources(Sources);
	// Spots no source of the map sees, as far as the map's own units joined the fog yet.
	TArray<FVector> FreeSpots;
	for (const FVector& EachSpot : GroundSpots)
	{
		if (not GetIsNearOtherSource(Sources, To2D(EachSpot), RTSPlayers::AllPlayersMask, NoIgnoredSource))
		{
			FreeSpots.Add(EachSpot);
		}
	}
	constexpr int32 SpotsNeeded = 2;
	if (FreeSpots.Num() < SpotsNeeded)
	{
		FailSetup(TEXT("no_free_ground_spots"), FString::Printf(
			          TEXT("ground_spots=%d free_of_sources=%d sources=%d"), GroundSpots.Num(), FreeSpots.Num(),
			          Sources.Num()));
		return false;
	}
	const FVector PlayerSpot = FreeSpots[0];
	FVector EnemySpot = FreeSpots[1];
	for (const FVector& EachSpot : FreeSpots)
	{
		if (FVector::DistSquared2D(EachSpot, PlayerSpot) > FVector::DistSquared2D(EnemySpot, PlayerSpot))
		{
			EnemySpot = EachSpot;
		}
	}
	M_PlayerTank = SpawnTank(PlayerInputTestPrivate::PlayerTankPath, PlayerSpot, static_cast<uint8>(PlayerOwner));
	M_EnemyTank = SpawnTank(PlayerInputTestPrivate::EnemyTankPath, EnemySpot, static_cast<uint8>(EnemyOwner));
	if (not M_PlayerTank.IsValid() || not M_EnemyTank.IsValid())
	{
		FailSetup(TEXT("tank_spawn_failed"), FString::Printf(
			          TEXT("player_tank=%d enemy_tank=%d"), M_PlayerTank.IsValid() ? 1 : 0,
			          M_EnemyTank.IsValid() ? 1 : 0));
		return false;
	}
	// The map's own units must not end the test early.
	PlayerInputTestPrivate::MakeInvulnerable(M_PlayerTank.Get());
	PlayerInputTestPrivate::MakeInvulnerable(M_EnemyTank.Get());
	LogNote(FString::Printf(TEXT("spawned player tank at %s and enemy tank at %s, %.0f cm apart"),
	                        *PlayerSpot.ToCompactString(), *EnemySpot.ToCompactString(),
	                        FVector::Dist2D(PlayerSpot, EnemySpot)));
	return true;
}

AActor* UHostVisibilityGridValidateSubsystem::SpawnTank(const TCHAR* ClassPath, const FVector& GroundSpot,
                                                        const uint8 OwningPlayer) const
{
	UWorld* World = GetWorld();
	UClass* TankClass = LoadClass<AActor>(nullptr, ClassPath);
	if (not IsValid(World) || not IsValid(TankClass))
	{
		return nullptr;
	}
	const FTransform SpawnTransform(
		FRotator::ZeroRotator, GroundSpot + FVector::UpVector * HostVisibilityValidatePrivate::TankSpawnLiftCm);
	return FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*World, TankClass, SpawnTransform, OwningPlayer);
}

void UHostVisibilityGridValidateSubsystem::TickWaitingForSources()
{
	using namespace HostVisibilityValidatePrivate;
	const URTSHostVisibilitySubsystem* Grid = GetGrid();
	const bool bPlayerJoined = GetParticipatingFowComp(M_PlayerTank.Get()) != nullptr;
	const bool bEnemyJoined = GetParticipatingFowComp(M_EnemyTank.Get()) != nullptr;
	if (GetStageRealSeconds() > SourcesTimeoutRealSeconds || Grid == nullptr)
	{
		// Without a renderer the fog manager can lose its Niagara components and with them its participants.
		FailSetup(TEXT("tank_fog_sources_not_registered"), FString::Printf(
			          TEXT("player_tank_valid=%d enemy_tank_valid=%d player_joined=%d enemy_joined=%d "
				          "grid_rebuilds=%d grid_sources=%d"),
			          M_PlayerTank.IsValid() ? 1 : 0, M_EnemyTank.IsValid() ? 1 : 0, bPlayerJoined ? 1 : 0,
			          bEnemyJoined ? 1 : 0, Grid != nullptr ? Grid->GetRebuildCount() : 0,
			          Grid != nullptr ? Grid->GetSourceCount() : 0));
		Finish();
		return;
	}
	if (not bPlayerJoined || not bEnemyJoined)
	{
		M_RebuildCountAtChange = INDEX_NONE;
		return;
	}
	if (M_RebuildCountAtChange == INDEX_NONE)
	{
		M_RebuildCountAtChange = Grid->GetRebuildCount();
		return;
	}
	if (Grid->GetRebuildCount() < M_RebuildCountAtChange + RebuildsToFollow)
	{
		return;
	}
	RunStillChecksAndMovePlayerTank();
}

void UHostVisibilityGridValidateSubsystem::RunStillChecksAndMovePlayerTank()
{
	using namespace HostVisibilityValidatePrivate;
	if (const URTSHostVisibilitySubsystem* Grid = GetGrid())
	{
		LogNote(FString::Printf(TEXT("grid cell_size=%.1f sources=%d rebuilds=%d last_rebuild_us=%.1f"),
		                        Grid->GetCellSize(), Grid->GetSourceCount(), Grid->GetRebuildCount(),
		                        Grid->GetLastRebuildMicroseconds()));
	}
	CheckTankCircle(M_PlayerTank.Get(), PlayerOwner, TEXT("player"));
	CheckTankCircle(M_EnemyTank.Get(), EnemyOwner, TEXT("enemy"));
	CheckFarPoint();
	if (not MovePlayerTank())
	{
		Finish();
		return;
	}
	EnterStage(EHostVisibilityValidateStage::WaitingForMove);
}

void UHostVisibilityGridValidateSubsystem::TickWaitingForMove()
{
	using namespace HostVisibilityValidatePrivate;
	const URTSHostVisibilitySubsystem* Grid = GetGrid();
	AActor* PlayerTank = M_PlayerTank.Get();
	if (Grid == nullptr || not IsValid(PlayerTank) || GetStageRealSeconds() > ChangeTimeoutRealSeconds)
	{
		FailSetup(TEXT("move_not_followed_up"), TEXT("the grid stopped rebuilding or the player tank was lost"));
		Finish();
		return;
	}
	if (Grid->GetRebuildCount() < M_RebuildCountAtChange + RebuildsToFollow)
	{
		return;
	}
	const uint8 PlayerBit = FRTSPlayers::GetPlayerBit(PlayerOwner);
	const FVector2D NewLocation = To2D(PlayerTank->GetActorLocation());
	const float MovedDistance = FVector2D::Distance(NewLocation, M_PlayerTankOldLocation);
	const float MinMove = M_PlayerVisionRadius + Grid->GetCellSize() * SourceMarginCells;
	if (MovedDistance <= MinMove)
	{
		FailSetup(TEXT("player_tank_did_not_move"), FString::Printf(
			          TEXT("moved=%.0f needed_more_than=%.0f"), MovedDistance, MinMove));
	}
	else
	{
		const uint8 NewMask = Grid->GetMaskAtLocation(To3D(NewLocation));
		Check((NewMask & PlayerBit) != 0, TEXT("player_moved_new_spot_seen"), FString::Printf(
			      TEXT("mask=%d moved=%.0f rebuilds_waited=%d"), NewMask, MovedDistance, RebuildsToFollow));
		TArray<FRTSVisionSource> Sources;
		ReadVisionSources(Sources);
		if (GetIsNearOtherSource(Sources, M_PlayerTankOldLocation, PlayerBit, NoIgnoredSource))
		{
			FailSetup(TEXT("player_moved_old_spot_covered_by_other_source"));
		}
		else
		{
			const uint8 OldMask = Grid->GetMaskAtLocation(To3D(M_PlayerTankOldLocation));
			Check((OldMask & PlayerBit) == 0, TEXT("player_moved_old_spot_unseen"),
			      FString::Printf(TEXT("mask=%d"), OldMask));
		}
	}

	M_PlayerTankLastLocation = NewLocation;
	PlayerTank->Destroy();
	M_RebuildCountAtChange = Grid->GetRebuildCount();
	EnterStage(EHostVisibilityValidateStage::WaitingForDestroy);
}

void UHostVisibilityGridValidateSubsystem::TickWaitingForDestroy()
{
	using namespace HostVisibilityValidatePrivate;
	const URTSHostVisibilitySubsystem* Grid = GetGrid();
	if (Grid == nullptr || GetStageRealSeconds() > ChangeTimeoutRealSeconds)
	{
		FailSetup(TEXT("destroy_not_followed_up"), TEXT("the grid stopped rebuilding"));
		Finish();
		return;
	}
	if (Grid->GetRebuildCount() < M_RebuildCountAtChange + RebuildsToFollow)
	{
		return;
	}
	const uint8 PlayerBit = FRTSPlayers::GetPlayerBit(PlayerOwner);
	TArray<FRTSVisionSource> Sources;
	ReadVisionSources(Sources);
	if (GetIsNearOtherSource(Sources, M_PlayerTankLastLocation, PlayerBit, NoIgnoredSource))
	{
		FailSetup(TEXT("player_destroyed_spot_covered_by_other_source"));
	}
	else
	{
		const uint8 Mask = Grid->GetMaskAtLocation(To3D(M_PlayerTankLastLocation));
		Check((Mask & PlayerBit) == 0, TEXT("player_destroyed_spot_unseen"), FString::Printf(
			      TEXT("mask=%d rebuilds_waited=%d"), Mask, RebuildsToFollow));
	}
	Finish();
}

// ---------------------------------------------------------------------------------------------------------------
// Checks
// ---------------------------------------------------------------------------------------------------------------

void UHostVisibilityGridValidateSubsystem::CheckTankCircle(const AActor* Tank, const int32 ExpectedOwner,
                                                           const TCHAR* Name)
{
	using namespace HostVisibilityValidatePrivate;
	const URTSHostVisibilitySubsystem* Grid = GetGrid();
	const UFowComp* FowComponent = GetParticipatingFowComp(Tank);
	if (Grid == nullptr || FowComponent == nullptr)
	{
		FailSetup(FString::Printf(TEXT("%s_tank_lost"), Name), TEXT("the tank or its fog component is gone"));
		return;
	}
	const int32 VisionOwner = FowComponent->GetVisionOwner();
	Check(VisionOwner == ExpectedOwner, FString::Printf(TEXT("%s_vision_owner"), Name),
	      FString::Printf(TEXT("owner=%d expected=%d"), VisionOwner, ExpectedOwner));

	const uint8 OwnerBit = FRTSPlayers::GetPlayerBit(VisionOwner);
	const float Radius = FowComponent->GetVisionRadius();
	const float CellSize = Grid->GetCellSize();
	if (Radius < CellSize * MinRadiusCells)
	{
		FailSetup(FString::Printf(TEXT("%s_radius_too_small_for_grid"), Name),
		          FString::Printf(TEXT("radius=%.0f cell_size=%.1f"), Radius, CellSize));
		return;
	}
	const FVector2D TankLocation = To2D(Tank->GetActorLocation());
	const uint8 OwnMask = Grid->GetMaskAtLocation(To3D(TankLocation));
	Check((OwnMask & OwnerBit) != 0, FString::Printf(TEXT("%s_own_spot_seen"), Name),
	      FString::Printf(TEXT("mask=%d radius=%.0f"), OwnMask, Radius));

	TArray<FRTSVisionSource> Sources;
	ReadVisionSources(Sources);
	for (int32 DirectionIndex = 0; DirectionIndex < ProbeDirections; ++DirectionIndex)
	{
		const float Angle = UE_TWO_PI * static_cast<float>(DirectionIndex) / static_cast<float>(ProbeDirections);
		const FVector2D Direction(FMath::Cos(Angle), FMath::Sin(Angle));
		const FVector2D Inside = TankLocation + Direction * (Radius * InsideRadiusFraction);
		const FVector2D Outside = TankLocation + Direction * (Radius * OutsideRadiusFraction);
		// Another source of the same player past the tank's own circle would make the outside spot seen.
		if (not GetIsOnMap(Inside) || not GetIsOnMap(Outside)
			|| GetIsNearOtherSource(Sources, Outside, OwnerBit, TankLocation))
		{
			continue;
		}
		const uint8 InsideMask = Grid->GetMaskAtLocation(To3D(Inside));
		const uint8 OutsideMask = Grid->GetMaskAtLocation(To3D(Outside));
		const FString Details = FString::Printf(
			TEXT("inside_mask=%d outside_mask=%d radius=%.0f direction=%d"), InsideMask, OutsideMask, Radius,
			DirectionIndex);
		Check((InsideMask & OwnerBit) != 0, FString::Printf(TEXT("%s_seen_at_half_radius"), Name), Details);
		Check((OutsideMask & OwnerBit) == 0, FString::Printf(TEXT("%s_unseen_at_one_and_a_half_radius"), Name),
		      Details);
		Check(Grid->GetIsLocationVisibleToPlayer(To3D(Inside), VisionOwner),
		      FString::Printf(TEXT("%s_half_radius_visible_to_owner_query"), Name), Details);
		return;
	}
	FailSetup(FString::Printf(TEXT("%s_probe_covered_by_other_source"), Name), FString::Printf(
		          TEXT("no direction out of %d with both spots on the map and the outside spot clear of other "
			          "sources; radius=%.0f sources=%d"), ProbeDirections, Radius, Sources.Num()));
}

void UHostVisibilityGridValidateSubsystem::CheckFarPoint()
{
	using namespace HostVisibilityValidatePrivate;
	const URTSHostVisibilitySubsystem* Grid = GetGrid();
	const AFowManager* FowManager = GetFowManager();
	if (Grid == nullptr || not IsValid(FowManager))
	{
		FailSetup(TEXT("far_point_no_grid"));
		return;
	}
	const FVector2D MapCenter = To2D(FowManager->GetActorLocation());
	const float MapExtent = FowManager->GetMapExtent();

	const FVector2D OffMap = MapCenter + FVector2D(MapExtent * OffMapExtents, 0.f);
	const uint8 OffMapMask = Grid->GetMaskAtLocation(To3D(OffMap));
	Check(OffMapMask == 0, TEXT("off_map_unseen"), FString::Printf(TEXT("mask=%d"), OffMapMask));

	TArray<FRTSVisionSource> Sources;
	ReadVisionSources(Sources);
	for (int32 StepX = 0; StepX <= FarPointSteps; ++StepX)
	{
		for (int32 StepY = 0; StepY <= FarPointSteps; ++StepY)
		{
			const float FractionX = FMath::Lerp(-FarPointMaxFraction, FarPointMaxFraction,
			                                    static_cast<float>(StepX) / static_cast<float>(FarPointSteps));
			const float FractionY = FMath::Lerp(-FarPointMaxFraction, FarPointMaxFraction,
			                                    static_cast<float>(StepY) / static_cast<float>(FarPointSteps));
			const FVector2D Point = MapCenter + FVector2D(FractionX * MapExtent, FractionY * MapExtent);
			if (not GetIsOnMap(Point)
				|| GetIsNearOtherSource(Sources, Point, RTSPlayers::AllPlayersMask, NoIgnoredSource))
			{
				continue;
			}
			const uint8 Mask = Grid->GetMaskAtLocation(To3D(Point));
			Check(Mask == 0, TEXT("far_point_unseen"), FString::Printf(
				      TEXT("mask=%d point=%s sources=%d"), Mask, *Point.ToString(), Sources.Num()));
			return;
		}
	}
	FailSetup(TEXT("far_point_covered_by_other_source"), FString::Printf(
		          TEXT("every sampled spot of the map lies in or near a vision circle; sources=%d"), Sources.Num()));
}

bool UHostVisibilityGridValidateSubsystem::MovePlayerTank()
{
	using namespace HostVisibilityValidatePrivate;
	const URTSHostVisibilitySubsystem* Grid = GetGrid();
	const AFowManager* FowManager = GetFowManager();
	AActor* PlayerTank = M_PlayerTank.Get();
	const UFowComp* FowComponent = GetParticipatingFowComp(PlayerTank);
	if (Grid == nullptr || not IsValid(FowManager) || FowComponent == nullptr)
	{
		FailSetup(TEXT("player_tank_lost_before_move"));
		return false;
	}
	const uint8 PlayerBit = FRTSPlayers::GetPlayerBit(PlayerOwner);
	M_PlayerVisionRadius = FowComponent->GetVisionRadius();
	M_PlayerTankOldLocation = To2D(PlayerTank->GetActorLocation());
	const float MinMove = M_PlayerVisionRadius + Grid->GetCellSize() * SourceMarginCells;

	TArray<FVector> GroundSpots;
	CollectGroundSpots(*FowManager, GroundSpots);
	TArray<FRTSVisionSource> Sources;
	ReadVisionSources(Sources);
	// The furthest ground spot that no other source of player 1 sees: there the tank's vision is the only one.
	bool bHasSpot = false;
	FVector BestSpot = FVector::ZeroVector;
	float BestDistance = MinMove;
	for (const FVector& EachSpot : GroundSpots)
	{
		const float Distance = FVector2D::Distance(To2D(EachSpot), M_PlayerTankOldLocation);
		if (Distance <= BestDistance
			|| GetIsNearOtherSource(Sources, To2D(EachSpot), PlayerBit, M_PlayerTankOldLocation))
		{
			continue;
		}
		bHasSpot = true;
		BestSpot = EachSpot;
		BestDistance = Distance;
	}
	if (not bHasSpot)
	{
		FailSetup(TEXT("no_ground_spot_to_move_to"), FString::Printf(
			          TEXT("needed a spot more than %.0f cm away that no other player 1 source sees; ground_spots=%d"),
			          MinMove, GroundSpots.Num()));
		return false;
	}
	PlayerTank->SetActorLocation(BestSpot + FVector::UpVector * TankSpawnLiftCm, false, nullptr,
	                             ETeleportType::TeleportPhysics);
	M_RebuildCountAtChange = Grid->GetRebuildCount();
	LogNote(FString::Printf(TEXT("moved the player tank %.0f cm to %s"), BestDistance, *BestSpot.ToCompactString()));
	return true;
}

#else

bool UHostVisibilityGridValidateSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UHostVisibilityGridValidateSubsystem::Tick(const float DeltaTime)
{
}

void UHostVisibilityGridValidateSubsystem::Check(const bool bCondition, const FString& Description,
                                                 const FString& Details)
{
}

void UHostVisibilityGridValidateSubsystem::FailSetup(const FString& Reason, const FString& Details)
{
}

void UHostVisibilityGridValidateSubsystem::LogNote(const FString& Text) const
{
}

void UHostVisibilityGridValidateSubsystem::EnterStage(const EHostVisibilityValidateStage NewStage)
{
}

void UHostVisibilityGridValidateSubsystem::Finish()
{
}

void UHostVisibilityGridValidateSubsystem::TickExitPending()
{
}

double UHostVisibilityGridValidateSubsystem::GetStageRealSeconds() const
{
	return 0.0;
}

bool UHostVisibilityGridValidateSubsystem::KeepGameRunning() const
{
	return false;
}

void UHostVisibilityGridValidateSubsystem::TickWaitingForStart()
{
}

bool UHostVisibilityGridValidateSubsystem::SpawnTanks(const AFowManager& FowManager)
{
	return false;
}

AActor* UHostVisibilityGridValidateSubsystem::SpawnTank(const TCHAR* ClassPath, const FVector& GroundSpot,
                                                        const uint8 OwningPlayer) const
{
	return nullptr;
}

void UHostVisibilityGridValidateSubsystem::TickWaitingForSources()
{
}

void UHostVisibilityGridValidateSubsystem::RunStillChecksAndMovePlayerTank()
{
}

void UHostVisibilityGridValidateSubsystem::TickWaitingForMove()
{
}

void UHostVisibilityGridValidateSubsystem::TickWaitingForDestroy()
{
}

void UHostVisibilityGridValidateSubsystem::CheckTankCircle(const AActor* Tank, const int32 ExpectedOwner,
                                                           const TCHAR* Name)
{
}

void UHostVisibilityGridValidateSubsystem::CheckFarPoint()
{
}

bool UHostVisibilityGridValidateSubsystem::MovePlayerTank()
{
	return false;
}

AFowManager* UHostVisibilityGridValidateSubsystem::GetFowManager() const
{
	return nullptr;
}

const URTSHostVisibilitySubsystem* UHostVisibilityGridValidateSubsystem::GetGrid() const
{
	return nullptr;
}

UFowComp* UHostVisibilityGridValidateSubsystem::GetParticipatingFowComp(const AActor* Tank) const
{
	return nullptr;
}

void UHostVisibilityGridValidateSubsystem::ReadVisionSources(TArray<FRTSVisionSource>& OutSources) const
{
}

bool UHostVisibilityGridValidateSubsystem::GetIsNearOtherSource(const TArray<FRTSVisionSource>& Sources,
                                                                const FVector2D& Location, const uint8 PlayerBits,
                                                                const FVector2D& IgnoredSourceLocation) const
{
	return false;
}

bool UHostVisibilityGridValidateSubsystem::GetIsOnMap(const FVector2D& Location) const
{
	return false;
}

void UHostVisibilityGridValidateSubsystem::CollectGroundSpots(const AFowManager& FowManager,
                                                              TArray<FVector>& OutSpots) const
{
}

#endif

TStatId UHostVisibilityGridValidateSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHostVisibilityGridValidateSubsystem, STATGROUP_Tickables);
}
