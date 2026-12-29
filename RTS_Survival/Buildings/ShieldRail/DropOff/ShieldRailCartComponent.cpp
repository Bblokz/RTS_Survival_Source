// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailCartComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/HarvestCart/ShieldRailHarvestCartSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/HarvestCart/ShieldRailWheelArm.h"
#include "RTS_Survival/Buildings/ShieldRail/HarvestCart/ShieldRailWheelStation.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailCar.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTrafficComponent.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/GameState/GameResourceManager/GameResourceManager.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"
#include "ShieldRailCartStation.h"
#include "ShieldRailCraneYardComponent.h"
#include "ShieldRailCraneYardStation.h"
#include "ShieldRailDropOffLayout.h"
#include "ShieldRailDropOffSettings.h"
#include "ShieldRailStock.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailCarts, Log, All);

namespace ShieldRailCartPrivate
{
	constexpr float ThinkSeconds = 0.25f;
	constexpr double SamePlace = 200.0;
	// Of the deployed HQ truck from the middle of its platform.
	constexpr double HeadquartersReach = 2500.0;
	constexpr double StopDistance = 2500.0;
	// Jams and passing bays take a while; cut track never ends.
	constexpr double LongestStand = 45.0;
	// A cart that cannot get to its stop works where it is.
	constexpr double StandBeforeStop = 8.0;
	constexpr double RetrySeconds = 20.0;
	// A harvester that says it comes but does not keeps a half full cart no longer than this.
	constexpr double LongestWaitForHarvester = 60.0;
	constexpr double YardPatience = 4.0;
	// The store of the HQ takes less than a full cart: it stays in the hall this long at most while room comes free.
	constexpr double LongestInHall = 16.0;
	// Between the places of two carts of which one digs: they fit behind each other.
	constexpr double DigDistance = 1500.0;
	// Others get this long to drive past before the wheel comes out again.
	constexpr double SecondsForOthers = 6.0;
	constexpr double LongClear = 1000.0;
	const FVector NavExtent(120.0, 120.0, 300.0);
	constexpr ERTSResourceType Carried[] = {ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal};

	const UShieldRailDropOffSettings& GetSettings()
	{
		return *GetDefault<UShieldRailDropOffSettings>();
	}

	TArray<FShieldRailOre> MakeOre(const TArray<ACPPResourceMaster*>& Fields)
	{
		TArray<FShieldRailOre> Ore;
		for (const ACPPResourceMaster* Field : Fields)
		{
			Ore.Add({Field->GetActorLocation(), Field->GetResourceComponent()->GetTotalAmount()});
		}
		return Ore;
	}
}

AShieldRailBase* UShieldRailCartComponent::GetBase() const
{
	return Cast<AShieldRailBase>(GetOwner());
}

UShieldRailTrafficComponent* UShieldRailCartComponent::GetTraffic() const
{
	const AShieldRailBase* Base = GetBase();
	return IsValid(Base) ? Base->GetTraffic() : nullptr;
}

void UShieldRailCartComponent::BeginPlay()
{
	Super::BeginPlay();
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		GetWorld()->GetTimerManager().SetTimer(
			M_ThinkTimer, this, &UShieldRailCartComponent::Think, ShieldRailCartPrivate::ThinkSeconds, true);
	}
}

void UShieldRailCartComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(GetWorld()))
	{
		GetWorld()->GetTimerManager().ClearTimer(M_ThinkTimer);
	}
	Super::EndPlay(EndPlayReason);
}

int32 UShieldRailCartComponent::GetCartLimit() const
{
	return ShieldRailCartPrivate::GetSettings().LargestCartCount;
}

int32 UShieldRailCartComponent::GetAmountOnCarts(const ERTSResourceType Resource) const
{
	int32 Amount = 0;
	for (const FShieldRailCart& Cart : M_Carts)
	{
		Amount += Cart.Station.IsValid() ? Cart.Station->GetCargo().GetAmount(Resource) : 0;
	}
	return Amount;
}

int32 UShieldRailCartComponent::GetWheelCartLimit()
{
	return GetDefault<UShieldRailHarvestCartSettings>()->LargestCartCount;
}

int32 UShieldRailCartComponent::CountCarts(const bool bAreDigging) const
{
	int32 Count = 0;
	for (const FShieldRailCart& Cart : M_Carts)
	{
		Count += Cart.bIsDigging == bAreDigging ? 1 : 0;
	}
	return Count;
}

AShieldRailCar* UShieldRailCartComponent::AddCart()
{
	return GetCartCount() < GetCartLimit() ? AddCartOfKind(false) : nullptr;
}

AShieldRailCar* UShieldRailCartComponent::AddWheelCart()
{
	return GetWheelCartCount() < GetWheelCartLimit() ? AddCartOfKind(true) : nullptr;
}

AShieldRailCar* UShieldRailCartComponent::AddCartOfKind(const bool bIsDigging)
{
	const UShieldRailDropOffSettings& Settings = ShieldRailCartPrivate::GetSettings();
	const UShieldRailHarvestCartSettings& WheelSettings = *GetDefault<UShieldRailHarvestCartSettings>();
	UShieldRailTrafficComponent* Traffic = GetTraffic();
	if (not IsValid(Traffic))
	{
		return nullptr;
	}
	AShieldRailCar* Car = Traffic->AddCart(bIsDigging ? WheelSettings.Car : Settings.CartCar);
	if (not IsValid(Car) || not IsValid(Car->GetTurret()))
	{
		return nullptr;
	}
	if (bIsDigging)
	{
		Traffic->LetGoAside(*Car);
	}
	// The turret is the unit: it has the owner that a drop-off needs.
	AStandaloneTurret* Turret = Car->GetTurret();
	UShieldRailStock* Stock = NewObject<UShieldRailStock>(Turret, TEXT("CartResourceDropOff"));
	Stock->StartInTransit();
	Stock->RegisterComponent();
	Turret->AddInstanceComponent(Stock);
	Stock->SetIsDropOffActive(false);
	const TMap<ERTSResourceType, int32> Capacity = {
		{ERTSResourceType::Resource_Radixite,
		 bIsDigging ? WheelSettings.HopperLoad : Settings.RadixiteLoad * FShieldRailCartCargo::BinCount},
		{ERTSResourceType::Resource_Metal, bIsDigging ? 0 : Settings.MetalLoad * FShieldRailCartCargo::BinCount}
	};
	Stock->InitResourceDropOff(Capacity, Car->GetChassis(), TEXT("DropOff"));
	const int32 Player = GetBase()->GetOwningPlayer();
	AShieldRailCartStation* Station = bIsDigging
		                                  ? AShieldRailWheelStation::SpawnWheel(*Car, *Stock, Player)
		                                  : AShieldRailCartStation::SpawnStation(*Car, *Stock, Player);
	if (not IsValid(Station))
	{
		Car->Destroy();
		return nullptr;
	}
	FShieldRailCart& Cart = M_Carts.AddDefaulted_GetRef();
	Cart.Car = Car;
	Cart.Stock = Stock;
	Cart.bIsDigging = bIsDigging;
	Cart.Station = Station;
	Cart.LastLocation = Car->GetActorLocation();
	DriveToStop(Cart);
	return Car;
}

bool UShieldRailCartComponent::OrderStop(const AShieldRailCar& Car, const FVector& Place)
{
	FShieldRailCart* Cart = M_Carts.FindByPredicate([&Car](const FShieldRailCart& Other) { return Other.Car == &Car; });
	const UShieldRailTrafficComponent* Traffic = GetTraffic();
	const TOptional<FVector> Stop = IsValid(Traffic) ? Traffic->FindPlaceOnTrack(Place) : TOptional<FVector>();
	if (Cart == nullptr || not Stop.IsSet())
	{
		return false;
	}
	Cart->Stop = Stop.GetValue();
	Cart->bHasStop = true;
	Cart->bIsStopOrdered = true;
	Cart->bHasDugAtStop = false;
	if (Cart->Step == EShieldRailCartStep::ToStop)
	{
		DriveToStop(*Cart);
	}
	return true;
}

void UShieldRailCartComponent::Think()
{
	if (not IsValid(GetTraffic()))
	{
		return;
	}
	M_Carts.RemoveAll([this](FShieldRailCart& Cart) { return HandleLoss(Cart); });
	for (FShieldRailCart& Cart : M_Carts)
	{
		const FVector Here = Cart.Car->GetActorLocation();
		const bool bHasMoved = FVector::Dist2D(Here, Cart.LastLocation) > 5.0;
		// One that made way is not stuck: otherwise it would give up as soon as the track is free for it.
		const bool bIsFine = bHasMoved || GetTraffic()->GetIsMakingWay(*Cart.Car);
		Cart.StandingSeconds = bIsFine ? 0.0 : Cart.StandingSeconds + ShieldRailCartPrivate::ThinkSeconds;
		Cart.StepSeconds += ShieldRailCartPrivate::ThinkSeconds;
		Cart.LastLocation = Here;
		ThinkStep(Cart);
	}
}

void UShieldRailCartComponent::ThinkStep(FShieldRailCart& Cart)
{
	switch (Cart.Step)
	{
	case EShieldRailCartStep::ToStop:
		ThinkUnderWay(Cart, EShieldRailCartStep::AtStop);
		return;
	case EShieldRailCartStep::AtStop:
		ThinkAtStop(Cart);
		return;
	case EShieldRailCartStep::ToYard:
		ThinkUnderWay(Cart, EShieldRailCartStep::AtYard);
		return;
	case EShieldRailCartStep::AtYard:
		ThinkAtYard(Cart);
		return;
	case EShieldRailCartStep::ToHQ:
		ThinkUnderWay(Cart, EShieldRailCartStep::AtHQ);
		return;
	case EShieldRailCartStep::AtHQ:
		ThinkAtHQ(Cart);
	}
}

void UShieldRailCartComponent::SetStep(FShieldRailCart& Cart, const EShieldRailCartStep Step)
{
	const bool bIsAtStop = Step == EShieldRailCartStep::AtStop;
	const bool bIsBusy = Step == EShieldRailCartStep::AtYard || Step == EShieldRailCartStep::AtHQ;
	Cart.Step = Step;
	Cart.StepSeconds = 0.0;
	Cart.StandingSeconds = 0.0;
	Cart.ClearSeconds = ShieldRailCartPrivate::LongClear;
	Cart.Stock->SetIsDropOffActive(bIsAtStop && not Cart.bIsDigging);
	GetTraffic()->SetIsBusy(*Cart.Car, bIsBusy);
	UE_LOG(LogShieldRailCarts, Log, TEXT("SHIELD_RAIL_CART player=%d cart=%s step=%s radixite=%d metal=%d at=%s"),
	       GetBase()->GetOwningPlayer(), *Cart.Car->GetName(),
	       *StaticEnum<EShieldRailCartStep>()->GetNameStringByValue(static_cast<int64>(Step)),
	       Cart.Station->GetCargo().GetAmount(ERTSResourceType::Resource_Radixite),
	       Cart.Station->GetCargo().GetAmount(ERTSResourceType::Resource_Metal),
	       *Cart.Car->GetActorLocation().ToCompactString());
}

void UShieldRailCartComponent::DriveToStop(FShieldRailCart& Cart)
{
	if (not Cart.bIsStopOrdered)
	{
		const TOptional<FVector> Stop = Cart.bIsDigging ? FindDigStop(Cart) : FindStop(Cart);
		Cart.bHasStop |= Stop.IsSet();
		Cart.Stop = Stop.Get(Cart.Stop);
	}
	Cart.LastTry = Cart.Stop;
	SetStep(Cart, EShieldRailCartStep::ToStop);
	GetTraffic()->DriveCart(*Cart.Car, Cart.bHasStop ? Cart.Stop : Cart.Car->GetActorLocation());
}

void UShieldRailCartComponent::ThinkUnderWay(FShieldRailCart& Cart, const EShieldRailCartStep Arrival)
{
	using namespace ShieldRailCartPrivate;
	if (GetTraffic()->GetHasArrived(*Cart.Car))
	{
		SetStep(Cart, Arrival);
		return;
	}
	const bool bIsToStop = Cart.Step == EShieldRailCartStep::ToStop;
	const bool bIsLost = Cart.StandingSeconds > StandBeforeStop && not Cart.Car->GetIsDriving() &&
		not GetTraffic()->GetIsMakingWay(*Cart.Car) && not GetTraffic()->GetIsInHall(*Cart.Car);
	if (bIsToStop && bIsLost)
	{
		// Cut off from its stop: harvesters can come to it here.
		SetStep(Cart, EShieldRailCartStep::AtStop);
		return;
	}
	const bool bIsYardLost = Cart.Step == EShieldRailCartStep::ToYard &&
		(not Cart.Yard.IsValid() || not Cart.Yard->GetCartStop().IsSet());
	if (not bIsToStop && (bIsYardLost || Cart.StandingSeconds > LongestStand))
	{
		DriveToStop(Cart);
	}
}

void UShieldRailCartComponent::ThinkAtStop(FShieldRailCart& Cart)
{
	using namespace ShieldRailCartPrivate;
	if (AShieldRailWheelStation* Wheel = Cast<AShieldRailWheelStation>(Cart.Station.Get()))
	{
		ThinkAtDig(Cart, *Wheel);
		return;
	}
	const AShieldRailCartStation& Station = *Cart.Station;
	const bool bCanLeave = not Station.GetHasHarvester() && Station.GetIsAtRest();
	GetTraffic()->SetIsBusy(*Cart.Car, not bCanLeave);
	// Another car may have to pass: harvesters wait until it is back.
	const bool bIsAway = Cart.Car->GetIsDriving() || GetTraffic()->GetIsMakingWay(*Cart.Car);
	Cart.Stock->SetIsDropOffActive(not bIsAway);
	if (not bCanLeave || bIsAway)
	{
		return;
	}
	UShieldRailCraneYardComponent* Yard = nullptr;
	if (ShieldRailCartRules::GetIsReadyToLeave(MakeView(Cart, Yard)) && TryDeliver(Cart))
	{
		return;
	}
	const bool bIsElsewhere = Cart.bHasStop && FVector::Dist2D(Cart.Car->GetActorLocation(), Cart.Stop) > SamePlace;
	const bool bHasNoStop = not Cart.bHasStop && Station.GetCargo().GetIsEmpty();
	// At once for a new order; after a failed try it waits a while before the next one.
	const bool bIsNewOrder = bIsElsewhere && FVector::Dist2D(Cart.LastTry, Cart.Stop) > SamePlace;
	if (bIsNewOrder || ((bIsElsewhere || bHasNoStop) && Cart.StepSeconds > RetrySeconds))
	{
		DriveToStop(Cart);
	}
}

void UShieldRailCartComponent::ThinkAtDig(FShieldRailCart& Cart, AShieldRailWheelStation& Wheel)
{
	using namespace ShieldRailCartPrivate;
	const bool bIsStowed = Wheel.GetIsAtRest();
	if (Cart.Car->GetIsDriving() || GetTraffic()->GetIsMakingWay(*Cart.Car))
	{
		// It lets another car by, and comes back.
		GetTraffic()->SetIsBusy(*Cart.Car, not bIsStowed);
		return;
	}
	Cart.ClearSeconds = GetTraffic()->GetIsHoldingUpOthers(*Cart.Car) ? 0.0 : Cart.ClearSeconds + ThinkSeconds;
	const bool bIsClear = Cart.ClearSeconds > SecondsForOthers;
	const bool bIsFull = Wheel.GetCargo().GetRoom(ERTSResourceType::Resource_Radixite) <= 0;
	const bool bIsElsewhere = Cart.bHasStop && FVector::Dist2D(Cart.Car->GetActorLocation(), Cart.Stop) > SamePlace;
	const bool bIsNewOrder = bIsElsewhere && FVector::Dist2D(Cart.LastTry, Cart.Stop) > SamePlace;
	ACPPResourceMaster* Field = nullptr;
	const bool bHasOre = not bIsFull && not bIsNewOrder && GetHasOreInReach(Cart, Wheel, Field);
	const bool bDigs = bHasOre && bIsClear;
	Wheel.SetField(bDigs ? Field : nullptr);
	Cart.bHasDugAtStop |= bDigs && not bIsElsewhere;
	// The boom has to be in before it drives, and before others may push it along.
	GetTraffic()->SetIsBusy(*Cart.Car, bDigs || not bIsStowed);
	if (bHasOre || not bIsStowed)
	{
		return;
	}
	if (bIsNewOrder || (bIsElsewhere && Cart.StepSeconds > RetrySeconds))
	{
		DriveToStop(Cart);
		return;
	}
	LeaveDig(Cart);
}

void UShieldRailCartComponent::LeaveDig(FShieldRailCart& Cart)
{
	using namespace ShieldRailCartPrivate;
	const FShieldRailCartCargo& Cargo = Cart.Station->GetCargo();
	if (Cargo.GetRoom(ERTSResourceType::Resource_Radixite) <= 0)
	{
		// Without room anywhere it waits here.
		TryDeliver(Cart);
		return;
	}
	// One that was sent where nothing ever lay stands there on purpose.
	const bool bIsParked = Cart.bIsStopOrdered && not Cart.bHasDugAtStop;
	if (bIsParked || Cart.StepSeconds < ThinkSeconds * 2.0)
	{
		return;
	}
	Cart.bIsStopOrdered = false;
	const TOptional<FVector> Next = FindDigStop(Cart);
	if (Next.IsSet() && FVector::Dist2D(Next.GetValue(), Cart.Car->GetActorLocation()) > SamePlace)
	{
		DriveToStop(Cart);
		return;
	}
	if (Cargo.GetIsEmpty() || not TryDeliver(Cart))
	{
		// Nothing to do: a new field or new track may come.
		Cart.StepSeconds = -RetrySeconds;
	}
}

bool UShieldRailCartComponent::GetHasOreInReach(
	const FShieldRailCart& Cart, AShieldRailWheelStation& Wheel, ACPPResourceMaster*& OutField) const
{
	OutField = Wheel.GetField();
	if (IsValid(OutField))
	{
		return true;
	}
	const TArray<ACPPResourceMaster*> Fields = FindRadixite();
	const FTransform Place(Cart.Car->GetActorRotation(), Cart.Car->GetActorLocation());
	const int32 Index = ShieldRailWheelRules::FindOre(Place, ShieldRailCartPrivate::MakeOre(Fields));
	OutField = Fields.IsValidIndex(Index) ? Fields[Index] : nullptr;
	return IsValid(OutField);
}

TArray<ACPPResourceMaster*> UShieldRailCartComponent::FindRadixite() const
{
	TArray<ACPPResourceMaster*> Fields;
	for (TActorIterator<ACPPResourceMaster> Field(GetWorld()); Field; ++Field)
	{
		const UResourceComponent* Resource = Field->GetResourceComponent();
		if (IsValid(Resource) && Resource->StillContainsResources() &&
			Resource->GetResourceType() == ERTSResourceType::Resource_Radixite)
		{
			Fields.Add(*Field);
		}
	}
	return Fields;
}

bool UShieldRailCartComponent::GetHasOreAtTrack() const
{
	const UShieldRailTrafficComponent* Traffic = GetTraffic();
	return IsValid(Traffic) && ShieldRailWheelRules::FindBestPlace(
		Traffic->GetCartPlaces(), ShieldRailCartPrivate::MakeOre(FindRadixite()), 1, FVector::ZeroVector) != INDEX_NONE;
}

TArray<FShieldRailOre> UShieldRailCartComponent::FindOre() const
{
	return ShieldRailCartPrivate::MakeOre(FindRadixite());
}

TOptional<FVector> UShieldRailCartComponent::FindDigStop(const FShieldRailCart& Cart) const
{
	using namespace ShieldRailCartPrivate;
	TArray<FTransform> Places = GetTraffic()->GetCartPlaces();
	Places.RemoveAll([this, &Cart](const FTransform& Place)
	{
		return M_Carts.ContainsByPredicate([&Cart, &Place](const FShieldRailCart& Other)
		{
			return &Other != &Cart && Other.bHasStop && FVector::Dist2D(Other.Stop, Place.GetLocation()) < DigDistance;
		});
	});
	const TArray<FShieldRailOre> Ore = MakeOre(FindRadixite());
	const int32 Room = FMath::Max(1, Cart.Station->GetCargo().GetRoom(ERTSResourceType::Resource_Radixite));
	while (not Places.IsEmpty())
	{
		const int32 Best = ShieldRailWheelRules::FindBestPlace(Places, Ore, Room, Cart.Car->GetActorLocation());
		if (Best == INDEX_NONE)
		{
			break;
		}
		if (GetTraffic()->GetHasWay(*Cart.Car, Places[Best].GetLocation()))
		{
			return Places[Best].GetLocation();
		}
		Places.RemoveAt(Best);
	}
	return {};
}

FShieldRailCartView UShieldRailCartComponent::MakeView(
	const FShieldRailCart& Cart, UShieldRailCraneYardComponent*& OutYard) const
{
	const AShieldRailCartStation& Station = *Cart.Station;
	FShieldRailCartView View;
	View.Cargo = &Station.GetCargo();
	View.bIsHarvesterAtCart = Station.GetHasHarvester();
	View.SecondsSinceLastLoad = Station.GetSecondsSinceLastLoad();
	View.LongestWait = ShieldRailCartPrivate::GetSettings().LongestWaitSeconds;
	View.bIsHarvesterComing = Station.GetIsHarvesterComing() &&
		View.SecondsSinceLastLoad < ShieldRailCartPrivate::LongestWaitForHarvester;
	OutYard = FindYard(Cart);
	View.CraneYardRoom = IsValid(OutYard) ? OutYard->GetRoom() : 0;
	const UResourceDropOff* Headquarters = GetTraffic()->GetCanEnterHall(*Cart.Car) ? FindHeadquartersStock() : nullptr;
	if (IsValid(Headquarters))
	{
		View.HeadquartersRadixiteRoom = Headquarters->GetDropOffCapacity(ERTSResourceType::Resource_Radixite);
		View.HeadquartersMetalRoom = Headquarters->GetDropOffCapacity(ERTSResourceType::Resource_Metal);
	}
	return View;
}

bool UShieldRailCartComponent::TryDeliver(FShieldRailCart& Cart)
{
	UShieldRailCraneYardComponent* Yard = nullptr;
	switch (ShieldRailCartRules::FindGoalOfLoad(MakeView(Cart, Yard)))
	{
	case EShieldRailCartGoal::CraneYard:
		Cart.Yard = Yard;
		SetStep(Cart, EShieldRailCartStep::ToYard);
		GetTraffic()->DriveCart(*Cart.Car, Yard->GetCartStop()->Location);
		return true;
	case EShieldRailCartGoal::Headquarters:
		SetStep(Cart, EShieldRailCartStep::ToHQ);
		GetTraffic()->DriveCartIntoHall(*Cart.Car);
		return true;
	default:
		return false;
	}
}

void UShieldRailCartComponent::ThinkAtYard(FShieldRailCart& Cart)
{
	using namespace ShieldRailCartPrivate;
	const UShieldRailCraneYardComponent* Yard = Cart.Yard.Get();
	AShieldRailCraneYardStation* Crane = IsValid(Yard) ? Yard->GetStation() : nullptr;
	if (IsValid(Crane))
	{
		Crane->SetCart(Cart.Station.Get());
		const bool bHasWork = Cart.Station->GetCargo().GetAmount(ERTSResourceType::Resource_Radixite) > 0 &&
			Yard->GetRoom() > 0;
		Cart.StepSeconds = bHasWork || not Crane->GetIsCartFree() ? 0.0 : Cart.StepSeconds;
		// With the rest it waits a moment: what is spent makes room.
		const bool bIsDone = Cart.Station->GetCargo().GetIsEmpty() || Cart.StepSeconds > YardPatience;
		if (bHasWork || not Crane->GetIsCartFree() || not bIsDone)
		{
			return;
		}
		Crane->SetCart(nullptr);
	}
	Cart.Yard.Reset();
	++M_DeliveryCount;
	if (not TryDeliver(Cart))
	{
		DriveToStop(Cart);
	}
}

void UShieldRailCartComponent::ThinkAtHQ(FShieldRailCart& Cart)
{
	if (Cart.StepSeconds < ShieldRailCartPrivate::GetSettings().EmptySecondsAtHQ)
	{
		return;
	}
	int32 Given = 0;
	if (UResourceDropOff* Headquarters = FindHeadquartersStock())
	{
		for (int32 Bin = 0; Bin < FShieldRailCartCargo::BinCount; ++Bin)
		{
			const FShieldRailCartLoad Load = Cart.Station->GetCargo().Bins[Bin];
			const int32 Fits = FMath::Min(Load.Amount, Headquarters->GetDropOffCapacity(Load.Resource));
			if (Fits <= 0)
			{
				continue;
			}
			const int32 Taken = Cart.Station->TakeOut(Bin, Fits);
			const int32 Left = Headquarters->DropOffResourcesFromCrane(
				Load.Resource, Taken, Cart.Car->GetActorLocation() + FVector(0.0, 0.0, 500.0));
			Cart.Station->PutBack(Load.Resource, Left);
			Given += Taken - Left;
		}
	}
	const double EmptySeconds = ShieldRailCartPrivate::GetSettings().EmptySecondsAtHQ;
	if (Given > 0)
	{
		Cart.StepSeconds = EmptySeconds;
	}
	// With the rest it waits a moment: what is spent makes room.
	const bool bHasPatience = Cart.StepSeconds < EmptySeconds + ShieldRailCartPrivate::YardPatience &&
		Cart.StandingSeconds < ShieldRailCartPrivate::LongestInHall && not GetTraffic()->GetIsHoldingUpOthers(*Cart.Car);
	if (not Cart.Station->GetCargo().GetIsEmpty() && bHasPatience)
	{
		return;
	}
	++M_DeliveryCount;
	DriveToStop(Cart);
}

UShieldRailCraneYardComponent* UShieldRailCartComponent::FindYard(const FShieldRailCart& Cart) const
{
	UShieldRailCraneYardComponent* Best = nullptr;
	double BestDistance = UE_DOUBLE_BIG_NUMBER;
	for (const FShieldRailTenant& Tenant : GetBase()->GetTenants())
	{
		const AActor* Building = Tenant.Building.Get();
		UShieldRailCraneYardComponent* Yard =
			IsValid(Building) ? Building->FindComponentByClass<UShieldRailCraneYardComponent>() : nullptr;
		const bool bIsTaken = M_Carts.ContainsByPredicate([&Cart, Yard](const FShieldRailCart& Other)
		{
			return &Other != &Cart && Other.Yard == Yard;
		});
		if (not IsValid(Yard) || bIsTaken || not Yard->GetCartStop().IsSet() || Yard->GetRoom() <= 0)
		{
			continue;
		}
		const FVector Place = Yard->GetCartStop()->Location;
		const double Distance = FVector::Dist2D(Place, Cart.Car->GetActorLocation());
		if (Distance < BestDistance && GetTraffic()->GetHasWay(*Cart.Car, Place))
		{
			Best = Yard;
			BestDistance = Distance;
		}
	}
	return Best;
}

UResourceDropOff* UShieldRailCartComponent::FindHeadquartersStock() const
{
	const FShieldRailPlatform* HQ = GetBase()->GetState().FindHQ();
	const ACPPGameState* GameState = GetWorld()->GetGameState<ACPPGameState>();
	const UGameResourceManager* Resources = IsValid(GameState) ? GameState->GetGameResourceManager() : nullptr;
	if (HQ == nullptr || GetBase()->GetState().GetIsHQLost() || not IsValid(Resources))
	{
		return nullptr;
	}
	const int8 Player = static_cast<int8>(GetBase()->GetOwningPlayer());
	for (const TWeakObjectPtr<UResourceDropOff>& DropOff : Resources->GetCopyOfResourceDropOffsOfPlayer(Player))
	{
		const ANomadicVehicle* Truck = DropOff.IsValid() ? Cast<ANomadicVehicle>(DropOff->GetOwner()) : nullptr;
		if (IsValid(Truck) && DropOff->GetIsDropOffActive() && FVector2D::Distance(
			FVector2D(Truck->GetActorLocation()), HQ->Region.Centre) < ShieldRailCartPrivate::HeadquartersReach)
		{
			return DropOff.Get();
		}
	}
	return nullptr;
}

bool UShieldRailCartComponent::GetHasRoomForHarvester(const FTransform& Place) const
{
	using namespace ShieldRailCartLayout;
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (not IsValid(Navigation))
	{
		return false;
	}
	for (const double Side : {1.0, -1.0})
	{
		// Where it stops, and the way it comes and leaves.
		bool bIsFree = true;
		for (const double Along : {ApproachDistance, ApproachDistance * 0.5, 0.0, -ApproachDistance * 0.6})
		{
			FNavLocation OnMesh;
			const FVector Point = Place.TransformPositionNoScale(FVector(PickAlong + Along * Side, PickAcross * Side, 0.0));
			bIsFree &= Navigation->ProjectPointToNavigation(Point, OnMesh, ShieldRailCartPrivate::NavExtent);
		}
		if (bIsFree)
		{
			return true;
		}
	}
	return false;
}

TOptional<FVector> UShieldRailCartComponent::FindStop(const FShieldRailCart& Cart) const
{
	TArray<FVector> Ore;
	for (TActorIterator<ACPPResourceMaster> Field(GetWorld()); Field; ++Field)
	{
		const UResourceComponent* Resource = Field->GetResourceComponent();
		const bool bIsOre = IsValid(Resource) && Resource->StillContainsResources() &&
			(Resource->GetResourceType() == ERTSResourceType::Resource_Radixite ||
				Resource->GetResourceType() == ERTSResourceType::Resource_Metal);
		if (bIsOre)
		{
			Ore.Add(Field->GetActorLocation());
		}
	}
	TArray<TPair<double, FTransform>> Places;
	for (const FTransform& Place : GetTraffic()->GetCartPlaces())
	{
		const FVector Location = Place.GetLocation();
		const bool bIsTaken = M_Carts.ContainsByPredicate([&Cart, &Location](const FShieldRailCart& Other)
		{
			return &Other != &Cart && Other.bHasStop &&
				FVector::Dist2D(Other.Stop, Location) < ShieldRailCartPrivate::StopDistance;
		});
		if (bIsTaken)
		{
			continue;
		}
		double Nearest = UE_DOUBLE_BIG_NUMBER;
		for (const FVector& Field : Ore)
		{
			Nearest = FMath::Min(Nearest, FVector::Dist2D(Field, Location));
		}
		Places.Add({Nearest, Place});
	}
	Places.Sort([](const TPair<double, FTransform>& Left, const TPair<double, FTransform>& Right)
	{
		return Left.Key < Right.Key;
	});
	const TPair<double, FTransform>* Best = Places.FindByPredicate([this](const TPair<double, FTransform>& Place)
	{
		return GetHasRoomForHarvester(Place.Value);
	});
	return Best == nullptr ? TOptional<FVector>() : TOptional<FVector>(Best->Value.GetLocation());
}

bool UShieldRailCartComponent::HandleLoss(FShieldRailCart& Cart) const
{
	const bool bIsAlive = Cart.Car.IsValid() && Cart.Car->GetIsAlive() && Cart.Stock.IsValid();
	if (bIsAlive && Cart.Station.IsValid())
	{
		return false;
	}
	if (Cart.Stock.IsValid())
	{
		Cart.Stock->SetIsDropOffActive(false);
	}
	if (AShieldRailCartStation* Station = Cart.Station.Get())
	{
		DropLoad(Cart);
		Station->Destroy();
	}
	if (bIsAlive)
	{
		// Without its grab it is of no use.
		Cart.Car->Destroy();
	}
	UE_LOG(LogShieldRailCarts, Log, TEXT("SHIELD_RAIL_CART_LOST player=%d"), GetBase()->GetOwningPlayer());
	return true;
}

void UShieldRailCartComponent::DropLoad(const FShieldRailCart& Cart) const
{
	// Next to the track, one on each side.
	const FTransform Place(Cart.Station->GetActorRotation(), Cart.Station->GetActorLocation());
	for (int32 Bin = 0; Bin < FShieldRailCartCargo::BinCount; ++Bin)
	{
		const FShieldRailCartLoad& Load = Cart.Station->GetCargo().Bins[Bin];
		if (not Load.GetIsEmpty())
		{
			const double Side = Bin == 0 ? 1.0 : -1.0;
			const FVector Beside(ShieldRailCartLayout::BinCentres[Bin], ShieldRailCartLayout::PickAcross * Side, 0.0);
			UHarvester::SpawnPack(*GetWorld(), Load.Resource, Load.Amount, Place.TransformPositionNoScale(Beside));
		}
	}
}
