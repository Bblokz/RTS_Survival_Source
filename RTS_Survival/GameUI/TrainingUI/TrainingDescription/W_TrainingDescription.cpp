#include "W_TrainingDescription.h"

#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/RichTextBlock.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/CostWidget/W_CostDisplay.h"
#include "RTS_Survival/GameUI/UnitDescription/W_TacticalIconRows.h"
#include "RTS_Survival/GameUI/UnitDescription/W_UnitDescriptionPanel.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Utils/RTSRichTextConverters/FRTSRichTextConverter.h"

namespace TrainingDescriptionPlacement
{
	// PLATE_WIDTH in place_unit_descriptions.py.
	constexpr float PlateWidth = 640.f;
	// The plates' art starts this far inside their widgets, so two plates that touch overlap by this much each.
	constexpr float PlateRim = 12.f;
	// BP_W_Requirement draws its plate to the left of its slot's right edge, wider than the slot itself.
	constexpr float RequirementPlateReach = 320.f;
	// Under the training menu (99), its building column (98) and the requirement panel, so it slides out from behind them.
	constexpr int32 RequirementLayersBelowColumn = 1;
	constexpr int32 DescriptionLayersBelowColumn = 2;
}

void UW_TrainingDescription::SetTrainingDescriptionVisibility(const bool bVisible, const FTrainingWidgetState& TrainingWidgetState)
{
	if(bVisible)
	{
		// It lies over the battlefield and has nothing to click.
		SetVisibility(ESlateVisibility::HitTestInvisible);
		OnUpdateForWidgetState(TrainingWidgetState);
		MoveBesideOpenPanels(TrainingWidgetState.GetIsLockedByRequirement());
		M_Slide.Open();
		ApplySlide();
	}
	else
	{
		// NativeTick collapses it at the end of the slide.
		M_Slide.Close();
		if (M_Slide.GetIsFullyClosed())
		{
			SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	M_HoveredOption = bVisible ? TrainingWidgetState.ItemID : FTrainingOption();
}

void UW_TrainingDescription::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (not M_Slide.Advance(InDeltaTime))
	{
		return;
	}
	ApplySlide();
	if (M_Slide.GetIsFullyClosed())
	{
		SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UW_TrainingDescription::ApplySlide()
{
	SetRenderTranslation(FVector2D(M_Slide.GetOffset(), 0.f));
	SetRenderOpacity(M_Slide.GetEasedAlpha());
}

void UW_TrainingDescription::PlaceBesideTrainingMenu(UCanvasPanel* HudCanvas, const UWidget* ActionBar,
                                                     const UWidget* TrainingBuildingColumn,
                                                     const UWidget* RequirementPanel)
{
	using namespace TrainingDescriptionPlacement;
	const UCanvasPanelSlot* const ActionBarSlot = IsValid(ActionBar) ? Cast<UCanvasPanelSlot>(ActionBar->Slot) : nullptr;
	const UCanvasPanelSlot* const ColumnSlot = IsValid(TrainingBuildingColumn)
		                                           ? Cast<UCanvasPanelSlot>(TrainingBuildingColumn->Slot)
		                                           : nullptr;
	UCanvasPanelSlot* const RequirementSlot = IsValid(RequirementPanel)
		                                          ? Cast<UCanvasPanelSlot>(RequirementPanel->Slot)
		                                          : nullptr;
	if (not IsValid(HudCanvas) || not ActionBarSlot || not ColumnSlot || not RequirementSlot)
	{
		RTSFunctionLibrary::ReportError("The training description needs the training menu, the requirement panel and the "
			"action UI on canvases.\n See UW_TrainingDescription::PlaceBesideTrainingMenu");
		return;
	}
	const auto GetLeftEdge = [](const UCanvasPanelSlot& PanelSlot)
	{
		return PanelSlot.GetPosition().X - PanelSlot.GetAlignment().X * PanelSlot.GetSize().X;
	};
	const float RequirementRightEdge = GetLeftEdge(*RequirementSlot) + RequirementSlot->GetSize().X;
	M_SidePlacement.RightEdge = GetLeftEdge(*ColumnSlot) + PlateRim;
	M_SidePlacement.RightEdgeBesideRequirement = RequirementRightEdge - RequirementPlateReach + 2.f * PlateRim;
	M_SidePlacement.bIsPlaced = true;

	// The height only has to be there: the plate stands on the bottom edge and grows upward.
	const float SlotHeight = -ActionBarSlot->GetPosition().Y;
	UCanvasPanelSlot* const DescriptionSlot = HudCanvas->AddChildToCanvas(this);
	const FVector2D BottomRight(1.f, 1.f);
	DescriptionSlot->SetAnchors(FAnchors(BottomRight.X, BottomRight.Y));
	DescriptionSlot->SetAlignment(BottomRight);
	DescriptionSlot->SetAutoSize(false);
	DescriptionSlot->SetSize(FVector2D(PlateWidth, SlotHeight));
	DescriptionSlot->SetPosition(FVector2D(M_SidePlacement.RightEdge, ActionBarSlot->GetPosition().Y));
	DescriptionSlot->SetZOrder(ColumnSlot->GetZOrder() - DescriptionLayersBelowColumn);
	RequirementSlot->SetZOrder(ColumnSlot->GetZOrder() - RequirementLayersBelowColumn);
}

void UW_TrainingDescription::MoveBesideOpenPanels(const bool bIsRequirementShown) const
{
	UCanvasPanelSlot* const DescriptionSlot = Cast<UCanvasPanelSlot>(Slot);
	if (not M_SidePlacement.bIsPlaced || not DescriptionSlot)
	{
		return;
	}
	const float RightEdge = bIsRequirementShown
		                        ? M_SidePlacement.RightEdgeBesideRequirement
		                        : M_SidePlacement.RightEdge;
	DescriptionSlot->SetPosition(FVector2D(RightEdge, DescriptionSlot->GetPosition().Y));
}

void UW_TrainingDescription::SetTrainingMenuManager(UTrainingMenuManager* TrainingMenuManager)
{
	M_TrainingMenuManager = TrainingMenuManager;
}

void UW_TrainingDescription::SetResourceManager(const TWeakObjectPtr<UPlayerResourceManager> PlayerResourceManager)
{
	M_PlayerResourceManager = PlayerResourceManager;
}


FText UW_TrainingDescription::GetTrainingTimeDisplay(const FTrainingOption TrainingOption, const float TimeToTrain) const
{

	if(GetIsValidTrainingMenuManager())
	{
		const FTrainingOptionState OptionState =  M_TrainingMenuManager->GetTrainingOptionState(TrainingOption);
		const FText TrainText = OptionState.UnitType == EAllUnitType::UNType_Squad ? FText::FromString("train") : FText::FromString("build");
		const FText TimeText = FText::FromString(FString::SanitizeFloat(TimeToTrain));
		return FText::Format(FText::FromString("Time to {0}: <DisplayAmount>{1} sec</>"), TrainText, TimeText);
	}
	return FText::FromString("Error");
}

bool UW_TrainingDescription::GetIsValidTrainingMenuManager() const
{
	if(IsValid(M_TrainingMenuManager))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("TrainingMenuManager is not valid in GetIsValidTrainingMenuManager"
		"\n at function UW_TrainingDescription::GetIsValidTrainingMenuManager");
	return false;
}

bool UW_TrainingDescription::GetIsValidCostDisplay() const
{
	if(IsValid(CostDisplay))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("CostDisplay is not valid in GetIsValidCostDisplay"
		"\n at function UW_TrainingDescription::GetIsValidCostDisplay");
	return false;
}

void UW_TrainingDescription::UpdateCostDisplayForTrainingOption(const FTrainingOption& TrainingOption) const
{
	if(not GetIsValidPlayerResourceManager() || not GetIsValidCostDisplay())
	{
		return;	
	}
	bool bIsValidData = false;
	const TMap<ERTSResourceType, int32>  Costs = M_PlayerResourceManager->GetResourceCostsOfTrainingOption(TrainingOption, bIsValidData);
	if(not bIsValidData)
	{
		RTSFunctionLibrary::ReportError("Training option is not valid in UpdateCostDisplayForTrainingOption"
			"\n at function UW_TrainingDescription::UpdateCostDisplayForTrainingOption");
		return;
	}
	CostDisplay->SetupCost(Costs);
	
}

void UW_TrainingDescription::OnUpdateForWidgetState(const FTrainingWidgetState& TrainingWidgetState)
{
	OnShowTrainingDescription(TrainingWidgetState);
	UpdateCostDisplayForTrainingOption(TrainingWidgetState.ItemID);
	UpdateDropOffLineForTrainingOption(TrainingWidgetState.ItemID);
	if (not (M_HoveredOption == TrainingWidgetState.ItemID))
	{
		UpdateDescriptionPanel(TrainingWidgetState.ItemID);
	}
}

void UW_TrainingDescription::UpdateDescriptionPanel(const FTrainingOption& TrainingOption) const
{
	if (IsValid(TacticalIconRows))
	{
		// OnShowTrainingDescription has set the picture by now.
		TacticalIconRows->ShowForPortrait(Cast<UImage>(GetWidgetFromName(TEXT("M_TrainingImage"))));
	}
	const bool bHasPanel = IsValid(DescriptionPanel) && DescriptionPanel->ShowTrainingOption(TrainingOption);
	if (UWidget* const TableText = GetWidgetFromName(TEXT("RichContextBlock")))
	{
		TableText->SetVisibility(bHasPanel ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
}

void UW_TrainingDescription::UpdateDropOffLineForTrainingOption(const FTrainingOption& TrainingOption) const
{
	URichTextBlock* RichDropOff = Cast<URichTextBlock>(GetWidgetFromName(TEXT("RichDropOff")));
	if (not IsValid(RichDropOff))
	{
		return;
	}
	const FText DropOffText = GetDropOffLineText(TrainingOption);
	// The description panel has a line with an icon for the drop-offs.
	if (DropOffText.IsEmpty() || IsValid(DescriptionPanel))
	{
		RichDropOff->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	RichDropOff->SetText(DropOffText);
	RichDropOff->SetVisibility(ESlateVisibility::HitTestInvisible);
}

FText UW_TrainingDescription::GetDropOffLineText(const FTrainingOption& TrainingOption)
{
	if (TrainingOption.UnitType != EAllUnitType::UNType_Nomadic)
	{
		return FText::GetEmpty();
	}
	// Bay counts and bins mirror the unload stations on the trucks (BP_HQUnloadStation two bays, refinery knuckle
	// crane and metal depot elevator one bay each); the refinery refuses metal and the depot refuses radixite.
	switch (static_cast<ENomadicSubtype>(TrainingOption.SubtypeValue))
	{
	case ENomadicSubtype::Nomadic_GerHq:
		// Takes both resources: no resource colour.
		return FText::FromString("2x Drop-offs (Radixite, Metal)");
	case ENomadicSubtype::Nomadic_GerRefinery:
		return FRTSRichTextConverter::MakeRTSRichText("1x Drop-off (Radixite)", ERTSRichText::Text_Radixite);
	case ENomadicSubtype::Nomadic_GerMetalVault:
		return FRTSRichTextConverter::MakeRTSRichText("1x Drop-off (Metal)", ERTSRichText::Text_Metal);
	default:
		return FText::GetEmpty();
	}
}

bool UW_TrainingDescription::GetIsValidPlayerResourceManager() const
{
	if (M_PlayerResourceManager.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("Player resource manager is not valid."
		"\n see UW_TrainingDescription::GetIsValidPlayerResourceManager.");
	return false;
}



