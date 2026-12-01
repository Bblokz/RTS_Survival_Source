// Copyright (C) Bas Blokzijl - All rights reserved.

#include "GrenadeThrowPreviewTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Components/SceneCaptureComponent2D.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderDeveloperSettings.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerAimAbilitiy/PlayerAimAbility.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/GrenadeComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/Tests/GrenadeTestHelpers.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSGrenadePreviewTest, Log, All);

namespace GrenadeThrowPreviewTestPrivate
{
	const TCHAR* const ValidateSwitch = TEXT("GrenadeThrowPreviewValidate");
	const TCHAR* const DirectorySwitch = TEXT("GrenadeThrowPreviewDir=");
	const TCHAR* const LocationSwitch = TEXT("GrenadeThrowPreviewAt=");

	// A player squad known to carry a grenade component (the molotov).
	const TCHAR* const GrenadeSquadClassPath = TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");
	constexpr uint8 PlayerIndex = 1;
	const FVector NavSearchExtent(20000.f, 20000.f, 5000.f);

	constexpr double HudBuildSeconds = 5.0;
	constexpr double MaxStartSeconds = 60.0;
	constexpr float MaxSquadLoadSeconds = 60.f;
	constexpr int32 MinLivingSoldiers = 2;
	constexpr float SquadSettleSeconds = 3.f;
	// Longer than the preview's replan throttle, so the next aim is planned afresh.
	constexpr float SecondsBetweenAims = 0.5f;
	// Out-of-range target: this far beyond the throw range, straight ahead of the squad.
	constexpr float OutOfRangeExtraDistance = 1500.f;
	constexpr float InRangeFraction = 0.5f;
	constexpr float TargetTraceHeight = 1000.f;
	// Path length allowed beyond the straight walk to the throw spot, for steering around obstacles.
	constexpr float MaxPathDetourFactor = 1.5f;
	// Throw spots lie at the throw range from the target, give or take the soldier spread and navmesh projection.
	constexpr float ThrowSpotTolerance = 350.f;
	// The preview must not order the squad anywhere; soldiers shuffle a little while idle.
	constexpr float MaxSquadDrift = 150.f;
	constexpr float FacingToleranceDegrees = 5.f;
	constexpr float GameFieldOfView = 90.f;
}

bool UGrenadeThrowPreviewTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), GrenadeThrowPreviewTestPrivate::ValidateSwitch);
}

void UGrenadeThrowPreviewTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	M_OutputDirectory = FPaths::ProjectSavedDir() / TEXT("GrenadeThrowPreviewTest");
	FParse::Value(FCommandLine::Get(), GrenadeThrowPreviewTestPrivate::DirectorySwitch, M_OutputDirectory);
	RTSFunctionLibrary::PushModalDialogSuppression();
	bM_IsSuppressingErrorDialogs = true;
	EnterPhase(EGrenadeThrowPreviewTestPhase::WaitingForGameStart);
	UE_LOG(LogRTSGrenadePreviewTest, Display, TEXT("RTS_GRENADE_PREVIEW_TEST started, pictures in %s"),
	       *M_OutputDirectory);
}

void UGrenadeThrowPreviewTestSubsystem::Deinitialize()
{
	if (bM_IsSuppressingErrorDialogs)
	{
		RTSFunctionLibrary::PopModalDialogSuppression();
		bM_IsSuppressingErrorDialogs = false;
	}
	Super::Deinitialize();
}

void UGrenadeThrowPreviewTestSubsystem::Tick(float DeltaTime)
{
	if (M_Phase == EGrenadeThrowPreviewTestPhase::Inactive || M_Phase == EGrenadeThrowPreviewTestPhase::Done)
	{
		return;
	}
	if (M_Phase != EGrenadeThrowPreviewTestPhase::WaitingForGameStart)
	{
		FGrenadeTestHelpers::KeepGameRunning(*GetWorld(), M_PlayerController.Get());
	}
	switch (M_Phase)
	{
	case EGrenadeThrowPreviewTestPhase::WaitingForGameStart:
		TickWaitingForGameStart();
		break;
	case EGrenadeThrowPreviewTestPhase::WaitingForSquad:
		TickWaitingForSquad();
		break;
	case EGrenadeThrowPreviewTestPhase::AimingInRange:
		TickAimingInRange();
		break;
	case EGrenadeThrowPreviewTestPhase::AimingOutOfRange:
		TickAimingOutOfRange();
		break;
	default:
		break;
	}
}

TStatId UGrenadeThrowPreviewTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGrenadeThrowPreviewTestSubsystem, STATGROUP_Tickables);
}

void UGrenadeThrowPreviewTestSubsystem::EnterPhase(const EGrenadeThrowPreviewTestPhase NewPhase)
{
	M_Phase = NewPhase;
	M_PhaseStartGameSeconds = IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() : 0.f;
	M_PhaseStartRealSeconds = FPlatformTime::Seconds();
}

float UGrenadeThrowPreviewTestSubsystem::GetGameSecondsInPhase() const
{
	return IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() - M_PhaseStartGameSeconds : 0.f;
}

void UGrenadeThrowPreviewTestSubsystem::Check(const bool bCondition, const TCHAR* Description, const FString& Details)
{
	M_FailedCheckCount += bCondition ? 0 : 1;
	UE_LOG(LogRTSGrenadePreviewTest, Display, TEXT("RTS_GRENADE_PREVIEW_TEST check=%s %s %s"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), Description, *Details);
}

void UGrenadeThrowPreviewTestSubsystem::Finish()
{
	M_Phase = EGrenadeThrowPreviewTestPhase::Done;
	UE_LOG(LogRTSGrenadePreviewTest, Display, TEXT("RTS_GRENADE_PREVIEW_TEST RESULT %s failed_checks=%d"),
	       M_FailedCheckCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_FailedCheckCount);
	FPlatformMisc::RequestExit(false, TEXT("GrenadeThrowPreviewTest"));
}

void UGrenadeThrowPreviewTestSubsystem::TickWaitingForGameStart()
{
	using namespace GrenadeThrowPreviewTestPrivate;
	const double RealSecondsInPhase = FPlatformTime::Seconds() - M_PhaseStartRealSeconds;
	if (RealSecondsInPhase > MaxStartSeconds)
	{
		Check(false, TEXT("the game started on a spot with navmesh"));
		Finish();
		return;
	}
	if (RealSecondsInPhase < HudBuildSeconds || not FGrenadeTestHelpers::TryStartGame(*GetWorld(), M_PlayerController))
	{
		return;
	}
	if (not FGrenadeTestHelpers::FindTestSpot(*GetWorld(), LocationSwitch, M_TestLocation) ||
		not FGrenadeTestHelpers::ProjectOntoNavMesh(*GetWorld(), M_TestLocation, NavSearchExtent))
	{
		return;
	}
	ASceneCapture2D* Capture = nullptr;
	UTextureRenderTarget2D* RenderTarget = nullptr;
	if (not FGrenadeTestHelpers::CreateCaptureCamera(*GetWorld(), GameFieldOfView, Capture, RenderTarget))
	{
		Check(false, TEXT("test camera"));
		Finish();
		return;
	}
	M_Capture = Capture;
	M_RenderTarget = RenderTarget;
	M_Squad = Cast<ASquadController>(FGrenadeTestHelpers::SpawnUnitForPlayer(
		*GetWorld(), GrenadeSquadClassPath, FTransform(M_TestLocation), PlayerIndex));
	for (TActorIterator<APlayerAimAbility> It(GetWorld()); It; ++It)
	{
		M_AimAbility = *It;
		break;
	}
	if (not M_Squad.IsValid() || not M_AimAbility.IsValid())
	{
		Check(false, TEXT("grenade squad and aim ability actor exist"));
		Finish();
		return;
	}
	EnterPhase(EGrenadeThrowPreviewTestPhase::WaitingForSquad);
}

void UGrenadeThrowPreviewTestSubsystem::TickWaitingForSquad()
{
	using namespace GrenadeThrowPreviewTestPrivate;
	const bool bIsSquadReady = M_Squad.IsValid() && M_Squad->GetIsSquadFullyLoadedAndInitialized() &&
		FGrenadeTestHelpers::GetLivingSoldierCount(*M_Squad) >= MinLivingSoldiers;
	if (not bIsSquadReady || GetGameSecondsInPhase() < SquadSettleSeconds)
	{
		if (GetGameSecondsInPhase() > MaxSquadLoadSeconds)
		{
			Check(false, TEXT("the squad loaded its soldiers"));
			Finish();
		}
		return;
	}
	if (not StartGrenadeAim())
	{
		Finish();
		return;
	}
	EnterPhase(EGrenadeThrowPreviewTestPhase::AimingInRange);
}

bool UGrenadeThrowPreviewTestSubsystem::StartGrenadeAim()
{
	using namespace GrenadeThrowPreviewTestPrivate;
	const UGrenadeComponent* GrenadeComponent = M_Squad->FindComponentByClass<UGrenadeComponent>();
	Check(IsValid(GrenadeComponent), TEXT("the squad has a grenade component"));
	if (not IsValid(GrenadeComponent))
	{
		return false;
	}
	M_AimAbility->DetermineShowAimRadiusForAbility(
		EAbilityID::IdThrowGrenade, static_cast<int32>(GrenadeComponent->GetGrenadeAbilityType()), M_Squad.Get());
	M_SquadLocationAtAim = M_Squad->GetActorLocation();
	const FVector InRangeTarget = M_SquadLocationAtAim +
		FVector::ForwardVector * GrenadeComponent->GetThrowRange() * InRangeFraction;
	M_AimAbility->UpdateGrenadeThrowPreview(InRangeTarget, {M_Squad.Get()});
	const FGrenadeThrowPreview& Preview = M_AimAbility->GetGrenadeThrowPreview();
	Check(not Preview.GetIsVisible() && Preview.GetShownThrowerCount() == 0 && Preview.GetShownDashCount() == 0,
	      TEXT("in range: no path and no throwers shown"),
	      FString::Printf(TEXT("visible=%d throwers=%d dashes=%d"), Preview.GetIsVisible(),
	                      Preview.GetShownThrowerCount(), Preview.GetShownDashCount()));
	SavePicture(InRangeTarget, TEXT("InRange"));
	return true;
}

void UGrenadeThrowPreviewTestSubsystem::TickAimingInRange()
{
	using namespace GrenadeThrowPreviewTestPrivate;
	if (GetGameSecondsInPhase() < SecondsBetweenAims || not M_Squad.IsValid() || not M_AimAbility.IsValid())
	{
		return;
	}
	const UGrenadeComponent* GrenadeComponent = M_Squad->FindComponentByClass<UGrenadeComponent>();
	// Dropped to the ground right below: a navmesh search this wide may snap to a far-away polygon.
	M_OutOfRangeTarget = M_SquadLocationAtAim + FVector::UpVector * TargetTraceHeight +
		FVector::ForwardVector * (GrenadeComponent->GetThrowRange() + OutOfRangeExtraDistance);
	Check(FGrenadeTestHelpers::DropToGround(*GetWorld(), M_OutOfRangeTarget), TEXT("out of range target on ground"),
	      M_OutOfRangeTarget.ToCompactString());
	M_AimAbility->UpdateGrenadeThrowPreview(M_OutOfRangeTarget, {M_Squad.Get()});
	CheckOutOfRangePreview();
	LogPlannedPath();
	// All pictures in this frame: from the next tick on, the player controller drives the preview with its own
	// selection, which is empty in this test, and so hides it.
	SavePicture((M_SquadLocationAtAim + M_OutOfRangeTarget) * 0.5f, TEXT("OutOfRange"));
	FTransform FirstThrower;
	if (M_AimAbility->GetGrenadeThrowPreview().TryGetShownThrowerTransform(0, FirstThrower))
	{
		SpawnReferenceStance(FirstThrower);
		SaveClosePicture(FirstThrower.GetLocation(), TEXT("ThrowersClose"));
	}
	EnterPhase(EGrenadeThrowPreviewTestPhase::AimingOutOfRange);
}

void UGrenadeThrowPreviewTestSubsystem::SpawnReferenceStance(const FTransform& ThrowerTransform)
{
	// The move preview's no-cover ghost beside the thrower, so the picture shows whether both read alike.
	constexpr float SideOffset = 200.f;
	UStaticMesh* NoCoverMesh = URTSCoverFinderDeveloperSettings::Get()->M_PreviewStanceNoCover.LoadSynchronous();
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector ReferenceLocation = ThrowerTransform.GetLocation() + FVector::LeftVector * SideOffset;
	AStaticMeshActor* Reference = GetWorld()->SpawnActor<AStaticMeshActor>(
		ReferenceLocation, ThrowerTransform.Rotator(), SpawnParameters);
	if (not IsValid(Reference) || not IsValid(NoCoverMesh))
	{
		Check(false, TEXT("reference no-cover stance for the picture"));
		return;
	}
	Reference->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
	Reference->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Reference->GetStaticMeshComponent()->SetStaticMesh(NoCoverMesh);
}

void UGrenadeThrowPreviewTestSubsystem::LogPlannedPath()
{
	const UGrenadeComponent* GrenadeComponent = M_Squad->FindComponentByClass<UGrenadeComponent>();
	FGrenadeThrowPreviewSquad PlannedSquad;
	GrenadeThrowPreviewPlanning::TryPlanSquad(*M_Squad, GrenadeComponent->GetGrenadeAbilityType(), M_OutOfRangeTarget,
	                                          PlannedSquad);
	float PathLength = 0.f;
	for (int32 PointIndex = 0; PointIndex < PlannedSquad.PathPoints.Num(); ++PointIndex)
	{
		PathLength += PointIndex > 0
			              ? FVector::Dist(PlannedSquad.PathPoints[PointIndex - 1], PlannedSquad.PathPoints[PointIndex])
			              : 0.f;
		UE_LOG(LogRTSGrenadePreviewTest, Display, TEXT("RTS_GRENADE_PREVIEW_TEST path point %d %s"), PointIndex,
		       *PlannedSquad.PathPoints[PointIndex].ToCompactString());
	}
	UE_LOG(LogRTSGrenadePreviewTest, Display,
	       TEXT("RTS_GRENADE_PREVIEW_TEST squad %s target %s path length %.0f"),
	       *M_Squad->GetActorLocation().ToCompactString(), *M_OutOfRangeTarget.ToCompactString(), PathLength);
	const float StraightWalk = FVector::Dist2D(M_SquadLocationAtAim, M_OutOfRangeTarget) -
		GrenadeComponent->GetThrowRange();
	Check(PathLength > 0.f && PathLength < StraightWalk * GrenadeThrowPreviewTestPrivate::MaxPathDetourFactor,
	      TEXT("the path leads from the squad to the throw spot"),
	      FString::Printf(TEXT("path %.0f, straight walk %.0f"), PathLength, StraightWalk));
	for (ASquadUnit* Soldier : M_Squad->GetSquadUnitsChecked())
	{
		UE_LOG(LogRTSGrenadePreviewTest, Display, TEXT("RTS_GRENADE_PREVIEW_TEST soldier at %s"),
		       *Soldier->GetActorLocation().ToCompactString());
	}
}

void UGrenadeThrowPreviewTestSubsystem::CheckOutOfRangePreview()
{
	using namespace GrenadeThrowPreviewTestPrivate;
	const UGrenadeComponent* GrenadeComponent = M_Squad->FindComponentByClass<UGrenadeComponent>();
	const FGrenadeThrowPreview& Preview = M_AimAbility->GetGrenadeThrowPreview();
	const int32 ExpectedThrowers = FMath::Min(GrenadeComponent->GetSquadUnitsThrowing(),
	                                          FGrenadeTestHelpers::GetLivingSoldierCount(*M_Squad));
	Check(Preview.GetIsVisible() && Preview.GetShownDashCount() > 0, TEXT("out of range: dashed path shown"),
	      FString::Printf(TEXT("dashes=%d"), Preview.GetShownDashCount()));
	Check(Preview.GetShownThrowerCount() == ExpectedThrowers, TEXT("out of range: one throw pose per thrower"),
	      FString::Printf(TEXT("shown=%d expected=%d"), Preview.GetShownThrowerCount(), ExpectedThrowers));
	const float ThrowRange = GrenadeComponent->GetThrowRange();
	for (int32 ThrowerIndex = 0; ThrowerIndex < Preview.GetShownThrowerCount(); ++ThrowerIndex)
	{
		FTransform ThrowerTransform;
		Preview.TryGetShownThrowerTransform(ThrowerIndex, ThrowerTransform);
		const float DistanceToTarget = FVector::Dist2D(ThrowerTransform.GetLocation(), M_OutOfRangeTarget);
		Check(FMath::Abs(DistanceToTarget - ThrowRange) < ThrowSpotTolerance, TEXT("thrower stands at throw range"),
		      FString::Printf(TEXT("thrower %d at %s, %.0f from target, range %.0f"), ThrowerIndex,
		                      *ThrowerTransform.GetLocation().ToCompactString(), DistanceToTarget, ThrowRange));
		// The pose mesh looks along its Y axis, so its yaw is the yaw to the target plus the stance yaw offset.
		const float YawToTarget = (M_OutOfRangeTarget - ThrowerTransform.GetLocation()).Rotation().Yaw;
		const float ExpectedYaw = YawToTarget + URTSCoverFinderDeveloperSettings::Get()->M_PreviewStanceYawOffsetDegrees;
		const float YawError = FMath::Abs(FMath::FindDeltaAngleDegrees(ThrowerTransform.Rotator().Yaw, ExpectedYaw));
		Check(YawError < FacingToleranceDegrees, TEXT("thrower faces the target"),
		      FString::Printf(TEXT("yaw error %.1f"), YawError));
	}
}

void UGrenadeThrowPreviewTestSubsystem::TickAimingOutOfRange()
{
	using namespace GrenadeThrowPreviewTestPrivate;
	if (not M_Squad.IsValid() || not M_AimAbility.IsValid())
	{
		return;
	}
	if (GetGameSecondsInPhase() < SecondsBetweenAims)
	{
		return;
	}
	const float SquadDrift = FVector::Dist2D(M_Squad->GetActorLocation(), M_SquadLocationAtAim);
	Check(SquadDrift < MaxSquadDrift, TEXT("previewing did not order the squad to move"),
	      FString::Printf(TEXT("drift %.0f"), SquadDrift));
	// The player controller hid the preview with its own, empty selection; show it again before ending the aim.
	M_AimAbility->UpdateGrenadeThrowPreview(M_OutOfRangeTarget, {M_Squad.Get()});
	const FGrenadeThrowPreview& Preview = M_AimAbility->GetGrenadeThrowPreview();
	Check(Preview.GetIsVisible() && Preview.GetShownThrowerCount() > 0, TEXT("preview shown again before ending the aim"));
	M_AimAbility->HideRadius();
	Check(not Preview.GetIsVisible() && Preview.GetShownDashCount() == 0 && Preview.GetShownThrowerCount() == 0,
	      TEXT("ending the aim hides the preview"));
	Finish();
}

void UGrenadeThrowPreviewTestSubsystem::SavePicture(const FVector& LookAt, const FString& Label)
{
	if (not M_Capture.IsValid() || not IsValid(M_RenderTarget))
	{
		return;
	}
	FGrenadeTestHelpers::AimLikeGameCamera(*M_Capture, LookAt);
	// Rendered now rather than with the next frame: world timers stop while the game pauses itself.
	M_Capture->GetCaptureComponent2D()->CaptureScene();
	FGrenadeTestHelpers::SaveCapture(*GetWorld(), *M_RenderTarget, M_OutputDirectory, Label + TEXT(".png"));
}

void UGrenadeThrowPreviewTestSubsystem::SaveClosePicture(const FVector& LookAt, const FString& Label)
{
	using namespace GrenadeThrowPreviewTestPrivate;
	if (not M_Capture.IsValid() || not IsValid(M_RenderTarget))
	{
		return;
	}
	// From behind and beside the thrower, so the cocked arm and the target direction both read.
	const FRotator CloseRotation(-30.f, 45.f, 0.f);
	constexpr float CloseDistance = 900.f;
	constexpr float LookAtHeightAboveFeet = 100.f;
	const FVector CloseLookAt = LookAt + FVector::UpVector * LookAtHeightAboveFeet;
	M_Capture->SetActorLocationAndRotation(CloseLookAt - CloseRotation.Vector() * CloseDistance, CloseRotation);
	M_Capture->GetCaptureComponent2D()->CaptureScene();
	FGrenadeTestHelpers::SaveCapture(*GetWorld(), *M_RenderTarget, M_OutputDirectory, Label + TEXT(".png"));
}

#else

bool UGrenadeThrowPreviewTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UGrenadeThrowPreviewTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
}

void UGrenadeThrowPreviewTestSubsystem::Deinitialize()
{
	Super::Deinitialize();
}

void UGrenadeThrowPreviewTestSubsystem::Tick(float DeltaTime)
{
}

TStatId UGrenadeThrowPreviewTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGrenadeThrowPreviewTestSubsystem, STATGROUP_Tickables);
}

#endif
