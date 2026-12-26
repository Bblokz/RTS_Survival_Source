// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_WorldBuilder.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/PackageName.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMapLibrary.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderSession.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderController.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderPreview.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderCustomMaps.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "W_WorldBuilderCuttingRoom.h"
#include "W_WorldBuilderTriggers.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderNumberRow.h"
#include "WorldBuilderMapMarks.h"
#include "WorldBuilderMapNames.h"
#include "WorldBuilderMinimap.h"

#define LOCTEXT_NAMESPACE "WorldBuilderUI"

namespace WorldBuilderLayout
{
	constexpr double MessageSeconds = 5.0;
}

void UW_WorldBuilder::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	M_Skin.Load();
	BuildTree();
}

void UW_WorldBuilder::InitBuilder(AWorldBuilderController& Controller, UWorldBuilderEditor& Editor)
{
	M_Controller = &Controller;
	M_Editor = &Editor;
	M_Editor->OnChanged.AddUObject(this, &UW_WorldBuilder::HandleEditorChanged);
	M_Editor->OnMapFull.AddUObject(this, &UW_WorldBuilder::HandleMapFull);
	M_Overview.Minimap->InitMinimap(Editor);
	M_Editor->OnNotice.AddUObject(this, &UW_WorldBuilder::ShowMessage);
	AddMapNames();
	AddMapMarks();
	bM_NeedsRefresh = true;
	UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this);
	const bool bIsFirstMap = IsValid(Session) && Session->TakeIsFirstMap();
	if (IsValid(Session) && Session->TakeOffersRecovery())
	{
		RunNextTick([this, bIsFirstMap] { OfferRecovery(bIsFirstMap); });
	}
	else if (bIsFirstMap)
	{
		RunNextTick([this] { OpenNewMapDialog(); });
	}
	const FWorldBuilderDocument* const Document = M_Editor->GetDocument();
	if (Document && Document->UnknownObjects > 0)
	{
		ShowMessage(FText::Format(LOCTEXT("UnknownObjects", "{0} objects of this map are not in this version of the game and were left out"),
		                          Document->UnknownObjects), true);
	}
	else if (Document && Document->Terrain.GetHasPaintOutside(M_Editor->GetTerrain()->GetData().GetLayerNames()))
	{
		ShowMessage(LOCTEXT("UnknownGround", "A ground texture of this map is not in this version of the game and was left out"), true);
	}
}

void UW_WorldBuilder::AddMapNames()
{
	UWorldBuilderMapNames* const Names = WidgetTree->ConstructWidget<UWorldBuilderMapNames>(UWorldBuilderMapNames::StaticClass());
	Names->InitNames(M_Editor, [this](const int32 Key) { return GetPointName(Key); },
	                 [this](const int32 Key) { return GetGroupName(Key); });
	UCanvasPanelSlot* const NamesSlot = M_Canvas->AddChildToCanvas(Names);
	NamesSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	NamesSlot->SetOffsets(FMargin(0.f));
	constexpr int32 BehindPanels = -1;
	NamesSlot->SetZOrder(BehindPanels);
}

void UW_WorldBuilder::AddMapMarks()
{
	UWorldBuilderMapMarks* const Marks = WidgetTree->ConstructWidget<UWorldBuilderMapMarks>(UWorldBuilderMapMarks::StaticClass());
	Marks->InitMarks(M_Editor, LoadIcon(TEXT("Fill")));
	UCanvasPanelSlot* const MarksSlot = M_Canvas->AddChildToCanvas(Marks);
	MarksSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	MarksSlot->SetOffsets(FMargin(0.f));
	constexpr int32 BehindPanels = -1;
	MarksSlot->SetZOrder(BehindPanels);
}

FWorldBuilderParts UW_WorldBuilder::Parts() const
{
	return FWorldBuilderParts{*WidgetTree, M_Skin};
}

bool UW_WorldBuilder::GetIsValidEditor() const
{
	if (IsValid(M_Editor))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_Editor"), TEXT("GetIsValidEditor"), this);
	return false;
}

void UW_WorldBuilder::HandleEditorChanged()
{
	bM_NeedsRefresh = true;
}

void UW_WorldBuilder::RunNextTick(TFunction<void()> Action)
{
	M_NextTick.Add(MoveTemp(Action));
}

void UW_WorldBuilder::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	UpdateWidgets();
}

void UW_WorldBuilder::UpdateWidgets()
{
	// Clicks change widgets here, never inside the clicked button's own event.
	const TArray<TFunction<void()>> Actions = MoveTemp(M_NextTick);
	M_NextTick.Reset();
	for (const TFunction<void()>& Action : Actions)
	{
		Action();
	}
	if (M_MessageUntil > 0.0 && FPlatformTime::Seconds() > M_MessageUntil)
	{
		M_MessageUntil = 0.0;
		if (M_SoundImportMessage.IsEmpty())
		{
			M_Status.MessagePlate->SetVisibility(ESlateVisibility::Collapsed);
		}
		else
		{
			const FText Message = M_SoundImportMessage;
			ShowSoundImportMessage(Message);
		}
	}
	TickAutosave();
	TickCheck();
	RefreshPoint();
	RefreshTriggerScreen();
	RefreshCuttingRoom();
	TickColumnGrip();
	AddWaitingTiles();
	if (not bM_NeedsRefresh || not GetIsValidEditor() || not M_Editor->GetIsReady())
	{
		return;
	}
	// Clicking a button ends the typing in a field, and a new panel would take that button away before the click is done.
	// The same goes for the box of a number that the player types in: from the minutes to the seconds the panel must stay.
	bM_NeedsRefresh = GetIsPanelPressed() || (IsValid(M_PanelBody) && WorldBuilderNumberRow::GetIsTyping(*M_PanelBody));
	RefreshToolbar();
	RefreshOverview();
	if (not bM_NeedsRefresh && not IsValid(M_CuttingRoom))
	{
		RefreshPanel();
		RefreshUnitWindow();
		RefreshViewPanel();
		FitColumn();
	}
	RefreshStatusBar();
}

FReply UW_WorldBuilder::NativeOnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& KeyEvent)
{
	UW_WorldBuilderCuttingRoom* const Room = GetCuttingRoom();
	if (IsValid(Room) && Room->HandleSoundWindowKey(KeyEvent.GetKey(), KeyEvent.IsRepeat()))
	{
		return FReply::Handled();
	}
	if (bM_IsDialogOpen && KeyEvent.GetKey() == EKeys::Escape)
	{
		HandleEscape();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(MyGeometry, KeyEvent);
}

void UW_WorldBuilder::HandleMapFull()
{
	ShowMessage(FText::Format(LOCTEXT("MapFull", "The map cannot hold more than {0} objects and {1} doodads"),
	                          WorldBuilderLimits::MaxObjects, WorldBuilderLimits::MaxDoodads), true);
}

bool UW_WorldBuilder::GetIsMouseOverPanel() const
{
	if (IsValid(M_CuttingRoom))
	{
		return GetIsInputTaken() || not M_CuttingRoom->GetIsMouseOnPicture();
	}
	const FVector2D Mouse = FSlateApplication::Get().GetCursorPos();
	const auto IsOver = [&Mouse](const UWidget* Widget)
	{
		return IsValid(Widget) && Widget->IsVisible() && Widget->GetCachedGeometry().IsUnderLocation(Mouse);
	};
	return GetIsInputTaken() || bM_IsWidening || IsOver(M_ToolbarFrame) || IsOver(M_PanelFrame) || IsOver(M_ColumnGrip)
		|| IsOver(M_UnitWindow) || IsOver(M_ViewPanel.Get()) || IsOver(M_Status.Bar);
}

bool UW_WorldBuilder::GetIsPanelPressed() const
{
	const FSlateApplication& Slate = FSlateApplication::Get();
	const auto IsUnderMouse = [&Slate](const UWidget* Widget)
	{
		return IsValid(Widget) && Widget->GetCachedGeometry().IsUnderLocation(Slate.GetCursorPos());
	};
	return Slate.GetPressedMouseButtons().Contains(EKeys::LeftMouseButton)
		&& (IsUnderMouse(M_PanelFrame) || IsUnderMouse(M_UnitWindow) || IsUnderMouse(M_ViewPanel.Get()));
}

bool UW_WorldBuilder::GetIsInputTaken() const
{
	// A film that plays from the trigger screen hides that screen, and the keys stop the film.
	const bool bIsScreenOpen = IsValid(M_TriggerScreen) && not GetIsShowingShots();
	return bM_IsDialogOpen || bIsScreenOpen || GetIsLobbyOpen();
}

bool UW_WorldBuilder::GetIsTyping() const
{
	const TSharedPtr<SWidget> Focused = FSlateApplication::Get().GetUserFocusedWidget(0);
	return Focused.IsValid()
		&& (Focused->GetType() == TEXT("SEditableText") || Focused->GetType() == TEXT("SMultiLineEditableText"));
}

void UW_WorldBuilder::HandleEscape()
{
	UW_WorldBuilderCuttingRoom* const Room = GetCuttingRoom();
	if (IsValid(Room) && Room->HandleSoundWindowKey(EKeys::Escape))
	{
		return;
	}
	if (bM_IsDialogOpen)
	{
		// A click in the dialog that did not run yet belongs to the dialog that closes now.
		M_NextTick.Reset();
		const TFunction<void()> AfterEscape = MoveTemp(M_AfterEscape);
		CloseDialog();
		if (AfterEscape)
		{
			AfterEscape();
		}
		return;
	}
	if (GetIsValidEditor())
	{
		M_Editor->Cancel();
	}
}

void UW_WorldBuilder::ShowMessage(const FText& Text, const bool bIsProblem)
{
	M_Status.Message->SetText(Text);
	M_Status.Message->SetColorAndOpacity(bIsProblem ? M_Skin.Warning() : M_Skin.Accept());
	M_Status.MessagePlate->SetVisibility(ESlateVisibility::HitTestInvisible);
	M_MessageUntil = FPlatformTime::Seconds() + WorldBuilderLayout::MessageSeconds;
}

void UW_WorldBuilder::ToggleCategoryList()
{
	bM_IsCategoryListOpen = not bM_IsCategoryListOpen;
	bM_NeedsRefresh = true;
}

void UW_WorldBuilder::ToggleLeftColumn()
{
	const bool bIsShown = M_PanelFrame->GetVisibility() != ESlateVisibility::Collapsed;
	M_PanelFrame->SetVisibility(bIsShown ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	FitColumn();
}

void UW_WorldBuilder::SetIsShowingShots(const bool bIsShowing)
{
	for (const TPair<TWeakObjectPtr<UWidget>, ESlateVisibility>& Hidden : M_HiddenForShots)
	{
		if (Hidden.Key.IsValid())
		{
			Hidden.Key->SetVisibility(Hidden.Value);
		}
	}
	M_HiddenForShots.Reset();
	M_Status.MessagePlate->SetVisibility(ESlateVisibility::Collapsed);
	M_MessageUntil = 0.0;
	if (not bIsShowing)
	{
		return;
	}
	if (IsValid(M_CuttingRoom))
	{
		// Until now it kept the game in its small picture; hidden, it can no longer give the screen back.
		M_CuttingRoom->Suspend();
	}
	for (UWidget* const Part : M_Canvas->GetAllChildren())
	{
		if (Part == M_Status.MessagePlate)
		{
			continue;
		}
		M_HiddenForShots.Emplace(Part, Part->GetVisibility());
		Part->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UW_WorldBuilder::ShowShotCaption(const FWorldBuilderShot& Shot)
{
	const FString Caption = Shot.Caption.TrimStartAndEnd();
	if (Caption.IsEmpty())
	{
		M_Status.MessagePlate->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	ShowMessage(FText::FromString(Caption));
	M_MessageUntil = FPlatformTime::Seconds() + Shot.Seconds;
}

UTexture2D* UW_WorldBuilder::LoadPicture(const TSoftObjectPtr<UTexture2D>& Picture)
{
	if (Picture.IsNull())
	{
		return nullptr;
	}
	if (const TObjectPtr<UTexture2D>* Known = M_Pictures.Find(Picture.ToSoftObjectPath()))
	{
		return *Known;
	}
	return M_Pictures.Add(Picture.ToSoftObjectPath(), Picture.LoadSynchronous());
}

UTexture2D* UW_WorldBuilder::LoadIcon(const TCHAR* Name)
{
	const FString Package = FString::Printf(TEXT("/Game/RTS_Survival/WorldBuilder/EditorIcons/T_WB_%s"), Name);
	return LoadPicture(TSoftObjectPtr<UTexture2D>(FSoftObjectPath(
		FString::Printf(TEXT("%s.%s"), *Package, *FPackageName::GetShortName(Package)))));
}

UTexture2D* UW_WorldBuilder::LoadKindIcon(const EWorldBuilderMapType Type)
{
	switch (Type)
	{
	case EWorldBuilderMapType::Mission: return LoadIcon(TEXT("KindMission"));
	case EWorldBuilderMapType::Coop: return LoadIcon(TEXT("KindCoop"));
	default: return LoadIcon(TEXT("KindSkirmish"));
	}
}

FText UW_WorldBuilder::GetKindName(const EWorldBuilderMapType Type)
{
	switch (Type)
	{
	case EWorldBuilderMapType::Mission: return LOCTEXT("KindMission", "Mission");
	case EWorldBuilderMapType::Coop: return LOCTEXT("KindCoop", "Co-op");
	default: return LOCTEXT("KindSkirmish", "Skirmish");
	}
}

// ----------------------------------------------------------------------------------------------------------- File

bool UW_WorldBuilder::Save()
{
	if (not GetIsValidEditor() || not M_Editor->GetIsReady())
	{
		return false;
	}
	// What the mouse still holds is saved as it is now, and is a step of undo like the rest.
	M_Editor->StopStroke();
	if (IsValid(M_CuttingRoom))
	{
		// The picture of the map has its own light, not that of a film.
		M_CuttingRoom->Suspend();
	}
	FWorldBuilderDocument& Document = *M_Editor->GetMutableDocument();
	M_Editor->SyncDocument();
	// The picture shows the whole map, also what the player hides at the moment.
	M_Editor->SetShowsEverything(true);
	Document.Header.PreviewPng = WorldBuilderPreview::Capture(*GetWorld(), Document.Header.GetHalfExtentCm(),
	                                                              M_Editor->GetStage()->GetLines());
	M_Editor->SetShowsEverything(false);
	Document.Header.bIsPlayable = WorldBuilderValidation::GetCanPlay(FindIssues());
	Document.Header.bIsFitForLan = WorldBuilderValidation::GetIsFitForLan(Document);
	FText Error;
	if (not WorldBuilderMapLibrary::Save(Document, Error))
	{
		ShowMessage(Error, true);
		return false;
	}
	M_Editor->MarkSaved();
	SettleChanges();
	ShowMessage(Document.Header.bIsPlayable
		            ? LOCTEXT("Saved", "Map saved")
		            : LOCTEXT("SavedNotPlayable", "Map saved. It cannot be played yet: Check shows why"));
	return true;
}

TArray<FWorldBuilderIssue> UW_WorldBuilder::FindIssues() const
{
	return WorldBuilderValidation::Check(*M_Editor->GetDocument(), *M_Editor->GetTerrain(), *M_Editor->GetCatalog(),
	                                     [this](const FName Id) { return M_Editor->GetObjectFoot(Id); });
}

void UW_WorldBuilder::Leave()
{
	if (UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this))
	{
		// The player saved the map or chose to lose the changes.
		Session->SettleChanges();
		Session->DropDocument();
		Session->ReturnToMainMenu();
	}
}

void UW_WorldBuilder::TestPlay(const int32 FirstTrigger)
{
	if (not WorldBuilderValidation::GetCanPlay(FindIssues()))
	{
		OpenCheckDialog();
		return;
	}
	if (not Save())
	{
		return;
	}
	if (M_Editor->GetDocument()->Header.Type == EWorldBuilderMapType::Coop)
	{
		ShowMessage(LOCTEXT("PlayCoop", "Saved. Two players start this map from the co-op lobby in the main menu."));
		return;
	}
	UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this);
	if (IsValid(Session) && Session->GetDocument().IsValid())
	{
		Session->GetTestMatch().Plan(Session->GetDocument().ToSharedRef(), FirstTrigger);
	}
	M_Lobby = UWorldBuilderCustomMaps::OpenLobby(this, M_Editor->GetDocument()->Header.Id);
}

#undef LOCTEXT_NAMESPACE
