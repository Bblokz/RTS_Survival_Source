// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderEditor.h"
#include "WorldBuilderCopyPlace.h"
#include "WorldBuilderStartOwners.h"

#include "Engine/World.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderFogSheets.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderLampLights.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderRoadMeshes.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

#define LOCTEXT_NAMESPACE "WorldBuilderEditor"

namespace WorldBuilderEditorPrivate
{
	constexpr float CmPerMetre = 100.f;
	constexpr float GuideWidthCm = 14.f;
	constexpr float StartRadiusCm = 1500.f;
	constexpr float StartPickRadiusCm = 1500.f;
	constexpr double PoleHeightCm = 2500.0;
	constexpr float PoleWidthCm = 40.f;
	constexpr double DuplicateOffsetCm = 400.0;

	FBox2D GetCovered(const TArray<FWorldBuilderObject>& Objects)
	{
		FBox2D Covered(ForceInit);
		for (const FWorldBuilderObject& Object : Objects)
		{
			Covered += Object.Position;
		}
		return Covered;
	}

	const FLinearColor BrushColor(1.f, 0.72f, 0.1f);
	const FLinearColor EraseColor(1.f, 0.12f, 0.06f);
	const FLinearColor SelectionColor(0.15f, 0.8f, 1.f);

	float WrapYaw(const float Yaw)
	{
		return FMath::Fmod(Yaw + 720.f, 360.f);
	}
}

bool UWorldBuilderEditor::GetIsReady() const
{
	return M_Document.IsValid() && IsValid(M_Terrain) && IsValid(M_Stage) && IsValid(M_RoadMeshes);
}

FLinearColor UWorldBuilderEditor::GetStartColor(const int32 Start) const
{
	const EWorldBuilderMapType Type = M_Document.IsValid() ? M_Document->Header.Type : EWorldBuilderMapType::Skirmish;
	// Nobody starts at the place of the enemy base while the enemy has none.
	const bool bIsUsed = not M_Document.IsValid() || M_Document->GetUsesStart(Start);
	return WorldBuilderOwners::GetColor(bIsUsed ? WorldBuilderOwners::GetStartOwner(Start, Type) : EWorldBuilderOwner::None);
}

bool UWorldBuilderEditor::GetIsObjectTool() const
{
	return WorldBuilderTools::GetPalette(M_Settings.Tool).IsSet();
}

bool UWorldBuilderEditor::GetIsPlacing() const
{
	const FWorldBuilderCatalogEntry* const Entry = IsValid(M_Catalog) ? M_Catalog->FindEntry(M_Settings.PlaceId) : nullptr;
	const TOptional<EWorldBuilderPalette> Palette = WorldBuilderTools::GetPalette(M_Settings.Tool);
	return Entry && Palette.IsSet() && Entry->GetPalette() == Palette.GetValue();
}

bool UWorldBuilderEditor::GetIsValidTerrain() const
{
	if (IsValid(M_Terrain))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_Terrain"), TEXT("GetIsValidTerrain"), this);
	return false;
}

bool UWorldBuilderEditor::GetIsValidStage() const
{
	if (IsValid(M_Stage))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_Stage"), TEXT("GetIsValidStage"), this);
	return false;
}

bool UWorldBuilderEditor::GetIsValidRoadMeshes() const
{
	if (IsValid(M_RoadMeshes))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_RoadMeshes"), TEXT("GetIsValidRoadMeshes"), this);
	return false;
}

bool UWorldBuilderEditor::Begin(UWorld& World, const TSharedRef<FWorldBuilderDocument>& Document, FString& OutError)
{
	M_Catalog = UWorldBuilderCatalog::Get();
	if (not IsValid(M_Catalog))
	{
		OutError = TEXT("no catalog");
		return false;
	}
	M_Terrain = NewObject<UWorldBuilderTerrain>(this);
	if (not M_Terrain->Bind(UWorldBuilderTerrain::FindLandscape(World), Document->Header.ComponentsPerSide, OutError))
	{
		return false;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.ObjectFlags = RF_Transient;
	M_Stage = World.SpawnActor<AWorldBuilderObjectStage>(SpawnParameters);
	M_RoadMeshes = World.SpawnActor<AWorldBuilderRoadMeshes>(SpawnParameters);
	M_FogSheets = World.SpawnActor<AWorldBuilderFogSheets>(SpawnParameters);
	if (not GetIsValidStage() || not GetIsValidRoadMeshes() || not GetIsValidFogSheets())
	{
		OutError = TEXT("no object stage");
		return false;
	}
	M_Document = Document;
	M_MirrorOptions = FWorldBuilderMirrorOptions::MakeFor(Document->Header.Type);
	M_History.Reset();
	LoadTerrainFromDocument();
	M_Stage->Init(*M_Catalog, *M_Terrain);
	M_Stage->SyncAll(*M_Document);
	M_RoadMeshes->Init(*M_Terrain);
	M_FogSheets->Init(*M_Terrain);
	ShowRoads();
	M_Mission.Begin(*M_Document, *M_Catalog, [this](FWorldBuilderEdit&& Edit) { AddEdit(MoveTemp(Edit)); });
	M_Roads.Begin(*M_Document, [this](FWorldBuilderEdit&& Edit) { AddEdit(MoveTemp(Edit)); }, [this] { ShowRoads(); });
	M_Fog.Begin(*M_Document, [this](FWorldBuilderEdit&& Edit) { AddEdit(MoveTemp(Edit)); }, [this] { ShowFog(); });
	BeginLight(World);
	M_Overlay.Begin(*M_Stage, *M_Terrain);
	OnChanged.Broadcast();
	return true;
}

void UWorldBuilderEditor::LoadTerrainFromDocument()
{
	M_Terrain->LoadData(M_Document->Terrain);
	// The builder reads the ground from the terrain data; only a match needs the collision and the navmesh.
	const FIntRect Everything = M_Terrain->GetData().GetVertexRect();
	M_Terrain->ApplyHeights(Everything);
	M_Terrain->ApplyWeights(Everything);
}

void UWorldBuilderEditor::ApplyLighting() const
{
	WorldBuilderLight::Apply(M_DefaultLight, M_Document->Lighting);
	// The fog is as bright as the sun makes it.
	ShowFog();
}

// ---------------------------------------------------------------------------------------------------------- Mouse

void UWorldBuilderEditor::PressPrimary(const FWorldBuilderPointer& Pointer)
{
	if (not GetIsReady() || M_Stroke != EStroke::None)
	{
		return;
	}
	M_StrokeStart = Pointer.Ground;
	bM_HasStrokeStart = Pointer.bIsOnGround;
	ClearOtherSelection();
	if (not ShowLayersForPress())
	{
		return;
	}
	M_Mission.SetGridSize(GetSnapSize(Pointer));
	switch (M_Settings.Tool)
	{
	case EWorldBuilderTool::Sculpt:
		GetIsRampTool() ? PressRamp(Pointer) : BeginTerrainStroke(Pointer);
		break;
	case EWorldBuilderTool::Paint:
		GetIsBucket() ? PressBucket(Pointer) : BeginTerrainStroke(Pointer);
		break;
	case EWorldBuilderTool::Objects:
	case EWorldBuilderTool::Units:
	case EWorldBuilderTool::Doodads:
		PressObjects(Pointer);
		break;
	case EWorldBuilderTool::Starts:
		PressStarts(Pointer);
		break;
	case EWorldBuilderTool::Points:
	case EWorldBuilderTool::Enemy:
	case EWorldBuilderTool::Objectives:
	case EWorldBuilderTool::Triggers:
		PressMission(Pointer);
		break;
	case EWorldBuilderTool::Roads:
		PressRoads(Pointer);
		break;
	case EWorldBuilderTool::Light:
		PressLight(Pointer);
		break;
	default:
		break;
	}
}

void UWorldBuilderEditor::HoldPrimary(const FWorldBuilderPointer& Pointer, const float DeltaSeconds)
{
	// These follow the mouse on the screen, also over the sky.
	if (M_Stroke == EStroke::Key)
	{
		return;
	}
	if (M_Stroke == EStroke::Gizmo)
	{
		HoldGizmo(Pointer);
		return;
	}
	if (M_Stroke == EStroke::Marquee)
	{
		M_Marquee.To = Pointer.Screen;
		return;
	}
	if (not Pointer.bIsOnGround)
	{
		// A cliff that comes back onto the map starts anew there.
		M_PreviousStamp.Reset();
		return;
	}
	if (not bM_HasStrokeStart)
	{
		// The top of a tall building can be grabbed with only sky behind it.
		M_StrokeStart = Pointer.Ground;
		bM_HasStrokeStart = true;
	}
	M_Mission.SetGridSize(GetSnapSize(Pointer));
	switch (M_Stroke)
	{
	case EStroke::Terrain:
		HoldTerrainStroke(Pointer, DeltaSeconds);
		break;
	case EStroke::Scatter:
		Scatter(Pointer, Pointer.bShift);
		break;
	case EStroke::MoveObjects:
		HoldMoveObjects(Pointer);
		break;
	case EStroke::Row:
		HoldRow(Pointer);
		break;
	case EStroke::MoveStart:
		HoldMoveStart(Pointer);
		break;
	case EStroke::MoveEnemy:
		M_Mission.HoldEnemy(FVector2D(Pointer.Ground));
		break;
	case EStroke::MovePoint:
		M_Mission.HoldPoint(FVector2D(Pointer.Ground));
		break;
	case EStroke::MoveRoad:
		M_Roads.Hold(FVector2D(Pointer.Ground));
		break;
	case EStroke::MoveFog:
		HoldLight(Pointer);
		break;
	default:
		break;
	}
}

void UWorldBuilderEditor::ReleasePrimary(const FWorldBuilderPointer& Pointer)
{
	const EStroke Finished = M_Stroke;
	if (Finished == EStroke::Key)
	{
		// The mouse button has no part in it.
		return;
	}
	M_Stroke = EStroke::None;
	switch (Finished)
	{
	case EStroke::Terrain:
		EndTerrainStroke(Pointer);
		break;
	case EStroke::Scatter:
	case EStroke::MoveObjects:
		EndObjectStroke();
		break;
	case EStroke::Gizmo:
		EndShapeStroke();
		break;
	case EStroke::Row:
		EndRow();
		break;
	case EStroke::Marquee:
		EndMarquee(Pointer);
		break;
	case EStroke::MoveStart:
		EndStartStroke();
		break;
	case EStroke::MoveEnemy:
		M_Mission.ReleaseEnemy();
		OnChanged.Broadcast();
		break;
	case EStroke::MovePoint:
		M_Mission.ReleasePoint();
		OnChanged.Broadcast();
		break;
	case EStroke::MoveRoad:
		M_Roads.Release();
		OnChanged.Broadcast();
		break;
	case EStroke::MoveFog:
		ReleaseLight();
		break;
	default:
		break;
	}
}

TConstArrayView<EWorldBuilderTool> WorldBuilderTools::Get(const EWorldBuilderMapType Type)
{
	static const EWorldBuilderTool SkirmishTools[] = {
		EWorldBuilderTool::Sculpt, EWorldBuilderTool::Paint, EWorldBuilderTool::Objects, EWorldBuilderTool::Units,
		EWorldBuilderTool::Doodads, EWorldBuilderTool::Starts, EWorldBuilderTool::Light, EWorldBuilderTool::Map,
		EWorldBuilderTool::Roads
	};
	static const EWorldBuilderTool MissionTools[] = {
		EWorldBuilderTool::Sculpt, EWorldBuilderTool::Paint, EWorldBuilderTool::Objects, EWorldBuilderTool::Units,
		EWorldBuilderTool::Doodads, EWorldBuilderTool::Starts, EWorldBuilderTool::Light, EWorldBuilderTool::Map,
		EWorldBuilderTool::Points, EWorldBuilderTool::Enemy,
		EWorldBuilderTool::Objectives, EWorldBuilderTool::EnemyAI, EWorldBuilderTool::Triggers,
		EWorldBuilderTool::Roads, EWorldBuilderTool::Intro
	};
	switch (Type)
	{
	case EWorldBuilderMapType::Mission:
	case EWorldBuilderMapType::Coop:
		return MakeArrayView(MissionTools);
	default:
		return MakeArrayView(SkirmishTools);
	}
}

TOptional<EWorldBuilderPalette> WorldBuilderTools::GetPalette(const EWorldBuilderTool Tool)
{
	switch (Tool)
	{
	case EWorldBuilderTool::Objects: return EWorldBuilderPalette::Objects;
	case EWorldBuilderTool::Units: return EWorldBuilderPalette::Units;
	case EWorldBuilderTool::Doodads: return EWorldBuilderPalette::Doodads;
	default: return TOptional<EWorldBuilderPalette>();
	}
}

EWorldBuilderTool WorldBuilderTools::GetTool(const EWorldBuilderPalette Palette)
{
	switch (Palette)
	{
	case EWorldBuilderPalette::Units: return EWorldBuilderTool::Units;
	case EWorldBuilderPalette::Doodads: return EWorldBuilderTool::Doodads;
	default: return EWorldBuilderTool::Objects;
	}
}

void UWorldBuilderEditor::Cancel()
{
	if (CancelStroke())
	{
		return;
	}
	if (GetIsReplacing())
	{
		bM_IsReplacing = false;
		OnChanged.Broadcast();
		return;
	}
	if (GetIsBucket())
	{
		ToggleBucket();
		return;
	}
	if (not M_RampPoints.IsEmpty())
	{
		M_RampPoints.Reset();
		OnChanged.Broadcast();
		return;
	}
	if (M_Settings.Tool == EWorldBuilderTool::Enemy || M_Settings.Tool == EWorldBuilderTool::Points)
	{
		M_Mission.Cancel();
		OnChanged.Broadcast();
		return;
	}
	if (M_Settings.Tool == EWorldBuilderTool::Triggers)
	{
		M_Mission.GetTriggers().ReturnToScreen();
		OnChanged.Broadcast();
		return;
	}
	if (M_Settings.Tool == EWorldBuilderTool::Roads)
	{
		M_Roads.Cancel();
		OnChanged.Broadcast();
		return;
	}
	if (M_Settings.Tool == EWorldBuilderTool::Light)
	{
		CancelLight();
		return;
	}
	if (not M_Settings.PlaceId.IsNone())
	{
		M_Settings.PlaceId = NAME_None;
		ApplySettings();
		return;
	}
	M_Selection.Reset();
	M_SelectedStart = INDEX_NONE;
	OnChanged.Broadcast();
}

void UWorldBuilderEditor::ApplySettings()
{
	ReleaseKey();
	if (M_Stroke == EStroke::None)
	{
		ClearOtherSelection();
	}
	if (GetIsObjectTool() && IsValid(M_Catalog) && not GetIsPlacing())
	{
		// What was chosen in another tab is not placed from this one.
		M_Settings.PlaceId = NAME_None;
	}
	// The replacement can come from another tab, but not from another tool.
	bM_IsReplacing &= GetIsObjectTool() && not GetIsPlacing();
	if (GetIsValidStage() && not GetIsPlacing())
	{
		M_Stage->SyncObject(AWorldBuilderObjectStage::GhostKey, nullptr);
	}
	if (not GetIsRampTool())
	{
		M_RampPoints.Reset();
	}
	ShowLayersOfTool();
	OnChanged.Broadcast();
}

void UWorldBuilderEditor::ClearOtherSelection()
{
	// Rotate and Delete work on what is selected, so objects and a start are never selected together.
	if (M_Settings.Tool != EWorldBuilderTool::Starts)
	{
		M_SelectedStart = INDEX_NONE;
	}
	if (not GetIsObjectTool())
	{
		M_Selection.Reset();
	}
	FinishToolEdits();
	if (M_Settings.Tool != EWorldBuilderTool::Roads)
	{
		M_Roads.SelectRoad(INDEX_NONE);
	}
	if (M_Settings.Tool != EWorldBuilderTool::Light)
	{
		M_Fog.SetIsPlacing(false);
		M_Lamps.StopPlacing();
	}
	if (M_Settings.Tool != EWorldBuilderTool::Enemy)
	{
		M_Mission.SelectGroup(INDEX_NONE);
	}
	if (M_Settings.Tool != EWorldBuilderTool::Points)
	{
		M_Mission.SelectPoint(INDEX_NONE);
	}
}

void UWorldBuilderEditor::StopStroke()
{
	ReleaseKey();
	// Nothing under the cursor counts any more, so a marquee selects nothing.
	ReleasePrimary(FWorldBuilderPointer());
}

// -------------------------------------------------------------------------------------------------------- Terrain

FWorldBuilderBrushStamp UWorldBuilderEditor::MakeStamp(const FWorldBuilderPointer& Pointer, const float DeltaSeconds) const
{
	FWorldBuilderBrushStamp Stamp;
	Stamp.Center = M_Terrain->WorldToVertex(Pointer.Ground);
	Stamp.Radius = M_Settings.RadiusM * WorldBuilderEditorPrivate::CmPerMetre / M_Terrain->GetQuadSizeCm();
	Stamp.Falloff = M_Settings.Falloff;
	Stamp.Strength = M_Settings.Strength;
	Stamp.Shape = M_Settings.Shape;
	Stamp.DeltaSeconds = DeltaSeconds;
	Stamp.StrokeStart = M_Terrain->WorldToVertex(M_StrokeStart);
	Stamp.StrokeStartHeightCm = M_TerrainBefore.GetInterpolatedHeight(Stamp.StrokeStart);
	Stamp.RampEndHeightCm = M_TerrainBefore.GetInterpolatedHeight(Stamp.Center);
	Stamp.PreviousCenter = M_PreviousStamp;
	Stamp.CliffHeightCm = M_Settings.CliffHeightM * WorldBuilderEditorPrivate::CmPerMetre;
	return Stamp;
}

void UWorldBuilderEditor::BeginTerrainStroke(const FWorldBuilderPointer& Pointer)
{
	if (not Pointer.bIsOnGround)
	{
		return;
	}
	M_TerrainBefore = M_Terrain->GetData();
	M_StrokeRect = FIntRect();
	M_PreviousStamp.Reset();
	M_StrokeSettings = M_Settings;
	M_Stroke = EStroke::Terrain;
}

void UWorldBuilderEditor::HoldTerrainStroke(const FWorldBuilderPointer& Pointer, const float DeltaSeconds)
{
	const FWorldBuilderBrushStamp Stamp = MakeStamp(Pointer, DeltaSeconds);
	FWorldBuilderTerrainData& Data = M_Terrain->GetMutableData();
	const bool bIsPaint = M_StrokeSettings.Tool == EWorldBuilderTool::Paint;
	EWorldBuilderSculptMode Mode = M_StrokeSettings.SculptMode;
	if (Pointer.bShift)
	{
		Mode = WorldBuilderBrush::GetReversed(Mode);
	}
	if (Pointer.bCtrl)
	{
		Mode = EWorldBuilderSculptMode::Smooth;
	}
	FIntRect Changed;
	for (const FWorldBuilderBrushStamp& Each : bIsPaint ? WorldBuilderBrush::Spread(Stamp) : WorldBuilderBrush::Spread(Stamp, Mode))
	{
		Changed = WorldBuilderBrush::UnionRects(Changed, bIsPaint ? WorldBuilderBrush::Paint(Data, M_StrokeSettings.PaintLayer, Each)
		                                                          : WorldBuilderBrush::Sculpt(Data, Mode, Each));
	}
	M_PreviousStamp = Stamp.Center;
	M_StrokeRect = WorldBuilderBrush::UnionRects(M_StrokeRect, Changed);
	ShowTerrainChange(Changed, not bIsPaint, bIsPaint);
}

void UWorldBuilderEditor::EndTerrainStroke(const FWorldBuilderPointer& Pointer)
{
	FWorldBuilderEdit Edit;
	Edit.Label = M_StrokeSettings.Tool == EWorldBuilderTool::Paint ? LOCTEXT("Paint", "Paint") : LOCTEXT("Sculpt", "Sculpt");
	FWorldBuilderHistory::RecordTerrain(M_TerrainBefore, M_Terrain->GetData(), M_StrokeRect, Edit);
	AddEdit(MoveTemp(Edit));
}

void UWorldBuilderEditor::ShowTerrainChange(const FIntRect& Rect, const bool bHeights, const bool bWeights)
{
	if (Rect.Area() <= 0 || not GetIsValidStage() || not GetIsValidRoadMeshes() || not GetIsValidFogSheets())
	{
		return;
	}
	if (bWeights)
	{
		M_Terrain->ApplyWeights(Rect);
	}
	if (not bHeights)
	{
		return;
	}
	M_Terrain->ApplyHeights(Rect);
	M_Overlay.SyncHeights(Rect);
	const FVector2D Min(M_Terrain->VertexToWorld(FVector2D(Rect.Min)));
	const FVector2D Max(M_Terrain->VertexToWorld(FVector2D(Rect.Max)));
	M_Stage->SyncHeights(*M_Document, FBox2D(Min, Max));
	M_RoadMeshes->SyncHeights(FBox2D(Min, Max));
	M_FogSheets->SyncHeights(FBox2D(Min, Max));
	if (GetIsValidLampLights())
	{
		M_LampLights->SyncHeights(FBox2D(Min, Max));
	}
}

void UWorldBuilderEditor::EditTerrain(const FText& Label, const TFunctionRef<void(FWorldBuilderTerrainData&)> Change)
{
	if (not GetIsReady() || M_Stroke != EStroke::None)
	{
		return;
	}
	const FWorldBuilderTerrainData Before = M_Terrain->GetData();
	Change(M_Terrain->GetMutableData());
	const FIntRect All = Before.GetVertexRect();
	FWorldBuilderEdit Edit;
	Edit.Label = Label;
	FWorldBuilderHistory::RecordTerrain(Before, M_Terrain->GetData(), All, Edit);
	ShowTerrainChange(All, not Edit.HeightsAfter.IsEmpty(), not Edit.Layers.IsEmpty());
	AddEdit(MoveTemp(Edit));
}

void UWorldBuilderEditor::PaintSteepGround(const int32 Layer, const float MinSlopeDegrees)
{
	const float QuadCm = GetIsValidTerrain() ? M_Terrain->GetQuadSizeCm() : 0.f;
	EditTerrain(LOCTEXT("PaintSteep", "Paint steep ground"), [=](FWorldBuilderTerrainData& Data)
	{
		if (Layer < 0 || Layer >= Data.GetLayerCount())
		{
			return;
		}
		const FIntPoint Count = Data.GetVertexCount();
		for (int32 Index = 0; Index < Count.X * Count.Y; ++Index)
		{
			if (Data.GetSteepestDegrees(Index % Count.X, Index / Count.X, QuadCm) >= MinSlopeDegrees)
			{
				Data.SetLayerWeight(Layer, Index, FWorldBuilderTerrainData::FullWeight);
			}
		}
	});
}

void UWorldBuilderEditor::FillWithLayer(const int32 Layer)
{
	EditTerrain(LOCTEXT("Fill", "Fill map"), [Layer](FWorldBuilderTerrainData& Data)
	{
		if (Layer < 0 || Layer >= Data.GetLayerCount())
		{
			return;
		}
		for (int32 Index = 0; Index < Data.GetVertexCount().X * Data.GetVertexCount().Y; ++Index)
		{
			Data.SetLayerWeight(Layer, Index, FWorldBuilderTerrainData::FullWeight);
		}
	});
}

void UWorldBuilderEditor::FlattenAll()
{
	EditTerrain(LOCTEXT("FlattenAll", "Flatten map"), [](FWorldBuilderTerrainData& Data)
	{
		for (float& Height : Data.GetMutableHeights())
		{
			Height = 0.f;
		}
	});
}

void UWorldBuilderEditor::LevelRoad()
{
	const FWorldBuilderRoad* const Selected = M_Roads.GetSelectedRoad();
	if (not Selected || not GetIsValidTerrain())
	{
		return;
	}
	const FWorldBuilderRoad Road = *Selected;
	const FVector2D FirstVertex(M_Terrain->VertexToWorld(FVector2D::ZeroVector));
	const double QuadCm = M_Terrain->GetQuadSizeCm();
	EditTerrain(LOCTEXT("LevelRoad", "Level the road"), [&](FWorldBuilderTerrainData& Data)
	{
		WorldBuilderRoads::LevelGround(Data, Road, FirstVertex, QuadCm);
	});
}

FVector2D UWorldBuilderEditor::GetObjectMiddle(const FName CatalogId) const
{
	const FBox Bounds = GetIsValidStage() ? M_Stage->GetObjectBounds(CatalogId) : FBox(ForceInit);
	return Bounds.IsValid ? FVector2D(Bounds.GetCenter()) : FVector2D::ZeroVector;
}

FText UWorldBuilderEditor::FindMirrorProblem() const
{
	return GetIsReady() ? WorldBuilderMirror::FindProblem(*M_Document, M_MirrorOptions, [this](const FName Id)
	{
		return GetObjectMiddle(Id);
	}) : FText();
}

FText UWorldBuilderEditor::Mirror()
{
	FinishToolEdits();
	const FText Problem = FindMirrorProblem();
	if (not GetIsReady() || M_Stroke != EStroke::None || not Problem.IsEmpty())
	{
		return Problem;
	}
	const FWorldBuilderTerrainData Before = M_Terrain->GetData();
	FWorldBuilderEdit Edit;
	Edit.Label = LOCTEXT("Mirror", "Mirror the map");
	WorldBuilderMirror::MirrorTerrain(M_MirrorOptions, M_Terrain->GetQuadSizeCm(), M_Terrain->GetMutableData());
	FWorldBuilderHistory::RecordTerrain(Before, M_Terrain->GetData(), Before.GetVertexRect(), Edit);
	WorldBuilderMirror::MirrorContent(M_MirrorOptions, [this](const FName Id) { return GetObjectMiddle(Id); }, *M_Document, Edit);
	if (Edit.GetIsEmpty())
	{
		return LOCTEXT("MirrorNothing", "Nothing changed: the map is already mirrored like this.");
	}
	ShowEdit(Edit);
	AddEdit(MoveTemp(Edit));
	return FText();
}

// -------------------------------------------------------------------------------------------------------- Objects

FVector2D UWorldBuilderEditor::ClampToMap(const FVector2D& Position) const
{
	const double Half = M_Document->Header.GetHalfExtentCm();
	return FVector2D(FMath::Clamp(Position.X, -Half, Half), FMath::Clamp(Position.Y, -Half, Half));
}

FVector2D UWorldBuilderEditor::LimitMove(const FVector2D& Move) const
{
	FBox2D Covered(ForceInit);
	for (const TPair<int32, TOptional<FWorldBuilderObject>>& Before : M_ObjectsBefore)
	{
		if (Before.Value.IsSet())
		{
			Covered += Before.Value->Position;
		}
	}
	if (not Covered.bIsValid)
	{
		return Move;
	}
	// Each object by itself would be stopped at another moment, and the group would lose its shape.
	const double Half = M_Document->Header.GetHalfExtentCm();
	return FVector2D(FMath::Clamp(Move.X, FMath::Min(-Half - Covered.Min.X, 0.0), FMath::Max(Half - Covered.Max.X, 0.0)),
	                 FMath::Clamp(Move.Y, FMath::Min(-Half - Covered.Min.Y, 0.0), FMath::Max(Half - Covered.Max.Y, 0.0)));
}

FVector2D UWorldBuilderEditor::LimitSnapped(const FVector2D& Move, const double GridCm) const
{
	const FVector2D Limited = LimitMove(Move);
	if (GridCm <= 0.0)
	{
		return Limited;
	}
	return LimitMove(WorldBuilderCopyPlace::StepBackInCells(Move, Limited, GridCm));
}

FWorldBuilderObject UWorldBuilderEditor::MakeObject(const FWorldBuilderCatalogEntry& Entry, const FVector2D& Position) const
{
	constexpr float SmallestRandomScale = 0.8f;
	constexpr float LargestRandomScale = 1.25f;
	constexpr float FullCircle = 360.f;
	FWorldBuilderObject Object;
	Object.CatalogId = Entry.Id;
	Object.Position = ClampToMap(Position);
	Object.Yaw = M_Settings.bRandomYaw ? FMath::FRandRange(0.f, FullCircle) : M_Settings.PlaceYaw;
	if (Entry.bCanScale)
	{
		const float Random = M_Settings.bRandomScale ? FMath::FRandRange(SmallestRandomScale, LargestRandomScale) : 1.f;
		Object.Scale = FMath::Clamp(M_Settings.PlaceScale * Random, WorldBuilderLimits::MinObjectScale,
		                            WorldBuilderLimits::MaxObjectScale);
	}
	if (Entry.GetPalette() == EWorldBuilderPalette::Units)
	{
		Object.Owner = WorldBuilderOwners::Fit(M_Settings.PlaceOwner, M_Document->Header.Type);
		Object.bIsAirborne = M_Settings.bPlaceAirborne && Entry.Category == EWorldBuilderCategory::Aircraft;
	}
	return Object;
}

void UWorldBuilderEditor::PressObjects(const FWorldBuilderPointer& Pointer)
{
	M_ObjectsBefore.Reset();
	bM_IsReplacing = false;
	const FWorldBuilderCatalogEntry* const Entry = M_Catalog->FindEntry(M_Settings.PlaceId);
	if (Entry && Pointer.bIsOnGround)
	{
		if (M_Settings.bScatter && Entry->bCanScatter)
		{
			M_Stroke = EStroke::Scatter;
			M_LastScatter = FVector2D(TNumericLimits<float>::Max());
			Scatter(Pointer, Pointer.bShift);
			return;
		}
		BeginRow(*Entry, Pointer);
		return;
	}
	// The first click selected the object, so its gizmo may lie under the second one.
	if (not Entry && Pointer.bIsDoubleClick && SelectAlikeOnScreen(Pointer))
	{
		return;
	}
	if (not Entry && not GrabGizmo(Pointer))
	{
		PickObjects(Pointer);
	}
}

void UWorldBuilderEditor::PickObjects(const FWorldBuilderPointer& Pointer)
{
	double Distance = 0.0;
	const int32 Picked = M_Stage->PickObject(Pointer.RayStart, Pointer.RayDirection, Distance);
	if (not Pointer.bShift && not M_Selection.Contains(Picked))
	{
		M_Selection.Reset();
	}
	const FWorldBuilderObject* const Object = M_Document->FindObject(Picked);
	if (Object)
	{
		M_Selection.Add(Picked);
		ShowToolOf(*Object);
		RememberSelection();
		M_HeldObject = Picked;
		M_Stroke = EStroke::MoveObjects;
	}
	else
	{
		BeginMarquee(Pointer);
	}
	OnChanged.Broadcast();
}

void UWorldBuilderEditor::PlaceObject(const FName CatalogId, const FVector2D& Position)
{
	const FWorldBuilderCatalogEntry* const Entry = M_Catalog->FindEntry(CatalogId);
	if (not Entry)
	{
		return;
	}
	if (GetCounts().GetRoomFor(CatalogId) == 0)
	{
		OnMapFull.Broadcast();
		return;
	}
	const int32 Key = M_Document->AddObject(MakeObject(*Entry, Position));
	// Counting the whole map again for each object of a stroke would be slow.
	M_Counts.Add(CatalogId);
	++M_CountedObjects;
	M_Stage->SyncObject(Key, M_Document->FindObject(Key));
	M_ObjectsBefore.Add(Key, TOptional<FWorldBuilderObject>());
}

void UWorldBuilderEditor::EraseObject(const FWorldBuilderObject& Object)
{
	if (not M_ObjectsBefore.Contains(Object.Key))
	{
		M_ObjectsBefore.Add(Object.Key, Object);
	}
	M_Document->RemoveObject(Object.Key);
	M_Selection.Remove(Object.Key);
	M_Stage->SyncObject(Object.Key, nullptr);
}

void UWorldBuilderEditor::HoldMoveObjects(const FWorldBuilderPointer& Pointer)
{
	constexpr double DragThresholdCm = 60.0;
	const FVector2D Dragged(Pointer.Ground - M_StrokeStart);
	const double GridCm = GetSnapSize(Pointer);
	const FVector2D Delta = LimitSnapped(SnapMove(Dragged, GridCm), GridCm);
	for (const TPair<int32, TOptional<FWorldBuilderObject>>& Before : M_ObjectsBefore)
	{
		FWorldBuilderObject* const Object = M_Document->FindObject(Before.Key);
		if (not Object || not Before.Value.IsSet())
		{
			continue;
		}
		const bool bHasMoved = Object->Position != Before.Value->Position;
		if (not bHasMoved && Dragged.Size() < DragThresholdCm)
		{
			continue;
		}
		Object->Position = ClampToMap(Before.Value->Position + Delta);
		M_Stage->SyncObject(Object->Key, Object);
	}
}

void UWorldBuilderEditor::EndObjectStroke()
{
	FWorldBuilderEdit Edit;
	Edit.Label = LOCTEXT("Objects", "Objects");
	for (const TPair<int32, TOptional<FWorldBuilderObject>>& Before : M_ObjectsBefore)
	{
		const FWorldBuilderObject* const Now = M_Document->FindObject(Before.Key);
		FWorldBuilderObjectChange Change;
		Change.Before = Before.Value;
		if (Now)
		{
			Change.After = *Now;
		}
		if (Change.Before != Change.After)
		{
			Edit.Objects.Add(MoveTemp(Change));
		}
	}
	M_ObjectsBefore.Reset();
	AddEdit(MoveTemp(Edit));
}

void UWorldBuilderEditor::EditSelection(const FText& Label, const TFunctionRef<void(FWorldBuilderObject&)> Change)
{
	if (not GetIsReady() || M_Stroke != EStroke::None)
	{
		return;
	}
	FWorldBuilderEdit Edit;
	Edit.Label = Label;
	for (const int32 Key : M_Selection)
	{
		FWorldBuilderObject* const Object = M_Document->FindObject(Key);
		if (not Object)
		{
			continue;
		}
		const FWorldBuilderObject Before = *Object;
		Change(*Object);
		Object->Position = ClampToMap(Object->Position);
		if (Before != *Object)
		{
			Edit.Objects.Add({Before, *Object});
			M_Stage->SyncObject(Key, Object);
		}
	}
	AddEdit(MoveTemp(Edit));
}

void UWorldBuilderEditor::RotateSelection(const float DeltaYaw)
{
	using namespace WorldBuilderEditorPrivate;
	if (not GetIsReady() || M_Stroke != EStroke::None)
	{
		return;
	}
	if (GetIsPlacing())
	{
		M_Settings.PlaceYaw = WrapYaw(M_Settings.PlaceYaw + DeltaYaw);
		OnChanged.Broadcast();
		return;
	}
	if (M_Settings.Tool == EWorldBuilderTool::Enemy)
	{
		M_Mission.RotateSelected(DeltaYaw);
		return;
	}
	if (M_Settings.Tool == EWorldBuilderTool::Light)
	{
		RotateLight(DeltaYaw);
		return;
	}
	if (M_SelectedStart != INDEX_NONE)
	{
		const int32 Start = M_SelectedStart;
		EditStarts(LOCTEXT("RotateStart", "Rotate start position"), [=](TArray<FWorldBuilderStart>& Starts)
		{
			Starts[Start].Yaw = WrapYaw(Starts[Start].Yaw + DeltaYaw);
		});
		return;
	}
	// One object and a group both turn around their middle.
	FVector2D Middle = FVector2D::ZeroVector;
	for (const int32 Key : M_Selection)
	{
		const FWorldBuilderObject* const Object = M_Document->FindObject(Key);
		const auto GetMiddle = [this](const FName Id) { return GetObjectMiddle(Id); };
		Middle += Object ? WorldBuilderMirror::GetFootMiddle(*Object, GetMiddle) / M_Selection.Num() : FVector2D::ZeroVector;
	}
	FBox2D Turned(ForceInit);
	for (const int32 Key : M_Selection)
	{
		const FWorldBuilderObject* const Object = M_Document->FindObject(Key);
		Turned += Object ? Middle + (Object->Position - Middle).GetRotated(DeltaYaw) : Middle;
	}
	// A group that turns over the edge of the map moves back as a whole, so it keeps its shape.
	const FVector2D Step = Turned.bIsValid ? FindStepInside(Turned) : FVector2D::ZeroVector;
	EditSelection(LOCTEXT("Rotate", "Rotate"), [=](FWorldBuilderObject& Object)
	{
		Object.Yaw = WrapYaw(Object.Yaw + DeltaYaw);
		Object.Position = Middle + (Object.Position - Middle).GetRotated(DeltaYaw) + Step;
	});
}

void UWorldBuilderEditor::ScaleSelection(const float Factor)
{
	using namespace WorldBuilderLimits;
	if (GetIsPlacing())
	{
		M_Settings.PlaceScale = FMath::Clamp(M_Settings.PlaceScale * Factor, MinObjectScale, MaxObjectScale);
		OnChanged.Broadcast();
		return;
	}
	EditSelection(LOCTEXT("Scale", "Scale"), [this, Factor](FWorldBuilderObject& Object)
	{
		const FWorldBuilderCatalogEntry* const Entry = M_Catalog->FindEntry(Object.CatalogId);
		if (Entry && Entry->bCanScale)
		{
			Object.Scale = FMath::Clamp(Object.Scale * Factor, MinObjectScale, MaxObjectScale);
			Object.LimitSize();
		}
	});
}

void UWorldBuilderEditor::LiftSelection(const float DeltaCm)
{
	EditSelection(LOCTEXT("Lift", "Raise or sink"), [DeltaCm](FWorldBuilderObject& Object)
	{
		constexpr float Max = WorldBuilderLimits::MaxObjectLiftCm;
		Object.LiftCm = FMath::Clamp(Object.LiftCm + DeltaCm, -Max, Max);
	});
}

void UWorldBuilderEditor::DeleteSelection()
{
	if (not GetIsReady() || M_Stroke != EStroke::None)
	{
		return;
	}
	if (M_Settings.Tool == EWorldBuilderTool::Enemy)
	{
		M_Mission.DeleteSelected();
		return;
	}
	if (M_Settings.Tool == EWorldBuilderTool::Points)
	{
		M_Mission.DeleteSelectedPoint();
		return;
	}
	if (M_Settings.Tool == EWorldBuilderTool::Roads)
	{
		M_Roads.DeleteSelected();
		return;
	}
	if (M_Settings.Tool == EWorldBuilderTool::Light)
	{
		DeleteLight();
		return;
	}
	if (M_SelectedStart != INDEX_NONE)
	{
		const int32 Start = M_SelectedStart;
		M_SelectedStart = INDEX_NONE;
		FWorldBuilderEdit Edit;
		Edit.Label = LOCTEXT("DeleteStart", "Delete start position");
		Edit.StartsBefore = M_Document->Header.Starts;
		WorldBuilderStartOwners::RemoveStart(*M_Document, Start, Edit);
		Edit.StartsAfter = M_Document->Header.Starts;
		ShowEdit(Edit);
		AddEdit(MoveTemp(Edit));
		return;
	}
	FWorldBuilderEdit Edit;
	Edit.Label = LOCTEXT("Delete", "Delete");
	TSet<int32> Gone;
	for (const int32 Key : M_Selection)
	{
		if (const FWorldBuilderObject* Object = M_Document->FindObject(Key))
		{
			Edit.Objects.Add({*Object, TOptional<FWorldBuilderObject>()});
			Gone.Add(Key);
			M_Stage->SyncObject(Key, nullptr);
		}
	}
	M_Document->RemoveObjects(Gone);
	M_Selection.Reset();
	AddEdit(MoveTemp(Edit));
}

void UWorldBuilderEditor::DuplicateSelection()
{
	if (not GetIsReady() || M_Stroke != EStroke::None)
	{
		return;
	}
	if (M_Settings.Tool == EWorldBuilderTool::Light)
	{
		DuplicateLight();
		return;
	}
	TArray<FWorldBuilderObject> Objects;
	for (const int32 Key : M_Selection)
	{
		if (const FWorldBuilderObject* Object = M_Document->FindObject(Key))
		{
			Objects.Add(*Object);
		}
	}
	constexpr double OffsetCm = WorldBuilderEditorPrivate::DuplicateOffsetCm;
	if (Objects.IsEmpty())
	{
		return;
	}
	// A copy can land on an earlier copy, but also on another one of the originals.
	const FWorldBuilderCopyFinder Finder(M_Document->Objects);
	const auto GetIsTaken = [&Objects, &Finder](const FVector2D& Offset)
	{
		return Objects.ContainsByPredicate([&](const FWorldBuilderObject& Each) { return Finder.GetHasEqualAt(Each, Each.Position + Offset); });
	};
	// Copies of what stands on the grid stand on it too.
	AddCopies(LOCTEXT("Duplicate", "Duplicate"), Objects, WorldBuilderCopyPlace::FindFreeBeside(
		WorldBuilderEditorPrivate::GetCovered(Objects),
		M_View.bSnaps ? WorldBuilderGrid::GetWholeCells(OffsetCm, M_View.GetGridSizeCm()) : OffsetCm, M_Document->Header.GetHalfExtentCm(),
		GetIsTaken, M_View.bSnaps));
}

bool UWorldBuilderEditor::GetCanCopy() const
{
	const bool bIsForLight = M_Settings.Tool == EWorldBuilderTool::Light;
	return bIsForLight ? M_Fog.GetSelected() || M_Lamps.GetSelected() : not M_Selection.IsEmpty();
}

void UWorldBuilderEditor::CopySelection()
{
	if (not GetIsReady() || not GetCanCopy())
	{
		return;
	}
	M_CopiedObjects.Reset();
	M_CopiedFog.Reset();
	M_CopiedLamp.Reset();
	if (M_Settings.Tool == EWorldBuilderTool::Light)
	{
		CopyLight();
		return;
	}
	for (const int32 Key : M_Selection)
	{
		if (const FWorldBuilderObject* Object = M_Document->FindObject(Key))
		{
			M_CopiedObjects.Add(*Object);
		}
	}
}

void UWorldBuilderEditor::Paste(const FVector2D& Center)
{
	if (not GetIsReady() || M_Stroke != EStroke::None || PasteLight(Center) || M_CopiedObjects.IsEmpty())
	{
		return;
	}
	// The pasted objects are selected, which only the tool that places them shows.
	ShowToolOf(M_CopiedObjects[0]);
	M_Settings.PlaceId = NAME_None;
	ApplySettings();
	const FBox2D Covered = WorldBuilderEditorPrivate::GetCovered(M_CopiedObjects);
	const FVector2D Offset = Center - Covered.GetCenter();
	// At the edge, copies on the grid go back to the nearest crossings that are on the map.
	AddCopies(LOCTEXT("Paste", "Paste"), M_CopiedObjects, WorldBuilderCopyPlace::KeepOnMapInCells(Covered,
		Offset + FindStepToGrid(M_CopiedObjects, Offset), M_Document->Header.GetHalfExtentCm(), M_View.bSnaps ? M_View.GetGridSizeCm() : 0.0));
}

const FWorldBuilderObjectCounts& UWorldBuilderEditor::GetCounts() const
{
	const bool bIsCounted = M_CountedObjects == M_Document->Objects.Num() && M_CountedAt == M_History.GetRevision();
	if (not bIsCounted)
	{
		M_Counts = WorldBuilderObjectCounts::Count(M_Document->Objects);
		M_CountedObjects = M_Document->Objects.Num();
		M_CountedAt = M_History.GetRevision();
	}
	return M_Counts;
}

void UWorldBuilderEditor::AddCopies(const FText& Label, const TArray<FWorldBuilderObject>& Objects, const FVector2D& Offset)
{
	if (Objects.IsEmpty())
	{
		return;
	}
	FWorldBuilderObjectCounts Counts = GetCounts();
	for (const FWorldBuilderObject& Object : Objects)
	{
		Counts.Add(Object.CatalogId);
	}
	if (not Counts.GetFits())
	{
		OnMapFull.Broadcast();
		return;
	}
	// Stopped at the edge one by one, they would lose their distances.
	const FVector2D Step = WorldBuilderCopyPlace::KeepOnMap(WorldBuilderEditorPrivate::GetCovered(Objects), Offset,
	                                                        M_Document->Header.GetHalfExtentCm());
	FWorldBuilderEdit Edit;
	Edit.Label = Label;
	TSet<int32> Copies;
	for (const FWorldBuilderObject& Object : Objects)
	{
		FWorldBuilderObject Copy = Object;
		Copy.Key = INDEX_NONE;
		Copy.Position = ClampToMap(Copy.Position + Step);
		Copy.Key = M_Document->AddObject(Copy);
		Copies.Add(Copy.Key);
		if (const FWorldBuilderCatalogEntry* const Entry = M_Catalog->FindEntry(Copy.CatalogId))
		{
			ShowLayers({WorldBuilderLayers::Get(Entry->GetPalette())});
		}
		Edit.Objects.Add({TOptional<FWorldBuilderObject>(), Copy});
		M_Stage->SyncObject(Copy.Key, &Copy);
	}
	M_Selection = MoveTemp(Copies);
	AddEdit(MoveTemp(Edit));
}

void UWorldBuilderEditor::SelectAll()
{
	if (not GetIsReady() || M_Stroke != EStroke::None)
	{
		return;
	}
	for (const FWorldBuilderObject& Object : M_Document->Objects)
	{
		if (GetIsOfTool(Object))
		{
			M_Selection.Add(Object.Key);
		}
	}
	OnChanged.Broadcast();
}

// -------------------------------------------------------------------------------------------------------- Mission

void UWorldBuilderEditor::PressMission(const FWorldBuilderPointer& Pointer)
{
	const FVector2D Ground(Pointer.Ground);
	const bool bIsTrigger = M_Settings.Tool == EWorldBuilderTool::Triggers;
	if (bIsTrigger || M_Settings.Tool == EWorldBuilderTool::Objectives)
	{
		double Distance = 0.0;
		const FWorldBuilderObject* const Picked =
			M_Document->FindObject(M_Stage->PickObject(Pointer.RayStart, Pointer.RayDirection, Distance));
		bIsTrigger ? M_Mission.GetTriggers().Press(Ground, Picked) : M_Mission.PressObjective(Ground, Picked);
	}
	else if (Pointer.bIsOnGround && M_Settings.Tool == EWorldBuilderTool::Points)
	{
		M_Mission.PressPoint(Ground);
		M_Stroke = EStroke::MovePoint;
	}
	else if (Pointer.bIsOnGround)
	{
		M_Mission.PressEnemy(Ground);
		M_Stroke = EStroke::MoveEnemy;
	}
	OnChanged.Broadcast();
}

// ---------------------------------------------------------------------------------------------------------- Roads

void UWorldBuilderEditor::PressRoads(const FWorldBuilderPointer& Pointer)
{
	if (not Pointer.bIsOnGround)
	{
		return;
	}
	M_Roads.Press(FVector2D(Pointer.Ground), Pointer.bShift);
	M_Stroke = EStroke::MoveRoad;
	OnChanged.Broadcast();
}

void UWorldBuilderEditor::ShowRoads() const
{
	if (GetIsValidRoadMeshes())
	{
		M_RoadMeshes->Sync(M_Document->Roads);
	}
}

void UWorldBuilderEditor::FinishToolEdits()
{
	M_Mission.FinishEdit();
	M_Roads.FinishEdit();
	M_Fog.FinishEdit();
	M_Lamps.FinishEdit();
	FinishLighting();
	FinishLightFunction();
}

void UWorldBuilderEditor::SetMapType(const EWorldBuilderMapType Type)
{
	if (not GetIsReady() || M_Stroke != EStroke::None)
	{
		return;
	}
	M_Document->Header.Type = Type;
	M_MirrorOptions = FWorldBuilderMirrorOptions::MakeFor(Type);
	bM_IsMirrorOn = false;
	bM_HasChosenMirror = false;
	M_Settings.PlaceOwner = WorldBuilderOwners::Fit(M_Settings.PlaceOwner, Type);
	if (not WorldBuilderTools::Get(Type).Contains(M_Settings.Tool))
	{
		M_Settings.Tool = EWorldBuilderTool::Map;
	}
	ApplySettings();
	MarkChanged();
}

// --------------------------------------------------------------------------------------------------------- Starts

int32 UWorldBuilderEditor::FindStartNear(const FVector& Ground) const
{
	return WorldBuilderMirror::FindStart(M_Document->Header.Starts, FVector2D(Ground), WorldBuilderEditorPrivate::StartPickRadiusCm);
}

void UWorldBuilderEditor::EndStartStroke()
{
	FWorldBuilderEdit Edit;
	Edit.Label = LOCTEXT("MoveStart", "Move start position");
	if (M_StartsBefore != M_Document->Header.Starts)
	{
		Edit.StartsBefore = M_StartsBefore;
		Edit.StartsAfter = M_Document->Header.Starts;
	}
	AddEdit(MoveTemp(Edit));
}

void UWorldBuilderEditor::PressStarts(const FWorldBuilderPointer& Pointer)
{
	if (GrabGizmo(Pointer) || not Pointer.bIsOnGround)
	{
		return;
	}
	M_StartsBefore = M_Document->Header.Starts;
	M_SelectedStart = FindStartNear(Pointer.Ground);
	const FVector2D Position = M_Document->Header.ClampStart(SnapStart(FVector2D(Pointer.Ground), GetSnapSize(Pointer)));
	if (M_SelectedStart == INDEX_NONE)
	{
		// Near the edge or on a coarse grid a new start would come where one stands already.
		M_SelectedStart = FindStartNear(FVector(Position, 0.0));
	}
	const bool bCanAdd = M_StartsBefore.Num() < WorldBuilderLimits::MaxStartPositions;
	if (M_SelectedStart == INDEX_NONE && bCanAdd)
	{
		// A new base looks at the middle of the map.
		const float Yaw = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(-Position.Y, -Position.X)));
		M_Document->Header.Starts.Add({Position, Yaw});
		M_SelectedStart = M_Document->Header.Starts.Num() - 1;
	}
	if (M_SelectedStart != INDEX_NONE)
	{
		M_Stroke = EStroke::MoveStart;
		M_StrokeStart = FVector(M_Document->Header.Starts[M_SelectedStart].Position, 0.0) - Pointer.Ground;
	}
	OnChanged.Broadcast();
}

void UWorldBuilderEditor::HoldMoveStart(const FWorldBuilderPointer& Pointer)
{
	if (M_Document->Header.Starts.IsValidIndex(M_SelectedStart))
	{
		// M_StrokeStart holds where inside the ring the player took hold of it.
		M_Document->Header.Starts[M_SelectedStart].Position =
			M_Document->Header.ClampStart(SnapStart(FVector2D(Pointer.Ground + M_StrokeStart), GetSnapSize(Pointer)));
	}
}

void UWorldBuilderEditor::EditStarts(const FText& Label, const TFunctionRef<void(TArray<FWorldBuilderStart>&)> Change)
{
	FWorldBuilderEdit Edit;
	Edit.Label = Label;
	Edit.StartsBefore = M_Document->Header.Starts;
	Change(M_Document->Header.Starts);
	Edit.StartsAfter = M_Document->Header.Starts;
	AddEdit(MoveTemp(Edit));
}

// ------------------------------------------------------------------------------------------------ Light, undo, save

void UWorldBuilderEditor::SetLighting(const FWorldBuilderLighting& Lighting, const bool bIsFinalValue)
{
	if (not GetIsReady())
	{
		return;
	}
	if (not M_LightingBefore.IsSet())
	{
		M_LightingBefore = M_Document->Lighting;
	}
	M_Document->Lighting = Lighting;
	ApplyLighting();
	if (bIsFinalValue)
	{
		FinishLighting();
	}
}

void UWorldBuilderEditor::FinishLighting()
{
	if (not M_LightingBefore.IsSet())
	{
		return;
	}
	FWorldBuilderEdit Edit;
	Edit.Label = LOCTEXT("Light", "Light");
	if (M_LightingBefore.GetValue() != M_Document->Lighting)
	{
		Edit.LightingBefore = M_LightingBefore;
		Edit.LightingAfter = M_Document->Lighting;
	}
	M_LightingBefore.Reset();
	AddEdit(MoveTemp(Edit));
}

void UWorldBuilderEditor::AddEdit(FWorldBuilderEdit&& Edit, const bool bMayMirror)
{
	if (not Edit.GetIsEmpty())
	{
		for (const FWorldBuilderObjectChange& Change : Edit.Objects)
		{
			M_LastPlacedKey = not Change.Before.IsSet() && Change.After.IsSet() ? Change.After->Key : M_LastPlacedKey;
		}
		Edit.bIsWhileMirroring = bM_IsMirrorOn;
		TArray<FWorldBuilderEdit> Copies = bMayMirror ? MirrorEdit(Edit) : TArray<FWorldBuilderEdit>();
		M_History.Add(MoveTemp(Edit));
		for (FWorldBuilderEdit& Copy : Copies)
		{
			M_History.Add(MoveTemp(Copy));
		}
		NoteChange();
	}
	OnChanged.Broadcast();
}

void UWorldBuilderEditor::Undo()
{
	if (not GetIsReady() || M_Stroke != EStroke::None)
	{
		return;
	}
	FinishToolEdits();
	const FWorldBuilderEdit* Edit = nullptr;
	do
	{
		Edit = M_History.Undo(*M_Document, M_Terrain->GetMutableData());
		if (Edit)
		{
			// The sides differ again, so copying single changes would no longer keep them equal.
			bM_IsMirrorOn &= Edit->bIsWhileMirroring;
			constexpr bool bIsUndo = true;
			ShowEdit(*Edit, bIsUndo);
			MarkChanged();
		}
	}
	while (Edit && Edit->bFollowsPrevious);
}

void UWorldBuilderEditor::Redo()
{
	if (not GetIsReady() || M_Stroke != EStroke::None)
	{
		return;
	}
	FinishToolEdits();
	do
	{
		if (const FWorldBuilderEdit* const Edit = M_History.Redo(*M_Document, M_Terrain->GetMutableData()))
		{
			// As in Undo: this change was made on one side only.
			bM_IsMirrorOn &= Edit->bIsWhileMirroring;
			ShowEdit(*Edit);
			MarkChanged();
		}
	}
	while (M_History.GetDoesNextFollow());
}

void UWorldBuilderEditor::ShowEdit(const FWorldBuilderEdit& Edit, const bool bIsUndo)
{
	ShowTerrainChange(Edit.TerrainRect, not Edit.HeightsAfter.IsEmpty(), not Edit.Layers.IsEmpty());
	for (const FWorldBuilderObjectChange& Change : Edit.Objects)
	{
		const int32 Key = Change.After.IsSet() ? Change.After->Key : Change.Before->Key;
		const FWorldBuilderObject* const Object = M_Document->FindObject(Key);
		M_Stage->SyncObject(Key, Object);
		// Undo can bring one back that is hidden now; Delete must not take away what nobody sees.
		if (not Object || not GetIsObjectShown(*Object))
		{
			M_Selection.Remove(Key);
		}
	}
	if (Edit.StartsAfter.IsSet())
	{
		M_SelectedStart = INDEX_NONE;
	}
	if (Edit.LightingAfter.IsSet())
	{
		ApplyLighting();
	}
	if (Edit.MissionAfter.IsSet())
	{
		const TOptional<FWorldBuilderMission>& Before = bIsUndo ? Edit.MissionAfter : Edit.MissionBefore;
		M_Mission.CheckSelection(Before.GetPtrOrNull());
	}
	if (Edit.RoadsAfter.IsSet())
	{
		ShowRoads();
		M_Roads.CheckSelection();
	}
	if (Edit.FogAfter.IsSet())
	{
		ShowFog();
		M_Fog.CheckSelection();
	}
	ShowLightEdit(Edit);
}

float UWorldBuilderEditor::GetObjectRadius(const FName CatalogId) const
{
	const FBox Bounds = GetIsValidStage() ? M_Stage->GetObjectBounds(CatalogId) : FBox(ForceInit);
	return Bounds.IsValid ? static_cast<float>(FMath::Max(FMath::Max(-Bounds.Min.X, Bounds.Max.X),
	                                                      FMath::Max(-Bounds.Min.Y, Bounds.Max.Y))) : 0.f;
}

FWorldBuilderFoot UWorldBuilderEditor::GetObjectFoot(const FName CatalogId) const
{
	const FBox Bounds = GetIsValidStage() ? M_Stage->GetObjectBounds(CatalogId) : FBox(ForceInit);
	if (not Bounds.IsValid)
	{
		return FWorldBuilderFoot(0.f);
	}
	return FWorldBuilderFoot(static_cast<float>(FMath::Max(Bounds.GetExtent().X, Bounds.GetExtent().Y)), FVector2D(Bounds.GetCenter()));
}

void UWorldBuilderEditor::NoteChange()
{
	bM_HasUnsavedChanges = true;
	++M_ChangeCount;
	bM_IsReplacing = false;
}

void UWorldBuilderEditor::MarkChanged()
{
	NoteChange();
	OnChanged.Broadcast();
}

void UWorldBuilderEditor::MarkSaved()
{
	bM_HasUnsavedChanges = false;
	OnChanged.Broadcast();
}

void UWorldBuilderEditor::SyncDocument()
{
	if (GetIsReady())
	{
		FinishToolEdits();
		M_Document->Terrain = M_Terrain->GetData();
	}
}

FWorldBuilderDocument UWorldBuilderEditor::CopyDocument()
{
	if (not GetIsReady())
	{
		return FWorldBuilderDocument();
	}
	// The ground in the document is an old one until SyncDocument, and it is most of the map: set aside, it is not copied.
	FWorldBuilderTerrainData OldTerrain = MoveTemp(M_Document->Terrain);
	FWorldBuilderDocument Copy = *M_Document;
	M_Document->Terrain = MoveTemp(OldTerrain);
	Copy.Terrain = M_Terrain->GetData();
	return Copy;
}

// --------------------------------------------------------------------------------------------------------- Guides

void UWorldBuilderEditor::SyncGhost(const FWorldBuilderPointer& Pointer)
{
	const FWorldBuilderCatalogEntry* const Entry = M_Catalog->FindEntry(M_Settings.PlaceId);
	const bool bIsScatter = Entry && M_Settings.bScatter && Entry->bCanScatter;
	if (not Entry || bIsScatter || not Pointer.bIsOnGround || M_Stroke == EStroke::Row)
	{
		M_Stage->SyncObject(AWorldBuilderObjectStage::GhostKey, nullptr);
		return;
	}
	FWorldBuilderObject Ghost;
	Ghost.CatalogId = Entry->Id;
	Ghost.Position = GetPlacePosition(Pointer);
	Ghost.Yaw = M_Settings.PlaceYaw;
	Ghost.Scale = Entry->bCanScale ? M_Settings.PlaceScale : 1.f;
	Ghost.bIsAirborne = M_Settings.bPlaceAirborne && Entry->Category == EWorldBuilderCategory::Aircraft;
	M_Stage->SyncObject(AWorldBuilderObjectStage::GhostKey, &Ghost);
	M_Stage->AddObjectFrame(AWorldBuilderObjectStage::GhostKey, WorldBuilderEditorPrivate::BrushColor,
	                        WorldBuilderEditorPrivate::GuideWidthCm);
}

void UWorldBuilderEditor::DrawStarts() const
{
	using namespace WorldBuilderEditorPrivate;
	const TArray<FWorldBuilderStart>& Starts = M_Document->Header.Starts;
	for (int32 Index = 0; Index < Starts.Num(); ++Index)
	{
		const FLinearColor Color = GetStartColor(Index);
		const float WidthCm = Index == M_SelectedStart ? GuideWidthCm * 3.f : GuideWidthCm * 1.5f;
		const FVector Ground(Starts[Index].Position, M_Terrain->GetGroundZ(FVector(Starts[Index].Position, 0.0)));
		M_Stage->AddGroundRing(Starts[Index].Position, StartRadiusCm, Color, WidthCm);
		M_Stage->AddLine(Ground, Ground + FVector(0.0, 0.0, PoleHeightCm), Color, PoleWidthCm);
		// The way the base looks.
		const FVector Forward = FRotator(0.0, Starts[Index].Yaw, 0.0).Vector();
		const FVector Lift(0.0, 0.0, PoleWidthCm);
		M_Stage->AddLine(Ground + Lift, Ground + Lift + Forward * StartRadiusCm, Color, WidthCm);
	}
}

bool UWorldBuilderEditor::GetIsCliffBrush() const
{
	return M_Settings.Tool == EWorldBuilderTool::Sculpt && (M_Settings.SculptMode == EWorldBuilderSculptMode::CliffUp
		|| M_Settings.SculptMode == EWorldBuilderSculptMode::CliffDown);
}

void UWorldBuilderEditor::DrawContentGuides(const FWorldBuilderPointer& Pointer) const
{
	if (GetIsShown(EWorldBuilderLayer::Starts))
	{
		DrawStarts();
	}
	DrawMirrorLines();
	DrawRamp(Pointer);
	DrawFog(Pointer);
	DrawLight(Pointer);
	if (M_Document->Header.Type != EWorldBuilderMapType::Skirmish && GetIsShown(EWorldBuilderLayer::Points))
	{
		M_Mission.DrawGroups(*M_Stage, *M_Terrain);
		M_Mission.DrawPoints(*M_Stage, *M_Terrain);
	}
	if (M_Settings.Tool == EWorldBuilderTool::Enemy && Pointer.bIsOnGround)
	{
		M_Mission.DrawSnap(FVector2D(Pointer.Ground), *M_Stage);
	}
	if (M_Settings.Tool == EWorldBuilderTool::Roads)
	{
		TOptional<FVector2D> Cursor;
		if (Pointer.bIsOnGround)
		{
			Cursor = FVector2D(Pointer.Ground);
		}
		M_Roads.Draw(Cursor, *M_Stage, *M_Terrain);
	}
	if (M_Settings.Tool == EWorldBuilderTool::Objectives)
	{
		M_Mission.DrawObjective(*M_Stage);
	}
	if (M_Settings.Tool == EWorldBuilderTool::Triggers)
	{
		M_Mission.GetTriggers().Draw(*M_Stage);
	}
	if (M_Settings.Tool == EWorldBuilderTool::Intro)
	{
		M_Mission.DrawShots(*M_Stage, *M_Terrain);
	}
}

void UWorldBuilderEditor::HideGuides()
{
	if (not GetIsReady())
	{
		return;
	}
	M_Overlay.SetIsSuspended(true);
	M_Stage->ClearLines();
	M_Stage->FlushLines();
}

void UWorldBuilderEditor::DrawBrush(const FWorldBuilderPointer& Pointer) const
{
	using namespace WorldBuilderEditorPrivate;
	const bool bIsTerrainTool = M_Settings.Tool == EWorldBuilderTool::Sculpt || M_Settings.Tool == EWorldBuilderTool::Paint;
	const FWorldBuilderCatalogEntry* const Entry = M_Catalog->FindEntry(M_Settings.PlaceId);
	const bool bIsScatter = GetIsObjectTool() && Entry && Entry->bCanScatter && M_Settings.bScatter;
	if (not Pointer.bIsOnGround || GetIsBucket() || (not bIsTerrainTool && not bIsScatter))
	{
		return;
	}
	const FLinearColor& Color = bIsScatter && Pointer.bShift ? EraseColor : BrushColor;
	const float RadiusCm = M_Settings.RadiusM * CmPerMetre;
	const FVector2D Center(Pointer.Ground);
	const float InnerCm = RadiusCm * (1.f - M_Settings.Falloff);
	if (bIsScatter)
	{
		M_Stage->AddGroundRing(Center, RadiusCm, Color, GuideWidthCm);
		M_Stage->AddGroundRing(Center, InnerCm, Color, GuideWidthCm * 0.5f);
		return;
	}
	DrawBrushOutline(Center, RadiusCm, Color, GuideWidthCm);
	// A cliff has no soft edge.
	if (not GetIsCliffBrush())
	{
		DrawBrushOutline(Center, InnerCm, Color, GuideWidthCm * 0.5f);
	}
}

void UWorldBuilderEditor::DrawBrushOutline(const FVector2D& Center, const float RadiusCm, const FLinearColor& Color,
                                           const float WidthCm) const
{
	if (M_Settings.Shape != EWorldBuilderBrushShape::Square)
	{
		M_Stage->AddGroundRing(Center, RadiusCm, Color, WidthCm);
		return;
	}
	const TArray<FVector2D> Corners = {
		Center + FVector2D(-RadiusCm, -RadiusCm), Center + FVector2D(RadiusCm, -RadiusCm), Center + FVector2D(RadiusCm, RadiusCm),
		Center + FVector2D(-RadiusCm, RadiusCm), Center + FVector2D(-RadiusCm, -RadiusCm)
	};
	M_Stage->AddGroundPath(Corners, Color, WidthCm);
}

void UWorldBuilderEditor::DrawGuides(const FWorldBuilderPointer& Pointer)
{
	using namespace WorldBuilderEditorPrivate;
	if (not GetIsReady())
	{
		return;
	}
	M_Pointer = Pointer;
	M_Overlay.SetIsSuspended(false);
	TickPathing();
	UpdateGizmo(Pointer);
	M_Stage->ClearLines();
	DrawContentGuides(Pointer);
	// Frames follow the ground, which takes too long for a whole map every tick.
	constexpr int32 MaxFrames = 300;
	int32 Frames = 0;
	for (const int32 Key : M_Selection)
	{
		if (++Frames > MaxFrames)
		{
			break;
		}
		M_Stage->AddObjectFrame(Key, SelectionColor, GuideWidthCm);
	}
	DrawBrush(Pointer);
	if (GetIsObjectTool())
	{
		SyncGhost(Pointer);
	}
	M_Stage->FlushLines();
}

#undef LOCTEXT_NAMESPACE
