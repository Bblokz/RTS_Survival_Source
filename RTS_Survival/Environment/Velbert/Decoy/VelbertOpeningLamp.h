// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Environment/EnvironmentActor/EnvironmentActor.h"
#include "RTS_Survival/Environment/Velbert/Decoy/VelbertDecoyTypes.h"
#include "RTS_Survival/Missions/Velbert/State/VelbertStateful.h"
#include "VelbertOpeningLamp.generated.h"

// The numbers are the states of VEL_OpeningLamp in the build contract: do not reorder.
UENUM(BlueprintType)
enum class EVelbertLampState : uint8
{
	Dark = 0,
	Lit = 1,
	Gone = 2
};

/** @brief The one lamp on a pole with which the opening film of Ger_Velbert begins. It swings in the wind, also when it is dark. */
UCLASS()
class RTS_SURVIVAL_API AVelbertOpeningLamp : public AEnvironmentActor, public IVelbertStateful
{
	GENERATED_BODY()

public:
	AVelbertOpeningLamp(const FObjectInitializer& ObjectInitializer);

	virtual void Tick(float DeltaTime) override;
	virtual void SetVelbertState_Implementation(int32 State, bool bInstant) override;
	virtual int32 GetVelbertState_Implementation() const override { return static_cast<int32>(M_State); }

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Lamp")
	TObjectPtr<USceneComponent> LampRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Lamp")
	TObjectPtr<UStaticMeshComponent> PoleMesh;

	// Hangs from its own origin, the hook.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Lamp")
	TObjectPtr<UStaticMeshComponent> SwingMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Lamp")
	TObjectPtr<UPointLightComponent> Light;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lamp")
	TObjectPtr<UStaticMesh> PoleAsset;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lamp")
	TObjectPtr<UStaticMesh> SwingAsset;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lamp")
	FVector Hook = FVector::ZeroVector;

	// Its place is measured from the hook.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lamp")
	FVelbertDecoyLamp Lamp;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lamp", meta = (ClampMin = "0", ClampMax = "40", Units = "Degrees"))
	float SwingDegrees = 9.f;

private:
	void WriteFixedLook();
	void ShowGlow(float Glow);
	void ShowRest();

	EVelbertLampState M_State = EVelbertLampState::Dark;
	float M_SwingTime = 0.f;
	// Seconds since the switch; the flicker ends after SwitchSeconds.
	float M_SwitchTime = 0.f;
	float M_Glow = 0.f;
};
