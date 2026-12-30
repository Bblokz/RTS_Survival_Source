// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbility_HatchPodParts.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDLandingMark.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

namespace PDAbilityHatchPodPartsStatics
{
	// The pack.
	constexpr int32 Crawlers = 2;
	constexpr float LifeSeconds = 25.f;
	// Shares of a normal Crawler (70 health, 26 sting damage). Its poison stays as it is.
	constexpr float HealthShare = 0.6f;
	constexpr float StingDamageShare = 0.6f;
	// The stings are set up by the soldiers themselves, a moment after the pack counts as loaded.
	constexpr float StingSetupSeconds = 0.5f;
	// Should a Crawler not die of withering, the pack is removed this long after.
	constexpr float RemoveAfterWitherSeconds = 10.f;
	const FName HatchedTag(TEXT("PDHatched"));

	// The flight.
	constexpr float FlightSpeedCms = 2500.f;
	constexpr float ShortestFlightSeconds = 1.5f;
	constexpr float LongestFlightSeconds = 3.5f;
	// Height of the arc as share of the distance, at least this much.
	constexpr float ApexShare = 0.45f;
	constexpr float LeastApexCm = 1200.f;
	constexpr float MarkRadiusCm = 350.f;

	const TCHAR* const PodMesh = TEXT("/Game/RTS_Survival/Units/PurpleDeath/MortarBloom/SM_PD_SporePod.SM_PD_SporePod");
	const TCHAR* const MarkMaterial =
		TEXT("/Game/RTS_Survival/Units/PurpleDeath/MortarBloom/MI_PD_PodMark.MI_PD_PodMark");
	// Not made yet; put the asset paths here. Empty plays nothing.
	const TCHAR* const HatchEffect = TEXT("");
	const TCHAR* const HatchSound = TEXT("");
}

APDHatchPod::APDHatchPod()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	M_Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Pod"));
	SetRootComponent(M_Mesh);
	M_Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_Mesh->SetGenerateOverlapEvents(false);
	M_Mesh->SetCanEverAffectNavigation(false);
}

float APDHatchPod::GetFlightSeconds(const float DistanceCm)
{
	using namespace PDAbilityHatchPodPartsStatics;
	return FMath::Clamp(DistanceCm / FlightSpeedCms, ShortestFlightSeconds, LongestFlightSeconds);
}

float APDHatchPod::GetApexCm(const float DistanceCm)
{
	using namespace PDAbilityHatchPodPartsStatics;
	return FMath::Max(DistanceCm * ApexShare, LeastApexCm);
}

FVector APDHatchPod::GetArcPlace(const FVector& From, const FVector& To, const float ApexCm, const float Alpha)
{
	const float Share = FMath::Clamp(Alpha, 0.f, 1.f);
	return FMath::Lerp(From, To, Share) + FVector::UpVector * (4.f * ApexCm * Share * (1.f - Share));
}

void APDHatchPod::Launch(const FVector& Landing, const uint8 Player, UClass* const PackClass)
{
	using namespace PDAbilityHatchPodPartsStatics;
	M_From = GetActorLocation();
	M_Landing = Landing;
	M_Player = Player;
	M_PackClass = PackClass;
	M_SecondsFlown = 0.f;
	const float Distance = FVector::Dist2D(M_From, M_Landing);
	M_ApexCm = GetApexCm(Distance);
	M_FlightSeconds = GetFlightSeconds(Distance);
	if (UStaticMesh* const Shape = LoadObject<UStaticMesh>(nullptr, PodMesh))
	{
		M_Mesh->SetStaticMesh(Shape);
	}
	if (UWorld* const World = GetWorld())
	{
		APDLandingMark::MarkPlace(*World, M_Landing, MarkRadiusCm, M_FlightSeconds,
		                          LoadObject<UMaterialInterface>(nullptr, MarkMaterial));
	}
	SetActorTickEnabled(true);
}

void APDHatchPod::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	M_SecondsFlown += DeltaSeconds;
	const float Alpha = M_SecondsFlown / M_FlightSeconds;
	const FVector Next = GetArcPlace(M_From, M_Landing, M_ApexCm, Alpha);
	const FVector Step = Next - GetActorLocation();
	if (not Step.IsNearlyZero())
	{
		SetActorLocationAndRotation(Next, Step.Rotation());
	}
	if (Alpha >= 1.f)
	{
		Hatch();
	}
}

void APDHatchPod::Hatch()
{
	SetActorTickEnabled(false);
	PlayHatchEffects();
	SpawnPack();
	Destroy();
}

void APDHatchPod::PlayHatchEffects() const
{
	using namespace PDAbilityHatchPodPartsStatics;
	if (UNiagaraSystem* const Burst = Cast<UNiagaraSystem>(FSoftObjectPath(HatchEffect).TryLoad()))
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Burst, M_Landing);
	}
	if (USoundBase* const Splat = Cast<USoundBase>(FSoftObjectPath(HatchSound).TryLoad()))
	{
		UGameplayStatics::PlaySoundAtLocation(this, Splat, M_Landing);
	}
}

void APDHatchPod::SpawnPack()
{
	using namespace PDAbilityHatchPodPartsStatics;
	UWorld* const World = GetWorld();
	if (not IsValid(World) || not IsValid(M_PackClass))
	{
		return;
	}
	const FTransform Spawn(FRotator(0.f, (M_Landing - M_From).Rotation().Yaw, 0.f), M_Landing);
	// Spawned here and by nobody who calls PDMerge::Core::MarkPermanentSpawn: these two can never be merged.
	AActor* const Spawned = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*World, M_PackClass, Spawn, M_Player, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn,
		[](AActor& Actor)
		{
			Actor.Tags.AddUnique(PDAbilityHatchPodPartsStatics::HatchedTag);
			if (ASquadController* const Pack = Cast<ASquadController>(&Actor))
			{
				Pack->KeepFirstSquadUnitClasses(PDAbilityHatchPodPartsStatics::Crawlers);
				Pack->SetLossGoesUnannounced();
			}
		});
	ASquadController* const Pack = Cast<ASquadController>(Spawned);
	if (not IsValid(Pack))
	{
		RTSFunctionLibrary::ReportError(TEXT("The hatch pod could not spawn its Crawlers."));
		return;
	}
	UPDHatchedPackComponent* const Clock = NewObject<UPDHatchedPackComponent>(Pack);
	Clock->RegisterComponent();
	Clock->Start();
}

float UPDHatchedPackComponent::GetLifeSeconds()
{
	return PDAbilityHatchPodPartsStatics::LifeSeconds;
}

float UPDHatchedPackComponent::GetWeakHealth(const float NormalHealth)
{
	return NormalHealth * PDAbilityHatchPodPartsStatics::HealthShare;
}

float UPDHatchedPackComponent::GetWeakStingDamage(const float NormalDamage)
{
	return NormalDamage * PDAbilityHatchPodPartsStatics::StingDamageShare;
}

ASquadController* UPDHatchedPackComponent::GetPack() const
{
	return Cast<ASquadController>(GetOwner());
}

void UPDHatchedPackComponent::Start()
{
	ASquadController* const Pack = GetPack();
	const UWorld* const World = GetWorld();
	if (not IsValid(Pack) || not IsValid(World))
	{
		return;
	}
	World->GetTimerManager().SetTimer(M_LifeTimer, this, &UPDHatchedPackComponent::Wither, GetLifeSeconds(), false);
	// The soldiers load in the background, unless their class is in memory already.
	if (Pack->GetIsSquadFullyLoadedAndInitialized())
	{
		OnPackLoaded(Pack);
		return;
	}
	Pack->OnSquadFullyLoaded.AddUObject(this, &UPDHatchedPackComponent::OnPackLoaded);
}

void UPDHatchedPackComponent::OnPackLoaded(ASquadController* const Pack)
{
	if (not IsValid(Pack))
	{
		return;
	}
	for (ASquadUnit* const Crawler : Pack->GetSquadUnitsChecked())
	{
		if (UHealthComponent* const Health =
			IsValid(Crawler) ? Crawler->FindComponentByClass<UHealthComponent>() : nullptr)
		{
			Health->SetMaxHealth(GetWeakHealth(Health->GetMaxHealth()));
		}
	}
	// A pack that withers is not worth a trip to a reinforcement point.
	if (Pack->HasAbility(EAbilityID::IdReinforceSquad))
	{
		Pack->RemoveAbility(EAbilityID::IdReinforceSquad);
	}
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().SetTimer(M_StingTimer, this, &UPDHatchedPackComponent::WeakenStings,
		                                  PDAbilityHatchPodPartsStatics::StingSetupSeconds, false);
	}
}

void UPDHatchedPackComponent::WeakenStings()
{
	ASquadController* const Pack = GetPack();
	if (not IsValid(Pack))
	{
		return;
	}
	for (ASquadUnit* const Crawler : Pack->GetSquadUnitsChecked())
	{
		AInfantryWeaponMaster* const Sting = IsValid(Crawler) ? Crawler->GetInfantryWeapon() : nullptr;
		if (not IsValid(Sting))
		{
			continue;
		}
		for (UWeaponState* const Weapon : Sting->GetWeapons())
		{
			if (not IsValid(Weapon))
			{
				continue;
			}
			const float Normal = Weapon->GetRawWeaponData().BaseDamage;
			FBehaviourWeaponAttributes Weaker;
			Weaker.Damage = GetWeakStingDamage(Normal) - Normal;
			Weapon->Upgrade(Weaker);
		}
	}
}

void UPDHatchedPackComponent::Wither()
{
	ASquadController* const Pack = GetPack();
	if (not IsValid(Pack))
	{
		return;
	}
	const TArray<ASquadUnit*> Crawlers = Pack->GetIsSquadFullyLoadedAndInitialized()
		                                     ? Pack->GetSquadUnitsChecked()
		                                     : TArray<ASquadUnit*>();
	if (Crawlers.IsEmpty())
	{
		Pack->Destroy();
		return;
	}
	Pack->SetLifeSpan(PDAbilityHatchPodPartsStatics::RemoveAfterWitherSeconds);
	// The last death removes the pack and this component with it; nothing may follow this loop.
	for (ASquadUnit* const Crawler : Crawlers)
	{
		if (IsValid(Crawler) && Crawler->IsUnitAlive())
		{
			Crawler->TakeFatalDamage();
		}
	}
}
