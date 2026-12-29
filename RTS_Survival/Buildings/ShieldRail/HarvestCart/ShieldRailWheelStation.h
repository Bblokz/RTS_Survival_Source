// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Buildings/ShieldRail/DropOff/ShieldRailCartStation.h"
#include "ShieldRailWheelArm.h"
#include "ShieldRailWheelStation.generated.h"

class ACPPResourceMaster;

/**
 * @brief The machine on a bucket wheel cart: it digs radixite beside the track into its hopper. It is a cart station, so
 * that crane yards and the HQ empty it like a drop-off cart; harvesters never come, because its drop-off is never active.
 */
UCLASS()
class AShieldRailWheelStation : public AShieldRailCartStation
{
	GENERATED_BODY()

public:
	static AShieldRailWheelStation* SpawnWheel(AShieldRailCar& Car, UShieldRailStock& Stock, int32 Player);

	/** Digs at a field in reach; null brings the machine home, so that the cart can drive. */
	void SetField(ACPPResourceMaster* Field);
	/** @return The field it digs at, while there is something left in it. */
	ACPPResourceMaster* GetField() const;
	const FShieldRailWheelArm& GetArm() const { return M_Arm; }
	/** @return How much it dug in all. */
	int32 GetDugAmount() const { return M_DugAmount; }

	virtual bool GetIsAtRest() const override { return M_Arm.GetIsStowed(); }
	virtual void KeepClearOfBin(int32 BinIndex) override {}
	virtual FVector GetBinLocation(int32 BinIndex) const override;

protected:
	virtual void OnUnloadStationReady() override;
	virtual void TickUnloadStation(float DeltaSeconds) override;

private:
	FShieldRailWheelArm M_Arm;
	double M_DigDebt = 0.0;
	double M_BeltTravel = 0.0;
	double M_LumpGap = 0.0;
	double M_ShownHopper = 0.0;
	int32 M_DugAmount = 0;
	// How far each lump has come from the wheel.
	TArray<double> M_Lumps;

	TWeakObjectPtr<ACPPResourceMaster> M_Field;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> M_House;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> M_BoomRoot;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> M_BoomMid;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> M_BoomTip;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> M_Wheel;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> M_Belt;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> M_Pile;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> M_Stays;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> M_JackBeams;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> M_JackFeet;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> M_OreLumps;

	void Dig(double Seconds);
	void MoveOre(double Seconds);
	void ShowMachine() const;
	void ShowJacks() const;
	void ShowOre() const;
	void ShowHopper(double Seconds);
	FTransform GetHouseTransform() const;
	FTransform GetBoomTransform() const;
	double GetBeltLength() const;
};
