// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "SkirmishAirDropFieldTestSubsystem.generated.h"

class ABuildingExpansion;
class ASkirmishEnemyController;
class UAirDropFieldComponent;

/**
 * @brief -SkirmishAirDropField on RTS_ToCopySmall: a Soviet skirmish AI with building points to spare builds its air
 * drop field; the field then gets drops on its pad (shortened interval, kinds alternating): paratroopers and a vehicle
 * on chains, each flown by one aircraft; landed units leave the pad; once the test destroys the field no new drop
 * starts and its air drops clean up after their aircraft.
 */
UCLASS()
class USkirmishAirDropFieldTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	UPROPERTY()
	TWeakObjectPtr<ASkirmishEnemyController> M_Controller;

	TWeakObjectPtr<ABuildingExpansion> M_Field;

#if RTS_WITH_MAP_TESTS
	enum class EPhase : uint8
	{
		WaitForField,
		WatchDrops,
		AfterDestroyed
	};

	bool StartScenario();
	void TickWaitForField(double Now);
	void TickWatchDrops(double Now);
	void TickAfterDestroyed(double Now);

	ABuildingExpansion* FindStandingField() const;
	UAirDropFieldComponent* GetFieldComponent() const;
	void SampleAircraft();
	void SampleLandedUnits();
	// Owned units left idle on the pad longer than the clear time plus a margin.
	int32 CountUnitsStuckOnPad(double Now);
	void DestroyField();
	int32 CountLiveFieldAirDrops() const;
	void Finish(bool bPassed, const TCHAR* Reason);

	EPhase M_Phase = EPhase::WaitForField;
	double M_FirstTickTime = 0.0;
	double M_ScenarioStartTime = 0.0;
	double M_PhaseStartTime = 0.0;
	double M_NextStatusTime = 0.0;
	bool bM_Finished = false;

	FVector M_BaseAnchor = FVector::ZeroVector;
	FVector M_PadCentre = FVector::ZeroVector;
	FRotator M_PadRotation = FRotator::ZeroRotator;
	float M_PadHalfExtent = 1050.f;

	int32 M_MaxAircraftAtOnce = 0;
	// Drop aircraft are spawned without an owning player and share classes with other drops, so a field drop's
	// aircraft are the ones that fly over its pad while that drop is in flight.
	int32 M_WatchedDropNumber = 0;
	bool bM_DropWindowOpen = false;
	TSet<TWeakObjectPtr<AActor>> M_DropWindowAircraft;
	// Aircraft already alive when the drop started (other drops' planes, which spawn on the same enemy edge).
	TSet<TWeakObjectPtr<AActor>> M_AircraftBeforeDrop;
	int32 M_DropsWithOneAircraft = 0;
	int32 M_MaxSquadsNearPad = 0;
	int32 M_MaxTanksNearPad = 0;
	int32 M_DropsWhenDestroyed = INDEX_NONE;
	int32 M_UnitsMovedOffPad = 0;
	TMap<TWeakObjectPtr<AActor>, double> M_IdleOnPadSince;
	int32 M_MaxStuckOnPad = 0;
#endif
};
