// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RTS_Survival/Player/Abilities.h"
#include "W_ActionCursorIndicator.generated.h"

class UBorder;
class UImage;
class USizeBox;

/**
 * @brief Drawn next to the normal mouse cursor while a command card ability waits for its target click, so the
 * player sees which action the next click gives. UActionCursorIndicatorComponent creates, shows and moves it.
 * Works without a Blueprint; a Blueprint child may restyle it if it keeps M_IndicatorSizeBox, M_IndicatorFrame
 * and M_IndicatorIcon with the same widget types.
 */
UCLASS(BlueprintType, Blueprintable, meta=(DisableNativeTick))
class RTS_SURVIVAL_API UW_ActionCursorIndicator : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;

	/**
	 * @brief Shows the icon of the armed ability; the same artwork as its command card button.
	 * @param IconResource Texture or material of the button; null hides the indicator.
	 * @param AbilityId Armed ability, passed on to Blueprint styling.
	 * @param CustomType Subtype of the armed ability, passed on to Blueprint styling.
	 * @return Whether the indicator is now visible.
	 */
	bool ShowIndicator(UObject* IconResource, const EAbilityID AbilityId, const int32 CustomType);

	void SetDormant();

protected:
	/** @brief Optional Blueprint styling hook, for example a short pop-in animation per ability. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ActionCursorIndicator")
	void BP_OnIndicatorShown(EAbilityID AbilityId, int32 CustomType);

	UPROPERTY(Transient, BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<USizeBox> M_IndicatorSizeBox;

	UPROPERTY(Transient, BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UBorder> M_IndicatorFrame;

	UPROPERTY(Transient, BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UImage> M_IndicatorIcon;

private:
	void Initialize_CreateDefaultLayout();
	void Initialize_StyleDefaultFrame() const;
	bool GetIsLayoutReady() const;
	bool GetIsValidIndicatorIcon() const;
};
