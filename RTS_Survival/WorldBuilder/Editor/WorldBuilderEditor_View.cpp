// Copyright (C) Bas Blokzijl - All rights reserved.

// How the player looks at the map while building: hidden layers, the grid with its snapping, and the pathing overlay.

#include "WorldBuilderEditor.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderFogSheets.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderLampLights.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderRoadMeshes.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

namespace WorldBuilderEditorViewPrivate
{
	// A click that shakes a little does not pull a thing onto the grid.
	constexpr double DragStartCm = 60.0;
	constexpr EWorldBuilderPalette Palettes[] = {
		EWorldBuilderPalette::Objects, EWorldBuilderPalette::Units, EWorldBuilderPalette::Doodads
	};
}

// --------------------------------------------------------------------------------------------------------- Layers

void UWorldBuilderEditor::ChangeView(const TFunctionRef<void(FWorldBuilderViewOptions&)> Change)
{
	if (not GetIsReady() || M_Stroke != EStroke::None)
	{
		return;
	}
	const bool bShowedPathing = M_View.bShowsPathing;
	Change(M_View);
	if (M_View.bShowsPathing && not bShowedPathing)
	{
		constexpr bool bAtOnce = true;
		M_Pathing.MarkOld(bAtOnce);
	}
	DeselectHidden();
	// What is hidden now stays so until the player chooses another tool.
	M_ToolOfView = M_Settings.Tool;
	ApplyView();
	OnChanged.Broadcast();
}

void UWorldBuilderEditor::SetShowsEverything(const bool bShowsEverything)
{
	if (GetIsReady())
	{
		bM_ShowsEverything = bShowsEverything;
		ApplyView();
	}
}

void UWorldBuilderEditor::ApplyView()
{
	const auto GetIsLayerShown = [this](const EWorldBuilderLayer Layer) { return bM_ShowsEverything || GetIsShown(Layer); };
	if (GetIsValidStage())
	{
		for (const EWorldBuilderPalette Palette : WorldBuilderEditorViewPrivate::Palettes)
		{
			M_Stage->SetIsPaletteShown(Palette, GetIsLayerShown(WorldBuilderLayers::Get(Palette)));
		}
	}
	const TPair<AActor*, EWorldBuilderLayer> Actors[] = {
		{M_RoadMeshes, EWorldBuilderLayer::Roads}, {M_FogSheets, EWorldBuilderLayer::Fog}, {M_LampLights, EWorldBuilderLayer::Lights}
	};
	for (const TPair<AActor*, EWorldBuilderLayer>& Entry : Actors)
	{
		const bool bIsHidden = not GetIsLayerShown(Entry.Value);
		if (IsValid(Entry.Key) && Entry.Key->IsHidden() != bIsHidden)
		{
			Entry.Key->SetActorHiddenInGame(bIsHidden);
		}
	}
	M_Overlay.SetGridSize(M_View.bShowsGrid ? M_View.GetGridSizeCm() : 0.0);
	if (not M_View.bShowsPathing && M_Overlay.GetShowsPathing())
	{
		M_Overlay.HidePathing();
	}
}

bool UWorldBuilderEditor::GetIsObjectShown(const FWorldBuilderObject& Object) const
{
	const FWorldBuilderCatalogEntry* const Entry = IsValid(M_Catalog) ? M_Catalog->FindEntry(Object.CatalogId) : nullptr;
	return not Entry || GetIsShown(WorldBuilderLayers::Get(Entry->GetPalette()));
}

void UWorldBuilderEditor::DeselectHidden()
{
	if (M_View.GetShowsAll())
	{
		return;
	}
	FinishToolEdits();
	for (TSet<int32>::TIterator Key = M_Selection.CreateIterator(); Key; ++Key)
	{
		const FWorldBuilderObject* const Object = M_Document->FindObject(*Key);
		if (not Object || not GetIsObjectShown(*Object))
		{
			Key.RemoveCurrent();
		}
	}
	const TOptional<EWorldBuilderPalette> Palette = WorldBuilderTools::GetPalette(M_Settings.Tool);
	if (Palette.IsSet() && not GetIsShown(WorldBuilderLayers::Get(Palette.GetValue())))
	{
		M_Settings.PlaceId = NAME_None;
		M_Stage->SyncObject(AWorldBuilderObjectStage::GhostKey, nullptr);
	}
	if (not GetIsShown(EWorldBuilderLayer::Starts))
	{
		M_SelectedStart = INDEX_NONE;
	}
	if (not GetIsShown(EWorldBuilderLayer::Roads))
	{
		M_Roads.SelectRoad(INDEX_NONE);
	}
	if (not GetIsShown(EWorldBuilderLayer::Fog))
	{
		M_Fog.SetIsPlacing(false);
		M_Fog.Select(INDEX_NONE);
	}
	if (not GetIsShown(EWorldBuilderLayer::Lights))
	{
		M_Lamps.StopPlacing();
		M_Lamps.Select(INDEX_NONE);
	}
	if (not GetIsShown(EWorldBuilderLayer::Points))
	{
		M_Mission.SelectGroup(INDEX_NONE);
		M_Mission.SelectPoint(INDEX_NONE);
	}
}

void UWorldBuilderEditor::ShowLayers(const TArray<EWorldBuilderLayer>& Layers)
{
	const bool bIsOneHidden = Layers.ContainsByPredicate([this](const EWorldBuilderLayer Layer) { return not GetIsShown(Layer); });
	if (not bIsOneHidden)
	{
		return;
	}
	for (const EWorldBuilderLayer Layer : Layers)
	{
		M_View.SetIsShown(Layer, true);
	}
	ApplyView();
}

void UWorldBuilderEditor::ShowLayersOfTool()
{
	// This runs after every change of a setting; only another tool or a chosen object brings its things back.
	if (M_ToolOfView != M_Settings.Tool || GetIsPlacing())
	{
		M_ToolOfView = M_Settings.Tool;
		ShowLayers(WorldBuilderLayers::GetOfTool(M_Settings.Tool));
	}
}

bool UWorldBuilderEditor::GetIsChanging() const
{
	return M_Mission.GetIsChanging() || M_Roads.GetIsChanging() || M_Lamps.GetIsChanging() || M_Fog.GetIsChanging()
		|| M_LightingBefore.IsSet() || M_LightFunctionBefore.IsSet();
}

bool UWorldBuilderEditor::ShowLayersForPress()
{
	const TArray<EWorldBuilderLayer> Layers = WorldBuilderLayers::GetOfTool(M_Settings.Tool);
	const bool bIsOneHidden = Layers.ContainsByPredicate([this](const EWorldBuilderLayer Layer) { return not GetIsShown(Layer); });
	if (not bIsOneHidden)
	{
		return true;
	}
	if (GetIsObjectTool() || M_Settings.Tool == EWorldBuilderTool::Light)
	{
		// These clicks only select, unless something was chosen to be placed.
		if (GetIsPlacing())
		{
			ShowLayers(Layers);
		}
		else if (M_Fog.GetIsPlacing() || M_Lamps.GetIsPlacing())
		{
			ShowLayers({M_Fog.GetIsPlacing() ? EWorldBuilderLayer::Fog : EWorldBuilderLayer::Lights});
		}
		return true;
	}
	ShowLayers(Layers);
	OnChanged.Broadcast();
	return false;
}

// -------------------------------------------------------------------------------------------------------- Pathing

FWorldBuilderPathingInput UWorldBuilderEditor::MakePathingInput() const
{
	FWorldBuilderPathingInput Input;
	const FWorldBuilderTerrainData& Data = M_Terrain->GetData();
	// Without the paint, which takes several times as much memory as the heights.
	Input.Terrain.Initialise(Data.GetQuadCount(), {});
	Input.Terrain.GetMutableHeights() = Data.GetHeights();
	Input.QuadSizeCm = M_Terrain->GetQuadSizeCm();
	const auto WorldToVertex = [this](const FVector2D& Place) { return M_Terrain->WorldToVertex(FVector(Place, 0.0)); };
	Input.Blocks = WorldBuilderPathing::FindBlocks(*M_Document, *M_Catalog,
	                                               [this](const FName Id) { return GetObjectFoot(Id); }, WorldToVertex,
	                                               Input.QuadSizeCm);
	if (not M_Document->Header.Starts.IsEmpty())
	{
		Input.FirstStart = WorldToVertex(M_Document->Header.Starts[0].Position);
	}
	return Input;
}

void UWorldBuilderEditor::TickPathing()
{
	if (not M_View.bShowsPathing)
	{
		return;
	}
	if (M_PathingChange != M_ChangeCount)
	{
		M_PathingChange = M_ChangeCount;
		M_Pathing.MarkOld();
	}
	if (M_Pathing.Tick(M_Stroke == EStroke::None, [this] { return MakePathingInput(); }))
	{
		M_Overlay.ShowPathing(M_Pathing.GetMap());
	}
}

void UWorldBuilderEditor::UpdatePathing()
{
	if (not GetIsReady() || not M_View.bShowsPathing)
	{
		return;
	}
	M_PathingChange = M_ChangeCount;
	M_Pathing.Run(MakePathingInput());
	M_Overlay.ShowPathing(M_Pathing.GetMap());
}

// ----------------------------------------------------------------------------------------------------------- Grid

double UWorldBuilderEditor::GetSnapSize(const FWorldBuilderPointer& Pointer) const
{
	return M_View.bSnaps && not Pointer.bAlt ? M_View.GetGridSizeCm() : 0.0;
}

FVector2D UWorldBuilderEditor::SnapObject(const FWorldBuilderObject& Object, const double SizeCm) const
{
	const FVector2D Middle = WorldBuilderMirror::GetFootMiddle(Object, [this](const FName Id) { return GetObjectMiddle(Id); });
	return Object.Position + WorldBuilderGrid::Snap(Middle, SizeCm, M_Document->Header.GetHalfExtentCm()) - Middle;
}

FVector2D UWorldBuilderEditor::GetPlacePosition(const FWorldBuilderPointer& Pointer) const
{
	const FVector2D Ground = ClampToMap(FVector2D(Pointer.Ground));
	const double SizeCm = GetSnapSize(Pointer);
	const FWorldBuilderCatalogEntry* const Entry = M_Catalog->FindEntry(M_Settings.PlaceId);
	if (SizeCm <= 0.0 || not Entry)
	{
		return Ground;
	}
	FWorldBuilderObject Object;
	Object.CatalogId = Entry->Id;
	Object.Position = Ground;
	Object.Yaw = M_Settings.PlaceYaw;
	Object.Scale = Entry->bCanScale ? M_Settings.PlaceScale : 1.f;
	return ClampToMap(SnapObject(Object, SizeCm));
}

TOptional<FVector2D> UWorldBuilderEditor::FindHeldMiddle() const
{
	const bool bHoldsStart = bM_IsShapingStart && M_Stroke != EStroke::MoveObjects;
	if (bHoldsStart)
	{
		return M_StartsBefore.IsValidIndex(M_SelectedStart) ? M_StartsBefore[M_SelectedStart].Position : TOptional<FVector2D>();
	}
	const auto GetMiddle = [this](const FName Id) { return GetObjectMiddle(Id); };
	const TOptional<FWorldBuilderObject>* const Held = M_ObjectsBefore.Find(M_HeldObject);
	if (Held && Held->IsSet())
	{
		return WorldBuilderMirror::GetFootMiddle(Held->GetValue(), GetMiddle);
	}
	const FVector2D Middle = GetMiddleBefore();
	double Nearest = TNumericLimits<double>::Max();
	TOptional<FVector2D> Found;
	for (const TPair<int32, TOptional<FWorldBuilderObject>>& Before : M_ObjectsBefore)
	{
		const FVector2D Foot = Before.Value.IsSet() ? WorldBuilderMirror::GetFootMiddle(Before.Value.GetValue(), GetMiddle) : Middle;
		const double Distance = FVector2D::Distance(Foot, Middle);
		if (Before.Value.IsSet() && Distance < Nearest)
		{
			Nearest = Distance;
			Found = Foot;
		}
	}
	return Found;
}

FVector2D UWorldBuilderEditor::SnapMove(const FVector2D& Move, const double SizeCm, const bool bNorth, const bool bEast) const
{
	const TOptional<FVector2D> Held = SizeCm > 0.0 ? FindHeldMiddle() : TOptional<FVector2D>();
	if (not Held.IsSet())
	{
		return Move;
	}
	if (Move.Size() < WorldBuilderEditorViewPrivate::DragStartCm)
	{
		return FVector2D::ZeroVector;
	}
	const FVector2D Snapped =
		WorldBuilderGrid::Snap(Held.GetValue() + Move, SizeCm, M_Document->Header.GetHalfExtentCm()) - Held.GetValue();
	return FVector2D(bNorth ? Snapped.X : Move.X, bEast ? Snapped.Y : Move.Y);
}

FVector2D UWorldBuilderEditor::SnapStart(const FVector2D& Position, const double SizeCm) const
{
	if (SizeCm <= 0.0)
	{
		return Position;
	}
	const bool bIsOld = M_StartsBefore.IsValidIndex(M_SelectedStart);
	if (bIsOld && FVector2D::Distance(M_StartsBefore[M_SelectedStart].Position, Position) < WorldBuilderEditorViewPrivate::DragStartCm)
	{
		return M_StartsBefore[M_SelectedStart].Position;
	}
	return WorldBuilderGrid::Snap(Position, SizeCm, M_Document->Header.GetHalfExtentCm() - WorldBuilderLimits::StartEdgeMarginCm);
}

FVector2D UWorldBuilderEditor::FindStepToGrid(const TArray<FWorldBuilderObject>& Objects, const FVector2D& Offset) const
{
	if (not M_View.bSnaps || Objects.IsEmpty())
	{
		return FVector2D::ZeroVector;
	}
	FBox2D Bounds(ForceInit);
	for (const FWorldBuilderObject& Object : Objects)
	{
		Bounds += Object.Position;
	}
	const FWorldBuilderObject* Nearest = &Objects[0];
	for (const FWorldBuilderObject& Object : Objects)
	{
		const bool bIsNearer = FVector2D::Distance(Object.Position, Bounds.GetCenter())
			< FVector2D::Distance(Nearest->Position, Bounds.GetCenter());
		Nearest = bIsNearer ? &Object : Nearest;
	}
	FWorldBuilderObject Moved = *Nearest;
	Moved.Position += Offset;
	return SnapObject(Moved, M_View.GetGridSizeCm()) - Moved.Position;
}
