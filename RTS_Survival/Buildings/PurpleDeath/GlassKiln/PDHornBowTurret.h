// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDHornBowMotion.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "PDHornBowTurret.generated.h"

class UPDHornBowAnimInstance;
class USkeletalMeshComponent;
class UStaticMesh;

/** Slots of custom primitive data that kiln.hlsl reads, on the body and on the bow. 0-19 belong to team colours, holes and masks. */
namespace PDGlassKilnPrimitiveData
{
	// X = purple charge, Y = red light (bud of the bow, embers of the body), Z = withering, W = breath (-1 to 1).
	inline constexpr int32 State = 20;
}

/**
 * @brief The Horn bow on the back of the Glass Kiln: two horns with a cord that throw a spine of glass at armour. It sets itself up;
 * the numbers are in PDBaseData.h.
 * It only moves when AdvanceBow is called, so that the Kiln can still let it fall after its weapon was switched off.
 * @note Setup in Blueprint: mesh of BowMesh with the muzzle socket and UPDHornBowAnimInstance, FlyingSpine and the effects.
 */
UCLASS(Blueprintable)
class RTS_SURVIVAL_API APDHornBowTurret : public ACPPTurretsMaster
{
	GENERATED_BODY()

public:
	APDHornBowTurret();

	/** @brief Plays the bow for one frame and decides whether it may fire. Called by UPDGlassKilnComponent. */
	void AdvanceBow(float DeltaSeconds, float Wither);

	void SetAsleep(bool bAsleep) { M_Motion.SetAsleep(bAsleep); }
	void StartEmerging() { M_Motion.StartEmerging(); }
	/** @brief Lets go of the target and sinks down. */
	void StartFalling();

	const FPDHornBowMotion& GetMotion() const { return M_Motion; }
	USkeletalMeshComponent* GetBowMesh() const { return BowMesh; }
	UStaticMesh* GetFlyingSpine() const { return FlyingSpine; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Purple Death")
	FPDHornBowSettings Settings;

	/** Told at every shot, on clients too. */
	FSimpleDelegate OnShot;
	FSimpleDelegate OnStartsToDraw;

protected:
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;

	/** The bow stands high in the middle of a broad body: it cannot aim at what stands beside it. */
	virtual float GetMinimumTargetRange() const override;
	/** A spine has no charge that goes off at the end of its flight, so it is thrown at a point behind the target. */
	virtual FVector& GetTargetLocation(const int32 WeaponIndex) override;
	virtual void PlayWeaponAnimation(const int32 WeaponIndex, const EWeaponFireMode FireMode,
	                                 const int32 WeaponCalibre) override;
	virtual void UpdateTargetPitchCPP(float NewPitch) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Purple Death")
	TObjectPtr<USkeletalMeshComponent> BowMesh;

	// The spine that flies. Also drawn on the machine of a co-op guest.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<UStaticMesh> FlyingSpine;

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	FName MuzzleSocket = TEXT("Muzzle");

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	FWeaponVFX SpineVfx;

private:
	FPDHornBowMotion M_Motion;
	FVector M_PointBehindTarget = FVector::ZeroVector;
	bool bM_WasDrawing = false;

	void BeginPlay_SetupSpine();
	bool GetIsValidBowMesh() const;
	float GetRegrowSeconds();
	void KeepReloading();
	void ShowBow(float Wither) const;
};
