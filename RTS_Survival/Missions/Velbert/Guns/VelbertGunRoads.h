// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AVelbertDirector;

/** The middle of a gun place and where its guns look. */
struct FVelbertGunPost
{
	FVector Place = FVector::ZeroVector;
	double Yaw = 0.0;
};

/** @brief The three gun places and the roads between them, from the layout. Places count from 0. */
namespace VelbertGunRoads
{
	// Between units of a convoy that appears on the road.
	constexpr double RoadGapCm = 900.0;

	/** @return guns_1 to guns_3 on the ground. Without a facing in the layout the guns look at the workshop. */
	FVelbertGunPost FindPlace(const AVelbertDirector& Director, int32 GunPlace);

	/** @return Where a truck unloads: behind the guns, so that it does not push into them. */
	FVelbertGunPost FindUnloading(const AVelbertDirector& Director, int32 GunPlace);

	/** @return All points of guns_move_1 and guns_move_2 between two places; empty when it is no way forward. */
	TArray<FVector> FindRoad(const AVelbertDirector& Director, int32 FromPlace, int32 ToPlace);

	/** @return A post of its own for each of the units, from the posts of the forces (guns_1 ...) or in rows. */
	TArray<FVelbertGunPost> FindPosts(const AVelbertDirector& Director, int32 GunPlace, int32 Guns, int32 Escort);
}
