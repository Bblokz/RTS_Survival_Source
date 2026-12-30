// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/MasterObjects/HealthBase/HPActorObjectsMaster.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Weapons/AimOffsetProvider/AimOffsetProvider.h"
#include "PDAbility_PlantSpine_Actor.generated.h"

class UBoxComponent;
class UInstancedStaticMeshComponent;
class USoundAttenuation;
class USoundBase;
class UStaticMesh;

/** @brief RTS component of a planted spine: a building in the unit lists, so hostile units find and attack it. */
UCLASS()
class UPDPlantedSpineRTSComponent : public URTSComponent
{
	GENERATED_BODY()

public:
	UPDPlantedSpineRTSComponent();
};

/** @brief Health component of a planted spine: picks the health bar widget, which a Blueprint normally sets. */
UCLASS()
class UPDPlantedSpineHealthComponent : public UHealthComponent
{
	GENERATED_BODY()

public:
	UPDPlantedSpineHealthComponent();

	/** Height of the bar above the actor's origin; call before BeginPlay creates the bar. */
	void SetHealthBarHeight(float HeightAboveOrigin);
};

/** One unit the spine could throw at. */
struct FPDPlantedSpineCandidate
{
	float DistanceCm = 0.f;
	bool bIsVehicle = false;
};

/**
 * @brief The temporary spine turret of the Quill Walker: stands where its quill landed, throws needles at hostile
 * soldiers and vehicles near it, can be shot down and withers after a while. It wears the quill spine of the growth, but
 * it belongs to a player and has nothing to do with nests.
 * @note Works without any Blueprint. Setup in an optional child Blueprint "BP_PD_PlantedSpine": the sounds.
 * @note Host and single player only.
 */
UCLASS(Blueprintable, NotPlaceable)
class RTS_SURVIVAL_API APDPlantedSpine : public AHPActorObjectsMaster, public IAimOffsetProvider
{
	GENERATED_BODY()

public:
	APDPlantedSpine(const FObjectInitializer& ObjectInitializer);

	/** @brief Ends it: it can no longer be targeted, sinks and is removed. Safe to call twice. */
	void Wither();

	virtual void Tick(float DeltaTime) override;
	virtual void GetAimOffsetPoints(TArray<FVector>& OutLocalOffsets) const override;

	/**
	 * @brief Soldiers first, then vehicles, the nearest of each first.
	 * @return Indices into Candidates of those it throws at.
	 */
	static TArray<int32> ChooseTargets(TConstArrayView<FPDPlantedSpineCandidate> Candidates);

	/**
	 * @param Age Seconds since it broke out of the ground.
	 * @param SinceAttack Seconds since the running volley began, below 0 when there is none.
	 * @return Frame of the clip of the quill spine to show.
	 */
	static float GetPoseFrame(float Age, float SinceAttack);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void UnitDies(const ERTSDeathType DeathType) override;

	// The quill spine of the growth; a cone stands in when it is not there.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TSoftObjectPtr<UStaticMesh> SpineMeshAsset;

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TSoftObjectPtr<UStaticMesh> NeedleMeshAsset;

	// All sounds are optional.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death|Audio")
	TObjectPtr<USoundBase> BreakOutSound;

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death|Audio")
	TObjectPtr<USoundBase> ThrowSound;

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death|Audio")
	TObjectPtr<USoundBase> DeathSound;

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death|Audio")
	TObjectPtr<USoundAttenuation> SoundAttenuationSettings;

private:
	struct FNeedle
	{
		TWeakObjectPtr<AActor> Target;
		FVector Start = FVector::ZeroVector;
		FVector End = FVector::ZeroVector;
		float Age = 0.f;
		float FlightSeconds = 0.f;
		float Damage = 0.f;
	};

	UPROPERTY(VisibleAnywhere, Category = "Purple Death")
	TObjectPtr<UBoxComponent> M_HitBox;

	// One instance: the clips of the spine are driven through per instance data, as the growth does.
	UPROPERTY(VisibleAnywhere, Category = "Purple Death")
	TObjectPtr<UInstancedStaticMeshComponent> M_SpineMesh;

	UPROPERTY(VisibleAnywhere, Category = "Purple Death")
	TObjectPtr<UInstancedStaticMeshComponent> M_NeedleMesh;

	UPROPERTY()
	TObjectPtr<UPDPlantedSpineRTSComponent> M_SpineRTSComponent;

	UPROPERTY()
	TObjectPtr<UPDPlantedSpineHealthComponent> M_SpineHealthComponent;

	TArray<TWeakObjectPtr<AActor>> M_Targets;
	TArray<FNeedle> M_Needles;

	float M_Age = 0.f;
	// Below 0 while it lives.
	float M_WitherAge = -1.f;
	float M_SinceAttack = -1.f;
	float M_SecondsToVolley = 0.f;
	float M_YawFrom = 0.f;
	float M_YawTo = 0.f;
	bool bM_HasThrown = false;

	void BeginPlay_SetupHitBox();
	void BeginPlay_SetupMeshes();
	bool GetIsValidSpineMesh() const;
	bool GetIsValidNeedleMesh() const;

	void UpdateVolley(float DeltaTime);
	void StartVolley();
	/** @return Hostile units in range that no wall hides. */
	TArray<TWeakObjectPtr<AActor>> FindTargets() const;
	bool GetIsOpenShot(const AActor& Target) const;
	void ThrowNeedles();
	void UpdateNeedles(float DeltaTime);
	void HitWithNeedle(const FNeedle& Needle);
	void ShowNeedles();
	void ShowPose();
	FVector GetNeedleStart() const;
	static FVector GetAimPointOn(const AActor& Target);
	void PlaySpineSound(USoundBase* Sound) const;
};
