// Copyright (C) Bas Blokzijl - All rights reserved.

// How UW_WorldBuilder opens and closes the trigger screen (UI/W_WorldBuilderTriggers.h), and what the other panels show
// about triggers.

#include "W_WorldBuilder.h"

#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTrigger.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderController.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "W_WorldBuilderTriggers.h"
#include "WorldBuilderControls.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerPanels"

void UW_WorldBuilder::RefreshTriggerScreen()
{
	if (not GetIsValidEditor() || not M_Editor->GetIsReady())
	{
		return;
	}
	const EWorldBuilderTool Tool = M_Editor->GetSettings().Tool;
	FWorldBuilderTriggerEditor& Triggers = M_Editor->GetMission().GetTriggers();
	if (Tool != EWorldBuilderTool::Triggers)
	{
		M_ToolBeforeTriggers = Tool;
		Triggers.ReturnToScreen();
		Triggers.ForgetUse();
		ForgetTriggerReturn(Tool);
		NoteMadeForTrigger();
	}
	const bool bIsWanted = Tool == EWorldBuilderTool::Triggers && Triggers.GetView() == EWorldBuilderTriggerView::Screen;
	if (bIsWanted == IsValid(M_TriggerScreen))
	{
		if (bIsWanted && not FApp::CanEverRender())
		{
			// The screen updates itself when it is drawn.
			M_TriggerScreen->UpdateWidgets();
		}
		return;
	}
	bM_NeedsRefresh = true;
	if (not bIsWanted)
	{
		M_TriggerScreen->RemoveFromParent();
		M_TriggerScreen = nullptr;
		if (M_Controller.IsValid())
		{
			M_Controller->FocusGame();
		}
		return;
	}
	// The player can also come back with the key or the button of the tool.
	FinishTriggerReturn();
	M_TriggerScreen = CreateWidget<UW_WorldBuilderTriggers>(this, UW_WorldBuilderTriggers::StaticClass());
	M_TriggerScreen->InitScreen(*this, *M_Editor);
	UCanvasPanelSlot* const ScreenSlot = M_Canvas->AddChildToCanvas(M_TriggerScreen);
	ScreenSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	ScreenSlot->SetOffsets(FMargin(0.f));
	// Over the panels, under the dialogs.
	constexpr int32 ScreenZOrder = 5;
	ScreenSlot->SetZOrder(ScreenZOrder);
}

UW_WorldBuilderTriggers* UW_WorldBuilder::GetTriggerScreen() const
{
	return M_TriggerScreen;
}

void UW_WorldBuilder::CloseTriggerScreen()
{
	if (not GetIsValidEditor())
	{
		return;
	}
	M_Editor->GetSettings().Tool = M_ToolBeforeTriggers;
	M_Editor->ApplySettings();
}

void UW_WorldBuilder::OpenTrigger(const int32 Id)
{
	M_TriggerReturn.Reset();
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Triggers;
	M_Editor->ApplySettings();
	M_Editor->GetMission().GetTriggers().ReturnToScreen();
	M_Editor->GetMission().GetTriggers().SelectTrigger(Id);
}

void UW_WorldBuilder::ShowTriggerUser(const int32 Id, const FWorldBuilderTriggerUse& Use)
{
	OpenTrigger(Id);
	M_Editor->GetMission().GetTriggers().ShowUses(Use);
}

void UW_WorldBuilder::BuildTriggersPanel(UPanelWidget& Body)
{
	const FWorldBuilderTriggerEditor& Triggers = M_Editor->GetMission().GetTriggers();
	const FWorldBuilderStatement* const Statement = Triggers.GetStatement();
	const FWorldBuilderFieldInfo* const Field =
		Statement ? WorldBuilderStatements::FindField(*Statement, Triggers.GetPickedField()) : nullptr;
	const bool bIsPicking = Triggers.GetView() == EWorldBuilderTriggerView::Pick && Field;
	if (bIsPicking)
	{
		Parts().AddHeading(Body, FText::Format(LOCTEXT("Pick", "Choose: {0}"), Field->Label));
		Parts().AddNote(Body, WorldBuilderStatements::Get(Statement->Kind).Name);
	}
	else
	{
		Parts().AddNote(Body, LOCTEXT("LookNote", "Yellow: events. Violet: conditions. Blue: actions."));
	}
	Parts().AddButtonRow(Body, {Parts().MakeButton(
		bIsPicking ? LOCTEXT("CancelPick", "Cancel") : LOCTEXT("Return", "Back to the triggers"), true, [this]
		{
			M_Editor->GetMission().GetTriggers().ReturnToScreen();
			bM_NeedsRefresh = true;
		})});
}

void UW_WorldBuilder::AddTriggerUsers(UPanelWidget& Body, const EWorldBuilderField Field, const int32 Key)
{
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	const FWorldBuilderTriggerUse Use = {Field, Key};
	TArray<int32> Users = WorldBuilderTriggerSearch::ListUsers(Mission, Use);
	// The one that decides an objective has a button of its own.
	const FWorldBuilderTrigger* const Deciding =
		Field == EWorldBuilderField::Objective ? WorldBuilderObjectiveTriggers::FindFor(Mission, Key) : nullptr;
	Users.Remove(Deciding ? Deciding->Id : INDEX_NONE);
	if (Users.IsEmpty())
	{
		return;
	}
	Parts().AddHeading(Body, LOCTEXT("TriggerUsers", "Triggers that use it"));
	for (const int32 Id : Users)
	{
		Parts().AddButtonRow(Body, {Parts().MakePictureTextButton(WorldBuilderTriggerChoices::GetTriggerName(Mission, Id),
		                                                          LoadIcon(TEXT("Triggers")), false, [this, Id, Use]
		{
			ShowTriggerUser(Id, Use);
		})});
	}
}

#undef LOCTEXT_NAMESPACE
