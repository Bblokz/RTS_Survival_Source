#include "RTS_Survival/Game/Coop/Enemy/Policy/CoopEnemyPolicy.h"
#include "RTS_Survival/Game/Coop/Enemy/Claims/CoopVehicleRescue.h"
#include "EnemyBattalionMuster.h"
#include "EnemyBattalionMusterData.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"

namespace CoopMuster
{
	constexpr float Milliseconds = 1000.f;

	/** @brief Every battalion after the first gathers more slowly, as in the solo mission. */
	int64 TankGap(const FCoopScriptJob& Job, const UEnemyBattalionMusterData& Data)
	{
		return Job.Wave > 1 ? FMath::RoundToInt64(Job.Spec.TankGap * double(Data.NextBattalionPeriodMultiplier))
			: Job.Spec.TankGap;
	}
}

bool FCoopEnemyPolicy::GetIsNextBattalionDue(FCoopScriptJob& Job)
{
	if (Job.Wave <= 1 || Job.bRebuilding)
	{
		return true;
	}
	const auto& Data = *M_Map.Muster->MusterData;
	const int64 Longest = FMath::RoundToInt64(Data.MaxSecondsUntilNextBattalion * CoopMuster::Milliseconds);
	if (Living(Job.Spec.Id) > 0 && M_Now < Job.PriorRelease + Longest)
	{
		return false;
	}
	Job.bRebuilding = true;
	Job.NextTank = M_Now + CoopMuster::TankGap(Job, Data);
	UE_LOG(LogTemp, Display, TEXT("COOP_ENEMY %s battalion %d gathers after %d left alive"), *Job.Spec.Id.ToString(),
		Job.Wave, Living(Job.Spec.Id));
	return true;
}

bool FCoopEnemyPolicy::Gather(FCoopScriptJob& Job)
{
	auto* Base = M_Map.Muster.Get();
	if (not IsValid(Base) || not Base->GetIsValidMusterData() || not M_Map.RollTank || M_Now < Job.Due)
	{
		return false;
	}
	if (not GetIsNextBattalionDue(Job))
	{
		return false;
	}
	Base->M_Difficulty = Difficulty();
	Base->PruneMusteringUnits();
	Job.Gathering.RemoveAll([this](const uint64 Key)
	{
		return not M_Claims.Rows.Contains(Key);
	});
	for (const uint64 Key : Job.Gathering)
	{
		if (not Job.Spawning.Contains(Key) && not M_Claims.Rows.FindRef(Key).bBound)
		{
			Muster(Job,Key);
			return false;
		}
	}
	if (Job.Gathering.Num() >= Job.Spec.Gather)
	{
		if (Base->GetHaveAllUnitsArrived() && Job.Spawning.IsEmpty())
		{
			Job.ArrivalDeadline = -1;
			Job.Due = M_Now;
			Base->M_MusteringUnits.Reset();
			return true;
		}
		if (Job.ArrivalDeadline < 0)
		{
			constexpr int64 Milliseconds = 1000;
			Job.ArrivalDeadline = M_Now + FMath::RoundToInt64(Base->MusterData->MaxWaitForArrivalsSeconds * Milliseconds);
		}
		if (M_Now >= Job.ArrivalDeadline)
		{
			Job.ArrivalDeadline = -1;
			if (Job.Spawning.IsEmpty())
			{
				// One blocked tank must not hold back the battalion: the late ones attack from where they stand, and the
				// standstill check then frees them like any other attacker.
				UE_LOG(LogTemp, Warning, TEXT("COOP_ENEMY %s leaves before everyone arrived"), *Job.Spec.Id.ToString());
				Job.Due = M_Now;
				Base->M_MusteringUnits.Reset();
				return true;
			}
			// A tank that still has to spawn: the others are sent to their slots again meanwhile.
			UE_LOG(LogTemp, Warning, TEXT("COOP_ENEMY %s stalled muster, retrying slots"), *Job.Spec.Id.ToString());
			const auto Members = Base->M_MusteringUnits;
			for (const auto& Member : Members)
			{
				if (Member.Unit.IsValid() && not Base->GetHasUnitArrived(Member))
				{
					Base->SendUnitToSlot(Member.Unit.Get(),Member.SlotIndex);
				}
			}
		}
		return false;
	}
	Job.ArrivalDeadline = -1;
	if (M_Now < Job.NextTank || not Job.Spawning.IsEmpty())
	{
		return false;
	}
	FCoopClaim Row;
	Row.Source = Job.Spec.Id;
	Row.Occurrence = Job.Occurrence;
	Row.Issuer = ECoopIssuer::ScriptAttack;
	Row.Type = M_Map.RollTank(Job.Spec.Id,M_Seed,Job.Wave,Job.Rolls++);
	Row.Charge.CV = M_Map.Value(Row.Type);
	Row.Spawn = FCoopVehicleRescue::FindMusterSpawn(*Base);
	UE_LOG(LogTemp, Display, TEXT("COOP_ENEMY %s spawns at %s"), *Job.Spec.Id.ToString(), *Row.Spawn.ToCompactString());
	const uint64 Key = M_Claims.Allocate(Row);
	Job.Gathering.Add(Key);
	Job.NextTank = M_Now + CoopMuster::TankGap(Job, *Base->MusterData);
	Muster(Job,Key);
	return false;
}

void FCoopEnemyPolicy::Muster(FCoopScriptJob& Job, const uint64 Key)
{
	auto* Base = M_Map.Muster.Get();
	auto* Spawner = FRTS_Statics::GetAsyncSpawner(Base);
	const auto Row = M_Claims.Rows.FindRef(Key);
	const TWeakPtr<FCoopEnemyPolicy> Weak = AsShared();
	const FName Id = Job.Spec.Id;
	Job.Spawning.Add(Key);
	const auto Complete = [Weak,Key,Id](const FTrainingOption&,AActor* Tank,int32)
	{
		const auto Policy = Weak.Pin();
		if (not Policy || not Policy->bM_Running)
		{
			return;
		}
		const auto Current = Policy->M_Jobs.FindRef(Id);
		auto* Site = Policy->M_Map.Muster.Get();
		if (not Current || not Current->Spawning.Remove(Key) || not IsValid(Site))
		{
			return;
		}
		if (not Policy->M_Claims.Bind(Key,Tank))
		{
			Current->Retry = Policy->M_Now + 1000;
			return;
		}
		Site->PruneMusteringUnits();
		const int32 Slot = Site->GetFreeSlotIndex();
		auto& Member = Site->M_MusteringUnits.AddDefaulted_GetRef();
		Member.Unit = Tank;
		Member.SlotIndex = Slot;
		Site->SendUnitToSlot(Tank,Slot);
	};
	if (not IsValid(Spawner) || not Spawner->AsyncSpawnOptionForPlayer(CoopEnemy::Soviet,Row.Type,Row.Spawn,
		TWeakObjectPtr<UObject>(Base),Job.Rolls,Complete,Base->GetActorRotation(),CoopEnemy::Soviet))
	{
		Complete(Row.Type,nullptr,Job.Rolls);
	}
}
