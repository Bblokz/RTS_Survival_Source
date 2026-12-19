#include "CoopSupplyCoordinator.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopCosts.h"
#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"

#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/SupplyPoints/SupplyPointCraneComponent.h"
#include "RTS_Survival/SupplyPoints/SupplyTruckComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

FCoopBayLook FCoopSupplyCoordinator::Capture(TFunctionRef<uint64(ATankMaster*)> Identify) const
{
	FCoopBayLook Row;
	auto* Point = M_Point.Get();
	if (not Point)
	{
		return Row;
	}
	Row.Generation = M_Queue.Generation;
	Row.Holder = Point->GetOwningPlayer();
	Row.Lease = M_Queue.Lease;
	Row.Phase = Point->GetSupplyPointState();
	Row.Deadline = M_Deadline;
	Row.ProgressOwner = Point->M_CaptureState.ProgressPlayer;
	Row.Capturer = Point->M_NetCapturer;
	Row.Fraction = uint16(FMath::RoundToInt(Point->M_CaptureState.Progress * MAX_uint16));
	Row.Rate = FMath::RoundToInt(Point->M_NetFlagRate * 1000000.f);
	Row.Stamp = Clock ? Clock() : 0;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(M_Runs); ++Index)
	{
		const auto& Run = M_Runs[Index];
		const auto* Truck = Run.Truck.Get();
		if (Truck && IsValid(Truck->GetTruck()))
		{
			auto& Look = Row.Trucks[Index];
			Look.Trip = Run.Trip;
			Look.Phase = Truck->GetSupplyTruckState();
			Look.bLoaded = Run.bLoaded;
			Look.Actor = Identify(Truck->GetTruck());
		}
	}
	return Row;
}

bool FCoopSupplyCoordinator::Readback(FCoopBayLook& Out, const ARTSNetStateChannel& Stream) const
{
	const auto* Point = M_Point.Get();
	if (not Point || not Point->bM_NetSupplyPointClient)
	{
		return false;
	}
	// The progress anchor and deadline persist independently of interpolated flag position.
	Out = M_Applied;
	Out.Holder = Point->GetOwningPlayer();
	Out.Phase = Point->GetSupplyPointState();
	Out.ProgressOwner = Point->M_CaptureState.ProgressPlayer;
	Out.Capturer = Point->M_NetCapturer;
	Out.Rate = FMath::RoundToInt(Point->M_NetFlagRate * 1000000.f);
	for (auto& Look : Out.Trucks)
	{
		if (not Look.Trip)
		{
			continue;
		}
		const FRTSNetAddress Key{Look.Actor >> 2, ERTSNetAddressKind(Look.Actor & 3)};
		auto* Actor = Cast<ATankMaster>(Stream.OrderActor(Key));
		const auto* Truck = IsValid(Actor) ? Actor->FindComponentByClass<USupplyTruckComponent>() : nullptr;
		if (not IsValid(Truck))
		{
			return false;
		}
		Look.Phase = Truck->GetSupplyTruckState();
	}
	return true;
}

bool FCoopSupplyCoordinator::Apply(const FCoopBayLook& Row, const int64 Now,
	TFunctionRef<ATankMaster*(uint64)> Resolve)
{
	RTS_COOP_COST(Supply);
	auto* Point = M_Point.Get();
	if (not Point || not Point->bM_NetSupplyPointClient || Row.Holder != Point->GetOwningPlayer()
		|| Row.Generation < M_Applied.Generation || Row.Lease > 2)
	{
		return false;
	}
	ATankMaster* Actors[2] = {};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Actors); ++Index)
	{
		const auto& Look = Row.Trucks[Index];
		if (not Look.Trip)
		{
			continue;
		}
		Actors[Index] = Resolve(Look.Actor);
		if (not IsValid(Actors[Index]))
		{
			return false;
		}
	}
	const auto Previous = M_Applied;
	M_Applied = Row;
	constexpr float RateScale = 1000000.f;
	constexpr float Second = 1000.f;
	const float Delay = FMath::Max(0.f, float(Now - Row.Stamp) / Second);
	Point->M_NetCapturer = Row.Capturer;
	Point->M_NetFlagRate = Row.Rate / RateScale;
	Point->M_CaptureState.ProgressPlayer = Row.ProgressOwner;
	Point->M_CaptureState.Progress = FMath::Clamp(float(Row.Fraction) / MAX_uint16 + Delay * Point->M_NetFlagRate, 0.f, 1.f);
	Point->M_CaptureState.ShownProgress = Point->M_CaptureState.Progress;
	Point->ApplyFlagFaction();
	Point->ApplyShownFlagProgress();
	Point->UpdateCaptureProgressBar(Row.Rate && Point->IsFriendlyCapture(Row.Capturer));
	Point->SetActorTickEnabled(Row.Rate != 0);
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Actors); ++Index)
	{
		if (IsValid(Actors[Index]) && M_Point.Get())
		{
			ApplyTruck(*Actors[Index], Row.Trucks[Index], Previous.Trucks[Index]);
			const bool bWasLoading = Previous.Phase == ESupplyPointState::LoadingTruck
				&& Previous.Lease == Index + 1 && Previous.Trucks[Index].Trip == Row.Trucks[Index].Trip;
			if (IsValid(Actors[Index]) && M_Point.Get() && not bWasLoading && Row.Trucks[Index].bLoaded && Previous.Trucks[Index].Trip != Row.Trucks[Index].Trip)
			{
				RestoreCargo(*Actors[Index]);
			}
		}
	}
	if (Row.Phase != Previous.Phase || Row.Generation != Previous.Generation || Row.Deadline != Previous.Deadline)
	{
		const float Remaining = FMath::Max(0.f, float(Row.Deadline - Now) / 1000.f);
		ApplyPhase(Previous, Remaining, Row.Lease ? Actors[Row.Lease - 1] : nullptr);
	}
	return true;
}

void FCoopSupplyCoordinator::ApplyTruck(ATankMaster& Actor, const FCoopTruckLook& Look,
	const FCoopTruckLook& Previous) const
{
	auto* Truck = Actor.FindComponentByClass<USupplyTruckComponent>();
	if (not Truck)
	{
		Truck = NewObject<USupplyTruckComponent>(&Actor);
		Truck->RegisterComponent();
	}
	if (not IsValid(Truck) || not M_Point.Get())
	{
		return;
	}
	Truck->M_SupplyTruckState = Look.Phase;
	if (Look.bLoaded && (Previous.Trip != Look.Trip || not Previous.bLoaded))
	{
		Truck->M_Cargo = M_Point->SupplyPointSettings.SuppliesPerTrip;
		Truck->OnCargoLoadedBP.Broadcast(Truck->M_Cargo);
	}
}

void FCoopSupplyCoordinator::ApplyPhase(const FCoopBayLook& Previous, const float Remaining, ATankMaster* Actor)
{
	auto* Point = M_Point.Get();
	if (not Point)
	{
		return;
	}
	Point->StopProgressBar();
	Point->SetSupplyPointState(M_Applied.Phase);
	Point->M_ParkedTruck.Reset();
	if (Previous.Phase == ESupplyPointState::LoadingTruck && Previous.Lease)
	{
		const auto& Before = Previous.Trucks[Previous.Lease - 1];
		const auto& After = M_Applied.Trucks[Previous.Lease - 1];
		const bool bLoaded = Before.Trip == After.Trip && After.bLoaded;
		Point->BP_OnTruckLoadingFinished(bLoaded);
		Point->OnTruckLoadingFinishedNative.Broadcast(bLoaded);
	}
	if (M_Applied.Phase == ESupplyPointState::PreparingSupplies)
	{
		Point->BP_OnSuppliesPreparing(Remaining);
		const float Duration = Point->SupplyPointSettings.SuppliesReadyTime;
		Point->OnSuppliesPreparingNative.Broadcast(Duration);
		if (auto* Crane = Point->FindComponentByClass<USupplyPointCraneComponent>())
		{
			Crane->TickStockFill(FMath::Max(0.f, Duration - Remaining));
		}
		Point->StartProgressBar(Remaining, NSLOCTEXT("SupplyPoint", "PreparingSupplies", "Supplies"));
	}
	if (M_Applied.Phase == ESupplyPointState::SuppliesReady)
	{
		Point->BP_OnSuppliesReady();
		Point->OnSuppliesReadyNative.Broadcast();
	}
	if (M_Applied.Phase == ESupplyPointState::LoadingTruck && IsValid(Actor))
	{
		Point->M_ParkedTruck = Actor->FindComponentByClass<USupplyTruckComponent>();
		Point->BP_OnTruckLoadingStarted(Actor, Remaining, Point->SupplyPointSettings.SuppliesPerTrip);
		const float Duration = Point->SupplyPointSettings.TruckLoadingTime;
		Point->OnTruckLoadingStartedNative.Broadcast(Actor, Duration, Point->SupplyPointSettings.SuppliesPerTrip);
		if (auto* Crane = Point->FindComponentByClass<USupplyPointCraneComponent>())
		{
			Crane->TickCraneCycle(FMath::Max(0.f, Duration - Remaining));
		}
		Point->StartProgressBar(Remaining, NSLOCTEXT("SupplyPoint", "LoadingTruck", "Loading"));
	}
}


namespace CoopCargo
{
	// A restored load has no crane animation. Attach it directly without advancing the crane.
	void Attach(ATankMaster& Actor, const FSupplyCraneResourceSetup* Setup, const float Yaw)
	{
		if (not Setup || not IsValid(Setup->LoadMesh) || Setup->TruckCargoSlotName.IsNone())
		{
			return;
		}
		TInlineComponentArray<USceneComponent*> Slots(&Actor);
		for (auto* Slot : Slots)
		{
			if (not IsValid(Slot) || Slot->GetFName() != Setup->TruckCargoSlotName)
			{
				continue;
			}
			auto* Load = NewObject<UStaticMeshComponent>(&Actor);
			Load->SetStaticMesh(Setup->LoadMesh);
			Load->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Load->SetupAttachment(Slot);
			Load->SetRelativeRotation(FRotator(0.f, Yaw, 0.f));
			Load->RegisterComponent();
			return;
		}
	}
}

void FCoopSupplyCoordinator::RestoreCargo(ATankMaster& Actor) const
{
	auto* Point = M_Point.Get();
	auto* Crane = Point ? Point->FindComponentByClass<USupplyPointCraneComponent>() : nullptr;
	if (not Crane)
	{
		return;
	}
	const auto Cargo = Point->SupplyPointSettings.SuppliesPerTrip;
	for (const auto Resource : {ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal,
		ERTSResourceType::Resource_VehicleParts})
	{
		if (Cargo.GetAmount(Resource) > 0 && IsValid(Crane) && IsValid(&Actor))
		{
			CoopCargo::Attach(Actor, Crane->ResourceSetups.Find(Resource), Crane->CraneSettings.LoadYawInBed);
		}
	}
}
