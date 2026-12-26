// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class ABerlinForgeStation;
class UBerlinForgeRescueDropData;
enum class ERTSGameDifficulty : uint8;

/** @brief Flies the tanks in that answer the Forge station crew's call for help and posts them at the station. */
struct FBerlinForgeRescueDrops
{
	/**
	 * @brief Starts one aircraft per tank of the difficulty; the tanks guard the station once they have landed.
	 * @param Station The station that called; its parts give the middle of the landing points.
	 * @param Center Middle of the station's parts.
	 * @param Data Tanks per difficulty, landing points and timing.
	 * @return The number of aircraft on their way.
	 */
	static int32 Launch(ABerlinForgeStation& Station, const FVector& Center, const UBerlinForgeRescueDropData& Data);

	/**
	 * @brief Finds free landing ground for a number of tanks around the station.
	 * @param World World with the navigation.
	 * @param Center Middle of the station's parts.
	 * @param Offsets Authored landing points relative to it.
	 * @param Count Number of points wanted; more than there are offsets goes round again, next to the used ones.
	 */
	static TArray<FVector> FindLandingPoints(UWorld& World, const FVector& Center, const TArray<FVector2D>& Offsets,
	                                         const int32 Count);
};
