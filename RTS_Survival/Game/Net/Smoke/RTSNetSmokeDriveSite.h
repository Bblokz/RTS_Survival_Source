// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

class UNavigationSystemV1;
class UWorld;

namespace RTSNetSmoke
{
	// A drive is put this far from every unit of another player that can fight, measured from its middle. A
	// force within reach of guns loses units, takes cover and turns to fire: the run then measures a fight and
	// not the march the checks were written for (smoke run s5_scale: 4500 to 11000 cm from howitzer pits).
	constexpr double DriveSiteSafeDistanceCm = 18000.0;

	/**
	 * @brief The places of the units that can fight, by whose enemy they are. Aircraft are left out: they fly
	 * about, and a site must not depend on where one happens to be.
	 * @param OutOfHuman Units of any player but the human one: enemies of the human player's units.
	 * @param OutOfFirstAI Units of any player but the first AI player.
	 */
	void ReadDriveSiteHostiles(UWorld& World, TArray<FVector>& OutOfHuman, TArray<FVector>& OutOfFirstAI);

	/** @return The distance along the ground to the nearest of the places; ten safe distances without one. */
	double GetNearestDriveSiteHostileCm(const TArray<FVector>& Places, const FVector& From);

	/**
	 * @brief The places a drive may stand: a grid over the whole navigation mesh, in a fixed order, without
	 * the places within the safe distance of a hostile unit, nearest to the hostile units first. The same for
	 * every run on a map, wherever the game put a camera.
	 * @return How many places the grid has, the unsafe ones included.
	 */
	int32 GetSafeDriveSites(const UNavigationSystemV1& NavigationSystem, const TArray<FVector>& Hostiles,
	                        TArray<FVector>& OutSafeSites);

	/**
	 * @brief Puts the host's camera on a place on the ground, the way the game puts it on the player's start
	 * location: the zoom and the angle stay, and the host's edge scroll is switched off. Writes a DRIVESITE
	 * host_camera_placed line, or host_camera_failed; TickDriveSiteCamera holds the camera there from then on.
	 */
	bool PlaceHostCameraOnDriveSite(UWorld& World, const FVector& Ground, double NowSeconds, const TCHAR* DriveName);

	/**
	 * @brief Host, every frame of a drive: holds the camera a drive placed. Keeps the edge scroll off, puts the
	 * pawn back when the game moved it (counted, a host_camera_put_back line for the first few) and writes a
	 * host_camera line every second with where the middle of the screen lies. Nothing without a placed camera.
	 */
	void TickDriveSiteCamera(UWorld& World, double NowSeconds);

	/** Where the small drives (vehicles, squads, removals, hide and show) stand. */
	struct FSmallDriveSite
	{
		// On the navigation mesh: what the drives measure their lanes from, and where the host's camera looks.
		FVector Anchor = FVector::ZeroVector;
		// To the nearest hostile unit that can fight.
		double HostileCm = 0.0;
		// Places of the grid around the anchor that lie on the navigation mesh, and how many the grid has.
		int32 NumSpots = 0;
		int32 NumSpotsOfGrid = 0;
		bool bIsFound = false;
		bool bIsCameraPlaced = false;
		// Why not, as one word for the log.
		const TCHAR* FailReason = TEXT("not_searched");
	};

	/**
	 * @brief The one site of the small drives: chosen at the first call in a world and kept, so every drive
	 * stands under the one camera of the host. The first safe place of the map with all the room, nearest to
	 * the hostile units first; without one the place with the most room, if that is enough. Puts the host's
	 * camera on it and writes a DRIVESITE chosen or failed line.
	 */
	const FSmallDriveSite& GetSmallDriveSite(UWorld& World, UNavigationSystemV1& NavigationSystem, double NowSeconds);

	/**
	 * @brief Where the small drives may put the second player's units: the ground under the safe places of
	 * the map as that player's units see it, nearest to their enemies first. The site of the small drives,
	 * the place the joined player looks from and the far places taken before count as enemies, so a place is
	 * the safe distance from each of them. Not measured from where a camera stands: that put the far lane off
	 * the map from some sites (run s5_small3: no far squad).
	 * @param ViewLocation Where the joined player looks from; null without one.
	 * @param OutGrounds At most 64 places; empty before the small site was found.
	 */
	void GetSmallDriveFarSites(UWorld& World, UNavigationSystemV1& NavigationSystem, const FVector* ViewLocation,
	                           TArray<FVector>& OutGrounds);

	/** @brief A drive put far units here: the next far place is looked for the safe distance away from it. */
	void NoteSmallDriveFarPlaceTaken(UWorld& World, const FVector& Place);
}

#endif // RTS_WITH_MAP_TESTS
