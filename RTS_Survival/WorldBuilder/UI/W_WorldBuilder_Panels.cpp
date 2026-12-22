// Copyright (C) Bas Blokzijl - All rights reserved.

// The tool panels of UW_WorldBuilder.

#include "W_WorldBuilder.h"

#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/WrapBox.h"
#include "Components/WrapBoxSlot.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderSession.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "WorldBuilderControls.h"

#define LOCTEXT_NAMESPACE "WorldBuilderPanels"

namespace WorldBuilderPanelsPrivate
{
	constexpr float TileSize = 84.f;
	constexpr float SmallTileSize = 64.f;
	constexpr int32 SmallTileNameLines = 2;
	constexpr float SmallTileGap = 5.f;
	// More tiles than this do not help anyone who searches by name.
	constexpr int32 MaxFoundTiles = 60;
	constexpr float CategoryWidth = 206.f;
	constexpr float SearchWidth = 196.f;
	constexpr float IconRowGap = 5.f;
	constexpr float TileGap = 6.f;
	constexpr int32 ButtonsPerRow = 3;

	FText FormatMetres(const float Value)
	{
		return FText::Format(LOCTEXT("Metres", "{0} m"), FMath::RoundToInt32(Value));
	}

	FText FormatPercent(const float Value)
	{
		return FText::AsPercent(Value);
	}

	FText FormatDegrees(const float Value)
	{
		return FText::Format(LOCTEXT("Degrees", "{0}°"), FMath::RoundToInt32(Value));
	}

	FText GetSculptName(const EWorldBuilderSculptMode Mode)
	{
		switch (Mode)
		{
		case EWorldBuilderSculptMode::Raise: return LOCTEXT("Raise", "Raise");
		case EWorldBuilderSculptMode::Lower: return LOCTEXT("Lower", "Lower");
		case EWorldBuilderSculptMode::Smooth: return LOCTEXT("Smooth", "Smooth");
		case EWorldBuilderSculptMode::Flatten: return LOCTEXT("Flatten", "Flatten");
		case EWorldBuilderSculptMode::Noise: return LOCTEXT("Noise", "Roughen");
		default: return LOCTEXT("Ramp", "Ramp");
		}
	}

	FText GetCategoryLabel(const EWorldBuilderCategory Category)
	{
		switch (Category)
		{
		case EWorldBuilderCategory::Resources: return LOCTEXT("CatResources", "Resources");
		case EWorldBuilderCategory::CapturePoints: return LOCTEXT("CatCapture", "Capture");
		case EWorldBuilderCategory::Garrisons: return LOCTEXT("CatGarrisons", "Garrisons");
		case EWorldBuilderCategory::Buildings: return LOCTEXT("CatBuildings", "Buildings");
		case EWorldBuilderCategory::Ruins: return LOCTEXT("CatRuins", "Ruins");
		case EWorldBuilderCategory::Industrial: return LOCTEXT("CatIndustrial", "Industry");
		case EWorldBuilderCategory::Military: return LOCTEXT("CatMilitary", "Military");
		case EWorldBuilderCategory::Farm: return LOCTEXT("CatFarm", "Farm");
		case EWorldBuilderCategory::Walls: return LOCTEXT("CatWalls", "Walls");
		case EWorldBuilderCategory::Obstacles: return LOCTEXT("CatObstacles", "Obstacles");
		case EWorldBuilderCategory::Trees: return LOCTEXT("CatTrees", "Trees");
		case EWorldBuilderCategory::Plants: return LOCTEXT("CatPlants", "Plants");
		case EWorldBuilderCategory::Rocks: return LOCTEXT("CatRocks", "Rocks");
		case EWorldBuilderCategory::Props: return LOCTEXT("CatProps", "Props");
		case EWorldBuilderCategory::Wrecks: return LOCTEXT("CatWrecks", "Wrecks");
		default: return LOCTEXT("CatEnemy", "Enemy");
		}
	}

	FText GetStartsNote(const EWorldBuilderMapType Type)
	{
		switch (Type)
		{
		case EWorldBuilderMapType::Mission:
			return LOCTEXT("StartsMission", "Click the ground to place a start position. Start 1 is the player. If the enemy "
			               "builds a base, it stands at start 2.");
		case EWorldBuilderMapType::Coop:
			return LOCTEXT("StartsCoop", "Click the ground to place a start position. Starts 1 and 2 are the players, start 3 "
			               "is the enemy base.");
		default:
			return LOCTEXT("StartsNote", "Click the ground to place a start position. Every start is a place for one player or "
			               "AI opponent. A map needs at least two.");
		}
	}

	/** Lays buttons out in rows of equal width. */
	void AddButtonGrid(const FWorldBuilderParts& Parts, UPanelWidget& Body, const TArray<UWorldBuilderButton*>& Buttons)
	{
		for (int32 First = 0; First < Buttons.Num(); First += ButtonsPerRow)
		{
			TArray<UWorldBuilderButton*> Row;
			for (int32 Index = First; Index < FMath::Min(First + ButtonsPerRow, Buttons.Num()); ++Index)
			{
				Row.Add(Buttons[Index]);
			}
			Parts.AddButtonRow(Body, Row);
		}
	}

	UWrapBox* AddTileBox(const FWorldBuilderParts& Parts, UPanelWidget& Body, const float Gap = TileGap)
	{
		UWrapBox* const Tiles = Parts.Tree.ConstructWidget<UWrapBox>();
		Tiles->SetInnerSlotPadding(FVector2D(Gap));
		Parts.AddSpaced(Body, *Tiles, TileGap);
		return Tiles;
	}
}

FString UW_WorldBuilder::MakePanelKey() const
{
	const FWorldBuilderToolSettings& Settings = M_Editor->GetSettings();
	const FWorldBuilderDocument& Document = *M_Editor->GetDocument();
	const FWorldBuilderMissionEditor& Mission = M_Editor->GetMission();
	const FString MissionKey = FString::Printf(TEXT("%d|%d|%d|%d|%d|%d|%d|%d|%d"), static_cast<int32>(Document.Header.Type),
	                                           static_cast<int32>(Mission.GetClick()), static_cast<int32>(Mission.GetPlacedType()),
	                                           Mission.GetSelectedKey(), Mission.GetSelectedObjective(),
	                                           Mission.GetSelectedPointKey(), M_PlaceList.Open,
	                                           static_cast<int32>(Mission.GetPlacedShape()), Mission.GetSelectedTrigger());
	const FWorldBuilderMirrorOptions& Mirroring = M_Editor->GetMirrorOptions();
	const FString MirrorKey = FString::Printf(TEXT("|%d|%d"), static_cast<int32>(Mirroring.Way), static_cast<int32>(Mirroring.Side));
	return MissionKey + MirrorKey + FString::Printf(TEXT("|%d%d|%d|%d|%d|%s|%d%d%d|%d|%d|%d|%.2f|%.1f|%.2f|%d|%d|%u"),
	                       bM_IsCategoryListOpen, static_cast<int32>(Settings.Tool),
	                       static_cast<int32>(Settings.SculptMode), static_cast<int32>(Settings.Shape), Settings.PaintLayer,
	                       *Settings.PlaceId.ToString(), Settings.bScatter, Settings.bRandomYaw, Settings.bRandomScale,
	                       static_cast<int32>(M_Category), M_Editor->GetSelection().Num(), M_Editor->GetSelectedStart(),
	                       Settings.RadiusM, Settings.PlaceYaw, Settings.PlaceScale, Document.Header.Starts.Num(),
	                       Document.Lighting.bIsCustom, M_Editor->GetHistory().GetRevision());
}

void UW_WorldBuilder::RefreshPanel()
{
	const bool bIsSkirmish = M_Editor->GetDocument()->Header.Type == EWorldBuilderMapType::Skirmish;
	if (bIsSkirmish && M_Category == EWorldBuilderCategory::EnemyBuildings)
	{
		M_Category = EWorldBuilderCategory::Resources;
	}
	const FString NewKey = MakePanelKey();
	if (NewKey == M_PanelKey)
	{
		return;
	}
	M_PanelKey = NewKey;
	M_PaletteTiles = nullptr;
	const EWorldBuilderTool Tool = M_Editor->GetSettings().Tool;
	const FString NewScrollKey = FString::Printf(TEXT("%d|%d"), static_cast<int32>(Tool), static_cast<int32>(M_Category));
	const float Scroll = NewScrollKey == M_ScrollKey ? M_PanelBody->GetScrollOffset() : 0.f;
	M_ScrollKey = NewScrollKey;
	M_PanelBody->ClearChildren();
	M_PanelNote->SetText(FText());
	BuildToolPanel(Tool);
	M_PanelBody->SetScrollOffset(Scroll);
}

void UW_WorldBuilder::ScrollPanel(const float Part)
{
	if (IsValid(M_PanelBody))
	{
		M_PanelBody->SetScrollOffset(Part * M_PanelBody->GetScrollOffsetOfEnd());
	}
}

void UW_WorldBuilder::BuildToolPanel(const EWorldBuilderTool Tool)
{
	switch (Tool)
	{
	case EWorldBuilderTool::Sculpt:
		M_PanelTitle->SetText(LOCTEXT("TitleSculpt", "Terrain"));
		BuildSculptPanel(*M_PanelBody);
		break;
	case EWorldBuilderTool::Paint:
		M_PanelTitle->SetText(LOCTEXT("TitlePaint", "Paint the ground"));
		BuildPaintPanel(*M_PanelBody);
		break;
	case EWorldBuilderTool::Objects:
		M_PanelTitle->SetText(LOCTEXT("TitleObjects", "Objects"));
		BuildObjectsPanel(*M_PanelBody);
		break;
	case EWorldBuilderTool::Starts:
		M_PanelTitle->SetText(LOCTEXT("TitleStarts", "Start positions"));
		BuildStartsPanel(*M_PanelBody);
		break;
	case EWorldBuilderTool::Light:
		M_PanelTitle->SetText(LOCTEXT("TitleLight", "Light and fog"));
		BuildLightPanel(*M_PanelBody);
		break;
	case EWorldBuilderTool::Points:
		M_PanelTitle->SetText(LOCTEXT("TitlePoints", "Points"));
		BuildPointsPanel(*M_PanelBody);
		break;
	case EWorldBuilderTool::Enemy:
		M_PanelTitle->SetText(LOCTEXT("TitleEnemy", "Enemy forces"));
		BuildEnemyPanel(*M_PanelBody);
		break;
	case EWorldBuilderTool::Objectives:
		M_PanelTitle->SetText(LOCTEXT("TitleObjectives", "Objectives"));
		BuildObjectivesPanel(*M_PanelBody);
		break;
	case EWorldBuilderTool::Triggers:
		M_PanelTitle->SetText(LOCTEXT("TitleTriggers", "Triggers"));
		BuildTriggersPanel(*M_PanelBody);
		break;
	case EWorldBuilderTool::EnemyAI:
		M_PanelTitle->SetText(LOCTEXT("TitleEnemyAI", "Enemy AI"));
		BuildEnemyAIPanel(*M_PanelBody);
		break;
	default:
		M_PanelTitle->SetText(LOCTEXT("TitleMap", "Map settings"));
		BuildMapPanel(*M_PanelBody);
		break;
	}
}

FText UW_WorldBuilder::GetHintText() const
{
	switch (M_Editor->GetSettings().Tool)
	{
	case EWorldBuilderTool::Sculpt:
		return LOCTEXT("HintSculpt", "Left mouse: shape the ground   Shift: reverse   Ctrl: smooth   Ctrl + wheel: brush size");
	case EWorldBuilderTool::Paint:
		return LOCTEXT("HintPaint", "Left mouse: paint   Ctrl + wheel: brush size   Middle mouse: turn the camera");
	case EWorldBuilderTool::Objects:
		return M_Editor->GetSettings().PlaceId.IsNone()
			       ? LOCTEXT("HintSelect", "Click: select   Shift: add   Drag: move   R / F: rotate   T / G: scale   Ctrl + D: copy   Del: delete")
			       : LOCTEXT("HintPlace", "Left mouse: place   R / F: rotate   T / G: scale   Right mouse: stop placing");
	case EWorldBuilderTool::Starts:
		return LOCTEXT("HintStarts", "Click: place a start   Drag: move   R / F: rotate   Del: delete");
	case EWorldBuilderTool::Points:
		return LOCTEXT("HintPoints", "Click: place or select   Drag: move, or pull the edge of a region   Del: delete");
	case EWorldBuilderTool::Enemy:
		return LOCTEXT("HintEnemy", "Click: select or place   Drag: move   R / F: rotate   Del: delete   Right mouse: stop");
	case EWorldBuilderTool::Objectives:
		return LOCTEXT("HintObjectives", "Click an enemy building or force: add it to the objective, or take it out   Click a region: choose it");
	case EWorldBuilderTool::Triggers:
		return LOCTEXT("HintTriggers", "Click an attack wave or air drop: send it, or no longer   Click a target or region: wait for it");
	default:
		return LOCTEXT("HintCamera", "WASD or right mouse: move   Q / E or middle mouse: turn   Wheel: zoom   Ctrl + Z: undo");
	}
}

FText UW_WorldBuilder::GetLayerName(const FName Layer) const
{
	const FWorldBuilderLandscapeTheme* const Landscape =
		M_Editor->GetCatalog()->FindLandscape(M_Editor->GetDocument()->Header.LandscapeId);
	const FText* const Name = Landscape ? Landscape->LayerDisplayNames.Find(Layer) : nullptr;
	return Name ? *Name : FText::FromName(Layer);
}

// ---------------------------------------------------------------------------------------------- Terrain and paint

void UW_WorldBuilder::AddBrushSliders(UPanelWidget& Body, const bool bWithStrength)
{
	using namespace WorldBuilderPanelsPrivate;
	FWorldBuilderToolSettings& Settings = M_Editor->GetSettings();
	constexpr float MinRadius = 1.f;
	constexpr float MaxRadius = 100.f;
	Parts().AddSlider(Body, {LOCTEXT("Size", "Brush size"), MinRadius, MaxRadius, Settings.RadiusM, &FormatMetres,
		[&Settings](const float Value, bool) { Settings.RadiusM = Value; }});
	if (not bWithStrength)
	{
		return;
	}
	constexpr float MinStrength = 0.02f;
	Parts().AddSlider(Body, {LOCTEXT("Strength", "Strength"), MinStrength, 1.f, Settings.Strength, &FormatPercent,
		[&Settings](const float Value, bool) { Settings.Strength = Value; }});
	Parts().AddSlider(Body, {LOCTEXT("Falloff", "Soft edge"), 0.f, 1.f, Settings.Falloff, &FormatPercent,
		[&Settings](const float Value, bool) { Settings.Falloff = Value; }});
	const bool bIsSquare = Settings.Shape == EWorldBuilderBrushShape::Square;
	const auto SetShape = [this](const EWorldBuilderBrushShape Shape)
	{
		M_Editor->GetSettings().Shape = Shape;
		M_Editor->ApplySettings();
	};
	Parts().AddButtonRow(Body, {
		Parts().MakePictureTextButton(LOCTEXT("Round", "Round"), LoadIcon(TEXT("RoundBrush")), not bIsSquare,
		                              [=] { SetShape(EWorldBuilderBrushShape::Circle); }),
		Parts().MakePictureTextButton(LOCTEXT("Square", "Square"), LoadIcon(TEXT("SquareBrush")), bIsSquare,
		                              [=] { SetShape(EWorldBuilderBrushShape::Square); })
	});
}

void UW_WorldBuilder::BuildSculptPanel(UPanelWidget& Body)
{
	using namespace WorldBuilderPanelsPrivate;
	const TPair<EWorldBuilderSculptMode, const TCHAR*> Modes[] = {
		{EWorldBuilderSculptMode::Raise, TEXT("Raise")}, {EWorldBuilderSculptMode::Lower, TEXT("Lower")},
		{EWorldBuilderSculptMode::Smooth, TEXT("Smooth")}, {EWorldBuilderSculptMode::Flatten, TEXT("Flatten")},
		{EWorldBuilderSculptMode::Noise, TEXT("Roughen")}, {EWorldBuilderSculptMode::Ramp, TEXT("Ramp")}
	};
	TArray<UWorldBuilderButton*> Buttons;
	for (const TPair<EWorldBuilderSculptMode, const TCHAR*>& Entry : Modes)
	{
		const EWorldBuilderSculptMode Mode = Entry.Key;
		const bool bIsActive = M_Editor->GetSettings().SculptMode == Mode;
		Buttons.Add(Parts().MakeToolTile(GetSculptName(Mode), LoadIcon(Entry.Value), bIsActive, [this, Mode]
		{
			M_Editor->GetSettings().SculptMode = Mode;
			M_Editor->ApplySettings();
		}));
	}
	Parts().AddButtonRow(Body, Buttons);
	if (M_Editor->GetSettings().SculptMode == EWorldBuilderSculptMode::Ramp)
	{
		Parts().AddNote(Body, LOCTEXT("RampNote", "Hold the mouse at one end of the ramp and let go at the other end."));
	}
	if (M_Editor->GetSettings().SculptMode == EWorldBuilderSculptMode::Flatten)
	{
		Parts().AddNote(Body, LOCTEXT("FlattenNote", "Levels the ground to the height where you press the mouse."));
	}
	Parts().AddHeading(Body, LOCTEXT("Brush", "Brush"));
	constexpr bool bWithStrength = true;
	AddBrushSliders(Body, bWithStrength);
	Parts().AddHeading(Body, LOCTEXT("WholeMap", "Whole map"));
	UWorldBuilderButton* const Flatten = Parts().MakePictureTextButton(
		LOCTEXT("FlattenAll", "Flatten the map"), LoadIcon(TEXT("FlattenAll")), false, [this] { M_Editor->FlattenAll(); });
	Parts().AddButtonRow(Body, {Flatten});
	Parts().AddButtonRow(Body, {
		Parts().MakePictureTextButton(LOCTEXT("Mirror", "Mirror the map"), LoadIcon(TEXT("Mirror")), false,
		                              [this] { Mirror(); }),
		Parts().MakePictureTextButton(LOCTEXT("MirrorOptions", "Mirror options"), LoadIcon(TEXT("MirrorOptions")), false,
		                              [this] { RunNextTick([this] { OpenMirrorDialog(); }); })
	});
	Parts().AddNote(Body, DescribeMirror());
}

void UW_WorldBuilder::BuildPaintPanel(UPanelWidget& Body)
{
	using namespace WorldBuilderPanelsPrivate;
	FWorldBuilderToolSettings& Settings = M_Editor->GetSettings();
	const TArray<FName>& Layers = M_Editor->GetTerrain()->GetData().GetLayerNames();
	Settings.PaintLayer = FMath::Clamp(Settings.PaintLayer, 0, Layers.Num() - 1);
	const FWorldBuilderLandscapeTheme* const Landscape =
		M_Editor->GetCatalog()->FindLandscape(M_Editor->GetDocument()->Header.LandscapeId);
	UWrapBox* const Tiles = AddTileBox(Parts(), Body, SmallTileGap);
	for (int32 Layer = 0; Layer < Layers.Num(); ++Layer)
	{
		const TSoftObjectPtr<UTexture2D>* const Icon = Landscape ? Landscape->LayerIcons.Find(Layers[Layer]) : nullptr;
		Tiles->AddChildToWrapBox(Parts().MakeTile(GetLayerName(Layers[Layer]), Icon ? LoadPicture(*Icon) : nullptr, SmallTileSize,
		                                          Layer == Settings.PaintLayer, [this, Layer]
		{
			M_Editor->GetSettings().PaintLayer = Layer;
			M_Editor->ApplySettings();
		}, SmallTileNameLines));
	}
	Parts().AddHeading(Body, LOCTEXT("PaintBrush", "Brush"));
	constexpr bool bWithStrength = true;
	AddBrushSliders(Body, bWithStrength);
	Parts().AddHeading(Body, LOCTEXT("PaintWhole", "Whole map"));
	Parts().AddButtonRow(Body, {
		Parts().MakePictureTextButton(LOCTEXT("Fill", "Fill the map"), LoadIcon(TEXT("Fill")), false, [this]
		{
			M_Editor->FillWithLayer(M_Editor->GetSettings().PaintLayer);
		}),
		Parts().MakePictureTextButton(LOCTEXT("PaintSlopes", "Paint slopes"), LoadIcon(TEXT("Slopes")), false, [this]
		{
			M_Editor->PaintSteepGround(M_Editor->GetSettings().PaintLayer, M_SteepAngle);
		})
	});
	constexpr float MinAngle = 5.f;
	constexpr float MaxAngle = 70.f;
	Parts().AddSlider(Body, {LOCTEXT("SlopeAngle", "Slopes steeper than"), MinAngle, MaxAngle, M_SteepAngle, &FormatDegrees,
		[this](const float Value, bool) { M_SteepAngle = Value; }});
}

// -------------------------------------------------------------------------------------------------------- Objects

void UW_WorldBuilder::BuildObjectsPanel(UPanelWidget& Body)
{
	using namespace WorldBuilderPanelsPrivate;
	const int32 ObjectCount = M_Editor->GetDocument()->Objects.Num();
	M_PanelNote->SetText(FText::Format(LOCTEXT("ObjectCount", "{0} / {1}"), ObjectCount, WorldBuilderLimits::MaxObjects));
	const FWorldBuilderCatalogEntry* const Chosen = M_Editor->GetCatalog()->FindEntry(M_Editor->GetSettings().PlaceId);
	if (Chosen)
	{
		AddPlacementOptions(Body, *Chosen);
	}
	else if (M_Editor->GetSelection().Num() > 0)
	{
		AddSelectionActions(Body);
	}
	AddCategoryRow(Body);
	if (bM_IsCategoryListOpen)
	{
		AddCategoryList(Body);
	}
	AddPalette(Body);
}

void UW_WorldBuilder::AddCategoryRow(UPanelWidget& Body)
{
	using namespace WorldBuilderPanelsPrivate;
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	UWorldBuilderButton* const Dropdown = Parts().MakeDropdown(GetCategoryLabel(M_Category), [this] { ToggleCategoryList(); });
	Parts().AddTip(*Dropdown, LOCTEXT("CategoryTip", "Pick a category of objects"));
	Row->AddChildToHorizontalBox(Parts().MakeSized(*Dropdown, CategoryWidth, 0.f));
	UWorldBuilderField* const Search = Parts().MakeField(FText::FromString(M_Search));
	Search->SetHintText(LOCTEXT("SearchHint", "Search"));
	Parts().AddTip(*Search, LOCTEXT("SearchTip", "Search the objects of all categories by name"));
	Search->InitAction(WorldBuilderLimits::MaxNameLength, [this](const FText& Text) { SearchObjects(Text.ToString()); }, nullptr);
	Row->AddChildToHorizontalBox(Parts().MakeSized(*Search, SearchWidth, RTSSteel::FieldHeight))
	   ->SetPadding(FMargin(TileGap, 0.f, 0.f, 0.f));
	Parts().AddSpaced(Body, *Row, RTSSteel::SectionGap);
}

void UW_WorldBuilder::SearchObjects(const FString& Text)
{
	M_Search = Text.TrimStartAndEnd();
	if (IsValid(M_PaletteTiles))
	{
		FillPalette();
	}
}

void UW_WorldBuilder::AddCategoryList(UPanelWidget& Body)
{
	using namespace WorldBuilderPanelsPrivate;
	TArray<UWorldBuilderButton*> Categories;
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderCategory::Count); ++Index)
	{
		const EWorldBuilderCategory Category = static_cast<EWorldBuilderCategory>(Index);
		const bool bIsSkirmish = M_Editor->GetDocument()->Header.Type == EWorldBuilderMapType::Skirmish;
		if (Category == EWorldBuilderCategory::EnemyBuildings && bIsSkirmish)
		{
			continue;
		}
		Categories.Add(Parts().MakeButton(GetCategoryLabel(Category), Category == M_Category, [this, Category]
		{
			ShowCategory(Category);
		}));
	}
	AddButtonGrid(Parts(), Body, Categories);
}

void UW_WorldBuilder::AddPalette(UPanelWidget& Body)
{
	M_PaletteTiles = WorldBuilderPanelsPrivate::AddTileBox(Parts(), Body);
	FillPalette();
}

bool UW_WorldBuilder::GetIsInPalette(const FWorldBuilderCatalogEntry& Entry) const
{
	const FWorldBuilderMapHeader& Header = M_Editor->GetDocument()->Header;
	const bool bFitsLandscape = Entry.Landscapes.IsEmpty() || Entry.Landscapes.Contains(Header.LandscapeId);
	const bool bIsForEnemy = Entry.Category == EWorldBuilderCategory::EnemyBuildings;
	if (not bFitsLandscape || (bIsForEnemy && Header.Type == EWorldBuilderMapType::Skirmish))
	{
		return false;
	}
	return M_Search.IsEmpty() ? Entry.Category == M_Category : Entry.DisplayName.ToString().Contains(M_Search);
}

void UW_WorldBuilder::FillPalette()
{
	using namespace WorldBuilderPanelsPrivate;
	M_PaletteTiles->ClearChildren();
	int32 Shown = 0;
	for (const FWorldBuilderCatalogEntry& Entry : M_Editor->GetCatalog()->Entries)
	{
		if (not GetIsInPalette(Entry))
		{
			continue;
		}
		AddPaletteTile(Entry);
		++Shown;
		if (not M_Search.IsEmpty() && Shown >= MaxFoundTiles)
		{
			break;
		}
	}
	if (Shown == 0)
	{
		M_PaletteTiles->AddChildToWrapBox(Parts().Steel().MakeText(LOCTEXT("NothingFound", "No object has this name."),
		                                                          RTSSteel::SmallSize, M_Skin.Muted()));
	}
}

void UW_WorldBuilder::AddPaletteTile(const FWorldBuilderCatalogEntry& Entry)
{
	const FName Id = Entry.Id;
	const bool bIsChosen = M_Editor->GetSettings().PlaceId == Id;
	M_PaletteTiles->AddChildToWrapBox(Parts().MakeTile(Entry.DisplayName, LoadPicture(Entry.Icon),
	                                                   WorldBuilderPanelsPrivate::TileSize, bIsChosen, [this, Id, bIsChosen]
	{
		// A second click puts the object down again.
		M_Editor->GetSettings().PlaceId = bIsChosen ? NAME_None : Id;
		M_Editor->ApplySettings();
	}));
}

void UW_WorldBuilder::AddPlacementOptions(UPanelWidget& Body, const FWorldBuilderCatalogEntry& Entry)
{
	using namespace WorldBuilderPanelsPrivate;
	FWorldBuilderToolSettings& Settings = M_Editor->GetSettings();
	Parts().AddHeading(Body, FText::Format(LOCTEXT("Placing", "Placing: {0}"), Entry.DisplayName));
	const auto Toggle = [this](bool FWorldBuilderToolSettings::* Flag)
	{
		return [this, Flag]
		{
			M_Editor->GetSettings().*Flag = not (M_Editor->GetSettings().*Flag);
			M_Editor->ApplySettings();
		};
	};
	Parts().AddCheck(Body, LOCTEXT("RandomYaw", "Random rotation"), Settings.bRandomYaw,
	                 Toggle(&FWorldBuilderToolSettings::bRandomYaw));
	if (Entry.bCanScale)
	{
		Parts().AddCheck(Body, LOCTEXT("RandomScale", "Random size"), Settings.bRandomScale,
		                 Toggle(&FWorldBuilderToolSettings::bRandomScale));
		Parts().AddSlider(Body, {LOCTEXT("PlaceScale", "Size"), WorldBuilderLimits::MinObjectScale,
			WorldBuilderLimits::MaxObjectScale, Settings.PlaceScale, &FormatPercent,
			[&Settings](const float Value, bool) { Settings.PlaceScale = Value; }});
	}
	if (Entry.bCanScatter)
	{
		Parts().AddCheck(Body, LOCTEXT("Scatter", "Scatter with a brush"), Settings.bScatter,
		                 Toggle(&FWorldBuilderToolSettings::bScatter));
	}
	if (not Entry.bCanScatter || not Settings.bScatter)
	{
		return;
	}
	constexpr float MinDensity = 0.1f;
	constexpr float MaxDensity = 10.f;
	Parts().AddNote(Body, LOCTEXT("ScatterNote", "Hold Shift to erase objects of this kind."));
	constexpr bool bWithStrength = false;
	AddBrushSliders(Body, bWithStrength);
	Parts().AddSlider(Body, {LOCTEXT("Density", "Objects per 100 m²"), MinDensity, MaxDensity, Settings.ScatterDensity,
		[](const float Value)
		{
			FNumberFormattingOptions Options;
			Options.SetMaximumFractionalDigits(1);
			return FText::AsNumber(Value, &Options);
		},
		[&Settings](const float Value, bool) { Settings.ScatterDensity = Value; }});
}

void UW_WorldBuilder::AddSelectionActions(UPanelWidget& Body)
{
	using namespace WorldBuilderPanelsPrivate;
	constexpr float TurnStep = 45.f;
	constexpr float ScaleStep = 1.25f;
	constexpr float LiftStepCm = 25.f;
	Parts().AddHeading(Body, FText::Format(LOCTEXT("Selected", "{0} {0}|plural(one=object,other=objects) selected"),
	                                       M_Editor->GetSelection().Num()));
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	const auto Add = [this, Row](const TCHAR* Icon, const FText& Tooltip, TFunction<void()> Action)
	{
		constexpr bool bHasFrame = true;
		Row->AddChildToHorizontalBox(Parts().MakePictureButton(Tooltip, LoadIcon(Icon), bHasFrame, MoveTemp(Action)))
		   ->SetPadding(FMargin(0.f, 0.f, IconRowGap, 0.f));
	};
	Add(TEXT("TurnLeft"), LOCTEXT("TurnLeft", "Turn left"), [this] { M_Editor->RotateSelection(-TurnStep); });
	Add(TEXT("TurnRight"), LOCTEXT("TurnRight", "Turn right"), [this] { M_Editor->RotateSelection(TurnStep); });
	Add(TEXT("Bigger"), LOCTEXT("Bigger", "Bigger (T)"), [this] { M_Editor->ScaleSelection(ScaleStep); });
	Add(TEXT("Smaller"), LOCTEXT("Smaller", "Smaller (G)"), [this] { M_Editor->ScaleSelection(1.f / ScaleStep); });
	Add(TEXT("Lift"), LOCTEXT("Lift", "Lift (Page up)"), [this] { M_Editor->LiftSelection(LiftStepCm); });
	Add(TEXT("Sink"), LOCTEXT("Sink", "Sink (Page down)"), [this] { M_Editor->LiftSelection(-LiftStepCm); });
	Add(TEXT("Deselect"), LOCTEXT("Deselect", "Deselect (Esc)"), [this] { M_Editor->Cancel(); });
	Parts().AddSpaced(Body, *Row, RTSSteel::SectionGap);
}

// --------------------------------------------------------------------------------------------- Starts, light, map

void UW_WorldBuilder::BuildStartsPanel(UPanelWidget& Body)
{
	using namespace WorldBuilderPanelsPrivate;
	const TArray<FWorldBuilderStart>& Starts = M_Editor->GetDocument()->Header.Starts;
	M_PanelNote->SetText(FText::Format(LOCTEXT("StartCount", "{0} / {1}"), Starts.Num(),
	                                   WorldBuilderLimits::MaxStartPositions));
	Parts().AddNote(Body, GetStartsNote(M_Editor->GetDocument()->Header.Type));
	for (int32 Index = 0; Index < Starts.Num(); ++Index)
	{
		const FLinearColor Color = UWorldBuilderEditor::GetStartColors()[Index];
		Parts().AddSpaced(Body, *Parts().Steel().MakeText(
			FText::Format(LOCTEXT("StartLine", "Start {0}"), Index + 1), RTSSteel::StatusSize, Color, true),
			RTSSteel::SectionGap);
	}
	if (Starts.IsValidIndex(M_Editor->GetSelectedStart()))
	{
		constexpr float TurnStep = 45.f;
		Parts().AddHeading(Body, FText::Format(LOCTEXT("StartSelected", "Start {0} selected"),
		                                       M_Editor->GetSelectedStart() + 1));
		Parts().AddButtonRow(Body, {
			Parts().MakePictureTextButton(LOCTEXT("StartLeft", "Turn left"), LoadIcon(TEXT("TurnLeft")), false,
			                              [this] { M_Editor->RotateSelection(-TurnStep); }),
			Parts().MakePictureTextButton(LOCTEXT("StartRight", "Turn right"), LoadIcon(TEXT("TurnRight")), false,
			                              [this] { M_Editor->RotateSelection(TurnStep); })
		});
	}
}

void UW_WorldBuilder::BuildLightPanel(UPanelWidget& Body)
{
	using namespace WorldBuilderPanelsPrivate;
	const FWorldBuilderLighting Lighting = M_Editor->GetDocument()->Lighting;
	Parts().AddCheck(Body, LOCTEXT("CustomLight", "Own light for this map"), Lighting.bIsCustom, [this]
	{
		FWorldBuilderLighting Changed = M_Editor->GetDocument()->Lighting;
		Changed.bIsCustom = not Changed.bIsCustom;
		M_Editor->SetLighting(Changed, true);
	});
	if (not Lighting.bIsCustom)
	{
		Parts().AddNote(Body, LOCTEXT("LightNote", "The map uses the light of its landscape."));
		return;
	}
	const auto Set = [this](float FWorldBuilderLighting::* Field)
	{
		return [this, Field](const float Value, const bool bIsFinalValue)
		{
			FWorldBuilderLighting Changed = M_Editor->GetDocument()->Lighting;
			Changed.*Field = Value;
			M_Editor->SetLighting(Changed, bIsFinalValue);
		};
	};
	constexpr float FullCircle = 360.f;
	constexpr float MinHeight = 8.f;
	constexpr float MaxHeight = 88.f;
	constexpr float MinBrightness = 0.1f;
	constexpr float MaxBrightness = 2.5f;
	constexpr float MaxFog = 6.f;
	Parts().AddSlider(Body, {LOCTEXT("SunDirection", "Sun direction"), 0.f, FullCircle, Lighting.SunYaw, &FormatDegrees,
		Set(&FWorldBuilderLighting::SunYaw)});
	Parts().AddSlider(Body, {LOCTEXT("SunHeight", "Sun height"), MinHeight, MaxHeight, Lighting.SunHeight, &FormatDegrees,
		Set(&FWorldBuilderLighting::SunHeight)});
	Parts().AddSlider(Body, {LOCTEXT("Brightness", "Brightness"), MinBrightness, MaxBrightness, Lighting.SunBrightness,
		&FormatPercent, Set(&FWorldBuilderLighting::SunBrightness)});
	Parts().AddSlider(Body, {LOCTEXT("Fog", "Fog"), 0.f, MaxFog, Lighting.FogDensity, &FormatPercent,
		Set(&FWorldBuilderLighting::FogDensity)});
}

void UW_WorldBuilder::AddLandscapeTiles(UPanelWidget& Body, const FName ChosenId, const float PictureSize,
                                        const int32 NameLines, TFunction<void(FName)> Choose)
{
	using namespace WorldBuilderPanelsPrivate;
	// The larger tiles are those of the dialog.
	UWrapBox* const Tiles = AddTileBox(Parts(), Body, PictureSize > SmallTileSize ? RTSSteel::SectionGap : SmallTileGap);
	for (const FWorldBuilderLandscapeTheme& Landscape : M_Editor->GetCatalog()->Landscapes)
	{
		const FName Id = Landscape.Id;
		UWorldBuilderButton* const Tile = Parts().MakeTile(Landscape.DisplayName, LoadPicture(Landscape.Icon), PictureSize,
		                                                   Id == ChosenId, [this, Id, Choose]
		{
			RunNextTick([Id, Choose] { Choose(Id); });
		}, NameLines);
		Parts().AddTip(*Tile, Landscape.Description);
		Tiles->AddChildToWrapBox(Tile);
	}
}

void UW_WorldBuilder::BuildMapPanel(UPanelWidget& Body)
{
	FWorldBuilderDocument* const Document = M_Editor->GetMutableDocument();
	Parts().AddHeading(Body, LOCTEXT("MapName", "Name"));
	UWorldBuilderField* const NameField = Parts().MakeField(FText::FromString(Document->Header.Name));
	NameField->InitAction(WorldBuilderLimits::MaxNameLength, [this, Document](const FText& Text)
	{
		Document->Header.Name = Text.ToString();
		M_Editor->MarkChanged();
	}, nullptr);
	Parts().AddSpaced(Body, *NameField, RTSSteel::SectionGap);
	Parts().AddHeading(Body, LOCTEXT("MapDescription", "Description"));
	UWorldBuilderField* const DescriptionField = Parts().MakeField(FText::FromString(Document->Header.Description));
	DescriptionField->InitAction(WorldBuilderLimits::MaxDescriptionLength, [this, Document](const FText& Text)
	{
		Document->Header.Description = Text.ToString();
		M_Editor->MarkChanged();
	}, nullptr);
	Parts().AddSpaced(Body, *DescriptionField, RTSSteel::SectionGap);
	AddMapTypeButtons(Body);
	if (Document->Header.Type != EWorldBuilderMapType::Skirmish)
	{
		AddPlayerRules(Body);
	}
	Parts().AddHeading(Body, LOCTEXT("MapLandscape", "Landscape"));
	AddLandscapeTiles(Body, Document->Header.LandscapeId, WorldBuilderPanelsPrivate::SmallTileSize,
	                  WorldBuilderPanelsPrivate::SmallTileNameLines, [this](const FName Id) { ChangeLandscape(Id); });
	Parts().AddNote(Body, LOCTEXT("LandscapeNote",
		"Another landscape keeps the shape of the ground, the objects and the starts. Paint that it does not have is lost, and undo starts again."));
}

void UW_WorldBuilder::ChangeLandscape(const FName LandscapeId)
{
	UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this);
	if (not IsValid(Session) || LandscapeId == M_Editor->GetDocument()->Header.LandscapeId)
	{
		return;
	}
	M_Editor->SyncDocument();
	Session->GetDocument()->Header.LandscapeId = LandscapeId;
	Session->SetHasUnsavedChanges(true);
	Session->OpenBuilder(Session->GetDocument().ToSharedRef());
}

#undef LOCTEXT_NAMESPACE
