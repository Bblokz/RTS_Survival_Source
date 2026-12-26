// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Resources/UnloadStation/ResourceUnloadStation.h"
#include "ShieldRailDropOffLayout.h"
#include "ShieldRailGrab.h"
#include "ShieldRailGrabRig.h"
#include "ShieldRailCraneYardStation.generated.h"

class AShieldRailCartStation;
class UInstancedStaticMeshComponent;

/**
 * @brief The crane of a crane yard: one portal with a small grab for harvesters and a big one for drop-off carts, four bays that
 * fill one after the other, and their lamps. The two grabs hang on the same portal, so they work in turn.
 */
UCLASS()
class AShieldRailCraneYardStation : public AResourceUnloadStation
{
	GENERATED_BODY()

public:
	AShieldRailCraneYardStation();
	static AShieldRailCraneYardStation* SpawnStation(
		AActor& Building, UStaticMeshComponent& BuildingMesh, UResourceDropOff& DropOff);

	/** Shows the girder that reaches the track there. */
	void SetCartStop(const TOptional<FShieldRailCartStop>& Stop);
	/** The cart stands at the yard: its radixite is taken out while there is room. Null when it leaves. */
	void SetCart(AShieldRailCartStation* Cart);
	/** @return Whether the big grab is not busy with a cart. */
	bool GetIsCartFree() const { return not bM_IsBigGrabBusy; }
	/** @return What hangs between the cart and a bay now. */
	int32 GetAmountInBigGrab() const { return M_BigLoad; }

	virtual bool GetDocksForward() const override { return true; }

protected:
	virtual bool GetUsesTrolleys() const override { return false; }
	virtual void OnUnloadStationReady() override;
	virtual void TickUnloadStation(float DeltaSeconds) override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
	FShieldRailGrab M_SmallGrab;
	FShieldRailGrab M_BigGrab;
	FShieldRailGrabRig M_SmallRig;
	FShieldRailGrabRig M_BigRig;
	TWeakObjectPtr<AShieldRailCartStation> M_Cart;
	TOptional<FShieldRailCartStop> M_Stop;
	// Between the bite and letting go.
	int32 M_BigLoad = 0;
	int32 M_BigBin = INDEX_NONE;
	int32 M_LitCount = INDEX_NONE;
	double M_ShownStock = -1.0;
	bool bM_IsBigGrabBusy = false;
	bool bM_WasHarvesterLast = false;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> M_Portal;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> M_Girder;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> M_GirderLong;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> M_CrabSmall;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> M_CrabBig;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> M_Piles;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> M_Lamps;

	void StartNextJob();
	bool TryStartHarvesterJob();
	bool TryStartCartJob();
	void BiteFromCart();
	void DropCartLoad();
	/** Puts the load of the big grab back on the cart, or on the ground without one. */
	void GiveBackLoad();
	double GetDropAlong(int32 Extra) const;
	int32 GetStored() const;
	void ShowParts() const;
	void ShowPiles(double Seconds);
};
