// Copyright (C) Bas Blokzijl - All rights reserved.

// Films in the builder: the mouse and the keys while the cutting room is open, and a film on the whole screen.

#include "WorldBuilderController.h"

#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderShot.h"
#include "RTS_Survival/WorldBuilder/Play/W_WorldBuilderFilmTitles.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilderCuttingRoom.h"
#include "WorldBuilderCameraPawn.h"
#include "WorldBuilderFilmPreview.h"

namespace WorldBuilderControllerFilmPrivate
{
	// Long enough for the camera to be where it has to be at once.
	constexpr float AtOnceSeconds = 1000.f;
	constexpr double ClickPixels = 6.0;
	constexpr float FilmFadeSeconds = 0.2f;
	constexpr int32 TitlesZOrder = 1;
}

// ---------------------------------------------------------------------------------------------- On the whole screen

void AWorldBuilderController::ShowFilm(const int32 Number)
{
	StopShownShots();
	if (not GetIsValidEditor() || not M_Editor->GetIsReady())
	{
		return;
	}
	const TArray<FWorldBuilderShot> Shots = WorldBuilderShots::ListFlight(M_Editor->GetDocument()->Mission.Shots, Number);
	if (Shots.IsEmpty())
	{
		return;
	}
	M_FilmTitles = CreateWidget<UW_WorldBuilderFilmTitles>(this, UW_WorldBuilderFilmTitles::StaticClass());
	if (IsValid(M_FilmTitles))
	{
		M_FilmTitles->AddToViewport(WorldBuilderControllerFilmPrivate::TitlesZOrder);
	}
	M_FilmPreview = NewObject<UWorldBuilderFilmPreview>(this);
	M_FilmPreview->InitPreview(*M_Editor, M_FilmTitles);
	M_FilmPreview->SetFilm(Number);
	ShowShots(Shots);
}

void AWorldBuilderController::EndShownFilm()
{
	if (IsValid(M_FilmPreview))
	{
		M_FilmPreview->End(WorldBuilderControllerFilmPrivate::FilmFadeSeconds);
	}
	if (IsValid(M_FilmTitles))
	{
		M_FilmTitles->RemoveFromParent();
	}
	M_FilmPreview = nullptr;
	M_FilmTitles = nullptr;
}

void AWorldBuilderController::TickShownFilm(const float DeltaTime)
{
	const TOptional<FWorldBuilderView> View = M_FilmPreview->GetViewAt(M_ShownSeconds);
	if (View.IsSet())
	{
		const bool bIsCut = M_FilmPreview->GetIsCutBetween(M_ShownSeconds - DeltaTime, M_ShownSeconds);
		ShowFilmView(View.GetValue(), bIsCut, M_FilmPreview->GetShake(M_ShownSeconds), DeltaTime);
	}
	constexpr bool bIsPlaying = true;
	M_FilmPreview->ShowAt(M_ShownSeconds, bIsPlaying);
}

void AWorldBuilderController::ShowFilmView(const FWorldBuilderView& View, const bool bIsAtOnce, const FVector2D& Shake, const float DeltaTime)
{
	AWorldBuilderCameraPawn* const Camera = Cast<AWorldBuilderCameraPawn>(GetPawn());
	if (not IsValid(Camera) || not GetIsValidEditor())
	{
		return;
	}
	Camera->SetView(View);
	Camera->UpdateView([this](const FVector& Location) { return M_Editor->GetTerrain()->GetGroundZ(Location); },
	                   bIsAtOnce ? WorldBuilderControllerFilmPrivate::AtOnceSeconds : DeltaTime);
	// The next view puts the camera at its own place again, so a push never adds up.
	const FVector Push = Camera->GetActorRightVector() * Shake.X + Camera->GetActorUpVector() * Shake.Y;
	Camera->AddActorWorldOffset(Push * View.DistanceCm);
}

bool AWorldBuilderController::FindGroundAtMouse(FVector& OutGround) const
{
	const UWorldBuilderTerrain* const Terrain = IsValid(M_Editor) ? M_Editor->GetTerrain() : nullptr;
	FVector Start;
	FVector Direction;
	return IsValid(Terrain) && DeprojectMousePositionToWorld(Start, Direction) && Terrain->Raycast(Start, Direction, OutGround);
}

// ------------------------------------------------------------------------------------------------- The cutting room

void AWorldBuilderController::TickCuttingRoom(UW_WorldBuilderCuttingRoom& Room, const float DeltaTime)
{
	if (M_HeldKey.IsSet() || bM_IsPrimaryDown)
	{
		// From the tool before this one.
		DropMouse();
	}
	if (Room.GetSoundWindow())
	{
		bM_IsHoldingPicture = false;
		bM_IsRightOnMap = false;
		GetMousePosition(M_LastMouse.X, M_LastMouse.Y);
		if (WasInputKeyJustPressed(EKeys::Escape))
		{
			Room.HandleSoundWindowKey(EKeys::Escape);
		}
		else if (WasInputKeyJustPressed(EKeys::SpaceBar))
		{
			Room.HandleSoundWindowKey(EKeys::SpaceBar);
		}
		return;
	}
	const FWorldBuilderPointer Pointer = ReadPointer();
	M_LastPointer = Pointer;
	const bool bIsTyping = M_Widget->GetIsTyping();
	if (Room.GetIsPlaying())
	{
		GetMousePosition(M_LastMouse.X, M_LastMouse.Y);
	}
	else
	{
		TickCamera(Pointer, bIsTyping, DeltaTime);
	}
	Room.TickFilm(DeltaTime);
	TickPictureMouse(Room, Pointer);
	if (not bIsTyping)
	{
		TickFilmKeys(Room);
	}
	if (not Room.GetIsPlaying())
	{
		M_Editor->DrawGuides(Pointer);
	}
}

void AWorldBuilderController::TickPictureMouse(UW_WorldBuilderCuttingRoom& Room, const FWorldBuilderPointer& Pointer)
{
	const bool bIsOnPicture = Room.GetIsMouseOnPicture();
	if (WasInputKeyJustPressed(EKeys::LeftMouseButton) && bIsOnPicture && (Pointer.bIsOnGround || Room.GetIsPlaying()))
	{
		bM_IsHoldingPicture = true;
		Room.PressPicture(FVector2D(Pointer.Ground), Pointer.bShift);
	}
	if (bM_IsHoldingPicture && Pointer.bIsOnGround)
	{
		Room.HoldPicture(FVector2D(Pointer.Ground));
	}
	if (bM_IsHoldingPicture && not IsInputKeyDown(EKeys::LeftMouseButton))
	{
		bM_IsHoldingPicture = false;
		Room.ReleasePicture();
	}
	const bool bIsClick = M_RightDragPixels <= WorldBuilderControllerFilmPrivate::ClickPixels;
	if (bM_IsRightOnMap && WasInputKeyJustReleased(EKeys::RightMouseButton) && bIsClick)
	{
		bM_IsRightOnMap = false;
		Room.HandleEscape();
	}
	const float Wheel = (WasInputKeyJustPressed(EKeys::MouseScrollUp) ? 1.f : 0.f)
		- (WasInputKeyJustPressed(EKeys::MouseScrollDown) ? 1.f : 0.f);
	AWorldBuilderCameraPawn* const Camera = Cast<AWorldBuilderCameraPawn>(GetPawn());
	if (Wheel != 0.f && bIsOnPicture && not Room.GetIsPlaying() && IsValid(Camera))
	{
		Camera->Zoom(Wheel);
	}
}

void AWorldBuilderController::TickFilmKeys(UW_WorldBuilderCuttingRoom& Room)
{
	if (WasInputKeyJustPressed(EKeys::Escape))
	{
		Room.HandleEscape();
		return;
	}
	const bool bIsBusy = Room.GetIsDragging() || Room.GetIsPopupOpen() || bM_IsHoldingPicture;
	if (bIsBusy)
	{
		return;
	}
	if (GetIsControlDown())
	{
		TickFilmControlKeys(Room);
		return;
	}
	const TPair<FKey, TFunction<void()>> Actions[] = {
		{EKeys::V, [&Room] { Room.SetTool(EWorldBuilderFilmTool::Arrow); }},
		{EKeys::B, [&Room] { Room.SetTool(EWorldBuilderFilmTool::Blade); }},
		{EKeys::N, [&Room] { Room.ToggleMagnet(); }},
		{EKeys::F, [&Room] { Room.AddFlag(); }},
		{EKeys::C, [&Room] { Room.AddShotFromView(); }},
		{EKeys::K, [&Room] { Room.SplitAtPlayhead(); }},
		{EKeys::LeftBracket, [&Room] { Room.TakeView(false); }},
		{EKeys::RightBracket, [&Room] { Room.TakeView(true); }},
		{EKeys::Delete, [&Room] { Room.DeleteSelected(); }},
		{EKeys::Home, [&Room] { Room.JumpToStart(); }},
		{EKeys::End, [&Room] { Room.JumpToEnd(); }},
		{EKeys::PageUp, [&Room] { Room.JumpToEdge(false); }},
		{EKeys::PageDown, [&Room] { Room.JumpToEdge(true); }}
	};
	for (const TPair<FKey, TFunction<void()>>& Action : Actions)
	{
		if (WasInputKeyJustPressed(Action.Key))
		{
			Action.Value();
		}
	}
	if (WasInputKeyJustPressed(EKeys::SpaceBar) && GetIsShiftDown())
	{
		Room.PlayFullScreen();
		return;
	}
	if (WasInputKeyJustPressed(EKeys::SpaceBar))
	{
		Room.TogglePlay();
	}
	TickToolKeys();
	if (not Room.GetIsPlaying())
	{
		TickCameraKeys();
	}
}

void AWorldBuilderController::TickFilmControlKeys(UW_WorldBuilderCuttingRoom& Room)
{
	if (TickFileKeys())
	{
		return;
	}
	const bool bIsRedo = WasInputKeyJustPressed(EKeys::Y) || (WasInputKeyJustPressed(EKeys::Z) && GetIsShiftDown());
	if (bIsRedo)
	{
		M_Editor->Redo();
		return;
	}
	if (WasInputKeyJustPressed(EKeys::Z))
	{
		M_Editor->Undo();
	}
	if (WasInputKeyJustPressed(EKeys::D))
	{
		Room.DuplicateSelected();
	}
	if (not Room.GetIsPlaying())
	{
		TickCameraKeys();
	}
}
