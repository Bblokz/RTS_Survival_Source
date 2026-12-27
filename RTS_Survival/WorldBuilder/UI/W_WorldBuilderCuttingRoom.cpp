// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_WorldBuilderCuttingRoom.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanelSlot.h"
#include "Framework/Application/SlateApplication.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderSoundList.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderController.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderFilmPreview.h"
#include "RTS_Survival/WorldBuilder/Play/W_WorldBuilderFilmTitles.h"
#include "W_WorldBuilder.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderFilmMap.h"
#include "WorldBuilderPictureFrame.h"
#include "WorldBuilderShotPictures.h"
#include "WorldBuilderTimeline.h"

#define LOCTEXT_NAMESPACE "WorldBuilderCuttingRoom"

namespace WorldBuilderCuttingRoomPrivate
{
	constexpr float NoFade = 0.f;
	// Of the distance of the camera: how near to a place in the picture a click takes hold of it.
	constexpr double GrabShare = 0.035;
	constexpr double LeastMoveShare = 0.008;
}

void UW_WorldBuilderCuttingRoom::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	M_Skin.Load();
}

void UW_WorldBuilderCuttingRoom::InitScreen(UW_WorldBuilder& Builder, AWorldBuilderController& Controller, UWorldBuilderEditor& Editor)
{
	M_Builder = &Builder;
	M_Controller = &Controller;
	M_Editor = &Editor;
	BuildTree();
	M_Preview = NewObject<UWorldBuilderFilmPreview>(this);
	M_Preview->InitPreview(Editor, M_Widgets.Titles);
	M_ShotPictures = NewObject<UWorldBuilderShotPictures>(this);
	M_ShotPictures->InitPictures(Editor);
	MakeLibrary();
	// The camera stays where the player had it: that is where a new shot begins.
	Film().OpenFilm(Editor.GetMission().GetOpenFilm());
}

FWorldBuilderParts UW_WorldBuilderCuttingRoom::Parts() const
{
	return FWorldBuilderParts{*WidgetTree, M_Skin};
}

FWorldBuilderFilmEditor& UW_WorldBuilderCuttingRoom::Film() const
{
	return M_Editor->GetMission().GetFilms();
}

const FWorldBuilderMission& UW_WorldBuilderCuttingRoom::Mission() const
{
	return M_Editor->GetDocument()->Mission;
}

bool UW_WorldBuilderCuttingRoom::GetIsReady() const
{
	return IsValid(M_Editor) && M_Editor->GetIsReady() && M_Builder.IsValid() && M_Controller.IsValid() && IsValid(M_Preview);
}

UTexture2D* UW_WorldBuilderCuttingRoom::LoadIcon(const TCHAR* const Name) const
{
	return M_Builder->LoadIcon(Name);
}

double UW_WorldBuilderCuttingRoom::GetHalfExtentCm() const
{
	return M_Editor->GetDocument()->Header.GetHalfExtentCm();
}

void UW_WorldBuilderCuttingRoom::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	UpdateDrag();
	UpdateWidgets();
}

void UW_WorldBuilderCuttingRoom::NativeDestruct()
{
	StopListening();
	Suspend();
	if (IsValid(M_ShotPictures))
	{
		M_ShotPictures->Close();
	}
	Super::NativeDestruct();
}

FReply UW_WorldBuilderCuttingRoom::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		ClearOwnSoundSelection();
	}
	return Super::NativeOnMouseButtonDown(Geometry, Event);
}

void UW_WorldBuilderCuttingRoom::UpdateWidgets()
{
	if (not GetIsReady())
	{
		return;
	}
	const TArray<TFunction<void()>> Actions = MoveTemp(M_NextTick);
	M_NextTick.Reset();
	for (const TFunction<void()>& Action : Actions)
	{
		Action();
	}
	UpdateOwnSounds();
	UpdatePicture();
	UpdateListening();
	RefreshMine();
	if (bM_NeedsList || M_Rows.GetNeedsBuild(*M_Widgets.List))
	{
		RefillList();
	}
	RefreshSettings();
	RefreshDock();
}

void UW_WorldBuilderCuttingRoom::UpdatePicture()
{
	M_Widgets.Frame->UpdatePicture();
	M_Widgets.Frame->SetShowsFilm(bM_FollowsFilm);
	const FBox2D Picture = M_Widgets.Frame->GetPicture();
	if (UCanvasPanelSlot* const TitlesSlot = Cast<UCanvasPanelSlot>(M_Widgets.Titles->Slot))
	{
		TitlesSlot->SetPosition(Picture.Min);
		TitlesSlot->SetSize(Picture.GetSize());
	}
	// Titles would lie over a view that has nothing to do with them.
	M_Widgets.Titles->SetRenderOpacity(bM_FollowsFilm ? 1.f : 0.f);
	const bool bIsPressed = FSlateApplication::Get().GetPressedMouseButtons().Contains(EKeys::LeftMouseButton);
	if (bM_IsPlaying || bIsPressed)
	{
		return;
	}
	M_ShotPictures->Update(Film().GetFilm());
	const TArray<FWorldBuilderShot>& Shots = Mission().Shots;
	M_Widgets.Timeline->ForgetShotPictures();
	for (int32 Index = 0; Index < Shots.Num(); ++Index)
	{
		if (Shots[Index].Flight == Film().GetFilm())
		{
			M_Widgets.Timeline->SetShotPicture(Index, M_ShotPictures->Find(Shots[Index]));
		}
	}
}

// -------------------------------------------------------------------------------------------------------- Playing

void UW_WorldBuilderCuttingRoom::TickFilm(const float DeltaSeconds)
{
	if (not GetIsReady())
	{
		return;
	}
	FWorldBuilderFilmEditor& Open = Film();
	M_Preview->SetFilm(Open.GetFilm());
	if (not (M_Controller->GetCameraView() == M_ShownView))
	{
		// The player moved the camera away from the film.
		bM_FollowsFilm = bM_FollowsFilm && bM_IsPlaying;
	}
	const bool bWasPlaying = bM_IsPlaying;
	if (bM_IsPlaying)
	{
		const float Seconds = Open.GetPlayhead() + DeltaSeconds;
		Open.SetPlayhead(FMath::Min(Seconds, M_Preview->GetFilmSeconds()));
		Open.GetView().Reveal(Open.GetPlayhead());
		bM_IsPlaying = Seconds < M_Preview->GetFilmSeconds();
	}
	const float Playhead = Open.GetPlayhead();
	const TOptional<FWorldBuilderView> View = M_Preview->GetViewAt(Playhead);
	if (bM_FollowsFilm && View.IsSet())
	{
		const bool bIsJump = not bM_IsPlaying || M_Preview->GetIsCutBetween(M_ShownSeconds, Playhead);
		M_Controller->ShowFilmView(*View, bIsJump, bM_IsPlaying ? M_Preview->GetShake(Playhead) : FVector2D::ZeroVector, DeltaSeconds);
		M_ShownView = M_Controller->GetCameraView();
	}
	M_ShownSeconds = Playhead;
	// Also what begins in the last moment of the film is played.
	M_Preview->ShowAt(Playhead, bWasPlaying);
}

void UW_WorldBuilderCuttingRoom::TogglePlay()
{
	if (bM_IsPlaying)
	{
		StopPlaying();
		return;
	}
	const float FilmSeconds = Film().GetFilmSeconds();
	if (FilmSeconds <= 0.f)
	{
		return;
	}
	StopListening();
	M_Editor->GetMission().FinishEdit();
	if (Film().GetPlayhead() >= FilmSeconds - KINDA_SMALL_NUMBER)
	{
		Film().SetPlayhead(0.f);
	}
	M_Editor->HideGuides();
	FollowFilm();
	bM_IsPlaying = true;
}

void UW_WorldBuilderCuttingRoom::PressSpace()
{
	if (GetIsListening())
	{
		StopListening();
		return;
	}
	TogglePlay();
}

void UW_WorldBuilderCuttingRoom::StopPlaying()
{
	bM_IsPlaying = false;
}

void UW_WorldBuilderCuttingRoom::Pause()
{
	if (not bM_IsPlaying && not M_Held.IsSet())
	{
		return;
	}
	StopPlaying();
	ReleasePicture();
	constexpr float NoTime = 0.f;
	TickFilm(NoTime);
}

void UW_WorldBuilderCuttingRoom::FollowFilm()
{
	bM_FollowsFilm = true;
	// Only what the player does from here on counts as leaving the film.
	M_ShownView = M_Controller->GetCameraView();
}

void UW_WorldBuilderCuttingRoom::Suspend()
{
	CloseSoundWindow();
	LeaveFiles();
	StopListening();
	bM_IsPlaying = false;
	if (IsValid(M_Preview))
	{
		M_Preview->End(WorldBuilderCuttingRoomPrivate::NoFade);
	}
	if (IsValid(M_Widgets.Frame))
	{
		M_Widgets.Frame->Restore();
	}
}

void UW_WorldBuilderCuttingRoom::PlayFullScreen()
{
	StopPlaying();
	StopListening();
	M_Builder->PlayFilm(Film().GetFilm());
}

void UW_WorldBuilderCuttingRoom::JumpTo(const float Seconds)
{
	StopPlaying();
	Film().SetPlayhead(Seconds);
	Film().GetView().Reveal(Film().GetPlayhead());
	FollowFilm();
}

void UW_WorldBuilderCuttingRoom::JumpToEnd()
{
	JumpTo(Film().GetFilmSeconds());
}

void UW_WorldBuilderCuttingRoom::SetTool(const EWorldBuilderFilmTool Tool)
{
	Film().SetTool(Tool);
}

void UW_WorldBuilderCuttingRoom::ToggleMagnet()
{
	Film().SetHasMagnet(not Film().GetHasMagnet());
}

bool UW_WorldBuilderCuttingRoom::GetIsDragging() const
{
	return M_Drag.bHasBegun || Film().GetIsDragging() || M_Widgets.Map->GetIsDragging();
}

bool UW_WorldBuilderCuttingRoom::GetHasSelection() const
{
	return Film().GetSelected().GetIsSet() || GetSelectedOwnSound();
}

void UW_WorldBuilderCuttingRoom::JumpToEdge(const bool bForward)
{
	StopPlaying();
	Film().JumpToEdge(bForward);
	Film().GetView().Reveal(Film().GetPlayhead());
	FollowFilm();
}

// ------------------------------------------------------------------------------------------------------- Commands

void UW_WorldBuilderCuttingRoom::AddShotFromView()
{
	const FWorldBuilderView View = M_Controller->GetCameraView();
	StopPlaying();
	if (not Film().AddShot(View))
	{
		M_Builder->ShowMessage(FText::Format(LOCTEXT("NoRoomForShot", "A map has room for {0} shots"), WorldBuilderShotLimits::MaxShots), true);
		return;
	}
	bM_EditsEnd = false;
	ShowView(View);
}

void UW_WorldBuilderCuttingRoom::AddFlag()
{
	if (not Film().AddMarker(EWorldBuilderMarkerColor::Yellow))
	{
		M_Builder->ShowMessage(FText::Format(LOCTEXT("NoRoomForFlag", "A map has room for {0} flags"), WorldBuilderFilmLimits::MaxMarkers), true);
	}
}

void UW_WorldBuilderCuttingRoom::SplitAtPlayhead()
{
	StopPlaying();
	const FWorldBuilderFilmItem ChosenPiece;
	(void)Film().Split(ChosenPiece, Film().GetPlayhead());
}

void UW_WorldBuilderCuttingRoom::DeleteSelected()
{
	if (Film().GetSelected().GetIsSet())
	{
		Film().DeleteSelected();
		return;
	}
	RemoveOwnSound();
}

void UW_WorldBuilderCuttingRoom::DuplicateSelected()
{
	(void)Film().DuplicateSelected();
}

void UW_WorldBuilderCuttingRoom::HandleEscape()
{
	if (HandleSoundWindowKey(EKeys::Escape))
	{
		return;
	}
	if (GetIsPopupOpen())
	{
		ClosePopup();
		return;
	}
	if (M_Drag.bHasBegun)
	{
		StopDrag();
		return;
	}
	if (Film().GetIsDragging())
	{
		Film().CancelDrag();
		return;
	}
	if (M_Widgets.Map->GetIsDragging())
	{
		M_Widgets.Map->CancelDrag();
		return;
	}
	if (GetIsListening())
	{
		StopListening();
		return;
	}
	if (bM_IsPlaying)
	{
		StopPlaying();
		return;
	}
	if (Film().GetTool() == EWorldBuilderFilmTool::Blade)
	{
		Film().SetTool(EWorldBuilderFilmTool::Arrow);
		return;
	}
	ClearOwnSoundSelection();
	Film().ClearSelection();
}

// ----------------------------------------------------------------------------------------------------- The picture

bool UW_WorldBuilderCuttingRoom::GetIsMouseOnPicture() const
{
	return IsValid(M_Widgets.Frame) && not GetIsPopupOpen() && not GetSoundWindow() && not M_Drag.bHasBegun
		&& M_Widgets.Frame->GetIsOnPicture(FSlateApplication::Get().GetCursorPos());
}

void UW_WorldBuilderCuttingRoom::ShowView(const FWorldBuilderView& View)
{
	StopPlaying();
	bM_FollowsFilm = false;
	const FWorldBuilderView Shown = View.GetClamped();
	M_Controller->SetCameraView(Shown);
	if (not (Shown == View))
	{
		M_Builder->ShowMessage(LOCTEXT("ViewClamped", "A match cannot look that flat or from that far, so the shot shows this instead"));
	}
}

void UW_WorldBuilderCuttingRoom::ShowHandle(const FWorldBuilderFilmHandle& Handle)
{
	const TArray<FWorldBuilderShot>& Shots = Mission().Shots;
	if (Handle.Item.Kind == EWorldBuilderFilmItem::Shot && Shots.IsValidIndex(Handle.Item.Index))
	{
		bM_EditsEnd = Handle.Kind == EWorldBuilderFilmHandle::ShotEnd;
		const FWorldBuilderShot& Shot = Shots[Handle.Item.Index];
		ShowView(bM_EditsEnd ? WorldBuilderShots::GetEndView(Shot) : WorldBuilderShots::GetStartView(Shot));
	}
}

void UW_WorldBuilderCuttingRoom::PressPicture(const FVector2D& Ground, const bool bOnlyEnd)
{
	using namespace WorldBuilderCuttingRoomPrivate;
	if (bM_IsPlaying)
	{
		StopPlaying();
		return;
	}
	ClearOwnSoundSelection();
	const double Radius = M_Controller->GetCameraView().DistanceCm * GrabShare;
	const TOptional<FWorldBuilderFilmHandle> Found = WorldBuilderFilmHandles::FindNear(
		WorldBuilderFilmHandles::List(Mission(), Film().GetFilm(), Film().GetSelected()), Film().GetSelected(), Ground, Radius);
	if (not Found.IsSet())
	{
		return;
	}
	Film().Select(Found->Item);
	M_Held = WorldBuilderFilmHandles::Grab(*Found, bOnlyEnd);
	bM_EditsEnd = M_Held->Kind == EWorldBuilderFilmHandle::ShotEnd;
	M_HeldOffset = Found->Place - Ground;
	M_HeldFrom = Ground;
	bM_HasMovedHeld = false;
}

void UW_WorldBuilderCuttingRoom::HoldPicture(const FVector2D& Ground)
{
	using namespace WorldBuilderCuttingRoomPrivate;
	if (not M_Held.IsSet())
	{
		return;
	}
	// A click alone must not move anything.
	const double Least = M_Controller->GetCameraView().DistanceCm * LeastMoveShare;
	bM_HasMovedHeld = bM_HasMovedHeld || FVector2D::Distance(Ground, M_HeldFrom) > Least;
	if (bM_HasMovedHeld)
	{
		// The camera stays, or the ground would run away below the mouse.
		bM_FollowsFilm = false;
		constexpr bool bIsFinal = false;
		WorldBuilderFilmHandles::Move(Film(), *M_Held, Ground + M_HeldOffset, GetHalfExtentCm(), bIsFinal);
	}
}

void UW_WorldBuilderCuttingRoom::ReleasePicture()
{
	if (M_Held.IsSet() && bM_HasMovedHeld)
	{
		M_Editor->GetMission().FinishEdit();
	}
	M_Held.Reset();
}

#undef LOCTEXT_NAMESPACE
