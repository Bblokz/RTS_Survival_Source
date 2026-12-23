// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "W_EnemyAcePlate.generated.h"

class UProgressBar;
class UTextBlock;
class UVerticalBox;

/**
 * @brief Name plate of an enemy ace at the top centre of the screen: name, health, kills and one radio line at a time.
 * Builds its own widget tree; AEnemyAceEncounter creates it when the player first sees her.
 */
UCLASS()
class UW_EnemyAcePlate : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetAceName(const FText& DisplayName, const FText& TankName);
	void SetHealth(const float HealthRatio);
	void SetKillCount(const int32 KillCount);
	// One short state line under the health bar, e.g. that she is escaping; empty hides it.
	void SetStateText(const FText& StateText);

	/** @brief Shows a radio line for a few seconds; a new line replaces the last one and empty text is ignored. */
	void ShowRadioLine(const FText& Line);

	bool GetIsShowingRadioLine() const;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;

private:
	UPROPERTY()
	TObjectPtr<UTextBlock> M_NameText = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_KillText = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_StateText = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_RadioText = nullptr;

	UPROPERTY()
	TObjectPtr<UProgressBar> M_HealthBar = nullptr;

	FTimerHandle M_RadioTimerHandle;

	void BuildWidgetTree();
	void AddHealthBar(UVerticalBox& Column);
	UTextBlock* AddTextLine(UVerticalBox& Column, const FName Typeface, const int32 FontSize, const FLinearColor& Color);
	void HideRadioLine();
	bool GetAreWidgetsBuilt() const;
	static void SetTextOrCollapse(UTextBlock& TextBlock, const FText& Text);
};
