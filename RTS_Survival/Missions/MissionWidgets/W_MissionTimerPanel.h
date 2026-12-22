// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "W_MissionTimerPanel.generated.h"

class UCanvasPanel;
class URichTextBlock;
class UVerticalBox;

/** @brief Attach to the primary mission timer's canvas so other HUD panels can see the occupied bounds. */
UCLASS()
class UW_MissionTimerPanel : public UUserWidget
{
	GENERATED_BODY()

public:
	static UW_MissionTimerPanel* FindOn(const UUserWidget& Timer);
	void AttachTo(UCanvasPanel& Canvas);
	void BeginRows();
	/**
	 * @brief Mirror a timer without changing its lifetime or viewport ownership.
	 * @param Label Original rich mission label.
	 * @param Clock Original countdown display.
	 * @return Display to update when the source clock changes.
	 */
	URichTextBlock* AddRow(const URichTextBlock& Label, const URichTextBlock& Clock);
	void Close();

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> M_Rows;

	float M_OpenFraction = 0.f;
	bool bM_Opening = false;

	bool GetIsValidRows() const;
	URichTextBlock* MakeText(const URichTextBlock& Source) const;
	void ApplySlide() const;
};
