// Copyright (C) Bas Blokzijl - All rights reserved.

// The right side of the trigger screen after "Save and play the map": what the triggers did in that match.

#include "W_WorldBuilderTriggers.h"

#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderSession.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStatementTexts.h"
#include "W_WorldBuilder.h"
#include "WorldBuilderControls.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerLog"

namespace WorldBuilderTriggerLogScreenPrivate
{
	/** @return Such as "4:05". */
	FText FormatClock(const float Seconds)
	{
		constexpr int32 SecondsPerMinute = 60;
		const int32 Whole = FMath::FloorToInt32(Seconds);
		return FText::FromString(FString::Printf(TEXT("%d:%02d"), Whole / SecondsPerMinute, Whole % SecondsPerMinute));
	}

	/** @param Action One of the lines of the trigger itself. */
	FWorldBuilderStatementPlace FindActionPlace(const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatement& Action)
	{
		for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderTriggerPart::Count); ++Index)
		{
			const EWorldBuilderTriggerPart Part = static_cast<EWorldBuilderTriggerPart>(Index);
			const TArray<FWorldBuilderStatement>& Actions = Trigger.GetStatements(EWorldBuilderStatementRole::Action, Part);
			const int32 Line = Actions.IndexOfByPredicate([&Action](const FWorldBuilderStatement& Each) { return &Each == &Action; });
			if (Line != INDEX_NONE)
			{
				return {EWorldBuilderStatementRole::Action, Line, Part};
			}
		}
		return FWorldBuilderStatementPlace();
	}

	FText GetKindText(const EWorldBuilderTriggerLogKind Kind)
	{
		switch (Kind)
		{
		case EWorldBuilderTriggerLogKind::Started: return LOCTEXT("Started", "Objective started");
		case EWorldBuilderTriggerLogKind::Completed: return LOCTEXT("Completed", "Objective completed");
		case EWorldBuilderTriggerLogKind::Failed: return LOCTEXT("Failed", "Objective failed");
		case EWorldBuilderTriggerLogKind::Held: return LOCTEXT("Held", "Did not run");
		default: return LOCTEXT("Ran", "Ran");
		}
	}
}

const FWorldBuilderTriggerLog* UW_WorldBuilderTriggers::FindLog() const
{
	const UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this);
	const FWorldBuilderTriggerLog* const Newest = IsValid(Session) ? Session->GetTestMatch().GetNewest().Get() : nullptr;
	return Newest && Newest->GetIsOf(Document()) ? Newest : nullptr;
}

void UW_WorldBuilderTriggers::ShowLog(const bool bShowsLog)
{
	bM_ShowsLog = bShowsLog;
}

void UW_WorldBuilderTriggers::ShowNewLog()
{
	UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this);
	if (IsValid(Session) && FindLog())
	{
		ShowLog(Session->GetTestMatch().TakeIsUnseen());
	}
}

void UW_WorldBuilderTriggers::RefreshProblemTabs()
{
	M_Widgets.ProblemTabs->ClearChildren();
	if (not FindLog())
	{
		return;
	}
	const auto MakeTab = [this](const FText& Name, const bool bIsOfLog)
	{
		return Parts().MakeButton(Name, bM_ShowsLog == bIsOfLog, [this, bIsOfLog]
		{
			RunNextTick([this, bIsOfLog] { ShowLog(bIsOfLog); });
		});
	};
	constexpr bool bIsOfLog = true;
	Parts().AddButtonRow(*M_Widgets.ProblemTabs, {
		MakeTab(LOCTEXT("ProblemTab", "Problems"), not bIsOfLog), MakeTab(LOCTEXT("LogTab", "Last match"), bIsOfLog)
	});
}

void UW_WorldBuilderTriggers::RefreshLog(const FWorldBuilderTriggerLog& Log)
{
	const float Scroll = M_Widgets.Problems->GetScrollOffset();
	M_Widgets.Problems->ClearChildren();
	M_Widgets.ProblemTitle->SetText(LOCTEXT("LogTitle", "Last match"));
	M_Widgets.ProblemNote->SetText(FText());
	if (Log.GetLines().IsEmpty())
	{
		Parts().AddNote(*M_Widgets.Problems, LOCTEXT("NothingRan", "No trigger ran"));
		return;
	}
	if (Log.GetDropped() > 0)
	{
		Parts().AddNote(*M_Widgets.Problems, FText::Format(LOCTEXT("Dropped", "The first {0} lines are not kept"), Log.GetDropped()));
	}
	for (const FWorldBuilderTriggerLogLine& Line : Log.GetLines())
	{
		AddLogLine(Log, Line);
	}
	M_Widgets.Problems->SetScrollOffset(Scroll);
}

void UW_WorldBuilderTriggers::AddLogLine(const FWorldBuilderTriggerLog& Log, const FWorldBuilderTriggerLogLine& Line)
{
	using namespace WorldBuilderTriggerLogScreenPrivate;
	const FWorldBuilderTrigger* const Played = Log.FindTrigger(Line);
	if (not Played)
	{
		return;
	}
	const FWorldBuilderTrigger* const Now = Log.FindPresent(Document().Mission, Line);
	// As it was called in the match; another trigger can have its number by now.
	const bool bHasName = not Played->Name.TrimStartAndEnd().IsEmpty();
	const FText Name = bHasName ? FText::FromString(Played->Name) : FText::Format(LOCTEXT("Unnamed", "Trigger {0}"), Played->Id);
	FText Text = GetKindText(Line.Kind);
	FWorldBuilderStatementPlace Place;
	const auto Describe = [this, Played](const FWorldBuilderStatement& Statement)
	{
		return WorldBuilderStatementTexts::GetSentence(Document(), Catalog(), Statement, Played);
	};
	if (const FWorldBuilderStatement* const Condition = Log.FindCondition(Line))
	{
		Text = FText::Format(LOCTEXT("False", "Did not run, this was false: {0}"), Describe(*Condition));
		// The player may have changed the trigger after the match.
		const bool bIsSame = Now && Now->Conditions.IsValidIndex(Line.Statement) && Now->Conditions[Line.Statement] == *Condition;
		Place = bIsSame ? FWorldBuilderStatementPlace{EWorldBuilderStatementRole::Condition, Line.Statement} : Place;
	}
	else if (const FWorldBuilderStatement* const Event = Log.FindEvent(Line))
	{
		Text = FText::Format(LOCTEXT("RanBy", "Ran: {0}"), Describe(*Event));
	}
	else if (const FWorldBuilderStatement* const Action = Log.FindAction(Line))
	{
		Text = FText::Format(LOCTEXT("Skipped", "Skipped, something was not known: {0}"), Describe(*Action));
		const FWorldBuilderStatement* const Same = Now ? Now->FindAction(Line.Statement) : nullptr;
		Place = Same && *Same == *Action ? FindActionPlace(*Now, *Same) : Place;
	}
	if (Line.Times > 1)
	{
		Text = FText::Format(LOCTEXT("Again", "{0} ({1} times, last at {2})"), Text, Line.Times, FormatClock(Line.LastSeconds));
	}
	const bool bIsHeld = Line.Kind == EWorldBuilderTriggerLogKind::Held || Line.Kind == EWorldBuilderTriggerLogKind::Skipped;
	AddNotice(FText::Format(LOCTEXT("LogName", "{0}  {1}"), FormatClock(Line.Seconds), Name), Text,
	          bIsHeld ? M_Skin.Warning() : M_Skin.Muted(), [this, Id = Now ? Now->Id : INDEX_NONE, Place]
	{
		SelectProblem(Id, Place);
	});
}

// ---------------------------------------------------------------------------------------------- Start with a trigger

bool UW_WorldBuilderTriggers::GetCanPlayFrom() const
{
	const FWorldBuilderTrigger* const Trigger = Triggers().GetTrigger();
	return Trigger && Trigger->bIsEnabled && Document().Header.Type == EWorldBuilderMapType::Mission;
}

void UW_WorldBuilderTriggers::PlayFromTrigger()
{
	const int32 Id = Triggers().GetSelectedTrigger();
	Triggers().FinishEdit();
	M_Builder->TestPlay(Id);
}

void UW_WorldBuilderTriggers::AddPlayButton()
{
	if (Document().Header.Type != EWorldBuilderMapType::Mission)
	{
		return;
	}
	UWorldBuilderButton* const Button = Parts().MakeButton(LOCTEXT("PlayFrom", "Play, starting with this trigger"), false, [this]
	{
		RunNextTick([this] { PlayFromTrigger(); });
	}, GetCanPlayFrom());
	Parts().AddTip(*Button, LOCTEXT("PlayFromTip", "It runs at the start of the match, also when its conditions are false."));
	Parts().AddButtonRow(*M_Widgets.About, {Button});
}

#undef LOCTEXT_NAMESPACE
