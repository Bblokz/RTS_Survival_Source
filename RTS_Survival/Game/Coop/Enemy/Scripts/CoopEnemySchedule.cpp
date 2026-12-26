#include "../Policy/CoopEnemyPolicy.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopCosts.h"
#include "CoopRecipeValidation.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/Skirmish/Walls/SkirmishWallComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Enemy/AirPatrol/EnemyAirPatrolBase.h"

namespace CoopSchedule
{
	// A keep can go up between departures. Reserve the actual repeated slots
	// before the first departure, including room for the squad's initial spread.
	void ReserveMuster(ASkirmishEnemyController& Controller, const FCoopDispatch& Recipe, const FVector& Home)
	{
		auto* Walls = Controller.FindComponentByClass<USkirmishWallComponent>();
		if (not IsValid(Walls))
		{
			return;
		}
		FBox2D Area(ForceInit);
		constexpr double BaseRadiusCm = 4000.;
		for (const auto& Unit : Recipe.Units)
		{
			if (FVector::DistSquared2D(Unit.Spawn, Home) <= FMath::Square(BaseRadiusCm))
			{
				Area += FVector2D(Unit.Spawn);
			}
		}
		if (Area.bIsValid)
		{
			constexpr double FormationClearanceCm = 400.;
			Walls->ReserveCoopMuster(Area.ExpandBy(FormationClearanceCm));
		}
	}

	constexpr int64 RetryMs = 1000;
	constexpr int64 Followup = 30000;
	constexpr int32 MaxPatrol = 12;

	bool Patrol(const ECoopSource Kind)
	{
		return Kind == ECoopSource::Ground || Kind == ECoopSource::Air || Kind == ECoopSource::Trained;
	}

	bool Offensive(const ECoopSource Kind)
	{
		return Kind <= ECoopSource::Repeat;
	}

	bool Before(const TSharedPtr<FCoopScriptJob>& Left, const TSharedPtr<FCoopScriptJob>& Right)
	{
		if (Left->Due != Right->Due)
		{
			return Left->Due < Right->Due;
		}
		if (Left->Spec.Kind != Right->Spec.Kind)
		{
			return Left->Spec.Kind < Right->Spec.Kind;
		}
		return Left->Spec.Id.LexicalLess(Right->Spec.Id);
	}
}

bool FCoopEnemyPolicy::StartSource(const FName Id, const uint32 Occurrence, const int64 Due)
{
	const auto* Source = M_Map.Sources.FindByPredicate([Id](const FCoopSourceSpec& Spec)
	{
		return Spec.Id == Id;
	});
	const auto Prior = M_Jobs.FindRef(Id);
	if (not bM_Running || bM_Frozen || not Source || not Occurrence || Due < 0 || Id.IsNone()
		|| (Prior && (Prior->Occurrence >= Occurrence || not Prior->bFinished))
		|| (Quiet() && CoopSchedule::Offensive(Source->Kind)))
	{
		return false;
	}
	const auto Job = MakeShared<FCoopScriptJob>();
	Job->Spec = *Source;
	Job->Due = Due;
	Job->NextTank = Due;
	Job->Occurrence = Occurrence;
	M_Jobs.Add(Id,Job);
	return true;
}

bool FCoopEnemyPolicy::StartRail(const FName Id, const uint32 Occurrence, const int64 Due)
{
	const bool bRail = M_Map.Sources.ContainsByPredicate([Id](const FCoopSourceSpec& Source)
	{
		return Source.Id == Id && Source.Kind == ECoopSource::Rail;
	});
	if (not bRail || not M_Train.Facts.bExited || not StartSource(Id,Occurrence,Due))
	{
		return false;
	}
	if (M_Train.Facts.Alive > 0)
	{
		M_PriorTrains.Add(M_Train.Facts.Occurrence, M_Train.Facts);
	}
	M_Train = {};
	M_Train.Source = Id;
	M_Train.Facts.Occurrence = Occurrence;
	return true;
}

void FCoopEnemyPolicy::StopSource(const FName Id, const uint32 Occurrence)
{
	const auto Job = M_Jobs.FindRef(Id);
	if (not Job || Job->Occurrence != Occurrence || Job->bStopped || Job->bFinished)
	{
		return;
	}
	Job->bStopped = true;
	const auto Pending = MoveTemp(Job->Pending);
	for (const uint64 Key : Pending)
	{
		if (not M_Claims.Rows.FindRef(Key).bBound)
		{
			Retire(Key);
		}
	}
	// Units these sources had not sent yet are never sent: an airstrip or factory that is gone makes no more.
	if (Job->Spec.Kind == ECoopSource::Repeat || Job->Spec.Kind == ECoopSource::Muster
		|| Job->Spec.Kind == ECoopSource::Sortie)
	{
		const auto Keys = Job->Reserved;
		for (const uint64 Key : Keys)
		{
			if (Job->Spawning.Contains(Key))
			{
				continue;
			}
			Job->Reserved.RemoveSingle(Key);
			Job->Batch.RemoveSingle(Key);
			Retire(Key);
		}
	}
	if (Job->Spawning.IsEmpty() && Job->LastRelease < 0)
	{
		const auto Keys = MoveTemp(Job->Batch);
		for (const uint64 Key : Keys)
		{
			M_Pressure.Release(Key);
			if (not M_Claims.Rows.FindRef(Key).bBound)
			{
				Retire(Key);
			}
		}
		Job->Reserved.Reset();
	}
	if (Job->Batch.IsEmpty())
	{
		Finish(*Job);
	}
}

void FCoopEnemyPolicy::Schedule()
{
	TArray<TSharedPtr<FCoopScriptJob>> Jobs;
	M_Jobs.GenerateValueArray(Jobs);
	Jobs.Sort(CoopSchedule::Before);
	bM_ScriptsWaiting = false;
	for (const auto& Job : Jobs)
	{
		if (Job->bFinished)
		{
			continue;
		}
		if ((Job->Spec.Kind == ECoopSource::Muster || Job->Spec.Kind == ECoopSource::Repeat)
			&& not RTSFunctionLibrary::RTSIsValid(Job->Spec.Factory.Get()))
		{
			StopSource(Job->Spec.Id,Job->Occurrence);
		}
		if (bM_ScriptsWaiting && CoopSchedule::Offensive(Job->Spec.Kind) && Job->Batch.IsEmpty()
			&& Job->Spec.Kind != ECoopSource::Muster && Job->Flying.IsEmpty())
		{
			continue;
		}
		Advance(*Job);
	}
}

void FCoopEnemyPolicy::Advance(FCoopScriptJob& Job)
{
	RTS_COOP_COST(Policy);
	if (Job.bStopped && Job.Batch.IsEmpty())
	{
		Finish(Job);
		return;
	}
	if (Job.bFinished || Job.Retry > M_Now || Job.WaitingForAirCompletion())
	{
		return;
	}
	if (Job.Spec.Kind == ECoopSource::Sortie && Job.Batch.IsEmpty() && not Job.Flying.IsEmpty())
	{
		Job.Flying.RemoveAll([this](const uint64 Key)
		{
			return not M_Claims.Rows.Contains(Key);
		});
		if (Job.Flying.IsEmpty() && Job.Pending.IsEmpty())
		{
			Finish(Job);
		}
		return;
	}
	if (Job.Spec.Kind == ECoopSource::Air && not Job.bResolved && M_Now >= Job.Due
		&& (Living(Job.Spec.Id) || (M_Map.Pads.IsValid() && M_Map.Pads->bM_FlightInProgress)))
	{
		Job.Due = M_Now + FMath::RoundToInt64(Job.Spec.Interval *
			M_Random.FRandRange(1.f-Job.Spec.Variance,1.f+Job.Spec.Variance));
		return;
	}
	if (Job.Spec.Kind == ECoopSource::Muster && not Job.bResolved && not Gather(Job))
	{
		return;
	}
	const int64 Horizon = CoopSchedule::Offensive(Job.Spec.Kind) ? CoopEnemy::Horizon : 0;
	if (M_Now + Horizon < Job.Due || (not Job.bResolved && not Resolve(Job)))
	{
		return;
	}
	if (Job.Batch.IsEmpty())
	{
		if (Job.Pending.IsEmpty() && Job.bResolved && (Job.Spec.Kind != ECoopSource::Rail || M_Train.Facts.bExited))
		{
			Job.LastRelease = M_Now;
			Finish(Job);
			return;
		}
		if (Job.Spec.Kind == ECoopSource::Rail && not M_Train.Facts.bExited && Job.Pending.IsEmpty())
		{
			return;
		}
		Reserve(Job);
	}
	if (M_Now >= Job.Due && not Job.Batch.IsEmpty())
	{
		Launch(Job);
	}
}

bool FCoopEnemyPolicy::Resolve(FCoopScriptJob& Job)
{
	TArray<FTrainingOption> Rolled;
	for (const uint64 Key : Job.Gathering)
	{
		Rolled.Add(M_Claims.Rows.FindRef(Key).Type);
	}
	const auto Recipe = M_Map.Resolve(Job.Spec.Id,Difficulty(),M_Seed,Job.Occurrence,Job.Wave,Rolled);
	const FName Error = CoopEnemy::Validate(Job.Spec.Kind,Recipe,M_Limits.Pressure(0));
	if (not Error.IsNone() || Recipe.Units.Num() < Rolled.Num())
	{
		Job.Retry = M_Now + CoopSchedule::RetryMs;
		M_Map.Fault(Job.Spec.Id,FString(TEXT("Invalid resolved composition ")) + Error.ToString());
		return false;
	}
	if (Job.Spec.Kind == ECoopSource::Repeat && GetIsValidController())
	{
		CoopSchedule::ReserveMuster(*M_Controller.Get(), Recipe, M_Map.Home.GetLocation());
	}
	Job.Capacity = Recipe.Capacity;
	const bool bPlanes = Job.Spec.Kind == ECoopSource::Sortie;
	Job.Capacity.Count = FMath::Min(Job.Capacity.Count,bPlanes ? CoopEnemy::MaxPlanes : CoopEnemy::MaxDeparture);
	Job.Capacity.Share = FMath::Min(Job.Capacity.Share,CoopEnemy::MaxShare);
	for (int32 Index = 0; Index < Recipe.Units.Num(); ++Index)
	{
		const auto& Unit = Recipe.Units[Index];
		FCoopClaim Row;
		Row.Type = Unit.Type;
		Row.Source = Job.Spec.Id;
		Row.Occurrence = Job.Occurrence;
		Row.Spawn = Unit.Spawn;
		Row.Flatcar = Unit.Flatcar;
		Row.OverrideClass = Unit.OverrideClass;
		Row.bBoss = Unit.bBoss;
		Row.bAircraft = bPlanes;
		Row.Issuer = CoopSchedule::Patrol(Job.Spec.Kind) ? ECoopIssuer::ScriptPatrol : ECoopIssuer::ScriptAttack;
		if (Job.Spec.Kind == ECoopSource::Post)
		{
			Row.Issuer = ECoopIssuer::FixedPost;
		}
		const uint64 Key = Job.Gathering.IsValidIndex(Index) ? Job.Gathering[Index] : M_Claims.Allocate(Row);
		M_Claims.Rows.FindChecked(Key).Charge = {Key,Unit.CV,Unit.Sector};
		Job.Pending.Add(Key);
	}
	if (Job.Spec.Kind == ECoopSource::Rail)
	{
		M_Train.Facts.Pending += Job.Pending.Num();
	}
	Job.Gathering.Reset();
	Job.bResolved = true;
	return true;
}

void FCoopEnemyPolicy::Reserve(FCoopScriptJob& Job)
{
	RTS_COOP_COST(Wave);
	if (not CoopSchedule::Offensive(Job.Spec.Kind))
	{
		const int32 Slots = FMath::Min(Job.Capacity.Count,CoopSchedule::MaxPatrol);
		Job.Batch.Reset();
		Job.Batch.Append(Job.Pending.GetData(), FMath::Min(Slots, Job.Pending.Num()));
	}
	else
	{
		if (Job.LastLimit == M_Pressure.Limit && Job.LastMask == M_Pressure.Alive
			&& Job.LastLoad.First == M_Pressure.Used.First && Job.LastLoad.Second == M_Pressure.Used.Second)
		{
			bM_ScriptsWaiting = true;
			return;
		}
		Job.LastLimit = M_Pressure.Limit;
		Job.LastMask = M_Pressure.Alive;
		Job.LastLoad = M_Pressure.Used;
		TArray<FCoopCharge> Charges;
		for (const uint64 Key : Job.Pending)
		{
			Charges.Add(M_Claims.Rows.FindRef(Key).Charge);
		}
		Job.Batch = M_Pressure.Reserve(Charges,Job.Capacity);
		if (Job.Batch.IsEmpty())
		{
			bM_ScriptsWaiting = true;
			return;
		}
	}
	Job.LastLimit = -1;
	if (Job.Spec.Kind == ECoopSource::Repeat && M_Stats.Ground > 0 && Job.Wave == 1)
	{
		++M_Stats.Followups;
	}
	for (const uint64 Key : Job.Batch)
	{
		const auto Charge = M_Claims.Rows.FindRef(Key).Charge;
		M_Stats.Planes += Job.Spec.Kind == ECoopSource::Sortie ? Charge.CV : 0;
		M_Stats.Ground += Job.Spec.Kind == ECoopSource::Repeat ? Charge.CV : 0;
		Job.Pending.RemoveSingle(Key);
		if (not M_Claims.Rows.FindRef(Key).bBound)
		{
			Job.Reserved.Add(Key);
		}
	}
}

void FCoopEnemyPolicy::Launch(FCoopScriptJob& Job)
{
	RTS_COOP_COST(Policy);
	if (Job.Spec.Kind == ECoopSource::Rail && not Job.bInTransit)
	{
		Rail(Job);
		return;
	}
	if (Job.Spec.Kind == ECoopSource::Rail && not M_Train.Cargo.IsEmpty())
	{
		return;
	}

	if (not Job.Reserved.IsEmpty())
	{
		switch (Job.Spec.Kind)
		{
		case ECoopSource::Sortie:
			Sortie(Job);
			break;
		case ECoopSource::Air:
			Air(Job);
			break;
		default:
			Ground(Job,0);
			break;
		}
	}
	if (not Job.Reserved.IsEmpty() || not Job.Spawning.IsEmpty() || not BatchReady(Job))
	{
		return;
	}
	if (Job.LastRelease < 0)
	{
		Job.LastRelease = M_Now;
	}
	ReleaseBatch(Job);
	Job.Batch.Reset();
	if (not Job.Pending.IsEmpty())
	{
		Job.Due = M_Now + CoopSchedule::Followup;
		Job.LastRelease = -1;
		Job.bInTransit = false;
		return;
	}
	if (Job.Spec.Kind != ECoopSource::Sortie && (Job.Spec.Kind != ECoopSource::Rail || M_Train.Facts.bExited))
	{
		Finish(Job);
	}
}

void FCoopEnemyPolicy::Finish(FCoopScriptJob& Job)
{
	if (Job.bFinished)
	{
		return;
	}
	if (Job.Spec.Kind == ECoopSource::Rail)
	{
		M_Train.Facts.Waves = Job.Wave;
	}
	if (Job.bStopped || (Job.Spec.Count > 0 && Job.Wave >= Job.Spec.Count))
	{
		Job.bFinished = true;
		M_Map.SourceEnded(Job.Spec.Id,Job.Occurrence);
		return;
	}
	const bool bJitter = Job.Spec.Kind == ECoopSource::Air || Job.Spec.Kind == ECoopSource::Repeat;
	const float Factor = bJitter ? M_Random.FRandRange(1.f-Job.Spec.Variance,1.f+Job.Spec.Variance) : 1.f;
	const int64 Base = Job.Spec.Kind == ECoopSource::Sortie ? M_Now : Job.LastRelease;
	Job.Due = Base + FMath::RoundToInt64(Job.Spec.Interval * Factor);
	Job.NextTank = Job.Due;
	Job.PriorRelease = Job.LastRelease;
	Job.bRebuilding = false;
	Job.LastRelease = -1;
	Job.bResolved = false;
	Job.bInTransit = false;
	++Job.Wave;
}

void FCoopEnemyPolicy::Delivered(const FName Id, const uint64 Key, AActor* Unit)
{
	const auto Job = M_Jobs.FindRef(Id);
	if (not Job || not Job->Reserved.Contains(Key))
	{
		return;
	}
	Job->Spawning.Remove(Key);
	if (not M_Claims.Bind(Key,Unit))
	{
		if (Job->bStopped)
		{
			Job->Reserved.RemoveSingle(Key);
			Job->Batch.RemoveSingle(Key);
			Retire(Key);
			if (Job->Batch.IsEmpty())
			{
				Finish(*Job);
			}
			return;
		}
		UE_LOG(LogTemp, Warning, TEXT("COOP_ENEMY spawn failed source=%s key=%llu unit=%s"), *Id.ToString(), Key, *GetNameSafe(Unit));
		Job->Retry = M_Now + CoopSchedule::RetryMs;
		return;
	}
	if (Job->LastRelease < 0)
	{
		Job->LastRelease = M_Now;
	}
	Job->Reserved.RemoveSingle(Key);
	PreparePatrol(Unit, true);
	if (Job->Spec.Kind == ECoopSource::Rail)
	{
		--M_Train.Facts.Transit;
		++M_Train.Facts.Unloaded;
		++M_Train.Facts.Alive;
	}
	if (not Quiet() && CoopSchedule::Patrol(Job->Spec.Kind))
	{
		Quarantine(Key);
		Transfer(Key);
	}
}
