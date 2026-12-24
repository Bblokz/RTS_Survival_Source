// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TrenchPositionCrewTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#include "Camera/CameraActor.h"
#include "Engine/DamageEvents.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/RTSTrenchModification.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/Tests/TrenchPositionTestHelpers.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderWorldSubsystem.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/SquadMovePreview/SquadMovePlanner.h"
#include "RTS_Survival/Player/SquadMovePreview/SquadMovePreviewComponent.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/BulletStream/WeaponStateBulletStream.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "RTS_Survival/Weapons/WeaponData/RTSDamageTypes/RTSDamageTypes.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSTrenchPositionCrewTest, Log, All);

#if RTS_WITH_MAP_TESTS
namespace TrenchPositionCrewTestPrivate
{
	const TCHAR* const TestSwitch = TEXT("TrenchPositionCrewValidate");
	const TCHAR* const CaptureSwitch = TEXT("TrenchPositionCapture=");
	// The showcase trench lies this far beside the test's trench: out of reach of a gun's call for crew.
	const float ShowcaseTrenchOffsetsCm[] = {-2600.0f, 2600.0f, -3600.0f, 3600.0f};
	const EBuildingExpansionType ShowcaseTypes[] = {
		EBuildingExpansionType::BTX_GerTrenchPanzerschreck, EBuildingExpansionType::BTX_GerTrenchMortar,
		EBuildingExpansionType::BTX_GerTrenchObservation, EBuildingExpansionType::BTX_GerTrenchMG42,
		EBuildingExpansionType::BTX_RusTrenchDShK
	};
	constexpr float OverviewZoomLevel = 1500.0f;
	// A close-up camera stands this far beside the trench and this high, and looks at the gun's height.
	constexpr float CloseUpSideCm = 330.0f;
	constexpr float CloseUpHeightCm = 240.0f;
	constexpr float CloseUpLookHeightCm = 60.0f;
	constexpr float CaptureSettleSeconds = 1.0f;
	const TCHAR* const EnemySquadClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_ArmoredMosin.Rus_Squad_ArmoredMosin_C");
	constexpr float TestTimeoutSeconds = 480.0f;
	constexpr float DigTimeoutSeconds = 30.0f;
	constexpr float CoverSettleSeconds = 2.0f;
	constexpr float OperatorTimeoutSeconds = 60.0f;
	constexpr float EngagementTimeoutSeconds = 60.0f;
	constexpr float EngagementLogSeconds = 0.5f;
	constexpr float OperatorGoneSeconds = 1.0f;
	constexpr float ReplacementTimeoutSeconds = 30.0f;
	constexpr float SquadLeaveTimeoutSeconds = 40.0f;
	constexpr float SilenceSeconds = 6.0f;
	// The gun stands unmanned before a living enemy for at least this much of the silence, or the check shows nothing.
	constexpr float MinimumUnmannedSecondsWithEnemy = 3.0f;
	constexpr int32 FramesBeforeExit = 5;
	constexpr int32 TrenchStraights = 5;
	constexpr float TrenchYaw = 90.0f;
	// The gun goes onto the middle straight.
	constexpr int32 GunStraightNumber = 3;
	const FVector TrenchOffsetsFromSquad[] = {
		FVector(600.0f, -300.0f, 0.0f), FVector(-600.0f, -300.0f, 0.0f), FVector(600.0f, -1500.0f, 0.0f),
		FVector(-600.0f, -1500.0f, 0.0f), FVector(1500.0f, -300.0f, 0.0f), FVector(-1500.0f, -300.0f, 0.0f)
	};
	// The enemy stands this far straight behind the gun, or this far to a side of that when no ground is there.
	constexpr float EnemyDistanceCm = 1600.0f;
	constexpr float EnemySideStepsCm[] = {0.0f, 500.0f, -500.0f, 900.0f, -900.0f};
	// Further round than this from the way the gun was set is behind it.
	constexpr float BehindGunDegrees = 110.0f;
	constexpr float AimToleranceDegrees = 15.0f;
	// The soldier stands at the gun within this much of the place its definition gives him: behind a machine gun,
	// under the Panzerschreck's tube. He walks round the post behind a turning gun, so a little behind it is fine.
	constexpr float SoldierAtGunToleranceCm = 30.0f;
	constexpr float OperatorSpotToleranceCm = 60.0f;
	// A preview cursor this far along and beside the trench from the position still picks the spot behind the gun.
	const FVector2D NearbyCursorOffsetCm(250.0f, 150.0f);
	// The squad has left the trench when its soldiers are this far from the gun.
	constexpr float SquadGoneDistanceCm = 700.0f;
	// Further than a gun calls for its crew.
	constexpr float ClearedOfPlayerSoldiersCm = 3000.0f;
	// The ordered ground lies this far round from the way the gun was set, so the gun has to turn to it.
	const float GroundAnglesOffFacing[] = {150.0f, -150.0f, 120.0f, -120.0f, 180.0f};
	// As a fraction of the gun's range, at most GroundMaxDistanceCm.
	constexpr float GroundRangeFraction = 0.6f;
	constexpr float GroundMaxDistanceCm = 1500.0f;
	constexpr float GroundOrderSeconds = 8.0f;
	constexpr float GroundOutOfReachTimeoutSeconds = 6.0f;
	constexpr float BarrelFollowsGunDegrees = 10.0f;
	// The soldier at the gun looks along its barrel within this much.
	constexpr float SoldierFacesGunDegrees = 20.0f;
	// An enemy this far beside the gun, square to the ordered ground: in reach of the soldier's own rifle.
	constexpr float SideEnemyDistanceCm = 1200.0f;
	constexpr float ToughHealth = 1000000.0f;
	constexpr float FatalDamage = 1000000000.0f;

	FVector GetAxis(const float Yaw)
	{
		return FRotator(0.0f, Yaw, 0.0f).Vector();
	}

	float GetYawTo(const FVector& From, const FVector& To)
	{
		return (To - From).GetSafeNormal2D().Rotation().Yaw;
	}

	float GetAngleBetween(const float YawA, const float YawB)
	{
		return FMath::Abs(FMath::FindDeltaAngleDegrees(YawA, YawB));
	}
}
#endif

bool UTrenchPositionCrewTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld() &&
		FParse::Param(FCommandLine::Get(), TrenchPositionCrewTestPrivate::TestSwitch);
#else
	return false;
#endif
}

TStatId UTrenchPositionCrewTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTrenchPositionCrewTestSubsystem, STATGROUP_Tickables);
}

void UTrenchPositionCrewTestSubsystem::Tick(const float DeltaTime)
{
#if RTS_WITH_MAP_TESTS
	UWorld* World = GetWorld();
	if (bM_IsFinished)
	{
		if (not M_PendingCaptures.IsEmpty())
		{
			TickCaptures();
			return;
		}
		if (M_ExitFramesLeft > 0 && --M_ExitFramesLeft == 0)
		{
			FPlatformMisc::RequestExit(false, TEXT("TrenchPositionCrewValidate"));
		}
		return;
	}
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	if (M_TestStartSeconds < 0.0f)
	{
		M_TestStartSeconds = World->GetTimeSeconds();
		M_StepStartSeconds = M_TestStartSeconds;
		FParse::Value(FCommandLine::Get(), TrenchPositionCrewTestPrivate::CaptureSwitch, M_CaptureDirectory);
		UE_LOG(LogRTSTrenchPositionCrewTest, Display, TEXT("RTS_TRENCH_POSITION_CREW_TEST started map=%s"),
		       *World->GetName());
	}
	TickCaptures();
	const URTSCoverFinderWorldSubsystem* CoverFinder = World->GetSubsystem<URTSCoverFinderWorldSubsystem>();
	if (World->GetTimeSeconds() - M_TestStartSeconds > TrenchPositionCrewTestPrivate::TestTimeoutSeconds ||
		not IsValid(CoverFinder))
	{
		Check(false, TEXT("test_timeout_or_no_cover_finder"),
		      FString::Printf(TEXT("step=%s"), *UEnum::GetValueAsString(M_Step)));
		Finish();
		return;
	}
	switch (M_Step)
	{
	case ETrenchPositionCrewTestStep::WaitingForCoverScan: TickWaitingForCoverScan(*CoverFinder); return;
	case ETrenchPositionCrewTestStep::Digging: TickDigging(); return;
	case ETrenchPositionCrewTestStep::SettlingCover: TickSettlingCover(*CoverFinder); return;
	case ETrenchPositionCrewTestStep::WaitingForOperator: TickWaitingForOperator(); return;
	case ETrenchPositionCrewTestStep::WaitingForEngagement: TickWaitingForEngagement(); return;
	case ETrenchPositionCrewTestStep::WaitingAfterOperatorDeath: TickWaitingAfterOperatorDeath(); return;
	case ETrenchPositionCrewTestStep::WaitingForObserver:
	case ETrenchPositionCrewTestStep::CheckingSuppressedObserver:
	case ETrenchPositionCrewTestStep::ResumingObserver: TickObservationPost(); return;
	case ETrenchPositionCrewTestStep::WaitingForGroundCrew: TickWaitingForGroundCrew(); return;
	case ETrenchPositionCrewTestStep::AttackingGroundInRange: TickAttackingGroundInRange(); return;
	case ETrenchPositionCrewTestStep::AttackingGroundOutOfReach: TickAttackingGroundOutOfReach(); return;
	case ETrenchPositionCrewTestStep::WaitingForAttackTarget: TickWaitingForAttackTarget(); return;
	case ETrenchPositionCrewTestStep::WaitingForSquadToLeave: TickWaitingForSquadToLeave(); return;
	case ETrenchPositionCrewTestStep::CheckingSilence: TickCheckingSilence(DeltaTime); return;
	default: Finish(); return;
	}
#endif
}

#if RTS_WITH_MAP_TESTS
void UTrenchPositionCrewTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	M_FailedCheckCount += bCondition ? 0 : 1;
	UE_LOG(LogRTSTrenchPositionCrewTest, Display, TEXT("RTS_TRENCH_POSITION_CREW_TEST check=%s %s %s"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), *Description, *Details);
}

void UTrenchPositionCrewTestSubsystem::EnterStep(const ETrenchPositionCrewTestStep NewStep)
{
	M_Step = NewStep;
	M_StepStartSeconds = GetWorld()->GetTimeSeconds();
}

float UTrenchPositionCrewTestSubsystem::GetStepSeconds() const
{
	return GetWorld()->GetTimeSeconds() - M_StepStartSeconds;
}

void UTrenchPositionCrewTestSubsystem::Finish()
{
	if (bM_IsFinished)
	{
		return;
	}
	bM_IsFinished = true;
	M_ExitFramesLeft = TrenchPositionCrewTestPrivate::FramesBeforeExit;
	UE_LOG(LogRTSTrenchPositionCrewTest, Display, TEXT("RTS_TRENCH_POSITION_CREW_TEST RESULT %s failed_checks=%d"),
	       M_FailedCheckCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_FailedCheckCount);
}

void UTrenchPositionCrewTestSubsystem::ScheduleCapture(const FString& MomentName, const FVector& Focus,
                                                       const FVector& CloseUpOffset)
{
	if (not GetIsCapturing())
	{
		return;
	}
	FPendingCapture& Capture = M_PendingCaptures.AddDefaulted_GetRef();
	Capture.MomentName = MomentName;
	Capture.Focus = Focus;
	Capture.CloseUpOffset = CloseUpOffset;
}

void UTrenchPositionCrewTestSubsystem::ScheduleCloseUps(const FString& MomentName, const FVector& Focus)
{
	using namespace TrenchPositionCrewTestPrivate;
	const FVector Side = GetAxis(TrenchYaw + 90.0f) * CloseUpSideCm;
	const FVector Up = FVector::UpVector * CloseUpHeightCm;
	ScheduleCapture(MomentName + TEXT("_SideA"), Focus, Side + Up);
	ScheduleCapture(MomentName + TEXT("_SideB"), Focus, -Side + Up);
}

void UTrenchPositionCrewTestSubsystem::TickCaptures()
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (M_CaptureState == ECaptureState::Requested)
	{
		M_PendingCaptures.RemoveAt(0);
		M_CaptureState = ECaptureState::Idle;
	}
	if (M_PendingCaptures.IsEmpty())
	{
		return;
	}
	if (M_CaptureState == ECaptureState::Idle)
	{
		AimCameraAt(M_PendingCaptures[0]);
		M_CaptureDueSeconds = Now + TrenchPositionCrewTestPrivate::CaptureSettleSeconds;
		M_CaptureState = ECaptureState::Settling;
		return;
	}
	if (Now < M_CaptureDueSeconds)
	{
		return;
	}
	const FString CapturePath = FPaths::Combine(M_CaptureDirectory, M_PendingCaptures[0].MomentName + TEXT(".png"));
	FScreenshotRequest::RequestScreenshot(CapturePath, true, false);
	UE_LOG(LogRTSTrenchPositionCrewTest, Display, TEXT("RTS_TRENCH_POSITION_CREW_TEST capture %s"), *CapturePath);
	M_CaptureState = ECaptureState::Requested;
}

void UTrenchPositionCrewTestSubsystem::AimCameraAt(const FPendingCapture& Capture)
{
	using namespace TrenchPositionCrewTestPrivate;
	ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	if (not IsValid(Controller))
	{
		return;
	}
	if (Capture.CloseUpOffset.IsNearlyZero())
	{
		Controller->SetViewTarget(Controller->GetPawn());
		// The camera only moves while unlocked; it is locked again so the machine's cursor does not scroll it away.
		Controller->SetCameraMovementDisabled(false);
		if (const UPlayerCameraController* CameraController = Controller->GetValidPlayerCameraController())
		{
			CameraController->SetCustomCameraZoomLevel(OverviewZoomLevel);
		}
		Controller->FocusCameraOnLocation(Capture.Focus);
		Controller->SetCameraMovementDisabled(true);
		return;
	}
	if (not M_CloseUpCamera.IsValid())
	{
		M_CloseUpCamera = GetWorld()->SpawnActor<ACameraActor>();
	}
	ACameraActor* CloseUpCamera = M_CloseUpCamera.Get();
	if (not IsValid(CloseUpCamera))
	{
		return;
	}
	const FVector CameraLocation = Capture.Focus + Capture.CloseUpOffset;
	const FVector LookAt = Capture.Focus + FVector::UpVector * CloseUpLookHeightCm;
	CloseUpCamera->SetActorLocationAndRotation(CameraLocation, (LookAt - CameraLocation).Rotation());
	Controller->SetViewTarget(CloseUpCamera);
}

void UTrenchPositionCrewTestSubsystem::SetShowcasePositions()
{
	using namespace TrenchPositionCrewTestPrivate;
	using namespace TrenchPositionTestHelpers;
	UWorld& World = *GetWorld();
	const int32 ShowcaseStraights = UE_ARRAY_COUNT(ShowcaseTypes);
	for (const float Offset : ShowcaseTrenchOffsetsCm)
	{
		FVector Start;
		if (not GetIsGroundFreeForTrench(World, M_TrenchStart + GetAxis(TrenchYaw - 90.0f) * Offset, TrenchYaw,
		                                 ShowcaseStraights * StraightLengthCm, Start))
		{
			continue;
		}
		M_ShowcaseTrench = SpawnStraightTrench(World, Start, TrenchYaw, ShowcaseStraights, RTSPlayers::HumanPlayer,
		                                       FastDigSecondsPerMetre);
		M_ShowcaseStart = Start;
		return;
	}
}

void UTrenchPositionCrewTestSubsystem::TickWaitingForCoverScan(const URTSCoverFinderWorldSubsystem& CoverFinder)
{
	TrenchPositionTestHelpers::StartGameIfWaiting(*GetWorld());
	if (not CoverFinder.GetHasCompletedFullScan())
	{
		return;
	}
	if (not SpawnTrenchBesideSquad())
	{
		Check(false, TEXT("player_squad_with_ground_for_a_trench"));
		Finish();
		return;
	}
	M_Squad->SetAutomaticCoverBlocked(true);
	KillPlayerSoldiersNearGun(M_Squad.Get());
	if (GetIsCapturing())
	{
		SetShowcasePositions();
	}
	EnterStep(ETrenchPositionCrewTestStep::Digging);
}

bool UTrenchPositionCrewTestSubsystem::SpawnTrenchBesideSquad()
{
	using namespace TrenchPositionCrewTestPrivate;
	using namespace TrenchPositionTestHelpers;
	UWorld& World = *GetWorld();
	// Taken by where they stand: a cooked build iterates actors in another order.
	TArray<ASquadController*> PlayerSquads;
	for (TActorIterator<ASquadController> SquadIterator(&World); SquadIterator; ++SquadIterator)
	{
		const URTSComponent* RTSComponent = IsValid(*SquadIterator) ? SquadIterator->GetRTSComponent() : nullptr;
		if (IsValid(RTSComponent) && RTSComponent->GetOwningPlayer() == RTSPlayers::HumanPlayer &&
			USquadMovePreviewComponent::GetCanPlanForSquads({*SquadIterator}))
		{
			PlayerSquads.Add(*SquadIterator);
		}
	}
	PlayerSquads.Sort([](const ASquadController& A, const ASquadController& B)
	{
		const FVector LocationA = A.GetActorLocation();
		const FVector LocationB = B.GetActorLocation();
		return LocationA.X != LocationB.X ? LocationA.X < LocationB.X : LocationA.Y < LocationB.Y;
	});
	for (ASquadController* Squad : PlayerSquads)
	{
		for (const FVector& Offset : TrenchOffsetsFromSquad)
		{
			if (not GetIsGroundFreeForTrench(World, Squad->GetActorLocation() + Offset, TrenchYaw,
			                                 TrenchStraights * StraightLengthCm, M_TrenchStart))
			{
				continue;
			}
			M_Squad = Squad;
			M_SquadHome = Squad->GetActorLocation();
			M_Trench = SpawnStraightTrench(World, M_TrenchStart, TrenchYaw, TrenchStraights, RTSPlayers::HumanPlayer,
			                               FastDigSecondsPerMetre);
			UE_LOG(LogRTSTrenchPositionCrewTest, Display,
			       TEXT("RTS_TRENCH_POSITION_CREW_TEST trench at %s squad=%s soldiers=%d"),
			       *M_TrenchStart.ToCompactString(), *Squad->GetName(), Squad->GetSquadUnitsChecked().Num());
			return M_Trench.IsValid();
		}
	}
	return false;
}

void UTrenchPositionCrewTestSubsystem::TickDigging()
{
	using namespace TrenchPositionCrewTestPrivate;
	ARTSFieldTrench* Trench = M_Trench.Get();
	const bool bShowcaseIsDug = not M_ShowcaseTrench.IsValid() ||
		TrenchPositionTestHelpers::GetIsFullyDug(M_ShowcaseTrench.Get());
	if (not TrenchPositionTestHelpers::GetIsFullyDug(Trench) || not bShowcaseIsDug)
	{
		if (GetStepSeconds() > DigTimeoutSeconds)
		{
			Check(false, TEXT("trench_dug_in_time"));
			Finish();
		}
		return;
	}
	// The showcase pictures come first: the gun of the test is only set once they are taken, so the wait for them
	// gives nobody time to man it before the squad is ordered there.
	if (not bM_FilledShowcaseTrench)
	{
		bM_FilledShowcaseTrench = true;
		FillShowcaseTrench();
	}
	if (not M_PendingCaptures.IsEmpty())
	{
		return;
	}
	const FVector GunSpot = TrenchPositionTestHelpers::GetStraightCentre(M_TrenchStart, TrenchYaw, GunStraightNumber);
	int32 PieceIndex = INDEX_NONE;
	FTrenchModificationSlot Slot;
	const bool bHasSlot = Trench->FindNearestModificationSlot(
		GunSpot, TrenchPositionTestHelpers::StraightLengthCm, PieceIndex, Slot) >= 0.0f;
	M_Position = bHasSlot
		? Trench->AddModification(PieceIndex, EBuildingExpansionType::BTX_GerTrenchMG42, GunSpot)
		: nullptr;
	Check(M_Position.IsValid() && IsValid(M_Position->GetGun()) && not M_Position->GetIsManned(),
	      TEXT("mg42_set_onto_the_trench_unmanned"),
	      FString::Printf(TEXT("piece=%d gun=%s"), PieceIndex,
	                      M_Position.IsValid() ? *GetNameSafe(M_Position->GetGun()) : TEXT("no position")));
	if (not M_Position.IsValid())
	{
		Finish();
		return;
	}
	// Only the test's squad is there to take the gun: a soldier of another squad in a trench nearby would answer its
	// call for a crew before the order is given.
	KillPlayerSoldiersNearGun(M_Squad.Get());
	EnterStep(ETrenchPositionCrewTestStep::SettlingCover);
}

void UTrenchPositionCrewTestSubsystem::FillShowcaseTrench()
{
	using namespace TrenchPositionCrewTestPrivate;
	using namespace TrenchPositionTestHelpers;
	ARTSFieldTrench* Showcase = M_ShowcaseTrench.Get();
	if (not IsValid(Showcase))
	{
		return;
	}
	const int32 ShowcaseStraights = UE_ARRAY_COUNT(ShowcaseTypes);
	for (int32 StraightNumber = 1; StraightNumber <= ShowcaseStraights; ++StraightNumber)
	{
		const EBuildingExpansionType Type = ShowcaseTypes[StraightNumber - 1];
		const FVector Spot = GetStraightCentre(M_ShowcaseStart, TrenchYaw, StraightNumber);
		int32 PieceIndex = INDEX_NONE;
		FTrenchModificationSlot Slot;
		const bool bHasSlot = Showcase->FindNearestModificationSlot(Spot, StraightLengthCm, PieceIndex, Slot) >= 0.0f;
		const ARTSTrenchModification* Position = bHasSlot ? Showcase->AddModification(PieceIndex, Type, Spot) : nullptr;
		UE_LOG(LogRTSTrenchPositionCrewTest, Display, TEXT("RTS_TRENCH_POSITION_CREW_TEST showcase %s set=%d"),
		       *Global_GetBxpTypeEnumAsString(Type), IsValid(Position) ? 1 : 0);
		ScheduleCloseUps(
			FString::Printf(TEXT("TrenchPosition_%d_%s"), StraightNumber, *Global_GetBxpTypeEnumAsString(Type)),
			IsValid(Position) ? Position->GetSlot().PivotLocation : Spot);
	}
	constexpr int32 MiddleStraightNumber = 3;
	ScheduleCapture(TEXT("TrenchPosition_0_Overview"),
	                GetStraightCentre(M_ShowcaseStart, TrenchYaw, MiddleStraightNumber), FVector::ZeroVector);
}

void UTrenchPositionCrewTestSubsystem::TickSettlingCover(const URTSCoverFinderWorldSubsystem& CoverFinder)
{
	using namespace TrenchPositionCrewTestPrivate;
	if (GetStepSeconds() < CoverSettleSeconds)
	{
		return;
	}
	const FTrenchModificationSlot& Slot = M_Position->GetSlot();
	if (GetIsCapturing() && not bM_CapturedOperatorPreview)
	{
		bM_CapturedOperatorPreview = true;
		M_PreviewMarkers.Setup(*GetWorld());
		CheckPreviewPicksOperatorSpot(CoverFinder, Slot.PivotLocation, TEXT("capture_vacant_operator"));
		ScheduleCapture(TEXT("VacantOperatorPreview"), Slot.PivotLocation, FVector::ZeroVector);
		return;
	}
	if (not M_PendingCaptures.IsEmpty())
	{
		return;
	}
	M_PreviewMarkers.Destroy();
	CheckPreviewPicksOperatorSpot(CoverFinder, Slot.PivotLocation, TEXT("cursor_on_the_position"));
	CheckPreviewPicksOperatorSpot(
		CoverFinder,
		Slot.PivotLocation + GetAxis(TrenchYaw) * NearbyCursorOffsetCm.X + GetAxis(TrenchYaw - 90.0f) * NearbyCursorOffsetCm.Y,
		TEXT("cursor_near_the_position"));
	M_Squad->SetAutomaticCoverBlocked(false);
	Check(OrderSquadTo(Slot.PivotLocation), TEXT("squad_takes_the_move_to_the_position"));
	EnterStep(ETrenchPositionCrewTestStep::WaitingForOperator);
}

void UTrenchPositionCrewTestSubsystem::CheckPreviewPicksOperatorSpot(const URTSCoverFinderWorldSubsystem& CoverFinder,
                                                                     const FVector& Cursor, const FString& Label)
{
	using namespace TrenchPositionCrewTestPrivate;
	ASquadController* Squad = M_Squad.Get();
	if (not IsValid(Squad))
	{
		Check(false, Label + TEXT("_preview_squad_alive"));
		return;
	}
	FSquadMovePlanRequest Request;
	Request.Anchor = Cursor;
	Request.SquadCount = 1;
	for (const ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
	{
		FSquadMovePlannerUnit& PlannerUnit = Request.Units.AddDefaulted_GetRef();
		PlannerUnit.SquadIndex = 0;
		PlannerUnit.Location = Soldier->GetActorLocation();
	}
	Request.Facing = (Cursor - Squad->GetActorLocation()).GetSafeNormal2D();
	Request.CoverPoints = CoverFinder.FindCoverPointsInRadius(Cursor, FSquadMovePlanner::GetCoverQueryRadius(Request));
	FSquadMovePlan Plan;
	FSquadMovePlanner::BuildPlan(Request, Plan);
	if (Label == TEXT("capture_vacant_operator"))
	{
		M_PreviewMarkers.ShowPlan(Plan);
	}
	const FVector OperatorSpot = M_Position->GetSlot().OperatorSocketLocation;
	int32 OperatorSpots = 0;
	int32 TrenchSpots = 0;
	for (const FSquadUnitPlannedPosition& Planned : Plan.UnitPositions)
	{
		TrenchSpots += Planned.GetIsCover() && Planned.CoverPoint.bSnapSoldierToSocket ? 1 : 0;
		OperatorSpots += Planned.GetIsCover() && Planned.CoverPoint.bIsEmplacementOperatorSlot &&
			Planned.CoverPoint.Emplacement == M_Position && M_Position->GetOperatorIcon() != nullptr &&
			FVector::Dist2D(Planned.CoverPoint.SnapLocation, OperatorSpot) < OperatorSpotToleranceCm ? 1 : 0;
	}
	Check(OperatorSpots == 1, Label + TEXT("_preview_puts_one_soldier_behind_the_gun"),
	      FString::Printf(TEXT("operator_spots=%d trench_spots=%d soldiers=%d cover_points=%d"), OperatorSpots,
	                      TrenchSpots, Request.Units.Num(), Request.CoverPoints.Num()));
}

bool UTrenchPositionCrewTestSubsystem::OrderSquadTo(const FVector& Location) const
{
	const ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	USquadMovePreviewComponent* Preview = IsValid(Controller)
		? Controller->FindComponentByClass<USquadMovePreviewComponent>()
		: nullptr;
	uint32 IssuedCount = 0;
	return IsValid(Preview) && M_Squad.IsValid() &&
		Preview->TryIssuePlannedMove({M_Squad.Get()}, Location, false, FRotator::ZeroRotator, false, IssuedCount) &&
		IssuedCount == 1;
}

void UTrenchPositionCrewTestSubsystem::TickWaitingForOperator()
{
	using namespace TrenchPositionCrewTestPrivate;
	const ARTSTrenchModification* Position = M_Position.Get();
	if (not IsValid(Position) || not Position->GetIsManned())
	{
		if (not IsValid(Position) || GetStepSeconds() > OperatorTimeoutSeconds)
		{
			Check(false, TEXT("soldier_ordered_to_the_position_mans_the_gun"), TEXT("nobody took the gun in time"));
			Finish();
		}
		return;
	}
	const ASquadUnit* Operator = Position->GetOperator();
	const float FromSpotCm = FVector::Dist2D(Operator->GetActorLocation(), Position->GetSlot().OperatorSocketLocation);
	Check(Operator->GetOwningPlayer() == RTSPlayers::HumanPlayer && Operator->GetIsOperatingEmplacement() &&
	      M_Squad.IsValid() && M_Squad->GetSquadUnitsChecked().Contains(Operator),
	      TEXT("soldier_ordered_to_the_position_mans_the_gun"),
	      FString::Printf(TEXT("after=%.1fs from_spot=%.0fcm"), GetStepSeconds(), FromSpotCm));
	ACPPTurretsMaster* Gun = Position->GetGun();
	const TArray<UWeaponState*> Weapons = IsValid(Gun) ? Gun->GetWeapons() : TArray<UWeaponState*>();
	Check(Weapons.Num() == 1 && IsValid(Weapons[0]) && Weapons[0]->IsA<UWeaponStateBulletStream>(),
	      TEXT("mg42_fires_the_hq_bullet_stream"), FString::Printf(TEXT("weapons=%d"), Weapons.Num()));
	M_Enemy = SpawnEnemyBehindGun();
	Check(M_Enemy.IsValid(), TEXT("enemy_spawned_behind_the_gun"), M_EnemyLocation.ToCompactString());
	if (not M_Enemy.IsValid())
	{
		Finish();
		return;
	}
	M_BestEngagement = FEngagement();
	M_ShotsWhenEnemySpawned = Position->MapTest_GetShotsFired();
	EnterStep(ETrenchPositionCrewTestStep::WaitingForEngagement);
}

ASquadController* UTrenchPositionCrewTestSubsystem::SpawnEnemyBehindGun()
{
	using namespace TrenchPositionCrewTestPrivate;
	UWorld& World = *GetWorld();
	UClass* EnemyClass = LoadClass<ASquadController>(nullptr, EnemySquadClassPath);
	if (not IsValid(EnemyClass) || not M_Position.IsValid())
	{
		return nullptr;
	}
	const FTrenchModificationSlot& Slot = M_Position->GetSlot();
	const FVector Behind = -GetAxis(Slot.FacingYaw);
	const FVector Sideways = GetAxis(Slot.FacingYaw + 90.0f);
	for (const float SideStep : EnemySideStepsCm)
	{
		const FVector Wanted = Slot.PivotLocation + Behind * EnemyDistanceCm + Sideways * SideStep;
		if (not TrenchPositionTestHelpers::TryProjectToNavigation(World, Wanted, M_EnemyLocation) ||
			FVector::Dist2D(Wanted, M_EnemyLocation) > TrenchPositionTestHelpers::GroundToleranceCm)
		{
			continue;
		}
		return Cast<ASquadController>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			World, EnemyClass, FTransform(M_EnemyLocation), RTSPlayers::FirstAIPlayer));
	}
	return nullptr;
}

void UTrenchPositionCrewTestSubsystem::MakeSquadTough(ASquadController* Squad)
{
	if (not IsValid(Squad))
	{
		return;
	}
	// Every tick: the soldiers of a fresh squad arrive over some frames.
	for (const ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
	{
		UHealthComponent* Health = Soldier->GetHealthComponent();
		if (IsValid(Health) && Health->GetMaxHealth() < TrenchPositionCrewTestPrivate::ToughHealth)
		{
			Health->SetMaxHealth(TrenchPositionCrewTestPrivate::ToughHealth);
		}
	}
}

void UTrenchPositionCrewTestSubsystem::KillSquad(ASquadController* Squad)
{
	if (not IsValid(Squad))
	{
		return;
	}
	const FDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic);
	// A copy: every death takes a soldier out of the squad's own list.
	const TArray<ASquadUnit*> Soldiers = Squad->GetSquadUnitsChecked();
	for (ASquadUnit* Soldier : Soldiers)
	{
		Soldier->TakeDamage(TrenchPositionCrewTestPrivate::FatalDamage, DamageEvent, nullptr, nullptr);
	}
}

void UTrenchPositionCrewTestSubsystem::KillPlayerSoldiersNearGun(ASquadController* SparedSquad) const
{
	using namespace TrenchPositionCrewTestPrivate;
	const FVector GunLocation = M_Position.IsValid() ? M_Position->GetSlot().PivotLocation :
		TrenchPositionTestHelpers::GetStraightCentre(M_TrenchStart, TrenchYaw, GunStraightNumber);
	const TArray<ASquadUnit*> SparedSoldiers = IsValid(SparedSquad)
		? SparedSquad->GetSquadUnitsChecked()
		: TArray<ASquadUnit*>();
	// Collected first: a death changes the world's actors.
	TArray<ASquadUnit*> Soldiers;
	for (TActorIterator<ASquadUnit> SoldierIterator(GetWorld()); SoldierIterator; ++SoldierIterator)
	{
		if (IsValid(*SoldierIterator) && SoldierIterator->GetOwningPlayer() == RTSPlayers::HumanPlayer &&
			not SparedSoldiers.Contains(*SoldierIterator) &&
			FVector::Dist2D(SoldierIterator->GetActorLocation(), GunLocation) < ClearedOfPlayerSoldiersCm)
		{
			Soldiers.Add(*SoldierIterator);
		}
	}
	const FDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic);
	for (ASquadUnit* Soldier : Soldiers)
	{
		Soldier->TakeDamage(FatalDamage, DamageEvent, nullptr, nullptr);
	}
}

UTrenchPositionCrewTestSubsystem::FEngagement UTrenchPositionCrewTestSubsystem::ReadEngagement() const
{
	using namespace TrenchPositionCrewTestPrivate;
	FEngagement Engagement;
	const ARTSTrenchModification* Position = M_Position.Get();
	const ACPPTurretsMaster* Gun = IsValid(Position) ? Position->GetGun() : nullptr;
	const AActor* Target = IsValid(Gun) ? Gun->GetCurrentTargetActor() : nullptr;
	if (not IsValid(Target))
	{
		return Engagement;
	}
	const FTrenchModificationSlot& Slot = Position->GetSlot();
	const float YawToTarget = GetYawTo(Slot.PivotLocation, Target->GetActorLocation());
	const float GunYaw = Position->GetGunWorldYaw();
	Engagement.bHasTarget = true;
	Engagement.TargetOffStartFacingDegrees = GetAngleBetween(Slot.FacingYaw, YawToTarget);
	Engagement.bTargetIsBehind = Engagement.TargetOffStartFacingDegrees > BehindGunDegrees;
	Engagement.GunOffTargetDegrees = GetAngleBetween(GunYaw, YawToTarget);
	// Only a target behind the gun shows that it turns round.
	Engagement.bGunAimsAtTarget = Engagement.bTargetIsBehind && Engagement.GunOffTargetDegrees < AimToleranceDegrees;
	// Shots count once the gun is round on that target: it only fires at what it aims at.
	Engagement.bHasFired = Engagement.bGunAimsAtTarget &&
		Position->MapTest_GetShotsFired() > M_ShotsWhenEnemySpawned;
	if (Position->GetIsManned())
	{
		Engagement.SoldierOffPlaceCm = Position->MapTest_GetOperatorOffPlaceCm();
		Engagement.bSoldierIsBehindGun = Engagement.bGunAimsAtTarget &&
			Engagement.SoldierOffPlaceCm < SoldierAtGunToleranceCm;
	}
	return Engagement;
}

void UTrenchPositionCrewTestSubsystem::FEngagement::Merge(const FEngagement& Other)
{
	bHasTarget |= Other.bHasTarget;
	bTargetIsBehind |= Other.bTargetIsBehind;
	bGunAimsAtTarget |= Other.bGunAimsAtTarget;
	bHasFired |= Other.bHasFired;
	bSoldierIsBehindGun |= Other.bSoldierIsBehindGun;
	if (not Other.bTargetIsBehind)
	{
		return;
	}
	TargetOffStartFacingDegrees = FMath::Max(TargetOffStartFacingDegrees, Other.TargetOffStartFacingDegrees);
	GunOffTargetDegrees = FMath::Min(GunOffTargetDegrees, Other.GunOffTargetDegrees);
	// The soldier's place only counts while the gun is on the target.
	SoldierOffPlaceCm = Other.bGunAimsAtTarget
		? FMath::Min(SoldierOffPlaceCm, Other.SoldierOffPlaceCm)
		: SoldierOffPlaceCm;
}

void UTrenchPositionCrewTestSubsystem::CheckEngagement(const FEngagement& Engagement)
{
	const FString Details = FString::Printf(
		TEXT("target=%d target_off_start_facing=%.0f gun_off_target=%.0f shots=%d soldier_off_place=%.0fcm after=%.1fs"),
		Engagement.bHasTarget ? 1 : 0, Engagement.TargetOffStartFacingDegrees, Engagement.GunOffTargetDegrees,
		M_Position.IsValid() ? M_Position->MapTest_GetShotsFired() : -1, Engagement.SoldierOffPlaceCm,
		GetStepSeconds());
	Check(Engagement.bHasTarget && Engagement.bTargetIsBehind, TEXT("manned_gun_takes_a_target_behind_it"), Details);
	Check(Engagement.bGunAimsAtTarget, TEXT("gun_turns_round_to_the_target_behind_it"), Details);
	Check(Engagement.bHasFired, TEXT("manned_gun_fires"), Details);
	Check(Engagement.bSoldierIsBehindGun, TEXT("soldier_walks_round_the_post_behind_the_gun"), Details);
}

void UTrenchPositionCrewTestSubsystem::TickWaitingForEngagement()
{
	using namespace TrenchPositionCrewTestPrivate;
	MakeSquadTough(M_Enemy.Get());
	MakeSquadTough(M_Squad.Get());
	const FEngagement Engagement = ReadEngagement();
	M_BestEngagement.Merge(Engagement);
	if (Engagement.bHasTarget && GetStepSeconds() >= M_NextEngagementLogSeconds)
	{
		M_NextEngagementLogSeconds = GetStepSeconds() + EngagementLogSeconds;
		UE_LOG(LogRTSTrenchPositionCrewTest, Display,
		       TEXT("RTS_TRENCH_POSITION_CREW_TEST engagement t=%.1f target_off_start_facing=%.0f gun_off_target=%.0f "
		            "soldier_off_place=%.0fcm shots=%d"),
		       GetStepSeconds(), Engagement.TargetOffStartFacingDegrees, Engagement.GunOffTargetDegrees,
		       Engagement.SoldierOffPlaceCm, M_Position->MapTest_GetShotsFired());
	}
	if (not M_BestEngagement.GetIsComplete() && GetStepSeconds() < EngagementTimeoutSeconds)
	{
		return;
	}
	if (GetIsCapturing() && not bM_AskedForEngagementCapture)
	{
		bM_AskedForEngagementCapture = true;
		ScheduleCloseUps(TEXT("TrenchPosition_9_MannedGunFiringBehind"), M_Position->GetSlot().PivotLocation);
		ScheduleCapture(TEXT("TrenchPosition_9_MannedGunFiringBehind_Overview"), M_Position->GetSlot().PivotLocation,
		                FVector::ZeroVector);
	}
	// The picture shows the manned gun: its soldier is only killed once it is written.
	if (not M_PendingCaptures.IsEmpty())
	{
		return;
	}
	if (M_SuppressionStartedAt < 0.0f && M_Position->GetOperator())
	{
		Check(M_Position->MapTest_IsOperatorPosePlaying(), TEXT("gunner_uses_operator_animation"));
		M_Position->GetOperator()->BeginSuppression(this);
		M_SuppressionStartedAt = GetStepSeconds();
		M_ShotsBeforeSuppression = M_Position->MapTest_GetShotsFired();
		return;
	}
	constexpr float SuppressionTestSeconds = 3.0f;
	if (GetStepSeconds() < M_SuppressionStartedAt + SuppressionTestSeconds)
	{
		return;
	}
	ASquadUnit* SuppressedOperator = M_Position->GetOperator();
	Check(IsValid(SuppressedOperator) && SuppressedOperator->GetIsSuppressed() &&
	      M_Position->MapTest_GetShotsFired() == M_ShotsBeforeSuppression,
	      TEXT("suppression_keeps_the_operator_and_pauses_fire"));
	if (IsValid(SuppressedOperator))
	{
		SuppressedOperator->EndSuppression(this, false);
	}
	CheckEngagement(M_BestEngagement);
	// The first enemy has shown what it was there for.
	KillSquad(M_Enemy.Get());
	ASquadUnit* Operator = M_Position.IsValid() ? M_Position->GetOperator() : nullptr;
	if (not IsValid(Operator))
	{
		Check(false, TEXT("operator_alive_to_be_killed"));
		Finish();
		return;
	}
	M_KilledOperator = Operator;
	const FDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic);
	Operator->TakeDamage(FatalDamage, DamageEvent, nullptr, nullptr);
	EnterStep(ETrenchPositionCrewTestStep::WaitingAfterOperatorDeath);
}

void UTrenchPositionCrewTestSubsystem::TickWaitingAfterOperatorDeath()
{
	using namespace TrenchPositionCrewTestPrivate;
	const ARTSTrenchModification* Position = M_Position.Get();
	if (not IsValid(Position) || GetStepSeconds() < OperatorGoneSeconds)
	{
		return;
	}
	const ASquadUnit* Operator = Position->GetOperator();
	const bool bReplaced = IsValid(Operator) && Operator != M_KilledOperator.Get();
	if (not bReplaced && Operator == nullptr && GetStepSeconds() < ReplacementTimeoutSeconds)
	{
		return;
	}
	Check(Operator != M_KilledOperator.Get() || not IsValid(Operator), TEXT("gun_loses_its_soldier_when_he_dies"));
	Check(bReplaced, TEXT("another_soldier_of_the_trench_takes_the_gun_over"),
	      FString::Printf(TEXT("after=%.1fs"), GetStepSeconds()));
	if (not RefitOccupiedPiece(EBuildingExpansionType::BTX_GerTrenchObservation))
	{
		Check(false, TEXT("install_scope_on_occupied_piece"));
		Finish();
		return;
	}
	EnterStep(ETrenchPositionCrewTestStep::WaitingForObserver);
}

bool UTrenchPositionCrewTestSubsystem::RefitOccupiedPiece(const EBuildingExpansionType Type)
{
	ARTSFieldTrench* Trench = M_Trench.Get();
	if (not IsValid(Trench) || not M_Position.IsValid())
	{
		return false;
	}
	const FVector Socket = M_Position->GetSlot().OperatorSocketLocation;
	for (int32 Index = 0; Index < Trench->GetPieceCount(); ++Index)
	{
		if (Trench->GetModificationOfPiece(Index) == M_Position.Get())
		{
			Trench->RemoveModification(Index);
			M_Position = Trench->AddModification(Index, Type, Socket);
			return M_Position.IsValid();
		}
	}
	return false;
}

void UTrenchPositionCrewTestSubsystem::TickObservationPost()
{
	if (GetStepSeconds() < 1.0f)
	{
		return;
	}
	ASquadUnit* Observer = M_Position.IsValid() ? M_Position->GetOperator() : nullptr;
	if (not IsValid(Observer))
	{
		if (GetStepSeconds() < TrenchPositionCrewTestPrivate::ReplacementTimeoutSeconds)
		{
			return;
		}
		Check(false, TEXT("installed_scope_crewed_by_occupying_infantry"));
		Finish();
		return;
	}
	if (M_Step != ETrenchPositionCrewTestStep::CheckingSuppressedObserver &&
		not M_Position->GetIsGivingVision() && GetStepSeconds() < TrenchPositionCrewTestPrivate::ReplacementTimeoutSeconds)
	{
		return;
	}
	if (M_Step == ETrenchPositionCrewTestStep::WaitingForObserver)
	{
		if (GetIsCapturing() && not bM_CapturedObserver)
		{
			bM_CapturedObserver = true;
			ScheduleCloseUps(TEXT("MannedObservationPost"), M_Position->GetSlot().PivotLocation);
			return;
		}
		if (not M_PendingCaptures.IsEmpty())
		{
			return;
		}
		Check(M_Position->GetIsGivingVision() && M_Position->MapTest_IsOperatorPosePlaying(),
		      TEXT("occupied_scope_provides_vision_with_spotting_animation"));
		Observer->BeginSuppression(this);
		EnterStep(ETrenchPositionCrewTestStep::CheckingSuppressedObserver);
		return;
	}
	if (M_Step == ETrenchPositionCrewTestStep::CheckingSuppressedObserver)
	{
		Check(not M_Position->GetIsGivingVision() && not M_Position->MapTest_IsOperatorPosePlaying() && Observer->GetIsSuppressed(),
		      TEXT("suppressed_observer_keeps_slot_without_vision"));
		Observer->EndSuppression(this, false);
		EnterStep(ETrenchPositionCrewTestStep::ResumingObserver);
		return;
	}
	Check(M_Position->GetIsGivingVision(), TEXT("scope_vision_resumes"));
	// The scope's soldier takes the Panzerschreck next, for the attack ground order.
	if (not RefitOccupiedPiece(EBuildingExpansionType::BTX_GerTrenchPanzerschreck))
	{
		Check(false, TEXT("refit_scope_to_panzerschreck"));
		Finish();
		return;
	}
	EnterStep(ETrenchPositionCrewTestStep::WaitingForGroundCrew);
}

bool UTrenchPositionCrewTestSubsystem::FindGroundBehindGun(FVector& OutGround) const
{
	using namespace TrenchPositionCrewTestPrivate;
	const ARTSTrenchModification* Position = M_Position.Get();
	const ACPPTurretsMaster* Gun = IsValid(Position) ? Position->GetGun() : nullptr;
	if (not IsValid(Gun))
	{
		return false;
	}
	const FTrenchModificationSlot& Slot = Position->GetSlot();
	const float Distance = FMath::Min(Gun->GetMaxWeaponRange() * GroundRangeFraction, GroundMaxDistanceCm);
	for (const float AngleOffFacing : GroundAnglesOffFacing)
	{
		FVector Ground = Slot.PivotLocation + GetAxis(Slot.FacingYaw + AngleOffFacing) * Distance;
		if (TrenchPositionTestHelpers::TryProjectToNavigation(*GetWorld(), Ground, Ground) &&
			Position->GetCanGunReachLocation(Ground))
		{
			OutGround = Ground;
			return true;
		}
	}
	return false;
}

void UTrenchPositionCrewTestSubsystem::TickWaitingForGroundCrew()
{
	using namespace TrenchPositionCrewTestPrivate;
	ARTSTrenchModification* Position = M_Position.Get();
	ASquadController* Squad = M_Squad.Get();
	if (not IsValid(Position) || not IsValid(Squad) || not Position->GetIsManned())
	{
		if (GetStepSeconds() > ReplacementTimeoutSeconds)
		{
			Check(false, TEXT("panzerschreck_manned_for_attack_ground"));
			Finish();
		}
		return;
	}
	// Silent while it waits: nothing to shoot at until the order comes.
	if (GetStepSeconds() < OperatorGoneSeconds)
	{
		return;
	}
	FVector Ground;
	if (not FindGroundBehindGun(Ground))
	{
		Check(false, TEXT("ground_behind_the_panzerschreck_in_its_range"));
		Finish();
		return;
	}
	M_GroundEngagement = FGroundEngagement();
	M_GroundEngagement.Ground = Ground;
	M_GroundEngagement.Operator = Position->GetOperator();
	M_GroundEngagement.ShotsWhenOrdered = Position->MapTest_GetShotsFired();
	UE_LOG(LogRTSTrenchPositionCrewTest, Display,
	       TEXT("RTS_TRENCH_POSITION_CREW_TEST attack_ground_in_range distance=%.0f off_facing=%.0f gun_range=%.0f"),
	       FVector::Dist2D(Ground, Position->GetSlot().PivotLocation),
	       GetAngleBetween(Position->GetSlot().FacingYaw, GetYawTo(Position->GetSlot().PivotLocation, Ground)),
	       Position->GetGun()->GetMaxWeaponRange());
	const FVector Pivot = Position->GetSlot().PivotLocation;
	FVector SideEnemyGround = Pivot + GetAxis(GetYawTo(Pivot, Ground) + 90.0f) * SideEnemyDistanceCm;
	UClass* EnemyClass = LoadClass<ASquadController>(nullptr, EnemySquadClassPath);
	if (IsValid(EnemyClass) &&
		TrenchPositionTestHelpers::TryProjectToNavigation(*GetWorld(), SideEnemyGround, SideEnemyGround))
	{
		M_GroundEngagement.SideEnemy = Cast<ASquadController>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			*GetWorld(), EnemyClass, FTransform(SideEnemyGround), RTSPlayers::FirstAIPlayer));
	}
	Check(M_GroundEngagement.SideEnemy.IsValid(), TEXT("enemy_beside_the_trench_for_the_soldier_s_own_rifle"));
	Check(Squad->AttackGround(Ground, true) == ECommandQueueError::NoError,
	      TEXT("operator_squad_accepts_attack_ground_in_gun_range"));
	EnterStep(ETrenchPositionCrewTestStep::AttackingGroundInRange);
}

void UTrenchPositionCrewTestSubsystem::ReadGroundEngagement()
{
	using namespace TrenchPositionCrewTestPrivate;
	const ARTSTrenchModification* Position = M_Position.Get();
	FGroundEngagement& Ground = M_GroundEngagement;
	const ASquadUnit* Operator = IsValid(Position) ? Position->GetOperator() : nullptr;
	Ground.bOperatorKeptGun &= IsValid(Operator) && Operator == Ground.Operator.Get();
	if (ASquadController* Squad = M_Squad.Get())
	{
		for (const ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
		{
			Ground.bSquadStayed &= IsValid(Soldier) && IsValid(Position) &&
				FVector::Dist2D(Soldier->GetActorLocation(), Position->GetSlot().PivotLocation) < SquadGoneDistanceCm;
		}
	}
	if (not IsValid(Position) || not IsValid(Operator))
	{
		return;
	}
	const FVector Pivot = Position->GetSlot().PivotLocation;
	const float YawToGround = GetYawTo(Pivot, Ground.Ground);
	const float GunYaw = Position->GetGunWorldYaw();
	float DrawnBarrelYaw = GunYaw;
	const bool bHasDrawnBarrel = Position->MapTest_GetDrawnBarrelWorldYaw(DrawnBarrelYaw);
	const float SoldierOffPlace = Position->MapTest_GetOperatorOffPlaceCm();
	const float GunOffGround = GetAngleBetween(GunYaw, YawToGround);
	Ground.GunOffGroundDegrees = FMath::Min(Ground.GunOffGroundDegrees, GunOffGround);
	// Taken once the gun is on the ground: the barrel must be drawn where the gun aims, and the soldier behind it.
	if (GunOffGround < AimToleranceDegrees)
	{
		Ground.SoldierFacingOffGunDegrees = FMath::Max(Ground.SoldierFacingOffGunDegrees,
		                                               GetAngleBetween(Operator->GetActorRotation().Yaw, GunYaw));
		Ground.DrawnBarrelOffGunDegrees = FMath::Min(Ground.DrawnBarrelOffGunDegrees,
		                                             bHasDrawnBarrel ? GetAngleBetween(DrawnBarrelYaw, GunYaw) : 180.0f);
		Ground.SoldierOffPlaceCm = FMath::Min(Ground.SoldierOffPlaceCm, SoldierOffPlace);
	}
	// Every frame at first: an order that is lost is lost in the first moments.
	constexpr float LogEveryFrameSeconds = 1.0f;
	if (GetStepSeconds() > LogEveryFrameSeconds && GetStepSeconds() < Ground.NextLogSeconds)
	{
		return;
	}
	const AInfantryWeaponMaster* OwnWeapon = Operator->GetInfantryWeapon();
	const AActor* OwnWeaponTarget = IsValid(OwnWeapon) ? OwnWeapon->GetCurrentTargetActor() : nullptr;
	ASquadController* SideEnemy = Ground.SideEnemy.Get();
	Ground.bOwnWeaponPickedSideEnemy |= IsValid(OwnWeaponTarget) && IsValid(SideEnemy) &&
		SideEnemy->GetSquadUnitsChecked().ContainsByPredicate(
			[OwnWeaponTarget](const ASquadUnit* Soldier) { return Soldier == OwnWeaponTarget; });
	Ground.NextLogSeconds = GetStepSeconds() + EngagementLogSeconds;
	UE_LOG(LogRTSTrenchPositionCrewTest, Display,
	       TEXT("RTS_TRENCH_POSITION_CREW_TEST ground t=%.1f yaw_to_ground=%.0f gun_yaw=%.0f drawn_barrel_yaw=%s "
	            "soldier_yaw=%.0f soldier_off_place=%.0fcm shots=%d ordered=%d gun_target=%s"),
	       GetStepSeconds(), YawToGround, GunYaw,
	       bHasDrawnBarrel ? *FString::Printf(TEXT("%.0f"), DrawnBarrelYaw) : TEXT("none"),
	       Operator->GetActorRotation().Yaw, SoldierOffPlace, Position->MapTest_GetShotsFired(),
	       Position->GetHasAttackGroundOrder() ? 1 : 0,
	       IsValid(Position->GetGun()) ? *GetNameSafe(Position->GetGun()->GetCurrentTargetActor()) : TEXT("no gun"));
}

void UTrenchPositionCrewTestSubsystem::CheckGunKeepsGroundOrder(
	ACPPTurretsMaster* Gun, const FVector& Ground, ASquadController* Enemy)
{
	if (not IsValid(Gun) || not IsValid(Enemy))
	{
		Check(false, TEXT("gun_keeps_its_ground_order_when_a_search_answers_late"), TEXT("no gun or no enemy"));
		return;
	}
	TOptional<bool> KeptOrder;
	for (ASquadUnit* Found : Enemy->GetSquadUnitsChecked())
	{
		if (not KeptOrder.IsSet() && IsValid(Found))
		{
			KeptOrder = Gun->MapTest_GetGroundOrderSurvivesLateSearch(Ground, *Found);
		}
	}
	Check(KeptOrder.Get(false), TEXT("gun_keeps_its_ground_order_when_a_search_answers_late"),
	      FString::Printf(TEXT("tested=%d"), KeptOrder.IsSet() ? 1 : 0));
}

void UTrenchPositionCrewTestSubsystem::CheckSoldiersKeepAttackOrder(
	ASquadController* Squad, ASquadUnit* OrderedTarget, ASquadController* Enemy)
{
	if (not IsValid(Squad) || not IsValid(OrderedTarget) || not IsValid(Enemy))
	{
		Check(false, TEXT("soldiers_keep_their_attack_order_when_a_search_answers_late"), TEXT("squad or enemy gone"));
		return;
	}
	int32 Tested = 0;
	int32 Kept = 0;
	for (const ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
	{
		AInfantryWeaponMaster* Weapon = IsValid(Soldier) ? Soldier->GetInfantryWeapon() : nullptr;
		TOptional<bool> KeptOrder;
		for (ASquadUnit* Found : Enemy->GetSquadUnitsChecked())
		{
			if (IsValid(Weapon) && not KeptOrder.IsSet() && IsValid(Found) && Found != OrderedTarget)
			{
				KeptOrder = Weapon->MapTest_GetAttackOrderSurvivesLateSearch(*OrderedTarget, *Found);
			}
		}
		Tested += KeptOrder.IsSet() ? 1 : 0;
		Kept += KeptOrder.Get(false) ? 1 : 0;
	}
	Check(Tested > 0 && Kept == Tested, TEXT("soldiers_keep_their_attack_order_when_a_search_answers_late"),
	      FString::Printf(TEXT("tested=%d kept=%d"), Tested, Kept));
}

void UTrenchPositionCrewTestSubsystem::TickAttackingGroundInRange()
{
	using namespace TrenchPositionCrewTestPrivate;
	ARTSTrenchModification* Position = M_Position.Get();
	ASquadController* Squad = M_Squad.Get();
	if (not IsValid(Position) || not IsValid(Squad))
	{
		Check(false, TEXT("panzerschreck_and_squad_live_through_attack_ground"));
		Finish();
		return;
	}
	MakeSquadTough(M_GroundEngagement.SideEnemy.Get());
	ReadGroundEngagement();
	const FGroundEngagement& Ground = M_GroundEngagement;
	if (GetStepSeconds() < GroundOrderSeconds)
	{
		return;
	}
	if (GetIsCapturing() && not Ground.bAskedForCapture)
	{
		M_GroundEngagement.bAskedForCapture = true;
		ScheduleCloseUps(TEXT("TrenchPosition_10_PanzerschreckAttackGround"), Position->GetSlot().PivotLocation);
		ScheduleCapture(TEXT("TrenchPosition_10_PanzerschreckAttackGround_Overview"), Position->GetSlot().PivotLocation,
		                FVector::ZeroVector);
	}
	if (not M_PendingCaptures.IsEmpty())
	{
		return;
	}
	const int32 Shots = Position->MapTest_GetShotsFired() - Ground.ShotsWhenOrdered;
	const FString Details = FString::Printf(
		TEXT("kept_gun=%d squad_stayed=%d ordered=%d gun_off_ground=%.0f drawn_barrel_off_gun=%.0f "
		     "soldier_off_place=%.0fcm shots=%d"),
		Ground.bOperatorKeptGun ? 1 : 0, Ground.bSquadStayed ? 1 : 0, Position->GetHasAttackGroundOrder() ? 1 : 0,
		Ground.GunOffGroundDegrees, Ground.DrawnBarrelOffGunDegrees, Ground.SoldierOffPlaceCm, Shots);
	Check(Ground.bOperatorKeptGun && Position->GetHasAttackGroundOrder(),
	      TEXT("operator_keeps_the_trench_gun_for_attack_ground_in_its_range"), Details);
	Check(Ground.bSquadStayed, TEXT("squad_stays_in_the_trench_for_attack_ground_in_range"), Details);
	Check(Ground.GunOffGroundDegrees < AimToleranceDegrees && Shots > 0,
	      TEXT("trench_gun_turns_to_and_fires_at_the_ordered_ground"), Details);
	Check(Ground.SoldierOffPlaceCm < SoldierAtGunToleranceCm,
	      TEXT("soldier_stays_behind_the_turned_trench_gun"), Details);
	Check(Ground.SoldierFacingOffGunDegrees < SoldierFacesGunDegrees,
	      TEXT("soldier_looks_along_the_trench_gun_not_at_his_own_rifle_s_target"),
	      FString::Printf(TEXT("%s soldier_facing_off_gun=%.0f own_rifle_picked_side_enemy=%d"), *Details,
	                      Ground.SoldierFacingOffGunDegrees, Ground.bOwnWeaponPickedSideEnemy ? 1 : 0));
	CheckGunKeepsGroundOrder(Position->GetGun(), Ground.Ground, Ground.SideEnemy.Get());
	KillSquad(M_GroundEngagement.SideEnemy.Get());
	// Bones only move where the mesh is drawn.
	if (GetIsCapturing())
	{
		Check(Ground.DrawnBarrelOffGunDegrees < BarrelFollowsGunDegrees,
		      TEXT("drawn_barrel_turns_with_the_gun"), Details);
	}
	Squad->StopCommand();
	Check(not Position->GetHasAttackGroundOrder(), TEXT("stop_command_clears_the_trench_gun_ground_order"));
	constexpr float OutOfReachDistanceCm = 10500.0f;
	const FVector Pivot = Position->GetSlot().PivotLocation;
	FVector FarGround = Pivot + (M_SquadHome - Pivot).GetSafeNormal2D() * OutOfReachDistanceCm;
	if (not TrenchPositionTestHelpers::TryProjectToNavigation(*GetWorld(), FarGround, FarGround) ||
		Position->GetCanGunReachLocation(FarGround))
	{
		Check(false, TEXT("ground_beyond_the_panzerschreck"));
		Finish();
		return;
	}
	M_GroundEngagement.Operator = Position->GetOperator();
	Check(Squad->AttackGround(FarGround, true) == ECommandQueueError::NoError,
	      TEXT("operator_squad_accepts_attack_ground_beyond_the_gun"));
	EnterStep(ETrenchPositionCrewTestStep::AttackingGroundOutOfReach);
}

void UTrenchPositionCrewTestSubsystem::TickAttackingGroundOutOfReach()
{
	using namespace TrenchPositionCrewTestPrivate;
	const ARTSTrenchModification* Position = M_Position.Get();
	const ASquadUnit* FormerOperator = M_GroundEngagement.Operator.Get();
	const AInfantryWeaponMaster* OwnWeapon = IsValid(FormerOperator) ? FormerOperator->GetInfantryWeapon() : nullptr;
	const bool bLetGo = IsValid(Position) && not Position->GetIsManned() && IsValid(FormerOperator) &&
		not FormerOperator->GetIsOperatingEmplacement() && IsValid(OwnWeapon) && not OwnWeapon->IsHidden();
	if (not bLetGo && GetStepSeconds() < GroundOutOfReachTimeoutSeconds)
	{
		return;
	}
	Check(bLetGo, TEXT("soldier_lets_the_trench_gun_go_for_ground_beyond_it"),
	      FString::Printf(TEXT("manned=%d operating=%d weapon_shown=%d after=%.1fs"),
	                      IsValid(Position) && Position->GetIsManned() ? 1 : 0,
	                      IsValid(FormerOperator) && FormerOperator->GetIsOperatingEmplacement() ? 1 : 0,
	                      IsValid(OwnWeapon) && not OwnWeapon->IsHidden() ? 1 : 0, GetStepSeconds()));
	if (ASquadController* Squad = M_Squad.Get())
	{
		Squad->StopCommand();
	}
	StartDistantAttackStep();
}

void UTrenchPositionCrewTestSubsystem::StartDistantAttackStep()
{
	if (not RefitOccupiedPiece(EBuildingExpansionType::BTX_GerTrenchMG42))
	{
		Check(false, TEXT("refit_panzerschreck_to_mg42"));
		Finish();
		return;
	}
	// The squad walked off after the ground beyond the Panzerschreck; it comes back to the gun.
	Check(OrderSquadTo(M_Position->GetSlot().PivotLocation), TEXT("squad_called_back_to_the_gun"));
	constexpr float AttackDistanceCm = 10500.0f;
	const FVector AttackDirection = (M_SquadHome - M_Position->GetActorLocation()).GetSafeNormal2D();
	FVector EnemyGround = M_Position->GetActorLocation() + AttackDirection * AttackDistanceCm;
	UClass* EnemyClass = LoadClass<ASquadController>(nullptr, TrenchPositionCrewTestPrivate::EnemySquadClassPath);
	if (not EnemyClass || not TrenchPositionTestHelpers::TryProjectToNavigation(*GetWorld(), EnemyGround, EnemyGround))
	{
		Check(false, TEXT("distant_attack_target_has_walkable_ground"));
		Finish();
		return;
	}
	M_Enemy = Cast<ASquadController>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*GetWorld(), EnemyClass, FTransform(EnemyGround), RTSPlayers::FirstAIPlayer));
	EnterStep(ETrenchPositionCrewTestStep::WaitingForAttackTarget);
}

void UTrenchPositionCrewTestSubsystem::TickWaitingForAttackTarget()
{
	// The map's other soldiers shoot at him too. A target that dies or goes out of sight ends the attack order at
	// once, and then nobody has a reason to leave the gun.
	MakeSquadTough(M_Enemy.Get());
	if (not M_Enemy.IsValid() || not M_Position.IsValid() || not M_Squad.IsValid() ||
		not M_Position->GetIsManned() || M_Enemy->GetSquadUnitsChecked().IsEmpty() ||
		M_Enemy->GetSquadUnitsChecked()[0]->IsHidden())
	{
		if (GetStepSeconds() > TrenchPositionCrewTestPrivate::OperatorTimeoutSeconds)
		{
			Check(false, TEXT("manned_position_and_distant_enemy_ready_for_attack_order"));
			Finish();
		}
		return;
	}
	ASquadUnit* Target = M_Enemy->GetSquadUnitsChecked()[0];
	M_DistantTarget = Target;
	M_LastLeaveLogSeconds = -1.0f;
	Check(M_Squad->AttackActor(Target, true) == ECommandQueueError::NoError,
	      TEXT("operator_squad_accepts_distant_attack_order"));
	EnterStep(ETrenchPositionCrewTestStep::WaitingForSquadToLeave);
}

void UTrenchPositionCrewTestSubsystem::LogSquadLeaving()
{
	constexpr float LogSeconds = 1.0f;
	const ASquadUnit* Target = M_DistantTarget.Get();
	const UHealthComponent* TargetHealth = IsValid(Target) ? Target->GetHealthComponent() : nullptr;
	ASquadController* Squad = M_Squad.Get();
	// Also on every change: the order can end within a few frames, between two timed lines.
	const FString State = FString::Printf(
		TEXT("target_valid=%d target_hidden=%d squad_command=%s"), IsValid(Target) ? 1 : 0,
		IsValid(Target) && Target->IsHidden() ? 1 : 0,
		IsValid(Squad) ? *UEnum::GetValueAsString(Squad->GetActiveCommandID()) : TEXT("no squad"));
	const bool bLoggedRecently = M_LastLeaveLogSeconds >= 0.0f &&
		GetStepSeconds() - M_LastLeaveLogSeconds < LogSeconds;
	if (bLoggedRecently && State == M_LastLeaveLogState)
	{
		return;
	}
	M_LastLeaveLogSeconds = GetStepSeconds();
	M_LastLeaveLogState = State;
	FString Soldiers;
	if (IsValid(Squad))
	{
		for (const ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
		{
			const AInfantryWeaponMaster* Weapon = Soldier->GetInfantryWeapon();
			Soldiers += FString::Printf(TEXT(" %s:%s:%.0fcm:weapon_target=%s"), *Soldier->GetName(),
			                            *UEnum::GetValueAsString(Soldier->GetActiveCommand()),
			                            FVector::Dist2D(Soldier->GetActorLocation(), M_Position->GetSlot().PivotLocation),
			                            IsValid(Weapon) ? *GetNameSafe(Weapon->GetCurrentTargetActor()) : TEXT("no weapon"));
		}
	}
	UE_LOG(LogRTSTrenchPositionCrewTest, Display,
	       TEXT("RTS_TRENCH_POSITION_CREW_TEST leaving t=%.2f %s target_health=%.0f soldiers=%s"), GetStepSeconds(),
	       *State, IsValid(TargetHealth) ? TargetHealth->GetCurrentHealth() : 0.0f, *Soldiers);
}

void UTrenchPositionCrewTestSubsystem::TickWaitingForSquadToLeave()
{
	using namespace TrenchPositionCrewTestPrivate;
	const ARTSTrenchModification* Position = M_Position.Get();
	ASquadController* Squad = M_Squad.Get();
	if (not IsValid(Position))
	{
		Finish();
		return;
	}
	LogSquadLeaving();
	bool bSquadGone = true;
	if (IsValid(Squad))
	{
		for (const ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
		{
			bSquadGone &= FVector::Dist2D(Soldier->GetActorLocation(), Position->GetSlot().PivotLocation) >
				SquadGoneDistanceCm;
		}
	}
	if ((Position->GetIsManned() || not bSquadGone) && GetStepSeconds() < SquadLeaveTimeoutSeconds)
	{
		return;
	}
	Check(not Position->GetIsManned() && bSquadGone, TEXT("gun_is_unmanned_once_the_squad_has_left"),
	      FString::Printf(TEXT("manned=%d squad_gone=%d after=%.1fs"), Position->GetIsManned() ? 1 : 0,
	                      bSquadGone ? 1 : 0, GetStepSeconds()));
	if (bSquadGone)
	{
		CheckSoldiersKeepAttackOrder(Squad, M_DistantTarget.Get(), M_Enemy.Get());
	}
	// Nobody comes back for the gun when the enemy shows up: not this squad, nor another one in a trench nearby.
	KillPlayerSoldiersNearGun(nullptr);
	// A fresh enemy on the spot the manned gun fought the first one on.
	UClass* EnemyClass = LoadClass<ASquadController>(nullptr, EnemySquadClassPath);
	M_FreshEnemy = IsValid(EnemyClass)
		? Cast<ASquadController>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			*GetWorld(), EnemyClass, FTransform(M_EnemyLocation), RTSPlayers::FirstAIPlayer))
		: nullptr;
	Check(M_FreshEnemy.IsValid(), TEXT("fresh_enemy_for_the_unmanned_gun"));
	M_UnmannedShotsWhenSquadLeft = Position->MapTest_GetUnmannedShotsFired();
	EnterStep(ETrenchPositionCrewTestStep::CheckingSilence);
}

void UTrenchPositionCrewTestSubsystem::TickCheckingSilence(const float DeltaTime)
{
	using namespace TrenchPositionCrewTestPrivate;
	const ARTSTrenchModification* Position = M_Position.Get();
	const ACPPTurretsMaster* Gun = IsValid(Position) ? Position->GetGun() : nullptr;
	ASquadController* FreshEnemy = M_FreshEnemy.Get();
	if (not IsValid(Gun) || not IsValid(FreshEnemy))
	{
		Check(false, TEXT("unmanned_gun_neither_aims_nor_fires"), TEXT("the gun or its enemy is gone"));
		EnterStep(ETrenchPositionCrewTestStep::Done);
		return;
	}
	MakeSquadTough(FreshEnemy);
	// Another squad of the map may take the spot under fire and work the gun; only the unmanned gun must stay silent.
	if (not Position->GetIsManned())
	{
		M_UnmannedSecondsWithEnemy += FreshEnemy->GetSquadUnitsChecked().IsEmpty() ? 0.0f : DeltaTime;
		M_UnmannedTargetTicks += IsValid(Gun->GetCurrentTargetActor()) ? 1 : 0;
	}
	if (GetStepSeconds() < SilenceSeconds)
	{
		return;
	}
	const int32 UnmannedShots = Position->MapTest_GetUnmannedShotsFired() - M_UnmannedShotsWhenSquadLeft;
	Check(UnmannedShots == 0 && M_UnmannedTargetTicks == 0 &&
	      M_UnmannedSecondsWithEnemy >= MinimumUnmannedSecondsWithEnemy,
	      TEXT("unmanned_gun_neither_aims_nor_fires"),
	      FString::Printf(TEXT("unmanned_shots=%d ticks_with_target=%d unmanned_with_enemy=%.1fs operator_at_end=%s"),
	                      UnmannedShots, M_UnmannedTargetTicks, M_UnmannedSecondsWithEnemy,
	                      *GetNameSafe(Position->GetOperator())));
	EnterStep(ETrenchPositionCrewTestStep::Done);
}
#endif
