// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Missions/Velbert/State/VelbertStateful.h"
#include "VelbertStandIn.generated.h"

class UStaticMeshComponent;

/**
 * @brief Stands on the flat test map in the place of a mill, dummy or bunker whose real Blueprint does not exist yet, and
 * remembers the state the mission gives it. Its tag says which actor it plays.
 */
UCLASS()
class AVelbertStandIn : public AActor, public IVelbertStateful
{
	GENERATED_BODY()

public:
	AVelbertStandIn();

	virtual void SetVelbertState_Implementation(int32 State, bool bInstant) override;
	virtual int32 GetVelbertState_Implementation() const override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

private:
	// Something to look at, and what area damage finds; it never blocks a unit or a shell.
	UPROPERTY(VisibleAnywhere, Category = "Velbert")
	TObjectPtr<UStaticMeshComponent> M_Block;

	UPROPERTY(VisibleInstanceOnly, Category = "Velbert")
	int32 M_State = 0;

	// Only a mill or a hall can be shot; everything else never loses health.
	float M_LostHealth = 0.f;
};
