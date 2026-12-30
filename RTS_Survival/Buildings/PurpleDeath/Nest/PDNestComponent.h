// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PDNestMotion.h"
#include "PDNestComponent.generated.h"

class UPrimitiveComponent;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;

/** Slots of custom primitive data that nest.hlsl reads. 0-19 are team colours and holes, 35 is the clock of BxpVatLoop. */
namespace PDNestPrimitiveData
{
	inline constexpr int32 Pose = 20;
	// Rows of both cups, then their lights.
	inline constexpr int32 Cups = 24;
	// Of the last frame, for the motion vectors: pose and the two rows.
	inline constexpr int32 LastPose = 28;
	inline constexpr int32 LastCups = 32;
}

/**
 * @brief Makes a building a Nest of the Purple Death (BP_PD_Nest): two cups that light up with their eggs. It grows the eggs
 * back by itself, goes dark when it is cut off from the living ground, and dies. The building around it is a plain
 * building expansion; its numbers come from PDBaseData.
 * What hatches and what it costs is not in it: that uses HatchEgg and OnOpened of the egg.
 * @note The mesh with the movement needs the tag PDNest; the ring of living ground has PDWither and only turns grey.
 */
UCLASS(ClassGroup = (PurpleDeath), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UPDNestComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	static constexpr int32 NumCups = 2;
	static const FName MoveTag;
	static const FName WitherTag;

	UPDNestComponent();

	/** @brief Whether living ground joins it to the heart. Cut off it goes dark and its eggs stop growing; ripe ones stay. */
	UFUNCTION(BlueprintCallable, Category = "PurpleDeath|Nest")
	void SetConnected(bool bNewConnected);

	UFUNCTION(BlueprintPure, Category = "PurpleDeath|Nest")
	bool GetIsConnected() const { return M_Motion.GetIsConnected(); }

	UFUNCTION(BlueprintPure, Category = "PurpleDeath|Nest")
	int32 GetNumRipeEggs() const;

	/** @brief Opens the first ripe egg. @return That egg, whose OnOpened tells when the creature comes out; none without one. */
	UFUNCTION(BlueprintCallable, Category = "PurpleDeath|Nest")
	UPDEggComponent* HatchEgg();

	const FPDNestMotion& GetMotion() const { return M_Motion; }
	const TArray<FPDNestEggSway>& GetEggSways() const { return EggSways; }
	bool GetHasHusk() const { return not HuskClass.IsNull(); }
	bool GetHasEverySound() const;

	/** @brief Finds the meshes and eggs of the owner; BeginPlay does it. @return How many meshes move. */
	int32 FindParts();
	int32 GetNumEggs() const { return M_Eggs.Num(); }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nest")
	FPDNestMotionSettings Settings;

	// How long one egg takes to come back.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nest", meta = (ClampMin = "1"))
	float RegrowSeconds = 45.f;

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// One for each egg, in order of their names.
	UPROPERTY(EditDefaultsOnly, Category = "Nest")
	TArray<FPDNestEggSway> EggSways;

	// What stays behind; it has the shape in which it dies.
	UPROPERTY(EditDefaultsOnly, Category = "Nest")
	TSoftClassPtr<AActor> HuskClass;

	// An egg tears open.
	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> HatchSound;

	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> RipeSound;

	// Cut off, or dying.
	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> CutSound;

	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> WakeSound;

	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundAttenuation> Attenuation;

	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundConcurrency> Concurrency;

	UPROPERTY(EditDefaultsOnly, Category = "Sound", meta = (ClampMin = "0", ClampMax = "4"))
	float Volume = 1.f;

private:
	FPDNestMotion M_Motion;
	FPDNestCup M_Cups[NumCups];
	FVector4 M_LastPose = FVector4(ForceInitToZero);
	FVector4 M_LastCups = FVector4(ForceInitToZero);

	UPROPERTY()
	TArray<TWeakObjectPtr<UPrimitiveComponent>> M_Moving;

	UPROPERTY()
	TArray<TWeakObjectPtr<UPrimitiveComponent>> M_Withering;

	UPROPERTY()
	TArray<TObjectPtr<UPDEggComponent>> M_Eggs;

	// Where they lie when nothing moves.
	TArray<FVector> M_EggPlaces;

	bool GetCanGrowEggs() const;
	void GrowEggs();
	void StartDeathWithOwner();
	void AdvanceCups(float Seconds);
	void MoveEggs() const;
	void ShowPose() const;
	FVector4 GetCupValues() const;
	void OnEggChanged(UPDEggComponent* Egg, EPDEggState NewState);
	void PlaySound(USoundBase* Sound, const FVector& LocalPlace) const;
};
