#include "CPPController.h"

#include "CommandTypeDecoder/PlayerCommandTypeDecoder.h"
#include "GameUI_Utils/AGameUIController.h"
#include "RTS_Survival/FOWSystem/FowManager/RTSLocalFog.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectableActorObjectsMaster.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectablePawnMaster.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace RTSInspection
{
	bool Visible(AActor* Unit)
	{
		if (not RTSFunctionLibrary::RTSIsValid(Unit) || FRTSNetRole::GetIsLingeringDeadPawn(Unit))
		{
			return false;
		}
		if (const auto* const Squad = Cast<ASquadController>(Unit))
		{
			return Squad->GetSquadUnitsForNetRoster().ContainsByPredicate([](ASquadUnit* Soldier)
			{
				return Visible(Soldier);
			});
		}
		const auto* const Selection = Unit->FindComponentByClass<USelectionComponent>();
		if (not IsValid(Selection) || not Selection->GetCanBeSelected() || not FRTSLocalFog::Allows(Unit))
		{
			return false;
		}
		if (Unit->IsA<ASquadUnit>())
		{
			return true;
		}
		if (const auto* const Pawn = Cast<ASelectablePawnMaster>(Unit))
		{
			return not Pawn->GetIsHidden();
		}
		const auto* const Structure = Cast<ASelectableActorObjectsMaster>(Unit);
		return IsValid(Structure) && not Structure->bIsHidden;
	}
}

bool ACPPController::TryInspectAlly(AActor* ClickedActor)
{
	const int32 ClickedOwnerId = FRTSPlayers::GetOwningPlayerOfActor(ClickedActor);
	if (FRTSPlayerStates::CanControl(this, ClickedOwnerId))
	{
		if (IsInspectingAlly() && bIsHoldingShift && GetIsClickedUnitSelectable(ClickedActor))
		{
			ClearInspection();
		}
		return false;
	}
	if (not FRTSPlayerStates::CanInspect(this, ClickedOwnerId))
	{
		return false;
	}
	if (bIsHoldingShift || bIsHoldingControl || not RTSInspection::Visible(ClickedActor))
	{
		return true;
	}

	AActor* Target = ClickedActor;
	if (const auto* const Soldier = Cast<ASquadUnit>(ClickedActor))
	{
		Target = Soldier->GetSquadControllerChecked().Get();
	}
	if (not RTSInspection::Visible(Target) || FRTSPlayers::GetOwningPlayerOfActor(Target) != ClickedOwnerId
		|| not GetIsValidGameUIController() || M_InspectionTarget.Get() == Target)
	{
		return true;
	}
	ResetSelectionArrays();
	M_InspectionOwner = ClickedOwnerId;
	M_InspectionTarget = Target;
	ShowInspection(Target);
	return true;
}

void ACPPController::ShowInspection(AActor* Target)
{
	// Only the synchronous panel rebuild sees this unit. Even host-side direct orders use the empty command lists.
	TArray<ASelectablePawnMaster*> Pawns;
	TArray<ASquadController*> Squads;
	TArray<ASelectableActorObjectsMaster*> Structures;
	if (auto* const Squad = Cast<ASquadController>(Target))
	{
		Squads.Add(Squad);
		Squad->SetSquadSelected(true);
	}
	else if (auto* const InspectedPawn = Cast<ASelectablePawnMaster>(Target))
	{
		Pawns.Add(InspectedPawn);
		InspectedPawn->SetUnitSelected(true);
	}
	else if (auto* const Structure = Cast<ASelectableActorObjectsMaster>(Target))
	{
		Structures.Add(Structure);
		Structure->SetUnitSelected(true);
	}
	if (GetIsValidCommandTypeDecoder())
	{
		M_CommandTypeDecoder->ResetAllPlacementEffects();
	}
	M_GameUIController->RebuildGameUIHierarchy(&Pawns, &Squads, &Structures);
}

void ACPPController::ClearInspection()
{
	AActor* const Target = M_InspectionTarget.Get();
	M_InspectionTarget.Reset();
	M_InspectionOwner = INDEX_NONE;
	if (auto* const Squad = Cast<ASquadController>(Target))
	{
		Squad->SetSquadSelected(false);
	}
	else if (auto* const InspectedPawn = Cast<ASelectablePawnMaster>(Target))
	{
		InspectedPawn->SetUnitSelected(false);
	}
	else if (auto* const Structure = Cast<ASelectableActorObjectsMaster>(Target))
	{
		Structure->SetUnitSelected(false);
	}
}

void ACPPController::RefreshInspection()
{
	AActor* const Target = M_InspectionTarget.Get();
	if (RTSInspection::Visible(Target) && FRTSPlayers::GetOwningPlayerOfActor(Target) == M_InspectionOwner
		&& FRTSPlayerStates::CanInspect(this, M_InspectionOwner) && not FRTSPlayerStates::CanControl(this, M_InspectionOwner))
	{
		return;
	}
	ClearInspection();
	RebuildGameUIHierarchy();
}
