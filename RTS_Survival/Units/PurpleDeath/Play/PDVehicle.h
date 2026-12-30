// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SkinnedMeshComponent.h"
#include "PDFootMarks.h"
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

/** How long a dead creature lies there, and how long it then sinks before it is gone. */
struct FPDCorpse
{
	float LieSeconds = 6.f;
	float SinkSeconds = 5.f;
	// Deep enough for the highest that walks.
	float SinkDepthCm = 350.f;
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

	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator,
	                         AActor* DamageCauser) override;

	/** No tracks, so no ruts in the ground. */
	virtual bool GetLeavesTrackRuts() const override { return false; }
	/** @return Width of the mark that each claw leaves where it lands; 0 for what leaves none. */
	virtual float GetFootMarkCm() const { return 0.f; }
	const FPDFootMarks& GetFootMarks() const { return M_FootMarks; }

	/** @return Whether it has died and lies there. */
	bool GetIsLyingDead() const { return bM_IsLyingDead; }

	/**
	 * @brief Host: takes the creature off its own drive and hangs it on a vehicle, so that it moves with it. Clients
	 * follow by the engine's attachment. Only the body that weapons hit keeps its collision.
	 * @param Vehicle What carries it from now on.
	 * @param Place Where its mesh belongs on that vehicle, in the world.
	 */
	void MountVehicle(AActor& Vehicle, const FTransform& Place);

	/**
	 * @brief Host: the end of MountVehicle; does nothing when it is not mounted.
	 * @param bDead True leaves it where it hangs, for the death that follows. False puts it on free ground beside the
	 * vehicle and gives it its drive back.
	 */
	void DismountVehicle(bool bDead);

	/** @return Whether it hangs on a vehicle. */
	bool GetIsMounted() const { return GetFooting() == EVehicleFooting::RidingOnVehicle; }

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

	/** @return The invisible copy of the chassis that weapons hit; null before the components are set up. */
	USkeletalMeshComponent* GetHitBody() const { return M_HitBody; }

	virtual FPDHull GetHull() const { return FPDHull(); }
	virtual FPDCorpse GetCorpse() const { return FPDCorpse(); }

	/**
	 * @return Whether the game waits for its pose at this moment, such as a leap that lands by its legs. While true the
	 * mesh is animated also where no camera looks, against URTSOptimizer; afterwards the optimizer decides again.
	 * Asked every frame, on every machine.
	 */
	virtual bool GetNeedsPoseNow() const { return false; }
	/** @brief How it falls, on every machine. @param Push Where the last hit pushed it; zero when nobody knows. */
	virtual void PlayDeathPose(const FVector& Push);
	/** @brief Other hulls, soldiers and walls no longer run into it; weapons still hit it and it can be selected. */
	void SwitchSolidPartsOff();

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

	/** A part of the hull that other hulls run into, and the collision it had before the creature was mounted. */
	struct FSolidPart
	{
		TWeakObjectPtr<UPrimitiveComponent> Part;
		ECollisionEnabled::Type Collision = ECollisionEnabled::NoCollision;
	};
	TArray<FSolidPart> M_SolidPartsOffWhileMounted;

	// Where the last hit pushed it, so that it falls that way when it dies of it.
	FVector M_PushOfLastHit = FVector::ZeroVector;
	FTimerHandle M_SinkTimer;
	FPDFootMarks M_FootMarks;
	float M_SecondsDead = 0.f;
	bool bM_IsLyingDead = false;

	// Set while the pose is kept going; then also what the mesh has when the optimizer leaves it alone.
	bool bM_KeepsPose = false;
	EVisibilityBasedAnimTickOption M_OwnTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;

	void UpdateKeepsPose();
	/** Gives the mesh back to the optimizer, at the level that fits the camera now. */
	void ReturnPoseToOptimizer();
	USkeletalMeshComponent* FindBody() const;
	bool GetIsValidHitBody() const;
	void PostInitializeComponents_CreateLoop();
	void PostInitializeComponents_CreateHitBody();
	void SetupHullOf(USkeletalMeshComponent& Body, const FTankData& Data);
	void SetupHitBody(const FPDHull& Hull, int32 OwningPlayer);
	void SwitchSolidPartsOn();
	/** @return Ground beside the vehicle that carries it, where no hull stands; its own place when there is none. */
	FTransform FindPlaceBesideVehicle(const AActor* Vehicle) const;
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
