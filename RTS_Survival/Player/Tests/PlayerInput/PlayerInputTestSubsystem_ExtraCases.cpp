// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PlayerInputTestSubsystem.h"

#include "PlayerInputTestPrivate.h"

#if RTS_WITH_MAP_TESTS

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Engine/World.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/Cargo/Cargo.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/TowMechanic/TowedActor/TowedActor.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

// ---------------------------------------------------------------------------------------------------------------
// Case flow of the setting and ability cases
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCurrentExtraCase()
{
	switch (M_Case)
	{
	case EPlayerInputTestCase::AggroStance: TickCase_AggroStance();
		return;
	case EPlayerInputTestCase::TargetPreference: TickCase_TargetPreference();
		return;
	case EPlayerInputTestCase::ShellType: TickCase_ShellType();
		return;
	case EPlayerInputTestCase::Scavenge: TickCase_Scavenge();
		return;
	case EPlayerInputTestCase::PickupItem: TickCase_PickupItem();
		return;
	case EPlayerInputTestCase::Capture: TickCase_Capture();
		return;
	case EPlayerInputTestCase::Grenade: TickCase_Grenade();
		return;
	case EPlayerInputTestCase::Heal: TickCase_Heal();
		return;
	case EPlayerInputTestCase::Rockets: TickCase_Rockets();
		return;
	case EPlayerInputTestCase::Tow: TickCase_Tow();
		return;
	case EPlayerInputTestCase::TruckButtons: TickCase_TruckButtons();
		return;
	case EPlayerInputTestCase::QuickSelect: TickCase_QuickSelect();
		return;
	default:
		return;
	}
}

FString UPlayerInputTestSubsystem::GetExtraCaseName() const
{
	switch (M_Case)
	{
	case EPlayerInputTestCase::AggroStance: return TEXT("aggro_stance");
	case EPlayerInputTestCase::TargetPreference: return TEXT("target_preference");
	case EPlayerInputTestCase::ShellType: return TEXT("shell_type");
	case EPlayerInputTestCase::Scavenge: return TEXT("scavenge");
	case EPlayerInputTestCase::PickupItem: return TEXT("pickup_item");
	case EPlayerInputTestCase::Capture: return TEXT("capture");
	case EPlayerInputTestCase::Grenade: return TEXT("grenade");
	case EPlayerInputTestCase::Heal: return TEXT("heal");
	case EPlayerInputTestCase::Rockets: return TEXT("rockets");
	case EPlayerInputTestCase::Tow: return TEXT("tow");
	case EPlayerInputTestCase::TruckButtons: return TEXT("truck_buttons");
	case EPlayerInputTestCase::QuickSelect: return TEXT("quick_select");
	default: return TEXT("done");
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Shared by the setting and ability cases
// ---------------------------------------------------------------------------------------------------------------

TArray<ASquadUnit*> PlayerInputTestPrivate::GetLoadedSoldiers(ASquadController* Squad)
{
	if (not IsValid(Squad) || not Squad->GetIsSquadFullyLoadedAndInitialized())
	{
		return TArray<ASquadUnit*>();
	}
	return Squad->GetSquadUnitsChecked();
}

bool PlayerInputTestPrivate::GetHasAbility(AActor* Unit, const EAbilityID Ability)
{
	ICommands* Commands = Cast<ICommands>(Unit);
	return Commands != nullptr && Commands->HasAbility(Ability);
}

EAbilityID PlayerInputTestPrivate::GetActiveCommand(AActor* Unit)
{
	ICommands* Commands = Cast<ICommands>(Unit);
	return Commands != nullptr ? Commands->GetActiveCommandID() : EAbilityID::IdNoAbility;
}

AActor* PlayerInputTestPrivate::GetCrewedGun(AActor* CrewActor)
{
	ATeamWeaponController* TeamWeaponController = Cast<ATeamWeaponController>(CrewActor);
	if (not IsValid(TeamWeaponController))
	{
		return nullptr;
	}
	const UTowedActorComponent* TowedComponent =
		TeamWeaponController->GetControlledTeamWeaponTowedActorComponentNoReport();
	return IsValid(TowedComponent) ? TowedComponent->GetOwner() : nullptr;
}

double UPlayerInputTestSubsystem::GetCaseTimeoutRealSeconds() const
{
	using namespace PlayerInputTestPrivate;
	return M_Case == EPlayerInputTestCase::Tow ? TowCaseTimeoutRealSeconds : CaseTimeoutRealSeconds;
}

bool UPlayerInputTestSubsystem::GetIsPartOfCaseActor(const AActor* Candidate) const
{
	using namespace PlayerInputTestPrivate;
	for (const TWeakObjectPtr<AActor>& CaseActor : M_CaseActors)
	{
		AActor* Actor = CaseActor.Get();
		if (not IsValid(Actor))
		{
			continue;
		}
		if (GetIsActorPartOf(Candidate, Actor) || GetIsActorPartOf(Candidate, GetCrewedGun(Actor)))
		{
			return true;
		}
	}
	return false;
}

void UPlayerInputTestSubsystem::AddCaseActorLocations(TArray<FVector>& OutLocations) const
{
	using namespace PlayerInputTestPrivate;
	OutLocations.Append(M_CaseReservedSpots);
	for (const TWeakObjectPtr<AActor>& CaseActor : M_CaseActors)
	{
		AActor* Actor = CaseActor.Get();
		if (not IsValid(Actor))
		{
			continue;
		}
		OutLocations.Add(Actor->GetActorLocation());
		const AActor* Gun = GetCrewedGun(Actor);
		if (IsValid(Gun))
		{
			OutLocations.Add(Gun->GetActorLocation());
		}
		const TArray<ASquadUnit*> Soldiers = PlayerInputTestPrivate::GetLoadedSoldiers(
			Cast<ASquadController>(Actor));
		for (const ASquadUnit* Soldier : Soldiers)
		{
			OutLocations.Add(Soldier->GetActorLocation());
		}
	}
}

void UPlayerInputTestSubsystem::ResetCaseUnits()
{
	for (const TWeakObjectPtr<AActor>& CaseActor : M_CaseActors)
	{
		AActor* Actor = CaseActor.Get();
		const ASquadController* Squad = Cast<ASquadController>(Actor);
		// A squad that still loads its soldiers has no orders to drop yet.
		const bool bIsLoadingSquad = IsValid(Squad) && not Squad->GetIsSquadFullyLoadedAndInitialized();
		ICommands* Commands = bIsLoadingSquad ? nullptr : Cast<ICommands>(Actor);
		if (Commands != nullptr)
		{
			Commands->SetUnitToIdle();
		}
	}
}

void UPlayerInputTestSubsystem::CleanUpCaseActors()
{
	if (bM_AreSoldiersDamaged)
	{
		bM_AreSoldiersDamaged = false;
		constexpr float FullHealthFraction = 1.f;
		SetSquadSoldiersHealth(FullHealthFraction);
	}
	if (bM_AreTargetPreferencesChanged)
	{
		RestoreUnitSettings();
	}
	bM_DidPressCaseButton = false;
	M_CaseTarget = nullptr;
	M_CaseVehicleSlot = INDEX_NONE;
	M_CaseSquadSlot = INDEX_NONE;
	if (M_CaseActors.IsEmpty() && M_CaseReservedSpots.IsEmpty())
	{
		return;
	}
	// A unit of this case that the spawner still loads is not kept when it arrives.
	++M_CaseSpawnSerial;
	M_CaseReservedSpots.Reset();
	// No unit keeps an order on an actor that is about to go.
	ResetInputAndUnits();
	const TArray<TWeakObjectPtr<AActor>> ActorsToRemove = M_CaseActors;
	M_CaseActors.Reset();
	for (const TWeakObjectPtr<AActor>& CaseActor : ActorsToRemove)
	{
		// A crew still seated after a tow steps out before its seats are destroyed.
		UCargo* Cargo = CaseActor.IsValid() ? CaseActor->FindComponentByClass<UCargo>() : nullptr;
		if (IsValid(Cargo))
		{
			Cargo->ExitAllSquads();
		}
	}
	for (const TWeakObjectPtr<AActor>& CaseActor : ActorsToRemove)
	{
		AActor* Actor = CaseActor.Get();
		if (not IsValid(Actor))
		{
			continue;
		}
		// A squad controller takes its soldiers along; its gun is an actor of its own.
		AActor* Gun = PlayerInputTestPrivate::GetCrewedGun(Actor);
		Actor->Destroy();
		if (IsValid(Gun))
		{
			Gun->Destroy();
		}
	}
}

void UPlayerInputTestSubsystem::SetSquadSoldiersHealth(const float HealthFraction) const
{
	const TArray<ASquadUnit*> Soldiers = GetSquadSoldiers();
	for (const ASquadUnit* Soldier : Soldiers)
	{
		UHealthComponent* SoldierHealth = Soldier->FindComponentByClass<UHealthComponent>();
		if (IsValid(SoldierHealth))
		{
			SoldierHealth->SetCurrentHealth(SoldierHealth->GetMaxHealth() * HealthFraction);
		}
	}
}

bool UPlayerInputTestSubsystem::TickCaseUnitsArrived(const bool bAreUnitsReady, const FString& WhatIsMissing)
{
	using namespace PlayerInputTestPrivate;
	// A new unit settles on the ground first; a squad's command card is filled a frame after BeginPlay.
	if (GetStepRealSeconds() < UnitSettleRealSeconds)
	{
		return false;
	}
	if (not bAreUnitsReady && GetStepRealSeconds() > SquadLoadTimeoutRealSeconds)
	{
		FailCaseSetup(WhatIsMissing);
	}
	return bAreUnitsReady;
}

AActor* UPlayerInputTestSubsystem::SpawnCaseActor(const TCHAR* ClassPath, const float ClearanceCm,
                                                  const bool bIsUnitOfPlayer)
{
	using namespace PlayerInputTestPrivate;
	FVector Spot;
	if (not PickFreeFieldSpot(ClearanceCm, Spot))
	{
		return nullptr;
	}
	AActor* SpawnedActor = nullptr;
	if (bIsUnitOfPlayer)
	{
		// The spawn helper takes any unit Blueprint; a squad controller then spawns its own soldiers.
		SpawnedActor = SpawnTank(ClassPath, Spot, HumanPlayer);
		MakeInvulnerable(SpawnedActor);
	}
	else
	{
		UWorld* World = GetWorld();
		UClass* ActorClass = LoadClass<AActor>(nullptr, ClassPath);
		if (not IsValid(World) || not IsValid(ActorClass))
		{
			return nullptr;
		}
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SpawnedActor = World->SpawnActor<AActor>(ActorClass, FTransform(FRotator::ZeroRotator, Spot), SpawnParameters);
	}
	if (not IsValid(SpawnedActor))
	{
		return nullptr;
	}
	M_CaseActors.Add(SpawnedActor);
	return SpawnedActor;
}

bool UPlayerInputTestSubsystem::RequestCaseUnit(const FTrainingOption& Option, int32& OutSlot, FString& OutReason)
{
	using namespace PlayerInputTestPrivate;
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(Spawner) || not Spawner->GetHasClassForTrainingOption(Option))
	{
		OutReason = TEXT("the game's spawner has no unit for the training option ") + Option.GetTrainingName();
		return false;
	}
	FVector Spot;
	if (M_CaseActors.Num() >= MaxCaseActorSlots || not PickFreeFieldSpot(SpawnClearanceCm, Spot))
	{
		OutReason = TEXT("no free spot of the unit field for ") + Option.GetTrainingName();
		return false;
	}
	OutSlot = M_CaseActors.AddDefaulted();
	M_CaseReservedSpots.Add(Spot);
	const int32 SpawnSerial = M_CaseSpawnSerial;
	TWeakObjectPtr<UPlayerInputTestSubsystem> WeakThis(this);
	const auto OnUnitSpawned = [WeakThis, SpawnSerial](const FTrainingOption&, AActor* SpawnedActor, const int32 Slot)
	{
		if (not IsValid(SpawnedActor))
		{
			return;
		}
		UPlayerInputTestSubsystem* Test = WeakThis.Get();
		if (Test == nullptr || Test->M_CaseSpawnSerial != SpawnSerial || not Test->M_CaseActors.IsValidIndex(Slot))
		{
			// The case that asked for this unit is over.
			SpawnedActor->Destroy();
			return;
		}
		Test->M_CaseActors[Slot] = SpawnedActor;
	};
	// The training menu spawns its units through the same call.
	const bool bRequested = Spawner->AsyncSpawnOptionAtLocation(
		Option, Spot, this, OutSlot, OnUnitSpawned, FRotator::ZeroRotator, HumanPlayer);
	if (not bRequested)
	{
		OutReason = TEXT("the game's spawner refused the training option ") + Option.GetTrainingName();
	}
	return bRequested;
}

AActor* UPlayerInputTestSubsystem::GetCaseActor(const int32 Slot) const
{
	return M_CaseActors.IsValidIndex(Slot) ? M_CaseActors[Slot].Get() : nullptr;
}

bool UPlayerInputTestSubsystem::GetIsCaseSquadReady(ASquadController* Squad) const
{
	const TArray<ASquadUnit*> Soldiers = PlayerInputTestPrivate::GetLoadedSoldiers(Squad);
	for (const ASquadUnit* Soldier : Soldiers)
	{
		PlayerInputTestPrivate::MakeInvulnerable(Soldier);
	}
	return not Soldiers.IsEmpty();
}

bool UPlayerInputTestSubsystem::SelectCaseSquadOrFailSetup(ASquadController* Squad)
{
	const TArray<ASquadUnit*> Soldiers = PlayerInputTestPrivate::GetLoadedSoldiers(Squad);
	if (Soldiers.IsEmpty())
	{
		FailCaseSetup(TEXT("the case's squad has no soldier to select it by"));
		return false;
	}
	// The UI's unit buttons select a squad through one of its soldiers, like a click on that soldier.
	SelectUnit(Soldiers[0]);
	FString SelectionDetails;
	if (not GetIsSelectionExactly({Squad}, SelectionDetails))
	{
		FailCaseSetup(TEXT("the case's squad could not be selected: ") + SelectionDetails);
		return false;
	}
	return true;
}

bool UPlayerInputTestSubsystem::TickOrderStarted(AActor* Unit, const EAbilityID ExpectedCommand,
                                                 FQueueCommand& OutCommand, FString& OutDetails,
                                                 bool& bOutStarted) const
{
	using namespace PlayerInputTestPrivate;
	bOutStarted = ReadFirstOrder(Unit, ExpectedCommand, OutCommand, OutDetails);
	OutDetails += FString::Printf(TEXT(" waited_s=%.1f"), GetStepRealSeconds());
	return bOutStarted || GetStepRealSeconds() >= HeldOrderWaitRealSeconds;
}

bool UPlayerInputTestSubsystem::CallWidgetFunction(UClass* WidgetClass, const TCHAR* FunctionName) const
{
	TArray<UUserWidget*> Widgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), Widgets, WidgetClass, false);
	for (UUserWidget* Widget : Widgets)
	{
		// What the widget's button calls when the player clicks it.
		UFunction* ClickFunction = IsValid(Widget) ? Widget->FindFunction(FName(FunctionName)) : nullptr;
		if (ClickFunction != nullptr && ClickFunction->ParmsSize == 0)
		{
			Widget->ProcessEvent(ClickFunction, nullptr);
			return true;
		}
	}
	return false;
}

#endif
