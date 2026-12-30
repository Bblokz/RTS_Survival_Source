// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbility_RootIn.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInComponent.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilitySubsystem.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDHuskGrowthComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnits.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"

namespace PDAbilityRootInStatics
{
	// The roots take as long to go in as to come out; a tank caught rooted cannot simply drive off.
	constexpr float RootSeconds = 2.f;
	constexpr float UnrootSeconds = 2.f;
	// Counts from the moment the roots go down; pulling loose is never held back by it.
	constexpr int32 CooldownSeconds = 8;
	// Full health in a bit over a minute. A repair squad of four mends 30 health a second, a T-34/85 gets about 13.
	constexpr float HealShareOfMaxHealthPerSecond = 0.015f;
	constexpr float HealStepSeconds = 0.5f;
	// Where the roots grip when the hull growth has no tail: behind the hull.
	const FVector AnchorWithoutGrowth(-400.f, 0.f, 0.f);
	// The name UPDHuskGrowthComponent gives the growth on the hull.
	const FName HullGrowthName(TEXT("HuskHullGrowth"));

	const EAbilityID HeldBackOrders[] = {
		EAbilityID::IdMove, EAbilityID::IdReverseMove, EAbilityID::IdRotateTowards, EAbilityID::IdDigIn
	};

	const FPDAbilityRegistrar GRegisterPDRootIn(
		[](const AActor& Actor) { return Actor.FindComponentByClass<UPDHuskGrowthComponent>() != nullptr; },
		[]() -> UClass* { return UPDAbility_RootIn::StaticClass(); });
}

FText UPDAbility_RootIn::GetDisplayName() const
{
	return NSLOCTEXT("PDAbility", "RootInName", "Root In");
}

FText UPDAbility_RootIn::GetDescription() const
{
	return NSLOCTEXT("PDAbility", "RootInDescription",
	                 "Its trailing roots anchor. It cannot move, but its turret keeps firing and it heals while it "
	                 "stands on the growth. Press again to pull loose.");
}

int32 UPDAbility_RootIn::GetCooldownSeconds() const
{
	return PDAbilityRootInStatics::CooldownSeconds;
}

float UPDAbility_RootIn::GetHealPerStep(const float MaxHealth)
{
	using namespace PDAbilityRootInStatics;
	return FMath::Max(0.f, MaxHealth) * HealShareOfMaxHealthPerSecond * HealStepSeconds;
}

bool UPDAbility_RootIn::GetDoesHeal(const EPDRootInPhase Phase, const bool bStandsOnGrowth)
{
	return Phase == EPDRootInPhase::Rooted && bStandsOnGrowth;
}

TConstArrayView<EAbilityID> UPDAbility_RootIn::GetHeldBackOrders()
{
	return MakeArrayView(PDAbilityRootInStatics::HeldBackOrders);
}

void UPDAbility_RootIn::BeginPlay()
{
	Super::BeginPlay();
	ATrackedTankMaster* const Tank = GetTank();
	if (not IsValid(Tank))
	{
		return;
	}
	// The growth leaves the hull when the wreck appears; the roots go with it.
	Tank->AddWreckSpawnedHook([WeakThis = TWeakObjectPtr<UPDAbility_RootIn>(this)](AActor* /*Wreck*/)
	{
		if (WeakThis.IsValid())
		{
			WeakThis->Abort();
		}
	});
}

void UPDAbility_RootIn::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Before Super, which would end the toggle the slow way.
	Abort();
	Super::EndPlay(EndPlayReason);
}

ATrackedTankMaster* UPDAbility_RootIn::GetTank() const
{
	return Cast<ATrackedTankMaster>(GetOwner());
}

bool UPDAbility_RootIn::CanActivate(const FVector& Point, const AActor* Target) const
{
	ATrackedTankMaster* const Tank = GetTank();
	ICommands* const Commands = GetOwnerCommands();
	if (M_Phase != EPDRootInPhase::Free || not IsValid(Tank) || Commands == nullptr || not Tank->IsUnitAlive())
	{
		return false;
	}
	// Carried by something: there is no ground to grip.
	if (Tank->GetAttachParentActor() != nullptr)
	{
		return false;
	}
	const UDigInComponent* const DigIn = Tank->GetDigInComponent();
	if (IsValid(DigIn) && DigIn->GetIsDiggingInOrDugIn())
	{
		return false;
	}
	// A tank that cannot be ordered to drive (stunned, held by something else) cannot root either.
	return Commands->HasAbility(EAbilityID::IdMove);
}

bool UPDAbility_RootIn::DoAbility(const FVector& Point, AActor* Target)
{
	ATrackedTankMaster* const Tank = GetTank();
	ICommands* const Commands = GetOwnerCommands();
	UCommandData* const Data = Commands != nullptr ? Commands->GetIsValidCommandData() : nullptr;
	UWorld* const World = GetWorld();
	if (not IsValid(Tank) || not IsValid(Data) || not IsValid(World) || M_Phase != EPDRootInPhase::Free)
	{
		return false;
	}
	// Ends a drive and drops queued orders, as digging in does; the turrets pick their own targets again.
	Commands->SetUnitToIdle();
	M_HeldBackOrders = Data->BeginAbilitySuppression(this, GetHeldBackOrders());
	if (not M_HeldBackOrders.IsValid())
	{
		return false;
	}
	Data->UpdateActionUI();
	Tank->SetHullHeldByAbility(true);

	M_Phase = EPDRootInPhase::Rooting;
	SetAbilityActive(true);
	World->GetTimerManager().SetTimer(M_PhaseTimer, this, &UPDAbility_RootIn::FinishRooting,
	                                  PDAbilityRootInStatics::RootSeconds, false);
	ShowRoots();
	PlayAtAnchor(RootSound);
	return true;
}

void UPDAbility_RootIn::FinishRooting()
{
	UWorld* const World = GetWorld();
	ATrackedTankMaster* const Tank = GetTank();
	if (not IsValid(World) || not IsValid(Tank) || not Tank->IsUnitAlive())
	{
		Abort();
		return;
	}
	M_Phase = EPDRootInPhase::Rooted;
	World->GetTimerManager().SetTimer(M_HealTimer, this, &UPDAbility_RootIn::HealStep,
	                                  PDAbilityRootInStatics::HealStepSeconds, true);
}

void UPDAbility_RootIn::HealStep()
{
	ATrackedTankMaster* const Tank = GetTank();
	if (not IsValid(Tank) || not Tank->IsUnitAlive())
	{
		Abort();
		return;
	}
	UHealthComponent* const Health = Tank->FindComponentByClass<UHealthComponent>();
	// Damage to repair counts broken modules too; healing mends those of a tank as well.
	if (not IsValid(Health) || not Health->GetHasDamageToRepair()
		|| not GetDoesHeal(M_Phase, PDUnits::GetStandsOnGrowth(*Tank)))
	{
		return;
	}
	Health->Heal(GetHealPerStep(Health->GetMaxHealth()));
}

void UPDAbility_RootIn::OnDeactivated()
{
	UWorld* const World = GetWorld();
	ATrackedTankMaster* const Tank = GetTank();
	if (not IsValid(World) || not IsValid(Tank) || not Tank->IsUnitAlive())
	{
		Release();
		return;
	}
	World->GetTimerManager().ClearTimer(M_HealTimer);
	M_Phase = EPDRootInPhase::Unrooting;
	// Replaces the rooting timer when the button is pressed again before the roots are in.
	World->GetTimerManager().SetTimer(M_PhaseTimer, this, &UPDAbility_RootIn::Release,
	                                  PDAbilityRootInStatics::UnrootSeconds, false);
	PlayAtAnchor(UnrootSound);
}

void UPDAbility_RootIn::Abort()
{
	// Cleared first, so no time to pull loose starts.
	SetAbilityActive(false);
	Release();
}

void UPDAbility_RootIn::Release()
{
	if (M_Phase == EPDRootInPhase::Free)
	{
		return;
	}
	M_Phase = EPDRootInPhase::Free;
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_PhaseTimer);
		World->GetTimerManager().ClearTimer(M_HealTimer);
	}
	RemoveRoots();
	ATrackedTankMaster* const Tank = GetTank();
	if (not IsValid(Tank))
	{
		return;
	}
	Tank->SetHullHeldByAbility(false);
	ICommands* const Commands = GetOwnerCommands();
	UCommandData* const Data = Commands != nullptr ? Commands->GetIsValidCommandData() : nullptr;
	if (IsValid(Data))
	{
		Data->EndAbilitySuppression(M_HeldBackOrders);
		Data->UpdateActionUI();
	}
}

FVector UPDAbility_RootIn::GetAnchorLocation() const
{
	const AActor* const Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return FVector::ZeroVector;
	}
	for (const USkeletalMeshComponent* const Mesh : TInlineComponentArray<USkeletalMeshComponent*>(Owner))
	{
		if (Mesh->GetFName() == PDAbilityRootInStatics::HullGrowthName && Mesh->DoesSocketExist(AnchorSocket))
		{
			return Mesh->GetSocketLocation(AnchorSocket);
		}
	}
	return Owner->GetActorTransform().TransformPosition(PDAbilityRootInStatics::AnchorWithoutGrowth);
}

void UPDAbility_RootIn::ShowRoots()
{
	AActor* const Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return;
	}
	const FVector Anchor = GetAnchorLocation();
	const FRotator Facing(0.f, Owner->GetActorRotation().Yaw, 0.f);
	if (UNiagaraSystem* const Burst = RootsBurst.LoadSynchronous())
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Burst, Anchor, Facing);
	}
	UStaticMesh* const Mesh = RootsMesh.LoadSynchronous();
	if (not IsValid(Mesh) || IsValid(M_Roots) || not IsValid(Owner->GetRootComponent()))
	{
		return;
	}
	M_Roots = NewObject<UStaticMeshComponent>(Owner);
	M_Roots->SetupAttachment(Owner->GetRootComponent());
	M_Roots->SetStaticMesh(Mesh);
	M_Roots->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_Roots->SetGenerateOverlapEvents(false);
	M_Roots->SetCanEverAffectNavigation(false);
	M_Roots->RegisterComponent();
	// The hull does not move while they are there, so they stay where they grip.
	M_Roots->SetWorldLocationAndRotation(Anchor, Facing);
}

void UPDAbility_RootIn::RemoveRoots()
{
	if (not IsValid(M_Roots))
	{
		return;
	}
	const UWorld* const World = GetWorld();
	if (IsValid(World) && not World->bIsTearingDown)
	{
		if (UNiagaraSystem* const Burst = RootsBurst.LoadSynchronous())
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Burst, M_Roots->GetComponentLocation(),
			                                               M_Roots->GetComponentRotation());
		}
	}
	M_Roots->DestroyComponent();
	M_Roots = nullptr;
}

void UPDAbility_RootIn::PlayAtAnchor(const TSoftObjectPtr<USoundBase>& Sound) const
{
	if (USoundBase* const Loaded = Sound.LoadSynchronous())
	{
		UGameplayStatics::PlaySoundAtLocation(this, Loaded, GetAnchorLocation());
	}
}
