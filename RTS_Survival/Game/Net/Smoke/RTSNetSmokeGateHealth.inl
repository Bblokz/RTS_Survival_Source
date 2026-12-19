// Copyright (C) Bas Blokzijl - All rights reserved.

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
	int32 LostHealthByItself = Counts.UnexpectedLosses;
	int32 GainedHealthByItself = Counts.UnexpectedGains;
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
			DiedByItself += Counts.HostDeaths.Contains(FObjectKey(Unit)) ? 0 : 1;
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
		}
		const float Expected = Counts.ExpectedHealth.FindRef(FObjectKey(Unit));
		const float HealthNow = Health->GetCurrentHealth();
		LostHealthByItself += HealthNow < Expected - HealthTolerance ? 1 : 0;
		GainedHealthByItself += HealthNow > Expected + HealthTolerance ? 1 : 0;
	}
	// Then the client tries: a heal, damage, a fatal hit, the kill order, a crush, shield and module damage.
	const FUnitProbeTotals Probe = ProbeUnitsOfWorld(World);

	const bool bHasLostHealth = Counts.DamageReports > 0 || LostHealthByItself > 0 || Probe.HealthChanged > 0
		|| Probe.ShieldsChanged > 0 || Probe.ModulesChanged > 0;
	OutResults.Add(MakeResult(
		TEXT("gate3_no_health_changed_on_client_by_itself"),
		GetOutcome(bHasLostHealth, Probe.Probed > 0),
		FString::Printf(TEXT("watched=%d damage_applied_by_itself=%d lost_health_by_itself=%d told_by_host=%d "
			                "units_hit_by_the_test=%d of_those_lost_health=%d shields_hit=%d shields_changed=%d "
			                "modules_hit=%d modules_changed=%d"),
		                Watch.UnitsAliveAtBegin.Num(), Counts.DamageReports, LostHealthByItself, Counts.HostLosses, Probe.Probed,
		                Probe.HealthChanged, Probe.ShieldsHit, Probe.ShieldsChanged, Probe.ModulesHit,
		                Probe.ModulesChanged)));
	OutResults.Add(MakeResult(
		TEXT("gate3_no_health_gained_on_client_by_itself"),
		GetOutcome(GainedHealthByItself > 0 || Probe.Healed > 0, Probe.HealTried > 0),
		FString::Printf(TEXT("watched=%d gained_health_by_itself=%d told_by_host=%d units_healed_by_the_test=%d of=%d"),
		                Watch.UnitsAliveAtBegin.Num(), GainedHealthByItself, Counts.HostGains, Probe.Healed, Probe.HealTried)));
	OutResults.Add(MakeResult(
		TEXT("gate3_no_unit_died_on_client_by_itself"),
		GetOutcome(Counts.KillReports > 0 || DiedByItself > 0 || Probe.Died > 0, Probe.Probed > 0),
		FString::Printf(TEXT("watched=%d died_by_itself=%d told_by_host=%d kills_by_damage=%d units_killed_by_the_test=%d of=%d "
			                "removed_without_death=%d"),
		                Watch.UnitsAliveAtBegin.Num(), DiedByItself, Counts.HostDeaths.Num(), Counts.KillReports, Probe.Died, Probe.Probed,
		                Counts.RemovedWhileAlive)));
	OutNotes.Add(FString::Printf(
		TEXT("client_units_removed_without_death=%d (taken out of the world while alive: no death was decided, "
			"so no gate 3 failure; judged by gate5_no_gameplay_actor_removed_on_client_by_itself)"),
		Counts.RemovedWhileAlive));
	OutNotes.Add(FString::Printf(
		TEXT("client_units_with_changed_max_health=%d (checked against the last host application)"), MaxHealthChanged));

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

	// ---- Gate 4: construction. Check both sides of each replicated transition and the final interval.
	int32 NomadicChanged = Watch.LocalDeploymentChanges;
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
	const auto* OwnerSession = FRTSOwnerSession::Find(&World);
	const auto* Received = OwnerSession && OwnerSession->Mirror.Ready() ? &OwnerSession->Mirror.Frame() : nullptr;
	int32 ResourcesChanged = 0;
	if (ResourceManager != nullptr)
	{
		for (const TPair<int32, int32>& Entry : Watch.ResourceAmountsAtBegin)
		{
			const int32 Amount = ResourceManager->GetResourceAmount(static_cast<ERTSResourceType>(Entry.Key));
			const auto* Confirmed = Received ? Received->Values.Find({EOwnerField::Resource, 0, uint32(Entry.Key)}) : nullptr;
			ResourcesChanged += Amount != (Confirmed ? Confirmed->Amount : Entry.Value) ? 1 : 0;
		}
	}
	const bool bCouldWatchResources = ResourceManager != nullptr && Watch.ResourceAmountsAtBegin.Num() > 0;
	OutResults.Add(MakeResult(
		TEXT("gate4_no_resource_income_on_client"),
		GetOutcome(ResourcesChanged > 0, bCouldWatchResources),
		FString::Printf(TEXT("resource_manager=%d resources_watched=%d changed=%d revision=%u"), ResourceManager != nullptr ? 1 : 0,
		                Watch.ResourceAmountsAtBegin.Num(), ResourcesChanged, Received ? Received->Revision : 0u)));

	// ---- Gates 5 and 6: the client tries a removal and overlaps, last, so nothing above sees their effects.
	FGateCheckResult OverlapResult;
	ProbeClientRemovalAndOverlaps(World, SpawnResults, OverlapResult);
	OutResults.Append(SpawnResults);
	OutResults.Add(OverlapResult);
}
