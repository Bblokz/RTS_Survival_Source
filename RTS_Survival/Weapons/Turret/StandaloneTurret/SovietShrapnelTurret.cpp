// Copyright (C) Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/SovietShrapnelTurret.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/SovietFlameTurret.h"
#include "RTS_Survival/Weapons/Turret/EmbeddedInfantry/EmbeddedShrapnelTurret.h"
#include "TimerManager.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Misc/AutomationTest.h"
#include "Components/BoxComponent.h"
#include "Components/MaterialBillboardComponent.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundWaveProcedural.h"
#include "Sound/SoundAttenuation.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/RTSComponents/ShieldComponent/ShieldTypes.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
namespace Shrapnel
{
const FName Pivot(TEXT("ShrapnelPivot"));
const FName Outlet(TEXT("ShrapnelOutlet"));
const FVector Axis(0., 0., 142.);
constexpr double Length = 163.;
constexpr float Charge = 1.35f;
constexpr float Flight = .24f;
constexpr float HalfFan = 20.f;
constexpr int32 Count = 21;
enum ERig
{
	Swivel,
	Cradle,
	Slider,
	Case,
	Lamp,
	Flash,
	Heat,
	Smoke,
	Vent,
	Bloom,
	RigCount
};
enum ELayer
{
	Fire,
	Soot,
	Steam,
	Dust,
	Warning,
	LayerCount
};
enum class ESound : uint8
{
	Lock,
	Blast,
	Pop,
	Ping,
	Vent,
	Count
};
FVector Direction(const FShrapnelVolley& Volley, const int32 Index)
{
	constexpr float Jitter = .65f;
	constexpr int32 Middle = Count / 2;
	FRotator Angle = (Volley.Target - Volley.Origin).Rotation();
	Angle.Yaw += HalfFan * (Index - Middle) / Middle;
	Angle.Pitch += Jitter * FMath::Sin((Index - Middle) * 2.4f);
	return Angle.Vector();
}
float ScaleDamage(const double Distance, const float Range)
{
	constexpr float FullDamageFraction = .42f;
	return 1.f - FMath::SmoothStep(FullDamageFraction, 1.f, float(Distance) / FMath::Max(1.f, Range));
}
void Play(AActor& Owner, const FVector& Position, ESound Cue);
void Streak(UInstancedStaticMeshComponent& Layer, const FVector& Start, const FVector& End, double Width);
void MarkFan(UInstancedStaticMeshComponent& Layer, const FShrapnelVolley& Shot)
{
	Layer.ClearInstances();
	constexpr double MarkerHeight = 7.;
	constexpr double SearchHeight = 600.;
	const FVector Vertical = FVector::UpVector * SearchHeight;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(ShrapnelWarning), false, Layer.GetOwner());
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FVector Ray = Direction(Shot, Index);
		const double Distance = FMath::Abs(Ray.Z) > UE_SMALL_NUMBER
									? FMath::Clamp((Shot.Target.Z - Shot.Origin.Z) / Ray.Z, 0., double(Shot.Reach))
									: Shot.Reach;
		const FVector Point = Shot.Origin + Ray * Distance;
		FHitResult Ground;
		if (Layer.GetWorld()->LineTraceSingleByChannel(Ground, Point + Vertical, Point - Vertical, ECC_Visibility,
													   Query))
		{
			const FVector Center = Ground.ImpactPoint + FVector::UpVector * MarkerHeight;
			const FVector Extent = Ray.GetSafeNormal2D() * 34.;
			Streak(Layer, Center - Extent, Center + Extent, 5.);
		}
	}
}
} // namespace Shrapnel
bool UShrapnelMountMesh::DoesSocketExist(const FName Name) const
{
	return Name == Shrapnel::Pivot || Name == Shrapnel::Outlet || Super::DoesSocketExist(Name);
}
FTransform UShrapnelMountMesh::GetSocketTransform(const FName Name, const ERelativeTransformSpace Space) const
{
	if (Name != Shrapnel::Pivot && Name != Shrapnel::Outlet)
	{
		return Super::GetSocketTransform(Name, Space);
	}
	const FVector Offset = Name == Shrapnel::Pivot ? FVector::ZeroVector : Aim.Vector() * Shrapnel::Length;
	const FTransform Local(Aim, Shrapnel::Axis + Offset);
	return Space == RTS_World ? Local * GetComponentTransform() : Local;
}
void UShrapnelWeaponState::Initialize(ASovietShrapnelTurret& Turret, const int32 Player)
{
	TScriptInterface<IWeaponOwner> Owner;
	Owner.SetObject(&Turret);
	Owner.SetInterface(&Turret);
	InitWeaponState(Player, 0, EWeaponName::WallShrapnel, EWeaponFireMode::Single, Owner,
					CastChecked<UMeshComponent>(Turret.GetRootComponent()), Shrapnel::Outlet, Turret.GetWorld(),
					FWeaponVFX(), FWeaponShellCase(), 0.f, 0, 0, false, true);
}
void UShrapnelWeaponState::InitializeRoof(AEmbeddedShrapnelTurret& Turret, UStaticMeshComponent& Mesh, const int32 Player,
                                          const EWeaponName Weapon)
{
	TScriptInterface<IWeaponOwner> Owner;
	Owner.SetObject(&Turret);
	Owner.SetInterface(&Turret);
	InitWeaponState(Player, 0, Weapon, EWeaponFireMode::Single, Owner,
					&Mesh, TEXT("RoofOutlet"), Turret.GetWorld(), FWeaponVFX(), FWeaponShellCase(), 0.f, 0, 0, false, true);
}
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/SovietShrapnelTurret_FireWeaponSystem.inl"

bool UShrapnelWeaponState::GetIsWallGun() const
{
	return GetOuter()->IsA<ASovietShrapnelTurret>();
}

void UShrapnelWeaponState::NetNoteWarning(const bool bStarted, const FVector& Target) const
{
	FRTSNetEventNotes::NoteTraceBurst(*this, bStarted ? 1 : 0, 0.f, Target);
}

void UShrapnelWeaponState::NetCopy_ShowWarning(const bool bStarted)
{
	auto* const Turret = Cast<ASovietShrapnelTurret>(GetOuter());
	if (not Turret)
	{
		return;
	}
	if (bStarted)
	{
		Turret->NetCopy_StartWarning(ExplicitAimPoint);
		return;
	}
	Turret->NetCopy_DropWarning();
}
template<typename TurretType>
void UShrapnelWeaponState::ResolveFan(TurretType& Turret, const FShrapnelVolley& Volley)
{
	FCollisionQueryParams Query(SCENE_QUERY_STAT(ShrapnelFan), false, &Turret);
	if constexpr (std::is_same_v<TurretType, AEmbeddedShrapnelTurret>)
	{
		Shrapnel::Play(Turret, Volley.Muzzle, Shrapnel::ESound::Blast);
	}
	AppendIgnoredActorsToQuery(Query);
	Query.AddIgnoredActor(Turret.GetAttachParentActor());
	Query.AddIgnoredActor(Turret.GetOwner());
	for (int32 Index = 0; Index < Shrapnel::Count; ++Index)
	{
		const FVector End = Volley.Origin + Shrapnel::Direction(Volley, Index) * Volley.Reach;
		FHitResult Hit;
		if (not Turret.GetWorld()->LineTraceSingleByChannel(Hit, Volley.Origin, End, TraceChannel, Query))
		{
			Turret.RecordImpact(End, false, false);
			continue;
		}
		AActor* Victim = Hit.GetActor();
		const bool bMetal = IsValid(Victim) && Victim->FindComponentByClass<UArmorCalculation>();
		Turret.RecordImpact(Hit.ImpactPoint, true, bMetal);
		ResolveHit(Hit, Volley);
		if (not IsValid(&Turret))
		{
			return;
		}
	}
}
template void UShrapnelWeaponState::ResolveFan(AEmbeddedShrapnelTurret&, const FShrapnelVolley&);
void UShrapnelWeaponState::ResolveHit(const FHitResult& Hit, const FShrapnelVolley& Volley)
{
	if (bM_NetClient)
	{
		// The guest draws the fan; the host decides whom it hurts.
		return;
	}
	AActor* Victim = Hit.GetActor();
	if (not IsValid(Victim) || HandleTraceShieldHit(Hit, Volley.Origin) != EShieldDamageResult::NotHandled)
	{
		return;
	}
	const float Damage =
		WeaponData.BaseDamage * Shrapnel::ScaleDamage(FVector::Dist(Volley.Muzzle, Hit.ImpactPoint), WeaponData.Range);
	if (auto* Armor = Victim->FindComponentByClass<UArmorCalculation>())
	{
		const auto Profile = Armor->GetVehicleModuleProfile();
		if (Profile != EVehicleModuleProfile::ArmoredCar && Profile != EVehicleModuleProfile::LightTank)
		{
			return;
		}
		const int32 Attachment = Armor->FindFirstInstalledModuleIdOfType(EVehicleModuleTypes::AddOnArmor);
		if (Attachment != INDEX_NONE)
		{
			Armor->DamageModule(Attachment, Damage);
		}
		return;
	}
	if (Damage <= 0.f)
	{
		return;
	}
	if (auto* Unit = Cast<ACharacter>(Victim))
	{
		constexpr float Push = 320.f;
		constexpr float Lift = 95.f;
		const FVector Away = (Hit.ImpactPoint - Volley.Muzzle).GetSafeNormal2D();
		Unit->LaunchCharacter(Away * Push + FVector::UpVector * Lift, true, true);
	}
	if (FluxDamageHitActor_DidActorDie(Victim, Damage) && IsValid(Victim) &&
		Victim->FindComponentByClass<URTSComponent>())
	{
		OnActorKilled(Victim);
	}
}
ASovietShrapnelTurret::ASovietShrapnelTurret(const FObjectInitializer& Initializer)
	: Super(Initializer.SetDefaultSubobjectClass<UShrapnelMountMesh>(TEXT("StandaloneTurretMesh")))
{
	SetActorTickInterval(0.f);
	M_StandaloneTurretSubtype = EStandaloneTurretSubtype::SovietShrapnel;
	M_AimOriginSocketName = Shrapnel::Pivot;
	M_TargetPreference = ETargetPreference::Infantry;
	CreateDefaultSubobject<USovietFlameUnit>(TEXT("RTS"));
	CreateDefaultSubobject<USovietFlameHealth>(TEXT("Health"));
	CreateDefaultSubobject<UFowComp>(TEXT("Fog"));
	CreateDefaultSubobject<USovietFlameSelection>(TEXT("Selection"));
	SetupSelection();
	CreateModel();
	CreateEffects();
}
void ASovietShrapnelTurret::SetupSelection()
{
	auto* Body = CreateDefaultSubobject<UBoxComponent>(TEXT("TurretBody"));
	Body->SetupAttachment(M_TurretMesh);
	Body->InitBoxExtent(FVector(90., 94., 100.));
	Body->SetRelativeLocation(FVector(0., 0., 100.));
	Body->SetCanEverAffectNavigation(false);
	Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Body->SetCollisionObjectType(ECC_WorldStatic);
	Body->SetCollisionResponseToAllChannels(ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Body->SetCollisionResponseToChannel(ECC_Camera, ECR_Block);
	auto* Ring = CreateDefaultSubobject<UDecalComponent>(TEXT("Ring"));
	Ring->SetupAttachment(M_TurretMesh);
	Ring->SetRelativeRotation(FRotator(-90., 0., 0.));
	Ring->DecalSize = FVector(120., 130., 130.);
	Ring->SetVisibility(false);
}
void ASovietShrapnelTurret::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	auto* Selection = FindComponentByClass<USovietFlameSelection>();
	auto* Body = FindComponentByClass<UBoxComponent>();
	auto* Ring = FindComponentByClass<UDecalComponent>();
	if (not IsValid(Selection) || not IsValid(Body) || not IsValid(Ring) || not GetIsValidRTSComponent())
	{
		RTSFunctionLibrary::ReportError(TEXT("Missing Soviet shrapnel turret components"));
		return;
	}
	Selection->InitSelectionComponent(Body, Ring);
	FRTSPlayerCollision::SetWeaponHitResponses(Body, RTSComponent->GetOwningPlayer());
	M_Gun = NewObject<UShrapnelWeaponState>(this);
	M_Gun->Initialize(*this, GetOwningPlayerForWeaponInit());
	AddInitializedWeapon(M_Gun);
	if (not GetIsValidRig())
	{
		return;
	}
	for (const int32 Index : {Shrapnel::Soot, Shrapnel::Steam, Shrapnel::Dust})
	{
		M_Effects[Index]->CreateDynamicMaterialInstance(0);
	}
	for (const int32 Index : {Shrapnel::Heat, Shrapnel::Bloom})
	{
		auto* Surface = CastChecked<UPrimitiveComponent>(M_Rig[Index]);
		Surface->CreateDynamicMaterialInstance(0);
	}
	M_Rig[Shrapnel::Case]->SetVisibility(false);
	M_Rig[Shrapnel::Heat]->SetVisibility(false);
}

void ASovietShrapnelTurret::BeginPlay_InitAnimationInstance()
{
	M_RotationSettings.MinimumPitchDegrees = -25.f;
	M_RotationSettings.MaximumPitchDegrees = 15.f;
	SetActorTickInterval(0.f);
}

bool ASovietShrapnelTurret::GetIsValidGun() const
{
	if (IsValid(M_Gun))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_Gun", "GetIsValidGun", this);
	return false;
}

void ASovietShrapnelTurret::FireAllWeapons()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (M_ChargeStart >= 0. || bM_InFlight || not GetIsValidRig() || not GetIsValidGun() || M_Gun->GetIsReloading())
	{
		return;
	}
	if (M_Gun->GetCurrentMagCapacity() == 0)
	{
		M_Gun->Fire(M_Volley.Target);
		return;
	}
	if (GetIsValidRTSComponent())
	{
		RTSComponent->SetUnitInCombat(true);
	}
	StartCharge(M_TargetingData.GetActiveTargetLocation());
	if (FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
	{
		M_Gun->NetNoteWarning(true, M_Volley.Target);
	}
}

void ASovietShrapnelTurret::StartCharge(const FVector& Target)
{
	constexpr double AirburstFraction = .55;
	constexpr double Lead = 480.;
	constexpr double Height = 230.;
	// Even the close out-of-view tick interval exceeds the lifetime of a tracer.
	SetActorTickInterval(0.f);
	M_ChargeStart = GetWorld()->GetTimeSeconds();
	M_Volley.Target = Target;
	const FVector Pivot = GetAimOriginLocation();
	const FVector Aim = (M_Volley.Target - Pivot).GetSafeNormal();
	M_Volley.Muzzle = Pivot + Aim * Shrapnel::Length * GetActorScale3D().X;
	const float Range = M_Gun->GetRawWeaponData().Range;
	M_Volley.bAirburst = FVector::Dist(Pivot, M_Volley.Target) > Range * AirburstFraction;
	M_Volley.Origin = M_Volley.bAirburst ? M_Volley.Target - Aim.GetSafeNormal2D() * Lead + FVector::UpVector * Height
										 : M_Volley.Muzzle;
	// Do not let the travelling visual deliver a burst through a high wall.
	FCollisionQueryParams Query(SCENE_QUERY_STAT(ShrapnelFlight), false, this);
	if (M_Volley.bAirburst &&
		GetWorld()->LineTraceTestByChannel(M_Volley.Muzzle, M_Volley.Origin, ECC_WorldStatic, Query))
	{
		M_Volley.bAirburst = false;
		M_Volley.Origin = M_Volley.Muzzle;
	}
	M_Volley.Reach = Range - FVector::Dist(M_Volley.Muzzle, M_Volley.Origin);
	// The flash lasts less than a streaming cycle. Request the flipbook while the warning is visible.
	auto* Fireball = CastChecked<UMaterialBillboardComponent>(M_Rig[Shrapnel::Bloom]);
	if (auto* Material = Fireball->GetMaterial(0))
	{
		constexpr float ShotWindow = 1.f;
		Material->SetForceMipLevelsToBeResident(false, false, Shrapnel::Charge + ShotWindow);
	}
	Shrapnel::MarkFan(*M_Effects[Shrapnel::Warning], M_Volley);
	Shrapnel::Play(*this, Pivot, Shrapnel::ESound::Lock);
}

void ASovietShrapnelTurret::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (not GetIsValidGun() || not GetIsValidRig() || not GetIsValidTurretMesh() || not IsUnitAlive())
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	// A guest's turret has no target of its own: the host tells it when a warning is given up.
	if (not bM_NetStandaloneTurretClient && (M_WeaponAIState == EWeaponAIState::None || M_Gun->GetIsReloading()))
	{
		if (M_ChargeStart >= 0. && FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
		{
			M_Gun->NetNoteWarning(false, M_Volley.Target);
		}
		DropCharge();
	}
	UpdatePose(Now - M_LaunchTime);
	if (M_ChargeStart >= 0. && Now - M_ChargeStart >= Shrapnel::Charge)
	{
		FinishCharge();
	}
	const float Age = Now - M_LaunchTime;
	if (bM_InFlight && Age >= Shrapnel::Flight)
	{
		Burst();
	}
	UpdateEffects(Age);
	UpdatePresentationRate(Age);
}

void ASovietShrapnelTurret::FinishCharge()
{
	M_ChargeStart = -1.;
	if (bM_NetStandaloneTurretClient)
	{
		M_Gun->NetCopy_PlayLaunch((M_Volley.Target - M_Volley.Muzzle).GetSafeNormal());
		FRTSNetCues::ProofSome(this, TEXT("wall_shrapnel"));
		ShowLaunch();
		return;
	}
	M_Gun->Fire(M_Volley.Target);
	// The shared single-shot state starts its reload on the first empty magazine request.
	if (M_Gun->GetCurrentMagCapacity() == 0)
	{
		M_Gun->Fire(M_Volley.Target);
	}
}

void ASovietShrapnelTurret::DropCharge()
{
	M_ChargeStart = -1.;
	M_Effects[Shrapnel::Warning]->SetVisibility(false);
}

void ASovietShrapnelTurret::NetCopy_StartWarning(const FVector& Target)
{
	if (not bM_NetStandaloneTurretClient || not IsUnitAlive() || not GetIsValidRig() || not GetIsValidGun())
	{
		return;
	}
	StartCharge(Target);
}

void ASovietShrapnelTurret::NetCopy_DropWarning()
{
	if (bM_NetStandaloneTurretClient && GetIsValidRig())
	{
		DropCharge();
	}
}

void ASovietShrapnelTurret::UpdatePresentationRate(const float Age)
{
	using namespace DeveloperSettings::Optimization::Turrets;
	constexpr float ActiveSeconds = 1.15f;
	if (M_ChargeStart >= 0. || Age < ActiveSeconds)
	{
		SetActorTickInterval(0.f);
		return;
	}
	if (M_OptimizationDistance == ERTSOptimizationDistance::OutFOVClose)
	{
		SetActorTickInterval(OutOfFOVClose_TurretTickInterval);
	}
	else if (M_OptimizationDistance == ERTSOptimizationDistance::OutFOVFar)
	{
		SetActorTickInterval(OutOfFOVFar_TurretTickInterval);
	}
}

void ASovietShrapnelTurret::Launch()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	ShowLaunch();
}

void ASovietShrapnelTurret::ShowLaunch()
{
	M_LaunchTime = GetWorld()->GetTimeSeconds();
	M_Rig[Shrapnel::Lamp]->SetVisibility(false);
	M_Effects[Shrapnel::Warning]->ClearInstances();
	auto* Cloud = CastChecked<UNiagaraComponent>(M_Rig[Shrapnel::Smoke]);
	Cloud->SetWorldLocation(M_Volley.Muzzle);
	Cloud->Activate(true);
	M_Rig[Shrapnel::Vent]->Activate(true);
	M_Hits.Reset();
	M_Ends.Reset();
	bM_Ping = false;
	bM_InFlight = M_Volley.bAirburst;
	Shrapnel::Play(*this, M_Volley.Muzzle, Shrapnel::ESound::Blast);
	Shrapnel::Play(*this, GetAimOriginLocation(), Shrapnel::ESound::Vent);
	if (not bM_InFlight)
	{
		Burst();
	}
}

void ASovietShrapnelTurret::Burst()
{
	// A guest only gets here for a volley of the host, and ResolveHit hurts nobody there.
	bM_InFlight = false;
	if (M_Volley.bAirburst)
	{
		Shrapnel::Play(*this, M_Volley.Origin, Shrapnel::ESound::Pop);
	}
	M_Gun->ResolveFan(*this, M_Volley);
}

void ASovietShrapnelTurret::RecordImpact(const FVector& End, const bool bHit, const bool bMetal)
{
	M_Ends.Add(End);
	if (bMetal && not bM_Ping)
	{
		bM_Ping = true;
		Shrapnel::Play(*this, End, Shrapnel::ESound::Ping);
	}
	if (bHit)
	{
		M_Hits.Add(FShrapnelImpact{End, bMetal});
	}
}

void ASovietShrapnelTurret::UnitDies(const ERTSDeathType DeathType)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		return;
	}
	if (not IsUnitAlive())
	{
		return;
	}
	Super::UnitDies(DeathType);
	Destroy();
}

namespace Shrapnel
{
constexpr double ShapeSize = 100.;
constexpr float GlowDuration = 2.f;
constexpr float FlashDuration = .15f;
constexpr float SmokeDuration = 2.8f;
const FName PhaseKey(TEXT("Phase"));
constexpr float Travel = .112f;
constexpr float DustLife = .72f;
constexpr float SparkLife = .36f;

void SetPhase(UPrimitiveComponent& Layer, const float Fraction)
{
	if (auto* Material = Cast<UMaterialInstanceDynamic>(Layer.GetMaterial(0)))
	{
		Material->SetScalarParameterValue(PhaseKey, FMath::Clamp(Fraction, 0.f, 1.f));
	}
}

// Constructor-only hard references keep the art in packaged builds.
template<typename AssetType>
AssetType* Art(const TCHAR* Name)
{
	const FString Path = FString(TEXT("/Game/RTS_Survival/Blueprints/Turrets/StandaloneTurrets/RusShrapnel/")) + Name;
	ConstructorHelpers::FObjectFinder<AssetType> Finder(*Path);
	return Finder.Object;
}
} // namespace Shrapnel

void ASovietShrapnelTurret::CreateModel()
{
	using namespace Shrapnel;
	auto Part = [this](const FName Name, USceneComponent* Parent, UStaticMesh* Asset)
	{
		auto* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Mesh->SetupAttachment(Parent);
		Mesh->SetStaticMesh(Asset);
		constexpr float DetailDistanceMultiplier = 2.f;
		Mesh->StreamingDistanceMultiplier = DetailDistanceMultiplier;
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		return Mesh;
	};

	Part(TEXT("Foot"), RootComponent, Art<UStaticMesh>(TEXT("SM_Shrapnel_Base")));
	auto* Yaw = Part(TEXT("Swivel"), RootComponent, Art<UStaticMesh>(TEXT("SM_Shrapnel_Swivel")));
	Yaw->SetRelativeLocation(Axis);
	auto* PitchJoint = Part(TEXT("Cradle"), Yaw, Art<UStaticMesh>(TEXT("SM_Shrapnel_Yoke")));
	auto* Slide = Part(TEXT("Slide"), PitchJoint, Art<UStaticMesh>(TEXT("SM_Shrapnel_Slide")));
	M_Rig.Add(Yaw);
	M_Rig.Add(PitchJoint);
	M_Rig.Add(Slide);
	auto* Shell = Part(TEXT("Casing"), Yaw, Art<UStaticMesh>(TEXT("SM_Shrapnel_Case")));
	Shell->SetVisibility(false);
	M_Rig.Add(Shell);
	M_Rig.Add(CreateDefaultSubobject<USpotLightComponent>(TEXT("Warning")));
	M_Rig.Add(CreateDefaultSubobject<UPointLightComponent>(TEXT("Burst")));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Drum(TEXT("/Engine/BasicShapes/Cylinder"));
	auto* Band = Part(TEXT("HotBand"), Slide, Drum.Object);
	const FVector BandCenter(155., 0., 0.);
	const FVector BandSize(46.6, 46.6, 13.);
	Band->SetRelativeTransform(FTransform(FRotator(-90., 0., 0.), BandCenter, BandSize / ShapeSize));
	Band->SetMaterial(0, Art<UMaterialInterface>(TEXT("M_Shrapnel_Heat")));
	Band->SetVisibility(false);
	Band->bDisallowNanite = true;
	Band->SetCastShadow(false);
	M_Rig.Add(Band);
}

void ASovietShrapnelTurret::CreateEffects()
{
	using namespace Shrapnel;
	auto* Spot = CastChecked<USpotLightComponent>(M_Rig[Lamp]);
	Spot->SetupAttachment(M_Rig[Swivel]);
	Spot->SetRelativeLocation(FVector(58., 54., 38.));
	Spot->SetInnerConeAngle(HalfFan * .8f);
	Spot->SetOuterConeAngle(HalfFan);
	auto* Light = CastChecked<UPointLightComponent>(M_Rig[Flash]);
	Light->SetupAttachment(RootComponent);
	for (UPointLightComponent* Source : {static_cast<UPointLightComponent*>(Spot), Light})
	{
		Source->SetCastShadows(false);
		Source->SetLightColor(FLinearColor(1.f, .26f, .035f));
		Source->SetAttenuationRadius(Source == Light ? 850.f : 2300.f);
		Source->SetVisibility(false);
	}
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> SmokeCloud(
		TEXT("/Game/RTS_Survival/SpecialEffects/Smoke/SmokeVol1/Niagara/NS_SmokePuff4c"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Hiss(
		TEXT("/Game/RTS_Survival/SpecialEffects/Smoke/SmokeVol1/Niagara/NS_SmokePuff1a"));
	for (const bool bVent : {false, true})
	{
		auto* Puff = CreateDefaultSubobject<UNiagaraComponent>(bVent ? TEXT("Hiss") : TEXT("Cloud"));
		Puff->SetupAttachment(bVent ? M_Rig[Swivel].Get() : RootComponent.Get());
		Puff->SetAutoActivate(false);
		Puff->SetAsset(bVent ? Hiss.Object : SmokeCloud.Object);
		Puff->SetRelativeLocation(FVector(-74., 0., 12.));
		Puff->SetRelativeScale3D(FVector(bVent ? .22 : .54));
		M_Rig.Add(Puff);
	}
	auto* Fireball = CreateDefaultSubobject<UMaterialBillboardComponent>(TEXT("Fireball"));
	Fireball->SetupAttachment(RootComponent);
	Fireball->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Fireball->SetVisibility(false);
	constexpr float FlashExtent = 185.f;
	Fireball->AddElement(Art<UMaterialInterface>(TEXT("M_Shrapnel_Burst")), nullptr, false, FlashExtent, FlashExtent, nullptr);
	M_Rig.Add(Fireball);
	CreateEffectLayers();
}

void ASovietShrapnelTurret::CreateEffectLayers()
{
	using namespace Shrapnel;
	auto* StreakMesh = Art<UStaticMesh>(TEXT("SM_Shrapnel_Streak"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Card(TEXT("/Engine/BasicShapes/Plane"));
	const TCHAR* Names[] = {
		TEXT("M_Shrapnel_Trail"), TEXT("M_Shrapnel_Ash"), TEXT("M_Shrapnel_Steam"),
		TEXT("M_Shrapnel_Dust"), TEXT("M_Shrapnel_Guide")
	};
	static_assert(UE_ARRAY_COUNT(Names) == LayerCount);
	for (int32 Index = 0; Index < LayerCount; ++Index)
	{
		auto* Layer = CreateDefaultSubobject<UInstancedStaticMeshComponent>(FName(TEXT("ShrapnelFX"), Index + 1));
		Layer->SetupAttachment(RootComponent);
		Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Layer->SetCanEverAffectNavigation(false);
		Layer->SetCastShadow(false);
		const bool bStreak = Index == Fire || Index == Warning;
		Layer->bDisallowNanite = true;
		Layer->SetStaticMesh(bStreak ? StreakMesh : Card.Object.Get());
		Layer->SetMaterial(0, Art<UMaterialInterface>(Names[Index]));
		M_Effects.Add(Layer);
	}
}

bool ASovietShrapnelTurret::GetIsValidRig() const
{
	if (M_Rig.Num() == Shrapnel::RigCount && M_Effects.Num() == Shrapnel::LayerCount &&
		not M_Rig.ContainsByPredicate(
			[](const USceneComponent* Part)
			{
				return not IsValid(Part);
			}) &&
		not M_Effects.ContainsByPredicate(
			[](const USceneComponent* Layer)
			{
				return not IsValid(Layer);
			}))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_Rig or M_Effects", "GetIsValidRig", this);
	return false;
}

void ASovietShrapnelTurret::UpdatePose(const float Age)
{
	using namespace Shrapnel;
	constexpr float Recovery = .42f;
	constexpr float Kick = .065f;
	constexpr float EjectDuration = .63f;
	const bool bCharging = M_ChargeStart >= 0.;
	const float Recoil = FMath::Min(FMath::Clamp(Age / Kick, 0.f, 1.f), 1.f - FMath::SmoothStep(Kick, Recovery, Age));
	auto* Mesh = CastChecked<UShrapnelMountMesh>(M_TurretMesh);
	Mesh->Aim = FRotator(M_AimState.CurrentPitchDegrees, M_AimState.CurrentYawDegrees, 0.);
	if (bCharging || Age < Recovery)
	{
		Mesh->Aim =
			GetActorTransform().InverseTransformVectorNoScale(M_Volley.Target - GetAimOriginLocation()).Rotation();
	}
	M_Rig[Swivel]->SetRelativeRotation(FRotator(4.f * Recoil, Mesh->Aim.Yaw, 0.));
	M_Rig[Cradle]->SetRelativeRotation(FRotator(Mesh->Aim.Pitch, 0., 0.));
	M_Rig[Slider]->SetRelativeLocation(FVector(-39.f * Recoil, 0., 0.));
	auto* Spot = CastChecked<USpotLightComponent>(M_Rig[Lamp]);
	Spot->SetVisibility(bCharging);
	M_Effects[Warning]->SetVisibility(bCharging);
	if (bCharging)
	{
		const float Phase = GetWorld()->GetTimeSeconds() - M_ChargeStart;
		Spot->SetWorldRotation((M_Volley.Target - Spot->GetComponentLocation()).Rotation());
		Spot->SetIntensity(26000.f + 5000.f * FMath::Sin(Phase * 47.f));
		Spot->SetAttenuationRadius(M_Volley.Reach + FVector::Dist(M_Volley.Muzzle, M_Volley.Origin));
	}
	M_Rig[Heat]->SetVisibility(Age < GlowDuration);
	if (Age < GlowDuration)
	{
		SetPhase(*CastChecked<UStaticMeshComponent>(M_Rig[Heat]), 1.f - Age / GlowDuration);
	}
	M_Rig[Case]->SetVisibility(Age < GlowDuration || bCharging);
	const float Progress = FMath::Min(1.f, Age / EjectDuration);
	const float Load =
		bCharging ? FMath::SmoothStep(0.f, Charge, float(GetWorld()->GetTimeSeconds() - M_ChargeStart)) : 0.f;
	const FVector Eject(-75. - Progress * 35., Progress * 56., Progress * (173. - Progress * 304.));
	M_Rig[Case]->SetRelativeLocation(bCharging ? FVector(-148. + Load * 105., 0., 0.) : Eject);
	M_Rig[Case]->SetRelativeRotation(FRotator(-90., bCharging ? 0.f : Progress * 540.f, 0.));
}

namespace Shrapnel
{
void Streak(UInstancedStaticMeshComponent& Layer, const FVector& Start, const FVector& End, const double Width)
{
	const FVector Delta = End - Start;
	Layer.AddInstance(FTransform(Delta.Rotation(), (Start + End) * .5, FVector(Delta.Size(), Width, Width) / ShapeSize),
					  true);
}

void Puff(UInstancedStaticMeshComponent& Layer, const FVector& Position, const double Size, const int32 Index)
{
	// Tilt the double-sided cards in alternating directions so they read from both RTS and low cameras.
	constexpr double GoldenAngle = 137.508;
	const FRotator Rotation(39., Index * GoldenAngle, 0.);
	Layer.AddInstance(FTransform(Rotation, Position, FVector(Size / ShapeSize)), true);
}

void ExpandingRing(UInstancedStaticMeshComponent& Layer, const FVector& Center, const float Age)
{
	constexpr int32 Puffs = 12;
	constexpr float Life = .92f;
	if (Age >= Life)
	{
		return;
	}
	const float Progress = Age / Life;
	SetPhase(Layer, Progress);
	const double Radius = 195. * (1. - FMath::Square(1. - Progress));
	for (int32 Index = 0; Index < Puffs; ++Index)
	{
		const FVector Out = FRotator(0., Index * 360. / Puffs, 0.).Vector() * Radius;
		const FVector Drift(Age * 25., -Age * 45., Age * (32. + Index * 4.));
		Puff(Layer, Center + Out + Drift, 54. + Index % 3 * 11. + Age * 110., Index);
	}
}

void DrawFan(UInstancedStaticMeshComponent& Layer, const FVector& Origin, const TArray<FVector>& Ends, const float Age)
{
	constexpr float Tail = .055f;
	for (int32 Index = 0; Index < Ends.Num(); ++Index)
	{
		const float Duration = Travel * (.88f + .04f * (Index * 3 % 7));
		const float Head = FMath::Min(1.f, Age / Duration);
		const float Back = FMath::Clamp((Age - Tail) / Duration, 0.f, 1.f);
		if (Back >= Head)
		{
			continue;
		}
		const FVector Tip = FMath::Lerp(Origin, Ends[Index], Head);
		const FVector TailStart = FMath::Lerp(Origin, Ends[Index], Back);
		Streak(Layer, TailStart, Tip, 3.2 + Index % 3 * .65);
		Streak(Layer, FMath::Lerp(TailStart, Tip, .91), Tip, 6.);
	}
}

void Scatter(UInstancedStaticMeshComponent& Layer, const FVector& Point, const float Age, const int32 Seed, const bool bMetal)
{
	const float Progress = Age / SparkLife;
	const int32 Sparks = bMetal ? 7 : 3;
	constexpr float TrailSeconds = .032f;
	const float StartTime = FMath::Max(0.f, Age - TrailSeconds);
	const FVector Gravity(0., 0., -490.);
	for (int32 Index = 0; Index < Sparks; ++Index)
	{
		const int32 Sample = Index + Seed * 11;
		const FRotator Direction(18. + Sample % 6 * 9., Sample * 137.5, 0.);
		const FVector Velocity = Direction.Vector() * (210. + Sample % 5 * 64.) * (bMetal ? 1.55 : 1.);
		const FVector Start = Point + Velocity * StartTime + Gravity * FMath::Square(StartTime);
		const FVector End = Point + Velocity * Age + Gravity * FMath::Square(Age);
		Streak(Layer, Start, End, 3.4 * (1. - Progress));
	}
}
} // namespace Shrapnel

void ASovietShrapnelTurret::UpdateImpacts(const float Age)
{
	using namespace Shrapnel;
	if (Age <= 0.f || Age >= DustLife)
	{
		return;
	}
	SetPhase(*M_Effects[Dust], Age / DustLife);
	for (int32 Index = 0; Index < M_Hits.Num(); ++Index)
	{
		const FShrapnelImpact& Hit = M_Hits[Index];
		if (Age < SparkLife)
		{
			Scatter(*M_Effects[Fire], Hit.Position, Age, Index, Hit.bMetal);
		}
		if (Hit.bMetal)
		{
			continue;
		}
		const FVector Drift = FVector(29., -48., 68. + Index % 4 * 13.) * Age;
		const double Size = 56. + Index % 3 * 17. + Age * 112.;
		Puff(*M_Effects[Dust], Hit.Position + Drift + FVector::UpVector * 15., Size, Index);
	}
}

void ASovietShrapnelTurret::UpdateFlash(const float Age, const bool bAirburst)
{
	using namespace Shrapnel;
	auto* Light = CastChecked<UPointLightComponent>(M_Rig[Flash]);
	auto* Sprite = CastChecked<UMaterialBillboardComponent>(M_Rig[Bloom]);
	constexpr float SpriteLife = .205f;
	Light->SetVisibility(Age < FlashDuration);
	Sprite->SetVisibility(Age < SpriteLife);
	if (Age >= SpriteLife)
	{
		return;
	}
	constexpr double FlameOffset = 38.;
	const FVector Forward = (M_Volley.Target - M_Volley.Muzzle).GetSafeNormal();
	const FVector Center = bAirburst ? M_Volley.Origin : M_Volley.Muzzle + Forward * FlameOffset;
	Light->SetWorldLocation(Center);
	Light->SetIntensity(95000.f * FMath::Max(0.f, 1.f - Age / FlashDuration));
	Sprite->SetWorldLocation(Center);
	SetPhase(*Sprite, Age / SpriteLife);
	constexpr int32 Flecks = 22;
	for (int32 Index = 0; Index < Flecks; ++Index)
	{
		const double Pitch = bAirburst ? -28. - Index % 6 * 10. : FMath::Sin(Index * 5.) * 42.;
		const FVector Offset = FRotator(Pitch, Index * 137.5, 0.).Vector() * (56. + Index % 5 * 28.);
		const double Phase = Age / SpriteLife;
		const FVector Tip = Center + Offset * (Phase + .18);
		Streak(*M_Effects[Fire], Tip - Offset * .18, Tip, (1. - Phase) * 4.2);
	}
}

void ASovietShrapnelTurret::UpdateEffects(const float Age)
{
	using namespace Shrapnel;
	if (Age > SmokeDuration && M_Effects[Steam]->GetInstanceCount() == 0 && not M_Rig[Flash]->IsVisible())
	{
		return;
	}
	for (int32 Index = 0; Index < Warning; ++Index)
	{
		M_Effects[Index]->ClearInstances();
	}
	if (Age >= SmokeDuration)
	{
		M_Rig[Smoke]->Deactivate();
		M_Rig[Vent]->Deactivate();
	}
	const float BurstAge = M_Volley.bAirburst ? Age - Flight : Age;
	const bool bPop = M_Volley.bAirburst && BurstAge >= 0.f;
	UpdateFlash(bPop ? BurstAge : Age, bPop);
	if (Age < SmokeDuration)
	{
		const FVector Ejected = M_Rig[Case]->GetComponentLocation();
		SetPhase(*M_Effects[Steam], Age / SmokeDuration);
		Puff(*M_Effects[Steam], Ejected + FVector::UpVector * Age * 31., 36. + Age * 24., 1);
		Puff(*M_Effects[Steam], GetAimOriginLocation() + FVector::UpVector * Age * 93., 62. + Age * 41., 2);
	}
	if (bM_InFlight)
	{
		const FVector Path = M_Volley.Origin - M_Volley.Muzzle;
		const FVector Shell = M_Volley.Muzzle + Path * (Age / Flight);
		Streak(*M_Effects[Fire], Shell - Path.GetSafeNormal() * 33., Shell, 22.);
		Streak(*M_Effects[Fire], Shell - Path * FMath::Min(.19f, Age / Flight), Shell, 8.);
		return;
	}
	if (bPop)
	{
		ExpandingRing(*M_Effects[Soot], M_Volley.Origin, BurstAge);
	}
	constexpr float FanLife = .2f;
	if (BurstAge < FanLife)
	{
		DrawFan(*M_Effects[Fire], M_Volley.Origin, M_Ends, BurstAge);
	}
	UpdateImpacts(BurstAge - Travel);
}

namespace Shrapnel
{
float Sample(const ESound Cue, const float Time, const float Noise, const float Bass)
{
	const float Phase = 2.f * PI * Time;
	const float Clack = (Noise + FMath::Sin(Phase * 934.f)) * FMath::Exp(-Time * 42.f);
	const float Hiss = Noise * FMath::Exp(-Time * 3.5f);
	const float Ring = FMath::Sin(Phase * 1840.f) + .62f * FMath::Sin(Phase * 2635.f);
	const float Bounce = FMath::Max(0.f, Time - .63f);
	switch (Cue)
	{
	case ESound::Lock:
		return .64f * Clack + Time * (.12f * FMath::Sin(Phase * (230.f + Time * 350.f)) + .15f * Bass);
	case ESound::Blast:
		return Clack +
			   (3.f * Bass + FMath::Sin(Phase * (49.f + 67.f * FMath::Exp(-Time * 19.f)))) * FMath::Exp(-Time * 4.f);
	case ESound::Pop:
		return (Noise * 1.6f + FMath::Sin(Phase * 136.f)) * FMath::Exp(-Time * 13.f);
	case ESound::Ping:
		return .54f * Ring * FMath::Exp(-Time * 8.f) + .36f * Clack;
	case ESound::Count:
		return 0.f;
	case ESound::Vent:
		return .32f * Hiss + (Bounce > 0.f ? .42f * (Noise + Ring) * FMath::Exp(-Bounce * 19.f) : 0.f);
	}
	return 0.f;
}

const TArray<int16>& GetSamples(const ESound Cue, const float Duration, const int32 Rate)
{
	constexpr float Peak = 27500.f;
	// Only accessed from the game thread. Each playback has its own read cursor.
	static TArray<int16> Cache[static_cast<int32>(ESound::Count)];
	TArray<int16>& Samples = Cache[static_cast<int32>(Cue)];
	if (not Samples.IsEmpty())
	{
		return Samples;
	}
	Samples.SetNumUninitialized(FMath::RoundToInt(Duration * Rate));
	FRandomStream Random(5483);
	float Bass = 0.f;
	for (int32 Index = 0; Index < Samples.Num(); ++Index)
	{
		const float Noise = Random.FRandRange(-1.f, 1.f);
		Bass = FMath::Lerp(Bass, Noise, .09f);
		const float Value = Sample(Cue, float(Index) / Rate, Noise, Bass);
		Samples[Index] = static_cast<int16>(Peak * FMath::Clamp(Value, -1.f, 1.f));
	}
	return Samples;
}

void Play(AActor& Owner, const FVector& Position, const ESound Cue)
{
	if (Owner.GetNetMode() == NM_DedicatedServer || not Owner.GetWorld()->AllowAudioPlayback())
	{
		return;
	}
	constexpr int32 Rate = 24000;
	const float Duration = Cue == ESound::Lock ? Charge : 1.1f;
	const TArray<int16>& Samples = GetSamples(Cue, Duration, Rate);
	auto* Wave = NewObject<USoundWaveProcedural>(&Owner);
	Wave->SetSampleRate(Rate);
	Wave->NumChannels = 1;
	Wave->Duration = Duration;
	Wave->QueueAudio(reinterpret_cast<const uint8*>(Samples.GetData()), Samples.Num() * sizeof(int16));
	auto* Audio = NewObject<UAudioComponent>(&Owner);
	Audio->bAutoDestroy = true;
	Audio->bAutoActivate = false;
	Audio->bOverrideAttenuation = true;
	Audio->AttenuationOverrides.AttenuationShapeExtents.X = 1700.f;
	Audio->AttenuationOverrides.FalloffDistance = 4600.f;
	Audio->SetSound(Wave);
	Audio->SetWorldLocation(Position);
	Audio->RegisterComponent();
	Audio->Play();
	FTimerHandle StopHandle;
	constexpr float FadeSeconds = .055f;
	Owner.GetWorldTimerManager().SetTimer(StopHandle,
										  FTimerDelegate::CreateWeakLambda(Audio,
																		   [Audio]()
																		   {
																			   Audio->FadeOut(.055f, 0.f);
																		   }),
										  Duration - FadeSeconds, false);
}
} // namespace Shrapnel

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShrapnelPresentationTest, "RTS.Weapons.Shrapnel.Presentation",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShrapnelPresentationTest::RunTest(const FString& Parameters)
{
	auto* Turret = GetMutableDefault<ASovietShrapnelTurret>();
	const auto* Mount = Cast<UShrapnelMountMesh>(Turret->GetRootComponent());
	if (not TestNotNull(TEXT("Articulated mount"), Mount))
	{
		return false;
	}
	for (const FName Part : {FName(TEXT("Foot")), FName(TEXT("Swivel")), FName(TEXT("Cradle")),
		FName(TEXT("Slide")), FName(TEXT("Casing"))})
	{
		const auto* Body = Cast<UStaticMeshComponent>(Turret->GetDefaultSubobjectByName(Part));
		TestTrue(TEXT("IS-3 hull shader instance"), IsValid(Body) && IsValid(Body->GetStaticMesh()) &&
			IsValid(Body->GetMaterial(0)) && Body->GetMaterial(0)->GetName() == TEXT("MI_Shrapnel_IS3"));
	}
	for (int32 Index = 0; Index < Shrapnel::LayerCount; ++Index)
	{
		const auto* Layer = Cast<UInstancedStaticMeshComponent>(
			Turret->GetDefaultSubobjectByName(FName(TEXT("ShrapnelFX"), Index + 1)));
		TestTrue(TEXT("Instanced effect material"), IsValid(Layer) && IsValid(Layer->GetMaterial(0)) &&
			Layer->GetMaterial(0)->CheckMaterialUsage(MATUSAGE_InstancedStaticMeshes));
	}
	TestTrue(TEXT("Outlet"), Mount->DoesSocketExist(Shrapnel::Outlet));
	TestTrue(TEXT("Pivot"), Mount->DoesSocketExist(Shrapnel::Pivot));
	for (const FName Name : {FName(TEXT("Cloud")), FName(TEXT("Hiss"))})
	{
		const auto* Puff = Cast<UNiagaraComponent>(Turret->GetDefaultSubobjectByName(Name));
		TestTrue(TEXT("Smoke asset assigned"), IsValid(Puff) && IsValid(Puff->GetAsset()));
	}
	constexpr int32 Rate = 24000;
	for (int32 Index = 0; Index < static_cast<int32>(Shrapnel::ESound::Count); ++Index)
	{
		const auto Cue = static_cast<Shrapnel::ESound>(Index);
		const float Duration = Cue == Shrapnel::ESound::Lock ? Shrapnel::Charge : 1.1f;
		const auto& Samples = Shrapnel::GetSamples(Cue, Duration, Rate);
		TestEqual(TEXT("Cue duration"), Samples.Num(), FMath::RoundToInt(Duration * Rate));
		TestTrue(TEXT("Audible samples"), Samples.ContainsByPredicate(
											  [](const int16 Value)
											  {
												  return FMath::Abs(int32(Value)) > 1000;
											  }));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShrapnelFanTest, "RTS.Weapons.Shrapnel.Fan",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShrapnelFanTest::RunTest(const FString& Parameters)
{
	using namespace Shrapnel;
	FShrapnelVolley Shot;
	Shot.Target = FVector(1000., 0., 0.);
	TestTrue(TEXT("Center ray follows aim"), Direction(Shot, Count / 2).Equals(FVector::ForwardVector));
	TestTrue(TEXT("Left edge"), FMath::IsNearlyEqual(Direction(Shot, 0).Rotation().Yaw, -double(HalfFan), .001));
	TestTrue(TEXT("Right edge"),
			 FMath::IsNearlyEqual(Direction(Shot, Count - 1).Rotation().Yaw, double(HalfFan), .001));
	Shot.Origin = FVector(520., 0., 230.);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FVector Ray = Direction(Shot, Index);
		TestTrue(TEXT("Airburst descends"), Ray.Z < 0.);
		TestTrue(TEXT("Ray length independent of angle"), Ray.IsUnit());
	}
	TestEqual(TEXT("Close hit"), ScaleDamage(300., 2100.f), 1.f);
	TestTrue(TEXT("Distant hit"), ScaleDamage(1850., 2100.f) < .15f);
	TestEqual(TEXT("Range limit"), ScaleDamage(2100., 2100.f), 0.f);
	return true;
}
#endif
