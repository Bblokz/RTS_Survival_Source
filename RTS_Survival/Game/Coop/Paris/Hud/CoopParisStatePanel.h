// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CoopParisHudModel.h"
#include "RTS_Survival/GameUI/SteelSkin/RTSSteelSkin.h"

#include "CoopParisStatePanel.generated.h"

class UImage;
class UOverlay;
class UPanelWidget;
class UProgressBar;
class UTextBlock;
class UVerticalBox;

/** Mark and state of one crown below the hold bar. */
USTRUCT()
struct FCoopParisCrownCell
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UImage> Mark = nullptr;
	UPROPERTY()
	TObjectPtr<UTextBlock> State = nullptr;
};

/**
 * @brief How the match stands: the Soviet hold, who has each crown, the nests, arteries and countdowns. Lies in the mission
 * panel of the tactical map and nowhere else, because the owner wants no more panels in the battlefield view. Built in code.
 */
UCLASS()
class UCoopParisStatePanel : public UUserWidget
{
	GENERATED_BODY()

public:
	void ShowBar(const FCoopParisBar& Bar);
	void ShowLines(const TArray<FCoopParisStateLine>& Lines);
	static FLinearColor GetCrownColour(ECoopParisCrownLook Look);

protected:
	virtual void NativeOnInitialized() override;

private:
	bool GetIsValidParts() const;
	/** One thin frame round everything: the glass of the mission cards runs through the first and last line. */
	void AddFrame(UOverlay& Layers) const;
	/** Collapsed without content: the list would else keep a gap for it. */
	void RefreshVisibility();
	void AddHeadline(UPanelWidget& Column);
	void AddHoldBar(UPanelWidget& Column);
	void AddCrowns(UPanelWidget& Column);
	FSlateColor GetLineColour(ECoopParisLineLook Look) const;
	void ShowCrown(int32 Index, ECoopParisCrownLook Look, bool bIsAttacked);

	UPROPERTY()
	FRTSSteelSkin M_Skin;
	// The hold and the crowns; the lines below outlive them in the last phase.
	UPROPERTY()
	TObjectPtr<UVerticalBox> M_HoldLines = nullptr;
	UPROPERTY()
	TObjectPtr<UVerticalBox> M_StateLines = nullptr;
	UPROPERTY()
	TObjectPtr<UProgressBar> M_HoldBar = nullptr;
	UPROPERTY()
	TObjectPtr<UTextBlock> M_PercentText = nullptr;
	UPROPERTY()
	TObjectPtr<UTextBlock> M_SpeedText = nullptr;
	UPROPERTY()
	FCoopParisCrownCell M_Crowns[CoopParis::CrownCount];

	TOptional<FCoopParisBar> M_Shown;
	TArray<FCoopParisStateLine> M_ShownLines;
};
