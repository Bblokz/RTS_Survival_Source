// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BxpAnimatedCraneComponent.generated.h"

class UAnimSequence;
class USkeletalMeshComponent;
class UStaticMesh;

namespace BxpAnimatedCraneTags
{
	// Component tag of the crane's skeletal mesh (the moving crane), set on the Blueprint's component.
	inline constexpr const TCHAR* Crane = TEXT("AnimatedCrane");
}

/**
 * @brief Work cycles for a building expansion crane that comes as an animated skeletal mesh (the Soviet construction
 * crane). Whoever gives the crane work calls SetWorking (the skirmish AI while its crane queue builds a defense); the
 * crane plays its cycles one after another and, once the work runs out, finishes the current cycle and rests.
 * The expansion calls InitCrane once, ShowAtRest when built, HideAtRest on pack-up and Freeze on death.
 * @note Blueprint: tag the crane's skeletal mesh component AnimatedCrane (attached to the building mesh, no collision),
 * fill M_WorkCycles with loops that start and end at the rest pose and set M_BuiltBuildingMesh.
 */
UCLASS(ClassGroup=(RTS), meta=(BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UBxpAnimatedCraneComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBxpAnimatedCraneComponent();

	/** @brief Finds the tagged crane and hides it: until built, the construction mesh shows the whole crane. */
	void InitCrane();

	void ShowAtRest();
	void HideAtRest();

	/** @brief The crane stops where it is and keeps following the visibility of the building mesh it hangs from. */
	void Freeze();

	/** @brief Starts the work cycles, or lets the running cycle end at the rest pose when the work stops. */
	void SetWorking(const bool bWorking);

	bool GetIsWorking() const { return bM_WantsWork; }
	bool GetIsPlayingCycle() const { return bM_IsPlayingCycle; }
	bool GetIsShown() const { return bM_IsShown; }
	bool GetHasCrane() const { return M_CraneMesh.IsValid(); }
	int32 GetStartedCycleCount() const { return M_StartedCycleCount; }

	/** @return The building mesh without the moving crane (replaces the expansion's building mesh), or null. */
	UStaticMesh* GetBuiltBuildingMesh() const { return M_BuiltBuildingMesh; }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// What stays standing once built: the pedestal. The expansion's init meshes stay the whole crane for construction.
	UPROPERTY(EditDefaultsOnly, Category = "Crane", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UStaticMesh> M_BuiltBuildingMesh;

	// Played in order while working; each loop must start and end at the rest pose, so cycles chain without a jump.
	UPROPERTY(EditDefaultsOnly, Category = "Crane", meta = (AllowPrivateAccess = "true"))
	TArray<TObjectPtr<UAnimSequence>> M_WorkCycles;

	UPROPERTY()
	TWeakObjectPtr<USkeletalMeshComponent> M_CraneMesh;

	FTimerHandle M_CycleTimer;
	FTimerHandle M_FrozenTimer;
	int32 M_NextCycleIndex = 0;
	int32 M_StartedCycleCount = 0;
	bool bM_WantsWork = false;
	bool bM_IsPlayingCycle = false;
	bool bM_IsShown = false;
	bool bM_IsFrozen = false;

	void StartNextCycle();
	void OnCycleFinished();
	void ApplyRestPose() const;
	void ClearCycleTimer();
	void MirrorParentVisibility() const;
	UAnimSequence* GetValidCycle(const int32 Index) const;

	bool GetIsValidCraneMesh() const;
};
