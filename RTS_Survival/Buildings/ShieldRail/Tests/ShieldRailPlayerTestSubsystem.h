// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBaseState.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTypes.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#include "ShieldRailPlayerTestSubsystem.generated.h"

class ACPPController;
class ANomadicVehicle;
class AShieldRailBase;
class UTrainerComponent;
class UTrainingMenuManager;
enum class EBuildingExpansionType : uint8;

/**
 * @brief -ShieldRailPlayer: plays a skirmish map (-SkirmishRailMap=SK_Greenhouse) as a player who picked Shield (Rails) in the
 * lobby, through the menu and the mouse clicks of the game: the HQ unfolds, barracks are bought and train a squad, an
 * empty plate and a gun car are bought, track is laid, and cut track is repaired with a click.
 * With -ShieldRailGuns the heavy guns with an ammunition car take the place of all that, with -ShieldRailBays the two bays
 * on the plate of the HQ and the soldiers in its hatch. -ShieldRailBaysPlaceholder: the bays may be without works.
 */
UCLASS()
class UShieldRailPlayerTestSubsystem : public UTickableWorldSubsystem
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
		UnfoldHQ,
		WaitForHQ,
		BuyBarracks,
		WaitForBarracks,
		WaitForSquad,
		BuyPlate,
		BuyGunCar,
		LayTrack,
		BuyPassing,
		PassCars,
		WatchBayCrane,
		CutTrack,
		RepairTrack,
		WaitForRepair,
		SellPlate,
		LoseHQ,
		CheckLostHQ,
		BuildGuns,
		WatchGuns,
		BuyBays,
		CheckHatch,
		ServeUnits,
		TradeBays
	};

	EStep M_Step = EStep::UnfoldHQ;
	double M_FirstTick = 0.0;
	double M_StepStartedAt = 0.0;
	double M_NextStepAt = 0.0;
	int32 M_SquadUnitCount = 0;
	int32 M_PlateRegionId = INDEX_NONE;
	FShieldRailSectionId M_Cut;
	// Whether the dotted path of a car was ever shown.
	bool bM_WasPathShown = false;
	FVector M_PassingPlace = FVector::ZeroVector;
	double M_SmallestCarGap = 1.0e9;
	bool bM_AreCarsSent = false;

	/** One gun with an ammunition car. */
	struct FGun
	{
		TWeakObjectPtr<class ABuildingExpansion> Building;
		int32 ShotCount = 0;
		int32 LastRounds = INDEX_NONE;
		// When the magazine ran empty, and how long the last cycle took.
		double EmptyAt = 0.0;
		double CycleSeconds = 0.0;
	};

	TArray<FGun> M_Guns;

	// What the soldiers in the hatch shoot at, their last rounds, and who has fired, by the name of the post.
	TWeakObjectPtr<AActor> M_HatchTarget;
	TMap<FName, int32> M_HatchRounds;
	TSet<FName> M_HatchFired;
	// By bay: 0 the repair bay with a tank, 1 the med bay with a squad.
	TSet<int32> M_ServedUnits;
	TSet<int32> M_BayUnitsDone;
	TWeakObjectPtr<AActor> M_BayUnits[2];
	double M_BayUnitSpawnedAt = 0.0;
	int32 M_BayUnitCount = 0;
	bool bM_WasBayWorking[2] = {false, false};
	// While the bays are sold, lost and bought again.
	int32 M_TradePhase = 0;
	double M_BuildSampleAt = 0.0;
	float M_BuildSample = 0.f;

	// With -ShieldRailPlayerShots=<folder> the test stands still at some steps to take pictures with the whole UI.
	struct FPicture
	{
		EStep Step;
		const TCHAR* Name;
	};

	int32 M_Picture = 0;
	double M_PictureStagedAt = 0.0;
	bool bM_IsPictureTaken = false;

	bool bM_Started = false;
	bool bM_Finished = false;

	void LaunchLobbySetup();
	void StartMatch();
	void DoStep();
	void EnterStep(EStep Step);

	ACPPController* GetPlayer() const;
	ANomadicVehicle* FindHeadquarters() const;
	AShieldRailBase* FindBase() const;
	UTrainingMenuManager* GetMenu() const;
	void FillStorage() const;

	void UnfoldHQ();
	void CheckHQ();
	/** @return What of the player is not the player's, or what the menu sells that does not exist; empty when all is well. */
	FString FindOwnerFault() const;
	/** @return What of the player wears another logo than the Shield emblem; empty when all is well. */
	FString FindLogoFault() const;
	/** @brief Picks an entry in the menu and clicks round the HQ until it fits; ends the test when nothing does. */
	bool TryBuyPlate(EBuildingExpansionType Type, double NearestDistance);
	void TrainSquad();
	void BuyGunCar();
	void LayTrack();
	void BuyPassing();
	/** The enemy attacks at its own time, and the test is not about that. */
	void KeepHeadquartersAlive() const;
	/** @brief The same for the two cars, until they have passed each other. */
	void KeepCarsAlive() const;
	/** @brief Sends the gun and the crane past each other, over the track that was bought. */
	void PassCars();
	void CutTrack();
	void RepairTrack();
	void SellPlate();
	bool GetIsFirstTrackKeptFree() const;
	void LoseHQ();
	/** Puts every gun with an ammunition car on the base, without paying and without what the menu asks for. */
	void BuildGuns();
	/** Each gun has to fire until it is empty, wait for its car, and fire again. */
	void WatchGuns();
	/** Buys both bays through the menu; the first one is cancelled once. */
	void BuyBays();
	/** Every soldier in the hatch has to fire at an enemy tank. */
	void CheckHatch();
	/** A damaged tank and a damaged squad have to come out of their bays whole. */
	void ServeUnits();
	/** @return The unit for a bay, made when its turn comes and again when the enemy kills it; null while it loads. */
	AActor* FindOrSpawnBayUnit(int32 Index);
	bool ServeUnit(int32 Index, class IShieldRailHQBay& Works, const class ABuildingExpansion& Bay, AActor& Unit);
	bool GetAreBaysLost() const;
	/** One bay is sold and one destroyed; both are bought again. */
	void TradeBays();
	/** A bay beside a base with tracks: its crane car has to come and make it go up faster. */
	void WatchBayCrane();
	/** @return Whether the bay went up again through the menu; ends the test when not. */
	bool TryBuyBayAgain(EBuildingExpansionType Type);
	bool TrySellBay(ABuildingExpansion& Bay, EBuildingExpansionType Type);
	/** @return Whether a crane was seen to speed up this building site. */
	bool GetIsCraneHelping(const ABuildingExpansion& Bay, EBuildingExpansionType Type);
	void CheckLostHQ();
	void Finish(bool bHasPassed, const FString& Reason);

	static float GetTestSpeed();
	static const TArray<FPicture>& GetPictures();
	/** @return Whether a picture is being taken; the next step waits for it. */
	bool TryHoldForPicture();
	void StagePicture(const FString& Name);
	void StagePassing() const;
	/** @return A car that stands in its waiting place; null when none does. */
	class AShieldRailCar* FindWaitingCar() const;
	void EndPicture();
	class UShieldRailPlacementComponent* StagePlacement(EBuildingExpansionType Type, const FVector& Spot) const;
	/** @brief Holds a plate over the first place round a point where it fits, as an island or beside another plate. */
	bool FindPlateSpot(UShieldRailPlacementComponent& Placement, bool bIsIsland, FVector& OutSpot) const;
	/** @brief Starts a track at the first place round the HQ where one fits. */
	bool FindTrackSpot(UShieldRailPlacementComponent& Placement, FVector& OutSpot) const;
	void LookAt(const FVector& Location, float Zoom) const;
	/** @return Whether the bays stand, or the bay of the picture is at work. */
	bool GetIsBaySceneReady(const FString& Name) const;
	void StageBayPicture(const FString& Name) const;
	/** @return The point on the track of the base that is nearest to this one. */
	FVector FindOnTrack(const FVector& Point) const;
	/** @brief Clicks a start and an end, and the end again. @return Whether that bought track. */
	bool TryLayTrack(UShieldRailPlacementComponent& Placement, const FVector& Start, const FVector& End) const;
#endif
};
