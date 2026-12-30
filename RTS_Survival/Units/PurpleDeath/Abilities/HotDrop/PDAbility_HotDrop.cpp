// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbility_HotDrop.h"

#include "Components/CapsuleComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/CargoSquad/CargoSquad.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilitySubsystem.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCarrier.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawler.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnitNumbers.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace PDAbilityHotDropStatics
{
	// ---- Balance ----
	constexpr int32 CooldownSeconds = 25;
	// Of the health it has: a controlled drop, so gentler than PDUnitNumbers::Carrier::DropHealthShare when shot down.
	constexpr float HealthKeptShare = 0.7f;

	// ---- The fall ----
	constexpr float Gravity = 980.f;
	constexpr float LeastFallSeconds = 0.4f;
	constexpr float MostFallSeconds = 1.2f;
	// Share of the Carrier's speed that the Crawlers keep on their way down.
	constexpr float MomentumShare = 0.5f;
	// Standing still on flat ground it is down; higher than this, such as over a wall, the pack falls.
	constexpr float LeastHeightStandingCm = 150.f;
	// Slower than this it does not fly.
	constexpr float LeastFlightCms = 50.f;

	// ---- Where they land ----
	// Level reach of one look for navigable ground, and how far off the looked-for height it may be: no roofs.
	constexpr float NavReachCm = 150.f;
	constexpr float NavHeightCm = 300.f;
	constexpr float SearchStepCm = 300.f;
	constexpr int32 SearchRings = 4;
	constexpr int32 PlacesPerRing = 8;
	constexpr float TraceUpCm = 100.f;
	constexpr float TraceDownCm = 6000.f;

	const FPDAbilityRegistrar GRegisterPDHotDrop(
		[](const AActor& Actor) { return Actor.IsA<APDCarrier>(); },
		[]() -> UClass* { return UPDAbility_HotDrop::StaticClass(); });
}

UPDAbility_HotDrop::UPDAbility_HotDrop()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

FText UPDAbility_HotDrop::GetDisplayName() const
{
	return NSLOCTEXT("PDAbility", "HotDropName", "Hot Drop");
}

FText UPDAbility_HotDrop::GetDescription() const
{
	return FText::Format(NSLOCTEXT("PDAbility", "HotDropDescription",
	                               "Drops the Crawlers without landing. They arrive with {0}% of their health lost."),
	                     FText::AsNumber(FMath::RoundToInt((1.f - PDAbilityHotDropStatics::HealthKeptShare) * 100.f)));
}

int32 UPDAbility_HotDrop::GetCooldownSeconds() const
{
	return PDAbilityHotDropStatics::CooldownSeconds;
}

// ---- Rules ----

bool UPDAbility_HotDrop::GetMayDrop(const int32 NumCarried, const bool bIsUnderway, const float HeightCm)
{
	return NumCarried > 0 && (bIsUnderway || HeightCm > PDAbilityHotDropStatics::LeastHeightStandingCm);
}

float UPDAbility_HotDrop::GetFallSeconds(const float HeightCm)
{
	using namespace PDAbilityHotDropStatics;
	const float Seconds = FMath::Sqrt(2.f * FMath::Max(HeightCm, 0.f) / Gravity);
	return FMath::Clamp(Seconds, LeastFallSeconds, MostFallSeconds);
}

FVector UPDAbility_HotDrop::GetFallPlace(const FVector& Start, const FVector& End, const float Share)
{
	const double Passed = FMath::Clamp(static_cast<double>(Share), 0.0, 1.0);
	FVector Place = FMath::Lerp(Start, End, Passed);
	Place.Z = FMath::Lerp(Start.Z, End.Z, FMath::Square(Passed));
	return Place;
}

float UPDAbility_HotDrop::GetDamageOfLanding(const float CurrentHealth)
{
	return FMath::Max(CurrentHealth, 0.f) * (1.f - PDAbilityHotDropStatics::HealthKeptShare);
}

bool UPDAbility_HotDrop::FindLandingPlace(const FVector& Wanted, const FVector& Centre,
                                          const TFunctionRef<bool(const FVector&, FVector&)> Project,
                                          FVector& OutPlace)
{
	using namespace PDAbilityHotDropStatics;
	if (Project(Wanted, OutPlace) || Project(Centre, OutPlace))
	{
		return true;
	}
	for (int32 Ring = 1; Ring <= SearchRings; ++Ring)
	{
		for (int32 Index = 0; Index < PlacesPerRing; ++Index)
		{
			const FRotator Direction(0.f, 360.f / PlacesPerRing * Index, 0.f);
			if (Project(Centre + Direction.Vector() * SearchStepCm * Ring, OutPlace))
			{
				return true;
			}
		}
	}
	return false;
}

// ---- Use ----

bool UPDAbility_HotDrop::CanActivate(const FVector& Point, const AActor* Target) const
{
	const APDCarrier* const Carrier = Cast<APDCarrier>(GetOwner());
	if (not IsValid(Carrier) || Carrier->GetIsLyingDead() || not M_Falls.IsEmpty())
	{
		return false;
	}
	const FVector Place = Carrier->GetActorLocation();
	float Ground = 0.f;
	const float Height = GetGroundHeight(Place, Ground) ? Place.Z - Ground : 0.f;
	const bool bIsUnderway = Carrier->GetIsUnderway()
		|| Carrier->GetVelocity().Size2D() > PDAbilityHotDropStatics::LeastFlightCms;
	return GetMayDrop(Carrier->GetNumCarried(), bIsUnderway, Height);
}

bool UPDAbility_HotDrop::GetGroundHeight(const FVector& Place, float& OutHeight) const
{
	using namespace PDAbilityHotDropStatics;
	const UWorld* const World = GetWorld();
	FHitResult Hit;
	if (not IsValid(World) || not World->LineTraceSingleByChannel(
		Hit, Place + FVector(0.f, 0.f, TraceUpCm), Place - FVector(0.f, 0.f, TraceDownCm), COLLISION_TRACE_LANDSCAPE))
	{
		return false;
	}
	OutHeight = Hit.ImpactPoint.Z;
	return true;
}

bool UPDAbility_HotDrop::FindLandingFor(const APDCarrier& Carrier, ASquadUnit& Unit, const FVector& Start,
                                        FPDHotDropFall& OutFall) const
{
	using namespace PDAbilityHotDropStatics;
	const UNavigationSystemV1* const NavSystem = UNavigationSystemV1::GetCurrent(GetWorld());
	const UCapsuleComponent* const Capsule = Unit.GetCapsuleComponent();
	if (not IsValid(NavSystem) || not IsValid(Capsule))
	{
		return false;
	}
	const ANavigationData* const NavData = NavSystem->GetNavDataForProps(Unit.GetNavAgentPropertiesRef(),
	                                                                     Unit.GetActorLocation());
	const FVector Under = Carrier.GetActorLocation();
	float Ground = Under.Z;
	const bool bHasGround = GetGroundHeight(Under, Ground);
	const FVector Carried = Carrier.GetVelocity() * FVector(MomentumShare, MomentumShare, 0.f)
		* GetFallSeconds(Start.Z - Ground);

	float HeightReach = NavHeightCm;
	const auto Project = [NavSystem, NavData, &HeightReach](const FVector& At, FVector& OutPlace)
	{
		FNavLocation Found;
		const FVector Extent(NavReachCm, NavReachCm, HeightReach);
		if (not NavSystem->ProjectPointToNavigation(At, Found, Extent, NavData))
		{
			return false;
		}
		OutPlace = Found.Location;
		return true;
	};
	const FVector Wanted(Start.X + Carried.X, Start.Y + Carried.Y, Ground);
	FVector Place = FVector::ZeroVector;
	bool bFound = FindLandingPlace(Wanted, FVector(Under.X, Under.Y, Ground), Project, Place);
	if (not bFound && bHasGround)
	{
		// The navigable floor is not the landscape here, such as a bridge: look at any height it may float at.
		HeightReach = PDUnitNumbers::Carrier::HoverCm + PDUnitNumbers::Carrier::ClearanceCm;
		bFound = FindLandingPlace(FVector(Wanted.X, Wanted.Y, Under.Z), Under, Project, Place);
	}
	if (not bFound)
	{
		return false;
	}
	OutFall.Unit = &Unit;
	OutFall.Start = Start;
	OutFall.End = Place + FVector(0.f, 0.f, Capsule->GetScaledCapsuleHalfHeight());
	OutFall.Seconds = GetFallSeconds(Start.Z - OutFall.End.Z);
	return true;
}

bool UPDAbility_HotDrop::PlanFalls(const APDCarrier& Carrier, TArray<ASquadController*>& OutSquads,
                                   TArray<FPDHotDropFall>& OutFalls) const
{
	// What hangs on it: the seats of its cargo say nothing about who sits there.
	TArray<AActor*> Hanging;
	Carrier.GetAttachedActors(Hanging);
	for (AActor* const Actor : Hanging)
	{
		const APDCrawler* const Crawler = Cast<APDCrawler>(Actor);
		ASquadController* const Squad = IsValid(Crawler) ? Crawler->GetSquadControllerChecked().Get() : nullptr;
		if (IsValid(Squad) && IsValid(Squad->FindComponentByClass<UCargoSquad>()))
		{
			OutSquads.AddUnique(Squad);
		}
	}
	for (ASquadController* const Squad : OutSquads)
	{
		for (ASquadUnit* const Unit : Squad->GetSquadUnitsChecked())
		{
			if (not IsValid(Unit))
			{
				continue;
			}
			// One of the pack that found no seat leaves with the others, from under the Carrier.
			const FVector Start = Unit->GetAttachParentActor() == &Carrier
				? Unit->GetActorLocation() : Carrier.GetActorLocation();
			if (not FindLandingFor(Carrier, *Unit, Start, OutFalls.AddDefaulted_GetRef()))
			{
				return false;
			}
		}
	}
	return not OutFalls.IsEmpty();
}

bool UPDAbility_HotDrop::DoAbility(const FVector& Point, AActor* Target)
{
	const APDCarrier* const Carrier = Cast<APDCarrier>(GetOwner());
	TArray<ASquadController*> Squads;
	TArray<FPDHotDropFall> Falls;
	if (not IsValid(Carrier) || not PlanFalls(*Carrier, Squads, Falls))
	{
		return false;
	}
	for (ASquadController* const Squad : Squads)
	{
		if (IsValid(Squad) && ReleaseSquad(*Squad))
		{
			M_HeldSquads.Add(Squad);
		}
	}
	for (const FPDHotDropFall& Fall : Falls)
	{
		const ASquadUnit* const Unit = Fall.Unit.Get();
		// Only who got out of the Carrier falls.
		if (IsValid(Unit) && Unit->GetAttachParentActor() != Carrier)
		{
			StartFall(Fall);
			M_Falls.Add(Fall);
		}
	}
	if (M_Falls.IsEmpty())
	{
		ReleaseHolds();
		return false;
	}
	M_SecondsFalling = 0.f;
	SetAbilityActive(true);
	SetComponentTickEnabled(true);
	return true;
}

bool UPDAbility_HotDrop::ReleaseSquad(ASquadController& Squad)
{
	UCargoSquad* const Riding = Squad.FindComponentByClass<UCargoSquad>();
	ICommands* const Commands = Cast<ICommands>(&Squad);
	if (not IsValid(Riding) || not Riding->GetIsInsideCargo() || Commands == nullptr)
	{
		return false;
	}
	// Frees the seats and gives the card back at once, so a Carrier shot down now does not drop the pack twice.
	constexpr bool bSwapAbilities = true;
	Riding->ExitCargoImmediate(bSwapAbilities);
	// A squad that sits inside may still be busy with getting in; held, that order would take it back up afterwards.
	if (Commands->GetActiveCommandID() == EAbilityID::IdEnterCargo)
	{
		Commands->SetUnitToIdle();
	}
	if (UCommandData* const Orders = Commands->GetIsValidCommandData(); IsValid(Orders))
	{
		Orders->BeginCommandExecutionHold(this);
	}
	return true;
}

void UPDAbility_HotDrop::StartFall(const FPDHotDropFall& Fall) const
{
	ASquadUnit* const Unit = Fall.Unit.Get();
	Unit->Force_TerminateMovement();
	if (UCharacterMovementComponent* const Movement = Unit->GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
		Movement->DisableMovement();
	}
	Unit->SetActorLocation(Fall.Start, false, nullptr, ETeleportType::TeleportPhysics);
}

// ---- The fall ----

void UPDAbility_HotDrop::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                       FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	M_SecondsFalling += DeltaTime;
	for (int32 Index = M_Falls.Num() - 1; Index >= 0; --Index)
	{
		// A copy: landing hurts, and whoever hears of that may end this ability.
		const FPDHotDropFall Fall = M_Falls[Index];
		ASquadUnit* const Unit = Fall.Unit.Get();
		const float Share = M_SecondsFalling / FMath::Max(Fall.Seconds, KINDA_SMALL_NUMBER);
		// One that is killed on the way lies where it would have landed.
		if (IsValid(Unit) && Unit->IsUnitAlive() && Share < 1.f)
		{
			Unit->SetActorLocation(GetFallPlace(Fall.Start, Fall.End, Share), false, nullptr,
			                       ETeleportType::TeleportPhysics);
			continue;
		}
		M_Falls.RemoveAt(Index);
		Land(Fall);
		Index = FMath::Min(Index, M_Falls.Num());
	}
	if (M_Falls.IsEmpty())
	{
		StopAbility();
	}
}

void UPDAbility_HotDrop::Land(const FPDHotDropFall& Fall) const
{
	ASquadUnit* const Unit = Fall.Unit.Get();
	if (not IsValid(Unit))
	{
		return;
	}
	Unit->SetActorLocation(Fall.End, false, nullptr, ETeleportType::TeleportPhysics);
	if (not Unit->IsUnitAlive())
	{
		return;
	}
	if (UCharacterMovementComponent* const Movement = Unit->GetCharacterMovement())
	{
		Movement->SetMovementMode(MOVE_Walking);
	}
	const UHealthComponent* const Health = Unit->FindComponentByClass<UHealthComponent>();
	if (IsValid(Health))
	{
		FDamageEvent DamageEvent;
		// As the bail-out of a cargo does it; TakeDamage of the actor is public.
		static_cast<AActor*>(Unit)->TakeDamage(GetDamageOfLanding(Health->GetCurrentHealth()), DamageEvent, nullptr,
		                                       GetOwner());
	}
}

void UPDAbility_HotDrop::OnDeactivated()
{
	SetComponentTickEnabled(false);
	// The Carrier is removed mid-fall: nobody stays in the air.
	const TArray<FPDHotDropFall> Falls = MoveTemp(M_Falls);
	M_Falls.Reset();
	for (const FPDHotDropFall& Fall : Falls)
	{
		Land(Fall);
	}
	ReleaseHolds();
}

void UPDAbility_HotDrop::ReleaseHolds()
{
	const TArray<TWeakObjectPtr<ASquadController>> Held = MoveTemp(M_HeldSquads);
	M_HeldSquads.Reset();
	for (const TWeakObjectPtr<ASquadController>& Squad : Held)
	{
		ICommands* const Commands = Cast<ICommands>(Squad.Get());
		if (UCommandData* const Orders = Commands ? Commands->GetIsValidCommandData() : nullptr; IsValid(Orders))
		{
			Orders->EndCommandExecutionHold(this);
		}
	}
}

void UPDAbility_HotDrop::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (EndPlayReason != EEndPlayReason::Destroyed)
	{
		// The world goes away: nothing to hurt and no order to start.
		M_Falls.Reset();
		M_HeldSquads.Reset();
	}
	Super::EndPlay(EndPlayReason);
}
