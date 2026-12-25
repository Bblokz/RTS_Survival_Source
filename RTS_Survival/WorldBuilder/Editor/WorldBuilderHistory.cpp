// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderHistory.h"

namespace WorldBuilderHistoryPrivate
{
	constexpr int32 MaxSteps = 200;
	constexpr int64 MaxMemoryBytes = 512ll * 1024 * 1024;

	template <typename ElementType>
	TArray<ElementType> CopyRect(const TArray<ElementType>& Source, const int32 SourceWidth, const FIntRect& Rect)
	{
		TArray<ElementType> Copy;
		Copy.Reserve(Rect.Area());
		for (int32 Y = Rect.Min.Y; Y < Rect.Max.Y; ++Y)
		{
			Copy.Append(Source.GetData() + Y * SourceWidth + Rect.Min.X, Rect.Width());
		}
		return Copy;
	}

	template <typename ElementType>
	void PasteRect(TArray<ElementType>& Target, const int32 TargetWidth, const FIntRect& Rect,
	               const TArray<ElementType>& Copy)
	{
		for (int32 Row = 0; Row < Rect.Height(); ++Row)
		{
			FMemory::Memcpy(Target.GetData() + (Rect.Min.Y + Row) * TargetWidth + Rect.Min.X,
			                Copy.GetData() + Row * Rect.Width(), Rect.Width() * sizeof(ElementType));
		}
	}

	void ApplyObjectChange(const FWorldBuilderObjectChange& Change, const bool bForward, FWorldBuilderDocument& Document)
	{
		const TOptional<FWorldBuilderObject>& From = bForward ? Change.Before : Change.After;
		const TOptional<FWorldBuilderObject>& To = bForward ? Change.After : Change.Before;
		if (not To.IsSet())
		{
			Document.RemoveObject(From->Key);
			return;
		}
		if (FWorldBuilderObject* Existing = Document.FindObject(To->Key))
		{
			*Existing = To.GetValue();
			return;
		}
		Document.AddObject(To.GetValue());
	}
}

bool FWorldBuilderEdit::GetIsEmpty() const
{
	return HeightsAfter.IsEmpty() && Layers.IsEmpty() && Objects.IsEmpty() && not StartsAfter.IsSet()
		&& not LightingAfter.IsSet() && not MissionAfter.IsSet() && not RoadsAfter.IsSet()
		&& not FogAfter.IsSet() && not LampsAfter.IsSet() && not LightFunctionAfter.IsSet() && not AmbienceAfter.IsSet();
}

int64 FWorldBuilderEdit::GetMemoryBytes() const
{
	int64 Bytes = HeightsBefore.GetAllocatedSize() + HeightsAfter.GetAllocatedSize() + Objects.GetAllocatedSize();
	for (const FWorldBuilderLayerChange& Layer : Layers)
	{
		Bytes += Layer.Before.GetAllocatedSize() + Layer.After.GetAllocatedSize();
	}
	for (const TOptional<FWorldBuilderMission>* const Mission : {&MissionBefore, &MissionAfter})
	{
		Bytes += Mission->IsSet() ? WorldBuilderTriggers::GetMemoryBytes(Mission->GetValue()) : 0;
	}
	return Bytes;
}

void FWorldBuilderHistory::Add(FWorldBuilderEdit&& Edit)
{
	if (Edit.GetIsEmpty())
	{
		return;
	}
	for (int32 Index = M_Position; Index < M_Edits.Num(); ++Index)
	{
		M_MemoryBytes -= M_Edits[Index].GetMemoryBytes();
	}
	++M_Revision;
	M_Edits.SetNum(M_Position);
	M_MemoryBytes += Edit.GetMemoryBytes();
	M_Edits.Add(MoveTemp(Edit));
	M_Position = M_Edits.Num();
	DropOldEdits();
}

int32 FWorldBuilderHistory::GetFirstStepLength() const
{
	int32 Length = 1;
	while (M_Edits.IsValidIndex(Length) && M_Edits[Length].bFollowsPrevious)
	{
		++Length;
	}
	return Length;
}

void FWorldBuilderHistory::DropOldEdits()
{
	using namespace WorldBuilderHistoryPrivate;
	int32 Steps = 0;
	for (const FWorldBuilderEdit& Edit : M_Edits)
	{
		Steps += Edit.bFollowsPrevious ? 0 : 1;
	}
	// The newest step always stays, however large it is.
	while (Steps > 1 && (Steps > MaxSteps || M_MemoryBytes > MaxMemoryBytes))
	{
		const int32 Length = GetFirstStepLength();
		for (int32 Index = 0; Index < Length; ++Index)
		{
			M_MemoryBytes -= M_Edits[Index].GetMemoryBytes();
		}
		M_Edits.RemoveAt(0, Length);
		M_Position -= Length;
		--Steps;
	}
}

const FWorldBuilderEdit* FWorldBuilderHistory::Undo(FWorldBuilderDocument& Document, FWorldBuilderTerrainData& Terrain)
{
	if (not GetCanUndo())
	{
		return nullptr;
	}
	++M_Revision;
	--M_Position;
	constexpr bool bForward = false;
	Apply(M_Edits[M_Position], bForward, Document, Terrain);
	return &M_Edits[M_Position];
}

const FWorldBuilderEdit* FWorldBuilderHistory::Redo(FWorldBuilderDocument& Document, FWorldBuilderTerrainData& Terrain)
{
	if (not GetCanRedo())
	{
		return nullptr;
	}
	++M_Revision;
	constexpr bool bForward = true;
	Apply(M_Edits[M_Position], bForward, Document, Terrain);
	++M_Position;
	return &M_Edits[M_Position - 1];
}

void FWorldBuilderHistory::Reset()
{
	++M_Revision;
	M_Edits.Reset();
	M_Position = 0;
	M_MemoryBytes = 0;
}

void FWorldBuilderHistory::RecordTerrain(const FWorldBuilderTerrainData& Before, const FWorldBuilderTerrainData& After,
                                         const FIntRect& Rect, FWorldBuilderEdit& OutEdit)
{
	using namespace WorldBuilderHistoryPrivate;
	if (Rect.Area() <= 0)
	{
		return;
	}
	const int32 Width = After.GetVertexCount().X;
	OutEdit.TerrainRect = Rect;
	OutEdit.HeightsBefore = CopyRect(Before.GetHeights(), Width, Rect);
	OutEdit.HeightsAfter = CopyRect(After.GetHeights(), Width, Rect);
	if (OutEdit.HeightsBefore == OutEdit.HeightsAfter)
	{
		OutEdit.HeightsBefore.Empty();
		OutEdit.HeightsAfter.Empty();
	}
	for (int32 Layer = 0; Layer < After.GetLayerCount(); ++Layer)
	{
		FWorldBuilderLayerChange Change;
		Change.Layer = Layer;
		Change.Before = CopyRect(Before.GetWeights(Layer), Width, Rect);
		Change.After = CopyRect(After.GetWeights(Layer), Width, Rect);
		if (Change.Before != Change.After)
		{
			OutEdit.Layers.Add(MoveTemp(Change));
		}
	}
}

void FWorldBuilderHistory::Apply(const FWorldBuilderEdit& Edit, const bool bForward, FWorldBuilderDocument& Document,
                                 FWorldBuilderTerrainData& Terrain)
{
	using namespace WorldBuilderHistoryPrivate;
	const int32 Width = Terrain.GetVertexCount().X;
	if (not Edit.HeightsAfter.IsEmpty())
	{
		PasteRect(Terrain.GetMutableHeights(), Width, Edit.TerrainRect, bForward ? Edit.HeightsAfter : Edit.HeightsBefore);
	}
	for (const FWorldBuilderLayerChange& Layer : Edit.Layers)
	{
		PasteRect(Terrain.GetMutableWeights(Layer.Layer), Width, Edit.TerrainRect, bForward ? Layer.After : Layer.Before);
	}
	for (int32 Index = 0; Index < Edit.Objects.Num(); ++Index)
	{
		// One edit can change an object more than once, so the way back begins with the last change.
		ApplyObjectChange(Edit.Objects[bForward ? Index : Edit.Objects.Num() - 1 - Index], bForward, Document);
	}
	const TOptional<TArray<FWorldBuilderStart>>& Starts = bForward ? Edit.StartsAfter : Edit.StartsBefore;
	if (Starts.IsSet())
	{
		Document.Header.Starts = Starts.GetValue();
	}
	const TOptional<FWorldBuilderLighting>& Lighting = bForward ? Edit.LightingAfter : Edit.LightingBefore;
	if (Lighting.IsSet())
	{
		Document.Lighting = Lighting.GetValue();
	}
	const TOptional<FWorldBuilderMission>& Mission = bForward ? Edit.MissionAfter : Edit.MissionBefore;
	if (Mission.IsSet())
	{
		Document.Mission = Mission.GetValue();
	}
	const TOptional<TArray<FWorldBuilderRoad>>& Roads = bForward ? Edit.RoadsAfter : Edit.RoadsBefore;
	if (Roads.IsSet())
	{
		Document.Roads = Roads.GetValue();
	}
	const TOptional<TArray<FWorldBuilderFog>>& Fog = bForward ? Edit.FogAfter : Edit.FogBefore;
	if (Fog.IsSet())
	{
		Document.Fog = Fog.GetValue();
	}
	const TOptional<TArray<FWorldBuilderLamp>>& Lamps = bForward ? Edit.LampsAfter : Edit.LampsBefore;
	if (Lamps.IsSet())
	{
		Document.Lamps = Lamps.GetValue();
	}
	const TOptional<FWorldBuilderLightFunction>& LightFunction = bForward ? Edit.LightFunctionAfter : Edit.LightFunctionBefore;
	if (LightFunction.IsSet())
	{
		Document.LightFunction = LightFunction.GetValue();
	}
	const TOptional<EWorldBuilderAmbience>& Ambience = bForward ? Edit.AmbienceAfter : Edit.AmbienceBefore;
	Document.Ambience = Ambience.Get(Document.Ambience);
}
