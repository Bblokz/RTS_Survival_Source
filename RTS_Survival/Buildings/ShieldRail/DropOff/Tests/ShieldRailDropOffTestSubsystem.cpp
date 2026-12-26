// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailDropOffTestSubsystem.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "Engine/DamageEvents.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/DropOff/ShieldRailCartComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/DropOff/ShieldRailCartStation.h"
#include "RTS_Survival/Buildings/ShieldRail/DropOff/ShieldRailCraneYardComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/DropOff/ShieldRailCraneYardStation.h"
#include "RTS_Survival/Buildings/ShieldRail/DropOff/ShieldRailStock.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailConstructionComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailPlayerStart.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBuildings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailCar.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTrafficComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTravel.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/Harvester/HarvesterStatus/HarvesterStatus.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailDropOffTest, Log, All);

namespace ShieldRailDropOffTest
{
	constexpr ERTSResourceType Radixite = ERTSResourceType::Resource_Radixite;
	constexpr ERTSResourceType Metal = ERTSResourceType::Resource_Metal;
	const FVector2D Site(16796.0, -15808.0);
	const TCHAR* const HarvesterPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Harvester/Rus_Harvester_T34Breaker.Rus_Harvester_T34Breaker_C");
	constexpr uint8 Player = 1;
	constexpr double StartSeconds = 3.0;
	constexpr double StepLimit = 240.0;
	constexpr int32 LoadOnShotCart = 300;
	constexpr int32 LoadForYard = 400;
}
#endif

bool UShieldRailDropOffTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), TEXT("ShieldRailDropOffValidate"));
#else
	return false;
#endif
}

TStatId UShieldRailDropOffTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UShieldRailDropOffTestSubsystem, STATGROUP_Tickables);
}

void UShieldRailDropOffTestSubsystem::Tick(float DeltaSeconds)
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay() || M_Step == EStep::Done)
	{
		return;
	}
	if (M_StepStart < 0.0)
	{
		M_StepStart = World->GetTimeSeconds();
	}
	StartGame();
	if (GetStepSeconds() > ShieldRailDropOffTest::StepLimit)
	{
		Check(false, FString::Printf(TEXT("step %d ends in time"), static_cast<int32>(M_Step)));
		Finish();
		return;
	}
	CheckNothingIsLost();
	WatchHarvesters();
	switch (M_Step)
	{
	case EStep::Start:
		if (GetStepSeconds() >= ShieldRailDropOffTest::StartSeconds)
		{
			SpawnHeadquarters();
		}
		return;
	case EStep::UnfoldHQ:
		WaitForHeadquarters();
		return;
	case EStep::BuildYard:
		BuildYard();
		return;
	case EStep::BuyCart:
		BuyCart();
		return;
	case EStep::CartToStop:
		WaitAtStop();
		return;
	case EStep::LoadCart:
		WatchLoading();
		return;
	case EStep::Deliver:
		WatchDelivery();
		return;
	case EStep::UseYard:
		WatchYard();
		return;
	case EStep::ShootCart:
		WatchLoss();
		return;
	default:
		return;
	}
#endif
}

#if RTS_WITH_MAP_TESTS
double UShieldRailDropOffTestSubsystem::GetStepSeconds() const
{
	return GetWorld()->GetTimeSeconds() - M_StepStart;
}

void UShieldRailDropOffTestSubsystem::EnterStep(const EStep Step)
{
	UE_LOG(LogShieldRailDropOffTest, Display, TEXT("RTS_SHIELD_RAIL_DROP_OFF step %d ended after %.1f s"),
	       static_cast<int32>(M_Step), GetStepSeconds());
	M_Step = Step;
	M_StepStart = GetWorld()->GetTimeSeconds();
}

void UShieldRailDropOffTestSubsystem::Check(const bool bIsRight, const FString& What)
{
	M_FaultCount += bIsRight ? 0 : 1;
	UE_LOG(LogShieldRailDropOffTest, Display, TEXT("RTS_SHIELD_RAIL_DROP_OFF %s %s"),
	       bIsRight ? TEXT("ok") : TEXT("FAULT"), *What);
}

void UShieldRailDropOffTestSubsystem::StartGame() const
{
	ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	if (not IsValid(Controller))
	{
		return;
	}
	if (UPlayerStartGameControl* Start = Controller->FindComponentByClass<UPlayerStartGameControl>();
		IsValid(Start) && Start->GetIsWaitingForPlayerToStart())
	{
		Start->PlayerStartedGame();
	}
	if (Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
}

AShieldRailBase* UShieldRailDropOffTestSubsystem::GetBase() const
{
	return AShieldRailBase::FindForPlayer(GetWorld(), ShieldRailDropOffTest::Player);
}

UShieldRailCartComponent* UShieldRailDropOffTestSubsystem::GetCarts() const
{
	const AShieldRailBase* Base = GetBase();
	return IsValid(Base) ? Base->GetCarts() : nullptr;
}

UResourceDropOff* UShieldRailDropOffTestSubsystem::GetHeadquartersStock() const
{
	const ANomadicVehicle* Headquarters = M_Headquarters.Get();
	return IsValid(Headquarters) ? Headquarters->GetResourceDropOff() : nullptr;
}

void UShieldRailDropOffTestSubsystem::SpawnHeadquarters()
{
	FVector Ground;
	const bool bHasGround =
		GlobalAbilityHelpers::TryFindGroundLocation(this, FVector(ShieldRailDropOffTest::Site, 0.0), Ground);
	ANomadicVehicle* Headquarters = bHasGround
		                                ? ShieldRailPlayerStart::SpawnHeadquarters(*GetWorld(), Ground)
		                                : nullptr;
	Check(IsValid(Headquarters), TEXT("the HQ truck is there"));
	if (not IsValid(Headquarters))
	{
		Finish();
		return;
	}
	M_Headquarters = Headquarters;
	Headquarters->CreateBuildingAtLocation(Ground, FRotator::ZeroRotator, true);
	EnterStep(EStep::UnfoldHQ);
}

void UShieldRailDropOffTestSubsystem::WaitForHeadquarters()
{
	if (ANomadicVehicle* Headquarters = M_Headquarters.Get())
	{
		// Nothing is drawn, so its animations never end by themselves.
		Headquarters->ShippingTest_ForceFinishConversionToBuilding();
	}
	const AShieldRailBase* Base = GetBase();
	const UResourceDropOff* Stock = GetHeadquartersStock();
	if (IsValid(Base) && Base->GetHasHeadquarters() && IsValid(Stock) && Stock->GetIsDropOffActive())
	{
		EnterStep(EStep::BuildYard);
	}
}

bool UShieldRailDropOffTestSubsystem::TryPlanYard()
{
	AShieldRailBase* Base = GetBase();
	const FShieldRailBuilding* Design = ShieldRailBuildings::Find(EBuildingExpansionType::BTX_RusRailCraneYard);
	const FVector2D Centre(M_Headquarters->GetActorLocation());
	TArray<FVector2D> Places;
	for (const double Distance : {4500.0, 5500.0, 6500.0, 8000.0})
	{
		for (int32 Direction = 0; Direction < 12; ++Direction)
		{
			Places.Add(Centre + FVector2D(Distance, 0.0).GetRotated(Direction * 30.0));
		}
	}
	Base->BeginPlanning({}, {}, Places);
	for (const FVector2D& Place : Places)
	{
		for (const double Yaw : {0.0, 90.0, 180.0, 270.0})
		{
			const FShieldRailBuildingPlan Plan = Base->PlanBuilding(*Design, Place, Yaw);
			ABuildingExpansion* Building = Plan.GetIsAllowed()
				                               ? UShieldRailConstructionComponent::FindOrAdd(*Base)->StartBuilding(Plan)
				                               : nullptr;
			if (IsValid(Building))
			{
				M_Yard = Building->FindComponentByClass<UShieldRailCraneYardComponent>();
				return true;
			}
		}
	}
	return false;
}

void UShieldRailDropOffTestSubsystem::BuildYard()
{
	if (not bM_HasPlannedYard)
	{
		bM_HasPlannedYard = true;
		Check(TryPlanYard(), TEXT("there is a place for a crane yard"));
		Check(M_Yard.IsValid(), TEXT("the building knows that it is a crane yard"));
	}
	if (not M_Yard.IsValid())
	{
		Finish();
		return;
	}
	if (M_Yard->GetCartStop().IsSet() && M_Yard->GetStation() != nullptr)
	{
		UE_LOG(LogShieldRailDropOffTest, Display, TEXT("RTS_SHIELD_RAIL_DROP_OFF the track lies at %.0f, long girder %d"),
		       M_Yard->GetCartStop()->Across, M_Yard->GetCartStop()->bNeedsLongGirder ? 1 : 0);
		EnterStep(EStep::BuyCart);
		return;
	}
	if (GetStepSeconds() > ShieldRailDropOffTest::StepLimit - 5.0)
	{
		Check(M_Yard->GetStation() != nullptr, TEXT("the yard stands with its crane"));
		Check(M_Yard->GetCartStop().IsSet(), TEXT("the crane reaches the track"));
		Finish();
	}
}

void UShieldRailDropOffTestSubsystem::BuyCart()
{
	// The crane car may still be in the hall.
	AShieldRailCar* Car = GetCarts()->AddCart();
	if (IsValid(Car))
	{
		M_Car = Car;
		EnterStep(EStep::CartToStop);
	}
}

void UShieldRailDropOffTestSubsystem::EmptyHeadquarters() const
{
	UResourceDropOff* Stock = GetHeadquartersStock();
	for (const ERTSResourceType Resource : {ShieldRailDropOffTest::Radixite, ShieldRailDropOffTest::Metal})
	{
		const int32 Stored = Stock->GetDropOffAmountStored(Resource);
		if (Stored > 0)
		{
			Stock->RemoveResources(Resource, Stored);
		}
	}
}

void UShieldRailDropOffTestSubsystem::WaitAtStop()
{
	using namespace ShieldRailDropOffTest;
	const TArray<FShieldRailCart>& Carts = GetCarts()->GetCarts();
	if (not bM_HasTestedCrane)
	{
		WatchCranePlace();
		return;
	}
	if (Carts.IsEmpty() || Carts[0].Step != EShieldRailCartStep::AtStop)
	{
		return;
	}
	if (not bM_HasOrderedStop)
	{
		OrderStopFarAway();
		return;
	}
	// The list in which harvesters look for a store is renewed now and then only.
	constexpr double SecondsToBeKnown = 12.0;
	if (FVector::Dist2D(M_Car->GetActorLocation(), M_OrderedStop) > 300.0 || Carts[0].StepSeconds < SecondsToBeKnown)
	{
		return;
	}
	if (M_PassTry < 2)
	{
		PassCrane();
		return;
	}
	EmptyHeadquarters();
	Check(Carts[0].Stock->GetIsDropOffActive(), TEXT("harvesters may come to the cart"));
	Check(not Carts[0].Stock->GetHoldsPlayerResources(), TEXT("what is on it is not for sale"));
	const FTransform Cart(M_Car->GetActorRotation(), M_Car->GetActorLocation());
	// One for each side of the track.
	SendHarvester(Cart.TransformPositionNoScale(FVector(1800.0, 900.0, 0.0)), Radixite, 900);
	SendHarvester(Cart.TransformPositionNoScale(FVector(-1800.0, -900.0, 0.0)), Metal, 450);
	EnterStep(EStep::LoadCart);
}

void UShieldRailDropOffTestSubsystem::WatchCranePlace()
{
	constexpr double SecondsToSettle = 25.0;
	constexpr double SecondsToWatch = 30.0;
	const UShieldRailTrafficComponent* Traffic = GetBase()->GetTraffic();
	const FShieldRailDriver* Crane = Traffic->GetDrivers().FindByPredicate([](const FShieldRailDriver& Driver)
	{
		return IsValid(Driver.Car) && Driver.Car->GetKind() == EShieldRailCarKind::Crane;
	});
	if (Crane == nullptr)
	{
		return;
	}
	const FVector CranePlace = Crane->Car->GetActorLocation();
	if (M_CraneOrderAt < 0.0)
	{
		const bool bIsIdle = Crane->bHasGoal && not Crane->bIsLeavingShed && not Crane->bIsWaiting &&
			not Crane->Car->GetIsDriving();
		if (bIsIdle)
		{
			M_CraneOrderAt = GetStepSeconds();
			M_OrderedStop = CranePlace;
			Check(GetCarts()->OrderStop(*M_Car, CranePlace), TEXT("the cart is sent to where the crane car stands"));
		}
		return;
	}
	const double Seconds = GetStepSeconds() - M_CraneOrderAt;
	if (Seconds < SecondsToSettle)
	{
		M_WaitsBefore = Traffic->GetWaitCount();
		return;
	}
	if (Seconds < SecondsToSettle + SecondsToWatch)
	{
		return;
	}
	bM_HasTestedCrane = true;
	const double Gap = FVector::Dist2D(CranePlace, M_OrderedStop);
	const int32 NewWaits = Traffic->GetWaitCount() - M_WaitsBefore;
	Check(FVector::Dist2D(M_Car->GetActorLocation(), M_OrderedStop) < 300.0, TEXT("the cart stands at its stop"));
	Check(Gap > 1000.0, FString::Printf(TEXT("the crane car parks elsewhere, %.0f away"), Gap));
	Check(NewWaits == 0, FString::Printf(
		      TEXT("after that no car waits for the other, %d new of %d"), NewWaits, Traffic->GetWaitCount()));
}

void UShieldRailDropOffTestSubsystem::PassCrane()
{
	const UShieldRailTrafficComponent* Traffic = GetBase()->GetTraffic();
	const FVector Cart = M_Car->GetActorLocation();
	++M_PassTry;
	if (M_PassTry == 2)
	{
		const int32 Through = Traffic->GetDroveThroughCount() - M_ThroughBefore;
		Check(Through == 0, FString::Printf(
			      TEXT("the cart gets past the crane car, through it %d times, %d waits, crane moved %.0f"), Through,
			      Traffic->GetWaitCount() - M_WaitsBefore, FVector::Dist2D(FindCranePlace(), M_CraneWas)));
		M_OrderedStop = M_FarStop;
		Check(GetCarts()->OrderStop(*M_Car, M_FarStop), TEXT("it goes back to its stop"));
		return;
	}
	M_CraneWas = FindCranePlace();
	M_FarStop = M_OrderedStop;
	M_ThroughBefore = Traffic->GetDroveThroughCount();
	M_WaitsBefore = Traffic->GetWaitCount();
	const FShieldRailNetwork& Network = GetBase()->GetState().GetNetwork();
	const FShieldRailSpot From = ShieldRailTravel::FindNearestSpot(Network, FVector2D(Cart));
	// In a bay it stands beside the way, not on it.
	double Nearest = 1050.0;
	for (const FTransform& Place : Traffic->GetCartPlaces())
	{
		const FShieldRailSpot To = ShieldRailTravel::FindNearestSpot(Network, FVector2D(Place.GetLocation()), false);
		FShieldRailWay Way;
		const bool bIsBeyond = FVector::Dist2D(Place.GetLocation(), M_CraneWas) > 1500.0 &&
			ShieldRailTravel::FindRoute(Network, From, To, Way);
		const double Gap = bIsBeyond ? Way.GetGapTo(M_CraneWas, 0.0) : UE_DOUBLE_BIG_NUMBER;
		if (Gap < Nearest)
		{
			Nearest = Gap;
			M_OrderedStop = Place.GetLocation();
		}
	}
	if (Nearest < 1050.0)
	{
		Check(GetCarts()->OrderStop(*M_Car, M_OrderedStop), FString::Printf(
			      TEXT("the cart has to go by the crane car, %.0f beside it"), Nearest));
		return;
	}
	UE_LOG(LogShieldRailDropOffTest, Display, TEXT("RTS_SHIELD_RAIL_DROP_OFF NOT TESTED: no way leads past the crane car"));
	M_PassTry = 2;
}

FVector UShieldRailDropOffTestSubsystem::FindCranePlace() const
{
	const FShieldRailDriver* Crane = GetBase()->GetTraffic()->GetDrivers().FindByPredicate(
		[](const FShieldRailDriver& Driver)
		{
			return IsValid(Driver.Car) && Driver.Car->GetKind() == EShieldRailCarKind::Crane;
		});
	return Crane == nullptr ? FVector::ZeroVector : Crane->Car->GetActorLocation();
}

void UShieldRailDropOffTestSubsystem::OrderStopFarAway()
{
	// The first stop is close to the HQ, and harvesters go to the nearest store.
	double Farthest = 0.0;
	for (const FTransform& Place : GetBase()->GetTraffic()->GetCartPlaces())
	{
		const double Distance = FMath::Min(
			FVector::Dist2D(Place.GetLocation(), M_Headquarters->GetActorLocation()),
			FVector::Dist2D(Place.GetLocation(), M_Yard->GetOwner()->GetActorLocation()));
		if (Distance > Farthest)
		{
			Farthest = Distance;
			M_OrderedStop = Place.GetLocation();
		}
	}
	bM_HasOrderedStop = true;
	Check(GetCarts()->OrderStop(*M_Car, M_OrderedStop), FString::Printf(
		      TEXT("the player can move its stop, now %.0f from the stores"), Farthest));
}

void UShieldRailDropOffTestSubsystem::SendHarvester(
	const FVector& Place, const ERTSResourceType Resource, const int32 Amount)
{
	using namespace ShieldRailDropOffTest;
	UClass* Class = LoadClass<AActor>(nullptr, HarvesterPath);
	FVector Ground;
	FLoad& Load = M_Loads.AddDefaulted_GetRef();
	Load.Resource = Resource;
	if (IsValid(Class) && GlobalAbilityHelpers::TryFindGroundLocation(this, Place, Ground))
	{
		Load.Actor = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			*GetWorld(), Class, FTransform(FRotator::ZeroRotator, Ground + FVector(0.0, 0.0, 150.0)), Player);
	}
	Load.Harvester = Load.Actor.IsValid() ? Load.Actor->FindComponentByClass<UHarvester>() : nullptr;
	Check(Load.Harvester.IsValid(), TEXT("a harvester is there"));
	ICommands* Commands = Cast<ICommands>(Load.Actor.Get());
	if (Commands != nullptr && Load.Harvester.IsValid())
	{
		Load.Harvester->MapTest_SetCargo(Resource, Amount);
		M_Given.FindOrAdd(Resource) += Amount;
		Check(Commands->ReturnCargo(true) == ECommandQueueError::NoError, TEXT("it goes home"));
	}
}

void UShieldRailDropOffTestSubsystem::WatchHarvesters()
{
	for (FLoad& Load : M_Loads)
	{
		const UHarvester* Harvester = Load.Harvester.Get();
		if (not IsValid(Harvester) || Load.EmptyAt >= 0.0)
		{
			continue;
		}
		const double Now = GetWorld()->GetTimeSeconds();
		if (Load.DockedAt < 0.0 && Harvester->MapTest_GetHarvestStatus() == EHarvesterAIAction::CraneUnloading)
		{
			Load.DockedAt = Now;
			const UResourceDropOff* Goal = Harvester->MapTest_GetTargetDropOff();
			UE_LOG(LogShieldRailDropOffTest, Display, TEXT("RTS_SHIELD_RAIL_DROP_OFF docked at %s after %.1f s"),
			       *GetNameSafe(IsValid(Goal) ? Goal->GetOwner() : nullptr), GetStepSeconds());
		}
		if (Harvester->MapTest_GetCargo(Load.Resource) == 0)
		{
			Load.EmptyAt = Now;
			Check(Load.DockedAt >= 0.0, TEXT("a crane emptied it"));
			UE_LOG(LogShieldRailDropOffTest, Display, TEXT("RTS_SHIELD_RAIL_DROP_OFF empty %.1f s after it docked"),
			       Now - Load.DockedAt);
			// Else it mines on by itself and brings ore that this test did not give it.
			if (ICommands* Commands = Cast<ICommands>(Load.Actor.Get()))
			{
				Commands->StopCommand();
			}
		}
	}
}

int32 UShieldRailDropOffTestSubsystem::CountEverywhere(const ERTSResourceType Resource) const
{
	int32 Amount = GetHeadquartersStock()->GetDropOffAmountStored(Resource);
	Amount += GetCarts()->GetAmountOnCarts(Resource);
	if (M_Yard.IsValid() && IsValid(M_Yard->GetStock()))
	{
		Amount += M_Yard->GetStock()->GetDropOffAmountStored(Resource);
		const AShieldRailCraneYardStation* Crane = M_Yard->GetStation();
		Amount += IsValid(Crane) && Resource == ShieldRailDropOffTest::Radixite ? Crane->GetAmountInBigGrab() : 0;
	}
	for (const FLoad& Load : M_Loads)
	{
		Amount += Load.Harvester.IsValid() ? Load.Harvester->MapTest_GetCargo(Resource) : 0;
	}
	return Amount;
}

void UShieldRailDropOffTestSubsystem::CheckNothingIsLost()
{
	const bool bIsCounting = M_Step >= EStep::LoadCart && M_Step <= EStep::UseYard;
	if (not bIsCounting || bM_HasLost || not IsValid(GetHeadquartersStock()) || not IsValid(GetCarts()))
	{
		return;
	}
	for (const TPair<ERTSResourceType, int32>& Given : M_Given)
	{
		const int32 Found = CountEverywhere(Given.Key);
		if (Found != Given.Value)
		{
			bM_HasLost = true;
			Check(false, FString::Printf(TEXT("%s: %d of %d are there"), *Global_GetResourceTypeAsString(Given.Key), Found,
			                             Given.Value));
		}
	}
}

void UShieldRailDropOffTestSubsystem::WatchLoading()
{
	const TArray<FShieldRailCart>& Carts = GetCarts()->GetCarts();
	if (Carts.IsEmpty() || not Carts[0].Station.IsValid())
	{
		Check(false, TEXT("the cart is still there"));
		Finish();
		return;
	}
	if (Carts[0].Step == EShieldRailCartStep::AtStop || Carts[0].Step == EShieldRailCartStep::ToStop)
	{
		return;
	}
	Check(Carts[0].Station->GetLoadCount() == 2, FString::Printf(
		      TEXT("it leaves with two loads, took %d"), Carts[0].Station->GetLoadCount()));
	Check(GetBase()->GetTraffic()->GetWaitCount() <= 12, FString::Printf(
		      TEXT("cars do not push each other around, %d times"), GetBase()->GetTraffic()->GetWaitCount()));
	Check(Carts[0].Step == EShieldRailCartStep::ToYard, TEXT("it goes to the yard with its radixite first"));
	EnterStep(EStep::Deliver);
}

void UShieldRailDropOffTestSubsystem::WatchDelivery()
{
	using namespace ShieldRailDropOffTest;
	const TArray<FShieldRailCart>& Carts = GetCarts()->GetCarts();
	const bool bIsBack = not Carts.IsEmpty() && Carts[0].Step == EShieldRailCartStep::AtStop;
	if (not bIsBack || GetCarts()->GetAmountOnCarts(Radixite) + GetCarts()->GetAmountOnCarts(Metal) > 0)
	{
		return;
	}
	const int32 InYard = M_Yard->GetStock()->GetDropOffAmountStored(Radixite);
	const int32 MetalAtHQ = GetHeadquartersStock()->GetDropOffAmountStored(Metal);
	Check(InYard == 900, FString::Printf(TEXT("the yard has the radixite, %d"), InYard));
	Check(MetalAtHQ == 450, FString::Printf(TEXT("the HQ has the metal, %d"), MetalAtHQ));
	const UPlayerResourceManager* Resources = FRTS_Statics::GetRTSController(GetWorld())->GetPlayerResourceManager();
	const int32 ToSpend = Resources->GetResourceAmount(Radixite);
	const int32 Expected = InYard + GetHeadquartersStock()->GetDropOffAmountStored(Radixite);
	Check(ToSpend >= Expected, FString::Printf(TEXT("the player can spend it, %d of %d"), ToSpend, Expected));
	const FTransform Yard(M_Yard->GetOwner()->GetActorRotation(), M_Yard->GetOwner()->GetActorLocation());
	SendHarvester(Yard.TransformPositionNoScale(FVector(2800.0, 700.0, 0.0)), Radixite, LoadForYard);
	EnterStep(EStep::UseYard);
}

void UShieldRailDropOffTestSubsystem::WatchYard()
{
	using namespace ShieldRailDropOffTest;
	if (M_Loads.Last().EmptyAt < 0.0)
	{
		return;
	}
	const int32 InYard = M_Yard->GetStock()->GetDropOffAmountStored(Radixite);
	Check(InYard == 900 + LoadForYard, FString::Printf(TEXT("a harvester unloads at the yard, %d"), InYard));
	const TArray<FShieldRailCart>& Carts = GetCarts()->GetCarts();
	if (Carts.IsEmpty() || not Carts[0].Station.IsValid() || not IsValid(M_Car->GetTurret()))
	{
		Check(false, TEXT("the cart is still there"));
		Finish();
		return;
	}
	Check(Carts[0].Station->PutBack(Radixite, LoadOnShotCart) == 0, TEXT("the cart has room again"));
	M_Car->GetTurret()->TakeDamage(1.0e7f, FDamageEvent(), nullptr, nullptr);
	EnterStep(EStep::ShootCart);
}

void UShieldRailDropOffTestSubsystem::WatchLoss()
{
	if (GetStepSeconds() < 3.0)
	{
		return;
	}
	Check(GetCarts()->GetCartCount() == 0, TEXT("a shot cart is forgotten, so another can be bought"));
	bool bHasPack = false;
	for (TActorIterator<ACPPResourceMaster> Pack(GetWorld()); Pack; ++Pack)
	{
		const UResourceComponent* Resource = Pack->GetResourceComponent();
		bHasPack |= IsValid(Resource) && Resource->GetResourceType() == ShieldRailDropOffTest::Radixite &&
			Resource->GetTotalAmount() == ShieldRailDropOffTest::LoadOnShotCart;
	}
	Check(bHasPack, TEXT("its load lies on the ground"));
	Finish();
}

void UShieldRailDropOffTestSubsystem::Finish()
{
	EnterStep(EStep::Done);
	UE_LOG(LogShieldRailDropOffTest, Display, TEXT("RTS_SHIELD_RAIL_DROP_OFF RESULT %s faults=%d"),
	       M_FaultCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_FaultCount);
	FPlatformMisc::RequestExit(false, TEXT("ShieldRailDropOffValidate"));
}
#endif
