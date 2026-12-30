// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbility_Replicate.h"

#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "NavigationSystem.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/MasterObjects/HealthBase/HPActorObjectsMaster.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilitySpawn.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilitySubsystem.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCloudComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDSwarm.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

namespace PDAbilityReplicateStatics
{
	// ---- Charge: a squad of six Jäger fills it, or two tanks. ----
	constexpr int32 ChargeNeeded = 6;
	constexpr int32 SoldierCharge = 1;
	constexpr int32 VehicleCharge = 4;
	constexpr int32 StructureCharge = 2;
	// The charge is the real gate; this only stops a double press.
	constexpr int32 CooldownSeconds = 1;

	// ---- The copy, as shares of a Purple Swarm (PDUnitNumbers::PurpleSwarm). ----
	constexpr float CopyLifeSeconds = 20.f;
	constexpr float CopyHealthShare = 0.35f;
	// Of 22 damage a second to each soldier, and of 4 and 5 to vehicles and buildings.
	constexpr float CopyDamageShare = 0.5f;
	// Of the 380 cm in which it eats.
	constexpr float CopyReachShare = 0.6f;
	// How many of the bodies of the cloud it shows.
	constexpr float CopyBodyShare = 0.45f;
	// Actor scale: the ball that weapons aim at.
	constexpr float CopyScale = 0.6f;

	// Where it splits off, to the side of its parent.
	constexpr float SplitSideCm = 450.f;
	const FVector SplitNavExtent(150.0, 150.0, 1000.0);
	// The life span of the engine is only the backstop: by then the copy has thinned out and is gone.
	constexpr float DissolveMarginSeconds = 5.f;

	const TCHAR* const SplitEffectPath =
		TEXT("/Game/RTS_Survival/Units/PurpleDeath/Abilities/Replicate/NS_PD_Replicate_Split.NS_PD_Replicate_Split");
	const TCHAR* const SplitSoundPath =
		TEXT("/Game/RTS_Survival/Units/PurpleDeath/Abilities/Replicate/SW_PD_Replicate_Split.SW_PD_Replicate_Split");

	/** @return The asset, or null without a word in the log when it has not been made yet. */
	template <typename AssetType>
	AssetType* LoadIfThere(const TSoftObjectPtr<AssetType>& Asset)
	{
		if (Asset.IsNull() || not FPackageName::DoesPackageExist(Asset.GetLongPackageName()))
		{
			return nullptr;
		}
		return Asset.LoadSynchronous();
	}

	const FPDAbilityRegistrar GRegisterPDReplicate(
		[](const AActor& Actor) { return Actor.IsA<APDPurpleSwarm>() && not UPDAbility_Replicate::GetIsCopy(Actor); },
		[]() -> UClass* { return UPDAbility_Replicate::StaticClass(); });
}

UPDAbility_Replicate::UPDAbility_Replicate()
{
	using namespace PDAbilityReplicateStatics;
	M_SplitEffect = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(SplitEffectPath));
	M_SplitSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(SplitSoundPath));
}

FText UPDAbility_Replicate::GetDisplayName() const
{
	return NSLOCTEXT("PDAbilityReplicate", "Name", "Replicate");
}

FText UPDAbility_Replicate::GetDescription() const
{
	FFormatNamedArguments Arguments;
	Arguments.Add(TEXT("Seconds"), FMath::RoundToInt(PDAbilityReplicateStatics::CopyLifeSeconds));
	Arguments.Add(TEXT("Charge"), M_Charge);
	Arguments.Add(TEXT("Full"), GetChargeNeeded());
	return FText::Format(NSLOCTEXT("PDAbilityReplicate", "Description",
	                               "Kills charge the swarm. When full, it splits off a small swarm that lives for "
	                               "{Seconds} seconds. Charge: {Charge} / {Full}."), Arguments);
}

int32 UPDAbility_Replicate::GetCooldownSeconds() const
{
	return PDAbilityReplicateStatics::CooldownSeconds;
}

bool UPDAbility_Replicate::CanActivate(const FVector& /*Point*/, const AActor* /*Target*/) const
{
	AActor* const Owner = GetOwner();
	return IsValid(Owner) && Owner->IsUnitAlive() && GetIsFull(M_Charge);
}

int32 UPDAbility_Replicate::GetChargeNeeded()
{
	return PDAbilityReplicateStatics::ChargeNeeded;
}

int32 UPDAbility_Replicate::AddCharge(const int32 Charge, const EPDReplicateVictim Victim)
{
	using namespace PDAbilityReplicateStatics;
	int32 Gain = 0;
	switch (Victim)
	{
	case EPDReplicateVictim::Soldier:
		Gain = SoldierCharge;
		break;
	case EPDReplicateVictim::Vehicle:
		Gain = VehicleCharge;
		break;
	case EPDReplicateVictim::Structure:
		Gain = StructureCharge;
		break;
	case EPDReplicateVictim::Nothing:
		break;
	}
	return FMath::Min(Charge + Gain, ChargeNeeded);
}

bool UPDAbility_Replicate::GetIsFull(const int32 Charge)
{
	return Charge >= PDAbilityReplicateStatics::ChargeNeeded;
}

EPDReplicateVictim UPDAbility_Replicate::GetVictimKind(const AActor& Victim)
{
	if (Victim.IsA<ASquadUnit>())
	{
		return EPDReplicateVictim::Soldier;
	}
	if (Victim.IsA<ATankMaster>())
	{
		return EPDReplicateVictim::Vehicle;
	}
	return Victim.IsA<AHPActorObjectsMaster>() ? EPDReplicateVictim::Structure : EPDReplicateVictim::Nothing;
}

bool UPDAbility_Replicate::GetIsCopy(const AActor& Actor)
{
	return GetIsCopyFrom(Actor.GetLifeSpan(), Actor.ActorHasTag(GetCopyTag()));
}

bool UPDAbility_Replicate::GetIsCopyFrom(const float LifeSpanLeft, const bool bHasCopyTag)
{
	// A unit with a life span is one that an ability brought up, whichever ability that was.
	return bHasCopyTag || LifeSpanLeft > 0.f;
}

FName UPDAbility_Replicate::GetCopyTag()
{
	return FName(TEXT("PDSmallSwarm"));
}

void UPDAbility_Replicate::BeginPlay()
{
	Super::BeginPlay();
	if (APDSwarm* const Swarm = Cast<APDSwarm>(GetOwner()))
	{
		M_KillHandle = Swarm->OnBiteKilled.AddUObject(this, &UPDAbility_Replicate::OnBiteKilled);
	}
}

void UPDAbility_Replicate::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (APDSwarm* const Swarm = Cast<APDSwarm>(GetOwner()))
	{
		Swarm->OnBiteKilled.Remove(M_KillHandle);
	}
	M_KillHandle.Reset();
	Super::EndPlay(EndPlayReason);
}

void UPDAbility_Replicate::OnBiteKilled(const AActor& Victim, const int32 VictimPlayer, const float VictimLifeSpan)
{
	// Its splash also reaches destructible things of its own side; those feed nothing.
	if (VictimPlayer <= 0 || not FRTSPlayers::AreHostile(GetOwnerPlayer(), VictimPlayer))
	{
		return;
	}
	// Another copy costs nothing, so nobody may feed on it.
	if (GetIsCopyFrom(VictimLifeSpan, Victim.ActorHasTag(GetCopyTag())))
	{
		return;
	}
	M_Charge = AddCharge(M_Charge, GetVictimKind(Victim));
}

bool UPDAbility_Replicate::DoAbility(const FVector& /*Point*/, AActor* /*Target*/)
{
	using namespace PDAbilityReplicateStatics;
	APDSwarm* const Parent = Cast<APDSwarm>(GetOwner());
	if (not IsValid(Parent))
	{
		return false;
	}
	const FVector Place = FindSplitPlace(*Parent);
	AActor* const Spawned = PDAbilitySpawn::SpawnShortLived(*Parent, Parent->GetClass(), Place, CopyScale,
	                                                        CopyLifeSeconds + DissolveMarginSeconds);
	APDSwarm* const Copy = Cast<APDSwarm>(Spawned);
	if (not IsValid(Copy))
	{
		if (IsValid(Spawned))
		{
			Spawned->Destroy();
		}
		return false;
	}
	WeakenCopy(*Copy);
	DissolveLater(*Copy);
	M_Charge = 0;
	PlaySplit(Place);
	return true;
}

FVector UPDAbility_Replicate::FindSplitPlace(const APDSwarm& Parent) const
{
	using namespace PDAbilityReplicateStatics;
	const APawn& Pawn = Parent;
	const FVector Place = Parent.GetActorLocation();
	UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (not IsValid(Navigation))
	{
		return Place;
	}
	for (const float Side : {1.f, -1.f})
	{
		const FVector Beside = Place + Parent.GetActorRightVector() * (Side * SplitSideCm);
		FNavLocation Found;
		if (Navigation->ProjectPointToNavigation(Beside, Found, SplitNavExtent, &Pawn.GetNavAgentPropertiesRef()))
		{
			// It floats, so it keeps the height of its parent.
			return FVector(Found.Location.X, Found.Location.Y, Place.Z);
		}
	}
	return Place;
}

void UPDAbility_Replicate::WeakenCopy(APDSwarm& Copy) const
{
	using namespace PDAbilityReplicateStatics;
	// The ability subsystem looks a moment after the spawn, so the tag is in time.
	Copy.Tags.AddUnique(GetCopyTag());
	Copy.SetBiteShare(CopyDamageShare);
	Copy.SetBiteReachShare(CopyReachShare);
	if (UPDCloudComponent* const Cloud = Copy.GetCloud())
	{
		// The cloud ignores the scale of its actor.
		Cloud->SetBodyShare(CopyBodyShare);
	}
	if (UHealthComponent* const Health = Copy.FindComponentByClass<UHealthComponent>())
	{
		Health->SetMaxHealth(Health->GetMaxHealth() * CopyHealthShare);
	}
}

void UPDAbility_Replicate::DissolveLater(APDSwarm& Copy) const
{
	UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return;
	}
	// Bound to the copy, not to this component: the copy also ends when its parent is long dead.
	APDSwarm* const CopyPointer = &Copy;
	FTimerHandle Timer;
	World->GetTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(CopyPointer, [CopyPointer]()
	{
		CopyPointer->TriggerDestroyActor(ERTSDeathType::Kinetic);
	}), PDAbilityReplicateStatics::CopyLifeSeconds, false);
}

void UPDAbility_Replicate::PlaySplit(const FVector& Place) const
{
	using namespace PDAbilityReplicateStatics;
	if (UNiagaraSystem* const Effect = LoadIfThere(M_SplitEffect))
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Effect, Place);
	}
	if (USoundBase* const Sound = LoadIfThere(M_SplitSound))
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, Place);
	}
}
