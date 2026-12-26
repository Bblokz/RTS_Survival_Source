// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RTS_Survival/Game/GameState/HideGameUI/RTSUIElement.h"

#include "W_BerlinRelayProgress.generated.h"

class UTextBlock;

/** @brief Blue seconds of the data transfer, drawn over the Zoo relay bunker while it is held (solo and co-op). */
UCLASS()
class UW_BerlinRelayProgress : public UUserWidget, public IRTSUIElement
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;
	virtual void OnHideAllGameUI(const bool bHide) override;

	/**
	 * @brief Writes the progress; the text only changes with the whole second.
	 * @param Seconds Seconds of the transfer that are done.
	 * @param TotalSeconds Seconds the whole transfer takes.
	 * @param bPaused The transfer stands still: no player infantry inside, or enemies are.
	 */
	void SetProgress(int32 Seconds, int32 TotalSeconds, bool bPaused);

	FText GetShownText() const;

private:
	UPROPERTY()
	TObjectPtr<UTextBlock> M_Text = nullptr;

	int32 M_ShownSeconds = INDEX_NONE;
	int32 M_ShownTotal = INDEX_NONE;
	bool bM_ShownPaused = false;
};
