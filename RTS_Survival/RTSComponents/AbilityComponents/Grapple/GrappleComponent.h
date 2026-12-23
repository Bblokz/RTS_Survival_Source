// Copyright Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GrappleComponent.generated.h"

class ASquadController;
class ASquadUnit;
class USoundBase;
struct FGrenadeThrowPreviewSquad;

struct FGrappleRider
{
	TWeakObjectPtr<ASquadUnit> Soldier;
	TWeakObjectPtr<AActor> HeldItem;
	TWeakObjectPtr<UStaticMeshComponent> Launcher;
	TWeakObjectPtr<UStaticMeshComponent> Cable;
	TWeakObjectPtr<UStaticMeshComponent> Hook;
	FVector Start = FVector::ZeroVector;
	FVector End = FVector::ZeroVector;
	bool bWasHidden = false;
	ECollisionEnabled::Type Collision = ECollisionEnabled::QueryAndPhysics;
};

/** @brief Owned by eligible squads. The same range planner drives cursor prediction and queued traversal. */
UCLASS()
class UGrappleComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGrappleComponent();
	static constexpr float Range = 1200.f;
	static constexpr float MarkerRadius = 95.f;
	bool IsPerched() const { return bM_Perched; }
	bool IsReeling() const { return M_Phase == EPhase::Reeling; }
	void ShowTargetingGear();
	void HideTargetingGear();
	void Start(const FVector& Target);
	void Cancel();

	/**
	 * @brief Use the grenade renderer to preview the real squad path before starting a traversal.
	 * @param Squad Selected squad with a grapple card.
	 * @param Target Cursor hit in world space.
	 * @param OutPlan Projected path and per-soldier launch positions.
	 * @return True when walking is necessary and possible.
	 */
	bool Preview(ASquadController& Squad, const FVector& Target, FGrenadeThrowPreviewSquad& OutPlan) const;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	/** @brief Client: launcher, line and hook of one soldier; the host moves the soldier himself. */
	static void NetCopy_Reel(const struct FRTSNetCuePlayArgs& Args);

private:
	enum class EPhase : uint8 { Idle, Approach, Reeling };
	EPhase M_Phase = EPhase::Idle;
	bool bM_Perched = false;
	bool bM_LandingOnWall = false;
	float M_Elapsed = 0.f;
	FVector M_Target = FVector::ZeroVector;
	TArray<FGrappleRider> M_Riders;
	TArray<FGrappleRider> M_TargetingGear;
	void LoadPresentation();
	UStaticMesh* GetLauncher(const ASquadController& Squad) const;
	static void SwapHeldItem(FGrappleRider& Rider, UStaticMesh* Launcher);
	static void RestoreHeldItem(FGrappleRider& Rider);

	UPROPERTY()
	TObjectPtr<UStaticMesh> M_GermanLauncher;
	UPROPERTY()
	TObjectPtr<UStaticMesh> M_SovietLauncher;
	UPROPERTY()
	TObjectPtr<UStaticMesh> M_Line;
	UPROPERTY()
	TObjectPtr<UStaticMesh> M_Hook;
	UPROPERTY()
	TObjectPtr<USoundBase> M_ReelSound;
	UPROPERTY()
	TObjectPtr<USoundBase> M_LandingSound;

	bool GetIsValidPresentation() const;
	bool PlanApproach(ASquadController& Squad, const FVector& Target, FVector& OutWalk) const;
	bool PrepareLanding(ASquadController& Squad);
	void BeginReel(ASquadController& Squad);
	void Equip(FGrappleRider& Rider, UStaticMesh* Launcher);
	void UpdateRider(FGrappleRider& Rider, float Progress) const;
	static void DrawLine(const FGrappleRider& Rider, float Progress);
	static void RemoveLine(const FGrappleRider& Rider);
	void NetCopy_AddRider(const ASquadController& Squad, ASquadUnit& Soldier, const FVector& End);
	void NetCopy_TickReel(float DeltaTime);
	void Restore(bool bCompleted);
	void Finish(ASquadController& Squad, bool bCompleted);
};
