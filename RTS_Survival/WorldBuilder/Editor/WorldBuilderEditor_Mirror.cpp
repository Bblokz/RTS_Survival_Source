// Copyright (C) Bas Blokzijl - All rights reserved.

// Mirroring while the player works: every change is copied onto the other parts of the map in the same undo step.

#include "WorldBuilderEditor.h"

#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "WorldBuilderAutoMirror.h"

#define LOCTEXT_NAMESPACE "WorldBuilderEditorMirror"

namespace WorldBuilderEditorMirrorPrivate
{
	constexpr double DashCm = 450.0;
	constexpr double GapCm = 350.0;
	constexpr float LineWidthCm = 30.f;
	const FLinearColor LineColor(0.55f, 0.95f, 1.f);

}

FText UWorldBuilderEditor::SetIsMirrorOn(const bool bIsOn)
{
	if (not bIsOn)
	{
		bM_IsMirrorOn = false;
		OnChanged.Broadcast();
		return FText();
	}
	ReleaseKey();
	const FText Problem = FindMirrorProblem();
	if (not Problem.IsEmpty() || GetIsInStroke())
	{
		return Problem;
	}
	// Later changes are copied one by one, which only gives equal sides on a map that begins with them.
	constexpr bool bStartsMirroring = true;
	Mirror(bStartsMirroring);
	bM_IsMirrorOn = true;
	OnChanged.Broadcast();
	return FText();
}

void UWorldBuilderEditor::ChooseMirrorOptions(const FWorldBuilderMirrorOptions& Options)
{
	SetMirrorOptions(Options);
	bM_HasChosenMirror = true;
}

TArray<FWorldBuilderEdit> UWorldBuilderEditor::MirrorEdit(const FWorldBuilderEdit& Edit)
{
	TArray<FWorldBuilderEdit> Copies;
	if (not bM_IsMirrorOn)
	{
		return Copies;
	}
	if (Edit.TerrainRect.Area() > 0)
	{
		MirrorTerrainEdit(Edit, Copies);
	}
	MirrorContentEdit(Edit, Copies);
	for (FWorldBuilderEdit& Copy : Copies)
	{
		Copy.bFollowsPrevious = true;
	}
	return Copies;
}

void UWorldBuilderEditor::MirrorTerrainEdit(const FWorldBuilderEdit& Edit, TArray<FWorldBuilderEdit>& OutCopies)
{
	const FWorldBuilderTerrainData Before = M_Terrain->GetData();
	WorldBuilderAutoMirror::CopyTerrain(M_MirrorOptions, Edit, M_Terrain->GetMutableData());
	// One step for each side: one rectangle around all of them would hold most of the map.
	for (const FWorldBuilderMirrorMap& Map : WorldBuilderMirror::GetMaps(M_MirrorOptions))
	{
		const FIntRect Side = WorldBuilderMirror::GetMirroredRect(Map, Edit.TerrainRect, Before.GetVertexCount());
		FWorldBuilderEdit Copy;
		Copy.Label = LOCTEXT("MirrorGround", "Mirror the ground");
		FWorldBuilderHistory::RecordTerrain(Before, M_Terrain->GetData(), Side, Copy);
		ShowTerrainChange(Side, not Copy.HeightsAfter.IsEmpty(), not Copy.Layers.IsEmpty());
		OutCopies.Add(MoveTemp(Copy));
	}
}

void UWorldBuilderEditor::MirrorContentEdit(const FWorldBuilderEdit& Edit, TArray<FWorldBuilderEdit>& OutCopies)
{
	const auto GetMiddle = [this](const FName Id) { return GetObjectMiddle(Id); };
	FWorldBuilderEdit Copy;
	Copy.Label = LOCTEXT("MirrorContent", "Mirror");
	const FText Problem = WorldBuilderAutoMirror::CopyContent(M_MirrorOptions, GetMiddle, Edit, *M_Document, Copy);
	if (not Problem.IsEmpty())
	{
		OnNotice.Broadcast(Problem, true);
	}
	const TOptional<FVector2D> SelectedStart = Edit.StartsAfter.IsSet() && Edit.StartsAfter->IsValidIndex(M_SelectedStart)
		                                           ? (*Edit.StartsAfter)[M_SelectedStart].Position
		                                           : TOptional<FVector2D>();
	ShowEdit(Copy);
	if (SelectedStart.IsSet())
	{
		// Showing the change drops the selection, but the start that the player holds is still there.
		M_SelectedStart = FindStartNear(FVector(SelectedStart.GetValue(), 0.0));
	}
	OutCopies.Add(MoveTemp(Copy));
}

void UWorldBuilderEditor::DrawMirrorLines() const
{
	using namespace WorldBuilderEditorMirrorPrivate;
	if (not bM_IsMirrorOn)
	{
		return;
	}
	const double Edge = M_Document->Header.GetHalfExtentCm();
	for (const FVector2D& Seam : WorldBuilderMirror::GetSeams(M_MirrorOptions))
	{
		// A seam that runs to a corner of the map is longer than one that runs to a side.
		const double Length = Edge / Seam.GetAbsMax();
		for (double Along = -Length; Along < Length; Along += DashCm + GapCm)
		{
			const double End = FMath::Min(Along + DashCm, Length);
			M_Stage->AddGroundPath({Seam * Along, Seam * End}, LineColor, LineWidthCm);
		}
	}
}

#undef LOCTEXT_NAMESPACE
