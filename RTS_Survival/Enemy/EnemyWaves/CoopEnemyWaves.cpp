#include "RTS_Survival/Game/Coop/Enemy/Policy/CoopEnemyPolicy.h"
#include "RTS_Survival/Game/Coop/Enemy/Claims/CoopVehicleRescue.h"
#include "AI/Navigation/NavigationTypes.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopCosts.h"
#include "Sound/SoundAttenuation.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyFormationController/EnemyFormationController.h"
#include "CoopWavePath.h"
#include "AttackRoute/EnemyAttackRoute.h"
#include "AttackRoute/CoopRouteWork.h"
#include "WaveSpawner/EnemyWaveSpawner.h"

void FCoopEnemyPolicy::Ground(FCoopScriptJob& Job, const uint8 Owner)
{
	if (Job.Spec.bAddsSupply && Job.Spawning.IsEmpty() && GetIsValidController())
	{
		const int32 Missing = Job.Reserved.Num() - M_Controller->GetEnemyWaveSupply();
		if (Missing > 0)
		{
			M_Controller->AddToWaveSupply(Missing);
		}
	}
	const auto Tickets = Job.Reserved;
	for (const uint64 Key : Tickets)
	{
		if (Job.Spawning.Contains(Key) || (Owner && Owner != M_Claims.Rows.FindRef(Key).Charge.Owner))
		{
			continue;
		}
		// Reserve the whole batch but give the wave controller only one new
		// construction job per simulation tick, even across competing sources.
		if (M_GroundTick == M_Tick)
		{
			return;
		}
		M_GroundTick = M_Tick;
		SpawnGround(Job, Key);
		return;
	}
}

void FCoopEnemyPolicy::SpawnGround(FCoopScriptJob& Job, const uint64 Key)
{
	const auto Row = M_Claims.Rows.FindRef(Key);
	if (not GetIsValidController() || not Row.Charge.Ticket || M_Controller->GetEnemyWaveSupply() <= 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("COOP_ENEMY spawn waits source=%s ticket=%llu supply=%d"), *Job.Spec.Id.ToString(),
			Row.Charge.Ticket, GetIsValidController() ? M_Controller->GetEnemyWaveSupply() : INDEX_NONE);
		Job.Retry = M_Now + 1000;
		return;
	}
	if (not Row.OverrideClass.IsExplicitlyNull())
	{
		Job.Spawning.Add(Key);
		M_Controller->SetEnemyWaveSupply(M_Controller->GetEnemyWaveSupply() - 1);
		AActor* Unit = Row.OverrideClass.IsValid() ? FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			*M_Controller->GetWorld(),Row.OverrideClass.Get(),FTransform(Row.Spawn),CoopEnemy::Soviet) : nullptr;
		if (not IsValid(Unit) && GetIsValidController())
		{
			M_Controller->AddToWaveSupply(1);
		}
		Delivered(Job.Spec.Id,Key,Unit);
		return;
	}
	FAttackWaveRequest Request;
	// A positive delay selects the wave controller's world timer instead of
	// constructing actors synchronously in StartWaveFromRequest. It pauses with the world.
	constexpr float DeferredIterationSeconds = 0.001f;
	Request.FirstIterationDelay = DeferredIterationSeconds;
	Request.Movement = EAttackWaveMovement::Formation;
	Request.Waypoints = {Row.Spawn};
	auto& Element = Request.WaveElements.AddDefaulted_GetRef();
	Element.SpawnLocation = Row.Spawn;
	Element.UnitOptions.Add(Row.Type);
	Job.Spawning.Add(Key);
	const TWeakPtr<FCoopEnemyPolicy> Weak = AsShared();
	const FName Id = Job.Spec.Id;
	Request.OnUnitsSpawned.BindSP(AsShared(), &FCoopEnemyPolicy::GroundSpawned, Id, Key);
	Request.OnWaveEnded.BindLambda([Weak,Id,Key](int32)
	{
		const auto Policy = Weak.Pin();
		if (Policy && Policy->bM_Running)
		{
			Policy->Delivered(Id,Key,nullptr);
		}
	});
	if (M_Controller->StartWaveFromRequest(Request) == INDEX_NONE)
	{
		Delivered(Id,Key,nullptr);
	}
}

void FCoopEnemyPolicy::GroundSpawned(int32, const TArray<AActor*>& Units, const FName Source, const uint64 Key)
{
	RTS_COOP_COST(Policy);
	if (bM_Running && Units.Num() == 1)
	{
		Delivered(Source, Key, Units[0]);
	}
}

bool FCoopEnemyPolicy::BatchReady(const FCoopScriptJob& Job) const
{
	for (const uint64 Key : Job.Batch)
	{
		const auto Claim = M_Claims.Rows.FindRef(Key);
		const auto* Squad = Cast<ASquadController>(Claim.Actor.Get());
		if (IsValid(Squad) && not Squad->GetIsSquadFullyLoadedAndInitialized())
		{
			return false;
		}
	}
	return true;
}

void FCoopEnemyPolicy::ReleaseBatch(FCoopScriptJob& Job)
{
	if (Job.Spec.Kind == ECoopSource::Sortie || Job.Spec.Kind == ECoopSource::Air || not GetIsValidController())
	{
		return;
	}
	TArray<AActor*> Units;
	TArray<uint64> First;
	TArray<uint64> Second;
	for (const uint64 Key : Job.Batch)
	{
		auto* Claim = M_Claims.Rows.Find(Key);
		if (not Claim || not Claim->Actor.IsValid())
		{
			continue;
		}
		Units.Add(Claim->Actor.Get());
		if (Claim->Issuer == ECoopIssuer::ScriptAttack)
		{
			const uint8 Owner = M_Pressure.Alive == CoopEnemy::Both ? Claim->Charge.Owner : M_Pressure.Alive;
			(Owner == 1 ? First : Second).Add(Key);
		}
	}
	if (auto* Spawner = Job.Spec.Ground.Get())
	{
		Spawner->M_EnemyController = M_Controller.Get();
		auto& Bucket = Quiet() ? Spawner->M_SpawnedUnits : Spawner->M_ReleasedUnits;
		for (AActor* Unit : Units)
		{
			Bucket.AddUnique(Unit);
		}
		++Spawner->M_SpawnedWaveCount;
	}
	if (not First.IsEmpty() || not Second.IsEmpty())
	{
		RecordDeparture(Job.Spec, First, 1);
		RecordDeparture(Job.Spec, Second, 2);
		Dispatch(First,1);
		Dispatch(Second,2);
		return;
	}
	if (not Quiet() || Job.Spec.Kind == ECoopSource::Post || Units.IsEmpty())
	{
		return;
	}
	if (Job.Spec.bEscort)
	{
		if (auto* Fallback = UEnemyFallbackSubsystem::GetEnemyFallbackSubsystem(M_Controller.Get()))
		{
			Fallback->WatchVehicleEscortedGroup(Units);
		}
	}
	Dispatch(Job.Batch,0);
}

void FCoopEnemyPolicy::RecordDeparture(const FCoopSourceSpec& Spec, const TArray<uint64>& Tickets, const uint8 Seat)
{
	if (Tickets.IsEmpty())
	{
		return;
	}
	// Sources that split between the seats march as two columns, so each gets its own marker.
	auto& Departure = M_Departures.AddDefaulted_GetRef();
	Departure.Kind = Spec.Kind;
	Departure.Source = Spec.Id;
	Departure.Seat = Seat;
	Departure.Tickets = Tickets;
	for (const uint64 Ticket : Tickets)
	{
		const auto* Claim = M_Claims.Rows.Find(Ticket);
		if (Claim && Claim->bBoss)
		{
			Departure.Boss = Ticket;
		}
	}
}

void FCoopEnemyPolicy::Dispatch(const TArray<uint64>& Tickets, const uint8 Seat, const bool bResume)
{
	if (Tickets.IsEmpty() || not GetIsValidController() || (Seat && not (M_Pressure.Alive & Seat)))
	{
		return;
	}
	if (not Seat)
	{
		IssueFormation(Tickets, Seat, {});
		return;
	}
	auto Work = MakeShared<FCoopRouteWork>();
	FVector Centre = FVector::ZeroVector;
	for (const uint64 Ticket : Tickets)
	{
		const auto* Claim = M_Claims.Rows.Find(Ticket);
		if (not Claim || not Claim->Actor.IsValid() || M_Routing.Contains(Ticket))
		{
			continue;
		}
		FCoopVehicleRescue::KeepClearOfParked(*Claim->Actor.Get());
		Centre += SkirmishUnitOrders::GetUnitLocation(*Claim->Actor.Get());
		Work->Tickets.Add(Ticket);
		M_Routing.Add(Ticket);
	}
	if (Work->Tickets.IsEmpty())
	{
		return;
	}
	Centre /= Work->Tickets.Num();
	Work->Seat = Seat;
	Work->Target = M_Map.HQ(Seat);
	Work->Route = M_Map.Route(M_Claims.Rows.FindChecked(Work->Tickets[0]).Source, Centre, Seat);
	if (bResume)
	{
		FCoopRouteWork::SkipPassed(Work->Route, Centre, Work->Target);
	}
	// A synthetic start preserves authored waypoints when the final leg needs no intermediate points.
	Work->Route.Insert(Centre, 0);
	Work->StartCount = Work->Route.Num();
	M_Routes.Add(Work);
}

bool FCoopEnemyPolicy::AdvanceFirstMove()
{
	RTS_COOP_COST(Policy);
	bM_IssuingMoves = false;
	auto* Controller = M_Controller->GetEnemyFormationController();
	if (not IsValid(Controller) || not Controller->M_StartingWave.IsSet())
	{
		M_FirstMoves.Reset();
		return false;
	}
	const int32 Id = Controller->M_StartingWave.GetValue();
	auto* Formation = Controller->M_ActiveFormations.Find(Id);
	if (not Formation || Formation->FormationWaypoints.IsEmpty() || Formation->FormationWaypointDirections.IsEmpty())
	{
		Controller->M_StartingWave.Reset();
		M_FirstMoves.Reset();
		return true;
	}
	if (M_FirstMoves.IsEmpty())
	{
		for (auto& Member : Formation->FormationUnits)
		{
			if (Member.IsValidFormationUnit())
			{
				M_FirstMoves.Add(Member.Unit->GetOwnerActor());
			}
		}
	}
	// Re-resolve membership after deaths, retreat and handoff. Never retain formation storage across ticks.
	AActor* Next = M_FirstMoves.IsEmpty() ? nullptr : M_FirstMoves[0].Get();
	if (not M_FirstMoves.IsEmpty())
	{
		M_FirstMoves.RemoveAt(0, 1, EAllowShrinking::No);
	}
	bM_IssuingMoves = not M_FirstMoves.IsEmpty();
	if (not bM_IssuingMoves)
	{
		Controller->M_StartingWave.Reset();
	}
	for (auto& Member : Formation->FormationUnits)
	{
		if (Next && Member.IsValidFormationUnit() && Member.Unit->GetOwnerActor() == Next)
		{
			if (not M_WavePath)
			{
				M_WavePath = MakeShared<FCoopWavePath>();
			}
			const auto Work = M_WavePath;
			Work->Issue(*Next, [&]()
			{
				Controller->MoveUnitToWayPoint(Member, Formation->FormationWaypoints[0],
					Formation->FormationWaypointDirections[0], Id);
			});
			break;
		}
	}
	return true;
}

void FCoopEnemyPolicy::AdvanceRoute()
{
	RTS_COOP_COST(Policy);
	if ((M_Routes.IsEmpty() && not bM_IssuingMoves) || not GetIsValidController())
	{
		return;
	}
	if ((bM_IssuingMoves && AdvanceFirstMove()) || M_Routes.IsEmpty())
	{
		return;
	}
	const auto Work = M_Routes[0];
	const bool bAlive = (M_Pressure.Alive & Work->Seat) != 0;
	if (bAlive && not Work->bRouteReady)
	{
		Work->bRouteReady = Work->Advance(M_Controller.Get());
		return;
	}
	if (bAlive && Work->Tickets.IsValidIndex(Work->NextDetach))
	{
		const auto Claim = M_Claims.Rows.FindRef(Work->Tickets[Work->NextDetach++]);
		auto* Unit = Claim.Actor.Get();
		if (Claim.Issuer != ECoopIssuer::Army && UEnemyFallbackSubsystem::GetIsUnitActorAlive(Unit)
			&& (Claim.Issuer == ECoopIssuer::ScriptAttack || Watched(Unit)))
		{
			Detach(*Unit);
		}
		return;
	}
	M_Routes.RemoveAt(0);
	for (const uint64 Ticket : Work->Tickets)
	{
		M_Routing.Remove(Ticket);
	}
	Work->Tickets.RemoveAll([this](const uint64 Ticket)
	{
		const auto* Claim = M_Claims.Rows.Find(Ticket);
		return not Claim || not Claim->Actor.IsValid() || Claim->Issuer == ECoopIssuer::Army;
	});
	if (Work->Tickets.IsEmpty() || not M_Pressure.Alive)
	{
		return;
	}
	if (not bAlive)
	{
		constexpr bool bUnderWay = true;
		Dispatch(Work->Tickets, M_Pressure.Alive, bUnderWay);
		return;
	}
	auto* Controller = M_Controller->GetEnemyFormationController();
	if (not IsValid(Controller))
	{
		return;
	}
	TGuardValue<bool> Defer(Controller->bM_DeferWaveStart, true);
	IssueFormation(Work->Tickets, Work->Seat, MoveTemp(Work->Route));
	bM_IssuingMoves = Controller->M_StartingWave.IsSet();
}

void FCoopEnemyPolicy::IssueFormation(const TArray<uint64>& Tickets, const uint8 Seat, TArray<FVector> RoutePoints)
{
	TArray<ASquadController*> Squads;
	TArray<ATankMaster*> Tanks;
	const auto Job = M_Jobs.FindRef(M_Claims.Rows.FindRef(Tickets[0]).Source);
	if (not Job)
	{
		return;
	}
	const FVector Target = Seat && not RoutePoints.IsEmpty() ? RoutePoints.Last() : FVector::ZeroVector;
	FVector Centre = FVector::ZeroVector;
	for (const uint64 Key : Tickets)
	{
		const auto Snapshot = M_Claims.Rows.FindRef(Key);
		AActor* Unit = Snapshot.Actor.Get();
		if (not UEnemyFallbackSubsystem::GetIsUnitActorAlive(Unit)
			|| (Snapshot.Issuer != ECoopIssuer::ScriptAttack && not Watched(Unit)))
		{
			continue;
		}
		if (not Seat)
		{
			Detach(*Unit);
		}
		auto* Row = M_Claims.Rows.Find(Key);
		if (not Row || not IsValid(Unit) || Row->Issuer != Snapshot.Issuer)
		{
			continue;
		}
		Row->Charge.Owner = Seat;
		Row->bAdvancing = Seat != 0;
		Row->Target = Target;
		Row->LastOrder = M_Now;
		Centre += SkirmishUnitOrders::GetUnitLocation(*Unit);
		if (auto* Squad = Cast<ASquadController>(Unit))
		{
			Squads.Add(Squad);
		}
		else if (auto* Tank = Cast<ATankMaster>(Unit))
		{
			Tanks.Add(Tank);
		}
	}
	if (Squads.IsEmpty() && Tanks.IsEmpty())
	{
		return;
	}
	Centre /= Squads.Num() + Tanks.Num();
	const auto& Move = Job->Spec.Movement;
	const auto& Patrol = Move.PatrolSettings;
	// One squad stuck beside a waypoint, or one tank in a long fight, must not hold back the whole attack.
	auto Assault = Move.AttackMoveSettings;
	Assault.bPushThroughWaypoints = true;
	if (not Seat)
	{
		M_Controller->MoveRandomPatrolWithAttackMoveFormation(Squads,Tanks,Move.Waypoints,
			Patrol.OverrideFirstPatrolPointIndex,Patrol.AmountIterationsAtPatrolPoint,Patrol.GuardTimePerPatrolPointIteration,
			Patrol.GuardSphereRadius,Move.MaxFormationWidth,Move.FormationOffsetMultiplier,Patrol.AttackMoveSettings,Centre);
		return;
	}
	int32& FormationCount = Seat == 1 ? M_Stats.FirstFormations : M_Stats.SecondFormations;
	++FormationCount;
	UE_LOG(LogTemp, Log, TEXT("COOP_ENEMY attack ordered source=%s seat=%d squads=%d tanks=%d first=%s points=%d"),
		*Job->Spec.Id.ToString(), Seat, Squads.Num(), Tanks.Num(),
		*GetNameSafe(Squads.IsEmpty() ? static_cast<AActor*>(Tanks[0]) : Squads[0]), RoutePoints.Num());
	M_Controller->MoveAttackMoveFormationToLocation(Squads,Tanks,RoutePoints,Move.FinalWaypointDirection,
		Move.MaxFormationWidth,Move.FormationOffsetMultiplier,Assault,Centre);
}

bool FCoopEnemyPolicy::IsWaitingForColumn(const AActor& Unit) const
{
	const auto* Controller = GetIsValidController() ? M_Controller->GetEnemyFormationController() : nullptr;
	return IsValid(Controller) && Controller->GetHasFormationMoreWaypoints(&Unit);
}

void FCoopEnemyPolicy::Route(const uint64 Key)
{
	const auto Row = M_Claims.Rows.FindRef(Key);
	if (M_Routing.Contains(Key) || not Row.bAdvancing || not M_Pressure.Alive || not Row.Actor.IsValid())
	{
		return;
	}
	const uint8 Seat = M_Pressure.Alive == CoopEnemy::Both ? Row.Charge.Owner : M_Pressure.Alive;
	constexpr double RepathCm = 500;
	constexpr int64 StalledMs = 30000;
	const bool bChanged = Seat != Row.Charge.Owner || not Row.Target.Equals(M_Map.HQ(Seat),RepathCm);
	ICommands* Orders = Cast<ICommands>(Row.Actor.Get());
	const bool bAway = FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*Row.Actor.Get()),Row.Target) > RepathCm;
	const bool bStoodStill = StandsStill(Key, *Row.Actor.Get());
	const bool bStalled = Orders && bAway && (bStoodStill || (M_Now - Row.LastOrder >= StalledMs && Orders->GetIsUnitIdle()
		&& not FCoopStandstill::Fights(*Row.Actor.Get()) && not IsWaitingForColumn(*Row.Actor.Get())));
	if (not bChanged && not bStalled)
	{
		return;
	}
	const auto* Fallback = UEnemyFallbackSubsystem::GetEnemyFallbackSubsystem(Row.Actor.Get());
	if (Fallback && Fallback->GetIsFleeing(Row.Actor.Get()))
	{
		return;
	}
	if (not bChanged)
	{
		SendOn(Key, Seat);
		return;
	}
	constexpr bool bUnderWay = true;
	Dispatch({Key},Seat,bUnderWay);
}

void FCoopEnemyPolicy::ReadMovement(FCoopSourceSpec& Spec)
{
	// Without a limit a group waits for its last unit forever, and most spawners on the map set none.
	constexpr float RegroupSeconds = 25.f;
	auto* Spawner = Spec.Ground.Get();
	if (not Spawner)
	{
		Spec.Movement.AttackMoveSettings.MaxStragglerWaitSeconds = RegroupSeconds;
		return;
	}
	Spawner->BuildRequestMovement(Spawner->GetWorldPoints(Spawner->Waypoints), Spec.Movement);
	float& WaitSeconds = Spec.Movement.AttackMoveSettings.MaxStragglerWaitSeconds;
	WaitSeconds = WaitSeconds > 0.f ? WaitSeconds : RegroupSeconds;
	Spec.bEscort = Spawner->GetShouldInfantryFleeWhenVehiclesLost();
	// A co-op recipe already pays for its own units; the copied spawner may only add that right, never take it away.
	Spec.bAddsSupply |= Spawner->Timing.bAddsOwnWaveSupply;
}

TArray<FVector> FCoopEnemyPolicy::SpawnPoints(const AEnemyWaveSpawner& Spawner)
{
	return Spawner.GetWorldPoints(Spawner.SpawnPoints);
}

FVector FCoopEnemyPolicy::Spread(const AEnemyWaveSpawner& Spawner, const FVector& Location, const int32 Used)
{
	return Spawner.GetSpreadSpawnLocation(Location, Used);
}
