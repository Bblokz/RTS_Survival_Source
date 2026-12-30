// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "VelbertDeathCover.generated.h"

class FPurpleDeathField;
class UMaterialInstanceDynamic;
class UPurpleDeathGrowthSubsystem;
class UTexture2D;
class UVelbertDeathRoots;
struct FPurpleDeathSource;
class UVelbertDeathTuning;

/**
 * @brief The skin of one growth on Ger_Velbert. It lies over all ground that hurts and sends harmless fingers a little
 * further, longest where the ground lies low; black roots claw out of its edge. The growth's own tiles know the ground only one cell past their edge, so this one measures the ground itself.
 * It reads the state of the growth from the growth's own material, so it spreads, burns back and dries with it.
 */
UCLASS(NotBlueprintable, Transient)
class UVelbertDeathCover : public UInstancedStaticMeshComponent
{
	GENERATED_BODY()

public:
	UVelbertDeathCover();

	/**
	 * @brief Takes its skin and its place, still invisible.
	 * @param Site Middle of the growth, on the ground.
	 * @param Number Number of the site, for a different edge at each one.
	 * @param Tuning Skin and colours.
	 * @return False without a skin.
	 */
	bool Setup(const FVector& Site, int32 Number, const UVelbertDeathTuning& Tuning);

	/** @brief Measures the ground a few points at a time. @param MaxPoints Most traces now. @return True when all is known. */
	bool MeasureGround(int32 MaxPoints);

	/** @brief Makes the roots of the edge; only on a registered skin. @param Tuning Reach of the growth. */
	void MakeRoots(const UVelbertDeathTuning& Tuning);

	/** @param OpenTime Growth time at which the canister burst. */
	void SetOpenTime(float OpenTime);

	/** @brief Plants the roots along the edge the growth has got to; needs no picture. @param Growth The growth. */
	void PlantRoots(const UPurpleDeathGrowthSubsystem& Growth);

	/**
	 * @brief Takes over the state of the growth; from then on it is ready to be shown.
	 * @param Skin What the growth's own tiles wear.
	 * @param Growth The growth itself, for the roots.
	 */
	void Follow(const UMaterialInstanceDynamic& Skin, const UPurpleDeathGrowthSubsystem& Growth);

	/** @return Whether it knows its ground and the state of the growth, so it can take the place of the growth's own tiles. */
	// The engine draws a new component in default grey until its shaders are prepared, each time, however often they were drawn before.
	bool GetIsReady() const { return bM_IsReady && not IsPSOPrecaching(); }

	/** @return Whether all ground this source can ever hurt lies under this skin. */
	bool GetIsOver(const FPurpleDeathSource& Source) const;

	/** @param bIsLive Whether the growth still covers something. @return True when it has been gone for a while. */
	bool GetIsSpent(bool bIsLive);

	/**
	 * @brief How much skin lies at a place. Slow; for tests.
	 * @param Field The growth.
	 * @param Location Where.
	 * @param Time Growth time.
	 * @param Edge The noise of the picture is baked in a texture, so this takes its limits: 0 the narrowest harmless edge, 1 the widest.
	 * @return 0 to 1 as the shader gets it, skin from LeastShown on.
	 */
	float GetShownAt(const FPurpleDeathField& Field, const FVector2D& Location, float Time, float Edge) const;

	const TArray<TObjectPtr<UVelbertDeathRoots>>& GetRoots() const { return M_Roots; }

	// Past the hurting ground skin may lie up to here.
	static constexpr float MostRadiusCm = 2200.f;
	static constexpr float LeastShown = 0.33f;
	// In the meshes of the growth.
	static const TCHAR* const TileName;

protected:
	virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;

private:
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> M_Skin;

	UPROPERTY()
	TObjectPtr<UTexture2D> M_HeightTexture;

	UPROPERTY()
	TArray<TObjectPtr<UVelbertDeathRoots>> M_Roots;

	TArray<float> M_Heights;
	FVector M_Site = FVector::ZeroVector;
	FVector2D M_Corner = FVector2D::ZeroVector;
	float M_LastLive = 0.f;
	bool bM_IsReady = false;

	float MeasureHeight(const FVector2D& Location) const;
	// How far the edge likes to run at a point: 1 in a hollow and downhill, 0 on a crest and uphill.
	float GetEdgeReach(int32 Point) const;
	void MakeHeightTexture();
	void LayTiles();
};
