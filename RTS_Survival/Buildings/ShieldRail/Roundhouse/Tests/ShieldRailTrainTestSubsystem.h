// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBaseState.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTypes.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "Subsystems/WorldSubsystem.h"

#include "ShieldRailTrainTestSubsystem.generated.h"

class ACPPController;
class ANomadicVehicle;
class AShieldRailBase;
class AShieldRailTrain;
class UShieldRailRoundhouseComponent;
class UTrainerComponent;
enum class EBuildingExpansionType : uint8;
enum class EShieldRailTrainOrder : uint8;

/**
 * @brief -ShieldRailTrain: a player of a skirmish map (-SkirmishRailMap=SK_Greenhouse) buys the roundhouse and its wagons
 * through the menus and plays the whole life of the armoured train. With -ShieldRailTrainShots=<folder> it takes pictures.
 * Log: RTS_SHIELD_TRAIN RESULT PASS or FAIL.
 */
UCLASS()
class UShieldRailTrainTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
#if RTS_WITH_MAP_TESTS
	/** @brief Returns whether it is done; it is asked again until then. */
	struct FStep
	{
		const TCHAR* Name;
		bool (UShieldRailTrainTestSubsystem::*Run)();
		double Limit = 240.0;
	};

	struct FPicture
	{
		FString Name;
		FVector Place = FVector::ZeroVector;
		float Zoom = 0.f;
		double StagedAt = 0.0;
		bool bIsTaken = false;
	};

	TArray<FStep> M_Steps;
	TArray<FPicture> M_Pictures;
	TSet<FString> M_PicturesDone;
	int32 M_Step = 0;
	int32 M_FaultCount = 0;
	int32 M_BoughtCount = 0;
	double M_FirstTick = 0.0;
	double M_StepStartedAt = 0.0;
	double M_NextStepAt = 0.0;
	double M_Driven = 0.0;
	double M_LargestSideGap = 0.0;
	// The bends of the junctions; the network itself only knows the straight track that they cut off.
	TArray<FShieldRailCurve> M_Bends;
	int32 M_BendRevision = INDEX_NONE;
	int32 M_OverlapCount = 0;
	FVector M_LastPlace = FVector::ZeroVector;
	FShieldRailSectionId M_Cut;
	TWeakObjectPtr<AActor> M_Target;
	TMap<TWeakObjectPtr<AActor>, int32> M_RoundsBefore;
	TSet<int32> M_WagonsThatShot;
	int32 M_GunLooks = 0;
	TWeakObjectPtr<AShieldRailTrain> M_Train;
	bool bM_IsStarted = false;
	bool bM_IsFinished = false;
	bool bM_IsHeadquartersLost = false;

	void LaunchLobbySetup();
	void StartMatch();
	void MakeSteps();
	void DoStep();
	void Check(bool bIsRight, const FString& What);
	void Finish();

	bool UnfoldHeadquarters();
	bool WaitForHeadquarters();
	bool RefuseWithoutFactory();
	bool BuyBarracks();
	bool WaitForBarracks();
	bool BuyFactory();
	bool WaitForFactory();
	bool BuyRoundhouse();
	bool WaitForRoundhouse();
	bool RefuseRocketFirst();
	bool BuyWagons();
	bool WaitForWagons();
	bool SendOut();
	bool WaitForCoupling();
	bool WatchPatrol();
	bool WatchGuns();
	FVector GetTargetPlace() const;
	void KeepTargetNearTrain() const;
	/** Also notes who has shot, by the rounds that are gone. */
	int32 CountSilentWagons();
	bool CutLoop();
	bool WatchCutPatrol();
	bool RepairLoop();
	bool OrderStop();
	bool OrderGoTo();
	bool WaitForGoTo();
	bool BurnWagon();
	bool HurtTrain();
	bool WaitForFlight();
	bool WaitUntilAway();
	bool WaitForRepair();
	bool RebuyBurntWagons();
	bool WaitForSecondCoupling();
	bool LoseRoundhouse();
	bool WatchOrphan();
	bool LoseHeadquarters();
	bool WatchStranded();
	bool LoseTrain();
	bool WaitForWreckToGo();

	/** Looks every frame whether the train keeps to the track and drives through nobody. */
	void WatchTrain();
	void WatchCars(const FVector& Wagon, int32 Index);
	void WatchBogie(const AShieldRailBase& Base, const FVector& Bogie);
	double GetGapToRails(const AShieldRailBase& Base, const FVector& Bogie);
	/** @return Whether the train of this step was lost before its time. */
	bool GetHasLostTrain() const;
	void KeepAlive() const;

	ACPPController* GetPlayer() const;
	ANomadicVehicle* FindHeadquarters() const;
	AShieldRailBase* FindBase() const;
	UShieldRailRoundhouseComponent* FindRoundhouse() const;
	void FillStorage() const;
	int32 GetMetal() const;
	void ClickMenu(UTrainerComponent* Trainer, EBuildingExpansionType Type) const;
	bool GetHasOrder(EShieldRailTrainOrder Order) const;
	double GetStepSeconds() const;

	/** @brief Buys a building of the Depot menu and looks for a place round the HQ. @return Whether it is placed. */
	bool PlaceBuilding(EBuildingExpansionType Type, double NearestDistance);
	bool GetStandsFor(EBuildingExpansionType Type) const;

	/** @brief Stops the game for a picture of a place. @return Whether it is taken, or no pictures are wanted. */
	bool TakePicture(const FString& Name, const FVector& Place, float Zoom);
	bool UpdatePicture();
	void LookAt(const FVector& Place, float Zoom) const;
#endif
};
