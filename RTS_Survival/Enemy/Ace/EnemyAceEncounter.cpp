// Copyright (C) Bas Blokzijl - All rights reserved.

#include "EnemyAceEncounter.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "RTS_Survival/Enemy/Ace/EnemyAceComponent.h"
#include "RTS_Survival/Enemy/Ace/W_EnemyAcePlate.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementShapesComponent.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/MiniMap/CustomIcons/UnitGroupMiniMapMarker.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "TimerManager.h"

namespace EnemyAceEncounterConstants
{
	constexpr float SpawnDelaySeconds = 1.f;
	constexpr int32 AceSpawnId = INDEX_NONE;

	constexpr float DisplayIntervalSeconds = 0.2f;
	constexpr float ClosePlateAfterSeconds = 7.f;
	// Above the HUD, below menus and dialogs.
	constexpr int32 PlateZOrder = 20;

	// The rearguard forms a line this far from her, between her and the closest player tank.
	constexpr float BlockDistance = 2000.f;
	constexpr float BlockSpacing = 1300.f;

	const FColor PlacementColor(170, 25, 70);
	constexpr float EditorLineThickness = 30.f;
	constexpr float EditorPostRadius = 300.f;
}

AEnemyAceEncounter::AEnemyAceEncounter()
{
}

void AEnemyAceEncounter::BeginPlay()
{
	Super::BeginPlay();
	if (bStartOnBeginPlay)
	{
		StartEncounter();
	}
}

void AEnemyAceEncounter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_DisplayTimerHandle);
		World->GetTimerManager().ClearTimer(M_ClosePlateTimerHandle);
	}
	RemoveMiniMapIcons();
	RemovePlate();
	Super::EndPlay(EndPlayReason);
}

void AEnemyAceEncounter::ConfigureEncounter(const FName NewAceId, const FEnemyAceMeeting& NewMeeting)
{
	if (bM_HasStarted)
	{
		RTSFunctionLibrary::ReportError("ConfigureEncounter came after the ace encounter started: " + GetName());
		return;
	}
	AceId = NewAceId;
	Meeting = NewMeeting;
	bStartOnBeginPlay = false;
}

void AEnemyAceEncounter::StartEncounter()
{
	if (bM_HasStarted)
	{
		return;
	}
	const FString Problem = GetConfigurationProblem();
	if (not Problem.IsEmpty())
	{
		RTSFunctionLibrary::ReportError("Ace encounter " + GetName() + ": " + Problem);
		return;
	}
	bM_HasStarted = true;
	WaitForEnemyAI(EnemyAceEncounterConstants::SpawnDelaySeconds);
}

void AEnemyAceEncounter::RemoveEncounter()
{
	for (const TWeakObjectPtr<AActor>& Escort : M_Escorts)
	{
		if (Escort.IsValid())
		{
			Escort->Destroy();
		}
	}
	if (M_AceTank.IsValid())
	{
		M_AceTank->Destroy();
	}
	Destroy();
}

FVector AEnemyAceEncounter::GetExitLocation() const
{
	return EnemyPlacement::ProjectToNavigationIfPossible(GetWorld(),
	                                                     GetActorTransform().TransformPosition(Meeting.ExitPoint));
}

// ---------------------------------------------------------------------------------------------------------------------
// Spawning
// ---------------------------------------------------------------------------------------------------------------------

void AEnemyAceEncounter::OnEnemyAIReady(AEnemyController* EnemyController, const ERTSGameDifficulty Difficulty)
{
	M_EnemyController = EnemyController;
	SpawnUnit(Meeting.AceUnit, GetActorTransform(), EnemyAceEncounterConstants::AceSpawnId);
	for (int32 EscortIndex = 0; EscortIndex < Meeting.Escorts.Num(); ++EscortIndex)
	{
		const FEnemyAceEscortPost& Escort = Meeting.Escorts[EscortIndex];
		SpawnUnit(Escort.Unit, Escort.Post * GetActorTransform(), EscortIndex);
	}
}

void AEnemyAceEncounter::SpawnUnit(const FEnemyPlacementUnit& Unit, const FTransform& WorldPost, const int32 SpawnId)
{
	ARTSAsyncSpawner* const AsyncSpawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(AsyncSpawner))
	{
		RTSFunctionLibrary::ReportError("Ace encounter " + GetName() + " found no async spawner.");
		return;
	}
	TWeakObjectPtr<AEnemyAceEncounter> WeakThis(this);
	const TSharedRef<bool> bResolved = MakeShared<bool>(false);
	auto OnSpawned = [WeakThis, bResolved](const FTrainingOption&, AActor* SpawnedUnit, const int32 AnsweredSpawnId)
	{
		// One answer per request, as the strongpoint guards the same spawner call.
		if (*bResolved || not WeakThis.IsValid())
		{
			return;
		}
		*bResolved = true;
		WeakThis->HandleUnitSpawned(SpawnedUnit, AnsweredSpawnId);
	};
	const int32 OwningPlayerOverride = M_EnemyController.IsValid()
		                                   ? M_EnemyController->GetSpawnOwnerOverride()
		                                   : INDEX_NONE;
	const FVector Location = EnemyPlacement::ProjectToNavigationIfPossible(GetWorld(), WorldPost.GetLocation());
	const FRotator Rotation(0.f, WorldPost.Rotator().Yaw, 0.f);
	AsyncSpawner->AsyncSpawnOptionAtLocation(Unit.ToTrainingOption(), Location, this, SpawnId, OnSpawned, Rotation,
	                                         OwningPlayerOverride);
}

void AEnemyAceEncounter::HandleUnitSpawned(AActor* SpawnedUnit, const int32 SpawnId)
{
	if (not IsValid(SpawnedUnit))
	{
		RTSFunctionLibrary::ReportError("Ace encounter " + GetName() + " could not spawn unit "
			+ FString::FromInt(SpawnId) + ".");
		return;
	}
	// A new unit joins the fog after a delay; until then it would show, and with it her name plate, before anyone saw her.
	if (UFowComp* const FowComponent = SpawnedUnit->FindComponentByClass<UFowComp>())
	{
		FowComponent->StartFowNowHiddenUntilSeen();
	}
	if (SpawnId != EnemyAceEncounterConstants::AceSpawnId)
	{
		M_Escorts.Add(SpawnedUnit);
		return;
	}
	ATankMaster* const AceTank = Cast<ATankMaster>(SpawnedUnit);
	if (not IsValid(AceTank))
	{
		RTSFunctionLibrary::ReportError("Ace encounter " + GetName() + ": the ace must be a tank.");
		return;
	}
	StartAce(*AceTank);
}

void AEnemyAceEncounter::StartAce(ATankMaster& AceTank)
{
	UEnemyAceComponent* const AceComponent = NewObject<UEnemyAceComponent>(&AceTank);
	AceComponent->RegisterComponent();
	AceComponent->OnAceStateChanged.AddUObject(this, &AEnemyAceEncounter::OnAceStateChanged);
	AceComponent->OnAceKill.AddUObject(this, &AEnemyAceEncounter::OnAceKill);
	AceComponent->StartAce(Meeting.Settings, GetExitLocation());
	M_AceTank = &AceTank;
	M_AceComponent = AceComponent;
	StartDisplayTimer();
}

// ---------------------------------------------------------------------------------------------------------------------
// Meeting
// ---------------------------------------------------------------------------------------------------------------------

void AEnemyAceEncounter::OnAceStateChanged(const EEnemyAceState NewState)
{
	M_State = NewState;
	switch (NewState)
	{
	case EEnemyAceState::Escaping:
		HandleBreakOff();
		break;
	case EEnemyAceState::Escaped:
		HandleMeetingOver(Meeting.Texts.EscapedLine, NSLOCTEXT("EnemyAce", "OutcomeEscaped", "She got away"));
		OnAceEscaped.Broadcast(this);
		break;
	case EEnemyAceState::Killed:
		HandleMeetingOver(Meeting.Texts.KilledLine, NSLOCTEXT("EnemyAce", "OutcomeKilled", "Destroyed"));
		OnAceKilled.Broadcast(this);
		break;
	default:
		break;
	}
}

void AEnemyAceEncounter::OnAceKill(const int32 KillCount)
{
	if (IsValid(M_Display.Plate))
	{
		M_Display.Plate->SetKillCount(KillCount);
	}
	const TArray<FText>& KillLines = Meeting.Texts.KillLines;
	if (not KillLines.IsEmpty())
	{
		ShowRadioLine(KillLines[FMath::RandRange(0, KillLines.Num() - 1)]);
	}
}

void AEnemyAceEncounter::HandleBreakOff()
{
	// The run has to be readable even when she was hurt out of sight.
	ShowAceOnScreen();
	M_Display.ExitIconId = URTSBlueprintFunctionLibrary::BP_AddCustomMiniMapIcon(
		this, FName(*(GetName() + TEXT("_AceExit"))), EMinimapIconType::AttackTarget, GetExitLocation(),
		FRotator::ZeroRotator, FMinimapIconTextPayload());
	if (IsValid(M_Display.Plate))
	{
		M_Display.Plate->SetStateText(NSLOCTEXT("EnemyAce", "StateEscaping", "She is running for her exit"));
	}
	ShowRadioLine(Meeting.Texts.BreakOffLine);
	SendEscortToBlock();
	OnAceBrokeOff.Broadcast(this);
}

void AEnemyAceEncounter::SendEscortToBlock()
{
	if (not M_AceTank.IsValid())
	{
		return;
	}
	using namespace EnemyAceEncounterConstants;
	const FVector ToPursuer = GetDirectionToPursuer();
	const FVector Sideways = FVector::CrossProduct(FVector::UpVector, ToPursuer);
	const FVector LineCentre = M_AceTank->GetActorLocation() + ToPursuer * BlockDistance;
	const float FirstOffset = -0.5f * (M_Escorts.Num() - 1) * BlockSpacing;
	for (int32 EscortIndex = 0; EscortIndex < M_Escorts.Num(); ++EscortIndex)
	{
		AActor* const Escort = M_Escorts[EscortIndex].Get();
		ICommands* const Commands = RTSFunctionLibrary::RTSIsValid(Escort) ? Cast<ICommands>(Escort) : nullptr;
		if (Commands == nullptr)
		{
			continue;
		}
		const FVector BlockPoint = LineCentre + Sideways * (FirstOffset + EscortIndex * BlockSpacing);
		constexpr bool bReplaceOrders = true;
		Commands->AttackMoveToLocation(EnemyPlacement::ProjectToNavigationIfPossible(GetWorld(), BlockPoint),
		                               bReplaceOrders, ToPursuer.Rotation());
	}
}

FVector AEnemyAceEncounter::GetDirectionToPursuer() const
{
	const FVector AceLocation = M_AceTank->GetActorLocation();
	FVector ToClosest = AceLocation - GetExitLocation();
	double ClosestDistanceSquared = TNumericLimits<double>::Max();
	for (TActorIterator<ATankMaster> It(GetWorld()); It; ++It)
	{
		const double DistanceSquared = FVector::DistSquared2D(It->GetActorLocation(), AceLocation);
		if (DistanceSquared >= ClosestDistanceSquared || not RTSFunctionLibrary::RTSIsValid(*It)
			|| not FRTSPlayers::IsHumanPlayer(FRTSPlayers::GetOwningPlayerOfActor(*It)))
		{
			continue;
		}
		ClosestDistanceSquared = DistanceSquared;
		ToClosest = It->GetActorLocation() - AceLocation;
	}
	return ToClosest.GetSafeNormal2D();
}

void AEnemyAceEncounter::HandleMeetingOver(const FText& LastLine, const FText& Outcome)
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_DisplayTimerHandle);
	}
	RemoveMiniMapIcons();
	if (not IsValid(M_Display.Plate))
	{
		return;
	}
	if (M_State == EEnemyAceState::Killed)
	{
		M_Display.Plate->SetHealth(0.f);
	}
	M_Display.Plate->SetStateText(Outcome);
	ShowRadioLine(LastLine);
	ScheduleRemovePlate();
}

// ---------------------------------------------------------------------------------------------------------------------
// Display
// ---------------------------------------------------------------------------------------------------------------------

void AEnemyAceEncounter::StartDisplayTimer()
{
	TWeakObjectPtr<AEnemyAceEncounter> WeakThis(this);
	GetWorld()->GetTimerManager().SetTimer(M_DisplayTimerHandle, FTimerDelegate::CreateLambda([WeakThis]()
	{
		if (WeakThis.IsValid())
		{
			WeakThis->UpdateDisplay();
		}
	}), EnemyAceEncounterConstants::DisplayIntervalSeconds, true);
}

void AEnemyAceEncounter::UpdateDisplay()
{
	if (not RTSFunctionLibrary::RTSIsValid(M_AceTank.Get()))
	{
		return;
	}
	// The fog of war hides enemy units the player does not see.
	if (not M_Display.bWasSighted && not M_AceTank->IsHidden())
	{
		ShowAceOnScreen();
		ShowRadioLine(Meeting.Texts.SightedLine);
	}
	if (not M_Display.bWasSighted)
	{
		return;
	}
	UpdateAceIcon();
	const UHealthComponent* const Health = M_AceTank->GetHealthComponent();
	if (IsValid(M_Display.Plate) && IsValid(Health))
	{
		M_Display.Plate->SetHealth(Health->GetHealthPercentage());
	}
}

void AEnemyAceEncounter::ShowAceOnScreen()
{
	if (M_Display.bWasSighted || not M_AceTank.IsValid())
	{
		return;
	}
	M_Display.bWasSighted = true;
	M_Display.AceIconId = FName(*(GetName() + TEXT("_Ace")));
	RTSUnitGroupMiniMapMarker::AddIcons(this, M_Display.AceIconId, M_AceTank->GetActorLocation(), 0.f,
	                                    EMinimapIconType::None, EMinimapIconType::EnemyBoss);
	APlayerController* const PlayerController = GetWorld()->GetFirstPlayerController();
	if (not IsValid(PlayerController))
	{
		return;
	}
	M_Display.Plate = CreateWidget<UW_EnemyAcePlate>(PlayerController, UW_EnemyAcePlate::StaticClass());
	if (not IsValid(M_Display.Plate))
	{
		return;
	}
	M_Display.Plate->SetAceName(Meeting.Texts.DisplayName, Meeting.Texts.TankName);
	M_Display.Plate->SetKillCount(M_AceComponent.IsValid() ? M_AceComponent->GetKillCount() : 0);
	M_Display.Plate->AddToViewport(EnemyAceEncounterConstants::PlateZOrder);
}

void AEnemyAceEncounter::UpdateAceIcon()
{
	// Out of sight her icon stays where she was last seen, unless she is running: the chase is meant to be followed.
	if (M_AceTank->IsHidden() && M_State != EEnemyAceState::Escaping)
	{
		return;
	}
	RTSUnitGroupMiniMapMarker::MoveIcons(this, M_Display.AceIconId, M_AceTank->GetActorLocation(), 0.f);
}

void AEnemyAceEncounter::ShowRadioLine(const FText& Line) const
{
	if (IsValid(M_Display.Plate))
	{
		M_Display.Plate->ShowRadioLine(Line);
	}
}

void AEnemyAceEncounter::RemoveMiniMapIcons()
{
	if (not M_Display.AceIconId.IsNone())
	{
		RTSUnitGroupMiniMapMarker::RemoveIcons(this, M_Display.AceIconId);
		M_Display.AceIconId = NAME_None;
	}
	if (not M_Display.ExitIconId.IsNone())
	{
		URTSBlueprintFunctionLibrary::BP_RemoveCustomMiniMapIcon(this, M_Display.ExitIconId);
		M_Display.ExitIconId = NAME_None;
	}
}

void AEnemyAceEncounter::ScheduleRemovePlate()
{
	TWeakObjectPtr<AEnemyAceEncounter> WeakThis(this);
	GetWorld()->GetTimerManager().SetTimer(M_ClosePlateTimerHandle, FTimerDelegate::CreateLambda([WeakThis]()
	{
		if (WeakThis.IsValid())
		{
			WeakThis->RemovePlate();
		}
	}), EnemyAceEncounterConstants::ClosePlateAfterSeconds, false);
}

void AEnemyAceEncounter::RemovePlate()
{
	if (IsValid(M_Display.Plate))
	{
		M_Display.Plate->RemoveFromParent();
	}
	M_Display.Plate = nullptr;
}

// ---------------------------------------------------------------------------------------------------------------------
// Editor
// ---------------------------------------------------------------------------------------------------------------------

FColor AEnemyAceEncounter::GetPlacementColor() const
{
	return EnemyAceEncounterConstants::PlacementColor;
}

FString AEnemyAceEncounter::GetConfigurationProblem() const
{
	if (not Meeting.AceUnit.GetIsSet() || Meeting.AceUnit.Kind != EEnemyPlacementUnitKind::Vehicle)
	{
		return TEXT("pick a tank for the ace");
	}
	for (const FEnemyAceEscortPost& Escort : Meeting.Escorts)
	{
		if (not Escort.Unit.GetIsSet())
		{
			return TEXT("an escort post has no unit picked");
		}
	}
	return FString();
}

void AEnemyAceEncounter::BuildEditorShapes(FEnemyPlacementShapes& OutSummary, FEnemyPlacementShapes& OutDetail) const
{
	using namespace EnemyAceEncounterConstants;
	const FVector AceLocation = GetActorLocation();
	const FVector ExitLocation = GetActorTransform().TransformPosition(Meeting.ExitPoint);
	OutSummary.AddCircle(AceLocation, EditorPostRadius, PlacementColor, EditorLineThickness);
	OutSummary.AddCircle(ExitLocation, Meeting.Settings.ExitArrivalRadius, PlacementColor, EditorLineThickness);
	OutSummary.ArrowLines.Add(FDebugRenderSceneProxy::FArrowLine(AceLocation, ExitLocation, PlacementColor));
	for (const FEnemyAceEscortPost& Escort : Meeting.Escorts)
	{
		OutSummary.AddCircle(GetActorTransform().TransformPosition(Escort.Post.GetLocation()), EditorPostRadius,
		                     EnemyPlacementColors::GetDimmed(PlacementColor, 0.6f), EditorLineThickness);
	}
}
