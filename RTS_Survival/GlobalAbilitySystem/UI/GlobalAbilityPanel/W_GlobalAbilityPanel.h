// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "W_GlobalAbilityPanel.generated.h"

class UButton;
class UGlobalAbilitiesManager;
class UW_GA_Description;
class UGlobalAbility;
class UW_GA_Item;
/**
 * @brief The HUD's global ability sidebar: filled with the loaded abilities by the abilities manager and asked
 * by other HUD elements which screen space it covers while open.
 */
UCLASS(meta=(DisableNativeTick))
class UW_GlobalAbilityPanel : public UUserWidget
{
	GENERATED_BODY()
	
	public:
	void InitWithLoadedAbilities(TArray<TObjectPtr<UGlobalAbility>> LoadedAbilities,
		UGlobalAbilitiesManager* Manager);
	
	UW_GA_Description* GetDescription() const {return Description;}
	TArray<UW_GA_Item*> GetAbilityItems() const;

	/**
	 * @brief Hotkey entry point: clicks the slot's ability button only when the player could click it themselves.
	 * @param SlotIndex Zero-based slot from the top of the sidebar (IA_GlobalAbility1 = 0).
	 * @return True when the ability was asked to activate.
	 */
	bool TryActivateAbilityFromHotkey(const int32 SlotIndex) const;

	/**
	 * @brief The screen space the open sidebar covers, so HUD elements on the same edge can keep clear of it.
	 * @param OutRects Desktop space rects of the ability slots and the toggle button; empty while the sidebar is
	 * collapsed, hidden or without abilities.
	 */
	void GetOpenSidebarRects(TArray<FSlateRect>& OutRects) const;

	protected:
	virtual void NativeOnInitialized() override;
	
	UPROPERTY( blueprintReadOnly, meta=(BindWidget))
	TObjectPtr<UW_GA_Item> GlobalAbility_1;
	UPROPERTY( blueprintReadOnly, meta=(BindWidget))
	TObjectPtr<UW_GA_Item> GlobalAbility_2;
	UPROPERTY( blueprintReadOnly, meta=(BindWidget))
	TObjectPtr<UW_GA_Item> GlobalAbility_3;
	UPROPERTY( blueprintReadOnly, meta=(BindWidget))
	TObjectPtr<UW_GA_Item> GlobalAbility_4;
	UPROPERTY( blueprintReadOnly, meta=(BindWidget))
	TObjectPtr<UW_GA_Item> GlobalAbility_5;
	UPROPERTY( blueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UW_GA_Item> GlobalAbility_6;
	UPROPERTY( blueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UW_GA_Item> GlobalAbility_7;
	UPROPERTY( blueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UW_GA_Item> GlobalAbility_8;

	UPROPERTY( blueprintReadOnly, meta=(BindWidget))
	TObjectPtr<UW_GA_Description> Description;

	// The arrow that opens and closes the sidebar; the Blueprint graph handles its click.
	UPROPERTY( blueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UButton> M_PanelButton;

};
