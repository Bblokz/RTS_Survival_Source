// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "Subsystems/WorldSubsystem.h"

#include "ShieldRailDropOffTestSubsystem.generated.h"

class ANomadicVehicle;
class AShieldRailBase;
class AShieldRailCar;
class UHarvester;
class UResourceDropOff;
class UShieldRailCartComponent;
class UShieldRailCraneYardComponent;

/**
 * @brief -ShieldRailDropOffValidate: unfolds the HQ of a player's rail base, builds a crane yard and a drop-off cart, and lets
 * harvesters bring radixite and metal to the cart. Counts all the time that nothing is lost or made: in the holds, on the
 * cart, in the yard, at the HQ and on the ground. Then a harvester unloads at the yard, and a loaded cart is shot.
 * Log: RTS_SHIELD_RAIL_DROP_OFF RESULT PASS or FAIL.
 */
UCLASS()
class UShieldRailDropOffTestSubsystem : public UTickableWorldSubsystem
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
		CartToStop,
		LoadCart,
		Deliver,
		UseYard,
		ShootCart,
		Done
	};

	struct FLoad
	{
		TWeakObjectPtr<AActor> Actor;
		TWeakObjectPtr<UHarvester> Harvester;
		ERTSResourceType Resource = ERTSResourceType::Resource_None;
		double DockedAt = -1.0;
		double EmptyAt = -1.0;
	};

	EStep M_Step = EStep::Start;
	double M_StepStart = -1.0;
	int32 M_FaultCount = 0;
	// Of everything that was put into the match, by resource.
	TMap<ERTSResourceType, int32> M_Given;
	bool bM_HasLost = false;
	bool bM_HasPlannedYard = false;
	bool bM_HasOrderedStop = false;
	bool bM_HasTestedCrane = false;
	double M_CraneOrderAt = -1.0;
	int32 M_WaitsBefore = 0;
	int32 M_PassTry = 0;
	int32 M_ThroughBefore = 0;
	FVector M_CraneWas = FVector::ZeroVector;
	FVector M_FarStop = FVector::ZeroVector;
	FVector M_OrderedStop = FVector::ZeroVector;
	TWeakObjectPtr<ANomadicVehicle> M_Headquarters;
	TWeakObjectPtr<UShieldRailCraneYardComponent> M_Yard;
	TWeakObjectPtr<AShieldRailCar> M_Car;
	TArray<FLoad> M_Loads;

	double GetStepSeconds() const;
	void EnterStep(EStep Step);
	void Check(bool bIsRight, const FString& What);
	void StartGame() const;
	void SpawnHeadquarters();
	void WaitForHeadquarters();
	void BuildYard();
	bool TryPlanYard();
	void BuyCart();
	void WaitAtStop();
	/** @brief Two cars with one goal used to send each other away from it for ever. */
	void WatchCranePlace();
	void OrderStopFarAway();
	/** @brief The crane car may stand in a passing bay for good: others still have to get by. */
	void PassCrane();
	FVector FindCranePlace() const;
	void WatchLoading();
	void WatchDelivery();
	void WatchYard();
	void WatchLoss();
	/** Puts a full harvester near a place and sends it home. */
	void SendHarvester(const FVector& Place, ERTSResourceType Resource, int32 Amount);
	void WatchHarvesters();
	/** Counts everything; reports the first time that it is not what was put in. */
	void CheckNothingIsLost();
	int32 CountEverywhere(ERTSResourceType Resource) const;
	void EmptyHeadquarters() const;
	void Finish();

	AShieldRailBase* GetBase() const;
	UShieldRailCartComponent* GetCarts() const;
	UResourceDropOff* GetHeadquartersStock() const;
#endif
};
