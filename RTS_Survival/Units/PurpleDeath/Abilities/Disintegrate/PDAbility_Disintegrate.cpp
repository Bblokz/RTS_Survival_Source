// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbility_Disintegrate.h"

#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UObject/SoftObjectPath.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilitySubsystem.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDSwarm.h"

namespace PDAbilityDisintegrateStatics
{
	// Balance.
	constexpr int32 MetalCost = 250;
	constexpr float DamageFeltPlated = 0.75f;
	// From the middle of the field, on top of its half width. Inside what the cloud can dive (EatRadiusCm + 150).
	constexpr float RangeCm = 450.f;
	constexpr float MaxFieldRadiusCm = 350.f;

	// The pouring over the field.
	constexpr float FeedSeconds = 2.f;
	constexpr float FeedCheckSeconds = 0.2f;
	// Flown further from the field than this it lets go: its bodies would trail behind.
	constexpr float FeedLeashCm = 1000.f;

	// UResourceComponent caps a harvest by its cut size times this; large enough that only the wanted amount counts.
	constexpr int32 AnyYield = 10000;

	// The plated cloud, over the numbers of M_PD_CloudRust: cold steel, little rust left, the bodies packed tighter
	// and calmer. No glow.
	const FLinearColor PlatedIron(0.23f, 0.235f, 0.25f);
	const FLinearColor PlatedOil(0.17f, 0.165f, 0.19f);
	const FLinearColor PlatedRust(0.11f, 0.085f, 0.075f);
	constexpr float PlatedSwell = 0.06f;
	constexpr float PlatedBuzzCm = 1.f;

	// Optional art; nothing happens while these are not there.
	const TCHAR* const IntakeEffectPath = TEXT(
		"/Game/RTS_Survival/Units/PurpleDeath/RustSwarm/NS_PD_Disintegrate.NS_PD_Disintegrate");
	const TCHAR* const IntakeSoundPath = TEXT(
		"/Game/RTS_Survival/Units/PurpleDeath/RustSwarm/S_PD_Disintegrate.S_PD_Disintegrate");

	template <typename AssetType>
	AssetType* LoadOptional(const TCHAR* Path)
	{
		const FSoftObjectPath Asset{FString(Path)};
		return FPackageName::DoesPackageExist(Asset.GetLongPackageName())
			       ? Cast<AssetType>(Asset.TryLoad())
			       : nullptr;
	}

	UResourceComponent* FindResource(const AActor* Actor)
	{
		return IsValid(Actor) ? Actor->FindComponentByClass<UResourceComponent>() : nullptr;
	}

	float FindFieldRadius(const AActor& Field)
	{
		FVector Origin;
		FVector Extent;
		Field.GetActorBounds(true, Origin, Extent);
		return FMath::Max(Extent.X, Extent.Y);
	}

	const FPDAbilityRegistrar GRegisterPDDisintegrate(
		[](const AActor& Actor) { return Actor.IsA<APDRustSwarm>(); },
		[]() -> UClass* { return UPDAbility_Disintegrate::StaticClass(); });
}

// ---- Rules ----

int32 PDAbilityDisintegrateRules::GetMetalCost()
{
	return PDAbilityDisintegrateStatics::MetalCost;
}

bool PDAbilityDisintegrateRules::GetCanConsume(const ERTSResourceType Type, const int32 AmountLeft,
                                               const bool bIsPlated)
{
	return not bIsPlated && Type == ERTSResourceType::Resource_Metal
		&& AmountLeft >= PDAbilityDisintegrateStatics::MetalCost;
}

int32 PDAbilityDisintegrateRules::TakeMetal(UResourceComponent& Resource)
{
	using namespace PDAbilityDisintegrateStatics;
	if (not GetCanConsume(Resource.GetResourceType(), Resource.GetTotalAmount(), false))
	{
		return 0;
	}
	return Resource.HarvestResource(MetalCost, AnyYield);
}

float PDAbilityDisintegrateRules::GetPlatedMultiplier(const float Before)
{
	return Before * PDAbilityDisintegrateStatics::DamageFeltPlated;
}

float PDAbilityDisintegrateRules::GetUnplatedMultiplier(const float Plated)
{
	return Plated / PDAbilityDisintegrateStatics::DamageFeltPlated;
}

float PDAbilityDisintegrateRules::GetRangeCm(const float FieldRadiusCm)
{
	using namespace PDAbilityDisintegrateStatics;
	return RangeCm + FMath::Clamp(FieldRadiusCm, 0.f, MaxFieldRadiusCm);
}

// ---- Behaviour ----

UPDAbilityDisintegrateBehaviour::UPDAbilityDisintegrateBehaviour()
{
	BehaviourLifeTime = EBehaviourLifeTime::Permanent;
	BehaviourStackRule = EBehaviourStackRule::Exclusive;
	BehaviourIcon = EBehaviourIcon::InCoverResistanceBoost;
	M_BuffType = EBuffDebuffType::Buff;
	M_TitleText = TEXT("Metal Plating");
	M_DisplayText = TEXT("Plated with torn metal: takes 25% less damage");
}

void UPDAbilityDisintegrateBehaviour::OnAdded(AActor* const BehaviourOwner)
{
	Super::OnAdded(BehaviourOwner);
	if (not IsValid(BehaviourOwner))
	{
		return;
	}
	if (UHealthComponent* const Health = BehaviourOwner->FindComponentByClass<UHealthComponent>(); IsValid(Health))
	{
		Health->SetDamageReductionMultiplier(
			PDAbilityDisintegrateRules::GetPlatedMultiplier(Health->GetDamageReductionMultiplier()));
		bM_IsReducingDamage = true;
	}
	ApplyLook(*BehaviourOwner);
}

void UPDAbilityDisintegrateBehaviour::OnRemoved(AActor* const BehaviourOwner)
{
	UHealthComponent* const Health = IsValid(BehaviourOwner)
		                                 ? BehaviourOwner->FindComponentByClass<UHealthComponent>()
		                                 : nullptr;
	if (bM_IsReducingDamage && IsValid(Health))
	{
		Health->SetDamageReductionMultiplier(
			PDAbilityDisintegrateRules::GetUnplatedMultiplier(Health->GetDamageReductionMultiplier()));
	}
	bM_IsReducingDamage = false;
	RemoveLook();
	Super::OnRemoved(BehaviourOwner);
}

void UPDAbilityDisintegrateBehaviour::NetCopy_Shown(AActor& Unit)
{
	ApplyLook(Unit);
}

void UPDAbilityDisintegrateBehaviour::NetCopy_Hidden()
{
	RemoveLook();
}

void UPDAbilityDisintegrateBehaviour::ApplyLook(const AActor& Unit)
{
	using namespace PDAbilityDisintegrateStatics;
	const APDCloud* const Cloud = Cast<APDCloud>(&Unit);
	const UPDCloudComponent* const Mesh = Cloud ? Cloud->GetCloud() : nullptr;
	if (not IsValid(Mesh) || not M_Skins.IsEmpty())
	{
		return;
	}
	// Only the instances the cloud already draws with; a machine that draws nothing has none.
	for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
	{
		UMaterialInstanceDynamic* const Skin = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(Slot));
		if (not IsValid(Skin))
		{
			continue;
		}
		FPlatedSkin Before;
		Before.Skin = Skin;
		Before.Iron = Skin->K2_GetVectorParameterValue(TEXT("IronColor"));
		Before.Oil = Skin->K2_GetVectorParameterValue(TEXT("OilColor"));
		Before.Rust = Skin->K2_GetVectorParameterValue(TEXT("RustColor"));
		Before.Swell = Skin->K2_GetScalarParameterValue(TEXT("Swell"));
		Before.Buzz = Skin->K2_GetScalarParameterValue(TEXT("BuzzCm"));
		M_Skins.Add(Before);

		Skin->SetVectorParameterValue(TEXT("IronColor"), PlatedIron);
		Skin->SetVectorParameterValue(TEXT("OilColor"), PlatedOil);
		Skin->SetVectorParameterValue(TEXT("RustColor"), PlatedRust);
		Skin->SetScalarParameterValue(TEXT("Swell"), PlatedSwell);
		Skin->SetScalarParameterValue(TEXT("BuzzCm"), PlatedBuzzCm);
	}
}

void UPDAbilityDisintegrateBehaviour::RemoveLook()
{
	for (const FPlatedSkin& Before : M_Skins)
	{
		UMaterialInstanceDynamic* const Skin = Before.Skin.Get();
		if (not IsValid(Skin))
		{
			continue;
		}
		Skin->SetVectorParameterValue(TEXT("IronColor"), Before.Iron);
		Skin->SetVectorParameterValue(TEXT("OilColor"), Before.Oil);
		Skin->SetVectorParameterValue(TEXT("RustColor"), Before.Rust);
		Skin->SetScalarParameterValue(TEXT("Swell"), Before.Swell);
		Skin->SetScalarParameterValue(TEXT("BuzzCm"), Before.Buzz);
	}
	M_Skins.Reset();
}

// ---- Ability ----

FText UPDAbility_Disintegrate::GetDisplayName() const
{
	return NSLOCTEXT("PDAbility", "DisintegrateName", "Disintegrate");
}

FText UPDAbility_Disintegrate::GetDescription() const
{
	if (GetIsPlated())
	{
		return NSLOCTEXT("PDAbility", "DisintegratePlated",
		                 "Already plated: this swarm takes 25% less damage for the rest of its life.");
	}
	return NSLOCTEXT("PDAbility", "DisintegrateDescription",
	                 "Target a metal field with at least 250 metal. The swarm tears out 250 and plates itself with it: "
	                 "25% less damage for the rest of its life.");
}

float UPDAbility_Disintegrate::GetRangeCm() const
{
	return PDAbilityDisintegrateRules::GetRangeCm(M_FieldRadiusCm);
}

bool UPDAbility_Disintegrate::GetIsPlated() const
{
	const AActor* const Owner = GetOwner();
	const UBehaviourComp* const Behaviours = IsValid(Owner) ? Owner->FindComponentByClass<UBehaviourComp>() : nullptr;
	return IsValid(Behaviours)
		&& Behaviours->GetBehaviourByClass(UPDAbilityDisintegrateBehaviour::StaticClass()) != nullptr;
}

bool UPDAbility_Disintegrate::CanActivate(const FVector& /*Point*/, const AActor* const Target) const
{
	using namespace PDAbilityDisintegrateStatics;
	const AActor* const Owner = GetOwner();
	const UResourceComponent* const Resource = FindResource(Target);
	if (not IsValid(Owner) || not IsValid(Resource) || not IsValid(Owner->FindComponentByClass<UBehaviourComp>()))
	{
		return false;
	}
	// A dead swarm thins out for a moment before it is removed.
	const UHealthComponent* const Health = Owner->FindComponentByClass<UHealthComponent>();
	if (not IsValid(Health) || Health->GetCurrentHealth() <= 0.f)
	{
		return false;
	}
	if (not PDAbilityDisintegrateRules::GetCanConsume(Resource->GetResourceType(), Resource->GetTotalAmount(),
	                                                  GetIsPlated()))
	{
		return false;
	}
	M_FieldRadiusCm = FindFieldRadius(*Target);
	return true;
}

bool UPDAbility_Disintegrate::DoAbility(const FVector& Point, AActor* const Target)
{
	using namespace PDAbilityDisintegrateStatics;
	if (not CanActivate(Point, Target))
	{
		return false;
	}
	UResourceComponent* const Resource = FindResource(Target);
	UBehaviourComp* const Behaviours = GetOwner()->FindComponentByClass<UBehaviourComp>();
	// Before the metal goes: an emptied field collapses and may remove itself.
	const FVector FieldPlace = Target->GetActorLocation();
	if (PDAbilityDisintegrateRules::TakeMetal(*Resource) <= 0)
	{
		return false;
	}
	Behaviours->AddBehaviour(UPDAbilityDisintegrateBehaviour::StaticClass());
	PlayIntakeEffects(FieldPlace);
	StartFeeding(FieldPlace);
	return true;
}

void UPDAbility_Disintegrate::StartFeeding(const FVector& Point)
{
	using namespace PDAbilityDisintegrateStatics;
	APDSwarm* const Swarm = Cast<APDSwarm>(GetOwner());
	UWorld* const World = GetWorld();
	if (not IsValid(Swarm) || not IsValid(World))
	{
		return;
	}
	M_FeedPoint = Point;
	M_FeedSecondsLeft = FeedSeconds;
	Swarm->SetFeedPoint(Point);
	SetAbilityActive(true);
	World->GetTimerManager().SetTimer(M_FeedTimer, this, &UPDAbility_Disintegrate::UpdateFeeding, FeedCheckSeconds,
	                                  true);
}

void UPDAbility_Disintegrate::UpdateFeeding()
{
	using namespace PDAbilityDisintegrateStatics;
	M_FeedSecondsLeft -= FeedCheckSeconds;
	const AActor* const Owner = GetOwner();
	if (M_FeedSecondsLeft <= 0.f || not IsValid(Owner)
		|| FVector::DistSquared2D(Owner->GetActorLocation(), M_FeedPoint) > FMath::Square(FeedLeashCm))
	{
		StopAbility();
	}
}

void UPDAbility_Disintegrate::OnDeactivated()
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_FeedTimer);
	}
	if (APDSwarm* const Swarm = Cast<APDSwarm>(GetOwner()); IsValid(Swarm))
	{
		Swarm->SetFeedPoint({});
	}
}

void UPDAbility_Disintegrate::PlayIntakeEffects(const FVector& FieldPlace) const
{
	using namespace PDAbilityDisintegrateStatics;
	const AActor* const Owner = GetOwner();
	if (UNiagaraSystem* const Effect = LoadOptional<UNiagaraSystem>(IntakeEffectPath); Effect && IsValid(Owner))
	{
		if (UNiagaraComponent* const Spawned = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Effect, FieldPlace))
		{
			// Where the flecks should fly to.
			Spawned->SetVariablePosition(TEXT("User.Target"), Owner->GetActorLocation());
		}
	}
	if (USoundBase* const Sound = LoadOptional<USoundBase>(IntakeSoundPath))
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, FieldPlace);
	}
}
