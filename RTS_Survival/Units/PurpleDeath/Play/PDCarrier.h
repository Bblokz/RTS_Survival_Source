// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDFloater.h"
#include "PDCarrier.generated.h"

class ASquadController;
class UCargo;

/**
 * @brief The Carrier: floats over walls and soldiers with a pack of Crawlers under it. Standing still it comes down, so
 * that the pack can climb on and drop off; both are the orders of a half-track and its squad. It has no weapon. Shot
 * down it drops the pack alive but hurt.
 * @note Setup in Blueprint: as APDVehicle, with the anim class UPDCarrierAnimInstance and the health bar of a garrison.
 */
UCLASS()
class RTS_SURVIVAL_API APDCarrier : public APDFloater
{
	GENERATED_BODY()

public:
	APDCarrier(const FObjectInitializer& ObjectInitializer);

	virtual void Tick(float DeltaSeconds) override;

	UCargo* GetCargo() const { return Cargo; }

	/** @return How many Crawlers hang under it, on guests too. */
	int32 GetNumCarried() const;

protected:
	virtual void BeginPlay_SetupNativeVehicle() override;
	virtual FPDHull GetHull() const override;
	virtual FPDCorpse GetCorpse() const override;
	virtual void PlayDeathPose(const FVector& Push) override;
	virtual float GetClearanceCm() const override;
	virtual float GetHoverCm() const override;
	virtual float GetAccelerationCms() const override;
	virtual float GetRiseCms() const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Purple Death")
	TObjectPtr<UCargo> Cargo;

private:
	int32 M_NumCarriedShown = 0;

	void OnSquadEntered(UCargo* EnteredCargo, ASquadController* Squad);
	/** Soldiers of an ally have nothing to hold on to here. */
	static void ThrowOutStrangers(ASquadController& Squad);
};
