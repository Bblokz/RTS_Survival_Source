// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"

#include "W_ActionUIDescription.generated.h"

enum class ENomadicSubtype : uint8;

class UActionUIManager;
enum class EAbilityID : uint8;
class UImage;
class URichTextBlock;
class ICommands;
class UW_CostDisplay;
enum class ETechnology : uint8;
/**
 * @brief Used by action-button hover UI to display metadata shared by every action description blueprint.
 */
UCLASS()
class UW_ActionUIDescription : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable)
	void SetCostsForAbility(const TMap<ERTSResourceType, int32>& ResourceCosts) const;

	void InitActionUIDescription(UActionUIManager* ActionUIManager);

	void RefreshPDMergeDescription(EAbilityID Ability, int32 CustomType);
	void RefreshPDAbilityDescription(int32 CustomType);

protected:
	UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
	TObjectPtr<UW_CostDisplay> M_CostDisplay = nullptr;
	
	UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
	TObjectPtr<UImage> M_ActionItemImage;
	
	UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
	TObjectPtr<URichTextBlock> M_AbilityDescription;
	
	UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
	TObjectPtr<URichTextBlock> M_AbilityTitle;

	// Called from blueprint implementation after getting the right text, title and icon from the data table
	// using the ability and custom type to access a row.
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void SetupDescription(
		const EAbilityID Ability,
		const int32 CustomType,
		const FText& DataTableText_Title,
		const FText& DataTableText_Description,
		UTexture* DataTable_Icon);

	UPROPERTY()
	TWeakObjectPtr<UActionUIManager> M_ActionUIManager;
	bool EnsureIsValidActionUIManager() const;

	bool EnsureIsValidCostDisplay() const;

private:
	void SetDataToTextAndImage(
		const FText& DataTableText_Title,
		const FText& DataTableText_Description,
		UTexture* DataTable_Icon) const;
	void SetImageFromDataTableIcon(UTexture* DataTable_Icon) const;
	FText ConvertEscapedNewLinesForDescription(const FText& DataTableText_Description) const;
	FText CreateMissingTechRequirementsDescription(
		const TArray<ETechnology>& MissingRequiredTechnologies, ENomadicSubtype MissingRequiredBuilding) const;
	/**
	 * @brief Keeps technology hover text useful by replacing the description only while requirements are unmet.
	 * @param Ability Ability id from the hovered action button.
	 * @param CustomType Technology subtype encoded on the hovered ability entry.
	 * @param DataTableText_Title Normal title from the action UI data table.
	 * @param DataTableText_Description Normal description from the action UI data table.
	 * @param DataTable_Icon Normal icon from the action UI data table.
	 */
	void OnOverrideDescriptionForTechnology(
		const EAbilityID Ability,
		const int32 CustomType,
		const FText& DataTableText_Title,
		const FText& DataTableText_Description,
		TObjectPtr<UTexture2D> DataTable_Icon);
};
