// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "Blueprint/UserWidget.h"
#include "CoreMinimal.h"
#include "RTS_Survival/GameUI/SteelSkin/RTSSteelSkin.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderCoopStatus.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderNetSkirmish.h"

#include "W_WorldBuilderCoopHud.generated.h"

class UBorder;
class UCanvasPanel;
class UTextBlock;
class UVerticalBox;

/**
 * @brief Shows both people on a custom map what to destroy or who else plays, and at the end who won. The objectives of
 * the other missions run on the host only, so this reads AWorldBuilderCoopStatus instead.
 */
UCLASS()
class UW_WorldBuilderCoopHud : public UUserWidget
{
	GENERATED_BODY()

public:
	/** @param Objectives One line each, in the order of the map. */
	void InitObjectives(const TArray<FText>& Objectives);
	/** @param Players One line for each player of a skirmish. */
	void InitPlayers(const TArray<FWorldBuilderNetPlayerLine>& Players);
	/** @param Viewer Player number of the person at this PC. */
	void Refresh(const AWorldBuilderCoopStatus& Status, int32 Viewer);

protected:
	virtual void NativeOnInitialized() override;

private:
	void AddList(const FText& Title, const TArray<FText>& Lines);
	void RefreshPlayers(uint8 PlayersOut);
	/** @param bIsOver Whether the match is also decided for the other person; otherwise this one may keep watching. */
	void ShowResult(EWorldBuilderCoopResult Result, bool bIsOver);
	void AddResultButtons(UVerticalBox& Lines, bool bIsOver);
	void KeepWatching();
	void LeaveMatch() const;

	UPROPERTY()
	FRTSSteelSkin M_Skin;

	UPROPERTY()
	TObjectPtr<UCanvasPanel> M_Canvas = nullptr;

	UPROPERTY()
	TArray<TObjectPtr<UTextBlock>> M_Lines;

	UPROPERTY()
	TObjectPtr<UBorder> M_ResultShade = nullptr;

	TArray<FText> M_Objectives;
	TArray<int32> M_ShownTargetsLeft;
	// Empty in co-op.
	TArray<FWorldBuilderNetPlayerLine> M_Players;
	uint8 M_ShownPlayersOut = 0;
	EWorldBuilderCoopResult M_ShownResult = EWorldBuilderCoopResult::Running;
	bool bM_ShownIsOver = false;
};
