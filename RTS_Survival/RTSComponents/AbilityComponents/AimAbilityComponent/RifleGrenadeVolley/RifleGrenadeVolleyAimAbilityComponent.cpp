// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/RifleGrenadeVolley/RifleGrenadeVolleyAimAbilityComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/Net/Events/RTSNetHostEvents.h"
#include "RTS_Survival/Game/Net/Events/RTSNetFeedback.h"
#include "RTS_Survival/Weapons/Net/VolleyWire.h"

#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/RifleGrenade/RifleGrenadeBalance.h"
#include "RTS_Survival/RTSComponents/NavCollision/RTSNavCollision.h"
#include "RTS_Survival/Units/Tanks/AITankMaster.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/Turret/EmbeddedInfantry/EmbeddedGrenadeLauncherTurret.h"

namespace RifleGrenadeVolleyAimAbilityConstants
{
	// The gunner raises his rifle, then fires: about the squad volley's raise before its fire frame.
	constexpr float RaiseSecondsBeforeFirstGrenade = 0.8f;
	// Without the gunner the grenades leave from this height above the vehicle.
	constexpr float FallbackLaunchHeight = 300.f;
	// A grenade waits until the gunner faces the spot within this, for at most MaxFacingWaitSeconds per volley.
	constexpr float FacingToleranceDegrees = 8.f;
	constexpr float MaxFacingWaitSeconds = 1.5f;
	constexpr float FacingRecheckSeconds = 0.1f;
	// The aimed spot of each grenade scatters this far, so a volley covers a little more than one burst.
	constexpr float AntiPersonnelScatterRadius = 150.f;
}

URifleGrenadeVolleyAimAbilityComponent::URifleGrenadeVolleyAimAbilityComponent()
	: UAimAbilityComponent()
{
	M_AimAbilitySettings.AimAbilityType = EAimAbilityType::RifleGrenadeVolley;
	M_AimAbilitySettings.AimAssistType = EPlayerAimAbilityTypes::AntiInfantryGrenade;
	M_AimAbilitySettings.Cooldown = FMath::RoundToInt(RifleGrenadeBalance::VolleyCooldownSeconds);
	M_AimAbilitySettings.Radius = RifleGrenadeBalance::AntiPersonnelRadius;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> AntiPersonnelMesh(RifleGrenadeAssets::AntiPersonnelMeshPath);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ShapedChargeMesh(RifleGrenadeAssets::ShapedChargeMeshPath);
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Explosion(RifleGrenadeAssets::ExplosionPath);
	static ConstructorHelpers::FObjectFinder<USoundBase> ExplosionSound(RifleGrenadeAssets::ExplosionSoundPath);
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> MuzzleFlash(RifleGrenadeAssets::MuzzleFlashPath);
	static ConstructorHelpers::FObjectFinder<USoundBase> LaunchSound(RifleGrenadeAssets::LaunchSoundPath);
	M_AntiPersonnelMesh = AntiPersonnelMesh.Object;
	M_ShapedChargeMesh = ShapedChargeMesh.Object;
	M_ExplosionEffect = Explosion.Object;
	M_ExplosionSound = ExplosionSound.Object;
	M_MuzzleFlash = MuzzleFlash.Object;
	M_LaunchSound = LaunchSound.Object;
}

URifleGrenadeVolleyAimAbilityComponent* URifleGrenadeVolleyAimAbilityComponent::AddToHost(
	AActor& Host, AEmbeddedGrenadeLauncherTurret& Gunner)
{
	ATankMaster* Tank = Cast<ATankMaster>(&Host);
	if (not IsValid(Tank))
	{
		RTSFunctionLibrary::ReportError("Rifle-grenade volley card: host " + Host.GetName() +
			" is not a vehicle; its gunner keeps firing on his own but the host gets no card.");
		return nullptr;
	}
	URifleGrenadeVolleyAimAbilityComponent* Volley = Tank->FindComponentByClass<URifleGrenadeVolleyAimAbilityComponent>();
	if (not IsValid(Volley))
	{
		Volley = NewObject<URifleGrenadeVolleyAimAbilityComponent>(Tank);
		Volley->M_TankMaster = Tank;
		Volley->M_Gunner = &Gunner;
		// The vehicle already plays, so registering begins play at once and puts the card on the command card.
		Volley->RegisterComponent();
		return Volley;
	}
	Volley->M_Gunner = &Gunner;
	return Volley;
}

float URifleGrenadeVolleyAimAbilityComponent::GetAimAbilityRadius() const
{
	return RifleGrenadeBalance::AntiPersonnelRadius;
}

void URifleGrenadeVolleyAimAbilityComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearDerivedTimers();
	for (AGrenadeActor* Grenade : M_GrenadePool)
	{
		if (IsValid(Grenade))
		{
			// Grenades in the air finish first and then destroy themselves.
			Grenade->ReleaseFromPool();
		}
	}
	M_GrenadePool.Empty();
	Super::EndPlay(EndPlayReason);
}

bool URifleGrenadeVolleyAimAbilityComponent::GetUsesWeaponBehaviour() const
{
	return false;
}

bool URifleGrenadeVolleyAimAbilityComponent::GetAbilityMaxRange(float& OutMaxRange) const
{
	OutMaxRange = RifleGrenadeBalance::VolleyFireRange;
	return true;
}

void URifleGrenadeVolleyAimAbilityComponent::ExecuteAbilityInRange(const FVector& TargetLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	using namespace RifleGrenadeVolleyAimAbilityConstants;
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		HandleBehaviourDurationFinished(true);
		return;
	}
	M_VolleyTargetLocation = TargetLocation;
	AActor* TargetVehicle = UGrenadeComponent::FindOrderedTargetVehicle(*World, TargetLocation, GetOwningPlayer(),
	                                                                    GetOwner());
	M_VolleyTargetVehicle = TargetVehicle;
	M_VolleyTargetLocalOffset = IsValid(TargetVehicle)
		                            ? TargetVehicle->GetActorTransform().InverseTransformPosition(TargetLocation)
		                            : FVector::ZeroVector;
	M_GrenadesLeftInVolley = RifleGrenadeBalance::VehicleVolleyGrenades;
	M_FacingWaitSeconds = 0.f;
	HoldGunnerOnVolley();
	World->GetTimerManager().SetTimer(M_VolleyTimerHandle, this,
	                                  &URifleGrenadeVolleyAimAbilityComponent::LaunchNextGrenade,
	                                  RaiseSecondsBeforeFirstGrenade, false);
}

void URifleGrenadeVolleyAimAbilityComponent::HoldGunnerOnVolley() const
{
	using namespace RifleGrenadeVolleyAimAbilityConstants;
	if (not M_Gunner.IsValid())
	{
		return;
	}
	// Turns him and holds the rifle raised until the rest of the volley, plus any wait for him to turn, is fired.
	const float SecondsLeft = RaiseSecondsBeforeFirstGrenade + MaxFacingWaitSeconds
		+ RifleGrenadeBalance::VehicleVolleySecondsBetweenGrenades * M_GrenadesLeftInVolley;
	M_Gunner->AimVolleyAt(M_VolleyTargetLocation, SecondsLeft);
}

bool URifleGrenadeVolleyAimAbilityComponent::GetShouldWaitForGunnerToFace()
{
	using namespace RifleGrenadeVolleyAimAbilityConstants;
	if (not M_Gunner.IsValid() || M_FacingWaitSeconds >= MaxFacingWaitSeconds)
	{
		return false;
	}
	const float YawToTarget = (M_VolleyTargetLocation - M_Gunner->GetActorLocation()).Rotation().Yaw;
	if (FMath::Abs(FMath::FindDeltaAngleDegrees(M_Gunner->GetActorRotation().Yaw, YawToTarget))
		<= FacingToleranceDegrees)
	{
		return false;
	}
	M_FacingWaitSeconds += FacingRecheckSeconds;
	return true;
}

void URifleGrenadeVolleyAimAbilityComponent::LaunchNextGrenade()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	UWorld* World = GetWorld();
	if (IsValid(World) && GetShouldWaitForGunnerToFace())
	{
		World->GetTimerManager().SetTimer(M_VolleyTimerHandle, this,
		                                  &URifleGrenadeVolleyAimAbilityComponent::LaunchNextGrenade,
		                                  RifleGrenadeVolleyAimAbilityConstants::FacingRecheckSeconds, false);
		return;
	}
	FVector LaunchLocation;
	FRotator MuzzleRotation;
	if (GetLaunchTransform(LaunchLocation, MuzzleRotation))
	{
		const float YawToTarget = (M_VolleyTargetLocation - LaunchLocation).Rotation().Yaw;
		M_MaxLaunchYawErrorDegrees = FMath::Max(M_MaxLaunchYawErrorDegrees,
		                                        FMath::Abs(FMath::FindDeltaAngleDegrees(MuzzleRotation.Yaw, YawToTarget)));
		const FVector GunnerLocation = M_Gunner->GetActorLocation();
		const float GunnerYawToTarget = (M_VolleyTargetLocation - GunnerLocation).Rotation().Yaw;
		M_MaxGunnerYawErrorDegrees = FMath::Max(M_MaxGunnerYawErrorDegrees, FMath::Abs(
			                                        FMath::FindDeltaAngleDegrees(M_Gunner->GetActorRotation().Yaw,
			                                                                     GunnerYawToTarget)));
	}
	LaunchGrenade(LaunchLocation, MuzzleRotation);
	--M_GrenadesLeftInVolley;
	HoldGunnerOnVolley();
	if (M_GrenadesLeftInVolley <= 0 || not IsValid(World))
	{
		// The grenades fly on by themselves; the vehicle is free for its next command.
		HandleBehaviourDurationFinished(true);
		return;
	}
	World->GetTimerManager().SetTimer(M_VolleyTimerHandle, this,
	                                  &URifleGrenadeVolleyAimAbilityComponent::LaunchNextGrenade,
	                                  RifleGrenadeBalance::VehicleVolleySecondsBetweenGrenades, false);
}

void URifleGrenadeVolleyAimAbilityComponent::LaunchGrenade(const FVector& LaunchLocation,
                                                           const FRotator& MuzzleRotation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	using namespace RifleGrenadeVolleyAimAbilityConstants;
	AGrenadeActor* Grenade = AcquireGrenade();
	if (not IsValid(Grenade))
	{
		return;
	}
	AActor* TargetVehicle = M_VolleyTargetVehicle.Get();
	const bool bShapedCharge = IsValid(TargetVehicle);
	const FGrenadeComponentSettings LaunchSettings = MakeLaunchSettings(bShapedCharge);
	FVector LandingLocation = M_VolleyTargetLocation;
	if (bShapedCharge)
	{
		LandingLocation = TargetVehicle->GetActorTransform().TransformPosition(M_VolleyTargetLocalOffset);
	}
	else
	{
		const FVector2D Scatter = FMath::RandPointInCircle(AntiPersonnelScatterRadius);
		LandingLocation += FVector(Scatter.X, Scatter.Y, 0.f);
	}
	Grenade->ThrowAndExplode(LaunchSettings, LaunchLocation, LandingLocation, GetOwningPlayer(),
	                         LaunchSettings.GrenadeMesh);
	if (bShapedCharge)
	{
		// Follows the vehicle during the flight and sticks to it.
		Grenade->TrackVehicle(TargetVehicle, M_VolleyTargetLocalOffset);
		++M_ShapedChargesLaunched;
	}
	else
	{
		++M_AntiPersonnelLaunched;
	}
	PlayLaunchEffects(GetWorld(), LaunchLocation, MuzzleRotation);
	auto* const Host = FRTSNetHostEvents::Find(GetWorld());
	if (not Host || not FRTSNetFeedback::Allowed(GetOwner()))
	{
		return;
	}
	Grenade->M_NetVehicle = GetOwner();
	Grenade->M_NetThrowId = Host->NextShot();
	FRTSNetCue Cue;
	Cue.Kind = ERTSNetCue::VehicleGrenadeThrow;
	Cue.Point = LaunchLocation;
	Cue.End = LandingLocation;
	Cue.Param = uint8(bShapedCharge);
	Cue.Amount = RTSVolleyWire::Pack(MuzzleRotation, Grenade->M_NetThrowId);
	FRTSNetCues::Note(*GetOwner(), Cue, ERTSNetCueAudience::Seers);
}

FGrenadeComponentSettings URifleGrenadeVolleyAimAbilityComponent::MakeLaunchSettings(const bool bShapedCharge) const
{
	using namespace RifleGrenadeBalance;
	FGrenadeComponentSettings Settings;
	Settings.GrenadeAbility = EGrenadeAbilityType::RifleGrenadeVolley;
	Settings.ThrowRange = VolleyFireRange;
	Settings.LaunchPitchDegrees = LaunchPitchDegrees;
	Settings.bOrientAlongFlight = true;
	Settings.AoeDamageExponentReduction = 1.f;
	Settings.FuseSecondsAfterLanding = 0.f;
	Settings.ExplosionSound = M_ExplosionSound;
	Settings.ExplosionEffect = M_ExplosionEffect;
	if (bShapedCharge)
	{
		Settings.Damage = ShapedChargeDamage;
		Settings.AoeRange = ShapedChargeRadius;
		Settings.FullArmorPen = ShapedChargeFullArmorPen;
		Settings.ArmorPenFallOff = ShapedChargeArmorPenFallOff;
		Settings.MaxArmorPen = ShapedChargeMaxArmorPen;
		Settings.bStickToVehicles = true;
		Settings.GrenadeMesh = M_ShapedChargeMesh;
		Settings.ExplosionEffectScale = FVector::OneVector;
		return Settings;
	}
	Settings.Damage = AntiPersonnelDamage;
	Settings.AoeRange = AntiPersonnelRadius;
	Settings.FullArmorPen = AntiPersonnelArmorPen;
	Settings.ArmorPenFallOff = 1.f;
	Settings.MaxArmorPen = AntiPersonnelArmorPen;
	// Bursts where it lands instead of sticking to a vehicle that drives past.
	Settings.bStickToVehicles = false;
	Settings.GrenadeMesh = M_AntiPersonnelMesh;
	Settings.ExplosionEffectScale = FVector(RifleGrenadeAssets::AntiPersonnelEffectScale);
	return Settings;
}

bool URifleGrenadeVolleyAimAbilityComponent::GetLaunchTransform(FVector& OutLocation, FRotator& OutRotation) const
{
	if (M_Gunner.IsValid() && M_Gunner->GetMuzzleTransform(OutLocation, OutRotation))
	{
		return true;
	}
	const AActor* Owner = GetOwner();
	OutLocation = IsValid(Owner)
		              ? Owner->GetActorLocation() + FVector(
			              0.f, 0.f, RifleGrenadeVolleyAimAbilityConstants::FallbackLaunchHeight)
		              : FVector::ZeroVector;
	OutRotation = FRotator(RifleGrenadeBalance::LaunchPitchDegrees, IsValid(Owner) ? Owner->GetActorRotation().Yaw : 0.f,
	                       0.f);
	return false;
}

AGrenadeActor* URifleGrenadeVolleyAimAbilityComponent::AcquireGrenade()
{
	for (AGrenadeActor* Grenade : M_GrenadePool)
	{
		if (IsValid(Grenade) && Grenade->GetIsAvailableForThrow())
		{
			return Grenade;
		}
	}
	UWorld* World = GetWorld();
	AGrenadeActor* NewGrenade = IsValid(World) ? World->SpawnActor<AGrenadeActor>() : nullptr;
	if (not IsValid(NewGrenade))
	{
		RTSFunctionLibrary::ReportError("Rifle-grenade volley card on " + GetNameSafe(GetOwner()) +
			" could not spawn a grenade.");
		return nullptr;
	}
	M_GrenadePool.Add(NewGrenade);
	return NewGrenade;
}

void URifleGrenadeVolleyAimAbilityComponent::NetCopy_Launch(const FRTSNetCuePlayArgs& Args)
{
	const auto& Cue = Args.Cue;
	const uint16 Shot = RTSVolleyWire::Payload(Cue.Amount);
	if (Args.bEndStateOnly || not Shot || not Cue.Point.IsSet() || not Cue.End.IsSet())
	{
		return;
	}
	const auto* Ability = IsValid(Args.Target)
		? Args.Target->FindComponentByClass<URifleGrenadeVolleyAimAbilityComponent>() : nullptr;
	if (not IsValid(Ability))
	{
		// The gunner can install this card dynamically. Its native defaults hold both grenade variants.
		Ability = GetDefault<URifleGrenadeVolleyAimAbilityComponent>();
	}
	const FVector Start = Cue.Point.GetValue();
	auto* const Grenade = Args.World.SpawnActor<AGrenadeActor>(Start, FRotator::ZeroRotator);
	if (not IsValid(Grenade))
	{
		return;
	}
	Grenade->bM_VehicleReplay = true;
	Grenade->M_NetThrowId = Shot;
	Grenade->M_ThrowSettings = Ability->MakeLaunchSettings(Cue.Param != 0);
	Grenade->M_EndLocation = Cue.End.GetValue();
	Grenade->NetCopy_Release(Args.LateSeconds);
	Grenade->ReleaseFromPool();
	Ability->PlayLaunchEffects(&Args.World, Start, RTSVolleyWire::Rotation(Cue.Amount));
}

namespace VehicleVolleyReplay
{
	const bool Registered = []()
	{
		FRTSNetCues::Register(ERTSNetCue::VehicleGrenadeThrow, URifleGrenadeVolleyAimAbilityComponent::NetCopy_Launch);
		return true;
	}();
}

void URifleGrenadeVolleyAimAbilityComponent::PlayLaunchEffects(UWorld* World, const FVector& LaunchLocation,
                                                               const FRotator& MuzzleRotation) const
{
	if (not IsValid(World) || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (IsValid(M_MuzzleFlash))
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, M_MuzzleFlash, LaunchLocation, MuzzleRotation);
	}
	if (IsValid(M_LaunchSound))
	{
		UGameplayStatics::PlaySoundAtLocation(World, M_LaunchSound, LaunchLocation);
	}
}

void URifleGrenadeVolleyAimAbilityComponent::OnAbilityInRangeFinished()
{
	// Grenades already in the air keep flying; the ones not yet fired are not.
	ClearDerivedTimers();
	M_GrenadesLeftInVolley = 0;
}

void URifleGrenadeVolleyAimAbilityComponent::ClearDerivedTimers()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_VolleyTimerHandle);
	}
}

void URifleGrenadeVolleyAimAbilityComponent::RequestMoveToLocation(const FVector& MoveToLocation)
{
	// As the flare card: drive into range with the vehicle's own path following.
	if (not GetIsValidTankMaster() || not M_TankMaster->GetIsValidAIController())
	{
		return;
	}
	if (M_TankMaster->GetIsValidRTSNavCollision())
	{
		M_TankMaster->RTSNavCollision->EnableAffectNavmesh(false);
	}
	if (M_TankMaster->GetAIController()->MoveToLocationWithGoalAcceptance(MoveToLocation))
	{
		return;
	}
	if (M_TankMaster->GetIsValidRTSNavCollision())
	{
		M_TankMaster->RTSNavCollision->EnableAffectNavmesh(true);
	}
}

void URifleGrenadeVolleyAimAbilityComponent::StopMovementForAbility()
{
	if (not GetIsValidTankMaster() || not M_TankMaster->GetIsValidAIController())
	{
		return;
	}
	M_TankMaster->GetAIController()->StopMovement();
	if (M_TankMaster->GetIsValidRTSNavCollision())
	{
		M_TankMaster->RTSNavCollision->EnableAffectNavmesh(true);
	}
}

int32 URifleGrenadeVolleyAimAbilityComponent::GetOwningPlayer() const
{
	const AActor* Owner = GetOwner();
	const URTSComponent* RTSComponent = IsValid(Owner) ? Owner->FindComponentByClass<URTSComponent>() : nullptr;
	if (IsValid(RTSComponent))
	{
		return RTSComponent->GetOwningPlayer();
	}
	RTSFunctionLibrary::ReportError("Rifle-grenade volley card owner " + GetNameSafe(Owner) +
		" has no RTS component; its grenades belong to no player.");
	return INDEX_NONE;
}

bool URifleGrenadeVolleyAimAbilityComponent::GetIsValidTankMaster() const
{
	if (M_TankMaster.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_TankMaster", "URifleGrenadeVolleyAimAbilityComponent::GetIsValidTankMaster", this);
	return false;
}
