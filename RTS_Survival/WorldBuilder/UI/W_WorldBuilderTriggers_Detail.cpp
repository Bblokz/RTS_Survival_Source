// Copyright (C) Bas Blokzijl - All rights reserved.

// The lower right of the trigger screen: the values of the chosen folder, trigger or line. Its fields are in
// W_WorldBuilderTriggers_Fields.cpp.

#include "W_WorldBuilderTriggers.h"

#include "Blueprint/WidgetTree.h"
#include "Components/ButtonSlot.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/WrapBox.h"
#include "Components/WrapBoxSlot.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStatementTexts.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderNumberRow.h"
#include "WorldBuilderValueLook.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerDetail"

namespace WorldBuilderTriggerDetailPrivate
{
	constexpr float CommentHeight = 84.f;
	constexpr int32 SentenceSize = 18;
	constexpr float WordGap = 6.f;
	constexpr float WordLineGap = 5.f;
	constexpr float LongestWord = 400.f;
	constexpr float UnderlineHeight = 2.f;
	constexpr float WholeWidth = 0.f;
	const FLinearColor ValueColor(0.2f, 0.55f, 1.f, 1.f);
	const FLinearColor EmptyColor(1.f, 0.12f, 0.08f, 1.f);
	constexpr float UsefulPauseSeconds = 300.f;
	constexpr float UsefulRuns = 20.f;

	FText GetEnableText(const EWorldBuilderStatementRole Role)
	{
		switch (Role)
		{
		case EWorldBuilderStatementRole::Event: return LOCTEXT("EnableEvent", "Enable event");
		case EWorldBuilderStatementRole::Condition: return LOCTEXT("EnableCondition", "Enable condition");
		default: return LOCTEXT("EnableAction", "Enable action");
		}
	}
}

void UW_WorldBuilderTriggers::RefreshDetail()
{
	M_Widgets.NameField = nullptr;
	M_Widgets.CommentField = nullptr;
	M_Widgets.Fields->ClearChildren();
	M_Widgets.About->ClearChildren();
	M_Widgets.DetailTitle->SetToolTip(nullptr);
	M_FieldWidgets.Reset();
	M_ValueButtons.Reset();
	switch (Triggers().GetFocus())
	{
	case EWorldBuilderTriggerFocus::Statement:
		ShowStatement(*Triggers().GetStatement());
		break;
	case EWorldBuilderTriggerFocus::Trigger:
		ShowTrigger(*Triggers().GetTrigger());
		break;
	case EWorldBuilderTriggerFocus::Folder:
		ShowFolder();
		break;
	case EWorldBuilderTriggerFocus::Variable:
		ShowVariable(*Triggers().GetVariable());
		break;
	default:
		ShowNothing();
		break;
	}
	if (bM_FocusName && IsValid(M_Widgets.NameField))
	{
		M_Widgets.NameField->SetKeyboardFocus();
	}
	if (bM_FocusComment && IsValid(M_Widgets.CommentField))
	{
		M_Widgets.CommentField->SetKeyboardFocus();
	}
	bM_FocusName = false;
	bM_FocusComment = false;
}

void UW_WorldBuilderTriggers::ShowNothing()
{
	M_Widgets.DetailTitle->SetText(LOCTEXT("NothingTitle", "Trigger"));
	Parts().AddButtonRow(*M_Widgets.Fields, {
		Parts().MakeButton(LOCTEXT("StartNew", "New trigger"), true, [this]
		{
			RunNextTick([this]
			{
				ClearSearch();
				Triggers().AddTrigger();
				FocusName();
			});
		}),
		Parts().MakeButton(LOCTEXT("StartTemplate", "From a template"), false, [this]
		{
			RunNextTick([this] { OpenTemplatePicker(); });
		})
	});
}

void UW_WorldBuilderTriggers::AddNameField(const FText& Name)
{
	Parts().AddNote(*M_Widgets.Fields, LOCTEXT("Name", "Name"));
	M_Widgets.NameField = Parts().MakeField(Name);
	M_Widgets.NameField->SetSelectAllTextWhenFocused(true);
	M_Widgets.NameField->InitAction(WorldBuilderTriggerLimits::MaxNameLength, [this](const FText& Text)
	{
		constexpr bool bIsFinal = false;
		Triggers().Rename(Text.ToString(), bIsFinal);
	}, [this] { Triggers().FinishEdit(); });
	Parts().AddSpaced(*M_Widgets.Fields, *M_Widgets.NameField, 0.f);
}

void UW_WorldBuilderTriggers::ShowFolder()
{
	const int32 Id = Triggers().GetSelectedFolder();
	const FWorldBuilderTriggerFolder* const Folder = Document().Mission.TriggerFolders.FindByPredicate(
		[Id](const FWorldBuilderTriggerFolder& Each) { return Each.Id == Id; });
	M_Widgets.DetailTitle->SetText(LOCTEXT("FolderTitle", "Folder"));
	if (not Folder)
	{
		return;
	}
	AddNameField(FText::FromString(Folder->Name));
}

// --------------------------------------------------------------------------------------------------------- Trigger

void UW_WorldBuilderTriggers::ShowTrigger(const FWorldBuilderTrigger& Trigger)
{
	M_Widgets.DetailTitle->SetText(LOCTEXT("TriggerTitle", "Trigger"));
	AddNameField(FText::FromString(Trigger.Name));
	AddTriggerChecks(Trigger);
	AddComment(Trigger);
	const int32 FolderId = Trigger.FolderId;
	const FWorldBuilderTriggerFolder* const Folder = Document().Mission.TriggerFolders.FindByPredicate(
		[FolderId](const FWorldBuilderTriggerFolder& Each) { return Each.Id == FolderId; });
	Parts().AddNote(*M_Widgets.About, LOCTEXT("InFolder", "Folder"));
	Parts().AddSpaced(*M_Widgets.About, *Parts().MakeDropdown(
		                  Folder ? FText::FromString(Folder->Name) : LOCTEXT("NoFolder", "No folder"), [this]
		                  {
			                  RunNextTick([this] { OpenFolderPicker(); });
		                  }), 0.f);
	AddPlayButton();
}

void UW_WorldBuilderTriggers::AddTriggerChecks(const FWorldBuilderTrigger& Trigger)
{
	UPanelWidget& Body = *M_Widgets.Fields;
	const FText Label = LOCTEXT("ChangeTrigger", "Change trigger");
	const auto MakeToggle = [this, Label](bool FWorldBuilderTrigger::* const Flag)
	{
		return [this, Label, Flag]
		{
			RunNextTick([this, Label, Flag]
			{
				Triggers().EditTrigger(Label, [Flag](FWorldBuilderTrigger& Changed) { Changed.*Flag = not(Changed.*Flag); });
			});
		};
	};
	Parts().AddCheck(Body, LOCTEXT("Enabled", "Enable trigger"), Trigger.bIsEnabled, MakeToggle(&FWorldBuilderTrigger::bIsEnabled));
	Parts().AddCheck(Body, LOCTEXT("InitiallyOn", "On at the start"), Trigger.bIsInitiallyOn,
	                 MakeToggle(&FWorldBuilderTrigger::bIsInitiallyOn),
	                 LOCTEXT("InitiallyOnTip", "Another trigger can turn it on or off during the match."));
	if (Trigger.bIsForObjective)
	{
		AddPartChecks(Trigger);
		return;
	}
	Parts().AddCheck(Body, LOCTEXT("NeedsAll", "All conditions must be true"), Trigger.bNeedsAllConditions,
	                 MakeToggle(&FWorldBuilderTrigger::bNeedsAllConditions), LOCTEXT("NeedsAllTip", "Off: one of them is enough."));
	AddRunFields(Trigger);
}

void UW_WorldBuilderTriggers::AddRunFields(const FWorldBuilderTrigger& Trigger)
{
	using namespace WorldBuilderTriggerLimits;
	UPanelWidget& Body = *M_Widgets.Fields;
	const FText Label = LOCTEXT("ChangeRuns", "Change how often a trigger runs");
	const bool bHasMost = Trigger.MaxRuns != NoMaxRuns;
	Parts().AddCheck(Body, LOCTEXT("HasMaxRuns", "Maximum number of runs"), bHasMost, [this, Label, bHasMost]
	{
		RunNextTick([this, Label, bHasMost]
		{
			Triggers().EditTrigger(Label, [bHasMost](FWorldBuilderTrigger& Changed) { Changed.MaxRuns = bHasMost ? NoMaxRuns : 1; });
		});
	}, LOCTEXT("HasMaxRunsTip", "Off: it runs every time, for the whole match."));
	if (bHasMost)
	{
		FWorldBuilderNumberSetup Runs;
		Runs.Label = LOCTEXT("MaxRuns", "Runs");
		Runs.Min = 1.f;
		Runs.Max = MostMaxRuns;
		Runs.SliderMax = WorldBuilderTriggerDetailPrivate::UsefulRuns;
		Runs.Value = Trigger.MaxRuns;
		Runs.Action = [this, Label](const float Value, const bool bIsFinal)
		{
			Triggers().EditTrigger(Label, [Value](FWorldBuilderTrigger& Changed) { Changed.MaxRuns = FMath::RoundToInt32(Value); }, bIsFinal);
		};
		WorldBuilderNumberRow::Add(Parts(), Body, Runs);
	}
	if (not Trigger.GetCanRunAgain())
	{
		return;
	}
	FWorldBuilderNumberSetup Pause;
	Pause.Label = LOCTEXT("Pause", "Shortest time until it runs again");
	Pause.Min = MinPauseSeconds;
	Pause.Max = MaxPauseSeconds;
	Pause.SliderMax = WorldBuilderTriggerDetailPrivate::UsefulPauseSeconds;
	Pause.Value = Trigger.PauseSeconds;
	Pause.bIsTime = true;
	Pause.Action = [this, Label](const float Value, const bool bIsFinal)
	{
		Triggers().EditTrigger(Label, [Value](FWorldBuilderTrigger& Changed) { Changed.PauseSeconds = Value; }, bIsFinal);
	};
	WorldBuilderNumberRow::Add(Parts(), Body, Pause);
}

void UW_WorldBuilderTriggers::AddComment(const FWorldBuilderTrigger& Trigger)
{
	using namespace WorldBuilderTriggerDetailPrivate;
	Parts().AddNote(*M_Widgets.About, LOCTEXT("Comment", "Comment"));
	M_Widgets.CommentField = Parts().MakeTextArea(FText::FromString(Trigger.Comment), FText());
	M_Widgets.CommentField->InitAction(WorldBuilderTriggerLimits::MaxCommentLength, [this](const FText& Text)
	{
		constexpr bool bIsFinal = false;
		Triggers().EditTrigger(LOCTEXT("EditComment", "Comment of the trigger"), [&Text](FWorldBuilderTrigger& Changed)
		{
			Changed.Comment = Text.ToString();
		}, bIsFinal);
	}, [this] { Triggers().FinishEdit(); });
	Parts().AddSpaced(*M_Widgets.About, *Parts().MakeSized(*M_Widgets.CommentField, WholeWidth, CommentHeight), 0.f);
}


// ------------------------------------------------------------------------------------------------------- Statement

void UW_WorldBuilderTriggers::ShowStatement(const FWorldBuilderStatement& Statement)
{
	const FWorldBuilderStatementInfo& Info = WorldBuilderStatements::Get(Statement.Kind);
	M_Widgets.DetailTitle->SetText(Info.Name);
	Parts().AddTip(*M_Widgets.DetailTitle, Info.Hint);
	if (Triggers().GetStep() != INDEX_NONE)
	{
		ShowSource(Statement);
		return;
	}
	WorldBuilderStatements::ForEachField(Statement, [this, &Statement](const FWorldBuilderFieldInfo& Field)
	{
		AddField(*M_Widgets.Fields, Statement, Field);
	});
	AddElseFields(Statement);
	if (WorldBuilderBlocks::GetIsMark(Statement.Kind))
	{
		ShowBlockMark(Statement);
	}
	if (WorldBuilderBlocks::GetIsInnerMark(Statement.Kind))
	{
		return;
	}
	const auto MakeToggle = [this](const FText& Label, bool FWorldBuilderStatement::* const Flag)
	{
		return [this, Label, Flag]
		{
			RunNextTick([this, Label, Flag]
			{
				Triggers().EditStatement(Label, [Flag](FWorldBuilderStatement& Changed) { Changed.*Flag = not(Changed.*Flag); });
			});
		};
	};
	const bool bIsForStart = Triggers().GetTrigger() && Triggers().GetTrigger()->bIsForObjective
		&& Triggers().GetPlace().Part == EWorldBuilderTriggerPart::Main
		&& Triggers().GetPlace().Role == EWorldBuilderStatementRole::Condition;
	// The start of an objective only waits for something that comes and stays.
	if (Info.Role == EWorldBuilderStatementRole::Condition && not bIsForStart)
	{
		Parts().AddCheck(*M_Widgets.Fields, LOCTEXT("Negate", "Must not be true"), Statement.bIsNegated,
		                 MakeToggle(LOCTEXT("NegateLabel", "Turn a condition around"), &FWorldBuilderStatement::bIsNegated));
	}
	Parts().AddCheck(*M_Widgets.Fields, WorldBuilderTriggerDetailPrivate::GetEnableText(Info.Role), Statement.bIsEnabled,
	                 MakeToggle(LOCTEXT("EnableLabel", "Turn a line on or off"), &FWorldBuilderStatement::bIsEnabled));
	AddSentence(Statement);
	AddValueBox(Statement);
}

void UW_WorldBuilderTriggers::AddSentence(const FWorldBuilderStatement& Statement)
{
	using namespace WorldBuilderTriggerDetailPrivate;
	UWrapBox* const Sentence = WidgetTree->ConstructWidget<UWrapBox>();
	Sentence->SetInnerSlotPadding(FVector2D(0.0, WordLineGap));
	bool bHasGap = false;
	const auto AddWord = [this, Sentence, &bHasGap](const FWorldBuilderSentencePart& Word)
	{
		UWrapBoxSlot* const WordSlot = Sentence->AddChildToWrapBox(MakeSentenceWord(Word));
		WordSlot->SetPadding(FMargin(bHasGap ? WordGap : 0.f, 0.f, 0.f, 0.f));
	};
	for (const FWorldBuilderSentencePart& Part : WorldBuilderStatementTexts::GetParts(Document(), Catalog(), Statement, Triggers().GetTrigger()))
	{
		if (Part.Field.IsSet())
		{
			AddWord(Part);
			bHasGap = false;
			continue;
		}
		// Each word on its own, so that the line can break between them.
		const FString Text = Part.Text.ToString();
		TArray<FString> Words;
		Text.ParseIntoArray(Words, TEXT(" "));
		bHasGap = Text.StartsWith(TEXT(" "));
		for (const FString& Word : Words)
		{
			FWorldBuilderSentencePart Plain;
			Plain.Text = FText::FromString(Word);
			AddWord(Plain);
			bHasGap = true;
		}
		bHasGap = Text.EndsWith(TEXT(" "));
	}
	Parts().AddSpaced(*M_Widgets.About, *Sentence, 0.f);
}

UWidget* UW_WorldBuilderTriggers::MakeSentenceWord(const FWorldBuilderSentencePart& Part)
{
	using namespace WorldBuilderTriggerDetailPrivate;
	const TOptional<EWorldBuilderField> Field = Part.Field;
	const bool bIsOfMatch = Part.Value != EWorldBuilderSentenceValue::None;
	const FLinearColor Color = Part.bIsEmpty ? EmptyColor : bIsOfMatch ? WorldBuilderValueLook::GetColor(Part.Value) : ValueColor;
	UTextBlock* const Word = Parts().Steel().MakeText(Part.Text, SentenceSize, Field.IsSet() ? FSlateColor(Color) : M_Skin.Bright(),
	                                                  Field.IsSet());
	if (not Field.IsSet())
	{
		return Word;
	}
	Word->SetWrapTextAt(LongestWord);
	UVerticalBox* const Column = WidgetTree->ConstructWidget<UVerticalBox>();
	Column->AddChildToVerticalBox(Word);
	UImage* const Line = Parts().Steel().MakeImage(RTSSteel::RoundedBrush(Color, Color));
	Column->AddChildToVerticalBox(Parts().MakeSized(*Line, WholeWidth, UnderlineHeight));
	UWorldBuilderButton* const Button = WidgetTree->ConstructWidget<UWorldBuilderButton>();
	const FSlateBrush Hovered = RTSSteel::RoundedBrush(RTSSteel::PlainFill, RTSSteel::PlainRim);
	Button->SetStyle(RTSSteel::ButtonLook(RTSSteel::EmptyBrush(), Hovered, Hovered));
	Button->SetContent(Column);
	if (UButtonSlot* const ColumnSlot = Cast<UButtonSlot>(Column->Slot))
	{
		ColumnSlot->SetPadding(FMargin(0.f));
	}
	Button->InitAction([this, Field] { RunNextTick([this, Field] { OpenValuePicker(Field.GetValue()); }); });
	return Button;
}

void UW_WorldBuilderTriggers::ScrollFieldsToEnd() const
{
	if (IsValid(M_Widgets.Fields))
	{
		M_Widgets.Fields->ScrollToEnd();
	}
}

#undef LOCTEXT_NAMESPACE
