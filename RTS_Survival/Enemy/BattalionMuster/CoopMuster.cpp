#include "RTS_Survival/Game/Coop/Enemy/Policy/CoopEnemyPolicy.h"
#include "EnemyBattalionMuster.h"
#include "EnemyBattalionMusterData.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"

bool FCoopEnemyPolicy::Gather(FCoopScriptJob& Job)
{
	auto* Base = M_Map.Muster.Get();
	if (not IsValid(Base) || not Base->GetIsValidMusterData() || not M_Map.RollTank || M_Now < Job.Due)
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
			// Blocked or killed members stall a muster in normal play; the slots are retried, the match goes on.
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
	Row.Spawn = Base->GetNextSpawnLocation();
	const uint64 Key = M_Claims.Allocate(Row);
	Job.Gathering.Add(Key);
	Job.NextTank = M_Now + Job.Spec.TankGap;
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
