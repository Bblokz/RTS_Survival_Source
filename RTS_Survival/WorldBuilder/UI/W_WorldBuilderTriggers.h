// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RTS_Survival/GameUI/SteelSkin/RTSSteelSkin.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStatementTexts.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderValidation.h"
#include "WorldBuilderRowWindow.h"
#include "WorldBuilderTriggerDrag.h"
#include "WorldBuilderUnitFilter.h"

#include "W_WorldBuilderTriggers.generated.h"

class UBorder;
class UCanvasPanel;
class UHorizontalBox;
class UImage;
class UPanelWidget;
class UScrollBox;
class UTextBlock;
class UTexture2D;
class UVerticalBox;
class UW_WorldBuilder;
class UWorldBuilderButton;
class UWorldBuilderEditor;
class UWorldBuilderField;
class UWorldBuilderPictureButton;
class UWorldBuilderTextArea;
class FWorldBuilderTriggerLog;
struct FWorldBuilderEventValue;
struct FWorldBuilderParts;
struct FWorldBuilderTriggerLogLine;

/** One command of the trigger screen: a button in its bar, a line in its menu and a key. */
struct FWorldBuilderTriggerCommand
{
	// Of the editor's icons, without T_WB_. Empty for one that is only in the menu.
	const TCHAR* Icon = TEXT("");
	FText Name;
	// What the player reads, such as Ctrl + T.
	FText KeyName;
	FKey Key;
	bool bWithCtrl = false;
	bool bWithShift = false;
	bool bIsInMenu = false;
	// Starts a new group of buttons.
	bool bStartsGroup = false;
	TFunction<bool()> GetCanRun;
	TFunction<void()> Run;
	// Its button shows what the check of the map found.
	bool bHasCheckBadge = false;
};

/** One line of a window that asks the player to choose something. */
struct FWorldBuilderPickerRow
{
	FText Category;
	FText Name;
	FText Owner;
	FText Position;
	FText Hint;
	// The search finds the line by these too.
	FText Words;
	// A texture or a slate brush.
	FSoftObjectPath Picture;
	// Units only.
	EWorldBuilderUnitFilter OfUnit = EWorldBuilderUnitFilter::All;
	// Its name has the colour of what only the match knows.
	EWorldBuilderSentenceValue Value = EWorldBuilderSentenceValue::None;
	TFunction<void()> Choose;
};

/** The window that asks the player to choose something. */
struct FWorldBuilderPicker
{
	FText Title;
	FText Confirm;
	// Shown when there is nothing to choose.
	FText Empty;
	TArray<FWorldBuilderPickerRow> Rows;
	// Of Rows, or INDEX_NONE.
	int32 Chosen = INDEX_NONE;
	// Empty for all of them.
	FText Category;
	EWorldBuilderUnitFilter Filter = EWorldBuilderUnitFilter::All;
	FString Search;
	// When a line was clicked last; a second click soon after takes it.
	double ClickedAt = 0.0;
};

/** A line on the screen that a right click chooses. */
struct FWorldBuilderTriggerLine
{
	TWeakObjectPtr<UWidget> Widget;
	TFunction<void()> Select;
	bool bIsChosen = false;
	// What a drag of the line moves.
	WorldBuilderTriggerDrag::FItem Item;
};

/** What a line of the lists shows. */
struct FWorldBuilderLineLook
{
	FText Text;
	// Of the editor's icons, without T_WB_.
	const TCHAR* Icon = TEXT("");
	FSlateColor Color;
	float Indent = 0.f;
	bool bIsChosen = false;
	bool bIsBold = false;
	// Takes as many lines as the text needs, for a narrow column.
	bool bWraps = false;
	// The same text with colours, or empty.
	TArray<FWorldBuilderSentencePart> Pieces;
	// The chosen line uses what this one is about.
	bool bIsLit = false;
	// Of the text: exactly, or at most, for what stands right behind it. 0 when it takes all the room.
	float TextWidth = 0.f;
	float MostTextWidth = 0.f;
};

/** A line below an event or action for one of the values that it gives. */
struct FWorldBuilderValueLine
{
	TWeakObjectPtr<UWidget> Widget;
	// From the left of the line to its picture.
	float Left = 0.f;
	bool bIsLast = false;
	// By the chosen line.
	bool bIsUsed = false;
};

/** The arrow on the button that shows the values of a line. */
struct FWorldBuilderFoldArrow
{
	TWeakObjectPtr<UWidget> Widget;
	bool bIsOpen = false;
};

/** A value in the box beside the fields that one click puts into a field. */
struct FWorldBuilderValueButton
{
	TWeakObjectPtr<UWorldBuilderButton> Button;
	EWorldBuilderField Field = EWorldBuilderField::Place;
};

/** The widgets of the trigger screen that change after it was made. */
USTRUCT()
struct FWorldBuilderTriggerWidgets
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UHorizontalBox> Bar = nullptr;

	// Over the button of the map check.
	UPROPERTY()
	TObjectPtr<UImage> CheckBadge = nullptr;

	UPROPERTY()
	TObjectPtr<UWorldBuilderField> Search = nullptr;

	UPROPERTY()
	TObjectPtr<UScrollBox> List = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> ListNote = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> ContentTitle = nullptr;

	UPROPERTY()
	TObjectPtr<UScrollBox> Content = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> DetailTitle = nullptr;

	UPROPERTY()
	TObjectPtr<UScrollBox> Fields = nullptr;

	UPROPERTY()
	TObjectPtr<UScrollBox> About = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> ProblemTitle = nullptr;

	// How many there are.
	UPROPERTY()
	TObjectPtr<UTextBlock> ProblemNote = nullptr;

	// Between the problems and the last match; empty without a match to show.
	UPROPERTY()
	TObjectPtr<UVerticalBox> ProblemTabs = nullptr;

	UPROPERTY()
	TObjectPtr<UScrollBox> Problems = nullptr;

	// In the present detail; null when it has none.
	UPROPERTY()
	TObjectPtr<UWorldBuilderField> NameField = nullptr;

	UPROPERTY()
	TObjectPtr<UWorldBuilderTextArea> CommentField = nullptr;

	// The window or menu over the screen.
	UPROPERTY()
	TObjectPtr<UWidget> Popup = nullptr;

	UPROPERTY()
	TObjectPtr<UScrollBox> PickerCategories = nullptr;

	UPROPERTY()
	TObjectPtr<UScrollBox> PickerList = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> PickerHint = nullptr;

	UPROPERTY()
	TObjectPtr<UWorldBuilderField> PickerSearch = nullptr;

	// The buttons for kinds of units beside the search; empty when the window is not about units.
	UPROPERTY()
	TObjectPtr<UHorizontalBox> PickerFilters = nullptr;
};

/** What the player drags in the list on the left. */
USTRUCT()
struct FWorldBuilderTriggerDragState
{
	GENERATED_BODY()

	// The name beside the cursor. Like the mark it is only there during a drag.
	UPROPERTY()
	TObjectPtr<UWidget> Plate = nullptr;

	// Shows where it would go.
	UPROPERTY()
	TObjectPtr<UImage> Mark = nullptr;

	// All rows of the list, also those without widgets.
	TArray<WorldBuilderTriggerDrag::FRow> Rows;
	// The line under the pressed mouse button, from before the drag begins.
	WorldBuilderTriggerDrag::FItem Item;
	FVector2D PressedAt = FVector2D::ZeroVector;
	WorldBuilderTriggerDrag::FTarget Target;
	bool bHasBegun = false;
};

/**
 * @brief The trigger editor: a screen of its own over the builder, laid out like the one of StarCraft II. The list of triggers
 * is on the left, the lines of the chosen trigger are in the middle with the values of the chosen line below them, and the
 * problems of all triggers are on the right.
 * Built in code; it changes the map only through FWorldBuilderTriggerEditor. Docs/WorldBuilder/UILayout.md has the layout.
 */
UCLASS()
class UW_WorldBuilderTriggers : public UUserWidget
{
	GENERATED_BODY()

public:
	// Of a line in the list on the left.
	static constexpr float ListLineHeight = 30.f;
	// Of the triggers in a folder.
	static constexpr float ListFolderIndent = 26.f;

	/** Call right after creating the widget; both outlive it. */
	void InitScreen(UW_WorldBuilder& Builder, UWorldBuilderEditor& Editor);

	void OpenStatementPicker(EWorldBuilderStatementRole Role);
	/** Asks for the value of a field of the chosen line. */
	void OpenValuePicker(EWorldBuilderField Field);
	/** Asks where a calculated number comes from. */
	void OpenSourcePicker(TFunction<void(EWorldBuilderStatementKind)> Choose);
	/** Does what a key of the player does. */
	void PressKey(const FKeyEvent& KeyEvent) { (void)NativeOnPreviewKeyDown(GetCachedGeometry(), KeyEvent); }
	void ScrollFieldsToEnd() const;
	void OpenTemplatePicker();
	/** Explains the trigger editor. */
	void OpenTutorial(int32 Chapter = 0);
	void OpenFolderPicker();
	/** Asks what the new variable holds, and makes it. */
	void OpenVariablePicker();
	/** Asks for something of the map that the chosen variable begins with. */
	void OpenVariableStartPicker();
	/** Shows or hides the values that a line of the chosen trigger gives to the lines below it. */
	void ToggleValues(const FWorldBuilderStatementPlace& Place);
	/** @return Whether the values of that line are shown. */
	bool GetShowsValues(const FWorldBuilderStatementPlace& Place) const;
	/** Puts a value of an event or action into the field of the chosen line that it fits. @return Whether there is one. */
	bool UseValue(int32 Key, bool bIsPlace);
	/** Asks for a variable whose value the text of the chosen line shows. */
	void OpenTextVariablePicker();
	/** @param Place From the top left corner of the screen. */
	void OpenMenu(const FVector2D& Place);
	/** Shows only the lines of the open window whose name contains the text. */
	void SearchPicker(const FString& Text);
	/** @param Step Lines further down in the open window; negative for up. */
	void MovePicker(int32 Step);
	/** Takes the chosen line of the open window. */
	void ConfirmPicker();
	/** Shows only one kind of units in the open window, together with what the search leaves. */
	void FilterPicker(EWorldBuilderUnitFilter Filter);
	void ClosePopup();
	bool GetIsPopupOpen() const;
	const FWorldBuilderPicker& GetPicker() const { return M_Picker; }
	/** Shows only triggers with the text in their name, comment or lines. */
	void SearchTriggers(const FString& Text);
	/** Shows all triggers again. */
	void ClearSearch();
	/** Deletes what is chosen. After a trigger the next one of the list is chosen, never one that the search hides. */
	void DeleteChosen();
	void CutChosen();
	/** Pastes, and shows all triggers when the search would hide the new one. */
	void PasteCopy();
	void DuplicateChosen();
	void ShowPasted(bool bIsPasted);
	/** @return The ids of the triggers that the list shows. */
	TArray<int32> ListFound() const;
	/** Shows what the triggers did in the last match instead of the problems. */
	void ShowLog(bool bShowsLog);
	/** @return The log of the last match when it played the map that is open, or null. */
	const FWorldBuilderTriggerLog* FindLog() const;
	/** @return Whether the chosen event, condition or action is in the visible part of its list. */
	bool GetIsChosenLineInView() const;
	/** Brings the widgets up to date; runs before each frame. The automatic tests need it when nothing is drawn. */
	void UpdateWidgets();
	/**
	 * @brief These do what dropping a line of the list there does, without a mouse. Call them outside events of widgets.
	 * @return Whether something changed.
	 */
	bool DropTrigger(int32 Id, const WorldBuilderTriggerDrag::FTarget& Target);
	bool DropFolder(int32 Id, const WorldBuilderTriggerDrag::FTarget& Target);
	bool DropVariable(int32 Id, const WorldBuilderTriggerDrag::FTarget& Target);
	bool GetIsDragging() const { return M_Drag.bHasBegun; }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& KeyEvent) override;
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	                          FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
	                          bool bParentEnabled) const override;

private:
	FWorldBuilderParts Parts() const;
	bool GetIsValidScreen() const;
	FWorldBuilderTriggerEditor& Triggers() const;
	const FWorldBuilderDocument& Document() const;
	const UWorldBuilderCatalog& Catalog() const;
	void RunNextTick(TFunction<void()> Action);
	/** @return Whether a dialog of the builder, the skirmish lobby or a film is over this screen. */
	bool GetIsCovered() const;
	/** Keeps the keyboard, so the keys of the map stay quiet. */
	void KeepFocus();
	/** @return Whether a text field of this screen has the keyboard. */
	bool GetIsTyping() const;
	bool GetIsTypingInDetail() const;
	/** @return Whether the key was for the open window. */
	bool HandlePopupKey(const FKey& Key);
	bool RunCommandOfKey(const FKeyEvent& KeyEvent);
	void HandleEscape();
	void SaveMap();
	void CloseScreen();

	// Commands
	void MakeCommands();
	void MakeAddCommands();
	void MakeChangeCommands();
	void MakeMapCommands();
	void FocusName();
	void FocusComment();

	// Fixed parts
	void BuildTree();
	void BuildBar();
	void AddCommandButton(int32 Index);
	void BuildList();
	void BuildSearch(UVerticalBox& Body);
	void BuildContent();
	void BuildDetail();
	void BuildProblems();
	/** Places a steel panel on the screen. @return Its body. */
	UVerticalBox* AddPanel(const FVector2D& Position, const FVector2D& Size, TObjectPtr<UTextBlock>& OutTitle,
	                       UTextBlock** OutNote = nullptr);

	// Shown again on every change
	FString MakeKey() const;
	void Refresh();
	void RefreshBar();
	/** Shows what the check of the map found, on its button. */
	void RefreshCheckBadge();
	void RefreshList();
	void RefreshContent();
	/** Brings what was chosen last into view. Lines have no height before the frame after they were made. */
	void ScrollToChosen();
	static void ScrollToChosen(const TArray<FWorldBuilderTriggerLine>& Lines, UScrollBox* Body);
	void RefreshDetail();
	void RefreshProblems();

	// The list on the left
	/** Makes the lines of the list that are near its visible part. */
	void BuildListLines();
	/** Follows a list that is scrolled; runs each frame. */
	void KeepLinesInView();
	/** @param Found Ids of the triggers in the folder that the search leaves. */
	void AddFolder(const FWorldBuilderTriggerFolder& Folder, const TArray<int32>& Found);
	void AddFolderLine(const FWorldBuilderTriggerFolder& Folder);
	void AddTriggerRow(int32 Id, int32 FolderId);
	void AddTriggerLine(const FWorldBuilderTrigger& Trigger, float Indent);
	bool GetIsFound(const FWorldBuilderTrigger& Trigger) const;
	/** @return Whether the list shows only some of the triggers. */
	bool GetIsSearching() const;
	void RemoveChosen(TFunctionRef<bool()> Remove);
	/** Says what the triggers in the list use. */
	void AddUseLine();
	bool GetIsBroken(int32 TriggerId) const;
	/** The variables of the map, below the triggers. */
	void AddVariableLines();
	void AddVariableHeading();
	void AddVariableLine(const FWorldBuilderVariable& Variable);
	/** Makes a variable and lets the player write its name. */
	void AddVariable(EWorldBuilderVariableType Type);
	/** @return What the variable holds when a match begins. */
	FText GetStartText(const FWorldBuilderVariable& Variable) const;
	void AddStartField(const FWorldBuilderVariable& Variable);
	void AddStartNumber(const FWorldBuilderVariable& Variable);
	/** The triggers that use the variable. */
	void AddVariableUsers(const FWorldBuilderVariable& Variable);

	// The lines of the chosen trigger
	/** @param Name Empty for the name that such lines have in every trigger. */
	void AddSection(UPanelWidget& Body, const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatementList& List,
	                const FText& Name = FText());
	/** All lines of a list, with a line for adding in each empty part of an If/Then/Else. */
	void AddStatementLines(UPanelWidget& Body, const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatementList& List);
	/** @param Depth How many If/Then/Else are around the line. */
	void AddStatementLine(UPanelWidget& Body, const FWorldBuilderStatement& Statement, const FWorldBuilderStatementPlace& Place,
	                      int32 Depth);
	/** A line that asks what to add. @param Place What is chosen first, which decides where the new line goes. */
	void AddNewLine(UPanelWidget& Body, EWorldBuilderStatementRole Role, const FWorldBuilderStatementPlace& Place, int32 Depth);
	/** @return Whether the check reports an error for this line of the chosen trigger. */
	bool GetIsLineBroken(const FWorldBuilderStatementPlace& Place) const;
	/** The trigger of an objective: when it starts, and below that its parts side by side. */
	void AddObjectiveContent(const FWorldBuilderTrigger& Trigger);
	void AddObjectiveLine(const FWorldBuilderTrigger& Trigger);
	/** The Complete or the Fail part, or what happens when the objective starts. */
	void AddPartColumn(UHorizontalBox& Columns, const FWorldBuilderTrigger& Trigger, EWorldBuilderTriggerPart Part);
	/** Asks which objective the chosen trigger decides. */
	void OpenObjectivePicker();
	/** For each part of the trigger of an objective whether all of its conditions must be true. */
	void AddPartChecks(const FWorldBuilderTrigger& Trigger);
	/** Adds a line that a click or right click chooses. */
	UHorizontalBox* AddLine(UPanelWidget& Body, const FWorldBuilderLineLook& Line, TFunction<void()> Select);
	UWidget* MakeLineText(const FWorldBuilderLineLook& Line);

	// What only the match knows: the values of events and of created units
	/** @return What the line gives to the lines below it. */
	TArray<FWorldBuilderEventValue> ListValuesOf(const FWorldBuilderStatementPlace& Place) const;
	/** The mark that says when the match skips a line, and the button that shows its values. */
	void AddValueMarks(UHorizontalBox& Row, const FWorldBuilderStatement& Statement, const FWorldBuilderStatementPlace& Place,
	                   bool bIsInColumn);
	/** A line for each value that the line above gives, when the player has opened them. */
	void AddValueLines(UPanelWidget& Body, const FWorldBuilderStatementPlace& Place, const FWorldBuilderLineLook& Above);
	/** A question mark that explains something while the cursor is on it. */
	UWidget* MakeQuestionMark(const FText& Tip, TFunction<void()> Select);
	/** @return Whether the chosen line uses the value. */
	bool GetIsUsedByChosen(int32 Key, bool bIsPlace) const;
	/** The box beside the fields with the values that the chosen line can use. */
	void AddValueBox(const FWorldBuilderStatement& Statement);
	void AddValueRows(UVerticalBox& Body, const FWorldBuilderStatement& Statement, const FText& Heading, const TCHAR* Icon,
	                  const TArray<FWorldBuilderEventValue>& Values);
	void AddValueRow(UVerticalBox& Body, const FWorldBuilderStatement& Statement, const FWorldBuilderEventValue& Value);
	/** @return The field of the chosen line that takes the value: an empty one before a filled one. Unset when none does. */
	static TOptional<EWorldBuilderField> FindFieldFor(const FWorldBuilderStatement& Statement, const FWorldBuilderEventValue& Value);
	/** What the action does when the match does not know a value that it names. */
	void AddElseFields(const FWorldBuilderStatement& Statement);
	void AddElseField(const FWorldBuilderStatement& Statement, EWorldBuilderField Field, const FText& Label);
	void OpenElsePicker(EWorldBuilderField Field);
	/** Joins the values to the line that gives them, and to the chosen line that uses them. */
	void PaintValueLines(const FGeometry& Screen, FSlateWindowElementList& Elements, int32 Layer) const;
	/** From the value under the cursor to the field that would take it. */
	void PaintValueArrow(const FGeometry& Screen, FSlateWindowElementList& Elements, int32 Layer) const;
	/** @return Where a line of the content is, also when it is scrolled out of view. */
	TOptional<FBox2D> FindLineBox(const FGeometry& Screen, const UWidget* Line) const;

	// The problems on the right
	void AddProblem(const FWorldBuilderTriggerIssue& Found);
	/** @param Name Empty for one that is about no trigger. */
	void AddNotice(const FText& Name, const FText& Words, const FSlateColor& Color, TFunction<void()> Select);
	/** Goes to the trigger and the line that have the problem. */
	void SelectProblem(int32 TriggerId, const FWorldBuilderStatementPlace& Place);

	// The last match on the right
	/** Shows the log of a match that the player has just come back from. */
	void ShowNewLog();
	void RefreshProblemTabs();
	void RefreshLog(const FWorldBuilderTriggerLog& Log);
	void AddLogLine(const FWorldBuilderTriggerLog& Log, const FWorldBuilderTriggerLogLine& Line);
	bool GetCanPlayFrom() const;
	void PlayFromTrigger();
	void AddPlayButton();

	// The values of what is chosen
	void ShowNothing();
	void ShowFolder();
	void ShowTrigger(const FWorldBuilderTrigger& Trigger);
	void AddTriggerChecks(const FWorldBuilderTrigger& Trigger);
	/** How often the trigger can run, and how soon again. */
	void AddRunFields(const FWorldBuilderTrigger& Trigger);
	void AddComment(const FWorldBuilderTrigger& Trigger);
	void ShowStatement(const FWorldBuilderStatement& Statement);
	/** What the detail of an If, Then or Else has more than that of another line. */
	void ShowBlockMark(const FWorldBuilderStatement& Statement);
	void ShowVariable(const FWorldBuilderVariable& Variable);
	void AddNameField(const FText& Name);
	void AddSentence(const FWorldBuilderStatement& Statement);
	UWidget* MakeSentenceWord(const FWorldBuilderSentencePart& Part);
	/** The name of a field and the control for its value. */
	void AddField(UPanelWidget& Body, const FWorldBuilderStatement& Statement, const FWorldBuilderFieldInfo& Info);
	/** @return The box for typing the number. */
	UWorldBuilderField* AddNumberField(UPanelWidget& Body, const FWorldBuilderStatement& Statement, const FWorldBuilderFieldInfo& Info);
	/** The steps of a number that the match works out, in the place of the slider. */
	void AddCalculatedField(UPanelWidget& Body, const FWorldBuilderStatement& Statement, const FWorldBuilderFieldInfo& Info);
	/** @param Step Among the numbers of the line. */
	void AddStepRow(UPanelWidget& Body, const FWorldBuilderNumberStep& Step, int32 Index, bool bIsFirst);
	/** The detail of one step of such a number: where it comes from. */
	void ShowSource(const FWorldBuilderStatement& Source);
	/** What the chosen step does with the number before it. */
	void AddOperationButtons(int32 Step);
	void OpenOperationPicker(int32 Step);
	/** A check for each owner that has a base on this map. */
	void AddOwnersField(UPanelWidget& Body, const FWorldBuilderStatement& Statement);
	/** Puts what the map keeps of a text into its box, when that is less than what was typed. */
	void ShowKeptText(EWorldBuilderField Field, const FText& Kept) const;
	void AddTextField(UPanelWidget& Body, const FWorldBuilderStatement& Statement, EWorldBuilderField Field);
	/** Puts the value of a variable, or the name of a value, at the end of the text of the chosen line. @param Id Of its mark. */
	void InsertVariable(int32 Id);
	void AddChoiceField(UPanelWidget& Body, const FWorldBuilderStatement& Statement, const FWorldBuilderFieldInfo& Info);
	/** For everything that is chosen in a window of its own. */
	void AddPickedField(UPanelWidget& Body, const FWorldBuilderStatement& Statement, EWorldBuilderField Field);
	/** @return Whether the map has nothing yet that the field can name. */
	bool GetHasNoChoices(const FWorldBuilderStatement& Statement, EWorldBuilderField Field) const;
	/** Plays or changes the film of the line. */
	void AddFilmButtons(UPanelWidget& Body, const FWorldBuilderStatement& Statement);
	/** @return Words for making what the field names, such as "New region". */
	static FText GetNewText(EWorldBuilderField Field);
	/** @return Whether the map has room for one more. */
	bool GetCanMakeNew(EWorldBuilderField Field) const;
	/** Makes something for the chosen line, or opens the tool that does. */
	void MakeNew(EWorldBuilderField Field);
	void AddMapButtons(UPanelWidget& Body, const FWorldBuilderStatement& Statement, EWorldBuilderField Field);
	void SetFieldKey(EWorldBuilderField Field, int32 Key);
	void SetFieldChoice(EWorldBuilderField Field, uint8 Value);
	/** @return The values that make sense on this map. */
	TArray<uint8> ListChoices(const FWorldBuilderStatement& Statement, const FWorldBuilderFieldInfo& Info) const;
	/** @return The picture that belongs to the value of a field, or an empty path. */
	FSoftObjectPath FindPicture(const FWorldBuilderStatement& Statement, EWorldBuilderField Field) const;

	// Windows over the screen
	UVerticalBox* OpenWindow(const FText& Title, const FVector2D& Size);
	void ShowPopup(UWidget& Popup, const FLinearColor& Shade, const FVector2D* Place);
	/** @return How much height the line takes. */
	float AddMenuLine(UVerticalBox& Column, const FWorldBuilderTriggerCommand& Command);
	void OpenPicker(FWorldBuilderPicker Picker);
	void AddPickerSearch(UVerticalBox& Body);
	void FillPickerFilters();
	void FillPickerCategories();
	void FillPickerList();
	/** Makes the lines of the open window that are near the visible part. */
	void BuildPickerLines();
	void ShowChosenPickerRow();
	void ShowPickerHint();
	void AddPickerRow(int32 Index);
	void ChoosePickerRow(int32 Index);
	/** @return The rows that the category and the search leave, by index. */
	TArray<int32> ListPickerRows() const;
	/** What the map has for a field of the chosen line, and what only the match knows when the field can name that. */
	void AddKeyRows(FWorldBuilderPicker& Picker, const FWorldBuilderStatement& Statement, EWorldBuilderField Field);
	void AddSpeakerRows(FWorldBuilderPicker& Picker, ERTSPortraitTypes Present);
	/** The points of the map, and the ways to find a place in the match. */
	void AddPlaceRows(FWorldBuilderPicker& Picker, const FWorldBuilderStatement& Statement);
	void AddUnitRows(FWorldBuilderPicker& Picker, const FWorldBuilderStatement& Statement, EWorldBuilderField Field);
	void AddChoiceRows(FWorldBuilderPicker& Picker, const FWorldBuilderStatement& Statement, const FWorldBuilderFieldInfo& Info);
	/** A number or text has a window of its own when its word in the sentence is clicked. */
	void OpenValueWindow(const FWorldBuilderFieldInfo& Info);

	UTexture2D* LoadIcon(const TCHAR* Name);
	FSlateBrush LoadBrush(const FSoftObjectPath& Path);

	// Dragging
	/**
	 * @brief Every row of the list on the left goes through here, so that a drag knows the place of each.
	 * @param Height See FWorldBuilderRowWindow::AddRow, also for Add.
	 * @param Item What the row shows, when it can be dragged.
	 * @param FolderId The folder that its trigger is in.
	 */
	void AddListRow(float Height, TFunction<void()> Add, bool bIsChosen = false,
	                const WorldBuilderTriggerDrag::FItem& Item = WorldBuilderTriggerDrag::FItem(), int32 FolderId = INDEX_NONE);
	/** Follows the mouse; runs before each frame. The pressed line has the mouse, so the screen gets no events of it. */
	void UpdateDrag(float DeltaSeconds);
	void RememberPress(const FVector2D& Cursor);
	void BeginDrag();
	void FollowDrag(const FVector2D& Cursor, float DeltaSeconds);
	void ScrollForDrag(float Distance);
	void ShowDragMark();
	/** The mouse button is up. */
	void ReleaseDrag();
	/** Ends the drag without a drop. */
	void StopDrag();
	FText GetDragName() const;
	bool DropItem(const WorldBuilderTriggerDrag::FItem& Item, const WorldBuilderTriggerDrag::FTarget& Target);

	UPROPERTY()
	FRTSSteelSkin M_Skin;

	TWeakObjectPtr<UW_WorldBuilder> M_Builder;

	UPROPERTY()
	TObjectPtr<UWorldBuilderEditor> M_Editor = nullptr;

	UPROPERTY()
	TObjectPtr<UCanvasPanel> M_Canvas = nullptr;

	UPROPERTY()
	FWorldBuilderTriggerWidgets M_Widgets;

	// Kept so that they do not unload between rebuilds.
	UPROPERTY()
	TMap<FSoftObjectPath, TObjectPtr<UObject>> M_Pictures;

	TArray<FWorldBuilderTriggerCommand> M_Commands;
	EWorldBuilderCheckResult M_ShownCheck = EWorldBuilderCheckResult::Fine;
	// The button of each command, by its index; unset for those of the menu.
	TMap<int32, TWeakObjectPtr<UWorldBuilderPictureButton>> M_CommandButtons;
	TArray<FWorldBuilderTriggerLine> M_Lines;
	TArray<FWorldBuilderValueLine> M_ValueLines;
	TArray<FWorldBuilderFoldArrow> M_FoldArrows;
	TArray<FWorldBuilderValueButton> M_ValueButtons;
	// The control of each field of the chosen line that can take a value.
	TMap<EWorldBuilderField, TWeakObjectPtr<UWidget>> M_FieldWidgets;
	// Lines whose values are shown: the trigger, the list and the place in it. Another kind of line there begins closed.
	TMap<FIntVector, EWorldBuilderStatementKind> M_OpenValues;
	TArray<FWorldBuilderTriggerIssue> M_Issues;
	// Ids of the triggers with something in M_Issues that does not work.
	TSet<int32> M_BrokenTriggers;
	// All lines of the list on the left, and of the open window.
	FWorldBuilderRowWindow M_ListRows;
	FWorldBuilderRowWindow M_PickerRows;
	TArray<TFunction<void()>> M_NextTick;
	FWorldBuilderPicker M_Picker;
	TSet<int32> M_ClosedFolders;
	FString M_Search;
	FString M_Key;
	// The line that the content scrolled to last, as a trigger and a place in it.
	FString M_ScrolledTo;
	// The trigger, folder and variable that the list scrolled to last.
	FIntVector M_ListScrolledTo = FIntVector::NoneValue;
	bool bM_ScrollContent = false;
	bool bM_ScrollList = false;
	bool bM_ShowsLog = false;
	// The keyboard goes to these once the detail is built again.
	bool bM_FocusName = false;
	bool bM_FocusComment = false;

	// Dragging
	UPROPERTY()
	FWorldBuilderTriggerDragState M_Drag;
};
