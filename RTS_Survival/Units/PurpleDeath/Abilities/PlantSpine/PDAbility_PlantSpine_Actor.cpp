// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbility_PlantSpine_Actor.h"

#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/Healthbar/W_HealthBar.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "UObject/ConstructorHelpers.h"

namespace PDAbilityPlantSpineActorStatics
{
	// ---- Balance. First values for the owner to tune. ----
	// The growth's free spine has two Panzer IV hits of health (331).
	constexpr float MaxHealth = 330.f;
	constexpr float LifeSeconds = 30.f;
	// It has to break out before it can throw.
	constexpr float ArmSeconds = 2.f;
	// Start of one volley to the start of the next; the growth's quill rests 7 s.
	constexpr float VolleySeconds = 4.f;
	// Short: it covers the ground the Walker's own quill cannot hit (nearer than 900 cm) and a little beyond.
	constexpr float RangeCm = 1800.f;
	constexpr int32 MaxTargets = 3;
	constexpr int32 NeedlesPerTarget = 3;
	// A basic soldier has 160 health: two volleys. A needle of the growth does 45.
	constexpr float SoldierDamagePerNeedle = 30.f;
	// Weak against vehicles; the damage goes past the armour. A needle of the growth does 10.
	constexpr float VehicleDamagePerNeedle = 8.f;

	// ---- Look. Frames and times of the quill clip, as in Environment/PurpleDeathGrowth/PurpleDeathSpine.cpp. ----
	constexpr float FramesPerSecond = 30.f;
	constexpr float EmergedFrame = 48.f;
	constexpr float IdleFrame = 322.f;
	constexpr float IdleLoopFrames = 240.f;
	constexpr float DrawFrame = 168.f;
	constexpr float AttackEndFrame = 246.f;
	constexpr float DeadFrame = 321.f;
	constexpr float ThrowSeconds = 1.27f;
	constexpr float AttackSeconds = 2.6f;
	constexpr float TurnSeconds = 0.5f;
	constexpr float WitherSeconds = 2.5f;
	constexpr float NeedleCmPerSecond = 6000.f;
	constexpr int32 NumPoseFloats = 4;

	// Smaller than the growth's spine: it came from one quill.
	constexpr float MeshScale = 0.7f;
	const FVector HalfSize(70.f, 70.f, 170.f);
	// The growth's needles leave at 380 cm on the full size spine.
	constexpr float NeedleStartHeightCm = 270.f;
	// Sideways between the needles of one volley at one target.
	constexpr float NeedleSpreadCm = 25.f;
	constexpr float SoldierAimHeightCm = 40.f;
	constexpr float VehicleAimHeightCm = 120.f;
	// How often it looks again when nothing is in range.
	constexpr float LookAgainSeconds = 0.5f;
	constexpr float HealthBarClearance = 80.f;
	constexpr float ShapeRadiusCm = 50.f;

	const TCHAR* const HealthBarWidgetPath =
		TEXT("/Game/RTS_Survival/Blueprints/GameUI/InLevelAttachmentWidgets/W_BpHealthBar");
	const TCHAR* const SpineMeshPath =
		TEXT("/Game/RTS_Survival/Environment/PurpleDeathGrowth/Meshes/SM_PD_Quill.SM_PD_Quill");
	const TCHAR* const NeedleMeshPath =
		TEXT("/Game/RTS_Survival/Environment/PurpleDeathGrowth/Meshes/SM_PD_Needle.SM_PD_Needle");
	const TCHAR* const ConeMeshPath = TEXT("/Engine/BasicShapes/Cone.Cone");

	/** @return The mesh, or null without a warning when it is not in the project. */
	UStaticMesh* LoadOptional(const TSoftObjectPtr<UStaticMesh>& Mesh)
	{
		const FString Package = Mesh.ToSoftObjectPath().GetLongPackageName();
		if (Package.IsEmpty() || not FPackageName::DoesPackageExist(Package))
		{
			return nullptr;
		}
		return Mesh.LoadSynchronous();
	}
}

UPDPlantedSpineRTSComponent::UPDPlantedSpineRTSComponent()
{
	UnitType = EAllUnitType::UNType_GarrisonBuilding;
	bAddToGameState = true;
	FormationUnitInnerRadius = 0.f;
}

UPDPlantedSpineHealthComponent::UPDPlantedSpineHealthComponent()
{
	static ConstructorHelpers::FClassFinder<UW_HealthBar> HealthBarFinder(
		PDAbilityPlantSpineActorStatics::HealthBarWidgetPath);
	if (HealthBarFinder.Succeeded())
	{
		HealthBarWidgetClass = HealthBarFinder.Class;
	}
}

void UPDPlantedSpineHealthComponent::SetHealthBarHeight(const float HeightAboveOrigin)
{
	RelativeWidgetOffset = FVector(0.f, 0.f, HeightAboveOrigin);
}

APDPlantedSpine::APDPlantedSpine(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	using namespace PDAbilityPlantSpineActorStatics;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	USceneComponent* const SpineRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SpineRoot"));
	SetRootComponent(SpineRoot);

	M_HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	M_HitBox->SetupAttachment(SpineRoot);
	M_HitBox->SetCanEverAffectNavigation(false);

	M_SpineMesh = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SpineMesh"));
	M_SpineMesh->SetupAttachment(SpineRoot);
	M_SpineMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_SpineMesh->SetCanEverAffectNavigation(false);
	M_SpineMesh->SetReceivesDecals(false);

	M_NeedleMesh = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("NeedleMesh"));
	M_NeedleMesh->SetupAttachment(SpineRoot);
	// Needles are placed in the world: the spine turning must not drag those in the air.
	M_NeedleMesh->SetUsingAbsoluteLocation(true);
	M_NeedleMesh->SetUsingAbsoluteRotation(true);
	M_NeedleMesh->SetUsingAbsoluteScale(true);
	M_NeedleMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_NeedleMesh->SetCanEverAffectNavigation(false);
	M_NeedleMesh->SetReceivesDecals(false);
	M_NeedleMesh->SetCastShadow(false);

	M_SpineRTSComponent = CreateDefaultSubobject<UPDPlantedSpineRTSComponent>(TEXT("RTSComponent"));
	M_SpineHealthComponent = CreateDefaultSubobject<UPDPlantedSpineHealthComponent>(TEXT("HealthComponent"));

	SpineMeshAsset = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(SpineMeshPath));
	NeedleMeshAsset = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(NeedleMeshPath));
}

// ---- Rules ----

TArray<int32> APDPlantedSpine::ChooseTargets(const TConstArrayView<FPDPlantedSpineCandidate> Candidates)
{
	using namespace PDAbilityPlantSpineActorStatics;
	TArray<int32> Chosen;
	for (int32 Index = 0; Index < Candidates.Num(); ++Index)
	{
		if (Candidates[Index].DistanceCm <= RangeCm)
		{
			Chosen.Add(Index);
		}
	}
	Chosen.Sort([&Candidates](const int32 Left, const int32 Right)
	{
		const FPDPlantedSpineCandidate& First = Candidates[Left];
		const FPDPlantedSpineCandidate& Second = Candidates[Right];
		return First.bIsVehicle != Second.bIsVehicle ? not First.bIsVehicle : First.DistanceCm < Second.DistanceCm;
	});
	Chosen.SetNum(FMath::Min(Chosen.Num(), MaxTargets));
	return Chosen;
}

float APDPlantedSpine::GetPoseFrame(const float Age, const float SinceAttack)
{
	using namespace PDAbilityPlantSpineActorStatics;
	if (SinceAttack >= 0.f && SinceAttack < AttackSeconds)
	{
		return FMath::Min(DrawFrame + SinceAttack * FramesPerSecond, AttackEndFrame);
	}
	const float Frames = FMath::Max(Age, 0.f) * FramesPerSecond;
	return Frames < EmergedFrame ? Frames : IdleFrame + FMath::Fmod(Frames, IdleLoopFrames);
}

// ---- Life ----

void APDPlantedSpine::BeginPlay()
{
	// Before Super: the components read the bar height and the collision when they begin play.
	BeginPlay_SetupHitBox();
	BeginPlay_SetupMeshes();
	Super::BeginPlay();
	if (GetIsValidHealthComponent())
	{
		HealthComponent->SetMaxHealth(PDAbilityPlantSpineActorStatics::MaxHealth);
	}
	PlaySpineSound(BreakOutSound);
}

void APDPlantedSpine::BeginPlay_SetupHitBox()
{
	using namespace PDAbilityPlantSpineActorStatics;
	M_HitBox->SetBoxExtent(HalfSize);
	M_HitBox->SetRelativeLocation(FVector(0.f, 0.f, HalfSize.Z));
	if (GetIsValidRTSComponent())
	{
		FRTS_CollisionSetup::SetupArmorMeshCollision(M_HitBox, RTSComponent->GetOwningPlayer());
	}
	M_SpineHealthComponent->SetHealthBarHeight(HalfSize.Z * 2.f + HealthBarClearance);
}

void APDPlantedSpine::BeginPlay_SetupMeshes()
{
	using namespace PDAbilityPlantSpineActorStatics;
	if (not GetIsValidSpineMesh() || not GetIsValidNeedleMesh())
	{
		return;
	}
	M_SpineMesh->SetNumCustomDataFloats(NumPoseFloats);
	FTransform Place(FQuat::Identity, FVector::ZeroVector, FVector(MeshScale));
	if (UStaticMesh* const Spine = LoadOptional(SpineMeshAsset))
	{
		(void)M_SpineMesh->SetStaticMesh(Spine);
	}
	else
	{
		(void)M_SpineMesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, ConeMeshPath));
		// The cone has its middle at its origin.
		Place = FTransform(FQuat::Identity, FVector(0.f, 0.f, HalfSize.Z), HalfSize / ShapeRadiusCm);
	}
	(void)M_SpineMesh->AddInstance(Place);
	ShowPose();

	M_NeedleMesh->SetNumCustomDataFloats(NumPoseFloats);
	// Without the mesh the needles are not seen; they hit all the same.
	if (UStaticMesh* const Needle = LoadOptional(NeedleMeshAsset))
	{
		(void)M_NeedleMesh->SetStaticMesh(Needle);
	}
}

void APDPlantedSpine::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Destroyed without dying: it must not stay in the unit lists.
	const bool bIsListed = IsValid(M_SpineRTSComponent) && M_SpineRTSComponent->GetAddToGameState();
	if (bIsListed && IsUnitAlive() && EndPlayReason == EEndPlayReason::Destroyed)
	{
		M_SpineRTSComponent->DeregisterFromGameState();
	}
	Super::EndPlay(EndPlayReason);
}

void APDPlantedSpine::Wither()
{
	if (IsUnitAlive())
	{
		UnitDies(ERTSDeathType::Kinetic);
	}
}

void APDPlantedSpine::UnitDies(const ERTSDeathType DeathType)
{
	if (not IsUnitAlive() || FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetHostEvents::Enabled(GetWorld()))
	{
		FRTSNetDeathLook Look;
		Look.Flags = uint8(DeathType);
		FRTSNetEventNotes::NoteDeath(*this, Look);
	}
	SetUnitDying();
	OnUnitDies.Broadcast();
	if (GetIsValidRTSComponent())
	{
		RTSComponent->DeregisterFromGameState();
	}
	if (GetIsValidHealthComponent())
	{
		HealthComponent->MakeHealthBarInvisible();
	}
	// It sinks as scenery: nothing can hit it any more, and needles still in the air are gone.
	M_HitBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_Needles.Reset();
	ShowNeedles();
	M_WitherAge = 0.f;
	PlaySpineSound(DeathSound);
	SetLifeSpan(PDAbilityPlantSpineActorStatics::WitherSeconds);
}

void APDPlantedSpine::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	M_Age += DeltaTime;
	if (M_WitherAge >= 0.f)
	{
		M_WitherAge += DeltaTime;
		ShowPose();
		return;
	}
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		ShowPose();
		return;
	}
	if (M_Age >= PDAbilityPlantSpineActorStatics::LifeSeconds)
	{
		Wither();
		return;
	}
	UpdateVolley(DeltaTime);
	UpdateNeedles(DeltaTime);
	ShowPose();
}

// ---- Volleys ----

void APDPlantedSpine::UpdateVolley(const float DeltaTime)
{
	using namespace PDAbilityPlantSpineActorStatics;
	if (M_SinceAttack >= 0.f)
	{
		M_SinceAttack += DeltaTime;
		if (not bM_HasThrown && M_SinceAttack >= ThrowSeconds)
		{
			ThrowNeedles();
		}
		M_SinceAttack = M_SinceAttack >= AttackSeconds ? -1.f : M_SinceAttack;
	}
	M_SecondsToVolley -= DeltaTime;
	if (M_SecondsToVolley <= 0.f && M_SinceAttack < 0.f && M_Age >= ArmSeconds)
	{
		StartVolley();
	}
}

void APDPlantedSpine::StartVolley()
{
	using namespace PDAbilityPlantSpineActorStatics;
	M_Targets = FindTargets();
	if (M_Targets.IsEmpty())
	{
		M_SecondsToVolley = LookAgainSeconds;
		return;
	}
	M_SecondsToVolley = VolleySeconds;
	M_SinceAttack = 0.f;
	bM_HasThrown = false;
	const AActor* const First = M_Targets[0].Get();
	M_YawFrom = GetActorRotation().Yaw;
	M_YawTo = IsValid(First) ? (First->GetActorLocation() - GetActorLocation()).Rotation().Yaw : M_YawFrom;
}

TArray<TWeakObjectPtr<AActor>> APDPlantedSpine::FindTargets() const
{
	TArray<TWeakObjectPtr<AActor>> Found;
	const UGameUnitManager* const Units = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(Units) || not GetIsValidRTSComponent())
	{
		return Found;
	}
	TArray<FPDPlantedSpineCandidate> Candidates;
	TArray<AActor*> Actors;
	const FVector Place = GetActorLocation();
	const auto Consider = [this, &Candidates, &Actors, &Place](AActor& Unit, const bool bIsVehicle)
	{
		const float Distance = FVector::Dist2D(Place, Unit.GetActorLocation());
		if (Distance <= PDAbilityPlantSpineActorStatics::RangeCm && GetIsOpenShot(Unit))
		{
			Candidates.Add({Distance, bIsVehicle});
			Actors.Add(&Unit);
		}
	};
	const int32 OwnPlayer = RTSComponent->GetOwningPlayer();
	for (int32 Player = 1; Player <= RTSPlayers::MaxPlayers; ++Player)
	{
		if (not FRTSPlayers::AreHostile(OwnPlayer, Player))
		{
			continue;
		}
		for (ASquadUnit* const Soldier : Units->GetSquadUnitsOfPlayerView(uint8(Player)))
		{
			// One in a vehicle or a bunker is attached to it.
			if (IsValid(Soldier) && Soldier->IsUnitAlive() && Soldier->GetAttachParentActor() == nullptr)
			{
				Consider(*Soldier, false);
			}
		}
		for (ATankMaster* const Vehicle : Units->GetTanksOfPlayerView(uint8(Player)))
		{
			if (IsValid(Vehicle) && Vehicle->IsUnitAlive())
			{
				Consider(*Vehicle, true);
			}
		}
	}
	for (const int32 Index : ChooseTargets(Candidates))
	{
		Found.Add(Actors[Index]);
	}
	return Found;
}

bool APDPlantedSpine::GetIsOpenShot(const AActor& Target) const
{
	const UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return false;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PDPlantedSpineShot), false, this);
	Params.AddIgnoredActor(&Target);
	FHitResult Hit;
	return not World->LineTraceSingleByObjectType(Hit, GetNeedleStart(), GetAimPointOn(Target),
	                                              FCollisionObjectQueryParams(ECC_WorldStatic), Params);
}

FVector APDPlantedSpine::GetNeedleStart() const
{
	return GetActorLocation() + FVector(0.f, 0.f, PDAbilityPlantSpineActorStatics::NeedleStartHeightCm);
}

FVector APDPlantedSpine::GetAimPointOn(const AActor& Target)
{
	using namespace PDAbilityPlantSpineActorStatics;
	const float Height = Target.IsA<ATankMaster>() ? VehicleAimHeightCm : SoldierAimHeightCm;
	return Target.GetActorLocation() + FVector(0.f, 0.f, Height);
}

void APDPlantedSpine::ThrowNeedles()
{
	using namespace PDAbilityPlantSpineActorStatics;
	bM_HasThrown = true;
	const FVector Start = GetNeedleStart();
	for (const TWeakObjectPtr<AActor>& WeakTarget : M_Targets)
	{
		AActor* const Target = WeakTarget.Get();
		if (not IsValid(Target) || not Target->IsUnitAlive())
		{
			continue;
		}
		const FVector Aim = GetAimPointOn(*Target);
		const FVector Side = FRotationMatrix((Aim - Start).Rotation()).GetUnitAxis(EAxis::Y);
		for (int32 Number = 0; Number < NeedlesPerTarget; ++Number)
		{
			FNeedle& Needle = M_Needles.AddDefaulted_GetRef();
			Needle.Target = Target;
			Needle.Start = Start;
			Needle.End = Aim + Side * ((Number - (NeedlesPerTarget - 1) * 0.5f) * NeedleSpreadCm);
			Needle.FlightSeconds = FVector::Dist(Start, Needle.End) / NeedleCmPerSecond;
			Needle.Damage = Target->IsA<ATankMaster>() ? VehicleDamagePerNeedle : SoldierDamagePerNeedle;
		}
	}
	PlaySpineSound(ThrowSound);
}

void APDPlantedSpine::UpdateNeedles(const float DeltaTime)
{
	if (M_Needles.IsEmpty())
	{
		return;
	}
	for (int32 Index = M_Needles.Num() - 1; Index >= 0; --Index)
	{
		M_Needles[Index].Age += DeltaTime;
		if (M_Needles[Index].Age < M_Needles[Index].FlightSeconds)
		{
			continue;
		}
		const FNeedle Arrived = M_Needles[Index];
		M_Needles.RemoveAt(Index);
		HitWithNeedle(Arrived);
	}
	ShowNeedles();
}

void APDPlantedSpine::HitWithNeedle(const FNeedle& Needle)
{
	AActor* const Target = Needle.Target.Get();
	if (not IsValid(Target) || not Target->IsUnitAlive())
	{
		return;
	}
	Target->TakeDamage(Needle.Damage, FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic), nullptr, this);
}

// ---- Picture and sound ----

void APDPlantedSpine::ShowNeedles()
{
	if (not GetIsValidNeedleMesh() || M_NeedleMesh->GetStaticMesh() == nullptr)
	{
		return;
	}
	M_NeedleMesh->ClearInstances();
	for (const FNeedle& Needle : M_Needles)
	{
		const float Share = FMath::Clamp(Needle.Age / FMath::Max(Needle.FlightSeconds, UE_KINDA_SMALL_NUMBER), 0.f, 1.f);
		const FTransform Place((Needle.End - Needle.Start).Rotation(), FMath::Lerp(Needle.Start, Needle.End, Share));
		(void)M_NeedleMesh->AddInstance(Place, true);
	}
}

void APDPlantedSpine::ShowPose()
{
	using namespace PDAbilityPlantSpineActorStatics;
	if (not GetIsValidSpineMesh() || M_SpineMesh->GetInstanceCount() == 0)
	{
		return;
	}
	float Frame = GetPoseFrame(M_Age, M_SinceAttack);
	float Withered = 0.f;
	if (M_WitherAge >= 0.f)
	{
		Frame = FMath::Min(AttackEndFrame + M_WitherAge * FramesPerSecond, DeadFrame);
		Withered = FMath::Clamp(M_WitherAge / WitherSeconds, 0.f, 1.f);
	}
	else if (M_SinceAttack >= 0.f)
	{
		const float Turned = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(M_SinceAttack / TurnSeconds, 0.f, 1.f));
		SetActorRotation(FRotator(0.f, M_YawFrom + FMath::FindDeltaAngleDegrees(M_YawFrom, M_YawTo) * Turned, 0.f));
	}
	const float Pose[NumPoseFloats] = {Frame, Withered, 0.f, 0.f};
	(void)M_SpineMesh->SetCustomData(0, MakeArrayView(Pose, NumPoseFloats), true);
}

void APDPlantedSpine::PlaySpineSound(USoundBase* Sound) const
{
	if (not IsValid(Sound))
	{
		return;
	}
	UGameplayStatics::PlaySoundAtLocation(this, Sound, GetActorLocation(), FRotator::ZeroRotator, 1.f, 1.f, 0.f,
	                                      SoundAttenuationSettings);
}

void APDPlantedSpine::GetAimOffsetPoints(TArray<FVector>& OutLocalOffsets) const
{
	const float Height = PDAbilityPlantSpineActorStatics::HalfSize.Z * 2.f;
	for (const float Share : {0.2f, 0.4f, 0.6f, 0.8f})
	{
		OutLocalOffsets.Add(FVector(0.f, 0.f, Height * Share));
	}
}

bool APDPlantedSpine::GetIsValidSpineMesh() const
{
	if (IsValid(M_SpineMesh))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this, TEXT("M_SpineMesh"), TEXT("APDPlantedSpine::GetIsValidSpineMesh"), this);
	return false;
}

bool APDPlantedSpine::GetIsValidNeedleMesh() const
{
	if (IsValid(M_NeedleMesh))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this, TEXT("M_NeedleMesh"), TEXT("APDPlantedSpine::GetIsValidNeedleMesh"), this);
	return false;
}
