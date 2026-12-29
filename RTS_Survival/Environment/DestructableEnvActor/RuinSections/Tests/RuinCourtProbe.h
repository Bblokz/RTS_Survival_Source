// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"

#include "RuinCourtProbe.generated.h"

class ATankMaster;

/** @brief Carries the host's court samples and the selected drive to the returning guest in a map test. */
UCLASS(NotBlueprintable, Transient)
class ARuinCourtProbeLink : public AActor
{
	GENERATED_BODY()

public:
	ARuinCourtProbeLink();

	UFUNCTION(Client, Reliable)
	void ClientLogCourtSample(const TArray<FString>& Lines);

	UFUNCTION(Client, Reliable)
	void ClientPrepareDrive(uint64 TankId, const FVector& Place, const FVector& Goal);
};

/**
 * @brief A guest that has come back sends one vehicle through a gap into a court that opened earlier in the match.
 * Runs with -RTSRuinFallLeaves=<n>. The host checks each gap and sends its samples to the guest.
 * The guest waits to see the selected tank on the street and submits a normal move order to the checked goal.
 */
UCLASS()
class URuinCourtProbe : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	friend class ARuinCourtProbeLink;

	/** @return Seconds that host and guest play together since the last return; negative before that. */
	double GetSecondsBack(float DeltaTime);
	TArray<ATankMaster*> FindGuestTanks() const;
	void StepHost();
	ARuinCourtProbeLink* GetOrCreateGuestLink();
	void InspectCourts(ATankMaster* Tank, ARuinCourtProbeLink* GuestLink);
	bool PlaceTank(ATankMaster& Tank, const FVector& Street, const FVector& Inward);
	void WatchDrive();
	void StepGuest();
	void PrepareGuestDrive(uint64 TankId, const FVector& Place, const FVector& Goal);
	void SendOrder(ATankMaster& Tank);

	TWeakObjectPtr<ARuinCourtProbeLink> M_GuestLink;
	TWeakObjectPtr<ATankMaster> M_Tank;
	TArray<FBox> M_Blocks;
	FVector M_Goal = FVector::ZeroVector;
	uint64 M_ExpectedTankId = 0;
	FVector M_ExpectedPlace = FVector::ZeroVector;
	double M_SecondsBack = -1.;
	double M_StepAt = 0.;
	double M_NextLine = 0.;
	// Host: the vehicle stands before the gap. Guest: the order is sent.
	bool bM_HasActed = false;
	bool bM_IsDone = false;
};
