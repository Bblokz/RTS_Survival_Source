#pragma once

#include "Blueprint/UserWidget.h"
#include "Fonts/SlateFontInfo.h"
#include "W_PauseNotice.generated.h"

class UTextBlock;
class UVerticalBox;

/** @brief FRTSPauseNotice keeps one of these in the viewport while a player pause lasts. It never takes input. */
UCLASS()
class UW_PauseNotice : public UUserWidget
{
	GENERATED_BODY()

public:
	UW_PauseNotice(const FObjectInitializer& ObjectInitializer);

	/**
	 * @brief Cheap to call every frame: a line is only laid out again when its words change.
	 * @param Who Names the player who paused.
	 * @param Hint How to continue; empty hides the line.
	 */
	void SetLines(const FText& Who, const FText& Hint);

protected:
	virtual void NativeOnInitialized() override;

private:
	UPROPERTY()
	FSlateFontInfo M_TitleFont;

	UPROPERTY()
	FSlateFontInfo M_WhoFont;

	UPROPERTY()
	FSlateFontInfo M_HintFont;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_WhoLine;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_HintLine;

	bool GetIsValidWhoLine() const;
	bool GetIsValidHintLine() const;
	UTextBlock* AddLine(UVerticalBox& Lines, const FSlateFontInfo& Font, const FLinearColor& Color, float Gap) const;
};
