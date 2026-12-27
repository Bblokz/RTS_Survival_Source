// Copyright (C) Bas Blokzijl - All rights reserved.

// The way from a line of a trigger to the tool that makes what the line needs, and back to that line.

#include "W_WorldBuilder.h"

#include "Components/PanelWidget.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmList.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "WorldBuilderControls.h"

#define LOCTEXT_NAMESPACE "WorldBuilderMakeForTrigger"

namespace WorldBuilderMakeForTriggerPrivate
{
	/** @return The tool that makes what the field names. */
	EWorldBuilderTool GetTool(const EWorldBuilderField Field)
	{
		switch (Field)
		{
		case EWorldBuilderField::Region:
		case EWorldBuilderField::SearchRegion:
		case EWorldBuilderField::SecondPoint:
		case EWorldBuilderField::NearPoint:
		case EWorldBuilderField::ElsePlace:
		case EWorldBuilderField::Place: return EWorldBuilderTool::Points;
		case EWorldBuilderField::Force:
		case EWorldBuilderField::Route:
		case EWorldBuilderField::ElseAttackers:
		case EWorldBuilderField::Attackers: return EWorldBuilderTool::Enemy;
		case EWorldBuilderField::Objective: return EWorldBuilderTool::Objectives;
		case EWorldBuilderField::Film: return EWorldBuilderTool::Intro;
		default: return EWorldBuilderTool::Units;
		}
	}

	TArray<int32> ListKeys(const UWorldBuilderEditor& Editor, const EWorldBuilderField Field)
	{
		TArray<int32> Keys;
		for (const FWorldBuilderTriggerChoice& Choice : WorldBuilderTriggerChoices::List(*Editor.GetDocument(), *Editor.GetCatalog(), Field))
		{
			Keys.Add(Choice.Key);
		}
		return Keys;
	}

	/** @return What the player made or chose in the tool, without the copies that mirroring adds; INDEX_NONE when that is not known. */
	int32 GetMade(const UWorldBuilderEditor& Editor, const EWorldBuilderField Field)
	{
		const FWorldBuilderMissionEditor& Mission = Editor.GetMission();
		if (WorldBuilderFields::GetIsTarget(Field))
		{
			// A unit or a whole force: keys go up, so the higher one was made later.
			return FMath::Max(Editor.GetLastPlacedKey(), Mission.GetSelectedKey());
		}
		switch (Field)
		{
		case EWorldBuilderField::Region:
		case EWorldBuilderField::SearchRegion:
		case EWorldBuilderField::SecondPoint:
		case EWorldBuilderField::NearPoint:
		case EWorldBuilderField::ElsePlace:
		case EWorldBuilderField::Place: return Mission.GetSelectedPointKey();
		case EWorldBuilderField::Force:
		case EWorldBuilderField::Route:
		case EWorldBuilderField::ElseAttackers:
		case EWorldBuilderField::Attackers: return Mission.GetSelectedKey();
		case EWorldBuilderField::Objective: return Mission.GetSelectedObjective();
		default: return INDEX_NONE;
		}
	}

	/** @return The key that the line should take now; INDEX_NONE when nothing was made for it. */
	int32 FindMade(const UWorldBuilderEditor& Editor, const FWorldBuilderTriggerReturn& Return)
	{
		const TArray<int32> Keys = ListKeys(Editor, Return.Field);
		const auto GetIsNew = [&Return](const int32 Key) { return not Return.Known.Contains(Key); };
		if (Keys.Contains(Return.Made) && GetIsNew(Return.Made))
		{
			return Return.Made;
		}
		const int32 Newest = Keys.FindLastByPredicate(GetIsNew);
		return Newest == INDEX_NONE ? INDEX_NONE : Keys[Newest];
	}

	/** Lets the next click on the map place what the field needs. */
	void PrepareTool(FWorldBuilderMissionEditor& Mission, const EWorldBuilderField Field)
	{
		switch (Field)
		{
		case EWorldBuilderField::Region:
		case EWorldBuilderField::SearchRegion:
		case EWorldBuilderField::SecondPoint:
		case EWorldBuilderField::NearPoint:
		case EWorldBuilderField::ElsePlace:
		case EWorldBuilderField::Place:
			Mission.SelectPoint(INDEX_NONE);
			Mission.SetPlacedShape(WorldBuilderFields::GetIsRegion(Field) ? EWorldBuilderRegionShape::Circle : EWorldBuilderRegionShape::None);
			break;
		case EWorldBuilderField::Force:
		case EWorldBuilderField::Route:
		case EWorldBuilderField::ElseAttackers:
		case EWorldBuilderField::Attackers:
			Mission.SelectGroup(INDEX_NONE);
			Mission.StartPlacing(EWorldBuilderGroupType::AttackWave);
			break;
		case EWorldBuilderField::Objective:
			Mission.AddObjective();
			break;
		default:
			break;
		}
	}
}

void UW_WorldBuilder::LeaveTriggerLine(const EWorldBuilderField Field)
{
	using namespace WorldBuilderMakeForTriggerPrivate;
	const FWorldBuilderTriggerEditor& Triggers = M_Editor->GetMission().GetTriggers();
	FWorldBuilderTriggerReturn Return;
	Return.TriggerId = Triggers.GetSelectedTrigger();
	Return.Place = Triggers.GetPlace();
	Return.Step = Triggers.GetStep();
	Return.Field = Field;
	Return.Tool = GetTool(Field);
	Return.Known = ListKeys(*M_Editor, Field);
	M_Editor->GetSettings().Tool = Return.Tool;
	M_Editor->ShowLayersFor(Return.Tool);
	M_Editor->ApplySettings();
	M_TriggerReturn = MoveTemp(Return);
	bM_NeedsRefresh = true;
}

void UW_WorldBuilder::MakeForTrigger(const EWorldBuilderField Field)
{
	if (not GetIsValidEditor() || not M_Editor->GetMission().GetTriggers().GetStatement())
	{
		return;
	}
	M_Editor->GetMission().FinishEdit();
	LeaveTriggerLine(Field);
	if (Field == EWorldBuilderField::Film)
	{
		StartFilmForTrigger();
		return;
	}
	WorldBuilderMakeForTriggerPrivate::PrepareTool(M_Editor->GetMission(), Field);
}

void UW_WorldBuilder::StartFilmForTrigger()
{
	FWorldBuilderMissionEditor& Mission = M_Editor->GetMission();
	const int32 Present = Mission.GetTriggers().GetStatement()->GetKey(EWorldBuilderField::Film);
	const bool bIsWaiting = Present != INDEX_NONE && not WorldBuilderFilmList::GetCanPlay(M_Editor->GetDocument()->Mission.Shots, Present);
	if (bIsWaiting)
	{
		// The player was here before and made no shots.
		Mission.OpenFilm(Present);
		return;
	}
	const int32 Number = Mission.StartFilm();
	if (Number == INDEX_NONE)
	{
		return;
	}
	Mission.GetTriggers().EditStatement(LOCTEXT("NewFilm", "New film for a trigger"), [Number](FWorldBuilderStatement& Line)
	{
		Line.SetKey(EWorldBuilderField::Film, Number);
	});
}

void UW_WorldBuilder::EditFilmOfTrigger(const int32 Number)
{
	if (not GetIsValidEditor())
	{
		return;
	}
	M_Editor->GetMission().FinishEdit();
	LeaveTriggerLine(EWorldBuilderField::Film);
	M_Editor->GetMission().OpenFilm(Number);
}

void UW_WorldBuilder::NoteMadeForTrigger()
{
	if (not M_TriggerReturn.IsSet())
	{
		return;
	}
	const int32 Made = WorldBuilderMakeForTriggerPrivate::GetMade(*M_Editor, M_TriggerReturn->Field);
	const bool bIsNew = Made != INDEX_NONE && not M_TriggerReturn->Known.Contains(Made);
	M_TriggerReturn->Made = bIsNew ? Made : M_TriggerReturn->Made;
}

void UW_WorldBuilder::ReturnToTrigger()
{
	M_Editor->GetMission().FinishEdit();
	NoteMadeForTrigger();
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Triggers;
	M_Editor->GetMission().GetTriggers().ReturnToScreen();
	M_Editor->ApplySettings();
	FinishTriggerReturn();
}

void UW_WorldBuilder::FinishTriggerReturn()
{
	if (not M_TriggerReturn.IsSet())
	{
		return;
	}
	const FWorldBuilderTriggerReturn Return = MoveTemp(M_TriggerReturn.GetValue());
	M_TriggerReturn.Reset();
	FWorldBuilderTriggerEditor& Triggers = M_Editor->GetMission().GetTriggers();
	if (not WorldBuilderTriggers::Find(M_Editor->GetDocument()->Mission, Return.TriggerId))
	{
		return;
	}
	// What was open stays open, and undo has moved it along with its line.
	if (Triggers.GetSelectedTrigger() != Return.TriggerId || not Triggers.GetStatement())
	{
		Triggers.SelectTrigger(Return.TriggerId);
		Triggers.SelectStatement(Return.Place);
		Triggers.SelectStep(Return.Step);
	}
	const FWorldBuilderStatement* const Line = Triggers.GetStatement();
	// Undo can have put another line there. A new film was named by the line when it began.
	if (not Line || Return.Field == EWorldBuilderField::Film || not WorldBuilderStatements::FindField(*Line, Return.Field))
	{
		return;
	}
	const int32 Made = WorldBuilderMakeForTriggerPrivate::FindMade(*M_Editor, Return);
	if (Made == INDEX_NONE || Line->GetKey(Return.Field) == Made)
	{
		return;
	}
	Triggers.EditStatement(LOCTEXT("TakeNew", "Use it in the trigger"), [&Return, Made](FWorldBuilderStatement& Changed)
	{
		Changed.SetKey(Return.Field, Made);
	});
}

void UW_WorldBuilder::ForgetTriggerReturn(const EWorldBuilderTool Tool)
{
	if (not M_TriggerReturn.IsSet() || Tool == EWorldBuilderTool::Triggers || Tool == M_TriggerReturn->Tool)
	{
		return;
	}
	// A force can be a target as well as a unit.
	const bool bStillMakesIt = WorldBuilderFields::GetIsTarget(M_TriggerReturn->Field)
		&& (Tool == EWorldBuilderTool::Enemy || Tool == EWorldBuilderTool::Units);
	if (not bStillMakesIt)
	{
		M_TriggerReturn.Reset();
	}
}

void UW_WorldBuilder::AddTriggerReturn(UPanelWidget& Body)
{
	const bool bHasTrigger = M_TriggerReturn.IsSet()
		&& WorldBuilderTriggers::Find(M_Editor->GetDocument()->Mission, M_TriggerReturn->TriggerId);
	if (not bHasTrigger)
	{
		return;
	}
	constexpr bool bIsActive = true;
	UWorldBuilderButton* const Button = Parts().MakePictureTextButton(LOCTEXT("BackToTrigger", "Back to the trigger"), LoadIcon(TEXT("Triggers")),
	                                                                  bIsActive, [this] { RunNextTick([this] { ReturnToTrigger(); }); });
	Parts().AddTip(*Button, WorldBuilderTriggerChoices::GetTriggerName(M_Editor->GetDocument()->Mission, M_TriggerReturn->TriggerId));
	Parts().AddButtonRow(Body, {Button});
}

#undef LOCTEXT_NAMESPACE
