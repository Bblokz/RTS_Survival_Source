#include "CoopSupplyCoordinator.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopCosts.h"

#include "Engine/World.h"
#include "RTS_Survival/Game/Net/Players/RTSOwnerSession.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/SupplyPoints/SupplyPointDeveloperSettings.h"
#include "RTS_Survival/SupplyPoints/SupplyPointSubsystem.h"
#include "RTS_Survival/SupplyPoints/SupplyTruckComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

namespace CoopSupply
{
	constexpr int64 Retry = 5000;
	constexpr uint16 Receipt = 4;
	constexpr int64 Second = 1000;

	int64 Duration(const float Seconds)
	{
		return FMath::Max<int64>(0, FMath::RoundToInt64(Seconds * Second));
	}
}

uint8 FCoopSupplyQueue::Bit(const uint8 Owner)
{
	return Owner == 1 || Owner == 2 ? Owner : 0;
}

uint8 FCoopSupplyQueue::Representative(const uint8 Present, const uint8 Progress)
{
	if ((Present & Humans) == 0)
	{
		return 0;
	}
	return Bit(Progress) ? Progress : (Present & 1 ? 1 : 2);
}

void FCoopSupplyQueue::Capture(const uint8 Owner, const bool bRepeating)
{
	RTS_COOP_COST(Supply);
	++Generation;
	Next = Bit(Owner);
	Lease = Loaded = 0;
	bRepeat = bRepeating;
	bCommitted = false;
}

uint8 FCoopSupplyQueue::Select(const uint8 Available, const uint8 Busy) const
{
	if (Lease || not Next)
	{
		return 0;
	}
	const uint8 Eligible = Available & Humans & (bRepeat ? Humans : ~Loaded);
	// A truck still returning must not forfeit its next turn.
	const uint8 Candidate = Eligible & Next ? Next : (Eligible & (Humans ^ Next));
	return Busy & Candidate ? 0 : Candidate;
}

bool FCoopSupplyQueue::Commit(const uint32 Epoch, const uint8 Owner)
{
	RTS_COOP_COST(Supply);
	if (bCommitted || Epoch != Generation || not Bit(Owner) || Lease != Owner || (Loaded & Owner && not bRepeat))
	{
		return false;
	}
	bCommitted = true;
	Loaded |= Owner;
	Next = Humans ^ Owner;
	return true;
}

bool FCoopTruckRun::Credit(const uint32 Id)
{
	if (not Id || Trip != Id || bDelivered || not bLoaded || bCancelled)
	{
		return false;
	}
	bDelivered = true;
	return true;
}

TSharedPtr<FCoopSupplyCoordinator> FCoopSupplyCoordinator::Bind(ASupplyPoint& Point)
{
	if (not Point.GetSupplyPointSettings().bRunsSupplies || Point.M_CoopBay || Point.GetOwningPlayer())
	{
		return nullptr;
	}
	auto Result = MakeShared<FCoopSupplyCoordinator>();
	Result->M_Point = &Point;
	Point.M_CoopBay = Result;
	return Result;
}

bool FCoopSupplyCoordinator::Current(const uint32 Generation) const
{
	const auto* Point = M_Point.Get();
	return Point && Point->M_CoopBay.Get() == this && M_Queue.Generation == Generation;
}

USupplyTruckComponent* FCoopSupplyCoordinator::Occupant() const
{
	return M_Queue.Lease ? M_Runs[M_Queue.Lease - 1].Truck.Get() : nullptr;
}

void FCoopSupplyCoordinator::OwnerChanged()
{
	auto* Point = M_Point.Get();
	if (not Point || Point->bM_NetSupplyPointClient || not Clock)
	{
		return;
	}
	const uint8 Owner = Point->GetOwningPlayer();
	if (M_Queue.Next && FCoopSupplyQueue::Bit(Owner))
	{
		return;
	}
	M_Queue.Capture(Owner, Point->SupplyPointSettings.bRepeatSupplyRuns);
	const uint32 Epoch = M_Queue.Generation;
	bM_Prepare = M_Queue.Next != 0;
	M_Dispatch = Clock() + CoopSupply::Duration(GetDefault<USupplyPointDeveloperSettings>()->DispatchDelayAfterCapture);
	CancelLoad();
	if (not Current(Epoch))
	{
		return;
	}
	Point->StopProgressBar();
	Point->M_ParkedTruck.Reset();
	Point->SetSupplyPointState(ESupplyPointState::Inactive);
	M_Deadline = 0;
	for (auto& Run : M_Runs)
	{
		if (not Run.bLoaded && Run.Truck.Get() && not Run.bCancelled)
		{
			Run.bCancelled = true;
			Run.Truck->ReturnToBase();
		}
		if (not Current(Epoch))
		{
			return;
		}
	}
	if (M_Queue.Next && SupplyCapture)
	{
		SupplyCapture(Epoch, Owner);
	}
}

void FCoopSupplyCoordinator::Dispatch(const uint8 Owner)
{
	RTS_COOP_COST(Supply);
	auto* Point = M_Point.Get();
	auto* System = USupplyPointSubsystem::Get(Point);
	FTransform Spawn;
	if (not IsValid(System) || not System->GetSupplyBaseTransform(Owner, Spawn))
	{
		M_Dispatch = Clock() + CoopSupply::Retry;
		return;
	}
	const uint32 Epoch = M_Queue.Generation;
	M_Queue.Lease = Owner;
	M_Queue.bCommitted = false;
	auto* Truck = System->SpawnSupplyTruck(Owner, Spawn);
	if (not Current(Epoch) || not IsValid(Truck) || Truck->GetTruckOwningPlayer() != Owner)
	{
		if (Current(Epoch))
		{
			M_Queue.Lease = 0;
			M_Dispatch = Clock() + CoopSupply::Retry;
		}
		if (IsValid(Truck) && IsValid(Truck->GetOwner()))
		{
			Truck->GetOwner()->Destroy();
		}
		return;
	}
	auto& Run = M_Runs[Owner - 1];
	Run = FCoopTruckRun();
	Run.Generation = Epoch;
	Run.Truck = Truck;
	Run.Trip = ++M_LastTrip;
	Truck->M_CoopTrip = Run.Trip;
	Truck->OnSupplyTruckRunEnded.AddSP(AsShared(), &FCoopSupplyCoordinator::Ended, Owner, Run.Trip);
	Truck->StartSupplyRun(Point);
	if (Current(Epoch) && Occupant() == Truck)
	{
		System->PlaySupplyAnnouncement(ESupplyAnnouncement::SupplyTruckDispatched, Owner);
	}
}

bool FCoopSupplyCoordinator::Park(USupplyTruckComponent* Truck)
{
	auto* Point = M_Point.Get();
	if (not Point || not IsValid(Truck) || Truck != Occupant() || Point->bM_NetSupplyPointClient
		|| Truck->GetTruckOwningPlayer() != M_Queue.Lease || Point->M_ParkedTruck.Get())
	{
		return false;
	}
	Point->M_ParkedTruck = Truck;
	return true;
}

void FCoopSupplyCoordinator::CancelLoad()
{
	auto* Point = M_Point.Get();
	if (not Point || Point->GetSupplyPointState() != ESupplyPointState::LoadingTruck)
	{
		return;
	}
	M_Deadline = 0;
	const uint32 Epoch = M_Queue.Generation;
	Point->SetSupplyPointState(ESupplyPointState::SuppliesReady);
	Point->StopProgressBar();
	Point->BP_OnTruckLoadingFinished(false);
	if (Current(Epoch))
	{
		Point->OnTruckLoadingFinishedNative.Broadcast(false);
	}
}

void FCoopSupplyCoordinator::Left(const USupplyTruckComponent* Truck)
{
	auto* Point = M_Point.Get();
	if (Point && Point->M_ParkedTruck.Get() == Truck)
	{
		Point->M_ParkedTruck.Reset();
		CancelLoad();
	}
}

void FCoopSupplyCoordinator::Exit(const uint8 Owner)
{
	auto* Point = M_Point.Get();
	if (Point && Clock && M_Queue.Lease == Owner)
	{
		M_Queue.Lease = 0;
		M_Dispatch = Clock() + CoopSupply::Duration(Point->SupplyPointSettings.TimeBetweenTrucks);
	}
}

void FCoopSupplyCoordinator::Ended(USupplyTruckComponent* Truck, const bool bDelivered,
	const uint8 Owner, const uint32 Trip)
{
	auto& Run = M_Runs[Owner - 1];
	if (Run.Trip != Trip)
	{
		return;
	}
	const bool bLeased = Run.Generation == M_Queue.Generation && M_Queue.Lease == Owner;
	Run = FCoopTruckRun();
	if (bLeased)
	{
		Exit(Owner);
		Left(Truck);
		CancelLoad();
	}
}

void FCoopSupplyCoordinator::Maintain(const uint8 Owner)
{
	const auto& Run = M_Runs[Owner - 1];
	auto* Truck = Run.Truck.Get();
	if (not Run.Trip)
	{
		return;
	}
	if (not Truck || Truck->GetTruckOwningPlayer() != Owner || not (M_Alive & Owner))
	{
		Ended(Truck, false, Owner, Run.Trip);
		if (IsValid(Truck) && IsValid(Truck->GetOwner()))
		{
			Truck->GetOwner()->Destroy();
		}
		return;
	}
	if (Run.Generation == M_Queue.Generation && Truck->GetSupplyTruckState() == ESupplyTruckState::DrivingToBase)
	{
		Exit(Owner);
	}
}

void FCoopSupplyCoordinator::Prepare()
{
	auto* Point = M_Point.Get();
	bM_Prepare = false;
	const uint32 Epoch = M_Queue.Generation;
	const float Delay = Point->SupplyPointSettings.SuppliesReadyTime;
	M_Deadline = Clock() + CoopSupply::Duration(Delay);
	Point->SetSupplyPointState(ESupplyPointState::PreparingSupplies);
	Point->StartProgressBar(Delay, NSLOCTEXT("SupplyPoint", "PreparingSupplies", "Supplies"));
	Point->BP_OnSuppliesPreparing(Delay);
	if (Current(Epoch))
	{
		Point->OnSuppliesPreparingNative.Broadcast(Delay);
	}
}

void FCoopSupplyCoordinator::BeginLoad()
{
	auto* Point = M_Point.Get();
	auto* Truck = Occupant();
	if (not Truck || Truck != Point->M_ParkedTruck.Get() || not IsValid(Truck->GetTruck()))
	{
		return;
	}
	const uint32 Epoch = M_Queue.Generation;
	const float Delay = Point->SupplyPointSettings.TruckLoadingTime;
	M_Deadline = Clock() + CoopSupply::Duration(Delay);
	Point->SetSupplyPointState(ESupplyPointState::LoadingTruck);
	Point->StartProgressBar(Delay, NSLOCTEXT("SupplyPoint", "LoadingTruck", "Loading"));
	Truck->OnLoadingStarted(Delay);
	if (not Current(Epoch) || Occupant() != Truck || Point->M_ParkedTruck.Get() != Truck)
	{
		return;
	}
	Point->BP_OnTruckLoadingStarted(Truck->GetTruck(), Delay, Point->SupplyPointSettings.SuppliesPerTrip);
	if (Current(Epoch) && Occupant() == Truck && Point->M_ParkedTruck.Get() == Truck)
	{
		Point->OnTruckLoadingStartedNative.Broadcast(Truck->GetTruck(), Delay, Point->SupplyPointSettings.SuppliesPerTrip);
	}
}

void FCoopSupplyCoordinator::FinishLoad()
{
	auto* Point = M_Point.Get();
	auto* Truck = Occupant();
	const uint32 Epoch = M_Queue.Generation;
	if (not Truck || Truck != Point->M_ParkedTruck.Get() || not M_Queue.Commit(Epoch, Truck->GetTruckOwningPlayer()))
	{
		CancelLoad();
		return;
	}
	M_Runs[M_Queue.Lease - 1].bLoaded = true;
	bM_Prepare = M_Queue.bRepeat || (M_Alive & ~M_Queue.Loaded);
	M_Deadline = 0;
	Point->M_ParkedTruck.Reset();
	Point->SetSupplyPointState(ESupplyPointState::Inactive);
	Point->StopProgressBar();
	const auto Cargo = Point->SupplyPointSettings.SuppliesPerTrip;
	// Mark the exit before any UI callback can recall, kill, or replace this truck.
	Truck->M_Cargo = Cargo;
	Truck->SetSupplyTruckState(ESupplyTruckState::DrivingToExit);
	Truck->OnCargoLoadedBP.Broadcast(Cargo);
	if (Current(Epoch) && Occupant() == Truck)
	{
		Truck->OnSupplyTruckLoaded.Broadcast(Truck);
	}
	if (not Current(Epoch))
	{
		return;
	}
	Point->BP_OnTruckLoadingFinished(true);
	if (Current(Epoch))
	{
		Point->OnTruckLoadingFinishedNative.Broadcast(true);
	}
}

void FCoopSupplyCoordinator::Step(const uint8 Alive, const uint8 Deployed)
{
	RTS_COOP_COST(Supply);
	auto* Point = M_Point.Get();
	if (not Point || Point->bM_NetSupplyPointClient || not Clock || bM_Busy)
	{
		return;
	}
	TGuardValue<bool> Guard(bM_Busy, true);
	M_Alive = Alive & FCoopSupplyQueue::Humans;
	Maintain(1);
	Maintain(2);
	if (not M_Point.Get() || not M_Queue.Next)
	{
		return;
	}
	if (not M_Alive || (not M_Queue.bRepeat && not (M_Alive & ~M_Queue.Loaded)))
	{
		bM_Prepare = false;
		M_Deadline = 0;
		Point->StopProgressBar();
		Point->SetSupplyPointState(ESupplyPointState::Inactive);
		return;
	}
	Advance(Deployed);
}

void FCoopSupplyCoordinator::Advance(const uint8 Deployed)
{
	RTS_COOP_COST(Supply);
	auto* Point = M_Point.Get();
	const uint32 Epoch = M_Queue.Generation;
	if (bM_Prepare)
	{
		Prepare();
	}
	if (not Current(Epoch))
	{
		return;
	}
	const uint8 Busy = uint8(M_Runs[0].Trip != 0) | (uint8(M_Runs[1].Trip != 0) << 1);
	const uint8 Owner = M_Queue.Select(Deployed & M_Alive, Busy);
	if (Owner && Clock() >= M_Dispatch)
	{
		Dispatch(Owner);
	}
	if (not Current(Epoch) || Clock() < M_Deadline)
	{
		return;
	}
	if (Point->GetSupplyPointState() == ESupplyPointState::LoadingTruck)
	{
		FinishLoad();
		return;
	}
	if (Point->GetSupplyPointState() == ESupplyPointState::PreparingSupplies)
	{
		M_Deadline = 0;
		Point->StopProgressBar();
		Point->SetSupplyPointState(ESupplyPointState::SuppliesReady);
		Point->BP_OnSuppliesReady();
		if (Current(Epoch))
		{
			Point->OnSuppliesReadyNative.Broadcast();
		}
	}
	if (Current(Epoch) && Point->GetSupplyPointState() == ESupplyPointState::SuppliesReady)
	{
		BeginLoad();
	}
}

bool FCoopSupplyCoordinator::Deliver(USupplyTruckComponent& Truck, const uint32 Trip, const FVector& Location)
{
	RTS_COOP_COST(Supply);
	const uint8 Owner = FCoopSupplyQueue::Bit(Truck.GetTruckOwningPlayer());
	if (not Clock || not Owner || not M_Point.Get() || M_Point->bM_NetSupplyPointClient || not (M_Alive & Owner)
		|| M_Runs[Owner - 1].Truck.Get() != &Truck || not M_Runs[Owner - 1].Credit(Trip))
	{
		return false;
	}
	return Credit(Owner, Truck.GetCargo(), Location);
}

bool FCoopSupplyCoordinator::Credit(const uint8 Owner, const FSupplyTruckCargo Cargo, const FVector& Location) const
{
	auto* System = USupplyPointSubsystem::Get(M_Point.Get());
	auto* Wallet = System ? FRTSPlayerStates::GetResourceManagerOfPlayer(System, Owner) : nullptr;
	if (not System || not IsValid(Wallet))
	{
		return false;
	}
	if (Owner == FRTSMatchSlots::Host)
	{
		System->DeliverCargo(Owner, Cargo, Location);
		return true;
	}
	for (const auto Resource : {ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal,
		ERTSResourceType::Resource_VehicleParts})
	{
		if (not IsValid(Wallet) || not IsValid(System) || not Clock)
		{
			return false;
		}
		const int32 Before = Wallet->GetResourceAmount(Resource);
		Wallet->AddResource(Resource, Cargo.GetAmount(Resource));
		FOwnerNotice Notice;
		Notice.Category = RTSOwnerWire::SupplyCategory;
		Notice.LocalizedKey = CoopSupply::Receipt;
		Notice.First = int32(Resource);
		Notice.Second = Wallet->GetResourceAmount(Resource) - Before;
		Notice.Expiry = Clock() + CoopSupply::Retry;
		if (auto* Session = FRTSOwnerSession::Find(System->GetWorld()))
		{
			Session->QueueNotice(Notice);
		}
	}
	return true;
}
