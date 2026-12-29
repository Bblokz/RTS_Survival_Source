// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "Subsystems/WorldSubsystem.h"

#include "ShieldRailMedBayTestSubsystem.generated.h"

class ABuildingExpansion;
class ANomadicVehicle;
class ASquadController;
class ASquadUnit;
class UShieldRailMedBayComponent;

#if RTS_WITH_MAP_TESTS
/** @brief What the map test of the med bay tries out, one after the other. */
namespace ShieldRailMedBayTest
{
	/** Of the bays on the map. */
	enum class EBay : uint8 { Player, Enemy, Headquarters, Count };

	enum class EMoment : uint8 { Coming, Closing, Healing, Opening };

	enum class EAct : uint8
	{
		None,
		WalkFront,
		WalkSide,
		WalkBack,
		Stop,
		LoseSome,
		LoseAll,
		StrayMen,
		BayDestroyed,
		BaySold,
		HeadquartersDestroyed
	};

	enum class ECompany : uint8 { None, WaitsForItsTurn, WaitsAndLeaves };

	struct FScenario
	{
		const TCHAR* Name = TEXT("");
		const TCHAR* Squad = TEXT("");
		EBay Bay = EBay::Player;
		// Not ordered in: it has to go by itself.
		bool bComesByItself = false;
		EMoment When = EMoment::Healing;
		EAct Act = EAct::None;
		ECompany Company = ECompany::None;
		bool bIsHealed = true;
	};
}
#endif

/**
 * @brief -ShieldRailMedBayValidate: med bays on a small map, and on a rail HQ, heal real squads, and every way to interrupt that
 * leaves a normal squad and an open hood. Every frame it looks whether the canvas goes through a soldier.
 * Log: RTS_SHIELD_RAIL_MEDBAY RESULT PASS or FAIL. With -ShieldRailMedBayShots=<folder> it also takes pictures.
 */
UCLASS()
class UShieldRailMedBayTestSubsystem : public UTickableWorldSubsystem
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
		WaitForBays,
		SpawnSquads,
		WaitForSquads,
		Watch,
		WalkAway,
		CleanUp,
		Done
	};

	struct FMember
	{
		TWeakObjectPtr<ASquadController> Squad;
		int32 Men = 0;
	};

	EStep M_Step = EStep::Start;
	double M_StepStart = -1.0;
	int32 M_FaultCount = 0;
	int32 M_Scenario = 0;
	bool bM_HasActed = false;
	bool bM_HasCome = false;
	bool bM_HasClosed = false;
	bool bM_IsBayGone = false;
	double M_MomentStart = -1.0;
	int32 M_CutFrames = 0;
	int32 M_ShellFrames = 0;
	// A squad that is not drawn sets a stuck man down on his goal; then he never walked in.
	int32 M_JumpCount = 0;
	TMap<TWeakObjectPtr<const ASquadUnit>, FVector> M_LastPlaces;
	TMap<TWeakObjectPtr<const ASquadUnit>, float> M_LastIntervals;
	int32 M_PictureCount = 0;
	double M_NextPicture = 0.0;
	TWeakObjectPtr<ANomadicVehicle> M_Headquarters;
	TWeakObjectPtr<ABuildingExpansion> M_Bays[static_cast<int32>(ShieldRailMedBayTest::EBay::Count)];
	// The squad of the scenario, and its company.
	FMember M_Members[2];
	TWeakObjectPtr<AActor> M_Camera;

	double GetStepSeconds() const;
	void EnterStep(EStep Step);
	void Check(bool bIsRight, const FString& What);
	void StartGame() const;
	const ShieldRailMedBayTest::FScenario& GetScenario() const;
	ABuildingExpansion* GetBay() const;
	UShieldRailMedBayComponent* GetComponent() const;
	/** @return A place in the axes of the bay, on the ground. */
	FVector GetPlace(const FVector& InBay) const;

	void SpawnHeadquarters();
	void SpawnFreeBay(ShieldRailMedBayTest::EBay Bay);
	void WaitForBays();
	void BuildBayOnHeadquarters();
	void SpawnSquads();
	ASquadController* SpawnSquad(const TCHAR* Class, const FVector& InBay) const;
	void WaitForSquads();
	void OrderSquads();
	void Watch();
	/** Lets a soldier move every frame, and notes it when he is set down somewhere instead of walking there. */
	void WatchStep(const ASquadUnit& Soldier);
	void WatchCanvas();
	bool GetIsMoment() const;
	void Act();
	void ActOnSquad(ASquadController& Squad);
	bool GetIsOver() const;
	void CheckEnd();
	void CheckHeadquartersWay();
	/** A click on the open floor has to reach the bay. */
	void CheckClick();
	void WalkAway();
	/** Where everybody is, for a fault. */
	void LogMen() const;
	void CleanUp();
	void Finish();
	void PlaceCamera();
	void LookAsThePlayer() const;
	void TakePictures();
#endif
};
