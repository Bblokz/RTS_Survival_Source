// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisMissionManager.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "EngineUtils.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisSnapshot.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace CoopParisMissionManagerPrivate
{
	const TCHAR* const BlueprintPath =
		TEXT("/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Paris/BP_CoopParisMissionManager.BP_CoopParisMissionManager_C");
}

UWorld* UCoopParisStage::GetWorld() const
{
	if (HasAnyFlags(RF_ClassDefaultObject | RF_BeginDestroyed | RF_FinishDestroyed))
	{
		return nullptr;
	}
	const ACoopParisMissionManager* const Manager = GetTypedOuter<ACoopParisMissionManager>();
	return IsValid(Manager) ? Manager->GetWorld() : nullptr;
}

ACoopParisMissionManager::ACoopParisMissionManager()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

ACoopParisMissionManager* ACoopParisMissionManager::FindOrCreate(UWorld& World)
{
	for (TActorIterator<ACoopParisMissionManager> It(&World); It; ++It)
	{
		return *It;
	}
	UClass* const Blueprint = LoadClass<ACoopParisMissionManager>(nullptr, CoopParisMissionManagerPrivate::BlueprintPath);
	return Blueprint ? World.SpawnActor<ACoopParisMissionManager>(Blueprint) : nullptr;
}

const UCoopParisStage* ACoopParisMissionManager::FindStage(const ECoopParisStage Stage) const
{
	for (const UCoopParisStage* const Mission : Missions)
	{
		if (IsValid(Mission) && Mission->CoopId == static_cast<int32>(Stage))
		{
			return Mission;
		}
	}
	return nullptr;
}

bool ACoopParisMissionManager::GetHasAllStages() const
{
	for (int32 Id = 1; Id <= CoopParis::StageCount; ++Id)
	{
		if (not IsValid(FindStage(static_cast<ECoopParisStage>(Id))))
		{
			RTSFunctionLibrary::ReportError(
				FString::Printf(TEXT("Coop Paris: %s has no stage with CoopId %d."), *GetName(), Id));
			return false;
		}
	}
	if (Missions.Num() != CoopParis::StageCount)
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Coop Paris: %s lists a stage twice."), *GetName()));
		return false;
	}
	return true;
}

void ACoopParisMissionManager::ShowStates(const FCoopParisSnapshot& Snapshot)
{
	for (UCoopParisStage* const Mission : Missions)
	{
		if (not IsValid(Mission) || Mission->CoopId < 1 || Mission->CoopId > CoopParis::StageCount)
		{
			continue;
		}
		const int32 Index = Mission->CoopId - 1;
		const ECoopParisStageState State = Snapshot.Stages[Index];
		if (M_ShownStates[Index] == State)
		{
			continue;
		}
		const bool bWasActive = M_ShownStates[Index] == ECoopParisStageState::Active;
		M_ShownStates[Index] = State;
		if (State == ECoopParisStageState::Active)
		{
			Mission->BP_OnParisStageActivated();
		}
		else if (bWasActive)
		{
			Mission->BP_OnParisStageEnded(State == ECoopParisStageState::Completed);
		}
	}
}
