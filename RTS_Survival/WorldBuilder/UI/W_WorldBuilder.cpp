// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_WorldBuilder.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/PackageName.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMapLibrary.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderSession.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderController.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderPreview.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderCustomMaps.h"
#include "WorldBuilderControls.h"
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
	AddMapNames();
	bM_NeedsRefresh = true;
	UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this);
	if (IsValid(Session) && Session->TakeIsFirstMap())
	{
		RunNextTick([this] { OpenNewMapDialog(); });
	}
	const FWorldBuilderDocument* const Document = M_Editor->GetDocument();
	if (Document && Document->UnknownObjects > 0)
	{
		ShowMessage(FText::Format(LOCTEXT("UnknownObjects", "{0} objects of this map are not in this version of the game and were left out"),
		                          Document->UnknownObjects), true);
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
		M_Status.MessagePlate->SetVisibility(ESlateVisibility::Collapsed);
	}
	RefreshPoint();
	if (not bM_NeedsRefresh || not GetIsValidEditor() || not M_Editor->GetIsReady())
	{
		return;
	}
	// Clicking a button ends the typing in a field, and a new panel would take that button away before the click is done.
	bM_NeedsRefresh = GetIsPanelPressed();
	RefreshToolbar();
	RefreshOverview();
	if (not bM_NeedsRefresh)
	{
		RefreshPanel();
	}
	RefreshStatusBar();
}

FReply UW_WorldBuilder::NativeOnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& KeyEvent)
{
	if (bM_IsDialogOpen && KeyEvent.GetKey() == EKeys::Escape)
	{
		HandleEscape();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(MyGeometry, KeyEvent);
}

void UW_WorldBuilder::HandleMapFull()
{
	ShowMessage(FText::Format(LOCTEXT("MapFull", "The map cannot hold more than {0} objects"), WorldBuilderLimits::MaxObjects), true);
}

bool UW_WorldBuilder::GetIsMouseOverPanel() const
{
	const FVector2D Mouse = FSlateApplication::Get().GetCursorPos();
	const auto IsOver = [&Mouse](const UWidget* Widget)
	{
		return IsValid(Widget) && Widget->IsVisible() && Widget->GetCachedGeometry().IsUnderLocation(Mouse);
	};
	return GetIsInputTaken() || IsOver(M_ToolbarFrame) || IsOver(M_PanelFrame) || IsOver(M_Status.Bar);
}

bool UW_WorldBuilder::GetIsPanelPressed() const
{
	const FSlateApplication& Slate = FSlateApplication::Get();
	return Slate.GetPressedMouseButtons().Contains(EKeys::LeftMouseButton) && IsValid(M_PanelFrame)
		&& M_PanelFrame->GetCachedGeometry().IsUnderLocation(Slate.GetCursorPos());
}

bool UW_WorldBuilder::GetIsInputTaken() const
{
	return bM_IsDialogOpen || (M_Lobby.IsValid() && M_Lobby->IsInViewport());
}

bool UW_WorldBuilder::GetIsTyping() const
{
	const TSharedPtr<SWidget> Focused = FSlateApplication::Get().GetUserFocusedWidget(0);
	return Focused.IsValid()
		&& (Focused->GetType() == TEXT("SEditableText") || Focused->GetType() == TEXT("SMultiLineEditableText"));
}

void UW_WorldBuilder::HandleEscape()
{
	if (bM_IsDialogOpen)
	{
		// A click in the dialog that did not run yet belongs to the dialog that closes now.
		M_NextTick.Reset();
		CloseDialog();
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

void UW_WorldBuilder::ShowCategory(const EWorldBuilderCategory Category)
{
	M_Category = Category;
	M_Search.Reset();
	bM_IsCategoryListOpen = false;
	// The search is not part of the panel's key.
	M_PanelKey.Reset();
	bM_NeedsRefresh = true;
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
	FWorldBuilderDocument& Document = *M_Editor->GetMutableDocument();
	M_Editor->SyncDocument();
	Document.Header.PreviewPng = WorldBuilderPreview::Capture(*GetWorld(), Document.Header.GetHalfExtentCm(),
	                                                              M_Editor->GetStage()->GetLines());
	Document.Header.bIsPlayable = WorldBuilderValidation::GetCanPlay(FindIssues());
	Document.Header.bIsFitForLan = WorldBuilderValidation::GetIsFitForLan(Document);
	FText Error;
	if (not WorldBuilderMapLibrary::Save(Document, Error))
	{
		ShowMessage(Error, true);
		return false;
	}
	M_Editor->MarkSaved();
	ShowMessage(Document.Header.bIsPlayable
		            ? LOCTEXT("Saved", "Map saved")
		            : LOCTEXT("SavedNotPlayable", "Map saved. It cannot be played yet: Check shows why"));
	return true;
}

TArray<FWorldBuilderIssue> UW_WorldBuilder::FindIssues() const
{
	return WorldBuilderValidation::Check(*M_Editor->GetDocument(), *M_Editor->GetTerrain(), *M_Editor->GetCatalog(),
	                                     [this](const FName Id) { return M_Editor->GetObjectRadius(Id); });
}

void UW_WorldBuilder::Leave()
{
	if (UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this))
	{
		// The player saved the map or chose to lose the changes.
		Session->DropDocument();
		Session->ReturnToMainMenu();
	}
}

void UW_WorldBuilder::TestPlay()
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
	M_Lobby = UWorldBuilderCustomMaps::OpenLobby(this, M_Editor->GetDocument()->Header.Id);
}

#undef LOCTEXT_NAMESPACE
