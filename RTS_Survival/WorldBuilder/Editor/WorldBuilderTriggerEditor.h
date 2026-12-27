// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTrigger.h"
#include "WorldBuilderTriggerClipboard.h"
#include "WorldBuilderTriggerSearch.h"

class AWorldBuilderObjectStage;
class FWorldBuilderMissionEditor;
class FWorldBuilderTriggerLog;
class UWorldBuilderCatalog;
struct FWorldBuilderDocument;
struct FWorldBuilderObject;

/** What the commands of the trigger screen work on. */
enum class EWorldBuilderTriggerFocus : uint8
{
	Nothing,
	Folder,
	Trigger,
	Statement,
	Variable
};

/** Whether the trigger screen covers the map while the trigger tool is open. */
enum class EWorldBuilderTriggerView : uint8
{
	Screen,
	// The next click on the map chooses the value of a field.
	Pick,
	// The player looks at a place on the map.
	Look
};

/** Whole triggers that the player can start from. */
enum class EWorldBuilderTriggerTemplate : uint8
{
	Ambush,
	ExtraObjective,
	Reinforcements,
	Alarm,
	RepeatingWaves,
	DestroyObjective,
	HoldOut,
	Escort,
	HiddenEnemies,
	BossWave,
	// Keep last: the number of templates.
	Count
};

/** Where a statement stands in its trigger. A condition of an If/Then/Else stands among the actions. */
struct FWorldBuilderStatementPlace
{
	EWorldBuilderStatementRole Role = EWorldBuilderStatementRole::Event;
	int32 Index = INDEX_NONE;
	EWorldBuilderTriggerPart Part = EWorldBuilderTriggerPart::Main;

	bool operator==(const FWorldBuilderStatementPlace& Other) const = default;
};

/**
 * @brief The commands of the trigger screen: what is chosen, and everything that changes the triggers of the map. Part of
 * FWorldBuilderMissionEditor, through which each change becomes one step of undo.
 */
class FWorldBuilderTriggerEditor
{
public:
	/** All three must outlive this. */
	void Begin(FWorldBuilderMissionEditor& MissionEditor, FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog);

	// Choosing
	void SelectNothing();
	void SelectFolder(int32 Id);
	void SelectTrigger(int32 Id);
	/** Chooses a line of the chosen trigger. */
	void SelectStatement(const FWorldBuilderStatementPlace& Place);
	void SelectVariable(int32 Id);
	/** After undo and redo: the chosen line can have another place in its trigger, or be gone. */
	void FollowLine(const FWorldBuilderMission& Before);
	/** @return What is really there: undo can take the chosen thing away. */
	EWorldBuilderTriggerFocus GetFocus() const;
	int32 GetSelectedFolder() const;
	int32 GetSelectedTrigger() const { return M_TriggerId; }
	const FWorldBuilderTrigger* GetTrigger() const;
	const FWorldBuilderStatementPlace& GetPlace() const { return M_Place; }
	/** @return The chosen line, or the source of the chosen step of one of its numbers: what the fields on the screen belong to. */
	const FWorldBuilderStatement* GetStatement() const;
	/** @return The chosen line itself. */
	const FWorldBuilderStatement* GetLine() const;
	/** Shows where one step of a calculated number of the chosen line gets its number. @param Step INDEX_NONE for the line. */
	void SelectStep(int32 Step);
	/** @return The place of the chosen step in the numbers of the line, or INDEX_NONE. */
	int32 GetStep() const;
	const FWorldBuilderVariable* GetVariable() const;

	// Changing. All return whether something changed.
	bool AddFolder();
	bool AddTrigger();
	bool AddTemplate(EWorldBuilderTriggerTemplate Template);
	/** @return Whether the map can still have the objective that the triggers of a template decide, when they decide one. */
	bool GetHasRoomForTemplate(EWorldBuilderTriggerTemplate Template) const;
	/** Adds a trigger that decides an objective and chooses it; the objective must be one that a trigger decides. */
	bool AddObjectiveTrigger(int32 Objective);
	/** Lets a trigger that decides objectives decide this one, instead of the trigger that did so before. */
	bool BindObjective(int32 TriggerId, int32 Objective);
	/**
	 * @brief Adds a line with values that work, as far as the map has them, below the chosen line and chooses it. With an If
	 * chosen, or one of its conditions, a new condition belongs to that If. An If gets its Then and Else.
	 */
	bool AddStatement(EWorldBuilderStatementKind Kind);
	/** @return Whether the chosen part of the trigger has room for one more, and has such lines at all. */
	bool GetCanAdd(EWorldBuilderStatementRole Role) const;
	/** @return Whether a line of this kind may stand where a new one would go. */
	bool GetIsAllowed(EWorldBuilderStatementKind Kind) const;
	bool GetCanAddVariable() const;
	/** Adds a variable and chooses it. */
	bool AddVariable(EWorldBuilderVariableType Type = EWorldBuilderVariableType::Number);
	/** Adds a variable of the type that the field needs and names it in the chosen line, which stays chosen. */
	bool AddVariableForLine(EWorldBuilderField Field = EWorldBuilderField::Variable);
	/** Adds a trigger below the chosen one and names it in the chosen line, which stays chosen. */
	bool AddTriggerForLine();
	void SetVariableStart(int32 Start, bool bIsFinal);
	void SetVariableStartText(const FString& Text, bool bIsFinal);
	/** @param Key Something of the map that fits the variable, or INDEX_NONE to begin the match empty. */
	void SetVariableStartKey(int32 Key);
	bool DeleteSelected();
	/** Gives the chosen folder, trigger or variable a name. */
	void Rename(const FString& Name, bool bIsFinal);
	/** @param Step -1 for one place up, 1 for one place down. */
	bool MoveSelected(int32 Step);
	/**
	 * @brief Puts a trigger at a place of the list and chooses it; the others keep their order.
	 * @param FolderId INDEX_NONE for the triggers in no folder.
	 * @param BeforeId A trigger of that folder, or INDEX_NONE for the end of it.
	 */
	bool PlaceTrigger(int32 Id, int32 FolderId, int32 BeforeId);
	/** @param BeforeId INDEX_NONE for the end. */
	bool PlaceFolder(int32 Id, int32 BeforeId);
	/** @param BeforeId INDEX_NONE for the end. */
	bool PlaceVariable(int32 Id, int32 BeforeId);
	bool ToggleEnabled();
	bool ToggleInitiallyOn();
	// The numbers of the chosen line that the match works out
	bool GetCanAddStep(EWorldBuilderField Field) const;
	/** Adds a step to a number and chooses it when its source asks for something. The first one makes the number a calculated one. */
	bool AddStep(EWorldBuilderField Field, EWorldBuilderStatementKind Source);
	/** Lets the chosen step get its number elsewhere. */
	bool ChangeSource(EWorldBuilderStatementKind Source);
	void SetOperation(int32 Step, EWorldBuilderOperation Operation);
	/** Takes a step out; without the last one the number is a written one again. */
	bool RemoveStep(int32 Step);
	/** Makes a calculated number a written one again. */
	void WriteNumber(EWorldBuilderField Field);
	void EditTrigger(const FText& Label, TFunctionRef<void(FWorldBuilderTrigger&)> Change, bool bIsFinal = true);
	/** Changes what GetStatement returns. */
	void EditStatement(const FText& Label, TFunctionRef<void(FWorldBuilderStatement&)> Change, bool bIsFinal = true);
	/** Gives what the chosen way to find a place still needs a value that works, as far as the map has one. */
	void FillPlace(FWorldBuilderStatement& Statement) const;
	/** Closes a change that is still waiting for its final value. */
	void FinishEdit();

	// Clipboard
	/** @param Clipboard That of the session, instead of one of its own; call it after Begin. */
	void UseClipboard(const TSharedRef<FWorldBuilderTriggerClipboard>& Clipboard, const TSharedRef<FWorldBuilderDocument>& Map);
	/** @param Log Of the last match, which learns here which of its triggers are deleted; may be null. Call it after Begin. */
	void WatchLog(const TSharedPtr<FWorldBuilderTriggerLog>& Log) { M_Log = Log; }
	bool Copy();
	bool Cut();
	bool Paste();
	/** Copy and paste in one, which leaves what was copied before alone. */
	bool Duplicate();
	bool GetCanPaste() const;
	/**
	 * @brief Keeps what was copied on its objectives when one was added or taken away: they are named by their place in the
	 * list. The mission editor calls this after every change, undo and redo.
	 */
	void FollowObjectives();

	// Where something is used
	/** Lets the list show only the triggers that use this thing, until ForgetUse. */
	void ShowUses(const FWorldBuilderTriggerUse& Use);
	void ForgetUse() { M_Use.Reset(); }
	/** For when one is deleted: an objective is known by its place in the list, which another one has then. */
	void ForgetUseOfObjectives();
	/** @return What the shown triggers use; unset for all triggers, and when the thing is gone from the map. */
	TOptional<FWorldBuilderTriggerUse> GetUse() const;

	// The map behind the screen
	EWorldBuilderTriggerView GetView() const { return M_View; }
	/** Lets the player click the value of a field of the chosen line on the map. */
	void StartPick(EWorldBuilderField Field);
	EWorldBuilderField GetPickedField() const { return M_PickedField; }
	void StartLook() { M_View = EWorldBuilderTriggerView::Look; }
	/** @return False when the screen was not left for the map. */
	bool ReturnToScreen();
	/** Undo can put another line in the place of the one that waits for a click on the map, so the choosing ends. */
	void StopPick();
	/** Takes what is under the cursor for the field, and returns to the screen when it fits. */
	void Press(const FVector2D& Ground, const FWorldBuilderObject* ObjectUnderCursor);
	/** Everything on the map that the chosen trigger names. */
	void Draw(AWorldBuilderObjectStage& Stage) const;

private:
	/** Changes the chosen line itself, also while a step of it is chosen. */
	void EditLine(const FText& Label, TFunctionRef<void(FWorldBuilderStatement&)> Change, bool bIsFinal = true);
	/** @return A new source for a number, with values that work as far as the map has them. */
	FWorldBuilderStatement MakeSource(EWorldBuilderStatementKind Kind) const;
	/** @return A new line whose fields for things of the map name the first one that fits. */
	FWorldBuilderStatement MakeStatement(EWorldBuilderStatementKind Kind) const { return MakeStatementFor(Kind, GetTrigger()); }
	/** @param For The trigger that gets the line, or null for one that is not there yet: it cannot use what others know. */
	FWorldBuilderStatement MakeStatementFor(EWorldBuilderStatementKind Kind, const FWorldBuilderTrigger* For) const;
	/** @return The folder that a new trigger belongs in. */
	int32 GetFolderForNew() const;
	/**
	 * @brief Puts triggers below the chosen one, gives them free ids and chooses the first of them.
	 * @param bFindsObjectives Whether those that decide an objective get one that is free, or else a new one.
	 * @param NewVariables What the triggers need on the map, in the same step of undo.
	 */
	bool InsertTriggers(const FText& Label, TArray<FWorldBuilderTrigger> Triggers, bool bFindsObjectives = false,
	                    const TArray<FWorldBuilderVariable>& NewVariables = {});
	/** @return A line of a template: a force in it is one of the side that the template means, or nothing when the map has none. */
	FWorldBuilderStatement MakeTemplateStatement(EWorldBuilderStatementKind Kind) const;
	bool PasteTrigger();
	/** The line may come from before the enemy got another faction, or from a map with another one. */
	void FitEnemyUnit(FWorldBuilderStatement& Line) const;
	/** Adds them in a step of undo that stays open for what needs them. */
	void AddNeededVariables(const FText& Label, const TArray<FWorldBuilderVariable>& NewVariables);
	/** @return Where a new line goes, with its index; call it only with a trigger chosen. */
	FWorldBuilderStatementPlace FindPlaceForNew(EWorldBuilderStatementRole Role) const;
	/** @param Lines One line, or a whole If/Then/Else. @return Whether they fit where a new line goes. */
	bool GetCanInsert(const TArray<FWorldBuilderStatement>& Lines) const;
	/** @param bIsFromElsewhere Whether the events and actions that the lines name are those of another trigger. */
	bool InsertStatements(const FText& Label, const TArray<FWorldBuilderStatement>& Lines,
	                      const TArray<FWorldBuilderVariable>& NewVariables = {}, bool bIsFromElsewhere = false);
	/** @return The chosen line, or all lines of the chosen If/Then/Else; empty for its Then and Else. */
	TArray<FWorldBuilderStatement> ListChosenLines() const;
	void EditVariable(const FText& Label, TFunctionRef<void(FWorldBuilderVariable&)> Change, bool bIsFinal);
	void RenameVariable(const FString& Name, bool bIsFinal);
	bool DeleteFolder();
	bool DeleteTrigger();
	bool DeleteStatement();
	bool DeleteVariable();
	bool MoveFolder(int32 Step);
	bool MoveTrigger(int32 Step);
	bool MoveStatement(int32 Step);
	bool MoveVariable(int32 Step);
	/** @return The key of what is under the cursor, or INDEX_NONE when nothing there fits the field. */
	int32 FindUnderCursor(const FVector2D& Ground, const FWorldBuilderObject* ObjectUnderCursor) const;
	/** @return The smallest region around a place, or INDEX_NONE. */
	int32 FindRegionAt(const FVector2D& Ground) const;

	FWorldBuilderMissionEditor* M_MissionEditor = nullptr;
	FWorldBuilderDocument* M_Document = nullptr;
	TWeakObjectPtr<const UWorldBuilderCatalog> M_Catalog;

	int32 M_FolderId = INDEX_NONE;
	int32 M_TriggerId = INDEX_NONE;
	int32 M_VariableId = INDEX_NONE;
	// Its index is INDEX_NONE while the trigger itself is chosen.
	FWorldBuilderStatementPlace M_Place;
	// Among the numbers of that line; undo can take it away.
	int32 M_Step = INDEX_NONE;

	TSharedRef<FWorldBuilderTriggerClipboard> M_Clipboard = MakeShared<FWorldBuilderTriggerClipboard>();
	TSharedPtr<FWorldBuilderTriggerLog> M_Log;
	TOptional<FWorldBuilderTriggerUse> M_Use;
	// An objective is named by its place, which means another one when some are added or taken away.
	int32 M_UseObjectives = 0;

	EWorldBuilderTriggerView M_View = EWorldBuilderTriggerView::Screen;
	EWorldBuilderField M_PickedField = EWorldBuilderField::Region;
};
