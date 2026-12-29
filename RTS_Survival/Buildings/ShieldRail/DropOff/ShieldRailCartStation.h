// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Resources/UnloadStation/ResourceUnloadStation.h"
#include "ShieldRailCartRules.h"
#include "ShieldRailGrab.h"
#include "ShieldRailGrabRig.h"
#include "ShieldRailCartStation.generated.h"

class AShieldRailCar;
class UInstancedStaticMeshComponent;
class UShieldRailStock;

/**
 * @brief The grab, the bins and the two harvester places of a drop-off cart; it rides on the cart. One bite empties a hold. A
 * harvester drives past the cart from behind and stops beside it, on either side of the track.
 */
UCLASS()
class AShieldRailCartStation : public AResourceUnloadStation
{
	GENERATED_BODY()

public:
	AShieldRailCartStation();
	static AShieldRailCartStation* SpawnStation(AShieldRailCar& Car, UShieldRailStock& Stock, int32 Player);

	const FShieldRailCartCargo& GetCargo() const { return M_Cargo; }
	/** @return Whether a harvester stands beside the cart or has a place reserved there. */
	bool GetHasHarvester() const;
	/** @return Whether nothing hangs in the grab and it does not move. */
	virtual bool GetIsAtRest() const { return M_Grab.GetIsIdle(); }
	double GetSecondsSinceLastLoad() const { return M_SecondsSinceLastLoad; }
	/** @return How often a hold was emptied into the cart. */
	int32 GetLoadCount() const { return M_LoadCount; }

	/** @return What came out of a bin. */
	int32 TakeOut(int32 BinIndex, int32 LargestAmount);
	/** Puts something back that did not fit where it went. @return What does not fit here either. */
	int32 PutBack(ERTSResourceType Resource, int32 Amount);
	/** Moves the portal away from a bin that another crane empties; INDEX_NONE lets it go home. */
	virtual void KeepClearOfBin(int32 BinIndex);
	virtual FVector GetBinLocation(int32 BinIndex) const;

	virtual bool GetDocksForward() const override { return true; }

protected:
	virtual bool GetUsesTrolleys() const override { return false; }
	virtual void OnUnloadStationReady() override;
	virtual void TickUnloadStation(float DeltaSeconds) override;
	/** Lets harvesters bring what still fits, by what the bins hold now. */
	void UpdateRoom();

	FShieldRailCartCargo M_Cargo;
	double M_SecondsSinceLastLoad = 0.0;

	UPROPERTY(Transient)
	TObjectPtr<UShieldRailStock> M_Stock;

private:
	FShieldRailGrab M_Grab;
	FShieldRailGrabRig M_Rig;
	double M_ShownFill[FShieldRailCartCargo::BinCount] = {};
	int32 M_LoadCount = 0;
	int32 M_JobBay = INDEX_NONE;
	int32 M_ClearBin = INDEX_NONE;
	ERTSResourceType M_Carried = ERTSResourceType::Resource_None;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> M_Portal;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> M_Beam;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> M_Weight;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> M_RadixitePiles;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> M_MetalPiles;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> M_RadixiteLamps;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> M_MetalLamps;

	void StartNextJob();
	void Bite();
	void ShowParts() const;
	void ShowPiles(double Seconds);
	void ShowLamps() const;
	double GetRestAlong() const;
};
