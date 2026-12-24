// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/RocketFrames/RocketFramesAimAbilityComponent.h"

#include "Engine/StaticMesh.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "RTS_Survival/Audio/FarLaunch/FarLaunchAudioSubsystem.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventTypes.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AttachedRockets/HideableInstancedStaticMeshComponent/RTSHidableInstancedStaticMeshComponent.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/AddOnArmorPanels/AddOnArmorPanelLayout.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/AddOnArmorPanels/AddOnArmorPanelsComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/Net/RackReplay.h"
#include "RTS_Survival/Weapons/Projectile/Projectile.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/SmallArmsProjectileManager.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"

namespace RocketFramesConstants
{
	constexpr int32 ReloadSeconds = 90;
	constexpr float AimRadius = 600.f;
	// Rockets land spread over this part of the aimed circle.
	constexpr float ScatterRadius = 450.f;
	constexpr float FacingToleranceDegrees = 8.f;
	// Half a turn of the KV-2 turret, with room for the hull slope; then the salvo goes off anyway.
	constexpr float MaxTurnWaitSeconds = 20.f;
	constexpr uint32 BlastParticles = 1;
	// Guests match the rockets with the host's by this tag.
	const FName RackTag(TEXT("RocketFrames"));
}

URocketFramesAimAbilityComponent::URocketFramesAimAbilityComponent()
	: UTankAimAbilityComponent()
{
	M_AimAbilitySettings.AimAbilityType = EAimAbilityType::ForgeRocketFrames;
	M_AimAbilitySettings.AimAssistType = EPlayerAimAbilityTypes::LargeCrosshair;
	M_AimAbilitySettings.Cooldown = RocketFramesConstants::ReloadSeconds;
	M_AimAbilitySettings.Radius = RocketFramesConstants::AimRadius;
	M_ProjectileVfxSettings.ShellType = EWeaponShellType::Shell_HEAT;
	M_ProjectileVfxSettings.WeaponCaliber = M_RocketSettings.WeaponCalibre;
	M_ProjectileVfxSettings.ProjectileNiagaraSystem = EProjectileNiagaraSystem::AttachedRocket;
}

int32 URocketFramesAimAbilityComponent::GetLoadedRockets() const
{
	int32 Loaded = 0;
	for (int32 SlotIndex = 0; SlotIndex < M_RocketSlots.Num(); ++SlotIndex)
	{
		Loaded += not M_FiredSlots.Contains(SlotIndex) && GetIsSlotOnIntactFrame(SlotIndex) ? 1 : 0;
	}
	return Loaded;
}

void URocketFramesAimAbilityComponent::BeginPlay()
{
	Super::BeginPlay();
	SetupProjectileManager();
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	// The turret child actor may still be in BeginPlay.
	M_SetupTimerHandle = World->GetTimerManager().SetTimerForNextTick(
		this, &URocketFramesAimAbilityComponent::SetupOnTurret);
}

void URocketFramesAimAbilityComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearDerivedTimers();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_SetupTimerHandle);
		World->GetTimerManager().ClearTimer(M_ReloadTimerHandle);
	}
	if (M_FramePanels.IsValid())
	{
		M_FramePanels->GetOnAddOnArmorPanelsChanged().Remove(M_PanelsChangedHandle);
	}
	Super::EndPlay(EndPlayReason);
}

void URocketFramesAimAbilityComponent::SetupOnTurret()
{
	const ATankMaster* const Tank = Cast<ATankMaster>(GetOwner());
	const TArray<ACPPTurretsMaster*> Turrets = IsValid(Tank) ? Tank->GetTurrets() : TArray<ACPPTurretsMaster*>();
	if (Turrets.IsEmpty() || not IsValid(Turrets[0]))
	{
		RTSFunctionLibrary::ReportError("Rocket frames on " + GetNameSafe(GetOwner()) + " found no turret to hang on.");
		return;
	}
	M_Turret = Turrets[0];
	CreateRockets(*Turrets[0]);
	BindFramePanels();
	RefreshVisibleRockets();
}

void URocketFramesAimAbilityComponent::SetupProjectileManager()
{
	ACPPGameState* const GameState = FRTS_Statics::GetGameState(this);
	if (not IsValid(GameState))
	{
		return;
	}
	TWeakObjectPtr<URocketFramesAimAbilityComponent> WeakThis(this);
	GameState->RegisterCallbackForSmallArmsProjectileMgr(
		[WeakThis](const TObjectPtr<ASmallArmsProjectileManager>& Manager)
		{
			if (WeakThis.IsValid())
			{
				WeakThis->M_ProjectileManager = Manager;
			}
		}, this);
}

void URocketFramesAimAbilityComponent::BindFramePanels()
{
	TInlineComponentArray<UAddOnArmorPanelsComponent*> PanelComponents(GetOwner());
	for (UAddOnArmorPanelsComponent* const Panels : PanelComponents)
	{
		if (not Panels->GetIsOnTurret())
		{
			continue;
		}
		M_FramePanels = Panels;
		M_PanelsChangedHandle = Panels->GetOnAddOnArmorPanelsChanged().AddUObject(
			this, &URocketFramesAimAbilityComponent::OnFramePanelsChanged);
		return;
	}
	RTSFunctionLibrary::ReportError("Rocket frames on " + GetNameSafe(GetOwner()) +
		" have no turret panels; the rockets cannot be shot off.");
}

void URocketFramesAimAbilityComponent::CreateRockets(ACPPTurretsMaster& Turret)
{
	if (not IsValid(M_RocketMesh) || M_RocketSlots.IsEmpty())
	{
		RTSFunctionLibrary::ReportError("Rocket frames on " + GetNameSafe(GetOwner()) + " have no rocket mesh or slots.");
		return;
	}
	M_Rockets = NewObject<URTSHidableInstancedStaticMeshComponent>(&Turret);
	M_Rockets->ComponentTags.Add(RocketFramesConstants::RackTag);
	M_Rockets->SetStaticMesh(M_RocketMesh);
	M_Rockets->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_Rockets->SetCanEverAffectNavigation(false);
	M_Rockets->SetupAttachment(Turret.GetRootComponent());
	M_Rockets->RegisterComponent();
	for (const FTransform& Slot : M_RocketSlots)
	{
		M_Rockets->AddInstance(Slot, false);
	}
	RTSRackReplay::Ready(GetOwner());
}

bool URocketFramesAimAbilityComponent::GetUsesWeaponBehaviour() const
{
	return false;
}

bool URocketFramesAimAbilityComponent::GetAbilityMaxRange(float& OutMaxRange) const
{
	OutMaxRange = M_RocketSettings.Range;
	return true;
}

void URocketFramesAimAbilityComponent::ExecuteAbilityInRange(const FVector& TargetLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	UWorld* const World = GetWorld();
	if (not IsValid(World) || not GetIsValidTurret() || FindNextLoadedSlot() == INDEX_NONE)
	{
		HandleBehaviourDurationFinished(true);
		return;
	}
	M_SalvoTarget = TargetLocation;
	M_TurnWaitSeconds = 0.f;
	M_Turret->SetEngageGroundLocation(TargetLocation);
	World->GetTimerManager().SetTimer(M_SalvoTimerHandle, this, &URocketFramesAimAbilityComponent::OnSalvoTimer,
	                                  M_RocketSettings.SecondsBetweenRockets, true);
}

void URocketFramesAimAbilityComponent::OnSalvoTimer()
{
	if (GetShouldWaitForTurret())
	{
		return;
	}
	const int32 SlotIndex = FindNextLoadedSlot();
	if (SlotIndex != INDEX_NONE)
	{
		LaunchRocket(SlotIndex);
	}
	if (FindNextLoadedSlot() != INDEX_NONE)
	{
		return;
	}
	HandleBehaviourDurationFinished(true);
}

bool URocketFramesAimAbilityComponent::GetShouldWaitForTurret()
{
	if (not M_FiredSlots.IsEmpty() || not GetIsValidTurret()
		|| M_TurnWaitSeconds >= RocketFramesConstants::MaxTurnWaitSeconds)
	{
		return false;
	}
	const float WantedYaw = (M_SalvoTarget - M_Turret->GetActorLocation()).Rotation().Yaw;
	const float YawError = FMath::FindDeltaAngleDegrees(M_Turret->GetActorRotation().Yaw, WantedYaw);
	if (FMath::Abs(YawError) <= RocketFramesConstants::FacingToleranceDegrees)
	{
		return false;
	}
	M_TurnWaitSeconds += M_RocketSettings.SecondsBetweenRockets;
	return true;
}

void URocketFramesAimAbilityComponent::LaunchRocket(const int32 SlotIndex)
{
	// Marked first: a rocket that cannot launch must not keep the salvo running.
	M_FiredSlots.Add(SlotIndex);
	StartReloadTimer();
	RefreshVisibleRockets();
	if (not GetIsValidRockets() || not GetIsValidProjectileManager())
	{
		return;
	}
	AProjectile* const Projectile = M_ProjectileManager->GetDormantTankProjectile();
	if (not IsValid(Projectile))
	{
		RTSFunctionLibrary::ReportError("Rocket frames: the projectile pool is empty.");
		return;
	}
	const FTransform LaunchTransform = M_RocketSlots[SlotIndex] * M_Rockets->GetComponentTransform();
	SetupRocketFlight(*Projectile, LaunchTransform);
	PlayLaunchEffects(LaunchTransform.GetLocation(), LaunchTransform.Rotator());
}

void URocketFramesAimAbilityComponent::SetupRocketFlight(AProjectile& Projectile,
                                                         const FTransform& LaunchTransform) const
{
	const FVector LaunchLocation = LaunchTransform.GetLocation();
	const FVector2D Scatter = FMath::RandPointInCircle(RocketFramesConstants::ScatterRadius);
	const FVector Landing = M_SalvoTarget + FVector(Scatter.X, Scatter.Y, 0.0);
	const FRocketFramesSettings& Rocket = M_RocketSettings;
	const float Speed = Rocket.ProjectileSpeed * DeveloperSettings::GamePlay::Projectile::GlobalProjectileSpeedMlt;
	const TArray<AActor*> ActorsToIgnore = {GetOwner(), M_Turret.Get()};
	Projectile.SetupProjectileForNewLaunch(
		nullptr, ERTSDamageType::Kinetic, Rocket.Range, Rocket.Damage, Rocket.ArmorPen, Rocket.ArmorPen,
		RocketFramesConstants::BlastParticles, Rocket.BlastRadius, Rocket.BlastDamage, Rocket.ArmorPen,
		GetOwningPlayer(), M_ImpactVfx.SurfaceImpactEffects, M_ImpactVfx.BounceEffect, M_ImpactVfx.BounceSound,
		M_ImpactVfx.ImpactScale, M_ImpactVfx.BounceScale, Speed, LaunchLocation, LaunchTransform.Rotator(),
		M_ImpactVfx.ImpactAttenuation, M_ImpactVfx.ImpactConcurrency, M_ProjectileVfxSettings,
		EWeaponShellType::Shell_HEAT, ActorsToIgnore, Rocket.WeaponCalibre);
	Projectile.SetupArcedLaunch(LaunchLocation, Landing, Speed, Rocket.Range, M_ArcSettings,
	                            M_ImpactVfx.LaunchAttenuation, M_ImpactVfx.LaunchConcurrency);
	Projectile.SetupAttachedRocketMesh(M_RocketMesh);
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
	{
		Projectile.NetNoteLaunch(ERTSNetShellKind::Arced, GetOwner());
	}
}

void URocketFramesAimAbilityComponent::NetCopy_Shell(AProjectile& Shell, const FRTSNetShellLaunch& Launch) const
{
	FWeaponData Data;
	Data.ShellType = EWeaponShellType::Shell_HEAT;
	Data.WeaponCalibre = M_RocketSettings.WeaponCalibre;
	// The launch effects are this component's own, so the shell only gets the impact part.
	FWeaponVFX ImpactOnly = M_ImpactVfx;
	ImpactOnly.LaunchSound = nullptr;
	ImpactOnly.LaunchEffectSettings = FLaunchEffectSettings();
	Shell.NetCopy_Barrage(Data, ImpactOnly, M_ProjectileVfxSettings);
	Shell.SetupAttachedRocketMesh(M_RocketMesh);
	PlayLaunchEffects(Launch.Position, Launch.Direction);
}

void URocketFramesAimAbilityComponent::PlayLaunchEffects(const FVector& LaunchLocation,
                                                         const FRotator& LaunchRotation) const
{
	if (IsValid(M_LaunchEffect))
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), M_LaunchEffect, LaunchLocation, LaunchRotation);
	}
	if (IsValid(M_LaunchSound))
	{
		UFarLaunchAudioSubsystem::PlayLaunchSoundAtLocation(this, M_LaunchSound, LaunchLocation,
		                                                     M_ImpactVfx.LaunchAttenuation,
		                                                     M_ImpactVfx.LaunchConcurrency,
		                                                     M_RocketSettings.WeaponCalibre);
	}
}

void URocketFramesAimAbilityComponent::StartReloadTimer()
{
	UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	// Restarted by every rocket, so it ends with the card's cooldown, which starts after the last one.
	World->GetTimerManager().SetTimer(M_ReloadTimerHandle, this, &URocketFramesAimAbilityComponent::ReloadRockets,
	                                  M_AimAbilitySettings.Cooldown, false);
}

void URocketFramesAimAbilityComponent::ReloadRockets()
{
	M_FiredSlots.Reset();
	RefreshVisibleRockets();
}

int32 URocketFramesAimAbilityComponent::FindNextLoadedSlot() const
{
	const int32 HalfCount = FMath::Max(1, M_RocketSlots.Num() / 2);
	// Left and right in turn: the slot list holds one side after the other.
	for (int32 Step = 0; Step < M_RocketSlots.Num(); ++Step)
	{
		const int32 SlotIndex = (Step % 2) * HalfCount + Step / 2;
		if (M_RocketSlots.IsValidIndex(SlotIndex) && not M_FiredSlots.Contains(SlotIndex)
			&& GetIsSlotOnIntactFrame(SlotIndex))
		{
			return SlotIndex;
		}
	}
	return INDEX_NONE;
}

bool URocketFramesAimAbilityComponent::GetIsSlotOnIntactFrame(const int32 SlotIndex) const
{
	if (not M_FramePanels.IsValid())
	{
		return true;
	}
	return M_FramePanels->GetIsSideIntact(M_RocketSlots[SlotIndex].GetLocation().Y < 0.0
		                                      ? EAddOnArmorPanelSide::Left
		                                      : EAddOnArmorPanelSide::Right);
}

void URocketFramesAimAbilityComponent::OnFramePanelsChanged(const int32 HiddenPanelMask, const bool bThrowsDebris)
{
	RefreshVisibleRockets();
}

void URocketFramesAimAbilityComponent::RefreshVisibleRockets()
{
	if (FRTSNetRole::GetIsConnectedClient(*this) || not GetIsValidRockets())
	{
		return;
	}
	for (int32 SlotIndex = 0; SlotIndex < M_RocketSlots.Num(); ++SlotIndex)
	{
		const bool bShouldHide = M_FiredSlots.Contains(SlotIndex) || not GetIsSlotOnIntactFrame(SlotIndex);
		if (M_Rockets->GetIsInstanceHidden(SlotIndex) != bShouldHide)
		{
			M_Rockets->SetInstanceHidden(SlotIndex, bShouldHide);
		}
	}
	RTSRackReplay::Changed(GetOwner());
}

void URocketFramesAimAbilityComponent::ClearDerivedTimers()
{
	Super::ClearDerivedTimers();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_SalvoTimerHandle);
	}
}

int32 URocketFramesAimAbilityComponent::GetOwningPlayer() const
{
	const AActor* const Owner = GetOwner();
	const URTSComponent* const RTSComponent = IsValid(Owner) ? Owner->FindComponentByClass<URTSComponent>() : nullptr;
	return IsValid(RTSComponent) ? RTSComponent->GetOwningPlayer() : INDEX_NONE;
}

bool URocketFramesAimAbilityComponent::GetIsValidTurret() const
{
	if (M_Turret.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_Turret", "GetIsValidTurret", GetOwner());
	return false;
}

bool URocketFramesAimAbilityComponent::GetIsValidRockets() const
{
	if (IsValid(M_Rockets))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_Rockets", "GetIsValidRockets", GetOwner());
	return false;
}

bool URocketFramesAimAbilityComponent::GetIsValidProjectileManager() const
{
	if (M_ProjectileManager.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_ProjectileManager", "GetIsValidProjectileManager", GetOwner());
	return false;
}
