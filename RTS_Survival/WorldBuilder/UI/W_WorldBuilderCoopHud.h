// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "Blueprint/UserWidget.h"
#include "CoreMinimal.h"
#include "RTS_Survival/GameUI/SteelSkin/RTSSteelSkin.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderCoopStatus.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderNetSkirmish.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"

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
	/** @param Objectives In the order of the map; each gets a line. */
	void InitObjectives(const TArray<FWorldBuilderObjective>& Objectives);
	/** Hides the line of an objective that a trigger has to start first. */
	void SetIsWaiting(int32 Objective, bool bIsWaiting);
	/** Shows the new title or description of an objective; does nothing for every other action. */
	void ShowObjectiveText(const FWorldBuilderStatement& Action);
	/** Keeps what an action says about the end of the match, for the moment it is over; does nothing for every other action. */
	void NoteEnd(const FWorldBuilderStatement& Action);
	/** @param Players One line for each player of a skirmish. */
	void InitPlayers(const TArray<FWorldBuilderNetPlayerLine>& Players);
	/** @param Viewer Player number of the person at this PC. */
	void Refresh(const AWorldBuilderCoopStatus& Status, int32 Viewer);

protected:
	virtual void NativeOnInitialized() override;

private:
	/** @param bHasDescriptions Whether every line gets a smaller one below it. */
	void AddList(const FText& Title, const TArray<FText>& Lines, bool bHasDescriptions);
	void RefreshObjectives(const TArray<int32>& ObjectivesLeft);
	/** Writes the title, how far it is, and the description of one objective. */
	void ShowObjective(int32 Objective);
	/** @return Whether an objective that is not a bonus has failed, and of what kind it is. */
	TOptional<EWorldBuilderObjectiveKind> FindLostKind() const;
	/** @return Why the match is over: the words of a trigger when they fit, otherwise those of the game. */
	FText GetEndReason(EWorldBuilderCoopResult Result) const;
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

	TArray<FWorldBuilderObjective> M_Objectives;
	// Below each title; the widget tree keeps them.
	TArray<TWeakObjectPtr<UTextBlock>> M_Descriptions;
	TArray<int32> M_ShownLeft;
	// Empty in co-op.
	TArray<FWorldBuilderNetPlayerLine> M_Players;
	// What a trigger wants the end to say; empty for the words of the game.
	FString M_EndText;
	bool bM_IsLostByTrigger = false;
	uint8 M_ShownPlayersOut = 0;
	EWorldBuilderCoopResult M_ShownResult = EWorldBuilderCoopResult::Running;
	bool bM_ShownIsOver = false;
};
