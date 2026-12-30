// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PDChimneyMotion.h"
#include "PDCloudChimneyComponent.generated.h"

class UNiagaraSystem;
class UPrimitiveComponent;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;

/** The first big cloud of a release leaves the crowns: the moment for whatever was asked for. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnPDChimneyRelease);

/** Slots of custom primitive data that chimney.hlsl reads. 0-19 belong to team colours, holes and masks. */
namespace PDChimneyPrimitiveData
{
	inline constexpr int32 Pose = 20;
	// The pose of the last frame, for the motion vectors.
	inline constexpr int32 LastPose = 24;
}

/**
 * @brief Makes a building the Cloud Chimney of the Purple Death (BP_PD_CloudChimney): it sways, breathes haze, releases, sleeps,
 * wakes and dies. The building around it is a plain building expansion; its numbers come from PDBaseData.
 * Starving, spores and swarms are not in it: they use SetAsleep, Release and OnRelease.
 * @note The mesh with the movement needs the tag PDChimney; the ring of living ground has PDWither and only turns grey.
 */
UCLASS(ClassGroup = (PurpleDeath), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UPDCloudChimneyComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	static const FName MoveTag;
	static const FName WitherTag;

	UPDCloudChimneyComponent();

	/** @brief The seven columns wring themselves and blow one large cloud each. Asleep, it wakes when it is allowed to and then does it. */
	UFUNCTION(BlueprintCallable, Category = "PurpleDeath|CloudChimney")
	void Release();

	/** @brief Falls limp and goes dark, or gets up again. For a building that has lost its ground or its nest. */
	UFUNCTION(BlueprintCallable, Category = "PurpleDeath|CloudChimney")
	void SetAsleep(bool bNewAsleep);

	/** @return Whether it lies still; falling and waking do not count. */
	UFUNCTION(BlueprintPure, Category = "PurpleDeath|CloudChimney")
	bool GetIsAsleep() const { return M_Motion.GetState() == EPDChimneyState::Asleep; }

	const FPDChimneyMotion& GetMotion() const { return M_Motion; }
	const TArray<FPDChimneyPuff>& GetPuffs() const { return Puffs; }
	bool GetHasHusk() const { return not HuskClass.IsNull(); }
	bool GetHasEverySoundAndEffect() const;

	/** @brief Finds the meshes of the owner; BeginPlay does it. @return How many of them move. */
	int32 FindMeshes();

	UPROPERTY(BlueprintAssignable, Category = "PurpleDeath|CloudChimney")
	FOnPDChimneyRelease OnRelease;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chimney")
	FPDChimneyMotionSettings Settings;

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditDefaultsOnly, Category = "Chimney")
	TArray<FPDChimneyPuff> Puffs;

	// What stays behind; it has the shape in which it lies asleep.
	UPROPERTY(EditDefaultsOnly, Category = "Chimney")
	TSoftClassPtr<AActor> HuskClass;

	// The small cloud of one crown while it sways.
	UPROPERTY(EditDefaultsOnly, Category = "Effect")
	TObjectPtr<UNiagaraSystem> BreathEffect;

	// The large cloud of one crown at a release.
	UPROPERTY(EditDefaultsOnly, Category = "Effect")
	TObjectPtr<UNiagaraSystem> BurstEffect;

	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> BreathSound;

	// Starts with the release: it wrings itself, then blows.
	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> ReleaseSound;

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
	bool bM_HasToldRelease = false;

	UPROPERTY()
	TArray<TWeakObjectPtr<UPrimitiveComponent>> M_Moving;

	UPROPERTY()
	TArray<TWeakObjectPtr<UPrimitiveComponent>> M_Withering;

	void StartDeathWithOwner();
	void ShowPose();
	void PlayPuffs();
	void PlayStateSound(EPDChimneyState OldState) const;
	void PlaySound(USoundBase* Sound, const FVector& Place) const;
	void LeaveHusk() const;
};
