// Copyright (C) Bas Blokzijl - All rights reserved.

#include "MissionManager.h"

#include "EngineUtils.h"
#include "RTS_Survival/Missions/MissionClasses/MissionBase/MissionBase.h"
#include "RTS_Survival/Missions/Tests/MissionTestStartAtStage.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace
{
	bool GetIsSkippedClass(const UMissionBase* Mission, const TArray<TSubclassOf<UMissionBase>>& SkipClasses)
	{
		return IsValid(Mission) && SkipClasses.ContainsByPredicate([Mission](const TSubclassOf<UMissionBase>& Class)
		{
			return Class && Mission->GetClass() == Class.Get();
		});
	}
}

UMissionBase* AMissionManager::ApplyTestStartAtStage(AMissionTestStartAtStage*& OutTester)
{
	OutTester = nullptr;
#if WITH_EDITOR
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return nullptr;
	}
	AMissionTestStartAtStage* Tester = nullptr;
	for (TActorIterator<AMissionTestStartAtStage> It(World); It; ++It)
	{
		if (It->GetIsTestStartEnabled())
		{
			Tester = *It;
			break;
		}
	}
	if (not IsValid(Tester))
	{
		return nullptr;
	}
	const TSubclassOf<UMissionBase> StartClass = Tester->GetStartAtMissionClass();
	if (not StartClass)
	{
		RTSFunctionLibrary::ReportError("Test start " + Tester->GetName() + " has no start mission class; the map "
			"starts normally.");
		return nullptr;
	}
	const TArray<TSubclassOf<UMissionBase>>& SkipClasses = Tester->GetMissionClassesToSkip();
	TArray<UMissionBase*> KeptMissions;
	TArray<UMissionBase*> SkippedMissions;
	UMissionBase* StartMission = nullptr;
	for (UMissionBase* Mission : Missions)
	{
		// A skipped stage takes its NextMission chain with it, up to the start mission or a stage that is kept.
		UMissionBase* Link = Mission;
		while (IsValid(Link) && Link->GetClass() != StartClass.Get() && GetIsSkippedClass(Link, SkipClasses))
		{
			SkippedMissions.Add(Link);
			Link = Link->NextMission;
		}
		if (not IsValid(Link))
		{
			continue;
		}
		if (Link->GetClass() == StartClass.Get())
		{
			StartMission = Link;
		}
		KeptMissions.Add(Link);
	}
	if (not IsValid(StartMission))
	{
		RTSFunctionLibrary::ReportError("Test start " + Tester->GetName() + ": " + StartClass->GetName() + " is not a "
			"top-level mission (or the end of a skipped chain) in Missions; the map starts normally.");
		return nullptr;
	}
	for (const UMissionBase* Skipped : SkippedMissions)
	{
		M_CompletedMissionClassPaths.Add(Skipped->GetClass()->GetClassPathName());
	}
	StartMission->SetIgnoreTriggerOnNextStart();
	// Before activation: the start mission begins in the world the skipped stages would have left.
	Tester->PrepareWorldForStartMission(SkippedMissions);
	Missions = KeptMissions;
	OutTester = Tester;
	return StartMission;
#else
	return nullptr;
#endif
}
