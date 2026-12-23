// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/MasterObjects/HealthBase/HPActorObjectsMaster.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldMine.h"
#include "WeevilCrawler.generated.h"

class UStaticMeshComponent;

/** @brief How the crawler drives and when it goes off. */
USTRUCT(BlueprintType)
struct FWeevilCrawlerSettings
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weevil", meta=(ClampMin="10"))
	float DriveSpeed = 450.f;

	// Degrees per second the crawler turns towards its next path point.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weevil", meta=(ClampMin="10"))
	float TurnSpeed = 160.f;

	// Seconds it takes to roll down the rack onto the ground.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weevil", meta=(ClampMin="0.1"))
	float RollOffSeconds = 0.8f;

	// It goes off when the snout is this close to the hull or wall of its target.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weevil", meta=(ClampMin="10"))
	float FuseDistance = 90.f;

	// Radio batteries: it goes off where it is after this many seconds.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weevil", meta=(ClampMin="1"))
	float MaxLifeSeconds = 30.f;

	// A moving target is followed: the path is searched again this often.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weevil", meta=(ClampMin="0.1"))
	float RepathSeconds = 0.75f;

	// Part of the blast left when it is shot before it reaches a target.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weevil", meta=(ClampMin="0", ClampMax="1"))
	float ShotDownBlastScale = 0.5f;
};

UENUM()
enum class EWeevilCrawlerState : uint8
{
	Waiting,
	RollingOff,
	Driving,
	Detonated
};

/**
 * @brief A radio-steered bomb on tracks. The Weevils tank releases it from its rack; it drives over the infantry
 * navmesh to its target or spot and blows up there. It has health: enemies can shoot it on the way.
 * @note Set in the Blueprint: health and RTS component, CrawlerMesh, BlastSettings (the mine's settings).
 */
UCLASS()
class RTS_SURVIVAL_API AWeevilCrawler : public AHPActorObjectsMaster
{
	GENERATED_BODY()

public:
	AWeevilCrawler(const FObjectInitializer& ObjectInitializer);

	/**
	 * @brief Starts the run. Call once, right after spawning at the rack bay.
	 * @param NewOwningPlayer Player the crawler belongs to.
	 * @param Target Vehicle or building to follow and hit; may be null.
	 * @param TargetLocation Spot to drive to without a target.
	 * @param RollOffLocation Ground spot behind the tank where it leaves the ramp.
	 */
	void Release(uint8 NewOwningPlayer, AActor* Target, const FVector& TargetLocation, const FVector& RollOffLocation);

	EWeevilCrawlerState GetCrawlerState() const { return M_State; }

protected:
	virtual void Tick(float DeltaSeconds) override;
	virtual void UnitDies(const ERTSDeathType DeathType) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Weevil")
	TObjectPtr<UStaticMeshComponent> CrawlerMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weevil")
	FWeevilCrawlerSettings CrawlerSettings;

	// Same meaning as on a mine. The trigger fields are not used.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weevil")
	FMineSettings BlastSettings;

private:
	EWeevilCrawlerState M_State = EWeevilCrawlerState::Waiting;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_Target;

	FVector M_TargetLocation = FVector::ZeroVector;
	FTransform M_RollOffStart;
	FVector M_RollOffLocation = FVector::ZeroVector;
	TArray<FVector> M_PathPoints;
	int32 M_NextPathPoint = 0;
	float M_StateSeconds = 0.f;
	float M_LifeSeconds = 0.f;
	float M_SecondsToRepath = 0.f;

	void TickRollOff();
	void TickDrive(float DeltaSeconds);
	void UpdatePath();
	void MoveTowards(const FVector& Point, float DeltaSeconds);
	bool GetIsFuseTouchingTarget() const;
	bool GetHasReachedSpot() const;
	FVector GetGoalLocation() const;

	/** @brief Puts the point on the landscape and returns the slope there. */
	bool ProjectToGround(FVector& InOutLocation, FVector& OutNormal) const;

	/**
	 * @brief The blast: a direct hit on the target when the fuse touched it, plus splash on everybody hostile.
	 * @param DirectTarget Actor the fuse touched; may be null.
	 * @param BlastScale Fraction of the damage dealt.
	 */
	void Detonate(AActor* DirectTarget, float BlastScale);
	void DealDirectDamage(AActor& Target, float BlastScale);
	void DealSplashDamage(AActor* DirectTarget, float BlastScale);
	AActor* GetDamageCauserController() const;
};
