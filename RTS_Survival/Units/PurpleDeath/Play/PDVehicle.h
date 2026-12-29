// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "PDVehicle.generated.h"

class UArmorCalculation;
class UPDVehicleLegsAnimInstance;
class UPhysicalMaterial;
class USkeletalMeshComponent;
class USoundAttenuation;
class USoundBase;
struct FArmorSettings;

/** What differs between the creatures that drive like a tracked vehicle; the balance is in PDUnitNumbers.h. */
struct FPDHull
{
	ETankSubtype Subtype = ETankSubtype::Tank_None;
	float ArmorFront = 0.f;
	float ArmorSide = 0.f;
	float ArmorRear = 0.f;
};

/**
 * @brief A large creature of the Purple Death that drives, fights and is hit like a tracked vehicle, but has no crew and
 * no wreck: it folds up, lies there and sinks into the ground. It sets itself up, so the Blueprint has no graph.
 * @note Setup in Blueprint: a copy of RTS_BP_TrackedTankMaster with this class as parent. Mesh of TrackMesh with a
 * physics asset of one body, anim class UPDVehicleLegsAnimInstance.
 */
UCLASS(Abstract)
class RTS_SURVIVAL_API APDVehicle : public ATrackedTankMaster
{
	GENERATED_BODY()

public:
	APDVehicle(const FObjectInitializer& ObjectInitializer);

	/** @return The procedural legs, null for a mesh with another anim class. */
	UPDVehicleLegsAnimInstance* GetLegs() const;

	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator,
	                         AActor* DamageCauser) override;

	/** @return Whether it has died and lies there. */
	bool GetIsLyingDead() const { return bM_IsLyingDead; }

protected:
	/**
	 * @brief A creature has no engine, tracks or ammunition that could be hit, so it installs no vehicle modules.
	 * @note SetupModules: the BeginPlay graph copied from RTS_BP_TrackedTankMaster calls this by name.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Purple Death")
	void SetupModules() {}

	virtual void PostInitializeComponents() override;
	virtual void BeginPlay_SetupNativeVehicle() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void UnitDies(const ERTSDeathType DeathType) override;
	virtual void NetCopy_PlayDeath(const FRTSNetDeathLook& Look, float LateSeconds) override;

	/** Nobody sits in it, and nobody reports its loss on the radio. */
	virtual bool GetCanThrowCrewOnDeath() const override { return false; }
	virtual EAnnouncerVoiceLineType OverrideAnnouncerDeathVoiceLine(
		const EAnnouncerVoiceLineType OriginalLine) const override;

	virtual FPDHull GetHull() const { return FPDHull(); }
	/** Called when the hull has its collision and its owner. */
	virtual void SetupWeapons(int32 OwningPlayer) {}

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Purple Death")
	TObjectPtr<UArmorCalculation> ArmorCalculation;

	// Looping sound of the creature; it gets the speed as the parameter "Speed", like an engine.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<USoundBase> CreatureLoop;

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<USoundBase> DeathSound;

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<USoundAttenuation> CreatureAttenuation;

	// What hits on it look and sound like; without one they are hits on earth.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<UPhysicalMaterial> HitSurface;

	// Strength of the drive; as for tanks it decides how quickly it is up to speed.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	float TrackForceMultiplier = 3200.f;

private:
	// Weapons pass through the chassis of every vehicle. This invisible copy of it is what they hit.
	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> M_HitBody;

	// Where the last hit pushed it, so that it falls that way when it dies of it.
	FVector M_PushOfLastHit = FVector::ZeroVector;
	FTimerHandle M_SinkTimer;
	float M_SecondsDead = 0.f;
	bool bM_IsLyingDead = false;

	USkeletalMeshComponent* FindBody() const;
	bool GetIsValidHitBody() const;
	void PostInitializeComponents_CreateLoop();
	void PostInitializeComponents_CreateHitBody();
	void SetupHullOf(USkeletalMeshComponent& Body, const FTankData& Data);
	void SetupHitBody(const FPDHull& Hull, int32 OwningPlayer);
	void LieDown();
	void UpdateSinking();
};

/** The plates round a hull, apart from the class so a test can look at them. */
namespace PDVehicleArmor
{
	/**
	 * @brief Splits a box in a front, two sides and a rear plate, so every hit on the body finds one.
	 * @param Box Collision of the hull in the space of its mesh, +X is the front.
	 * @param Hull Thickness of each side.
	 */
	TArray<FArmorSettings> MakePlates(const FBox& Box, const FPDHull& Hull);
}
