// Copyright (C) Bas Blokzijl - All rights reserved.

// Selecting everything that is the same, and replacing what is selected.

#include "WorldBuilderEditor.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnedObjects.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "WorldBuilderAlike.h"

#define LOCTEXT_NAMESPACE "WorldBuilderEditorAlike"

void UWorldBuilderEditor::SelectAlike()
{
	if (not GetIsReady() || M_Stroke != EStroke::None)
	{
		return;
	}
	TSet<FWorldBuilderAlikeKind> Kinds;
	for (const int32 Key : M_Selection)
	{
		if (const FWorldBuilderObject* const Object = M_Document->FindObject(Key))
		{
			Kinds.Add(WorldBuilderAlike::GetKind(*M_Document, *Object));
		}
	}
	M_Selection.Append(WorldBuilderAlike::Find(*M_Document, Kinds, [this](const FWorldBuilderObject& Object)
	{
		return GetIsObjectShown(Object);
	}));
	OnChanged.Broadcast();
}

bool UWorldBuilderEditor::SelectAlikeOnScreen(const FWorldBuilderPointer& Pointer)
{
	double Distance = 0.0;
	const FWorldBuilderObject* const Picked =
		M_Document->FindObject(M_Stage->PickObject(Pointer.RayStart, Pointer.RayDirection, Distance));
	if (not Picked || not Pointer.Project)
	{
		return false;
	}
	if (not Pointer.bShift)
	{
		M_Selection.Reset();
	}
	const FBox2D Screen(FVector2D::ZeroVector, Pointer.ScreenSize);
	M_Selection.Add(Picked->Key);
	M_Selection.Append(WorldBuilderAlike::Find(*M_Document, {WorldBuilderAlike::GetKind(*M_Document, *Picked)},
	                                           [&](const FWorldBuilderObject& Object)
	{
		const TOptional<FVector> Center = GetIsObjectShown(Object) ? FindObjectCenter(Object) : TOptional<FVector>();
		FVector2D Place;
		return Center.IsSet() && Pointer.Project(Center.GetValue(), Place) && Screen.IsInsideOrOn(Place);
	}));
	ShowToolOf(*Picked);
	OnChanged.Broadcast();
	return true;
}

void UWorldBuilderEditor::StartReplacing()
{
	if (not GetIsReady() || M_Stroke != EStroke::None || not GetIsObjectTool() || M_Selection.IsEmpty())
	{
		return;
	}
	M_Settings.PlaceId = NAME_None;
	bM_IsReplacing = true;
	ApplySettings();
}

bool UWorldBuilderEditor::GetIsReplacing() const
{
	return bM_IsReplacing && not M_Selection.IsEmpty();
}

void UWorldBuilderEditor::ReplaceSelection(const FName CatalogId)
{
	const FWorldBuilderCatalogEntry* const New = GetIsReady() ? M_Catalog->FindEntry(CatalogId) : nullptr;
	if (not New || M_Stroke != EStroke::None || M_Selection.IsEmpty())
	{
		return;
	}
	bM_IsReplacing = false;
	FWorldBuilderObjectCounts Counts = GetCounts();
	for (const int32 Key : M_Selection)
	{
		if (const FWorldBuilderObject* const Object = M_Document->FindObject(Key))
		{
			constexpr int32 OneLess = -1;
			Counts.Add(Object->CatalogId, OneLess);
			Counts.Add(CatalogId);
		}
	}
	// Objects and doodads have limits of their own, and this can turn one into the other.
	if (not Counts.GetFits())
	{
		OnMapFull.Broadcast();
		return;
	}
	const TSet<int32> Named = New->GetCanBeTarget() ? TSet<int32>() : ListNamedTargets();
	WorldBuilderAlike::FNewUnit Unit;
	Unit.Owner = WorldBuilderOwners::Fit(M_Settings.PlaceOwner, M_Document->Header.Type);
	Unit.bIsAirborne = M_Settings.bPlaceAirborne;
	EditSelection(LOCTEXT("Replace", "Replace"), [this, New, &Unit](FWorldBuilderObject& Object)
	{
		const FWorldBuilderCatalogEntry* const Old = M_Catalog->FindEntry(Object.CatalogId);
		if (Old && Old != New)
		{
			Object = WorldBuilderAlike::MakeReplacement(Object, *Old, *New, Unit,
			                                            [this](const FName Id) { return GetObjectMiddle(Id); });
		}
	});
	ShowLayers({WorldBuilderLayers::Get(New->GetPalette())});
	// Only the tool of the new objects shows them as selected.
	M_Settings.Tool = WorldBuilderTools::GetTool(New->GetPalette());
	ApplySettings();
	// Mirroring can have replaced one on another side as well.
	if (Named.Difference(ListNamedTargets()).Num() > 0)
	{
		constexpr bool bIsProblem = true;
		OnNotice.Broadcast(FText::Format(LOCTEXT("LostTargets", "An objective or trigger names what is now {0}: see Check"),
		                                 New->DisplayName), bIsProblem);
	}
}

TSet<int32> UWorldBuilderEditor::ListNamedTargets() const
{
	// A skirmish map keeps its objectives and triggers in the file, but does not use them.
	if (M_Document->Header.Type == EWorldBuilderMapType::Skirmish)
	{
		return TSet<int32>();
	}
	TSet<int32> Named = WorldBuilderAlike::ListNamedKeys(M_Document->Mission);
	for (auto It = Named.CreateIterator(); It; ++It)
	{
		if (not WorldBuilderOwnedObjects::GetCanBeTarget(*M_Document, *M_Catalog, *It))
		{
			It.RemoveCurrent();
		}
	}
	return Named;
}

#undef LOCTEXT_NAMESPACE
