// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbility_Charge.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "PDAbility_ChargeNumbers.h"
#include "PDAbility_ChargeRoll.h"
#include "PDAbility_ChargeWorld.h"
#include "RTS_Survival/Behaviours/Derived/Suppression/InfantryKnockdown.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/HealthInterface/HealthBarOwner.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/TowMechanic/TowedActor/TowedActor.h"
#include "RTS_Survival/RTSComponents/TowMechanic/VehicleTow/VehicleTow.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/Aircraft/AircraftState/AircraftState.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilitySubsystem.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDVehicleLegsAnimInstance.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDContactWeaponComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDRam.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

namespace
{
	const FPDAbilityRegistrar GRegisterPDCharge(
		[](const AActor& Actor) { return Actor.IsA<APDRam>(); },
		[]() -> UClass* { return UPDAbility_Charge::StaticClass(); });
}

namespace PDAbilityChargeStatics
{
	// An aircraft on the ground has no hull to measure; its wings reach about this far.
	constexpr float AircraftReachCm = 300.f;
	constexpr float NearVehicleCm = 3000.f;
	constexpr float SameLevelCm = 350.f;
	constexpr float SoldierRoomCm = 60.f;
	constexpr float LungeSeconds = 0.6f;

	/** Whether this vehicle may be thrown at all; its weight is asked with the landing. */
	bool GetCanBeRolled(ATankMaster& Victim)
	{
		const ATrackedTankMaster* const Tracked = Cast<ATrackedTankMaster>(&Victim);
		// Trains are not tracked; dug in, laying a bridge or standing on its supports it cannot be pushed.
		if (not IsValid(Tracked) || not Tracked->GetCanBePushedAside())
		{
			return false;
		}
		const ANomadicVehicle* const Nomadic = Cast<ANomadicVehicle>(&Victim);
		if (IsValid(Nomadic) && not Nomadic->GetIsInTruckMode())
		{
			return false;
		}
		const URTSComponent* const RTS = Victim.GetRTSComponent();
		if (not IsValid(Nomadic) && IsValid(RTS)
			&& PDAbilityChargeRules::GetWeight(RTS->GetSubtypeAsTankSubtype()) == EPDRamWeight::Fixed)
		{
			return false;
		}
		// A hitch with something on it would be torn or dragged through the roll.
		const UVehicleTowComponent* const Tow = Victim.FindComponentByClass<UVehicleTowComponent>();
		const UTowedActorComponent* const Towed = Victim.FindComponentByClass<UTowedActorComponent>();
		return (not IsValid(Tow) || Tow->IsTowFree()) && (not IsValid(Towed) || Towed->IsTowFree());
	}

	/** @return The hull of the Ram at a place on its way, stretched a little past its bow. */
	FPDRamRect MakeBow(const ATankMaster& Ram, const FVector& Place, const FVector& Direction)
	{
		const FTransform At(Direction.Rotation().Quaternion(), Place, Ram.GetActorScale3D());
		FPDRamRect Bow = PDAbilityChargeWorld::GetHullRectAt(Ram, At);
		Bow.Center += Bow.Forward * (PDAbilityChargeNumbers::BowReachCm * 0.5f);
		Bow.HalfLength += PDAbilityChargeNumbers::BowReachCm * 0.5f;
		return Bow;
	}
}

UPDAbility_Charge::UPDAbility_Charge()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	// After the timers: the vehicle's own checks must not have the last word in a frame.
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

FText UPDAbility_Charge::GetDisplayName() const
{
	return NSLOCTEXT("PDAbility", "ChargeName", "Charge");
}

FText UPDAbility_Charge::GetDescription() const
{
	return NSLOCTEXT("PDAbility", "ChargeDescription",
	                 "A short straight rush. Throws infantry aside and rolls hostile vehicles out of the way; the "
	                 "lighter they are, the further. Very heavy and dug-in vehicles take the blow and stop the Ram.");
}

int32 UPDAbility_Charge::GetCooldownSeconds() const
{
	return PDAbilityChargeNumbers::CooldownSeconds;
}

float UPDAbility_Charge::GetRangeCm() const
{
	return PDAbilityChargeNumbers::LongestRushCm;
}

bool UPDAbility_Charge::CanActivate(const FVector& /*Point*/, const AActor* /*Target*/) const
{
	// Asking whether it lives is not const in this code base; nothing is changed.
	ATankMaster* const Ram = Cast<ATankMaster>(GetOwner());
	return IsValid(Ram) && not GetIsAbilityActive() && Ram->IsUnitAlive() && Ram->GetIsOnGround()
		&& not Ram->GetIsSwallowed() && Ram->GetAttachParentActor() == nullptr
		&& UPDAbility_ChargeRoll::FindOn(*Ram) == nullptr;
}

bool UPDAbility_Charge::DoAbility(const FVector& Point, AActor* /*Target*/)
{
	using namespace PDAbilityChargeNumbers;
	ATankMaster* const Ram = Cast<ATankMaster>(GetOwner());
	ICommands* const Commands = GetOwnerCommands();
	if (not IsValid(Ram) || Commands == nullptr)
	{
		return false;
	}
	const FVector Start = Ram->GetActorLocation();
	FVector Direction = (Point - Start).GetSafeNormal2D();
	if (Direction.IsNearlyZero())
	{
		Direction = Ram->GetActorForwardVector().GetSafeNormal2D();
	}
	const float Wanted = PDAbilityChargeRules::GetRushLengthCm(FVector::Dist2D(Start, Point));
	const float Length = PDAbilityChargeWorld::GetClearRushCm(*Ram, Direction, Wanted);
	FVector Ground;
	FVector Normal;
	if (Length < LeastUsefulRushCm || not PDAbilityChargeWorld::TraceGround(*Ram, Start, Ground, Normal))
	{
		return false;
	}
	// The charge is an order: what it did before is dropped. Orders given during it end it.
	Commands->SetUnitToIdle();
	M_Start = Start;
	M_Direction = Direction;
	M_Length = Length;
	M_Travelled = 0.f;
	M_Speed = 0.f;
	M_Elapsed = 0.f;
	M_PauseSeconds = 0.f;
	M_RideHeight = Start.Z - Ground.Z;
	M_StartYaw = Ram->GetActorRotation().Yaw;
	const float Turn = FMath::Abs(FMath::FindDeltaAngleDegrees(M_StartYaw, Direction.Rotation().Yaw));
	M_WindupSeconds = FMath::Max(ShortestWindupSeconds, Turn / WindupTurnDegreesPerSecond);
	M_Struck.Reset();
	M_Hold.Take(*Ram, *this);
	if (FOnUnitDies* const Dies = Ram->GetOnUnitDiesDelegate())
	{
		M_DeathHandle = Dies->AddUObject(this, &UPDAbility_Charge::OnRamDies);
	}
	SetAbilityActive(true);
	SetComponentTickEnabled(true);
	return true;
}

void UPDAbility_Charge::OnRamDies()
{
	StopAbility();
}

void UPDAbility_Charge::OnDeactivated()
{
	SetComponentTickEnabled(false);
	M_Struck.Reset();
	ATankMaster* const Ram = Cast<ATankMaster>(GetOwner());
	const UWorld* const World = GetWorld();
	if (not IsValid(Ram) || Ram->IsActorBeingDestroyed() || World == nullptr || World->bIsTearingDown)
	{
		M_Hold.Forget();
		return;
	}
	if (FOnUnitDies* const Dies = Ram->GetOnUnitDiesDelegate())
	{
		Dies->Remove(M_DeathHandle);
	}
	if (Ram->GetIsSwallowed())
	{
		M_Hold.Release(EPDRamRelease::Swallowed);
		return;
	}
	M_Hold.Release(Ram->IsUnitAlive() ? EPDRamRelease::Alive : EPDRamRelease::Dead);
}

void UPDAbility_Charge::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                      FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ATankMaster* const Ram = Cast<ATankMaster>(GetOwner());
	ICommands* const Commands = GetOwnerCommands();
	// A new order waits in the queue until the hold ends, so end it now.
	if (not IsValid(Ram) || Commands == nullptr || not Ram->IsUnitAlive() || Ram->GetIsSwallowed()
		|| Ram->GetAttachParentActor() != nullptr || Commands->GetActiveCommandID() != EAbilityID::IdIdle)
	{
		StopAbility();
		return;
	}
	M_Elapsed += DeltaTime;
	if (M_Elapsed < M_WindupSeconds)
	{
		TickWindup(*Ram);
		return;
	}
	TickRush(*Ram, DeltaTime);
}

void UPDAbility_Charge::TickWindup(ATankMaster& Ram)
{
	const float Alpha = FMath::SmoothStep(0.f, 1.f, M_Elapsed / M_WindupSeconds);
	FRotator Rotation = Ram.GetActorRotation();
	Rotation.Yaw = M_StartYaw + FMath::FindDeltaAngleDegrees(M_StartYaw, M_Direction.Rotation().Yaw) * Alpha;
	Ram.SetActorRotation(Rotation, ETeleportType::TeleportPhysics);
}

void UPDAbility_Charge::TickRush(ATankMaster& Ram, const float DeltaTime)
{
	using namespace PDAbilityChargeNumbers;
	if (M_PauseSeconds > 0.f)
	{
		// The weight of the blow, and time for what it threw to get out of the way.
		M_PauseSeconds -= DeltaTime;
		return;
	}
	M_Speed = FMath::Min(M_Speed + RushAccelerationCms * DeltaTime, RushSpeedCms);
	const float Next = FMath::Min(M_Travelled + M_Speed * DeltaTime, M_Length);
	FVector Place = M_Start + M_Direction * Next;
	Place.Z = Ram.GetActorLocation().Z;
	// Before it moves there, so that nothing is inside its hull.
	const FPDRamRect Bow = PDAbilityChargeStatics::MakeBow(Ram, Place, M_Direction);
	StrikeSoldiers(Ram, Bow);
	const bool bGoesOn = StrikeVehicles(Ram, Bow) && StrikeAircraft(Ram, Bow);
	// A blow may have come back at the Ram.
	if (not GetIsAbilityActive())
	{
		return;
	}
	if (not bGoesOn)
	{
		StopAbility();
		return;
	}
	FVector Ground;
	FVector Normal = FVector::UpVector;
	if (PDAbilityChargeWorld::TraceGround(Ram, Place, Ground, Normal))
	{
		Place.Z = Ground.Z + M_RideHeight;
	}
	const FQuat Rotation = FRotationMatrix::MakeFromZX(Normal, M_Direction).ToQuat();
	Ram.SetActorLocationAndRotation(Place, Rotation, false, nullptr, ETeleportType::TeleportPhysics);
	M_Travelled = Next;
	if (M_Travelled >= M_Length)
	{
		StopAbility();
	}
}

bool UPDAbility_Charge::StrikeVehicles(ATankMaster& Ram, const FPDRamRect& Bow)
{
	using namespace PDAbilityChargeStatics;
	const UWorld* const World = Ram.GetWorld();
	const FVector Location = Ram.GetActorLocation();
	// Collected first: a blow can destroy actors.
	TArray<TWeakObjectPtr<ATankMaster>> Hit;
	for (TActorIterator<ATankMaster> It(World); It; ++It)
	{
		ATankMaster* const Other = *It;
		if (Other == &Ram || not Other->IsUnitAlive() || not Other->GetIsOnGround() || Other->GetIsSwallowed()
			|| Other->GetAttachParentActor() != nullptr || not Other->GetActorEnableCollision())
		{
			continue;
		}
		const FVector Delta = Other->GetActorLocation() - Location;
		if (Delta.SizeSquared2D() > FMath::Square(NearVehicleCm) || FMath::Abs(Delta.Z) > SameLevelCm)
		{
			continue;
		}
		const FPDRamRect Hull = PDAbilityChargeWorld::GetTakenRect(*Other);
		// What is beside or behind it is not rammed.
		if (FVector2D::DotProduct(Hull.Center - FVector2D(Location), FVector2D(M_Direction)) > 0.f
			&& Bow.GetOverlaps(Hull))
		{
			Hit.Add(Other);
		}
	}
	for (const TWeakObjectPtr<ATankMaster>& Other : Hit)
	{
		if (not Other.IsValid())
		{
			continue;
		}
		// Struck before and still there, or landed in the way: it is solid now.
		if (M_Struck.Contains(Other.Get()) || UPDAbility_ChargeRoll::FindOn(*Other) != nullptr)
		{
			return false;
		}
		M_Struck.Add(Other.Get());
		if (not StrikeVehicle(Ram, *Other))
		{
			return false;
		}
		M_Speed = 0.f;
		M_PauseSeconds = PDAbilityChargeNumbers::ImpactPauseSeconds;
	}
	return true;
}

bool UPDAbility_Charge::StrikeVehicle(ATankMaster& Ram, ATankMaster& Victim)
{
	using namespace PDAbilityChargeStatics;
	// Its own side is neither hurt nor shoved; the Ram stops short of it.
	if (not FRTSPlayers::AreHostile(GetOwnerPlayer(), FRTSPlayers::GetOwningPlayerOfActor(&Victim)))
	{
		return false;
	}
	if (const APDRam* const Creature = Cast<APDRam>(&Ram))
	{
		if (UPDVehicleLegsAnimInstance* const Legs = Creature->GetLegs())
		{
			Legs->PlayLunge(Victim.GetActorLocation(), LungeSeconds);
		}
	}
	// The landing is chosen before the blow: nothing may move a vehicle that has nowhere to go.
	FPDRamRollPath Path;
	const FPDRamRect Way = [this, &Ram]()
	{
		const FPDRamRect Hull = PDAbilityChargeWorld::GetHullRectAt(Ram, Ram.GetActorTransform());
		FPDRamRect Result;
		Result.Forward = FVector2D(M_Direction);
		Result.Center = FVector2D(M_Start) + Result.Forward * (M_Length * 0.5f);
		Result.HalfLength = M_Length * 0.5f + Hull.HalfLength;
		Result.HalfWidth = Hull.HalfWidth;
		return Result;
	}();
	const bool bCanRoll = GetCanBeRolled(Victim)
		&& PDAbilityChargeWorld::FindRollPath(Victim, Ram, M_Direction, Way, Path);
	const TWeakObjectPtr<ATankMaster> Survivor(&Victim);
	Hurt(Ram, Victim, PDAbilityChargeNumbers::VehicleDamage);
	// A wreck stays where it died and is as solid as any.
	if (not bCanRoll || not Survivor.IsValid() || not Survivor->IsUnitAlive())
	{
		return false;
	}
	const float Distance = FVector::Dist2D(Path.StartCenter, Path.EndCenter);
	UPDAbility_ChargeRoll::StartOn(*Survivor, Path, PDAbilityChargeRules::GetRollSeconds(Distance));
	return true;
}

bool UPDAbility_Charge::StrikeAircraft(ATankMaster& Ram, const FPDRamRect& Bow)
{
	using namespace PDAbilityChargeStatics;
	const FPDRamRect Reach = Bow.Expanded(AircraftReachCm);
	TArray<TWeakObjectPtr<AAircraftMaster>> Hit;
	for (TActorIterator<AAircraftMaster> It(Ram.GetWorld()); It; ++It)
	{
		if (It->GetLandedState() == EAircraftLandingState::Landed && It->IsUnitAlive() && not M_Struck.Contains(*It)
			&& FMath::Abs(It->GetActorLocation().Z - Ram.GetActorLocation().Z) <= SameLevelCm
			&& Reach.GetContains(FVector2D(It->GetActorLocation()))
			&& FRTSPlayers::AreHostile(GetOwnerPlayer(), FRTSPlayers::GetOwningPlayerOfActor(*It)))
		{
			Hit.Add(*It);
		}
	}
	for (const TWeakObjectPtr<AAircraftMaster>& Aircraft : Hit)
	{
		if (Aircraft.IsValid())
		{
			M_Struck.Add(Aircraft.Get());
			Hurt(Ram, *Aircraft, PDAbilityChargeNumbers::VehicleDamage);
		}
	}
	return Hit.IsEmpty();
}

void UPDAbility_Charge::StrikeSoldiers(ATankMaster& Ram, const FPDRamRect& Bow)
{
	using namespace PDAbilityChargeStatics;
	const FPDRamRect Room = Bow.Expanded(SoldierRoomCm);
	const FVector Location = Ram.GetActorLocation();
	TArray<TWeakObjectPtr<ASquadUnit>> Hit;
	for (TActorIterator<ASquadUnit> It(Ram.GetWorld()); It; ++It)
	{
		ASquadUnit* const Soldier = *It;
		const UCapsuleComponent* const Capsule = Soldier->GetCapsuleComponent();
		if (not Soldier->IsUnitAlive() || M_Struck.Contains(Soldier) || Soldier->GetAttachParentActor() != nullptr
			|| Soldier->GetIsSquadInsideCargo() || not IsValid(Capsule) || not Capsule->IsCollisionEnabled()
			|| FMath::Abs(Soldier->GetActorLocation().Z - Location.Z) > SameLevelCm
			|| not Room.GetContains(FVector2D(Soldier->GetActorLocation())))
		{
			continue;
		}
		Hit.Add(Soldier);
	}
	TMap<ASquadController*, TArray<ASquadUnit*>> Thrown;
	for (const TWeakObjectPtr<ASquadUnit>& Soldier : Hit)
	{
		if (not Soldier.IsValid())
		{
			continue;
		}
		M_Struck.Add(Soldier.Get());
		const bool bHostile = FRTSPlayers::AreHostile(GetOwnerPlayer(), Soldier->GetOwningPlayer());
		if (bHostile)
		{
			Hurt(Ram, *Soldier, PDAbilityChargeNumbers::InfantryDamage);
		}
		// The crew of a gun and men in a trench keep their place.
		if (not Soldier.IsValid() || not Soldier->IsUnitAlive() || Soldier->GetStaysInPlaceWhenSuppressed())
		{
			continue;
		}
		if (bHostile && Soldier->GetHasSquadController())
		{
			Thrown.FindOrAdd(Soldier->GetSquadControllerChecked().Get()).Add(Soldier.Get());
		}
	}
	FInfantryKnockdown::KnockDownSquads(Thrown, Location);
	// After the knockdown, which stops them where they stand. Own soldiers are only shoved.
	for (const TWeakObjectPtr<ASquadUnit>& Soldier : Hit)
	{
		if (not Soldier.IsValid() || not Soldier->IsUnitAlive() || Soldier->GetStaysInPlaceWhenSuppressed())
		{
			continue;
		}
		const float Side = PDAbilityChargeRules::GetSideSign(FVector2D(Location), FVector2D(M_Direction),
		                                                     FVector2D(Soldier->GetActorLocation()));
		const FVector Aside(-M_Direction.Y * Side, M_Direction.X * Side, 0.f);
		Soldier->LaunchCharacter(Aside * PDAbilityChargeNumbers::InfantrySideCms
		                         + FVector(0.f, 0.f, PDAbilityChargeNumbers::InfantryUpCms), true, true);
	}
}

void UPDAbility_Charge::Hurt(ATankMaster& Ram, AActor& Target, const float Damage) const
{
	const APDRam* const Creature = Cast<APDRam>(&Ram);
	if (UPDContactWeaponComponent* const Weapon = IsValid(Creature) ? Creature->GetContactWeapon() : nullptr)
	{
		// Through the armour, and a kill counts as the Ram's.
		Weapon->HurtThroughArmor(Target, Damage);
	}
}
