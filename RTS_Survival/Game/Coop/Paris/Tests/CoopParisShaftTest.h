// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/WeakObjectPtrTemplates.h"

class AActor;
class ASquadUnit;
class UCoopParisDirector;

/**
 * @brief Soldiers and shafts (-RTSParisTest=Shaft). On the host a squad and a tank stand at the rim while the nest bursts,
 * pass it, take the crown, walk straight at the pit, and one soldier is put into it. Watch() also runs on the guest and in
 * every other case: nobody may stay below the street. Logs RTS_PARIS_SHAFT.
 */
class FCoopParisShaftTest
{
public:
	/** Before and during the burst: places the units once the ground shakes and notes how far they are thrown. */
	void StepBurst(UWorld& World, const UCoopParisDirector& Director);
	/** After the burst: one order after the other. */
	void StepOrders(UWorld& World, const UCoopParisDirector& Director, double Seconds);
	void Watch(UWorld& World, const UCoopParisDirector& Director, double Seconds);

	bool GetIsDone() const { return M_Stage == EStage::Done; }
	bool GetHasPassed() const { return M_Stage == EStage::Done && M_Failed == 0; }
	double GetLongestStaySeconds() const { return M_LongestStay; }

private:
	enum class EStage : uint8
	{
		Burst,
		Pass,
		Capture,
		Straight,
		Drop,
		Done
	};

	bool Spawn(UWorld& World, const FVector& Shaft);
	AActor* SpawnOne(UWorld& World, UClass* UnitClass, const FVector& Shaft, double Yaw) const;
	/** Growth and Soviets would kill the units before they have done their round, and the units the nest, which ends the case. */
	void KeepAlive(const UWorld& World, const FVector& Shaft) const;
	void BeginStage(const UCoopParisDirector& Director, EStage Stage, double Seconds);
	bool GetIsStageDone(const UCoopParisDirector& Director, double Seconds) const;
	void EndStage(const UCoopParisDirector& Director, bool bIsDone, double Seconds);
	void MoveUnits(const FVector& Place) const;
	/** Without a path, as a dodging soldier does. */
	void WalkStraight(const FVector& Place) const;
	void LogCapture(const UCoopParisDirector& Director, double Seconds);
	TArray<ASquadUnit*> GetSoldiers() const;

	EStage M_Stage = EStage::Burst;
	TWeakObjectPtr<AActor> M_Squad;
	TWeakObjectPtr<AActor> M_Tank;
	TMap<TWeakObjectPtr<AActor>, FVector> M_PlacesAtBurst;
	TMap<TWeakObjectPtr<ASquadUnit>, double> M_InShaftSince;
	FVector M_Shaft = FVector::ZeroVector;
	FVector M_Across = FVector::ZeroVector;
	double M_StageSeconds = 0.0;
	double M_NextLog = 0.0;
	double M_LongestStay = 0.0;
	double M_FurthestThrow = 0.0;
	int32 M_Failed = 0;
};

#endif
