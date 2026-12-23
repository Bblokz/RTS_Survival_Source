// Copyright (C) Bas Blokzijl - All rights reserved.

#include "DeployTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInWall/DigInWall.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInWall/ShootOffScreenWall.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/Tests/GrenadeTestHelpers.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ModeAbilityComponent/RollingShields/RollingShield.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ModeAbilityComponent/RollingShields/RollingShieldsComponent.h"
#include "RTS_Survival/RTSComponents/AOEBehaviourComponent/RadiusAOEBehaviourComponent/ObservationMast/ObservationMastComponent.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/Cargo/Cargo.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/CargoSquad/CargoSquad.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/FoldingWings/FoldingWingRowComponent.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSDeployTest, Log, All);

namespace DeployTestPrivate
{
	const TCHAR* const UnitSwitch = TEXT("DeployTestUnit=");
	const TCHAR* const SquadSwitch = TEXT("DeployTestSquad=");
	const TCHAR* const LocationSwitch = TEXT("DeployTestAt=");
	constexpr uint8 PlayerOwner = 1;

	// Real seconds: the HUD and start widget need a moment before the game can be started.
	constexpr double HudBuildSeconds = 5.0;
	constexpr double MaxStartRealSeconds = 90.0;
	constexpr double MaxRunRealSeconds = 900.0;

	// Game seconds.
	constexpr float SettleSeconds = 3.f;
	constexpr float MaxDeploySeconds = 30.f;
	constexpr float MaxDriveSeconds = 30.f;
	constexpr float AfterDeathSeconds = 3.f;

	constexpr float DriveDistance = 2500.f;
	constexpr float DrivenAwayDistance = 300.f;
	constexpr float SquadOffset = 900.f;
	constexpr float VisionTolerance = 1.f;
}

// ---------------------------------------------------------------------------------------------------------------
// Shared frame

bool UDeployTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const OuterWorld = Cast<UWorld>(Outer);
	return not GetClass()->HasAnyClassFlags(CLASS_Abstract) && IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), GetTestSwitch());
}

void UDeployTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// Error dialogs stall unattended runs; they still reach the log.
	RTSFunctionLibrary::PushModalDialogSuppression();
	bM_IsSuppressingErrorDialogs = true;
	M_StartRealSeconds = FPlatformTime::Seconds();
	UE_LOG(LogRTSDeployTest, Display, TEXT("RTS_DEPLOY %s started"), GetTestSwitch());
}

void UDeployTestSubsystem::Deinitialize()
{
	if (bM_IsSuppressingErrorDialogs)
	{
		RTSFunctionLibrary::PopModalDialogSuppression();
		bM_IsSuppressingErrorDialogs = false;
	}
	Super::Deinitialize();
}

TStatId UDeployTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDeployTestSubsystem, STATGROUP_Tickables);
}

void UDeployTestSubsystem::Tick(const float DeltaTime)
{
	using namespace DeployTestPrivate;
	UWorld* const World = GetWorld();
	if (not bM_IsSuppressingErrorDialogs || bM_IsFinished || not IsValid(World))
	{
		return;
	}
	const double RealSeconds = FPlatformTime::Seconds() - M_StartRealSeconds;
	if (not bM_HasStarted)
	{
		TickWaitingForGameStart(RealSeconds);
		return;
	}
	FGrenadeTestHelpers::KeepGameRunning(*World, M_PlayerController.Get());
	if (RealSeconds > MaxRunRealSeconds)
	{
		Check(false, TEXT("finished_in_time"));
		Finish(TEXT("timeout"));
		return;
	}
	TickTest();
}

void UDeployTestSubsystem::TickWaitingForGameStart(const double RealSeconds)
{
	using namespace DeployTestPrivate;
	if (RealSeconds > MaxStartRealSeconds)
	{
		Check(false, TEXT("game_started"));
		Finish(TEXT("no_start"));
		return;
	}
	UWorld& World = *GetWorld();
	if (RealSeconds < HudBuildSeconds || not FGrenadeTestHelpers::TryStartGame(World, M_PlayerController))
	{
		return;
	}
	FString UnitPath;
	(void)FParse::Value(FCommandLine::Get(), UnitSwitch, UnitPath);
	if (UnitPath.IsEmpty() || not FGrenadeTestHelpers::FindTestSpot(World, LocationSwitch, M_Centre))
	{
		Check(false, TEXT("test_arguments"), TEXT("pass -DeployTestUnit=/Game/Path/BP.BP_C and -DeployTestAt=X,Y"));
		Finish(TEXT("no_arguments"));
		return;
	}
	M_Vehicle = Cast<ATrackedTankMaster>(FGrenadeTestHelpers::SpawnUnitForPlayer(
		World, *UnitPath, FTransform(M_Centre), PlayerOwner));
	Check(M_Vehicle.IsValid(), TEXT("vehicle_spawned"), UnitPath);
	if (not M_Vehicle.IsValid())
	{
		Finish(TEXT("spawn_failed"));
		return;
	}
	bM_HasStarted = true;
	M_StepStartGameSeconds = World.GetTimeSeconds();
}

void UDeployTestSubsystem::Check(const bool bCondition, const TCHAR* Description, const FString& Details)
{
	(bCondition ? M_PassedCheckCount : M_FailedCheckCount)++;
	UE_LOG(LogRTSDeployTest, Display, TEXT("RTS_DEPLOY %s check=%s %s %s"), GetTestSwitch(),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), Description, *Details);
}

void UDeployTestSubsystem::Finish(const TCHAR* Reason)
{
	if (bM_IsFinished)
	{
		return;
	}
	bM_IsFinished = true;
	UE_LOG(LogRTSDeployTest, Display, TEXT("RTS_DEPLOY %s RESULT %s passed=%d failed=%d reason=%s"), GetTestSwitch(),
	       M_FailedCheckCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_PassedCheckCount, M_FailedCheckCount, Reason);
	FPlatformMisc::RequestExit(false, TEXT("DeployTest"));
}

float UDeployTestSubsystem::GetSecondsInStep() const
{
	return GetWorld()->GetTimeSeconds() - M_StepStartGameSeconds;
}

void UDeployTestSubsystem::EnterNextStep()
{
	++M_Step;
	M_StepStartGameSeconds = GetWorld()->GetTimeSeconds();
}

bool UDeployTestSubsystem::WaitFor(const bool bIsReached, const float MaxSeconds, const TCHAR* Description)
{
	if (not bIsReached && GetSecondsInStep() < MaxSeconds)
	{
		return false;
	}
	Check(bIsReached, Description, FString::Printf(TEXT("after=%.1f s"), GetSecondsInStep()));
	if (not bIsReached)
	{
		Finish(Description);
		return false;
	}
	EnterNextStep();
	return true;
}

void UDeployTestSubsystem::OrderVehicleAway()
{
	const ECommandQueueError Error = M_Vehicle->MoveToLocation(
		M_Vehicle->GetActorLocation() + M_Vehicle->GetActorForwardVector() * DeployTestPrivate::DriveDistance, true,
		M_Vehicle->GetActorRotation());
	Check(Error == ECommandQueueError::NoError, TEXT("move_ordered"), UEnum::GetValueAsString(Error));
}

// ---------------------------------------------------------------------------------------------------------------
// Folding parts and their screen

void UFoldingPartsTestSubsystem::TickTest()
{
	constexpr int32 AfterDeathStep = 6;
	if (GetStep() >= AfterDeathStep)
	{
		TickAfterDeath();
		return;
	}
	UFoldingWingRowComponent* const Row = UFoldingWingRowComponent::FindDigInRow(GetVehicle());
	const UDigInComponent* const DigIn = IsValid(GetVehicle()) ? GetVehicle()->GetDigInComponent() : nullptr;
	if (not IsValid(Row) || not IsValid(DigIn))
	{
		Check(false, TEXT("vehicle_has_dig_in_and_row"));
		Finish(TEXT("wrong_vehicle"));
		return;
	}
	TickAliveVehicle(*Row, *DigIn);
}

void UFoldingPartsTestSubsystem::TickAliveVehicle(UFoldingWingRowComponent& Row, const UDigInComponent& DigIn)
{
	using namespace DeployTestPrivate;
	switch (GetStep())
	{
	case 0:
	case 4:
		OrderDigIn();
		break;
	case 1:
		CheckOpenScreen(Row, DigIn);
		break;
	case 2:
		CheckFoldedIn(Row, DigIn);
		break;
	case 3:
		CheckDrivenOff();
		break;
	default:
		KillWhileOpening(Row);
		break;
	}
}

void UFoldingPartsTestSubsystem::CheckDrivenOff()
{
	using namespace DeployTestPrivate;
	const bool bIsAway = FVector::Dist2D(GetVehicle()->GetActorLocation(), GetCentre()) > DrivenAwayDistance;
	if (WaitFor(bIsAway, MaxDriveSeconds, TEXT("drives_off")))
	{
		CheckNothingLeft();
	}
}

void UFoldingPartsTestSubsystem::KillWhileOpening(const UFoldingWingRowComponent& Row)
{
	if (WaitFor(Row.GetDeployAlpha() > 0.f, DeployTestPrivate::MaxDeploySeconds, TEXT("opens_again")))
	{
		GetVehicle()->TakeFatalDamage();
	}
}

void UFoldingPartsTestSubsystem::TickAfterDeath()
{
	if (GetSecondsInStep() < DeployTestPrivate::AfterDeathSeconds)
	{
		return;
	}
	CheckNothingLeft();
	Finish(TEXT("all_steps_done"));
}

void UFoldingPartsTestSubsystem::OrderDigIn()
{
	if (GetSecondsInStep() < DeployTestPrivate::SettleSeconds)
	{
		return;
	}
	const ECommandQueueError Error = GetVehicle()->DigIn(true);
	Check(Error == ECommandQueueError::NoError, TEXT("dig_in_ordered"), UEnum::GetValueAsString(Error));
	EnterNextStep();
}

void UFoldingPartsTestSubsystem::CheckOpenScreen(UFoldingWingRowComponent& Row, const UDigInComponent& DigIn)
{
	if (not WaitFor(DigIn.GetIsDugIn(), DeployTestPrivate::MaxDeploySeconds, TEXT("screen_built")))
	{
		return;
	}
	Check(Row.GetDeployAlpha() >= 1.f, TEXT("parts_open_when_screen_built"),
	      FString::Printf(TEXT("alpha=%.2f"), Row.GetDeployAlpha()));
	Check(CountLivingScreens() == 1, TEXT("one_screen"));
	const int32 AnchorsBefore = CountCoverAnchors();
	if (AnchorsBefore > 1 && Row.GetWings()[0].PanelIndex != INDEX_NONE)
	{
		Row.KnockOffWing(0);
		Check(not Row.GetIsWingIntact(0), TEXT("plate_knocked_off"));
		Check(CountCoverAnchors() == AnchorsBefore - 1, TEXT("cover_of_lost_plate_gone"),
		      FString::Printf(TEXT("before=%d after=%d"), AnchorsBefore, CountCoverAnchors()));
	}
	const ECommandQueueError Error = GetVehicle()->BreakCover(true);
	Check(Error == ECommandQueueError::NoError, TEXT("break_cover_ordered"), UEnum::GetValueAsString(Error));
}

void UFoldingPartsTestSubsystem::CheckFoldedIn(const UFoldingWingRowComponent& Row, const UDigInComponent& DigIn)
{
	const bool bIsFoldedIn = DigIn.GetIsMovable() && Row.GetIsFoldedIn();
	if (WaitFor(bIsFoldedIn, DeployTestPrivate::MaxDeploySeconds, TEXT("folded_in_again")))
	{
		OrderVehicleAway();
	}
}

void UFoldingPartsTestSubsystem::CheckNothingLeft()
{
	Check(CountLivingScreens() == 0, TEXT("no_screen_left"));
	Check(CountCoverAnchors() == 0, TEXT("no_cover_left"));
}

int32 UFoldingPartsTestSubsystem::CountLivingScreens() const
{
	int32 NumScreens = 0;
	for (TActorIterator<ADigInWall> It(GetWorld()); It; ++It)
	{
		NumScreens += It->IsUnitAlive() ? 1 : 0;
	}
	return NumScreens;
}

int32 UFoldingPartsTestSubsystem::CountCoverAnchors() const
{
	int32 NumAnchors = 0;
	for (TActorIterator<AScreenWingCoverAnchor> It(GetWorld()); It; ++It)
	{
		++NumAnchors;
	}
	return NumAnchors;
}

// ---------------------------------------------------------------------------------------------------------------
// Rolling shields

void URollingShieldsTestSubsystem::TickTest()
{
	constexpr int32 AfterDeathStep = 5;
	if (GetStep() >= AfterDeathStep)
	{
		TickAfterDeath();
		return;
	}
	const URollingShieldsComponent* const Shields =
		IsValid(GetVehicle()) ? GetVehicle()->FindComponentByClass<URollingShieldsComponent>() : nullptr;
	if (not IsValid(Shields))
	{
		Check(false, TEXT("vehicle_has_rolling_shields"));
		Finish(TEXT("wrong_vehicle"));
		return;
	}
	const int32 NumShieldsDown = Shields->GetNumShieldsDown();
	switch (GetStep())
	{
	case 0:
	case 3:
		OrderShieldsDown();
		break;
	case 1:
		CheckShieldsDown(NumShieldsDown);
		break;
	case 2:
		(void)WaitFor(NumShieldsDown == 0 && CountStandingShields() == 0, DeployTestPrivate::MaxDeploySeconds,
		              TEXT("shields_taken_up"));
		break;
	default:
		LoseVehicle(NumShieldsDown);
		break;
	}
}

void URollingShieldsTestSubsystem::OrderShieldsDown()
{
	if (GetSecondsInStep() < DeployTestPrivate::SettleSeconds)
	{
		return;
	}
	const ECommandQueueError Error = GetVehicle()->ActivateModeAbility(EModeAbilityType::RollingShields, true);
	Check(Error == ECommandQueueError::NoError, TEXT("mode_on_ordered"), UEnum::GetValueAsString(Error));
	EnterNextStep();
}

void URollingShieldsTestSubsystem::CheckShieldsDown(const int32 NumShieldsDown)
{
	if (not WaitFor(NumShieldsDown > 0, DeployTestPrivate::MaxDeploySeconds, TEXT("shields_down")))
	{
		return;
	}
	Check(CountStandingShields() == NumShieldsDown, TEXT("one_actor_per_shield"),
	      FString::Printf(TEXT("down=%d actors=%d"), NumShieldsDown, CountStandingShields()));
	const ECommandQueueError Error = GetVehicle()->DisableModeAbility(EModeAbilityType::RollingShields, true);
	Check(Error == ECommandQueueError::NoError, TEXT("mode_off_ordered"), UEnum::GetValueAsString(Error));
}

void URollingShieldsTestSubsystem::LoseVehicle(const int32 NumShieldsDown)
{
	if (WaitFor(NumShieldsDown > 0, DeployTestPrivate::MaxDeploySeconds, TEXT("shields_down_again")))
	{
		M_NumShieldsPlaced = CountStandingShields();
		GetVehicle()->TakeFatalDamage();
	}
}

void URollingShieldsTestSubsystem::TickAfterDeath()
{
	if (GetSecondsInStep() < DeployTestPrivate::AfterDeathSeconds)
	{
		return;
	}
	Check(CountStandingShields() == M_NumShieldsPlaced, TEXT("shields_outlive_vehicle"));
	Finish(TEXT("all_steps_done"));
}

int32 URollingShieldsTestSubsystem::CountStandingShields() const
{
	int32 NumShields = 0;
	for (TActorIterator<ARollingShield> It(GetWorld()); It; ++It)
	{
		NumShields += It->IsUnitAlive() ? 1 : 0;
	}
	return NumShields;
}

// ---------------------------------------------------------------------------------------------------------------
// Observation mast

void UObservationMastTestSubsystem::TickTest()
{
	using namespace DeployTestPrivate;
	const ATrackedTankMaster* const Tank = GetVehicle();
	const UObservationMastComponent* const Mast =
		IsValid(Tank) ? Tank->FindComponentByClass<UObservationMastComponent>() : nullptr;
	const UFowComp* const Vision = IsValid(Tank) ? Tank->FindComponentByClass<UFowComp>() : nullptr;
	if (not IsValid(Mast) || not IsValid(Vision))
	{
		Check(false, TEXT("vehicle_has_mast_and_vision"));
		Finish(TEXT("wrong_vehicle"));
		return;
	}
	const bool bSeesFarther = Vision->GetVisionRadius() > Vision->GetBaseVisionRadius() + VisionTolerance;
	constexpr int32 DriveStep = 1;
	const bool bIsDriving = GetStep() == DriveStep;
	const bool bIsMastAsWanted = Mast->GetIsObserving() != bIsDriving;
	if (not WaitFor(bIsMastAsWanted, MaxDriveSeconds + MaxDeploySeconds,
	                bIsDriving ? TEXT("mast_down_on_move") : TEXT("mast_up_when_standing")))
	{
		return;
	}
	Check(bSeesFarther != bIsDriving, TEXT("vision_follows_mast"), FString::Printf(
		      TEXT("base=%.0f now=%.0f"), Vision->GetBaseVisionRadius(), Vision->GetVisionRadius()));
	if (GetStep() == DriveStep)
	{
		OrderVehicleAway();
		return;
	}
	if (GetStep() > DriveStep + 1)
	{
		Finish(TEXT("all_steps_done"));
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Hidden cargo

void UHiddenCargoTestSubsystem::TickTest()
{
	const UCargo* const Cargo = IsValid(GetVehicle()) ? GetVehicle()->FindComponentByClass<UCargo>() : nullptr;
	if (not IsValid(Cargo) || (GetStep() > 0 && not M_Squad.IsValid()))
	{
		Check(false, TEXT("vehicle_with_cargo_and_squad"));
		Finish(TEXT("wrong_units"));
		return;
	}
	switch (GetStep())
	{
	case 0:
		SpawnSquad();
		break;
	case 1:
		OrderSquadIn();
		break;
	case 2:
		CheckSquadInside(*Cargo);
		break;
	default:
		CheckSquadOutside();
		break;
	}
}

void UHiddenCargoTestSubsystem::OrderSquadIn()
{
	if (GetSecondsInStep() < DeployTestPrivate::SettleSeconds)
	{
		return;
	}
	const ECommandQueueError Error = M_Squad->EnterCargo(GetVehicle(), true);
	Check(Error == ECommandQueueError::NoError, TEXT("enter_ordered"), UEnum::GetValueAsString(Error));
	EnterNextStep();
}

void UHiddenCargoTestSubsystem::CheckSquadInside(const UCargo& Cargo)
{
	if (not WaitFor(GetIsSquadInside(), DeployTestPrivate::MaxDriveSeconds, TEXT("squad_inside")))
	{
		return;
	}
	Check((CountHiddenSoldiers() > 0) == Cargo.GetHidesUnitsInside(), TEXT("hidden_as_set"),
	      FString::Printf(TEXT("hidden=%d"), CountHiddenSoldiers()));
	const ECommandQueueError Error = M_Squad->ExitCargo(true);
	Check(Error == ECommandQueueError::NoError, TEXT("exit_ordered"), UEnum::GetValueAsString(Error));
}

void UHiddenCargoTestSubsystem::CheckSquadOutside()
{
	const bool bIsOutsideInSight = not GetIsSquadInside() && CountHiddenSoldiers() == 0;
	if (WaitFor(bIsOutsideInSight, DeployTestPrivate::MaxDriveSeconds, TEXT("in_sight_after_exit")))
	{
		Finish(TEXT("all_steps_done"));
	}
}

void UHiddenCargoTestSubsystem::SpawnSquad()
{
	using namespace DeployTestPrivate;
	FString SquadPath;
	(void)FParse::Value(FCommandLine::Get(), SquadSwitch, SquadPath);
	M_Squad = Cast<ASquadController>(FGrenadeTestHelpers::SpawnUnitForPlayer(
		*GetWorld(), *SquadPath, FTransform(GetCentre() - FVector(SquadOffset, 0.f, 0.f)), PlayerOwner));
	Check(M_Squad.IsValid(), TEXT("squad_spawned"), SquadPath);
	EnterNextStep();
}

bool UHiddenCargoTestSubsystem::GetIsSquadInside() const
{
	const UCargoSquad* const CargoSquad = M_Squad->FindComponentByClass<UCargoSquad>();
	return IsValid(CargoSquad) && CargoSquad->GetIsInsideCargo();
}

int32 UHiddenCargoTestSubsystem::CountHiddenSoldiers() const
{
	int32 NumHidden = 0;
	for (const ASquadUnit* const Soldier : M_Squad->GetSquadUnitsForNetRoster())
	{
		NumHidden += IsValid(Soldier) && IsValid(Soldier->GetMesh()) && Soldier->GetMesh()->bHiddenInGame ? 1 : 0;
	}
	return NumHidden;
}

#else

bool UDeployTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const { return false; }
void UDeployTestSubsystem::OnWorldBeginPlay(UWorld& InWorld) { Super::OnWorldBeginPlay(InWorld); }
void UDeployTestSubsystem::Deinitialize() { Super::Deinitialize(); }
void UDeployTestSubsystem::Tick(const float DeltaTime) {}
TStatId UDeployTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDeployTestSubsystem, STATGROUP_Tickables);
}
void UFoldingPartsTestSubsystem::TickTest() {}
void URollingShieldsTestSubsystem::TickTest() {}
void UObservationMastTestSubsystem::TickTest() {}
void UHiddenCargoTestSubsystem::TickTest() {}

#endif
