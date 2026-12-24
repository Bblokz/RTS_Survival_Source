// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Environment/BuriedVehicle/BuriedVehicleSite.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "Components/BoxComponent.h"
#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Components/WidgetComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NavAreas/NavArea_Null.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/DeathBlast/VehicleDeathBlast.h"
#include "RTS_Survival/Weapons/ImpactVfxAuthoring/ImpactVfxSpriteScale.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/TimeProgressBarWidget.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

namespace BuriedVehicleSitePrivate
{
	constexpr float ProgressBarHeight = 350.f;
	const FVector NavBlockerDefaultExtent(300.0, 170.0, 150.0);
}

ABuriedVehicleSite::ABuriedVehicleSite(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	Sand = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Sand"));
	RootComponent = Sand;
	Sand->SetCanEverAffectNavigation(false);

	Pose = CreateDefaultSubobject<USceneComponent>(TEXT("Pose"));
	Pose->SetupAttachment(Sand);

	ProgressBarWidget = CreateDefaultSubobject<UWidgetComponent>(TEXT("ProgressBarWidget"));
	ProgressBarWidget->SetupAttachment(Sand);
	ProgressBarWidget->SetWidgetSpace(EWidgetSpace::Screen);
	ProgressBarWidget->SetRelativeLocation(FVector(0.0, 0.0, BuriedVehicleSitePrivate::ProgressBarHeight));
	ProgressBarWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ProgressBarWidget->SetCanEverAffectNavigation(false);

	NavBlocker = CreateDefaultSubobject<UBoxComponent>(TEXT("NavBlocker"));
	NavBlocker->SetupAttachment(Sand);
	NavBlocker->SetBoxExtent(BuriedVehicleSitePrivate::NavBlockerDefaultExtent);
	NavBlocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NavBlocker->SetGenerateOverlapEvents(false);
	NavBlocker->SetCanEverAffectNavigation(true);
	NavBlocker->bDynamicObstacle = true;
	// Also turns off the system default obstacle area.
	NavBlocker->SetAreaClassOverride(UNavArea_Null::StaticClass());
	NavBlocker->SetHiddenInGame(true);

	// The squad takes command of the vehicle; it is the reward, so no resources.
	bConsumeSquadWhenFinished = true;
	bGivePlayerResourceRewards = false;
	ScavengeTime = 30.f;

	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> DustFinder(
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/NomadicDeploy/FX/"
		     "NS_Deploy_HeavyDust.NS_Deploy_HeavyDust"));
	RecoveryDust = DustFinder.Object;

	// Before Super::PostInitializeComponents, which otherwise searches for a tagged mesh.
	SetScavengeMesh(Sand);
}

AActor* ABuriedVehicleSite::GetRecoveredVehicle() const
{
	return M_RecoveredVehicle.Get();
}

void ABuriedVehicleSite::PostInitializeComponents()
{
	// Gives the sand the scavengeable collision; the two setups below adjust it.
	Super::PostInitializeComponents();
	PostInitializeComponents_SetupSandCollision();
	PostInitializeComponents_SetupBuriedPartCollision();
}

void ABuriedVehicleSite::PostInitializeComponents_SetupSandCollision() const
{
	if (not GetIsValidSand())
	{
		return;
	}
	// Units wade through the low drift ring; the nav blocker keeps them off the hull and the high sand.
	Sand->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Sand->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore);
	Sand->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
	Sand->SetCollisionResponseToChannel(COLLISION_OBJ_PLAYER, ECR_Ignore);
	Sand->SetCollisionResponseToChannel(COLLISION_OBJ_ENEMY, ECR_Ignore);
	Sand->SetCollisionResponseToChannel(COLLISION_OBJ_ENEMY_HULL, ECR_Ignore);
}

void ABuriedVehicleSite::PostInitializeComponents_SetupBuriedPartCollision() const
{
	if (not GetIsValidPose())
	{
		return;
	}
	// The hull and gun stick out of the sand: they must take the scavenge click (visibility) and stop shells.
	TArray<USceneComponent*> BuriedParts;
	Pose->GetChildrenComponents(true, BuriedParts);
	for (USceneComponent* const BuriedPart : BuriedParts)
	{
		UPrimitiveComponent* const Primitive = Cast<UPrimitiveComponent>(BuriedPart);
		if (not IsValid(Primitive))
		{
			continue;
		}
		Primitive->SetCollisionObjectType(ECC_Destructible);
		Primitive->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Primitive->SetCollisionResponseToAllChannels(ECR_Ignore);
		Primitive->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		Primitive->SetCollisionResponseToChannel(COLLISION_OBJ_PROJECTILE, ECR_Block);
		FRTSPlayerCollision::SetWeaponHitResponsesForAllPlayers(Primitive);
	}
}

void ABuriedVehicleSite::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_InitProgressBar();
}

void ABuriedVehicleSite::BeginPlay_InitProgressBar()
{
	if (not GetIsValidProgressBarWidget())
	{
		return;
	}
	UTimeProgressBarWidget* const TimeProgressBar = Cast<UTimeProgressBarWidget>(
		ProgressBarWidget->GetUserWidgetObject());
	if (not IsValid(TimeProgressBar))
	{
		RTSFunctionLibrary::ReportError("Buried vehicle site has no UTimeProgressBarWidget on ProgressBarWidget."
			"\n Set the widget class in BP_BuriedArmour_Base. Site: " + GetName());
		return;
	}
	TimeProgressBar->InitTimeProgressComponent(ProgressBarWidget);
	InitScavObject(TimeProgressBar);
}

void ABuriedVehicleSite::OnScavengeCompletedBySquad(ASquadController& ScavengingSquad)
{
	M_RecoveringPlayer = FRTSPlayers::GetOwningPlayerOfActor(&ScavengingSquad);
}

void ABuriedVehicleSite::OnUnitDies(const ERTSDeathType DeathType)
{
	// Scavenging completion triggers this death; the vehicle spawns before BP_OnUnitDies runs in the base.
	if (IsUnitAlive() && DeathType == ERTSDeathType::Scavenging)
	{
		RecoverVehicle();
	}
	Super::OnUnitDies(DeathType);
}

float ABuriedVehicleSite::TakeDamage(const float DamageAmount, FDamageEvent const& DamageEvent,
                                     AController* EventInstigator, AActor* DamageCauser)
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return 1.f;
	}
	if (not bCanBeDestroyedByDamage)
	{
		return 0.f;
	}
	return Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
}

void ABuriedVehicleSite::RecoverVehicle()
{
	// Hide and clear first: the vehicle spawns inside the mound and must be able to path out of it.
	HideBuriedParts();
	ClearMoundBlocking();
	AActor* const Vehicle = SpawnRecoveredVehicle();
	if (not IsValid(Vehicle))
	{
		return;
	}
	M_RecoveredVehicle = Vehicle;
	PlayRecoveryEffects(Vehicle);
	SinkMound();
	OnVehicleRecovered.Broadcast(Vehicle);
	BP_OnVehicleRecovered(Vehicle);
}

void ABuriedVehicleSite::NetCopy_PlayDeath(const FRTSNetDeathLook& Look, const float LateSeconds)
{
	const bool bWasAlive = IsUnitAlive();
	Super::NetCopy_PlayDeath(Look, LateSeconds);
	if (not IsValid(this) || not bWasAlive || IsUnitAlive() || ERTSDeathType(Look.Seed) != ERTSDeathType::Scavenging)
	{
		return;
	}

	// The vehicle arrives separately on clients. Use the site's footprint before removing its blocker.
	PlayRecoveryEffects(nullptr);
	ClearMoundBlocking();
	SinkMound();
}

void ABuriedVehicleSite::PlayRecoveryEffects(const AActor* Vehicle) const
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	FTransform HullFrame = GetActorTransform();
	FBox Hull(ForceInit);
	if (const ATankMaster* Tank = Cast<ATankMaster>(Vehicle))
	{
		Hull = FVehicleDeathBlast::GetHullFootprint(*Tank, HullFrame);
	}
	else if (IsValid(Vehicle))
	{
		HullFrame = Vehicle->GetActorTransform();
		Hull = Vehicle->CalculateComponentsBoundingBoxInLocalSpace();
	}
	else if (GetIsValidNavBlocker())
	{
		HullFrame = NavBlocker->GetComponentTransform();
		Hull = FBox::BuildAABB(FVector::ZeroVector, NavBlocker->GetUnscaledBoxExtent());
	}
	if (not Hull.IsValid || Hull.GetExtent().Y <= UE_SMALL_NUMBER)
	{
		Hull = FBox::BuildAABB(FVector::ZeroVector, BuriedVehicleSitePrivate::NavBlockerDefaultExtent);
	}

	const FVector Centre = HullFrame.TransformPosition(Hull.GetCenter());
	USoundBase* const SandSlide = RecoverySandSlideSound.Get();
	if (IsValid(SandSlide))
	{
		UGameplayStatics::PlaySoundAtLocation(this, SandSlide, Centre);
	}
	if (not GetIsValidRecoveryDust())
	{
		return;
	}

	// Start at both tracks, high enough to clear the remaining mound. Leave the roof visible.
	constexpr double ReferenceHalfLength = 300.0;
	constexpr double MinScale = 0.75;
	constexpr double MaxScale = 1.4;
	const FVector Extent = Hull.GetExtent() * HullFrame.GetScale3D().GetAbs();
	const double Scale = RecoveryDustScale * FMath::Clamp(Extent.X / ReferenceHalfLength, MinScale, MaxScale);
	const FVector TrackOffset = HullFrame.GetUnitAxis(EAxis::Y) * Extent.Y;
	constexpr bool bAutoDestroy = true;
	constexpr bool bAutoActivate = false;
	for (const FVector& Location : {Centre - TrackOffset, Centre + TrackOffset})
	{
		UNiagaraComponent* const Dust = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			this, RecoveryDust, Location, HullFrame.Rotator(), FVector(Scale), bAutoDestroy, bAutoActivate);
		if (not IsValid(Dust))
		{
			continue;
		}
		ImpactVfxSpriteScale::ApplyImpactScale(*Dust, FVector(Scale));
		Dust->Activate();
	}
}

void ABuriedVehicleSite::SinkMound()
{
	TInlineComponentArray<UDecalComponent*> SiteDecals(this);
	for (UDecalComponent* const Decal : SiteDecals)
	{
		if (not IsValid(Decal))
		{
			continue;
		}
		Decal->DestroyComponent();
	}
	if (not GetIsValidSand())
	{
		return;
	}

	// Keep the site's root stationary for mission references and network state. Only the visual copy moves.
	UStaticMesh* const MoundMesh = Sand->GetStaticMesh();
	if (GetNetMode() == NM_DedicatedServer || not IsValid(MoundMesh))
	{
		Sand->SetStaticMesh(nullptr);
		return;
	}

	UStaticMeshComponent* const Mound = NewObject<UStaticMeshComponent>(this);
	Mound->SetMobility(EComponentMobility::Movable);
	Mound->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mound->SetGenerateOverlapEvents(false);
	Mound->SetCanEverAffectNavigation(false);
	Mound->SetStaticMesh(MoundMesh);
	for (int32 Slot = 0; Slot < Sand->GetNumMaterials(); ++Slot)
	{
		Mound->SetMaterial(Slot, Sand->GetMaterial(Slot));
	}
	Mound->SetWorldTransform(Sand->GetComponentTransform());
	Mound->RegisterComponent();
	Sand->SetVisibility(false);
	Sand->SetStaticMesh(nullptr);

	AnimateMoundSink(*Mound);
}

void ABuriedVehicleSite::AnimateMoundSink(UStaticMeshComponent& Mound)
{
	const FVector Start = Mound.GetComponentLocation();
	const FVector End = Start - FVector::UpVector * (2.0 * Mound.Bounds.BoxExtent.Z);
	const double StartTime = GetWorld()->GetTimeSeconds();
	const TWeakObjectPtr<UStaticMeshComponent> WeakMound(&Mound);
	const FTimerDelegate Sink = FTimerDelegate::CreateWeakLambda(this, [this, WeakMound, Start, End, StartTime]()
	{
		constexpr double SinkDuration = 0.8;
		const double Alpha = (GetWorld()->GetTimeSeconds() - StartTime) / SinkDuration;
		if (WeakMound.IsValid() && Alpha < 1.0)
		{
			WeakMound->SetWorldLocation(FMath::Lerp(Start, End, Alpha));
			return;
		}
		GetWorldTimerManager().ClearTimer(M_MoundSinkTimer);
		if (WeakMound.IsValid())
		{
			WeakMound->DestroyComponent();
		}
	});
	constexpr float SinkInterval = 1.f / 60.f;
	GetWorldTimerManager().SetTimer(M_MoundSinkTimer, Sink, SinkInterval, true);
}

bool ABuriedVehicleSite::GetIsValidRecoveryDust() const
{
	if (IsValid(RecoveryDust))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "RecoveryDust", "GetIsValidRecoveryDust", this);
	return false;
}

void ABuriedVehicleSite::HideBuriedParts() const
{
	if (not GetIsValidPose())
	{
		return;
	}
	TArray<USceneComponent*> BuriedParts;
	Pose->GetChildrenComponents(true, BuriedParts);
	for (USceneComponent* const BuriedPart : BuriedParts)
	{
		if (UPrimitiveComponent* const Primitive = Cast<UPrimitiveComponent>(BuriedPart))
		{
			Primitive->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
	constexpr bool bPropagateToChildren = true;
	Pose->SetVisibility(false, bPropagateToChildren);
}

void ABuriedVehicleSite::ClearMoundBlocking()
{
	// Clicks and shells now go to the vehicle, not the dead site.
	if (GetIsValidSand())
	{
		Sand->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (GetIsValidNavBlocker())
	{
		// Unregistering removes the dynamic obstacle from the navmesh.
		NavBlocker->DestroyComponent();
		NavBlocker = nullptr;
	}
}

AActor* ABuriedVehicleSite::SpawnRecoveredVehicle() const
{
	UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return nullptr;
	}
	if (not IsValid(RecoveredVehicleClass))
	{
		RTSFunctionLibrary::ReportError("Buried vehicle site has no RecoveredVehicleClass: " + GetName());
		return nullptr;
	}
	if (FRTSPlayers::HasMatchRoles() && not FRTSPlayers::IsPlayerInMask(
		M_RecoveringPlayer, FRTSPlayers::GetActivePlayersMask()))
	{
		return nullptr;
	}
	const FRotator YawOnly(0.0, GetActorRotation().Yaw, 0.0);
	const FVector SpawnLocation = GetActorLocation() + YawOnly.RotateVector(VehicleSpawnOffset);
	const FTransform SpawnTransform(YawOnly, SpawnLocation);
	AActor* const Vehicle = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*World, RecoveredVehicleClass.Get(), SpawnTransform, static_cast<uint8>(GetRecoveringPlayerOrHuman()),
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (not IsValid(Vehicle))
	{
		RTSFunctionLibrary::ReportError("Buried vehicle site failed to spawn " + RecoveredVehicleClass->GetName() +
			" at " + GetName());
	}
	return Vehicle;
}

int32 ABuriedVehicleSite::GetRecoveringPlayerOrHuman() const
{
	if (FRTSPlayers::IsValidPlayer(M_RecoveringPlayer))
	{
		return M_RecoveringPlayer;
	}
	RTSFunctionLibrary::ReportError("Buried vehicle site could not read the scavenging squad's owner;"
		" the vehicle goes to the human player. Site: " + GetName());
	return RTSPlayers::HumanPlayer;
}

bool ABuriedVehicleSite::GetIsValidSand() const
{
	if (IsValid(Sand))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "Sand", "GetIsValidSand", this);
	return false;
}

bool ABuriedVehicleSite::GetIsValidProgressBarWidget() const
{
	if (IsValid(ProgressBarWidget))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "ProgressBarWidget", "GetIsValidProgressBarWidget",
	                                                      this);
	return false;
}

bool ABuriedVehicleSite::GetIsValidNavBlocker() const
{
	if (IsValid(NavBlocker))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "NavBlocker", "GetIsValidNavBlocker", this);
	return false;
}

bool ABuriedVehicleSite::GetIsValidPose() const
{
	if (IsValid(Pose))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "Pose", "GetIsValidPose", this);
	return false;
}
