// Copyright (C) Bas Blokzijl - All rights reserved.

// The two lists of the trigger screen: all triggers on the left, and the lines of the chosen one.

#include "W_WorldBuilderTriggers.h"

#include "Blueprint/WidgetTree.h"
#include "Components/ButtonSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/WrapBox.h"
#include "Components/SizeBox.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderValueLook.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerLists"

namespace WorldBuilderTriggerListsPrivate
{
	using ERole = EWorldBuilderStatementRole;

	constexpr float LineHeight = UW_WorldBuilderTriggers::ListLineHeight;
	constexpr float LineIcon = 24.f;
	constexpr float LineIconGap = 8.f;
	constexpr float LineLeft = 6.f;
	constexpr float WrappedRim = 3.f;
	constexpr float FolderIndent = UW_WorldBuilderTriggers::ListFolderIndent;
	// Of a short text instead of lines.
	constexpr float NoteHeight = 30.f;

	const FLinearColor ChosenFill(0.05f, 0.16f, 0.34f, 1.f);
	const FLinearColor ChosenRim(0.2f, 0.45f, 0.8f, 1.f);
	const FLinearColor HoveredFill(0.07f, 0.08f, 0.09f, 1.f);

	FText GetRoleName(const ERole Role)
	{
		switch (Role)
		{
		case ERole::Event: return LOCTEXT("Events", "Events");
		case ERole::Condition: return LOCTEXT("Conditions", "Conditions");
		default: return LOCTEXT("Actions", "Actions");
		}
	}

	const TCHAR* GetRoleIcon(const ERole Role)
	{
		switch (Role)
		{
		case ERole::Event: return TEXT("TriggerEvent");
		case ERole::Condition: return TEXT("TriggerCondition");
		default: return TEXT("TriggerAction");
		}
	}

	/** @return How the conditions count, which only matters when there are several. */
	FText GetRoleNote(const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatementList& List)
	{
		if (List.Role != ERole::Condition || Trigger.GetStatements(List.Role, List.Part).Num() < 2)
		{
			return FText();
		}
		return Trigger.GetNeedsAll(List.Part) ? LOCTEXT("AllNote", "all must be true") : LOCTEXT("AnyNote", "one must be true");
	}

	/** Adds a piece of a sentence. In a narrow column each word stands alone, so that the line can break between them. */
	void AddPiece(UPanelWidget& Pieces, const FText& Text, const bool bBreaks, const TFunctionRef<UWidget*(const FText&)> Make)
	{
		if (not bBreaks)
		{
			Pieces.AddChild(Make(Text));
			return;
		}
		TArray<FString> Words;
		Text.ToString().ParseIntoArray(Words, TEXT(" "));
		const bool bStarts = Text.ToString().StartsWith(TEXT(" "));
		const bool bEnds = Text.ToString().EndsWith(TEXT(" "));
		for (int32 Index = 0; Index < Words.Num(); ++Index)
		{
			const bool bHasGapBefore = Index == 0 && bStarts;
			const bool bHasGapBehind = Index + 1 < Words.Num() || bEnds;
			Pieces.AddChild(Make(FText::FromString((bHasGapBefore ? TEXT(" ") : TEXT("")) + Words[Index] + (bHasGapBehind ? TEXT(" ") : TEXT("")))));
		}
	}

	/** @return The chosen line of one list, or null. */
	UWidget* FindChosen(const TArray<FWorldBuilderTriggerLine>& Lines, UWidget* const Body)
	{
		const FWorldBuilderTriggerLine* const Found = Lines.FindByPredicate([Body](const FWorldBuilderTriggerLine& Line)
		{
			return Line.bIsChosen && Line.Widget.IsValid() && Line.Widget->IsChildOf(Body);
		});
		return Found ? Found->Widget.Get() : nullptr;
	}
}

// --------------------------------------------------------------------------------------------------------- Showing

FString UW_WorldBuilderTriggers::MakeKey() const
{
	const FWorldBuilderTriggerEditor& Editor = Triggers();
	uint32 Closed = 0;
	for (const int32 Folder : M_ClosedFolders)
	{
		Closed ^= GetTypeHash(Folder);
	}
	for (const TPair<FIntVector, EWorldBuilderStatementKind>& Open : M_OpenValues)
	{
		Closed ^= HashCombineFast(GetTypeHash(Open.Key), GetTypeHash(Open.Value));
	}
	const FWorldBuilderTriggerUse Use = Editor.GetUse().Get(FWorldBuilderTriggerUse());
	return FString::Printf(TEXT("%u|%d|%d|%d|%d|%d|%d|%d|%d|%u|%d|%d|%d|%d|%s"), M_Editor->GetHistory().GetRevision(),
	                       static_cast<int32>(Editor.GetFocus()), Editor.GetSelectedFolder(), Editor.GetSelectedTrigger(),
	                       Editor.GetVariable() ? Editor.GetVariable()->Id : INDEX_NONE,
	                       static_cast<int32>(Editor.GetPlace().Part), static_cast<int32>(Editor.GetPlace().Role), Editor.GetPlace().Index,
	                       Editor.GetStep(), Closed, Editor.GetCanPaste(), bM_ShowsLog, static_cast<int32>(Use.Field), Use.Key, *M_Search);
}

void UW_WorldBuilderTriggers::Refresh()
{
	const FString NewKey = MakeKey();
	if (NewKey == M_Key)
	{
		return;
	}
	M_Key = NewKey;
	M_Lines.Reset();
	M_ValueLines.Reset();
	M_FoldArrows.Reset();
	M_Issues = WorldBuilderTriggerCheck::Find(Document(), Catalog());
	M_BrokenTriggers.Reset();
	for (const FWorldBuilderTriggerIssue& Found : M_Issues)
	{
		if (Found.Issue.bIsError)
		{
			M_BrokenTriggers.Add(Found.TriggerId);
		}
	}
	RefreshBar();
	RefreshList();
	RefreshContent();
	RefreshDetail();
	RefreshProblemTabs();
	const FWorldBuilderTriggerLog* const Log = bM_ShowsLog ? FindLog() : nullptr;
	if (Log)
	{
		RefreshLog(*Log);
		return;
	}
	RefreshProblems();
}

UHorizontalBox* UW_WorldBuilderTriggers::AddLine(UPanelWidget& Body, const FWorldBuilderLineLook& Line, TFunction<void()> Select)
{
	using namespace WorldBuilderTriggerListsPrivate;
	UWorldBuilderButton* const Button = WidgetTree->ConstructWidget<UWorldBuilderButton>();
	const FSlateBrush Chosen = Line.bIsLit ? RTSSteel::RoundedBrush(WorldBuilderValueLook::GetFill(), WorldBuilderValueLook::GetRim())
		                           : RTSSteel::RoundedBrush(ChosenFill, ChosenRim);
	const bool bHasPlate = Line.bIsChosen || Line.bIsLit;
	const FSlateBrush Hovered = bHasPlate ? Chosen : RTSSteel::RoundedBrush(HoveredFill, HoveredFill);
	Button->SetStyle(RTSSteel::ButtonLook(bHasPlate ? Chosen : RTSSteel::EmptyBrush(), Hovered, Hovered));
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	UTexture2D* const Picture = LoadIcon(Line.Icon);
	UWidget* const Image = Parts().Steel().MakeImage(Picture ? RTSSteel::WholeBrush(Picture) : RTSSteel::EmptyBrush());
	Row->AddChildToHorizontalBox(Parts().MakeSized(*Image, LineIcon, LineIcon))->SetVerticalAlignment(VAlign_Center);
	UHorizontalBoxSlot* const TextSlot = Row->AddChildToHorizontalBox(MakeLineText(Line));
	const bool bTakesRoom = Line.TextWidth <= 0.f && Line.MostTextWidth <= 0.f;
	TextSlot->SetSize(FSlateChildSize(bTakesRoom ? ESlateSizeRule::Fill : ESlateSizeRule::Automatic));
	TextSlot->SetVerticalAlignment(VAlign_Center);
	TextSlot->SetPadding(FMargin(LineIconGap, 0.f, 0.f, 0.f));
	UWidget* const Sized = Line.bWraps ? Row : Parts().MakeSized(*Row, 0.f, LineHeight);
	Button->SetContent(Sized);
	if (UButtonSlot* const RowSlot = Cast<UButtonSlot>(Sized->Slot))
	{
		const float Rim = Line.bWraps ? WrappedRim : 0.f;
		RowSlot->SetPadding(FMargin(LineLeft + Line.Indent, Rim, LineLeft, Rim));
		RowSlot->SetHorizontalAlignment(HAlign_Fill);
	}
	Button->InitAction([this, Select] { RunNextTick(Select); });
	Parts().AddSpaced(Body, *Button, 0.f);
	M_Lines.Add({Button, MoveTemp(Select), Line.bIsChosen});
	return Row;
}

UWidget* UW_WorldBuilderTriggers::MakeLineText(const FWorldBuilderLineLook& Line)
{
	const auto MakeText = [this, &Line](const FText& Text, const FSlateColor& Color, const bool bIsBold)
	{
		return Parts().Steel().MakeText(Text, RTSSteel::SmallSize, Color, bIsBold);
	};
	UWidget* Whole = nullptr;
	if (Line.Pieces.IsEmpty())
	{
		UTextBlock* const Text = MakeText(Line.Text, Line.Color, Line.bIsBold);
		Text->SetAutoWrapText(Line.bWraps);
		Text->SetTextOverflowPolicy(Line.bWraps ? ETextOverflowPolicy::Clip : ETextOverflowPolicy::Ellipsis);
		Whole = Text;
	}
	else
	{
		UPanelWidget* const Pieces = Line.bWraps ? static_cast<UPanelWidget*>(WidgetTree->ConstructWidget<UWrapBox>())
			                             : WidgetTree->ConstructWidget<UHorizontalBox>();
		for (const FWorldBuilderSentencePart& Piece : Line.Pieces)
		{
			const bool bIsValue = Piece.Value != EWorldBuilderSentenceValue::None && not Piece.bIsEmpty;
			const FSlateColor Color = bIsValue ? FSlateColor(WorldBuilderValueLook::GetColor(Piece.Value)) : Line.Color;
			WorldBuilderTriggerListsPrivate::AddPiece(*Pieces, WorldBuilderValueLook::GetText(Piece), Line.bWraps,
			                                          [&MakeText, &Color, bIsValue](const FText& Text) { return MakeText(Text, Color, bIsValue); });
		}
		Whole = Pieces;
	}
	if (not Line.bWraps)
	{
		Whole->SetClipping(EWidgetClipping::ClipToBounds);
	}
	if (Line.TextWidth <= 0.f && Line.MostTextWidth <= 0.f)
	{
		return Whole;
	}
	USizeBox* const Sized = WidgetTree->ConstructWidget<USizeBox>();
	Sized->SetContent(Whole);
	if (Line.TextWidth > 0.f)
	{
		Sized->SetWidthOverride(Line.TextWidth);
		return Sized;
	}
	Sized->SetMaxDesiredWidth(Line.MostTextWidth);
	return Sized;
}

// ----------------------------------------------------------------------------------------------------- All triggers

bool UW_WorldBuilderTriggers::GetIsBroken(const int32 TriggerId) const
{
	return M_BrokenTriggers.Contains(TriggerId);
}

void UW_WorldBuilderTriggers::RefreshList()
{
	using namespace WorldBuilderTriggerListsPrivate;
	const FWorldBuilderMission& Mission = Document().Mission;
	M_Widgets.ListNote->SetText(FText::Format(LOCTEXT("Count", "{0} / {1}"), Mission.Triggers.Num(),
	                                          WorldBuilderTriggerLimits::MaxTriggers));
	TMap<int32, TArray<int32>> FoundIn;
	for (const FWorldBuilderTrigger& Trigger : Mission.Triggers)
	{
		if (GetIsFound(Trigger))
		{
			FoundIn.FindOrAdd(Trigger.FolderId).Add(Trigger.Id);
		}
	}
	M_ListRows.Reset();
	M_Drag.Rows.Reset();
	if (Triggers().GetUse().IsSet())
	{
		AddListRow(LineHeight, [this] { AddUseLine(); });
	}
	for (const FWorldBuilderTriggerFolder& Folder : Mission.TriggerFolders)
	{
		AddFolder(Folder, FoundIn.FindRef(Folder.Id));
	}
	for (const int32 Id : FoundIn.FindRef(INDEX_NONE))
	{
		AddTriggerRow(Id, INDEX_NONE);
	}
	if (FoundIn.IsEmpty())
	{
		const FText Note = Mission.Triggers.IsEmpty() ? LOCTEXT("NoTriggers", "No triggers") : LOCTEXT("NothingFound", "Nothing found");
		AddListRow(NoteHeight, [this, Note] { Parts().AddNote(*M_Widgets.List, Note); });
	}
	if (not Triggers().GetUse().IsSet())
	{
		AddVariableLines();
	}
	BuildListLines();
	const FWorldBuilderVariable* const Variable = Triggers().GetVariable();
	const FIntVector Chosen(Triggers().GetSelectedTrigger(), Triggers().GetSelectedFolder(), Variable ? Variable->Id : INDEX_NONE);
	bM_ScrollList |= Chosen != M_ListScrolledTo;
	M_ListScrolledTo = Chosen;
}

void UW_WorldBuilderTriggers::BuildListLines()
{
	M_Lines.RemoveAll([this](const FWorldBuilderTriggerLine& Line)
	{
		return not Line.Widget.IsValid() || Line.Widget->IsChildOf(M_Widgets.List);
	});
	M_ListRows.Build(*M_Widgets.List, *WidgetTree);
}

void UW_WorldBuilderTriggers::KeepLinesInView()
{
	if (M_ListRows.GetNeedsBuild(*M_Widgets.List))
	{
		BuildListLines();
	}
	if (IsValid(M_Widgets.PickerList) && M_PickerRows.GetNeedsBuild(*M_Widgets.PickerList))
	{
		BuildPickerLines();
	}
}

void UW_WorldBuilderTriggers::AddFolder(const FWorldBuilderTriggerFolder& Folder, const TArray<int32>& Found)
{
	using namespace WorldBuilderTriggerListsPrivate;
	if (GetIsSearching() && Found.IsEmpty())
	{
		return;
	}
	const bool bIsChosen = Triggers().GetFocus() == EWorldBuilderTriggerFocus::Folder && Triggers().GetSelectedFolder() == Folder.Id;
	AddListRow(LineHeight, [this, Folder] { AddFolderLine(Folder); }, bIsChosen, {WorldBuilderTriggerDrag::EKind::Folder, Folder.Id});
	// A search looks into closed folders too.
	const bool bIsClosed = M_ClosedFolders.Contains(Folder.Id) && not GetIsSearching();
	for (int32 Index = 0; not bIsClosed && Index < Found.Num(); ++Index)
	{
		AddTriggerRow(Found[Index], Folder.Id);
	}
}

void UW_WorldBuilderTriggers::AddFolderLine(const FWorldBuilderTriggerFolder& Folder)
{
	using namespace WorldBuilderTriggerListsPrivate;
	const int32 Id = Folder.Id;
	const bool bIsClosed = M_ClosedFolders.Contains(Id) && not GetIsSearching();
	FWorldBuilderLineLook Look;
	Look.Text = FText::FromString(Folder.Name);
	Look.Icon = TEXT("TriggerFolder");
	Look.Color = M_Skin.Bright();
	Look.bIsBold = true;
	Look.bIsChosen = Triggers().GetFocus() == EWorldBuilderTriggerFocus::Folder && Triggers().GetSelectedFolder() == Id;
	UHorizontalBox* const Row = AddLine(*M_Widgets.List, Look, [this, Id] { Triggers().SelectFolder(Id); });
	M_Lines.Last().Item = {WorldBuilderTriggerDrag::EKind::Folder, Id};
	UWorldBuilderButton* const Fold = Parts().MakeSignButton(
		bIsClosed ? LOCTEXT("OpenSign", "+") : LOCTEXT("CloseSign", "-"),
		bIsClosed ? LOCTEXT("OpenFolder", "Open the folder") : LOCTEXT("CloseFolder", "Close the folder"),
		[this, Id, bIsClosed]
		{
			RunNextTick([this, Id, bIsClosed]
			{
				if (bIsClosed)
				{
					M_ClosedFolders.Remove(Id);
					return;
				}
				M_ClosedFolders.Add(Id);
			});
		});
	Row->AddChildToHorizontalBox(Fold)->SetVerticalAlignment(VAlign_Center);
}

void UW_WorldBuilderTriggers::AddTriggerRow(const int32 Id, const int32 FolderId)
{
	const float Indent = FolderId == INDEX_NONE ? 0.f : WorldBuilderTriggerListsPrivate::FolderIndent;
	const bool bIsChosen = Triggers().GetTrigger() && Triggers().GetSelectedTrigger() == Id;
	AddListRow(WorldBuilderTriggerListsPrivate::LineHeight, [this, Id, Indent]
	{
		// The line can come into view after the map has changed, just before the whole list is made again.
		if (const FWorldBuilderTrigger* const Trigger = WorldBuilderTriggers::Find(Document().Mission, Id))
		{
			AddTriggerLine(*Trigger, Indent);
		}
	}, bIsChosen, {WorldBuilderTriggerDrag::EKind::Trigger, Id}, FolderId);
}

void UW_WorldBuilderTriggers::AddTriggerLine(const FWorldBuilderTrigger& Trigger, const float Indent)
{
	const int32 Id = Trigger.Id;
	const FText Name = WorldBuilderTriggerChoices::GetTriggerName(Trigger);
	FWorldBuilderLineLook Look;
	Look.Text = Trigger.bIsEnabled ? Name : FText::Format(LOCTEXT("OffName", "{0} (off)"), Name);
	Look.Text = Trigger.bIsEnabled && not Trigger.bIsInitiallyOn ? FText::Format(LOCTEXT("LaterName", "{0} (starts off)"), Name) : Look.Text;
	Look.Icon = Trigger.bIsForObjective ? TEXT("Objectives") : TEXT("Triggers");
	Look.Color = Trigger.bIsEnabled ? M_Skin.Bright() : M_Skin.Muted();
	Look.Indent = Indent;
	Look.bIsChosen = Triggers().GetTrigger() && Triggers().GetSelectedTrigger() == Id;
	UHorizontalBox* const Row = AddLine(*M_Widgets.List, Look, [this, Id] { Triggers().SelectTrigger(Id); });
	M_Lines.Last().Item = {WorldBuilderTriggerDrag::EKind::Trigger, Id};
	if (GetIsBroken(Id))
	{
		UTextBlock* const Mark = Parts().Steel().MakeText(LOCTEXT("BrokenMark", "!"), RTSSteel::StatusSize, M_Skin.Warning(), true);
		Row->AddChildToHorizontalBox(Mark)->SetVerticalAlignment(VAlign_Center);
	}
}

// ---------------------------------------------------------------------------------------- Lines of the chosen trigger

void UW_WorldBuilderTriggers::RefreshContent()
{
	using namespace WorldBuilderTriggerListsPrivate;
	const FWorldBuilderTrigger* const Trigger = Triggers().GetTrigger();
	const FString Place = FString::Printf(TEXT("%d|%d|%d|%d"), Triggers().GetSelectedTrigger(),
	                                      static_cast<int32>(Triggers().GetPlace().Part), static_cast<int32>(Triggers().GetPlace().Role),
	                                      Triggers().GetPlace().Index);
	const float Scroll = M_Widgets.Content->GetScrollOffset();
	M_Widgets.Content->ClearChildren();
	if (not Trigger)
	{
		M_Widgets.ContentTitle->SetText(LOCTEXT("NoContent", "No trigger chosen"));
		return;
	}
	M_Widgets.ContentTitle->SetText(WorldBuilderTriggerChoices::GetTriggerName(*Trigger));
	if (not Trigger->Comment.IsEmpty())
	{
		FWorldBuilderLineLook Look;
		Look.Text = FText::FromString(Trigger->Comment.Replace(TEXT("\r"), TEXT("")).Replace(TEXT("\n"), TEXT(" ")));
		Look.Icon = TEXT("TriggerComment");
		Look.Color = M_Skin.Accept();
		AddLine(*M_Widgets.Content, Look, [this] { FocusComment(); });
		// A right click is for the menu, not for writing.
		M_Lines.Last().Select = [this] { Triggers().SelectStatement(FWorldBuilderStatementPlace()); };
	}
	if (Trigger->bIsForObjective)
	{
		AddObjectiveContent(*Trigger);
	}
	for (const ERole Role : {ERole::Event, ERole::Condition, ERole::Action})
	{
		if (not Trigger->bIsForObjective)
		{
			AddSection(*M_Widgets.Content, *Trigger, {EWorldBuilderTriggerPart::Main, Role});
		}
	}
	M_Widgets.Content->SetScrollOffset(Scroll);
	bM_ScrollContent |= Place != M_ScrolledTo;
	M_ScrolledTo = Place;
}

void UW_WorldBuilderTriggers::ScrollToChosen()
{
	if (bM_ScrollContent)
	{
		ScrollToChosen(M_Lines, M_Widgets.Content);
	}
	if (bM_ScrollList)
	{
		M_ListRows.ShowChosen(*M_Widgets.List);
	}
	bM_ScrollContent = false;
	bM_ScrollList = false;
}

void UW_WorldBuilderTriggers::ScrollToChosen(const TArray<FWorldBuilderTriggerLine>& Lines, UScrollBox* const Body)
{
	if (UWidget* const Chosen = WorldBuilderTriggerListsPrivate::FindChosen(Lines, Body))
	{
		constexpr bool bAnimates = false;
		Body->ScrollWidgetIntoView(Chosen, bAnimates);
	}
}

bool UW_WorldBuilderTriggers::GetIsChosenLineInView() const
{
	const UWidget* const Chosen = WorldBuilderTriggerListsPrivate::FindChosen(M_Lines, M_Widgets.Content);
	if (not IsValid(Chosen))
	{
		return false;
	}
	const FGeometry& Line = Chosen->GetCachedGeometry();
	const FGeometry& Body = M_Widgets.Content->GetCachedGeometry();
	const double Middle = Body.AbsoluteToLocal(Line.LocalToAbsolute(Line.GetLocalSize() / 2.0)).Y;
	return Middle > 0.0 && Middle < Body.GetLocalSize().Y;
}

void UW_WorldBuilderTriggers::AddSection(UPanelWidget& Body, const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatementList& List,
                                         const FText& Name)
{
	using namespace WorldBuilderTriggerListsPrivate;
	const ERole Role = List.Role;
	const FWorldBuilderStatementPlace NoLine = {Role, INDEX_NONE, List.Part};
	FWorldBuilderLineLook Look;
	Look.Text = Name.IsEmpty() ? GetRoleName(Role) : Name;
	Look.Icon = GetRoleIcon(Role);
	Look.Color = M_Skin.Bright();
	Look.bIsBold = true;
	UHorizontalBox* const Row = AddLine(Body, Look, [this, NoLine] { Triggers().SelectStatement(NoLine); });
	UTextBlock* const Note = Parts().Steel().MakeText(GetRoleNote(Trigger, List), RTSSteel::SmallSize, M_Skin.Muted());
	Row->AddChildToHorizontalBox(Note)->SetVerticalAlignment(VAlign_Center);
	AddStatementLines(Body, Trigger, List);
	const TArray<FWorldBuilderStatement>& Statements = Trigger.GetStatements(Role, List.Part);
	// The keys add to the part of the chosen line; the parts of an objective always show how to add to them.
	if (Statements.IsEmpty() || (Trigger.bIsForObjective && Statements.Num() < FWorldBuilderTrigger::GetLimit(Role)))
	{
		constexpr int32 NoDepth = 0;
		AddNewLine(Body, Role, NoLine, NoDepth);
	}
}

#undef LOCTEXT_NAMESPACE
