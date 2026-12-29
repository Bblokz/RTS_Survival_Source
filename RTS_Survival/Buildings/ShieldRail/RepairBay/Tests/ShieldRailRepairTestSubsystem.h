// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "Subsystems/WorldSubsystem.h"
#include "ShieldRailRepairTestSubsystem.generated.h"

class ABuildingExpansion;
class ACameraActor;
class ACPPController;
class ANomadicVehicle;
class AShieldRailBase;
class ATrackedTankMaster;
class UHealthComponent;
class UShieldRailRepairBayComponent;

/**
 * @brief -ShieldRailRepairValidate: puts the repair bay on the HQ of a real match and sends damaged vehicles through it.
 * It breaks the repair off in every phase with another order, a stop, the death of the vehicle and the loss of the bay, and
 * after each of them the vehicle has to be a normal one: level, on the ground, with its own physics, and it has to drive.
 * With -ShieldRailRepairFleet every Soviet vehicle goes through once instead: rolled when it fits, else repaired outside.
 * -ShieldRailRepairShots=<folder> takes pictures of a few rounds instead (needs a graphics card).
 * Log: RTS_SHIELD_RAIL_REPAIR RESULT PASS or FAIL.
 */
UCLASS()
class UShieldRailRepairTestSubsystem : public UTickableWorldSubsystem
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
		BuildBay,
		NextCase,
		Settle,
		Serve,
		AfterRelease,
		ProveDrive,
		ProveShot,
		Done
	};

	/** What happens to the vehicle while the bay has it. */
	enum class EEvent : uint8
	{
		None,
		OtherOrder,
		ShortOrder,
		Stop,
		Death,
		BayDestroyed,
		BaySold,
		HeadquartersLost,
		Frozen
	};

	/** When it happens. */
	enum class EMoment : uint8
	{
		Never,
		Coming,
		Aligning,
		DrivingIn,
		Rolling,
		Welding,
		RollingBack
	};

	struct FCase
	{
		FString Name;
		FString Vehicle;
		EEvent Event = EEvent::None;
		EMoment Moment = EMoment::Never;
		// It gets no order: it has to go in by itself.
		bool bComesByItself = false;
		int32 VehicleCount = 1;
		// Afterwards an enemy stands before it.
		bool bHasToShoot = false;
		// How far before the bay it starts, in cm.
		double FromX = 2700.0;
	};

	EStep M_Step = EStep::Start;
	double M_StepStart = -1.0;
	double M_FirstTick = 0.0;
	int32 M_FaultCount = 0;
	int32 M_CaseIndex = INDEX_NONE;
	TArray<FCase> M_Cases;
	TArray<TWeakObjectPtr<ATrackedTankMaster>> M_Vehicles;
	TArray<FString> M_Rolled;
	TArray<FString> M_Outside;
	TWeakObjectPtr<ANomadicVehicle> M_Headquarters;
	TWeakObjectPtr<UShieldRailRepairBayComponent> M_Bay;
	bool bM_HasHappened = false;
	bool bM_WasTaken = false;
	bool bM_IsMoveOrdered = false;
	double M_HighestTilt = 0.0;
	// Over the landscape, before each vehicle was sent in.
	TArray<double> M_HeightsBefore;
	FTransform M_BayPlace;
	bool bM_WasClickedAtWork = false;
	// Each vehicle of the case that was whole at some moment.
	TSet<TWeakObjectPtr<ATrackedTankMaster>> M_Repaired;
	TWeakObjectPtr<AActor> M_Enemy;
	int32 M_ShotsBefore = 0;
	double M_ReleasedAt = 0.0;
	FVector M_DriveFrom = FVector::ZeroVector;
	FVector M_DriveGoal = FVector::ZeroVector;

	TArray<TPair<FString, int32>> M_Pictures;
	TSet<FString> M_PicturesDone;
	double M_PictureStagedAt = 0.0;
	double M_ViewSetAt = 0.0;
	bool bM_IsPictureTaken = false;
	TWeakObjectPtr<ACameraActor> M_Camera;

	double GetStepSeconds() const;
	void EnterStep(EStep Step);
	void Check(bool bIsRight, const FString& What);
	void Finish();
	void DoStep();

	void StartGame() const;
	void LaunchLobbySetup();
	bool GetIsInMatch();
	void FindHeadquarters();
	void WaitForHeadquarters();
	void KeepHeadquartersAlive() const;
	ACPPController* GetPlayer() const;
	AShieldRailBase* GetBase() const;

	void MakeCases();
	void AddFleet();
	/** Notes who is whole now. */
	bool GetHaveAllBeenRepaired();
	void WatchPictures(const ATrackedTankMaster& Vehicle);
	/** Whether a click from the height of the camera meets the bay, not the plate under it. */
	void CheckClick();
	/** Buys the bay when it is not there and waits until it stands. */
	void WaitForBay();
	void StartNextCase();
	const FCase& GetCase() const { return M_Cases[M_CaseIndex]; }
	FVector GetPlaceBefore(double X, double Y) const;
	ATrackedTankMaster* SpawnVehicle(const FString& Name, const FVector& Place) const;
	void DamageAndSend();
	void WatchServe();
	bool GetIsAtMoment() const;
	void MakeItHappen();
	void WatchAfterRelease();
	void CheckIsNormal(ATrackedTankMaster& Vehicle);
	void WatchDrive();
	void StartShooting();
	void WatchShot();
	int32 GetLoadedShots() const;
	double GetHeightOverGround(const AActor& Vehicle) const;
	void EndCase();

	void Shoot(const FString& Name, const TArray<int32>& Views);
	bool HoldForPicture();
	void StageView(int32 View);
	void MakePicturesClear() const;
#endif
};
