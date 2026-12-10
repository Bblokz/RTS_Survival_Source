#include "W_TrainingDescription.h"

#include "Components/RichTextBlock.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/CostWidget/W_CostDisplay.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Utils/RTSRichTextConverters/FRTSRichTextConverter.h"


void UW_TrainingDescription::SetTrainingDescriptionVisibility(const bool bVisible, const FTrainingWidgetState& TrainingWidgetState)
{
	const ESlateVisibility NewVisibility = bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
	SetVisibility(NewVisibility);
	if(bVisible)
	{
		OnUpdateForWidgetState(TrainingWidgetState);
	}
	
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
}

void UW_TrainingDescription::UpdateDropOffLineForTrainingOption(const FTrainingOption& TrainingOption) const
{
	URichTextBlock* RichDropOff = Cast<URichTextBlock>(GetWidgetFromName(TEXT("RichDropOff")));
	if (not IsValid(RichDropOff))
	{
		return;
	}
	const FText DropOffText = GetDropOffLineText(TrainingOption);
	if (DropOffText.IsEmpty())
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



