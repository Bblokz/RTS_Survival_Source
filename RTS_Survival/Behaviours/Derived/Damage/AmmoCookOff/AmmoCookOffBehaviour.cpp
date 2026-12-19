#include "RTS_Survival/Behaviours/Derived/Damage/AmmoCookOff/AmmoCookOffBehaviour.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "Components/AudioComponent.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundConcurrency.h"
#include "RTS_Survival/Audio/Settings/RTSAudioDeveloperSettings.h"
#include "RTS_Survival/Subsystems/FireSubsystem/RTSFireSubsystem.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

namespace AmmoCookOffConstants
{
	constexpr float PermanentFireLifetimeSeconds = 0.0f;

	// Calibre band (mm) of magazine-fed guns that count as autocannons for the cook-off sound.
	constexpr float MinAutocannonCalibreMm = 20.f;
	constexpr float MaxAutocannonCalibreMm = 50.f;
	// Magazine-fed weapons in that band that are not autocannons.
	const TCHAR* const NonAutocannonWeaponNameTags[] = {
		TEXT("Mortar"), TEXT("Rocket"), TEXT("Rail"), TEXT("Werfer"), TEXT("Laser"), TEXT("Coilgun"), TEXT("Sniper"),
		TEXT("LightStorm"), TEXT("SPEKTR"), TEXT("LB14")
	};
}

UAmmoCookOffBehaviour::UAmmoCookOffBehaviour()
{
	bM_UsesTick = true;
	BehaviourLifeTime = EBehaviourLifeTime::Permanent;
	BehaviourStackRule = EBehaviourStackRule::Exclusive;
	M_BuffType = EBuffDebuffType::Debuff;
	M_DamageEvent = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Fire);
}

void UAmmoCookOffBehaviour::OnAdded(AActor* BehaviourOwner)
{
	M_TankMaster = Cast<ATankMaster>(BehaviourOwner);
	if (IsValid(BehaviourOwner) && FRTSNetRole::GetIsConnectedClient(*BehaviourOwner))
	{
		StartCookOffEffect();
		StartCookOffSound();
		return;
	}
	if (GetIsValidTankMaster())
	{
		M_TankMaster->SetIsAmmoCookingOff(true);
	}
	StartCookOffEffect();
	StartCookOffSound();
	Super::OnAdded(BehaviourOwner);
}

void UAmmoCookOffBehaviour::OnRemoved(AActor* BehaviourOwner)
{
	StopCookOffSound();
	StopCookOffEffect();
	// No validator: during tank destruction the tank may already be gone, which is not an error here.
	if (M_TankMaster.IsValid())
	{
		M_TankMaster->SetIsAmmoCookingOff(false);
	}
	Super::OnRemoved(BehaviourOwner);
	M_TankMaster.Reset();
	M_FireSubsystem.Reset();
}

void UAmmoCookOffBehaviour::OnTick(const float DeltaTime)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsConnectedClient(M_TankMaster.Get() ? M_TankMaster->GetWorld() : nullptr))
	{
		return;
	}
	Super::OnTick(DeltaTime);

	if (not GetIsValidTankMaster())
	{
		return;
	}

	const float DamageAmount = FMath::Max(M_DamagePerSecond, 0.0f) * FMath::Max(DeltaTime, 0.0f);
	if (DamageAmount <= 0.0f)
	{
		return;
	}

	M_TankMaster->TakeDamage(DamageAmount, M_DamageEvent, nullptr, nullptr);
}

void UAmmoCookOffBehaviour::StartCookOffEffect()
{
	if (not GetIsValidTankMaster())
	{
		return;
	}

	UWorld* World = M_TankMaster->GetWorld();
	if (not IsValid(World))
	{
		RTSFunctionLibrary::ReportError(TEXT("UAmmoCookOffBehaviour::StartCookOffEffect - tank world is invalid."));
		return;
	}

	M_FireSubsystem = World->GetSubsystem<URTSFireSubsystem>();
	if (not GetIsValidFireSubsystem())
	{
		return;
	}

	AActor* AttachActor = nullptr;
	USceneComponent* AttachComponent = nullptr;
	FName SocketName = NAME_None;
	FVector RelativeOffset = FVector::ZeroVector;
	if (not TryGetAttachment(AttachActor, AttachComponent, SocketName, RelativeOffset))
	{
		return;
	}

	M_FireHandle = M_FireSubsystem->SpawnFireAttachedToComponent(
		AttachActor,
		AttachComponent,
		SocketName,
		RelativeOffset,
		M_FireType,
		AmmoCookOffConstants::PermanentFireLifetimeSeconds,
		M_FireWorldScale,
		M_FireEffectParams);
}

void UAmmoCookOffBehaviour::StopCookOffEffect()
{
	if (M_FireHandle == INDEX_NONE)
	{
		return;
	}

	if (GetIsValidFireSubsystem())
	{
		M_FireSubsystem->StopFireByHandle(M_FireHandle);
	}
	M_FireHandle = INDEX_NONE;
}

void UAmmoCookOffBehaviour::StartCookOffSound()
{
	if (M_CookOffSound == nullptr || not GetIsValidTankMaster() || not GetIsValidCookOffSound())
	{
		return;
	}

	AActor* AttachActor = nullptr;
	USceneComponent* AttachComponent = nullptr;
	FName SocketName = NAME_None;
	FVector RelativeOffset = FVector::ZeroVector;
	if (not TryGetAttachment(AttachActor, AttachComponent, SocketName, RelativeOffset))
	{
		return;
	}

	UAudioComponent* CookOffAudioComponent = NewObject<UAudioComponent>(AttachActor);
	if (not IsValid(CookOffAudioComponent))
	{
		RTSFunctionLibrary::ReportError(
			TEXT("UAmmoCookOffBehaviour::StartCookOffSound - could not create cook-off audio component."));
		return;
	}

	CookOffAudioComponent->bAutoActivate = false;
	CookOffAudioComponent->bAutoDestroy = false;
	CookOffAudioComponent->bAllowSpatialization = true;
	CookOffAudioComponent->SetSound(GetCookOffSoundForTank());
	ApplyCookOffAudioSettings(*CookOffAudioComponent);

	AttachActor->AddInstanceComponent(CookOffAudioComponent);
	CookOffAudioComponent->SetupAttachment(AttachComponent, SocketName);
	CookOffAudioComponent->SetRelativeLocation(RelativeOffset);
	CookOffAudioComponent->RegisterComponent();
	M_CookOffAudioComponent = CookOffAudioComponent;
	CookOffAudioComponent->Play();
}

USoundBase* UAmmoCookOffBehaviour::GetCookOffSoundForTank() const
{
	if (not IsValid(M_AutocannonOrFlakCookOffSound) || not GetIsValidTankMaster())
	{
		return M_CookOffSound.Get();
	}
	const FWeaponData* const MainWeaponData = GetLargestCalibreWeaponData(*M_TankMaster.Get());
	if (MainWeaponData == nullptr || not GetIsAutocannonOrFlak(*MainWeaponData))
	{
		return M_CookOffSound.Get();
	}
	return M_AutocannonOrFlakCookOffSound.Get();
}

const FWeaponData* UAmmoCookOffBehaviour::GetLargestCalibreWeaponData(ATankMaster& TankMaster)
{
	TArray<UWeaponState*> Weapons;
	for (ACPPTurretsMaster* const Turret : TankMaster.GetTurrets())
	{
		if (IsValid(Turret))
		{
			Weapons.Append(Turret->GetWeapons());
		}
	}
	for (UHullWeaponComponent* const HullWeapon : TankMaster.GetHullWeapons())
	{
		if (IsValid(HullWeapon))
		{
			Weapons.Append(HullWeapon->GetWeapons());
		}
	}
	const FWeaponData* LargestWeaponData = nullptr;
	for (const UWeaponState* const Weapon : Weapons)
	{
		if (not IsValid(Weapon))
		{
			continue;
		}
		const FWeaponData& WeaponData = Weapon->GetRawWeaponData();
		if (LargestWeaponData == nullptr || WeaponData.WeaponCalibre > LargestWeaponData->WeaponCalibre)
		{
			LargestWeaponData = &WeaponData;
		}
	}
	return LargestWeaponData;
}

bool UAmmoCookOffBehaviour::GetIsAutocannonOrFlak(const FWeaponData& WeaponData)
{
	using namespace AmmoCookOffConstants;
	const FString WeaponName = UEnum::GetValueAsString(WeaponData.WeaponName);
	if (WeaponName.Contains(TEXT("Flak")))
	{
		return true;
	}
	for (const TCHAR* const NonAutocannonTag : NonAutocannonWeaponNameTags)
	{
		if (WeaponName.Contains(NonAutocannonTag))
		{
			return false;
		}
	}
	// Autocannons: small calibre cannons that fire from a magazine (single-shot 37 mm tank guns are not).
	return WeaponData.WeaponCalibre >= MinAutocannonCalibreMm && WeaponData.WeaponCalibre <= MaxAutocannonCalibreMm
		&& WeaponData.MagCapacity > 1;
}

void UAmmoCookOffBehaviour::ApplyCookOffAudioSettings(UAudioComponent& CookOffAudioComponent) const
{
	const URTSAudioDeveloperSettings* const Settings = GetDefault<URTSAudioDeveloperSettings>();
	FRTSLoadedExplosionAudio CookOffAudio = Settings != nullptr
		                                        ? RTSExplosionAudio::Load(Settings->AmmoCookOffAudio)
		                                        : FRTSLoadedExplosionAudio();
	// The cook-off Blueprint's own attenuation / concurrency win over the project-wide defaults.
	if (IsValid(M_SoundAttenuation))
	{
		CookOffAudio.Attenuation = M_SoundAttenuation;
	}
	if (IsValid(M_SoundConcurrency))
	{
		CookOffAudio.Concurrency = M_SoundConcurrency;
	}
	CookOffAudioComponent.AttenuationSettings = CookOffAudio.Attenuation;
	if (IsValid(CookOffAudio.Concurrency))
	{
		CookOffAudioComponent.ConcurrencySet.Add(CookOffAudio.Concurrency);
	}
	RTSExplosionAudio::ApplyToComponent(CookOffAudioComponent, CookOffAudio);
}

void UAmmoCookOffBehaviour::StopCookOffSound()
{
	if (M_CookOffSound == nullptr)
	{
		return;
	}
	if (not GetIsValidCookOffAudioComponent())
	{
		M_CookOffAudioComponent.Reset();
		return;
	}

	M_CookOffAudioComponent->Stop();
	M_CookOffAudioComponent->DestroyComponent();
	M_CookOffAudioComponent.Reset();
}

ACPPTurretsMaster* UAmmoCookOffBehaviour::GetFirstMountedTurret() const
{
	if (not GetIsValidTankMaster())
	{
		return nullptr;
	}

	const TArray<ACPPTurretsMaster*> MountedTurrets = M_TankMaster->GetTurrets();
	for (ACPPTurretsMaster* MountedTurret : MountedTurrets)
	{
		if (IsValid(MountedTurret))
		{
			return MountedTurret;
		}
	}

	RTSFunctionLibrary::ReportError(
		TEXT("UAmmoCookOffBehaviour::GetFirstMountedTurret - tank has no valid mounted turret."));
	return nullptr;
}

namespace RTSCookOffCopy
{
	UMeshComponent* FindSocket(AActor& Turret, const FName Socket)
	{
		TInlineComponentArray<UMeshComponent*> Meshes(&Turret);
		for (UMeshComponent* const Candidate : Meshes)
		{
			if (IsValid(Candidate) && Candidate->DoesSocketExist(Socket))
			{
				return Candidate;
			}
		}
		return nullptr;
	}

	bool Hull(ATankMaster& Tank, const FVector& Pivot, AActor*& OutAttachActor,
	          USceneComponent*& OutAttachComponent, FVector& OutRelativeOffset)
	{
		USkeletalMeshComponent* HullMesh = Tank.GetTankMesh();
		if (not IsValid(HullMesh))
		{
			RTSFunctionLibrary::ReportError(TEXT("UAmmoCookOffBehaviour::TryGetAttachment - tank hull mesh is invalid."));
			return false;
		}

		const FVector PivotRelativeWorldLocation = Tank.GetActorTransform().TransformPositionNoScale(
			Pivot);
		OutAttachActor = &Tank;
		OutAttachComponent = HullMesh;
		OutRelativeOffset = HullMesh->GetComponentTransform().InverseTransformPosition(PivotRelativeWorldLocation);
		return true;
	}
}

bool UAmmoCookOffBehaviour::TryGetAttachment(AActor*& OutAttachActor,
	USceneComponent*& OutAttachComponent,
	FName& OutSocketName,
	FVector& OutRelativeOffset) const
{
	OutAttachActor = nullptr;
	OutAttachComponent = nullptr;
	OutSocketName = NAME_None;
	OutRelativeOffset = FVector::ZeroVector;

	if (not GetIsValidTankMaster())
	{
		return false;
	}

	if (M_AttachmentRules.Mode == EAmmoCookOffAttachmentMode::TurretSocket)
	{
		ACPPTurretsMaster* FirstMountedTurret = GetFirstMountedTurret();
		if (not IsValid(FirstMountedTurret))
		{
			return false;
		}

		UMeshComponent* TurretMesh = FirstMountedTurret->GetModuleBindingMesh();
		if (not IsValid(TurretMesh) && FRTSNetRole::GetIsConnectedClient(*FirstMountedTurret))
		{
			TurretMesh = RTSCookOffCopy::FindSocket(*FirstMountedTurret, M_AttachmentRules.TurretSocketName);
			if (not IsValid(TurretMesh))
			{
				return RTSCookOffCopy::Hull(*M_TankMaster.Get(), M_AttachmentRules.TankPivotOffset,
					OutAttachActor, OutAttachComponent, OutRelativeOffset);
			}
		}
		if (not IsValid(TurretMesh))
		{
			RTSFunctionLibrary::ReportError(
				TEXT("UAmmoCookOffBehaviour::TryGetAttachment - first mounted turret mesh is invalid."));
			return false;
		}
		if (M_AttachmentRules.TurretSocketName == NAME_None)
		{
			RTSFunctionLibrary::ReportError(
				TEXT("UAmmoCookOffBehaviour::TryGetAttachment - turret socket name is empty."));
			return false;
		}

		OutAttachActor = FirstMountedTurret;
		OutAttachComponent = TurretMesh;
		OutSocketName = M_AttachmentRules.TurretSocketName;
		return true;
	}

	return RTSCookOffCopy::Hull(*M_TankMaster.Get(), M_AttachmentRules.TankPivotOffset,
		OutAttachActor, OutAttachComponent, OutRelativeOffset);
}

bool UAmmoCookOffBehaviour::GetIsValidTankMaster() const
{
	if (M_TankMaster.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_TankMaster", "GetIsValidTankMaster", this);
	return false;
}

bool UAmmoCookOffBehaviour::GetIsValidFireSubsystem() const
{
	if (M_FireSubsystem.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_FireSubsystem", "GetIsValidFireSubsystem", this);
	return false;
}

bool UAmmoCookOffBehaviour::GetIsValidCookOffSound() const
{
	if (IsValid(M_CookOffSound))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_CookOffSound", "GetIsValidCookOffSound", this);
	return false;
}

bool UAmmoCookOffBehaviour::GetIsValidCookOffAudioComponent() const
{
	if (M_CookOffAudioComponent.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_CookOffAudioComponent", "GetIsValidCookOffAudioComponent", this);
	return false;
}
