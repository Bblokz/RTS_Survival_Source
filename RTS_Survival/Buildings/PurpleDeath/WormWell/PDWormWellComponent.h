// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Buildings/PurpleDeath/CloudChimney/PDChimneyMotion.h"
#include "PDWormWellComponent.generated.h"

class UPrimitiveComponent;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;

/** Slots of custom primitive data that well.hlsl reads. 0-19 belong to team colours, holes and masks. */
namespace PDWormWellPrimitiveData
{
	inline constexpr int32 Pose = 20;
	// The pose of the last frame, for the motion vectors.
	inline constexpr int32 LastPose = 24;
}

/** One neck that begins to swallow at a moment of the loop. Written by ue_well_bp.py. */
USTRUCT(BlueprintType)
struct FPDWormWellSwallow
{
	GENERATED_BODY()

	// Seconds into the loop.
	UPROPERTY(EditAnywhere, Category = "Swallow")
	float Seconds = 0.f;

	// Middle of the mouth in the space of the building.
	UPROPERTY(EditAnywhere, Category = "Swallow")
	FVector Mouth = FVector::ZeroVector;
};

/**
 * @brief Makes a building the Worm Well of the Purple Death (BP_PD_WormWell): its three necks swallow in turn, it sleeps, wakes
 * and dies. The building around it is a plain building expansion; its numbers come from PDBaseData.
 * Its clock is that of the Cloud Chimney, whose textures are laid out alike, without the release. Starving uses SetAsleep.
 * @note The mesh with the movement needs the tag PDWormWell; the ring of living ground has PDWither and only turns grey.
 */
UCLASS(ClassGroup = (PurpleDeath), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UPDWormWellComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	static const FName MoveTag;
	static const FName WitherTag;

	UPDWormWellComponent();

	/** @brief The necks run empty and shut their mouths, or fill again. For a building that has lost its ground or its nest. */
	UFUNCTION(BlueprintCallable, Category = "PurpleDeath|WormWell")
	void SetAsleep(bool bNewAsleep);

	/** @return Whether it lies still; falling asleep and waking do not count. */
	UFUNCTION(BlueprintPure, Category = "PurpleDeath|WormWell")
	bool GetIsAsleep() const { return M_Motion.GetState() == EPDChimneyState::Asleep; }

	const FPDChimneyMotion& GetMotion() const { return M_Motion; }
	const TArray<FPDWormWellSwallow>& GetSwallows() const { return Swallows; }
	bool GetHasHusk() const { return not HuskClass.IsNull(); }
	bool GetHasEverySound() const;

	/** @brief Finds the meshes of the owner; BeginPlay does it. @return How many of them move. */
	int32 FindMeshes();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WormWell")
	FPDChimneyMotionSettings Settings;

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditDefaultsOnly, Category = "WormWell")
	TArray<FPDWormWellSwallow> Swallows;

	// What stays behind; it has the shape in which it sleeps.
	UPROPERTY(EditDefaultsOnly, Category = "WormWell")
	TSoftClassPtr<AActor> HuskClass;

	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> SwallowSound;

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
	FPDChimneyMotion M_Motion;
	FVector4 M_LastPose = FVector4(ForceInitToZero);

	UPROPERTY()
	TArray<TWeakObjectPtr<UPrimitiveComponent>> M_Moving;

	UPROPERTY()
	TArray<TWeakObjectPtr<UPrimitiveComponent>> M_Withering;

	void StartDeathWithOwner();
	void ShowPose() const;
	void PlaySwallows() const;
	void PlayStateSound(EPDChimneyState OldState) const;
	void PlaySound(USoundBase* Sound, const FVector& LocalPlace) const;
	void LeaveHusk() const;
};
