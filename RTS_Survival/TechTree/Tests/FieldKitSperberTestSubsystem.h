// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "FieldKitSperberTestSubsystem.generated.h"

class ATankMaster;
class UStaticMeshComponent;
enum class ETankSubtype : uint8;

UENUM()
enum class EFieldKitSperberTestPhase : uint8
{
	WaitingForStart,
	WaitingForUnits,
	WaitingForTechMap,
	AfterResearch,
	AfterDeath,
	Finished
};

/** One vehicle of the test: who owns it and whether it should carry the Sperber lamp after the research. */
USTRUCT()
struct FFieldKitSperberVehicleUnderTest
{
	GENERATED_BODY()

	FString Label;
	int32 Player = 1;
	bool bExpectLamp = false;

	UPROPERTY()
	TWeakObjectPtr<ATankMaster> Tank;

	// Vision radius and per-weapon accuracy before the research; the Sperber buff is checked against these.
	float VisionRadiusBefore = -1.f;
	TArray<int32> AccuracyBefore;

	// A tank trained after the research has no own "before": it is compared with this entry (same subtype).
	int32 BaselineEntryIndex = INDEX_NONE;
};

/**
 * @brief -FieldKitSperberValidate on RTS_ToCopySmall: the searchlight truck always shows its beam at the lamp lens;
 * after Tech_FieldKit_SperberNightSight every player Panther D, G and II (one trained later too) carries the lamp on
 * its turret mesh, unstretched, turning with the turret, plus +10% vision radius and +20% accuracy on every weapon;
 * enemy Panthers get neither; a killed Panther's lamp goes with it.
 * Logs RTS_FIELDKIT_SPERBER; not in shipping.
 */
UCLASS()
class UFieldKitSperberTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	EFieldKitSperberTestPhase M_Phase = EFieldKitSperberTestPhase::WaitingForStart;
	float M_PhaseStartSeconds = -1.f;
	int32 M_FailedCheckCount = 0;
	int32 M_PassedCheckCount = 0;
	FVector M_Anchor = FVector::ZeroVector;
	bool bM_RequestedLateTank = false;
	double M_TechMapWaitStartRealSeconds = -1.0;

	UPROPERTY()
	TArray<FFieldKitSperberVehicleUnderTest> M_Vehicles;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_SearchlightTruck;

	// The lamp of the Panther the test kills; it must be gone or hidden once the Panther died.
	UPROPERTY()
	TWeakObjectPtr<UStaticMeshComponent> M_KilledTankLamp;

	void Check(const bool bCondition, const FString& Description, const FString& Details = FString());
	float GetNow() const;
	void EnterPhase(EFieldKitSperberTestPhase NewPhase);
	void Finish();

	void TickWaitingForStart();
	void TickWaitingForUnits();
	void TickWaitingForTechMap();
	void TickAfterResearch();
	void TickAfterDeath();

	void RequestTank(const FString& Label, ETankSubtype Subtype, int32 Player, bool bExpectLamp,
	                 const FVector& Location);
	void SpawnSearchlightTruck();
	void CheckSearchlightBeam();
	void ResearchKit();
	void CheckVehicleLamp(const FFieldKitSperberVehicleUnderTest& Entry, bool bAfterResearch);
	void CheckLampOnTurret(const FString& Details, const UStaticMeshComponent* Lamp);
	void RecordBuffBaseline(FFieldKitSperberVehicleUnderTest& Entry) const;
	void CheckVehicleBuff(const FFieldKitSperberVehicleUnderTest& Entry);
	void CheckBuffedAccuracy(const FString& Details, const TArray<int32>& Before, const TArray<int32>& After,
	                         bool bExpectBuff);
	static float GetVisionRadius(const ATankMaster* Tank);
	static TArray<int32> GetWeaponAccuracies(const ATankMaster* Tank);
	void CheckLampTurnsWithTurret(const FString& Details, UStaticMeshComponent* Lamp);
	void KillFirstPlayerPanther();
	static UStaticMeshComponent* FindLamp(const ATankMaster* Tank);
	static UStaticMeshComponent* FindComponentOnTurrets(const AActor* Vehicle, FName ComponentName);
	bool GetGroundAt(const FVector2D& Location2D, FVector& OutGround) const;
};
