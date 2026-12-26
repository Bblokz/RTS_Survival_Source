// Copyright (C) Bas Blokzijl - All rights reserved.

// Scattering with a brush: one object, or a set of them.

#include "WorldBuilderEditor.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "WorldBuilderBrushSet.h"

#define LOCTEXT_NAMESPACE "WorldBuilderEditorBrushSet"

TArray<FName> UWorldBuilderEditor::GetBrushMembers() const
{
	const FWorldBuilderCatalogEntry* const Entry = GetIsPlacing() ? M_Catalog->FindEntry(M_Settings.PlaceId) : nullptr;
	if (not Entry || not Entry->bCanScatter || not M_Settings.bScatter)
	{
		return TArray<FName>();
	}
	// Another object was chosen since, or the set was made on another landscape.
	return M_Settings.BrushSet.Contains(M_Settings.PlaceId) ? M_Settings.BrushSet : TArray<FName>{M_Settings.PlaceId};
}

void UWorldBuilderEditor::ToggleBrushMember(const FName CatalogId)
{
	if (not GetIsReady() || M_Stroke != EStroke::None)
	{
		return;
	}
	const FWorldBuilderCatalogEntry* const Entry = M_Catalog->FindEntry(CatalogId);
	const FName LandscapeId = M_Document->Header.LandscapeId;
	if (not Entry || WorldBuilderBrushSets::GetUsable({CatalogId}, *M_Catalog, LandscapeId).IsEmpty())
	{
		constexpr bool bIsProblem = true;
		OnNotice.Broadcast(LOCTEXT("CannotScatter", "This cannot be scattered with a brush"), bIsProblem);
		return;
	}
	TArray<FName> Members = GetBrushMembers();
	if (Members.IsEmpty() && GetIsPlacing())
	{
		// The object that a click placed until now becomes the first one of the set, if a brush can scatter it.
		Members = WorldBuilderBrushSets::GetUsable({M_Settings.PlaceId}, *M_Catalog, LandscapeId);
	}
	const bool bWasMember = Members.Remove(CatalogId) > 0;
	if (not bWasMember && Members.Num() >= WorldBuilderBrushSets::MaxMembers)
	{
		constexpr bool bIsProblem = true;
		OnNotice.Broadcast(FText::Format(LOCTEXT("SetFull", "A brush holds {0} objects at most"),
		                                 WorldBuilderBrushSets::MaxMembers), bIsProblem);
		return;
	}
	if (not bWasMember)
	{
		Members.Add(CatalogId);
	}
	ChooseBrushMembers(Members);
}

void UWorldBuilderEditor::ChooseBrushMembers(const TArray<FName>& Members)
{
	if (not GetIsReady() || M_Stroke != EStroke::None)
	{
		return;
	}
	M_Settings.BrushSet = WorldBuilderBrushSets::GetUsable(Members, *M_Catalog, M_Document->Header.LandscapeId);
	if (M_Settings.BrushSet.IsEmpty())
	{
		M_Settings.PlaceId = NAME_None;
		ApplySettings();
		return;
	}
	// What the player chose first stays the chosen one for as long as it is in the set.
	if (not M_Settings.BrushSet.Contains(M_Settings.PlaceId))
	{
		M_Settings.PlaceId = M_Settings.BrushSet[0];
	}
	M_Settings.bScatter = true;
	M_Settings.Tool = WorldBuilderTools::GetTool(M_Catalog->FindEntry(M_Settings.PlaceId)->GetPalette());
	ApplySettings();
}

void UWorldBuilderEditor::ChooseObject(const FName CatalogId)
{
	M_Settings.PlaceId = CatalogId;
	M_Settings.BrushSet.Reset();
	ApplySettings();
}

void UWorldBuilderEditor::Scatter(const FWorldBuilderPointer& Pointer, const bool bErase)
{
	constexpr double StepShare = 0.5;
	constexpr double DensityAreaM2 = 100.0;
	constexpr double MinSpacingShare = 0.5;
	constexpr double CmPerMetre = 100.0;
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
	const TArray<FName> Members = GetBrushMembers();
	if (Members.IsEmpty())
	{
		return;
	}
	TMap<FName, double> Radii;
	for (const FName Id : Members)
	{
		Radii.Add(Id, GetObjectRadius(Id));
	}
	const double SpacingCm = FMath::Sqrt(DensityAreaM2 / FMath::Max(M_Settings.ScatterDensity, 0.01f)) * CmPerMetre * MinSpacingShare;
	const FWorldBuilderScatterSpacing Spacing(SpacingCm, Radii);
	const int32 Tries = FMath::CeilToInt32(UE_PI * FMath::Square(M_Settings.RadiusM) / DensityAreaM2 * M_Settings.ScatterDensity);
	for (int32 Try = 0; Try < Tries; ++Try)
	{
		const double Angle = FMath::FRandRange(0.0, UE_DOUBLE_TWO_PI);
		const double Distance = RadiusCm * FMath::Sqrt(FMath::FRand());
		const FVector2D Position = Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Distance;
		const FName Id = Members[FMath::RandHelper(Members.Num())];
		// Pushed back into the map, all that fall outside would stand on its edge.
		const bool bIsOnMap = ClampToMap(Position) == Position;
		if (bIsOnMap && not GetIsCrowded(Id, Position, Spacing))
		{
			PlaceObject(Id, Position);
		}
	}
}

bool UWorldBuilderEditor::GetIsCrowded(const FName CatalogId, const FVector2D& Position,
                                       const FWorldBuilderScatterSpacing& Spacing) const
{
	const double LargestSquared = FMath::Square(Spacing.GetLargest());
	return M_Document->Objects.ContainsByPredicate([&](const FWorldBuilderObject& Object)
	{
		// Asked for every object of the map, so the cheap question comes first.
		const double DistanceSquared = FVector2D::DistSquared(Object.Position, Position);
		return DistanceSquared < LargestSquared && DistanceSquared < FMath::Square(Spacing.Get(CatalogId, Object.CatalogId));
	});
}

void UWorldBuilderEditor::EraseUnderBrush(const FVector2D& Center)
{
	constexpr double CmPerMetre = 100.0;
	const double RadiusCm = M_Settings.RadiusM * CmPerMetre;
	const TArray<FName> Members = GetBrushMembers();
	const TArray<FWorldBuilderObject> Erased = M_Document->Objects.FilterByPredicate([&](const FWorldBuilderObject& Object)
	{
		return Members.Contains(Object.CatalogId) && GetIsObjectShown(Object) && FVector2D::Distance(Object.Position, Center) < RadiusCm;
	});
	for (const FWorldBuilderObject& Object : Erased)
	{
		EraseObject(Object);
	}
}

#undef LOCTEXT_NAMESPACE
