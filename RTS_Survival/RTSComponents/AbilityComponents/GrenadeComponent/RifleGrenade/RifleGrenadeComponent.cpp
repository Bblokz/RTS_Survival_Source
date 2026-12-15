// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RifleGrenadeComponent.h"

#include "Animation/AnimSequenceBase.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/SquadUnitAnimInstance.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"

namespace RifleGrenadeSettings
{
	// The authored clip: raise 0 - 0.6 s, aim, fire at 1.0 s, recoil, hold, lower until 2.3 s.
	constexpr float FireSecondsIntoClip = 1.f;
	constexpr float ClipSeconds = 2.3f;
	constexpr float ClipBlendSeconds = 0.2f;
	// The rifle points this high in the firing pose; the grenade leaves along it.
	constexpr float LaunchPitchDegrees = 55.f;
	const FName MuzzleSocketName = TEXT("BulletLaunch0");

	// Owner's balance pass pending: proposals, see Docs/Units/FieldKit_RifleGrenadeVolley.md.
	constexpr float FireRange = 3200.f;
	constexpr float Cooldown = 35.f;
	constexpr int32 AllSoldiersFire = 10;
	constexpr float AntiPersonnelDamage = 60.f;
	constexpr float AntiPersonnelRadius = 320.f;
	// Like the airburst frag: enough to get through infantry armour, nothing against vehicles.
	constexpr float AntiPersonnelArmorPen = 15.f;
	constexpr float ShapedChargeDamage = 150.f;
	constexpr float ShapedChargeRadius = 120.f;
	constexpr float ShapedChargeFullArmorPen = 40.f;
	constexpr float ShapedChargeArmorPenFallOff = 5.f;
	constexpr float ShapedChargeMaxArmorPen = 70.f;

	const TCHAR* const FireAnimationPath =
		TEXT("/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/RifleGrenade/AN_RifleGrenade_HighAngleFire"
			".AN_RifleGrenade_HighAngleFire");
	const TCHAR* const AntiPersonnelMeshPath =
		TEXT("/Game/RTS_Survival/Meshes/Weapons/Grenades/RifleGrenade/SM_Ger_GewehrSprengGranate"
			".SM_Ger_GewehrSprengGranate");
	const TCHAR* const ShapedChargeMeshPath =
		TEXT("/Game/RTS_Survival/Meshes/Weapons/Grenades/RifleGrenade/SM_Ger_GewehrPanzerGranate"
			".SM_Ger_GewehrPanzerGranate");

	const TSet<FName>& GetEligibleSquadClasses()
	{
		// The squads whose riflemen carry the Kar98k: the Resistance Jager-Trupp and the Scavengers.
		static const TSet<FName> EligibleClasses = {TEXT("Squad_Ger_JagerTrupp_C"), TEXT("Squad_Ger_Scavengers_C")};
		return EligibleClasses;
	}

	// The cup launcher clamps on the Kar98k only (Ger_Weapon_Kar98 shows the kit mesh once researched).
	const TSet<FName>& GetLauncherRifleClasses()
	{
		static const TSet<FName> LauncherRifleClasses = {TEXT("Ger_Weapon_Kar98_C")};
		return LauncherRifleClasses;
	}

	bool GetIsClassOrChildOf(const UClass* Class, const TSet<FName>& ClassNames)
	{
		while (Class && not ClassNames.Contains(Class->GetFName()))
		{
			Class = Class->GetSuperClass();
		}
		return Class != nullptr;
	}
}

URifleGrenadeComponent::URifleGrenadeComponent()
{
	using namespace RifleGrenadeSettings;
	static ConstructorHelpers::FObjectFinder<UAnimSequenceBase> FireAnimation(FireAnimationPath);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> AntiPersonnelMesh(AntiPersonnelMeshPath);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ShapedChargeMesh(ShapedChargeMeshPath);
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Explosion(
		TEXT("/Game/RTS_Survival/SpecialEffects/AllExplosions/Niagara/Medium/NS_Explosion_Medium_1"
			".NS_Explosion_Medium_1"));
	static ConstructorHelpers::FObjectFinder<USoundBase> ExplosionSound(
		TEXT("/Game/RTS_Survival/Sounds/Explosions/Grenades/SmallGrenade/Cue_Grenade_small.Cue_Grenade_small"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> MuzzleFlash(
		TEXT("/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/VFX/NS_Single_MuzzleFlash.NS_Single_MuzzleFlash"));
	static ConstructorHelpers::FObjectFinder<USoundBase> LaunchSound(
		TEXT("/Game/RTS_Survival/Sounds/WeaponSounds/Artillery/Mortars/MortarGrenadeWp/"
			"Cue_MortarGrenadeWeapon_Launch.Cue_MortarGrenadeWeapon_Launch"));
	M_FireAnimation = FireAnimation.Object;
	M_ShapedChargeMesh = ShapedChargeMesh.Object;
	M_ShapedChargeEffect = Explosion.Object;
	M_MuzzleFlash = MuzzleFlash.Object;
	M_LaunchSound = LaunchSound.Object;
	SetupAntiPersonnelSettings();
	M_Settings.GrenadeMesh = AntiPersonnelMesh.Object;
	M_Settings.ExplosionEffect = Explosion.Object;
	M_Settings.ExplosionSound = ExplosionSound.Object;
}

void URifleGrenadeComponent::SetupAntiPersonnelSettings()
{
	using namespace RifleGrenadeSettings;
	constexpr float AntiPersonnelEffectScale = 0.7f;
	M_Settings.GrenadeAbility = EGrenadeAbilityType::RifleGrenadeVolley;
	M_Settings.ThrowRange = FireRange;
	M_Settings.Cooldown = Cooldown;
	M_Settings.SquadUnitsThrowing = AllSoldiersFire;
	M_Settings.GrenadesPerSquad = 1;
	M_Settings.GrenadeThrowMontageDuration = ClipSeconds;
	M_Settings.LaunchPitchDegrees = LaunchPitchDegrees;
	M_Settings.bOrientAlongFlight = true;
	M_Settings.Damage = AntiPersonnelDamage;
	M_Settings.AoeRange = AntiPersonnelRadius;
	M_Settings.AoeDamageExponentReduction = 1.f;
	M_Settings.FullArmorPen = AntiPersonnelArmorPen;
	M_Settings.ArmorPenFallOff = 1.f;
	M_Settings.MaxArmorPen = AntiPersonnelArmorPen;
	M_Settings.FuseSecondsAfterLanding = 0.f;
	// Only to find a vehicle under the order: those get shaped charges (GetLaunchSettings).
	M_Settings.bStickToVehicles = true;
	M_Settings.ExplosionEffectScale = FVector(AntiPersonnelEffectScale);
}

URifleGrenadeComponent* URifleGrenadeComponent::AddToEligibleSquad(ASquadController& Squad)
{
	if (not GetIsEligibleSquad(Squad))
	{
		return nullptr;
	}
	if (URifleGrenadeComponent* Existing = Squad.FindComponentByClass<URifleGrenadeComponent>())
	{
		return Existing;
	}
	URifleGrenadeComponent* Volley = NewObject<URifleGrenadeComponent>(&Squad);
	// The squad already plays, so registering begins play at once: BeginPlay needs the squad to cache the owning
	// player, without which the grenades belong to no player and hurt no one (as the vehicle molotov does).
	Volley->M_SquadController = &Squad;
	Volley->RegisterComponent();
	Volley->Init(&Squad);
	return Volley;
}

bool URifleGrenadeComponent::GetIsEligibleSquad(const ASquadController& Squad)
{
	return RifleGrenadeSettings::GetIsClassOrChildOf(Squad.GetClass(), RifleGrenadeSettings::GetEligibleSquadClasses());
}

FName URifleGrenadeComponent::GetMuzzleSocketName()
{
	return RifleGrenadeSettings::MuzzleSocketName;
}

float URifleGrenadeComponent::GetFireSecondsIntoClip()
{
	return RifleGrenadeSettings::FireSecondsIntoClip;
}

bool URifleGrenadeComponent::GetCanUnitThrow(const ASquadUnit& SquadUnit) const
{
	return IsValid(FindMuzzleMesh(SquadUnit));
}

void URifleGrenadeComponent::PlayThrowAnimation(ASquadUnit& Thrower) const
{
	USquadUnitAnimInstance* AnimInstance = Thrower.GetAnimBP_SquadUnit();
	if (not IsValid(AnimInstance))
	{
		RTSFunctionLibrary::ReportError("No anim instance to fire a rifle grenade on " + Thrower.GetName());
		return;
	}
	AnimInstance->StopAllMontages();
	AnimInstance->PlayFullBodyAbilityAnimation(M_FireAnimation, RifleGrenadeSettings::ClipBlendSeconds);
}

float URifleGrenadeComponent::GetReleaseDelaySeconds() const
{
	return RifleGrenadeSettings::FireSecondsIntoClip;
}

float URifleGrenadeComponent::GetPostReleaseHoldSeconds() const
{
	using namespace RifleGrenadeSettings;
	return ClipSeconds - FireSecondsIntoClip - ClipBlendSeconds;
}

UStaticMeshComponent* URifleGrenadeComponent::FindMuzzleMesh(const ASquadUnit& Thrower)
{
	const AInfantryWeaponMaster* Weapon = Thrower.GetInfantryWeapon();
	if (not IsValid(Weapon)
		|| not RifleGrenadeSettings::GetIsClassOrChildOf(Weapon->GetClass(), RifleGrenadeSettings::GetLauncherRifleClasses()))
	{
		return nullptr;
	}
	const TInlineComponentArray<UStaticMeshComponent*> Meshes(Weapon);
	for (UStaticMeshComponent* Mesh : Meshes)
	{
		if (IsValid(Mesh) && Mesh->DoesSocketExist(RifleGrenadeSettings::MuzzleSocketName))
		{
			return Mesh;
		}
	}
	return nullptr;
}

USceneComponent* URifleGrenadeComponent::GetGrenadeAttachParent(const ASquadUnit& Thrower,
                                                                 FName& OutSocketName) const
{
	UStaticMeshComponent* MuzzleMesh = FindMuzzleMesh(Thrower);
	if (not IsValid(MuzzleMesh))
	{
		// A rifleman who lost his Kar98k mid-volley still fires; the grenade leaves from his hand.
		return Super::GetGrenadeAttachParent(Thrower, OutSocketName);
	}
	OutSocketName = RifleGrenadeSettings::MuzzleSocketName;
	return MuzzleMesh;
}

FGrenadeComponentSettings URifleGrenadeComponent::GetLaunchSettings() const
{
	using namespace RifleGrenadeSettings;
	FGrenadeComponentSettings LaunchSettings = M_Settings;
	if (not IsValid(GetOrderedTargetVehicle()))
	{
		// Anti-personnel: bursts where it lands instead of sticking to a vehicle that drives past.
		LaunchSettings.bStickToVehicles = false;
		return LaunchSettings;
	}
	LaunchSettings.Damage = ShapedChargeDamage;
	LaunchSettings.AoeRange = ShapedChargeRadius;
	LaunchSettings.FullArmorPen = ShapedChargeFullArmorPen;
	LaunchSettings.ArmorPenFallOff = ShapedChargeArmorPenFallOff;
	LaunchSettings.MaxArmorPen = ShapedChargeMaxArmorPen;
	LaunchSettings.ExplosionEffectScale = FVector::OneVector;
	if (IsValid(M_ShapedChargeMesh))
	{
		LaunchSettings.GrenadeMesh = M_ShapedChargeMesh;
	}
	if (IsValid(M_ShapedChargeEffect))
	{
		LaunchSettings.ExplosionEffect = M_ShapedChargeEffect;
	}
	return LaunchSettings;
}

void URifleGrenadeComponent::OnGrenadeLaunched(ASquadUnit& Thrower, const FVector& LaunchLocation) const
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const UStaticMeshComponent* MuzzleMesh = FindMuzzleMesh(Thrower);
	const FRotator MuzzleRotation = IsValid(MuzzleMesh)
		                                ? MuzzleMesh->GetSocketRotation(RifleGrenadeSettings::MuzzleSocketName)
		                                : Thrower.GetActorRotation();
	if (IsValid(M_MuzzleFlash))
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, M_MuzzleFlash, LaunchLocation, MuzzleRotation);
	}
	if (IsValid(M_LaunchSound))
	{
		UGameplayStatics::PlaySoundAtLocation(World, M_LaunchSound, LaunchLocation);
	}
}
