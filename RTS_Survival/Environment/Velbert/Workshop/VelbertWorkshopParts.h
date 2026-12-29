// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class USceneComponent;

/**
 * @brief What the mills and the evacuation share: parts of the Blueprint that show by component tag.
 * A part with one or more of the actor's look tags shows only in those looks; a part without any is left as it is.
 */
struct FVelbertWorkshopParts
{
	/**
	 * @brief Shows and hides the tagged parts of an actor: meshes, decals, lights, effects and sounds.
	 * @param Owner The actor whose components carry the tags.
	 * @param LookTags One tag per state, in the order of the state numbers.
	 * @param Look The state to show.
	 * @param bInstant True cuts running effects and sounds off instead of letting them fade.
	 */
	static void ShowLook(const AActor& Owner, TConstArrayView<FName> LookTags, int32 Look, bool bInstant);

	/** @brief Shows or hides the parts with one tag that is no look, whatever the state is. */
	static void ShowTagged(const AActor& Owner, const FName& PartTag, bool bShow, bool bInstant);

	/** @brief Dims the lights with this tag. Share is a part of the brightness set in the Blueprint, 0 to 1. */
	static void SetLightShare(const AActor& Owner, const FName& PartTag, float Share);

	/** @return World transforms of the components with this tag, in the order of their names. */
	static TArray<FTransform> GetPoints(const AActor& Owner, const FName& PointTag);

private:
	static bool GetNamesAnyLook(const USceneComponent& Part, TConstArrayView<FName> LookTags);
	static void ShowPart(USceneComponent& Part, bool bShow, bool bInstant);
	static void ShowSound(class UAudioComponent& Sound, bool bShow, bool bInstant);
	static void ShowEffect(class UNiagaraComponent& Effect, bool bShow, bool bInstant);
};
