// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Environment/EnvironmentActor/EnvironmentActor.h"
#include "RTS_Survival/Environment/Warsaw/Vault/WarsawVaultTypes.h"
#include "RTS_Survival/Missions/Velbert/State/VelbertStateful.h"
#include "VelbertBrokenBridge.generated.h"

class UNavArea;

/** @brief The states of VEL_BrokenBridge in the build contract. */
UENUM(BlueprintType)
enum class EVelbertBridgeState : uint8
{
	// Seven metres of road are left: infantry and small vehicles.
	Broken = 0,
	// Twelve metres, open for every tank.
	Mended = 1
};

/** @brief A box that gives the baked navigation of the deck another area while its state is on. */
USTRUCT(BlueprintType)
struct FVelbertBridgeNavBox
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Navigation")
	FVector Center = FVector::ZeroVector;

	// Half sizes; a box without size is not used.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Navigation")
	FVector HalfSize = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Navigation")
	float Yaw = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Navigation")
	TSubclassOf<UNavArea> AreaClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Navigation")
	bool bIsUsedWhenBroken = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Navigation")
	bool bIsUsedWhenMended = true;
};

/**
 * @brief The torn high bridge over the second ravine; the mission mends it with SetVelbertState.
 * Build the navigation of the map with this actor in it: the full deck is always baked open, the states only switch areas on it in play.
 */
UCLASS()
class RTS_SURVIVAL_API AVelbertBrokenBridge : public AEnvironmentActor, public IVelbertStateful
{
	GENERATED_BODY()

public:
	AVelbertBrokenBridge(const FObjectInitializer& ObjectInitializer);

	virtual void SetVelbertState_Implementation(int32 State, bool bInstant) override;
	virtual int32 GetVelbertState_Implementation() const override { return static_cast<int32>(M_State); }

	// The look and the navigation belong to the state; false while the repair is being built. Tests read it.
	UFUNCTION(BlueprintPure, Category = "Velbert|Broken Bridge")
	bool GetIsAtRest() const { return bM_IsAtRest; }

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Broken Bridge")
	TObjectPtr<USceneComponent> BridgeRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Broken Bridge")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	// Carries the collision of the part that still stands.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Broken Bridge")
	TObjectPtr<UStaticMeshComponent> DeckMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Broken Bridge")
	TObjectPtr<UStaticMeshComponent> BanksMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Broken Bridge")
	TObjectPtr<UStaticMeshComponent> RubbleMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Broken Bridge")
	TObjectPtr<UStaticMeshComponent> BarrierMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Broken Bridge")
	TObjectPtr<UStaticMeshComponent> TrestlesMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Broken Bridge")
	TObjectPtr<UStaticMeshComponent> BeamsMesh;

	// Collides in both states, also while hidden: the baked navigation needs its sheet.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Broken Bridge")
	TObjectPtr<UStaticMeshComponent> PlanksMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Broken Bridge")
	TArray<TObjectPtr<UBoxComponent>> NavBoxComponents;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Broken Bridge|Navigation")
	TArray<FVelbertBridgeNavBox> NavBoxes;

	// Plays at each of the three stages of the repair, in this order: trestles, beams, planks.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Broken Bridge|Effects")
	TArray<FWarsawPropEffect> StageEffects;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Broken Bridge|Effects")
	TObjectPtr<USoundAttenuation> StageAttenuation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Broken Bridge|Effects")
	TObjectPtr<USoundConcurrency> StageConcurrency;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Broken Bridge|Effects", meta = (ClampMin = "0.1", Units = "Seconds"))
	float SecondsPerStage = 1.6f;

private:
	void CreateNavBoxComponents();
	void SetupCollision();
	void SnapToState();

	/** @param VisibleStages How many stages of the repair stand: 0 none, 3 all. */
	void ShowStages(int32 VisibleStages);
	// Construction only: the boxes do not move afterwards.
	void PlaceNavBoxes();
	/**
	 * @brief Before play the boxes of the mended bridge are used, whatever the state: a navigation tile that is closed for a class
	 * when the map is built is not saved, and no change of area could open it again.
	 */
	void SwitchNavBoxes();
	bool GetHasNavBoxSetup(int32 Index) const;
	void BuildNextStage();
	void PlayStageEffect(int32 StageIndex) const;

	EVelbertBridgeState M_State = EVelbertBridgeState::Broken;
	int32 M_BuiltStages = 0;
	bool bM_IsAtRest = true;
	FTimerHandle M_StageTimer;
};
