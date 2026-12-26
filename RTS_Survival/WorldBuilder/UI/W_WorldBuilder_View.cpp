// Copyright (C) Bas Blokzijl - All rights reserved.

// The panel of UW_WorldBuilder for how the player looks at the map: pathing, the grid and the hidden layers.

#include "W_WorldBuilder.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/VerticalBox.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "W_WorldBuilderCuttingRoom.h"
#include "WorldBuilderControls.h"

#define LOCTEXT_NAMESPACE "WorldBuilderViewPanel"

namespace WorldBuilderViewPanelPrivate
{
	constexpr int32 PanelGaps = 2;
	constexpr int32 PanelTurns = 66;
	constexpr float PanelTop = 78.f;
	constexpr float PanelRight = -8.f;
	// The window of a unit has the same width and stays at the edge.
	constexpr float WindowGap = 8.f;
	constexpr int32 LayersPerColumn = 4;

	struct FLayerName
	{
		EWorldBuilderLayer Layer;
		FText Name;
	};

	TArray<FLayerName> GetLayerNames()
	{
		return {
			{EWorldBuilderLayer::Objects, LOCTEXT("LayerObjects", "Objects")},
			{EWorldBuilderLayer::Units, LOCTEXT("LayerUnits", "Units")},
			{EWorldBuilderLayer::Doodads, LOCTEXT("LayerDoodads", "Doodads")},
			{EWorldBuilderLayer::Roads, LOCTEXT("LayerRoads", "Roads")},
			{EWorldBuilderLayer::Starts, LOCTEXT("LayerStarts", "Starts")},
			{EWorldBuilderLayer::Points, LOCTEXT("LayerPoints", "Points, forces")},
			{EWorldBuilderLayer::Lights, LOCTEXT("LayerLights", "Lights")},
			{EWorldBuilderLayer::Fog, LOCTEXT("LayerFog", "Fog")}
		};
	}
}

void UW_WorldBuilder::ToggleViewPanel()
{
	bM_IsViewOpen = not bM_IsViewOpen;
	bM_NeedsRefresh = true;
}

void UW_WorldBuilder::AddViewButton()
{
	FWorldBuilderToolbarButton View;
	View.GetIsActive = [this] { return bM_IsViewOpen; };
	View.GetIsEnabled = [this] { return not IsValid(M_CuttingRoom); };
	AddToolbarButton(*M_Toolbar, TEXT("View"), LOCTEXT("TipView", "View (V): Pathing, grid and layers"), View,
	                 [this] { ToggleViewPanel(); });
}

void UW_WorldBuilder::RefreshViewPanel()
{
	FString Key;
	if (bM_IsViewOpen)
	{
		const FWorldBuilderViewOptions& View = M_Editor->GetView();
		Key = FString::Printf(TEXT("%d%d%d%d|%d|"), View.bShowsPathing, View.bShowsGrid, View.bSnaps, View.bShowsTriggerNames, View.GridSizeM);
		for (const WorldBuilderViewPanelPrivate::FLayerName& Entry : WorldBuilderViewPanelPrivate::GetLayerNames())
		{
			Key += View.GetIsShown(Entry.Layer) ? TEXT("1") : TEXT("0");
		}
	}
	if (Key != M_ViewPanelKey)
	{
		M_ViewPanelKey = Key;
		if (M_ViewPanel.IsValid())
		{
			M_ViewPanel->RemoveFromParent();
		}
		M_ViewPanel = nullptr;
		if (bM_IsViewOpen)
		{
			BuildViewPanel();
		}
	}
	PlaceViewPanel();
}

void UW_WorldBuilder::PlaceViewPanel() const
{
	using namespace WorldBuilderViewPanelPrivate;
	UCanvasPanelSlot* const PanelSlot = M_ViewPanel.IsValid() ? Cast<UCanvasPanelSlot>(M_ViewPanel->Slot) : nullptr;
	if (not PanelSlot)
	{
		return;
	}
	const float Beside = IsValid(M_UnitWindow) ? RTSSteel::PanelSize(PanelGaps, PanelTurns).X + WindowGap : 0.f;
	PanelSlot->SetPosition(FVector2D(PanelRight - Beside, PanelTop));
}

void UW_WorldBuilder::BuildViewPanel()
{
	using namespace WorldBuilderViewPanelPrivate;
	UVerticalBox* Body = nullptr;
	UWidget* const Panel = Parts().Steel().MakePanel(LOCTEXT("Title", "View"), FText(),
	                                                 RTSSteel::PanelSize(PanelGaps, PanelTurns), Body);
	M_ViewPanel = Panel;
	UCanvasPanelSlot* const PanelSlot = M_Canvas->AddChildToCanvas(Panel);
	PanelSlot->SetAnchors(FAnchors(1.f, 0.f));
	PanelSlot->SetAlignment(FVector2D(1.0, 0.0));
	PanelSlot->SetAutoSize(true);

	AddViewCheck(*Body, LOCTEXT("Pathing", "Pathing"), &FWorldBuilderViewOptions::bShowsPathing,
	             LOCTEXT("PathingTip", "(P) Vehicles cannot drive on red ground. Orange ground is cut off from the first start."));
	AddViewCheck(*Body, LOCTEXT("Grid", "Grid"), &FWorldBuilderViewOptions::bShowsGrid, LOCTEXT("GridTip", "Grid lines (L)"));
	AddViewCheck(*Body, LOCTEXT("Snap", "Snap to grid"), &FWorldBuilderViewOptions::bSnaps,
	             LOCTEXT("SnapTip", "(N) Hold Alt to place freely."));
	AddGridSizes(*Body);
	AddViewCheck(*Body, LOCTEXT("TriggerNames", "Trigger names"), &FWorldBuilderViewOptions::bShowsTriggerNames,
	             LOCTEXT("TriggerNamesTip", "Below each region and point: the triggers that use it."));
	Parts().AddHeading(*Body, LOCTEXT("Layers", "Layers"));
	AddLayerChecks(*Body);
}

void UW_WorldBuilder::AddViewCheck(UPanelWidget& Body, const FText& Label, bool FWorldBuilderViewOptions::* const Option,
                                   const FText& Tip)
{
	Parts().AddCheck(Body, Label, M_Editor->GetView().*Option, [this, Option]
	{
		M_Editor->ChangeView([Option](FWorldBuilderViewOptions& View) { View.*Option = not (View.*Option); });
	}, Tip);
}

void UW_WorldBuilder::AddGridSizes(UPanelWidget& Body)
{
	TArray<UWorldBuilderButton*> Buttons;
	for (const int32 SizeM : WorldBuilderGrid::GetSizesM())
	{
		const FText Label = FText::Format(LOCTEXT("GridSize", "{0} m"), SizeM);
		Buttons.Add(Parts().MakeButton(Label, M_Editor->GetView().GridSizeM == SizeM, [this, SizeM]
		{
			M_Editor->ChangeView([SizeM](FWorldBuilderViewOptions& View) { View.GridSizeM = SizeM; });
		}));
	}
	Parts().AddButtonRow(Body, Buttons);
}

void UW_WorldBuilder::AddLayerChecks(UPanelWidget& Body)
{
	using namespace WorldBuilderViewPanelPrivate;
	UHorizontalBox* const Columns = WidgetTree->ConstructWidget<UHorizontalBox>();
	UVerticalBox* Column = nullptr;
	int32 Count = 0;
	for (const FLayerName& Entry : GetLayerNames())
	{
		if (Count++ % LayersPerColumn == 0)
		{
			Column = WidgetTree->ConstructWidget<UVerticalBox>();
			Columns->AddChildToHorizontalBox(Column)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}
		const EWorldBuilderLayer Layer = Entry.Layer;
		Parts().AddCheck(*Column, Entry.Name, M_Editor->GetView().GetIsShown(Layer), [this, Layer]
		{
			M_Editor->ChangeView([Layer](FWorldBuilderViewOptions& View) { View.SetIsShown(Layer, not View.GetIsShown(Layer)); });
		});
	}
	Parts().AddSpaced(Body, *Columns, 0.f);
}

#undef LOCTEXT_NAMESPACE
