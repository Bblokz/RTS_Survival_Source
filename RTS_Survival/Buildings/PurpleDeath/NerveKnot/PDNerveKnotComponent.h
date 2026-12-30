// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PDKnotMotion.h"
#include "PDNerveKnotComponent.generated.h"

class UPrimitiveComponent;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;

/** The knot starts to point at an enemy. Not told again while it goes on pointing. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPDKnotAlarm, FVector, EnemyLocation);

/** Slots of custom primitive data that knot.hlsl reads. 0-19 belong to team colours, holes and masks; there are 36. */
namespace PDKnotPrimitiveData
{
	inline constexpr int32 Pose = 20;
	// Those of the last frame, for the motion vectors.
	inline constexpr int32 LastPose = 24;
	inline constexpr int32 Alarm = 28;
	inline constexpr int32 LastAlarm = 32;
}

/**
 * @brief Makes a building the Nerve Knot of the Purple Death (BP_PD_NerveKnot): its feelers listen to one side after the other,
 * it researches, points at enemies, sleeps, wakes and dies. The building around it is a plain building expansion; its numbers come
 * from PDBaseData. It does not look for enemies and knows no strains: whatever does so calls FeelEnemy and SetResearching.
 * @note The mesh with the movement needs the tag PDKnot; the ring of living ground has PDWither and only turns grey.
 */
UCLASS(ClassGroup = (PurpleDeath), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UPDNerveKnotComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	static const FName MoveTag;
	static const FName WitherTag;

	UPDNerveKnotComponent();

	/** @brief The cords on that side flash red and the feelers swing there. Call it again while the enemy is felt; it follows them. */
	UFUNCTION(BlueprintCallable, Category = "PurpleDeath|NerveKnot")
	void FeelEnemy(FVector EnemyLocation);

	/** @brief The busy loop: the crown sweeps round and the light runs faster. */
	UFUNCTION(BlueprintCallable, Category = "PurpleDeath|NerveKnot")
	void SetResearching(bool bNewResearching);

	/** @brief Falls limp and goes dark, or gets up again. For a building that has lost its ground. Asleep it feels nothing. */
	UFUNCTION(BlueprintCallable, Category = "PurpleDeath|NerveKnot")
	void SetAsleep(bool bNewAsleep);

	/** @return Whether it lies still; falling and waking do not count. */
	UFUNCTION(BlueprintPure, Category = "PurpleDeath|NerveKnot")
	bool GetIsAsleep() const { return M_Motion.GetState() == EPDKnotState::Asleep; }

	const FPDKnotMotion& GetMotion() const { return M_Motion; }
	bool GetHasHusk() const { return not HuskClass.IsNull(); }
	bool GetHasEverySound() const;
	int32 GetNumTurns() const { return TurnSeconds.Num(); }

	/** @brief Finds the meshes of the owner; BeginPlay does it. @return How many of them move. */
	int32 FindMeshes();

	UPROPERTY(BlueprintAssignable, Category = "PurpleDeath|NerveKnot")
	FOnPDKnotAlarm OnAlarm;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knot")
	FPDKnotMotionSettings Settings;

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// When it leans over to another side while it listens, seconds into the loop. Written by ue_knot_bp.py.
	UPROPERTY(EditDefaultsOnly, Category = "Knot")
	TArray<float> TurnSeconds;

	// What stays behind; it has the shape in which it lies asleep.
	UPROPERTY(EditDefaultsOnly, Category = "Knot")
	TSoftClassPtr<AActor> HuskClass;

	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> TurnSound;

	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> AlarmSound;

	// Once for every round of the crown.
	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> ResearchSound;

	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> FallSound;

	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> WakeSound;

	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundAttenuation> Attenuation;

	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundConcurrency> Concurrency;

	UPROPERTY(EditDefaultsOnly, Category = "Sound", meta = (ClampMin = "0", ClampMax = "4"))
	float Volume = 1.f;

private:
	FPDKnotMotion M_Motion;
	FVector4 M_LastPose = FVector4(ForceInitToZero);
	FVector4 M_LastAlarm = FVector4(ForceInitToZero);

	UPROPERTY()
	TArray<TWeakObjectPtr<UPrimitiveComponent>> M_Moving;

	UPROPERTY()
	TArray<TWeakObjectPtr<UPrimitiveComponent>> M_Withering;

	void ShowPose();
	void PlayStateSound(EPDKnotState OldState) const;
	void PlayLoopSounds(EPDKnotState OldState, double OldRow) const;
	void PlaySound(USoundBase* Sound) const;
};
