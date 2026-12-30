// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDContactVehicle.h"
#include "PDLatcher.generated.h"

class UPDGrabShapes;

/** What the Latcher and its prey are doing; the host decides, guests follow by the deployed part and the attachment. */
enum class EPDLatch : uint8
{
	OnGround,
	// From the crouch until it lands on the vehicle.
	Leaping,
	Riding,
	// Jumping back to the ground.
	LettingGo
};

/**
 * @brief The Latcher: leaps on a hostile vehicle, hooks its legs round the hull and works its sting into the roof. The
 * vehicle keeps its owner and its guns but drives slower. Others can shoot it off; it lets go when it gets another order
 * and when the vehicle is lost. Soldiers and buildings, and a vehicle that already carries one, it stabs from the ground.
 * @note Setup in Blueprint: as APDContactVehicle, and GrabShapes.
 */
UCLASS()
class RTS_SURVIVAL_API APDLatcher : public APDContactVehicle
{
	GENERATED_BODY()

public:
	APDLatcher(const FObjectInitializer& ObjectInitializer);

	virtual void Tick(float DeltaSeconds) override;
	virtual float GetFootMarkCm() const override;

	EPDLatch GetLatch() const { return M_Latch; }
	/** @return The vehicle it leaps on or rides; null on the ground. */
	ATankMaster* GetPrey() const { return M_Prey.Get(); }

	/** @brief Host: for abilities; lets go of its prey and jumps off. Does nothing unless it leaps or rides. */
	void ThrowOff() { LetGo(false); }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual FPDHull GetHull() const override;
	virtual FPDContact GetContact() const override;
	virtual void SetupWeapons(int32 OwningPlayer) override;
	virtual void UnitDies(const ERTSDeathType DeathType) override;
	virtual void PlayDeathPose(const FVector& Push) override;
	virtual bool GetMayTurnToTarget() override;
	virtual bool GetNeedsPoseNow() const override;
	virtual void OnCommandExecutionStarting(EAbilityID AbilityStarting) override;

	// Outlines of the vehicles for its claws. Only here so that a packaged game contains it; the legs load it themselves.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<UPDGrabShapes> GrabShapes;

private:
	EPDLatch M_Latch = EPDLatch::OnGround;

	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_Prey;

	float M_SecondsInLatch = 0.f;
	// Below 0 it may leap; after letting go or a leap that found no hold it waits.
	float M_SecondsToLeap = 0.f;
	float M_SecondsToPreyCheck = 0.f;
	float M_SecondsToHurt = 0.f;
	// Seconds that the sting was fully in the roof since the last damage.
	float M_StingSeconds = 0.f;
	float M_LastStingDepth = 0.f;

	/** @return Whether it can leap on this one instead of stabbing it from the ground, from however far. */
	bool GetIsPrey(const AActor& Target) const;
	bool GetIsPreyAlive() const;
	TOptional<bool> AnswerIsInReach(const AActor& Target) const;

	void SetLatch(EPDLatch NewLatch);
	void TickOnGround(float DeltaSeconds);
	void TickLeaping();
	void TickRiding(float DeltaSeconds);
	void TickLettingGo();
	void StartLeap(ATankMaster& Prey);
	void LetGo(bool bDead);
	void HurtPrey(float DeltaSeconds);

	/** Guest: brings the leap and the hold that the host reports on the screen. */
	void TickGuest(float DeltaSeconds);
	ATankMaster* FindPreyOfHost() const;
	void PlayStingSound();
};
