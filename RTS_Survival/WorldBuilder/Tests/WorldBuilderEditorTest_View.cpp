// Copyright (C) Bas Blokzijl - All rights reserved.

// Steps of the automatic builder test for the view: pathing, grid with snapping, hidden layers and kept camera views.

#include "WorldBuilderEditorTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderController.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"
#include "Engine/World.h"

namespace WorldBuilderEditorViewStepsPrivate
{
	const FVector2D RingPlace(-12000.0, 0.0);
	constexpr double RingRadius = 3000.0;
	constexpr double GridCm = 500.0;
	// Not on a crossing.
	const FVector2D Beside(130.0, -170.0);

	const FWorldBuilderCatalogEntry* FindBlocker(const UWorldBuilderEditor& Editor)
	{
		constexpr float SmallestCm = 250.f;
		constexpr float LargestCm = 900.f;
		return Editor.GetCatalog()->Entries.FindByPredicate([&Editor](const FWorldBuilderCatalogEntry& Entry)
		{
			return Entry.GetPalette() == EWorldBuilderPalette::Objects && WorldBuilderPathing::GetBlocksVehicles(Entry)
				&& FMath::IsWithinInclusive(Editor.GetObjectRadius(Entry.Id), SmallestCm, LargestCm);
		});
	}

	bool GetIsOnGrid(const FVector2D& Place)
	{
		constexpr double Tolerance = 1.0;
		return Place.Equals(WorldBuilderGrid::Snap(Place, GridCm, TNumericLimits<float>::Max()), Tolerance);
	}
}

void UWorldBuilderEditorTestSubsystem::AddViewSteps()
{
	constexpr bool bPicture = true;
	M_Steps.Add({TEXT("10a_pathing"), [this] { StepPathing(); }, bPicture});
	M_Steps.Add({TEXT("10a1_grid"), [this] { StepGrid(); }, bPicture});
	M_Steps.Add({TEXT("10a2_hidden_layer"), [this] { StepHiddenLayer(); }, bPicture});
	M_Steps.Add({TEXT("hidden_lamp"), [this] { StepHiddenLamp(); }, false});
	M_Steps.Add({TEXT("camera_views"), [this] { StepCameraViews(); }, false});
	M_Steps.Add({TEXT("view_undo"), [this] { StepUndoView(); }, false});
}

void UWorldBuilderEditorTestSubsystem::StepPathing()
{
	using namespace WorldBuilderEditorViewStepsPrivate;
	M_ObjectsBeforeView = M_Editor->GetDocument()->Objects.Num();
	M_Editor->ChangeView([](FWorldBuilderViewOptions& View) { View.bShowsPathing = true; });
	M_Editor->UpdatePathing();
	const FWorldBuilderPathingMap Before = M_Editor->GetPathing().GetMap();
	const FWorldBuilderCatalogEntry* const Blocker = FindBlocker(*M_Editor);
	Check(Blocker != nullptr, TEXT("catalog_has_a_blocker"));
	if (not Blocker)
	{
		return;
	}
	const double Step = M_Editor->GetObjectRadius(Blocker->Id) / RingRadius;
	for (double Angle = 0.0; Angle < UE_DOUBLE_TWO_PI; Angle += Step)
	{
		Place(Blocker->Id, RingPlace + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * RingRadius);
	}
	M_Editor->UpdatePathing();
	const FWorldBuilderPathingMap& After = M_Editor->GetPathing().GetMap();
	const FVector2D Middle = M_Editor->GetTerrain()->WorldToVertex(FVector(RingPlace, 0.0));
	const FIntPoint Vertex(FMath::RoundToInt32(Middle.X), FMath::RoundToInt32(Middle.Y));
	Check(After.BlockedCount > Before.BlockedCount, TEXT("objects_block_the_ground"));
	Check(After.Get(Vertex.X, Vertex.Y) == EWorldBuilderPathing::CutOff, TEXT("ground_in_a_ring_is_cut_off"));
	const FColor Pixel = M_Editor->GetOverlay().GetPixel(Vertex.X, Vertex.Y);
	Check(M_Editor->GetOverlay().GetShowsPathing() && Pixel.A > 0 && Pixel.B == 0, TEXT("overlay_shows_the_pathing"));
	LookAt(RingPlace);
}

void UWorldBuilderEditorTestSubsystem::StepGrid()
{
	using namespace WorldBuilderEditorViewStepsPrivate;
	M_Editor->ChangeView([](FWorldBuilderViewOptions& View)
	{
		View.bShowsPathing = false;
		View.bShowsGrid = true;
		View.bSnaps = true;
		View.GridSizeM = FMath::RoundToInt32(GridCm / 100.0);
	});
	M_Widget->ToggleViewPanel();
	Check(M_Widget->GetIsViewPanelOpen(), TEXT("view_panel_opens"));
	Check(M_Editor->GetOverlay().GetGridSize() == GridCm && not M_Editor->GetOverlay().GetShowsPathing(), TEXT("grid_shows"));
	const FWorldBuilderCatalogEntry* const Blocker = FindBlocker(*M_Editor);
	if (not Blocker)
	{
		return;
	}
	Place(Blocker->Id, RingPlace + Beside);
	const int32 Key = M_Editor->GetDocument()->Objects.Last().Key;
	const auto GetMiddle = [this, Key]
	{
		return WorldBuilderMirror::GetFootMiddle(*M_Editor->GetDocument()->FindObject(Key), [this](const FName Id)
		{
			return M_Editor->GetObjectMiddle(Id);
		});
	};
	Check(GetIsOnGrid(GetMiddle()), TEXT("placing_snaps"), GetMiddle().ToString());
	const FVector2D Before = GetMiddle();
	const FVector2D Move(GridCm * 2.0, 0.0);
	M_Editor->Cancel();
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Objects;
	Drag(Before, Before + Move + Beside);
	Check(GetMiddle().Equals(Before + Move, 1.0), TEXT("moving_snaps"), GetMiddle().ToString());
	M_Editor->Undo();
	Check(GetMiddle().Equals(Before, 1.0), TEXT("undo_snapped_move"));
}

void UWorldBuilderEditorTestSubsystem::StepHiddenLayer()
{
	using namespace WorldBuilderEditorViewStepsPrivate;
	M_Editor->ApplySettings();
	M_Editor->SelectAll();
	Check(not M_Editor->GetSelection().IsEmpty(), TEXT("select_all_finds_objects"));
	const int32 ShownBefore = M_Editor->GetStage()->GetShownCount();
	M_Editor->ChangeView([](FWorldBuilderViewOptions& View) { View.SetIsShown(EWorldBuilderLayer::Objects, false); });
	Check(M_Editor->GetSelection().IsEmpty(), TEXT("hiding_deselects"));
	Check(M_Editor->GetStage()->GetShownCount() < ShownBefore, TEXT("hidden_objects_are_not_drawn"));
	M_Editor->SelectAll();
	Check(M_Editor->GetSelection().IsEmpty(), TEXT("select_all_skips_hidden"));
	Drag(RingPlace, RingPlace);
	Check(M_Editor->GetSelection().IsEmpty(), TEXT("click_skips_hidden"));
	M_Editor->SetShowsEverything(true);
	Check(M_Editor->GetStage()->GetShownCount() == ShownBefore, TEXT("saved_picture_shows_everything"));
	M_Editor->SetShowsEverything(false);
	Check(M_Editor->GetStage()->GetShownCount() < ShownBefore, TEXT("hidden_again_after_the_picture"));
}

void UWorldBuilderEditorTestSubsystem::StepHiddenLamp()
{
	using namespace WorldBuilderEditorViewStepsPrivate;
	PlaceLamp(RingPlace, EWorldBuilderLampKind::StreetLamp);
	const TArray<FWorldBuilderLamp>& Lamps = M_Editor->GetDocument()->Lamps;
	Check(not Lamps.IsEmpty(), TEXT("lamp_to_hide"));
	if (Lamps.IsEmpty())
	{
		return;
	}
	const int32 Count = Lamps.Num();
	Check(M_Editor->GetLamps().GetSelected() != nullptr, TEXT("placed_lamp_is_selected"));
	M_Editor->ChangeView([](FWorldBuilderViewOptions& View) { View.SetIsShown(EWorldBuilderLayer::Lights, false); });
	Check(M_Editor->GetLamps().GetSelected() == nullptr, TEXT("hiding_deselects_the_lamp"));
	Drag(RingPlace, RingPlace);
	Check(M_Editor->GetLamps().GetSelected() == nullptr && Lamps.Num() == Count, TEXT("click_skips_the_hidden_lamp"));
	M_Editor->ShowLayersFor(EWorldBuilderTool::Light);
	M_Editor->Undo();
}

void UWorldBuilderEditorTestSubsystem::StepCameraViews()
{
	AWorldBuilderController* const Controller = Cast<AWorldBuilderController>(GetWorld()->GetFirstPlayerController());
	if (not IsValid(Controller))
	{
		return;
	}
	const FGuid MapId = M_Editor->GetDocument()->Header.Id;
	// Without the message of the key, which would stand in the next pictures.
	WorldBuilderCameraViews::Keep(MapId, 0, Controller->GetCameraView());
	const TOptional<FWorldBuilderView> Kept = WorldBuilderCameraViews::Find(MapId, 0);
	Check(Kept.IsSet() && Kept->Focus.Equals(Controller->GetCameraView().Focus, 1.0), TEXT("camera_view_is_kept"));
	Check(not WorldBuilderCameraViews::Find(MapId, 1).IsSet(), TEXT("other_camera_view_is_empty"));
	// The settings of the player stay as they were.
	WorldBuilderCameraViews::Forget(MapId);
	Check(not WorldBuilderCameraViews::Find(MapId, 0).IsSet(), TEXT("camera_view_is_forgotten"));
}

void UWorldBuilderEditorTestSubsystem::StepUndoView()
{
	FWorldBuilderToolSettings& Settings = M_Editor->GetSettings();
	Settings.Tool = EWorldBuilderTool::Roads;
	M_Editor->ApplySettings();
	Check(not M_Editor->GetIsShown(EWorldBuilderLayer::Objects), TEXT("other_tool_leaves_layer_hidden"));
	Settings.Tool = EWorldBuilderTool::Objects;
	M_Editor->ApplySettings();
	Check(M_Editor->GetView().GetShowsAll(), TEXT("tool_shows_its_layer"));
	while (M_Editor->GetDocument()->Objects.Num() > M_ObjectsBeforeView && M_Editor->GetHistory().GetCanUndo())
	{
		M_Editor->Undo();
	}
	Check(M_Editor->GetDocument()->Objects.Num() == M_ObjectsBeforeView, TEXT("undo_view_objects"));
	M_Editor->ChangeView([](FWorldBuilderViewOptions& View) { View = FWorldBuilderViewOptions(); });
	Check(not M_Editor->GetOverlay().GetIsShown(), TEXT("overlay_hides"));
	M_Widget->ToggleViewPanel();
	LookAt(FVector2D::ZeroVector);
}

#endif
