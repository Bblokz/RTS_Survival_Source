// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "ShieldRailDropOffLayout.h"
#include "ShieldRailCraneYardComponent.generated.h"

class AShieldRailBase;
class AShieldRailCraneYardStation;
class UShieldRailStock;

/**
 * @brief Makes a building of a rail base a crane yard: a radixite drop-off for harvesters and for drop-off carts. The base adds
 * it when the building is placed; it starts to work when the building stands. While cut rails keep the yard from the HQ,
 * harvesters can still unload, but the player cannot spend what lies there.
 */
UCLASS()
class RTS_SURVIVAL_API UShieldRailCraneYardComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	static UShieldRailCraneYardComponent* FindOrAdd(AActor& Building, AShieldRailBase& Base);

	AShieldRailCraneYardStation* GetStation() const { return M_Station.Get(); }
	UShieldRailStock* GetStock() const { return M_Stock; }
	/** @return Where a cart stands to be emptied; unset while the yard does not work or no track is near enough. */
	const TOptional<FShieldRailCartStop>& GetCartStop() const { return M_Stop; }
	/** @return How much radixite still fits. */
	int32 GetRoom() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
	TWeakObjectPtr<AShieldRailBase> M_Base;
	TWeakObjectPtr<AShieldRailCraneYardStation> M_Station;
	TOptional<FShieldRailCartStop> M_Stop;
	FTimerHandle M_ThinkTimer;
	int32 M_StopRevision = INDEX_NONE;

	UPROPERTY(Transient)
	TObjectPtr<UShieldRailStock> M_Stock;

	void Think();
	bool GetIsStanding() const;
	void Open();
	void UpdateStop();
};
