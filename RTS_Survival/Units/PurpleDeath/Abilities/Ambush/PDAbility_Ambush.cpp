// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbility_Ambush.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/CargoSquad/CargoSquad.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/RTSEngagementStance/RTSAggroBehaviour.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilitySubsystem.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDSquadLegsAnimInstance.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawlerSquad.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/AOE/FRTS_AOE.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace PDAbilityCrawlerAmbushStatics
{
	constexpr int32 CooldownSeconds = 20;
	// From the button to being hidden.
	constexpr float FoldSeconds = 1.5f;
	// From any Crawler. It runs 700 cm/s, so it is on its prey in under a second.
	constexpr float SpringRadiusCm = 650.f;
	// With no hostile this close, and no hurt, for CalmSeconds the pack folds again. It does not chase further.
	constexpr float CalmRadiusCm = 1200.f;
	// As long as a shot gives a unit away in a Spore Fog.
	constexpr float CalmSeconds = 4.f;

	constexpr float CheckEverySeconds = 0.25f;
	// Renewed at every check, so it has to last longer than the time between two.
	constexpr float HiddenForSeconds = 1.f;
	static_assert(CheckEverySeconds * 2.f < HiddenForSeconds);
	static_assert(SpringRadiusCm < CalmRadiusCm);

	// Less than this lost between two checks is no hit.
	constexpr float HurtHealth = 0.5f;
	constexpr float LungeSeconds = 0.6f;

	const TCHAR* const BoilMeshPath = TEXT("/Game/RTS_Survival/Units/PurpleDeath/Crawler/SM_PD_CrawlerBoil");
	const TCHAR* const BurstEffectPath = TEXT("/Game/RTS_Survival/Units/PurpleDeath/Crawler/NS_PD_CrawlerAmbushBurst");
	const TCHAR* const SpringSoundPath = TEXT("/Game/RTS_Survival/Units/PurpleDeath/Crawler/SC_PD_CrawlerAmbush");

	TArray<ASquadUnit*> GetLivingCrawlers(const APDCrawlerSquad& Squad)
	{
		TArray<ASquadUnit*> Living;
		for (ASquadUnit* const Crawler : Squad.GetSquadUnitsForNetRoster())
		{
			if (IsValid(Crawler) && Crawler->IsUnitAlive())
			{
				Living.Add(Crawler);
			}
		}
		return Living;
	}

	float GetTotalHealth(const TArray<ASquadUnit*>& Crawlers)
	{
		float Total = 0.f;
		for (const ASquadUnit* const Crawler : Crawlers)
		{
			if (const UHealthComponent* const Health = Crawler->FindComponentByClass<UHealthComponent>())
			{
				Total += Health->GetCurrentHealth();
			}
		}
		return Total;
	}

	bool GetIsCarried(const APDCrawlerSquad& Squad)
	{
		const UCargoSquad* const Cargo = Squad.FindComponentByClass<UCargoSquad>();
		return IsValid(Cargo) && Cargo->GetIsInsideCargo();
	}

	UPDSquadLegsAnimInstance* GetLegs(const ASquadUnit& Crawler)
	{
		const USkeletalMeshComponent* const Body = Crawler.GetMesh();
		return IsValid(Body) ? Cast<UPDSquadLegsAnimInstance>(Body->GetAnimInstance()) : nullptr;
	}

	/** @return The asset, or null without a warning when nobody has made it yet. */
	template <typename TAsset>
	TAsset* LoadIfThere(const TCHAR* const PackagePath)
	{
		return FPackageName::DoesPackageExist(PackagePath) ? LoadObject<TAsset>(nullptr, PackagePath) : nullptr;
	}
}

namespace
{
	const FPDAbilityRegistrar GRegisterPDCrawlerAmbush(
		[](const AActor& Actor) { return Actor.IsA<APDCrawlerSquad>() && not Actor.ActorHasTag(TEXT("PDHatched")); },
		[]() -> UClass* { return UPDAbility_CrawlerAmbush::StaticClass(); });
}

FText UPDAbility_CrawlerAmbush::GetDisplayName() const
{
	return NSLOCTEXT("PurpleDeath", "CrawlerAmbushName", "Ambush");
}

FText UPDAbility_CrawlerAmbush::GetDescription() const
{
	return NSLOCTEXT("PurpleDeath", "CrawlerAmbushText",
		"The pack folds up and lies hidden. It springs on an enemy that comes close and folds again when the "
		"fight is over. Press again or give another order to end it.");
}

int32 UPDAbility_CrawlerAmbush::GetCooldownSeconds() const
{
	return PDAbilityCrawlerAmbushStatics::CooldownSeconds;
}

bool UPDAbility_CrawlerAmbush::CanActivate(const FVector& Point, const AActor* Target) const
{
	APDCrawlerSquad* const Squad = GetSquad();
	return IsValid(Squad) && not Squad->GetIsInParachuteDrop()
		&& not PDAbilityCrawlerAmbushStatics::GetIsCarried(*Squad)
		&& Squad->GetActiveCommandID() != EAbilityID::IdPDMerge
		&& not PDAbilityCrawlerAmbushStatics::GetLivingCrawlers(*Squad).IsEmpty();
}

FPDCrawlerAmbushRules UPDAbility_CrawlerAmbush::GetRules()
{
	using namespace PDAbilityCrawlerAmbushStatics;
	return {SpringRadiusCm, CalmRadiusCm, FoldSeconds, CalmSeconds};
}

EPDCrawlerAmbushStep UPDAbility_CrawlerAmbush::DecideStep(const EPDCrawlerAmbushState State,
                                                          const FPDCrawlerAmbushSense& Sense,
                                                          const FPDCrawlerAmbushRules& Rules)
{
	if (Sense.bIsCarried || Sense.bHasOtherOrder)
	{
		return EPDCrawlerAmbushStep::End;
	}
	if (State == EPDCrawlerAmbushState::Sprung)
	{
		if (Sense.SecondsCalm >= Rules.CalmSeconds)
		{
			return EPDCrawlerAmbushStep::Fold;
		}
		// Once in the open it goes for everything that keeps it from being calm.
		return not Sense.bIsAttacking && Sense.NearestPreyCm <= Rules.CalmRadiusCm
			       ? EPDCrawlerAmbushStep::Attack
			       : EPDCrawlerAmbushStep::Stay;
	}
	if (Sense.NearestPreyCm <= Rules.SpringRadiusCm)
	{
		return EPDCrawlerAmbushStep::Attack;
	}
	if (Sense.bWasHurt)
	{
		return EPDCrawlerAmbushStep::Reveal;
	}
	return State == EPDCrawlerAmbushState::Folding && Sense.SecondsFolding >= Rules.FoldSeconds
		       ? EPDCrawlerAmbushStep::Hide
		       : EPDCrawlerAmbushStep::Stay;
}

bool UPDAbility_CrawlerAmbush::DoAbility(const FVector& Point, AActor* Target)
{
	APDCrawlerSquad* const Squad = GetSquad();
	const UWorld* const World = GetWorld();
	if (not IsValid(Squad) || World == nullptr)
	{
		return false;
	}
	LoadOptionalArt();
	// The stance first: a pack on hold neither hunts nor is sent off by its target search, also not when it goes idle.
	M_StanceBefore = Squad->GetEngagementStance();
	Squad->SetAggroStance(ERTSAggroBehaviour::Stance_HoldPosition);
	Squad->SetUnitToIdle();
	SetAbilityActive(true);

	const TArray<ASquadUnit*> Crawlers = PDAbilityCrawlerAmbushStatics::GetLivingCrawlers(*Squad);
	bM_IsHiding = false;
	M_OwnAttackTarget.Reset();
	M_SweepPrey.Reset();
	M_SweepPreyCm = TNumericLimits<float>::Max();
	M_LastHealth = PDAbilityCrawlerAmbushStatics::GetTotalHealth(Crawlers);
	M_LastDangerTime = World->GetTimeSeconds();
	FoldUp(Crawlers);

	constexpr bool bLoops = true;
	World->GetTimerManager().SetTimer(M_Timer, this, &UPDAbility_CrawlerAmbush::UpdateAmbush,
	                                  PDAbilityCrawlerAmbushStatics::CheckEverySeconds, bLoops);
	LookForPrey(Crawlers);
	return true;
}

void UPDAbility_CrawlerAmbush::OnDeactivated()
{
	UWorld* const World = GetWorld();
	if (World != nullptr)
	{
		World->GetTimerManager().ClearTimer(M_Timer);
	}
	++M_Sweep;
	M_SweepPrey.Reset();
	M_OwnAttackTarget.Reset();
	RemoveBoils();

	APDCrawlerSquad* const Squad = GetSquad();
	if (not IsValid(Squad))
	{
		return;
	}
	const TArray<ASquadUnit*> Crawlers = PDAbilityCrawlerAmbushStatics::GetLivingCrawlers(*Squad);
	RevealPack(*Squad, Crawlers);
	for (const ASquadUnit* const Crawler : Crawlers)
	{
		if (UPDSquadLegsAnimInstance* const Legs = PDAbilityCrawlerAmbushStatics::GetLegs(*Crawler))
		{
			Legs->SetBraced(false);
		}
	}
	// A stance somebody else set meanwhile stays.
	if (World != nullptr && not World->bIsTearingDown && not Squad->IsActorBeingDestroyed()
		&& M_StanceBefore != ERTSAggroBehaviour::Stance_None
		&& Squad->GetEngagementStance() == ERTSAggroBehaviour::Stance_HoldPosition)
	{
		Squad->SetAggroStance(M_StanceBefore);
	}
}

APDCrawlerSquad* UPDAbility_CrawlerAmbush::GetSquad() const
{
	return Cast<APDCrawlerSquad>(GetOwner());
}

void UPDAbility_CrawlerAmbush::UpdateAmbush()
{
	APDCrawlerSquad* const Squad = GetSquad();
	const UWorld* const World = GetWorld();
	const TArray<ASquadUnit*> Crawlers = IsValid(Squad)
		                                     ? PDAbilityCrawlerAmbushStatics::GetLivingCrawlers(*Squad)
		                                     : TArray<ASquadUnit*>();
	if (World == nullptr || Crawlers.IsEmpty())
	{
		StopAbility();
		return;
	}
	const double Now = World->GetTimeSeconds();
	const FPDCrawlerAmbushSense Sense = MakeSense(*Squad, Crawlers, Now);
	switch (DecideStep(M_State, Sense, GetRules()))
	{
	case EPDCrawlerAmbushStep::Hide:
		HidePack(Crawlers);
		break;
	case EPDCrawlerAmbushStep::Reveal:
		Spring(*Squad, Crawlers, nullptr);
		break;
	case EPDCrawlerAmbushStep::Attack:
		Spring(*Squad, Crawlers, M_SweepPrey.Get());
		break;
	case EPDCrawlerAmbushStep::Fold:
		// Also ends a chase of prey that got too far away.
		Squad->SetUnitToIdle();
		M_OwnAttackTarget.Reset();
		FoldUp(Crawlers);
		break;
	case EPDCrawlerAmbushStep::End:
		StopAbility();
		return;
	case EPDCrawlerAmbushStep::Stay:
		break;
	}
	if (M_State == EPDCrawlerAmbushState::Dormant)
	{
		RenewHiding(*Squad, Crawlers);
	}
	LookForPrey(Crawlers);
}

FPDCrawlerAmbushSense UPDAbility_CrawlerAmbush::MakeSense(APDCrawlerSquad& Squad,
                                                          const TArray<ASquadUnit*>& Crawlers, const double Now)
{
	FPDCrawlerAmbushSense Sense;
	AActor* const Prey = M_SweepPrey.Get();
	if (IsValid(Prey) && Prey->IsUnitAlive())
	{
		Sense.NearestPreyCm = M_SweepPreyCm;
	}
	const float Health = PDAbilityCrawlerAmbushStatics::GetTotalHealth(Crawlers);
	Sense.bWasHurt = Health < M_LastHealth - PDAbilityCrawlerAmbushStatics::HurtHealth;
	M_LastHealth = Health;
	if (Sense.bWasHurt || Sense.NearestPreyCm <= PDAbilityCrawlerAmbushStatics::CalmRadiusCm)
	{
		M_LastDangerTime = Now;
	}
	Sense.SecondsCalm = static_cast<float>(Now - M_LastDangerTime);
	Sense.SecondsFolding = static_cast<float>(Now - M_FoldStartTime);
	Sense.bIsCarried = PDAbilityCrawlerAmbushStatics::GetIsCarried(Squad);

	const EAbilityID Order = Squad.GetActiveCommandID();
	Sense.bIsAttacking = M_State == EPDCrawlerAmbushState::Sprung && Order == EAbilityID::IdAttack
		&& Squad.GetActiveCommandTargetActor() == M_OwnAttackTarget.Get();
	Sense.bHasOtherOrder = Order != EAbilityID::IdIdle && not Sense.bIsAttacking;
	return Sense;
}

void UPDAbility_CrawlerAmbush::LookForPrey(const TArray<ASquadUnit*>& Crawlers)
{
	++M_Sweep;
	M_SweepPrey.Reset();
	M_SweepPreyCm = TNumericLimits<float>::Max();
	AActor* const Owner = GetOwner();
	if (not IsValid(Owner) || Crawlers.IsEmpty())
	{
		return;
	}
	FVector Middle = FVector::ZeroVector;
	for (const ASquadUnit* const Crawler : Crawlers)
	{
		Middle += Crawler->GetActorLocation();
	}
	Middle /= static_cast<float>(Crawlers.Num());
	float SpreadCm = 0.f;
	for (const ASquadUnit* const Crawler : Crawlers)
	{
		SpreadCm = FMath::Max(SpreadCm, static_cast<float>(FVector::Dist2D(Crawler->GetActorLocation(), Middle)));
	}

	const TWeakObjectPtr<UPDAbility_CrawlerAmbush> WeakThis(this);
	const uint32 Sweep = M_Sweep;
	FRTS_AOE::ApplyToActorsAsync(Owner, Middle, PDAbilityCrawlerAmbushStatics::CalmRadiusCm + SpreadCm,
	                             FAoeInstigator::HostilesOf(GetOwnerPlayer()),
	                             [WeakThis, Sweep](AActor& Hostile)
	                             {
		                             if (WeakThis.IsValid() && WeakThis->M_Sweep == Sweep)
		                             {
			                             WeakThis->NoticeHostile(Hostile);
		                             }
	                             });
}

void UPDAbility_CrawlerAmbush::NoticeHostile(AActor& Hostile)
{
	// The search also returns things that can be destroyed, which do not come close by themselves.
	const APDCrawlerSquad* const Squad = GetSquad();
	if (not IsValid(Squad) || (not Hostile.IsA<ASquadUnit>() && not Hostile.IsA<ATankMaster>())
		|| not RTSFunctionLibrary::RTSIsVisibleTarget(&Hostile, GetOwnerPlayer()))
	{
		return;
	}
	for (const ASquadUnit* const Crawler : PDAbilityCrawlerAmbushStatics::GetLivingCrawlers(*Squad))
	{
		const float DistanceCm = static_cast<float>(
			FVector::Dist2D(Crawler->GetActorLocation(), Hostile.GetActorLocation()));
		if (DistanceCm < M_SweepPreyCm)
		{
			M_SweepPreyCm = DistanceCm;
			M_SweepPrey = &Hostile;
		}
	}
}

void UPDAbility_CrawlerAmbush::FoldUp(const TArray<ASquadUnit*>& Crawlers)
{
	const UWorld* const World = GetWorld();
	M_State = EPDCrawlerAmbushState::Folding;
	M_FoldStartTime = World != nullptr ? World->GetTimeSeconds() : 0.0;
	// The legs have no fold of their own yet; braced, the body sinks low between the claws.
	for (const ASquadUnit* const Crawler : Crawlers)
	{
		if (UPDSquadLegsAnimInstance* const Legs = PDAbilityCrawlerAmbushStatics::GetLegs(*Crawler))
		{
			Legs->SetBraced(true);
		}
	}
}

void UPDAbility_CrawlerAmbush::HidePack(const TArray<ASquadUnit*>& Crawlers)
{
	M_State = EPDCrawlerAmbushState::Dormant;
	bM_IsHiding = true;
	ShowBoils(Crawlers);
}

void UPDAbility_CrawlerAmbush::RenewHiding(APDCrawlerSquad& Squad, const TArray<ASquadUnit*>& Crawlers)
{
	const UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return;
	}
	const double Until = World->GetTimeSeconds() + PDAbilityCrawlerAmbushStatics::HiddenForSeconds;
	// The squad has a fog component of its own, with its own vision and minimap icon.
	if (UFowComp* const Fow = Squad.FindComponentByClass<UFowComp>())
	{
		Fow->SetHiddenFromHostilesUntil(Until);
	}
	for (const ASquadUnit* const Crawler : Crawlers)
	{
		if (UFowComp* const Fow = Crawler->FindComponentByClass<UFowComp>())
		{
			Fow->SetHiddenFromHostilesUntil(Until);
		}
	}
}

void UPDAbility_CrawlerAmbush::RevealPack(APDCrawlerSquad& Squad, const TArray<ASquadUnit*>& Crawlers)
{
	if (not bM_IsHiding)
	{
		return;
	}
	bM_IsHiding = false;
	constexpr double Now = 0.0;
	if (UFowComp* const Fow = Squad.FindComponentByClass<UFowComp>())
	{
		Fow->SetHiddenFromHostilesUntil(Now);
	}
	for (const ASquadUnit* const Crawler : Crawlers)
	{
		if (UFowComp* const Fow = Crawler->FindComponentByClass<UFowComp>())
		{
			Fow->SetHiddenFromHostilesUntil(Now);
		}
	}
}

void UPDAbility_CrawlerAmbush::Spring(APDCrawlerSquad& Squad, const TArray<ASquadUnit*>& Crawlers, AActor* Prey)
{
	const bool bBreaksCover = M_State != EPDCrawlerAmbushState::Sprung;
	M_State = EPDCrawlerAmbushState::Sprung;
	if (const UWorld* const World = GetWorld())
	{
		M_LastDangerTime = World->GetTimeSeconds();
	}
	if (bBreaksCover)
	{
		RevealPack(Squad, Crawlers);
		RemoveBoils();
		PlaySpringArt(Crawlers, Prey);
	}
	if (not IsValid(Prey))
	{
		return;
	}
	Squad.IssueAutonomousAttack(Prey);
	// Read back, as the command may name its target differently; this tells our attack from one the player gives.
	M_OwnAttackTarget = Squad.GetActiveCommandID() == EAbilityID::IdAttack
		                    ? Squad.GetActiveCommandTargetActor()
		                    : nullptr;
}

void UPDAbility_CrawlerAmbush::PlaySpringArt(const TArray<ASquadUnit*>& Crawlers, const AActor* Prey) const
{
	for (const ASquadUnit* const Crawler : Crawlers)
	{
		if (UPDSquadLegsAnimInstance* const Legs = PDAbilityCrawlerAmbushStatics::GetLegs(*Crawler))
		{
			Legs->SetBraced(false);
			if (IsValid(Prey))
			{
				Legs->PlayLunge(Prey->GetActorLocation(), PDAbilityCrawlerAmbushStatics::LungeSeconds);
			}
		}
		if (IsValid(M_BurstEffect))
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, M_BurstEffect, Crawler->GetActorLocation());
		}
	}
	if (IsValid(M_SpringSound) && not Crawlers.IsEmpty())
	{
		UGameplayStatics::PlaySoundAtLocation(this, M_SpringSound, Crawlers[0]->GetActorLocation());
	}
}

void UPDAbility_CrawlerAmbush::ShowBoils(const TArray<ASquadUnit*>& Crawlers)
{
	if (not IsValid(M_BoilMesh))
	{
		return;
	}
	for (ASquadUnit* const Crawler : Crawlers)
	{
		USkeletalMeshComponent* const Body = Crawler->GetMesh();
		if (not IsValid(Body))
		{
			continue;
		}
		UStaticMeshComponent* const Boil = NewObject<UStaticMeshComponent>(Crawler);
		Boil->SetStaticMesh(M_BoilMesh);
		Boil->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Boil->SetCanEverAffectNavigation(false);
		Boil->SetupAttachment(Crawler->GetRootComponent());
		// Where the mesh stands: at the feet.
		Boil->SetRelativeLocation(Body->GetRelativeLocation());
		Boil->RegisterComponent();
		Body->SetVisibility(false);
		M_Boils.Add({Body, Boil});
	}
}

void UPDAbility_CrawlerAmbush::RemoveBoils()
{
	for (const FBoil& Entry : M_Boils)
	{
		if (USkeletalMeshComponent* const Body = Entry.Body.Get())
		{
			Body->SetVisibility(true);
		}
		if (UStaticMeshComponent* const Boil = Entry.Boil.Get())
		{
			Boil->DestroyComponent();
		}
	}
	M_Boils.Reset();
}

void UPDAbility_CrawlerAmbush::LoadOptionalArt()
{
	using namespace PDAbilityCrawlerAmbushStatics;
	if (not IsValid(M_BoilMesh))
	{
		M_BoilMesh = LoadIfThere<UStaticMesh>(BoilMeshPath);
	}
	if (not IsValid(M_BurstEffect))
	{
		M_BurstEffect = LoadIfThere<UNiagaraSystem>(BurstEffectPath);
	}
	if (not IsValid(M_SpringSound))
	{
		M_SpringSound = LoadIfThere<USoundBase>(SpringSoundPath);
	}
}
