// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PDGlassKilnComponent.generated.h"

class APDHornBowTurret;
class UChildActorComponent;
class UPrimitiveComponent;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;

/**
 * @brief Makes a building the Glass Kiln of the Purple Death (BP_PD_GlassKiln): it breathes, its sockets glow and it carries the Horn
 * bow, which defends it. It sleeps, wakes, dies and leaves a husk. The building around it is a plain building expansion; its numbers
 * come from PDBaseData. Starving uses SetAsleep.
 * @note A UPitAdditionalTurretComponent with the same BowComponentName makes the bow a weapon of the building.
 * The body needs the tag PDGlassKiln, the ring of living ground PDWither, and the child actor with the bow the name BowComponentName.
 */
UCLASS(ClassGroup = (PurpleDeath), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UPDGlassKilnComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	static const FName BodyTag;
	static const FName WitherTag;

	UPDGlassKilnComponent();

	/** @brief The lights go out and the bow hangs down and does not shoot, or it wakes. For a building without ground or nest. */
	UFUNCTION(BlueprintCallable, Category = "PurpleDeath|GlassKiln")
	void SetAsleep(bool bNewAsleep);

	UFUNCTION(BlueprintPure, Category = "PurpleDeath|GlassKiln")
	bool GetIsAsleep() const { return bM_IsAsleep; }

	/** @return The slot of the bow; also right in a building that has not begun play. */
	UChildActorComponent* FindBowComponent() const;
	APDHornBowTurret* GetBow() const;
	bool GetHasHusk() const { return not HuskClass.IsNull(); }
	bool GetHasEverySound() const;
	/** @brief Finds the meshes of the owner; BeginPlay does it. @return How many bodies it has. */
	int32 FindMeshes();

	/** @brief Turns and withers the bow of a husk so that it lies where it fell. */
	static void LayDownBow(const AActor& Husk, const FRotator& BowRotation);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditDefaultsOnly, Category = "GlassKiln")
	FName BowComponentName = TEXT("HornBow");

	// What stays behind: the grey body with its fallen bow.
	UPROPERTY(EditDefaultsOnly, Category = "GlassKiln")
	TSoftClassPtr<AActor> HuskClass;

	// From the moment it has no health until the husk takes its place.
	UPROPERTY(EditDefaultsOnly, Category = "GlassKiln", meta = (ClampMin = "0.5", Units = "s"))
	float DeathSeconds = 4.f;

	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> DrawSound;

	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> SleepSound;

	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> DeathSound;

	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundAttenuation> Attenuation;

	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundConcurrency> Concurrency;

	UPROPERTY(EditDefaultsOnly, Category = "Sound", meta = (ClampMin = "0", ClampMax = "4"))
	float Volume = 1.f;

private:
	UPROPERTY()
	TArray<TWeakObjectPtr<UPrimitiveComponent>> M_Bodies;

	UPROPERTY()
	TArray<TWeakObjectPtr<UPrimitiveComponent>> M_Withering;

	double M_BreathShare = 0.0;
	float M_Embers = 1.f;
	float M_SecondsDead = 0.f;
	bool bM_IsAsleep = false;
	bool bM_IsDead = false;

	void BeginPlay_SetupBow();
	void ShowBow(bool bVisible) const;
	void OnBuilt();
	void OnPackingUp();
	void OnPackingCancelled();
	void OnBowStartsToDraw();
	void StartDeath();
	float GetWither() const;
	void ShowBody(float DeltaTime);
	void PlaySound(USoundBase* Sound) const;
	void LeaveHusk() const;
};
