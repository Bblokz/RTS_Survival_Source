// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailHarvestCartTestSubsystem.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "Engine/DamageEvents.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/DropOff/ShieldRailCartComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/DropOff/ShieldRailCraneYardComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/DropOff/ShieldRailCraneYardStation.h"
#include "RTS_Survival/Buildings/ShieldRail/DropOff/ShieldRailStock.h"
#include "RTS_Survival/Buildings/ShieldRail/HarvestCart/ShieldRailHarvestCartSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/HarvestCart/ShieldRailWheelStation.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailConstructionComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailPlayerStart.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBuildings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailCar.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTrafficComponent.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailHarvestCartTest, Log, All);

namespace ShieldRailHarvestCartTest
{
	constexpr ERTSResourceType Radixite = ERTSResourceType::Resource_Radixite;
	const FVector2D Site(16796.0, -15808.0);
	constexpr uint8 Player = 1;
	constexpr double StartSeconds = 3.0;
	constexpr double StepLimit = 240.0;
	// Hoppers full of ore on one side of the track and on the other: together more than one, and less than two.
	constexpr double FirstOre = 0.75;
	constexpr double SecondOre = 1.1;
	constexpr double OreAcross = 750.0;
}
#endif

bool UShieldRailHarvestCartTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), TEXT("ShieldRailHarvestCartValidate"));
#else
	return false;
#endif
}

TStatId UShieldRailHarvestCartTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UShieldRailHarvestCartTestSubsystem, STATGROUP_Tickables);
}

void UShieldRailHarvestCartTestSubsystem::Tick(float DeltaSeconds)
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
	if (M_Step != EStep::MeasureIncome && GetStepSeconds() > ShieldRailHarvestCartTest::StepLimit)
	{
		Check(false, FString::Printf(TEXT("step %d ends in time"), static_cast<int32>(M_Step)));
		Finish();
		return;
	}
	CheckNothingIsLost();
	CheckBoom();
	RunStep();
#endif
}

#if RTS_WITH_MAP_TESTS
void UShieldRailHarvestCartTestSubsystem::RunStep()
{
	const bool bNeedsCart = M_Step > EStep::BuyCart && M_Step < EStep::ShootCart;
	if (bNeedsCart && (not M_Car.IsValid() || GetWheel() == nullptr))
	{
		Check(false, TEXT("the cart is still there"));
		Finish();
		return;
	}
	switch (M_Step)
	{
	case EStep::Start:
		if (GetStepSeconds() >= ShieldRailHarvestCartTest::StartSeconds)
		{
			SpawnHeadquarters();
		}
		return;
	case EStep::UnfoldHQ:
		return WaitForHeadquarters();
	case EStep::BuildYard:
		return BuildYard();
	case EStep::BuyCart:
		return BuyCart();
	case EStep::StartDigging:
		return WatchStart();
	case EStep::FillHopper:
		return WatchHopper();
	case EStep::Deliver:
		return WatchDelivery();
	case EStep::DigAgain:
		return WatchDiggingAgain();
	case EStep::MakeWay:
		return WatchMakingWay();
	case EStep::Park:
		return WatchParking();
	case EStep::BackToOre:
		return WatchReturn();
	case EStep::ShootCart:
		return WatchLoss();
	case EStep::PreviewReach:
		return PreviewReach();
	case EStep::ShowReach:
		return ShowReach();
	case EStep::CheckReach:
		return CheckReach();
	case EStep::MeasureIncome:
		return MeasureIncome();
	default:
		return;
	}
}

bool UShieldRailHarvestCartTestSubsystem::GetIsTrafficPart()
{
	return FParse::Param(FCommandLine::Get(), TEXT("WheelTrafficPart"));
}

double UShieldRailHarvestCartTestSubsystem::GetStepSeconds() const
{
	return GetWorld()->GetTimeSeconds() - M_StepStart;
}

void UShieldRailHarvestCartTestSubsystem::EnterStep(const EStep Step)
{
	UE_LOG(LogShieldRailHarvestCartTest, Display, TEXT("RTS_SHIELD_RAIL_HARVEST_CART step %d ended after %.1f s"),
	       static_cast<int32>(M_Step), GetStepSeconds());
	M_Step = Step;
	M_StepStart = GetWorld()->GetTimeSeconds();
	bM_HasOrdered = false;
}

void UShieldRailHarvestCartTestSubsystem::Check(const bool bIsRight, const FString& What)
{
	M_FaultCount += bIsRight ? 0 : 1;
	UE_LOG(LogShieldRailHarvestCartTest, Display, TEXT("RTS_SHIELD_RAIL_HARVEST_CART %s %s"),
	       bIsRight ? TEXT("ok") : TEXT("FAULT"), *What);
}

void UShieldRailHarvestCartTestSubsystem::StartGame() const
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

AShieldRailBase* UShieldRailHarvestCartTestSubsystem::GetBase() const
{
	return AShieldRailBase::FindForPlayer(GetWorld(), ShieldRailHarvestCartTest::Player);
}

UShieldRailCartComponent* UShieldRailHarvestCartTestSubsystem::GetCarts() const
{
	const AShieldRailBase* Base = GetBase();
	return IsValid(Base) ? Base->GetCarts() : nullptr;
}

AShieldRailWheelStation* UShieldRailHarvestCartTestSubsystem::GetWheel() const
{
	const UShieldRailCartComponent* Carts = GetCarts();
	const FShieldRailCart* Cart = IsValid(Carts)
		                              ? Carts->GetCarts().FindByPredicate(
			                              [](const FShieldRailCart& Other) { return Other.bIsDigging; })
		                              : nullptr;
	return Cart == nullptr ? nullptr : Cast<AShieldRailWheelStation>(Cart->Station.Get());
}

AShieldRailCar* UShieldRailHarvestCartTestSubsystem::FindCrane() const
{
	const FShieldRailDriver* Crane = GetBase()->GetTraffic()->GetDrivers().FindByPredicate(
		[](const FShieldRailDriver& Driver)
		{
			return IsValid(Driver.Car) && Driver.Car->GetKind() == EShieldRailCarKind::Crane;
		});
	return Crane == nullptr ? nullptr : Crane->Car.Get();
}

UResourceDropOff* UShieldRailHarvestCartTestSubsystem::GetHeadquartersStock() const
{
	const ANomadicVehicle* Headquarters = M_Headquarters.Get();
	return IsValid(Headquarters) ? Headquarters->GetResourceDropOff() : nullptr;
}

void UShieldRailHarvestCartTestSubsystem::SpawnHeadquarters()
{
	FVector Ground;
	const bool bHasGround =
		GlobalAbilityHelpers::TryFindGroundLocation(this, FVector(ShieldRailHarvestCartTest::Site, 0.0), Ground);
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

void UShieldRailHarvestCartTestSubsystem::WaitForHeadquarters()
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

bool UShieldRailHarvestCartTestSubsystem::TryPlanYard()
{
	AShieldRailBase* Base = GetBase();
	const FShieldRailBuilding* Design = ShieldRailBuildings::Find(EBuildingExpansionType::BTX_RusRailCraneYard);
	const FVector2D Centre(M_Headquarters->GetActorLocation());
	TArray<FVector2D> Places;
	for (const double Distance : {6500.0, 8000.0, 5500.0, 4500.0})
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

void UShieldRailHarvestCartTestSubsystem::BuildYard()
{
	if (not bM_HasPlannedYard)
	{
		bM_HasPlannedYard = true;
		Check(TryPlanYard() && M_Yard.IsValid(), TEXT("there is a place for a crane yard"));
	}
	if (not M_Yard.IsValid())
	{
		Finish();
		return;
	}
	if (not M_Yard->GetCartStop().IsSet() || M_Yard->GetStation() == nullptr)
	{
		return;
	}
	if (GetIsReachPart())
	{
		EnterStep(EStep::PreviewReach);
		return;
	}
	UE_LOG(LogShieldRailHarvestCartTest, Display, TEXT("RTS_SHIELD_RAIL_HARVEST_CART the map has ore at the track: %d"),
	       GetCarts()->GetHasOreAtTrack() ? 1 : 0);
	if (not LayOre())
	{
		Check(false, TEXT("there is a place for ore beside the track"));
		Finish();
		return;
	}
	Check(GetCarts()->GetHasOreAtTrack(), TEXT("the menu sees that there is ore"));
	M_Total = CountEverywhere();
	EnterStep(GetIncomePart() == TEXT("harvester") ? EStep::MeasureIncome : EStep::BuyCart);
}

bool UShieldRailHarvestCartTestSubsystem::LayOre()
{
	using namespace ShieldRailHarvestCartTest;
	double Farthest = 0.0;
	FTransform Best;
	for (const FTransform& Place : GetBase()->GetTraffic()->GetCartPlaces())
	{
		const double Distance = FMath::Min(
			FVector::Dist2D(Place.GetLocation(), M_Headquarters->GetActorLocation()),
			FVector::Dist2D(Place.GetLocation(), M_Yard->GetOwner()->GetActorLocation()));
		if (Distance > Farthest)
		{
			Farthest = Distance;
			Best = Place;
		}
	}
	if (Farthest < 1500.0)
	{
		return false;
	}
	M_OrePlace = Best.GetLocation();
	// Without an end, when it is the income that counts.
	const int32 Load = GetDefault<UShieldRailHarvestCartSettings>()->HopperLoad;
	const int32 Times = GetIncomePart().IsEmpty() ? 1 : 100;
	ACPPResourceMaster* First = UHarvester::SpawnPack(
		*GetWorld(), Radixite, FMath::RoundToInt32(Load * FirstOre) * Times,
		Best.TransformPositionNoScale(FVector(0.0, OreAcross, 0.0)));
	const ACPPResourceMaster* Second = UHarvester::SpawnPack(
		*GetWorld(), Radixite, FMath::RoundToInt32(Load * SecondOre) * Times,
		Best.TransformPositionNoScale(FVector(0.0, -OreAcross, 0.0)));
	M_Ore = First;
	return IsValid(First) && IsValid(Second);
}

void UShieldRailHarvestCartTestSubsystem::BuyCart()
{
	// The crane car may still be in the hall.
	AShieldRailCar* Car = GetCarts()->AddWheelCart();
	if (not IsValid(Car))
	{
		return;
	}
	M_Car = Car;
	M_LastPlace = Car->GetActorLocation();
	Check(GetCarts()->GetWheelCartCount() == 1 && GetCarts()->GetCartCount() == 0,
	      TEXT("it does not count as a drop-off cart"));
	Check(GetWheel() != nullptr, TEXT("it has its machine"));
	EnterStep(EStep::StartDigging);
}

void UShieldRailHarvestCartTestSubsystem::WatchStart()
{
	if (not GetWheel()->GetArm().GetIsDigging())
	{
		return;
	}
	Check(true, FString::Printf(TEXT("it digs, %.0f from the ore that was laid"),
	                            FVector::Dist2D(M_Car->GetActorLocation(), M_OrePlace)));
	const FShieldRailCart* Cart = GetCarts()->GetCarts().FindByPredicate(
		[](const FShieldRailCart& Other) { return Other.bIsDigging; });
	Check(not Cart->Stock->GetIsDropOffActive(), TEXT("no harvester comes to it"));
	if (not GetIncomePart().IsEmpty())
	{
		EnterStep(EStep::MeasureIncome);
		return;
	}
	EnterStep(GetIsTrafficPart() ? EStep::MakeWay : EStep::FillHopper);
}

void UShieldRailHarvestCartTestSubsystem::WatchHopper()
{
	using namespace ShieldRailHarvestCartTest;
	const int32 Load = GetDefault<UShieldRailHarvestCartSettings>()->HopperLoad;
	if (GetWheel()->GetCargo().GetAmount(Radixite) < Load)
	{
		return;
	}
	Check(GetWheel()->GetDugAmount() == Load, FString::Printf(
		      TEXT("its hopper is full, %d dug in %.0f s"), GetWheel()->GetDugAmount(), GetStepSeconds()));
	EnterStep(EStep::Deliver);
}

void UShieldRailHarvestCartTestSubsystem::WatchDelivery()
{
	using namespace ShieldRailHarvestCartTest;
	if (GetCarts()->GetDeliveryCount() == 0 || GetWheel()->GetCargo().GetAmount(Radixite) > 0)
	{
		return;
	}
	const int32 InYard = M_Yard->GetStock()->GetDropOffAmountStored(Radixite);
	Check(InYard == GetDefault<UShieldRailHarvestCartSettings>()->HopperLoad, FString::Printf(
		      TEXT("the crane yard has the load, %d"), InYard));
	EnterStep(EStep::DigAgain);
}

void UShieldRailHarvestCartTestSubsystem::WatchDiggingAgain()
{
	if (GetWheel()->GetArm().GetIsDigging() && GetWheel()->GetCargo().GetAmount(ShieldRailHarvestCartTest::Radixite) > 0)
	{
		Check(true, TEXT("it comes back and digs on"));
		Finish();
	}
}

void UShieldRailHarvestCartTestSubsystem::WatchMakingWay()
{
	UShieldRailTrafficComponent* Traffic = GetBase()->GetTraffic();
	AShieldRailCar* Crane = FindCrane();
	if (not IsValid(Crane))
	{
		Check(false, TEXT("there is a crane car"));
		EnterStep(EStep::Park);
		return;
	}
	const FVector Cart = M_Car->GetActorLocation();
	if (not bM_HasOrdered)
	{
		bM_HasOrdered = true;
		M_ThroughBefore = Traffic->GetDroveThroughCount();
		M_StowedAt = -1.0;
		// To the other side of the cart, as seen from the crane car.
		const FVector Beyond = Cart + (Cart - Crane->GetActorLocation()).GetSafeNormal2D() * 3000.0;
		double Nearest = UE_DOUBLE_BIG_NUMBER;
		for (const FTransform& Place : Traffic->GetCartPlaces())
		{
			const double Distance = FVector::Dist2D(Place.GetLocation(), Beyond);
			if (Distance < Nearest && FVector::Dist2D(Place.GetLocation(), Cart) > 1600.0)
			{
				Nearest = Distance;
				M_Ordered = Place.GetLocation();
			}
		}
		Check(Traffic->OrderCar(*Crane, M_Ordered), TEXT("the crane car is sent past the cart"));
		return;
	}
	if (GetWheel()->GetIsAtRest() && M_StowedAt < 0.0)
	{
		M_StowedAt = GetStepSeconds();
	}
	if (FVector::Dist2D(Crane->GetActorLocation(), M_Ordered) > 300.0 || Crane->GetIsDriving())
	{
		return;
	}
	if (not GetWheel()->GetArm().GetIsDigging())
	{
		return;
	}
	UE_LOG(LogShieldRailHarvestCartTest, Display,
	       TEXT("RTS_SHIELD_RAIL_HARVEST_CART the crane car got there; the cart stowed for it after %.1f s (-1: other way round)"),
	       M_StowedAt);
	const int32 Through = Traffic->GetDroveThroughCount() - M_ThroughBefore;
	Check(Through == 0, FString::Printf(TEXT("nothing drives through the cart, %d times"), Through));
	Traffic->ReleaseCar(*Crane);
	EnterStep(EStep::Park);
}

void UShieldRailHarvestCartTestSubsystem::WatchParking()
{
	constexpr double SecondsToStay = 10.0;
	if (not bM_HasOrdered)
	{
		bM_HasOrdered = true;
		M_StowedAt = -1.0;
		double Farthest = 0.0;
		for (const FTransform& Place : GetBase()->GetTraffic()->GetCartPlaces())
		{
			const double Distance = FVector::Dist2D(Place.GetLocation(), M_OrePlace);
			if (Distance > Farthest)
			{
				Farthest = Distance;
				M_Ordered = Place.GetLocation();
			}
		}
		Check(GetCarts()->OrderStop(*M_Car, M_Ordered), FString::Printf(TEXT("it is sent %.0f away"), Farthest));
		return;
	}
	if (FVector::Dist2D(M_Car->GetActorLocation(), M_Ordered) > 300.0)
	{
		return;
	}
	M_StowedAt = M_StowedAt < 0.0 ? GetStepSeconds() : M_StowedAt;
	if (GetStepSeconds() - M_StowedAt < SecondsToStay)
	{
		return;
	}
	Check(true, TEXT("it stays where it was sent"));
	EnterStep(EStep::BackToOre);
}

void UShieldRailHarvestCartTestSubsystem::WatchReturn()
{
	if (not bM_HasOrdered)
	{
		bM_HasOrdered = true;
		Check(GetCarts()->OrderStop(*M_Car, M_OrePlace), TEXT("it is sent back to the ore"));
		return;
	}
	const bool bIsThere = FVector::Dist2D(M_Car->GetActorLocation(), M_OrePlace) < 300.0;
	const int32 Load = GetWheel()->GetCargo().GetAmount(ShieldRailHarvestCartTest::Radixite);
	if (not bIsThere || not GetWheel()->GetArm().GetIsDigging() || Load < 100)
	{
		return;
	}
	Check(true, TEXT("it digs where it was sent"));
	M_LoadWhenShot = Load;
	M_Car->GetTurret()->TakeDamage(1.0e7f, FDamageEvent(), nullptr, nullptr);
	EnterStep(EStep::ShootCart);
}

void UShieldRailHarvestCartTestSubsystem::WatchLoss()
{
	if (GetStepSeconds() < 3.0)
	{
		return;
	}
	Check(GetCarts()->GetWheelCartCount() == 0, TEXT("a shot cart is forgotten, so another can be bought"));
	Check(CountEverywhere() == M_Total, FString::Printf(
		      TEXT("its load of %d lies on the ground, %d of %d are there"), M_LoadWhenShot, CountEverywhere(), M_Total));
	Finish();
}

int32 UShieldRailHarvestCartTestSubsystem::CountEverywhere() const
{
	using namespace ShieldRailHarvestCartTest;
	int32 Amount = GetHeadquartersStock()->GetDropOffAmountStored(Radixite);
	Amount += GetCarts()->GetAmountOnCarts(Radixite);
	if (M_Yard.IsValid() && IsValid(M_Yard->GetStock()))
	{
		const AShieldRailCraneYardStation* Crane = M_Yard->GetStation();
		Amount += M_Yard->GetStock()->GetDropOffAmountStored(Radixite);
		Amount += IsValid(Crane) ? Crane->GetAmountInBigGrab() : 0;
	}
	for (TActorIterator<ACPPResourceMaster> Field(GetWorld()); Field; ++Field)
	{
		const UResourceComponent* Resource = Field->GetResourceComponent();
		const bool bIsRadixite = IsValid(Resource) && Resource->GetResourceType() == Radixite;
		Amount += bIsRadixite ? Resource->GetTotalAmount() : 0;
	}
	return Amount;
}

void UShieldRailHarvestCartTestSubsystem::CheckNothingIsLost()
{
	const bool bIsCounting = M_Step >= EStep::BuyCart && M_Step < EStep::ShootCart;
	if (not bIsCounting || bM_HasLost || not IsValid(GetHeadquartersStock()) || not IsValid(GetCarts()))
	{
		return;
	}
	const int32 Found = CountEverywhere();
	if (Found != M_Total)
	{
		bM_HasLost = true;
		Check(false, FString::Printf(TEXT("no radixite is lost or made: %d of %d are there"), Found, M_Total));
	}
}

void UShieldRailHarvestCartTestSubsystem::CheckBoom()
{
	const AShieldRailWheelStation* Wheel = M_Car.IsValid() ? GetWheel() : nullptr;
	if (Wheel == nullptr)
	{
		return;
	}
	const FVector Place = M_Car->GetActorLocation();
	const bool bHasMoved = FVector::Dist2D(Place, M_LastPlace) > 2.0;
	M_LastPlace = Place;
	if (bHasMoved && not Wheel->GetIsAtRest() && not bM_HasDrivenWithBoomOut)
	{
		bM_HasDrivenWithBoomOut = true;
		Check(false, FString::Printf(TEXT("it never drives with its boom out, arm step %d"),
		                             static_cast<int32>(Wheel->GetArm().GetStep())));
	}
}

void UShieldRailHarvestCartTestSubsystem::Finish()
{
	EnterStep(EStep::Done);
	UE_LOG(LogShieldRailHarvestCartTest, Display, TEXT("RTS_SHIELD_RAIL_HARVEST_CART RESULT %s faults=%d"),
	       M_FaultCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_FaultCount);
	FPlatformMisc::RequestExit(false, TEXT("ShieldRailHarvestCartValidate"));
}
#endif
