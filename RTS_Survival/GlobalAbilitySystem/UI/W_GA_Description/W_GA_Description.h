// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/RichTextBlock.h"
#include "RTS_Survival/GameUI/CostWidget/W_CostDisplay.h"
#include "W_GA_Description.generated.h"

class UImage;
struct FGlobalAbilityUISettings;
struct FGLobalAbilityCostState;
enum class ERTSResourceType : uint8;
/**
 * 
 */
UCLASS()
class RTS_SURVIVAL_API UW_GA_Description : public UUserWidget
{
	GENERATED_BODY()

public:
	/** @param MissingResources Costs the player cannot pay right now; shown in red. */
	void ShowDescription(const FGlobalAbilityUISettings& UISettings, const FGLobalAbilityCostState& CostState,
	                     const TSet<ERTSResourceType>& MissingResources,
	                     const FText& OverrideDescription = FText::GetEmpty());
	void HideDescription();

	protected:
	UPROPERTY(meta=(BindWidget), BlueprintReadOnly)
	TObjectPtr< UW_CostDisplay> CostDisplay;
	
	UPROPERTY(meta=(BindWidget), BlueprintReadOnly)
	TObjectPtr<URichTextBlock> Title;
	
	UPROPERTY(meta=(BindWidget), BlueprintReadOnly)
	TObjectPtr<UImage> AbilityIcon;
	
	UPROPERTY(meta=(BindWidget), BlueprintReadOnly)
	TObjectPtr<URichTextBlock> Description;
	
	UPROPERTY(meta=(BindWidget), BlueprintReadOnly)
	TObjectPtr<URichTextBlock> Cooldown;
	
	
};
