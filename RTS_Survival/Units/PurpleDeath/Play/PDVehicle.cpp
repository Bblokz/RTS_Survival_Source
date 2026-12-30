// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDVehicle.h"

#include "Components/AudioComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "PDUnits.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "RTS_Survival/Audio/RTSVoiceLines/RTSVoicelines.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/LandscapeDeformSystem/LandscapeDeformComponent/LandscapeDeformComponent.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/NavCollision/RTSNavCollision.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/RTSOptimizer/RTSOptimizer.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDVehicleLegsAnimInstance.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleAvoidanceSubsystem.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleFootprint.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"
#include "TimerManager.h"

namespace PDVehicleStatics
{
	// As the Blueprints of the tanks have them.
	constexpr float CornerOffsetCm = 150.f;
	constexpr float MeshZOffsetCm = 200.f;

	constexpr float SinkStepSeconds = 0.033f;
	// How far from its own place on the hull it looks for ground when no vehicle is left to stand beside.
	const FVector GroundSearchExtent(200.f, 200.f, 800.f);
}

TArray<FArmorSettings> PDVehicleArmor::MakePlates(const FBox& Box, const FPDHull& Hull)
{
	// Hits lie on the surface, sometimes just outside it.
	constexpr float MarginCm = 40.f;
	// The front and rear plates are this share of the length, the sides are what lies between them.
	constexpr float EndShare = 0.2f;
	const FBox Outer = Box.ExpandBy(MarginCm);
	const float FrontX = FMath::Lerp(Box.Max.X, Box.Min.X, EndShare);
	const float RearX = FMath::Lerp(Box.Min.X, Box.Max.X, EndShare);
	const float MiddleY = Box.GetCenter().Y;

	const auto MakePlate = [](const FVector& Min, const FVector& Max, const float Armor, const EArmorPlate Type)
	{
		FArmorSettings Plate;
		Plate.ArmorBox = FBox(Min, Max);
		Plate.ArmorValue = Armor;
		Plate.ArmorType = Type;
		return Plate;
	};
	return {
		MakePlate(FVector(FrontX, Outer.Min.Y, Outer.Min.Z), Outer.Max, Hull.ArmorFront, EArmorPlate::Plate_Front),
		MakePlate(FVector(RearX, Outer.Min.Y, Outer.Min.Z), FVector(FrontX, MiddleY, Outer.Max.Z), Hull.ArmorSide,
		          EArmorPlate::Plate_SideLeft),
		MakePlate(FVector(RearX, MiddleY, Outer.Min.Z), FVector(FrontX, Outer.Max.Y, Outer.Max.Z), Hull.ArmorSide,
		          EArmorPlate::Plate_SideRight),
		MakePlate(Outer.Min, FVector(RearX, Outer.Max.Y, Outer.Max.Z), Hull.ArmorRear, EArmorPlate::Plate_Rear)
	};
}

APDVehicle::APDVehicle(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	ArmorCalculation = CreateDefaultSubobject<UArmorCalculation>(TEXT("ArmorCalculation"));
}

USkeletalMeshComponent* APDVehicle::FindBody() const
{
	static const FName BodyName(TEXT("TrackMesh"));
	for (USkeletalMeshComponent* const Mesh : TInlineComponentArray<USkeletalMeshComponent*>(this))
	{
		if (Mesh->GetFName() == BodyName)
		{
			return Mesh;
		}
	}
	RTSFunctionLibrary::ReportError("A Purple Death vehicle has no skeletal mesh component TrackMesh: " + GetName());
	return nullptr;
}

UPDVehicleLegsAnimInstance* APDVehicle::GetLegs() const
{
	return IsValid(ChassisMesh) ? Cast<UPDVehicleLegsAnimInstance>(ChassisMesh->GetAnimInstance()) : nullptr;
}

bool APDVehicle::GetIsValidHitBody() const
{
	if (IsValid(M_HitBody))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this, TEXT("M_HitBody"), TEXT("APDVehicle::GetIsValidHitBody"), this);
	return false;
}

EAnnouncerVoiceLineType APDVehicle::OverrideAnnouncerDeathVoiceLine(const EAnnouncerVoiceLineType /*OriginalLine*/) const
{
	return EAnnouncerVoiceLineType::None;
}

void APDVehicle::PostInitializeComponents()
{
	// The parent looks for these.
	PostInitializeComponents_CreateLoop();
	PostInitializeComponents_CreateHitBody();
	Super::PostInitializeComponents();
	// Not ChassisMesh: the Blueprint hands that one over when it begins play.
	if (const USkeletalMeshComponent* const Body = FindBody())
	{
		M_FootMarks.Setup(Body, GetFootMarkCm());
		// Before the optimizer starts.
		M_OwnTickOption = Body->VisibilityBasedAnimTickOption;
	}
	if (ULandscapeDeformComponent* const TrackMarks = FindComponentByClass<ULandscapeDeformComponent>())
	{
		// Before BeginPlay, where it would start to press the tracks of a tank into the ground.
		TrackMarks->DestroyComponent();
	}
	if (GetIsValidRTSComponent())
	{
		GetRTSComponent()->SetUnitSubtype(ENomadicSubtype::Nomadic_None, GetHull().Subtype);
	}
}

void APDVehicle::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateKeepsPose();
	if (IsUnitAlive() && GetIsOnGround() && not IsHidden() && GetAttachParentActor() == nullptr)
	{
		M_FootMarks.Update(DeltaSeconds);
	}
}

void APDVehicle::UpdateKeepsPose()
{
	if (not IsValid(ChassisMesh))
	{
		return;
	}
	if (not GetNeedsPoseNow())
	{
		ReturnPoseToOptimizer();
		return;
	}
	bM_KeepsPose = true;
	// Again each frame: the optimizer changes both whenever the camera comes or goes.
	ChassisMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPose;
	if (not ChassisMesh->IsComponentTickEnabled())
	{
		ChassisMesh->SetComponentTickEnabled(true);
	}
}

void APDVehicle::ReturnPoseToOptimizer()
{
	if (not bM_KeepsPose)
	{
		return;
	}
	bM_KeepsPose = false;
	ChassisMesh->VisibilityBasedAnimTickOption = M_OwnTickOption;
	const URTSOptimizer* const Optimizer = FindComponentByClass<URTSOptimizer>();
	const bool bIsOptimizing = IsValid(Optimizer)
		&& Optimizer->GetCurrentOptimizationDistance() != ERTSOptimizationDistance::None;
	if (not bIsOptimizing || not IsUnitAlive())
	{
		return;
	}
	// It only acts when the camera comes or goes, so it has to begin anew to see to this mesh now.
	SetUnitOptimizationEnabled(false);
	SetUnitOptimizationEnabled(true);
}

void APDVehicle::PostInitializeComponents_CreateLoop()
{
	if (IsValid(FindComponentByClass<UAudioComponent>()) || not IsValid(GetRootComponent()))
	{
		return;
	}
	UAudioComponent* const Loop = NewObject<UAudioComponent>(this, TEXT("CreatureLoop"));
	Loop->SetupAttachment(GetRootComponent());
	Loop->SetSound(CreatureLoop);
	Loop->AttenuationSettings = CreatureAttenuation;
	Loop->bAutoActivate = IsValid(CreatureLoop);
	Loop->RegisterComponent();
}

void APDVehicle::PostInitializeComponents_CreateHitBody()
{
	USkeletalMeshComponent* const Body = FindBody();
	if (not IsValid(Body))
	{
		return;
	}
	M_HitBody = NewObject<USkeletalMeshComponent>(this, TEXT("HitBody"));
	M_HitBody->SetupAttachment(Body);
	M_HitBody->SetSkeletalMeshAsset(Body->GetSkeletalMeshAsset());
	M_HitBody->SetVisibility(false);
	M_HitBody->SetCastShadow(false);
	// It stays in the pose of the mesh: the collision is one body that moves with the hull.
	M_HitBody->SetComponentTickEnabled(false);
	M_HitBody->bNoSkeletonUpdate = true;
	M_HitBody->SetCanEverAffectNavigation(false);
	M_HitBody->RegisterComponent();
}

void APDVehicle::BeginPlay_SetupNativeVehicle()
{
	Super::BeginPlay_SetupNativeVehicle();
	USkeletalMeshComponent* const Body = FindBody();
	if (not GetIsValidRTSComponent() || not IsValid(Body))
	{
		return;
	}
	const FPDHull Hull = GetHull();
	const int32 OwningPlayer = GetRTSComponent()->GetOwningPlayer();
	SetupHullOf(*Body, URTSBlueprintFunctionLibrary::BP_GetTankDataOfPlayer(OwningPlayer, Hull.Subtype, this));
	SetupHitBody(Hull, OwningPlayer);
	SetupWeapons(OwningPlayer);
	constexpr bool bUseLastTarget = false;
	SetTurretsToAutoEngage(bUseLastTarget);
}

void APDVehicle::SetupHullOf(USkeletalMeshComponent& Body, const FTankData& Data)
{
	using namespace PDVehicleStatics;
	InitTrackedTank(&Body, TrackForceMultiplier, Data.VehicleRotationSpeed,
	                Cast<UChassisAnimInstance>(Body.GetAnimInstance()), CornerOffsetCm, MeshZOffsetCm);
	if (UFowComp* const Fow = GetFowComponent())
	{
		Fow->SetVisionRadius(Data.VisionRadius);
	}
	if (GetIsValidHealthComponent())
	{
		HealthComponent->SetMaxHealth(Data.MaxHealth);
	}
}

void APDVehicle::SetupHitBody(const FPDHull& Hull, const int32 OwningPlayer)
{
	if (not GetIsValidHitBody() || not IsValid(ArmorCalculation))
	{
		return;
	}
	SetupCollisionForMeshAttachedToTracks(M_HitBody);
	M_HitBody->SetPhysMaterialOverride(HitSurface);
	const FBox Box = RTSVehicleFootprint::GetChassisCollisionBox(M_HitBody, FTransform::Identity);
	AimOffsetPoints = {
		FVector(0.f, 0.f, Box.GetCenter().Z),
		FVector(Box.GetExtent().X * 0.5f, 0.f, Box.GetCenter().Z),
		FVector(-Box.GetExtent().X * 0.5f, 0.f, Box.GetCenter().Z)
	};
	ArmorCalculation->ClearArmorSetup();
	ArmorCalculation->InitArmorCalculation(M_HitBody, PDVehicleArmor::MakePlates(Box, Hull),
	                                       static_cast<uint8>(OwningPlayer));
}

void APDVehicle::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_SinkTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void APDVehicle::UnitDies(const ERTSDeathType DeathType)
{
	if (not IsUnitAlive() || FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	Super::UnitDies(DeathType);
	LieDown();
}

void APDVehicle::NetCopy_PlayDeath(const FRTSNetDeathLook& Look, const float LateSeconds)
{
	Super::NetCopy_PlayDeath(Look, LateSeconds);
	LieDown();
}

float APDVehicle::TakeDamage(const float DamageAmount, FDamageEvent const& DamageEvent,
                             AController* EventInstigator, AActor* DamageCauser)
{
	// A killing hit dies inside Super, which lets the body fall this way.
	M_PushOfLastHit = PDUnits::GetPushOfHit(*this, DamageCauser);
	return Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
}

void APDVehicle::MountVehicle(AActor& Vehicle, const FTransform& Place)
{
	if (FRTSNetRole::GetIsConnectedClient(*this) || GetIsMounted() || not IsUnitAlive() || not IsValid(ChassisMesh))
	{
		return;
	}
	SetChassisAnchored(true);
	SwitchSolidPartsOff();
	SetFooting(EVehicleFooting::RidingOnVehicle);
	if (IsValid(RTSNavCollision))
	{
		RTSNavCollision->EnableAffectNavmesh(false);
	}
	SetActorTransform(Place, false, nullptr, ETeleportType::TeleportPhysics);
	AttachToActor(&Vehicle, FAttachmentTransformRules::KeepWorldTransform);
}

void APDVehicle::DismountVehicle(const bool bDead)
{
	if (FRTSNetRole::GetIsConnectedClient(*this) || not GetIsMounted())
	{
		return;
	}
	const AActor* const Vehicle = GetAttachParentActor();
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	if (not bDead)
	{
		SetActorTransform(FindPlaceBesideVehicle(Vehicle), false, nullptr, ETeleportType::ResetPhysics);
	}
	SetFooting(EVehicleFooting::OnGround);
	if (bDead)
	{
		return;
	}
	SwitchSolidPartsOn();
	SetChassisAnchored(false);
}

void APDVehicle::SwitchSolidPartsOff()
{
	M_SolidPartsOffWhileMounted.Reset();
	for (UPrimitiveComponent* const Part : TInlineComponentArray<UPrimitiveComponent*>(this))
	{
		// What only answers questions, such as the hit body and the selection area, stays as it is.
		if (not CollisionEnabledHasPhysics(Part->GetCollisionEnabled()))
		{
			continue;
		}
		M_SolidPartsOffWhileMounted.Add({Part, Part->GetCollisionEnabled()});
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}

void APDVehicle::SwitchSolidPartsOn()
{
	for (const FSolidPart& Solid : M_SolidPartsOffWhileMounted)
	{
		if (Solid.Part.IsValid())
		{
			Solid.Part->SetCollisionEnabled(Solid.Collision);
		}
	}
	M_SolidPartsOffWhileMounted.Reset();
}

FTransform APDVehicle::FindPlaceBesideVehicle(const AActor* const Vehicle) const
{
	// Vehicles stand a little above the ground their nav point lies on, and the search below keeps that height.
	bool bHasGround = false;
	FVector Place = IsValid(Vehicle) ? Vehicle->GetActorLocation()
		                : URTSBlueprintFunctionLibrary::RTSProjectLocationToNavigation(
			                this, GetActorLocation(), PDVehicleStatics::GroundSearchExtent, bHasGround);
	const FRTSVehicleFootprint Footprint = RTSVehicleFootprint::BuildFromChassisMesh(ChassisMesh);
	const UWorld* const World = GetWorld();
	const URTSVehicleAvoidanceSubsystem* const Avoidance =
		IsValid(World) ? World->GetSubsystem<URTSVehicleAvoidanceSubsystem>() : nullptr;
	FVector FreePlace;
	if (IsValid(Avoidance) && Footprint.GetIsValid()
		&& Avoidance->FindFreeLocationNear(Place, Footprint.GetCornerRadius(), this, FreePlace))
	{
		Place = FreePlace;
	}
	return FTransform(FRotator(0.f, GetActorRotation().Yaw, 0.f), Place, GetActorScale3D());
}

void APDVehicle::LieDown()
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || IsActorBeingDestroyed() || GetIsSwallowed() || bM_IsLyingDead)
	{
		return;
	}
	bM_IsLyingDead = true;
	PlayDeathPose(M_PushOfLastHit);
	SetChassisAnchored(true);
	SetActorEnableCollision(false);
	if (IsValid(RTSNavCollision))
	{
		RTSNavCollision->EnableAffectNavmesh(false);
	}
	if (GetIsValidHealthComponent())
	{
		HealthComponent->HideHealthBar();
	}
	if (IsValid(SelectionComponent))
	{
		SelectionComponent->SetCanBeSelected(false);
		SelectionComponent->HideDecals();
	}
	if (UAudioComponent* const Loop = FindComponentByClass<UAudioComponent>())
	{
		Loop->Stop();
	}
	if (IsValid(DeathSound))
	{
		UGameplayStatics::PlaySoundAtLocation(this, DeathSound, GetActorLocation(), 1.f, 1.f, 0.f, CreatureAttenuation);
	}
	constexpr bool bLoops = true;
	World->GetTimerManager().SetTimer(M_SinkTimer, this, &APDVehicle::UpdateSinking, PDVehicleStatics::SinkStepSeconds,
	                                  bLoops);
}

void APDVehicle::PlayDeathPose(const FVector& Push)
{
	if (UPDVehicleLegsAnimInstance* const Legs = GetLegs())
	{
		Legs->StartDeath(Push);
	}
}

void APDVehicle::UpdateSinking()
{
	using namespace PDVehicleStatics;
	const FPDCorpse Corpse = GetCorpse();
	M_SecondsDead += SinkStepSeconds;
	if (M_SecondsDead < Corpse.LieSeconds)
	{
		return;
	}
	if (M_SecondsDead < Corpse.LieSeconds + Corpse.SinkSeconds)
	{
		AddActorWorldOffset(FVector(0.f, 0.f, -Corpse.SinkDepthCm * SinkStepSeconds / Corpse.SinkSeconds));
		return;
	}
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_SinkTimer);
	}
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		FRTSNetClientDeaths::EndActor(*this);
		return;
	}
	Destroy();
}
