// Copyright (C) Bas Blokzijl - All rights reserved.


#include "W_ActionUIDescription.h"
#include "Engine/Texture2D.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/UI/PDMergePanel.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilityInput.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"

#include "Components/Image.h"
#include "Components/RichTextBlock.h"
#include "RTS_Survival/GameUI/ActionUI/ActionUIManager/ActionUIManager.h"
#include "RTS_Survival/GameUI/CostWidget/W_CostDisplay.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ResearchTechnologyAbilityComponent/ResearchTechnologyAbilityComp.h"
#include "RTS_Survival/TechTree/Technologies/Technologies.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RTS_Survival/Utils/RTSRichTextConverters/FRTSRichTextConverter.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

void UW_ActionUIDescription::SetCostsForAbility(const TMap<ERTSResourceType, int32>& ResourceCosts) const
{
	if (not EnsureIsValidCostDisplay())
	{
		return;
	}
	if (ResourceCosts.IsEmpty())
	{
		M_CostDisplay->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	M_CostDisplay->SetVisibility(ESlateVisibility::Visible);
	M_CostDisplay->SetupCost(ResourceCosts);
}

void UW_ActionUIDescription::InitActionUIDescription(UActionUIManager* ActionUIManager)
{
	M_ActionUIManager = ActionUIManager;
	(void)EnsureIsValidActionUIManager();
}


void UW_ActionUIDescription::RefreshPDMergeDescription(const EAbilityID Ability, const int32 CustomType)
{
	if (not PDMergeUI::IsPanelAbility(Ability))
	{
		return;
	}

	const ACPPController* Controller = GetOwningPlayer<ACPPController>();
	const AActor* Primary = Controller ? Controller->GetPrimarySelectedUnit() : nullptr;
	SetupDescription(Ability, CustomType, FText::GetEmpty(), FText::GetEmpty(),
		PDMergeUI::CardIconForPrimary(Ability, Primary));
}

void UW_ActionUIDescription::RefreshPDAbilityDescription(const int32 CustomType)
{
	const ACPPController* Controller = GetOwningPlayer<ACPPController>();
	FText Title;
	FText Description;
	if (M_AbilityTitle && M_AbilityDescription && Controller
		&& PDAbilityInput::CardText(Controller->GetPrimarySelectedUnit(), CustomType, Title, Description))
	{
		M_AbilityTitle->SetText(Title);
		M_AbilityDescription->SetText(Description);
	}
}

void UW_ActionUIDescription::SetupDescription(const EAbilityID Ability, const int32 CustomType,
                                              const FText& DataTableText_Title, const FText& DataTableText_Description,
                                              UTexture* DataTable_Icon)
{
	if (not M_ActionItemImage || not M_AbilityDescription || not M_AbilityTitle)
	{
		return;
	}
	if (PDMergeUI::IsPanelAbility(Ability))
	{
		const ACPPController* Controller = GetOwningPlayer<ACPPController>();
		AActor* Primary = Controller ? Controller->GetPrimarySelectedUnit() : nullptr;
		FText Title;
		FText Description;
		if (not PDMergeUI::CardDescription(Primary, Ability, Controller && PDMergeUI::HasMultipleSelections(*Controller),
			Title, Description))
		{
			Title = FText::FromString(TEXT("Sting"));
			Description = FText::FromString(PDMergeUI::Refusal(EPDMergeResult::Unavailable));
		}
		if (M_ActionItemImage->GetBrush().GetResourceObject() != DataTable_Icon)
		{
			M_ActionItemImage->SetBrushFromTexture(Cast<UTexture2D>(DataTable_Icon));
		}
		if (not M_AbilityTitle->GetText().EqualTo(Title))
		{
			M_AbilityTitle->SetText(Title);
		}
		if (not M_AbilityDescription->GetText().EqualTo(Description))
		{
			M_AbilityDescription->SetText(Description);
		}
		return;
	}
	if (Ability == EAbilityID::IdResearchTechnology)
	{
		OnOverrideDescriptionForTechnology(
			Ability,
			CustomType,
			DataTableText_Title,
			DataTableText_Description,
			Cast<UTexture2D>(DataTable_Icon));
		return;
	}

	SetDataToTextAndImage(
		DataTableText_Title,
		DataTableText_Description,
		DataTable_Icon);
}


bool UW_ActionUIDescription::EnsureIsValidActionUIManager() const
{
	if (not M_ActionUIManager.IsValid())
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
			this,
			TEXT("M_ActionUIManager"),
			TEXT("UW_ActionUIDescription::EnsureIsValidActionUIManager"),
			this
		);
		return false;
	}
	return true;
}

bool UW_ActionUIDescription::EnsureIsValidCostDisplay() const
{
	if (IsValid(M_CostDisplay))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		TEXT("M_CostDisplay"),
		TEXT("UW_ActionUIDescription::EnsureIsValidCostDisplay"),
		this
	);
	return false;
}

void UW_ActionUIDescription::SetDataToTextAndImage(const FText& DataTableText_Title,
                                                   const FText& DataTableText_Description, UTexture* DataTable_Icon) const
{
	SetImageFromDataTableIcon(DataTable_Icon);
	M_AbilityDescription->SetText(ConvertEscapedNewLinesForDescription(DataTableText_Description));
	M_AbilityTitle->SetText(DataTableText_Title);
}

void UW_ActionUIDescription::SetImageFromDataTableIcon(UTexture* DataTable_Icon) const
{
	if (not IsValid(DataTable_Icon))
	{
		RTSFunctionLibrary::PrintString("Invalid texture provided for action UI description; ignoring.");
		return;
	}

	UTexture2D* DataTable_Icon_Cast = Cast<UTexture2D>(DataTable_Icon);
	if (not IsValid(DataTable_Icon_Cast))
	{
		RTSFunctionLibrary::PrintString(
			"Texture provided for action UI description is not a UTexture2D; (CAST FAILURE) ignoring.");
		return;
	}

	M_ActionItemImage->SetBrushFromTexture(DataTable_Icon_Cast);
}

FText UW_ActionUIDescription::ConvertEscapedNewLinesForDescription(const FText& DataTableText_Description) const
{
	FString DescriptionString = DataTableText_Description.ToString();
	DescriptionString.ReplaceInline(TEXT("\\n"), TEXT("\n"));
	return FText::FromString(DescriptionString);
}

FText UW_ActionUIDescription::CreateMissingTechRequirementsDescription(
	const TArray<ETechnology>& MissingRequiredTechnologies, const ENomadicSubtype MissingRequiredBuilding) const
{
	FString OverrideDescription = TEXT("<Text_sBad>Missing tech requirements:</>");
	if (MissingRequiredBuilding != ENomadicSubtype::Nomadic_None)
	{
		OverrideDescription += TEXT("\n");
		OverrideDescription += FRTSRichTextConverter::MakeRTSRich(
			TEXT("Build a ") + Global_GetNomadicDisplayName(MissingRequiredBuilding),
			ERTSRichText::Text_Armor);
	}
	for (const ETechnology MissingRequiredTechnology : MissingRequiredTechnologies)
	{
		OverrideDescription += TEXT("\n");
		OverrideDescription += FRTSRichTextConverter::MakeRTSRich(
			Global_GetTechDisplayName(MissingRequiredTechnology),
			ERTSRichText::Text_Armor);
	}

	return FText::FromString(OverrideDescription);
}

void UW_ActionUIDescription::OnOverrideDescriptionForTechnology(const EAbilityID Ability, const int32 CustomType,
                                                                const FText& DataTableText_Title,
                                                                const FText& DataTableText_Description,
                                                                TObjectPtr<UTexture2D> DataTable_Icon)
{
	if (Ability != EAbilityID::IdResearchTechnology)
	{
		SetDataToTextAndImage(DataTableText_Title, DataTableText_Description, DataTable_Icon);
		return;
	}

	if (not EnsureIsValidActionUIManager())
	{
		SetDataToTextAndImage(DataTableText_Title, DataTableText_Description, DataTable_Icon);
		return;
	}

	TWeakInterfacePtr<ICommands> PrimarySelectedUnit = M_ActionUIManager->GetPrimarySelectedICommands();
	if (not PrimarySelectedUnit.IsValid())
	{
		RTSFunctionLibrary::ReportError("No valid primary selected unit in OnOverrideDescriptionForTechnology");
		SetDataToTextAndImage(DataTableText_Title, DataTableText_Description, DataTable_Icon);
		return;
	}

	AActor* PrimarySelectedActor = PrimarySelectedUnit->GetOwnerActor();
	const ETechnology Technology = static_cast<ETechnology>(CustomType);
	const UResearchTechnologyAbilityComp* ResearchTechnologyComp =
		FAbilityHelpers::GetResearchTechnologyAbilityCompOfType(Technology, PrimarySelectedActor);
	if (not IsValid(ResearchTechnologyComp))
	{
		SetDataToTextAndImage(DataTableText_Title, DataTableText_Description, DataTable_Icon);
		return;
	}

	UPlayerTechManager* const PlayerTechManager = FRTSPlayers::HasMatchRoles()
		? FRTSPlayerStates::GetTechManagerOfPlayer(this, FRTSPlayers::GetOwningPlayerOfActor(PrimarySelectedActor))
		: FRTS_Statics::GetPlayerTechManager(PrimarySelectedActor);
	if (not IsValid(PlayerTechManager))
	{
		SetDataToTextAndImage(DataTableText_Title, DataTableText_Description, DataTable_Icon);
		return;
	}

	const TArray<ETechnology> MissingRequiredTechnologies =
		PlayerTechManager->GetMissingRequiredTechnologies(
			ResearchTechnologyComp->GetRequiredTechnologiesForCurrentTechnology());

	const ENomadicSubtype MissingRequiredBuilding = ResearchTechnologyComp->GetIsRequiredBuildingPresent()
		                                                ? ENomadicSubtype::Nomadic_None
		                                                : ResearchTechnologyComp->GetRequiredBuildingForCurrentTechnology();
	if (MissingRequiredTechnologies.IsEmpty() && MissingRequiredBuilding == ENomadicSubtype::Nomadic_None)
	{
		SetDataToTextAndImage(DataTableText_Title, DataTableText_Description, DataTable_Icon);
		return;
	}

	SetDataToTextAndImage(
		DataTableText_Title,
		CreateMissingTechRequirementsDescription(MissingRequiredTechnologies, MissingRequiredBuilding),
		DataTable_Icon);
}
