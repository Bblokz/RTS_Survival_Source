// Copyright (C) Bas Blokzijl - All rights reserved.
#include "EnemyRunwaySortieBase.h"
#include "RTS_Survival/Game/Coop/Enemy/Policy/CoopEnemyPolicy.h"

#include "EngineUtils.h"
#include "EnemyRunwaySortieData.h"
#include "EnemyRunwayTakeOffCinematic.h"
#include "TimerManager.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/Texture2D.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementShapesComponent.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/GlobalAbilitySystem/DevSettings/GlobalAbilitySetDataAsset.h"
#include "RTS_Survival/GlobalAbilitySystem/DevSettings/RTSGlobalAbilitySettings.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PortraitManager/PortraitManager.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/FStrafeAircraftSettings/FStrafeAircraftSettings.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogEnemyRunwaySortie, Log, All);

namespace EnemyRunwaySortieConstants
{
	// Floor for a data asset set below the editor clamp.
	constexpr float MinStrafeSeconds = 10.f;
	constexpr float MinIntervalSeconds = 10.f;

	// Editor drawing.
	constexpr float RunwayThickness = 12.f;
	constexpr float ClimbDashSize = 150.f;
	constexpr float PointRadius = 250.f;
	constexpr float PointRingThickness = 6.f;
	constexpr float ExitRadius = 900.f;
	constexpr float OriginLinkThickness = 1.5f;
	constexpr float HeightLineBrightness = 0.5f;
	constexpr float ExitRingBrightness = 0.7f;
	constexpr float ExitLinkBrightness = 0.4f;
	constexpr float MinRollLengthForProblem = 100.f;
}

namespace
{
	UGlobalAbilitySetDataAsset* GetRunwaySortieAbilitySet()
	{
		const URTSGlobalAbilitySettings* Settings = GetDefault<URTSGlobalAbilitySettings>();
		return IsValid(Settings) ? Settings->GlobalAbilityDataAsset.LoadSynchronous() : nullptr;
	}
}

AEnemyRunwaySortieBase::AEnemyRunwaySortieBase()
{
	// A climb over an obstacle 65 m past lift-off, then levelling off at cruise height; drag all of it into place.
	ClimbOutPoints = {FVector(21500.f, 0.f, 3500.f), FVector(28000.f, 0.f, 4500.f)};
#if WITH_EDITORONLY_DATA
	struct FConstructorStatics
	{
		ConstructorHelpers::FObjectFinderOptional<UTexture2D> SortieSprite;

		FConstructorStatics()
			: SortieSprite(TEXT("/Engine/EditorResources/S_SkyAtmosphere"))
		{
		}
	};
	static FConstructorStatics ConstructorStatics;
	M_SortieSprite = ConstructorStatics.SortieSprite.Get();
#endif
}

void AEnemyRunwaySortieBase::BeginPlay()
{
	Super::BeginPlay();
	if (bStartOnBeginPlay)
	{
		StartRunwaySorties();
	}
}

void AEnemyRunwaySortieBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_NextSortieTimerHandle);
		World->GetTimerManager().ClearTimer(M_NextTakeOffTimerHandle);
	}
	if (M_AircraftClassLoadHandle.IsValid())
	{
		M_AircraftClassLoadHandle->CancelHandle();
		M_AircraftClassLoadHandle.Reset();
	}
	M_ActiveAircraft.Empty();
	if (IsValid(M_TakeOffCinematic))
	{
		M_TakeOffCinematic->Cancel();
	}
	Super::EndPlay(EndPlayReason);
}

// ------------------------------------------------------------------
// Start / stop
// ------------------------------------------------------------------

void AEnemyRunwaySortieBase::StartRunwaySorties()
{
	if (bM_IsRunning || not GetIsValidSortieData())
	{
		return;
	}
	bM_IsRunning = true;
	UE_LOG(LogEnemyRunwaySortie, Display, TEXT("RUNWAY_SORTIE %s: started, first take-off in %.0f s."),
	       *SortieId.ToString(), SortieData->FirstSortieDelaySeconds);
	WaitForEnemyAI(SortieData->FirstSortieDelaySeconds);
}

void AEnemyRunwaySortieBase::StopRunwaySorties()
{
	bM_IsRunning = false;
	CancelWaitForEnemyAI();
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_NextSortieTimerHandle);
		World->GetTimerManager().ClearTimer(M_NextTakeOffTimerHandle);
	}
	M_AircraftLeftToLaunch = 0;
}

int32 AEnemyRunwaySortieBase::StartAllRunwaySorties(const UObject* WorldContextObject)
{
	const UWorld* World = IsValid(WorldContextObject) ? WorldContextObject->GetWorld() : nullptr;
	if (not IsValid(World))
	{
		return 0;
	}
	int32 BasesStarted = 0;
	for (TActorIterator<AEnemyRunwaySortieBase> It(World); It; ++It)
	{
		if (not IsValid(*It) || It->bM_IsRunning)
		{
			continue;
		}
		It->StartRunwaySorties();
		BasesStarted += It->bM_IsRunning ? 1 : 0;
	}
	return BasesStarted;
}

int32 AEnemyRunwaySortieBase::GetActiveAircraftCount() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<AAircraftMaster>& Aircraft : M_ActiveAircraft)
	{
		Count += Aircraft.IsValid() ? 1 : 0;
	}
	return Count;
}

void AEnemyRunwaySortieBase::OnEnemyAIReady(AEnemyController* EnemyController, const ERTSGameDifficulty Difficulty)
{
	M_EnemyController = EnemyController;
	M_Difficulty = Difficulty;
	if (not TryCopyStrafeTemplate())
	{
		StopRunwaySorties();
		return;
	}
	RequestAircraftClassThenLaunch();
}

void AEnemyRunwaySortieBase::OnEnemyAINeverReady()
{
	bM_IsRunning = false;
}

bool AEnemyRunwaySortieBase::GetIsValidSortieData() const
{
	if (IsValid(SortieData))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "SortieData",
	                                                      "AEnemyRunwaySortieBase::GetIsValidSortieData", this);
	return false;
}

bool AEnemyRunwaySortieBase::GetAreSortiesAllowed() const
{
	if (SortiesOnlyWhileAlive == nullptr)
	{
		return true;
	}
	return RTSFunctionLibrary::RTSIsValid(SortiesOnlyWhileAlive);
}

const FEnemyRunwaySortieLevel* AEnemyRunwaySortieBase::GetCurrentLevel() const
{
	if (not GetIsValidSortieData())
	{
		return nullptr;
	}
	return &SortieData->GetLevelForDifficulty(M_Difficulty);
}

// ------------------------------------------------------------------
// Aircraft template
// ------------------------------------------------------------------

bool AEnemyRunwaySortieBase::TryCopyStrafeTemplate()
{
	if (M_AircraftClass != nullptr)
	{
		return true;
	}
	if (not GetIsValidSortieData())
	{
		return false;
	}
	UGlobalAbilitySetDataAsset* AbilitySet = GetRunwaySortieAbilitySet();
	const UGA_AircraftStrafing* Template = IsValid(AbilitySet)
		                                       ? Cast<UGA_AircraftStrafing>(
			                                       AbilitySet->GetGLobalAbilityForTypeAsCopyFromTemplate(
				                                       SortieData->StrafeTemplateAbility))
		                                       : nullptr;
	if (not IsValid(Template))
	{
		RTSFunctionLibrary::ReportError("Runway sortie " + GetName() + ": strafe template "
			+ UEnum::GetValueAsString(SortieData->StrafeTemplateAbility) + " is not an aircraft strafing ability in "
			"the global ability data asset.");
		return false;
	}
	M_StrafeSettings = Template->GetStrafingSettings();
	// The sortie flies one strafe run, then hunts what it sees (owner 2026-12-01).
	M_StrafeSettings.bRepeatRunsOverTarget = false;
	if (not SortieData->AircraftClassOverride.IsNull())
	{
		M_StrafeSettings.AircraftClasses = {SortieData->AircraftClassOverride};
	}
	if (M_StrafeSettings.AircraftClasses.IsEmpty() || M_StrafeSettings.AircraftClasses[0].IsNull())
	{
		RTSFunctionLibrary::ReportError("Runway sortie " + GetName() + ": the strafe template has no aircraft class.");
		return false;
	}
	return true;
}

void AEnemyRunwaySortieBase::RequestAircraftClassThenLaunch()
{
	if (M_AircraftClass != nullptr)
	{
		LaunchSortie();
		return;
	}
	const TSoftClassPtr<AAircraftMaster> ClassToLoad = M_StrafeSettings.AircraftClasses[0];
	TWeakObjectPtr<AEnemyRunwaySortieBase> WeakThis(this);
	M_AircraftClassLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
		ClassToLoad.ToSoftObjectPath(),
		FStreamableDelegate::CreateLambda([WeakThis, ClassToLoad]()
		{
			if (not WeakThis.IsValid())
			{
				return;
			}
			AEnemyRunwaySortieBase* StrongThis = WeakThis.Get();
			StrongThis->M_AircraftClass = ClassToLoad.Get();
			if (StrongThis->M_AircraftClass == nullptr)
			{
				RTSFunctionLibrary::ReportError("Runway sortie " + StrongThis->GetName() + " could not load its "
					"aircraft class " + ClassToLoad.ToString());
				StrongThis->StopRunwaySorties();
				return;
			}
			StrongThis->LaunchSortie();
		}));
}

// ------------------------------------------------------------------
// Sorties
// ------------------------------------------------------------------

void AEnemyRunwaySortieBase::LaunchSortie()
{
	const FEnemyRunwaySortieLevel* Level = GetCurrentLevel();
	if (not bM_IsRunning || bM_SortieInProgress || Level == nullptr)
	{
		return;
	}
	if (not GetAreSortiesAllowed())
	{
		UE_LOG(LogEnemyRunwaySortie, Display, TEXT("RUNWAY_SORTIE %s: the airstrip is gone, no more sorties."),
		       *SortieId.ToString());
		StopRunwaySorties();
		return;
	}
	PickSortieTarget();
	if (not M_Target.TargetActor.IsValid())
	{
		UE_LOG(LogEnemyRunwaySortie, Display, TEXT("RUNWAY_SORTIE %s: no player HQ or unit to strafe, sortie "
			       "skipped."), *SortieId.ToString());
		ScheduleNextSortie();
		return;
	}
	bM_SortieInProgress = true;
	++M_SortieCount;
	M_AircraftLeftToLaunch = Level->AircraftCount;
	UE_LOG(LogEnemyRunwaySortie, Display, TEXT("RUNWAY_SORTIE %s: sortie %d, %d aircraft, target %s (%s)."),
	       *SortieId.ToString(), M_SortieCount, M_AircraftLeftToLaunch, *GetNameSafe(M_Target.TargetActor.Get()),
	       M_Target.bM_IsPlayerHQ ? TEXT("HQ") : TEXT("unit"));
	bM_TakeOffLinesHeldForCinematic = GetShouldFilmNextTakeOff();
	if (not bM_TakeOffLinesHeldForCinematic)
	{
		PlayTakeOffLines();
	}
	LaunchNextAircraft();
	// The filmed aircraft did not get onto the runway: no shot, the lines play now.
	if (bM_TakeOffLinesHeldForCinematic && M_TakeOffCinematic == nullptr)
	{
		ReleaseHeldTakeOffLines();
	}
}

void AEnemyRunwaySortieBase::LaunchNextAircraft()
{
	if (M_AircraftLeftToLaunch <= 0)
	{
		return;
	}
	--M_AircraftLeftToLaunch;
	AAircraftMaster* Aircraft = SpawnAircraftOnRunway();
	if (IsValid(Aircraft))
	{
		M_ActiveAircraft.Add(Aircraft);
	}
	if (M_AircraftLeftToLaunch <= 0 || not GetIsValidSortieData())
	{
		EndSortieIfDone();
		return;
	}
	TWeakObjectPtr<AEnemyRunwaySortieBase> WeakThis(this);
	GetWorld()->GetTimerManager().SetTimer(M_NextTakeOffTimerHandle, FTimerDelegate::CreateLambda([WeakThis]()
	{
		if (WeakThis.IsValid())
		{
			WeakThis->LaunchNextAircraft();
		}
	}), SortieData->TakeOffSpacingSeconds, false);
}

AAircraftMaster* AEnemyRunwaySortieBase::SpawnAircraftOnRunway()
{
	const FAircraftRunwayTakeOffRoute Route = BuildTakeOffRoute();
	AAircraftMaster* Aircraft = GlobalAbilityHelpers::SpawnAircraftAtLocation(this, M_AircraftClass, Route.RollStart);
	if (not IsValid(Aircraft))
	{
		RTSFunctionLibrary::ReportError("Runway sortie " + GetName() + " could not spawn its aircraft.");
		return nullptr;
	}
	Aircraft->SetUnitSelectable(false);
	if (not Aircraft->StartRunwayTakeOff(Route))
	{
		Aircraft->Destroy();
		return nullptr;
	}
	Aircraft->OnRunwayTakeOffCompleted.AddUObject(this, &AEnemyRunwaySortieBase::HandleAircraftAirborne);
	Aircraft->OnDestroyed.AddUniqueDynamic(this, &AEnemyRunwaySortieBase::HandleAircraftDestroyed);
	if (bM_TakeOffLinesHeldForCinematic && M_TakeOffCinematic == nullptr)
	{
		BeginTakeOffCinematic(Aircraft, Route);
	}
	return Aircraft;
}

FAircraftRunwayTakeOffRoute AEnemyRunwaySortieBase::BuildTakeOffRoute() const
{
	FAircraftRunwayTakeOffRoute Route;
	Route.RollStart = GetActorLocation();
	Route.LiftOff = GetActorTransform().TransformPosition(LiftOffPoint);
	Route.ClimbOutPoints = GetWorldPoints(ClimbOutPoints);
	if (IsValid(SortieData))
	{
		Route.Tuning = SortieData->TakeOffTuning;
	}
	return Route;
}

void AEnemyRunwaySortieBase::HandleAircraftAirborne(AAircraftMaster* Aircraft)
{
	if (not IsValid(Aircraft))
	{
		return;
	}
	IssueStrafe(Aircraft);
}

void AEnemyRunwaySortieBase::IssueStrafe(AAircraftMaster* Aircraft)
{
	const FEnemyRunwaySortieLevel* Level = GetCurrentLevel();
	if (Level == nullptr)
	{
		return;
	}
	const FVector TargetLocation = FCoopEnemyPolicy::AppliesTo(this) ? FCoopEnemyPolicy::Active->AircraftTarget(Aircraft) : GetSortieTargetLocation();
	// Counted from this aircraft's climb-out: a later take-off in the sortie gets the same time over the battle.
	const float StrafeSeconds = FMath::Max(EnemyRunwaySortieConstants::MinStrafeSeconds,
	                                       Level->SortieDurationSeconds);
	const FVector StrafeEnd = GlobalAbilityHelpers::BuildAircraftRunEndLocationFromDirection(
		TargetLocation, Aircraft->GetActorLocation(), TargetLocation, M_StrafeSettings.StrafeLength);
	FStrafeAircraftSettings StrafeSettings(TargetLocation, StrafeEnd, M_StrafeSettings.StrafePointTotalLerpTime,
	                                       StrafeSeconds, GetExitLocation(TargetLocation));
	StrafeSettings.bRepeatRunsOverTarget = M_StrafeSettings.bRepeatRunsOverTarget;
	StrafeSettings.bDropBombsAtPullOut = M_StrafeSettings.bDropBombsAtPullOut;
	Aircraft->StrafeLocation(StrafeSettings, M_StrafeSettings.AttackMoveSettings);
	UE_LOG(LogEnemyRunwaySortie, Display, TEXT("RUNWAY_SORTIE %s: %s airborne, strafes %s for %.0f s."),
	       *SortieId.ToString(), *Aircraft->GetName(), *TargetLocation.ToCompactString(), StrafeSeconds);
}

void AEnemyRunwaySortieBase::HandleAircraftDestroyed(AActor* DestroyedActor)
{
	M_ActiveAircraft.RemoveAll([DestroyedActor](const TWeakObjectPtr<AAircraftMaster>& Aircraft)
	{
		return not Aircraft.IsValid() || Aircraft.Get() == DestroyedActor;
	});
	EndSortieIfDone();
}

void AEnemyRunwaySortieBase::EndSortieIfDone()
{
	if (not bM_SortieInProgress || M_AircraftLeftToLaunch > 0 || GetActiveAircraftCount() > 0)
	{
		return;
	}
	bM_SortieInProgress = false;
	M_ActiveAircraft.Empty();
	UE_LOG(LogEnemyRunwaySortie, Display, TEXT("RUNWAY_SORTIE %s: sortie %d over."), *SortieId.ToString(),
	       M_SortieCount);
	ScheduleNextSortie();
}

void AEnemyRunwaySortieBase::ScheduleNextSortie()
{
	const FEnemyRunwaySortieLevel* Level = GetCurrentLevel();
	if (not bM_IsRunning || Level == nullptr)
	{
		return;
	}
	const float Variance = SortieData->IntervalVarianceFraction;
	const float Interval = FMath::Max(EnemyRunwaySortieConstants::MinIntervalSeconds,
	                                  Level->SecondsBetweenSorties * FMath::FRandRange(1.f - Variance, 1.f + Variance));
	TWeakObjectPtr<AEnemyRunwaySortieBase> WeakThis(this);
	GetWorld()->GetTimerManager().SetTimer(M_NextSortieTimerHandle, FTimerDelegate::CreateLambda([WeakThis]()
	{
		if (WeakThis.IsValid())
		{
			WeakThis->LaunchSortie();
		}
	}), Interval, false);
	UE_LOG(LogEnemyRunwaySortie, Display, TEXT("RUNWAY_SORTIE %s: next sortie in %.0f s."), *SortieId.ToString(),
	       Interval);
}

// ------------------------------------------------------------------
// Targets
// ------------------------------------------------------------------

void AEnemyRunwaySortieBase::PickSortieTarget()
{
	M_Target = FEnemyRunwaySortieTarget();
	const bool bWantsHQ = IsValid(SortieData) && FMath::FRand() < SortieData->TargetPlayerHQChance;
	AActor* HQ = FindPlayerHQ();
	AActor* Target = bWantsHQ && IsValid(HQ) ? HQ : FindRandomPlayerUnit();
	if (not IsValid(Target))
	{
		// No units left: the HQ after all.
		Target = HQ;
	}
	if (not IsValid(Target))
	{
		return;
	}
	M_Target.TargetActor = Target;
	M_Target.LastKnownLocation = Target->GetActorLocation();
	M_Target.bM_IsPlayerHQ = Target == HQ;
}

FVector AEnemyRunwaySortieBase::GetSortieTargetLocation()
{
	AActor* Target = M_Target.TargetActor.Get();
	if (not RTSFunctionLibrary::RTSIsValid(Target) && not M_Target.bM_IsPlayerHQ)
	{
		// The unit died before this aircraft got airborne: strafe another one.
		Target = FindRandomPlayerUnit();
		M_Target.TargetActor = Target;
	}
	if (RTSFunctionLibrary::RTSIsValid(Target))
	{
		M_Target.LastKnownLocation = Target->GetActorLocation();
	}
	return M_Target.LastKnownLocation;
}

AActor* AEnemyRunwaySortieBase::FindPlayerHQ() const
{
	const ACPPController* PlayerController = FRTS_Statics::GetRTSController(this);
	ANomadicVehicle* HQ = IsValid(PlayerController) ? PlayerController->GetPlayerHq() : nullptr;
	return RTSFunctionLibrary::RTSIsValid(HQ) ? HQ : nullptr;
}

AActor* AEnemyRunwaySortieBase::FindRandomPlayerUnit() const
{
	const UGameUnitManager* UnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(UnitManager))
	{
		return nullptr;
	}
	TArray<AActor*> Candidates;
	for (ASquadUnit* SquadUnit : UnitManager->GetSquadUnitsOfPlayer(RTSPlayers::HumanPlayer))
	{
		if (RTSFunctionLibrary::RTSIsValid(SquadUnit))
		{
			Candidates.Add(SquadUnit);
		}
	}
	for (ATankMaster* Tank : UnitManager->GetPlayerTanks(RTSPlayers::HumanPlayer))
	{
		if (RTSFunctionLibrary::RTSIsValid(Tank))
		{
			Candidates.Add(Tank);
		}
	}
	if (Candidates.IsEmpty())
	{
		return nullptr;
	}
	return Candidates[FMath::RandRange(0, Candidates.Num() - 1)];
}

FVector AEnemyRunwaySortieBase::GetExitLocation(const FVector& TargetLocation) const
{
	const TArray<FVector> WorldExits = GetWorldPoints(ExitPoints);
	if (not WorldExits.IsEmpty())
	{
		FVector Nearest = WorldExits[0];
		for (const FVector& Exit : WorldExits)
		{
			if (FVector::DistSquared2D(Exit, TargetLocation) < FVector::DistSquared2D(Nearest, TargetLocation))
			{
				Nearest = Exit;
			}
		}
		return Nearest;
	}
	AEnemyController* EnemyController = M_EnemyController.Get();
	UGlobalAbilitiesManager* Manager = IsValid(EnemyController) ? EnemyController->GetGlobalAbilitiesManager() : nullptr;
	if (IsValid(Manager))
	{
		return Manager->GetAircraftBombingRetreatLocation(this, TargetLocation);
	}
	RTSFunctionLibrary::ReportError("Runway sortie " + GetName() + " has no exit points and no enemy global abilities "
		"manager: its aircraft leave back over the runway.");
	return GetActorLocation();
}

// ------------------------------------------------------------------
// First take-off cinematic
// ------------------------------------------------------------------

bool AEnemyRunwaySortieBase::GetShouldFilmNextTakeOff() const
{
	return IsValid(SortieData) && SortieData->FirstTakeOffCinematic.bEnabled && M_TakeOffCinematic == nullptr;
}

void AEnemyRunwaySortieBase::BeginTakeOffCinematic(AAircraftMaster* Aircraft, const FAircraftRunwayTakeOffRoute& Route)
{
	if (not GetShouldFilmNextTakeOff())
	{
		return;
	}
	M_TakeOffCinematic = NewObject<UEnemyRunwayTakeOffCinematic>(this);
	M_TakeOffCinematic->OnOver.AddUObject(this, &AEnemyRunwaySortieBase::HandleTakeOffCinematicOver);
	if (not M_TakeOffCinematic->Begin(Aircraft, Route, SortieData->FirstTakeOffCinematic))
	{
		ReleaseHeldTakeOffLines();
		return;
	}
	UE_LOG(LogEnemyRunwaySortie, Display, TEXT("RUNWAY_SORTIE %s: filming the first take-off of %s."),
	       *SortieId.ToString(), *Aircraft->GetName());
}

void AEnemyRunwaySortieBase::HandleTakeOffCinematicOver(const EEnemyRunwayTakeOffCinematicState State)
{
	UE_LOG(LogEnemyRunwaySortie, Display, TEXT("RUNWAY_SORTIE %s: take-off shot over (%s)."), *SortieId.ToString(),
	       *UEnum::GetValueAsString(State));
	ReleaseHeldTakeOffLines();
}

void AEnemyRunwaySortieBase::ReleaseHeldTakeOffLines()
{
	if (not bM_TakeOffLinesHeldForCinematic)
	{
		return;
	}
	bM_TakeOffLinesHeldForCinematic = false;
	PlayTakeOffLines();
}

// ------------------------------------------------------------------
// Voice
// ------------------------------------------------------------------

void AEnemyRunwaySortieBase::PlayTakeOffLines()
{
	if (not IsValid(SortieData))
	{
		return;
	}
	UPlayerPortraitManager* PortraitManager = FRTS_Statics::GetPlayerPortraitManager(this);
	if (not IsValid(PortraitManager))
	{
		return;
	}
	// Queued: the pilot calls the take-off, the advisor answers.
	if (USoundBase* PilotLine = PickLine(SortieData->TakeOffPilotLines, M_LastPilotLineIndex))
	{
		PortraitManager->PlayPortrait(SortieData->PilotPortrait, PilotLine);
	}
	if (USoundBase* AnnouncerLine = PickLine(SortieData->AnnouncerResponseLines, M_LastAnnouncerLineIndex))
	{
		PortraitManager->PlayPortrait(SortieData->AnnouncerPortrait, AnnouncerLine);
	}
}

USoundBase* AEnemyRunwaySortieBase::PickLine(const TArray<TObjectPtr<USoundBase>>& Lines, int32& InOutLastIndex)
{
	TArray<int32> Choices;
	for (int32 LineIndex = 0; LineIndex < Lines.Num(); ++LineIndex)
	{
		if (IsValid(Lines[LineIndex]) && (LineIndex != InOutLastIndex || Lines.Num() == 1))
		{
			Choices.Add(LineIndex);
		}
	}
	if (Choices.IsEmpty())
	{
		return nullptr;
	}
	InOutLastIndex = Choices[FMath::RandRange(0, Choices.Num() - 1)];
	return Lines[InOutLastIndex];
}

// ------------------------------------------------------------------
// Editor
// ------------------------------------------------------------------

FColor AEnemyRunwaySortieBase::GetPlacementColor() const
{
	return EnemyPlacementColors::AttackWave;
}

FString AEnemyRunwaySortieBase::GetPlacementKindName() const
{
	return TEXT("RUNWAY SORTIES");
}

UTexture2D* AEnemyRunwaySortieBase::GetEditorSpriteTexture() const
{
#if WITH_EDITORONLY_DATA
	return M_SortieSprite;
#else
	return nullptr;
#endif
}

FString AEnemyRunwaySortieBase::GetConfigurationProblem() const
{
	if (SortieData == nullptr)
	{
		return TEXT("no sortie data asset");
	}
	if (ClimbOutPoints.IsEmpty())
	{
		return TEXT("no climb-out points");
	}
	if (LiftOffPoint.Size2D() < EnemyRunwaySortieConstants::MinRollLengthForProblem)
	{
		return TEXT("lift-off point on the roll start");
	}
	return FString();
}

void AEnemyRunwaySortieBase::BuildEditorShapes(FEnemyPlacementShapes& OutSummary,
                                               FEnemyPlacementShapes& OutDetail) const
{
	using namespace EnemyRunwaySortieConstants;
	const FColor Color = GetPlacementColor();
	const FAircraftRunwayTakeOffRoute Route = BuildTakeOffRoute();
	// The ground roll as a thick arrow, the climb as a dashed line through its points.
	OutSummary.Lines.Emplace(Route.RollStart, Route.LiftOff, Color, RunwayThickness);
	OutSummary.ArrowLines.Emplace(Route.RollStart, Route.LiftOff, Color);
	FVector Previous = Route.LiftOff;
	for (const FVector& ClimbPoint : Route.ClimbOutPoints)
	{
		OutSummary.DashedLines.Emplace(Previous, ClimbPoint, Color, ClimbDashSize);
		OutDetail.Lines.Emplace(ClimbPoint, FVector(ClimbPoint.X, ClimbPoint.Y, Route.RollStart.Z),
		                        EnemyPlacementColors::GetDimmed(Color, HeightLineBrightness), OriginLinkThickness);
		OutSummary.AddCircle(ClimbPoint, PointRadius, Color, PointRingThickness);
		Previous = ClimbPoint;
	}
	for (const FVector& Exit : GetWorldPoints(ExitPoints))
	{
		OutDetail.AddCircle(Exit, ExitRadius, EnemyPlacementColors::GetDimmed(Color, ExitRingBrightness), PointRingThickness);
		OutDetail.Lines.Emplace(GetActorLocation(), Exit, EnemyPlacementColors::GetDimmed(Color, ExitLinkBrightness),
		                        OriginLinkThickness);
	}
}
