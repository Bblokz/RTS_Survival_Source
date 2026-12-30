// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PDFloatersMapTest.generated.h"

class APDCarrier;
class APDFloater;
enum class ERTSDamageType : uint8;

/**
 * @brief -PDFloatTest: a Carrier of player 1 and then one of player 2 takes a pack of Crawlers over a wall and round a
 * house, drops it, is shot at by a tank and by an anti-aircraft gun, and dies with the pack on it. After it the swarms
 * eat what is behind a wall and the fog blinds soldiers. -PDFloatStay does not quit,
 * -PDFloatOnly=carrier,purple,rust,fog plays only these. Logs PD_UNITS_TEST like UPDUnitsMapTest; not in shipping.
 */
UCLASS()
class UPDFloatersMapTest : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	/** One thing the units have to do. */
	struct FStep
	{
		FString Name;
		TFunction<void()> Start;
		// Asked every frame; passed when it says true in time.
		TFunction<bool()> IsDone;
		float TimeoutSeconds = 0.f;
		// Without it the run ends here.
		bool bNeedsFloater = true;
		// When it fails there is nothing to test with.
		bool bIsVital = false;
	};

	/** What it met on its last way. */
	struct FWay
	{
		FVector From = FVector::ZeroVector;
		FVector Goal = FVector::ZeroVector;
		// Lowest it was above the wall, and furthest beside the straight line.
		float LowestOverWall = TNumericLimits<float>::Max();
		float FurthestAside = 0.f;
		// Its middle to the obstacle, seen from above.
		float Nearest = TNumericLimits<float>::Max();
		FBox Obstacle = FBox(ForceInit);
	};

	TArray<FStep> M_Steps;
	int32 M_Step = INDEX_NONE;
	double M_StepStart = 0.0;
	double M_MatchStart = -1.0;
	int32 M_Side = 1;
	int32 M_NumPassed = 0;
	int32 M_NumFailed = 0;
	FVector M_Anchor = FVector::ZeroVector;
	FWay M_Way;
	float M_HealthBefore = 0.f;
	float M_TurretSpeed = 0.f;
	float M_PackHealth = 0.f;
	// M_Pack is a vehicle in a fog now: what the fog of war answers decides who sees it.
	bool bM_FogOfWarDecides = false;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_Floater;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_Pack;

	// Soldiers who want to climb on, later the guns that shoot at it.
	UPROPERTY()
	TWeakObjectPtr<AActor> M_Other;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_Obstacle;

	double GetStepSeconds() const;
	void Check(bool bPassed, const FString& What, const FString& Details = FString());
	void AddStep(const TCHAR* Name, float TimeoutSeconds, TFunction<void()> Start, TFunction<bool()> IsDone,
	             bool bNeedsFloater = true);
	void NextStep();
	void Finish();

	void MakeSteps();
	void MakeSteps_Boarding();
	void MakeSteps_Travelling();
	void MakeSteps_Fighting();
	/** @brief Puts a creature that floats and a hostile unit on both sides of a wall. */
	void MakeSteps_Pair(const TCHAR* Name, uint8 Floater, uint8 OtherType, uint8 OtherSubtype, float DistanceCm);
	/** @brief Hits it once and looks what it felt. */
	void MakeSteps_Share(const TCHAR* Name, ERTSDamageType Damage, float ShareExpected);
	void MakeSteps_PurpleSwarm();
	void MakeSteps_RustSwarm();
	void MakeSteps_SporeFog();
	void MakeSteps_Hiding();
	/** @return Whether the weapons of a side see the unit in M_Pack. */
	bool GetIsHiddenUnitSeenBy(bool bEnemy) const;
	void MakeSteps_ShotBy(const TCHAR* Name, uint8 TankSubtype);

	APDFloater* GetFloater() const;
	APDCarrier* GetCarrier() const;
	float GetTurretSpeed() const;
	/** @return What the first soldier has left of his sight, 0 without one. */
	float GetVisionShare() const;
	int32 GetSeat(bool bEnemy) const;
	void Spawn(uint8 Type, uint8 Subtype, bool bEnemy, const FVector& Place, TWeakObjectPtr<AActor>& OutUnit);
	void SendAway(TWeakObjectPtr<AActor>& Unit) const;
	/** @brief Puts a block on the ground. @param Size In cm. */
	void Build(const FVector& Middle, const FVector& Size);
	void Travel(const FVector& Goal);
	void NoteWay();
	bool GetHasArrived() const;
	/** @return Whether it has come down, so that Crawlers can reach it. */
	bool GetIsDown() const;
	int32 GetNumPackOnGround() const;
	void LogState();
	double M_NextLog = 0.0;
};
