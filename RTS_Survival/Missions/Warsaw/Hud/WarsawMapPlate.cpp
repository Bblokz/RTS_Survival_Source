// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawMapPlate.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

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
#include "RTS_Survival/Missions/Warsaw/Hud/WarsawHudLook.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderControls.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "WarsawMapPlate"

namespace WarsawMapPlatePrivate
{
	// Units of the 1920x1080 layout; the mission panel gives the plate about 332 of them.
	constexpr float FoodHeight = 10.f;
	constexpr float VaultHeight = 16.f;
	constexpr float SiloHeight = 14.f;
	constexpr float RowGap = 4.f;
	constexpr float BlockGap = 12.f;
	constexpr float CellGap = 3.f;
	constexpr float FullPercent = 100.f;
	constexpr int32 OutlineSize = 1;
	// "Old Town" and "Brewery" are longer than "Power".
	constexpr float ButtonWeights[FWarsawState::PocketCount] = {1.1f, 0.9f, 1.2f};
	// Before the hunger nothing on the plate needs a decision.
	constexpr float CalmOpacity = 0.75f;
	constexpr float FallenOpacity = 0.55f;
	const FMargin RowPadding(4.f, 3.f, 4.f, 3.f);
	const FMargin ButtonPadding(4.f, 5.f, 4.f, 5.f);

	// One thin frame round everything: the glass of the mission cards fades out on a plate this tall.
	const FMargin PlatePadding(10.f, 9.f, 10.f, 11.f);
	const FMargin FoodWordPadding(0.f, 0.f, 7.f, 0.f);
	const FLinearColor PlateFill(0.03f, 0.04f, 0.05f, 0.35f);
	const FLinearColor PlateRim(0.f, 0.9f, 1.f, 0.28f);

	// The colours of the other panels of the tactical map.
	const FLinearColor TitleColour(0.86f, 0.93f, 0.96f);
	const FLinearColor NoteColour(0.68f, 0.75f, 0.79f);
	const FLinearColor Clear(0.f, 0.f, 0.f, 0.f);
	const FLinearColor ButtonFill(0.03f, 0.04f, 0.05f, 0.75f);
	const FLinearColor ButtonHover(0.07f, 0.12f, 0.15f, 0.9f);
	const FLinearColor ButtonPressed(0.02f, 0.03f, 0.04f, 0.95f);
	const FLinearColor ButtonRim(0.f, 0.9f, 1.f, 0.18f);
	const FLinearColor ChosenFill(0.01f, 0.17f, 0.22f, 0.9f);
	const FLinearColor ChosenRim(0.f, 0.9f, 1.f, 0.85f);

	void ShowIf(UWidget& Widget, const bool bIsShown)
	{
		// Setting the same value again would still lay out the whole plate.
		const ESlateVisibility Wanted = bIsShown ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed;
		if (Widget.GetVisibility() != Wanted)
		{
			Widget.SetVisibility(Wanted);
		}
	}

	FSlateBrush MakeSiloBrush(const int32 SiloState)
	{
		constexpr int32 Whole = 0;
		constexpr int32 Burning = 1;
		const FLinearColor Ash(0.05f, 0.05f, 0.05f);
		const FLinearColor Standing = SiloState == Whole ? WarsawHudLook::Wheat : Ash;
		FSlateBrush Brush =
			RTSSteel::RoundedBrush(SiloState == Burning ? WarsawHudLook::AlarmRed : Standing, ButtonRim);
		Brush.ImageSize = FVector2D(SiloHeight, SiloHeight);
		return Brush;
	}

	/** The row looks like part of the plate until the mouse finds it. */
	FButtonStyle MakeRowStyle()
	{
		return RTSSteel::ButtonLook(RTSSteel::RoundedBrush(Clear, Clear), RTSSteel::RoundedBrush(ButtonHover, ButtonRim),
		                            RTSSteel::RoundedBrush(ButtonPressed, ButtonRim));
	}

	FButtonStyle MakeTruckStyle(const bool bIsChosen)
	{
		const FSlateBrush Rest = bIsChosen ? RTSSteel::RoundedBrush(ChosenFill, ChosenRim)
			: RTSSteel::RoundedBrush(ButtonFill, ButtonRim);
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
}

// ---------------------------------------------------------------------------------------------------------------------
// Building
// ---------------------------------------------------------------------------------------------------------------------

void UWarsawMapPlate::NativeOnInitialized()
{
	using namespace WarsawMapPlatePrivate;
	Super::NativeOnInitialized();
	UOverlay* const Layers = WidgetTree->ConstructWidget<UOverlay>();
	WidgetTree->RootWidget = Layers;
	BuildFrame(*Layers);
	UVerticalBox* const Column = WidgetTree->ConstructWidget<UVerticalBox>();
	UOverlaySlot* const ColumnSlot = Layers->AddChildToOverlay(Column);
	ColumnSlot->SetHorizontalAlignment(HAlign_Fill);
	ColumnSlot->SetPadding(PlatePadding);

	M_PocketBox = WidgetTree->ConstructWidget<UVerticalBox>();
	Column->AddChildToVerticalBox(M_PocketBox);
	for (int32 Index = 0; Index < FWarsawState::PocketCount; ++Index)
	{
		BuildPocket(Index);
	}
	BuildVault(*Column);
	M_ConvoyLine = MakeLine(M_ConvoyText, M_ConvoysLeft, WarsawHudLook::SmallSize);
	M_ConvoysLeft->SetColorAndOpacity(FSlateColor(NoteColour));
	AddSpaced(*Column, *M_ConvoyLine, BlockGap);
	M_DivisionLine = MakeLine(M_DivisionText, M_DivisionTime, WarsawHudLook::SmallSize);
	M_DivisionText->SetText(LOCTEXT("LateDivision", "Division reaches Praga"));
	M_DivisionText->SetColorAndOpacity(FSlateColor(WarsawHudLook::AlarmRed));
	M_DivisionTime->SetColorAndOpacity(FSlateColor(WarsawHudLook::AlarmRed));
	AddSpaced(*Column, *M_DivisionLine, RowGap);
	// Last, so that the rows above stay where they are when a truck comes or goes.
	M_TruckBox = WidgetTree->ConstructWidget<UVerticalBox>();
	Column->AddChildToVerticalBox(M_TruckBox);
	// The mission has not told anything yet.
	SetVisibility(ESlateVisibility::Collapsed);
}

void UWarsawMapPlate::BuildFrame(UPanelWidget& Layers) const
{
	using namespace WarsawMapPlatePrivate;
	UImage* const Pane = WidgetTree->ConstructWidget<UImage>();
	Pane->SetBrush(RTSSteel::RoundedBrush(PlateFill, PlateRim));
	Pane->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UOverlaySlot* const PaneSlot = Cast<UOverlaySlot>(Layers.AddChild(Pane)))
	{
		PaneSlot->SetHorizontalAlignment(HAlign_Fill);
		PaneSlot->SetVerticalAlignment(VAlign_Fill);
	}
}

UTextBlock* UWarsawMapPlate::MakeText(const int32 Size, const FLinearColor& Colour, const bool bIsBold) const
{
	UTextBlock* const Text = WidgetTree->ConstructWidget<UTextBlock>();
	Text->SetFont(FCoreStyle::GetDefaultFontStyle(bIsBold ? TEXT("Bold") : TEXT("Regular"), Size,
	                                              FFontOutlineSettings(WarsawMapPlatePrivate::OutlineSize)));
	Text->SetColorAndOpacity(FSlateColor(Colour));
	Text->SetVisibility(ESlateVisibility::HitTestInvisible);
	return Text;
}

UWidget* UWarsawMapPlate::MakeLine(TObjectPtr<UTextBlock>& OutLeft, TObjectPtr<UTextBlock>& OutRight,
                                   const int32 Size) const
{
	using namespace WarsawMapPlatePrivate;
	UHorizontalBox* const Line = WidgetTree->ConstructWidget<UHorizontalBox>();
	OutLeft = MakeText(Size, TitleColour);
	UHorizontalBoxSlot* const LeftSlot = Line->AddChildToHorizontalBox(OutLeft);
	LeftSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	LeftSlot->SetVerticalAlignment(VAlign_Center);
	OutRight = MakeText(WarsawHudLook::SmallSize, TitleColour);
	Line->AddChildToHorizontalBox(OutRight)->SetVerticalAlignment(VAlign_Center);
	return Line;
}

void UWarsawMapPlate::AddSpaced(UPanelWidget& Column, UWidget& Widget, const float GapAbove) const
{
	if (UVerticalBoxSlot* const WidgetSlot = Cast<UVerticalBoxSlot>(Column.AddChild(&Widget)))
	{
		WidgetSlot->SetPadding(FMargin(0.f, GapAbove, 0.f, 0.f));
		WidgetSlot->SetHorizontalAlignment(HAlign_Fill);
	}
}

void UWarsawMapPlate::BuildPocket(const int32 Index)
{
	using namespace WarsawMapPlatePrivate;
	FWarsawPocketWidgets& Widgets = M_Pockets[Index];
	const EWarsawPocket Pocket = static_cast<EWarsawPocket>(Index);
	UVerticalBox* const Lines = WidgetTree->ConstructWidget<UVerticalBox>();
	Lines->AddChildToVerticalBox(MakeLine(Widgets.Name, Widgets.Progress, WarsawHudLook::TextSize));
	Widgets.Name->SetText(WarsawHudModel::GetPocketName(Pocket));
	UProgressBar* Food = nullptr;
	constexpr bool bIsBold = false;
	UHorizontalBox* const FoodLine = WidgetTree->ConstructWidget<UHorizontalBox>();
	UTextBlock* const FoodWord = MakeText(WarsawHudLook::SmallSize, NoteColour, bIsBold);
	FoodWord->SetText(LOCTEXT("Food", "Food"));
	UHorizontalBoxSlot* const WordSlot = FoodLine->AddChildToHorizontalBox(FoodWord);
	WordSlot->SetPadding(FoodWordPadding);
	WordSlot->SetVerticalAlignment(VAlign_Center);
	UHorizontalBoxSlot* const BarSlot =
		FoodLine->AddChildToHorizontalBox(WarsawHudLook::MakeBar(*WidgetTree, FoodHeight, Food));
	BarSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	BarSlot->SetVerticalAlignment(VAlign_Center);
	Lines->AddChildToVerticalBox(FoodLine);
	Widgets.Food = Food;
	Widgets.Note = MakeText(WarsawHudLook::SmallSize, NoteColour, bIsBold);
	Lines->AddChildToVerticalBox(Widgets.Note);

	UWorldBuilderButton* const Row = WidgetTree->ConstructWidget<UWorldBuilderButton>();
	Row->SetStyle(MakeRowStyle());
	Row->SetContent(Lines);
	if (UButtonSlot* const LinesSlot = Cast<UButtonSlot>(Lines->Slot))
	{
		LinesSlot->SetPadding(RowPadding);
		LinesSlot->SetHorizontalAlignment(HAlign_Fill);
	}
	Row->InitAction([WeakThis = TWeakObjectPtr<UWarsawMapPlate>(this), Pocket]()
	{
		if (WeakThis.IsValid() && WeakThis->M_Actions.Look)
		{
			WeakThis->M_Actions.Look(Pocket);
		}
	});
	AddSpaced(*M_PocketBox, *Row, Index == 0 ? 0.f : RowGap);
}

void UWarsawMapPlate::BuildTruck()
{
	using namespace WarsawMapPlatePrivate;
	const int32 RowIndex = M_Trucks.Num();
	FWarsawTruckWidgets& Widgets = M_Trucks.AddDefaulted_GetRef();
	UVerticalBox* const Lines = WidgetTree->ConstructWidget<UVerticalBox>();
	Lines->AddChildToVerticalBox(MakeLine(Widgets.Name, Widgets.State, WarsawHudLook::TextSize));
	UHorizontalBox* const Buttons = WidgetTree->ConstructWidget<UHorizontalBox>();
	for (int32 PocketIndex = 0; PocketIndex < FWarsawState::PocketCount; ++PocketIndex)
	{
		FSlateChildSize Width(ESlateSizeRule::Fill);
		Width.Value = ButtonWeights[PocketIndex];
		UHorizontalBoxSlot* const ButtonSlot =
			Buttons->AddChildToHorizontalBox(BuildTruckButton(Widgets, RowIndex, PocketIndex));
		ButtonSlot->SetSize(Width);
		ButtonSlot->SetPadding(FMargin(PocketIndex == 0 ? 0.f : CellGap, 0.f, 0.f, 0.f));
	}
	AddSpaced(*Lines, *Buttons, RowGap);
	Widgets.Row = Lines;
	AddSpaced(*M_TruckBox, *Lines, BlockGap);
}

UWidget* UWarsawMapPlate::BuildTruckButton(FWarsawTruckWidgets& Widgets, const int32 RowIndex,
                                           const int32 PocketIndex) const
{
	using namespace WarsawMapPlatePrivate;
	const EWarsawPocket Pocket = static_cast<EWarsawPocket>(PocketIndex);
	UWorldBuilderButton* const Button = WidgetTree->ConstructWidget<UWorldBuilderButton>();
	UTextBlock* const Label = MakeText(WarsawHudLook::SmallSize, TitleColour);
	Label->SetText(WarsawHudModel::GetShortPocketName(Pocket));
	Button->SetContent(Label);
	if (UButtonSlot* const LabelSlot = Cast<UButtonSlot>(Label->Slot))
	{
		LabelSlot->SetPadding(ButtonPadding);
		LabelSlot->SetHorizontalAlignment(HAlign_Center);
		LabelSlot->SetVerticalAlignment(VAlign_Center);
	}
	Button->InitAction([WeakThis = TWeakObjectPtr<const UWarsawMapPlate>(this), RowIndex, Pocket]()
	{
		if (WeakThis.IsValid() && WeakThis->M_Trucks.IsValidIndex(RowIndex) && WeakThis->M_Actions.SendTruck)
		{
			WeakThis->M_Actions.SendTruck(WeakThis->M_Trucks[RowIndex].Number, Pocket);
		}
	});
	Widgets.Buttons[PocketIndex] = Button;
	Widgets.Labels[PocketIndex] = Label;
	return Button;
}

void UWarsawMapPlate::BuildVault(UPanelWidget& Column)
{
	using namespace WarsawMapPlatePrivate;
	M_VaultBox = WidgetTree->ConstructWidget<UVerticalBox>();
	M_VaultBox->AddChildToVerticalBox(MakeLine(M_VaultTitle, M_VaultTime, WarsawHudLook::TextSize));
	M_VaultTitle->SetText(LOCTEXT("VaultTitle", "The vault burns"));
	UProgressBar* Bar = nullptr;
	AddSpaced(*M_VaultBox, *WarsawHudLook::MakeBar(*WidgetTree, VaultHeight, Bar), RowGap);
	M_VaultBar = Bar;
	M_VaultBar->SetFillColorAndOpacity(WarsawHudLook::AlarmRed);
	UHorizontalBox* const Cells = WidgetTree->ConstructWidget<UHorizontalBox>();
	for (FWarsawSiloWidgets& Silo : M_Silos)
	{
		UVerticalBox* const Cell = WidgetTree->ConstructWidget<UVerticalBox>();
		Silo.Mark = WidgetTree->ConstructWidget<UImage>();
		Silo.Mark->SetBrush(MakeSiloBrush(0));
		Cell->AddChildToVerticalBox(Silo.Mark)->SetHorizontalAlignment(HAlign_Fill);
		constexpr bool bIsBold = false;
		Silo.State = MakeText(WarsawHudLook::SmallSize, TitleColour, bIsBold);
		Cell->AddChildToVerticalBox(Silo.State)->SetHorizontalAlignment(HAlign_Center);
		UHorizontalBoxSlot* const CellSlot = Cells->AddChildToHorizontalBox(Cell);
		CellSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		CellSlot->SetPadding(FMargin(CellGap, 0.f));
	}
	AddSpaced(*M_VaultBox, *Cells, RowGap);
	Column.AddChild(M_VaultBox);
}

// ---------------------------------------------------------------------------------------------------------------------
// Showing
// ---------------------------------------------------------------------------------------------------------------------

bool UWarsawMapPlate::GetIsValidPlate() const
{
	// Everything is built together.
	if (IsValid(M_PocketBox) && IsValid(M_VaultBox) && IsValid(M_TruckBox) && IsValid(M_DivisionLine))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_PocketBox"), TEXT("GetIsValidPlate"), this);
	return false;
}

void UWarsawMapPlate::Show(const FWarsawHudModel& Model)
{
	using namespace WarsawMapPlatePrivate;
	if ((M_Shown.IsSet() && M_Shown.GetValue() == Model) || not GetIsValidPlate())
	{
		return;
	}
	M_Shown = Model;
	ShowIf(*this, Model.Mode != EWarsawHudMode::Hidden);
	ShowIf(*M_PocketBox, Model.Mode == EWarsawHudMode::Pockets);
	ShowIf(*M_VaultBox, Model.Mode == EWarsawHudMode::Vault);
	M_PocketBox->SetRenderOpacity(Model.bIsCalm ? CalmOpacity : 1.f);
	for (const FWarsawPocketRow& Row : Model.Rows)
	{
		ShowPocket(Row);
	}
	ShowTrucks(Model);
	ShowConvoys(Model);
	ShowVault(Model);
}

void UWarsawMapPlate::ShowPocket(const FWarsawPocketRow& Row)
{
	using namespace WarsawMapPlatePrivate;
	const int32 Index = static_cast<int32>(Row.Pocket);
	if (Index >= FWarsawState::PocketCount)
	{
		return;
	}
	const FWarsawPocketWidgets& Widgets = M_Pockets[Index];
	const float Opacity = Row.GetIsAlive() ? 1.f : FallenOpacity;
	Widgets.Name->SetRenderOpacity(Opacity);
	Widgets.Note->SetRenderOpacity(Opacity);
	Widgets.Progress->SetText(WarsawHudModel::GetProgressText(Row));
	Widgets.Progress->SetColorAndOpacity(FSlateColor(WarsawHudLook::GetProgressColour(Row)));
	Widgets.Food->SetPercent(Row.FoodPercent / FullPercent);
	Widgets.Food->SetFillColorAndOpacity(WarsawHudLook::GetFoodColour(Row));
	const FText Alarm = WarsawHudModel::GetAlarmText(Row);
	const FLinearColor GiftColour = Row.Life == EWarsawPocketLife::Joined ? WarsawHudLook::FriendBlue : NoteColour;
	Widgets.Note->SetText(Alarm.IsEmpty() ? WarsawHudModel::GetGiftText(Row.Pocket) : Alarm);
	Widgets.Note->SetColorAndOpacity(FSlateColor(Alarm.IsEmpty() ? GiftColour : WarsawHudLook::AlarmRed));
}

void UWarsawMapPlate::ShowTrucks(const FWarsawHudModel& Model)
{
	while (M_Trucks.Num() < Model.Trucks.Num())
	{
		BuildTruck();
	}
	for (int32 Index = 0; Index < M_Trucks.Num(); ++Index)
	{
		const bool bIsShown = Model.Trucks.IsValidIndex(Index);
		WarsawMapPlatePrivate::ShowIf(*M_Trucks[Index].Row, bIsShown);
		if (bIsShown)
		{
			ShowTruck(M_Trucks[Index], Model.Trucks[Index], Model);
		}
	}
}

void UWarsawMapPlate::ShowTruck(FWarsawTruckWidgets& Widgets, const FWarsawTruckRow& Truck,
                                const FWarsawHudModel& Model) const
{
	using namespace WarsawMapPlatePrivate;
	Widgets.Number = Truck.Number;
	Widgets.Name->SetText(FText::Format(LOCTEXT("Truck", "Truck {0}"), Truck.Number));
	Widgets.State->SetText(WarsawHudModel::GetTruckText(Truck));
	Widgets.State->SetColorAndOpacity(FSlateColor(WarsawHudLook::GetTruckColour(Truck)));
	for (int32 Index = 0; Index < FWarsawState::PocketCount; ++Index)
	{
		const bool bIsAlive = Model.Rows.IsValidIndex(Index) && Model.Rows[Index].GetIsAlive();
		Widgets.Buttons[Index]->SetIsEnabled(bIsAlive);
		Widgets.Buttons[Index]->SetStyle(MakeTruckStyle(static_cast<EWarsawPocket>(Index) == Truck.Pocket));
		Widgets.Labels[Index]->SetColorAndOpacity(FSlateColor(bIsAlive ? TitleColour : WarsawHudLook::DeadGrey));
	}
}

void UWarsawMapPlate::ShowConvoys(const FWarsawHudModel& Model)
{
	using namespace WarsawMapPlatePrivate;
	ShowIf(*M_ConvoyLine, Model.bShowsConvoys);
	M_ConvoyText->SetText(WarsawHudModel::GetConvoyText(Model));
	M_ConvoysLeft->SetText(Model.ConvoysLeft > 0
		? FText::Format(LOCTEXT("ConvoysLeft", "{0} left"), Model.ConvoysLeft) : FText());
	ShowIf(*M_DivisionLine, Model.SecondsToLateDivision >= 0);
	M_DivisionTime->SetText(WarsawHudModel::GetTimeText(Model.SecondsToLateDivision));
}

void UWarsawMapPlate::ShowVault(const FWarsawHudModel& Model)
{
	using namespace WarsawMapPlatePrivate;
	if (Model.Mode != EWarsawHudMode::Vault)
	{
		return;
	}
	M_VaultTime->SetText(WarsawHudModel::GetTimeText(Model.VaultSeconds));
	M_VaultBar->SetPercent(Model.VaultPercent / FullPercent);
	for (int32 Index = 0; Index < FMath::Min(Model.Silos.Num(), FWarsawState::SiloCount); ++Index)
	{
		M_Silos[Index].Mark->SetBrush(MakeSiloBrush(Model.Silos[Index]));
		M_Silos[Index].State->SetText(WarsawHudModel::GetSiloText(Model.Silos[Index]));
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// For the tests
// ---------------------------------------------------------------------------------------------------------------------

FString UWarsawMapPlate::ReadAloud() const
{
	FString Words;
	if (GetVisibility() != ESlateVisibility::Collapsed)
	{
		WarsawMapPlatePrivate::ReadWords(WidgetTree->RootWidget, Words);
	}
	return Words;
}

UButton* UWarsawMapPlate::FindTruckButton(const int32 TruckNumber, const EWarsawPocket Pocket) const
{
	const int32 PocketIndex = static_cast<int32>(Pocket);
	const FWarsawTruckWidgets* const Widgets = M_Trucks.FindByPredicate([TruckNumber](const FWarsawTruckWidgets& Row)
	{
		return Row.Number == TruckNumber && Row.Row->GetVisibility() != ESlateVisibility::Collapsed;
	});
	const bool bHasButton = Widgets != nullptr && PocketIndex < FWarsawState::PocketCount
		&& Widgets->Buttons[PocketIndex]->GetIsEnabled();
	return bHasButton ? Widgets->Buttons[PocketIndex].Get() : nullptr;
}

#undef LOCTEXT_NAMESPACE
