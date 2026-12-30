// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDSwarm.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "PDContactWeaponComponent.h"
#include "PDReach.h"
#include "PDRustBehaviour.h"
#include "PDUnitNumbers.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/TargetPreference/TargetPreference.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/MasterObjects/HealthBase/HPActorObjectsMaster.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/RTSEngagementStance/RTSAggroBehaviour.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/AOE/FRTS_AOE.h"

namespace PDSwarmStatics
{
	constexpr float HuntEverySeconds = 0.4f;
	// The prey has to walk this far before it looks for a new way.
	constexpr double NewWayCm = 150.0;
	// What the weapon aims at is above the feet of its target.
	constexpr float AimHeightCm = 100.f;
	// It dives on what is not further than this outside the reach of its bites.
	constexpr float DiveBeyondCm = 150.f;
}

APDSwarm::APDSwarm(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	BiteWeapon = CreateDefaultSubobject<UPDContactWeaponComponent>(TEXT("BiteWeapon"));
}

ETargetPreference APDSwarm::GetFavourite() const
{
	return ETargetPreference::Infantry;
}

void APDSwarm::SetupWeapons(const int32 OwningPlayer)
{
	if (not IsValid(ChassisMesh) || not IsValid(BiteWeapon))
	{
		return;
	}
	M_BitePoint = NewObject<UStaticMeshComponent>(this, TEXT("BitePoint"));
	M_BitePoint->SetupAttachment(ChassisMesh);
	M_BitePoint->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_BitePoint->SetCanEverAffectNavigation(false);
	M_BitePoint->RegisterComponent();
	constexpr float AllRound = 180.f;
	const FPDSwarmBite Bite = GetBite();
	FPDContact Contact;
	Contact.WeaponName = Bite.WeaponName;
	Contact.ReachCm = Bite.EatRadiusCm;
	Contact.YawDegrees = AllRound;
	Contact.SecondsBetween = Bite.SecondsBetween;
	Contact.HuntRangeCm = Bite.HuntRangeCm;
	BiteWeapon->OnAskIsInReach.BindUObject(this, &APDSwarm::AskIsInReach);
	BiteWeapon->InitContactWeapon(Contact, *ChassisMesh, *M_BitePoint, OwningPlayer);
	// The weapon only finds and keeps the prey. It is the swarm that lies on it and eats.
	BiteWeapon->SetIsHoldingStab(true);
	BiteWeapon->SetTargetPreference(GetFavourite());
	SetupHullWeapon(BiteWeapon);
}

TOptional<bool> APDSwarm::AskIsInReach(const AActor& Target) const
{
	// Ordered to attack it goes there by itself; the drive of a vehicle must not.
	const UCommandData* const Orders = const_cast<APDSwarm*>(this)->GetIsValidCommandData();
	const bool bIsOrdered = IsValid(Orders) && Orders->GetCurrentlyActiveCommandType() == EAbilityID::IdAttack;
	return bIsOrdered || FVector::DistSquared2D(Target.GetActorLocation(), GetActorLocation())
		<= FMath::Square(GetBite().HuntRangeCm);
}

void APDSwarm::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (FRTSNetRole::GetIsConnectedClient(*this) || not IsUnitAlive() || not IsValid(BiteWeapon))
	{
		return;
	}
	M_SecondsToHunt -= DeltaSeconds;
	if (M_SecondsToHunt <= 0.f)
	{
		M_SecondsToHunt = PDSwarmStatics::HuntEverySeconds;
		Hunt();
	}
	M_SecondsToBite -= DeltaSeconds;
	if (M_SecondsToBite <= 0.f)
	{
		M_SecondsToBite = GetBite().SecondsBetween;
		BiteAllUnderIt();
	}
}

bool APDSwarm::GetMayHunt() const
{
	const UCommandData* const Orders = const_cast<APDSwarm*>(this)->GetIsValidCommandData();
	const EAbilityID Order = IsValid(Orders) ? Orders->GetCurrentlyActiveCommandType() : EAbilityID::IdIdle;
	return Order == EAbilityID::IdAttack
		|| (Order == EAbilityID::IdIdle && GetEngagementStance() != ERTSAggroBehaviour::Stance_HoldPosition);
}

void APDSwarm::Hunt()
{
	const AActor* const Target = BiteWeapon->GetCurrentTargetActor();
	if (not IsValid(Target) || not GetMayHunt())
	{
		StopOnItsOwn();
		M_HuntGoal = FVector::ZeroVector;
		return;
	}
	// Ordered to attack a squad the target is the whole squad, whose place is between its soldiers.
	const FVector Goal = PDReach::FindNearestBody(*Target, GetActorLocation()).GetActorLocation();
	const bool bIsOnItsWay = FVector::DistSquared2D(Goal, M_HuntGoal) < FMath::Square(PDSwarmStatics::NewWayCm);
	if (bIsOnItsWay)
	{
		return;
	}
	M_HuntGoal = Goal;
	(void)GoOnItsOwn(Goal);
}

FVector APDSwarm::GetMouth() const
{
	FVector Mouth = GetActorLocation();
	// On top of a wall it still eats who stands beside it.
	Mouth.Z = FMath::Min(Mouth.Z, (Mouth.Z + GetFloorHeight()) * 0.5);
	return Mouth;
}

void APDSwarm::BiteAllUnderIt()
{
	if (not GetIsValidRTSComponent())
	{
		return;
	}
	const TWeakObjectPtr<APDSwarm> WeakThis = this;
	// A unit is found once for each of its parts.
	const TSharedRef<TSet<TWeakObjectPtr<AActor>>> Eaten = MakeShared<TSet<TWeakObjectPtr<AActor>>>();
	FRTS_AOE::ApplyToActorsAsync(this, GetMouth(), GetBite().EatRadiusCm * M_BiteReachShare,
	                             FAoeInstigator::HostilesOf(GetRTSComponent()->GetOwningPlayer()),
	                             [WeakThis, Eaten](AActor& Food)
	                             {
		                             if (WeakThis.IsValid() && not Eaten->Contains(&Food))
		                             {
			                             Eaten->Add(&Food);
			                             WeakThis->Bite(Food);
		                             }
	                             });
}

void APDSwarm::Bite(AActor& Food)
{
	const FPDSwarmBite Bite = GetBite();
	float DamagePerSecond = 0.f;
	if (Food.IsA<ASquadUnit>())
	{
		DamagePerSecond = Bite.SoldierDamagePerSecond;
	}
	else if (Food.IsA<ATankMaster>())
	{
		DamagePerSecond = Bite.VehicleDamagePerSecond;
	}
	else if (Food.IsA<AHPActorObjectsMaster>())
	{
		DamagePerSecond = Bite.BuildingDamagePerSecond;
	}
	if (DamagePerSecond <= 0.f || not IsUnitAlive())
	{
		return;
	}
	const bool bWasAlive = Food.IsUnitAlive();
	// Read before the hit: what dies takes itself apart.
	const int32 FoodPlayer = FRTSPlayers::GetOwningPlayerOfActor(&Food);
	const float FoodLifeSpan = Food.GetLifeSpan();
	BiteWeapon->HurtThroughArmor(Food, DamagePerSecond * Bite.SecondsBetween * M_BiteShare);
	OnEats(Food);
	if (bWasAlive && not Food.IsUnitAlive())
	{
		OnBiteKilled.Broadcast(Food, FoodPlayer, FoodLifeSpan);
	}
}

TOptional<FVector> APDSwarm::FindVictim() const
{
	using namespace PDSwarmStatics;
	if (M_FeedPoint.IsSet())
	{
		return M_FeedPoint;
	}
	if (not IsValid(BiteWeapon))
	{
		return {};
	}
	// By where it aims: a guest does not know the target itself.
	const FVector Aim = BiteWeapon->GetAimPoint();
	const FPDSwarmBite Bite = GetBite();
	if (Aim.IsNearlyZero()
		|| FVector::DistSquared2D(Aim, GetActorLocation()) > FMath::Square(Bite.EatRadiusCm + DiveBeyondCm))
	{
		return {};
	}
	return FVector(Aim.X, Aim.Y, Aim.Z - AimHeightCm);
}

// ---- Purple Swarm ----

FPDHull APDPurpleSwarm::GetHull() const
{
	using namespace PDUnitNumbers::PurpleSwarm;
	return {ETankSubtype::Tank_PD_PurpleSwarm, Armor, Armor, Armor};
}

FPDSwarmBite APDPurpleSwarm::GetBite() const
{
	using namespace PDUnitNumbers::PurpleSwarm;
	return {TEXT("PD_PurpleSwarmBite"), HuntRangeCm, EatRadiusCm, SecondsBetweenBites, SoldierDamagePerSecond,
	        VehicleDamagePerSecond, BuildingDamagePerSecond};
}

FPDCloudWeakness APDPurpleSwarm::GetWeakness() const
{
	using namespace PDUnitNumbers::PurpleSwarm;
	return {FireFelt, BlastFelt, DirectFelt};
}

float APDPurpleSwarm::GetClearanceCm() const { return PDUnitNumbers::PurpleSwarm::ClearanceCm; }
float APDPurpleSwarm::GetAccelerationCms() const { return PDUnitNumbers::PurpleSwarm::AccelerationCms; }
float APDPurpleSwarm::GetRiseCms() const { return PDUnitNumbers::PurpleSwarm::RiseCms; }

// ---- Rust Swarm ----

FPDHull APDRustSwarm::GetHull() const
{
	using namespace PDUnitNumbers::RustSwarm;
	return {ETankSubtype::Tank_PD_RustSwarm, Armor, Armor, Armor};
}

FPDSwarmBite APDRustSwarm::GetBite() const
{
	using namespace PDUnitNumbers::RustSwarm;
	return {TEXT("PD_RustSwarmBite"), HuntRangeCm, EatRadiusCm, SecondsBetweenBites, SoldierDamagePerSecond,
	        VehicleDamagePerSecond, BuildingDamagePerSecond};
}

FPDCloudLook APDRustSwarm::GetLook() const
{
	FPDCloudLook Look = Super::GetLook();
	Look.DiveRadiusCm = 300.f;
	Look.DiveHeightCm = 250.f;
	return Look;
}

FPDCloudWeakness APDRustSwarm::GetWeakness() const
{
	using namespace PDUnitNumbers::RustSwarm;
	return {FireFelt, BlastFelt, DirectFelt};
}

ETargetPreference APDRustSwarm::GetFavourite() const
{
	return ETargetPreference::Tank;
}

void APDRustSwarm::OnEats(AActor& Food) const
{
	UPDRustBehaviour::ApplyTo(Food);
}

float APDRustSwarm::GetClearanceCm() const { return PDUnitNumbers::RustSwarm::ClearanceCm; }
float APDRustSwarm::GetAccelerationCms() const { return PDUnitNumbers::RustSwarm::AccelerationCms; }
float APDRustSwarm::GetRiseCms() const { return PDUnitNumbers::RustSwarm::RiseCms; }
