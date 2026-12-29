// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "UObject/WeakObjectPtr.h"

#include "WarsawShellMarks.generated.h"

class AProjectile;
class UMaterialInterface;
class UStaticMesh;

/** @brief The ring on the ground where one shell of the Citadel battery comes down. Lies in the world, not on the HUD. */
UCLASS(NotPlaceable, NotBlueprintable)
class RTS_SURVIVAL_API AWarsawShellMark : public AActor
{
	GENERATED_BODY()

public:
	AWarsawShellMark();

	/** @param RadiusCm How far the blast reaches. */
	void Show(UMaterialInterface& Material, double RadiusCm);

private:
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_Plane = nullptr;
};

/**
 * @brief Watches the shells of the battery in the air and shows a ring for each one until it comes down. It only looks at the
 * shells; the shared weapon code knows nothing of it. Owned by the battery crew.
 */
UCLASS()
class RTS_SURVIVAL_API UWarsawShellMarks : public UObject
{
	GENERATED_BODY()

public:
	void Begin(float RadiusCm);
	/** @brief Takes all rings away and shows no new ones. */
	void End();

private:
	void Look();
	void AddMark(AProjectile& Shell);

	UPROPERTY()
	TObjectPtr<UMaterialInterface> M_Material = nullptr;

	TMap<TWeakObjectPtr<AProjectile>, TWeakObjectPtr<AWarsawShellMark>> M_Marks;
	FTimerHandle M_Timer;
	float M_RadiusCm = 0.f;
};
