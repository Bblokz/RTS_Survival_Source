// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderEditor.h"

#include "Engine/World.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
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
	return M_Document.IsValid() && IsValid(M_Terrain) && IsValid(M_Stage);
}

const TArray<FLinearColor>& UWorldBuilderEditor::GetStartColors()
{
	static const TArray<FLinearColor> Colors = {
		FLinearColor(0.1f, 0.45f, 1.f), FLinearColor(1.f, 0.1f, 0.05f), FLinearColor(0.15f, 0.9f, 0.2f),
		FLinearColor(1.f, 0.65f, 0.05f)
	};
	return Colors;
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
	if (not GetIsValidStage())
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
	M_Mission.Begin(*M_Document, *M_Catalog, [this](FWorldBuilderEdit&& Edit) { AddEdit(MoveTemp(Edit)); });
	M_DefaultLight = WorldBuilderLight::ReadDefaults(World);
	ApplyLighting();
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
}

// ---------------------------------------------------------------------------------------------------------- Mouse

void UWorldBuilderEditor::PressPrimary(const FWorldBuilderPointer& Pointer)
{
	if (not GetIsReady() || M_Stroke != EStroke::None)
	{
		return;
	}
	M_StrokeStart = Pointer.Ground;
	ClearOtherSelection();
	switch (M_Settings.Tool)
	{
	case EWorldBuilderTool::Sculpt:
	case EWorldBuilderTool::Paint:
		BeginTerrainStroke(Pointer);
		break;
	case EWorldBuilderTool::Objects:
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
	default:
		break;
	}
}

void UWorldBuilderEditor::HoldPrimary(const FWorldBuilderPointer& Pointer, const float DeltaSeconds)
{
	if (not Pointer.bIsOnGround)
	{
		return;
	}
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
	case EStroke::MoveStart:
		HoldMoveStart(Pointer);
		break;
	case EStroke::MoveEnemy:
		M_Mission.HoldEnemy(FVector2D(Pointer.Ground));
		break;
	case EStroke::MovePoint:
		M_Mission.HoldPoint(FVector2D(Pointer.Ground));
		break;
	default:
		break;
	}
}

void UWorldBuilderEditor::ReleasePrimary(const FWorldBuilderPointer& Pointer)
{
	const EStroke Finished = M_Stroke;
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
	case EStroke::MoveStart:
	{
		FWorldBuilderEdit Edit;
		Edit.Label = LOCTEXT("MoveStart", "Move start position");
		if (M_StartsBefore != M_Document->Header.Starts)
		{
			Edit.StartsBefore = M_StartsBefore;
			Edit.StartsAfter = M_Document->Header.Starts;
		}
		AddEdit(MoveTemp(Edit));
		break;
	}
	case EStroke::MoveEnemy:
		M_Mission.ReleaseEnemy();
		OnChanged.Broadcast();
		break;
	case EStroke::MovePoint:
		M_Mission.ReleasePoint();
		OnChanged.Broadcast();
		break;
	default:
		break;
	}
}

TConstArrayView<EWorldBuilderTool> WorldBuilderTools::Get(const EWorldBuilderMapType Type)
{
	static const EWorldBuilderTool SkirmishTools[] = {
		EWorldBuilderTool::Sculpt, EWorldBuilderTool::Paint, EWorldBuilderTool::Objects, EWorldBuilderTool::Starts,
		EWorldBuilderTool::Light, EWorldBuilderTool::Map
	};
	static const EWorldBuilderTool MissionTools[] = {
		EWorldBuilderTool::Sculpt, EWorldBuilderTool::Paint, EWorldBuilderTool::Objects, EWorldBuilderTool::Starts,
		EWorldBuilderTool::Light, EWorldBuilderTool::Map, EWorldBuilderTool::Points, EWorldBuilderTool::Enemy,
		EWorldBuilderTool::Objectives, EWorldBuilderTool::EnemyAI, EWorldBuilderTool::Triggers
	};
	return Type == EWorldBuilderMapType::Skirmish ? MakeArrayView(SkirmishTools) : MakeArrayView(MissionTools);
}

void UWorldBuilderEditor::Cancel()
{
	if (M_Settings.Tool == EWorldBuilderTool::Enemy || M_Settings.Tool == EWorldBuilderTool::Points)
	{
		M_Mission.Cancel();
		OnChanged.Broadcast();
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
	if (M_Stroke == EStroke::None)
	{
		ClearOtherSelection();
	}
	if (GetIsValidStage() && (M_Settings.PlaceId.IsNone() || M_Settings.Tool != EWorldBuilderTool::Objects))
	{
		M_Stage->SyncObject(AWorldBuilderObjectStage::GhostKey, nullptr);
	}
	OnChanged.Broadcast();
}

void UWorldBuilderEditor::ClearOtherSelection()
{
	// Rotate and Delete work on what is selected, so objects and a start are never selected together.
	if (M_Settings.Tool != EWorldBuilderTool::Starts)
	{
		M_SelectedStart = INDEX_NONE;
	}
	if (M_Settings.Tool != EWorldBuilderTool::Objects)
	{
		M_Selection.Reset();
	}
	M_Mission.FinishEdit();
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
	// Nothing under the cursor counts any more, so a ramp that was not laid yet is dropped.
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
	M_StrokeSettings = M_Settings;
	M_Stroke = EStroke::Terrain;
}

void UWorldBuilderEditor::HoldTerrainStroke(const FWorldBuilderPointer& Pointer, const float DeltaSeconds)
{
	const FWorldBuilderBrushStamp Stamp = MakeStamp(Pointer, DeltaSeconds);
	FWorldBuilderTerrainData& Data = M_Terrain->GetMutableData();
	const bool bIsPaint = M_StrokeSettings.Tool == EWorldBuilderTool::Paint;
	if (not bIsPaint && M_StrokeSettings.SculptMode == EWorldBuilderSculptMode::Ramp)
	{
		// A ramp is laid when the mouse is released; until then only its line shows.
		return;
	}
	EWorldBuilderSculptMode Mode = M_StrokeSettings.SculptMode;
	if (Pointer.bShift && (Mode == EWorldBuilderSculptMode::Raise || Mode == EWorldBuilderSculptMode::Lower))
	{
		Mode = Mode == EWorldBuilderSculptMode::Raise ? EWorldBuilderSculptMode::Lower : EWorldBuilderSculptMode::Raise;
	}
	if (Pointer.bCtrl)
	{
		Mode = EWorldBuilderSculptMode::Smooth;
	}
	const FIntRect Changed = bIsPaint
		                         ? WorldBuilderBrush::Paint(Data, M_StrokeSettings.PaintLayer, Stamp)
		                         : WorldBuilderBrush::Sculpt(Data, Mode, Stamp);
	M_StrokeRect = WorldBuilderBrush::UnionRects(M_StrokeRect, Changed);
	ShowTerrainChange(Changed, not bIsPaint, bIsPaint);
}

void UWorldBuilderEditor::EndTerrainStroke(const FWorldBuilderPointer& Pointer)
{
	const bool bIsRamp = M_StrokeSettings.Tool == EWorldBuilderTool::Sculpt
		&& M_StrokeSettings.SculptMode == EWorldBuilderSculptMode::Ramp;
	if (bIsRamp && Pointer.bIsOnGround)
	{
		constexpr float NoTime = 0.f;
		M_StrokeRect = WorldBuilderBrush::LayRamp(M_Terrain->GetMutableData(), MakeStamp(Pointer, NoTime));
		ShowTerrainChange(M_StrokeRect, true, false);
	}
	FWorldBuilderEdit Edit;
	Edit.Label = M_StrokeSettings.Tool == EWorldBuilderTool::Paint ? LOCTEXT("Paint", "Paint") : LOCTEXT("Sculpt", "Sculpt");
	FWorldBuilderHistory::RecordTerrain(M_TerrainBefore, M_Terrain->GetData(), M_StrokeRect, Edit);
	AddEdit(MoveTemp(Edit));
}

void UWorldBuilderEditor::ShowTerrainChange(const FIntRect& Rect, const bool bHeights, const bool bWeights)
{
	if (Rect.Area() <= 0 || not GetIsValidStage())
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
	const FVector2D Min(M_Terrain->VertexToWorld(FVector2D(Rect.Min)));
	const FVector2D Max(M_Terrain->VertexToWorld(FVector2D(Rect.Max)));
	M_Stage->SyncHeights(*M_Document, FBox2D(Min, Max));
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
		const FIntPoint Count = Data.GetVertexCount();
		for (int32 Index = 0; Index < Count.X * Count.Y; ++Index)
		{
			if (Data.GetSlopeDegrees(Index % Count.X, Index / Count.X, QuadCm) >= MinSlopeDegrees)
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
	M_Mission.FinishEdit();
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
	return Object;
}

void UWorldBuilderEditor::PressObjects(const FWorldBuilderPointer& Pointer)
{
	M_ObjectsBefore.Reset();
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
		PlaceObject(FVector2D(Pointer.Ground));
		return;
	}
	double Distance = 0.0;
	const int32 Picked = M_Stage->PickObject(Pointer.RayStart, Pointer.RayDirection, Distance);
	if (not Pointer.bShift && not M_Selection.Contains(Picked))
	{
		M_Selection.Reset();
	}
	if (Picked != INDEX_NONE)
	{
		M_Selection.Add(Picked);
		for (const int32 Key : M_Selection)
		{
			if (const FWorldBuilderObject* Object = M_Document->FindObject(Key))
			{
				M_ObjectsBefore.Add(Key, *Object);
			}
		}
		M_Stroke = EStroke::MoveObjects;
	}
	OnChanged.Broadcast();
}

void UWorldBuilderEditor::PlaceObject(const FVector2D& Position)
{
	const FWorldBuilderCatalogEntry* const Entry = M_Catalog->FindEntry(M_Settings.PlaceId);
	if (not Entry)
	{
		return;
	}
	if (M_Document->Objects.Num() >= WorldBuilderLimits::MaxObjects)
	{
		OnMapFull.Broadcast();
		return;
	}
	const int32 Key = M_Document->AddObject(MakeObject(*Entry, Position));
	M_Stage->SyncObject(Key, M_Document->FindObject(Key));
	M_ObjectsBefore.Add(Key, TOptional<FWorldBuilderObject>());
	if (M_Stroke != EStroke::Scatter)
	{
		EndObjectStroke();
	}
}

void UWorldBuilderEditor::Scatter(const FWorldBuilderPointer& Pointer, const bool bErase)
{
	using namespace WorldBuilderEditorPrivate;
	constexpr double StepShare = 0.5;
	constexpr double DensityAreaM2 = 100.0;
	constexpr double MinSpacingShare = 0.5;
	const FVector2D Center(Pointer.Ground);
	const double RadiusCm = M_Settings.RadiusM * CmPerMetre;
	if (bErase)
	{
		EraseUnderBrush(Center);
		return;
	}
	if (FVector2D::Distance(Center, M_LastScatter) < RadiusCm * StepShare)
	{
		return;
	}
	M_LastScatter = Center;
	const double SpacingCm = FMath::Sqrt(DensityAreaM2 / FMath::Max(M_Settings.ScatterDensity, 0.01f)) * CmPerMetre * MinSpacingShare;
	const int32 Tries = FMath::CeilToInt32(UE_PI * FMath::Square(M_Settings.RadiusM) / DensityAreaM2 * M_Settings.ScatterDensity);
	for (int32 Try = 0; Try < Tries; ++Try)
	{
		const double Angle = FMath::FRandRange(0.0, UE_DOUBLE_TWO_PI);
		const double Distance = RadiusCm * FMath::Sqrt(FMath::FRand());
		const FVector2D Position = Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Distance;
		const bool bIsCrowded = M_Document->Objects.ContainsByPredicate([&](const FWorldBuilderObject& Object)
		{
			return FVector2D::DistSquared(Object.Position, Position) < FMath::Square(SpacingCm);
		});
		if (not bIsCrowded)
		{
			PlaceObject(Position);
		}
	}
}

void UWorldBuilderEditor::EraseUnderBrush(const FVector2D& Center)
{
	const double RadiusCm = M_Settings.RadiusM * WorldBuilderEditorPrivate::CmPerMetre;
	TArray<FWorldBuilderObject> Erased = M_Document->Objects.FilterByPredicate([&](const FWorldBuilderObject& Object)
	{
		return Object.CatalogId == M_Settings.PlaceId && FVector2D::Distance(Object.Position, Center) < RadiusCm;
	});
	for (const FWorldBuilderObject& Object : Erased)
	{
		if (not M_ObjectsBefore.Contains(Object.Key))
		{
			M_ObjectsBefore.Add(Object.Key, Object);
		}
		M_Document->RemoveObject(Object.Key);
		M_Selection.Remove(Object.Key);
		M_Stage->SyncObject(Object.Key, nullptr);
	}
}

void UWorldBuilderEditor::HoldMoveObjects(const FWorldBuilderPointer& Pointer)
{
	constexpr double DragThresholdCm = 60.0;
	const FVector2D Delta(Pointer.Ground - M_StrokeStart);
	for (const TPair<int32, TOptional<FWorldBuilderObject>>& Before : M_ObjectsBefore)
	{
		FWorldBuilderObject* const Object = M_Document->FindObject(Before.Key);
		if (not Object || not Before.Value.IsSet())
		{
			continue;
		}
		const bool bHasMoved = Object->Position != Before.Value->Position;
		if (not bHasMoved && Delta.Size() < DragThresholdCm)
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
	const bool bIsPlacing = M_Settings.Tool == EWorldBuilderTool::Objects && not M_Settings.PlaceId.IsNone();
	if (bIsPlacing)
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
	if (M_SelectedStart != INDEX_NONE)
	{
		const int32 Start = M_SelectedStart;
		EditStarts(LOCTEXT("RotateStart", "Rotate start position"), [=](TArray<FWorldBuilderStart>& Starts)
		{
			Starts[Start].Yaw = WrapYaw(Starts[Start].Yaw + DeltaYaw);
		});
		return;
	}
	// A group turns around its middle.
	FVector2D Middle = FVector2D::ZeroVector;
	for (const int32 Key : M_Selection)
	{
		const FWorldBuilderObject* const Object = M_Document->FindObject(Key);
		Middle += Object ? Object->Position / M_Selection.Num() : FVector2D::ZeroVector;
	}
	EditSelection(LOCTEXT("Rotate", "Rotate"), [=](FWorldBuilderObject& Object)
	{
		Object.Yaw = WrapYaw(Object.Yaw + DeltaYaw);
		Object.Position = Middle + (Object.Position - Middle).GetRotated(DeltaYaw);
	});
}

void UWorldBuilderEditor::ScaleSelection(const float Factor)
{
	using namespace WorldBuilderLimits;
	const bool bIsPlacing = M_Settings.Tool == EWorldBuilderTool::Objects && not M_Settings.PlaceId.IsNone();
	if (bIsPlacing)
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
	if (M_SelectedStart != INDEX_NONE)
	{
		const int32 Start = M_SelectedStart;
		M_SelectedStart = INDEX_NONE;
		EditStarts(LOCTEXT("DeleteStart", "Delete start position"), [Start](TArray<FWorldBuilderStart>& Starts)
		{
			Starts.RemoveAt(Start);
		});
		return;
	}
	FWorldBuilderEdit Edit;
	Edit.Label = LOCTEXT("Delete", "Delete");
	for (const int32 Key : M_Selection)
	{
		if (const FWorldBuilderObject* Object = M_Document->FindObject(Key))
		{
			Edit.Objects.Add({*Object, TOptional<FWorldBuilderObject>()});
			M_Document->RemoveObject(Key);
			M_Stage->SyncObject(Key, nullptr);
		}
	}
	M_Selection.Reset();
	AddEdit(MoveTemp(Edit));
}

void UWorldBuilderEditor::DuplicateSelection()
{
	if (not GetIsReady() || M_Stroke != EStroke::None)
	{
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
	AddCopies(LOCTEXT("Duplicate", "Duplicate"), Objects, FVector2D(WorldBuilderEditorPrivate::DuplicateOffsetCm));
}

void UWorldBuilderEditor::CopySelection()
{
	if (not GetIsReady() || M_Selection.IsEmpty())
	{
		return;
	}
	M_CopiedObjects.Reset();
	for (const int32 Key : M_Selection)
	{
		if (const FWorldBuilderObject* Object = M_Document->FindObject(Key))
		{
			M_CopiedObjects.Add(*Object);
		}
	}
}

void UWorldBuilderEditor::PasteObjects(const FVector2D& Center)
{
	if (not GetIsReady() || M_Stroke != EStroke::None || M_CopiedObjects.IsEmpty())
	{
		return;
	}
	// The pasted objects are selected, which only the Objects tool shows.
	M_Settings.Tool = EWorldBuilderTool::Objects;
	M_Settings.PlaceId = NAME_None;
	ApplySettings();
	FBox2D Bounds(ForceInit);
	for (const FWorldBuilderObject& Object : M_CopiedObjects)
	{
		Bounds += Object.Position;
	}
	AddCopies(LOCTEXT("Paste", "Paste"), M_CopiedObjects, Center - Bounds.GetCenter());
}

void UWorldBuilderEditor::AddCopies(const FText& Label, const TArray<FWorldBuilderObject>& Objects, const FVector2D& Offset)
{
	if (Objects.IsEmpty())
	{
		return;
	}
	if (M_Document->Objects.Num() + Objects.Num() > WorldBuilderLimits::MaxObjects)
	{
		OnMapFull.Broadcast();
		return;
	}
	FWorldBuilderEdit Edit;
	Edit.Label = Label;
	TSet<int32> Copies;
	for (const FWorldBuilderObject& Object : Objects)
	{
		FWorldBuilderObject Copy = Object;
		Copy.Key = INDEX_NONE;
		Copy.Position = ClampToMap(Copy.Position + Offset);
		Copy.Key = M_Document->AddObject(Copy);
		Copies.Add(Copy.Key);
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
		M_Selection.Add(Object.Key);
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
		bIsTrigger ? M_Mission.PressTrigger(Ground, Picked) : M_Mission.PressObjective(Ground, Picked);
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

void UWorldBuilderEditor::SetMapType(const EWorldBuilderMapType Type)
{
	if (not GetIsReady() || M_Stroke != EStroke::None)
	{
		return;
	}
	M_Document->Header.Type = Type;
	M_MirrorOptions = FWorldBuilderMirrorOptions::MakeFor(Type);
	const FWorldBuilderCatalogEntry* const Placed = M_Catalog->FindEntry(M_Settings.PlaceId);
	if (Type == EWorldBuilderMapType::Skirmish && Placed && Placed->Category == EWorldBuilderCategory::EnemyBuildings)
	{
		M_Settings.PlaceId = NAME_None;
	}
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
	const TArray<FWorldBuilderStart>& Starts = M_Document->Header.Starts;
	return Starts.IndexOfByPredicate([&Ground](const FWorldBuilderStart& Start)
	{
		return FVector2D::Distance(Start.Position, FVector2D(Ground)) < WorldBuilderEditorPrivate::StartPickRadiusCm;
	});
}

void UWorldBuilderEditor::PressStarts(const FWorldBuilderPointer& Pointer)
{
	if (not Pointer.bIsOnGround)
	{
		return;
	}
	M_StartsBefore = M_Document->Header.Starts;
	M_SelectedStart = FindStartNear(Pointer.Ground);
	const bool bCanAdd = M_StartsBefore.Num() < WorldBuilderLimits::MaxStartPositions;
	if (M_SelectedStart == INDEX_NONE && bCanAdd)
	{
		// A new base looks at the middle of the map.
		const FVector2D Position = ClampToMap(FVector2D(Pointer.Ground));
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
		M_Document->Header.Starts[M_SelectedStart].Position = ClampToMap(FVector2D(Pointer.Ground + M_StrokeStart));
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
	if (not bIsFinalValue)
	{
		return;
	}
	FWorldBuilderEdit Edit;
	Edit.Label = LOCTEXT("Light", "Light");
	if (M_LightingBefore.GetValue() != Lighting)
	{
		Edit.LightingBefore = M_LightingBefore;
		Edit.LightingAfter = Lighting;
	}
	M_LightingBefore.Reset();
	AddEdit(MoveTemp(Edit));
}

void UWorldBuilderEditor::AddEdit(FWorldBuilderEdit&& Edit)
{
	if (not Edit.GetIsEmpty())
	{
		M_History.Add(MoveTemp(Edit));
		bM_HasUnsavedChanges = true;
	}
	OnChanged.Broadcast();
}

void UWorldBuilderEditor::Undo()
{
	if (not GetIsReady() || M_Stroke != EStroke::None)
	{
		return;
	}
	M_Mission.FinishEdit();
	if (const FWorldBuilderEdit* Edit = M_History.Undo(*M_Document, M_Terrain->GetMutableData()))
	{
		ShowEdit(*Edit);
		MarkChanged();
	}
}

void UWorldBuilderEditor::Redo()
{
	if (not GetIsReady() || M_Stroke != EStroke::None)
	{
		return;
	}
	M_Mission.FinishEdit();
	if (const FWorldBuilderEdit* Edit = M_History.Redo(*M_Document, M_Terrain->GetMutableData()))
	{
		ShowEdit(*Edit);
		MarkChanged();
	}
}

void UWorldBuilderEditor::ShowEdit(const FWorldBuilderEdit& Edit)
{
	ShowTerrainChange(Edit.TerrainRect, not Edit.HeightsAfter.IsEmpty(), not Edit.Layers.IsEmpty());
	for (const FWorldBuilderObjectChange& Change : Edit.Objects)
	{
		const int32 Key = Change.After.IsSet() ? Change.After->Key : Change.Before->Key;
		const FWorldBuilderObject* const Object = M_Document->FindObject(Key);
		M_Stage->SyncObject(Key, Object);
		if (not Object)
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
		M_Mission.CheckSelection();
	}
}

float UWorldBuilderEditor::GetObjectRadius(const FName CatalogId) const
{
	const FBox Bounds = GetIsValidStage() ? M_Stage->GetObjectBounds(CatalogId) : FBox(ForceInit);
	return Bounds.IsValid ? static_cast<float>(FMath::Max(FMath::Max(-Bounds.Min.X, Bounds.Max.X),
	                                                      FMath::Max(-Bounds.Min.Y, Bounds.Max.Y))) : 0.f;
}

void UWorldBuilderEditor::MarkChanged()
{
	bM_HasUnsavedChanges = true;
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
		M_Mission.FinishEdit();
		M_Document->Terrain = M_Terrain->GetData();
	}
}

// --------------------------------------------------------------------------------------------------------- Guides

void UWorldBuilderEditor::SyncGhost(const FWorldBuilderPointer& Pointer)
{
	const FWorldBuilderCatalogEntry* const Entry = M_Catalog->FindEntry(M_Settings.PlaceId);
	const bool bIsScatter = Entry && M_Settings.bScatter && Entry->bCanScatter;
	if (not Entry || bIsScatter || not Pointer.bIsOnGround)
	{
		M_Stage->SyncObject(AWorldBuilderObjectStage::GhostKey, nullptr);
		return;
	}
	FWorldBuilderObject Ghost;
	Ghost.CatalogId = Entry->Id;
	Ghost.Position = ClampToMap(FVector2D(Pointer.Ground));
	Ghost.Yaw = M_Settings.PlaceYaw;
	Ghost.Scale = Entry->bCanScale ? M_Settings.PlaceScale : 1.f;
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
		const FLinearColor& Color = GetStartColors()[Index % GetStartColors().Num()];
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

void UWorldBuilderEditor::DrawGuides(const FWorldBuilderPointer& Pointer)
{
	using namespace WorldBuilderEditorPrivate;
	if (not GetIsReady())
	{
		return;
	}
	M_Stage->ClearLines();
	DrawStarts();
	if (M_Document->Header.Type != EWorldBuilderMapType::Skirmish)
	{
		M_Mission.DrawGroups(*M_Stage, *M_Terrain);
		M_Mission.DrawPoints(*M_Stage, *M_Terrain);
	}
	if (M_Settings.Tool == EWorldBuilderTool::Enemy && Pointer.bIsOnGround)
	{
		M_Mission.DrawSnap(FVector2D(Pointer.Ground), *M_Stage);
	}
	if (M_Settings.Tool == EWorldBuilderTool::Objectives)
	{
		M_Mission.DrawObjective(*M_Stage);
	}
	if (M_Settings.Tool == EWorldBuilderTool::Triggers)
	{
		M_Mission.DrawTrigger(*M_Stage);
	}
	for (const int32 Key : M_Selection)
	{
		M_Stage->AddObjectFrame(Key, SelectionColor, GuideWidthCm);
	}
	const bool bIsTerrainTool = M_Settings.Tool == EWorldBuilderTool::Sculpt || M_Settings.Tool == EWorldBuilderTool::Paint;
	const FWorldBuilderCatalogEntry* const Entry = M_Catalog->FindEntry(M_Settings.PlaceId);
	const bool bIsScatter = M_Settings.Tool == EWorldBuilderTool::Objects && Entry && Entry->bCanScatter && M_Settings.bScatter;
	if (Pointer.bIsOnGround && (bIsTerrainTool || bIsScatter))
	{
		const FLinearColor& Color = bIsScatter && Pointer.bShift ? EraseColor : BrushColor;
		const float RadiusCm = M_Settings.RadiusM * CmPerMetre;
		M_Stage->AddGroundRing(FVector2D(Pointer.Ground), RadiusCm, Color, GuideWidthCm);
		M_Stage->AddGroundRing(FVector2D(Pointer.Ground), RadiusCm * (1.f - M_Settings.Falloff), Color, GuideWidthCm * 0.5f);
	}
	const bool bIsRamp = M_Settings.Tool == EWorldBuilderTool::Sculpt && M_Settings.SculptMode == EWorldBuilderSculptMode::Ramp;
	if (M_Stroke == EStroke::Terrain && bIsRamp && Pointer.bIsOnGround)
	{
		M_Stage->AddLine(M_StrokeStart, Pointer.Ground, BrushColor, GuideWidthCm * 2.f);
	}
	if (M_Settings.Tool == EWorldBuilderTool::Objects)
	{
		SyncGhost(Pointer);
	}
	M_Stage->FlushLines();
}

#undef LOCTEXT_NAMESPACE
