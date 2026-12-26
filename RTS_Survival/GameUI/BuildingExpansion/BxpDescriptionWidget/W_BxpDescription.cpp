// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.


#include "W_BxpDescription.h"
#include "Components/Image.h"
#include "Components/RichTextBlock.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/CostWidget/W_CostDisplay.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/GameUI/UnitDescription/W_TacticalIconRows.h"
#include "RTS_Survival/GameUI/UnitDescription/W_UnitDescriptionPanel.h"
#include "RTS_Survival/UnitData/BuildingExpansionData.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"
#include "RTS_Survival/Utils/RTSRichTextConverters/FRTSRichTextConverter.h"

void UW_BxpDescription::SetBxpDescriptionVisibility(const bool bVisible, const EBuildingExpansionType BxpType,
                                                    const bool bIsBuilt)
{
	const ESlateVisibility NewVisibility = bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
	SetVisibility(NewVisibility);
	if (bVisible)
	{
		OnUpdateBxpDescription(BxpType, bIsBuilt);
		if (IsValid(CostDisplay))
		{
			CostDisplay->SetupCost(URTSBlueprintFunctionLibrary::BP_GetPlayerBxpData(BxpType, this).Cost.ResourceCosts);
		}
		if (M_HoveredBxp != BxpType)
		{
			UpdateDescriptionPanel(BxpType);
		}
	}
	M_HoveredBxp = bVisible ? BxpType : EBuildingExpansionType::BXT_Invalid;
}

void UW_BxpDescription::UpdateDescriptionPanel(const EBuildingExpansionType BxpType) const
{
	if (URichTextBlock* const Title = Cast<URichTextBlock>(GetWidgetFromName(TEXT("RichTitle"))))
	{
		// The Blueprint writes the enum name there.
		Title->SetText(FRTSRichTextConverter::MakeRTSRichText(Global_GetBxpDisplayString(BxpType), ERTSRichText::Text_Title));
	}
	if (IsValid(TacticalIconRows))
	{
		// OnUpdateBxpDescription has set the picture by now.
		TacticalIconRows->ShowForPortrait(Cast<UImage>(GetWidgetFromName(TEXT("M_BxpItemImage"))));
	}
	const FTrainingOption Expansion(EAllUnitType::UNType_BuildingExpansion, static_cast<uint8>(BxpType));
	const bool bHasPanel = IsValid(DescriptionPanel) && DescriptionPanel->ShowTrainingOption(Expansion);
	if (UWidget* const BlueprintText = GetWidgetFromName(TEXT("RichContextBlock")))
	{
		BlueprintText->SetVisibility(bHasPanel ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
}

