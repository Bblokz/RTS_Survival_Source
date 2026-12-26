// Copyright (C) Bas Blokzijl - All rights reserved.

// How UW_WorldBuilder opens and closes the cutting room (UI/W_WorldBuilderCuttingRoom.h), the screen of the Films tool.

#include "W_WorldBuilder.h"

#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderController.h"
#include "W_WorldBuilderCuttingRoom.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderMinimap.h"

UTextureRenderTarget2D* UW_WorldBuilder::GetMapPicture() const
{
	return IsValid(M_Overview.Minimap) ? M_Overview.Minimap->GetPicture() : nullptr;
}

void UW_WorldBuilder::PlayFilm(const int32 Number)
{
	M_Editor->GetMission().FinishEdit();
	RunNextTick([this, Number]
	{
		if (M_Controller.IsValid())
		{
			M_Controller->ShowFilm(Number);
		}
	});
}

void UW_WorldBuilder::RefreshCuttingRoom()
{
	if (not GetIsValidEditor() || not M_Editor->GetIsReady())
	{
		return;
	}
	if (not IsValid(M_CuttingRoom) && M_SoundImports.SetDocument(*M_Editor->GetDocument()))
	{
		ClearSoundImportMessage();
	}
	const bool bIsWanted = M_Editor->GetSettings().Tool == EWorldBuilderTool::Intro;
	if (bIsWanted != IsValid(M_CuttingRoom))
	{
		bIsWanted ? OpenCuttingRoom() : CloseCuttingRoom();
		bM_NeedsRefresh = true;
	}
	if (not IsValid(M_CuttingRoom))
	{
		return;
	}
	if (not FApp::CanEverRender() && not GetIsShowingShots())
	{
		// The screen updates itself when it is drawn.
		M_CuttingRoom->UpdateWidgets();
	}
	if (M_CuttingRoom->GetHasSelection() != bM_HadFilmSelection)
	{
		// For the buttons of the toolbar that need something chosen.
		bM_HadFilmSelection = M_CuttingRoom->GetHasSelection();
		bM_NeedsRefresh = true;
	}
}

void UW_WorldBuilder::OpenCuttingRoom()
{
	if (not M_Controller.IsValid())
	{
		return;
	}
	for (UWidget* const Part : {M_PanelFrame.Get(), static_cast<UWidget*>(M_ColumnGrip.Get()), M_UnitWindow.Get(), M_ViewPanel.Get()})
	{
		if (IsValid(Part))
		{
			M_HiddenForFilm.Emplace(Part, Part->GetVisibility());
			Part->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	M_CuttingRoom = CreateWidget<UW_WorldBuilderCuttingRoom>(this, UW_WorldBuilderCuttingRoom::StaticClass());
	M_CuttingRoom->InitScreen(*this, *M_Controller, *M_Editor);
	UCanvasPanelSlot* const RoomSlot = M_Canvas->AddChildToCanvas(M_CuttingRoom);
	RoomSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	RoomSlot->SetOffsets(FMargin(0.f));
}

void UW_WorldBuilder::CloseCuttingRoom()
{
	// The light and the picture go back at once, also when the widget itself lives a little longer.
	M_CuttingRoom->Suspend();
	M_CuttingRoom->RemoveFromParent();
	M_CuttingRoom = nullptr;
	for (const TPair<TWeakObjectPtr<UWidget>, ESlateVisibility>& Hidden : M_HiddenForFilm)
	{
		if (Hidden.Key.IsValid())
		{
			Hidden.Key->SetVisibility(Hidden.Value);
		}
	}
	M_HiddenForFilm.Reset();
	M_Editor->GetMission().FinishEdit();
	if (M_Controller.IsValid())
	{
		M_Controller->FocusGame();
	}
}

bool UW_WorldBuilder::GetIsDialogOpen() const
{
	const UW_WorldBuilderCuttingRoom* const Room = GetCuttingRoom();
	return bM_IsDialogOpen || (IsValid(Room) && Room->GetSoundWindow());
}

void UW_WorldBuilder::AddSoundWindow(UWidget& Window)
{
	constexpr int32 SoundWindowZOrder = 10;
	UCanvasPanelSlot* const WindowSlot = M_Canvas->AddChildToCanvas(&Window);
	WindowSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	WindowSlot->SetOffsets(FMargin(0.f));
	WindowSlot->SetZOrder(SoundWindowZOrder);
}

void UW_WorldBuilder::ShowSoundImportMessage(const FText& Message)
{
	ShowMessage(Message, true);
	M_SoundImportMessage = Message;
	M_MessageUntil = 0.0;
}

void UW_WorldBuilder::ClearSoundImportMessage()
{
	if (M_SoundImportMessage.IsEmpty())
	{
		return;
	}
	M_SoundImportMessage = FText();
	if (M_MessageUntil <= 0.0)
	{
		M_Status.MessagePlate->SetVisibility(ESlateVisibility::Collapsed);
	}
}

bool UW_WorldBuilder::GetCanCopy() const
{
	return IsValid(M_CuttingRoom) ? M_CuttingRoom->GetHasSelection() : M_Editor->GetCanCopy();
}

void UW_WorldBuilder::DeleteSelected()
{
	if (IsValid(M_CuttingRoom))
	{
		M_CuttingRoom->DeleteSelected();
		return;
	}
	M_Editor->DeleteSelection();
}

void UW_WorldBuilder::DuplicateSelected()
{
	if (IsValid(M_CuttingRoom))
	{
		M_CuttingRoom->DuplicateSelected();
		return;
	}
	M_Editor->DuplicateSelection();
}
