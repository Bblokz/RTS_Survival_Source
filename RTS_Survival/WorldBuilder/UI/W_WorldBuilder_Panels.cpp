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
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderRecovery.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderSession.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderPanelParts.h"

#define LOCTEXT_NAMESPACE "WorldBuilderPanels"

namespace WorldBuilderPanelsPrivate
{
	using namespace WorldBuilderPanelParts;

	constexpr float SmallTileSize = 64.f;
	constexpr int32 SmallTileNameLines = 2;
	// Two cards beside each other fill the column.
	constexpr float LandscapeCardPicture = 182.f;

	FText GetSculptName(const EWorldBuilderSculptMode Mode)
	{
		switch (Mode)
		{
		case EWorldBuilderSculptMode::Raise: return LOCTEXT("Raise", "Raise");
		case EWorldBuilderSculptMode::Lower: return LOCTEXT("Lower", "Lower");
		case EWorldBuilderSculptMode::Smooth: return LOCTEXT("Smooth", "Smooth");
		case EWorldBuilderSculptMode::Flatten: return LOCTEXT("Flatten", "Flatten");
		case EWorldBuilderSculptMode::Noise: return LOCTEXT("Noise", "Roughen");
		case EWorldBuilderSculptMode::CliffUp: return LOCTEXT("CliffUp", "Cliff up");
		case EWorldBuilderSculptMode::CliffDown: return LOCTEXT("CliffDown", "Cliff down");
		default: return LOCTEXT("Ramp", "Ramp");
		}
	}
}

FString UW_WorldBuilder::MakePanelKey() const
{
	const FWorldBuilderToolSettings& Settings = M_Editor->GetSettings();
	const FWorldBuilderDocument& Document = *M_Editor->GetDocument();
	const FWorldBuilderMissionEditor& Mission = M_Editor->GetMission();
	const FString MissionKey = FString::Printf(TEXT("%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d"), static_cast<int32>(Document.Header.Type),
	                                           static_cast<int32>(Mission.GetClick()), static_cast<int32>(Mission.GetPlacedType()),
	                                           Mission.GetSelectedKey(), Mission.GetSelectedObjective(),
	                                           Mission.GetSelectedPointKey(), M_PlaceList.Open,
	                                           static_cast<int32>(Mission.GetPlacedShape()), static_cast<int32>(Mission.GetTriggers().GetView()),
	                                           Mission.GetSelectedShot(), Mission.GetOpenFilm(),
	                                           M_TriggerReturn.IsSet() ? M_TriggerReturn->TriggerId : INDEX_NONE);
	const FWorldBuilderMirrorOptions& Mirroring = M_Editor->GetMirrorOptions();
	const FWorldBuilderRoadEditor& Roads = M_Editor->GetRoads();
	const FString MirrorKey = FString::Printf(TEXT("|%d|%d|%d|%d|%d%d"), static_cast<int32>(Mirroring.Way),
	                                          static_cast<int32>(Mirroring.Side), static_cast<int32>(Roads.GetKind()),
	                                          Roads.GetSelectedRoad() ? Roads.GetSelectedRoad()->Key : INDEX_NONE,
	                                          Roads.GetIsFull(), Roads.GetIsLaying());
	const FString ToolKey = FString::Printf(TEXT("|%d%d%d%d|%d|%d%d|%d|%d"), M_Editor->GetIsMirrorOn(), Settings.bFillsArea,
	                                        M_Editor->GetHasSelectionShape(),
	                                        bM_ShowsAll, M_Editor->GetRampPoints().Num(), Settings.bPlaceAirborne,
	                                        M_Editor->GetHasCopied() || M_Editor->GetHasCopiedLight(), static_cast<int32>(Settings.PlaceOwner),
	                                        static_cast<int32>(GetCategory())) + FString::Printf(TEXT("|%d|%d"), static_cast<int32>(M_UnitFilter),
	                                                                                             static_cast<int32>(Document.Mission.EnemyAI.Faction));
	// Placing objects changes nothing in a list of hundreds of tiles.
	const bool bHasTiles = M_Editor->GetIsObjectTool();
	return MissionKey + MirrorKey + ToolKey + MakeFogKey() + MakeLightKey() + MakeBrushKey() + FString::Printf(TEXT("|%d%d|%d|%d|%d|%s|%d%d%d|%d|%d|%d|%.2f|%.1f|%.2f|%d|%d|%u"),
	                       bM_IsCategoryListOpen, static_cast<int32>(Settings.Tool),
	                       static_cast<int32>(Settings.SculptMode), static_cast<int32>(Settings.Shape), Settings.PaintLayer,
	                       *Settings.PlaceId.ToString(), Settings.bScatter, Settings.bRandomYaw, Settings.bRandomScale,
	                       static_cast<int32>(GetPalette()), M_Editor->GetSelection().Num(), M_Editor->GetSelectedStart(),
	                       Settings.RadiusM, bHasTiles ? 0.f : Settings.PlaceYaw, Settings.PlaceScale,
	                       Document.Header.Starts.Num(), Document.Lighting.bIsCustom,
	                       bHasTiles ? 0u : M_Editor->GetHistory().GetRevision());
}

void UW_WorldBuilder::RefreshPanel()
{
	if (M_Editor->GetIsObjectTool())
	{
		const bool bIsForDoodads = M_Editor->GetSettings().Tool == EWorldBuilderTool::Doodads;
		const FWorldBuilderObjectCounts& Counts = M_Editor->GetCounts();
		M_PanelNote->SetText(FText::Format(LOCTEXT("ObjectCount", "{0} / {1}"), bIsForDoodads ? Counts.Doodads : Counts.Objects,
		                                   bIsForDoodads ? WorldBuilderLimits::MaxDoodads : WorldBuilderLimits::MaxObjects));
	}
	const FString NewKey = MakePanelKey();
	if (NewKey == M_PanelKey)
	{
		return;
	}
	M_PanelKey = NewKey;
	M_PaletteTiles = nullptr;
	const EWorldBuilderTool Tool = M_Editor->GetSettings().Tool;
	const FString NewScrollKey = FString::Printf(TEXT("%d|%d"), static_cast<int32>(Tool),
	                                             bM_ShowsAll ? INDEX_NONE : static_cast<int32>(GetCategory()));
	const float Scroll = NewScrollKey == M_ScrollKey ? M_PanelBody->GetScrollOffset() : 0.f;
	M_ScrollKey = NewScrollKey;
	M_KeptScroll = Scroll;
	M_TilesToAdd.Reset();
	M_PanelBody->ClearChildren();
	if (not M_Editor->GetIsObjectTool())
	{
		M_PanelNote->SetText(FText());
	}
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
	if (Tool != EWorldBuilderTool::Triggers)
	{
		AddTriggerReturn(*M_PanelBody);
	}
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
	case EWorldBuilderTool::Units:
		M_PanelTitle->SetText(LOCTEXT("TitleUnits", "Units"));
		BuildObjectsPanel(*M_PanelBody);
		break;
	case EWorldBuilderTool::Doodads:
		M_PanelTitle->SetText(LOCTEXT("TitleDoodads", "Decals, doodads"));
		BuildObjectsPanel(*M_PanelBody);
		break;
	case EWorldBuilderTool::Roads:
		M_PanelTitle->SetText(LOCTEXT("TitleRoads", "Roads"));
		BuildRoadsPanel(*M_PanelBody);
		break;
	case EWorldBuilderTool::Starts:
		M_PanelTitle->SetText(LOCTEXT("TitleStarts", "Start positions"));
		BuildStartsPanel(*M_PanelBody);
		break;
	case EWorldBuilderTool::Light:
		M_PanelTitle->SetText(LOCTEXT("TitleLight", "Light and Fog"));
		BuildLightPanel(*M_PanelBody);
		break;
	case EWorldBuilderTool::Points:
		M_PanelTitle->SetText(LOCTEXT("TitlePoints", "Points"));
		BuildPointsPanel(*M_PanelBody);
		break;
	case EWorldBuilderTool::Enemy:
		M_PanelTitle->SetText(LOCTEXT("TitleEnemy", "Forces"));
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
		if (M_Editor->GetIsRampTool())
		{
			return M_Editor->GetRampPoints().Num() < UWorldBuilderEditor::RampPointCount
				       ? LOCTEXT("HintRampPoint", "Click: set the two ends of the ramp   Right mouse: start over   Ctrl + wheel: width")
				       : LOCTEXT("HintRampLay", "Click: lay the ramp between the two points   Right mouse: start over   Ctrl + wheel: width");
		}
		return LOCTEXT("HintSculpt", "Left mouse: shape the ground   Shift: reverse   Ctrl: smooth   Ctrl + wheel: brush size");
	case EWorldBuilderTool::Paint:
		return M_Editor->GetIsBucket()
			       ? LOCTEXT("HintBucket", "Click: fill the ground up to the slopes around it   K or right mouse: back to the brush")
			       : LOCTEXT("HintPaint", "Left mouse: paint   K: fill an area   Ctrl + wheel: brush size   Middle mouse: turn the camera");
	case EWorldBuilderTool::Objects:
	case EWorldBuilderTool::Units:
	case EWorldBuilderTool::Doodads:
		if (M_Editor->GetIsReplacing())
		{
			return LOCTEXT("HintReplace", "Click a picture: replace the selection   3, 4, 5: other pictures   Right mouse or Esc: stop");
		}
		if (not M_Editor->GetBrushMembers().IsEmpty())
		{
			return LOCTEXT("HintScatter", "Left mouse: scatter   Shift: erase   Ctrl + click a picture: add it or take it out   Ctrl + wheel: brush size   Right mouse: stop");
		}
		if (not M_Editor->GetIsPlacing() && M_Editor->GetSettings().Tool == EWorldBuilderTool::Units)
		{
			// Units keep their size.
			return LOCTEXT("HintSelectUnit", "Hold R: rotate   Hold G: move   < / >: turn a step   Ctrl + X, C, V, D: cut, copy, paste, double   Del: delete");
		}
		return M_Editor->GetIsPlacing()
			       ? LOCTEXT("HintPlace", "Click: place   Drag: place a line   Shift + drag: straight line   R / F: rotate   [ / ]: size   Right mouse: stop")
			       : LOCTEXT("HintSelect", "Hold R: rotate   Hold S: scale   Hold G: move   < / >: turn a step   Ctrl + X, C, V, D: cut, copy, paste, double   Del: delete");
	case EWorldBuilderTool::Roads:
		return M_Editor->GetRoads().GetIsLaying()
			       ? LOCTEXT("HintRoadLaying", "Click: next point   Drag: move a point   Del: delete the point   Right mouse: finish the road")
			       : LOCTEXT("HintRoads", "Click the ground: start a road   Shift + click: start on a road   Click a road: select it, again: add a point");
	case EWorldBuilderTool::Light:
		return GetLightHint();
	case EWorldBuilderTool::Starts:
		return LOCTEXT("HintStarts", "Click: place a start   Drag: move   Hold R: rotate   Hold G: move   Del: delete");
	case EWorldBuilderTool::Points:
		return LOCTEXT("HintPoints", "Click: place or select   Drag: move, or pull the edge of a region   Del: delete");
	case EWorldBuilderTool::Enemy:
		return LOCTEXT("HintEnemy", "Click: select or place   Drag: move   R / F: rotate   Del: delete   Right mouse: stop");
	case EWorldBuilderTool::Objectives:
		return LOCTEXT("HintObjectives", "Click a building, a unit or a force: add it to the objective, or take it out   Click a region: choose it");
	case EWorldBuilderTool::Triggers:
		return M_Editor->GetMission().GetTriggers().GetView() == EWorldBuilderTriggerView::Pick
			       ? LOCTEXT("HintTriggerPick", "Click what the trigger needs   Right mouse or Esc: back without a choice")
			       : LOCTEXT("HintTriggerLook", "Right mouse or Esc: back to the triggers");
	case EWorldBuilderTool::Intro:
		return LOCTEXT("HintFilms", "Drag from the list to the timeline   Space: play   B: blade   K: cut   C: new shot   F: flag   Alt: no magnet");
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
	AddBrushShapes(Body);
}

void UW_WorldBuilder::AddBrushShapes(UPanelWidget& Body)
{
	const bool bIsSquare = M_Editor->GetSettings().Shape == EWorldBuilderBrushShape::Square;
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

void UW_WorldBuilder::AddSculptOptions(UPanelWidget& Body)
{
	using namespace WorldBuilderPanelsPrivate;
	FWorldBuilderToolSettings& Settings = M_Editor->GetSettings();
	const bool bIsCliff = Settings.SculptMode == EWorldBuilderSculptMode::CliffUp
		|| Settings.SculptMode == EWorldBuilderSculptMode::CliffDown;
	if (bIsCliff)
	{
		constexpr float MinCliff = 2.f;
		constexpr float MaxCliff = 15.f;
		Parts().AddSlider(Body, {LOCTEXT("CliffHeight", "Cliff height"), MinCliff, MaxCliff, Settings.CliffHeightM, &FormatMetres,
			[&Settings](const float Value, bool) { Settings.CliffHeightM = FMath::RoundToFloat(Value); }});
	}
	Parts().AddHeading(Body, LOCTEXT("Brush", "Brush"));
	AddBrushSliders(Body, not bIsCliff);
	if (bIsCliff)
	{
		AddBrushShapes(Body);
	}
}

void UW_WorldBuilder::BuildSculptPanel(UPanelWidget& Body)
{
	using namespace WorldBuilderPanelsPrivate;
	const TPair<EWorldBuilderSculptMode, const TCHAR*> Modes[] = {
		{EWorldBuilderSculptMode::Raise, TEXT("Raise")}, {EWorldBuilderSculptMode::Lower, TEXT("Lower")},
		{EWorldBuilderSculptMode::Smooth, TEXT("Smooth")}, {EWorldBuilderSculptMode::Flatten, TEXT("Flatten")},
		{EWorldBuilderSculptMode::Noise, TEXT("Roughen")}, {EWorldBuilderSculptMode::Ramp, TEXT("Ramp")},
		{EWorldBuilderSculptMode::CliffUp, TEXT("CliffUp")}, {EWorldBuilderSculptMode::CliffDown, TEXT("CliffDown")}
	};
	constexpr int32 ModesPerRow = 4;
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
		if (Buttons.Num() == ModesPerRow)
		{
			Parts().AddButtonRow(Body, Buttons);
			Buttons.Reset();
		}
	}
	AddSculptOptions(Body);
	Parts().AddHeading(Body, LOCTEXT("WholeMap", "Whole map"));
	UWorldBuilderButton* const Flatten = Parts().MakePictureTextButton(
		LOCTEXT("FlattenAll", "Flatten the map"), LoadIcon(TEXT("FlattenAll")), false, [this] { M_Editor->FlattenAll(); });
	Parts().AddButtonRow(Body, {Flatten});
	Parts().AddButtonRow(Body, {
		Parts().MakePictureTextButton(M_Editor->GetIsMirrorOn() ? LOCTEXT("MirrorOn", "Mirroring on")
			                              : LOCTEXT("MirrorOff", "Mirroring off"), LoadIcon(TEXT("Mirror")),
		                              M_Editor->GetIsMirrorOn(), [this] { RunNextTick([this] { ToggleMirror(); }); }),
		Parts().MakePictureTextButton(LOCTEXT("MirrorOptions", "Mirror options"), LoadIcon(TEXT("MirrorOptions")), false,
		                              [this] { RunNextTick([this] { OpenMirrorDialog(); }); })
	});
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
	AddPaintOptions(Body);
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

void UW_WorldBuilder::AddPaintOptions(UPanelWidget& Body)
{
	using namespace WorldBuilderPanelsPrivate;
	const bool bIsBucket = M_Editor->GetIsBucket();
	const auto Choose = [this](const bool bWantsBucket)
	{
		return [this, bWantsBucket]
		{
			if (M_Editor->GetIsBucket() != bWantsBucket)
			{
				M_Editor->ToggleBucket();
			}
		};
	};
	Parts().AddHeading(Body, LOCTEXT("PaintWith", "Paint with"));
	Parts().AddButtonRow(Body, {
		Parts().MakePictureTextButton(LOCTEXT("PaintBrush", "Brush"), LoadIcon(TEXT("RoundBrush")), not bIsBucket, Choose(false)),
		Parts().MakePictureTextButton(LOCTEXT("FillArea", "Fill area (K)"), LoadIcon(TEXT("Fill")), bIsBucket, Choose(true))
	});
	if (not bIsBucket)
	{
		constexpr bool bWithStrength = true;
		AddBrushSliders(Body, bWithStrength);
		return;
	}
	FWorldBuilderToolSettings& Settings = M_Editor->GetSettings();
	Parts().AddSlider(Body, {LOCTEXT("FillEdge", "Stops at slopes steeper than"), WorldBuilderFill::MinEdgeDegrees,
		WorldBuilderFill::MaxEdgeDegrees, Settings.FillEdgeDegrees, &FormatDegrees,
		[&Settings](const float Value, bool) { Settings.FillEdgeDegrees = Value; }});
}

// --------------------------------------------------------------------------------------------- Starts, light, map

void UW_WorldBuilder::BuildStartsPanel(UPanelWidget& Body)
{
	using namespace WorldBuilderPanelsPrivate;
	const TArray<FWorldBuilderStart>& Starts = M_Editor->GetDocument()->Header.Starts;
	M_PanelNote->SetText(FText::Format(LOCTEXT("StartCount", "{0} / {1}"), Starts.Num(),
	                                   WorldBuilderLimits::MaxStartPositions));
	const EWorldBuilderMapType Type = M_Editor->GetDocument()->Header.Type;
	for (int32 Index = 0; Index < Starts.Num(); ++Index)
	{
		Parts().AddSpaced(Body, *Parts().Steel().MakeText(WorldBuilderOwners::GetStartName(Index, Type), RTSSteel::StatusSize,
		                                                  M_Editor->GetStartColor(Index), true), RTSSteel::SectionGap);
	}
	if (Starts.IsValidIndex(M_Editor->GetSelectedStart()))
	{
		constexpr float TurnStep = 45.f;
		Parts().AddHeading(Body, FText::Format(LOCTEXT("StartSelected", "Selected: {0}"),
		                                       WorldBuilderOwners::GetStartName(M_Editor->GetSelectedStart(), Type)));
		Parts().AddButtonRow(Body, {
			Parts().MakePictureTextButton(LOCTEXT("StartLeft", "Turn left"), LoadIcon(TEXT("TurnLeft")), false,
			                              [this] { M_Editor->RotateSelection(-TurnStep); }),
			Parts().MakePictureTextButton(LOCTEXT("StartRight", "Turn right"), LoadIcon(TEXT("TurnRight")), false,
			                              [this] { M_Editor->RotateSelection(TurnStep); })
		});
	}
	AddStartSwaps(Body);
}

void UW_WorldBuilder::AddStartSwaps(UPanelWidget& Body)
{
	const FWorldBuilderMapHeader& Header = M_Editor->GetDocument()->Header;
	TArray<UWorldBuilderButton*> Swaps;
	for (int32 First = 0; First < Header.Starts.Num(); ++First)
	{
		for (int32 Second = First + 1; Second < Header.Starts.Num(); ++Second)
		{
			const FText Pair = FText::Format(LOCTEXT("SwapPair", "{0} / {1}"), WorldBuilderOwners::GetStartName(First, Header.Type),
			                                 WorldBuilderOwners::GetStartName(Second, Header.Type));
			UWorldBuilderButton* const Swap = Parts().MakeButton(Pair, false,
			                                                     [this, First, Second] { M_Editor->SwapStarts(First, Second); });
			Parts().AddTip(*Swap, LOCTEXT("SwapTip", "Let these two change places"));
			Swaps.Add(Swap);
		}
	}
	if (Swaps.IsEmpty())
	{
		return;
	}
	constexpr int32 ShortNamesPerRow = 2;
	Parts().AddHeading(Body, LOCTEXT("SwapHeading", "Swap places"));
	WorldBuilderPanelParts::AddButtonGrid(Parts(), Body, Swaps,
	                                      Header.Type == EWorldBuilderMapType::Skirmish ? ShortNamesPerRow : 1);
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
		AddMatchRules(Body);
		AddPlayerRules(Body);
	}
	Parts().AddHeading(Body, LOCTEXT("MapLandscape", "Landscape"));
	AddLandscapeCards(Body, Document->Header.LandscapeId, WorldBuilderPanelsPrivate::LandscapeCardPicture,
	                  [this](const FName Id) { ChangeLandscape(Id); });
}

void UW_WorldBuilder::ChangeLandscape(const FName LandscapeId)
{
	UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this);
	if (not IsValid(Session) || LandscapeId == M_Editor->GetDocument()->Header.LandscapeId)
	{
		return;
	}
	M_Editor->SyncDocument();
	// Another level is loaded, and until now only the memory has these changes.
	FWorldBuilderRecovery* const Recovery = M_Editor->GetHasUnsavedChanges() ? Session->GetRecovery() : nullptr;
	if (Recovery)
	{
		Recovery->Write(M_Editor->CopyDocument());
	}
	Session->GetPaintMemory().Change(Session->GetDocument().ToSharedRef(), LandscapeId);
	Session->GetDocument()->Header.LandscapeId = LandscapeId;
	Session->SetHasUnsavedChanges(true);
	Session->OpenBuilder(Session->GetDocument().ToSharedRef());
}

#undef LOCTEXT_NAMESPACE
