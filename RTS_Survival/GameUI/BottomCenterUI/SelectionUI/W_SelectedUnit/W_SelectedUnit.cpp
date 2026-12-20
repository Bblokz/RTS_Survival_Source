// Copyright (C) Bas Blokzijl - All rights reserved.


#include "W_SelectedUnit.h"
#include "Blueprint/WidgetTree.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/TacticalIcons/W_TacticalUnitIcon.h"
#include "RTS_Survival/GameUI/TacticalIcons/W_TacticalUnitIconCorners.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectableActorObjectsMaster.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectablePawnMaster.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"

#include "Components/Button.h"
#include "Components/Image.h"
#include "RTS_Survival/GameUI/BottomCenterUI/SelectionUI/W_SelectionPanel/W_SelectionPanel.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Slate/SlateBrushAsset.h"
#include "Input/Reply.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"

namespace RTSSelectionIcon
{
	template<typename TUnit>
	URTSComponent* Find(const TArray<TUnit*>& Selected, const FSelectedUnitsWidgetState& State)
	{
		const int32 Index = State.SelectionArrayIndex;
		if (not Selected.IsValidIndex(Index) || not IsValid(Selected[Index]))
		{
			return nullptr;
		}
		auto* const Unit = Selected[Index]->template FindComponentByClass<URTSComponent>();
		return Unit && Unit->GetUnitType() == State.UnitID.UnitType && Unit->GetUnitSubType() == State.UnitID.SubtypeValue
			? Unit : nullptr;
	}
}

void UW_SelectedUnit::BindTacticalSelection(const FSelectedUnitsWidgetState* State)
{
	if (not WidgetTree)
	{
		return;
	}
	const auto* const Controller = Cast<ACPPController>(GetOwningPlayer());
	URTSComponent* Source = nullptr;
	if (State && Controller && Controller->IsInspectingAlly())
	{
		AActor* const Target = Controller->GetPrimarySelectedUnit();
		Source = IsValid(Target) ? Target->FindComponentByClass<URTSComponent>() : nullptr;
	}
	else if (State && Controller)
	{
		Source = RTSSelectionIcon::Find(Controller->TSelectedPawnMasters, *State);
		Source = Source ? Source : RTSSelectionIcon::Find(Controller->TSelectedSquadControllers, *State);
		Source = Source ? Source : RTSSelectionIcon::Find(Controller->TSelectedActorsMasters, *State);
	}
	WidgetTree->ForEachWidget([Source](UWidget* Widget)
	{
		if (auto* const Corners = Cast<UW_TacticalUnitIconCorners>(Widget))
		{
			Corners->BindMatchUnit(Source);
		}
		else if (auto* const Plate = Cast<UW_TacticalUnitIcon>(Widget))
		{
			Plate->BindMatchUnit(Source);
		}
	});
}

void UW_SelectedUnit::SetupSelectedUnitWidget(const FSelectedUnitsWidgetState& WidgetState)
{
	CacheSelectedUnitState(WidgetState);
	BP_SetupSelectedUnitWidget(WidgetState);
	if (FRTSPlayers::HasMatchRoles())
	{
		BindTacticalSelection(&WidgetState);
	}
	if (not IsValid(SelectedUnitButton))
	{
		return;
	}
	switch (WidgetState.WidgetType)
	{
	case ESelectedWidgetType::NotPrimary:
		SelectedUnitButton->SetStyle(M_NotPrimary);
		break;
	case ESelectedWidgetType::PrimarySameType:
		SelectedUnitButton->SetStyle(M_PrimaryTypeBtnStyle);
		break;
	case ESelectedWidgetType::PrimarySelected:
		SelectedUnitButton->SetStyle(M_PrimaryUnitBtnStyle);
		break;
	}
}

void UW_SelectedUnit::InitSelectionPanelOwner(UW_SelectionPanel* InOwner)
{
	if (not IsValid(InOwner))
	{
		RTSFunctionLibrary::ReportError(TEXT("UW_SelectedUnit::InitSelectionPanelOwner called with null owner."));
		return;
	}
	M_SelectionPanelOwner = InOwner;
}

void UW_SelectedUnit::OnClickedSelectedUnit()
{
	if (not GetIsValidSelectionPanelOwner())
	{
		return;
	}

	constexpr float DoubleClickThresholdSeconds = 0.30f;
	const UWorld* CurrentWorld = GetWorld();
	if (not IsValid(CurrentWorld))
	{
		M_SelectionPanelOwner.Get()->HandleSelectedUnitClicked(M_CurrentWidgetState);
		return;
	}

	const float CurrentTimeSeconds = CurrentWorld->GetTimeSeconds();
	const bool bIsDoubleClick =
		(CurrentTimeSeconds - M_LastSelectedUnitClickTimeSeconds) <= DoubleClickThresholdSeconds;
	M_LastSelectedUnitClickTimeSeconds = CurrentTimeSeconds;

	if (bIsDoubleClick)
	{
		M_SelectionPanelOwner.Get()->HandleSelectedUnitDoubleClicked(M_CurrentWidgetState);
		return;
	}

	M_SelectionPanelOwner.Get()->HandleSelectedUnitClicked(M_CurrentWidgetState);
}

FReply UW_SelectedUnit::NativeOnMouseButtonDoubleClick(
	const FGeometry& InGeometry,
	const FPointerEvent& InMouseEvent
)
{
	const FReply ParentReply = Super::NativeOnMouseButtonDoubleClick(InGeometry, InMouseEvent);
	if (InMouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return ParentReply;
	}
	if (not GetIsValidSelectionPanelOwner())
	{
		return ParentReply;
	}

	M_SelectionPanelOwner.Get()->HandleSelectedUnitDoubleClicked(M_CurrentWidgetState);
	return FReply::Handled();
}

void UW_SelectedUnit::CacheSelectedUnitState(const FSelectedUnitsWidgetState& NewState)
{
	M_CurrentWidgetState = NewState;
}

void UW_SelectedUnit::SetImage(USlateBrushAsset* ImageBrushAsset)
{
	if (not IsValid(SelectedUnitImage) || not IsValid(ImageBrushAsset))
	{
		return;
	}

	SelectedUnitImage->SetBrushFromAsset(ImageBrushAsset);
}

bool UW_SelectedUnit::GetIsValidSelectionPanelOwner() const
{
	if (M_SelectionPanelOwner.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportError(TEXT("UW_SelectedUnit: selection panel owner is invalid."));
	return false;
}
