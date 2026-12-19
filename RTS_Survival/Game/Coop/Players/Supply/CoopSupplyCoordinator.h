#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/SupplyPoints/SupplyPointTypes.h"

class ASupplyPoint;
class USupplyTruckComponent;
class ATankMaster;

struct FCoopSupplyQueue
{
	static constexpr uint8 Humans = 3;
	uint32 Generation = 0;
	uint8 Next = 0;
	uint8 Loaded = 0;
	uint8 Lease = 0;
	bool bRepeat = false;
	bool bCommitted = false;

	static uint8 Bit(uint8 Owner);
	static uint8 Representative(uint8 Present, uint8 Progress);
	void Capture(uint8 Owner, bool bRepeating);
	uint8 Select(uint8 Available, uint8 Busy) const;
	bool Commit(uint32 Epoch, uint8 Owner);
};

struct FCoopTruckRun
{
	TWeakObjectPtr<USupplyTruckComponent> Truck;
	uint32 Generation = 0;
	uint32 Trip = 0;
	bool bLoaded = false;
	bool bDelivered = false;
	bool bCancelled = false;
	bool Credit(uint32 Id);
};

struct FCoopTruckLook
{
	bool operator==(const FCoopTruckLook&) const = default;
	uint32 Trip = 0;
	uint64 Actor = 0;
	ESupplyTruckState Phase = ESupplyTruckState::Idle;
	bool bLoaded = false;
};

struct FCoopBayLook
{
	bool operator==(const FCoopBayLook&) const = default;
	uint32 Generation = 0;
	uint8 Holder = 0;
	uint8 Lease = 0;
	ESupplyPointState Phase = ESupplyPointState::Inactive;
	int64 Deadline = 0;
	uint8 ProgressOwner = 0;
	uint8 Capturer = 0;
	uint16 Fraction = 0;
	int32 Rate = 0;
	int64 Stamp = 0;
	FCoopTruckLook Trucks[2];
};

/** @brief Install once on the crane. Keep loaded trips across a change of side and across S7. */
class FCoopSupplyCoordinator : public TSharedFromThis<FCoopSupplyCoordinator>
{
public:
	static TSharedPtr<FCoopSupplyCoordinator> Bind(ASupplyPoint& Point);
	void OwnerChanged();
	bool Park(USupplyTruckComponent* Truck);
	void Left(const USupplyTruckComponent* Truck);
	bool Deliver(USupplyTruckComponent& Truck, uint32 Trip, const FVector& Location);
	USupplyTruckComponent* Occupant() const;
	TFunction<void(uint32, uint8)> SupplyCapture;
	TFunction<int64()> Clock;
	/** @brief Drive only from the host play step, with availability separate from permanent death.
	 * @param Alive Seats that have not lost their HQ.
	 * @param Deployed Seats accepting dispatch.
	 */
	void Step(uint8 Alive, uint8 Deployed);
	FCoopBayLook Capture(TFunctionRef<uint64(ATankMaster*)> Identify) const;
	bool Readback(FCoopBayLook& Out, const class ARTSNetStateChannel& Stream) const;
	/** @brief Rebuild persistent crane and cargo looks even with events disabled.
	 * @param Row Ordered world facet after map owner.
	 * @param Now Applied simulation stamp.
	 * @param Resolve M1 actor lookup.
	 * @return False defers an unresolved dependency.
	 */
	bool Apply(const FCoopBayLook& Row, int64 Now, TFunctionRef<ATankMaster*(uint64)> Resolve);
private:
	TWeakObjectPtr<ASupplyPoint> M_Point;
	FCoopSupplyQueue M_Queue;
	FCoopTruckRun M_Runs[2];
	FCoopBayLook M_Applied;
	uint32 M_LastTrip = 0;
	int64 M_Dispatch = 0;
	int64 M_Deadline = 0;
	uint8 M_Alive = FCoopSupplyQueue::Humans;
	bool bM_Busy = false;
	bool bM_Prepare = false;
	void RestoreCargo(ATankMaster& Actor) const;
	void ApplyTruck(ATankMaster& Actor, const FCoopTruckLook& Look, const FCoopTruckLook& Previous) const;
	void ApplyPhase(const FCoopBayLook& Previous, float Remaining, ATankMaster* Actor);
	bool Current(uint32 Generation) const;
	void Advance(uint8 Deployed);
	void Dispatch(uint8 Owner);
	void Prepare();
	void BeginLoad();
	void FinishLoad();
	void CancelLoad();
	void Maintain(uint8 Owner);
	void Exit(uint8 Owner);
	void Ended(USupplyTruckComponent* Truck, bool bDelivered, uint8 Owner, uint32 Trip);
	bool Credit(uint8 Owner, FSupplyTruckCargo Cargo, const FVector& Location) const;
};
