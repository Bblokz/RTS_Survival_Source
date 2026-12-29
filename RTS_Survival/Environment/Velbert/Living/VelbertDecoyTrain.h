// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Missions/Velbert/State/VelbertStateful.h"
#include "VelbertLivingTypes.h"
#include "VelbertDecoyTrain.generated.h"

class UAudioComponent;
class UBoxComponent;
class UNiagaraComponent;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;

/** One vehicle of the train. */
USTRUCT(BlueprintType)
struct FVelbertTrainCar
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Train")
	TObjectPtr<UStaticMesh> Mesh;

	// The same vehicle broken; empty = the whole one lies there.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Train")
	TObjectPtr<UStaticMesh> WreckMesh;

	// Middle of the vehicle behind the middle of the engine, along the track.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Train")
	float DistanceBehind = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Train")
	float AxleDistance = 160.f;

	// Where it lies after the derailment, seen from its place on the rails (X forward, Y right).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Train")
	FTransform WreckOffset;
};

USTRUCT(BlueprintType)
struct FVelbertTrainSpeeds
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Train")
	float Running = 330.f;

	// Nobody brakes any more: the lie has fallen and the train burns.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Train")
	float Runaway = 950.f;

	// Seconds in which most of a change of speed is done.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Train")
	float EaseSeconds = 2.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Train")
	float BrakeSeconds = 0.7f;
};

/** A stretch of driving with one wish for the speed; where the train is follows from the clock alone. */
struct FVelbertTrainLeg
{
	double StartTime = 0.0;
	double StartDistance = 0.0;
	double StartSpeed = 0.0;
	double WantedSpeed = 0.0;
	double EaseSeconds = 1.0;

	double GetSpeed(double Now) const;
	double GetDistance(double Now) const;
};

/**
 * @brief The little train that drives round and round to make a fake steelworks look busy. State 0 still, 1 running,
 * 2 derailed, always at the same place of its ring. Drawn every frame only while its lie can be in the picture; its place
 * follows from the clock, so nothing has to run while nobody looks.
 * @note It has no collision and never touches the navigation, except the box round the wreck.
 */
UCLASS()
class RTS_SURVIVAL_API AVelbertDecoyTrain : public AActor, public IVelbertStateful
{
	GENERATED_BODY()

public:
	static constexpr int32 CarCount = 5;

	AVelbertDecoyTrain();

	virtual void SetVelbertState_Implementation(int32 State, bool bInstant) override;
	virtual int32 GetVelbertState_Implementation() const override { return M_State; }
	virtual void Tick(float DeltaSeconds) override;

	/** @brief Twice a second from the subsystem. @param bIsWatched Whether the ring can be in the picture. */
	void Beat(bool bIsWatched, const FVector& Ear);

	UFUNCTION(BlueprintPure, Category = "Velbert Train")
	float GetDistanceOnRing() const;

	UFUNCTION(BlueprintPure, Category = "Velbert Train")
	bool GetIsWrecked() const { return bM_IsWrecked; }

	UFUNCTION(BlueprintPure, Category = "Velbert Train")
	FTransform GetCarTransform(int32 Index) const;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	// The middle of the rails, rail top, closed, in the space of this actor.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Train")
	TArray<FVector> RingPoints;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Train")
	TArray<FVelbertTrainCar> CarSetups;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Train")
	FVelbertTrainSpeeds Speeds;

	// Distance along the ring from its first point.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Train")
	float StartDistance = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Train")
	float DerailDistance = 12000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Train")
	float HearDistance = 4500.f;

	// The wreck burns this long. Shown at once, it is out already.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Train", meta = (ClampMin = "0.1"))
	float BurnDownSeconds = 45.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Velbert Train")
	TObjectPtr<USoundBase> DerailSound;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert Train")
	TArray<TObjectPtr<UStaticMeshComponent>> Cars;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert Train")
	TObjectPtr<UAudioComponent> RollingSound;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert Train")
	TObjectPtr<UAudioComponent> WreckSound;

	// Smoke of the stack, on while it runs.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert Train")
	TObjectPtr<UNiagaraComponent> StackSmoke;

	// Flames on the second wagon, on while it runs away and as a wreck.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert Train")
	TObjectPtr<UNiagaraComponent> Fire;

	// Units walk and drive round the wreck.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert Train")
	TObjectPtr<UBoxComponent> WreckNavBlock;

private:
	void ApplyState(int32 OldState, bool bInstant);
	void ShowWhole();
	void Derail(bool bInstant);
	void OnBurntOut();
	void WantSpeed(double Speed, double EaseSeconds);
	void RestLeg(double Distance);
	void PlaceOnRails();
	void PlaceAsWreck(double Share);
	void UpdateTicking();
	void UpdateSounds(const FVector& Ear);
	void BrakeForVehicles();
	bool GetIsVehicleAhead(double Direction) const;
	void MeasureRing();

	double GetNow() const;
	/** @return Point of the ring in the space of this actor. */
	FVector GetRingPoint(double Distance) const;
	FTransform GetPlaceOnRails(const FVelbertTrainCar& Car, double EngineDistance) const;
	FTransform GetWreckPlace(const FVelbertTrainCar& Car) const;

	// Length of the ring up to each point; one more entry than there are points.
	TArray<double> M_LengthUpTo;
	FVelbertTrainLeg M_Leg;
	FVelbertLivingMotion M_CarMotions[CarCount];
	int32 M_State = 0;
	// Distance at which the running-away train leaves the rails, counted on beyond a full round.
	double M_WreckAtDistance = 0.0;
	double M_DerailTime = 0.0;
	double M_BlockedSince = 0.0;
	double M_Direction = 1.0;
	FTimerHandle M_BurnTimer;
	bool bM_IsBlocked = false;
	bool bM_IsWrecked = false;
	bool bM_IsBurntOut = false;
	bool bM_IsWatched = false;
	bool bM_HasBegun = false;
};
