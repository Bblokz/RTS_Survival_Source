// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "W_TacticalIconRows.generated.h"

class UImage;
class UTextBlock;
class UUnitDescriptionCatalog;

/**
 * The tactical icons engraved on a unit's picture, each with its one-line meaning, for under the title of the training
 * and building expansion descriptions, and above the stats of the info button description.
 */
UCLASS()
class UW_TacticalIconRows : public UUserWidget
{
	GENERATED_BODY()

public:
	/** @param Portrait The picture widget the description shows; its texture decides the icons. */
	void ShowForPortrait(const UImage* Portrait);

	/** @return Whether the picture has tactical icons; without them the rows are collapsed. */
	bool ShowForPicture(const UObject* PictureResource);

protected:
	virtual void NativeOnInitialized() override;

	// DA_UnitDescriptions, which holds the tactical icon catalog.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Unit Description")
	TObjectPtr<UUnitDescriptionCatalog> Catalog;

private:
	void BuildWidgets();
	UTextBlock* BuildText(const FLinearColor& Color);

	// Left corner of the picture first.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UWidget>> M_Rows;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UImage>> M_Badges;

	// What the unit is, in the highlight colour.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> M_ClassTexts;

	// What that means in play; empty for icons that need no explanation.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> M_MeaningTexts;
};
