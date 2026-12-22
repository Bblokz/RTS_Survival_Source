// Copyright (C) Bas Blokzijl - All rights reserved.

// The fixed parts of UW_WorldBuilder: toolbar, overview, status bar and message plate. Docs/WorldBuilder/UILayout.md has
// the measures.

#include "W_WorldBuilder.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderController.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderMinimap.h"

#define LOCTEXT_NAMESPACE "WorldBuilderLayout"

namespace WorldBuilderLayoutPrivate
{
	constexpr float ToolbarHeight = 74.f;
	constexpr float ButtonGap = 2.f;
	constexpr float GroupGap = 16.f;
	constexpr float DividerHeight = 36.f;
	constexpr float NameGap = 18.f;
	const FMargin ToolbarPadding(34.f, 10.f, 34.f, 12.f);

	constexpr float ColumnTop = 78.f;
	constexpr float ColumnLeft = 8.f;
	constexpr int32 ColumnRivetGaps = 3;
	constexpr int32 ColumnRopeTurns = 140;
	constexpr float MinimapSize = 200.f;
	constexpr float OverviewGap = 14.f;
	constexpr float KindPictureSize = 40.f;
	constexpr float KindNameGap = 8.f;
	constexpr float FactsWidth = 216.f;
	constexpr float FactGap = 8.f;
	constexpr float SelectionGap = 16.f;
	constexpr float ToolPartGap = 10.f;

	constexpr float StatusHeight = 32.f;
	constexpr float StatusTextTop = 6.f;
	constexpr float StatusFieldGap = 16.f;
	constexpr float StatusDividerHeight = 18.f;
	constexpr float PointWidth = 200.f;
	constexpr float ToolWidth = 180.f;
	constexpr float CountWidth = 230.f;
	constexpr float PlacingWidth = 230.f;
	constexpr float MessageBottom = 44.f;
	// The middle of the map that the column leaves free.
	constexpr float MessageCentre = 0.62f;
	const FMargin MessagePadding(16.f, 7.f);

	constexpr float CmPerMetre = 100.f;

	struct FToolButton
	{
		EWorldBuilderTool Tool;
		const TCHAR* Icon;
		FText Tooltip;
	};

	TArray<FToolButton> GetMapTools()
	{
		return {
			{EWorldBuilderTool::Sculpt, TEXT("Terrain"), LOCTEXT("TipSculpt", "Terrain (1): shape the ground")},
			{EWorldBuilderTool::Paint, TEXT("Paint"), LOCTEXT("TipPaint", "Paint (2): paint the ground")},
			{EWorldBuilderTool::Objects, TEXT("Objects"), LOCTEXT("TipObjects", "Objects (3): place and change objects")},
			{EWorldBuilderTool::Starts, TEXT("Starts"), LOCTEXT("TipStarts", "Starts (4): place the start positions")},
			{EWorldBuilderTool::Light, TEXT("Light"), LOCTEXT("TipLight", "Light (5): sun and fog")},
			{EWorldBuilderTool::Map, TEXT("Map"), LOCTEXT("TipMap", "Map settings (6): name, kind, landscape and player settings")}
		};
	}

	TArray<FToolButton> GetEnemyTools()
	{
		return {
			{EWorldBuilderTool::Points, TEXT("Points"),
				LOCTEXT("TipPoints", "Points (7): named places and regions, for enemy forces and objectives")},
			{EWorldBuilderTool::Enemy, TEXT("Enemy"),
				LOCTEXT("TipEnemy", "Enemy (8): guards, patrols, attack waves and air drops")},
			{EWorldBuilderTool::Objectives, TEXT("Objectives"),
				LOCTEXT("TipObjectives", "Objectives (9): what the player must do to win")},
			{EWorldBuilderTool::EnemyAI, TEXT("EnemyAI"), LOCTEXT("TipEnemyAI", "Enemy AI (0): how the enemy base plays")},
			{EWorldBuilderTool::Triggers, TEXT("Triggers"),
				LOCTEXT("TipTriggers", "Triggers (-): messages, attacks and more when something happens")}
		};
	}

	FText GetToolName(const EWorldBuilderTool Tool)
	{
		switch (Tool)
		{
		case EWorldBuilderTool::Sculpt: return LOCTEXT("ToolSculpt", "Terrain");
		case EWorldBuilderTool::Paint: return LOCTEXT("ToolPaint", "Paint");
		case EWorldBuilderTool::Objects: return LOCTEXT("ToolObjects", "Objects");
		case EWorldBuilderTool::Starts: return LOCTEXT("ToolStarts", "Starts");
		case EWorldBuilderTool::Light: return LOCTEXT("ToolLight", "Light");
		case EWorldBuilderTool::Points: return LOCTEXT("ToolPoints", "Points");
		case EWorldBuilderTool::Enemy: return LOCTEXT("ToolEnemy", "Enemy");
		case EWorldBuilderTool::EnemyAI: return LOCTEXT("ToolEnemyAI", "Enemy AI");
		case EWorldBuilderTool::Objectives: return LOCTEXT("ToolObjectives", "Objectives");
		case EWorldBuilderTool::Triggers: return LOCTEXT("ToolTriggers", "Triggers");
		default: return LOCTEXT("ToolMap", "Map settings");
		}
	}

	bool GetIsEnemyTool(const EWorldBuilderTool Tool)
	{
		return Tool == EWorldBuilderTool::Enemy || Tool == EWorldBuilderTool::Objectives || Tool == EWorldBuilderTool::EnemyAI
			|| Tool == EWorldBuilderTool::Triggers;
	}
}

void UW_WorldBuilder::BuildTree()
{
	M_Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = M_Canvas;
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	BuildToolbarFrame();
	BuildLeftColumn();
	BuildStatusBar();
	BuildMessagePlate();
}

// -------------------------------------------------------------------------------------------------------- Toolbar

void UW_WorldBuilder::BuildToolbarFrame()
{
	using namespace WorldBuilderLayoutPrivate;
	UBorder* const Bar = WidgetTree->ConstructWidget<UBorder>();
	Bar->SetBrush(RTSSteel::SliceBrush(M_Skin.Band));
	Bar->SetPadding(ToolbarPadding);
	Bar->SetVerticalAlignment(VAlign_Center);
	M_Toolbar = WidgetTree->ConstructWidget<UHorizontalBox>();
	Bar->SetContent(M_Toolbar);
	M_ToolbarFrame = Bar;
	UCanvasPanelSlot* const BarSlot = M_Canvas->AddChildToCanvas(Bar);
	BarSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 0.f));
	BarSlot->SetOffsets(FMargin(0.f, 0.f, 0.f, ToolbarHeight));
	BuildToolbar();
}

void UW_WorldBuilder::BuildToolbar()
{
	AddFileButtons();
	AddToolbarDivider(*M_Toolbar);
	AddEditButtons();
	AddToolbarDivider(*M_Toolbar);
	AddToolButtons();
	AddMapName();
	AddLeaveButtons();
}

void UW_WorldBuilder::AddToolbarButton(UHorizontalBox& Row, const TCHAR* Icon, const FText& Tooltip,
                                       FWorldBuilderToolbarButton Rules, TFunction<void()> Action, UTextBlock** OutTip)
{
	constexpr bool bHasFrame = false;
	UWorldBuilderPictureButton* const Button = Parts().MakePictureButton(Tooltip, LoadIcon(Icon), bHasFrame, [this, Action]
	{
		RunNextTick(Action);
	}, OutTip);
	UHorizontalBoxSlot* const ButtonSlot = Row.AddChildToHorizontalBox(Button);
	ButtonSlot->SetVerticalAlignment(VAlign_Center);
	ButtonSlot->SetPadding(FMargin(0.f, 0.f, WorldBuilderLayoutPrivate::ButtonGap, 0.f));
	Rules.Button = Button;
	M_ToolbarButtons.Add(MoveTemp(Rules));
}

void UW_WorldBuilder::AddToolbarDivider(UHorizontalBox& Row)
{
	using namespace WorldBuilderLayoutPrivate;
	UBorder* const Line = WidgetTree->ConstructWidget<UBorder>();
	Line->SetBrushColor(RTSSteel::DividerColour);
	UHorizontalBoxSlot* const LineSlot = Row.AddChildToHorizontalBox(
		Parts().MakeSized(*Line, RTSSteel::DividerWidth, DividerHeight));
	LineSlot->SetVerticalAlignment(VAlign_Center);
	// The button before it already keeps its own gap.
	constexpr float Side = (GroupGap - RTSSteel::DividerWidth) * 0.5f;
	LineSlot->SetPadding(FMargin(Side - ButtonGap, 0.f, Side, 0.f));
}

void UW_WorldBuilder::AddFileButtons()
{
	AddToolbarButton(*M_Toolbar, TEXT("New"), LOCTEXT("TipNew", "New map (Ctrl + N)"), {}, [this] { AskNewMap(); });
	AddToolbarButton(*M_Toolbar, TEXT("Open"), LOCTEXT("TipOpen", "Open a map (Ctrl + O)"), {}, [this] { AskOpenMap(); });
	AddToolbarButton(*M_Toolbar, TEXT("Save"), LOCTEXT("TipSave", "Save the map (Ctrl + S)"), {}, [this] { Save(); });
}

void UW_WorldBuilder::AddEditButtons()
{
	FWorldBuilderToolbarButton Undo;
	Undo.GetIsEnabled = [this] { return M_Editor->GetHistory().GetCanUndo(); };
	AddToolbarButton(*M_Toolbar, TEXT("Undo"), LOCTEXT("TipUndo", "Undo (Ctrl + Z)"), Undo, [this] { M_Editor->Undo(); });
	FWorldBuilderToolbarButton Redo;
	Redo.GetIsEnabled = [this] { return M_Editor->GetHistory().GetCanRedo(); };
	AddToolbarButton(*M_Toolbar, TEXT("Redo"), LOCTEXT("TipRedo", "Redo (Ctrl + Y)"), Redo, [this] { M_Editor->Redo(); });
	AddToolbarDivider(*M_Toolbar);
	FWorldBuilderToolbarButton Copy;
	Copy.GetIsEnabled = [this] { return not M_Editor->GetSelection().IsEmpty(); };
	AddToolbarButton(*M_Toolbar, TEXT("Copy"), LOCTEXT("TipCopy", "Copy the selected objects (Ctrl + D)"), Copy,
	                 [this] { M_Editor->DuplicateSelection(); });
	FWorldBuilderToolbarButton Delete;
	Delete.GetIsEnabled = [this] { return GetCanDelete(); };
	AddToolbarButton(*M_Toolbar, TEXT("Delete"), LOCTEXT("TipDelete", "Delete what is selected (Del)"), Delete,
	                 [this] { M_Editor->DeleteSelection(); });
}

void UW_WorldBuilder::AddToolButtons()
{
	using namespace WorldBuilderLayoutPrivate;
	const auto AddTools = [this](UHorizontalBox& Row, const TArray<FToolButton>& Tools)
	{
		for (const FToolButton& Entry : Tools)
		{
			const EWorldBuilderTool Tool = Entry.Tool;
			FWorldBuilderToolbarButton Rules;
			Rules.GetIsActive = [this, Tool] { return M_Editor->GetSettings().Tool == Tool; };
			AddToolbarButton(Row, Entry.Icon, Entry.Tooltip, Rules, [this, Tool]
			{
				M_Editor->GetSettings().Tool = Tool;
				M_Editor->ApplySettings();
			});
		}
	};
	AddTools(*M_Toolbar, GetMapTools());
	M_EnemyTools = WidgetTree->ConstructWidget<UHorizontalBox>();
	M_Toolbar->AddChildToHorizontalBox(M_EnemyTools);
	AddToolbarDivider(*M_EnemyTools);
	AddTools(*M_EnemyTools, GetEnemyTools());
}

void UW_WorldBuilder::AddMapName()
{
	M_MapName = Parts().Steel().MakeText(FText(), RTSSteel::StatusSize, M_Skin.Bright(), true);
	M_MapName->SetJustification(ETextJustify::Center);
	M_MapName->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	UHorizontalBoxSlot* const NameSlot = M_Toolbar->AddChildToHorizontalBox(M_MapName);
	NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	NameSlot->SetVerticalAlignment(VAlign_Center);
	NameSlot->SetPadding(FMargin(WorldBuilderLayoutPrivate::NameGap, 0.f));
}

void UW_WorldBuilder::AddLeaveButtons()
{
	AddToolbarButton(*M_Toolbar, TEXT("Check"), LOCTEXT("TipCheck", "Check the map for problems"), {},
	                 [this] { OpenCheckDialog(); });
	UTextBlock* PlayTip = nullptr;
	AddToolbarButton(*M_Toolbar, TEXT("Play"), FText(), {}, [this] { TestPlay(); }, &PlayTip);
	M_PlayTip = PlayTip;
	AddToolbarDivider(*M_Toolbar);
	AddToolbarButton(*M_Toolbar, TEXT("Exit"), LOCTEXT("TipExit", "Back to the main menu"), {}, [this]
	{
		RunAfterSaveQuestion([this] { Leave(); });
	});
}

bool UW_WorldBuilder::GetHasEnemyTools() const
{
	return M_EnemyTools->GetVisibility() != ESlateVisibility::Collapsed;
}

bool UW_WorldBuilder::GetCanDelete() const
{
	if (M_Editor->GetSettings().Tool == EWorldBuilderTool::Enemy)
	{
		return M_Editor->GetMission().GetSelectedGroup() != nullptr;
	}
	if (M_Editor->GetSettings().Tool == EWorldBuilderTool::Points)
	{
		return M_Editor->GetMission().GetSelectedPoint() != nullptr;
	}
	return not M_Editor->GetSelection().IsEmpty() || M_Editor->GetSelectedStart() != INDEX_NONE;
}

void UW_WorldBuilder::RefreshToolbar()
{
	const FWorldBuilderMapHeader& Header = M_Editor->GetDocument()->Header;
	const bool bIsSkirmish = Header.Type == EWorldBuilderMapType::Skirmish;
	M_EnemyTools->SetVisibility(bIsSkirmish ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	for (const FWorldBuilderToolbarButton& Entry : M_ToolbarButtons)
	{
		if (Entry.Button.IsValid())
		{
			Entry.Button->ShowState(Entry.GetIsActive && Entry.GetIsActive(), not Entry.GetIsEnabled || Entry.GetIsEnabled());
		}
	}
	M_PlayTip->SetText(Header.Type == EWorldBuilderMapType::Coop
		                   ? LOCTEXT("TipPlayCoop", "Save the map. Two players start it from the co-op lobby")
		                   : LOCTEXT("TipPlay", "Save and play the map"));
	const FText Name = FText::FromString(Header.Name);
	M_MapName->SetText(M_Editor->GetHasUnsavedChanges() ? FText::Format(LOCTEXT("UnsavedName", "{0} *"), Name) : Name);
}

// ---------------------------------------------------------------------------------------------------- Left column

void UW_WorldBuilder::BuildLeftColumn()
{
	using namespace WorldBuilderLayoutPrivate;
	UVerticalBox* Body = nullptr;
	UTextBlock* Title = nullptr;
	UTextBlock* Note = nullptr;
	M_PanelFrame = Parts().Steel().MakePanel(FText(), FText(), RTSSteel::PanelSize(ColumnRivetGaps, ColumnRopeTurns), Body,
	                                         &Title, &Note);
	M_PanelTitle = Title;
	M_PanelNote = Note;
	BuildOverview(*Body);
	M_PanelBody = WidgetTree->ConstructWidget<UScrollBox>();
	UVerticalBoxSlot* const BodySlot = Body->AddChildToVerticalBox(M_PanelBody);
	BodySlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	BodySlot->SetPadding(FMargin(0.f, ToolPartGap, 0.f, 0.f));
	UCanvasPanelSlot* const PanelSlot = M_Canvas->AddChildToCanvas(M_PanelFrame);
	PanelSlot->SetAutoSize(true);
	PanelSlot->SetPosition(FVector2D(ColumnLeft, ColumnTop));
}

void UW_WorldBuilder::BuildOverview(UVerticalBox& Body)
{
	using namespace WorldBuilderLayoutPrivate;
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	Body.AddChildToVerticalBox(Row);
	UBorder* const Rim = WidgetTree->ConstructWidget<UBorder>();
	Rim->SetBrushColor(RTSSteel::PlainRim);
	Rim->SetPadding(FMargin(1.f));
	M_Overview.Minimap = WidgetTree->ConstructWidget<UWorldBuilderMinimap>();
	Rim->SetContent(M_Overview.Minimap);
	Row->AddChildToHorizontalBox(Parts().MakeSized(*Rim, MinimapSize, MinimapSize));

	UVerticalBox* const Facts = WidgetTree->ConstructWidget<UVerticalBox>();
	Row->AddChildToHorizontalBox(Parts().MakeSized(*Facts, FactsWidth, 0.f))->SetPadding(FMargin(OverviewGap, 0.f, 0.f, 0.f));
	UHorizontalBox* const Kind = WidgetTree->ConstructWidget<UHorizontalBox>();
	Facts->AddChildToVerticalBox(Kind);
	M_Overview.KindPicture = Parts().Steel().MakeImage(RTSSteel::EmptyBrush());
	Kind->AddChildToHorizontalBox(Parts().MakeSized(*M_Overview.KindPicture, KindPictureSize, KindPictureSize));
	M_Overview.KindName = Parts().Steel().MakeText(FText(), RTSSteel::ValueSize, M_Skin.Bright(), true);
	UHorizontalBoxSlot* const KindNameSlot = Kind->AddChildToHorizontalBox(M_Overview.KindName);
	KindNameSlot->SetVerticalAlignment(VAlign_Center);
	KindNameSlot->SetPadding(FMargin(KindNameGap, 0.f, 0.f, 0.f));

	const auto AddLine = [this, Facts](const FSlateColor& Colour, const float Top)
	{
		UTextBlock* const Line = Parts().Steel().MakeText(FText(), RTSSteel::SmallSize, Colour);
		Line->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
		Parts().AddSpaced(*Facts, *Line, Top);
		return Line;
	};
	M_Overview.Landscape = AddLine(M_Skin.Muted(), FactGap);
	M_Overview.Size = AddLine(M_Skin.Muted(), FactGap);
	M_Overview.Starts = AddLine(M_Skin.Muted(), FactGap);
	AddLine(M_Skin.Muted(), SelectionGap)->SetText(LOCTEXT("Selection", "Selection"));
	M_Overview.Selection = AddLine(M_Skin.Bright(), 0.f);
}

void UW_WorldBuilder::RefreshOverview()
{
	using namespace WorldBuilderLayoutPrivate;
	const FWorldBuilderMapHeader& Header = M_Editor->GetDocument()->Header;
	UTexture2D* const Picture = LoadKindIcon(Header.Type);
	M_Overview.KindPicture->SetBrush(Picture ? RTSSteel::WholeBrush(Picture) : RTSSteel::EmptyBrush());
	M_Overview.KindName->SetText(GetKindName(Header.Type));
	const FWorldBuilderLandscapeTheme* const Landscape = M_Editor->GetCatalog()->FindLandscape(Header.LandscapeId);
	M_Overview.Landscape->SetText(Landscape ? Landscape->DisplayName : FText::FromName(Header.LandscapeId));
	const int32 Side = FMath::RoundToInt32(Header.GetHalfExtentCm() * 2.f / CmPerMetre);
	M_Overview.Size->SetText(FText::Format(LOCTEXT("MapSize", "{0} x {0} m"), Side));
	const int32 Needed = M_Editor->GetDocument()->GetNeededStarts();
	const bool bHasTooFew = Header.Starts.Num() < Needed;
	M_Overview.Starts->SetText(FText::Format(bHasTooFew ? LOCTEXT("StartsMissing", "Starts: {0}, needs {1}")
		                                         : LOCTEXT("StartsPlaced", "Starts: {0}"), Header.Starts.Num(), Needed));
	M_Overview.Starts->SetColorAndOpacity(bHasTooFew ? M_Skin.Warning() : M_Skin.Muted());
	M_Overview.Selection->SetText(GetSelectionText());
}

FText UW_WorldBuilder::GetSelectionText() const
{
	const TSet<int32>& Selection = M_Editor->GetSelection();
	if (Selection.Num() > 1)
	{
		return FText::Format(LOCTEXT("SelectedObjects", "{0} objects"), Selection.Num());
	}
	if (Selection.Num() == 1)
	{
		const FWorldBuilderObject* const Object = M_Editor->GetDocument()->FindObject(*Selection.CreateConstIterator());
		const FWorldBuilderCatalogEntry* const Entry = Object ? M_Editor->GetCatalog()->FindEntry(Object->CatalogId) : nullptr;
		return Entry ? Entry->DisplayName : LOCTEXT("OneObject", "1 object");
	}
	if (M_Editor->GetSelectedStart() != INDEX_NONE)
	{
		return FText::Format(LOCTEXT("SelectedStart", "Start {0}"), M_Editor->GetSelectedStart() + 1);
	}
	if (const FWorldBuilderPoint* const Point = M_Editor->GetMission().GetSelectedPoint())
	{
		return GetPointName(Point->Key);
	}
	const FWorldBuilderGroup* const Group = M_Editor->GetMission().GetSelectedGroup();
	return Group ? GetGroupName(Group->Key) : LOCTEXT("NothingSelected", "None");
}

// ----------------------------------------------------------------------------------------------------- Status bar

void UW_WorldBuilder::BuildStatusBar()
{
	using namespace WorldBuilderLayoutPrivate;
	UBorder* const Edge = WidgetTree->ConstructWidget<UBorder>();
	Edge->SetBrushColor(RTSSteel::DividerColour);
	Edge->SetPadding(FMargin(0.f, 1.f, 0.f, 0.f));
	UBorder* const Bar = WidgetTree->ConstructWidget<UBorder>();
	Bar->SetBrushColor(RTSSteel::PlainFill);
	Bar->SetPadding(FMargin(StatusFieldGap, 0.f));
	Edge->SetContent(Bar);
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	Bar->SetContent(Row);
	const auto AddField = [this, Row](const float Width)
	{
		UTextBlock* const Text = Parts().Steel().MakeText(FText(), RTSSteel::SmallSize, M_Skin.Bright());
		Text->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
		Row->AddChildToHorizontalBox(Parts().MakeSized(*Text, Width, 0.f))->SetPadding(FMargin(0.f, StatusTextTop, 0.f, 0.f));
		UBorder* const Line = WidgetTree->ConstructWidget<UBorder>();
		Line->SetBrushColor(RTSSteel::DividerColour);
		UHorizontalBoxSlot* const LineSlot = Row->AddChildToHorizontalBox(
			Parts().MakeSized(*Line, RTSSteel::DividerWidth, StatusDividerHeight));
		constexpr float Side = (StatusFieldGap - RTSSteel::DividerWidth) * 0.5f;
		LineSlot->SetPadding(FMargin(Side, 0.f));
		LineSlot->SetVerticalAlignment(VAlign_Center);
		return Text;
	};
	M_Status.Point = AddField(PointWidth);
	M_Status.Tool = AddField(ToolWidth);
	M_Status.Count = AddField(CountWidth);
	M_Status.Placing = AddField(PlacingWidth);
	M_Status.Point->SetText(LOCTEXT("NoPoint", "Position: none"));
	M_Status.Hint = Parts().Steel().MakeText(FText(), RTSSteel::SmallSize, M_Skin.Muted());
	M_Status.Hint->SetJustification(ETextJustify::Right);
	M_Status.Hint->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	UHorizontalBoxSlot* const HintSlot = Row->AddChildToHorizontalBox(M_Status.Hint);
	HintSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	HintSlot->SetPadding(FMargin(0.f, StatusTextTop, 0.f, 0.f));
	M_Status.Bar = Edge;
	UCanvasPanelSlot* const BarSlot = M_Canvas->AddChildToCanvas(Edge);
	BarSlot->SetAnchors(FAnchors(0.f, 1.f, 1.f, 1.f));
	BarSlot->SetOffsets(FMargin(0.f, -StatusHeight, 0.f, StatusHeight));
}

void UW_WorldBuilder::BuildMessagePlate()
{
	using namespace WorldBuilderLayoutPrivate;
	UBorder* const Plate = WidgetTree->ConstructWidget<UBorder>();
	Plate->SetBrush(RTSSteel::RoundedBrush(RTSSteel::PlainFill, RTSSteel::PlainRim));
	Plate->SetPadding(MessagePadding);
	Plate->SetVisibility(ESlateVisibility::Collapsed);
	M_Status.Message = Parts().Steel().MakeText(FText(), RTSSteel::StatusSize, M_Skin.Accept(), true);
	Plate->SetContent(M_Status.Message);
	M_Status.MessagePlate = Plate;
	UCanvasPanelSlot* const PlateSlot = M_Canvas->AddChildToCanvas(Plate);
	PlateSlot->SetAnchors(FAnchors(MessageCentre, 1.f));
	PlateSlot->SetAlignment(FVector2D(0.5, 1.0));
	PlateSlot->SetPosition(FVector2D(0.0, -MessageBottom));
	PlateSlot->SetAutoSize(true);
}

void UW_WorldBuilder::RefreshStatusBar()
{
	using namespace WorldBuilderLayoutPrivate;
	const EWorldBuilderTool Tool = M_Editor->GetSettings().Tool;
	const FWorldBuilderDocument& Document = *M_Editor->GetDocument();
	M_Status.Tool->SetText(FText::Format(LOCTEXT("StatusTool", "Tool: {0}"), GetToolName(Tool)));
	M_Status.Count->SetText(GetIsEnemyTool(Tool)
		                        ? FText::Format(LOCTEXT("StatusForces", "Forces: {0} / {1}"), Document.Mission.Groups.Num(),
		                                        WorldBuilderMissionLimits::MaxGroups)
		                        : FText::Format(LOCTEXT("StatusObjects", "Objects: {0} / {1}"), Document.Objects.Num(),
		                                        WorldBuilderLimits::MaxObjects));
	M_Status.Placing->SetText(FText::Format(LOCTEXT("StatusPlacing", "Placing: {0}"), GetPlacingText()));
	M_Status.Hint->SetText(GetHintText());
}

void UW_WorldBuilder::RefreshPoint()
{
	using namespace WorldBuilderLayoutPrivate;
	FVector Ground = FVector::ZeroVector;
	TOptional<FIntPoint> Point;
	if (M_Controller.IsValid() && M_Controller->GetGroundUnderMouse(Ground))
	{
		Point = FIntPoint(FMath::RoundToInt32(Ground.X / CmPerMetre), FMath::RoundToInt32(Ground.Y / CmPerMetre));
	}
	if (Point == M_ShownPoint)
	{
		return;
	}
	M_ShownPoint = Point;
	M_Status.Point->SetText(Point.IsSet()
		                        ? FText::Format(LOCTEXT("StatusPoint", "Position: {0}, {1} m"), Point->X, Point->Y)
		                        : LOCTEXT("NoPoint", "Position: none"));
}

#undef LOCTEXT_NAMESPACE
