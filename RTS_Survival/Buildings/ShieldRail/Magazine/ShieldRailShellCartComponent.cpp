// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailShellCartComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailAmmoComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailCar.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTrafficComponent.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"
#include "ShieldRailMagazineComponent.h"
#include "ShieldRailMagazineSettings.h"
#include "ShieldRailShellReceiver.h"
#include "ShieldRailShellRules.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailShellCarts, Log, All);

namespace ShieldRailShellCartPrivate
{
	constexpr float ThinkSeconds = 0.25f;
	constexpr double SamePlace = 200.0;
	// Jams and passing bays take a while; cut track never ends.
	constexpr double LongestStand = 20.0;
	// Before a cart looks again for a magazine or a gun.
	constexpr double RetrySeconds = 1.0;
	constexpr double LostGunSeconds = 60.0;
	constexpr double ThreatSeconds = 3.0;
	constexpr float ThreatRadius = 30000.f;
	constexpr int32 ThreatCount = 12;

	const UShieldRailMagazineSettings& GetSettings()
	{
		return *GetDefault<UShieldRailMagazineSettings>();
	}
}

UShieldRailShellCartComponent* UShieldRailShellCartComponent::FindOrAdd(AShieldRailBase& Base)
{
	UShieldRailShellCartComponent* Carts = Base.FindComponentByClass<UShieldRailShellCartComponent>();
	if (not IsValid(Carts))
	{
		Carts = NewObject<UShieldRailShellCartComponent>(&Base, TEXT("ShellCarts"));
		Carts->RegisterComponent();
		Base.AddInstanceComponent(Carts);
	}
	return Carts;
}

int32 UShieldRailShellCartComponent::GetCartLimit()
{
	return ShieldRailShellCartPrivate::GetSettings().LargestCartCount;
}

AShieldRailBase* UShieldRailShellCartComponent::GetBase() const
{
	return Cast<AShieldRailBase>(GetOwner());
}

UShieldRailTrafficComponent* UShieldRailShellCartComponent::GetTraffic() const
{
	const AShieldRailBase* Base = GetBase();
	return IsValid(Base) ? Base->GetTraffic() : nullptr;
}

void UShieldRailShellCartComponent::BeginPlay()
{
	Super::BeginPlay();
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		GetWorld()->GetTimerManager().SetTimer(
			M_ThinkTimer, this, &UShieldRailShellCartComponent::Think, ShieldRailShellCartPrivate::ThinkSeconds, true);
	}
}

void UShieldRailShellCartComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(GetWorld()))
	{
		GetWorld()->GetTimerManager().ClearTimer(M_ThinkTimer);
	}
	Super::EndPlay(EndPlayReason);
}

AShieldRailCar* UShieldRailShellCartComponent::AddCart()
{
	UShieldRailTrafficComponent* Traffic = GetTraffic();
	if (not IsValid(Traffic) || M_Carts.Num() >= GetCartLimit())
	{
		return nullptr;
	}
	AShieldRailCar* Car = Traffic->AddAmmoCar(ShieldRailShellCartPrivate::GetSettings().CartCar);
	if (not IsValid(Car))
	{
		return nullptr;
	}
	FShieldRailShellCart& Cart = M_Carts.AddDefaulted_GetRef();
	Cart.Car = Car;
	Cart.LastLocation = Car->GetActorLocation();
	Cart.StepSeconds = ShieldRailShellCartPrivate::RetrySeconds;
	MakeTrays(Cart);
	ThinkWaiting(Cart);
	return Car;
}

void UShieldRailShellCartComponent::MakeTrays(FShieldRailShellCart& Cart) const
{
	for (TWeakObjectPtr<UStaticMeshComponent>& Tray : Cart.TrayMeshes)
	{
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Cart.Car.Get());
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetReceivesDecals(false);
		Mesh->SetupAttachment(Cart.Car->GetChassis());
		Mesh->SetVisibility(false);
		Mesh->RegisterComponent();
		Cart.Car->AddInstanceComponent(Mesh);
		Tray = Mesh;
	}
}

void UShieldRailShellCartComponent::ShowTrays(const FShieldRailShellCart& Cart, const int32 Count)
{
	using namespace ShieldRailMagazineLayout;
	const TArray<FShieldRailShellLook>& Shells = ShieldRailShellCartPrivate::GetSettings().Shells;
	const int32 Kind = static_cast<int32>(Cart.Kind);
	for (int32 Index = 0; Index < TraysPerCart; ++Index)
	{
		UStaticMeshComponent* Tray = Cart.TrayMeshes[Index].Get();
		if (not IsValid(Tray) || not Shells.IsValidIndex(Kind))
		{
			continue;
		}
		Tray->SetStaticMesh(Shells[Kind].Tray.LoadSynchronous());
		Tray->SetRelativeLocation(FVector(Rows[Cart.bIsTurned ? TraysPerCart - 1 - Index : Index], 0.0, DeckHeight));
		Tray->SetVisibility(Index < Count);
	}
}

bool UShieldRailShellCartComponent::HandleLoss(FShieldRailShellCart& Cart) const
{
	if (Cart.Car.IsValid() && Cart.Car->GetIsAlive())
	{
		return false;
	}
	LeaveGun(Cart);
	UE_LOG(LogShieldRailShellCarts, Log, TEXT("SHIELD_RAIL_SHELL_CART player=%d lost"), GetBase()->GetOwningPlayer());
	return true;
}

void UShieldRailShellCartComponent::Think()
{
	if (not IsValid(GetTraffic()))
	{
		return;
	}
	M_Carts.RemoveAll([this](FShieldRailShellCart& Cart) { return HandleLoss(Cart); });
	if (not M_Carts.IsEmpty())
	{
		LookForThreats();
	}
	for (FShieldRailShellCart& Cart : M_Carts)
	{
		const FVector Here = Cart.Car->GetActorLocation();
		const bool bHasMoved = FVector::Dist2D(Here, Cart.LastLocation) > 5.0;
		// One that made way is not stuck: otherwise it would give up as soon as the track is free for it.
		const bool bIsFine = bHasMoved || GetTraffic()->GetIsMakingWay(*Cart.Car);
		Cart.StandingSeconds = bIsFine ? 0.0 : Cart.StandingSeconds + ShieldRailShellCartPrivate::ThinkSeconds;
		Cart.StepSeconds += ShieldRailShellCartPrivate::ThinkSeconds;
		Cart.WaitedSeconds += ShieldRailShellCartPrivate::ThinkSeconds;
		Cart.LostGunSeconds = FMath::Max(0.0, Cart.LostGunSeconds - ShieldRailShellCartPrivate::ThinkSeconds);
		Cart.LastLocation = Here;
		ThinkStep(Cart);
	}
}

void UShieldRailShellCartComponent::ThinkStep(FShieldRailShellCart& Cart)
{
	switch (Cart.Step)
	{
	case EShieldRailShellCartStep::Waiting:
		ThinkWaiting(Cart);
		return;
	case EShieldRailShellCartStep::ToMagazine:
		ThinkToMagazine(Cart);
		return;
	case EShieldRailShellCartStep::Loading:
		ThinkLoading(Cart);
		return;
	case EShieldRailShellCartStep::Loaded:
		ThinkLoaded(Cart);
		return;
	case EShieldRailShellCartStep::ToGun:
		ThinkToGun(Cart);
		return;
	case EShieldRailShellCartStep::Unloading:
		ThinkUnloading(Cart);
	}
}

void UShieldRailShellCartComponent::SetStep(FShieldRailShellCart& Cart, const EShieldRailShellCartStep Step)
{
	Cart.Step = Step;
	Cart.StepSeconds = 0.0;
	Cart.WaitedSeconds = 0.0;
	Cart.StandingSeconds = 0.0;
	// Sent away while it unloads, it would have to begin again.
	GetTraffic()->SetIsBusy(*Cart.Car, Step == EShieldRailShellCartStep::Unloading);
	UE_LOG(LogShieldRailShellCarts, Log, TEXT("SHIELD_RAIL_SHELL_CART player=%d cart=%s step=%s trays=%d kind=%d gun=%s at=%s"),
	       GetBase()->GetOwningPlayer(), *Cart.Car->GetName(),
	       *StaticEnum<EShieldRailShellCartStep>()->GetNameStringByValue(static_cast<int64>(Step)), Cart.Trays,
	       static_cast<int32>(Cart.Kind), Cart.Gun.IsValid() ? *Cart.Gun->GetOwner()->GetName() : TEXT("-"),
	       *Cart.Car->GetActorLocation().ToCompactString());
}

void UShieldRailShellCartComponent::LeaveMagazine(FShieldRailShellCart& Cart) const
{
	if (Cart.Magazine.IsValid() && Cart.Car.IsValid())
	{
		Cart.Magazine->LetCartGo(*Cart.Car);
	}
	Cart.Magazine.Reset();
}

void UShieldRailShellCartComponent::LeaveGun(FShieldRailShellCart& Cart) const
{
	if (Cart.Gun.IsValid())
	{
		Cart.Gun->SetIsCartComing(false);
	}
	Cart.Gun.Reset();
}

void UShieldRailShellCartComponent::ThinkWaiting(FShieldRailShellCart& Cart)
{
	if (Cart.StepSeconds < ShieldRailShellCartPrivate::RetrySeconds)
	{
		return;
	}
	Cart.StepSeconds = 0.0;
	UShieldRailMagazineComponent* Magazine = FindMagazine(Cart);
	if (IsValid(Magazine))
	{
		Cart.Magazine = Magazine;
		GetTraffic()->OrderCar(*Cart.Car, Magazine->GetCartPlace());
		Cart.bIsInGunEnd = false;
		SetStep(Cart, EShieldRailShellCartStep::ToMagazine);
		return;
	}
	ClearGunEnd(Cart);
}

void UShieldRailShellCartComponent::ClearGunEnd(FShieldRailShellCart& Cart) const
{
	if (not Cart.bIsInGunEnd)
	{
		return;
	}
	const FVector Here = Cart.Car->GetActorLocation();
	TOptional<FVector> Nearest;
	for (const FTransform& Place : GetTraffic()->GetCartPlaces())
	{
		if (not Nearest || FVector::Dist2D(Place.GetLocation(), Here) < FVector::Dist2D(*Nearest, Here))
		{
			Nearest = Place.GetLocation();
		}
	}
	if (Nearest)
	{
		GetTraffic()->OrderCar(*Cart.Car, *Nearest);
		Cart.bIsInGunEnd = false;
	}
}

void UShieldRailShellCartComponent::GiveUpGun(FShieldRailShellCart& Cart) const
{
	Cart.LostGun = Cart.Gun;
	Cart.LostGunSeconds = ShieldRailShellCartPrivate::LostGunSeconds;
	LeaveGun(Cart);
}

void UShieldRailShellCartComponent::ThinkToMagazine(FShieldRailShellCart& Cart)
{
	using namespace ShieldRailShellCartPrivate;
	UShieldRailMagazineComponent* Magazine = Cart.Magazine.Get();
	const bool bIsStuck = Cart.StandingSeconds > LongestStand && not GetTraffic()->GetIsMakingWay(*Cart.Car);
	const bool bCanLoad = IsValid(Magazine) && Magazine->GetCanWork();
	const double Distance =
		bCanLoad ? FVector::Dist2D(Cart.Car->GetActorLocation(), Magazine->GetCartPlace()) : UE_DOUBLE_BIG_NUMBER;
	if (bCanLoad && GetTraffic()->GetHasArrived(*Cart.Car) && Distance < SamePlace)
	{
		const FVector Forward = Cart.Car->GetActorForwardVector();
		Cart.bIsTurned = FVector::DotProduct(Forward, Magazine->GetOwner()->GetActorForwardVector()) < 0.0;
		Magazine->TakeCart(*Cart.Car, Cart.Trays, Cart.Kind);
		SetStep(Cart, EShieldRailShellCartStep::Loading);
		return;
	}
	if (not bCanLoad || bIsStuck)
	{
		LeaveMagazine(Cart);
		SetStep(Cart, Cart.Trays > 0 ? EShieldRailShellCartStep::Loaded : EShieldRailShellCartStep::Waiting);
		return;
	}
	if (Distance < GetSettings().OpenMetres * 100.0 && Cart.Trays < ShieldRailMagazineLayout::TraysPerCart)
	{
		Magazine->ExpectCart();
	}
}

void UShieldRailShellCartComponent::ThinkLoading(FShieldRailShellCart& Cart)
{
	UShieldRailMagazineComponent* Magazine = Cart.Magazine.Get();
	if (not IsValid(Magazine) || not RTSFunctionLibrary::RTSIsValid(Magazine->GetOwner()))
	{
		LeaveMagazine(Cart);
		SetStep(Cart, Cart.Trays > 0 ? EShieldRailShellCartStep::Loaded : EShieldRailShellCartStep::Waiting);
		return;
	}
	if (Cart.Trays != Magazine->GetTraysOnCart())
	{
		Cart.Trays = Magazine->GetTraysOnCart();
		Cart.Kind = Magazine->GetKindOnCart();
		ShowTrays(Cart, Cart.Trays);
	}
	if (Cart.Trays >= ShieldRailMagazineLayout::TraysPerCart)
	{
		// It keeps the place while it waits there full, so no other cart comes in.
		Magazine->LetCartGo(*Cart.Car);
		SetStep(Cart, EShieldRailShellCartStep::Loaded);
	}
}

void UShieldRailShellCartComponent::ThinkLoaded(FShieldRailShellCart& Cart)
{
	if (Cart.StepSeconds < ShieldRailShellCartPrivate::RetrySeconds)
	{
		return;
	}
	Cart.StepSeconds = 0.0;
	if (Cart.Gun.IsValid())
	{
		StartToHeavyGun(Cart);
		return;
	}
	if (TryDeliver(Cart) || Cart.Magazine.IsValid())
	{
		return;
	}
	// Away from a magazine without a gun to go to: it waits in one, so that the loop stays free.
	UShieldRailMagazineComponent* Magazine = FindMagazine(Cart);
	if (IsValid(Magazine))
	{
		Cart.Magazine = Magazine;
		GetTraffic()->OrderCar(*Cart.Car, Magazine->GetCartPlace());
		Cart.bIsInGunEnd = false;
		SetStep(Cart, EShieldRailShellCartStep::ToMagazine);
		return;
	}
	ClearGunEnd(Cart);
}

void UShieldRailShellCartComponent::StartToHeavyGun(FShieldRailShellCart& Cart)
{
	const UShieldRailShellReceiver* Gun = Cart.Gun.Get();
	if (not RTSFunctionLibrary::RTSIsValid(Gun->GetOwner()) || not Gun->GetWantsShells(Cart.Kind))
	{
		GiveUpGun(Cart);
		return;
	}
	const TOptional<FVector> Place = Gun->FindUnloadPlace(*GetTraffic(), 0.0);
	if (not Place.IsSet())
	{
		return;
	}
	LeaveMagazine(Cart);
	// The time for its trip counts from now, not from when the car of the gun had to leave.
	Cart.Gun->SetIsCartComing(true);
	GetTraffic()->OrderCar(*Cart.Car, Place.GetValue());
	Cart.bIsInGunEnd = true;
	SetStep(Cart, EShieldRailShellCartStep::ToGun);
}

bool UShieldRailShellCartComponent::TryDeliver(FShieldRailShellCart& Cart)
{
	const double Reach = ShieldRailShellCartPrivate::GetSettings().ReachMetres * 100.0;
	const TArray<UShieldRailShellReceiver*> Guns = FindGuns();
	TArray<FShieldRailShellChoice> Choices;
	TArray<FVector> Places;
	for (const UShieldRailShellReceiver* Gun : Guns)
	{
		FShieldRailShellChoice& Choice = Choices.AddDefaulted_GetRef();
		Choice.bWantsShells = Gun->GetWantsShells(Cart.Kind) && (Gun != Cart.LostGun || Cart.LostGunSeconds <= 0.0);
		Choice.bIsTaken = M_Carts.ContainsByPredicate([&Cart, Gun](const FShieldRailShellCart& Other)
		{
			return &Other != &Cart && Other.Gun == Gun;
		});
		const TOptional<FVector> Place = Choice.bWantsShells && not Choice.bIsTaken
			? Gun->FindUnloadPlace(*GetTraffic(), Reach)
			: TOptional<FVector>();
		Choice.bHasWay = Gun->GetIsHeavy() || (Place.IsSet() && GetTraffic()->GetHasWay(*Cart.Car, Place.GetValue()));
		Choice.bIsHeavy = Gun->GetIsHeavy();
		Choice.bWantsSoon = Gun->GetWantsShellsSoon(Cart.Kind);
		Choice.DistanceToEnemy = GetDistanceToEnemy(Gun->GetOwner()->GetActorLocation());
		Choice.DistanceToCart = FVector::Dist2D(Gun->GetOwner()->GetActorLocation(), Cart.Car->GetActorLocation());
		Places.Add(Place.Get(FVector::ZeroVector));
	}
	const int32 Best = ShieldRailShellRules::FindBest(Choices);
	if (Best == INDEX_NONE || ShieldRailShellRules::GetShouldWait(Choices, Best, Cart.WaitedSeconds))
	{
		return false;
	}
	Cart.Gun = Guns[Best];
	Cart.Gun->SetIsCartComing(true);
	if (Cart.Gun->GetIsHeavy())
	{
		// The car of the gun has to leave the dead end first; the cart waits where it is.
		return true;
	}
	LeaveMagazine(Cart);
	GetTraffic()->OrderCar(*Cart.Car, Places[Best]);
	SetStep(Cart, EShieldRailShellCartStep::ToGun);
	return true;
}

void UShieldRailShellCartComponent::ThinkToGun(FShieldRailShellCart& Cart)
{
	using namespace ShieldRailShellCartPrivate;
	const UShieldRailShellReceiver* Gun = Cart.Gun.Get();
	const bool bHasArrived = GetTraffic()->GetHasArrived(*Cart.Car);
	const bool bIsGunLost = not IsValid(Gun) || not RTSFunctionLibrary::RTSIsValid(Gun->GetOwner()) ||
		not Gun->GetWantsShells(Cart.Kind);
	const bool bIsStuck =
		Cart.StandingSeconds > LongestStand && not bHasArrived && not GetTraffic()->GetIsMakingWay(*Cart.Car);
	if (bIsGunLost || bIsStuck || Cart.StepSeconds > GetSettings().LongestTripSeconds)
	{
		GiveUpGun(Cart);
		SetStep(Cart, EShieldRailShellCartStep::Loaded);
		return;
	}
	if (not bHasArrived)
	{
		return;
	}
	const double Reach = GetSettings().ReachMetres * 100.0;
	const double Distance = FVector::Dist2D(Gun->GetOwner()->GetActorLocation(), Cart.Car->GetActorLocation());
	if (Gun->GetIsHeavy() || Distance <= Reach)
	{
		// The time to unload counts from now.
		Cart.Gun->SetIsCartComing(true);
		SetStep(Cart, EShieldRailShellCartStep::Unloading);
		return;
	}
	// The gun drove on.
	if (const TOptional<FVector> Place = Gun->FindUnloadPlace(*GetTraffic(), Reach))
	{
		GetTraffic()->OrderCar(*Cart.Car, Place.GetValue());
	}
}

void UShieldRailShellCartComponent::ThinkUnloading(FShieldRailShellCart& Cart)
{
	UShieldRailShellReceiver* Gun = Cart.Gun.Get();
	const bool bIsGunLost = not IsValid(Gun) || not RTSFunctionLibrary::RTSIsValid(Gun->GetOwner()) ||
		not Gun->GetWantsShells(Cart.Kind);
	// Another car has to pass: it goes on when it is back.
	const bool bIsAway = Cart.Car->GetIsDriving() || GetTraffic()->GetIsMakingWay(*Cart.Car);
	if (bIsGunLost || bIsAway)
	{
		ShowTrays(Cart, Cart.Trays);
		SetStep(Cart, EShieldRailShellCartStep::ToGun);
		return;
	}
	const double Part = Cart.StepSeconds / ShieldRailShellCartPrivate::GetSettings().UnloadSeconds;
	ShowTrays(Cart, FMath::Clamp(FMath::CeilToInt32(Cart.Trays * (1.0 - Part)), 0, Cart.Trays));
	if (Part < 1.0)
	{
		return;
	}
	++M_DeliveryCount;
	Gun->Receive(Cart.Kind);
	LeaveGun(Cart);
	Cart.Trays = 0;
	SetStep(Cart, EShieldRailShellCartStep::Waiting);
}

UShieldRailMagazineComponent* UShieldRailShellCartComponent::FindMagazine(const FShieldRailShellCart& Cart) const
{
	for (const FShieldRailTenant& Tenant : GetBase()->GetTenants())
	{
		const AActor* Building = Tenant.Building.Get();
		UShieldRailMagazineComponent* Magazine =
			IsValid(Building) ? Building->FindComponentByClass<UShieldRailMagazineComponent>() : nullptr;
		const bool bIsTaken = M_Carts.ContainsByPredicate([&Cart, Magazine](const FShieldRailShellCart& Other)
		{
			return &Other != &Cart && Other.Magazine == Magazine;
		});
		if (IsValid(Magazine) && not bIsTaken && Magazine->GetCanWork())
		{
			return Magazine;
		}
	}
	return nullptr;
}

TArray<UShieldRailShellReceiver*> UShieldRailShellCartComponent::FindGuns() const
{
	TArray<UShieldRailShellReceiver*> Guns;
	const auto Add = [&Guns](AActor* Gun)
	{
		UShieldRailShellReceiver* Receiver = RTSFunctionLibrary::RTSIsValid(Gun)
			? UShieldRailShellReceiver::FindOrAdd(*Gun)
			: nullptr;
		if (IsValid(Receiver))
		{
			Guns.Add(Receiver);
		}
	};
	for (const FShieldRailDriver& Driver : GetTraffic()->GetDrivers())
	{
		const bool bCarriesGun = IsValid(Driver.Car) && not Driver.bIsLeavingShed &&
			Driver.Car->GetKind() != EShieldRailCarKind::Crane && Driver.Car->GetKind() != EShieldRailCarKind::Cart;
		Add(bCarriesGun ? Driver.Car->GetTurret() : nullptr);
	}
	const UGameUnitManager* Units = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(Units))
	{
		return Guns;
	}
	for (ABuildingExpansion* Building : Units->GetPlayerBxps(static_cast<uint8>(GetBase()->GetOwningPlayer())))
	{
		const bool bIsStanding = RTSFunctionLibrary::RTSIsValid(Building) && Building->GetIsStanding();
		// Of the buildings on a plate only the great cannons are served, not the gun on the roof of a factory.
		const bool bIsPlate = GetBase()->GetTenants().ContainsByPredicate([Building](const FShieldRailTenant& Tenant)
		{
			return Tenant.Building.Get() == Building;
		});
		const bool bIsServed = bIsStanding &&
			(not bIsPlate || IsValid(Building->FindComponentByClass<UShieldRailAmmoComponent>()));
		Add(bIsServed ? Building : nullptr);
	}
	return Guns;
}

TOptional<double> UShieldRailShellCartComponent::GetDistanceToEnemy(const FVector& Place) const
{
	TOptional<double> Nearest;
	for (const FVector& Threat : M_Threats)
	{
		Nearest = FMath::Min(Nearest.Get(UE_DOUBLE_BIG_NUMBER), FVector::Dist2D(Threat, Place));
	}
	return Nearest;
}

void UShieldRailShellCartComponent::LookForThreats()
{
	using namespace ShieldRailShellCartPrivate;
	const double Now = GetWorld()->GetTimeSeconds();
	UGameUnitManager* Units = FRTS_Statics::GetGameUnitManager(this);
	if (bM_IsLookingForThreats || Now < M_NextLookForThreats || not IsValid(Units))
	{
		return;
	}
	bM_IsLookingForThreats = true;
	M_NextLookForThreats = Now + ThreatSeconds;
	Units->RequestClosestTargets(
		M_Carts[0].Car->GetActorLocation(), ThreatRadius, ThreatCount, GetBase()->GetOwningPlayer(), ETargetPreference::Tank,
		[WeakThis = TWeakObjectPtr<UShieldRailShellCartComponent>(this)](const TArray<AActor*>& Targets)
		{
			UShieldRailShellCartComponent* This = WeakThis.Get();
			if (not IsValid(This))
			{
				return;
			}
			This->bM_IsLookingForThreats = false;
			This->M_Threats.Reset();
			for (const AActor* Target : Targets)
			{
				if (IsValid(Target))
				{
					This->M_Threats.Add(Target->GetActorLocation());
				}
			}
		});
}
