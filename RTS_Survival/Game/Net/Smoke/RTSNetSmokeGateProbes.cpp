// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetSmokeGateProbes.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTSNetSmokeSpawnProbes.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActorHealth/DestructableActorHealth.h"
#include "RTS_Survival/Environment/DestructableEnvActor/GarrisonableBuilding/GarrisonableBuilding.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/MasterObjects/HealthBase/HPActorObjectsMaster.h"
#include "RTS_Survival/MasterObjects/HealthBase/HpCharacterObjectsMaster.h"
#include "RTS_Survival/MasterObjects/HealthBase/HpPawnMaster.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/VehicleModules/VehicleModuleBalance.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/ShieldComponent/ShieldComponent.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/TechTree/Technologies/Technologies.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSMapTests/DamageHooks/DamageMapTestHooks.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "UObject/UObjectIterator.h"

namespace RTSNetSmokeGateProbesPrivate
{
	// Units the client tries to hurt and kill, per kind of health base class.
	constexpr int32 MaxProbedUnitsPerKind = 2;
	constexpr int32 MaxProbedTrainers = 3;
	// Share of its health the first hit asks for; the second asks for a hundred times all of it.
	constexpr float ProbeDamageShare = 0.5f;
	// The heal test takes this share of the maximum health off with the setter and then asks for a heal of the
	// second share. Under half a percent: no health level is crossed, so no health-level handler runs.
	constexpr float ProbeLoweredMaxHealthShare = 0.004f;
	constexpr float ProbeHealMaxHealthShare = 0.002f;
	constexpr float FatalDamageFactor = 100.f;
	constexpr float HealthTolerance = 0.01f;
	// Training time of the item the test queues, in queue ticks (seconds). Longer than a run needs to see progress.
	constexpr int32 ProbeTrainingSeconds = 30;
	constexpr float ProbeResearchSeconds = 5.f;

	constexpr ERTSResourceType WatchedResources[] = {
		ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal,
		ERTSResourceType::Resource_VehicleParts, ERTSResourceType::Resource_Fuel, ERTSResourceType::Resource_Ammo
	};

	enum class EProbeKind : uint8
	{
		Pawn,
		Character,
		HealthActor,
		// A garrisonable building or a destructible actor with a health component: its damage is the unit's damage.
		HealthProp,
		Other,
		Count
	};

	bool GetIsPropWithUnitHealth(const AActor& Actor)
	{
		return Actor.IsA<AGarrisonableBuilding>() || Actor.IsA<ADestructableActorHealth>();
	}

	EProbeKind GetProbeKind(const AActor& Actor)
	{
		if (GetIsPropWithUnitHealth(Actor))
		{
			return EProbeKind::HealthProp;
		}
		if (Actor.IsA<AHpPawnMaster>())
		{
			return EProbeKind::Pawn;
		}
		if (Actor.IsA<ACharacterObjectsMaster>())
		{
			return EProbeKind::Character;
		}
		if (Actor.IsA<AHPActorObjectsMaster>())
		{
			return EProbeKind::HealthActor;
		}
		return EProbeKind::Other;
	}

	/**
	 * @return The health component of a living unit, or null. Not a unit here: a squad controller (its health is
	 * a sum) and a prop, wall or capture actor (they keep a health value of their own that gate 3 leaves open).
	 * @param bWithPropsWithUnitHealth Also garrisonable buildings and destructible actors with a health component.
	 * They can be hit like a unit, but are not watched: a vehicle that settles on one may crush it (gate 6).
	 */
	UHealthComponent* GetHealthOfLivingUnit(AActor& Actor, const bool bWithPropsWithUnitHealth)
	{
		const bool bIsLeftOutProp = Actor.IsA<ADestructableEnvActor>()
			&& not (bWithPropsWithUnitHealth && GetIsPropWithUnitHealth(Actor));
		if (Actor.IsA<ASquadController>() || bIsLeftOutProp || not RTSFunctionLibrary::RTSIsValid(&Actor))
		{
			return nullptr;
		}
		UHealthComponent* const Health = Actor.FindComponentByClass<UHealthComponent>();
		if (Health == nullptr || Health->GetCurrentHealth() <= 0.f)
		{
			return nullptr;
		}
		return Health;
	}

	/** @brief Calls the function that ends a unit without damage, for the three health base classes. */
	void OrderDeathWithoutDamage(AActor& Actor)
	{
		if (AHpPawnMaster* const Pawn = Cast<AHpPawnMaster>(&Actor))
		{
			Pawn->TriggerDestroyActor(ERTSDeathType::Kinetic);
			return;
		}
		if (ACharacterObjectsMaster* const Character = Cast<ACharacterObjectsMaster>(&Actor))
		{
			Character->TriggerDestroyActor(ERTSDeathType::Kinetic);
			return;
		}
		if (AHPActorObjectsMaster* const HealthActor = Cast<AHPActorObjectsMaster>(&Actor))
		{
			HealthActor->TriggerDestroyActor(ERTSDeathType::Kinetic);
		}
	}

	struct FUnitProbeTotals
	{
		int32 Probed = 0;
		// Units whose health the setter really lowered, and of those the ones a heal then raised.
		int32 HealTried = 0;
		int32 Healed = 0;
		int32 HealthChanged = 0;
		int32 Died = 0;
		int32 ShieldsHit = 0;
		int32 ShieldsChanged = 0;
		int32 ModulesHit = 0;
		int32 ModulesChanged = 0;
	};

	/**
	 * @brief Lowers the unit's health a little with the setter (which stays open on a client), asks for a heal
	 * and puts the health back. With the heal gate closed the lowered health does not rise.
	 */
	void ProbeHeal(UHealthComponent& Health, FUnitProbeTotals& InOutTotals)
	{
		const float HealthBefore = Health.GetCurrentHealth();
		const float MaxHealth = Health.GetMaxHealth();
		Health.SetCurrentHealth(HealthBefore - MaxHealth * ProbeLoweredMaxHealthShare);
		const float LoweredHealth = Health.GetCurrentHealth();
		if (LoweredHealth > HealthBefore - HealthTolerance || LoweredHealth <= 0.f)
		{
			// Not lowered (or too little health to take from): a heal could show nothing here.
			Health.SetCurrentHealth(HealthBefore);
			return;
		}
		++InOutTotals.HealTried;
		Health.Heal(MaxHealth * ProbeHealMaxHealthShare);
		InOutTotals.Healed += FMath::IsNearlyEqual(Health.GetCurrentHealth(), LoweredHealth, HealthTolerance) ? 0 : 1;
		Health.SetCurrentHealth(HealthBefore);
	}

	/** @brief Hits the shield of the first unit of the world whose shield is up, if there is one. */
	void ProbeOneRaisedShield(const UWorld& World, FUnitProbeTotals& InOutTotals)
	{
		for (TObjectIterator<UShieldComponent> Iterator; Iterator; ++Iterator)
		{
			UShieldComponent* const Shield = *Iterator;
			if (not IsValid(Shield) || Shield->GetWorld() != &World || not IsValid(Shield->GetOwner())
				|| Shield->GetShieldState() != EShieldState::Active || Shield->GetCurrentShields() <= 0.f)
			{
				continue;
			}
			const float ShieldsBefore = Shield->GetCurrentShields();
			FShieldDamageRequest Request;
			Request.BaseDamage = ShieldsBefore * ProbeDamageShare;
			Request.ImpactLocation = Shield->GetOwner()->GetActorLocation();
			const EShieldDamageResult Result = Shield->ApplyShieldDamage(Request);
			++InOutTotals.ShieldsHit;
			const bool bIsShieldChanged = Result != EShieldDamageResult::NotHandled
				|| not FMath::IsNearlyEqual(Shield->GetCurrentShields(), ShieldsBefore, HealthTolerance);
			InOutTotals.ShieldsChanged += bIsShieldChanged ? 1 : 0;
			return;
		}
	}

	/** @return Whether a module of this tank was hit; the tank needs a module with health left. */
	bool ProbeFirstModule(const ATankMaster& Tank, FUnitProbeTotals& InOutTotals)
	{
		UArmorCalculation* const Armor = Tank.GetVehicleModuleArmor();
		if (not IsValid(Armor))
		{
			return false;
		}
		for (int32 SlotIndex = 0; SlotIndex < VehicleModuleBalance::MaxModuleInstances; ++SlotIndex)
		{
			const FVehicleModuleSnapshot Before = Armor->GetModuleSnapshotForSlot(SlotIndex);
			if (not Before.bInstalled || Before.CurrentHp <= 0.f)
			{
				continue;
			}
			Armor->DamageModule(Before.ModuleId, Before.CurrentHp * ProbeDamageShare);
			const FVehicleModuleSnapshot After = Armor->GetModuleSnapshotForSlot(SlotIndex);
			++InOutTotals.ModulesHit;
			const bool bIsModuleChanged = After.State != Before.State
				|| not FMath::IsNearlyEqual(After.CurrentHp, Before.CurrentHp, HealthTolerance);
			InOutTotals.ModulesChanged += bIsModuleChanged ? 1 : 0;
			return true;
		}
		return false;
	}

	/** @brief Hits one module of the first living tank of the world that has one. */
	void ProbeOneVehicleModule(UWorld& World, FUnitProbeTotals& InOutTotals)
	{
		for (TActorIterator<ATankMaster> Iterator(&World); Iterator; ++Iterator)
		{
			ATankMaster* const Tank = *Iterator;
			if (RTSFunctionLibrary::RTSIsValid(Tank) && ProbeFirstModule(*Tank, InOutTotals))
			{
				return;
			}
		}
	}

	/**
	 * @brief Heals and hurts one unit, then tries to end it three ways (a fatal hit, the kill order, a crush for
	 * soldiers). With gate 3 closed the unit keeps its health and stays alive.
	 */
	void ProbeUnit(AActor& Actor, UHealthComponent& Health, FUnitProbeTotals& InOutTotals)
	{
		FDamageEvent DamageEvent;
		DamageEvent.DamageTypeClass = FRTSWeaponHelpers::GetDamageTypeClass(ERTSDamageType::Kinetic);
		const TWeakObjectPtr<AActor> WeakActor(&Actor);
		ProbeHeal(Health, InOutTotals);
		const float HealthBefore = Health.GetCurrentHealth();
		++InOutTotals.Probed;

		Actor.TakeDamage(HealthBefore * ProbeDamageShare, DamageEvent, nullptr, nullptr);
		const bool bIsHealthChanged = not WeakActor.IsValid()
			|| not FMath::IsNearlyEqual(Health.GetCurrentHealth(), HealthBefore, HealthTolerance);
		InOutTotals.HealthChanged += bIsHealthChanged ? 1 : 0;

		if (WeakActor.IsValid())
		{
			Actor.TakeDamage(Health.GetMaxHealth() * FatalDamageFactor, DamageEvent, nullptr, nullptr);
		}
		if (WeakActor.IsValid() && RTSFunctionLibrary::RTSIsValid(&Actor))
		{
			OrderDeathWithoutDamage(Actor);
		}
		ASquadUnit* const Soldier = WeakActor.IsValid() ? Cast<ASquadUnit>(&Actor) : nullptr;
		if (Soldier != nullptr && RTSFunctionLibrary::RTSIsValid(Soldier))
		{
			constexpr bool bMayScream = false;
			Soldier->OnRunOverByVehicle(nullptr, FVector::ForwardVector, bMayScream);
		}
		const bool bHasDied = not WeakActor.IsValid() || not RTSFunctionLibrary::RTSIsValid(&Actor)
			|| Health.GetCurrentHealth() <= 0.f;
		InOutTotals.Died += bHasDied ? 1 : 0;
	}

	FUnitProbeTotals ProbeUnitsOfWorld(UWorld& World)
	{
		// Chosen first: a unit that dies may take others with it (cargo, expansions), which must not shift the choice.
		TArray<TWeakObjectPtr<AActor>> Chosen;
		int32 ChosenPerKind[static_cast<int32>(EProbeKind::Count)] = {};
		for (TActorIterator<AActor> Iterator(&World); Iterator; ++Iterator)
		{
			AActor* const Actor = *Iterator;
			constexpr bool bWithPropsWithUnitHealth = true;
			const UHealthComponent* const Health = IsValid(Actor)
				                                       ? GetHealthOfLivingUnit(*Actor, bWithPropsWithUnitHealth)
				                                       : nullptr;
			if (Health == nullptr || Health->GetIsInvulnerable())
			{
				continue;
			}
			int32& Count = ChosenPerKind[static_cast<int32>(GetProbeKind(*Actor))];
			if (Count >= MaxProbedUnitsPerKind)
			{
				continue;
			}
			++Count;
			Chosen.Add(Actor);
		}
		FUnitProbeTotals Totals;
		// Before the kill attempts: on a build without the gate those leave nothing to hit.
		ProbeOneRaisedShield(World, Totals);
		ProbeOneVehicleModule(World, Totals);
		for (const TWeakObjectPtr<AActor>& WeakActor : Chosen)
		{
			constexpr bool bWithPropsWithUnitHealth = true;
			AActor* const Actor = WeakActor.Get();
			UHealthComponent* const Health = Actor != nullptr
				                                 ? GetHealthOfLivingUnit(*Actor, bWithPropsWithUnitHealth)
				                                 : nullptr;
			if (Health != nullptr)
			{
				ProbeUnit(*Actor, *Health, Totals);
			}
		}
		return Totals;
	}

	/** @return The first option of the trainer that trains a unit (no building expansion), or a None option. */
	FTrainingOption GetFirstUnitOption(const UTrainerComponent& Trainer, int32& OutIndex)
	{
		const TArray<FTrainingOption> Options = Trainer.GetTrainingOptions();
		for (int32 Index = 0; Index < Options.Num(); ++Index)
		{
			if (not Options[Index].IsNone() && Options[Index].UnitType != EAllUnitType::UNType_BuildingExpansion)
			{
				OutIndex = Index;
				return Options[Index];
			}
		}
		OutIndex = INDEX_NONE;
		return FTrainingOption();
	}

	/**
	 * @brief Queues one free item on trainers of this world that can train, as the command router does for a click.
	 * @param OwningPlayer Only trainers of this player; INDEX_NONE for any.
	 * @param OutSeen Trainers of the world that can train.
	 */
	void QueueProbeItems(UWorld& World, const int32 OwningPlayer, const int32 MaxTrainers,
	                     TArray<TWeakObjectPtr<UTrainerComponent>>& OutQueued, int32& OutSeen)
	{
		TArray<UTrainerComponent*> Trainers;
		for (TObjectIterator<UTrainerComponent> Iterator; Iterator; ++Iterator)
		{
			UTrainerComponent* const Trainer = *Iterator;
			if (not IsValid(Trainer) || Trainer->GetWorld() != &World || not IsValid(Trainer->GetOwner())
				|| not Trainer->GetIsAbleToTrain())
			{
				continue;
			}
			if (OwningPlayer != INDEX_NONE
				&& FRTSPlayers::GetOwningPlayerOfActor(Trainer->GetOwner()) != OwningPlayer)
			{
				continue;
			}
			Trainers.Add(Trainer);
		}
		// By path name (unique): the order objects are iterated in differs from run to run, the chosen trainers
		// must not.
		Trainers.Sort([](const UTrainerComponent& Left, const UTrainerComponent& Right)
		{
			return Left.GetPathName() < Right.GetPathName();
		});
		OutSeen = Trainers.Num();
		for (UTrainerComponent* const Trainer : Trainers)
		{
			if (OutQueued.Num() >= MaxTrainers || not Trainer->GetIsQueueEmpty())
			{
				continue;
			}
			FTrainingQueueItem Item;
			Item.ItemID = GetFirstUnitOption(*Trainer, Item.WidgetIndex);
			if (Item.ItemID.IsNone())
			{
				continue;
			}
			Item.TotalTrainingTime = ProbeTrainingSeconds;
			Item.RemainingTrainingTime = ProbeTrainingSeconds;
			Trainer->AddToQueue(Item);
			if (not Trainer->GetIsQueueEmpty())
			{
				OutQueued.Add(Trainer);
			}
		}
	}

	/**
	 * @return Whether the queue of this trainer has resources to pay from, asked as the trainer itself asks. A
	 * queue pays every second before it trains: without them it makes no progress, gate or no gate.
	 */
	bool GetCanTrainerPay(const UTrainerComponent& Trainer)
	{
		const int32 OwningPlayer = FRTSPlayers::GetOwningPlayerOfActor(Trainer.GetOwner());
		const int32 PayingPlayer = OwningPlayer == INDEX_NONE ? RTSPlayers::HumanPlayer : OwningPlayer;
		return FRTSPlayerStates::HasPlayerState(&Trainer, PayingPlayer)
			&& FRTSPlayerStates::GetResourceManagerOfPlayer(&Trainer, PayingPlayer) != nullptr;
	}

	ETechnology FindUnresearchedTechnology(const UPlayerTechManager& TechManager)
	{
		const UEnum* const TechnologyEnum = StaticEnum<ETechnology>();
		if (TechnologyEnum == nullptr)
		{
			return ETechnology::Tech_NONE;
		}
		// The last entry of a UENUM is its hidden _MAX value.
		for (int32 Index = 0; Index < TechnologyEnum->NumEnums() - 1; ++Index)
		{
			const ETechnology Technology = static_cast<ETechnology>(TechnologyEnum->GetValueByIndex(Index));
			if (Technology != ETechnology::Tech_NONE && not TechManager.HasTechResearched(Technology)
				&& not TechManager.GetIsResearchInProgress(Technology))
			{
				return Technology;
			}
		}
		return ETechnology::Tech_NONE;
	}

	/** @return Whether a research was asked for; OutAccepted is what the tech manager answered. */
	bool StartProbeResearch(UPlayerTechManager& TechManager, ETechnology& OutTechnology, bool& bOutAccepted)
	{
		bOutAccepted = false;
		OutTechnology = FindUnresearchedTechnology(TechManager);
		if (OutTechnology == ETechnology::Tech_NONE)
		{
			return false;
		}
		const TMap<ERTSResourceType, int32> NoCosts;
		bOutAccepted = TechManager.TryPayAndStartResearch(OutTechnology, NoCosts, ProbeResearchSeconds);
		return true;
	}

	RTSNetSmoke::FGateCheckResult MakeResult(const TCHAR* Name, const RTSNetSmoke::EGateCheckOutcome Outcome,
	                                         const FString& Details)
	{
		RTSNetSmoke::FGateCheckResult Result;
		Result.Name = Name;
		Result.Outcome = Outcome;
		Result.Details = Details;
		return Result;
	}

	RTSNetSmoke::EGateCheckOutcome GetOutcome(const bool bHasFailed, const bool bCouldShowAnything)
	{
		using RTSNetSmoke::EGateCheckOutcome;
		if (bHasFailed)
		{
			return EGateCheckOutcome::Failed;
		}
		return bCouldShowAnything ? EGateCheckOutcome::Passed : EGateCheckOutcome::Vacuous;
	}
}

void RTSNetSmoke::BeginClientGateWatch(UWorld& World, FClientGateWatch& Watch)
{
	using namespace RTSNetSmokeGateProbesPrivate;
	if (Watch.bHasBegun)
	{
		return;
	}
	Watch.bHasBegun = true;
	Watch.World = &World;
	Watch.Counts = MakeShared<FClientGateWatchCounts>();
	Watch.Counts->bIsWatching = true;
	Watch.SpawnWatch = MakeShared<FClientSpawnWatch>();
	BeginClientSpawnWatch(World, *Watch.SpawnWatch);
	const TSharedPtr<FClientGateWatchCounts> Counts = Watch.Counts;
	const TWeakObjectPtr<UWorld> WeakWorld(&World);
	Watch.DamageAppliedHandle = FDamageMapTestHooks::OnDamageApplied().AddLambda(
		[Counts, WeakWorld](const FMapTestDamageReport& Report)
		{
			const AActor* const Victim = Report.Victim.Get();
			if (not Counts->bIsWatching || Victim == nullptr || Victim->GetWorld() != WeakWorld.Get())
			{
				return;
			}
			++Counts->DamageReports;
			Counts->KillReports += Report.bKilled ? 1 : 0;
		});
	// A unit that is removed is told apart here: it died first (the death path ran) or it was only taken away.
	Watch.ActorDestroyedHandle = World.AddOnActorDestroyedHandler(FOnActorDestroyed::FDelegate::CreateLambda(
		[Counts](AActor* Actor)
		{
			if (not Counts->bIsWatching || Actor == nullptr || Counts->WatchedUnits.Remove(FObjectKey(Actor)) == 0)
			{
				return;
			}
			int32& Count = Actor->IsUnitAlive() ? Counts->RemovedWhileAlive : Counts->RemovedAfterDeath;
			++Count;
		}));

	for (TActorIterator<AActor> Iterator(&World); Iterator; ++Iterator)
	{
		AActor* const Actor = *Iterator;
		if (not IsValid(Actor))
		{
			continue;
		}
		constexpr bool bWithPropsWithUnitHealth = false;
		if (const UHealthComponent* const Health = GetHealthOfLivingUnit(*Actor, bWithPropsWithUnitHealth))
		{
			FWatchedUnitHealth& Watched = Watch.UnitsAliveAtBegin.AddDefaulted_GetRef();
			Watched.Unit = Actor;
			Watched.HealthAtBegin = Health->GetCurrentHealth();
			Watched.MaxHealthAtBegin = Health->GetMaxHealth();
			Counts->WatchedUnits.Add(FObjectKey(Actor));
		}
		if (const ANomadicVehicle* const Nomadic = Cast<ANomadicVehicle>(Actor))
		{
			Watch.NomadicStatusAtBegin.Emplace(Actor, static_cast<int32>(Nomadic->GetNomadicStatus()));
		}
	}

	// The human player's trainers only: an AI trainer on this client may empty its own queue.
	QueueProbeItems(World, RTSPlayers::HumanPlayer, MaxProbedTrainers, Watch.TrainersWithQueuedItem,
	                Watch.TrainersSeen);

	Watch.TechManager = FRTS_Statics::GetPlayerTechManager(&World);
	if (UPlayerTechManager* const TechManager = Watch.TechManager.Get())
	{
		ETechnology Technology = ETechnology::Tech_NONE;
		if (StartProbeResearch(*TechManager, Technology, Watch.bResearchWasAccepted))
		{
			Watch.ProbedTechnology = static_cast<int32>(Technology);
		}
	}

	if (const UPlayerResourceManager* const ResourceManager = FRTS_Statics::GetPlayerResourceManager(&World))
	{
		for (const ERTSResourceType Resource : WatchedResources)
		{
			Watch.ResourceAmountsAtBegin.Emplace(static_cast<int32>(Resource),
			                                     ResourceManager->GetResourceAmount(Resource));
		}
	}
}

void RTSNetSmoke::ReleaseClientGateWatch(FClientGateWatch& Watch)
{
	if (Watch.Counts.IsValid())
	{
		Watch.Counts->bIsWatching = false;
	}
	if (Watch.DamageAppliedHandle.IsValid())
	{
		FDamageMapTestHooks::OnDamageApplied().Remove(Watch.DamageAppliedHandle);
		Watch.DamageAppliedHandle.Reset();
	}
	UWorld* const World = Watch.World.Get();
	if (World != nullptr && Watch.ActorDestroyedHandle.IsValid())
	{
		World->RemoveOnActorDestroyedHandler(Watch.ActorDestroyedHandle);
	}
	Watch.ActorDestroyedHandle.Reset();
	if (Watch.SpawnWatch.IsValid())
	{
		ReleaseClientSpawnWatch(*Watch.SpawnWatch);
	}
}

void RTSNetSmoke::EndClientGateWatch(UWorld& World, FClientGateWatch& Watch, TArray<FGateCheckResult>& OutResults,
                                     TArray<FString>& OutNotes)
{
	using namespace RTSNetSmokeGateProbesPrivate;
	if (not Watch.bHasBegun)
	{
		const FString NotBegun = TEXT("the watch never began: the run was shorter than its start delay");
		for (const TCHAR* Name : {
			     TEXT("gate3_no_health_changed_on_client_by_itself"),
			     TEXT("gate3_no_health_gained_on_client_by_itself"), TEXT("gate3_no_unit_died_on_client_by_itself"),
			     TEXT("gate4_no_training_progress_on_client"), TEXT("gate4_no_construction_progress_on_client"),
			     TEXT("gate4_no_research_progress_on_client"), TEXT("gate4_no_resource_income_on_client")
		     })
		{
			OutResults.Add(MakeResult(Name, EGateCheckOutcome::Vacuous, NotBegun));
		}
		for (const FString& Name : GetSpawnAndOverlapCheckNames())
		{
			OutResults.Add(MakeResult(*Name, EGateCheckOutcome::Vacuous, NotBegun));
		}
		return;
	}

	// ---- Gate 3: what happened by itself, read before the client tries anything.
	// The listeners stop here, so what the client tries below is not counted as "by itself".
	ReleaseClientGateWatch(Watch);
	// Gate 5 is read here too, before the client's own tries; its results are reported after those of gate 4.
	TArray<FGateCheckResult> SpawnResults;
	JudgeClientSpawning(World, *Watch.SpawnWatch, SpawnResults);
	const FClientGateWatchCounts& Counts = *Watch.Counts;
	// Died: the death path ran (still in the world as a dead unit, or removed after its death). A unit that was
	// removed while it still counted as alive did not die; that is spawning and despawning, reported as a note.
	int32 DiedByItself = Counts.RemovedAfterDeath;
	int32 LostHealthByItself = 0;
	int32 GainedHealthByItself = 0;
	int32 MaxHealthChanged = 0;
	for (const FWatchedUnitHealth& Watched : Watch.UnitsAliveAtBegin)
	{
		AActor* const Unit = Watched.Unit.Get();
		if (Unit == nullptr)
		{
			continue;
		}
		if (not Unit->IsUnitAlive())
		{
			++DiedByItself;
			continue;
		}
		const UHealthComponent* const Health = Unit->FindComponentByClass<UHealthComponent>();
		if (Health == nullptr)
		{
			continue;
		}
		if (not FMath::IsNearlyEqual(Health->GetMaxHealth(), Watched.MaxHealthAtBegin, HealthTolerance))
		{
			++MaxHealthChanged;
			continue;
		}
		const float HealthNow = Health->GetCurrentHealth();
		LostHealthByItself += HealthNow < Watched.HealthAtBegin - HealthTolerance ? 1 : 0;
		GainedHealthByItself += HealthNow > Watched.HealthAtBegin + HealthTolerance ? 1 : 0;
	}
	// Then the client tries: a heal, damage, a fatal hit, the kill order, a crush, shield and module damage.
	const FUnitProbeTotals Probe = ProbeUnitsOfWorld(World);

	const bool bHasLostHealth = Counts.DamageReports > 0 || LostHealthByItself > 0 || Probe.HealthChanged > 0
		|| Probe.ShieldsChanged > 0 || Probe.ModulesChanged > 0;
	OutResults.Add(MakeResult(
		TEXT("gate3_no_health_changed_on_client_by_itself"),
		GetOutcome(bHasLostHealth, Probe.Probed > 0),
		FString::Printf(TEXT("watched=%d damage_applied_by_itself=%d lost_health_by_itself=%d "
			                "units_hit_by_the_test=%d of_those_lost_health=%d shields_hit=%d shields_changed=%d "
			                "modules_hit=%d modules_changed=%d"),
		                Watch.UnitsAliveAtBegin.Num(), Counts.DamageReports, LostHealthByItself, Probe.Probed,
		                Probe.HealthChanged, Probe.ShieldsHit, Probe.ShieldsChanged, Probe.ModulesHit,
		                Probe.ModulesChanged)));
	OutResults.Add(MakeResult(
		TEXT("gate3_no_health_gained_on_client_by_itself"),
		GetOutcome(GainedHealthByItself > 0 || Probe.Healed > 0, Probe.HealTried > 0),
		FString::Printf(TEXT("watched=%d gained_health_by_itself=%d units_healed_by_the_test=%d of=%d"),
		                Watch.UnitsAliveAtBegin.Num(), GainedHealthByItself, Probe.Healed, Probe.HealTried)));
	OutResults.Add(MakeResult(
		TEXT("gate3_no_unit_died_on_client_by_itself"),
		GetOutcome(Counts.KillReports > 0 || DiedByItself > 0 || Probe.Died > 0, Probe.Probed > 0),
		FString::Printf(TEXT("watched=%d died_by_itself=%d kills_by_damage=%d units_killed_by_the_test=%d of=%d "
			                "removed_without_death=%d"),
		                Watch.UnitsAliveAtBegin.Num(), DiedByItself, Counts.KillReports, Probe.Died, Probe.Probed,
		                Counts.RemovedWhileAlive)));
	OutNotes.Add(FString::Printf(
		TEXT("client_units_removed_without_death=%d (taken out of the world while alive: no death was decided, "
			"so no gate 3 failure; judged by gate5_no_gameplay_actor_removed_on_client_by_itself)"),
		Counts.RemovedWhileAlive));
	OutNotes.Add(FString::Printf(
		TEXT("client_units_with_changed_max_health=%d (their health was rescaled with the maximum; not judged "
			"by the health checks)"), MaxHealthChanged));

	// ---- Gate 4: training. Every trainer of the world is read, not only the ones that took the test's item.
	int32 TrainersWithProgress = 0;
	for (TObjectIterator<UTrainerComponent> Iterator; Iterator; ++Iterator)
	{
		const UTrainerComponent* const Trainer = *Iterator;
		float Progress = 0.f;
		if (IsValid(Trainer) && Trainer->GetWorld() == &World && Trainer->GetActiveTrainingProgress(Progress)
			&& Progress > 0.f)
		{
			++TrainersWithProgress;
		}
	}
	int32 QueuedItemsGone = 0;
	int32 QueuedItemsLeft = 0;
	int32 TrainersThatCanPay = 0;
	for (const TWeakObjectPtr<UTrainerComponent>& Trainer : Watch.TrainersWithQueuedItem)
	{
		if (not Trainer.IsValid())
		{
			continue;
		}
		// An item that left the queue was trained to its end or removed by the requirement check.
		QueuedItemsGone += Trainer->GetIsQueueEmpty() ? 1 : 0;
		QueuedItemsLeft += Trainer->GetIsQueueEmpty() ? 0 : 1;
		TrainersThatCanPay += GetCanTrainerPay(*Trainer) ? 1 : 0;
	}
	// Says something only when a trainer that took the item could also have paid for it.
	OutResults.Add(MakeResult(
		TEXT("gate4_no_training_progress_on_client"),
		GetOutcome(TrainersWithProgress > 0 || QueuedItemsGone > 0, TrainersThatCanPay > 0),
		FString::Printf(TEXT("trainers=%d took_the_test_item=%d of_those_can_pay=%d with_progress=%d "
			                "test_items_gone=%d"),
		                Watch.TrainersSeen, Watch.TrainersWithQueuedItem.Num(), TrainersThatCanPay,
		                TrainersWithProgress, QueuedItemsGone)));
	OutNotes.Add(FString::Printf(
		TEXT("client_test_items_left_in_queues=%d (queued by the test on the client's own trainers; they stay "
			"there untouched until the client quits)"), QueuedItemsLeft));

	// ---- Gate 4: construction. Watched only: a client's truck cannot be ordered to deploy without its controller.
	int32 NomadicChanged = 0;
	for (const TPair<TWeakObjectPtr<AActor>, int32>& Entry : Watch.NomadicStatusAtBegin)
	{
		const ANomadicVehicle* const Nomadic = Cast<ANomadicVehicle>(Entry.Key.Get());
		NomadicChanged += (Nomadic != nullptr && static_cast<int32>(Nomadic->GetNomadicStatus()) != Entry.Value)
			                  ? 1
			                  : 0;
	}
	OutResults.Add(MakeResult(
		TEXT("gate4_no_construction_progress_on_client"),
		// Vacuous on purpose while the client only watches: see the note of this step.
		GetOutcome(NomadicChanged > 0, false),
		FString::Printf(TEXT("nomadic_vehicles=%d changed_status=%d watched_only=1"),
		                Watch.NomadicStatusAtBegin.Num(), NomadicChanged)));

	// ---- Gate 4: research.
	const UPlayerTechManager* const TechManager = Watch.TechManager.Get();
	const ETechnology ProbedTechnology = static_cast<ETechnology>(Watch.ProbedTechnology);
	const bool bHasAskedResearch = TechManager != nullptr && ProbedTechnology != ETechnology::Tech_NONE;
	const bool bIsResearchRunningOrDone = bHasAskedResearch
		&& (TechManager->GetIsResearchInProgress(ProbedTechnology) || TechManager->HasTechResearched(ProbedTechnology));
	OutResults.Add(MakeResult(
		TEXT("gate4_no_research_progress_on_client"),
		GetOutcome(Watch.bResearchWasAccepted || bIsResearchRunningOrDone, bHasAskedResearch),
		FString::Printf(TEXT("tech_manager=%d asked=%d accepted=%d running_or_done=%d"), TechManager != nullptr ? 1 : 0,
		                bHasAskedResearch ? 1 : 0, Watch.bResearchWasAccepted ? 1 : 0,
		                bIsResearchRunningOrDone ? 1 : 0)));

	// ---- Gate 4: resource income. Watched only: converters, supply trucks and harvesters start by themselves.
	const UPlayerResourceManager* const ResourceManager = FRTS_Statics::GetPlayerResourceManager(&World);
	int32 ResourcesChanged = 0;
	if (ResourceManager != nullptr)
	{
		for (const TPair<int32, int32>& Entry : Watch.ResourceAmountsAtBegin)
		{
			const int32 Amount = ResourceManager->GetResourceAmount(static_cast<ERTSResourceType>(Entry.Key));
			ResourcesChanged += Amount != Entry.Value ? 1 : 0;
		}
	}
	const bool bCouldWatchResources = ResourceManager != nullptr && Watch.ResourceAmountsAtBegin.Num() > 0;
	OutResults.Add(MakeResult(
		TEXT("gate4_no_resource_income_on_client"),
		GetOutcome(ResourcesChanged > 0, bCouldWatchResources),
		FString::Printf(TEXT("resource_manager=%d resources_watched=%d changed=%d"), ResourceManager != nullptr ? 1 : 0,
		                Watch.ResourceAmountsAtBegin.Num(), ResourcesChanged)));

	// ---- Gates 5 and 6: the client tries a removal and overlaps, last, so nothing above sees their effects.
	FGateCheckResult OverlapResult;
	ProbeClientRemovalAndOverlaps(World, SpawnResults, OverlapResult);
	OutResults.Append(SpawnResults);
	OutResults.Add(OverlapResult);
}

FString RTSNetSmoke::StartHostTimerActivity(UWorld& World)
{
	using namespace RTSNetSmokeGateProbesPrivate;
	TArray<TWeakObjectPtr<UTrainerComponent>> Queued;
	int32 TrainersSeen = 0;
	constexpr int32 MaxHostTrainers = 1;
	QueueProbeItems(World, RTSPlayers::HumanPlayer, MaxHostTrainers, Queued, TrainersSeen);
	const UTrainerComponent* const Trainer = Queued.Num() > 0 ? Queued[0].Get() : nullptr;
	// No research on the host: the technology effects are Blueprint data per faction, and a technology without
	// an effect there reports an error when it completes.
	return FString::Printf(TEXT("host_timer_activity trainers=%d training_started=%d trainer=%s research=skipped"),
	                       TrainersSeen, Queued.Num(),
	                       Trainer != nullptr ? *GetNameSafe(Trainer->GetOwner()) : TEXT("none"));
}

#endif // RTS_WITH_MAP_TESTS
