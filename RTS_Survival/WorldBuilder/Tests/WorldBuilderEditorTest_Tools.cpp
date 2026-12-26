// Copyright (C) Bas Blokzijl - All rights reserved.

// Steps of the automatic builder test for the tools that work on several things at once.

#include "WorldBuilderEditorTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderController.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"
#include "Engine/World.h"

namespace WorldBuilderEditorToolStepsPrivate
{
	// The screen of the test looks straight down and shows this much ground in a pixel.
	constexpr double CmPerPixel = 10.0;
	constexpr double EyeHeight = 5000.0;

	FWorldBuilderPointer MakePointer(const FVector& Ground, const bool bShift = false)
	{
		FWorldBuilderPointer Pointer;
		Pointer.bIsOnGround = true;
		Pointer.Ground = Ground;
		Pointer.RayStart = Ground + FVector(0.0, 0.0, EyeHeight);
		Pointer.RayDirection = FVector::DownVector;
		Pointer.bShift = bShift;
		Pointer.Screen = FVector2D(Ground) / CmPerPixel;
		Pointer.Project = [](const FVector& World, FVector2D& OutScreen)
		{
			OutScreen = FVector2D(World) / CmPerPixel;
			return true;
		};
		return Pointer;
	}
}

void UWorldBuilderEditorTestSubsystem::Drag(const FVector2D& From, const FVector2D& To, const bool bShift)
{
	using namespace WorldBuilderEditorToolStepsPrivate;
	constexpr float Seconds = 0.1f;
	const FWorldBuilderPointer End = MakePointer(FVector(To, GetHeightAt(To)), bShift);
	M_Editor->PressPrimary(MakePointer(FVector(From, GetHeightAt(From)), bShift));
	M_Editor->HoldPrimary(End, Seconds);
	M_Editor->ReleasePrimary(End);
}

void UWorldBuilderEditorTestSubsystem::StepBucket()
{
	FWorldBuilderToolSettings& Settings = M_Editor->GetSettings();
	Settings.Tool = EWorldBuilderTool::Paint;
	Settings.PaintLayer = 1;
	M_Editor->ToggleBucket();
	Check(M_Editor->GetIsBucket(), TEXT("bucket_turns_on"));
	const FVector2D Flat(-20000.0, -20000.0);
	Drag(Flat, Flat);
	const FWorldBuilderTerrainData& Data = M_Editor->GetTerrain()->GetData();
	const auto GetLayerAt = [this, &Data](const FVector2D& Position)
	{
		const FVector2D Vertex = M_Editor->GetTerrain()->WorldToVertex(FVector(Position, 0.0));
		return Data.GetDominantLayer(Data.GetVertexIndex(FMath::RoundToInt32(Vertex.X), FMath::RoundToInt32(Vertex.Y)));
	};
	Check(GetLayerAt(Flat) == 1 && GetLayerAt(-Flat) == 1, TEXT("bucket_fills_open_ground"));
	M_Editor->Undo();
	Check(GetLayerAt(-Flat) != 1, TEXT("undo_bucket"));
	M_Editor->Redo();
	SetMouseOnMap(true);
}

void UWorldBuilderEditorTestSubsystem::StepBucketOff()
{
	SetMouseOnMap(false);
	M_Editor->Undo();
	M_Editor->Cancel();
	Check(not M_Editor->GetIsBucket(), TEXT("escape_puts_the_bucket_down"));
}

void UWorldBuilderEditorTestSubsystem::StepRampPoints()
{
	FWorldBuilderToolSettings& Settings = M_Editor->GetSettings();
	Settings.Tool = EWorldBuilderTool::Sculpt;
	Settings.SculptMode = EWorldBuilderSculptMode::Ramp;
	M_Editor->ApplySettings();
	const FVector2D Low(-2500.0, 0.0);
	const FVector2D High(3000.0, 2500.0);
	Stroke(Low, Low);
	Stroke(High, High);
	SetMouseOnMap(true);
}

void UWorldBuilderEditorTestSubsystem::StepRampPointsOff()
{
	SetMouseOnMap(false);
	M_Editor->Cancel();
	Check(M_Editor->GetRampPoints().IsEmpty(), TEXT("escape_clears_the_ramp_points"));
	M_Editor->GetSettings().SculptMode = EWorldBuilderSculptMode::Raise;
	M_Editor->ApplySettings();
}

void UWorldBuilderEditorTestSubsystem::StepTurnKeys()
{
	const FWorldBuilderCatalogEntry* const House = M_Editor->GetCatalog()->Entries.FindByPredicate(
		[](const FWorldBuilderCatalogEntry& Entry) { return Entry.Category == EWorldBuilderCategory::Buildings; });
	if (not House)
	{
		Check(false, TEXT("house_to_turn"));
		return;
	}
	constexpr float Yaw = 30.f;
	FWorldBuilderToolSettings& Settings = M_Editor->GetSettings();
	Settings.Tool = EWorldBuilderTool::Objects;
	Settings.PlaceId = House->Id;
	Settings.PlaceYaw = Yaw;
	M_Editor->ApplySettings();
	SetMouseOnMap(true);
}

void UWorldBuilderEditorTestSubsystem::SetMouseOnMap(const bool bIsOnMap) const
{
	AWorldBuilderController* const Controller = GetWorld()->GetFirstPlayerController<AWorldBuilderController>();
	if (not IsValid(Controller))
	{
		return;
	}
	constexpr double AcrossShare = 0.62;
	constexpr double DownShare = 0.45;
	int32 Width = 0;
	int32 Height = 0;
	Controller->GetViewportSize(Width, Height);
	Controller->SetTestMouse(bIsOnMap ? TOptional<FVector2D>(FVector2D(Width * AcrossShare, Height * DownShare)) : TOptional<FVector2D>());
}

void UWorldBuilderEditorTestSubsystem::StepMarquee()
{
	const TArray<FWorldBuilderObject>& Objects = M_Editor->GetDocument()->Objects;
	const FName Rock = M_Editor->GetCatalog()->Entries.FindByPredicate(
		[](const FWorldBuilderCatalogEntry& Entry) { return Entry.Category == EWorldBuilderCategory::Rocks; })->Id;
	const int32 Before = Objects.Num();
	for (int32 Index = 0; Index < MarqueeObjects; ++Index)
	{
		Place(Rock, FVector2D(-15000.0 + Index * 1500.0, 15000.0));
	}
	M_Editor->Cancel();
	Drag(FVector2D(-16500.0, 13500.0), FVector2D(-15000.0 + MarqueeObjects * 1500.0, 16500.0));
	Check(M_Editor->GetSelection().Num() == MarqueeObjects, TEXT("marquee_selects"),
	      FString::FromInt(M_Editor->GetSelection().Num()));
	M_Editor->CutSelection();
	Check(Objects.Num() == Before, TEXT("cut_many"));
	M_Editor->PasteObjects(FVector2D(-12000.0, 12000.0));
	Check(Objects.Num() == Before + MarqueeObjects && M_Editor->GetSelection().Num() == MarqueeObjects, TEXT("paste_many"));
	M_Editor->DuplicateSelection();
	Check(Objects.Num() == Before + MarqueeObjects * 2, TEXT("duplicate_many"));
	M_Editor->DeleteSelection();
	Check(Objects.Num() == Before + MarqueeObjects, TEXT("delete_many"));
	M_Editor->SelectAll();
}

void UWorldBuilderEditorTestSubsystem::StepGizmo()
{
	using namespace WorldBuilderEditorToolStepsPrivate;
	const int32 Key = M_Editor->GetDocument()->Objects.Last().Key;
	const FWorldBuilderObject Before = M_Editor->GetDocument()->Objects.Last();
	M_Editor->Cancel();
	Drag(Before.Position, Before.Position);
	M_Editor->DrawGuides(MakePointer(FVector(Before.Position, 0.0)));
	Check(M_Editor->GetGizmo().GetIsShown(), TEXT("gizmo_shows"));
	const FVector2D OnArrow = FVector2D(FMath::Lerp(M_Editor->GetGizmo().GetOrigin(),
	                                                M_Editor->GetGizmo().GetTip(EWorldBuilderAxis::North), 0.4));
	Drag(OnArrow, OnArrow + FVector2D(900.0, 700.0));
	const FWorldBuilderObject* const After = M_Editor->GetDocument()->FindObject(Key);
	const FVector2D Move = After ? After->Position - Before.Position : FVector2D::ZeroVector;
	Check(FMath::IsNearlyEqual(Move.X, 900.0, 30.0) && FMath::IsNearlyZero(Move.Y, 1.0), TEXT("gizmo_moves_along_one_axis"),
	      Move.ToString());
	M_Editor->Undo();
	Check(M_Editor->GetDocument()->FindObject(Key)->Position == Before.Position, TEXT("undo_gizmo"));
	CheckArcAndBlock(Key);
	CheckHeldKeys(Key);
	CheckStartGizmo();
	M_Editor->SelectAll();
}

void UWorldBuilderEditorTestSubsystem::CheckArcAndBlock(const int32 Key)
{
	using namespace WorldBuilderEditorToolStepsPrivate;
	const FWorldBuilderObject Before = *M_Editor->GetDocument()->FindObject(Key);
	const FWorldBuilderGizmo& Gizmo = M_Editor->GetGizmo();
	M_Editor->DrawGuides(MakePointer(FVector(Before.Position, 0.0)));
	const FVector2D Middle(Gizmo.GetOrigin());
	const TArray<FVector> Arc = Gizmo.GetArc(EWorldBuilderAxis::Up);
	// Seen from above the arrows cross the arc, so take its point that is farthest from both.
	FVector2D OnArc = Middle;
	for (const FVector& Point : Arc)
	{
		const FVector2D Arm = (FVector2D(Point) - Middle).GetAbs();
		OnArc = Arm.GetMin() > (OnArc - Middle).GetAbs().GetMin() ? FVector2D(Point) : OnArc;
	}
	Drag(OnArc, Middle + (OnArc - Middle).GetRotated(30.0));
	const float Turned = FMath::FindDeltaAngleDegrees(Before.Yaw, M_Editor->GetDocument()->FindObject(Key)->Yaw);
	Check(FMath::IsNearlyEqual(Turned, 30.f, 1.f), TEXT("arc_turns"), FString::SanitizeFloat(Turned));
	M_Editor->Undo();
	M_Editor->DrawGuides(MakePointer(FVector(Before.Position, 0.0)));
	const FWorldBuilderGizmoHandle Side{EWorldBuilderGizmoPart::Stretch, EWorldBuilderAxis::North};
	if (Gizmo.GetHandles().Contains(Side))
	{
		const FVector2D OnBlock(Gizmo.GetBlock(Side));
		Drag(OnBlock, Middle + (OnBlock - Middle) * 2.0);
		const FVector Stretch = M_Editor->GetDocument()->FindObject(Key)->Stretch;
		Check(FMath::IsNearlyEqual(Stretch.X, 2.0, 0.1) && Stretch.Y == 1.0, TEXT("block_stretches_one_side"), Stretch.ToString());
		M_Editor->Undo();
	}
	Check(*M_Editor->GetDocument()->FindObject(Key) == Before, TEXT("undo_arc_and_block"));
}

void UWorldBuilderEditorTestSubsystem::HoldKey(const EWorldBuilderGizmoMode Mode, const FVector2D& From, const FVector2D& To)
{
	using namespace WorldBuilderEditorToolStepsPrivate;
	Check(M_Editor->PressKey(Mode, MakePointer(FVector(From, 0.0))), TEXT("held_key_starts"), FString::FromInt(static_cast<int32>(Mode)));
	M_Editor->HoldKey(MakePointer(FVector(To, 0.0)));
	M_Editor->ReleaseKey();
}

void UWorldBuilderEditorTestSubsystem::CheckHeldKeys(const int32 Key)
{
	using namespace WorldBuilderEditorToolStepsPrivate;
	const FWorldBuilderObject Before = *M_Editor->GetDocument()->FindObject(Key);
	const FVector2D Middle(M_Editor->GetGizmo().GetOrigin());
	HoldKey(EWorldBuilderGizmoMode::Turn, Middle + FVector2D(500.0, 0.0), Middle + FVector2D(0.0, 2000.0));
	Check(FMath::IsNearlyEqual(M_Editor->GetDocument()->FindObject(Key)->Yaw, 90.f, 1.f), TEXT("hold_r_turns_to_the_mouse"),
	      FString::SanitizeFloat(M_Editor->GetDocument()->FindObject(Key)->Yaw));
	M_Editor->Undo();
	HoldKey(EWorldBuilderGizmoMode::Scale, Middle, Middle + FVector2D(180.0 * CmPerPixel, 0.0));
	Check(M_Editor->GetDocument()->FindObject(Key)->Scale > Before.Scale * 1.5f, TEXT("hold_s_scales"));
	M_Editor->Undo();
	HoldKey(EWorldBuilderGizmoMode::Move, Middle, Middle + FVector2D(1500.0, -900.0));
	const FVector2D Moved = M_Editor->GetDocument()->FindObject(Key)->Position - Before.Position;
	Check(Moved.Equals(FVector2D(1500.0, -900.0), 60.0), TEXT("hold_g_moves_to_the_mouse"), Moved.ToString());
	M_Editor->Undo();
	Check(*M_Editor->GetDocument()->FindObject(Key) == Before, TEXT("one_undo_per_held_key"));
	M_Editor->PressKey(EWorldBuilderGizmoMode::Move, MakePointer(FVector(Middle, 0.0)));
	M_Editor->HoldKey(MakePointer(FVector(Middle + FVector2D(3000.0, 0.0), 0.0)));
	M_Editor->Cancel();
	Check(*M_Editor->GetDocument()->FindObject(Key) == Before && not M_Editor->GetIsInStroke(), TEXT("cancel_puts_it_back"));
}

void UWorldBuilderEditorTestSubsystem::CheckStartGizmo()
{
	using namespace WorldBuilderEditorToolStepsPrivate;
	const TArray<FWorldBuilderStart>& Starts = M_Editor->GetDocument()->Header.Starts;
	if (Starts.IsEmpty())
	{
		return;
	}
	const EWorldBuilderTool Tool = M_Editor->GetSettings().Tool;
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Starts;
	M_Editor->ApplySettings();
	const FWorldBuilderStart Before = Starts[0];
	Drag(Before.Position, Before.Position);
	M_Editor->DrawGuides(MakePointer(FVector(Before.Position, 0.0)));
	Check(M_Editor->GetGizmo().GetIsShown(), TEXT("start_has_a_gizmo"));
	HoldKey(EWorldBuilderGizmoMode::Turn, Before.Position, Before.Position + FVector2D(-3000.0, 0.0));
	Check(FMath::IsNearlyEqual(Starts[0].Yaw, 180.f, 1.f), TEXT("start_turns_to_the_mouse"), FString::SanitizeFloat(Starts[0].Yaw));
	M_Editor->Undo();
	Check(Starts[0] == Before, TEXT("undo_start_turn"));
	M_Editor->GetSettings().Tool = Tool;
	M_Editor->ApplySettings();
}

void UWorldBuilderEditorTestSubsystem::ShowGizmo(const EWorldBuilderGizmoMode Mode)
{
	using namespace WorldBuilderEditorToolStepsPrivate;
	const FVector2D Place = M_Editor->GetDocument()->Objects.Last().Position;
	M_Editor->ReleaseKey();
	if (Mode == EWorldBuilderGizmoMode::All)
	{
		M_Editor->Cancel();
		Drag(Place, Place);
		LookAt(Place);
		return;
	}
	Check(M_Editor->PressKey(Mode, MakePointer(FVector(Place, 0.0))), TEXT("held_key_shows_its_handles"));
}

void UWorldBuilderEditorTestSubsystem::StepRow()
{
	M_Editor->ReleaseKey();
	using namespace WorldBuilderEditorToolStepsPrivate;
	const TArray<FWorldBuilderObject>& Objects = M_Editor->GetDocument()->Objects;
	const FName Wall(TEXT("garden_wall_long"));
	const int32 Before = Objects.Num();
	FWorldBuilderToolSettings& Settings = M_Editor->GetSettings();
	Settings.Tool = EWorldBuilderTool::Objects;
	Settings.PlaceId = Wall;
	Settings.PlaceYaw = 0.f;
	Settings.bRandomYaw = Settings.bRandomScale = Settings.bScatter = false;
	const FVector2D From(-16000.0, 9000.0);
	constexpr double RadiusCm = 5000.0;
	constexpr int32 Steps = 60;
	M_Editor->PressPrimary(MakePointer(FVector(From, 0.0)));
	for (int32 Step = 1; Step <= Steps; ++Step)
	{
		const double Angle = UE_DOUBLE_HALF_PI * Step / Steps;
		const FVector2D Place = From + FVector2D(FMath::Sin(Angle), 1.0 - FMath::Cos(Angle)) * RadiusCm;
		M_Editor->HoldPrimary(MakePointer(FVector(Place, 0.0)), 0.f);
	}
	M_Editor->ReleasePrimary(MakePointer(FVector(From, 0.0)));
	const int32 Placed = Objects.Num() - Before;
	Check(Placed > 3, TEXT("holding_the_mouse_places_a_row"), FString::FromInt(Placed));
	M_Editor->Undo();
	Check(Objects.Num() == Before, TEXT("one_undo_takes_the_row"));
	M_Editor->Redo();
	Settings.PlaceId = NAME_None;
	M_Editor->ApplySettings();
}

void UWorldBuilderEditorTestSubsystem::StepWidePalette()
{
	constexpr int32 Extra = 4;
	M_Editor->Cancel();
	M_Widget->SetColumnExtra(Extra);
	M_Widget->ShowAllObjects();
}

void UWorldBuilderEditorTestSubsystem::StepAutoMirror()
{
	M_Widget->SetColumnExtra(0);
	M_Editor->SetMirrorOptions(FWorldBuilderMirrorOptions::MakeFor(EWorldBuilderMapType::Skirmish));
	M_Widget->ToggleMirror();
	Check(M_Widget->GetIsDialogOpen() && not M_Editor->GetIsMirrorOn(), TEXT("mirror_first_asks_how"));
	M_Widget->CloseDialog();
	M_Editor->ChooseMirrorOptions(M_Editor->GetMirrorOptions());
	M_Widget->ToggleMirror();
	Check(M_Editor->GetIsMirrorOn(), TEXT("mirror_turns_on"));
	CheckMirroredObjects(TEXT("mirror_on_mirrors_the_map"));

	const TArray<FWorldBuilderObject>& Objects = M_Editor->GetDocument()->Objects;
	const int32 Count = Objects.Num();
	const FName Kind = Objects[0].CatalogId;
	Place(Kind, FVector2D(9000.0, 3000.0));
	Check(Objects.Num() == Count + 2, TEXT("placing_also_places_the_twin"), FString::FromInt(Objects.Num() - Count));
	CheckMirroredObjects(TEXT("placing_is_mirrored"));
	M_Editor->Undo();
	Check(Objects.Num() == Count, TEXT("one_undo_takes_both_back"));
	M_Editor->Redo();
	Check(Objects.Num() == Count + 2, TEXT("one_redo_brings_both"));

	FWorldBuilderToolSettings& Settings = M_Editor->GetSettings();
	Settings.Tool = EWorldBuilderTool::Sculpt;
	Settings.SculptMode = EWorldBuilderSculptMode::Raise;
	Settings.RadiusM = 12.f;
	const FVector2D Hill(-9000.0, 11000.0);
	const float TwinBefore = GetHeightAt(-Hill);
	Stroke(Hill, Hill);
	Check(FMath::IsNearlyEqual(GetHeightAt(Hill), GetHeightAt(-Hill), 1.f) && GetHeightAt(-Hill) > TwinBefore + 50.f,
	      TEXT("sculpting_is_mirrored"), FString::SanitizeFloat(GetHeightAt(-Hill)));
	M_Editor->Undo();
	Check(FMath::IsNearlyEqual(GetHeightAt(-Hill), TwinBefore, 0.1f), TEXT("undo_mirrored_sculpting"));
	M_Editor->Redo();
}

void UWorldBuilderEditorTestSubsystem::StepSwapStarts()
{
	M_Editor->SetIsMirrorOn(false);
	const TArray<FWorldBuilderStart> Before = M_Editor->GetDocument()->Header.Starts;
	M_Editor->SwapStarts(0, 1);
	const TArray<FWorldBuilderStart>& After = M_Editor->GetDocument()->Header.Starts;
	Check(Before.Num() == After.Num() && Before.Num() > 1 && After[0] == Before[1] && After[1] == Before[0], TEXT("swap_starts"));
	M_Editor->Undo();
	Check(M_Editor->GetDocument()->Header.Starts == Before, TEXT("undo_swap"));
}

void UWorldBuilderEditorTestSubsystem::StepUnitWindow()
{
	const FWorldBuilderCatalogEntry* const Building = M_Editor->GetCatalog()->Entries.FindByPredicate(
		[](const FWorldBuilderCatalogEntry& Entry) { return Entry.GetPalette() == EWorldBuilderPalette::Units; });
	Check(Building != nullptr, TEXT("catalog_has_units"));
	if (not Building)
	{
		return;
	}
	const FVector2D Position(-12000.0, 0.0);
	M_Editor->GetSettings().PlaceOwner = EWorldBuilderOwner::Player1;
	Place(Building->Id, Position);
	const int32 Key = M_Editor->GetDocument()->Objects.Last().Key;
	Check(M_Editor->GetDocument()->FindObject(Key)->Owner == EWorldBuilderOwner::Player1, TEXT("unit_gets_the_chosen_owner"));
	M_Editor->Cancel();
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Units;
	Drag(Position, Position);
	Check(M_Editor->GetSelection().Contains(Key), TEXT("click_selects_a_unit"));
	M_Editor->SetSelectionOwner(EWorldBuilderOwner::Player2);
	Check(M_Editor->GetDocument()->FindObject(Key)->Owner == EWorldBuilderOwner::Player2, TEXT("window_changes_the_owner"));
	LookAt(Position);
}

void UWorldBuilderEditorTestSubsystem::StepUnitWindowUndo()
{
	M_Editor->Undo();
	M_Editor->Undo();
	LookAt(FVector2D::ZeroVector);
}

#endif
