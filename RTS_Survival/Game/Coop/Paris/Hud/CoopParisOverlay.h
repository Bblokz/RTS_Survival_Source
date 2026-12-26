// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CoopParisHudModel.h"
#include "RTS_Survival/GameUI/SteelSkin/RTSSteelSkin.h"

#include "CoopParisOverlay.generated.h"

class UCanvasPanel;

/**
 * @brief The screen at the end of a match on Coop_Paris, in the steel look of the co-op screens. Built in code like
 * UCoopHudOverlay, so it needs no asset of its own.
 */
UCLASS()
class UCoopParisOverlay : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Covers the screen and gives the mouse to the button. */
	void ShowResult(const FCoopParisStageText& Text, bool bIsVictory);

protected:
	virtual void NativeOnInitialized() override;

private:
	void LeaveMatch() const;

	UPROPERTY()
	FRTSSteelSkin M_Skin;
	UPROPERTY()
	TObjectPtr<UCanvasPanel> M_Canvas = nullptr;
};
