// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderController.h"

#include "Blueprint/UserWidget.h"
#include "Framework/Application/SlateApplication.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderSession.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"
#include "WorldBuilderCameraPawn.h"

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
	BeginPlay_InitEditor();
	BeginPlay_InitWidget();
	FocusGame();
}

void AWorldBuilderController::BeginPlay_InitEditor()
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
	if (Session->GetHasUnsavedChanges())
	{
		M_Editor->MarkChanged();
	}
	if (AWorldBuilderCameraPawn* Camera = Cast<AWorldBuilderCameraPawn>(GetPawn()))
	{
		Camera->SetLimits(Document->Header.GetHalfExtentCm());
	}
	UE_LOG(LogWorldBuilderController, Display, TEXT("RTS_WORLDBUILDER ready map=%s objects=%d starts=%d"),
	       *Document->Header.Name, Document->Objects.Num(), Document->Header.Starts.Num());
}

void AWorldBuilderController::BeginPlay_InitWidget()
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
	const bool bHasRay = DeprojectMousePositionToWorld(Pointer.RayStart, Pointer.RayDirection);
	const UWorldBuilderTerrain* const Terrain = M_Editor->GetTerrain();
	const bool bIsOverWidget = IsValid(M_Widget) && M_Widget->GetIsMouseOverPanel();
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
	const FWorldBuilderPointer Pointer = ReadPointer();
	M_LastPointer = Pointer;
	const bool bIsTyping = IsValid(M_Widget) && M_Widget->GetIsTyping();
	TickCamera(Pointer, bIsTyping, DeltaTime);
	TickMouseTools(Pointer, DeltaTime);
	if (not bIsTyping)
	{
		TickKeys();
	}
	M_Editor->DrawGuides(Pointer);
}

void AWorldBuilderController::TickDialog()
{
	if (bM_IsPrimaryDown)
	{
		bM_IsPrimaryDown = false;
		M_Editor->StopStroke();
	}
	M_LastPointer = FWorldBuilderPointer();
	GetMousePosition(M_LastMouse.X, M_LastMouse.Y);
	if (M_Widget->GetIsDialogOpen() && WasInputKeyJustPressed(EKeys::Escape))
	{
		M_Widget->HandleEscape();
	}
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
		Direction.Y = GetAxis(EKeys::D, EKeys::Right, EKeys::A, EKeys::Left);
		const float Turn = (IsInputKeyDown(EKeys::E) ? 1.f : 0.f) - (IsInputKeyDown(EKeys::Q) ? 1.f : 0.f);
		Camera->Turn(Turn * WorldBuilderControllerConstants::KeyTurnSpeed * DeltaTime, 0.f);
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

void AWorldBuilderController::TickMouseTools(const FWorldBuilderPointer& Pointer, const float DeltaTime)
{
	using namespace WorldBuilderControllerConstants;
	const bool bIsOverWidget = IsValid(M_Widget) && M_Widget->GetIsMouseOverPanel();
	if (WasInputKeyJustPressed(EKeys::LeftMouseButton) && not bIsOverWidget)
	{
		bM_IsPrimaryDown = true;
		M_Editor->PressPrimary(Pointer);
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
	const TPair<FKey, TFunction<void()>> Actions[] = {
		{EKeys::Delete, [this] { M_Editor->DeleteSelection(); }},
		{EKeys::R, [this, TurnStep] { M_Editor->RotateSelection(TurnStep); }},
		{EKeys::F, [this, TurnStep] { M_Editor->RotateSelection(-TurnStep); }},
		{EKeys::T, [this] { M_Editor->ScaleSelection(ScaleStep); }},
		{EKeys::G, [this] { M_Editor->ScaleSelection(1.f / ScaleStep); }},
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
	const FKey ToolKeys[] = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six,
		EKeys::Seven, EKeys::Eight, EKeys::Nine, EKeys::Zero, EKeys::Hyphen};
	const TConstArrayView<EWorldBuilderTool> Tools = WorldBuilderTools::Get(M_Editor->GetDocument()->Header.Type);
	for (int32 Index = 0; Index < FMath::Min(Tools.Num(), static_cast<int32>(UE_ARRAY_COUNT(ToolKeys))); ++Index)
	{
		if (WasInputKeyJustPressed(ToolKeys[Index]))
		{
			M_Editor->GetSettings().Tool = Tools[Index];
			M_Editor->ApplySettings();
		}
	}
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
}

void AWorldBuilderController::TickControlKeys()
{
	// A stroke that is still going on is not part of the map yet.
	if (bM_IsPrimaryDown || (IsValid(M_Widget) && TickFileKeys()))
	{
		return;
	}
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
	if (WasInputKeyJustPressed(EKeys::A) && M_Editor->GetSettings().Tool == EWorldBuilderTool::Objects)
	{
		M_Editor->SelectAll();
	}
	if (WasInputKeyJustPressed(EKeys::C))
	{
		M_Editor->CopySelection();
	}
	if (WasInputKeyJustPressed(EKeys::V) && M_LastPointer.bIsOnGround)
	{
		M_Editor->PasteObjects(FVector2D(M_LastPointer.Ground));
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
