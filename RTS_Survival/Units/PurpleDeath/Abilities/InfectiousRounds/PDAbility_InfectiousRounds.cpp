// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbility_InfectiousRounds.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "NavigationSystem.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilitySubsystem.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Replicate/PDAbility_Replicate.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDHuskSoldier.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDHuskSquad.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnits.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/Reinforcement/SquadReinforcementComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace PDAbilityInfectiousRoundsStatics
{
	// ---- The rounds. A husk squad kills a few soldiers in this time, so it wins back one to three. ----
	constexpr float WindowSeconds = 8.f;
	constexpr int32 CooldownSeconds = 45;
	// Long enough to see him fall before he stands again.
	constexpr float RiseDelaySeconds = 2.5f;

	// How far from where he fell walkable ground is looked for (a body on a wall or in a doorway).
	const FVector RiseNavExtent(200.0, 200.0, 300.0);

	const TCHAR* const RiseEffectPath = TEXT(
		"/Game/RTS_Survival/Units/PurpleDeath/Abilities/InfectiousRounds/NS_PD_InfectiousRounds_Rise.NS_PD_InfectiousRounds_Rise");
	const TCHAR* const RiseSoundPath = TEXT(
		"/Game/RTS_Survival/Units/PurpleDeath/Abilities/InfectiousRounds/SW_PD_InfectiousRounds_Rise.SW_PD_InfectiousRounds_Rise");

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

	const FPDAbilityRegistrar GRegisterPDInfectiousRounds(
		[](const AActor& Actor) { return Actor.IsA<APDHuskSquad>(); },
		[]() -> UClass* { return UPDAbility_InfectiousRounds::StaticClass(); });
}

UPDAbility_InfectiousRounds::UPDAbility_InfectiousRounds()
{
	using namespace PDAbilityInfectiousRoundsStatics;
	M_RiseEffect = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(RiseEffectPath));
	M_RiseSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(RiseSoundPath));
}

FText UPDAbility_InfectiousRounds::GetDisplayName() const
{
	return NSLOCTEXT("PDAbilityInfectiousRounds", "Name", "Infectious Rounds");
}

FText UPDAbility_InfectiousRounds::GetDescription() const
{
	FFormatNamedArguments Arguments;
	Arguments.Add(TEXT("Seconds"), FMath::RoundToInt(GetWindowSeconds()));
	return FText::Format(NSLOCTEXT("PDAbilityInfectiousRounds", "Description",
	                               "For {Seconds} seconds, an enemy soldier killed by this squad gets up as a husk and "
	                               "replaces a lost one."), Arguments);
}

int32 UPDAbility_InfectiousRounds::GetCooldownSeconds() const
{
	return PDAbilityInfectiousRoundsStatics::CooldownSeconds;
}

float UPDAbility_InfectiousRounds::GetWindowSeconds()
{
	return PDAbilityInfectiousRoundsStatics::WindowSeconds;
}

float UPDAbility_InfectiousRounds::GetRiseDelaySeconds()
{
	return PDAbilityInfectiousRoundsStatics::RiseDelaySeconds;
}

bool UPDAbility_InfectiousRounds::GetCanRise(const FPDInfectiousVictim& Victim)
{
	return Victim.bIsSoldier && Victim.bIsDead && Victim.bIsHuman && Victim.bIsHostile
		&& not Victim.bIsOfGrowth && not Victim.bIsShortLived && not Victim.bIsEscapedCrew
		&& not Victim.bIsInsideVehicle;
}

UClass* UPDAbility_InfectiousRounds::ChooseRisingClass(TArray<UClass*> Open, const TConstArrayView<UClass*> Taken,
                                                       const UClass* HuskBase)
{
	for (UClass* const TakenClass : Taken)
	{
		Open.RemoveSingle(TakenClass);
	}
	for (UClass* const OpenClass : Open)
	{
		if (OpenClass != nullptr && HuskBase != nullptr && OpenClass->IsChildOf(HuskBase))
		{
			return OpenClass;
		}
	}
	return nullptr;
}

ASquadController* UPDAbility_InfectiousRounds::GetSquad() const
{
	return Cast<ASquadController>(GetOwner());
}

bool UPDAbility_InfectiousRounds::CanActivate(const FVector& /*Point*/, const AActor* /*Target*/) const
{
	const ASquadController* const Squad = GetSquad();
	// A squad without losses may press it too: it can lose a husk while the rounds are in.
	return IsValid(Squad) && not GetIsAbilityActive() && Squad->GetSquadUnitsCount() > 0
		&& Squad->GetIsSquadFullyLoadedAndInitialized();
}

bool UPDAbility_InfectiousRounds::DoAbility(const FVector& /*Point*/, AActor* /*Target*/)
{
	ASquadController* const Squad = GetSquad();
	UWorld* const World = GetWorld();
	if (not IsValid(Squad) || World == nullptr)
	{
		return false;
	}
	// Bodies of an earlier use are long gone.
	M_ClaimedBodies.Reset();
	M_KillHandle = Squad->OnSquadWeaponKill.AddUObject(this, &UPDAbility_InfectiousRounds::OnSquadKilled);
	SetAbilityActive(true);
	World->GetTimerManager().SetTimer(M_WindowTimer, this, &UPDAbility_InfectiousRounds::StopAbility,
	                                  GetWindowSeconds(), false);
	return true;
}

void UPDAbility_InfectiousRounds::OnDeactivated()
{
	// Bodies that were shot in time still get up.
	if (ASquadController* const Squad = GetSquad())
	{
		Squad->OnSquadWeaponKill.Remove(M_KillHandle);
	}
	M_KillHandle.Reset();
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_WindowTimer);
	}
}

void UPDAbility_InfectiousRounds::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// The squad is gone: nothing is left to join.
	if (UWorld* const World = GetWorld())
	{
		for (FPDInfectiousRise& Rising : M_Rising)
		{
			World->GetTimerManager().ClearTimer(Rising.Timer);
		}
	}
	M_Rising.Reset();
	M_ClaimedBodies.Reset();
	Super::EndPlay(EndPlayReason);
}

FPDInfectiousVictim UPDAbility_InfectiousRounds::ReadVictim(ASquadUnit& Victim) const
{
	FPDInfectiousVictim Read;
	Read.bIsSoldier = true;
	// A projectile also reports a "kill" when its hit did no damage at all.
	Read.bIsDead = not Victim.IsUnitAlive();
	Read.bIsHuman = Victim.GetIsHumanSoldier();
	Read.bIsOfGrowth = PDUnits::GetIsOfGrowth(&Victim);
	Read.bIsShortLived = UPDAbility_Replicate::GetIsCopy(Victim);
	Read.bIsInsideVehicle = Victim.GetIsSquadInsideCargo();
	// Its squad may be gone with it, so the body itself is asked for its side and its kind.
	if (const URTSComponent* const Unit = Victim.FindComponentByClass<URTSComponent>())
	{
		Read.bIsHostile = FRTSPlayers::AreHostile(GetOwnerPlayer(), Unit->GetOwningPlayer());
		const ESquadSubtype Subtype = Unit->GetSubtypeAsSquadSubtype();
		Read.bIsEscapedCrew = Subtype == ESquadSubtype::Squad_Ger_TankCrew
			|| Subtype == ESquadSubtype::Squad_Rus_TankCrew;
	}
	return Read;
}

UClass* UPDAbility_InfectiousRounds::FindClassToRaise(const ASquadController& Squad) const
{
	const USquadReinforcementComponent* const Roster = Squad.GetSquadReinforcementComponent().Get();
	if (not IsValid(Roster))
	{
		return nullptr;
	}
	TArray<TSubclassOf<ASquadUnit>> Missing;
	Roster->GetUnpaidMissingUnitClasses(Missing);
	TArray<UClass*> Open;
	for (const TSubclassOf<ASquadUnit>& UnitClass : Missing)
	{
		Open.Add(UnitClass.Get());
	}
	TArray<UClass*> Taken;
	for (const FPDInfectiousRise& Rising : M_Rising)
	{
		Taken.Add(Rising.HuskClass.Get());
	}
	return ChooseRisingClass(MoveTemp(Open), Taken, APDHuskSoldier::StaticClass());
}

void UPDAbility_InfectiousRounds::OnSquadKilled(AActor* KilledActor)
{
	ASquadController* const Squad = GetSquad();
	ASquadUnit* const Victim = Cast<ASquadUnit>(KilledActor);
	UWorld* const World = GetWorld();
	if (not IsValid(Squad) || not IsValid(Victim) || World == nullptr || M_ClaimedBodies.Contains(Victim)
		|| not GetCanRise(ReadVictim(*Victim)))
	{
		return;
	}
	UClass* const HuskClass = FindClassToRaise(*Squad);
	if (HuskClass == nullptr)
	{
		return;
	}
	M_ClaimedBodies.Add(Victim);
	FPDInfectiousRise& Rising = M_Rising.AddDefaulted_GetRef();
	Rising.Id = ++M_NextRiseId;
	Rising.Body = Victim;
	Rising.HuskClass = HuskClass;
	Rising.Place = Victim->GetActorLocation();
	Rising.Yaw = Victim->GetActorRotation().Yaw;
	World->GetTimerManager().SetTimer(
		Rising.Timer, FTimerDelegate::CreateUObject(this, &UPDAbility_InfectiousRounds::Rise, Rising.Id),
		GetRiseDelaySeconds(), false);
}

void UPDAbility_InfectiousRounds::Rise(const int32 RiseId)
{
	const int32 Index = M_Rising.IndexOfByPredicate([RiseId](const FPDInfectiousRise& Entry)
	{
		return Entry.Id == RiseId;
	});
	if (Index == INDEX_NONE)
	{
		return;
	}
	// Out of the list first: his own place is not taken by himself.
	const FPDInfectiousRise Rising = M_Rising[Index];
	M_Rising.RemoveAt(Index);
	ASquadController* const Squad = GetSquad();
	if (not IsValid(Squad) || Squad->GetSquadUnitsCount() <= 0)
	{
		return;
	}
	for (const ASquadUnit* const Mate : Squad->GetSquadUnitsChecked())
	{
		if (Mate->GetIsSquadInsideCargo())
		{
			// He would stand outside the vehicle his squad sits in.
			return;
		}
	}
	// The place may have been reinforced since he was shot.
	UClass* const HuskClass = FindClassToRaise(*Squad);
	if (HuskClass == nullptr)
	{
		return;
	}
	const ASquadUnit* const Husk = SpawnHusk(*Squad, Rising, *HuskClass);
	if (not IsValid(Husk))
	{
		return;
	}
	// He got up, so he no longer lies there.
	if (ASquadUnit* const Body = Rising.Body.Get())
	{
		Body->Destroy();
	}
	PlayRise(Husk->GetActorLocation());
}

ASquadUnit* UPDAbility_InfectiousRounds::SpawnHusk(ASquadController& Squad, const FPDInfectiousRise& Rising,
                                                   UClass& HuskClass) const
{
	UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return nullptr;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride =
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	ASquadUnit* const Husk = World->SpawnActor<ASquadUnit>(&HuskClass, FindRisePlace(Rising.Place, HuskClass),
	                                                       FRotator(0.f, Rising.Yaw, 0.f), SpawnParameters);
	if (not IsValid(Husk))
	{
		RTSFunctionLibrary::ReportError(TEXT("Infectious Rounds could not raise a husk for ") + Squad.GetName());
		return nullptr;
	}
	Squad.AddJoiningSquadUnit(*Husk);
	return Husk;
}

FVector UPDAbility_InfectiousRounds::FindRisePlace(const FVector& Fallen, const UClass& HuskClass) const
{
	const UNavigationSystemV1* const Navigation =
		FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const ASquadUnit* const Defaults = Cast<ASquadUnit>(HuskClass.GetDefaultObject());
	FNavLocation Found;
	if (not IsValid(Navigation) || Defaults == nullptr || not IsValid(Defaults->GetCapsuleComponent())
		|| not Navigation->ProjectPointToNavigation(Fallen, Found, PDAbilityInfectiousRoundsStatics::RiseNavExtent))
	{
		return Fallen;
	}
	return Found.Location + FVector(0.f, 0.f, Defaults->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
}

void UPDAbility_InfectiousRounds::PlayRise(const FVector& Place) const
{
	using namespace PDAbilityInfectiousRoundsStatics;
	if (UNiagaraSystem* const Effect = LoadIfThere(M_RiseEffect))
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Effect, Place);
	}
	if (USoundBase* const Sound = LoadIfThere(M_RiseSound))
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, Place);
	}
}
