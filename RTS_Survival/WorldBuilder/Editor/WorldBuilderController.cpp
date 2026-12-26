// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderController.h"

#include "Blueprint/UserWidget.h"
#include "Framework/Application/SlateApplication.h"
#include "TimerManager.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderSession.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilderCuttingRoom.h"
#include "WorldBuilderCameraPawn.h"
#include "WorldBuilderFilmPreview.h"

DEFINE_LOG_CATEGORY_STATIC(LogWorldBuilderController, Log, All);

namespace WorldBuilderControllerConstants
{
	constexpr float KeyTurnSpeed = 90.f;
	constexpr float MouseTurnSpeed = 0.25f;
	constexpr double ClickPixels = 6.0;
	constexpr float RotateStep = 15.f;
	constexpr float FineRotateStep = 1.f;
	constexpr float ScaleStep = 1.1f;
	constexpr float LiftStepCm = 10.f;
	constexpr float BrushStep = 1.15f;
	constexpr float MinRadiusM = 1.f;
	constexpr float MaxRadiusM = 100.f;
}

AWorldBuilderController::AWorldBuilderController()
{
	bShowMouseCursor = true;
	bEnableClickEvents = false;
	bAutoManageActiveCameraTarget = true;
}

void AWorldBuilderController::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_FreeViewKeys();
	// Not now: while the level begins play, the engine also begins play for actors in the hidden world of the object models.
	// A tank crashes there, because that world has no physics.
	GetWorldTimerManager().SetTimerForNextTick(this, &AWorldBuilderController::OpenMap);
}

void AWorldBuilderController::OpenMap()
{
	OpenMap_InitEditor();
	OpenMap_InitWidget();
	FocusGame();
}

void AWorldBuilderController::OpenMap_InitEditor()
{
	UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this);
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	if (not IsValid(Session) || not IsValid(Catalog))
	{
		return;
	}
	M_Editor = NewObject<UWorldBuilderEditor>(this);
	const TSharedRef<FWorldBuilderDocument> Document = Session->GetOrMakeDocument(*GetWorld(), *Catalog);
	FString Error;
	if (not M_Editor->Begin(*GetWorld(), Document, Error))
	{
		RTSFunctionLibrary::ReportError(TEXT("World builder: this level cannot be edited: ") + Error);
		// Without a map there is nothing to show, not even a way out.
		M_Editor = nullptr;
		Session->DropDocument();
		Session->ReturnToMainMenu();
		return;
	}
	M_Editor->GetMission().GetTriggers().UseClipboard(Session->GetTriggerClipboard(), Document);
	M_Editor->GetMission().GetTriggers().WatchLog(Session->GetTestMatch().GetNewest());
	if (Session->GetHasUnsavedChanges())
	{
		M_Editor->MarkChanged();
	}
	const FWorldBuilderViewOptions Kept = Session->GetKeptView().GetFor(Document->Header.Id);
	M_Editor->ChangeView([&Kept](FWorldBuilderViewOptions& View) { View = Kept; });
	if (AWorldBuilderCameraPawn* Camera = Cast<AWorldBuilderCameraPawn>(GetPawn()))
	{
		Camera->SetLimits(Document->Header.GetHalfExtentCm());
	}
	UE_LOG(LogWorldBuilderController, Display, TEXT("RTS_WORLDBUILDER ready map=%s objects=%d starts=%d"),
	       *Document->Header.Name, Document->Objects.Num(), Document->Header.Starts.Num());
}

void AWorldBuilderController::OpenMap_InitWidget()
{
	if (not IsValid(M_Editor) || not IsLocalController())
	{
		return;
	}
	M_Widget = CreateWidget<UW_WorldBuilder>(this, UW_WorldBuilder::StaticClass());
	if (not IsValid(M_Widget))
	{
		RTSFunctionLibrary::ReportError(TEXT("World builder: could not create its widget."));
		return;
	}
	M_Widget->InitBuilder(*this, *M_Editor);
	M_Widget->AddToViewport();
}

bool AWorldBuilderController::GetIsValidEditor() const
{
	if (IsValid(M_Editor))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, TEXT("M_Editor"), TEXT("GetIsValidEditor"), this);
	return false;
}

void AWorldBuilderController::FocusGame()
{
	FInputModeGameAndUI InputMode;
	InputMode.SetHideCursorDuringCapture(false);
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);
	FSlateApplication::Get().SetAllUserFocusToGameViewport();
}

bool AWorldBuilderController::GetIsControlDown() const
{
	return IsInputKeyDown(EKeys::LeftControl) || IsInputKeyDown(EKeys::RightControl);
}

bool AWorldBuilderController::GetIsShiftDown() const
{
	return IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);
}

FWorldBuilderPointer AWorldBuilderController::ReadPointer() const
{
	FWorldBuilderPointer Pointer;
	Pointer.bCtrl = GetIsControlDown();
	Pointer.bShift = GetIsShiftDown();
	Pointer.bAlt = IsInputKeyDown(EKeys::LeftAlt) || IsInputKeyDown(EKeys::RightAlt);
	const bool bHasRay = M_TestMouse.IsSet()
		                     ? DeprojectScreenPositionToWorld(M_TestMouse->X, M_TestMouse->Y, Pointer.RayStart, Pointer.RayDirection)
		                     : DeprojectMousePositionToWorld(Pointer.RayStart, Pointer.RayDirection);
	if (M_TestMouse.IsSet())
	{
		Pointer.Screen = M_TestMouse.GetValue();
	}
	else if (bHasRay)
	{
		GetMousePosition(Pointer.Screen.X, Pointer.Screen.Y);
	}
	else if (IsValid(PlayerCameraManager))
	{
		// The arrows on a selection stay while the mouse is outside the window.
		Pointer.RayStart = PlayerCameraManager->GetCameraLocation();
	}
	Pointer.bHasRay = bHasRay;
	Pointer.Project = [this](const FVector& World, FVector2D& OutScreen)
	{
		return ProjectWorldLocationToScreen(World, OutScreen);
	};
	int32 Width = 0;
	int32 Height = 0;
	GetViewportSize(Width, Height);
	Pointer.ScreenSize = FVector2D(Width, Height);
	const UWorldBuilderTerrain* const Terrain = M_Editor->GetTerrain();
	const bool bIsOverWidget = not M_TestMouse.IsSet() && IsValid(M_Widget) && M_Widget->GetIsMouseOverPanel();
	if (bHasRay && Terrain && not bIsOverWidget)
	{
		Pointer.bIsOnGround = Terrain->Raycast(Pointer.RayStart, Pointer.RayDirection, Pointer.Ground);
	}
	return Pointer;
}

bool AWorldBuilderController::GetGroundUnderMouse(FVector& OutGround) const
{
	OutGround = M_LastPointer.Ground;
	return M_LastPointer.bIsOnGround;
}

void AWorldBuilderController::PlayerTick(const float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (not IsValid(M_Editor) || not M_Editor->GetIsReady())
	{
		return;
	}
	if (IsValid(M_Widget) && M_Widget->GetIsInputTaken())
	{
		TickDialog();
		return;
	}
	if (GetIsShowingShots())
	{
		TickShownShots(DeltaTime);
		return;
	}
	if (UW_WorldBuilderCuttingRoom* const Room = IsValid(M_Widget) ? M_Widget->GetCuttingRoom() : nullptr)
	{
		TickCuttingRoom(*Room, DeltaTime);
		return;
	}
	bM_IsHoldingPicture = false;
	const FWorldBuilderPointer Pointer = ReadPointer();
	M_LastPointer = Pointer;
	const bool bIsTyping = IsValid(M_Widget) && M_Widget->GetIsTyping();
	TickHeldKey(Pointer, bIsTyping);
	TickCamera(Pointer, bIsTyping, DeltaTime);
	TickMouseTools(Pointer, DeltaTime);
	if (not bIsTyping)
	{
		TickKeys();
	}
	M_Editor->DrawGuides(Pointer);
}

void AWorldBuilderController::DropMouse()
{
	if (M_HeldKey.IsSet())
	{
		M_HeldKey.Reset();
		M_Editor->ReleaseKey();
	}
	if (bM_IsPrimaryDown)
	{
		bM_IsPrimaryDown = false;
		M_Editor->StopStroke();
	}
	M_LastPointer = FWorldBuilderPointer();
	GetMousePosition(M_LastMouse.X, M_LastMouse.Y);
}

void AWorldBuilderController::TickDialog()
{
	// The shots would go on behind the dialog.
	StopShownShots();
	DropMouse();
	bM_IsHoldingPicture = false;
	if (UW_WorldBuilderCuttingRoom* const Room = M_Widget->GetCuttingRoom())
	{
		Room->Pause();
	}
	if (M_Widget->GetIsDialogOpen() && WasInputKeyJustPressed(EKeys::Escape))
	{
		M_Widget->HandleEscape();
	}
}

FWorldBuilderView AWorldBuilderController::GetCameraView() const
{
	const AWorldBuilderCameraPawn* const Camera = Cast<AWorldBuilderCameraPawn>(GetPawn());
	return IsValid(Camera) ? Camera->GetView() : FWorldBuilderView();
}

void AWorldBuilderController::SetCameraView(const FWorldBuilderView& View)
{
	if (AWorldBuilderCameraPawn* const Camera = Cast<AWorldBuilderCameraPawn>(GetPawn()))
	{
		Camera->SetView(View);
	}
}

void AWorldBuilderController::ShowShots(const TArray<FWorldBuilderShot>& Shots)
{
	StopShownShots();
	if (Shots.IsEmpty() || not GetIsValidEditor())
	{
		return;
	}
	M_ShownShots = Shots;
	M_ShownShot = INDEX_NONE;
	M_ShownSeconds = 0.f;
	M_ViewBeforeShots = GetCameraView();
	M_Editor->HideGuides();
	// Space and Escape must reach this controller, not the button that was clicked.
	FocusGame();
	if (IsValid(M_Widget))
	{
		M_Widget->SetIsShowingShots(true);
	}
}

void AWorldBuilderController::StopShownShots()
{
	if (not GetIsShowingShots())
	{
		return;
	}
	M_ShownShots.Reset();
	EndShownFilm();
	SetCameraView(M_ViewBeforeShots);
	if (IsValid(M_Widget))
	{
		M_Widget->SetIsShowingShots(false);
	}
}

void AWorldBuilderController::TickShownShots(const float DeltaTime)
{
	DropMouse();
	AWorldBuilderCameraPawn* const Camera = Cast<AWorldBuilderCameraPawn>(GetPawn());
	const bool bIsStopped = WasInputKeyJustPressed(EKeys::Escape) || WasInputKeyJustPressed(EKeys::SpaceBar)
		|| WasInputKeyJustPressed(EKeys::LeftMouseButton) || WasInputKeyJustPressed(EKeys::RightMouseButton);
	M_ShownSeconds += DeltaTime;
	const int32 Shot = WorldBuilderShots::FindShotAt(M_ShownShots, M_ShownSeconds);
	if (bIsStopped || Shot == INDEX_NONE || not IsValid(Camera))
	{
		StopShownShots();
		return;
	}
	if (IsValid(M_FilmPreview))
	{
		TickShownFilm(DeltaTime);
		return;
	}
	if (Shot != M_ShownShot && IsValid(M_Widget))
	{
		M_ShownShot = Shot;
		M_Widget->ShowShotCaption(M_ShownShots[Shot]);
	}
	Camera->SetView(WorldBuilderShots::GetViewAt(M_ShownShots, M_ViewBeforeShots, M_ShownSeconds));
	Camera->UpdateView([this](const FVector& Location) { return M_Editor->GetTerrain()->GetGroundZ(Location); }, DeltaTime);
}

void AWorldBuilderController::TickCamera(const FWorldBuilderPointer& Pointer, const bool bIsTyping, const float DeltaTime)
{
	AWorldBuilderCameraPawn* const Camera = Cast<AWorldBuilderCameraPawn>(GetPawn());
	if (not IsValid(Camera))
	{
		return;
	}
	FVector2D Direction = FVector2D::ZeroVector;
	if (not GetIsControlDown() && not bIsTyping)
	{
		const auto GetAxis = [this](const FKey& Plus, const FKey& PlusArrow, const FKey& Minus, const FKey& MinusArrow)
		{
			const bool bPlus = IsInputKeyDown(Plus) || IsInputKeyDown(PlusArrow);
			const bool bMinus = IsInputKeyDown(Minus) || IsInputKeyDown(MinusArrow);
			return (bPlus ? 1.0 : 0.0) - (bMinus ? 1.0 : 0.0);
		};
		Direction.X = GetAxis(EKeys::W, EKeys::Up, EKeys::S, EKeys::Down);
		if (M_HeldKey == EKeys::S)
		{
			Direction.X = IsInputKeyDown(EKeys::W) || IsInputKeyDown(EKeys::Up) ? 1.0 : 0.0;
		}
		Direction.Y = GetAxis(EKeys::D, EKeys::Right, EKeys::A, EKeys::Left);
		const float Turn = (IsInputKeyDown(EKeys::E) ? 1.f : 0.f) - (IsInputKeyDown(EKeys::Q) ? 1.f : 0.f);
		Camera->Turn(Turn * WorldBuilderControllerConstants::KeyTurnSpeed * DeltaTime, 0.f);
		if (Turn != 0.f || not Direction.IsZero())
		{
			M_Flight.Stop();
		}
	}
	if (M_Flight.GetIsFlying())
	{
		Camera->SetView(M_Flight.Advance(DeltaTime));
	}
	Camera->Move(Direction, DeltaTime);
	TickCameraMouse(Pointer);
	Camera->UpdateView([this](const FVector& Location) { return M_Editor->GetTerrain()->GetGroundZ(Location); }, DeltaTime);
}

void AWorldBuilderController::TickCameraMouse(const FWorldBuilderPointer& Pointer)
{
	using namespace WorldBuilderControllerConstants;
	AWorldBuilderCameraPawn* const Camera = Cast<AWorldBuilderCameraPawn>(GetPawn());
	FVector2D Mouse = M_LastMouse;
	GetMousePosition(Mouse.X, Mouse.Y);
	const FVector2D Moved = Mouse - M_LastMouse;
	const bool bIsOverWidget = IsValid(M_Widget) && M_Widget->GetIsMouseOverPanel();
	if (WasInputKeyJustPressed(EKeys::MiddleMouseButton))
	{
		bM_IsMiddleOnMap = not bIsOverWidget;
	}
	if (bM_IsMiddleOnMap && IsInputKeyDown(EKeys::MiddleMouseButton))
	{
		Camera->Turn(static_cast<float>(Moved.X) * MouseTurnSpeed, static_cast<float>(-Moved.Y) * MouseTurnSpeed);
	}
	if (WasInputKeyJustPressed(EKeys::RightMouseButton))
	{
		M_RightDragPixels = 0.0;
		bM_IsRightOnMap = not bIsOverWidget;
	}
	if (bM_IsRightOnMap && IsInputKeyDown(EKeys::RightMouseButton) && not Moved.IsNearlyZero())
	{
		M_RightDragPixels += Moved.Size();
		FVector OldStart;
		FVector OldDirection;
		FVector OldGround;
		const bool bHasOld = DeprojectScreenPositionToWorld(M_LastMouse.X, M_LastMouse.Y, OldStart, OldDirection)
			&& M_Editor->GetTerrain()->Raycast(OldStart, OldDirection, OldGround);
		if (bHasOld && Pointer.bIsOnGround && M_RightDragPixels > ClickPixels)
		{
			Camera->Drag(FVector2D(Pointer.Ground - OldGround));
		}
	}
	M_LastMouse = Mouse;
}

bool AWorldBuilderController::TakeDoubleClick(const FVector2D& Screen)
{
	constexpr double DoubleClickSeconds = 0.35;
	const double Now = FPlatformTime::Seconds();
	const bool bIsDouble = Now - M_LastPressSeconds < DoubleClickSeconds
		&& FVector2D::Distance(Screen, M_LastPressScreen) <= WorldBuilderControllerConstants::ClickPixels;
	// A third click begins anew.
	M_LastPressSeconds = bIsDouble ? 0.0 : Now;
	M_LastPressScreen = Screen;
	return bIsDouble;
}

void AWorldBuilderController::TickMouseTools(const FWorldBuilderPointer& Pointer, const float DeltaTime)
{
	using namespace WorldBuilderControllerConstants;
	const bool bIsOverWidget = IsValid(M_Widget) && M_Widget->GetIsMouseOverPanel();
	if (WasInputKeyJustPressed(EKeys::LeftMouseButton) && not bIsOverWidget && not M_HeldKey.IsSet())
	{
		bM_IsPrimaryDown = true;
		FWorldBuilderPointer Press = Pointer;
		Press.bIsDoubleClick = TakeDoubleClick(Pointer.Screen);
		M_Editor->PressPrimary(Press);
	}
	if (bM_IsPrimaryDown)
	{
		M_Editor->HoldPrimary(Pointer, DeltaTime);
	}
	if (bM_IsPrimaryDown && not IsInputKeyDown(EKeys::LeftMouseButton))
	{
		bM_IsPrimaryDown = false;
		M_Editor->ReleasePrimary(Pointer);
	}
	if (bM_IsRightOnMap && WasInputKeyJustReleased(EKeys::RightMouseButton) && M_RightDragPixels <= ClickPixels)
	{
		bM_IsRightOnMap = false;
		M_Editor->Cancel();
	}
	const float Wheel = (WasInputKeyJustPressed(EKeys::MouseScrollUp) ? 1.f : 0.f)
		- (WasInputKeyJustPressed(EKeys::MouseScrollDown) ? 1.f : 0.f);
	if (Wheel == 0.f || bIsOverWidget)
	{
		return;
	}
	if (Pointer.bCtrl)
	{
		float& RadiusM = M_Editor->GetSettings().RadiusM;
		RadiusM = FMath::Clamp(RadiusM * FMath::Pow(BrushStep, Wheel), MinRadiusM, MaxRadiusM);
		M_Editor->ApplySettings();
		return;
	}
	if (AWorldBuilderCameraPawn* Camera = Cast<AWorldBuilderCameraPawn>(GetPawn()))
	{
		Camera->Zoom(Wheel);
	}
}

void AWorldBuilderController::TickKeys()
{
	using namespace WorldBuilderControllerConstants;
	if (GetIsControlDown())
	{
		TickControlKeys();
		return;
	}
	const float TurnStep = GetIsShiftDown() ? FineRotateStep : RotateStep;
	// A selection turns to the mouse with R; what has no arcs, such as a force, still turns in steps.
	const bool bHasSteps = not M_HeldKey.IsSet();
	const TPair<FKey, TFunction<void()>> Actions[] = {
		{EKeys::Delete, [this] { M_Editor->DeleteSelection(); }},
		{EKeys::R, [this, TurnStep, bHasSteps] { M_Editor->RotateSelection(bHasSteps ? TurnStep : 0.f); }},
		{EKeys::F, [this, TurnStep] { M_Editor->RotateSelection(-TurnStep); }},
		{EKeys::Period, [this, TurnStep] { M_Editor->RotateSelection(TurnStep); }},
		{EKeys::Comma, [this, TurnStep] { M_Editor->RotateSelection(-TurnStep); }},
		{EKeys::K, [this] { M_Editor->ToggleBucket(); }},
		{EKeys::RightBracket, [this] { M_Editor->ScaleSelection(ScaleStep); }},
		{EKeys::LeftBracket, [this] { M_Editor->ScaleSelection(1.f / ScaleStep); }},
		{EKeys::PageUp, [this] { M_Editor->LiftSelection(LiftStepCm); }},
		{EKeys::PageDown, [this] { M_Editor->LiftSelection(-LiftStepCm); }}
	};
	for (const TPair<FKey, TFunction<void()>>& Action : Actions)
	{
		if (WasInputKeyJustPressed(Action.Key))
		{
			Action.Value();
		}
	}
	TickToolKeys();
	TickCameraKeys();
	if (not IsValid(M_Widget))
	{
		return;
	}
	if (WasInputKeyJustPressed(EKeys::Escape))
	{
		M_Widget->HandleEscape();
	}
	if (WasInputKeyJustPressed(EKeys::Tab))
	{
		M_Widget->ToggleLeftColumn();
	}
	TickViewKeys();
	if (WasInputKeyJustPressed(EKeys::M) && not M_Editor->GetIsInStroke())
	{
		M_Widget->ToggleMirror();
	}
}

void AWorldBuilderController::TickHeldKey(const FWorldBuilderPointer& Pointer, const bool bIsTyping)
{
	if (M_HeldKey.IsSet())
	{
		if (IsInputKeyDown(M_HeldKey.GetValue()))
		{
			M_Editor->HoldKey(Pointer);
			return;
		}
		M_HeldKey.Reset();
		M_Editor->ReleaseKey();
		return;
	}
	if (bIsTyping || GetIsControlDown() || bM_IsPrimaryDown)
	{
		return;
	}
	static const TPair<FKey, EWorldBuilderGizmoMode> Keys[] = {
		{EKeys::R, EWorldBuilderGizmoMode::Turn}, {EKeys::S, EWorldBuilderGizmoMode::Scale}, {EKeys::G, EWorldBuilderGizmoMode::Move}
	};
	for (const TPair<FKey, EWorldBuilderGizmoMode>& Entry : Keys)
	{
		if (WasInputKeyJustPressed(Entry.Key) && M_Editor->PressKey(Entry.Value, Pointer))
		{
			M_HeldKey = Entry.Key;
			return;
		}
	}
}

void AWorldBuilderController::TickToolKeys()
{
	if (M_Editor->GetIsInStroke())
	{
		return;
	}
	static const TPair<EWorldBuilderTool, FKey> ToolKeys[] = {
		{EWorldBuilderTool::Sculpt, EKeys::One}, {EWorldBuilderTool::Paint, EKeys::Two},
		{EWorldBuilderTool::Objects, EKeys::Three}, {EWorldBuilderTool::Units, EKeys::Four},
		{EWorldBuilderTool::Doodads, EKeys::Five}, {EWorldBuilderTool::Roads, EKeys::Six},
		{EWorldBuilderTool::Starts, EKeys::Seven}, {EWorldBuilderTool::Light, EKeys::Eight},
		{EWorldBuilderTool::Map, EKeys::Nine}, {EWorldBuilderTool::Points, EKeys::Zero},
		{EWorldBuilderTool::Enemy, EKeys::Hyphen}, {EWorldBuilderTool::Objectives, EKeys::O},
		{EWorldBuilderTool::EnemyAI, EKeys::I}, {EWorldBuilderTool::Triggers, EKeys::T},
		{EWorldBuilderTool::Intro, EKeys::Equals}
	};
	const TConstArrayView<EWorldBuilderTool> Tools = WorldBuilderTools::Get(M_Editor->GetDocument()->Header.Type);
	for (const TPair<EWorldBuilderTool, FKey>& Entry : ToolKeys)
	{
		if (Tools.Contains(Entry.Key) && WasInputKeyJustPressed(Entry.Value))
		{
			M_Editor->GetSettings().Tool = Entry.Key;
			M_Editor->ShowLayersFor(Entry.Key);
			M_Editor->GetMission().GetTriggers().ReturnToScreen();
			M_Editor->ApplySettings();
		}
	}
}

void AWorldBuilderController::TickControlKeys()
{
	// A stroke that is still going on is not part of the map yet.
	if (bM_IsPrimaryDown || M_Editor->GetIsInStroke() || (IsValid(M_Widget) && TickFileKeys()))
	{
		return;
	}
	TickCameraKeys();
	if (WasInputKeyJustPressed(EKeys::Z))
	{
		if (GetIsShiftDown())
		{
			M_Editor->Redo();
			return;
		}
		M_Editor->Undo();
	}
	if (WasInputKeyJustPressed(EKeys::Y))
	{
		M_Editor->Redo();
	}
	if (WasInputKeyJustPressed(EKeys::D))
	{
		M_Editor->DuplicateSelection();
	}
	if (WasInputKeyJustPressed(EKeys::A) && M_Editor->GetIsObjectTool())
	{
		M_Editor->SelectAll();
	}
	if (WasInputKeyJustPressed(EKeys::C))
	{
		M_Editor->CopySelection();
	}
	if (WasInputKeyJustPressed(EKeys::X))
	{
		M_Editor->CutSelection();
	}
	if (WasInputKeyJustPressed(EKeys::V) && M_LastPointer.bIsOnGround)
	{
		M_Editor->Paste(FVector2D(M_LastPointer.Ground));
	}
}

bool AWorldBuilderController::TickFileKeys()
{
	if (WasInputKeyJustPressed(EKeys::S))
	{
		M_Widget->Save();
		return true;
	}
	if (WasInputKeyJustPressed(EKeys::N))
	{
		M_Widget->AskNewMap();
		return true;
	}
	if (WasInputKeyJustPressed(EKeys::O))
	{
		M_Widget->AskOpenMap();
		return true;
	}
	return false;
}
