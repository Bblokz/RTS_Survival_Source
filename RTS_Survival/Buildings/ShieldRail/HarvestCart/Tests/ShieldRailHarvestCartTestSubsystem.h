// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "Subsystems/WorldSubsystem.h"

#include "ShieldRailHarvestCartTestSubsystem.generated.h"

class ACPPResourceMaster;
class ANomadicVehicle;
class AShieldRailBase;
class AShieldRailCar;
class AShieldRailWheelStation;
class UResourceDropOff;
class UShieldRailCartComponent;
class UShieldRailCraneYardComponent;
class UShieldRailPlacementComponent;

/**
 * @brief -ShieldRailHarvestCartValidate: unfolds the HQ of a player's rail base, builds a crane yard, lays radixite beside the
 * track and buys a bucket wheel cart. It has to find the ore, dig its hopper full, bring it home and come back. With
 * -WheelReachPart it lays track by hand instead and checks the marked reach (-WheelReachShot=<file> takes a picture). With
 * -WheelIncomePart=cart or =harvester it measures what the cart or a T-34 harvester earns at the same ore. With
 * -WheelTrafficPart it has to make way for the crane car, follow orders and drop its load when it is shot. Counts all the time that no radixite is lost or made, and
 * that the cart never drives with its boom out. Log: RTS_SHIELD_RAIL_HARVEST_CART RESULT PASS or FAIL.
 */
UCLASS()
class UShieldRailHarvestCartTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
#if RTS_WITH_MAP_TESTS
	enum class EStep : uint8
	{
		Start,
		UnfoldHQ,
		BuildYard,
		BuyCart,
		StartDigging,
		FillHopper,
		Deliver,
		DigAgain,
		MakeWay,
		Park,
		BackToOre,
		ShootCart,
		PreviewReach,
		ShowReach,
		CheckReach,
		MeasureIncome,
		Done
	};

	EStep M_Step = EStep::Start;
	double M_StepStart = -1.0;
	int32 M_FaultCount = 0;
	int32 M_Total = -1;
	bool bM_HasLost = false;
	bool bM_HasDrivenWithBoomOut = false;
	bool bM_HasPlannedYard = false;
	bool bM_HasOrdered = false;
	int32 M_LoadWhenShot = 0;
	int32 M_ThroughBefore = 0;
	double M_StowedAt = -1.0;
	FVector M_LastPlace = FVector::ZeroVector;
	FVector M_OrePlace = FVector::ZeroVector;
	FVector M_Ordered = FVector::ZeroVector;
	TWeakObjectPtr<ANomadicVehicle> M_Headquarters;
	TWeakObjectPtr<UShieldRailCraneYardComponent> M_Yard;
	TWeakObjectPtr<AShieldRailCar> M_Car;

	/** @return Whether this game tests making way, orders and the loss, and not the way from ore to store. */
	static bool GetIsTrafficPart();
	/** @return Whether this game tests the preview of the reach while track is laid; ShieldRailWheelReachPart.cpp. */
	static bool GetIsReachPart();
	FVector M_TrackEnd = FVector::ZeroVector;
	FVector M_NearOre = FVector::ZeroVector;
	UShieldRailPlacementComponent* StartTrackPlacement() const;
	bool FindTrackToPreview(UShieldRailPlacementComponent& Placement);
	ACPPResourceMaster* LayOreAt(const FVector& Place) const;
	void PreviewReach();
	void ShowReach();
	void CheckReach();
	/** @return "cart" or "harvester" when this game measures what that one earns; ShieldRailWheelIncomePart.cpp. */
	static FString GetIncomePart();
	TWeakObjectPtr<AActor> M_Harvester;
	TWeakObjectPtr<ACPPResourceMaster> M_Ore;
	uint8 M_HarvesterStatus = 0;
	double M_LastDelivery = 0.0;
	TArray<double> M_LoadTimes;
	TArray<int32> M_LoadAmounts;
	void SendHarvester();
	void MeasureIncome();
	double GetStepSeconds() const;
	void EnterStep(EStep Step);
	void Check(bool bIsRight, const FString& What);
	void StartGame() const;
	void SpawnHeadquarters();
	void WaitForHeadquarters();
	void BuildYard();
	bool TryPlanYard();
	/** Lays radixite on both sides of a place on the track that is not near the buildings. */
	bool LayOre();
	void BuyCart();
	void WatchStart();
	void WatchHopper();
	void WatchDelivery();
	void WatchDiggingAgain();
	void WatchMakingWay();
	void WatchParking();
	void WatchReturn();
	void WatchLoss();
	void RunStep();
	/** Counts everything; reports the first time that it is not what was there. */
	void CheckNothingIsLost();
	void CheckBoom();
	int32 CountEverywhere() const;
	void Finish();

	AShieldRailBase* GetBase() const;
	UShieldRailCartComponent* GetCarts() const;
	AShieldRailWheelStation* GetWheel() const;
	AShieldRailCar* FindCrane() const;
	UResourceDropOff* GetHeadquartersStock() const;
#endif
};
