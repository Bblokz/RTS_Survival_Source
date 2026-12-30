// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class UPrimitiveComponent;

/**
 * The engine cannot tell where a collision made of triangles is nearest, and most hulls and houses have one. Here every
 * such shape gets points spread over its surface, once per mesh and shared by all that use it; asking is then a walk
 * through a short list, without any physics.
 */
namespace PDHullPoints
{
	/**
	 * @param Part Any part.
	 * @param From Where the attacker stands.
	 * @param OutPoint [out] The point of its surface nearest to him, in the world.
	 * @return False when the collision of the part is not made of triangles, or is far away.
	 */
	bool FindNearest(const UPrimitiveComponent& Part, const FVector& From, FVector& OutPoint);
}
