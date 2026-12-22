// Copyright (C) Bas Blokzijl - All rights reserved.

#include "EnemySupplyPointResponse.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"

#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyFormationController/EnemyFormationController.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackRoute/EnemyAttackRoute.h"
#include "RTS_Survival/Enemy/EnemyWaves/WaveSpawner/EnemyWaveSpawner.h"
#include "RTS_Survival/Enemy/Fallback/EnemyFallbackSubsystem.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementShapesComponent.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/PortraitManager/PortraitManager.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/SupplyPoints/SupplyPointTypes.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

namespace EnemySupplyPointResponseConstants
{
	constexpr float WaitForEnemyAISeconds = 0.5f;

	// Spread spots: golden-angle spiral between these fractions of the hold radius.
	constexpr float GoldenAngleDegrees = 137.50776f;
	constexpr float GoldenRatioFraction = 0.6180339f;
	constexpr float MinSpotRadiusFraction = 0.25f;
	constexpr float MaxSpotRadiusFraction = 0.8f;
	// A spot the navmesh moved outside the hold radius is pulled in to this fraction and projected again.
	constexpr float PulledInSpotRadiusFraction = 0.5f;

	// Legs of a long walk to the point; more would not fit the command queue next to other orders.
	constexpr int32 MaxRouteLegs = 8;

	// Editor drawing.
	const FColor PlacementColor(255, 135, 20);
	constexpr float EditorDashSize = 150.f;
	constexpr float HoldRingThickness = 4.f;
	constexpr float CaptureRingThickness = 1.5f;
	constexpr float CaptureRingBrightness = 0.55f;
	constexpr float SpawnerLinkBrightness = 0.6f;
	constexpr float PathLiftZ = 60.f;
}

AEnemySupplyPointResponse::AEnemySupplyPointResponse()
{
#if WITH_EDITORONLY_DATA
	struct FConstructorStatics
	{
		ConstructorHelpers::FObjectFinderOptional<UTexture2D> Sprite;

		FConstructorStatics()
			: Sprite(TEXT("/Engine/EditorResources/S_NavP"))
		{
		}
	};
	static FConstructorStatics ConstructorStatics;
	M_ResponseSprite = ConstructorStatics.Sprite.Get();
#endif
}

void AEnemySupplyPointResponse::BeginPlay()
{
	Super::BeginPlay();
	if (not IsValid(SupplyPoint))
	{
		RTSFunctionLibrary::ReportError("Supply point response " + GetName() +
			" has no supply point set; it does nothing.");
		return;
	}
	const FString Problem = GetConfigurationProblem();
	if (not Problem.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("Supply point response %s: %s"), *GetName(), *Problem);
	}
	SupplyPoint->OnSupplyPointOwnerChanged.AddUObject(this, &AEnemySupplyPointResponse::OnSupplyPointOwnerChanged);
	WaitForEnemyAI(EnemySupplyPointResponseConstants::WaitForEnemyAISeconds);
}

void AEnemySupplyPointResponse::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(SupplyPoint))
	{
		SupplyPoint->OnSupplyPointOwnerChanged.RemoveAll(this);
	}
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_HoldTimerHandle);
		World->GetTimerManager().ClearTimer(M_LineTimerHandle);
	}
	M_Holders.Empty();
	Super::EndPlay(EndPlayReason);
}

void AEnemySupplyPointResponse::OnEnemyAIReady(AEnemyController* EnemyController, const ERTSGameDifficulty Difficulty)
{
	M_EnemyController = EnemyController;
	if (not bM_IsResponsePending)
	{
		return;
	}
	bM_IsResponsePending = false;
	StartResponse();
}

// ------------------------------------------------------------------
// Response
// ------------------------------------------------------------------

void AEnemySupplyPointResponse::OnSupplyPointOwnerChanged(ASupplyPoint* ChangedSupplyPoint, const uint8 PreviousOwner)
{
	// Only a hostile takeover consumes the first response.
	if (ChangedSupplyPoint != SupplyPoint || not IsValid(ChangedSupplyPoint))
	{
		return;
	}
	const uint8 CapturingOwner = ChangedSupplyPoint->GetOwningPlayer();
	if (FRTSPlayers::HasMatchRoles() ? not FRTSPlayers::AreHostile(GetEnemyPlayer(), CapturingOwner)
		: not FRTSPlayers::IsHumanPlayer(CapturingOwner))
	{
		return;
	}
	if (bOnlyFirstCapture && bM_HasSeenPlayerCapture)
	{
		return;
	}
	// Set before any work, so nothing the response triggers can answer the same capture twice.
	bM_HasSeenPlayerCapture = true;
	if (not M_EnemyController.IsValid())
	{
		bM_IsResponsePending = true;
		return;
	}
	StartResponse();
}

bool AEnemySupplyPointResponse::ForceResponse()
{
	bM_HasSeenPlayerCapture = true;
	return StartResponse();
}

bool AEnemySupplyPointResponse::StartResponse()
{
	if (not IsValid(SupplyPoint))
	{
		RTSFunctionLibrary::ReportError("Supply point response " + GetName() +
			" cannot respond: its supply point is gone.");
		return false;
	}
	AEnemyWaveSpawner* Spawner = PickNearestSpawner();
	if (not IsValid(Spawner))
	{
		// Every candidate patrol is dead, fleeing or already sent at the player: no response and no line.
		UE_LOG(LogTemp, Display, TEXT("SUPPLY_RESPONSE %s: no patrol available for %s; nobody is sent."),
		       *GetName(), *SupplyPoint->GetName());
		return false;
	}
	const TArray<AActor*> ReleasedUnits = Spawner->ReleaseLivingUnitsForExternalControl();
	if (ReleasedUnits.IsEmpty())
	{
		return false;
	}
	M_HoldCentre = SupplyPoint->GetActorLocation();
	M_HoldRadius = GetHoldRadius();
	AddHoldersAndOrder(ReleasedUnits);
	bM_HasResponded = true;
	StartHoldTimer();
	ScheduleCheckOutLine();
	UE_LOG(LogTemp, Display, TEXT("SUPPLY_RESPONSE %s: %d unit(s) of %s sent to hold %s (radius %.0f)."),
	       *GetName(), ReleasedUnits.Num(), *Spawner->GetSpawnerId().ToString(), *SupplyPoint->GetName(),
	       M_HoldRadius);
	return true;
}

TArray<AEnemyWaveSpawner*> AEnemySupplyPointResponse::GetCandidateSpawners() const
{
	TArray<AEnemyWaveSpawner*> Candidates;
	for (AEnemyWaveSpawner* Spawner : PatrolSpawners)
	{
		if (IsValid(Spawner))
		{
			Candidates.AddUnique(Spawner);
		}
	}
	for (const FName& SpawnerId : PatrolSpawnerIds)
	{
		if (SpawnerId.IsNone())
		{
			continue;
		}
		// Reports an error when the ID matches no spawner in the map.
		AEnemyWaveSpawner* Spawner = AEnemyWaveSpawner::FindEnemyWaveSpawner(this, SpawnerId);
		if (IsValid(Spawner))
		{
			Candidates.AddUnique(Spawner);
		}
	}
	return Candidates;
}

AEnemyWaveSpawner* AEnemySupplyPointResponse::PickNearestSpawner() const
{
	if (not IsValid(SupplyPoint))
	{
		return nullptr;
	}
	const FVector PointLocation = SupplyPoint->GetActorLocation();
	AEnemyWaveSpawner* Nearest = nullptr;
	double NearestDistanceSquared = TNumericLimits<double>::Max();
	for (AEnemyWaveSpawner* Spawner : GetCandidateSpawners())
	{
		if (bIgnorePatrolsSentToAttack && Spawner->GetArePatrolsSentToAttack())
		{
			continue;
		}
		const TArray<AActor*> AvailableUnits = Spawner->GetUnitsAvailableForRelease();
		if (AvailableUnits.IsEmpty())
		{
			continue;
		}
		FVector LocationSum = FVector::ZeroVector;
		for (AActor* Unit : AvailableUnits)
		{
			LocationSum += GetUnitLocation(Unit);
		}
		const FVector GroupCentre = LocationSum / AvailableUnits.Num();
		const double DistanceSquared = FVector::DistSquared2D(GroupCentre, PointLocation);
		if (DistanceSquared < NearestDistanceSquared)
		{
			NearestDistanceSquared = DistanceSquared;
			Nearest = Spawner;
		}
	}
	return Nearest;
}

void AEnemySupplyPointResponse::AddHoldersAndOrder(const TArray<AActor*>& Units)
{
	for (AActor* Unit : Units)
	{
		if (not RTSFunctionLibrary::RTSIsValid(Unit))
		{
			continue;
		}
		FEnemySupplyPointHolder& Holder = M_Holders.AddDefaulted_GetRef();
		Holder.Unit = Unit;
		Holder.HoldSpot = BuildHoldSpot(M_NextHoldSpotIndex++);
		OrderUnitToSpot(Unit, Holder.HoldSpot);
	}
}

FVector AEnemySupplyPointResponse::BuildHoldSpot(const int32 SpotIndex) const
{
	using namespace EnemySupplyPointResponseConstants;
	// Golden-angle spiral: any number of spots spreads evenly and later spots keep filling the gaps.
	const float AngleRadians = FMath::DegreesToRadians(FMath::Fmod(SpotIndex * GoldenAngleDegrees, 360.f));
	const float RadiusAlpha = FMath::Frac(SpotIndex * GoldenRatioFraction);
	const float SpotRadius = M_HoldRadius * FMath::Lerp(MinSpotRadiusFraction, MaxSpotRadiusFraction, RadiusAlpha);
	const FVector Offset(FMath::Cos(AngleRadians) * SpotRadius, FMath::Sin(AngleRadians) * SpotRadius, 0.f);
	UWorld* World = GetWorld();
	const FVector Projected = EnemyPlacement::ProjectToNavigationIfPossible(World, M_HoldCentre + Offset);
	if (FVector::Dist2D(Projected, M_HoldCentre) <= M_HoldRadius)
	{
		return Projected;
	}
	// The navmesh moved it out of the radius (a building at the spot): try closer to the point.
	const FVector PulledIn = M_HoldCentre + Offset.GetSafeNormal2D() * M_HoldRadius * PulledInSpotRadiusFraction;
	return EnemyPlacement::ProjectToNavigationIfPossible(World, PulledIn);
}

float AEnemySupplyPointResponse::GetHoldRadius() const
{
	if (not IsValid(SupplyPoint))
	{
		return 0.f;
	}
	return SupplyPoint->GetSupplyPointSettings().CaptureRadius * FMath::Clamp(HoldRadiusFraction, 0.1f, 1.f);
}

void AEnemySupplyPointResponse::OrderUnitToSpot(AActor* Unit, const FVector& HoldSpot) const
{
	using namespace EnemySupplyPointResponseConstants;
	ICommands* Commands = Cast<ICommands>(Unit);
	if (Commands == nullptr || not RTSFunctionLibrary::RTSIsValid(Unit))
	{
		return;
	}
	// Short walks give one point; long ones go in legs so no single path query hits the navmesh search limit.
	constexpr float NoStagingPoint = 0.f;
	TArray<FVector> Route = FEnemyAttackRoute::BuildLeggedRoute(
		this, GetUnitLocation(Unit), HoldSpot, EnemyAttackRouteConstants::DefaultMaxLegLength, NoStagingPoint);
	if (Route.IsEmpty())
	{
		Route.Add(HoldSpot);
	}
	while (Route.Num() > MaxRouteLegs)
	{
		// Keep the spot itself (the last point); drop the earliest legs.
		Route.RemoveAt(0);
	}
	const FVector FacingDirection = HoldSpot - M_HoldCentre;
	const FRotator FinishRotation = FacingDirection.IsNearlyZero()
		                                ? Unit->GetActorRotation()
		                                : FRotator(0.f, FacingDirection.Rotation().Yaw, 0.f);
	for (int32 LegIndex = 0; LegIndex < Route.Num(); ++LegIndex)
	{
		// The first leg clears whatever the unit was doing; the rest queue behind it.
		const bool bSetUnitToIdle = LegIndex == 0;
		const ECommandQueueError Error = Commands->AttackMoveToLocation(Route[LegIndex], bSetUnitToIdle, FinishRotation);
		if (Error != ECommandQueueError::NoError)
		{
			UE_LOG(LogTemp, Warning, TEXT("SUPPLY_RESPONSE %s: %s refused leg %d of its hold order (error %d)."),
			       *GetName(), *Unit->GetName(), LegIndex, static_cast<int32>(Error));
			return;
		}
	}
}

// ------------------------------------------------------------------
// Hold
// ------------------------------------------------------------------

int32 AEnemySupplyPointResponse::GetLivingHolderCount() const
{
	const UEnemyFallbackSubsystem* FallbackSubsystem = UEnemyFallbackSubsystem::GetEnemyFallbackSubsystem(this);
	int32 LivingCount = 0;
	for (const FEnemySupplyPointHolder& Holder : M_Holders)
	{
		const AActor* Unit = Holder.Unit.Get();
		if (not UEnemyFallbackSubsystem::GetIsUnitActorAlive(Unit))
		{
			continue;
		}
		if (IsValid(FallbackSubsystem) && FallbackSubsystem->GetIsFleeing(Unit))
		{
			continue;
		}
		++LivingCount;
	}
	return LivingCount;
}

void AEnemySupplyPointResponse::StartHoldTimer()
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || World->GetTimerManager().IsTimerActive(M_HoldTimerHandle))
	{
		return;
	}
	World->GetTimerManager().SetTimer(M_HoldTimerHandle, FTimerDelegate::CreateUObject(
		                                  this, &AEnemySupplyPointResponse::CheckHold),
	                                  FMath::Max(HoldCheckIntervalSeconds, 0.5f), true);
}

void AEnemySupplyPointResponse::CheckHold()
{
	PruneHolders();
	if (M_Holders.IsEmpty())
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(M_HoldTimerHandle);
		}
		UE_LOG(LogTemp, Display, TEXT("SUPPLY_RESPONSE %s: every holder is dead or fled; the hold ends."), *GetName());
		return;
	}
	const TSet<AActor*> ReclaimedUnits = ReclaimHoldersFromEnemyAI();
	for (const FEnemySupplyPointHolder& Holder : M_Holders)
	{
		AActor* Unit = Holder.Unit.Get();
		ICommands* Commands = Cast<ICommands>(Unit);
		if (Commands == nullptr)
		{
			continue;
		}
		// A unit the AI took over may be walking off on its orders; one standing idle inside only needed the release.
		const bool bReclaimedWithOrders = ReclaimedUnits.Contains(Unit) && not Commands->GetIsUnitIdle();
		if (bReclaimedWithOrders || GetIsHolderOutOfPlace(Unit, Commands))
		{
			OrderUnitToSpot(Unit, Holder.HoldSpot);
		}
	}
}

void AEnemySupplyPointResponse::PruneHolders()
{
	const UEnemyFallbackSubsystem* FallbackSubsystem = UEnemyFallbackSubsystem::GetEnemyFallbackSubsystem(this);
	M_Holders.RemoveAll([FallbackSubsystem](const FEnemySupplyPointHolder& Holder)
	{
		const AActor* Unit = Holder.Unit.Get();
		if (not UEnemyFallbackSubsystem::GetIsUnitActorAlive(Unit))
		{
			return true;
		}
		// Infantry whose escorting vehicles died runs to the rally point (patrol flee watch); let it go.
		return IsValid(FallbackSubsystem) && FallbackSubsystem->GetIsFleeing(Unit);
	});
}

TSet<AActor*> AEnemySupplyPointResponse::ReclaimHoldersFromEnemyAI() const
{
	TSet<AActor*> Reclaimed;
	AEnemyController* EnemyController = M_EnemyController.Get();
	if (not IsValid(EnemyController))
	{
		return Reclaimed;
	}
	UEnemyFormationController* FormationController = EnemyController->GetEnemyFormationController();
	UEnemyDirectControlComponent* DirectControl = EnemyController->GetEnemyDirectControlComponent();
	TSet<AActor*> DirectControlUnits;
	if (IsValid(DirectControl))
	{
		for (AActor* RegisteredUnit : DirectControl->GetRegisteredDirectControlUnits())
		{
			DirectControlUnits.Add(RegisteredUnit);
		}
	}
	TArray<ASquadController*> SquadsInFormation;
	TArray<ATankMaster*> TanksInFormation;
	TArray<AActor*> UnitsInDirectControl;
	for (const FEnemySupplyPointHolder& Holder : M_Holders)
	{
		AActor* Unit = Holder.Unit.Get();
		if (not IsValid(Unit))
		{
			continue;
		}
		if (DirectControlUnits.Contains(Unit))
		{
			UnitsInDirectControl.Add(Unit);
			Reclaimed.Add(Unit);
		}
		if (IsValid(FormationController) && FormationController->GetIsUnitInActiveFormation(Unit))
		{
			if (ASquadController* Squad = Cast<ASquadController>(Unit))
			{
				SquadsInFormation.Add(Squad);
			}
			else if (ATankMaster* Tank = Cast<ATankMaster>(Unit))
			{
				TanksInFormation.Add(Tank);
			}
			Reclaimed.Add(Unit);
		}
	}
	if (not UnitsInDirectControl.IsEmpty() && IsValid(DirectControl))
	{
		DirectControl->DeregisterDirectControlUnits(UnitsInDirectControl);
	}
	if ((not SquadsInFormation.IsEmpty() || not TanksInFormation.IsEmpty()) && IsValid(FormationController))
	{
		FormationController->RemoveUnitsFromAnyFormation(SquadsInFormation, TanksInFormation);
	}
	return Reclaimed;
}

bool AEnemySupplyPointResponse::GetIsHolderOutOfPlace(AActor* Unit, ICommands* Commands) const
{
	// A unit that fights or still walks (its attack move resumes after each fight) is left alone.
	if (Commands->GetIsUnitInCombat() || not Commands->GetIsUnitIdle())
	{
		return false;
	}
	return FVector::Dist2D(GetUnitLocation(Unit), M_HoldCentre) > M_HoldRadius;
}

// ------------------------------------------------------------------
// Line
// ------------------------------------------------------------------

void AEnemySupplyPointResponse::ScheduleCheckOutLine()
{
	UWorld* World = GetWorld();
	if (CheckOutLine.IsNull() || not IsValid(World))
	{
		return;
	}
	World->GetTimerManager().SetTimer(M_LineTimerHandle, FTimerDelegate::CreateUObject(
		                                  this, &AEnemySupplyPointResponse::PlayCheckOutLine),
	                                  FMath::Max(LineDelaySeconds, UE_KINDA_SMALL_NUMBER), false);
}

void AEnemySupplyPointResponse::PlayCheckOutLine()
{
	UPlayerPortraitManager* PortraitManager = FRTS_Statics::GetPlayerPortraitManager(this);
	if (not IsValid(PortraitManager))
	{
		return;
	}
	USoundBase* Line = CheckOutLine.LoadSynchronous();
	if (not IsValid(Line))
	{
		RTSFunctionLibrary::ReportError("Supply point response " + GetName() + " could not load its check-out line: " +
			CheckOutLine.ToString());
		return;
	}
	PortraitManager->PlayPortrait(Portrait, Line);
}

// ------------------------------------------------------------------
// Helpers
// ------------------------------------------------------------------

FVector AEnemySupplyPointResponse::GetUnitLocation(AActor* Unit)
{
	if (ASquadController* Squad = Cast<ASquadController>(Unit))
	{
		// The controller actor does not follow its men; the capture counts the men.
		return Squad->GetSquadLocation();
	}
	return IsValid(Unit) ? Unit->GetActorLocation() : FVector::ZeroVector;
}

// ------------------------------------------------------------------
// Editor
// ------------------------------------------------------------------

FColor AEnemySupplyPointResponse::GetPlacementColor() const
{
	return EnemySupplyPointResponseConstants::PlacementColor;
}

FString AEnemySupplyPointResponse::GetPlacementKindName() const
{
	return TEXT("SUPPLY RESPONSE");
}

UTexture2D* AEnemySupplyPointResponse::GetEditorSpriteTexture() const
{
#if WITH_EDITORONLY_DATA
	return M_ResponseSprite.Get();
#else
	return nullptr;
#endif
}

FString AEnemySupplyPointResponse::GetConfigurationProblem() const
{
	if (not IsValid(SupplyPoint))
	{
		return TEXT("no supply point");
	}
	if (PatrolSpawners.IsEmpty() && PatrolSpawnerIds.IsEmpty())
	{
		return TEXT("no patrol spawners");
	}
	if (not SupplyPoint->GetSupplyPointSettings().bEnemyCanCapture)
	{
		return TEXT("point has bEnemyCanCapture off: no retake");
	}
	return FString();
}

void AEnemySupplyPointResponse::BuildEditorShapes(FEnemyPlacementShapes& OutSummary,
                                                  FEnemyPlacementShapes& OutDetail) const
{
	using namespace EnemySupplyPointResponseConstants;
	if (not IsValid(SupplyPoint))
	{
		return;
	}
	const FColor Color = GetPlacementColor();
	const FVector Lift(0.f, 0.f, PathLiftZ);
	const FVector PointLocation = SupplyPoint->GetActorLocation();
	OutSummary.DashedLines.Emplace(GetActorLocation(), PointLocation, Color, EditorDashSize);
	OutSummary.AddCircle(PointLocation + Lift, GetHoldRadius(), Color, HoldRingThickness);
	OutDetail.AddCircle(PointLocation + Lift, SupplyPoint->GetSupplyPointSettings().CaptureRadius,
	                    EnemyPlacementColors::GetDimmed(Color, CaptureRingBrightness), CaptureRingThickness);
	const FColor SpawnerColor = EnemyPlacementColors::GetDimmed(EnemyPlacementColors::PatrolWave,
	                                                            SpawnerLinkBrightness);
	for (const AEnemyWaveSpawner* Spawner : PatrolSpawners)
	{
		if (IsValid(Spawner))
		{
			OutDetail.DashedLines.Emplace(PointLocation, Spawner->GetActorLocation(), SpawnerColor, EditorDashSize);
		}
	}
}
