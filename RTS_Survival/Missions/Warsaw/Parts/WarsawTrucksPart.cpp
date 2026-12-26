// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawTrucksPart.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "RTS_Survival/Enemy/Convoy/SurrenderingCargoTruck/SurrenderingCargoTruck.h"
#include "RTS_Survival/Environment/Warsaw/Death/WarsawDeathSubsystem.h"
#include "RTS_Survival/Environment/Warsaw/Death/WarsawTruckWay.h"
#include "RTS_Survival/Environment/WarsawPockets/WarsawPocketYard.h"
#include "RTS_Survival/Missions/Warsaw/Data/WarsawData.h"
#include "RTS_Survival/Missions/Warsaw/Director/WarsawDirector.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawSitesPart.h"
#include "RTS_Survival/Missions/Warsaw/Trucks/WarsawGrainTruck.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

namespace WarsawTrucksPrivate
{
	constexpr EWarsawPocket AllPockets[] = {EWarsawPocket::Brewery, EWarsawPocket::Power, EWarsawPocket::OldTown};
	const FName DeliveryTag = TEXT("Delivery");
	constexpr double LiftCm = 60.0;
	constexpr float BloomCheckSeconds = 1.f;
	constexpr double WaitSpacingCm = 900.0;

	FName GetPointOf(const EWarsawPocket Pocket)
	{
		switch (Pocket)
		{
		case EWarsawPocket::Brewery: return TEXT("pocket_brewery");
		case EWarsawPocket::Power: return TEXT("pocket_power");
		default: return TEXT("pocket_oldtown");
		}
	}
}

void UWarsawTrucksPart::Register(AWarsawGrainTruck& Truck)
{
	AWarsawDirector* const Director = GetDirector();
	const bool bIsKnown = M_Trucks.ContainsByPredicate([&Truck](const FWarsawTruck& Row) { return Row.Truck == &Truck; });
	if (not Director || bIsKnown)
	{
		return;
	}
	Director->EditRules().NoteGrainTruckCaptured();
	FWarsawTruck& Row = M_Trucks.AddDefaulted_GetRef();
	Row.Truck = &Truck;
	Row.Number = ++M_TrucksSoFar;
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW truck captured %s number=%d"), *Truck.GetName(), Row.Number);
	SendTo(Row, GetDefaultPocket());
}

EWarsawPocket UWarsawTrucksPart::FindLiving(const EWarsawPocket Wanted) const
{
	const FWarsawState& State = GetDirector()->GetState();
	if (Wanted != EWarsawPocket::None && State.GetPocket(Wanted).GetIsAlive())
	{
		return Wanted;
	}
	EWarsawPocket Hungriest = EWarsawPocket::None;
	for (const EWarsawPocket Pocket : WarsawTrucksPrivate::AllPockets)
	{
		const bool bIsAlive = State.GetPocket(Pocket).GetIsAlive();
		const bool bIsHungrier = Hungriest == EWarsawPocket::None
			|| State.GetPocket(Pocket).Food < State.GetPocket(Hungriest).Food;
		Hungriest = bIsAlive && bIsHungrier ? Pocket : Hungriest;
	}
	return Hungriest;
}

EWarsawPocket UWarsawTrucksPart::GetDefaultPocket() const
{
	return GetDirector() ? FindLiving(M_LastChoice) : EWarsawPocket::None;
}

void UWarsawTrucksPart::Redirect(const int32 TruckNumber, const EWarsawPocket Pocket)
{
	FWarsawTruck* const Row =
		M_Trucks.FindByPredicate([TruckNumber](const FWarsawTruck& Each) { return Each.Number == TruckNumber; });
	if (Row == nullptr || Pocket == EWarsawPocket::None || not GetDirector()->GetState().GetPocket(Pocket).GetIsAlive())
	{
		return;
	}
	M_LastChoice = Pocket;
	if (Row->Pocket != Pocket)
	{
		SendTo(*Row, Pocket);
	}
}

int32 UWarsawTrucksPart::CountUnderway(const EWarsawPocket Pocket) const
{
	int32 Count = 0;
	for (const FWarsawTruck& Row : M_Trucks)
	{
		Count += Row.Pocket == Pocket ? 1 : 0;
	}
	return Count;
}

void UWarsawTrucksPart::SendTo(FWarsawTruck& Row, const EWarsawPocket Pocket)
{
	Row.Pocket = Pocket;
	Row.State = EWarsawTruckState::Drives;
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW truck %s to %s"), *GetNameSafe(Row.Truck.Get()),
	       *UEnum::GetValueAsString(Pocket));
	Send(Row);
}

void UWarsawTrucksPart::Send(FWarsawTruck& Row)
{
	AWarsawGrainTruck* const Truck = Row.Truck.Get();
	if (not IsValid(Truck))
	{
		return;
	}
	const FWarsawState& State = GetDirector()->GetState();
	if (Row.Pocket == EWarsawPocket::None || not State.GetPocket(Row.Pocket).GetIsAlive())
	{
		Row.Pocket = FindLiving(M_LastChoice);
	}
	if (Row.Pocket == EWarsawPocket::None)
	{
		Truck->Stop();
		return;
	}
	if (not State.GetIsLandingHeld())
	{
		Row.State = EWarsawTruckState::WaitsForLanding;
		Truck->Stop();
		return;
	}
	const bool bIsBlocked = State.GetPocket(Row.Pocket).bIsBlocked;
	Row.State = bIsBlocked ? EWarsawTruckState::WaitsForRoad : EWarsawTruckState::Drives;
	Row.Goal = bIsBlocked ? GetWaitingPoint(Row.Pocket, *Truck) : GetDeliveryPoint(Row.Pocket);
	// In front of a bloom it only learns its new goal; WatchBloom lets it go.
	if (not Row.bWaitsForBloom)
	{
		Truck->DriveTo(Row.Goal);
	}
}

FTransform UWarsawTrucksPart::GetDeliveryPoint(const EWarsawPocket Pocket) const
{
	const AWarsawDirector* const Director = GetDirector();
	const AWarsawPocketYard* const Yard = Cast<AWarsawPocketYard>(
		Director->FindTagged(UWarsawSitesPart::GetPocketTag(Pocket)));
	const TArray<FTransform> Points = Yard ? Yard->GetPoints(WarsawTrucksPrivate::DeliveryTag) : TArray<FTransform>();
	if (not Points.IsEmpty())
	{
		return Points[0];
	}
	FVector Ground = FVector::ZeroVector;
	(void)Director->TryGetGround(WarsawTrucksPrivate::GetPointOf(Pocket), Ground);
	return FTransform(Ground);
}

FTransform UWarsawTrucksPart::GetWaitingPoint(const EWarsawPocket Pocket, const AWarsawGrainTruck& Truck) const
{
	const float Distance = GetDirector()->GetTuning().World.TruckWaitDistance;
	const FVector Goal = GetDeliveryPoint(Pocket).GetLocation();
	const FVector Here = Truck.GetActorLocation();
	if (FVector::Dist2D(Here, Goal) <= Distance)
	{
		return FTransform(Here);
	}
	// On the way it would drive, so it does not turn off its road.
	TArray<FVector> Way;
	if (not WarsawTruckWay::Find(GetWorld(), Here, Goal, Way))
	{
		const FVector Straight = Goal + (Here - Goal).GetSafeNormal2D() * Distance;
		return FTransform(GetDirector()->GetGround(FVector2D(Straight)));
	}
	double Left = Distance;
	for (int32 Index = Way.Num() - 1; Index > 0; --Index)
	{
		const FVector& End = Way[Index];
		const FVector& Start = Way[Index - 1];
		const double Length = FVector::Dist(Start, End);
		if (Length >= Left)
		{
			return FTransform(End + (Start - End).GetSafeNormal() * Left);
		}
		Left -= Length;
	}
	return FTransform(Here);
}

void UWarsawTrucksPart::Match(const FWarsawState& State, const bool bInstant)
{
	for (FWarsawTruck& Row : M_Trucks)
	{
		Send(Row);
	}
}

void UWarsawTrucksPart::WatchBloom(FWarsawTruck& Row, const float Seconds)
{
	const bool bIsOnRoad = Row.State == EWarsawTruckState::Drives || Row.State == EWarsawTruckState::WaitsForRoad;
	const UWarsawDeathSubsystem* const Death = GetWorld()->GetSubsystem<UWarsawDeathSubsystem>();
	Row.UntilBloomCheck -= Seconds;
	if (not bIsOnRoad || not Row.Truck.IsValid() || not IsValid(Death) || Row.UntilBloomCheck > 0.f)
	{
		return;
	}
	Row.UntilBloomCheck = WarsawTrucksPrivate::BloomCheckSeconds;
	// Ripening and drying grain closes the road as well, so nobody asks whether a bloom lives.
	const bool bIsOvergrown = Death->GetIsRoadOvergrown(Row.Truck->GetActorLocation(), Row.Goal.GetLocation());
	if (bIsOvergrown == Row.bWaitsForBloom)
	{
		return;
	}
	Row.bWaitsForBloom = bIsOvergrown;
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW truck %s %s at %s"), *Row.Truck->GetName(),
	       bIsOvergrown ? TEXT("waits for a bloom") : TEXT("drives on, the road is dry"),
	       *Row.Truck->GetActorLocation().ToCompactString());
	if (bIsOvergrown)
	{
		Row.Truck->Stop();
		return;
	}
	Send(Row);
}

void UWarsawTrucksPart::Step(const float Seconds)
{
	TArray<AWarsawGrainTruck*> Arrived;
	for (FWarsawTruck& Row : M_Trucks)
	{
		const bool bWasBlocked = Row.State == EWarsawTruckState::WaitsForRoad;
		const bool bIsBlocked = Row.Pocket != EWarsawPocket::None
			&& GetDirector()->GetState().GetPocket(Row.Pocket).bIsBlocked;
		if (bWasBlocked != bIsBlocked)
		{
			Send(Row);
		}
		WatchBloom(Row, Seconds);
		const bool bIsThere = Row.Truck.IsValid() && Row.Truck->StepDrive(Seconds);
		if (bIsThere && Row.State == EWarsawTruckState::Drives)
		{
			Arrived.Add(Row.Truck.Get());
		}
	}
	for (AWarsawGrainTruck* const Truck : Arrived)
	{
		OnDelivered(*Truck);
	}
}

void UWarsawTrucksPart::OnDelivered(AWarsawGrainTruck& Truck)
{
	const int32 Index = M_Trucks.IndexOfByPredicate([&Truck](const FWarsawTruck& Row) { return Row.Truck == &Truck; });
	if (Index == INDEX_NONE)
	{
		return;
	}
	const EWarsawPocket Pocket = M_Trucks[Index].Pocket;
	M_Trucks.RemoveAt(Index);
	const bool bIsEaten = GetDirector()->EditRules().NoteTruckDelivered(Pocket);
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW truck delivered to %s eaten=%d"), *UEnum::GetValueAsString(Pocket), bIsEaten);
	Truck.Destroy();
}

void UWarsawTrucksPart::OnLost(AWarsawGrainTruck& Truck)
{
	M_Trucks.RemoveAll([&Truck](const FWarsawTruck& Row) { return Row.Truck == &Truck || not Row.Truck.IsValid(); });
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW truck lost %s"), *Truck.GetName());
}

void UWarsawTrucksPart::SpawnTruck(const FVector& Place, const float Yaw, const bool bIsCaptured)
{
	UClass* const Kind = GetDirector()->GetForces().GrainTruck.LoadSynchronous();
	if (not Kind)
	{
		RTSFunctionLibrary::ReportError(TEXT("Warsaw: DA_Warschau_Forces has no grain truck class."));
		return;
	}
	const FTransform Spot(FRotator(0.f, Yaw, 0.f), Place + FVector(0.0, 0.0, WarsawTrucksPrivate::LiftCm));
	constexpr uint8 Harvest = 2;
	ASurrenderingCargoTruck* const Truck = Cast<ASurrenderingCargoTruck>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*GetWorld(), Kind, Spot, Harvest, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn));
	if (not IsValid(Truck))
	{
		RTSFunctionLibrary::ReportError(TEXT("Warsaw: a grain truck did not spawn."));
		return;
	}
	if (not bIsCaptured)
	{
		M_Stranded = Truck;
		return;
	}
	// The unit finishes its own set-up in its first frames.
	FTimerHandle Handle;
	GetWorld()->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(Truck, [Truck]()
	{
		(void)Truck->SurrenderNow();
	}), 1.f, false);
}

void UWarsawTrucksPart::CaptureStranded()
{
	if (M_Stranded.IsValid())
	{
		(void)M_Stranded->SurrenderNow();
	}
}

void UWarsawTrucksPart::ApplyCheckpoint(const FWarsawCheckpoint& Checkpoint)
{
	FVector Base;
	if (Checkpoint.WaitingTrucks <= 0 || not GetDirector()->TryGetGround(Checkpoint.ForcePoint, Base))
	{
		return;
	}
	for (int32 Index = 0; Index < Checkpoint.WaitingTrucks; ++Index)
	{
		const FVector2D Place = FVector2D(Base) + FVector2D(-WarsawTrucksPrivate::WaitSpacingCm * (Index + 1), 0.0);
		constexpr bool bIsCaptured = true;
		SpawnTruck(GetDirector()->GetGround(Place), 0.f, bIsCaptured);
	}
}
