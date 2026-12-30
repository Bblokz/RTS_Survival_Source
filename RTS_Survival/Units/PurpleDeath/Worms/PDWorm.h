// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDWormBiteComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDVehicle.h"
#include "PDWorm.generated.h"

class UPDWormAnimInstance;

/**
 * @brief What the four worms share: a mouth that has to touch, the procedural worm body, and a death that lets it fall
 * limp. Everything else of a vehicle comes from APDVehicle.
 * @note Setup in Blueprint: as APDVehicle, but the anim class of TrackMesh is one of the UPDWormAnimInstance classes.
 */
UCLASS(Abstract)
class RTS_SURVIVAL_API APDWorm : public APDVehicle
{
	GENERATED_BODY()

public:
	APDWorm(const FObjectInitializer& ObjectInitializer);

	/** @return The procedural body, null for a mesh with another anim class. */
	UPDWormAnimInstance* GetWormBody() const;
	UPDWormBiteComponent* GetBite() const { return Bite; }

	/** How far it looks for prey during an attack move; its mouth alone would only see what it touches. */
	virtual float GetVehicleHighestWeaponRange() const override { return GetHuntRange(); }
	/**
	 * @brief The size of its hull. The bounds of its mesh leave metres of room for the bending body, and path following
	 * takes a goal within its own size as reached.
	 */
	virtual void GetSimpleCollisionCylinder(float& CollisionRadius, float& CollisionHalfHeight) const override;

	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator,
		AActor* DamageCauser) override;

protected:
	virtual void SetupWeapons(int32 OwningPlayer) override;
	virtual bool GetNeedsPoseNow() const override;
	virtual void PlayDeathPose(const FVector& Push) override;

	virtual FPDWormBite GetBiteNumbers() const { return FPDWormBite(); }
	virtual float GetHuntRange() const { return 0.f; }
	/** Called on every machine when a strike starts. */
	virtual void OnBiteStrikes(const FVector& WorldTarget) {}
	/** Called once on every machine when it dies. */
	virtual void OnWormDied() {}

	/** @brief For the worms that fight from the ground: raises its head beside this one, or looks at it when it is up. */
	void RaiseBeside(const AActor& Target);
	/** @brief Plays a strike; a body that still crawls comes up instead, on a guest that hears of its first strike. */
	void PlayStrike(const FVector& WorldTarget, float Seconds);
	/** @return Whether its orders let it start a fight of its own. */
	bool GetMayStartFight();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Purple Death")
	TObjectPtr<UPDWormBiteComponent> Bite;

private:
	// Of the hull seen from above; 0 until the chassis has its collision.
	float M_HullRadius = 0.f;
};
