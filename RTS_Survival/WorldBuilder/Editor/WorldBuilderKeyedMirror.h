// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderMirror.h"

/** Copies things that have a key and a place, and that triggers can name, onto the other parts of the map. */
template <typename ElementType>
class TWorldBuilderKeyedMirror
{
public:
	/** Makes the copy of one thing, without a key of its own. */
	using FMakeCopy = TFunctionRef<ElementType(const ElementType&, const FWorldBuilderMirrorMap&)>;
	/** Whether two things are at one place and look the same. */
	using FGetIsSame = TFunctionRef<bool(const ElementType&, const ElementType&)>;

	TWorldBuilderKeyedMirror(const FWorldBuilderMirrorOptions& Options, const TArray<ElementType>& Elements, const FMakeCopy MakeCopy,
	                         const FGetIsSame GetIsSame)
		: M_Options(Options)
		, M_Elements(Elements)
		, M_GetIsSame(GetIsSame)
	{
		const TArray<ElementType> Sources = Elements.FilterByPredicate([this](const ElementType& Each) { return GetIsSource(Each); });
		const TArray<FWorldBuilderMirrorMap> Maps = WorldBuilderMirror::GetMaps(Options);
		// Where each source and its copies stand.
		TArray<TArray<FVector2D>> Places;
		for (const ElementType& Source : Sources)
		{
			Places.Add({Source.Position});
		}
		// The first map is the source part itself.
		for (int32 Index = Sources.Num(); Index < Sources.Num() * Maps.Num(); ++Index)
		{
			const int32 Source = Index % Sources.Num();
			const ElementType Wanted = MakeCopy(Sources[Source], Maps[Index / Sources.Num()]);
			const bool bIsOnSeam = Places[Source].ContainsByPredicate([&Wanted](const FVector2D& Place)
			{
				return FVector2D::Distance(Place, Wanted.Position) < SamePlaceCm;
			});
			if (bIsOnSeam)
			{
				// It is its own copy there, also when that would look the other way.
				continue;
			}
			Places[Source].Add(Wanted.Position);
			const auto GetIsThis = [this, &Wanted](const ElementType& Each) { return M_GetIsSame(Each, Wanted); };
			if (const ElementType* const Same = Elements.FindByPredicate(GetIsThis))
			{
				M_Fitting.Add(Same->Key);
			}
			else if (not M_Missing.ContainsByPredicate(GetIsThis))
			{
				M_Missing.Add(Wanted);
			}
		}
	}

	/** @return All things of the mirrored map. One that already stands where a copy goes keeps its key, for the triggers that name it. */
	TArray<ElementType> Copy(const TFunctionRef<int32()> TakeKey)
	{
		TArray<ElementType> Result = M_Elements;
		TArray<ElementType> Added;
		for (ElementType& Wanted : M_Missing)
		{
			ElementType* const Old = Result.FindByPredicate([this, &Wanted](const ElementType& Each)
			{
				return not GetIsSource(Each) && not M_Fitting.Contains(Each.Key) && FVector2D::Distance(Each.Position, Wanted.Position) < SamePlaceCm;
			});
			Wanted.Key = Old ? Old->Key : TakeKey();
			if (not Old)
			{
				Added.Add(Wanted);
				continue;
			}
			M_Fitting.Add(Old->Key);
			// Without clearing, what the player put there stays as it is.
			*Old = M_Options.bClearRest ? Wanted : *Old;
		}
		if (M_Options.bClearRest)
		{
			Result.RemoveAll([this](const ElementType& Each) { return not GetIsSource(Each) && not M_Fitting.Contains(Each.Key); });
		}
		Result.Append(Added);
		return Result;
	}

private:
	bool GetIsSource(const ElementType& Element) const
	{
		return WorldBuilderMirror::GetDepth(M_Options, Element.Position) >= -SamePlaceCm;
	}

	// As for the other things of a map: closer than this to the seam counts as on it.
	static constexpr double SamePlaceCm = 10.0;
	const FWorldBuilderMirrorOptions& M_Options;
	const TArray<ElementType>& M_Elements;
	FGetIsSame M_GetIsSame;
	// The keys of what is on the other parts already.
	TSet<int32> M_Fitting;
	TArray<ElementType> M_Missing;
};
