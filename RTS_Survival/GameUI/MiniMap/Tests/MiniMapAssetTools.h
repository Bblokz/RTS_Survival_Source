// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "MiniMapAssetTools.generated.h"

class UMaterial;

/**
 * @brief Editor-only fixes for the minimap materials that the editor tooling cannot reach.
 * Called from Source/Tools/RoundMiniMap/clear_minimap_opacity_constant.py in a headless editor; never at runtime.
 */
UCLASS()
class RTS_SURVIVAL_API UMiniMapAssetTools : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
#if WITH_EDITOR
	/**
	 * @brief Makes the material compile its wired Opacity chain. With UseConstant on, the Opacity pin's constant wins
	 * over the connected expression, so a UI material draws fully opaque whatever is wired (M_UI_MiniMap's round mask).
	 * @param Material The material; recompiled and marked dirty, the caller saves it.
	 * @return True when the Opacity pin is wired and no longer uses its constant.
	 */
	UFUNCTION(BlueprintCallable, Category="RTS|Editor")
	static bool ClearOpacityConstant(UMaterial* Material);
#endif
};
