// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "DeployTestSubsystem.h"
#include "BridgeLayerTestSubsystem.generated.h"

class ALaidAssaultBridge;
class UBridgeLayerComponent;
enum class EBridgeLayerPhase : uint8;
enum class ERTSNavAgents : uint8;

/**
 * @brief -BridgeLayerValidate: lays the bridge, drives over it with every nav class on paper, takes it back damaged,
 * lays it again and destroys it. -BridgeTestSite=X,Y and -BridgeTestYaw= name the ditch, on the side of -DeployTestAt.
 * Optional: -BridgeTestLight=/Game/Path/BP.BP_C crosses and must die with the bridge; -BridgeTestKillAt=Seconds kills
 * the vehicle that long after the launch began and checks that nothing usable stays behind.
 */
UCLASS()
class UBridgeLayerTestSubsystem : public UDeployTestSubsystem
{
	GENERATED_BODY()

protected:
	virtual const TCHAR* GetTestSwitch() const override { return TEXT("BridgeLayerValidate"); }
	virtual void TickTest() override;

private:
	FVector M_Site = FVector::ZeroVector;
	float M_SiteYaw = 0.f;
	float M_KillAtSeconds = 0.f;
	float M_DamagedHealth = 0.f;
	bool bM_HasKilledVehicle = false;
	TWeakObjectPtr<ATrackedTankMaster> M_Crosser;

	void TickFirstLay(const UBridgeLayerComponent& Layer);
	void TickPickUp(const UBridgeLayerComponent& Layer);
	void TickSecondLay(const UBridgeLayerComponent& Layer);
	void TickAfterVehicleDeath();

	void StartTest();
	bool ReadSite();
	void OrderLay();
	void OrderVehicleBack();
	void InterruptLaunch();
	void CheckFirstBridge();
	void DamageBridgeAndOrderPickUp();
	void CheckSecondBridge();
	void SpawnCrosser();
	void DestroyBridge();

	FVector GetPointFromSite(float Forward, float Right) const;
	bool GetHasPathAcross(ERTSNavAgents Agent) const;
	void CheckNoPathForAnyone(const TCHAR* Description);
	ALaidAssaultBridge* FindLivingBridge(int32& OutCount) const;
	void CheckBridgeCount(int32 Expected, const TCHAR* Description);
};
