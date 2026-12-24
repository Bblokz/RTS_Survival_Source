// Copyright (C) Bas Blokzijl - All rights reserved.

// The lines of one list of a trigger. An If/Then/Else shows as a tree: its conditions and actions stand further to the right.

#include "W_WorldBuilderTriggers.h"

#include "Components/ScrollBox.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStatementTexts.h"
#include "WorldBuilderControls.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerBlocks"

namespace WorldBuilderTriggerBlocksPrivate
{
	using EKind = EWorldBuilderStatementKind;
	using ERole = EWorldBuilderStatementRole;

	constexpr float StatementIndent = 34.f;
	// What is in an If begins below the word, not below its icon.
	constexpr float DepthIndent = 32.f;
	// The parts of an objective stand side by side, so they have less room.
	constexpr float ColumnIndent = 10.f;
	constexpr float ColumnDepthIndent = 12.f;

	float GetIndent(const bool bIsInColumn, const int32 Depth)
	{
		return bIsInColumn ? ColumnIndent + ColumnDepthIndent * Depth : StatementIndent + DepthIndent * Depth;
	}

	/** @return Whether nothing stands between this mark and the one before it. */
	bool GetIsEmptyAbove(const TArray<FWorldBuilderStatement>& Statements, const int32 Line)
	{
		const EKind Above = Line > 0 ? Statements[Line - 1].Kind : EKind::EndBlock;
		return WorldBuilderBlocks::GetIsInnerMark(Statements[Line].Kind) && WorldBuilderBlocks::GetIsMark(Above) && Above != EKind::EndBlock;
	}
}

void UW_WorldBuilderTriggers::AddStatementLines(UPanelWidget& Body, const FWorldBuilderTrigger& Trigger,
                                                const FWorldBuilderStatementList& List)
{
	using namespace WorldBuilderTriggerBlocksPrivate;
	const TArray<FWorldBuilderStatement>& Statements = Trigger.GetStatements(List.Role, List.Part);
	const TArray<WorldBuilderBlocks::FLinePlace> Places =
		List.Role == ERole::Action ? WorldBuilderBlocks::ListPlaces(Statements) : TArray<WorldBuilderBlocks::FLinePlace>();
	for (int32 Line = 0; Line < Statements.Num(); ++Line)
	{
		const int32 Depth = Places.IsValidIndex(Line) ? Places[Line].Depth : 0;
		if (GetIsEmptyAbove(Statements, Line))
		{
			const bool bIsForCondition = Statements[Line].Kind == EKind::ThenBlock;
			AddNewLine(Body, bIsForCondition ? ERole::Condition : ERole::Action, {List.Role, Line - 1, List.Part}, Depth + 1);
		}
		// Where a block ends shows in the indent of what follows.
		if (Statements[Line].Kind != EKind::EndBlock)
		{
			AddStatementLine(Body, Statements[Line], {List.Role, Line, List.Part}, Depth);
		}
	}
}

void UW_WorldBuilderTriggers::AddNewLine(UPanelWidget& Body, const EWorldBuilderStatementRole Role,
                                         const FWorldBuilderStatementPlace& Place, const int32 Depth)
{
	const FWorldBuilderTrigger* const Trigger = Triggers().GetTrigger();
	FWorldBuilderLineLook Look;
	switch (Role)
	{
	case EWorldBuilderStatementRole::Event: Look.Text = LOCTEXT("AddEvent", "Add an event"); break;
	case EWorldBuilderStatementRole::Condition: Look.Text = LOCTEXT("AddCondition", "Add a condition"); break;
	default: Look.Text = LOCTEXT("AddAction", "Add an action"); break;
	}
	Look.Color = M_Skin.Muted();
	Look.Indent = WorldBuilderTriggerBlocksPrivate::GetIndent(Trigger && Trigger->bIsForObjective, Depth);
	AddLine(Body, Look, [this, Place, Role]
	{
		Triggers().SelectStatement(Place);
		OpenStatementPicker(Role);
	});
	// A right click is for the menu.
	M_Lines.Last().Select = [this, Place] { Triggers().SelectStatement(Place); };
}

void UW_WorldBuilderTriggers::AddStatementLine(UPanelWidget& Body, const FWorldBuilderStatement& Statement,
                                               const FWorldBuilderStatementPlace& Place, const int32 Depth)
{
	using namespace WorldBuilderTriggerBlocksPrivate;
	const FWorldBuilderTrigger* const Trigger = Triggers().GetTrigger();
	const bool bIsInColumn = Trigger && Trigger->bIsForObjective;
	const FWorldBuilderStatementInfo& Info = WorldBuilderStatements::Get(Statement.Kind);
	const bool bIsLive = Trigger && WorldBuilderBlocks::GetIsLive(Trigger->GetStatements(Place.Role, Place.Part), Place.Index);
	const bool bIsBroken = Info.Fields.ContainsByPredicate([this, &Statement](const FWorldBuilderFieldInfo& Field)
	{
		return WorldBuilderStatementTexts::GetIsMissing(Document(), Catalog(), Statement, Field.Field);
	}) || GetIsLineBroken(Place);
	const FText Sentence = WorldBuilderStatementTexts::GetSentence(Document(), Catalog(), Statement);
	FWorldBuilderLineLook Look;
	Look.Text = Statement.bIsEnabled ? Sentence : FText::Format(LOCTEXT("OffLine", "(off) {0}"), Sentence);
	Look.Icon = WorldBuilderBlocks::GetIsInnerMark(Statement.Kind) ? TEXT("") : Info.Icon;
	Look.Color = not bIsLive ? M_Skin.Muted() : bIsBroken ? M_Skin.Warning() : M_Skin.Bright();
	Look.Indent = GetIndent(bIsInColumn, Depth);
	Look.bWraps = bIsInColumn;
	Look.bIsBold = WorldBuilderBlocks::GetIsMark(Statement.Kind);
	Look.bIsChosen = Triggers().GetStatement() && Triggers().GetPlace() == Place;
	AddLine(Body, Look, [this, Place] { Triggers().SelectStatement(Place); });
}

bool UW_WorldBuilderTriggers::GetIsLineBroken(const FWorldBuilderStatementPlace& Place) const
{
	return M_Issues.ContainsByPredicate([Id = Triggers().GetSelectedTrigger(), &Place](const FWorldBuilderTriggerIssue& Found)
	{
		return Found.Issue.bIsError && Found.TriggerId == Id && Found.Place.Index != INDEX_NONE && Found.Place == Place;
	});
}

void UW_WorldBuilderTriggers::ShowBlockMark(const FWorldBuilderStatement& Statement)
{
	const bool bIsIf = Statement.Kind == EWorldBuilderStatementKind::IfBlock;
	const EWorldBuilderStatementRole Role = bIsIf ? EWorldBuilderStatementRole::Condition : EWorldBuilderStatementRole::Action;
	constexpr bool bIsActive = false;
	Parts().AddButtonRow(*M_Widgets.Fields, {
		Parts().MakeButton(bIsIf ? LOCTEXT("AddCondition", "Add a condition") : LOCTEXT("AddAction", "Add an action"), bIsActive,
		                   [this, Role] { RunNextTick([this, Role] { OpenStatementPicker(Role); }); }, Triggers().GetCanAdd(Role))
	});
}

#undef LOCTEXT_NAMESPACE
