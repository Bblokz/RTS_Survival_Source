// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Environment/EnvironmentActor/EnvironmentActor.h"
#include "RTS_Survival/Missions/Warsaw/State/WarsawStateful.h"

#include "WarsawPocketYard.generated.h"

class UMaterialInterface;
class UMeshComponent;
class UNiagaraSystem;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;

// The numbers are the states of the mission's table: do not reorder.
UENUM(BlueprintType)
enum class EWarsawPocketLook : uint8
{
	Hungry = 0,
	Joined = 1,
	Fallen = 2
};

// Played once per burst point when a pocket changes during play, never on an instant change.
USTRUCT(BlueprintType)
struct FWarsawPocketBurst
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Warsaw Pocket")
	TObjectPtr<UNiagaraSystem> Effect;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Warsaw Pocket", meta=(ClampMin="0.01"))
	float EffectScale = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Warsaw Pocket")
	TObjectPtr<USoundBase> Sound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Warsaw Pocket")
	TObjectPtr<USoundAttenuation> SoundAttenuation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Warsaw Pocket")
	TObjectPtr<USoundConcurrency> SoundConcurrency;
};

/**
 * @brief One of the three Polish pockets of Ger_Warschau. Everything that changes in the yard is a component of the
 * Blueprint; its component tags (Hungry, Joined, Fallen, Food1-Food4, Dig0-Dig3) say when it shows.
 * The houses round the yard are separate actors that carry PartsTag; they burn with the pocket, or follow its state
 * themselves when they are IWarsawStateful.
 */
UCLASS()
class RTS_SURVIVAL_API AWarsawPocketYard : public AEnvironmentActor, public IWarsawStateful
{
	GENERATED_BODY()

public:
	AWarsawPocketYard(const FObjectInitializer& ObjectInitializer);

	virtual void SetWarsawState_Implementation(int32 State, bool bInstant) override;
	virtual int32 GetWarsawState_Implementation() const override;

	// 0 = empty store, 4 = every bay full.
	UFUNCTION(BlueprintCallable, Category="Warsaw Pocket")
	void SetFoodStage(const int32 Stage);

	// Share of a full store, 0 to 1. Any food at all still shows one filled bay.
	UFUNCTION(BlueprintCallable, Category="Warsaw Pocket")
	void SetFoodShare(const float Share);

	UFUNCTION(BlueprintPure, Category="Warsaw Pocket")
	int32 GetFoodStage() const { return M_FoodStage; }

	/**
	 * @brief Lets the tunnel of the Old Town show how far the digging is. The other pockets ignore it.
	 * @param Stage 0 = nothing dug yet, 3 = through.
	 * @param bInstant True for the skip-forward: no dust, no sound.
	 */
	UFUNCTION(BlueprintCallable, Category="Warsaw Pocket")
	void SetDigStage(const int32 Stage, const bool bInstant);

	UFUNCTION(BlueprintPure, Category="Warsaw Pocket")
	int32 GetDigStage() const { return M_DigStage; }

	/**
	 * @brief The mission asks the yard for its spots, so a moved mesh never leaves a wrong number in a data asset.
	 * @param PointTag Delivery, GunMount, Defender or Dig.
	 * @return World transforms in the order of the component names; +X looks the way a unit there should face.
	 */
	UFUNCTION(BlueprintPure, Category="Warsaw Pocket")
	TArray<FTransform> GetPoints(const FName PointTag) const;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Warsaw Pocket")
	TObjectPtr<USceneComponent> YardRoot;

	// Looks at map start and in the editor. A call before BeginPlay wins over them.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Warsaw Pocket")
	EWarsawPocketLook StartLook = EWarsawPocketLook::Hungry;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Warsaw Pocket", meta=(ClampMin="0", ClampMax="4"))
	int32 StartFoodStage = 3;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Warsaw Pocket", meta=(ClampMin="0", ClampMax="3"))
	int32 StartDigStage = 0;

	// Actor tag of the houses and halls that burn with this pocket.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Warsaw Pocket")
	FName PartsTag;

	// Whole material -> burnt material, for roofs and copper. The brick itself darkens through custom primitive data.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Warsaw Pocket")
	TMap<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInterface>> BurntMaterials;

	// Tint (RGB) and soot amount (A) of a burnt wall, custom primitive data 0-3 of M_BerlinRuin.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Warsaw Pocket")
	FLinearColor BurntWallTintAndSoot = FLinearColor(0.34f, 0.31f, 0.30f, 2.2f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Warsaw Pocket")
	FWarsawPocketBurst JoinedBurst;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Warsaw Pocket")
	FWarsawPocketBurst FallenBurst;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Warsaw Pocket")
	FWarsawPocketBurst DigBurst;

private:
	void ApplyLook(const bool bInstant) const;
	void ApplyLookToComponent(USceneComponent* Component, const bool bShow, const bool bInstant) const;
	bool GetShouldShow(const USceneComponent& Component) const;

	TArray<AActor*> GetParts() const;
	// Parts that are IWarsawStateful themselves (bell, flywheel, washing lines) follow the yard.
	void PassStateToLivingParts(const bool bInstant) const;
	void ApplyBurntParts() const;
	void ApplyBurntMesh(UMeshComponent& Mesh, const bool bBurnt) const;

	void PlayBurst(const FWarsawPocketBurst& Burst, const FName PointTag) const;

	void TakeStartValues();

	EWarsawPocketLook M_Look = EWarsawPocketLook::Hungry;
	int32 M_FoodStage = 0;
	int32 M_DigStage = 0;

	// The mission may set a checkpoint before this actor begins play.
	bool bM_IsLookRequested = false;
	bool bM_IsFoodRequested = false;
	bool bM_IsDigRequested = false;
};
