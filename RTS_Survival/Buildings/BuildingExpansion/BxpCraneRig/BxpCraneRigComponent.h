// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BxpCraneRigComponent.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class UTrainerComponent;

namespace BxpCraneRigTags
{
	// Static mesh component tags of the crane's moving parts, set on the Blueprint's components.
	// The slewing upper (house + boom) turns about its own pivot, the slew axis.
	inline constexpr const TCHAR* Slew = TEXT("CraneSlew");
	// The hoist rope: pivot at the boom tip, modelled hanging RopeMeshLengthCm down; attached to the slew part.
	inline constexpr const TCHAR* Rope = TEXT("CraneRope");
	// The grab with its load: pivot at the rope's end; attached to the slew part.
	inline constexpr const TCHAR* Grab = TEXT("CraneGrab");
}

/** One place the crane swings to while it works: it lowers the grab there, holds, and lifts it again. */
USTRUCT(BlueprintType)
struct FBxpCraneRigStop
{
	GENERATED_BODY()

	// Slew angle from the rest pose (Unreal yaw, degrees). The crane turns straight from one stop's angle to the next
	// one's (no wrap-around), so the order of the values picks the way round.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float SlewYawOffsetDeg = 0.f;

	// How far the grab goes down below its rest height (cm).
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float DropCm = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float HoldSeconds = 1.f;
};

UENUM()
enum class EBxpCraneRigPhase : uint8
{
	Idle,
	Slewing,
	Lowering,
	Holding,
	Raising,
	// Back to the rest pose once the work ran out.
	Returning
};

/** The grab's swing on the rope: a damped pendulum driven by the boom tip's acceleration (the slew's parent frame). */
USTRUCT()
struct FBxpCraneRigSwing
{
	GENERATED_BODY()

	// Horizontal offset of the grab from straight under the tip (cm) and its rate.
	FVector2D Offset = FVector2D::ZeroVector;
	FVector2D Velocity = FVector2D::ZeroVector;

	FVector2D PreviousTip = FVector2D::ZeroVector;
	FVector2D PreviousTipVelocity = FVector2D::ZeroVector;
	bool bHasPreviousTip = false;

	void Reset() { *this = FBxpCraneRigSwing(); }
};

/**
 * @brief Procedural work cycle for a building expansion crane: while the owner's trainer counts down (the supply
 * crane building a field defense) it slews between its stops, lowering and lifting the grab; afterwards it returns
 * to rest. The owner calls InitRig once, ShowAtRest when built, HideAtRest on pack-up and Freeze on death.
 * @note Blueprint: tag the moving static mesh components CraneSlew, CraneRope and CraneGrab (rope + grab attached to
 * the slew part at their rest pose), fill M_Stops and set M_BuiltBuildingMesh.
 */
UCLASS(ClassGroup=(RTS), meta=(BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UBxpCraneRigComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBxpCraneRigComponent();

	/** @brief Finds the tagged parts, keeps their rest pose and hides them (the construction mesh shows the crane). */
	void InitRig();

	void ShowAtRest();
	void HideAtRest();

	/**
	 * @brief The crane stops where it is and goes down with the building mesh it is attached to; it keeps following
	 * that mesh's visibility, since a collapse hides only the mesh itself (not its children).
	 */
	void Freeze();

	/**
	 * @brief Work handed to the crane from outside its own queue: the skirmish AI's crane queue (the AI owner has no
	 * trainer). The crane works while this is set or its queue counts down.
	 */
	void SetExternalWork(const bool bWorking) { bM_HasExternalWork = bWorking; }
	bool GetHasExternalWork() const { return bM_HasExternalWork; }

	EBxpCraneRigPhase GetPhase() const { return M_Phase; }
	float GetSlewYawOffsetDeg() const { return M_SlewYawDeg; }
	float GetDropCm() const { return M_DropCm; }
	bool GetHasParts() const { return M_SlewMesh.IsValid(); }

	/** @return The building mesh without the moving parts (replaces the expansion's building mesh), or null. */
	UStaticMesh* GetBuiltBuildingMesh() const { return M_BuiltBuildingMesh; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

private:
	// What stays standing once built (the crane without its moving parts). The expansion's InitBuildingExpansion
	// meshes stay the whole crane for construction; this one replaces its building mesh.
	UPROPERTY(EditDefaultsOnly, Category = "Crane", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UStaticMesh> M_BuiltBuildingMesh;

	UPROPERTY(EditDefaultsOnly, Category = "Crane", meta = (AllowPrivateAccess = "true"))
	TArray<FBxpCraneRigStop> M_Stops;

	UPROPERTY(EditDefaultsOnly, Category = "Crane", meta = (AllowPrivateAccess = "true"))
	float M_SlewDegreesPerSecond = 24.f;

	UPROPERTY(EditDefaultsOnly, Category = "Crane", meta = (AllowPrivateAccess = "true"))
	float M_HoistCmPerSecond = 90.f;

	// Length the rope mesh is modelled at; the rope component is scaled along Z to the current rope length.
	UPROPERTY(EditDefaultsOnly, Category = "Crane", meta = (AllowPrivateAccess = "true"))
	float M_RopeMeshLengthCm = 100.f;

	// How much of the swing dies away per second (1 / s); the largest swing the grab may reach (degrees).
	UPROPERTY(EditDefaultsOnly, Category = "Crane", meta = (AllowPrivateAccess = "true"))
	float M_SwingDamping = 1.4f;

	UPROPERTY(EditDefaultsOnly, Category = "Crane", meta = (AllowPrivateAccess = "true"))
	float M_MaxSwingDeg = 9.f;

	UPROPERTY()
	TWeakObjectPtr<UStaticMeshComponent> M_SlewMesh;

	UPROPERTY()
	TWeakObjectPtr<UStaticMeshComponent> M_RopeMesh;

	UPROPERTY()
	TWeakObjectPtr<UStaticMeshComponent> M_GrabMesh;

	FTransform M_SlewRest = FTransform::Identity;
	// Rope top (boom tip) in the slew part's space, and the rope length of the rest pose (cm).
	FVector M_RopeTop = FVector::ZeroVector;
	float M_RestRopeLengthCm = 0.f;

	EBxpCraneRigPhase M_Phase = EBxpCraneRigPhase::Idle;
	int32 M_StopIndex = 0;
	float M_PhaseTime = 0.f;
	float M_PhaseDuration = 0.f;
	float M_PhaseFrom = 0.f;
	float M_PhaseTo = 0.f;

	float M_SlewYawDeg = 0.f;
	float M_DropCm = 0.f;

	UPROPERTY()
	FBxpCraneRigSwing M_Swing;

	bool bM_IsShown = false;

	// Dead: no more work, only the visibility of the slew part's parent (the building mesh) is mirrored.
	bool bM_IsFrozen = false;

	bool bM_HasExternalWork = false;

	void MirrorParentVisibility() const;

	// World time the owner's queue last counted down; the crane keeps working through short gaps between items.
	float M_LastWorkTime = -1.f;

	/** @return Whether the owner's queue counts down an item now or did so a moment ago (the crane has work). */
	bool UpdateIsOwnerWorking();

	UTrainerComponent* GetOwnerTrainer() const;

	void AdvancePhase(const float DeltaTime, const bool bIsWorking);
	void AdvanceIdle(const bool bIsWorking);
	void AdvanceSlew(const bool bIsWorking, const float Alpha);
	void AdvanceLower(const bool bIsWorking, const float Alpha);
	void AdvanceHold(const bool bIsWorking);
	void AdvanceRaise(const bool bIsWorking, const float Alpha);
	void AdvanceReturn(const bool bIsWorking, const float Alpha);

	void BeginSlewToStop(const int32 StopIndex);
	void BeginLower();
	void BeginRaise();
	void BeginReturn();
	void BeginPhase(const EBxpCraneRigPhase NewPhase, const float From, const float To, const float Duration);

	void UpdateSwing(const float DeltaTime);
	void StepSwing(const float StepSeconds, const FVector2D& TipAcceleration, const float RopeLengthCm);
	FVector2D GetTipInParentPlane() const;

	void ApplyPose() const;
	void ResetPose();
	void UpdateTickRate();

	bool GetIsValidSlewMesh() const;
	bool GetIsValidRopeMesh() const;
	bool GetIsValidGrabMesh() const;
};
