#include "../Policy/CoopEnemyPolicy.h"
#include "RTS_Survival/Missions/MissionProps/SovietCargoTrain/SovietCargoTrain.h"
#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

void FCoopEnemyPolicy::Rail(FCoopScriptJob& Job)
{
	const auto& Config = M_Map.Rail;
	if (not M_Train.Facts.bExited || Config.Path.IsEmpty() || not Config.TrainClass.IsValid())
	{
		return;
	}
	TArray<UStaticMesh*> Cars;
	bool bInfantry = false;
	for (const uint64 Key : Job.Batch)
	{
		const auto Row = M_Claims.Rows.FindRef(Key);
		if (Row.Type.UnitType == EAllUnitType::UNType_Squad)
		{
			bInfantry = true;
			continue;
		}
		Cars.Add(Row.Flatcar.Get());
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Train = M_Map.ControllerClass.IsValid() && GetIsValidController()
		? M_Controller->GetWorld()->SpawnActor<ASovietCargoTrain>(Config.TrainClass.Get(),Config.Path[0],FRotator::ZeroRotator,Params)
		: nullptr;
	if (not IsValid(Train))
	{
		constexpr int64 RetryMs = 1000;
		Job.Retry = M_Now + RetryMs;
		M_Map.Fault(Job.Spec.Id,TEXT("Train spawn failed"));
		return;
	}
	M_Train.Train = Train;
	M_Train.Cargo = Job.Batch;
	M_Train.Facts.bExited = false;
	M_Train.Facts.Pending -= Job.Batch.Num();
	M_Train.Facts.Transit += Job.Batch.Num();
	Job.bInTransit = true;
	Job.LastRelease = M_Now;
	const TWeakPtr<FCoopEnemyPolicy> Weak = AsShared();
	Train->OnDeparted.AddLambda([Weak](ASovietCargoTrain* Exited)
	{
		const auto Policy = Weak.Pin();
		if (Policy && Policy->M_Train.Train.Get() == Exited)
		{
			Policy->M_Train.Train.Reset();
		}
	});
	Train->StartRun(Config.Path,Config.Stop,Cars,bInfantry ? 1 : 0);
}

void FCoopEnemyPolicy::TrainStep()
{
	if (M_Train.Facts.bExited)
	{
		return;
	}
	auto* Train = M_Train.Train.Get();
	const auto Job = M_Jobs.FindRef(M_Train.Source);
	if (not IsValid(Train))
	{
		M_Train.Facts.bExited = true;
		M_Train.UnloadAt = M_Train.DepartAt = -1;
		if (not M_Train.Cargo.IsEmpty())
		{
			// The players destroyed the train with its cargo aboard: a game event the policy recovers from.
			UE_LOG(LogTemp, Warning, TEXT("COOP_ENEMY %s train lost before unloading, recovering at station"),
				*M_Train.Source.ToString());
			M_Train.Cargo.Reset();
		}
		if (Job && Job->Batch.IsEmpty() && Job->Pending.IsEmpty() && Job->bResolved)
		{
			Finish(*Job);
		}
		return;
	}
	if (not Train->GetHasArrived())
	{
		return;
	}
	if (M_Train.UnloadAt < 0)
	{
		M_Train.UnloadAt = M_Now + M_Map.Rail.Unload;
	}
	if (M_Now >= M_Train.UnloadAt && not M_Train.Cargo.IsEmpty())
	{
		M_Train.Cargo.Reset();
		M_Train.DepartAt = M_Now + M_Map.Rail.Depart;
		Train->HideCargo();
	}
	if (M_Train.DepartAt >= 0 && M_Now >= M_Train.DepartAt)
	{
		M_Train.DepartAt = -1;
		M_Train.Facts.bDeparted = true;
		Train->Depart();
	}
}

void FCoopEnemyPolicy::PublishRail()
{
	if (M_Train.Facts == M_Train.Published)
	{
		return;
	}
	M_Train.Published = M_Train.Facts;
	M_Map.RailProgress(M_Train.Facts);
}
