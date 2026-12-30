// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PDReachMapTest.generated.h"

/**
 * @brief -PDReachTest: every creature that has to touch comes at vehicles from the front, a corner, the side and the rear,
 * and has to hurt them soon after it truly stands in reach. Beside each vehicle the distance the creatures read is compared
 * with the true one. -PDReachOnly=Ram one creature, -PDReachVictims=Luchs one vehicle. Logs PD_UNITS_TEST like
 * UPDUnitsMapTest; not in shipping.
 */
UCLASS()
class RTS_SURVIVAL_API UPDReachMapTest : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	enum class EStep : uint8
	{
		WaitingForStart,
		SpawningVictim,
		SpawningCreature,
		Fighting,
		Finished
	};

	/** One creature that comes at the vehicle from one side. */
	struct FFight
	{
		// The first moment that it truly stood in reach; negative before.
		double ReachedAt = -1.0;
		bool bStruck = false;
		float MostSeconds = 0.f;
		float NearestCm = TNumericLimits<float>::Max();
	};

	EStep M_Step = EStep::WaitingForStart;
	double M_StepStart = 0.0;
	double M_MatchStart = -1.0;
	int32 M_VictimIndex = INDEX_NONE;
	int32 M_CreatureIndex = 0;
	int32 M_Side = 0;
	int32 M_NumPassed = 0;
	int32 M_NumFailed = 0;
	FVector M_Anchor = FVector::ZeroVector;
	FFight M_Fight;
	TWeakObjectPtr<AActor> M_Victim;
	TWeakObjectPtr<AActor> M_Creature;

	double GetStepSeconds() const;
	void EnterStep(EStep Step);
	void Check(bool bPassed, const FString& What, const FString& Details);

	void Start();
	void NextVictim();
	void NextFight();
	void StartFight();
	void TickSpawningVictim();
	void TickSpawningCreature();
	void TickFighting();
	void EndFight();
	void Finish();

	/** @brief Spawns through the game's own spawner. @param Type Kind of unit. @param Subtype Its subtype, as a number. */
	void Spawn(uint8 Type, uint8 Subtype, int32 Side, const FVector& Place, float Yaw, TWeakObjectPtr<AActor>& OutUnit);
	/** @brief Nobody dies and the vehicle does not shoot, so that only the creature's own work is timed. */
	static void MakeLasting(AActor& Unit);
	static void Remove(TWeakObjectPtr<AActor>& Unit);

	/** Compares the distance that the creatures read with the true one at places round the vehicle. */
	void CompareDistances();
	/**
	 * @brief Goes outwards until the true distance is the wanted one.
	 * @param Direction Level, normalized.
	 * @param WantedCm True distance to the vehicle.
	 * @return The place.
	 */
	FVector FindPlaceAt(const FVector& Base, const FVector& Direction, float WantedCm) const;
	ECollisionChannel GetChannel() const;
};
