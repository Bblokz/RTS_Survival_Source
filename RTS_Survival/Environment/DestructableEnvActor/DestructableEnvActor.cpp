// Copyright (C) Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Game/Net/RTSNetRuntimeActorNotes.h"
#include "RTS_Survival/Environment/Net/RTSWorldEvent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "NiagaraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Components/SplineComponent.h"
#include "Components/SplineMeshComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/CrushDestructionTypes/ECrushDestructionType.h"
#include "RTS_Survival/Environment/DestructableEnvActor/CrushDestructionTypes/FRTSCrushGate.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldConstruction.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableWireComponent/DestructableWireComp.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ImpulseOnCrushed/FImpulseOnCrushed.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Collapse/CollapseBySwapParameters.h"
#include "RTS_Survival/Collapse/CollapseFXParameters.h"
#include "RTS_Survival/Collapse/FRTS_Collapse/FRTS_Collapse.h"
#include "RTS_Survival/Collapse/VerticalCollapse/FRTS_VerticalCollapse.h"
#include "RTS_Survival/Environment/Splines/ProceduralDestructibleSpline/ProceduralDestructibleSplineSpawner.h"
#include "RTS_Survival/Navigation/RTSNavAgents/IRTSNavAgent/IRTSNavAgent.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/AOE/FRTS_AOE.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/Utils/RTSDebugBreak/RTSDebugBreak.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "RTS_Survival/Weapons/WeaponData/RTSDamageTypes/RTSDamageTypes.h"
#include "RTS_Survival/Environment/DestructableEnvActor/VerticalCollapseOnCrushed/FVerticalCollapseOnCrushed.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallChunkDamageComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallTankBreachComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WreckHoleDamage/WreckHoleDamageComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinFallSubsystem.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinSectionComponent.h"
namespace DestructableEnvActorFilePrivate
{
	TArray<TWeakObjectPtr<AActor>> BuildActorsToIgnoreWeakArray(const TArray<AActor*>& ActorsToIgnore)
	{
		TArray<TWeakObjectPtr<AActor>> WeakActorsToIgnore;
		WeakActorsToIgnore.Reserve(ActorsToIgnore.Num());
		for (AActor* const ActorToIgnore : ActorsToIgnore)
		{
			if (not IsValid(ActorToIgnore))
			{
				continue;
			}
			WeakActorsToIgnore.Add(ActorToIgnore);
		}
		return WeakActorsToIgnore;
	}
}
ADestructableEnvActor::ADestructableEnvActor(const FObjectInitializer& ObjectInitializer)
	: AEnvironmentActor(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;
}
void ADestructableEnvActor::TriggerDestroyActor(ERTSDeathType DeathType)
{
	// A client decides no death of a prop: the host's death arrives as an event.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	OnUnitDies(DeathType);
}
void ADestructableEnvActor::SetupCrushDestructionOverlap(UPrimitiveComponent* OverlapComponent,
                                                         const ECrushDestructionType DestructionType,
                                                         const ECrushDeathType CrushDeathType)
{
	if (not IsValid(OverlapComponent))
	{
		return;
	}
	if (IsValid(FindComponentByClass<UWallTankBreachComponent>()))
	{
		// A breachable obstacle (wire fences): vehicles cut a gap and take health for it instead of killing it outright.
		return;
	}
	RTS_ENSURE(OverlapComponent && OverlapComponent->GetGenerateOverlapEvents());
	RTS_ENSURE(OverlapComponent && OverlapComponent->GetCollisionResponseToChannel(COLLISION_OBJ_PLAYER) == ECR_Overlap);
	M_CrushDeathType = CrushDeathType;
	// Make sure overlap events will fire.
	if (not OverlapComponent->GetGenerateOverlapEvents())
	{
		OverlapComponent->SetGenerateOverlapEvents(true);
	}
	// To prevent duplicate bindings when users reconfigure in BP,
	// remove any of our potential handlers before adding the chosen one.
	OverlapComponent->OnComponentBeginOverlap.RemoveDynamic(this, &ADestructableEnvActor::HandleBeginOverlap_HeavyTank);
	OverlapComponent->OnComponentBeginOverlap.RemoveDynamic(
		this, &ADestructableEnvActor::HandleBeginOverlap_MediumOrHeavy);
	OverlapComponent->OnComponentBeginOverlap.RemoveDynamic(this, &ADestructableEnvActor::HandleBeginOverlap_AnyTank);
	M_CrushComponent = OverlapComponent;
	M_CrushDestructionType = DestructionType;
	switch (DestructionType)
	{
	case ECrushDestructionType::HeavyTank:
		OverlapComponent->OnComponentBeginOverlap.
		                  AddDynamic(this, &ADestructableEnvActor::HandleBeginOverlap_HeavyTank);
		break;
	case ECrushDestructionType::MediumOrHeavyTank:
		OverlapComponent->OnComponentBeginOverlap.AddDynamic(
			this, &ADestructableEnvActor::HandleBeginOverlap_MediumOrHeavy);
		break;
	case ECrushDestructionType::AnyTank:
	default:
		OverlapComponent->OnComponentBeginOverlap.AddDynamic(this, &ADestructableEnvActor::HandleBeginOverlap_AnyTank);
		break;
	}
}
bool ADestructableEnvActor::GetIsWorthClearingFor(const AActor& Vehicle)
{
	if (not M_CrushComponent.IsValid() || not IsUnitAlive()
		|| not FRTSCrushGate::GetPassesCrushGate(&Vehicle, M_CrushDestructionType))
	{
		return false;
	}
	// Animals and pipes fall under any track, so the blade stays up for them; wire is a field construction.
	return M_CrushDestructionType != ECrushDestructionType::AnyTank || IsA<AFieldConstruction>();
}

bool ADestructableEnvActor::TryCrushAhead(ATankMaster& Vehicle)
{
	if (FRTSNetRole::GetIsConnectedClient(*this) || not GetIsWorthClearingFor(Vehicle))
	{
		return false;
	}
	UPrimitiveComponent* const CrushComponent = M_CrushComponent.Get();
	UPrimitiveComponent* const VehicleBody = Vehicle.GetTankMesh();
	constexpr int32 AnyBody = 0;
	constexpr bool bFromSweep = false;
	const FHitResult NoSweep;
	switch (M_CrushDestructionType)
	{
	case ECrushDestructionType::HeavyTank:
		HandleBeginOverlap_HeavyTank(CrushComponent, &Vehicle, VehicleBody, AnyBody, bFromSweep, NoSweep);
		break;
	case ECrushDestructionType::MediumOrHeavyTank:
		HandleBeginOverlap_MediumOrHeavy(CrushComponent, &Vehicle, VehicleBody, AnyBody, bFromSweep, NoSweep);
		break;
	case ECrushDestructionType::AnyTank:
	default:
		HandleBeginOverlap_AnyTank(CrushComponent, &Vehicle, VehicleBody, AnyBody, bFromSweep, NoSweep);
		break;
	}
	return true;
}

void ADestructableEnvActor::ApplyCrushBreachDamage(const float DamageAmount)
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (not IsUnitAlive() || DamageAmount <= 0.f)
	{
		return;
	}
	if (IsValid(M_RuinSections) && M_RuinSections->GetIsUsable())
	{
		M_RuinSections->HostTakeDamageWithoutPlace(DamageAmount);
		return;
	}
	Health -= DamageAmount;
	if (Health <= 0.f)
	{
		OnUnitDies(ERTSDeathType::Kinetic);
	}
}
void ADestructableEnvActor::GetAimOffsetPoints(TArray<FVector>& OutLocalOffsets) const
{
	// Move into outlocaloffsets.
	OutLocalOffsets.Reset();
	if (IsValid(M_RuinSections) && M_RuinSections->GetAimPoints(OutLocalOffsets))
	{
		return;
	}
	OutLocalOffsets = AimOffsetPoints;
}

bool ADestructableEnvActor::GetDoAimOffsetPointsChange() const
{
	return IsValid(M_RuinSections) && M_RuinSections->GetDoAimPointsChange();
}
// Called when the game starts or when spawned
void ADestructableEnvActor::BeginPlay()
{
	Super::BeginPlay();
	M_WallChunkDamage = FindComponentByClass<UWallChunkDamageComponent>();
	TInlineComponentArray<UWallHoleDamageComponent*> WallHoleComponents(this);
	M_WallHoleDamageComponents.Reset(WallHoleComponents.Num());
	for (UWallHoleDamageComponent* const WallHoleComponent : WallHoleComponents)
	{
		M_WallHoleDamageComponents.Add(WallHoleComponent);
	}
	M_WreckHoleDamage = FindComponentByClass<UWreckHoleDamageComponent>();
	M_RuinSections = URuinFallSubsystem::AddSectionsTo(*this);
}
void ADestructableEnvActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(M_PostCollapseTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}
void ADestructableEnvActor::ConfigureImpulseOnCrushed(UPrimitiveComponent* const TargetPrimitive,
                                                      const float CrushImpulseScale,
                                                      const float TimeTillImpulse)
{
	// Early returns with minimal nesting.
	if (CrushImpulseScale < 0.f)
	{
		RTSFunctionLibrary::ReportError(TEXT("ConfigureImpulseOnCrushed: CrushImpulseScale < 0; No impulse."));
	}
	M_ImpulseOnCrushed.Init(TargetPrimitive, CrushImpulseScale, TimeTillImpulse);
}
void ADestructableEnvActor::ConfigureVerticalCollapse(UPrimitiveComponent* const TargetPrimitive,
                                                      const float CollapseSpeedScale,
                                                      USoundBase* const CollapseSound,
                                                      USoundAttenuation* const Attenuation,
                                                      USoundConcurrency* const Concurrency)
{
	if (CollapseSpeedScale <= 0.f)
	{
		RTSFunctionLibrary::ReportError(TEXT("ConfigureVerticalCollapse: CollapseSpeedScale <= 0; clamping to 0.1."));
	}
	M_VerticalCollapseOnCrushed.Init(TargetPrimitive, CollapseSpeedScale, CollapseSound, Attenuation, Concurrency);
}
void ADestructableEnvActor::AOE_DealDamageInRadiusAsync(
	const FVector& Epicenter,
	const float Radius,
	const float BaseDamage,
	const float DamageFalloffExponent,
	const ERTSDamageType DamageType,
	const ETriggerOverlapLogic OverlapLogic,
	const TArray<AActor*>& ActorsToIgnore)
{
	FRTS_AOE::DealDamageInRadiusAsync(
		this,
		Epicenter,
		Radius,
		BaseDamage,
		DamageFalloffExponent,
		DamageType,
		OverlapLogic,
		EShieldDamageSource::AreaOfEffect,
		DestructableEnvActorFilePrivate::BuildActorsToIgnoreWeakArray(ActorsToIgnore));
}
void ADestructableEnvActor::AOE_DealDamageVsRearArmorInRadiusAsync(
	const FVector& Epicenter,
	const float Radius,
	const float BaseDamage,
	const float DamageFalloffExponent,
	const float FullDmgArmorPen,
	const float ArmorPenFallOff,
	const float MaxArmorPen,
	const ERTSDamageType DamageType,
	const ETriggerOverlapLogic OverlapLogic,
	const TArray<AActor*>& ActorsToIgnore)
{
	FRTS_AOE::DealDamageVsRearArmorInRadiusAsync(
		this,
		Epicenter,
		Radius,
		BaseDamage,
		DamageFalloffExponent,
		FullDmgArmorPen,
		ArmorPenFallOff,
		MaxArmorPen,
		DamageType,
		OverlapLogic,
		EShieldDamageSource::AreaOfEffect,
		DestructableEnvActorFilePrivate::BuildActorsToIgnoreWeakArray(ActorsToIgnore));
}
void ADestructableEnvActor::AOE_DealDamageAndCustomArmorHandlingInRadiusAsync(
	const FVector& Epicenter,
	const float Radius,
	const float BaseDamage,
	const float DamageFalloffExponent,
	const ERTSDamageType DamageType,
	const ETriggerOverlapLogic OverlapLogic,
	const TArray<AActor*>& ActorsToIgnore)
{
	TWeakObjectPtr<ADestructableEnvActor> WeakThis(this);
	FRTS_AOE::DealDamageAndCustomArmorHandlingInRadiusAsync(
		this,
		Epicenter,
		Radius,
		BaseDamage,
		DamageFalloffExponent,
		DamageType,
		OverlapLogic,
		EShieldDamageSource::AreaOfEffect,
		[WeakThis](UArmorCalculation* ArmorCalculation, AActor* HitActor)
		{
			if (not WeakThis.IsValid())
			{
				return;
			}
			WeakThis->BP_OnAOEArmorComponentHit(ArmorCalculation, HitActor);
		},
		DestructableEnvActorFilePrivate::BuildActorsToIgnoreWeakArray(ActorsToIgnore));
}
void ADestructableEnvActor::AOE_ApplyBehaviourInRadiusAsync(
	const FVector& Epicenter,
	const float Radius,
	const TSubclassOf<UBehaviour> BehaviourClass,
	const ETriggerOverlapLogic OverlapLogic,
	const TArray<AActor*>& ActorsToIgnore)
{
	FRTS_AOE::ApplyBehaviourInRadiusAsync(
		this,
		Epicenter,
		Radius,
		BehaviourClass,
		OverlapLogic,
		DestructableEnvActorFilePrivate::BuildActorsToIgnoreWeakArray(ActorsToIgnore));
}
void ADestructableEnvActor::VerticalCollapseInRandomDirection()
{
	OnDestructibleCollapse.Broadcast();
	if ((FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld())) && M_NetDeath.Flags != 0)
	{
		M_VerticalCollapseOnCrushed.NetFall(GetWorld(), RTSWorldEvent::Direction(M_NetDeath.Yaw), false);
		return;
	}
	M_VerticalCollapseOnCrushed.QueueCollapseRandom(GetWorld());
}


void ADestructableEnvActor::BeginDestroy()
{
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(M_PostCollapseTimerHandle);
	}
	Super::BeginDestroy();
}

void ADestructableEnvActor::ForwardDamageToHoleComponents(const float DamageAmount, const FDamageEvent& DamageEvent,
                                                         const AActor* DamageCauser, const float HealthBefore,
                                                         const float HealthAfter)
{
	if (IsUnitAlive())
	{
		ForwardDamageToWallHoleComponents(DamageAmount, DamageEvent, DamageCauser, HealthBefore, HealthAfter);
	}
	if (IsValid(M_WreckHoleDamage) && IsUnitAlive())
	{
		M_WreckHoleDamage->OnOwnerDamaged(DamageAmount, DamageEvent, DamageCauser, HealthBefore, HealthAfter);
	}
}

void ADestructableEnvActor::ForwardDamageToWallHoleComponents(const float DamageAmount, const FDamageEvent& DamageEvent,
                                                             const AActor* DamageCauser, const float HealthBefore,
                                                             const float HealthAfter) const
{
	// One hole component (every plain wall): it takes every hit, unchanged.
	if (M_WallHoleDamageComponents.Num() == 1)
	{
		if (IsValid(M_WallHoleDamageComponents[0]))
		{
			M_WallHoleDamageComponents[0]->OnOwnerDamaged(DamageAmount, DamageEvent, DamageCauser, HealthBefore,
			                                              HealthAfter);
		}
		return;
	}
	if (UWallHoleDamageComponent* const StruckComponent = FindWallHoleComponentForPointHit(DamageEvent))
	{
		StruckComponent->OnOwnerDamaged(DamageAmount, DamageEvent, DamageCauser, HealthBefore, HealthAfter);
		return;
	}
	// Splash: every mesh that can be hit; each only holes where the blast reaches its own mesh. A mesh without query
	// collision (an open gate leaf) would accept every blast, since it has nothing to test the hole against.
	for (int32 ComponentIndex = 0; ComponentIndex < M_WallHoleDamageComponents.Num(); ++ComponentIndex)
	{
		UWallHoleDamageComponent* const WallHoleComponent = M_WallHoleDamageComponents[ComponentIndex];
		const UStaticMeshComponent* const WallMesh = IsValid(WallHoleComponent)
			                                             ? WallHoleComponent->GetWallMeshComponent()
			                                             : nullptr;
		if (not IsValid(WallMesh) || not WallMesh->IsQueryCollisionEnabled())
		{
			continue;
		}
		WallHoleComponent->OnOwnerDamaged(DamageAmount, DamageEvent, DamageCauser, HealthBefore, HealthAfter);
	}
}

UWallHoleDamageComponent* ADestructableEnvActor::FindWallHoleComponentForPointHit(const FDamageEvent& DamageEvent) const
{
	if (not DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		return nullptr;
	}
	const FPointDamageEvent& PointEvent = static_cast<const FPointDamageEvent&>(DamageEvent);
	const UPrimitiveComponent* const HitComponent = PointEvent.HitInfo.Component.Get();
	const FVector HitLocation = PointEvent.HitInfo.Location;
	UWallHoleDamageComponent* NearestComponent = nullptr;
	float NearestDistance = TNumericLimits<float>::Max();
	for (const TObjectPtr<UWallHoleDamageComponent>& WallHoleComponent : M_WallHoleDamageComponents)
	{
		const UStaticMeshComponent* const WallMesh = IsValid(WallHoleComponent)
			                                             ? WallHoleComponent->GetWallMeshComponent()
			                                             : nullptr;
		if (not IsValid(WallMesh) || not WallMesh->IsQueryCollisionEnabled())
		{
			continue;
		}
		// Full hit results name the component; projectiles and bombs only fill the location.
		if (HitComponent != nullptr && HitComponent == WallMesh)
		{
			return WallHoleComponent;
		}
		FVector ClosestPointOnCollision;
		float Distance = WallMesh->GetDistanceToCollision(HitLocation, ClosestPointOnCollision);
		if (Distance < 0.f)
		{
			// Complex-only collision has no distance query; the render bounds are the fallback.
			Distance = FMath::Sqrt(static_cast<float>(WallMesh->Bounds.GetBox().ComputeSquaredDistanceToPoint(HitLocation)));
		}
		if (Distance < NearestDistance)
		{
			NearestDistance = Distance;
			NearestComponent = WallHoleComponent;
		}
	}
	// Without a location the hit is resolved from the causer's position, like splash.
	return HitLocation.IsNearlyZero() ? nullptr : NearestComponent;
}

float ADestructableEnvActor::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent,
                                        AController* EventInstigator, AActor* DamageCauser)
{
	// A client deals no damage to a prop: its health, chunks, holes and death come from the host. Answered as
	// a prop that took the hit and stands (0 would be read as a kill).
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return DamageAmount;
	}
	if (IsValid(M_RuinSections) && M_RuinSections->GetIsUsable())
	{
		if (IsUnitAlive())
		{
			M_RuinSections->HostTakeDamage(DamageAmount, FMath::Max(0.f, DamageAmount - DamageReduction), DamageEvent, DamageCauser);
		}
		return DamageAmount;
	}
	if (DamageReduction > 0.1)
	{
		// Never below zero: a hit weaker than the reduction does nothing instead of adding health.
		DamageAmount = FMath::Max(0.f, DamageAmount - DamageReduction);
	}
	const float HealthBefore = Health;
	Health -= DamageAmount;
	// Before the death check: a wall that survives the hit loses the chunks around it; a dying one collapses.
	if (IsValid(M_WallChunkDamage) && IsUnitAlive())
	{
		M_WallChunkDamage->OnOwnerDamaged(DamageAmount, DamageEvent, DamageCauser, HealthBefore, Health);
	}
	ForwardDamageToHoleComponents(DamageAmount, DamageEvent, DamageCauser, HealthBefore, Health);
	if constexpr (DeveloperSettings::Debugging::GDamage_System_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString(
			"Damage tanken by " + GetName() + " is " + FString::SanitizeFloat(DamageAmount));
	}
	if (IsUnitAlive() && Health <= 0)
	{
		const ERTSDamageType RtsDamageType = FRTSWeaponHelpers::GetRTSDamageType(DamageEvent);
		const ERTSDeathType DeathType = FRTSWeaponHelpers::TranslateDamageIntoDeathType(RtsDamageType);
		OnUnitDies(DeathType);
		// Do not trigger death message on player units by returning 0.f; (as we do on regular rts units to trigger voicelines
		// and kills)
	}
	return DamageAmount;
}

void ADestructableEnvActor::CollapseMesh(UGeometryCollectionComponent* GeoCollapseComp,
                                         const TSoftObjectPtr<UGeometryCollection> GeoCollection,
                                         UMeshComponent* MeshToCollapse,
                                         const FCollapseDuration CollapseDuration, const FCollapseForce CollapseForce,
                                         const FCollapseFX CollapseFX)
{
	OnDestructibleCollapse.Broadcast();
	// Chunked meshes (resources) break into their own pieces; the geometry collection is never loaded for them.
	if (not TryCollapseMeshWithoutGeometry(MeshToCollapse, CollapseDuration, CollapseFX))
	{
		FRTS_Collapse::CollapseMesh(this, GeoCollapseComp, GeoCollection, MeshToCollapse, CollapseDuration,
		                            CollapseForce, CollapseFX);
	}
	if (not CollapseDuration.bDestroyOwningActorAfterCollapse)
	{
		TWeakObjectPtr<ADestructableEnvActor> WeakThis(this);
		TWeakObjectPtr<UGeometryCollectionComponent> WeakGeoCollapseComp(GeoCollapseComp);
		// Set the timer to wait CollapseDuration seconds then call OnMeshCollapsedNoDestroy.
		M_PostCollapseTimerDelegate.BindLambda([WeakThis, WeakGeoCollapseComp, CollapseDuration]()-> void
		{
			if (WeakThis.IsValid())
			{
				WeakThis->OnMeshCollapsedNoDestroy(WeakGeoCollapseComp.Get(),
				                                   CollapseDuration.bKeepGeometryVisibleAfterLifeTime);
			}
		});
		GetWorldTimerManager().SetTimer(M_PostCollapseTimerHandle, M_PostCollapseTimerDelegate,
		                                CollapseDuration.CollapsedGeometryLifeTime, false);
	}
}

void ADestructableEnvActor::CollapseMeshWithSwapping(
	const FSwapToDestroyedMesh CollapseParameters,
	const bool bNoLongerBlockWeaponsPostCollapse,
	UNiagaraSystem* AttachSystem,
	USoundCue* AttachSound,
	const FVector AttachOffset)
{
	OnDestructibleCollapse.Broadcast();
	if (not IsValid(CollapseParameters.ComponentToSwapOn))
	{
		RTSFunctionLibrary::ReportError("Cannot collapse mesh with swapping: ComponentToSwapOn is not valid.");
		return;
	}
	if (bNoLongerBlockWeaponsPostCollapse)
	{
		CollapseParameters.ComponentToSwapOn->SetCollisionResponseToChannel(COLLISION_TRACE_ENEMY, ECR_Ignore);
		CollapseParameters.ComponentToSwapOn->SetCollisionResponseToChannel(COLLISION_TRACE_PLAYER, ECR_Ignore);
	}
	FRTS_Collapse::CollapseSwapMesh(this, CollapseParameters);

	AttemptAttachSpawnSystem(CollapseParameters, AttachSystem);
	if (IsValid(AttachSound))
	{
		UGameplayStatics::PlaySoundAtLocation(this, AttachSound, AttachOffset, FRotator::ZeroRotator, 1, 1, 0,
		                                      CollapseParameters.Attenuation, CollapseParameters.SoundConcurrency,
		                                      nullptr, nullptr);
	}
}

void ADestructableEnvActor::SetupComponentCollisions(TArray<UMeshComponent*> MeshComponents,
                                                     TArray<UGeometryCollectionComponent*> GeometryComponents,
                                                     bool bOverlapTanks) const
{
	for (auto EachDestructibleMesh : MeshComponents)
	{
		FRTS_CollisionSetup::SetupDestructibleEnvActorMeshCollision(EachDestructibleMesh, bOverlapTanks);
	}
	for (const auto EachResourceGeometryComponent : GeometryComponents)
	{
		if (not IsValid(EachResourceGeometryComponent))
		{
			// An empty entry is a component the Blueprint no longer has (the military concrete fences lost their
			// geometry collection with the fence-breach rework but still pass the array pin): nothing to set up.
			continue;
		}
		FRTS_CollisionSetup::SetupDestructibleEnvActorGeometryComponentCollision(EachResourceGeometryComponent);
	}
}

void ADestructableEnvActor::DestroyAndSpawnActors(const FDestroySpawnActorsParameters& SpawnParams,
                                                  FCollapseFX CollapseFX)
{
	FRTS_Collapse::OnDestroySpawnActors(this,
	                                    SpawnParams,
	                                    CollapseFX);
}

void ADestructableEnvActor::VerticalDestruction(const FRTSVerticalCollapseSettings& CollapseSettings,
                                                const FCollapseFX& CollapseFX)
{
	OnDestructibleCollapse.Broadcast();
	TWeakObjectPtr<ADestructableEnvActor> WeakThis(this);
	const FTransform OriginalTransform = GetActorTransform();
	FRTSVerticalCollapseSettings Settings = CollapseSettings;
	const bool bLeaveRemnant = Settings.bDestroyPostVerticalCollapse && VerticalCollapseRemnantClass != nullptr;
	if (bLeaveRemnant)
	{
		// The collapse helper only calls completion when it leaves destruction to the caller.
		Settings.bDestroyPostVerticalCollapse = false;
	}
	auto OnFinished = [WeakThis, OriginalTransform, bLeaveRemnant]()
	{
		if (not WeakThis.IsValid())
		{
			return;
		}
		if (bLeaveRemnant)
		{
			FActorSpawnParameters SpawnParameters;
			SpawnParameters.OverrideLevel = WeakThis->GetLevel();
			SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (not FRTSNetRole::GetIsConnectedClient(*WeakThis.Get()))
			{
				AActor* const Remnant = WeakThis->GetWorld()->SpawnActor<AActor>(
					WeakThis->VerticalCollapseRemnantClass, OriginalTransform, SpawnParameters);
				FRTSNetRuntimeActorNotes::NoteRemnantSpawned(Remnant);
			}
			WeakThis->Destroy();
			return;
		}
		WeakThis->OnVerticalDestructionComplete();
	};
	FRTS_VerticalCollapse::StartVerticalCollapse(
		this,
		Settings,
		CollapseFX,
		OnFinished);
}


void ADestructableEnvActor::OnUnitDies(const ERTSDeathType DeathType)
{
	if (IsUnitAlive())
	{
		if (IsValid(M_RuinSections))
		{
			M_RuinSections->HostOnOwnerDying();
		}
		if (FRTSPlayerStates::NetworkWorlds && RTSWorldEvent::IsHost(GetWorld()))
		{
			NetNoteDeath(DeathType);
		}
		SetUnitDying();
		OnUnitDies_NotifyConnectionComponents();
		// Before the BP event: BP_OnUnitDies may destroy this actor immediately (mirrors ABuildingExpansion).
		OnDestructableEnvActorDied.Broadcast();
		BP_OnUnitDies(DeathType);
	}
}

bool ADestructableEnvActor::GetIsOverLapDestroyByHeavyTank(AActor* OtherActor)
{
	IRTSNavAgentInterface* NavAgent = GetNavAgentInterfaceFromOverlapActor(OtherActor);
	if (not NavAgent)
	{
		return false;
	}
	if (FRTSCrushGate::GetCrushAgent(OtherActor) == ERTSNavAgents::HeavyTank)
	{
		return true;
	}
	return false;
}

bool ADestructableEnvActor::GetIsOverLapDestroyByMediumOrHeavyTank(AActor* OtherActor)
{
	IRTSNavAgentInterface* NavAgent = GetNavAgentInterfaceFromOverlapActor(OtherActor);
	if (not NavAgent)
	{
		return false;
	}
	const ERTSNavAgents CrushAgent = FRTSCrushGate::GetCrushAgent(OtherActor);
	const bool bIsHeavyTank = CrushAgent == ERTSNavAgents::HeavyTank;
	const bool bIsMediumTank = CrushAgent == ERTSNavAgents::MediumTank;
	if (bIsMediumTank || bIsHeavyTank)
	{
		return true;
	}
	return false;
}

bool ADestructableEnvActor::GetIsOverlapByAnyTank(AActor* OtherActor)
{
	IRTSNavAgentInterface* NavAgent = GetNavAgentInterfaceFromOverlapActor(OtherActor);
	if (not NavAgent)
	{
		return false;
	}
	if (NavAgent->GetRTSNavAgentType() != ERTSNavAgents::Character)
	{
		return true;
	}
	return false;
}

void ADestructableEnvActor::OnUnitDies_NotifyConnectionComponents() const
{
	UDestructibleWire* WireComponent = FindComponentByClass<UDestructibleWire>();
	if (IsValid(WireComponent))
	{
		WireComponent->OnOwningActorDies();
	}

	TInlineComponentArray<UProceduralDestructibleSplineSpawner*> SplineSpawners;
	GetComponents(SplineSpawners);
	for (UProceduralDestructibleSplineSpawner* SplineSpawner : SplineSpawners)
	{
		if (not IsValid(SplineSpawner))
		{
			continue;
		}
		SplineSpawner->OnOwningActorDies();
	}
}

void ADestructableEnvActor::AttemptAttachSpawnSystem(const FSwapToDestroyedMesh& CollapseParameters,
                                                     UNiagaraSystem* AttachSystem)
{
	if (not IsValid(AttachSystem))
	{
		return;
	}
	// Create component to attach the system to
	const auto NiagaraComponent = NewObject<UNiagaraComponent>(this);
	if (not IsValid(NiagaraComponent))
	{
		RTSFunctionLibrary::ReportError("Failed to create niagara attach system for destructable actor: " + GetName());
		return;
	}
	// attach wiht offset here.
	NiagaraComponent->SetAsset(AttachSystem);
	NiagaraComponent->AttachToComponent(CollapseParameters.ComponentToSwapOn,
	                                    FAttachmentTransformRules::KeepRelativeTransform);
	// Start system
	NiagaraComponent->Activate();
}

void ADestructableEnvActor::OnMeshCollapsedNoDestroy(UGeometryCollectionComponent* GeoComponent,
                                                     const bool bKeepGeometryVisible)
{
	BP_OnMeshCollapsed();
	if (not IsValid(GeoComponent))
	{
		RTSFunctionLibrary::ReportError("Invalid geo component in OnMeshCollapsedNoDestroy."
			"\n actor: " + GetName());
		return;
	}
	GeoComponent->SetVisibility(bKeepGeometryVisible);
	GeoComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

// ============================================================================
// Overlap handlers now forward to the struct to queue the impulse.
// ============================================================================

void ADestructableEnvActor::HandleBeginOverlap_HeavyTank(UPrimitiveComponent* OverlappedComponent,
                                                         AActor* OtherActor,
                                                         UPrimitiveComponent* OtherComp,
                                                         const int32 /*OtherBodyIndex*/,
                                                         const bool bFromSweep,
                                                         const FHitResult& SweepResult)
{
	if (not IsValid(OtherActor))
	{
		return;
	}
	// A client crushes no prop by itself: its death can end a turret, spawn actors or recover a vehicle.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (not GetIsOverLapDestroyByHeavyTank(OtherActor))
	{
		return;
	}
	if (FRTSPlayerStates::NetworkWorlds && RTSWorldEvent::IsHost(GetWorld()))
	{
		NetPrepareCrush(OtherComp, bFromSweep, SweepResult);
	}
	TriggerDestroyActor(ERTSDeathType::Scavenging);
	switch (M_CrushDeathType)
	{
	case ECrushDeathType::Impulse:
		OnDestructibleCollapse.Broadcast();
		M_ImpulseOnCrushed.QueueImpulseFromOverlap(OverlappedComponent, OtherComp, bFromSweep, SweepResult, GetWorld());
		break;
	case ECrushDeathType::VerticalCollapse:
		OnDestructibleCollapse.Broadcast();
		M_VerticalCollapseOnCrushed.QueueCollapseFromOverlap(OverlappedComponent, OtherComp, bFromSweep, SweepResult,
		                                                     GetWorld());
		break;
	case ECrushDeathType::RegularDeath:
		OnDestructibleCollapse.Broadcast();
		OnUnitDies(ERTSDeathType::Scavenging);
		break;
	default:
		break;
	}
}

void ADestructableEnvActor::HandleBeginOverlap_MediumOrHeavy(UPrimitiveComponent* OverlappedComponent,
                                                             AActor* OtherActor,
                                                             UPrimitiveComponent* OtherComp,
                                                             const int32 /*OtherBodyIndex*/,
                                                             const bool bFromSweep,
                                                             const FHitResult& SweepResult)
{
	if (not IsValid(OtherActor))
	{
		return;
	}
	// A client crushes no prop by itself: its death can end a turret, spawn actors or recover a vehicle.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (not GetIsOverLapDestroyByMediumOrHeavyTank(OtherActor))
	{
		return;
	}

	if (FRTSPlayerStates::NetworkWorlds && RTSWorldEvent::IsHost(GetWorld()))
	{
		NetPrepareCrush(OtherComp, bFromSweep, SweepResult);
	}
	TriggerDestroyActor(ERTSDeathType::Scavenging);
	switch (M_CrushDeathType)
	{
	case ECrushDeathType::Impulse:
		OnDestructibleCollapse.Broadcast();
		M_ImpulseOnCrushed.QueueImpulseFromOverlap(OverlappedComponent, OtherComp, bFromSweep, SweepResult, GetWorld());
		break;
	case ECrushDeathType::VerticalCollapse:
		OnDestructibleCollapse.Broadcast();
		M_VerticalCollapseOnCrushed.QueueCollapseFromOverlap(OverlappedComponent, OtherComp, bFromSweep, SweepResult,
		                                                     GetWorld());
		break;
	case ECrushDeathType::RegularDeath:
		OnDestructibleCollapse.Broadcast();
		OnUnitDies(ERTSDeathType::Scavenging);
		break;
	default:
		break;
	}
}

void ADestructableEnvActor::HandleBeginOverlap_AnyTank(UPrimitiveComponent* OverlappedComponent,
                                                       AActor* OtherActor,
                                                       UPrimitiveComponent* OtherComp,
                                                       const int32 /*OtherBodyIndex*/,
                                                       const bool bFromSweep,
                                                       const FHitResult& SweepResult)
{
	if (not IsValid(OtherActor))
	{
		return;
	}
	// A client crushes no prop by itself: its death can end a turret, spawn actors or recover a vehicle.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (not GetIsOverlapByAnyTank(OtherActor))
	{
		return;
	}

	if (FRTSPlayerStates::NetworkWorlds && RTSWorldEvent::IsHost(GetWorld()))
	{
		NetPrepareCrush(OtherComp, bFromSweep, SweepResult);
	}
	TriggerDestroyActor(ERTSDeathType::Scavenging);
	switch (M_CrushDeathType)
	{
	case ECrushDeathType::Impulse:

		OnDestructibleCollapse.Broadcast();
		M_ImpulseOnCrushed.QueueImpulseFromOverlap(OverlappedComponent, OtherComp, bFromSweep, SweepResult, GetWorld());
		break;
	case ECrushDeathType::VerticalCollapse:
		OnDestructibleCollapse.Broadcast();
		M_VerticalCollapseOnCrushed.QueueCollapseFromOverlap(OverlappedComponent, OtherComp, bFromSweep, SweepResult,
		                                                     GetWorld());
		break;
	case ECrushDeathType::RegularDeath:
		OnDestructibleCollapse.Broadcast();
		OnUnitDies(ERTSDeathType::Scavenging);
		break;
	default:
		break;
	}
}

IRTSNavAgentInterface* ADestructableEnvActor::GetNavAgentInterfaceFromOverlapActor(AActor* OverlappingActor) const
{
	if (not IsValid(OverlappingActor))
	{
		return nullptr;
	}
	return Cast<IRTSNavAgentInterface>(OverlappingActor);
}

void ADestructableEnvActor::OnVerticalDestructionComplete()
{
	BP_OnVerticalDestructionComplete();
}
