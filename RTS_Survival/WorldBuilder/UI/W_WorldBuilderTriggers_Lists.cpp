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
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStatementTexts.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "WorldBuilderControls.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerLists"

namespace WorldBuilderTriggerListsPrivate
{
	using ERole = EWorldBuilderStatementRole;

	constexpr float LineHeight = 30.f;
	constexpr float LineIcon = 24.f;
	constexpr float LineIconGap = 8.f;
	constexpr float LineLeft = 6.f;
	constexpr float WrappedRim = 3.f;
	constexpr float FolderIndent = 26.f;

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
	return FString::Printf(TEXT("%u|%d|%d|%d|%d|%d|%d|%d|%u|%d|%s"), M_Editor->GetHistory().GetRevision(),
	                       static_cast<int32>(Editor.GetFocus()), Editor.GetSelectedFolder(), Editor.GetSelectedTrigger(),
	                       Editor.GetVariable() ? Editor.GetVariable()->Id : INDEX_NONE,
	                       static_cast<int32>(Editor.GetPlace().Part), static_cast<int32>(Editor.GetPlace().Role), Editor.GetPlace().Index,
	                       Closed, Editor.GetCanPaste(), *M_Search);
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
	M_Issues = WorldBuilderTriggerCheck::Find(Document(), Catalog());
	RefreshBar();
	RefreshList();
	RefreshContent();
	RefreshDetail();
	RefreshProblems();
}

void UW_WorldBuilderTriggers::SearchTriggers(const FString& Text)
{
	M_Search = Text.TrimStartAndEnd();
}

UHorizontalBox* UW_WorldBuilderTriggers::AddLine(UPanelWidget& Body, const FWorldBuilderLineLook& Line, TFunction<void()> Select)
{
	using namespace WorldBuilderTriggerListsPrivate;
	UWorldBuilderButton* const Button = WidgetTree->ConstructWidget<UWorldBuilderButton>();
	const FSlateBrush Chosen = RTSSteel::RoundedBrush(ChosenFill, ChosenRim);
	const FSlateBrush Hovered = Line.bIsChosen ? Chosen : RTSSteel::RoundedBrush(HoveredFill, HoveredFill);
	Button->SetStyle(RTSSteel::ButtonLook(Line.bIsChosen ? Chosen : RTSSteel::EmptyBrush(), Hovered, Hovered));
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	UTexture2D* const Picture = LoadIcon(Line.Icon);
	UWidget* const Image = Parts().Steel().MakeImage(Picture ? RTSSteel::WholeBrush(Picture) : RTSSteel::EmptyBrush());
	Row->AddChildToHorizontalBox(Parts().MakeSized(*Image, LineIcon, LineIcon))->SetVerticalAlignment(VAlign_Center);
	UTextBlock* const Text = Parts().Steel().MakeText(Line.Text, RTSSteel::SmallSize, Line.Color, Line.bIsBold);
	Text->SetAutoWrapText(Line.bWraps);
	if (not Line.bWraps)
	{
		Text->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
		Text->SetClipping(EWidgetClipping::ClipToBounds);
	}
	UHorizontalBoxSlot* const TextSlot = Row->AddChildToHorizontalBox(Text);
	TextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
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

// ----------------------------------------------------------------------------------------------------- All triggers

bool UW_WorldBuilderTriggers::GetIsBroken(const int32 TriggerId) const
{
	return M_Issues.ContainsByPredicate([TriggerId](const FWorldBuilderTriggerIssue& Found)
	{
		return Found.TriggerId == TriggerId && Found.Issue.bIsError;
	});
}

bool UW_WorldBuilderTriggers::GetIsFound(const FWorldBuilderTrigger& Trigger) const
{
	if (M_Search.IsEmpty() || Trigger.Name.Contains(M_Search) || Trigger.Comment.Contains(M_Search))
	{
		return true;
	}
	for (const FWorldBuilderStatementList& List : FWorldBuilderTrigger::GetLists())
	{
		const bool bIsInLine = Trigger.GetStatements(List.Role, List.Part).ContainsByPredicate([this](const FWorldBuilderStatement& Statement)
		{
			return not WorldBuilderBlocks::GetIsInnerMark(Statement.Kind)
				&& WorldBuilderStatementTexts::GetSentence(Document(), Catalog(), Statement).ToString().Contains(M_Search);
		});
		if (bIsInLine)
		{
			return true;
		}
	}
	return false;
}

void UW_WorldBuilderTriggers::RefreshList()
{
	const FWorldBuilderMission& Mission = Document().Mission;
	const float Scroll = M_Widgets.List->GetScrollOffset();
	M_Widgets.List->ClearChildren();
	M_Widgets.ListNote->SetText(FText::Format(LOCTEXT("Count", "{0} / {1}"), Mission.Triggers.Num(),
	                                          WorldBuilderTriggerLimits::MaxTriggers));
	for (const FWorldBuilderTriggerFolder& Folder : Mission.TriggerFolders)
	{
		AddFolderLine(Folder);
	}
	int32 FoundCount = 0;
	for (const FWorldBuilderTrigger& Trigger : Mission.Triggers)
	{
		FoundCount += GetIsFound(Trigger) ? 1 : 0;
		if (Trigger.FolderId == INDEX_NONE && GetIsFound(Trigger))
		{
			AddTriggerLine(Trigger, 0.f);
		}
	}
	if (Mission.Triggers.IsEmpty())
	{
		Parts().AddNote(*M_Widgets.List, LOCTEXT("NoTriggers", "No triggers"));
	}
	else if (FoundCount == 0)
	{
		Parts().AddNote(*M_Widgets.List, LOCTEXT("NothingFound", "Nothing found"));
	}
	AddVariableLines();
	M_Widgets.List->SetScrollOffset(Scroll);
	bM_ScrollList |= Triggers().GetSelectedTrigger() != M_ListScrolledTo;
	M_ListScrolledTo = Triggers().GetSelectedTrigger();
}

void UW_WorldBuilderTriggers::AddFolderLine(const FWorldBuilderTriggerFolder& Folder)
{
	using namespace WorldBuilderTriggerListsPrivate;
	const int32 Id = Folder.Id;
	// A search looks into closed folders too.
	const bool bIsClosed = M_ClosedFolders.Contains(Id) && M_Search.IsEmpty();
	FWorldBuilderLineLook Look;
	Look.Text = FText::FromString(Folder.Name);
	Look.Icon = TEXT("TriggerFolder");
	Look.Color = M_Skin.Bright();
	Look.bIsBold = true;
	Look.bIsChosen = Triggers().GetFocus() == EWorldBuilderTriggerFocus::Folder && Triggers().GetSelectedFolder() == Id;
	UHorizontalBox* const Row = AddLine(*M_Widgets.List, Look, [this, Id] { Triggers().SelectFolder(Id); });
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
	for (const FWorldBuilderTrigger& Trigger : Document().Mission.Triggers)
	{
		if (not bIsClosed && Trigger.FolderId == Id && GetIsFound(Trigger))
		{
			AddTriggerLine(Trigger, FolderIndent);
		}
	}
}

void UW_WorldBuilderTriggers::AddTriggerLine(const FWorldBuilderTrigger& Trigger, const float Indent)
{
	const int32 Id = Trigger.Id;
	const FText Name = WorldBuilderTriggerChoices::GetTriggerName(Document().Mission, Id);
	FWorldBuilderLineLook Look;
	Look.Text = Trigger.bIsEnabled ? Name : FText::Format(LOCTEXT("OffName", "{0} (off)"), Name);
	Look.Text = Trigger.bIsEnabled && not Trigger.bIsInitiallyOn ? FText::Format(LOCTEXT("LaterName", "{0} (starts off)"), Name) : Look.Text;
	Look.Icon = Trigger.bIsForObjective ? TEXT("Objectives") : TEXT("Triggers");
	Look.Color = Trigger.bIsEnabled ? M_Skin.Bright() : M_Skin.Muted();
	Look.Indent = Indent;
	Look.bIsChosen = Triggers().GetTrigger() && Triggers().GetSelectedTrigger() == Id;
	UHorizontalBox* const Row = AddLine(*M_Widgets.List, Look, [this, Id] { Triggers().SelectTrigger(Id); });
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
	M_Widgets.ContentTitle->SetText(WorldBuilderTriggerChoices::GetTriggerName(Document().Mission, Trigger->Id));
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
		ScrollToChosen(M_Lines, M_Widgets.List);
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
