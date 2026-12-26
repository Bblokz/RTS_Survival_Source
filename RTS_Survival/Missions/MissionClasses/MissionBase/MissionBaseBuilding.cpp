// Copyright (C) Bas Blokzijl - All rights reserved.

// UMissionBase: base-building tutorial helpers (training restriction, nomadic and building expansion queries).

#include "RTS_Survival/Missions/MissionClasses/MissionBase/MissionBase.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/GameUI/TutorialHighlight/TutorialHighlightSubsystem.h"
#include "RTS_Survival/Missions/TutorialMarker/TutorialGoldMarker.h"

#include "EngineUtils.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/Missions/MissionWidgets/W_Mission.h"
#include "RTS_Survival/Missions/TrainingRestriction/MissionTrainingRestrictionSubsystem.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace MissionBaseBuilding
{
	UMissionTrainingRestrictionSubsystem* GetRestriction(const UWorld* World)
	{
		if (not IsValid(World))
		{
			RTSFunctionLibrary::ReportError("Mission training restriction: the mission has no world.");
			return nullptr;
		}
		return World->GetSubsystem<UMissionTrainingRestrictionSubsystem>();
	}

	bool GetIsOwnedByPlayer(const URTSComponent* RTSComponent)
	{
		return IsValid(RTSComponent) && FRTSPlayers::IsHumanPlayer(RTSComponent->GetOwningPlayer());
	}
}

void UMissionBase::RestrictPlayerTrainingTo(const TArray<FTrainingOption>& AllowedOptions)
{
	if (UMissionTrainingRestrictionSubsystem* Restriction = MissionBaseBuilding::GetRestriction(GetWorld()))
	{
		Restriction->RestrictTo(AllowedOptions);
	}
}

void UMissionBase::AllowPlayerTrainingOptions(const TArray<FTrainingOption>& OptionsToAllow)
{
	if (UMissionTrainingRestrictionSubsystem* Restriction = MissionBaseBuilding::GetRestriction(GetWorld()))
	{
		Restriction->AllowOptions(OptionsToAllow);
	}
}

void UMissionBase::ClearPlayerTrainingRestriction()
{
	if (UMissionTrainingRestrictionSubsystem* Restriction = MissionBaseBuilding::GetRestriction(GetWorld()))
	{
		Restriction->ClearRestriction();
		Restriction->ClearExpansionRestrictions();
	}
	if (auto* const Highlights = GetWorld() ? GetWorld()->GetSubsystem<UTutorialHighlightSubsystem>() : nullptr)
	{
		Highlights->ClearHighlights();
	}
}

void UMissionBase::HighlightPlayerTrainingOptions(const TArray<FTrainingOption>& Options)
{
	if (auto* const Highlights = GetWorld() ? GetWorld()->GetSubsystem<UTutorialHighlightSubsystem>() : nullptr)
	{
		Highlights->SetTrainingHighlights(Options);
	}
}

void UMissionBase::HighlightPlayerBuildingExpansions(const ENomadicSubtype Owner,
                                                     const TArray<EBuildingExpansionType>& Types)
{
	if (auto* const Highlights = GetWorld() ? GetWorld()->GetSubsystem<UTutorialHighlightSubsystem>() : nullptr)
	{
		Highlights->SetBuildingExpansionHighlights(Owner, Types);
	}
}

void UMissionBase::RestrictPlayerBuildingExpansionsTo(const ENomadicSubtype Owner,
                                                      const TArray<EBuildingExpansionType>& AllowedTypes)
{
	if (UMissionTrainingRestrictionSubsystem* Restriction = MissionBaseBuilding::GetRestriction(GetWorld()))
	{
		Restriction->RestrictExpansionsTo(Owner, AllowedTypes);
	}
}

void UMissionBase::HighlightPlayerResourceConverters(const TArray<EBuildingExpansionType>& ConverterTypes,
                                                     UMaterialInterface* RingMaterial)
{
	UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	const TSet<EBuildingExpansionType> RequestedTypes(ConverterTypes);
	for (TActorIterator<ABuildingExpansion> It(World); It; ++It)
	{
		ABuildingExpansion* const Expansion = *It;
		if (not IsValid(Expansion) || Expansion->GetStatus() != EBuildingExpansionStatus::BXS_Built)
		{
			continue;
		}
		const URTSComponent* const RTSComponent = Expansion->GetRTSComponent();
		if (not MissionBaseBuilding::GetIsOwnedByPlayer(RTSComponent)
			|| not RequestedTypes.Contains(RTSComponent->GetSubtypeAsBxpSubtype()))
		{
			continue;
		}
		if (auto* const Marker = World->SpawnActor<ATutorialGoldMarker>())
		{
			Marker->InitMarker(Expansion, RingMaterial);
		}
	}
}

void UMissionBase::SetMissionObjectiveText(const FText& Title, const FText& Description)
{
	MissionWidgetState.MissionTitle = Title;
	MissionWidgetState.MissionDescription = Description;
	if (not GetHasMissionWidget())
	{
		return;
	}
	M_MissionWidget->RefreshMissionWidget(MissionWidgetState);
}

void UMissionBase::SetObjectivePlateShown(const bool bShow)
{
	// Only a running stage that owns a plate can lend it out; the start and the end handle the plate themselves.
	if (bHideObjectivePlate || MissionState.bIsMissionComplete || not MissionState.bIsTriggered)
	{
		return;
	}
	if (bShow == GetIsObjectivePlateShown())
	{
		return;
	}
	if (bShow)
	{
		ReacquireObjectivePlate();
		return;
	}
	ReleaseObjectivePlate();
}

void UMissionBase::ReleaseObjectivePlate()
{
	// Flagged first: freeing a plate the stage never got must not report an error.
	bM_IsObjectivePlateReleased = true;
	MarkWidgetAsFree();
	// The pooled plate may go to another stage; this stage's text updates must not reach it.
	M_MissionWidget.Reset();
}

void UMissionBase::ReacquireObjectivePlate()
{
	if (not GetIsValidMissionManager())
	{
		return;
	}
	UW_Mission* const Plate = M_MissionManager->OnMissionRequestSetupWidget(this);
	if (not IsValid(Plate))
	{
		return;
	}
	bM_IsObjectivePlateReleased = false;
	bM_HasRequestedMissionWidget = true;
	M_MissionWidget = Plate;
	Plate->InitMissionWidget(MissionWidgetState, this, bIsTextOnlyMission, bStartAsCollapsedWidget);
	Plate->StartConvoyCountdown(M_MissionManager->FindComponentByClass<UMissionScheduler>());
	M_MissionManager->OnMissionObjectivePlateReturned();
}

TArray<ANomadicVehicle*> UMissionBase::GetPlayerNomadicsOfType(const ENomadicSubtype NomadicSubtype) const
{
	TArray<ANomadicVehicle*> PlayerNomadics;
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return PlayerNomadics;
	}
	for (TActorIterator<ANomadicVehicle> It(World); It; ++It)
	{
		if (FRTSNetRole::GetIsLingeringDeadPawn(*It))
		{
			continue;
		}
		ANomadicVehicle* Nomadic = *It;
		if (not IsValid(Nomadic))
		{
			continue;
		}
		const URTSComponent* RTSComponent = Nomadic->GetRTSComponent();
		if (not MissionBaseBuilding::GetIsOwnedByPlayer(RTSComponent)
			|| RTSComponent->GetSubtypeAsNomadicSubtype() != NomadicSubtype)
		{
			continue;
		}
		PlayerNomadics.Add(Nomadic);
	}
	return PlayerNomadics;
}

bool UMissionBase::GetIsNomadicDeployedAsBuilding(const ANomadicVehicle* NomadicVehicle) const
{
	return IsValid(NomadicVehicle) && NomadicVehicle->GetNomadicStatus() == ENomadStatus::Building;
}

int32 UMissionBase::GetPlayerBuiltBuildingExpansionCountOfTypes(
	const TArray<EBuildingExpansionType>& BuildingExpansionTypes) const
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || BuildingExpansionTypes.IsEmpty())
	{
		return 0;
	}
	const TSet<EBuildingExpansionType> RequestedTypes(BuildingExpansionTypes);
	int32 BuiltCount = 0;
	for (TActorIterator<ABuildingExpansion> It(World); It; ++It)
	{
		const ABuildingExpansion* BuildingExpansion = *It;
		if (not IsValid(BuildingExpansion) || BuildingExpansion->GetStatus() != EBuildingExpansionStatus::BXS_Built)
		{
			continue;
		}
		const URTSComponent* RTSComponent = BuildingExpansion->GetRTSComponent();
		if (MissionBaseBuilding::GetIsOwnedByPlayer(RTSComponent)
			&& RequestedTypes.Contains(RTSComponent->GetSubtypeAsBxpSubtype()))
		{
			++BuiltCount;
		}
	}
	return BuiltCount;
}
