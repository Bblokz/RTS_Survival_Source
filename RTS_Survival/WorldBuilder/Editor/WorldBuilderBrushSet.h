// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

class UWorldBuilderCatalog;
struct FWorldBuilderCatalogEntry;

/** Objects that one brush scatters together, under the name that the player gave them. */
struct FWorldBuilderBrushSet
{
	FString Name;
	TArray<FName> Members;
};

/** Which objects a brush can mix, and the file with the sets that the player keeps. The file belongs to no map. */
namespace WorldBuilderBrushSets
{
	inline constexpr int32 MaxMembers = 12;
	inline constexpr int32 MaxSets = 24;
	inline constexpr int32 MaxNameLength = 24;

	/** @return The members that can be scattered together on this landscape: from the same panel as the first that can. */
	TArray<FName> GetUsable(const TArray<FName>& Members, const UWorldBuilderCatalog& Catalog, FName LandscapeId);

	/** Reads a file that a player can have changed; what makes no sense is left out. */
	TArray<FWorldBuilderBrushSet> Read(const FString& Text);
	FString Write(const TArray<FWorldBuilderBrushSet>& Sets);

	/** @return Where the player's sets are; automatic tests have a file of their own. */
	FString GetFilePath();
	TArray<FWorldBuilderBrushSet> Load(const FString& FilePath);
	bool Save(const FString& FilePath, const TArray<FWorldBuilderBrushSet>& Sets);

	/**
	 * @brief Keeps a set under a name, over one that has it already.
	 * @return False when the name is empty or there are too many sets.
	 */
	bool Keep(const FWorldBuilderBrushSet& Set, TArray<FWorldBuilderBrushSet>& Sets);
}

/** How far a brush keeps the things that it scatters apart: more than the density asks for large ones, less for small ones. */
class FWorldBuilderScatterSpacing
{
public:
	/**
	 * @param SpacingCm What the density asks for.
	 * @param Members What the brush scatters, with their radii. With one member everything keeps SpacingCm.
	 */
	FWorldBuilderScatterSpacing(double SpacingCm, const TMap<FName, double>& Members);

	/** @return Distance between a new member and an object on the map; to one that is no member it is SpacingCm. */
	double Get(FName NewMember, FName OnMap) const;
	/** @return No distance is larger than this. */
	double GetLargest() const { return M_LargestCm; }

private:
	double M_SpacingCm = 0.0;
	double M_LargestCm = 0.0;
	double M_MeanRadiusCm = 0.0;
	TMap<FName, double> M_Radii;
};
