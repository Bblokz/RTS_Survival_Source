// Copyright (C) Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/Net/RTSNetWreck.h"
#include "RTS_Survival/Units/Tanks/AITankMaster.h"
#include "RTS_Survival/Enemy/DugInContactWarning/DugInContactWarningSubsystem.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "Engine/GameInstance.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Audio/SpacialVoiceLinePlayer/SpatialVoiceLinePlayer.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Behaviours/Derived/Damage/AmmoCookOff/AmmoCookOffBehaviour.h"
#include "RTS_Survival/Behaviours/Derived/Damage/TankEngineFire/TankEngineFireBehaviour.h"
#include "RTS_Survival/Collapse/FRTS_Collapse/FRTS_Collapse.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Units/Tanks/WreckTurretToss/WreckEngineFireDeathComponent.h"
#include "RTS_Survival/Units/Tanks/WreckTurretToss/WreckTurretTossComponent.h"
#include "RTS_Survival/Units/Tanks/WreckTurretToss/WreckDeathVariantSubsystem.h"
#include "RTS_Survival/Units/Tanks/WreckTurretToss/WreckRegularDeath.h"
#include "RTS_Survival/Units/Tanks/WreckTurretToss/WreckWheelToss.h"
#include "RTS_Survival/Units/Tanks/CrewEscape/VehicleCrewEscapeSubsystem.h"
#include "RTS_Survival/Weapons/Projectile/Projectile.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/Pooling/AnimatedTextWidgetPoolManager/AnimatedTextWidgetPoolManager.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/AddOnArmorPanels/AddOnArmorPanelsComponent.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/VehicleModules/VehicleModuleSubsystem.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"
#include "RTS_Survival/Utils/RTSRichTextConverters/FRTSRichTextConverter.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedAnimationInstance.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/PathFollowingComponent/TrackPathFollowingComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/Components/ChaosTankMovementComponent.h"
#include "RTS_Survival/Utils/AOE/BlastThrow/RTSBlastThrowSubsystem.h"

using namespace VehicleModuleBalance;

namespace TankMasterModuleHelpers
{
	ERTSVoiceLine GetVoiceLineForDestroyedModule(const EVehicleModuleTypes Type)
	{
		switch (Type)
		{
		case EVehicleModuleTypes::Engine:
			return ERTSVoiceLine::LostEngine;
		case EVehicleModuleTypes::Tracks:
		case EVehicleModuleTypes::Wheels:
			return ERTSVoiceLine::LostTrack;
		case EVehicleModuleTypes::Turret:
		case EVehicleModuleTypes::Weapon:
			return ERTSVoiceLine::LostGun;
		default:
			return ERTSVoiceLine::None;
		}
	}
}

// ----------------------------------------------------------------------------------------------------
// Initialization
// ----------------------------------------------------------------------------------------------------

void ATankMaster::BeginPlay_OnModulesComplete_FinalizeVehicleModules()
{
	UArmorCalculation* ArmorCalculation = FindComponentByClass<UArmorCalculation>();
	if (not IsValid(ArmorCalculation))
	{
		return;
	}
	BeginVehicleModuleFinalization(ArmorCalculation);
}

void ATankMaster::BeginVehicleModuleFinalization(UArmorCalculation* ArmorCalculation)
{
	if (not IsValid(ArmorCalculation) || M_TurretModuleRegistration.bBlueprintModuleSetupComplete
		|| bM_AreVehicleModulesInitialized)
	{
		return;
	}
	M_ModuleArmor = ArmorCalculation;
	M_TurretModuleRegistration.bBlueprintModuleSetupComplete = true;
	// Child actors and their Blueprint weapons may still be in BeginPlay. Discover mounts next tick.
	ScheduleInitialTurretDiscovery();
}

void ATankMaster::FinalizeVehicleModulesAfterTurretRegistration()
{
	if (bM_AreVehicleModulesInitialized || not GetIsValidModuleArmor())
	{
		return;
	}
	// Like turret modules, add-on panel zones install a tick after BeginPlay: Blueprints may clear and register the
	// hull armour again after their module setup, which drops coverage set up before that.
	for (UAddOnArmorPanelsComponent* const AddOnArmorPanels : TInlineComponentArray<UAddOnArmorPanelsComponent*>(this))
	{
		AddOnArmorPanels->InstallAddOnArmorZones(M_ModuleArmor.Get());
	}
	if (M_ModuleArmor->GetInstalledModuleCount() <= 0)
	{
		return;
	}
	if (not GetIsValidHealthComponent())
	{
		return;
	}
	// Both tank and turret modules receive HP from the initialized hull MaxHealth at this boundary.
	if (not M_ModuleArmor->FinalizeVehicleModuleSetup(this, HealthComponent->GetMaxHealth()))
	{
		return;
	}

	bM_AreVehicleModulesInitialized = true;
	BeginPlay_InitVehicleModuleBindings();
	RefreshMountedModuleBehaviours();
	HealthComponent->InitializeTankRepairOwner(this);
	HealthComponent->InitializeTankModulePresentation(this);
	RefreshModuleRepairCounts();
	HealthComponent->SynchronizeModuleIconSnapshot(M_ModuleArmor->GetModuleIconStates());
	InitializeCrewRepairAbilitySlot();
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		NetCopy_FlushModuleLook();
	}
}

void ATankMaster::BeginPlay_InitVehicleModuleBindings()
{
	const UGameInstance* GameInstance = GetGameInstance();
	M_VehicleModuleSubsystem = IsValid(GameInstance) ? GameInstance->GetSubsystem<UVehicleModuleSubsystem>() : nullptr;

	M_MaxHealthChangedHandle = HealthComponent->GetOnMaxHealthChanged().AddUObject(
		this, &ATankMaster::OnTankMaxHealthChanged);

	if (GetIsValidBehaviourComponent())
	{
		M_ModuleBehavioursAppliedHandle = BehaviourComponent->GetOnModuleBehavioursApplied().AddUObject(
			this, &ATankMaster::OnModuleBehavioursApplied);
	}
}

void ATankMaster::CleanupVehicleModuleBindings()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_TurretModuleRegistration.InitialTurretDiscoveryTimer);
	}
	if (IsValid(HealthComponent) && M_MaxHealthChangedHandle.IsValid())
	{
		HealthComponent->GetOnMaxHealthChanged().Remove(M_MaxHealthChangedHandle);
	}
	if (IsValid(BehaviourComponent) && M_ModuleBehavioursAppliedHandle.IsValid())
	{
		BehaviourComponent->GetOnModuleBehavioursApplied().Remove(M_ModuleBehavioursAppliedHandle);
	}
	M_MaxHealthChangedHandle.Reset();
	M_ModuleBehavioursAppliedHandle.Reset();
	M_DeferredModuleBlueprintEvents.Reset();
	// Turrets ending play after the tank then find nothing to cancel and trigger no module work.
	M_TurretModuleRegistration = FTankTurretModuleRegistrationState();
}

void ATankMaster::OnModuleEngineDamaged(
	const FModuleStateChange& Change, const float RemainingModuleHp, const bool bIsChangeToDamagedState)
{
	if (not bIsChangeToDamagedState)
	{
		return;
	}
	(void)StartEngineFireChance(Change.NewState, Change.DamageShellType);
	
	if (Change.NewState == EVehicleModuleState::Destroyed)
	{
		PlayVoiceLineForDamageOnRadioIfSelected(ERTSVoiceLine::LostEngine, true);
	}
	else
	{
		PlayVoiceLineForDamageOnRadioIfSelected(ERTSVoiceLine::EngineDamage, false);
	}
}

bool ATankMaster::StartEngineFireChance(const EVehicleModuleState EngineState, const EWeaponShellType ShellType)
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return false;
	}
	if (not GetIsValidModuleArmor() || not M_ModuleArmor->GetAreEngineFiresEnabled())
	{
		return false;
	}

	const float FireChance = EngineFire::GetChance(EngineState, ShellType);
	if (FireChance <= 0.f || FMath::FRand() >= FireChance)
	{
		return false;
	}
	return AddEngineFireBehaviour();
}

void ATankMaster::IgniteEngineIfUnlit()
{
	if (FRTSNetRole::GetIsConnectedClient(*this) || not IsUnitAlive() || bM_IsEngineBurning
		|| not GetIsValidModuleArmor() || not M_ModuleArmor->GetAreEngineFiresEnabled())
	{
		return;
	}
	AddEngineFireBehaviour();
}

bool ATankMaster::AddEngineFireBehaviour()
{
	const TSubclassOf<UTankEngineFireBehaviour> FireBehaviourClass = GetEngineFireBehaviourClass();
	if (FireBehaviourClass == nullptr || not GetIsValidBehaviourComponent())
	{
		return false;
	}
	BehaviourComponent->AddBehaviour(FireBehaviourClass);
	ShowModuleFirePopup(TEXT("ENGINE FIRE"));
	return true;
}

TSubclassOf<UTankEngineFireBehaviour> ATankMaster::GetEngineFireBehaviourClass() const
{
	if (not GetIsValidModuleArmor())
	{
		return nullptr;
	}
	if (not GetIsValidVehicleModuleSubsystem())
	{
		return nullptr;
	}
	return M_VehicleModuleSubsystem->GetEngineFireBehaviourClass(M_ModuleArmor->GetVehicleModuleProfile());
}

bool ATankMaster::StartAmmoCookOffChance(const EVehicleModuleState AmmoState)
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return false;
	}
	if (not GetIsValidModuleArmor() || not M_ModuleArmor->GetAreAmmoCookOffsEnabled())
	{
		return false;
	}

	const float CookOffChance = AmmoCookOff::GetChance(
		AmmoState, ACPPGameState::GetIsRealisticVehicleBalance(this));
	if (CookOffChance <= 0.f || FMath::FRand() >= CookOffChance)
	{
		return false;
	}
	const TSubclassOf<UAmmoCookOffBehaviour> CookOffBehaviourClass = GetAmmoCookOffBehaviourClass();
	if (CookOffBehaviourClass == nullptr || not GetIsValidBehaviourComponent()
		|| BehaviourComponent->GetBehaviourByClass(CookOffBehaviourClass) != nullptr)
	{
		return false;
	}
	BehaviourComponent->AddBehaviour(CookOffBehaviourClass);
	ShowModuleFirePopup(TEXT("AMMO COOK OFF"));
	return true;
}

TSubclassOf<UAmmoCookOffBehaviour> ATankMaster::GetAmmoCookOffBehaviourClass() const
{
	if (not GetIsValidModuleArmor() || not GetIsValidVehicleModuleSubsystem())
	{
		return nullptr;
	}
	return M_VehicleModuleSubsystem->GetAmmoCookOffBehaviourClass(M_ModuleArmor->GetVehicleModuleProfile());
}

// ----------------------------------------------------------------------------------------------------
// Ammo cook-off death
// ----------------------------------------------------------------------------------------------------

namespace TankWreckTurretToss
{
	bool GetHasComponentNamed(const AActor* Wreck, const FName ComponentName)
	{
		TArray<UStaticMeshComponent*> MeshComponents;
		Wreck->GetComponents<UStaticMeshComponent>(MeshComponents);
		return MeshComponents.ContainsByPredicate([ComponentName](const UStaticMeshComponent* MeshComponent)
		{
			return IsValid(MeshComponent) && MeshComponent->GetFName() == ComponentName;
		});
	}

	void StartOnWreck(AActor* Wreck, const FWreckTurretTossSettings& Settings, const float LiveTurretYawOffset)
	{
		// Other spawned debris has no hull to burn or turret to throw.
		if (not IsValid(Wreck) || not GetHasComponentNamed(Wreck, Settings.HullComponentName))
		{
			return;
		}

		UWreckTurretTossComponent* TossComponent = NewObject<UWreckTurretTossComponent>(Wreck);
		Wreck->AddInstanceComponent(TossComponent);
		TossComponent->RegisterComponent();
		if (not TossComponent->StartToss(Settings, LiveTurretYawOffset))
		{
			TossComponent->DestroyComponent();
		}
	}
}

namespace TankWreckEngineFire
{
	/** Everything the wreck needs from the dying tank, read before the tank is destroyed. */
	struct FEngineFireDeathRequest
	{
		FWreckEngineFireDeathSettings Settings;
		FVector EngineWorldLocation = FVector::ZeroVector;
		FVector EngineDirection = FVector::ZeroVector;
		bool bIsAmmoCookOffDeath = false;
	};

	void StartOnWreck(AActor* Wreck, const FEngineFireDeathRequest& Request)
	{
		// Other spawned debris has no hull to burn.
		if (not IsValid(Wreck) || not TankWreckTurretToss::GetHasComponentNamed(Wreck, Request.Settings.HullComponentName))
		{
			return;
		}

		UWreckEngineFireDeathComponent* EngineFireComponent = NewObject<UWreckEngineFireDeathComponent>(Wreck);
		Wreck->AddInstanceComponent(EngineFireComponent);
		EngineFireComponent->RegisterComponent();
		if (not EngineFireComponent->StartEngineFireDeath(Request.Settings, Request.EngineWorldLocation,
		                                                  Request.EngineDirection, Request.bIsAmmoCookOffDeath))
		{
			EngineFireComponent->DestroyComponent();
		}
	}
}

void ATankMaster::DestroyAndSpawnActorsWithTurretToss(const FDestroySpawnActorsParameters& SpawnParams,
                                                      const FCollapseFX CollapseFX)
{
	const bool bExplodeFuel = bM_DiedWhileEngineBurning && M_EngineFireDeathSettings.bExplodeFuelOnEngineFireDeath;
	DestroyAndSpawnActorsWithDeathEffects(SpawnParams, CollapseFX, true, bExplodeFuel);
}

void ATankMaster::DestroyAndSpawnActors(const FDestroySpawnActorsParameters& SpawnParams, const FCollapseFX CollapseFX)
{
	const bool bTossTurret = (bM_DiedWhileAmmoCookingOff && M_TurretTossSettings.bTossTurretOnCookOffDeath)
		|| M_DiedBlastToss.GetIsSet();
	const bool bExplodeFuel = bM_DiedWhileEngineBurning && M_EngineFireDeathSettings.bExplodeFuelOnEngineFireDeath;
	if (bTossTurret || bExplodeFuel)
	{
		DestroyAndSpawnActorsWithDeathEffects(SpawnParams, CollapseFX, bTossTurret, bExplodeFuel);
		return;
	}
	if (M_RegularDeathSettings.bVaryRegularDeaths)
	{
		DestroyAndSpawnActorsWithRegularDeath(SpawnParams, CollapseFX);
		return;
	}
	// Same as AHpPawnMaster::DestroyAndSpawnActors, plus the wreck hook.
	FRTS_Collapse::OnDestroySpawnActors(this, SpawnParams, CollapseFX, MakeWreckSpawnedCallback(nullptr));
}

void ATankMaster::AddWreckSpawnedHook(TFunction<void(AActor*)> Hook)
{
	if (Hook)
	{
		M_AddedWreckSpawnedHooks.Add(MoveTemp(Hook));
	}
}

void ATankMaster::DestroyAndSpawnActorsWithRegularDeath(const FDestroySpawnActorsParameters& SpawnParams,
                                                        const FCollapseFX& CollapseFX)
{
	// Read now: the tank may be destroyed before the wreck class finished loading.
	FWreckRegularDeathRequest Request;
	Request.Settings = M_RegularDeathSettings;
	const uint8 Variant = FRTSNetRole::GetIsConnectedClient(*this) ? 0 : uint8(DrawRegularDeathVariant()) + 1;
	Request.KillShotDirection = not (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld())) ? M_KillShotDirection :
		M_KillShotDirection.IsNearlyZero() ? FVector::ZeroVector :
		FRotator(0.f, FRotator::DecompressAxisFromByte(FRotator::CompressAxisToByte(M_KillShotDirection.Rotation().Yaw)), 0.f).Vector();
	Request.bIsSeen = OnUnitDies_GetIsSeen();
	Request.TankSubtype = IsValid(RTSComponent) ? RTSComponent->GetSubtypeAsTankSubtype() : ETankSubtype::Tank_None;
	// Tracked chassis (tanks and half-tracks) animate with the tracked instance; wheeled cars and trucks do not.
	const USkeletalMeshComponent* ChassisMesh = GetTankMesh();
	Request.bHasTrackWheels = IsValid(ChassisMesh) && IsValid(ChassisMesh->GetAnimInstance())
		&& ChassisMesh->GetAnimInstance()->IsA<UTrackedAnimationInstance>();
	FRTS_Collapse::OnDestroySpawnActors(this, SpawnParams, CollapseFX,
	                                    MakeWreckSpawnedCallback([Request](AActor* SpawnedActor, const uint8 Choice, const float) mutable
	                                    {
		                                    Request.Variant = ERegularDeathVariant(Choice - 1);
		                                    FWreckRegularDeath::StartOnWreck(SpawnedActor, Request);
	                                    }, Variant));
}

ERegularDeathVariant ATankMaster::DrawRegularDeathVariant()
{
	if (M_DebugRegularDeathVariant.IsSet())
	{
		const ERegularDeathVariant DebugVariant = M_DebugRegularDeathVariant.GetValue();
		M_DebugRegularDeathVariant.Reset();
		return DebugVariant;
	}
	UWorld* World = GetWorld();
	UWreckDeathVariantSubsystem* VariantSubsystem = IsValid(World)
		                                                ? World->GetSubsystem<UWreckDeathVariantSubsystem>()
		                                                : nullptr;
	return IsValid(VariantSubsystem) ? VariantSubsystem->DrawVariant() : ERegularDeathVariant::Standard;
}

float ATankMaster::TakeDamage(const float DamageAmount, FDamageEvent const& DamageEvent,
                              AController* EventInstigator, AActor* DamageCauser)
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		// Project damage convention: zero reports a kill.
		return 1.f;
	}
	if (bM_IsSwallowed)
	{
		// Out of reach under the Purple Death; it dies when it has sunk.
		return 1.f;
	}
	// Only projectiles give the debris a direction; trace weapons, splash and burning do not.
	const AProjectile* Projectile = Cast<AProjectile>(DamageCauser);
	if (IsValid(Projectile))
	{
		const FVector ProjectileVelocity = Projectile->GetVelocity();
		M_IncomingProjectileDirection = ProjectileVelocity.IsNearlyZero()
			                                ? Projectile->GetActorForwardVector()
			                                : ProjectileVelocity.GetSafeNormal();
	}
	RecordIncomingBlastToss(DamageEvent);
	if (bM_ReportsDugInContact)
	{
		if (UDugInContactWarningSubsystem* ContactWarning = UDugInContactWarningSubsystem::Get(this))
		{
			ContactWarning->OnWatchedTankDamaged(this, DamageCauser, EventInstigator);
		}
	}
	// A killing hit dies inside Super; UnitDies snapshots the direction before it is cleared again.
	const float Result = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	M_IncomingProjectileDirection = FVector::ZeroVector;
	M_IncomingBlastToss = FTankBlastTurretToss();
	return Result;
}

void ATankMaster::RecordIncomingBlastToss(FDamageEvent const& DamageEvent)
{
	FVector Epicenter;
	const FRTSBlastThrow* BlastThrow = URTSBlastThrowSubsystem::FindForDamageEvent(this, DamageEvent, Epicenter);
	if (BlastThrow == nullptr || not BlastThrow->bTossTurrets)
	{
		return;
	}
	const FVector AwayFromBlast = (GetActorLocation() - Epicenter).GetSafeNormal2D();
	M_IncomingBlastToss.SideDirection = AwayFromBlast.IsNearlyZero() ? GetActorForwardVector() : AwayFromBlast;
	M_IncomingBlastToss.SpeedScale = BlastThrow->TurretTossSpeedScale;
	// The debris of other deaths and the blown-off skirts fly the same way.
	if (M_IncomingProjectileDirection.IsNearlyZero())
	{
		M_IncomingProjectileDirection = M_IncomingBlastToss.SideDirection;
	}
}

void ATankMaster::Debug_DieRegularDeath(const ERegularDeathVariant Variant, const FVector KillShotDirection)
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (not IsUnitAlive())
	{
		return;
	}
	M_DebugRegularDeathVariant = Variant;
	M_IncomingProjectileDirection = KillShotDirection.GetSafeNormal();
	UnitDies(ERTSDeathType::Kinetic);
	M_IncomingProjectileDirection = FVector::ZeroVector;
}

void ATankMaster::DieSunkThroughIce()
{
	if (not IsUnitAlive())
	{
		return;
	}
	// A client decides no death: the host's death event ends the tank.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	UnitDies(ERTSDeathType::Scavenging);
}

void ATankMaster::DestroyAndSpawnActorsWithDeathEffects(const FDestroySpawnActorsParameters& SpawnParams,
                                                        const FCollapseFX& CollapseFX, const bool bTossTurret,
                                                        const bool bExplodeFuel)
{
	// Read now: the tank may be destroyed before the wreck class finished loading.
	FWreckTurretTossSettings TossSettings = M_TurretTossSettings;
	if (M_DiedBlastToss.GetIsSet())
	{
		const uint8 Yaw = FRotator::CompressAxisToByte(M_DiedBlastToss.SideDirection.Rotation().Yaw);
		TossSettings.ForcedSideDirection = (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
			? FRotator(0.f, FRotator::DecompressAxisFromByte(Yaw), 0.f).Vector() : M_DiedBlastToss.SideDirection;
		TossSettings.LaunchSpeedScale = M_DiedBlastToss.SpeedScale;
	}
	if (bTossTurret && not IsValid(TossSettings.LaunchSound))
	{
		TossSettings.LaunchSound = GetCookOffTurretLaunchSound();
	}
	const float LiveTurretYawOffset = GetLiveTurretYawOffset();

	TankWreckEngineFire::FEngineFireDeathRequest EngineFireRequest;
	if (bExplodeFuel)
	{
		EngineFireRequest.Settings = M_EngineFireDeathSettings;
		EngineFireRequest.EngineWorldLocation = GetEngineWorldLocation();
		const FVector FromCentre = EngineFireRequest.EngineWorldLocation - GetActorLocation();
		const FVector HorizontalFromCentre(FromCentre.X, FromCentre.Y, 0.f);
		// An engine fire placed on the pivot gives no direction; most engines sit at the rear.
		EngineFireRequest.EngineDirection = HorizontalFromCentre.IsNearlyZero(1.f)
			                                    ? -GetActorForwardVector()
			                                    : HorizontalFromCentre.GetSafeNormal();
		// The turret toss owns the big blast; the fuel then only burns.
		EngineFireRequest.bIsAmmoCookOffDeath = bTossTurret;
	}

	FRTS_Collapse::OnDestroySpawnActors(this, SpawnParams, CollapseFX, MakeWreckSpawnedCallback(
	                                    [TossSettings, LiveTurretYawOffset, EngineFireRequest, bTossTurret,
		                                    bExplodeFuel](AActor* SpawnedActor, const uint8, const float SpeedScale) mutable
	                                    {
		                                    // Char the wreck before the toss throws debris, so the debris stays clean.
		                                    if (bExplodeFuel)
		                                    {
			                                    TankWreckEngineFire::StartOnWreck(SpawnedActor, EngineFireRequest);
		                                    }
		                                    if (bTossTurret)
		                                    {
			                                    if (not TossSettings.ForcedSideDirection.IsNearlyZero())
			                                    {
				                                    TossSettings.LaunchSpeedScale = SpeedScale;
			                                    }
			                                    TankWreckTurretToss::StartOnWreck(
				                                    SpawnedActor, TossSettings, LiveTurretYawOffset);
		                                    }
	                                    }, bTossTurret ? WreckNet::Turret : WreckNet::Engine));
}

FVector ATankMaster::GetEngineWorldLocation() const
{
	const TSubclassOf<UTankEngineFireBehaviour> EngineFireClass = GetEngineFireBehaviourClass();
	FVector EngineLocation;
	if (EngineFireClass != nullptr
		&& EngineFireClass->GetDefaultObject<UTankEngineFireBehaviour>()->GetFireWorldLocation(*this, EngineLocation))
	{
		return EngineLocation;
	}

	// Project convention: every tank mesh set carries an EngineFire socket.
	static const FName EngineFireSocketName = TEXT("EngineFire");
	TInlineComponentArray<UMeshComponent*> TankMeshes(this);
	for (const UMeshComponent* TankMesh : TankMeshes)
	{
		if (IsValid(TankMesh) && TankMesh->DoesSocketExist(EngineFireSocketName))
		{
			return TankMesh->GetSocketLocation(EngineFireSocketName);
		}
	}

	// No socket: the rear top of the vehicle.
	constexpr float RearShareOfHalfLength = 0.6f;
	const FBox TankBounds = GetComponentsBoundingBox(false);
	const FVector RearTop = GetActorLocation() - GetActorForwardVector() * TankBounds.GetExtent().X * RearShareOfHalfLength;
	return FVector(RearTop.X, RearTop.Y, TankBounds.Max.Z);
}

bool ATankMaster::StartAmmoDetonation()
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return false;
	}
	if (not IsUnitAlive() || not GetIsValidModuleArmor() || not M_ModuleArmor->GetAreAmmoCookOffsEnabled())
	{
		return false;
	}

	const TSubclassOf<UAmmoCookOffBehaviour> CookOffBehaviourClass = GetAmmoCookOffBehaviourClass();
	if (CookOffBehaviourClass != nullptr && GetIsValidBehaviourComponent()
		&& BehaviourComponent->GetBehaviourByClass(CookOffBehaviourClass) == nullptr)
	{
		BehaviourComponent->AddBehaviour(CookOffBehaviourClass);
	}
	// Tanks without a cook-off profile still show the cook-off death.
	bM_IsAmmoCookingOff = true;
	return true;
}

bool ATankMaster::StartFuelDetonation()
{
	if (FRTSNetRole::GetIsConnectedClient(*this) || not IsUnitAlive() || not GetIsValidModuleArmor() || not M_ModuleArmor->GetAreEngineFiresEnabled())
	{
		return false;
	}

	const TSubclassOf<UTankEngineFireBehaviour> EngineFireClass = GetEngineFireBehaviourClass();
	if (EngineFireClass != nullptr && GetIsValidBehaviourComponent()
		&& BehaviourComponent->GetBehaviourByClass(EngineFireClass) == nullptr)
	{
		BehaviourComponent->AddBehaviour(EngineFireClass);
	}
	// Tanks without an engine fire profile still show the fuel explosion death.
	bM_IsEngineBurning = true;
	return true;
}

void ATankMaster::Debug_DieDuringAmmoCookOff()
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (not IsUnitAlive())
	{
		return;
	}

	const TSubclassOf<UAmmoCookOffBehaviour> CookOffBehaviourClass = GetAmmoCookOffBehaviourClass();
	if (CookOffBehaviourClass != nullptr && GetIsValidBehaviourComponent()
		&& BehaviourComponent->GetBehaviourByClass(CookOffBehaviourClass) == nullptr)
	{
		BehaviourComponent->AddBehaviour(CookOffBehaviourClass);
	}
	// Tanks without a cook-off profile still show the cook-off death.
	bM_IsAmmoCookingOff = true;
	UnitDies(ERTSDeathType::Kinetic);
}

void ATankMaster::Debug_DieDuringEngineFire()
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (not IsUnitAlive())
	{
		return;
	}

	Debug_StartEngineFire();
	// Tanks without an engine fire profile still show the engine fire death.
	bM_IsEngineBurning = true;
	UnitDies(ERTSDeathType::Kinetic);
}

void ATankMaster::Debug_StartEngineFire()
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	const TSubclassOf<UTankEngineFireBehaviour> EngineFireClass = GetEngineFireBehaviourClass();
	if (not IsUnitAlive() || EngineFireClass == nullptr || not GetIsValidBehaviourComponent()
		|| BehaviourComponent->GetBehaviourByClass(EngineFireClass) != nullptr)
	{
		return;
	}
	BehaviourComponent->AddBehaviour(EngineFireClass);
}

USoundCue* ATankMaster::GetCookOffTurretLaunchSound() const
{
	const TSubclassOf<UAmmoCookOffBehaviour> CookOffBehaviourClass = GetAmmoCookOffBehaviourClass();
	if (CookOffBehaviourClass == nullptr)
	{
		return nullptr;
	}
	return CookOffBehaviourClass->GetDefaultObject<UAmmoCookOffBehaviour>()->GetTurretLaunchSound();
}

float ATankMaster::GetLiveTurretYawOffset() const
{
	const TArray<ACPPTurretsMaster*> MountedTurrets = GetTurrets();
	for (const ACPPTurretsMaster* MountedTurret : MountedTurrets)
	{
		if (IsValid(MountedTurret))
		{
			return FRotator::NormalizeAxis(MountedTurret->GetActorRotation().Yaw - GetActorRotation().Yaw);
		}
	}
	return 0.f;
}

void ATankMaster::ShowModuleFirePopup(const FString& PopupText) const
{
	UAnimatedTextWidgetPoolManager* PoolManager = FRTS_Statics::GetVerticalAnimatedTextWidgetPoolManager(this);
	if (not IsValid(PoolManager))
	{
		return;
	}
	constexpr float PopupHeight = 350.f;
	constexpr float PopupDelta = 100.f;
	constexpr float PopupVisibleDuration = 2.33f;
	constexpr float PopupFadeOutDuration = 1.f;
	constexpr float PopupWrapWidth = 350.f;
	FRTSVerticalAnimTextSettings TextSettings;
	TextSettings.DeltaZ = PopupDelta;
	TextSettings.VisibleDuration = PopupVisibleDuration;
	TextSettings.FadeOutDuration = PopupFadeOutDuration;
	PoolManager->ShowAnimatedText(
		FRTSRichTextConverter::MakeRTSRich(PopupText, ERTSRichText::Text_Bad14),
		GetActorLocation() + FVector(0.f, 0.f, PopupHeight), false,
		PopupWrapWidth, ETextJustify::Center, TextSettings);
}

void ATankMaster::OnModuleAddOnArmorDamaged(
	const FModuleStateChange& Change, const float RemainingModuleHp, const bool bIsChangeToDamagedState)
{
	// Panels follow every transition, repairs included.
	for (UAddOnArmorPanelsComponent* const AddOnArmorPanels : TInlineComponentArray<UAddOnArmorPanelsComponent*>(this))
	{
		AddOnArmorPanels->OnAddOnArmorModuleStateChanged(Change);
	}
	if (not bIsChangeToDamagedState)
	{
		return;
	}
	PlayVoiceLineForDamageOnRadioIfSelected(ERTSVoiceLine::GeneralDamage,
	                                        Change.NewState == EVehicleModuleState::Destroyed);
}

void ATankMaster::PlayVoiceLineForDamageOnRadioIfSelected(const ERTSVoiceLine VlType,
                                                          const bool bIsDestroyedModule) const
{
	if (not GetIsValidSpatialVoiceLinePlayer())
	{
		return;
	}
	if (GetIsSelected() || bIsDestroyedModule)
	{
		M_SpatialVoiceLinePlayer->PlayVoiceLineOverRadio(VlType, true, true);
		return;
	}
	M_SpatialVoiceLinePlayer->PlaySpatialVoiceLine(VlType, GetActorLocation(), true);
}

void ATankMaster::OnModuleTracksDamaged(
	const FModuleStateChange& Change, const float RemainingModuleHp, const bool bIsChangeToDamagedState)
{
	if (not bIsChangeToDamagedState)
	{
		return;
	}
	if (Change.NewState == EVehicleModuleState::Destroyed)
	{
		PlayVoiceLineForDamageOnRadioIfSelected(ERTSVoiceLine::LostTrack, true);
	}
}
void ATankMaster::OnModuleAmmoDamaged(
	const FModuleStateChange& Change, const float RemainingModuleHp, const bool bIsChangeToDamagedState)
{
	if (not bIsChangeToDamagedState)
	{
		return;
	}
	PlayVoiceLineForDamageOnRadioIfSelected(ERTSVoiceLine::GeneralDamage,
	                                        Change.NewState == EVehicleModuleState::Destroyed);
	(void)StartAmmoCookOffChance(Change.NewState);
}
void ATankMaster::OnModuleTurretDamaged(
	const FModuleStateChange& Change, const float RemainingModuleHp, const bool bIsChangeToDamagedState)
{
	if (not bIsChangeToDamagedState)
	{
		return;
	}
	PlayVoiceLineForDamageOnRadioIfSelected(ERTSVoiceLine::GeneralDamage,
	                                        Change.NewState == EVehicleModuleState::Destroyed);
}
void ATankMaster::OnModuleWeaponDamaged(
	const FModuleStateChange& Change, const float RemainingModuleHp, const bool bIsChangeToDamagedState)
{
	if (not bIsChangeToDamagedState)
	{
		return;
	}
	if (Change.NewState == EVehicleModuleState::Destroyed)
	{
		PlayVoiceLineForDamageOnRadioIfSelected(ERTSVoiceLine::LostGun, true);
	}
	PlayVoiceLineForDamageOnRadioIfSelected(ERTSVoiceLine::GeneralDamage,
	                                        false);
}
void ATankMaster::OnModuleWheelsDamaged(
	const FModuleStateChange& Change, const float RemainingModuleHp, const bool bIsChangeToDamagedState)
{
	if (not bIsChangeToDamagedState)
	{
		return;
	}
	PlayVoiceLineForDamageOnRadioIfSelected(ERTSVoiceLine::GeneralDamage,
	                                        Change.NewState == EVehicleModuleState::Destroyed);
}
void ATankMaster::OnModuleTransmissionDamaged(
	const FModuleStateChange& Change, const float RemainingModuleHp, const bool bIsChangeToDamagedState)
{
	if (not bIsChangeToDamagedState)
	{
		return;
	}
	// The crew reports a drivetrain failure; a red transmission still crawls, so it is not a lost engine.
	PlayVoiceLineForDamageOnRadioIfSelected(ERTSVoiceLine::EngineDamage,
	                                        Change.NewState == EVehicleModuleState::Destroyed);
}
void ATankMaster::OnModuleFuelTankDamaged(
	const FModuleStateChange& Change, const float RemainingModuleHp, const bool bIsChangeToDamagedState)
{
	if (not bIsChangeToDamagedState)
	{
		return;
	}
	if (not StartFuelFireChance(Change.NewState, Change.DamageShellType))
	{
		PlayVoiceLineForDamageOnRadioIfSelected(ERTSVoiceLine::GeneralDamage,
		                                        Change.NewState == EVehicleModuleState::Destroyed);
	}
}
bool ATankMaster::StartFuelFireChance(const EVehicleModuleState FuelTankState, const EWeaponShellType ShellType)
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return false;
	}
	// Fuel fires burn as the engine fire, so vehicles that opt out of engine fires opt out of these too.
	if (not GetIsValidModuleArmor() || not M_ModuleArmor->GetAreEngineFiresEnabled())
	{
		return false;
	}
	const float FireChance = FuelFire::GetChance(FuelTankState, ShellType,
	                                             ACPPGameState::GetIsRealisticVehicleBalance(this));
	if (FireChance <= 0.f || FMath::FRand() >= FireChance)
	{
		return false;
	}
	const TSubclassOf<UTankEngineFireBehaviour> FireBehaviourClass = GetEngineFireBehaviourClass();
	if (FireBehaviourClass == nullptr || not GetIsValidBehaviourComponent())
	{
		return false;
	}
	BehaviourComponent->AddBehaviour(FireBehaviourClass);
	bM_NetFuelFire = true;
	ShowModuleFirePopup(TEXT("FUEL FIRE"));
	return true;
}
bool ATankMaster::GetIsValidModuleArmor() const
{
	if (M_ModuleArmor.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_ModuleArmor",
		"GetIsValidModuleArmor",
		this
	);
	return false;
}
bool ATankMaster::GetIsValidVehicleModuleSubsystem() const
{
	if (M_VehicleModuleSubsystem.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this, "M_VehicleModuleSubsystem", "GetIsValidVehicleModuleSubsystem", this);
	return false;
}
void ATankMaster::OnTankMaxHealthChanged(const float OldMaxHealth, const float NewMaxHealth)
{
	if (not bM_AreVehicleModulesInitialized || not GetIsValidModuleArmor())
	{
		return;
	}
	// Upgrades preserve every module's health percentage and state; no repair work is granted.
	M_ModuleArmor->RecalculateModuleMaxHealth(NewMaxHealth);
}
// ----------------------------------------------------------------------------------------------------
// Committed module batches
// ----------------------------------------------------------------------------------------------------
void ATankMaster::OnModuleStateBatchCommitted(const FModuleChangeBatch& Batch)
{
	RefreshModuleRepairCounts();
	// Death beats every other reaction; late batches never recreate behaviours or icons on a dead tank.
	if (not IsUnitAlive())
	{
		return;
	}
	for (const FModuleStateChange& Change : Batch.GetChanges())
	{
		SyncModuleBehaviour(Change);
	}
	const bool bBehavioursCommitted = GetIsValidBehaviourComponent()
		&& BehaviourComponent->CommitModuleBehaviourChanges();
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		UpdateCrewRepairAfterModuleBatch();
		RefreshCrewRepairAbilityFromModuleState();
	}
	PublishModuleIconChanges(Batch);
	AnnounceModuleTransitions(Batch);
	if (bBehavioursCommitted)
	{
		PublishModuleBlueprintEvents(Batch);
		return;
	}
	// Behaviour work was deferred to its safe boundary; publish once it has been applied.
	for (const FModuleStateChange& Change : Batch.GetChanges())
	{
		M_DeferredModuleBlueprintEvents.AddOrMerge(Change);
	}
}
void ATankMaster::OnModuleBindingChanged(const int32 SlotIndex)
{
	if (not bM_AreVehicleModulesInitialized || not IsUnitAlive())
	{
		return;
	}
	SyncModuleBehaviourForSlot(SlotIndex);
	if (GetIsValidBehaviourComponent())
	{
		(void)BehaviourComponent->CommitModuleBehaviourChanges();
	}
}
void ATankMaster::RefreshMountedModuleBehaviours()
{
	if (not bM_AreVehicleModulesInitialized || not IsUnitAlive() || not GetIsValidBehaviourComponent())
	{
		return;
	}
	for (const EVehicleModuleTypes Type : {
		     EVehicleModuleTypes::Ammo, EVehicleModuleTypes::Turret,
		     EVehicleModuleTypes::Weapon
	     })
	{
		const int32 FirstSlot = VehicleModuleBalance::GetFirstSlotForType(Type);
		const int32 SlotCount = VehicleModuleBalance::GetSlotCountForType(Type);
		for (int32 SlotOffset = 0; SlotOffset < SlotCount; ++SlotOffset)
		{
			SyncModuleBehaviourForSlot(FirstSlot + SlotOffset);
		}
	}
	(void)BehaviourComponent->CommitModuleBehaviourChanges();
}
void ATankMaster::RefreshModuleRepairCounts()
{
	if (not GetIsValidModuleArmor())
	{
		return;
	}
	M_ModuleRepairState.DestroyedModuleCount = M_ModuleArmor->GetDestroyedModuleCount();
	M_ModuleRepairState.NonHealthyModuleCount = M_ModuleArmor->GetNonHealthyModuleCount();
	// Mirrored before the mutation returns so repair eligibility is current for the next healer query.
	if (GetIsValidHealthComponent())
	{
		HealthComponent->SetTankPendingModuleRepairCount(M_ModuleRepairState.NonHealthyModuleCount);
	}
}
void ATankMaster::SyncModuleBehaviour(const FModuleStateChange& Change)
{
	SyncModuleBehaviourForSlot(Change.SlotIndex);
}
void ATankMaster::SyncModuleBehaviourForSlot(const int32 SlotIndex)
{
	if (not GetIsValidBehaviourComponent() || not GetIsValidModuleArmor())
	{
		return;
	}
	const FVehicleModuleSnapshot Snapshot = M_ModuleArmor->GetModuleSnapshotForSlot(SlotIndex);
	// A missing asset or unassigned class means no behaviour for this state: no error and no fallback.
	TSubclassOf<UVehicleModuleBehaviour> DesiredClass = nullptr;
	if (GetIsValidVehicleModuleSubsystem())
	{
		DesiredClass = M_VehicleModuleSubsystem->GetModuleBehaviourClass(Snapshot.Type, Snapshot.State);
	}
	FVehicleModuleBehaviourContext Context;
	Context.ModuleId = Snapshot.ModuleId;
	Context.SlotIndex = SlotIndex;
	Context.Type = Snapshot.Type;
	Context.State = Snapshot.State;
	Context.CurrentHp = Snapshot.CurrentHp;
	Context.MaxHp = Snapshot.MaxHp;
	Context.BoundMesh = M_ModuleArmor->GetBoundMeshForSlot(SlotIndex);
	Context.BoundWeapon = M_ModuleArmor->GetBoundWeaponForSlot(SlotIndex);
	Context.ArmorCalculation = M_ModuleArmor;
	BehaviourComponent->SetModuleBehaviour(SlotIndex, DesiredClass, Context);
}
void ATankMaster::OnModuleBehavioursApplied()
{
	if (M_DeferredModuleBlueprintEvents.IsEmpty() || not IsUnitAlive())
	{
		M_DeferredModuleBlueprintEvents.Reset();
		return;
	}
	// Copy first: Blueprint handlers may cause new module batches.
	const FModuleChangeBatch DeferredEvents = M_DeferredModuleBlueprintEvents;
	M_DeferredModuleBlueprintEvents.Reset();
	PublishModuleBlueprintEvents(DeferredEvents);
}
void ATankMaster::PublishModuleIconChanges(const FModuleChangeBatch& Batch) const
{
	if (not IsValid(HealthComponent) || not GetIsValidModuleArmor())
	{
		return;
	}
	FModuleIconDeltaBatch IconDelta;
	IconDelta.IconStates = M_ModuleArmor->GetModuleIconStates();
	for (const FModuleStateChange& Change : Batch.GetChanges())
	{
		IconDelta.ChangedTypeMask |= 1u << GetModuleTypeIndex(Change.Type);
	}
	// The health component suppresses unchanged aggregate states before touching the widget.
	HealthComponent->ApplyModuleIconStateChanges(IconDelta);
}
void ATankMaster::PublishModuleBlueprintEvents(const FModuleChangeBatch& Batch)
{
	for (const FModuleStateChange& Change : Batch.GetChanges())
	{
		// Stop dispatch on death; load reconciliation never replays transition events.
		if (not IsUnitAlive())
		{
			return;
		}
		if (Change.Cause == EModuleChangeCause::Load)
		{
			continue;
		}
		OnVehicleModuleStateChanged(Change);
	}
}
void ATankMaster::AnnounceModuleTransitions(const FModuleChangeBatch& Batch)
{
	const UWorld* World = GetWorld();
	if (not IsValid(M_SpatialVoiceLinePlayer) || not IsValid(World))
	{
		return;
	}
	const double NowSeconds = World->GetTimeSeconds();
	const bool bIsOnCooldown = M_LastModuleAnnouncementTime >= 0.0
		&& NowSeconds - M_LastModuleAnnouncementTime < ModuleAnnouncementCooldownSeconds;
	if (bIsOnCooldown)
	{
		return;
	}
	for (const FModuleStateChange& Change : Batch.GetChanges())
	{
		const bool bIsNewFailure = Change.Cause == EModuleChangeCause::Damage
			&& Change.NewState == EVehicleModuleState::Destroyed;
		const ERTSVoiceLine VoiceLine = bIsNewFailure
			                                ? TankMasterModuleHelpers::GetVoiceLineForDestroyedModule(Change.Type)
			                                : ERTSVoiceLine::None;
		if (VoiceLine == ERTSVoiceLine::None)
		{
			continue;
		}
		M_SpatialVoiceLinePlayer->PlaySpatialVoiceLine(VoiceLine, GetActorLocation(), false);
		M_LastModuleAnnouncementTime = NowSeconds;
		return;
	}
}
// ----------------------------------------------------------------------------------------------------
// Ordinary healing milestones
// ----------------------------------------------------------------------------------------------------
void ATankMaster::OnHealthHealingApplied(const FHealthHealingReceipt& Receipt)
{
	if (not IsUnitAlive() || not bM_AreVehicleModulesInitialized || Receipt.AcceptedHealingWork <= 0.f)
	{
		return;
	}
	if (M_ModuleRepairState.NonHealthyModuleCount <= 0 || not GetIsValidModuleArmor())
	{
		return;
	}
	// Choose the final milestone before mutating modules: full service skips the intermediate yellow state.
	const float SurplusWork = FMath::Max(0.f, Receipt.AcceptedHealingWork - Receipt.AppliedHullHealing);
	const bool bIsHullFull = Receipt.MaxHealth > 0.f
		&& Receipt.HealthAfter >= Receipt.MaxHealth * (CompletedHealth01 - HealthCompletionTolerance01);
	if (bIsHullFull && AccumulateFullModuleService(SurplusWork))
	{
		M_ModuleRepairState.FullServiceAccumulatedWork = 0.f;
		M_ModuleArmor->RestoreAllModulesToHealthy();
		return;
	}
	(void)TryRecoverDestroyedModulesAfterHealing();
}
bool ATankMaster::TryRecoverDestroyedModulesAfterHealing()
{
	if (M_ModuleRepairState.DestroyedModuleCount <= 0 || not GetIsValidHealthComponent())
	{
		return false;
	}
	// The single ordinary-healing gate; no new upward crossing is required.
	if (HealthComponent->GetHealthPercentage() < TankHealthRequiredForModuleRecovery01)
	{
		return false;
	}
	M_ModuleArmor->RestoreDestroyedModulesToDamaged(EModuleChangeCause::Recovery);
	return true;
}
bool ATankMaster::AccumulateFullModuleService(const float Work)
{
	if (Work <= 0.f || M_ModuleRepairState.NonHealthyModuleCount <= 0)
	{
		return false;
	}
	// New module damage since the work started resets unfinished finishing progress.
	const uint32 ArmorDamageRevision = M_ModuleArmor->GetModuleDamageRevision();
	if (ArmorDamageRevision != M_ModuleRepairState.ModuleDamageRevision)
	{
		M_ModuleRepairState.ModuleDamageRevision = ArmorDamageRevision;
		M_ModuleRepairState.FullServiceAccumulatedWork = 0.f;
	}
	// Never rate-limited; only capped to the remaining requirement.
	const float RemainingWork = FMath::Max(0.f, FullModuleServiceWork - M_ModuleRepairState.FullServiceAccumulatedWork);
	M_ModuleRepairState.FullServiceAccumulatedWork += FMath::Min(Work, RemainingWork);
	return M_ModuleRepairState.FullServiceAccumulatedWork >= FullModuleServiceWork;
}
float ATankMaster::GetCurrentFinishingWork() const
{
	if (not M_ModuleArmor.IsValid()
		|| M_ModuleArmor->GetModuleDamageRevision() != M_ModuleRepairState.ModuleDamageRevision)
	{
		return 0.f;
	}
	return M_ModuleRepairState.FullServiceAccumulatedWork;
}
bool ATankMaster::GetIsVehicleFullyRepaired() const
{
	if (not IsValid(HealthComponent))
	{
		return false;
	}
	return HealthComponent->GetHealthPercentage() >= CompletedHealth01 - HealthCompletionTolerance01
		&& M_ModuleRepairState.NonHealthyModuleCount <= 0;
}
// ----------------------------------------------------------------------------------------------------
// Persistence
// ----------------------------------------------------------------------------------------------------
FVehicleModuleSaveData ATankMaster::ExportVehicleModuleSaveData() const
{
	if (not bM_AreVehicleModulesInitialized || not GetIsValidModuleArmor())
	{
		return FVehicleModuleSaveData();
	}
	FVehicleModuleSaveData SaveData = M_ModuleArmor->ExportModuleState();
	SaveData.FinishingWork = GetCurrentFinishingWork();
	return SaveData;
}
bool ATankMaster::ImportVehicleModuleSaveData(const FVehicleModuleSaveData& SaveData)
{
	if (not IsUnitAlive())
	{
		return false;
	}
	if (M_TurretModuleRegistration.bBlueprintModuleSetupComplete && not bM_AreVehicleModulesInitialized)
	{
		M_TurretModuleRegistration.DeferredSaveData = SaveData;
		return true;
	}
	if (not bM_AreVehicleModulesInitialized || not GetIsValidModuleArmor())
	{
		return false;
	}
	if (GetHasUnprocessedTurretModuleRegistrations())
	{
		// Turret modules install the tick after BeginPlay; importing earlier would mismatch the module count.
		M_TurretModuleRegistration.DeferredSaveData = SaveData;
		return true;
	}
	// Transient crew work is never deserialized; a live timer is not resumed after load.
	if (GetCurrentActiveCommand() == EAbilityID::IdCrewRepair)
	{
		SetUnitToIdle();
	}
	FinishCrewRepair(ECrewRepairStopReason::QueueTermination);
	if (not M_ModuleArmor->ImportModuleState(SaveData))
	{
		return false;
	}
	M_ModuleRepairState.ModuleDamageRevision = M_ModuleArmor->GetModuleDamageRevision();
	M_ModuleRepairState.FullServiceAccumulatedWork = FMath::Clamp(SaveData.FinishingWork, 0.f, FullModuleServiceWork);
	RefreshModuleRepairCounts();
	// The import emits no transitions.
	for (UAddOnArmorPanelsComponent* const AddOnArmorPanels : TInlineComponentArray<UAddOnArmorPanelsComponent*>(this))
	{
		AddOnArmorPanels->SyncAllZonesFromModuleState();
	}
	if (GetIsValidHealthComponent())
	{
		HealthComponent->SynchronizeModuleIconSnapshot(M_ModuleArmor->GetModuleIconStates());
	}
	// Exposes EnableRepair if damaged or destroyed modules remain, never DisableRepair without an active session.
	RefreshCrewRepairAbilityFromModuleState();
	return true;
}
// ----------------------------------------------------------------------------------------------------
// Mounted weapon lock
// ----------------------------------------------------------------------------------------------------
void ATankMaster::AcquireMountedWeaponLock(UObject* Source)
{
	if (not IsValid(Source))
	{
		return;
	}
	M_MountedWeaponLockSources.RemoveAll([](const TWeakObjectPtr<UObject>& LockSource)
	{
		return not LockSource.IsValid();
	});
	M_MountedWeaponLockSources.AddUnique(Source);
	SetTurretsDisabled();
}
void ATankMaster::ReleaseMountedWeaponLock(UObject* Source, const bool bUseLastTargetOnRestore)
{
	M_MountedWeaponLockSources.RemoveAll([Source](const TWeakObjectPtr<UObject>& LockSource)
	{
		return not LockSource.IsValid() || LockSource.Get() == Source;
	});
	// Never enable weapons still disabled by another source or on a dead tank.
	if (GetHasMountedWeaponLock() || not IsUnitAlive() || FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	SetTurretsToAutoEngage(bUseLastTargetOnRestore);
}
bool ATankMaster::GetHasMountedWeaponLock() const
{
	for (const TWeakObjectPtr<UObject>& LockSource : M_MountedWeaponLockSources)
	{
		if (LockSource.IsValid())
		{
			return true;
		}
	}
	return false;
}
// ----------------------------------------------------------------------------------------------------
// Mobility restrictions
// ----------------------------------------------------------------------------------------------------
void ATankMaster::SetMobilityRestriction(UObject* Source, const float TravelSpeedMultiplier,
                                         const float TurnRateMultiplier, const float AccelerationMultiplier)
{
	if (not IsValid(Source))
	{
		return;
	}
	FTankMobilityRestriction* ExistingRestriction = M_MobilityRestrictions.FindByPredicate(
		[Source](const FTankMobilityRestriction& Restriction)
		{
			return Restriction.Source.Get() == Source;
		});
	if (ExistingRestriction == nullptr)
	{
		ExistingRestriction = &M_MobilityRestrictions.AddDefaulted_GetRef();
		ExistingRestriction->Source = Source;
	}
	ExistingRestriction->TravelSpeedMultiplier = FMath::Clamp(TravelSpeedMultiplier, 0.f, 1.f);
	ExistingRestriction->TurnRateMultiplier = FMath::Clamp(TurnRateMultiplier, 0.f, 1.f);
	ExistingRestriction->AccelerationMultiplier = FMath::Clamp(AccelerationMultiplier, 0.f, 1.f);
	RebuildVehicleMobility();
}
void ATankMaster::ClearMobilityRestriction(const UObject* Source)
{
	const int32 RemovedCount = M_MobilityRestrictions.RemoveAll([Source](const FTankMobilityRestriction& Restriction)
	{
		return not Restriction.Source.IsValid() || Restriction.Source.Get() == Source;
	});
	if (RemovedCount > 0)
	{
		RebuildVehicleMobility();
	}
}
void ATankMaster::RebuildVehicleMobility()
{
	// Minimum, not product: an engine and a running-gear limit never stack multiplicatively.
	float TravelSpeedMultiplier = 1.f;
	float TurnRateMultiplier = 1.f;
	float AccelerationMultiplier = 1.f;
	for (const FTankMobilityRestriction& Restriction : M_MobilityRestrictions)
	{
		if (not Restriction.Source.IsValid())
		{
			continue;
		}
		TravelSpeedMultiplier = FMath::Min(TravelSpeedMultiplier, Restriction.TravelSpeedMultiplier);
		TurnRateMultiplier = FMath::Min(TurnRateMultiplier, Restriction.TurnRateMultiplier);
		AccelerationMultiplier = FMath::Min(AccelerationMultiplier, Restriction.AccelerationMultiplier);
	}
	if (UChaosTankMovementComponent* WheeledMovement = FindComponentByClass<UChaosTankMovementComponent>())
	{
		float UnrestrictedMaxSpeedKmh = 0.f;
		if (URTSComponent* VehicleRtsComponent = GetRTSComponent())
		{
			const FTankData TankData = URTSBlueprintFunctionLibrary::BP_GetTankDataOfPlayer(
				VehicleRtsComponent->GetOwningPlayer(), VehicleRtsComponent->GetSubtypeAsTankSubtype(), this);
			UnrestrictedMaxSpeedKmh = TankData.VehicleMaxSpeedKmh;
		}
		WheeledMovement->SetModuleMobilityLimits(TravelSpeedMultiplier, TurnRateMultiplier,
		                                         AccelerationMultiplier, UnrestrictedMaxSpeedKmh);
	}
	if (not IsValid(AITankController))
	{
		return;
	}
	// Tracked path following applies the scalars on top of its desired speeds; physics reads the limited outputs.
	UTrackPathFollowingComponent* TrackPathFollowing = Cast<UTrackPathFollowingComponent>(
		AITankController->GetPathFollowingComponent());
	if (IsValid(TrackPathFollowing))
	{
		TrackPathFollowing->SetMobilityLimits(TravelSpeedMultiplier, TurnRateMultiplier, AccelerationMultiplier);
	}
}
