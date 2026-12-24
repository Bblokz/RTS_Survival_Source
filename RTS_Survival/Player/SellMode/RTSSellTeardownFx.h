// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;

/**
 * @brief The look of a sale: the sold structure sinks straight into the ground inside a ring of smoke around its
 * footprint. RTSSellRules::ExecuteSale calls Play just before the teardown. The teardown itself stays instant (storage,
 * refund, selection); what sinks is a copy of the structure's meshes in a temporary actor (Docs/UI/SellMode.md).
 */
namespace RTSSellTeardownFx
{
	/**
	 * @brief Copies the visible meshes of the sold actors into a temporary actor that sinks and is then destroyed, and
	 * raises smoke all around the target's footprint. Call it while the sold actors still stand.
	 * @param Target The structure that is sold; its rotation orients the footprint.
	 * @param SoldActors The target and everything sold with it (RTSSellRules::GatherActorsSoldWithTarget).
	 */
	void Play(AActor& Target, const TArray<AActor*>& SoldActors);

	/** @brief Play for a structure the AI removes outside ExecuteSale: a guest who sees it is told as well. */
	void PlayForAll(AActor& Target, const TArray<AActor*>& SoldActors);
}
