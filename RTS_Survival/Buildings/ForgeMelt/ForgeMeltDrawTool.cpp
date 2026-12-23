// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ForgeMeltDrawTool.h"

#include "DrawDebugHelpers.h"
#include "Engine/Console.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ForgeMeltActor.h"
#include "ForgeMeltBlocking.h"
#include "ForgeMeltLayout.h"
#include "ForgeMeltPieceSet.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "Layout/WidgetPath.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SViewport.h"
#include "Widgets/Text/STextBlock.h"

namespace ForgeMeltDrawToolPrivate
{
	// How far from a channel or a pool a line still starts on it.
	constexpr double SnapDistance = 500.0;
	constexpr double PickDistance = 450.0;
	constexpr double SmallestCornerGap = 100.0;
	constexpr double TurnStepDegrees = 15.0;

	FString GetRefusalText(const EForgeMeltRefusal Refusal)
	{
		switch (Refusal)
		{
		case EForgeMeltRefusal::TooShort:
			return TEXT("Too short. A channel needs at least 10 m, also between a stair and a mould.");
		case EForgeMeltRefusal::TooTight:
			return TEXT("The bend is too tight.");
		case EForgeMeltRefusal::TooSteep:
			return TEXT("Too steep, also for a stair.");
		case EForgeMeltRefusal::StairOnBend:
			return TEXT("A stair is needed here, and a stair must be straight.");
		case EForgeMeltRefusal::TooHigh:
			return TEXT("Too high above the ground for the piers.");
		case EForgeMeltRefusal::Blocked:
			return TEXT("Something stands in the way.");
		case EForgeMeltRefusal::CrossesChannel:
			return TEXT("It crosses another channel.");
		case EForgeMeltRefusal::NotConnected:
			return TEXT("Start on the tap, a pool or a channel.");
		case EForgeMeltRefusal::NoRoomForPool:
			return TEXT("No room for a pool here. Keep 10 m from the next pool, stair or tap, and turn the line further away from the other channels.");
		default:
			return FString();
		}
	}

	/** @return Whether the pump house of a new stair would stand in a building or on another channel; the planner does not look. */
	bool GetIsPumpBlocked(const FForgeMeltPlan& Plan, const FForgeMeltNetwork& Built, const FForgeMeltTerrain& Terrain)
	{
		// Half the diagonal of the house.
		constexpr double PumpReach = 275.0;
		if (Plan.Amounts.StairCount == 0)
		{
			return false;
		}
		for (const FForgeMeltPiece& Piece : ForgeMeltLayout::MakeLayout(Plan.Network))
		{
			if (Piece.Type != EForgeMeltPieceType::StairPump || not Plan.NewChannelIds.Contains(Piece.ChannelId))
			{
				continue;
			}
			const FVector2D Place(Piece.Transform.GetLocation());
			double Distance = 0.0;
			double Gap = 0.0;
			const bool bIsOnChannel = Built.FindNearestChannel(Place, Distance, Gap) != INDEX_NONE &&
				Gap < PumpReach + ForgeMeltKit::FoundationHalfWidth;
			const bool bIsInBuilding = Terrain.BlockedAreas.ContainsByPredicate([&Place](const FForgeMeltObstacle& Area)
			{
				return Area.GetIsWithin(Place, PumpReach);
			});
			if (bIsOnChannel || bIsInBuilding)
			{
				return true;
			}
		}
		return false;
	}

	void DrawRing(const UWorld& World, const FVector& Centre, const float Radius, const FColor& Colour)
	{
		constexpr int32 Segments = 32;
		constexpr float Thickness = 12.f;
		DrawDebugCircle(&World, Centre, Radius, Segments, Colour, false, -1.f, 0, Thickness,
		                FVector::ForwardVector, FVector::RightVector, false);
	}
}

/**
 * @brief Gives the draw tool its keys and clicks before the game gets them. Only while the game itself has the focus, so that
 * the console and other windows keep their keys.
 */
class FForgeMeltDrawInput : public IInputProcessor
{
public:
	explicit FForgeMeltDrawInput(AForgeMeltDrawTool& Tool)
		: M_Tool(&Tool)
	{
	}

	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override
	{
	}

	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
	{
		const FKey Key = InKeyEvent.GetKey();
		if (InKeyEvent.IsRepeat())
		{
			return M_HeldKeys.Contains(Key);
		}
		const bool bHasModifier = InKeyEvent.IsControlDown() || InKeyEvent.IsAltDown();
		return not bHasModifier && GetHasGameFocus() && Take(Key, M_Tool->OnKey(Key));
	}

	virtual bool HandleKeyUpEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
	{
		return M_HeldKeys.Remove(InKeyEvent.GetKey()) > 0;
	}

	virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
	{
		const FKey Button = MouseEvent.GetEffectingButton();
		return GetIsOverGame(SlateApp, MouseEvent) && Take(Button, M_Tool->OnClick(Button, false));
	}

	virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
	{
		const FKey Button = MouseEvent.GetEffectingButton();
		return GetIsOverGame(SlateApp, MouseEvent) && Take(Button, M_Tool->OnClick(Button, true));
	}

	virtual bool HandleMouseButtonUpEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
	{
		return M_HeldKeys.Remove(MouseEvent.GetEffectingButton()) > 0;
	}

	virtual bool HandleMouseWheelOrGestureEvent(
		FSlateApplication& SlateApp, const FPointerEvent& InWheelEvent, const FPointerEvent* InGestureEvent) override
	{
		return InGestureEvent == nullptr && GetIsOverGame(SlateApp, InWheelEvent) &&
			M_Tool->OnWheel(InWheelEvent.GetWheelDelta());
	}

	virtual const TCHAR* GetDebugName() const override { return TEXT("ForgeMeltDrawInput"); }

private:
	TWeakObjectPtr<AForgeMeltDrawTool> M_Tool;
	// Pressed for the tool, so the game must not see them being released either.
	TSet<FKey> M_HeldKeys;

	bool Take(const FKey& Key, const bool bIsUsed)
	{
		if (bIsUsed)
		{
			M_HeldKeys.Add(Key);
		}
		return bIsUsed;
	}

	/** @return The widget of the game; null while the console is open or the tool is gone. */
	TSharedPtr<SViewport> FindGameWidget() const
	{
		const UWorld* World = M_Tool.IsValid() ? M_Tool->GetWorld() : nullptr;
		const UGameViewportClient* Viewport = IsValid(World) ? World->GetGameViewport() : nullptr;
		if (not IsValid(Viewport) || (IsValid(Viewport->ViewportConsole) && Viewport->ViewportConsole->ConsoleActive()))
		{
			return nullptr;
		}
		return Viewport->GetGameViewportWidget();
	}

	bool GetHasGameFocus() const
	{
		const TSharedPtr<SViewport> Widget = FindGameWidget();
		return Widget.IsValid() && (Widget->HasAnyUserFocus().IsSet() || Widget->HasFocusedDescendants());
	}

	bool GetIsOverGame(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) const
	{
		const TSharedPtr<SViewport> Widget = FindGameWidget();
		if (not Widget.IsValid())
		{
			return false;
		}
		const FWidgetPath Path = SlateApp.LocateWindowUnderMouse(
			MouseEvent.GetScreenSpacePosition(), SlateApp.GetInteractiveTopLevelWindows());
		return Path.IsValid() && Path.ContainsWidget(Widget.Get());
	}
};

FActorSpawnParameters ForgeMeltConsole::MakeSpawnParameters()
{
	FActorSpawnParameters Parameters;
	Parameters.ObjectFlags |= RF_Transient;
	return Parameters;
}

AForgeMeltActor* ForgeMeltConsole::SpawnMeltActor(UWorld& World)
{
	AForgeMeltActor* MeltActor = World.SpawnActor<AForgeMeltActor>(MakeSpawnParameters());
	if (not IsValid(MeltActor))
	{
		return nullptr;
	}
	MeltActor->Tags.Add(ActorTag);
	// The meshes may not be imported yet; without them the actor shows blocks.
	MeltActor->SetPieceSet(LoadObject<UForgeMeltPieceSet>(
		nullptr, TEXT("/Game/RTS_Survival/Blueprints/Buildings/ForgeMelt/DA_ForgeMeltPieceSet.DA_ForgeMeltPieceSet"),
		nullptr, LOAD_NoWarn | LOAD_Quiet));
	UForgeMeltBlockingComponent::AddTo(*MeltActor);
	return MeltActor;
}

AForgeMeltDrawTool::AForgeMeltDrawTool()
{
	PrimaryActorTick.bCanEverTick = true;
	Tags.Add(ForgeMeltConsole::ActorTag);
}

void AForgeMeltDrawTool::BeginPlay()
{
	Super::BeginPlay();
	UWorld* World = GetWorld();
	if (not IsValid(World) || not FSlateApplication::IsInitialized())
	{
		bM_IsLeaving = true;
		return;
	}
	M_Ground = MakeUnique<FForgeMeltGround>(*World);
	FindMeltActor();
	AddOverlay();
	M_Input = MakeShared<FForgeMeltDrawInput>(*this);
	FSlateApplication::Get().RegisterInputPreProcessor(M_Input);
}

void AForgeMeltDrawTool::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (M_Input.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(M_Input);
	}
	M_Input.Reset();
	RemoveOverlay();
	if (M_MeltActor.IsValid())
	{
		M_MeltActor->ClearPlan();
	}
	Super::EndPlay(EndPlayReason);
}

bool AForgeMeltDrawTool::GetIsValidMeltActor() const
{
	if (M_MeltActor.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, TEXT("M_MeltActor"), TEXT("GetIsValidMeltActor"), this);
	return false;
}

bool AForgeMeltDrawTool::GetIsValidGround() const
{
	if (M_Ground.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, TEXT("M_Ground"), TEXT("GetIsValidGround"), this);
	return false;
}

void AForgeMeltDrawTool::FindMeltActor()
{
	UWorld* World = GetWorld();
	const TActorIterator<AForgeMeltActor> Existing(World);
	M_MeltActor = Existing ? *Existing : ForgeMeltConsole::SpawnMeltActor(*World);
	if (not GetIsValidMeltActor() || M_MeltActor->GetNetwork().GetNodes().IsEmpty())
	{
		return;
	}
	M_State = EForgeMeltDrawState::Idle;
	M_Ground->SetNetwork(M_MeltActor->GetNetwork());
}

void AForgeMeltDrawTool::AddOverlay()
{
	constexpr int32 LayerOnTop = 1000;
	constexpr int32 FontSize = 16;
	constexpr float WrapWidth = 620.f;
	const FMargin PlaceOnScreen(24.f, 120.f);
	const FMargin Padding(16.f, 12.f);
	const FLinearColor BackColour(0.f, 0.f, 0.f, 0.72f);
	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	if (not IsValid(Viewport))
	{
		return;
	}
	M_Overlay = SNew(SBox)
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Top)
		.Padding(PlaceOnScreen)
		.Visibility(EVisibility::HitTestInvisible)
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(BackColour)
			.Padding(Padding)
			[
				SAssignNew(M_Text, STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", FontSize))
				.WrapTextAt(WrapWidth)
			]
		];
	Viewport->AddViewportWidgetContent(M_Overlay.ToSharedRef(), LayerOnTop);
}

void AForgeMeltDrawTool::RemoveOverlay()
{
	const UWorld* World = GetWorld();
	UGameViewportClient* Viewport = IsValid(World) ? World->GetGameViewport() : nullptr;
	if (M_Overlay.IsValid() && IsValid(Viewport))
	{
		Viewport->RemoveViewportWidgetContent(M_Overlay.ToSharedRef());
	}
	M_Overlay.Reset();
	M_Text.Reset();
}

void AForgeMeltDrawTool::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bM_IsLeaving || not M_MeltActor.IsValid() || not M_Ground.IsValid())
	{
		Destroy();
		return;
	}
	UpdateMouse();
	UpdatePreview();
	UpdateText();
	DrawMarks();
}

void AForgeMeltDrawTool::UpdateMouse()
{
	const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	FHitResult Hit;
	bM_HasMouse = IsValid(Controller) && Controller->GetHitResultUnderCursor(COLLISION_TRACE_LANDSCAPE, false, Hit);
	if (bM_HasMouse)
	{
		M_Mouse = Hit.ImpactPoint;
	}
}

void AForgeMeltDrawTool::UpdatePreview()
{
	constexpr double SmallestMove = 50.0;
	// After a slow preview the game gets this many times as long before the next one.
	constexpr double RestFactor = 4.0;
	const bool bHasPreview = M_State != EForgeMeltDrawState::Idle && bM_HasMouse;
	const bool bHasMoved = FVector::DistSquared2D(M_Mouse, M_ShownMouse) > FMath::Square(SmallestMove);
	const double StartSeconds = FPlatformTime::Seconds();
	if (not bHasPreview || (not bHasMoved && not bM_IsPreviewOld) || StartSeconds < M_NextPreviewSeconds)
	{
		return;
	}
	M_ShownMouse = M_Mouse;
	bM_IsPreviewOld = false;
	if (M_State == EForgeMeltDrawState::PlacingTap)
	{
		ShowTap();
	}
	else
	{
		ShowLine();
	}
	const double EndSeconds = FPlatformTime::Seconds();
	M_NextPreviewSeconds = EndSeconds + (EndSeconds - StartSeconds) * RestFactor;
}

FForgeMeltNetwork AForgeMeltDrawTool::MakeTapNetwork() const
{
	FForgeMeltNetwork Network;
	Network.SetTap(M_Mouse + FVector(0.0, 0.0, ForgeMeltKit::TapLift), M_TapYaw, M_Mouse.Z);
	return Network;
}

void AForgeMeltDrawTool::ShowTap()
{
	FForgeMeltPlan Plan;
	Plan.Network = MakeTapNetwork();
	M_MeltActor->ShowPlan(Plan);
}

TArray<FVector2D> AForgeMeltDrawTool::GetLinePoints() const
{
	TArray<FVector2D> Points = M_Corners;
	const FVector2D Mouse(M_Mouse);
	const bool bIsAtCorner = not Points.IsEmpty() &&
		FVector2D::Distance(Points.Last(), Mouse) < ForgeMeltDrawToolPrivate::SmallestCornerGap;
	if (bM_HasMouse && not bIsAtCorner)
	{
		Points.Add(Mouse);
	}
	return Points;
}

void AForgeMeltDrawTool::ShowLine()
{
	const TArray<FVector2D> Points = GetLinePoints();
	bM_HasPlan = Points.Num() >= 2;
	if (not bM_HasPlan)
	{
		M_MeltActor->ClearPlan();
		return;
	}
	M_Plan = ForgeMeltPlanner::PlanLine(
		M_MeltActor->GetNetwork(), Points, M_Ground->GetTerrain(), M_EndKind, ForgeMeltDrawToolPrivate::SnapDistance);
	bM_IsPumpBlocked = M_Plan.GetIsAllowed() &&
		ForgeMeltDrawToolPrivate::GetIsPumpBlocked(M_Plan, M_MeltActor->GetNetwork(), M_Ground->GetTerrain());
	M_MeltActor->ShowPlan(M_Plan);
}

bool AForgeMeltDrawTool::OnKey(const FKey& Key)
{
	const bool bIsPlacingTap = M_State == EForgeMeltDrawState::PlacingTap;
	if (bM_IsLeaving || not M_MeltActor.IsValid())
	{
		return false;
	}
	if (Key == EKeys::Escape)
	{
		Cancel();
		return true;
	}
	if (Key == EKeys::R && bIsPlacingTap)
	{
		TurnTap(ForgeMeltDrawToolPrivate::TurnStepDegrees);
		return true;
	}
	if (Key == EKeys::Enter && M_State == EForgeMeltDrawState::Drawing)
	{
		BuildLine();
		return true;
	}
	if (Key == EKeys::M)
	{
		SwitchEnd();
		return true;
	}
	if (Key == EKeys::X)
	{
		SwitchBroken();
		return true;
	}
	if (Key == EKeys::G)
	{
		SwitchGate();
		return true;
	}
	return false;
}

bool AForgeMeltDrawTool::OnClick(const FKey& Button, const bool bIsDouble)
{
	if (bM_IsLeaving || not M_MeltActor.IsValid())
	{
		return false;
	}
	if (Button == EKeys::RightMouseButton)
	{
		Cancel();
		return true;
	}
	if (Button != EKeys::LeftMouseButton)
	{
		return false;
	}
	if (M_State == EForgeMeltDrawState::PlacingTap)
	{
		PlaceTap();
	}
	else if (M_State == EForgeMeltDrawState::Idle)
	{
		StartLine();
	}
	else if (bIsDouble && M_Corners.Num() >= 2)
	{
		BuildLine();
	}
	else
	{
		AddCorner();
	}
	return true;
}

bool AForgeMeltDrawTool::OnWheel(const float Delta)
{
	if (bM_IsLeaving || M_State != EForgeMeltDrawState::PlacingTap || FMath::IsNearlyZero(Delta))
	{
		return false;
	}
	TurnTap(ForgeMeltDrawToolPrivate::TurnStepDegrees * FMath::Sign(Delta));
	return true;
}

void AForgeMeltDrawTool::TurnTap(const double Degrees)
{
	M_TapYaw = ForgeMeltMath::WrapAngle(M_TapYaw + FMath::DegreesToRadians(Degrees));
	bM_IsPreviewOld = true;
}

void AForgeMeltDrawTool::PlaceTap()
{
	if (not bM_HasMouse || not GetIsValidMeltActor() || not GetIsValidGround())
	{
		return;
	}
	const FForgeMeltNetwork Network = MakeTapNetwork();
	M_MeltActor->SetNetwork(Network);
	M_Ground->SetNetwork(Network);
	M_State = EForgeMeltDrawState::Idle;
}

void AForgeMeltDrawTool::StartLine()
{
	if (not bM_HasMouse || not GetIsValidGround())
	{
		return;
	}
	M_Ground->Refresh(M_Mouse);
	M_Corners = {FVector2D(M_Mouse)};
	bM_HasPlan = false;
	bM_IsPreviewOld = true;
	M_State = EForgeMeltDrawState::Drawing;
}

void AForgeMeltDrawTool::AddCorner()
{
	M_Corners = GetLinePoints();
	bM_IsPreviewOld = true;
}

void AForgeMeltDrawTool::BuildLine()
{
	if (not GetIsValidMeltActor() || not GetIsValidGround())
	{
		return;
	}
	// The preview may be a few frames behind the mouse.
	ShowLine();
	if (not bM_HasPlan || not M_Plan.GetIsAllowed())
	{
		return;
	}
	FForgeMeltNetwork Network = M_Plan.Network;
	Network.SetAllBuilt();
	CancelLine();
	M_MeltActor->SetNetwork(Network);
	M_Ground->SetNetwork(Network);
}

void AForgeMeltDrawTool::CancelLine()
{
	M_Corners.Reset();
	bM_HasPlan = false;
	M_State = EForgeMeltDrawState::Idle;
	M_MeltActor->ClearPlan();
}

void AForgeMeltDrawTool::Cancel()
{
	if (M_State == EForgeMeltDrawState::Drawing)
	{
		CancelLine();
		return;
	}
	bM_IsLeaving = true;
}

void AForgeMeltDrawTool::SwitchEnd()
{
	M_EndKind = M_EndKind == EForgeMeltNodeKind::Mould ? EForgeMeltNodeKind::OpenEnd : EForgeMeltNodeKind::Mould;
	bM_IsPreviewOld = true;
}

int32 AForgeMeltDrawTool::FindChannelAtMouse(double& OutDistance) const
{
	double Gap = 0.0;
	const int32 ChannelId = M_MeltActor->GetNetwork().FindNearestChannel(FVector2D(M_Mouse), OutDistance, Gap);
	return bM_HasMouse && Gap <= ForgeMeltDrawToolPrivate::PickDistance ? ChannelId : INDEX_NONE;
}

void AForgeMeltDrawTool::SwitchBroken()
{
	if (not bM_HasMouse || SwitchPump())
	{
		return;
	}
	double Distance = 0.0;
	const int32 ChannelId = FindChannelAtMouse(Distance);
	const FForgeMeltChannel* Channel = M_MeltActor->GetNetwork().FindChannel(ChannelId);
	if (Channel == nullptr)
	{
		return;
	}
	const int32 PartIndex = Channel->GetPartAt(Distance);
	const bool bIsBroken = Channel->BrokenParts.Contains(PartIndex);
	M_MeltActor->SetPartBroken(ChannelId, PartIndex, not bIsBroken);
	M_Ground->SetNetwork(M_MeltActor->GetNetwork());
	bM_IsPreviewOld = true;
}

bool AForgeMeltDrawTool::SwitchPump()
{
	constexpr double PumpReach = 330.0;
	const FVector2D Mouse(M_Mouse);
	for (const FForgeMeltPiece& Piece : ForgeMeltLayout::MakeLayout(M_MeltActor->GetNetwork()))
	{
		const bool bIsBroken = Piece.Type == EForgeMeltPieceType::StairPumpBroken;
		const bool bIsPump = bIsBroken || Piece.Type == EForgeMeltPieceType::StairPump;
		if (bIsPump && FVector2D::Distance(FVector2D(Piece.Transform.GetLocation()), Mouse) < PumpReach)
		{
			M_MeltActor->SetPumpBroken(Piece.ChannelId, not bIsBroken);
			bM_IsPreviewOld = true;
			return true;
		}
	}
	return false;
}

void AForgeMeltDrawTool::SwitchGate()
{
	double Distance = 0.0;
	const int32 ChannelId = FindChannelAtMouse(Distance);
	const FForgeMeltChannel* Channel = M_MeltActor->GetNetwork().FindChannel(ChannelId);
	if (Channel == nullptr)
	{
		return;
	}
	M_MeltActor->SetGateOpen(ChannelId, not Channel->bIsGateOpen);
	bM_IsPreviewOld = true;
}

void AForgeMeltDrawTool::UpdateText() const
{
	if (not M_Text.IsValid())
	{
		return;
	}
	const bool bIsDrawing = M_State == EForgeMeltDrawState::Drawing && bM_HasPlan;
	const bool bIsRefused = bIsDrawing && not M_Plan.GetIsAllowed();
	const bool bIsWarning = bIsDrawing && M_Plan.GetIsAllowed() && (M_Plan.bClosesLastWay || bM_IsPumpBlocked);
	FLinearColor Colour = FLinearColor::White;
	if (bIsRefused)
	{
		Colour = FLinearColor(1.f, 0.35f, 0.3f);
	}
	else if (bIsWarning)
	{
		Colour = FLinearColor(1.f, 0.75f, 0.2f);
	}
	M_Text->SetText(FText::FromString(GetHelpText() + (bIsDrawing ? GetPlanText() : FString())));
	M_Text->SetColorAndOpacity(Colour);
}

FString AForgeMeltDrawTool::GetHelpText() const
{
	if (M_State == EForgeMeltDrawState::PlacingTap)
	{
		return TEXT("MELT CHANNELS\nClick: set the tap\nWheel or R: turn it\nRight click or Esc: leave");
	}
	const TCHAR* End = M_EndKind == EForgeMeltNodeKind::Mould ? TEXT("mould") : TEXT("open");
	const FString Shared = FString::Printf(
		TEXT("M: end of the line (now: %s)\nX: destroy or repair a channel, step or pump\nG: open or close a gate\n"), End);
	if (M_State == EForgeMeltDrawState::Idle)
	{
		return TEXT("MELT CHANNELS\nClick on the tap, a pool or a channel: start a line\n") + Shared +
			TEXT("Right click or Esc: leave");
	}
	return TEXT("MELT CHANNELS\nClick: add a corner\nDouble click or Enter: build\n") + Shared +
		TEXT("Right click or Esc: cancel the line");
}

FString AForgeMeltDrawTool::GetPlanText() const
{
	constexpr double CentimetresPerMetre = 100.0;
	if (not M_Plan.GetIsAllowed())
	{
		return TEXT("\n\nCANNOT BUILD: ") + ForgeMeltDrawToolPrivate::GetRefusalText(M_Plan.Refusal);
	}
	const FForgeMeltAmounts& Amounts = M_Plan.Amounts;
	FString Text = FString::Printf(
		TEXT("\n\nOn the ground: %.0f m\nOn piers: %.0f m\nStairs: %d (%d steps)\nLids: %d\nNew pools: %d"),
		Amounts.GroundLength / CentimetresPerMetre, Amounts.RaisedLength / CentimetresPerMetre, Amounts.StairCount,
		Amounts.StepCount, Amounts.LidCount, Amounts.NewPoolCount);
	if (M_Plan.bClosesLastWay)
	{
		Text += TEXT("\n\nWARNING: this line closes the last way through, and no lid fits. See the red mark.");
	}
	if (bM_IsPumpBlocked)
	{
		Text += TEXT("\n\nWARNING: the pump house of the stair has no free place here.");
	}
	return Text;
}

void AForgeMeltDrawTool::DrawMarks() const
{
	using namespace ForgeMeltDrawToolPrivate;
	constexpr double MarkHeight = 30.0;
	constexpr float CornerRadius = 80.f;
	const UWorld& World = *GetWorld();
	for (const FVector2D& Corner : M_Corners)
	{
		const double Height = M_Ground->GetTerrain().GetGroundHeight(Corner) + MarkHeight;
		DrawRing(World, FVector(Corner, Height), CornerRadius, FColor::Cyan);
	}
	double Distance = 0.0;
	const int32 ChannelId = M_State == EForgeMeltDrawState::Idle ? FindChannelAtMouse(Distance) : INDEX_NONE;
	const FForgeMeltChannel* Channel = M_MeltActor->GetNetwork().FindChannel(ChannelId);
	if (Channel != nullptr)
	{
		const FVector Raise(0.0, 0.0, ForgeMeltKit::RimHeight + MarkHeight);
		DrawRing(World, Channel->GetLocation(Distance) + Raise, ForgeMeltKit::PoolRadius, FColor::Cyan);
	}
	if (M_State == EForgeMeltDrawState::Drawing && bM_HasPlan && M_Plan.GetIsAllowed() && M_Plan.bClosesLastWay)
	{
		DrawClosedWay();
	}
}

void AForgeMeltDrawTool::DrawClosedWay() const
{
	constexpr double ColumnHeight = 1500.0;
	constexpr float ColumnThickness = 40.f;
	constexpr float LargeRing = 900.f;
	constexpr float SmallRing = 600.f;
	constexpr double RingHeight = 100.0;
	const UWorld& World = *GetWorld();
	const FVector Place(M_Plan.ClosedWayLocation, M_Ground->GetTerrain().GetGroundHeight(M_Plan.ClosedWayLocation));
	const FVector Ring = Place + FVector(0.0, 0.0, RingHeight);
	ForgeMeltDrawToolPrivate::DrawRing(World, Ring, LargeRing, FColor::Red);
	ForgeMeltDrawToolPrivate::DrawRing(World, Ring, SmallRing, FColor::Red);
	DrawDebugLine(
		&World, Place, Place + FVector(0.0, 0.0, ColumnHeight), FColor::Red, false, -1.f, 0, ColumnThickness);
}

#if !UE_BUILD_SHIPPING

namespace ForgeMeltDrawToolPrivate
{
	void StartDrawing(const TArray<FString>& Arguments, UWorld* World)
	{
		if (not IsValid(World) || not World->IsGameWorld())
		{
			UE_LOG(LogTemp, Warning, TEXT("RTS.ForgeMelt.Draw works only while the game runs"));
			return;
		}
		if (TActorIterator<AForgeMeltDrawTool>(World))
		{
			return;
		}
		World->SpawnActor<AForgeMeltDrawTool>();
	}

	FAutoConsoleCommandWithWorldAndArgs DrawCommand(
		TEXT("RTS.ForgeMelt.Draw"),
		TEXT("Draw melt channels with the mouse; the keys are shown on the screen."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&StartDrawing));
}

#endif
