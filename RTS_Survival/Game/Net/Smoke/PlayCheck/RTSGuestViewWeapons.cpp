#include "RTSGuestViewPlayCheck.h"

#if RTS_WITH_MAP_TESTS
#include "Engine/World.h"
#include "EngineUtils.h"
#include "UObject/UnrealType.h"
#include "Components/WidgetComponent.h"
#include "Components/MeshComponent.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventTypes.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/GameUI/Healthbar/AmmoHealthBar/UW_AmmoHealthBar.h"
#include "RTS_Survival/GameUI/Healthbar/AmmoHealthBar/RTSNetAmmoBar.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AttachedRockets/AttachedRockets.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/FlareAimAbility/FlareAimAbilityComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/RifleGrenadeVolley/RifleGrenadeVolleyAimAbilityComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/Airburst/AirburstFragComponent.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Game/Net/Orders/RTSPlacementValidator.h"

namespace RTSGuestViewWeapons
{
	constexpr double Range = 2250.;
	constexpr float Hold = 3.5f;

	bool Aim(AActor& Actor, FVector& Point)
	{
		Point = Actor.GetActorLocation() + Actor.GetActorForwardVector() * Range;
		return FRTSPlacementValidator::Ground(*Actor.GetWorld(), Point);
	}

	template<typename TMount>
	void Collect(const TArray<TMount*>& Mounts, TArray<UWeaponState*>& Guns)
	{
		for (auto* const Mount : Mounts)
		{
			if (IsValid(Mount))
			{
				Guns.Append(Mount->GetWeapons());
			}
		}
	}

	TArray<UWeaponState*> GunsOn(ATankMaster& Tank)
	{
		TArray<UWeaponState*> Guns;
		Collect(Tank.GetTurrets(), Guns);
		Collect(Tank.GetHullWeapons(), Guns);
		Guns.RemoveAll([](const UWeaponState* Gun)
		{
			return not IsValid(Gun) || not IsValid(Gun->GetWeaponOwnerObject())
				|| not IsValid(Gun->GetWeaponMeshComponent());
		});
		return Guns;
	}

	UWeaponState* Tracked(const AActor& Actor)
	{
		// The widget exposes rounds, but only its private binding identifies the right gun on a multi-gun tank.
		const auto* const Binding = FindFProperty<FObjectProperty>(UW_AmmoHealthBar::StaticClass(), TEXT("M_TrackedWeapon"));
		const TInlineComponentArray<UWidgetComponent*> Widgets(&Actor);
		for (const auto* const Widget : Widgets)
		{
			const auto* const Bar = IsValid(Widget) ? Cast<UW_AmmoHealthBar>(Widget->GetUserWidgetObject()) : nullptr;
			if (Binding && IsValid(Bar))
			{
				return Cast<UWeaponState>(Binding->GetObjectPropertyValue_InContainer(Bar));
			}
		}
		return nullptr;
	}

	int32 FlightCount(UWorld& World)
	{
		int32 Count = 0;
		for (TActorIterator<AAirburstFragFlight> It(&World); It; ++It)
		{
			++Count;
		}
		return Count;
	}

	int32 Launched(const URifleGrenadeVolleyAimAbilityComponent& Launcher)
	{
		return Launcher.GetAntiPersonnelLaunched() + Launcher.GetShapedChargesLaunched();
	}

	bool IsRocket(const UWeaponState* Gun)
	{
		return IsValid(Gun) && (Gun->IsA<UWeaponStateRocketProjectile>() || Gun->IsA<UVerticalRocketWeaponState>());
	}

	void StopSalvo(ATankMaster& Tank, const bool bReload)
	{
		const auto Guns = GunsOn(Tank);
		for (auto* const Gun : Guns)
		{
			if (not IsRocket(Gun))
			{
				continue;
			}
			Gun->StopFire(bReload, false);
			if (bReload && IsValid(Gun) && not Gun->IsWeaponFullyLoaded())
			{
				Gun->ForceInstantReload();
			}
		}
	}

	bool FireRack(ATankMaster& Tank)
	{
		auto* const Attached = Tank.FindComponentByClass<UAttachedRockets>();
		if (IsValid(Attached) && not Attached->GetIsDisabled() && Tank.HasAbility(EAbilityID::IdFireRockets))
		{
			Attached->ExecuteFireAllRockets();
			return true;
		}
		FVector Point;
		const auto Guns = GunsOn(Tank);
		if (not Aim(Tank, Point))
		{
			return false;
		}
		auto* const Found = Guns.FindByPredicate(IsRocket);
		auto* const Launcher = Found ? *Found : nullptr;
		if (not IsValid(Launcher) || Launcher->GetCurrentMagCapacity() <= 0
			|| Launcher->GetIsFireRestricted() || Launcher->GetIsReloading())
		{
			return false;
		}
		Launcher->Fire(Point);
		return true;
	}

	ATankMaster* RocketVehicle(FGuestViewSeat& Seat, UWorld& World, const bool bRack)
	{
		using EUnit = EGuestFixture;
		const auto Primary = bRack ? EUnit::Rockets : EUnit::Magazine;
		const auto Backup = bRack ? EUnit::SpareRack : EUnit::SpareMagazine;
		if (not Seat.Units.Contains(Backup))
		{
			const auto Type = bRack ? ETankSubtype::Tank_PZIV_Rockets : ETankSubtype::Tank_Panzerwerfer;
			if (not Seat.Tank(World, Primary, Type))
			{
				return nullptr;
			}
			auto* const First = Cast<ATankMaster>(Seat.Live(Primary));
			const auto Field = bRack ? ERTSNetLookField::Racks : ERTSNetLookField::Magazine;
			if (First && (Seat.Stage != 0 || not FGuestViewSeat::Look(*First, Field).IsEmpty()))
			{
				return First;
			}
		}
		if (not Seat.Tank(World, Backup, ETankSubtype::Tank_Pz38t_R))
		{
			return nullptr;
		}
		auto* const Second = Cast<ATankMaster>(Seat.Live(Backup));
		if (not Second)
		{
			Seat.Finish(false, TEXT("not_rocket_vehicle"));
		}
		return Second;
	}
}

void FGuestViewSeat::Flare(UWorld& World)
{
	if (not Tank(World, EUnit::Scout, ETankSubtype::Tank_Sdkfz_231))
	{
		return;
	}
	auto* const Unit = Live(EUnit::Scout);
	auto* const Launcher = Unit->FindComponentByClass<UFlareAimAbilityComponent>();
	// The guest resolves visuals on its Blueprint. A host-only dynamic component cannot prove this row.
	const auto* const Last = FindFProperty<FWeakObjectProperty>(UFlareAimAbilityComponent::StaticClass(),
		TEXT("M_LastLaunchedFlare"));
	if (not IsValid(Launcher) || not Last)
	{
		return Finish(false, TEXT("no_authored_flare"));
	}
	if (Stage == 0)
	{
		FVector Point;
		if (Last->GetObjectPropertyValue_InContainer(Launcher) || not RTSGuestViewWeapons::Aim(*Unit, Point))
		{
			return Finish(false, TEXT("flare_not_ready"));
		}
		++Stage;
		Waiting = TEXT("flare_timeout");
		Launcher->ExecuteAimAbility(Point);
	}
	if (IsValid(Launcher) && IsValid(Last->GetObjectPropertyValue_InContainer(Launcher)))
	{
		Finish(true, nullptr);
	}
}

void FGuestViewSeat::Grenades(UWorld& World)
{
	auto* const Unit = Live(EUnit::Assault);
	auto* const Launcher = Unit ? Unit->FindComponentByClass<URifleGrenadeVolleyAimAbilityComponent>() : nullptr;
	if (not IsValid(Launcher))
	{
		return Finish(false, TEXT("no_embedded_launcher"));
	}
	if (Stage == 0)
	{
		FVector Point;
		if (not RTSGuestViewWeapons::Aim(*Unit, Point))
		{
			return Finish(false, TEXT("no_volley_ground"));
		}
		++Stage;
		Before = RTSGuestViewWeapons::Launched(*Launcher);
		Waiting = TEXT("volley_timeout");
		Launcher->ExecuteAimAbility(Point);
	}
	if (IsValid(Launcher) && RTSGuestViewWeapons::Launched(*Launcher) > Before)
	{
		Finish(true, nullptr);
	}
}

void FGuestViewSeat::Airburst(UWorld& World)
{
	if (not Tank(World, EUnit::Heavy, ETankSubtype::Tank_KingTiger))
	{
		return;
	}
	auto* const Unit = Live(EUnit::Heavy);
	auto* const Ability = Unit->FindComponentByClass<UAirburstFragComponent>();
	FVector Target;
	if (not IsValid(Ability) || not RTSGuestViewWeapons::Aim(*Unit, Target) || not Ability->CanCast(Target))
	{
		return Finish(false, TEXT("airburst_unavailable"));
	}
	const int32 Flights = RTSGuestViewWeapons::FlightCount(World);
	Ability->Launch(Target);
	Finish(RTSGuestViewWeapons::FlightCount(World) > Flights, TEXT("no_flights"));
}

void FGuestViewSeat::Rockets(UWorld& World)
{
	auto* const Vehicle = RTSGuestViewWeapons::RocketVehicle(*this, World, true);
	if (not Vehicle)
	{
		return;
	}
	const auto Mask = Look(*Vehicle, ERTSNetLookField::Racks);
	if (Mask.IsEmpty())
	{
		return Finish(false, TEXT("no_rack"));
	}
	if (Stage == 0)
	{
		InitialRack = Mask;
		Waiting = TEXT("rack_unchanged");
		if (not RTSGuestViewWeapons::FireRack(*Vehicle))
		{
			return Finish(false, TEXT("no_rocket_weapon"));
		}
		++Stage;
		return;
	}
	if (Stage == 1 && Mask != InitialRack)
	{
		RTSGuestViewWeapons::StopSalvo(*Vehicle, false);
		++Stage;
		Waiting = TEXT("rack_reload_timeout");
		Next = World.GetTimeSeconds() + RTSGuestViewWeapons::Hold;
		return;
	}
	if (Stage == 2 && Mask != InitialRack)
	{
		++Stage;
		RTSGuestViewWeapons::StopSalvo(*Vehicle, true);
		return;
	}
	if (Stage >= 2 && Mask == InitialRack)
	{
		Finish(true, nullptr);
	}
}

void FGuestViewSeat::Reload(UWorld& World)
{
	if (not Tank(World, EUnit::Cannon, ETankSubtype::Tank_PzIV_H))
	{
		return;
	}
	auto* const Vehicle = Cast<ATankMaster>(Live(EUnit::Cannon));
	if (not Vehicle)
	{
		return Finish(false, TEXT("no_tank"));
	}
	if (Before == 0)
	{
		// The guest looks for its new tank once a second and must have it selected before the gun reloads.
		constexpr float SelectTime = 4.f;
		++Before;
		Next = World.GetTimeSeconds() + SelectTime;
		return;
	}
	const auto Guns = RTSGuestViewWeapons::GunsOn(*Vehicle);
	bool bChanged = false;
	for (auto* const Gun : Guns)
	{
		if (Stage == 0 && not Gun->GetIsReloading())
		{
			Gun->Debug_StartReload();
			bChanged |= Gun->GetIsReloading();
		}
		if (Stage != 0)
		{
			Gun->StopFire(true, false);
		}
	}
	if (Stage == 0 && bChanged)
	{
		++Stage;
		Next = World.GetTimeSeconds() + RTSGuestViewWeapons::Hold;
		return;
	}
	Finish(Stage != 0 && not Guns.IsEmpty() && not Guns.ContainsByPredicate([](const UWeaponState* Gun)
	{
		return Gun->GetIsReloading();
	}), TEXT("reload_refused"));
}

void FGuestViewSeat::Experience(UWorld& World)
{
	auto* const Vehicle = Live(EUnit::Cannon);
	auto* const Rank = Vehicle ? Vehicle->FindComponentByClass<URTSExperienceComp>() : nullptr;
	if (not IsValid(Rank))
	{
		return Finish(false, TEXT("no_experience"));
	}
	const int32 Level = Rank->GetCurrentLevel();
	const int32 Needed = Rank->GetCumulativeExperienceNeededForLevel(Level + 1);
	const auto Previous = Look(*Vehicle, ERTSNetLookField::Experience);
	if (Needed <= 1 || Level != INDEX_NONE || Previous.IsEmpty())
	{
		return Finish(false, TEXT("not_fresh"));
	}
	constexpr float Fraction = 0.25f;
	Rank->ReceiveExperience(Needed * Fraction);
	const auto Current = Look(*Vehicle, ERTSNetLookField::Experience);
	Finish(not Current.IsEmpty() && Current != Previous && Rank->GetCurrentLevel() == Level, TEXT("no_progress"));
}

void FGuestViewSeat::Ammo(UWorld& World)
{
	auto* const Vehicle = RTSGuestViewWeapons::RocketVehicle(*this, World, false);
	if (not Vehicle)
	{
		return;
	}
	auto* const Gun = RTSGuestViewWeapons::Tracked(*Vehicle);
	const auto Shown = Look(*Vehicle, ERTSNetLookField::Magazine);
	if (not IsValid(Gun) || not IsValid(Gun->GetWeaponOwnerObject()) || not IsValid(Gun->GetWeaponMeshComponent())
		|| Shown.Num() != RTSNetAmmoBar::Size)
	{
		return Finish(false, TEXT("no_ammo_indicator"));
	}
	constexpr int32 Shots = 3;
	constexpr float FireInterval = 0.75f;
	if (Stage == 0)
	{
		Before = Shown[0];
	}
	if (Stage == Shots || Gun->GetCurrentMagCapacity() <= 1)
	{
		Gun->StopFire(false, false);
		return Finish(Shown[0] < Before && Shown[0] > 0, TEXT("magazine_unchanged"));
	}
	FVector Target;
	if (not RTSGuestViewWeapons::Aim(*Vehicle, Target) || Gun->GetIsFireRestricted())
	{
		return Finish(false, TEXT("cannot_fire"));
	}
	Gun->Fire(Target);
	if (IsValid(Gun))
	{
		Gun->StopFire(false, false);
	}
	++Stage;
	Next = World.GetTimeSeconds() + FireInterval;
}
#endif
