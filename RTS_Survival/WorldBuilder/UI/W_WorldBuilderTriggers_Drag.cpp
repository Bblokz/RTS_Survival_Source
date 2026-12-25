// Copyright (C) Bas Blokzijl - All rights reserved.

// Dragging triggers, folders and variables to another place of the list. WorldBuilderTriggerDrag decides where a place leads.

#include "W_WorldBuilderTriggers.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Framework/Application/SlateApplication.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "WorldBuilderControls.h"

namespace WorldBuilderTriggerDragScreenPrivate
{
	// In pixels of the screen; a hand that clicks moves the mouse less.
	constexpr double LeastMove = 6.0;
	// Over the panels, under the windows.
	constexpr int32 MarkZOrder = 6;
	constexpr int32 PlateZOrder = 7;
	constexpr float LineWidth = 3.f;
	constexpr float RimWidth = 2.f;
	// Beside the cursor, so that it does not hide the place.
	const FVector2D PlateOffset(18.0, 14.0);
	const FMargin PlatePadding(10.f, 5.f);
	// Like the rim of a chosen line.
	const FLinearColor MarkColor(0.2f, 0.45f, 0.8f, 1.f);

	FSlateBrush MakeMarkBrush(const bool bIsWholeRow)
	{
		FSlateBrush Brush = RTSSteel::RoundedBrush(bIsWholeRow ? FLinearColor::Transparent : MarkColor, MarkColor);
		Brush.OutlineSettings.Width = bIsWholeRow ? RimWidth : Brush.OutlineSettings.Width;
		return Brush;
	}
}

// ------------------------------------------------------------------------------------------------- Without a mouse

bool UW_WorldBuilderTriggers::DropTrigger(const int32 Id, const WorldBuilderTriggerDrag::FTarget& Target)
{
	return DropItem({WorldBuilderTriggerDrag::EKind::Trigger, Id}, Target);
}

bool UW_WorldBuilderTriggers::DropFolder(const int32 Id, const WorldBuilderTriggerDrag::FTarget& Target)
{
	return DropItem({WorldBuilderTriggerDrag::EKind::Folder, Id}, Target);
}

bool UW_WorldBuilderTriggers::DropVariable(const int32 Id, const WorldBuilderTriggerDrag::FTarget& Target)
{
	return DropItem({WorldBuilderTriggerDrag::EKind::Variable, Id}, Target);
}

bool UW_WorldBuilderTriggers::DropItem(const WorldBuilderTriggerDrag::FItem& Item, const WorldBuilderTriggerDrag::FTarget& Target)
{
	if (not WorldBuilderTriggerDrag::Drop(Triggers(), Document().Mission, Item, Target))
	{
		return false;
	}
	const FWorldBuilderTrigger* const Trigger = Triggers().GetTrigger();
	if (Item.Kind == WorldBuilderTriggerDrag::EKind::Trigger && Trigger)
	{
		// The moved trigger stays in sight.
		M_ClosedFolders.Remove(Trigger->FolderId);
	}
	return true;
}

// -------------------------------------------------------------------------------------------------- With the mouse

void UW_WorldBuilderTriggers::AddListRow(const float Height, TFunction<void()> Add, const bool bIsChosen,
                                         const WorldBuilderTriggerDrag::FItem& Item, const int32 FolderId)
{
	const float Top = M_Drag.Rows.IsEmpty() ? 0.f : M_Drag.Rows.Last().GetBottom();
	M_Drag.Rows.Add({Item, FolderId, Top, Height});
	M_ListRows.AddRow(Height, MoveTemp(Add), bIsChosen);
}

void UW_WorldBuilderTriggers::UpdateDrag(const float DeltaSeconds)
{
	if (not GetIsValidScreen() || not M_Editor->GetIsReady())
	{
		return;
	}
	const FSlateApplication& Slate = FSlateApplication::Get();
	// A game that loses the focus forgets the pressed buttons too, which must not count as a drop.
	if (GetIsPopupOpen() || GetIsCovered() || not Slate.IsActive())
	{
		StopDrag();
		return;
	}
	if (not Slate.GetPressedMouseButtons().Contains(EKeys::LeftMouseButton))
	{
		ReleaseDrag();
		return;
	}
	const FVector2D CursorPlace = Slate.GetCursorPos();
	if (M_Drag.Item.Kind == WorldBuilderTriggerDrag::EKind::Other)
	{
		RememberPress(CursorPlace);
		return;
	}
	if (not GetIsDragging() && FVector2D::Distance(CursorPlace, M_Drag.PressedAt) > WorldBuilderTriggerDragScreenPrivate::LeastMove)
	{
		BeginDrag();
	}
	if (GetIsDragging())
	{
		FollowDrag(CursorPlace, DeltaSeconds);
	}
}

void UW_WorldBuilderTriggers::RememberPress(const FVector2D& CursorPlace)
{
	// Asks the buttons: Slate has no preview event for the second press of a double click. The scroll bar and the signs in
	// a line take the press themselves, so they never begin a drag.
	const FWorldBuilderTriggerLine* const Pressed = M_Lines.FindByPredicate([](const FWorldBuilderTriggerLine& Line)
	{
		const UButton* const Button = Cast<UButton>(Line.Widget.Get());
		return Line.Item.Kind != WorldBuilderTriggerDrag::EKind::Other && Button && Button->IsPressed();
	});
	if (Pressed)
	{
		M_Drag.Item = Pressed->Item;
		M_Drag.PressedAt = CursorPlace;
	}
}

FText UW_WorldBuilderTriggers::GetDragName() const
{
	const FWorldBuilderMission& Mission = Document().Mission;
	const int32 Id = M_Drag.Item.Id;
	if (M_Drag.Item.Kind == WorldBuilderTriggerDrag::EKind::Trigger)
	{
		return WorldBuilderTriggerChoices::GetTriggerName(Mission, Id);
	}
	if (M_Drag.Item.Kind == WorldBuilderTriggerDrag::EKind::Variable)
	{
		const FWorldBuilderVariable* const Variable = WorldBuilderVariables::Find(Mission.Variables, Id);
		return Variable ? FText::FromString(Variable->Name) : FText();
	}
	const FWorldBuilderTriggerFolder* const Folder = Mission.TriggerFolders.FindByPredicate(
		[Id](const FWorldBuilderTriggerFolder& Each) { return Each.Id == Id; });
	return Folder ? FText::FromString(Folder->Name) : FText();
}

void UW_WorldBuilderTriggers::BeginDrag()
{
	using namespace WorldBuilderTriggerDragScreenPrivate;
	FLinearColor Fill = RTSSteel::PlainFill;
	Fill.A = 1.f;
	UBorder* const Plate = WidgetTree->ConstructWidget<UBorder>();
	Plate->SetBrush(RTSSteel::RoundedBrush(Fill, MarkColor));
	Plate->SetPadding(PlatePadding);
	Plate->SetContent(Parts().Steel().MakeText(GetDragName(), RTSSteel::SmallSize, M_Skin.Bright()));
	Plate->SetVisibility(ESlateVisibility::HitTestInvisible);
	UCanvasPanelSlot* const PlateSlot = M_Canvas->AddChildToCanvas(Plate);
	PlateSlot->SetAutoSize(true);
	PlateSlot->SetZOrder(PlateZOrder);
	UImage* const Mark = Parts().Steel().MakeImage(RTSSteel::EmptyBrush());
	Mark->SetVisibility(ESlateVisibility::Collapsed);
	M_Canvas->AddChildToCanvas(Mark)->SetZOrder(MarkZOrder);
	M_Drag.Plate = Plate;
	M_Drag.Mark = Mark;
	M_Drag.bHasBegun = true;
	// The button forgets its press, so letting go over it is no click.
	FSlateApplication::Get().ReleaseAllPointerCapture();
}

void UW_WorldBuilderTriggers::FollowDrag(const FVector2D& CursorPlace, const float DeltaSeconds)
{
	using namespace WorldBuilderTriggerDragScreenPrivate;
	if (UCanvasPanelSlot* const PlateSlot = IsValid(M_Drag.Plate) ? Cast<UCanvasPanelSlot>(M_Drag.Plate->Slot) : nullptr)
	{
		const FVector2D Place = M_Canvas->GetCachedGeometry().AbsoluteToLocal(CursorPlace);
		PlateSlot->SetPosition(Place + PlateOffset);
	}
	const FGeometry& List = M_Widgets.List->GetCachedGeometry();
	const FVector2D View(List.GetLocalSize());
	const FVector2D InList = List.AbsoluteToLocal(CursorPlace);
	const bool bIsInColumn = InList.X >= 0.0 && InList.X <= View.X;
	if (bIsInColumn)
	{
		ScrollForDrag(WorldBuilderTriggerDrag::GetScrollSpeed(static_cast<float>(InList.Y), static_cast<float>(View.Y)) * DeltaSeconds);
	}
	const bool bIsOver = bIsInColumn && InList.Y >= 0.0 && InList.Y <= View.Y;
	// A row that was not added with AddListRow would shift all the places below it.
	const bool bKnowsRows = M_Drag.Rows.Num() == M_ListRows.GetCount();
	const float Place = static_cast<float>(InList.Y) + M_Widgets.List->GetScrollOffset();
	M_Drag.Target = bIsOver && bKnowsRows ? WorldBuilderTriggerDrag::FindTarget(M_Drag.Rows, M_Drag.Item.Kind, Place)
	                                      : WorldBuilderTriggerDrag::FTarget();
	ShowDragMark();
}

void UW_WorldBuilderTriggers::ScrollForDrag(const float Distance)
{
	if (Distance == 0.f)
	{
		return;
	}
	// The scroll box itself only limits the offset when it is drawn.
	const float Offset = M_Widgets.List->GetScrollOffset();
	const float Wanted = FMath::Clamp(Offset + Distance, 0.f, M_Widgets.List->GetScrollOffsetOfEnd());
	if (Wanted != Offset)
	{
		M_Widgets.List->SetScrollOffset(Wanted);
	}
}

void UW_WorldBuilderTriggers::ShowDragMark()
{
	using namespace WorldBuilderTriggerDragScreenPrivate;
	if (not IsValid(M_Drag.Mark))
	{
		return;
	}
	const WorldBuilderTriggerDrag::FTarget& Target = M_Drag.Target;
	UCanvasPanelSlot* const MarkSlot = Cast<UCanvasPanelSlot>(M_Drag.Mark->Slot);
	if (Target.Place == WorldBuilderTriggerDrag::EPlace::None || not MarkSlot)
	{
		M_Drag.Mark->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	const FGeometry& List = M_Widgets.List->GetCachedGeometry();
	const FGeometry& Canvas = M_Canvas->GetCachedGeometry();
	const FVector2D View(List.GetLocalSize());
	const bool bIsWholeRow = Target.MarkHeight > 0.f;
	const double Height = bIsWholeRow ? Target.MarkHeight : LineWidth;
	// The same height is the end of a folder and the first place below it; only the left side tells them apart.
	const double Left = bIsWholeRow || Target.FolderId == INDEX_NONE ? 0.0 : ListFolderIndent;
	const double Wanted = Target.MarkTop - M_Widgets.List->GetScrollOffset() - (bIsWholeRow ? 0.0 : Height / 2.0);
	const double Top = FMath::Clamp(Wanted, 0.0, FMath::Max(View.Y - Height, 0.0));
	const FVector2D Corner = Canvas.AbsoluteToLocal(List.LocalToAbsolute(FVector2D(Left, Top)));
	const FVector2D End = Canvas.AbsoluteToLocal(List.LocalToAbsolute(FVector2D(View.X, Top + Height)));
	MarkSlot->SetPosition(Corner);
	MarkSlot->SetSize(End - Corner);
	M_Drag.Mark->SetBrush(MakeMarkBrush(bIsWholeRow));
	M_Drag.Mark->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UW_WorldBuilderTriggers::ReleaseDrag()
{
	// What the player saw last, not where the mouse is by now.
	const WorldBuilderTriggerDrag::FItem Item = M_Drag.Item;
	const WorldBuilderTriggerDrag::FTarget Target = M_Drag.Target;
	const bool bIsDrop = GetIsDragging() && Target.Place != WorldBuilderTriggerDrag::EPlace::None;
	StopDrag();
	if (bIsDrop)
	{
		RunNextTick([this, Item, Target] { DropItem(Item, Target); });
	}
}

void UW_WorldBuilderTriggers::StopDrag()
{
	if (IsValid(M_Drag.Plate))
	{
		M_Drag.Plate->RemoveFromParent();
	}
	if (IsValid(M_Drag.Mark))
	{
		M_Drag.Mark->RemoveFromParent();
	}
	M_Drag.Plate = nullptr;
	M_Drag.Mark = nullptr;
	M_Drag.Item = WorldBuilderTriggerDrag::FItem();
	M_Drag.Target = WorldBuilderTriggerDrag::FTarget();
	M_Drag.bHasBegun = false;
}
