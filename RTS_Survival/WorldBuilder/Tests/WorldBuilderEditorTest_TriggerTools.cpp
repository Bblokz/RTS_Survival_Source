// Copyright (C) Bas Blokzijl - All rights reserved.

// Steps of the automatic builder test for the tools around triggers. They work with the triggers of the trap, which are the
// last ones of the list by now, and leave the map as they found it.

#include "WorldBuilderEditorTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderSession.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilderTriggers.h"

namespace WorldBuilderEditorTriggerToolStepsPrivate
{
	using ELog = EWorldBuilderTriggerLogKind;
	using ETemplate = EWorldBuilderTriggerTemplate;

	const TCHAR* const TrapWord = TEXT("trap");
	constexpr int32 TrapTriggers = 4;
	const FVector2D MenuPlace(700.0, 240.0);

	/** @return The place of the first trigger with a condition that has no objective, or INDEX_NONE. */
	int32 FindWithCondition(const FWorldBuilderMission& Mission)
	{
		return Mission.Triggers.IndexOfByPredicate([](const FWorldBuilderTrigger& Trigger)
		{
			return not Trigger.bIsForObjective && not Trigger.Conditions.IsEmpty();
		});
	}
}

void UWorldBuilderEditorTestSubsystem::AddTriggerToolSteps()
{
	using namespace WorldBuilderEditorTriggerToolStepsPrivate;
	constexpr bool bPicture = true;
	const TSharedRef<FWorldBuilderMission> Before = MakeShared<FWorldBuilderMission>();
	// The trigger screen opens after the step that chooses its tool.
	M_Steps.Add({TEXT("trigger_tools"), [this, Before]
	{
		*Before = M_Editor->GetDocument()->Mission;
		M_Editor->GetSettings().Tool = EWorldBuilderTool::Triggers;
		M_Editor->ApplySettings();
		M_Editor->GetMission().GetTriggers().ReturnToScreen();
	}, false});
	M_Steps.Add({TEXT("13a_trigger_search"), [this] { StepTriggerSearch(); }, bPicture});
	M_Steps.Add({TEXT("13b_where_used"), [this] { StepWhereUsed(); }, bPicture});
	M_Steps.Add({TEXT("short_list_rules"), [this] { StepShortList(); }, false});
	M_Steps.Add({TEXT("13c_trigger_templates"), [this]
	{
		M_Widget->GetTriggerScreen()->ClearSearch();
		M_Widget->GetTriggerScreen()->OpenTemplatePicker();
	}, bPicture});
	M_Steps.Add({TEXT("new_templates"), [this] { StepNewTemplates(); }, false});
	M_Steps.Add({TEXT("13d_trigger_log"), [this] { StepTriggerLog(); }, bPicture});
	M_Steps.Add({TEXT("trigger_log_rules"), [this] { StepTriggerLogRules(); }, false});
	M_Steps.Add({TEXT("13e_trigger_menu"), [this] { M_Widget->GetTriggerScreen()->OpenMenu(MenuPlace); }, bPicture});
	M_Steps.Add({TEXT("trigger_tools_end"), [this, Before]
	{
		M_Widget->GetTriggerScreen()->ClosePopup();
		Check(M_Editor->GetDocument()->Mission == *Before, TEXT("trigger_tools_leave_the_map"));
		M_Widget->CloseTriggerScreen();
		M_Editor->GetSettings().Tool = EWorldBuilderTool::Objectives;
		M_Editor->ApplySettings();
	}, false});
}

void UWorldBuilderEditorTestSubsystem::StepTriggerSearch()
{
	using namespace WorldBuilderEditorTriggerToolStepsPrivate;
	UW_WorldBuilderTriggers* const Screen = M_Widget->GetTriggerScreen();
	const TArray<FWorldBuilderTrigger>& Triggers = M_Editor->GetDocument()->Mission.Triggers;
	Check(Screen->ListFound().Num() == Triggers.Num(), TEXT("no_search_shows_all_triggers"));
	Screen->SearchTriggers(TrapWord);
	const TArray<int32> Found = Screen->ListFound();
	bool bHasAll = true;
	for (int32 FromEnd = 1; FromEnd <= TrapTriggers; ++FromEnd)
	{
		bHasAll &= Found.Contains(Triggers[Triggers.Num() - FromEnd].Id);
	}
	Check(bHasAll && Found.Num() < Triggers.Num(), TEXT("search_triggers"), FString::FromInt(Found.Num()));
}

void UWorldBuilderEditorTestSubsystem::StepWhereUsed()
{
	using namespace WorldBuilderEditorTriggerToolStepsPrivate;
	UW_WorldBuilderTriggers* const Screen = M_Widget->GetTriggerScreen();
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	Screen->ClearSearch();
	Check(Screen->ListFound().Num() == Mission.Triggers.Num(), TEXT("empty_the_search"));
	const FWorldBuilderPoint* const Region = Mission.Points.FindByPredicate([](const FWorldBuilderPoint& Point)
	{
		return Point.Name.Contains(TrapWord);
	});
	if (not Region)
	{
		Check(false, TEXT("where_is_the_trap_used"), TEXT("no region"));
		return;
	}
	const FWorldBuilderTriggerUse Use = {EWorldBuilderField::Place, Region->Key};
	const TArray<int32> Users = WorldBuilderTriggerSearch::ListUsers(Mission, Use);
	if (Users.Num() > 0)
	{
		M_Widget->ShowTriggerUser(Users[0], Use);
	}
	// All but the one that counts.
	Check(Users.Num() == TrapTriggers - 1 && Screen->ListFound() == Users, TEXT("where_is_the_trap_used"), FString::FromInt(Users.Num()));
}

void UWorldBuilderEditorTestSubsystem::StepShortList()
{
	UW_WorldBuilderTriggers* const Screen = M_Widget->GetTriggerScreen();
	FWorldBuilderTriggerEditor& Commands = M_Editor->GetMission().GetTriggers();
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	const FWorldBuilderMission Before = Mission;
	const TArray<int32> Users = Screen->ListFound();
	if (Users.Num() < 2)
	{
		Check(false, TEXT("delete_in_a_short_list"), TEXT("too few triggers"));
		return;
	}
	// The last one of the short list: without it another trigger of the map would be next.
	Commands.SelectTrigger(Users.Last());
	Screen->DeleteChosen();
	const TArray<int32> Left = Screen->ListFound();
	Check(Left.Num() == Users.Num() - 1 && Commands.GetSelectedTrigger() == Left.Last(), TEXT("delete_in_a_short_list"));
	M_Editor->Undo();
	Commands.SelectTrigger(Users[0]);
	Commands.SelectStatement({EWorldBuilderStatementRole::Event, 0});
	const bool bIsCopied = Commands.Copy();
	Screen->PasteCopy();
	Check(bIsCopied && Screen->ListFound() == Users, TEXT("a_pasted_line_keeps_the_short_list"));
	M_Editor->Undo();
	Screen->SearchTriggers(TEXT("no trigger has these words"));
	Commands.SelectTrigger(Users[0]);
	Commands.Copy();
	Screen->PasteCopy();
	Check(Screen->ListFound().Num() == Mission.Triggers.Num(), TEXT("a_pasted_trigger_can_be_seen"));
	M_Editor->Undo();
	Check(Mission == Before, TEXT("undo_in_a_short_list"));
}

void UWorldBuilderEditorTestSubsystem::StepNewTemplates()
{
	using namespace WorldBuilderEditorTriggerToolStepsPrivate;
	UW_WorldBuilderTriggers* const Screen = M_Widget->GetTriggerScreen();
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	const FWorldBuilderMission Before = Mission;
	Check(Screen->GetPicker().Rows.Num() == static_cast<int32>(ETemplate::Count), TEXT("every_template_is_offered"));
	Screen->ClosePopup();
	for (const ETemplate Template : {ETemplate::HoldOut, ETemplate::Escort, ETemplate::HiddenEnemies, ETemplate::BossWave})
	{
		const FString Number = FString::FromInt(static_cast<int32>(Template));
		const bool bIsAdded = M_Editor->GetMission().GetTriggers().AddTemplate(Template);
		Check(bIsAdded && Mission.Triggers.Num() > Before.Triggers.Num(), TEXT("add_a_new_template"), Number);
		if (bIsAdded)
		{
			M_Editor->Undo();
		}
		Check(Mission == Before, TEXT("undo_a_new_template"), Number);
	}
}

void UWorldBuilderEditorTestSubsystem::StepTriggerLog()
{
	using namespace WorldBuilderEditorTriggerToolStepsPrivate;
	UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this);
	UW_WorldBuilderTriggers* const Screen = M_Widget->GetTriggerScreen();
	Check(not Screen->FindLog(), TEXT("no_log_without_a_match"));
	if (not IsValid(Session) || not Session->GetDocument().IsValid())
	{
		Check(false, TEXT("log_of_a_match"), TEXT("no session"));
		return;
	}
	const TSharedRef<FWorldBuilderDocument> Map = Session->GetDocument().ToSharedRef();
	Session->GetTestMatch().Plan(Map, INDEX_NONE);
	const TSharedPtr<FWorldBuilderTriggerLog> Log = Session->GetTestMatch().Begin(Map->Header.Id);
	const int32 Last = Map->Mission.Triggers.Num() - 1;
	const int32 Waiting = FindWithCondition(Map->Mission);
	constexpr float Soon = 4.f;
	constexpr float Later = 75.f;
	Log->Add(ELog::Ran, Last - 1, Soon);
	Log->Add(ELog::Started, 0, Soon);
	if (Waiting != INDEX_NONE)
	{
		constexpr int32 FirstCondition = 0;
		Log->Add(ELog::Held, Waiting, Soon, FirstCondition);
		Log->Add(ELog::Held, Waiting, Later, FirstCondition);
	}
	Log->Add(ELog::Ran, Last, Later);
	Screen->ShowLog(true);
	Check(Screen->FindLog() == Log.Get(), TEXT("log_of_a_match"));
}

void UWorldBuilderEditorTestSubsystem::StepTriggerLogRules()
{
	UW_WorldBuilderTriggers* const Screen = M_Widget->GetTriggerScreen();
	Screen->ShowLog(false);
	if (UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this))
	{
		Session->GetTestMatch() = FWorldBuilderTestMatch();
	}
	Check(not Screen->FindLog(), TEXT("forget_the_log"));
}

#endif
