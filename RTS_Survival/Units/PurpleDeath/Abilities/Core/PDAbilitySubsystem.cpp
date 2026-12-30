// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbilitySubsystem.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "PDAbilityComponent.h"
#include "TimerManager.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace PDAbilitySubsystemStatics
{
	constexpr float UpdateSeconds = 0.25f;
	// A unit's card is filled from its data some time after it appears.
	constexpr int32 MaxAttempts = 240;
	// The card may be filled again after the first grant, so the button is looked after a little longer.
	constexpr int32 SettledAttempts = 20;

	TArray<FPDAbilityRegistration>& Registrations()
	{
		static TArray<FPDAbilityRegistration> All;
		return All;
	}
}

FPDAbilityRegistrar::FPDAbilityRegistrar(bool (*Matches)(const AActor&), UClass* (*ComponentClass)())
{
	PDAbilitySubsystemStatics::Registrations().Add({Matches, ComponentClass});
}

const TArray<FPDAbilityRegistration>& FPDAbilityRegistrar::GetAll()
{
	return PDAbilitySubsystemStatics::Registrations();
}

void UPDAbilitySubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (FRTSNetRole::GetIsConnectedClient(&InWorld))
	{
		return;
	}
	M_SpawnHandle = InWorld.AddOnActorSpawnedHandler(
		FOnActorSpawned::FDelegate::CreateUObject(this, &UPDAbilitySubsystem::OnActorSpawned));
	for (TActorIterator<AActor> Actor(&InWorld); Actor; ++Actor)
	{
		OnActorSpawned(*Actor);
	}
	InWorld.GetTimerManager().SetTimer(M_Timer, this, &UPDAbilitySubsystem::Update,
	                                   PDAbilitySubsystemStatics::UpdateSeconds, true);
}

void UPDAbilitySubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->RemoveOnActorSpawnedHandler(M_SpawnHandle);
		World->GetTimerManager().ClearTimer(M_Timer);
	}
	M_Pending.Reset();
	Super::Deinitialize();
}

void UPDAbilitySubsystem::OnActorSpawned(AActor* Actor)
{
	// Only units have command cards; matching waits until the Blueprint's components are there.
	if (Cast<ICommands>(Actor))
	{
		M_Pending.Emplace(Actor, 0);
	}
}

void UPDAbilitySubsystem::Update()
{
	for (int32 Index = M_Pending.Num() - 1; Index >= 0; --Index)
	{
		AActor* Actor = M_Pending[Index].Key.Get();
		const int32 Attempt = ++M_Pending[Index].Value;
		if (not IsValid(Actor) || TryGrant(*Actor, Attempt))
		{
			M_Pending.RemoveAtSwap(Index);
		}
	}
}

bool UPDAbilitySubsystem::TryGrant(AActor& Actor, const int32 Attempt)
{
	if (not Actor.HasActorBegunPlay())
	{
		return false;
	}
	bool bHasAny = false;
	bool bHasAll = true;
	for (const FPDAbilityRegistration& Registration : FPDAbilityRegistrar::GetAll())
	{
		if (not Registration.Matches(Actor))
		{
			continue;
		}
		bHasAny = true;
		ICommands* Commands = Cast<ICommands>(&Actor);
		UCommandData* Data = Commands ? Commands->GetIsValidCommandData() : nullptr;
		if (not IsValid(Data) || not Data->GetAbilities().ContainsByPredicate(
			[](const FUnitAbilityEntry& Entry) { return Entry.AbilityId != EAbilityID::IdNoAbility; }))
		{
			bHasAll = false;
			continue;
		}
		UPDAbilityComponent* Component = Cast<UPDAbilityComponent>(
			Actor.GetComponentByClass(Registration.ComponentClass()));
		if (not Component)
		{
			Component = NewObject<UPDAbilityComponent>(&Actor, Registration.ComponentClass());
			Component->RegisterComponent();
		}
		const int32 Subtype = static_cast<int32>(Component->GetAbility());
		if (Data->GetHasAbilityGrant(EAbilityID::IdPDAbility, Subtype))
		{
			continue;
		}
		FUnitAbilityEntry Entry;
		Entry.AbilityId = EAbilityID::IdPDAbility;
		Entry.CustomType = Subtype;
		Entry.CooldownDuration = Component->GetCooldownSeconds();
		if (not Data->AddAbility(Entry, INDEX_NONE))
		{
			RTSFunctionLibrary::ReportError(TEXT("No room on the command card for the Purple Death ability of ")
				+ Actor.GetName());
		}
		bHasAll = false;
	}
	if (not bHasAny)
	{
		// Components from the Blueprint are there once play has begun, so there is nothing to wait for.
		return true;
	}
	return (bHasAll && Attempt >= PDAbilitySubsystemStatics::SettledAttempts)
		|| Attempt >= PDAbilitySubsystemStatics::MaxAttempts;
}
