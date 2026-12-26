// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailShellReceiver.h"

#include "Engine/World.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailAmmoComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailMeetings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTrafficComponent.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"
#include "ShieldRailCannonReceiver.h"
#include "ShieldRailMagazineSettings.h"
#include "ShieldRailShellBehaviours.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailShells, Log, All);

namespace ShieldRailShellReceiverPrivate
{
	// The last shot of a burst leaves the barrel a little after its rounds are counted.
	constexpr float LookSeconds = 0.5f;

	bool GetIsBigEnough(const UWeaponState& Weapon)
	{
		return Weapon.GetRawWeaponData().WeaponCalibre >= GetDefault<UShieldRailMagazineSettings>()->SmallestCalibre;
	}

	/** The same shells as in FShellVfxOverwrites: only from these a weapon can change its effects. */
	bool GetCanChangeEffects(const EWeaponShellType UsualShell)
	{
		return UsualShell == EWeaponShellType::Shell_AP || UsualShell == EWeaponShellType::Shell_APHE ||
			UsualShell == EWeaponShellType::Shell_APHEBC || UsualShell == EWeaponShellType::Shell_Railgun;
	}
}

UShieldRailShellReceiver* UShieldRailShellReceiver::FindOrAdd(AActor& Gun)
{
	UShieldRailShellReceiver* Receiver = Gun.FindComponentByClass<UShieldRailShellReceiver>();
	if (IsValid(Receiver))
	{
		return Receiver;
	}
	const bool bHasOwnCar = IsValid(Gun.FindComponentByClass<UShieldRailAmmoComponent>());
	Receiver = NewObject<UShieldRailShellReceiver>(
		&Gun, bHasOwnCar ? UShieldRailCannonReceiver::StaticClass() : UShieldRailShellReceiver::StaticClass());
	if (Receiver->GetWeapons().IsEmpty())
	{
		return nullptr;
	}
	Receiver->RegisterComponent();
	Gun.AddInstanceComponent(Receiver);
	return Receiver;
}

void UShieldRailShellReceiver::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(GetWorld()))
	{
		GetWorld()->GetTimerManager().ClearTimer(M_LookTimer);
	}
	for (const FLoaded& Loaded : M_Loaded)
	{
		if (UWeaponState* Weapon = Loaded.Weapon.Get())
		{
			Weapon->OnMagConsumed.Remove(Loaded.Watch);
		}
	}
	M_Loaded.Reset();
	Super::EndPlay(EndPlayReason);
}

TArray<UWeaponState*> UShieldRailShellReceiver::GetWeapons() const
{
	TArray<UWeaponState*> Weapons;
	if (const ABuildingExpansion* Building = Cast<ABuildingExpansion>(GetOwner()))
	{
		Weapons = Building->GetAllWeapons();
	}
	else if (ACPPTurretsMaster* Turret = Cast<ACPPTurretsMaster>(GetOwner()))
	{
		Weapons = Turret->GetWeapons();
	}
	// The turret of a gun car is of this other class.
	else if (AStandaloneTurret* Standalone = Cast<AStandaloneTurret>(GetOwner()))
	{
		Weapons = Standalone->GetWeapons();
	}
	Weapons.RemoveAll([](const UWeaponState* Weapon)
	{
		return not IsValid(Weapon) || not ShieldRailShellReceiverPrivate::GetIsBigEnough(*Weapon);
	});
	return Weapons;
}

bool UShieldRailShellReceiver::GetWantsShells(const EShieldRailShellKind Kind) const
{
	return not GetIsLoaded() && GetWeapons().ContainsByPredicate([Kind](const UWeaponState* Weapon)
	{
		return ShieldRailShellRules::FindShellType(Kind, Weapon->GetRawWeaponData().ShellType).IsSet();
	});
}

TOptional<FVector> UShieldRailShellReceiver::FindUnloadPlace(
	const UShieldRailTrafficComponent& Traffic, const double ReachCentimetres) const
{
	const FVector Gun = GetOwner()->GetActorLocation();
	const bool bIsOnCar = IsValid(Traffic.FindCarOfTurret(GetOwner()));
	// Beside a building the cart may stand as near as the track goes; behind a car it keeps its distance.
	const double Nearest = bIsOnCar ? ShieldRailMeetings::SafeDistance : 0.0;
	TOptional<FVector> Best;
	double BestDistance = ReachCentimetres;
	for (const FTransform& Place : Traffic.GetCartPlaces())
	{
		const double Distance = FVector::Dist2D(Place.GetLocation(), Gun);
		if (Distance >= Nearest && Distance < BestDistance)
		{
			Best = Place.GetLocation();
			BestDistance = Distance;
		}
	}
	return Best;
}

void UShieldRailShellReceiver::Receive(const EShieldRailShellKind Kind)
{
	if (GetIsLoaded())
	{
		return;
	}
	M_LoadedKind = Kind;
	for (UWeaponState* Weapon : GetWeapons())
	{
		const TOptional<EWeaponShellType> Shell =
			ShieldRailShellRules::FindShellType(Kind, Weapon->GetRawWeaponData().ShellType);
		if (Shell.IsSet())
		{
			LoadWeapon(*Weapon, Kind, Shell.GetValue());
		}
	}
	if (not GetIsLoaded())
	{
		return;
	}
	ShowSign(true);
	GetWorld()->GetTimerManager().SetTimer(M_LookTimer, this, &UShieldRailShellReceiver::CleanUp,
	                                       ShieldRailShellReceiverPrivate::LookSeconds, true);
	UE_LOG(LogShieldRailShells, Log, TEXT("SHIELD_RAIL_SHELLS gun=%s kind=%d weapons=%d shots=%d"),
	       *GetOwner()->GetName(), static_cast<int32>(Kind), M_Loaded.Num(), GetShotsLeft());
}

void UShieldRailShellReceiver::LoadWeapon(
	UWeaponState& Weapon, const EShieldRailShellKind Kind, const EWeaponShellType Shell)
{
	const UShieldRailMagazineSettings& Settings = *GetDefault<UShieldRailMagazineSettings>();
	const FWeaponData& Data = Weapon.GetRawWeaponData();
	FLoaded& Loaded = M_Loaded.AddDefaulted_GetRef();
	Loaded.Weapon = &Weapon;
	Loaded.UsualShell = Data.ShellType;
	Loaded.Shell = Shell;
	Loaded.UsualGroundFire = Data.GroundFire;
	Loaded.Salvo.ShotsLeft = ShieldRailShellRules::GetSalvoShots(Data.MagCapacity);
	Loaded.Salvo.LastRounds = Weapon.GetCurrentMagCapacity();
	const bool bIsSameShell = Shell == Data.ShellType;
	const int32 KindIndex = static_cast<int32>(Kind);
	const float Usual = Settings.ExtraDamage.IsValidIndex(KindIndex) ? Settings.ExtraDamage[KindIndex] : 0.f;
	Loaded.Extra.Damage = Data.BaseDamage * (bIsSameShell ? Settings.ExtraDamageOfSameKind : Usual);
	Loaded.Extra.ShrapnelRange = bIsSameShell ? Data.ShrapnelRange * Settings.ExtraBlastOfSameKind : 0.f;
	Weapon.Upgrade(Loaded.Extra, true);
	if (not Data.ShellTypes.Contains(Shell))
	{
		Weapon.UpgradeWeaponWithExtraShellType(Shell);
	}
	if (not bIsSameShell)
	{
		ChangeShell(Weapon, Shell, Loaded.UsualShell);
	}
	FWeaponData* ToChange = Weapon.GetWeaponDataToUpgrade();
	if (Kind == EShieldRailShellKind::Radixite && ToChange != nullptr && not Loaded.UsualGroundFire.GetIsEnabled())
	{
		ToChange->GroundFire = Settings.RadixiteFire;
	}
	Loaded.Watch = Weapon.OnMagConsumed.AddUObject(
		this, &UShieldRailShellReceiver::OnRounds, TWeakObjectPtr<UWeaponState>(&Weapon));
}

void UShieldRailShellReceiver::OnRounds(const int32 Rounds, const TWeakObjectPtr<UWeaponState> Weapon)
{
	FLoaded* Loaded = M_Loaded.FindByPredicate([&Weapon](const FLoaded& Other) { return Other.Weapon == Weapon; });
	if (Loaded == nullptr || Loaded->bIsDone || not Loaded->Salvo.Count(Rounds))
	{
		return;
	}
	// The round that was counted now may not have left the barrel: the weapon changes back at the next look.
	Loaded->bIsDone = true;
	GetWorld()->GetTimerManager().SetTimer(M_LookTimer, this, &UShieldRailShellReceiver::CleanUp,
	                                       ShieldRailShellReceiverPrivate::LookSeconds, true);
}

void UShieldRailShellReceiver::ChangeShell(
	UWeaponState& Weapon, const EWeaponShellType Shell, const EWeaponShellType UsualShell)
{
	if (ShieldRailShellReceiverPrivate::GetCanChangeEffects(UsualShell))
	{
		Weapon.ChangeWeaponShellType(Shell);
		return;
	}
	if (FWeaponData* Data = Weapon.GetWeaponDataToUpgrade())
	{
		Data->ShellType = Shell;
		Weapon.OnWeaponShellTypeChanged.Broadcast(Shell);
	}
}

void UShieldRailShellReceiver::PutBack(const FLoaded& Loaded)
{
	UWeaponState* Weapon = Loaded.Weapon.Get();
	if (not IsValid(Weapon))
	{
		return;
	}
	Weapon->OnMagConsumed.Remove(Loaded.Watch);
	Weapon->Upgrade(Loaded.Extra, false);
	// Another kind that a player or a variant chose in the meantime stays.
	if (Loaded.Shell != Loaded.UsualShell && Weapon->GetRawWeaponData().ShellType == Loaded.Shell)
	{
		ChangeShell(*Weapon, Loaded.UsualShell, Loaded.UsualShell);
	}
	if (FWeaponData* Data = Weapon->GetWeaponDataToUpgrade())
	{
		Data->GroundFire = Loaded.UsualGroundFire;
	}
}

void UShieldRailShellReceiver::CleanUp()
{
	const int32 CountBefore = M_Loaded.Num();
	const TArray<UWeaponState*> Weapons = GetWeapons();
	M_Loaded.RemoveAll([&Weapons](const FLoaded& Loaded)
	{
		const bool bIsGone = not Loaded.Weapon.IsValid() || not Weapons.Contains(Loaded.Weapon.Get());
		if (Loaded.bIsDone)
		{
			PutBack(Loaded);
		}
		return bIsGone || Loaded.bIsDone;
	});
	if (CountBefore == 0 || not M_Loaded.IsEmpty())
	{
		return;
	}
	GetWorld()->GetTimerManager().ClearTimer(M_LookTimer);
	ShowSign(false);
	UE_LOG(LogShieldRailShells, Log, TEXT("SHIELD_RAIL_SHELLS gun=%s salvo=over"), *GetOwner()->GetName());
}

void UShieldRailShellReceiver::ShowSign(const bool bIsLoaded) const
{
	UBehaviourComp* Behaviours = GetOwner()->FindComponentByClass<UBehaviourComp>();
	if (not IsValid(Behaviours) && bIsLoaded)
	{
		Behaviours = NewObject<UBehaviourComp>(GetOwner());
		Behaviours->RegisterComponent();
		GetOwner()->AddInstanceComponent(Behaviours);
	}
	if (not IsValid(Behaviours))
	{
		return;
	}
	const TSubclassOf<UBehaviour> Sign = UBehShieldRailLoaded::GetClassOfKind(M_LoadedKind);
	bIsLoaded ? Behaviours->AddBehaviour(Sign) : Behaviours->RemoveBehaviour(Sign);
}
