// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ShieldRailWorksComponent.generated.h"

class ABuildingExpansion;
class UAudioComponent;
class UNiagaraComponent;
class UPointLightComponent;
class UStaticMeshComponent;
struct FShieldRailWorksDesign;

namespace ShieldRailWorks
{
	// On a mesh that also has the tag VatLoop: it moves only while the building trains something.
	inline constexpr const TCHAR* WorkTag = TEXT("VatWork");
}

/**
 * @brief The machines of a Gun Works or a Guards House: they run while the building trains something and stop where they are when
 * it does not, with their sound, smoke and light. What it looks and sounds like is in UShieldRailWorksSettings.
 * It leaves the wreck when the building dies.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UShieldRailWorksComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UShieldRailWorksComponent();

	/** @return Whether the machines run. */
	bool GetIsWorking() const { return bM_IsWorking; }
	/** @return Where the machines are in their loop, 0 to 1. */
	float GetWorkPhase() const;
	/** For a building whose machines unload a supply train. */
	void SetIsUnloading(const bool bIsUnloading) { bM_IsUnloading = bIsUnloading; }
	/** @return Whether the sound of the machines plays. */
	bool GetIsHeard() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	FTimerHandle M_LookTimer;
	bool bM_IsMade = false;
	bool bM_IsStanding = false;
	bool bM_IsWorking = false;
	bool bM_IsUnloading = false;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> M_Machines;

	UPROPERTY()
	TObjectPtr<UAudioComponent> M_IdleSound;

	UPROPERTY()
	TObjectPtr<UAudioComponent> M_WorkSound;

	// In the order of the design.
	UPROPERTY()
	TArray<TObjectPtr<UNiagaraComponent>> M_Smokes;

	UPROPERTY()
	TArray<TObjectPtr<UPointLightComponent>> M_Lights;

	ABuildingExpansion* GetBuilding() const;
	const FShieldRailWorksDesign* GetDesign() const;
	bool GetHasWork() const;

	void Look();
	void Make(const FShieldRailWorksDesign& Design);
	UAudioComponent* MakeSound(USceneComponent& Holder, class USoundBase* Sound, const FVector& Place, float Volume) const;
	void MakeSmokes(USceneComponent& Holder, const FShieldRailWorksDesign& Design);
	void MakeLights(USceneComponent& Holder, const FShieldRailWorksDesign& Design);

	void ShowStanding(const FShieldRailWorksDesign& Design);
	void ShowWork(const FShieldRailWorksDesign& Design);
	void MoveMachines(const FShieldRailWorksDesign& Design) const;
	void ShowEffects(const FShieldRailWorksDesign& Design) const;
	void OnBuildingDies();
};
