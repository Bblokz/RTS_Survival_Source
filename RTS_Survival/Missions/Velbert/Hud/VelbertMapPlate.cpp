// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertMapPlate.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "Blueprint/WidgetTree.h"
#include "Components/ButtonSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "RTS_Survival/GameUI/SteelSkin/RTSSteelSkin.h"
#include "RTS_Survival/Missions/Velbert/Hud/VelbertHudLook.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderControls.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "VelbertMapPlate"

namespace VelbertMapPlatePrivate
{
	// Units of the 1920x1080 layout; the mission panel gives the plate about 332 of them.
	constexpr float BarHeight = 10.f;
	constexpr float DummyHeight = 14.f;
	constexpr float RowGap = 4.f;
	constexpr float BlockGap = 12.f;
	constexpr float CellGap = 3.f;
	constexpr float FullPercent = 100.f;
	constexpr int32 OutlineSize = 1;
	const FMargin ButtonPadding(4.f, 5.f, 4.f, 5.f);

	// One thin frame round everything: the glass of the mission cards fades out on a plate this tall.
	const FMargin PlatePadding(10.f, 9.f, 10.f, 11.f);
	const FLinearColor PlateFill(0.03f, 0.04f, 0.05f, 0.35f);
	const FLinearColor PlateRim(0.f, 0.9f, 1.f, 0.28f);

	// The colours of the other panels of the tactical map.
	const FLinearColor Clear(0.f, 0.f, 0.f, 0.f);
	const FLinearColor ButtonFill(0.03f, 0.04f, 0.05f, 0.75f);
	const FLinearColor ButtonHover(0.07f, 0.12f, 0.15f, 0.9f);
	const FLinearColor ButtonPressed(0.02f, 0.03f, 0.04f, 0.95f);
	const FLinearColor ButtonRim(0.f, 0.9f, 1.f, 0.18f);
	const FLinearColor ChosenFill(0.01f, 0.17f, 0.22f, 0.9f);
	const FLinearColor ChosenRim(0.f, 0.9f, 1.f, 0.85f);

	void SetVisibilityOnce(UWidget& Widget, const ESlateVisibility Wanted)
	{
		// Setting the same value again would still lay out the whole plate.
		if (Widget.GetVisibility() != Wanted)
		{
			Widget.SetVisibility(Wanted);
		}
	}

	/** Not for buttons: these must take the mouse themselves. */
	void ShowIf(UWidget& Widget, const bool bIsShown)
	{
		SetVisibilityOnce(Widget, bIsShown ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}

	void SetWords(UTextBlock& Text, const FText& Words, const FLinearColor& Colour)
	{
		Text.SetText(Words);
		Text.SetColorAndOpacity(FSlateColor(Colour));
		ShowIf(Text, not Words.IsEmpty());
	}

	FSlateBrush MakeDummyBrush(const EVelbertDummy Dummy)
	{
		const FLinearColor Fill = Dummy == EVelbertDummy::EmptyPlot ? Clear : VelbertHudLook::GetDummyColour(Dummy);
		FSlateBrush Brush = RTSSteel::RoundedBrush(Fill, ChosenRim);
		Brush.ImageSize = FVector2D(DummyHeight, DummyHeight);
		return Brush;
	}

	FButtonStyle MakeButtonStyle(const bool bIsOn)
	{
		const FSlateBrush Rest = bIsOn ? RTSSteel::RoundedBrush(ChosenFill, ChosenRim) : RTSSteel::RoundedBrush(ButtonFill, ButtonRim);
		FButtonStyle Style = RTSSteel::ButtonLook(Rest, RTSSteel::RoundedBrush(ButtonHover, ChosenRim),
		                                          RTSSteel::RoundedBrush(ButtonPressed, ChosenRim));
		Style.SetDisabled(RTSSteel::RoundedBrush(Clear, ButtonRim));
		return Style;
	}

	void ReadWords(const UWidget* const Widget, FString& Words)
	{
		if (not IsValid(Widget) || Widget->GetVisibility() == ESlateVisibility::Collapsed)
		{
			return;
		}
		if (const UTextBlock* const Text = Cast<UTextBlock>(Widget))
		{
			Words += Text->GetText().ToString() + TEXT("|");
		}
		if (const UProgressBar* const Bar = Cast<UProgressBar>(Widget))
		{
			Words += FString::Printf(TEXT("%.0f%%|"), Bar->GetPercent() * FullPercent);
		}
		const UPanelWidget* const Panel = Cast<UPanelWidget>(Widget);
		for (int32 Index = 0; Panel != nullptr && Index < Panel->GetChildrenCount(); ++Index)
		{
			ReadWords(Panel->GetChildAt(Index), Words);
		}
	}

	bool GetIsOnPlate(const UWidget& Widget)
	{
		for (const UWidget* Each = &Widget; Each != nullptr; Each = Each->GetParent())
		{
			if (Each->GetVisibility() == ESlateVisibility::Collapsed)
			{
				return false;
			}
		}
		return true;
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Building
// ---------------------------------------------------------------------------------------------------------------------

void UVelbertMapPlate::NativeOnInitialized()
{
	using namespace VelbertMapPlatePrivate;
	Super::NativeOnInitialized();
	UOverlay* const Layers = WidgetTree->ConstructWidget<UOverlay>();
	WidgetTree->RootWidget = Layers;
	BuildFrame(*Layers);
	UVerticalBox* const Column = WidgetTree->ConstructWidget<UVerticalBox>();
	UOverlaySlot* const ColumnSlot = Layers->AddChildToOverlay(Column);
	ColumnSlot->SetHorizontalAlignment(HAlign_Fill);
	ColumnSlot->SetPadding(PlatePadding);

	M_Buttons.SetNum(static_cast<int32>(EVelbertPlateButton::Count));
	BuildEnd(*Column);
	BuildWorkshop(*Column);
	BuildLie(*Column);
	BuildFlight(*Column);
	BuildBridge(*Column);
	// The mission has not told anything yet.
	SetVisibility(ESlateVisibility::Collapsed);
}

void UVelbertMapPlate::BuildFrame(UPanelWidget& Layers) const
{
	using namespace VelbertMapPlatePrivate;
	UImage* const Pane = WidgetTree->ConstructWidget<UImage>();
	Pane->SetBrush(RTSSteel::RoundedBrush(PlateFill, PlateRim));
	Pane->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UOverlaySlot* const PaneSlot = Cast<UOverlaySlot>(Layers.AddChild(Pane)))
	{
		PaneSlot->SetHorizontalAlignment(HAlign_Fill);
		PaneSlot->SetVerticalAlignment(VAlign_Fill);
	}
}

void UVelbertMapPlate::BuildEnd(UPanelWidget& Column)
{
	M_EndBox = AddBlock(Column);
	M_EndLine = AddLine(*M_EndBox, VelbertHudLook::TextSize, 0.f);
	M_EndNote = AddNote(*M_EndBox);
}

void UVelbertMapPlate::BuildWorkshop(UPanelWidget& Column)
{
	using namespace VelbertMapPlatePrivate;
	UVerticalBox* const Block = AddBlock(Column);
	M_WorkshopLine = AddLine(*Block, VelbertHudLook::TextSize, 0.f);
	M_WorkshopLine.Left->SetText(VelbertHudModel::GetPlaceName(EVelbertPlace::Workshop));
	M_MillsLine = AddLine(*Block, VelbertHudLook::SmallSize, 0.f);
	M_MillsLine.Left->SetText(LOCTEXT("Mills", "Mills standing"));
	BuildRepair(*Block);
	AddButton(*Block, EVelbertPlateButton::Blackout);
	M_BlackoutNote = AddNote(*Block);
	M_NoPanelNote = MakeText(VelbertHudLook::TextSize, VelbertHudLook::LampYellow);
	M_NoPanelNote->SetText(LOCTEXT("TakeBunker", "Take the control bunker"));
	AddSpaced(*Block, *M_NoPanelNote, RowGap);
}

void UVelbertMapPlate::BuildRepair(UPanelWidget& Block)
{
	using namespace VelbertMapPlatePrivate;
	M_RepairBox = WidgetTree->ConstructWidget<UVerticalBox>();
	AddSpaced(Block, *M_RepairBox, RowGap);
	M_RepairLine = AddLine(*M_RepairBox, VelbertHudLook::SmallSize, 0.f);
	UProgressBar* Bar = nullptr;
	AddSpaced(*M_RepairBox, *VelbertHudLook::MakeBar(*WidgetTree, BarHeight, Bar), 0.f);
	M_RepairBar = Bar;
	M_RepairNote = AddNote(*M_RepairBox);
}

void UVelbertMapPlate::BuildLie(UPanelWidget& Column)
{
	using namespace VelbertMapPlatePrivate;
	M_LieBox = AddBlock(Column);
	M_LieLine = AddLine(*M_LieBox, VelbertHudLook::TextSize, 0.f);
	BuildDummies(*M_LieBox);
	M_ConvictionLine = AddLine(*M_LieBox, VelbertHudLook::SmallSize, RowGap);
	M_ConvictionLine.Left->SetText(LOCTEXT("Conviction", "Shield is convinced"));
	UProgressBar* Bar = nullptr;
	AddSpaced(*M_LieBox, *VelbertHudLook::MakeBar(*WidgetTree, BarHeight, Bar), 0.f);
	M_ConvictionBar = Bar;
	M_ConvictionBar->SetFillColorAndOpacity(VelbertHudLook::SafeBlue);
	M_RingLine = AddLine(*M_LieBox, VelbertHudLook::SmallSize, RowGap);
	M_RingLine.Left->SetText(LOCTEXT("Ring", "In the ring"));
	AddButton(*M_LieBox, EVelbertPlateButton::SwitchLie);
	AddButton(*M_LieBox, EVelbertPlateButton::RaiseDummy);
	M_DummyPrice = AddNote(*M_LieBox);
	M_RaiseNote = AddNote(*M_LieBox);
	AddButton(*M_LieBox, EVelbertPlateButton::Basket);
}

void UVelbertMapPlate::BuildDummies(UPanelWidget& Block)
{
	using namespace VelbertMapPlatePrivate;
	UHorizontalBox* const Cells = WidgetTree->ConstructWidget<UHorizontalBox>();
	M_Dummies.SetNum(FVelbertLieState::DummyCount);
	for (FVelbertDummyWidgets& Dummy : M_Dummies)
	{
		UVerticalBox* const Cell = WidgetTree->ConstructWidget<UVerticalBox>();
		Dummy.Mark = WidgetTree->ConstructWidget<UImage>();
		Dummy.Mark->SetBrush(MakeDummyBrush(EVelbertDummy::EmptyPlot));
		Cell->AddChildToVerticalBox(Dummy.Mark)->SetHorizontalAlignment(HAlign_Fill);
		constexpr bool bIsBold = false;
		Dummy.State = MakeText(VelbertHudLook::SmallSize, VelbertHudLook::TitleColour, bIsBold);
		Cell->AddChildToVerticalBox(Dummy.State)->SetHorizontalAlignment(HAlign_Center);
		UHorizontalBoxSlot* const CellSlot = Cells->AddChildToHorizontalBox(Cell);
		CellSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		CellSlot->SetPadding(FMargin(CellGap, 0.f));
	}
	AddSpaced(Block, *Cells, RowGap);
}

void UVelbertMapPlate::BuildFlight(UPanelWidget& Column)
{
	M_FlightBox = AddBlock(Column);
	M_FlightLine = AddLine(*M_FlightBox, VelbertHudLook::TextSize, 0.f);
	M_CourseNote = AddNote(*M_FlightBox);
	M_ForecastNote = AddNote(*M_FlightBox);
	UVerticalBox* const SalvoBlock = AddBlock(Column);
	M_SalvoLine = AddLine(*SalvoBlock, VelbertHudLook::SmallSize, 0.f);
	// Hidden with its gap.
	M_SalvoLine.Line = SalvoBlock;
}

void UVelbertMapPlate::BuildBridge(UPanelWidget& Column)
{
	M_BridgeBox = AddBlock(Column);
	AddButton(*M_BridgeBox, EVelbertPlateButton::MendBridge);
	M_BridgePrice = AddNote(*M_BridgeBox);
	M_BridgeNote = AddNote(*M_BridgeBox);
}

UTextBlock* UVelbertMapPlate::MakeText(const int32 Size, const FLinearColor& Colour, const bool bIsBold) const
{
	UTextBlock* const Text = WidgetTree->ConstructWidget<UTextBlock>();
	Text->SetFont(FCoreStyle::GetDefaultFontStyle(bIsBold ? TEXT("Bold") : TEXT("Regular"), Size,
	                                              FFontOutlineSettings(VelbertMapPlatePrivate::OutlineSize)));
	Text->SetColorAndOpacity(FSlateColor(Colour));
	Text->SetVisibility(ESlateVisibility::HitTestInvisible);
	return Text;
}

UTextBlock* UVelbertMapPlate::AddNote(UPanelWidget& Block) const
{
	constexpr bool bIsBold = false;
	UTextBlock* const Note = MakeText(VelbertHudLook::SmallSize, VelbertHudLook::NoteColour, bIsBold);
	Note->SetAutoWrapText(true);
	AddSpaced(Block, *Note, 0.f);
	return Note;
}

FVelbertPlateLine UVelbertMapPlate::AddLine(UPanelWidget& Block, const int32 Size, const float GapAbove) const
{
	FVelbertPlateLine Line;
	UHorizontalBox* const Box = WidgetTree->ConstructWidget<UHorizontalBox>();
	Line.Line = Box;
	Line.Left = MakeText(Size, VelbertHudLook::TitleColour);
	UHorizontalBoxSlot* const LeftSlot = Box->AddChildToHorizontalBox(Line.Left);
	LeftSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	LeftSlot->SetVerticalAlignment(VAlign_Center);
	Line.Right = MakeText(VelbertHudLook::SmallSize, VelbertHudLook::TitleColour);
	Box->AddChildToHorizontalBox(Line.Right)->SetVerticalAlignment(VAlign_Center);
	AddSpaced(Block, *Box, GapAbove);
	return Line;
}

UVerticalBox* UVelbertMapPlate::AddBlock(UPanelWidget& Column) const
{
	UVerticalBox* const Block = WidgetTree->ConstructWidget<UVerticalBox>();
	// The gap belongs to the block, so a hidden one leaves none.
	if (UVerticalBoxSlot* const BlockSlot = Cast<UVerticalBoxSlot>(Column.AddChild(Block)))
	{
		BlockSlot->SetPadding(FMargin(0.f, 0.f, 0.f, VelbertMapPlatePrivate::BlockGap));
		BlockSlot->SetHorizontalAlignment(HAlign_Fill);
	}
	return Block;
}

void UVelbertMapPlate::AddSpaced(UPanelWidget& Column, UWidget& Widget, const float GapAbove) const
{
	if (UVerticalBoxSlot* const WidgetSlot = Cast<UVerticalBoxSlot>(Column.AddChild(&Widget)))
	{
		WidgetSlot->SetPadding(FMargin(0.f, GapAbove, 0.f, 0.f));
		WidgetSlot->SetHorizontalAlignment(HAlign_Fill);
	}
}

void UVelbertMapPlate::AddButton(UPanelWidget& Block, const EVelbertPlateButton Button)
{
	using namespace VelbertMapPlatePrivate;
	FVelbertPlateButtonWidgets& Widgets = M_Buttons[static_cast<int32>(Button)];
	Widgets.Button = WidgetTree->ConstructWidget<UWorldBuilderButton>();
	Widgets.Label = MakeText(VelbertHudLook::SmallSize, VelbertHudLook::TitleColour);
	Widgets.Button->SetContent(Widgets.Label);
	if (UButtonSlot* const LabelSlot = Cast<UButtonSlot>(Widgets.Label->Slot))
	{
		LabelSlot->SetPadding(ButtonPadding);
		LabelSlot->SetHorizontalAlignment(HAlign_Center);
		LabelSlot->SetVerticalAlignment(VAlign_Center);
	}
	Widgets.Button->InitAction([WeakThis = TWeakObjectPtr<UVelbertMapPlate>(this), Button]()
	{
		if (WeakThis.IsValid() && WeakThis->M_Press)
		{
			WeakThis->M_Press(Button);
		}
	});
	AddSpaced(Block, *Widgets.Button, RowGap);
}

// ---------------------------------------------------------------------------------------------------------------------
// Showing
// ---------------------------------------------------------------------------------------------------------------------

bool UVelbertMapPlate::GetIsValidPlate() const
{
	// Everything is built together; the bridge comes last.
	if (IsValid(M_BridgeNote))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_BridgeNote"), TEXT("GetIsValidPlate"), this);
	return false;
}

void UVelbertMapPlate::Show(const FVelbertHudModel& Model)
{
	using namespace VelbertMapPlatePrivate;
	if ((M_Shown.IsSet() && M_Shown.GetValue() == Model) || not GetIsValidPlate())
	{
		return;
	}
	M_Shown = Model;
	ShowIf(*this, Model.bIsShown);
	if (not Model.bIsShown)
	{
		return;
	}
	ShowEnd(Model);
	ShowWorkshop(Model.Workshop);
	ShowRepair(Model.Repair);
	ShowIf(*M_NoPanelNote, not Model.bHasPanel);
	ShowLie(Model.Lie);
	ShowFlight(Model.Flight);
	ShowSalvo(Model.Salvo);
	ShowBridge(Model.Bridge);
}

void UVelbertMapPlate::ShowEnd(const FVelbertHudModel& Model)
{
	using namespace VelbertMapPlatePrivate;
	const FVelbertEndRow& Row = Model.End;
	const bool bIsColumn = Row.Part == EVelbertEndPart::ColumnComes || Row.Part == EVelbertEndPart::ColumnHere;
	const bool bIsBad = (bIsColumn && not Model.Workshop.bIsDark) || Row.Clues > 0;
	ShowIf(*M_EndBox, Row.Part != EVelbertEndPart::None);
	M_EndLine.Left->SetText(VelbertHudModel::GetEndTitle(Row));
	M_EndLine.Right->SetText(VelbertHudModel::GetEndValue(Row));
	M_EndLine.Right->SetColorAndOpacity(FSlateColor(Row.Clues > 0 ? VelbertHudLook::AlarmRed : VelbertHudLook::TitleColour));
	SetWords(*M_EndNote, VelbertHudModel::GetEndNote(Row, Model.Workshop.bIsDark), bIsBad ? VelbertHudLook::AlarmRed : VelbertHudLook::NoteColour);
}

void UVelbertMapPlate::ShowWorkshop(const FVelbertWorkshopRow& Row)
{
	M_WorkshopLine.Right->SetText(VelbertHudModel::GetGlowText(not Row.bIsDark, Row.Glow));
	M_WorkshopLine.Right->SetColorAndOpacity(FSlateColor(Row.bIsDark ? VelbertHudLook::SafeBlue : VelbertHudLook::LampYellow));
	const bool bIsAnyLost = Row.MillsStanding < FVelbertState::MillCount;
	M_MillsLine.Right->SetText(FText::Format(LOCTEXT("MillsLeft", "{0}/{1}"), Row.MillsStanding, FVelbertState::MillCount));
	M_MillsLine.Right->SetColorAndOpacity(FSlateColor(bIsAnyLost ? VelbertHudLook::AlarmRed : VelbertHudLook::TitleColour));
	constexpr bool bCanPress = true;
	ShowButton(EVelbertPlateButton::Blackout, Row.bWantsDark ? LOCTEXT("LightUp", "End the blackout") : LOCTEXT("GoDark", "Black out the workshop"),
	           bCanPress, Row.bWantsDark);
	VelbertMapPlatePrivate::SetWords(*M_BlackoutNote, VelbertHudModel::GetBlackoutNote(Row),
	                                 Row.bIsDark ? VelbertHudLook::LampYellow : VelbertHudLook::NoteColour);
}

void UVelbertMapPlate::ShowRepair(const FVelbertRepairRow& Row)
{
	using namespace VelbertMapPlatePrivate;
	ShowIf(*M_RepairBox, Row.bIsShown);
	if (not Row.bIsShown)
	{
		return;
	}
	const bool bIsPaused = Row.Pause != EVelbertRepairPause::None;
	M_RepairLine.Left->SetText(VelbertHudModel::GetRepairTitle(Row));
	M_RepairLine.Right->SetText(VelbertHudModel::GetRepairCount(Row));
	M_RepairBar->SetPercent(Row.Percent / FullPercent);
	M_RepairBar->SetFillColorAndOpacity(bIsPaused ? VelbertHudLook::DeadGrey : VelbertHudLook::LampYellow);
	SetWords(*M_RepairNote, VelbertHudModel::GetRepairNote(Row), VelbertHudLook::LampYellow);
}

void UVelbertMapPlate::ShowLie(const FVelbertLieRow& Row)
{
	using namespace VelbertMapPlatePrivate;
	ShowIf(*M_LieBox, Row.GetIsShown());
	if (not Row.GetIsShown())
	{
		return;
	}
	M_LieLine.Left->SetText(VelbertHudModel::GetPlaceName(FVelbertState::GetPlaceOfLie(Row.Lie)));
	M_LieLine.Right->SetText(VelbertHudModel::GetGlowText(Row.bIsLit, Row.Glow));
	M_LieLine.Right->SetColorAndOpacity(FSlateColor(Row.bIsLit ? VelbertHudLook::LampYellow : VelbertHudLook::NoteColour));
	ShowDummies(Row);
	M_ConvictionLine.Right->SetText(FText::Format(LOCTEXT("Percent", "{0} %"), Row.ConvictionPercent));
	M_ConvictionBar->SetPercent(Row.ConvictionPercent / FullPercent);
	M_RingLine.Right->SetText(VelbertHudModel::GetRingText(Row.Ring));
	M_RingLine.Right->SetColorAndOpacity(FSlateColor(VelbertHudLook::GetRingColour(Row.Ring)));
	ShowButton(EVelbertPlateButton::SwitchLie, Row.bIsLit ? LOCTEXT("LieOff", "Switch the lie off") : LOCTEXT("LieOn", "Switch the lie on"),
	           Row.bCanSwitch, Row.bIsLit);
	const bool bCanRaise = Row.bHasEmptyPlot && Row.RaiseRefusal == EVelbertRefusal::None;
	ShowButton(EVelbertPlateButton::RaiseDummy, LOCTEXT("Raise", "Raise dummy"), bCanRaise);
	SetWords(*M_DummyPrice, Row.bHasEmptyPlot ? VelbertHudModel::GetPriceText(Row.DummyPrice) : FText(), VelbertHudLook::NoteColour);
	SetWords(*M_RaiseNote, VelbertHudModel::GetRaiseNote(Row), Row.bHasEmptyPlot ? VelbertHudLook::AlarmRed : VelbertHudLook::NoteColour);
	if (not Row.bHasBasket)
	{
		HideButton(EVelbertPlateButton::Basket);
		return;
	}
	constexpr bool bCanPress = true;
	ShowButton(EVelbertPlateButton::Basket, Row.bIsBasketLit ? LOCTEXT("BasketOut", "Put it out") : LOCTEXT("BasketLight", "Light the fire basket"),
	           bCanPress, Row.bIsBasketLit);
}

void UVelbertMapPlate::ShowDummies(const FVelbertLieRow& Row)
{
	for (int32 Index = 0; Index < FMath::Min(Row.Dummies.Num(), M_Dummies.Num()); ++Index)
	{
		const EVelbertDummy Dummy = Row.Dummies[Index];
		M_Dummies[Index].Mark->SetBrush(VelbertMapPlatePrivate::MakeDummyBrush(Dummy));
		M_Dummies[Index].State->SetText(VelbertHudModel::GetDummyText(Dummy));
	}
}

void UVelbertMapPlate::ShowFlight(const FVelbertFlightRow& Row)
{
	using namespace VelbertMapPlatePrivate;
	ShowIf(*M_FlightBox, Row.bIsShown);
	if (not Row.bIsShown)
	{
		return;
	}
	M_FlightLine.Left->SetText(Row.bIsFlying ? LOCTEXT("PlaneHere", "Plane over the valley") : LOCTEXT("NextPlane", "Next plane"));
	M_FlightLine.Right->SetText(Row.bIsFlying ? FText() : VelbertHudModel::GetTimeText(Row.Seconds));
	SetWords(*M_CourseNote, VelbertHudModel::GetCourseText(Row), VelbertHudLook::NoteColour);
	const bool bIsWorkshop = Row.Target == EVelbertPlace::Workshop;
	SetWords(*M_ForecastNote, VelbertHudModel::GetForecastText(Row), VelbertHudLook::GetForecastColour(Row.Forecast, bIsWorkshop));
}

void UVelbertMapPlate::ShowSalvo(const FVelbertSalvoRow& Row)
{
	VelbertMapPlatePrivate::ShowIf(*M_SalvoLine.Line, Row.bIsShown);
	const FLinearColor& Colour = Row.Target == EVelbertPlace::None ? VelbertHudLook::TitleColour : VelbertHudLook::AlarmRed;
	M_SalvoLine.Left->SetText(VelbertHudModel::GetSalvoTitle(Row));
	M_SalvoLine.Left->SetColorAndOpacity(FSlateColor(Colour));
	M_SalvoLine.Right->SetText(VelbertHudModel::GetSalvoValue(Row));
	M_SalvoLine.Right->SetColorAndOpacity(FSlateColor(Colour));
}

void UVelbertMapPlate::ShowBridge(const FVelbertBridgeRow& Row)
{
	using namespace VelbertMapPlatePrivate;
	ShowIf(*M_BridgeBox, Row.bIsShown);
	if (not Row.bIsShown)
	{
		return;
	}
	ShowButton(EVelbertPlateButton::MendBridge, LOCTEXT("Mend", "Mend the bridge"), Row.Refusal == EVelbertRefusal::None);
	SetWords(*M_BridgePrice, VelbertHudModel::GetPriceText(Row.Price), VelbertHudLook::NoteColour);
	SetWords(*M_BridgeNote, VelbertHudModel::GetRefusalText(Row.Refusal), VelbertHudLook::AlarmRed);
}

void UVelbertMapPlate::ShowButton(const EVelbertPlateButton Button, const FText& Label, const bool bCanPress, const bool bIsOn)
{
	using namespace VelbertMapPlatePrivate;
	const FVelbertPlateButtonWidgets& Widgets = M_Buttons[static_cast<int32>(Button)];
	SetVisibilityOnce(*Widgets.Button, ESlateVisibility::Visible);
	Widgets.Button->SetIsEnabled(bCanPress);
	Widgets.Button->SetStyle(MakeButtonStyle(bIsOn));
	Widgets.Label->SetText(Label);
	Widgets.Label->SetColorAndOpacity(FSlateColor(bCanPress ? VelbertHudLook::TitleColour : VelbertHudLook::DeadGrey));
}

void UVelbertMapPlate::HideButton(const EVelbertPlateButton Button)
{
	using namespace VelbertMapPlatePrivate;
	SetVisibilityOnce(*M_Buttons[static_cast<int32>(Button)].Button, ESlateVisibility::Collapsed);
}

// ---------------------------------------------------------------------------------------------------------------------
// For the tests
// ---------------------------------------------------------------------------------------------------------------------

FString UVelbertMapPlate::ReadAloud() const
{
	FString Words;
	if (GetVisibility() != ESlateVisibility::Collapsed)
	{
		VelbertMapPlatePrivate::ReadWords(WidgetTree->RootWidget, Words);
	}
	return Words;
}

UButton* UVelbertMapPlate::FindButton(const EVelbertPlateButton Button) const
{
	const int32 Index = static_cast<int32>(Button);
	UWorldBuilderButton* const Found = M_Buttons.IsValidIndex(Index) ? M_Buttons[Index].Button.Get() : nullptr;
	const bool bCanPress = GetVisibility() != ESlateVisibility::Collapsed && IsValid(Found) && Found->GetIsEnabled()
		&& VelbertMapPlatePrivate::GetIsOnPlate(*Found);
	return bCanPress ? Found : nullptr;
}

#undef LOCTEXT_NAMESPACE
