// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Game/Net/Events/RTSNetEventTypes.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

struct FRTSNetSmokeScalePlan;

struct FRTSNetSmokeFight
{
	static bool Enabled();
	static double RenderStamp();
	static bool CeaseFire();
	static void RegisterCounter(const UWorld* World, FName Name);
	static void Counter(FName Name, int32 Delta);
	static void Event(const FRTSNetEvent& Value, float Late);
	static void BurstDrop(const FRTSNetEvent& Value, const TCHAR* Reason);
#if RTS_WITH_MAP_TESTS
	static void PuppetBuilt(const UWorld& World, uint64 UnitId);
	static void AbsentDeath(const UWorld& World, const FRTSNetEvent& Value);
	static void PresentationFrame(double Seconds);
	static bool LoadDrive();
	static inline bool bLoadCease = false;
	// Only the load drive samples shooters on both endpoints. Resolve them outside the event timing scope.
	static inline TArray<FRTSNetAddress> LoadShooters;
	static void LoadTotals(UWorld& World, class ARTSNetStateChannel& Channel, double Time, int32 Sample);
	static void Admitted(const FRTSNetEvent& Value);
	static void ScenarioEvent(const FRTSNetEvent& Value);
	static void StandaloneSample(UWorld& World, double Elapsed);
	static void Tick(UWorld& World, bool bHost, double Now);
	static void Watch(const FVector& Location);
	static void Attack(FRTSNetSmokeScalePlan& Plan, double Now, double& LastAttack);
#endif
};
