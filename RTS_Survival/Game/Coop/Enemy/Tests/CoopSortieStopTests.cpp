#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if WITH_DEV_AUTOMATION_TESTS && RTS_WITH_MAP_TESTS

#include "../Policy/CoopEnemyPolicy.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "RTS_Survival/Enemy/AirSortie/EnemyRunwaySortieBase.h"
#include "RTS_Survival/Enemy/BattalionMuster/EnemyBattalionMuster.h"
#include "RTS_Survival/Enemy/BattalionMuster/EnemyBattalionMusterData.h"
#include "UObject/UnrealType.h"

/** @brief Exercise host scheduling without starting a listen server or installing a global policy. */
struct FCoopSourceStopTestAccess
{
	static bool BindPlacement(FAutomationTestBase& Test, AActor& Placement, const FName Name, UObject* Value)
	{
		const FObjectProperty* Property = FindFProperty<FObjectProperty>(Placement.GetClass(), Name);
		if (not Test.TestNotNull(*Name.ToString(), Property))
		{
			return false;
		}
		Property->SetObjectPropertyValue_InContainer(&Placement, Value);
		return Test.TestTrue(TEXT("Placement references fixture"), Property->GetObjectPropertyValue_InContainer(&Placement) == Value);
	}

	static void WatchFaults(FAutomationTestBase& Test, FCoopEnemyPolicy& Policy)
	{
		Policy.M_Map.Fault = [&Test](const FName Source, const FString Reason)
		{
			Test.AddError(FString::Printf(TEXT("Unexpected match fault from %s: %s"), *Source.ToString(), *Reason));
		};
	}

	static void ReservePlanes(FCoopEnemyPolicy& Policy, FCoopScriptJob& Job)
	{
		constexpr uint8 Host = 1;
		constexpr uint8 Guest = 2;
		constexpr int32 PlaneCV = 1;
		Policy.M_Pressure.Limit = Policy.M_Limits.Pressure(Policy.M_Now);
		FCoopClaim Plane;
		Plane.Source = Job.Spec.Id;
		Plane.Occurrence = Job.Occurrence;
		Plane.Issuer = ECoopIssuer::ScriptAttack;
		Plane.Charge.CV = PlaneCV;
		Plane.Charge.Owner = Host;
		Job.Pending.Add(Policy.M_Claims.Allocate(Plane));
		Plane.Charge.Owner = Guest;
		Job.Pending.Add(Policy.M_Claims.Allocate(Plane));
		Policy.Reserve(Job);
	}

	static bool DestroyAirstrip(FAutomationTestBase& Test, UWorld& World)
	{
		auto* Runway = World.SpawnActor<AEnemyRunwaySortieBase>();
		auto* Airstrip = World.SpawnActor<AActor>();
		if (not Test.TestNotNull(TEXT("Runway"), Runway) || not Test.TestNotNull(TEXT("Airstrip"), Airstrip)
			|| not BindPlacement(Test, *Runway, TEXT("SortiesOnlyWhileAlive"), Airstrip))
		{
			return false;
		}

		const FName SourceId(TEXT("BLV_SturmovikSorties"));
		constexpr uint32 SourceOccurrence = 1;
		const auto Job = MakeShared<FCoopScriptJob>();
		Job->Spec.Id = SourceId;
		Job->Spec.Kind = ECoopSource::Sortie;
		Job->Occurrence = SourceOccurrence;
		Job->bResolved = true;
		// An earlier plane has already left and retired. The generic pre-launch cleanup cannot help here.
		Job->LastRelease = 0;
		int32 EndCount = 0;
		FCoopEnemyPolicy Policy;
		WatchFaults(Test, Policy);
		Policy.M_Map.Runway = Runway;
		Policy.M_Map.SourceEnded = [&Test, &EndCount, SourceId, SourceOccurrence](const FName Source, const uint32 Occurrence)
		{
			++EndCount;
			Test.TestEqual(TEXT("Ended source"), Source, SourceId);
			Test.TestEqual(TEXT("Ended occurrence"), Occurrence, SourceOccurrence);
		};
		Policy.M_Jobs.Add(Job->Spec.Id, Job);
		ReservePlanes(Policy, *Job);
		const TArray<uint64> Reserved = Job->Reserved;
		constexpr int32 RemainingPlanes = 2;
		if (not Test.TestEqual(TEXT("Planes awaiting launch"), Reserved.Num(), RemainingPlanes)
			|| not Test.TestTrue(TEXT("Pressure charged"), Policy.M_Pressure.Used.Total() > 0)
			|| not Test.TestTrue(TEXT("Destroy airstrip"), Airstrip->Destroy())
			|| not Test.TestFalse(TEXT("Airstrip invalidated"), IsValid(Airstrip)))
		{
			return false;
		}

		Policy.Schedule();
		Test.TestTrue(TEXT("Sortie stopped"), Job->bStopped);
		Test.TestTrue(TEXT("Sortie finished"), Job->bFinished);
		Test.TestEqual(TEXT("No retained pressure"), Policy.M_Pressure.Used.Total(), 0);
		Test.TestTrue(TEXT("No queued planes"), Job->Reserved.IsEmpty() && Job->Batch.IsEmpty());
		for (const uint64 Key : Reserved)
		{
			Test.TestFalse(TEXT("Claim retired"), Policy.M_Claims.Rows.Contains(Key));
			Test.TestFalse(TEXT("Pressure released"), Policy.M_Pressure.Contains(Key));
		}
		Policy.Schedule();
		Test.TestEqual(TEXT("Source ended exactly once"), EndCount, 1);
		return not Test.HasAnyErrors();
	}

	static bool StallMuster(FAutomationTestBase& Test, UWorld& World)
	{
		auto* Muster = World.SpawnActor<AEnemyBattalionMuster>();
		if (not Test.TestNotNull(TEXT("Muster"), Muster)
			|| not BindPlacement(Test, *Muster, TEXT("MusterData"), NewObject<UEnemyBattalionMusterData>(Muster)))
		{
			return false;
		}

		FCoopEnemyPolicy Policy;
		WatchFaults(Test, Policy);
		Policy.M_Map.Muster = Muster;
		Policy.M_Map.RollTank = [&Test](FName, uint32, int32, int32)
		{
			Test.AddError(TEXT("Already gathering the full battalion"));
			return FTrainingOption();
		};

		// A pending async spawn keeps the battalion incomplete without needing a live tank controller.
		FCoopScriptJob Job;
		Job.Spec.Id = TEXT("RT_HeavyTankBattalion");
		Job.Spec.Kind = ECoopSource::Muster;
		Job.Spec.Gather = 1;
		FCoopClaim Tank;
		Tank.Source = Job.Spec.Id;
		const uint64 Key = Policy.M_Claims.Allocate(Tank);
		Job.Gathering.Add(Key);
		Job.Spawning.Add(Key);
		constexpr int64 DeadlineMs = 1000;
		constexpr int64 ExpiredDeadline = -1;
		Job.ArrivalDeadline = DeadlineMs;
		Policy.M_Now = DeadlineMs + 1;
		Test.TestFalse(TEXT("Still gathering"), Policy.Gather(Job));
		Test.TestEqual(TEXT("Deadline reset for retry"), Job.ArrivalDeadline, ExpiredDeadline);
		Test.TestTrue(TEXT("Outstanding spawn retained"), Job.Spawning.Contains(Key));
		return not Test.HasAnyErrors() && LeaveWithoutLateTank(Test, World, Policy, Job, Key);
	}

	/** The tank has spawned but never reaches its slot: the battalion attacks once the wait is over. */
	static bool LeaveWithoutLateTank(FAutomationTestBase& Test, UWorld& World, FCoopEnemyPolicy& Policy,
		FCoopScriptJob& Job, const uint64 Key)
	{
		auto* const Muster = Policy.M_Map.Muster.Get();
		constexpr double FarAwayCm = 100000.;
		const FTransform Blocked(FVector(FarAwayCm, FarAwayCm, 0.));
		auto& Member = Muster->M_MusteringUnits.AddDefaulted_GetRef();
		Member.Unit = World.SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Blocked);
		Member.SlotIndex = 0;
		Job.Spawning.Reset();
		Policy.M_Claims.Rows.FindChecked(Key).bBound = true;
		Test.TestFalse(TEXT("The tank is late"), Muster->GetHaveAllUnitsArrived());
		Test.TestFalse(TEXT("Waits at first"), Policy.Gather(Job));
		Test.TestTrue(TEXT("New deadline"), Job.ArrivalDeadline > Policy.M_Now);
		Policy.M_Now = Job.ArrivalDeadline;
		Test.TestTrue(TEXT("Leaves after the wait"), Policy.Gather(Job));
		Test.TestTrue(TEXT("The late tank attacks too"), Job.Gathering.Contains(Key));
		Test.TestTrue(TEXT("Slots are free for the next battalion"), Muster->M_MusteringUnits.IsEmpty());
		return not Test.HasAnyErrors();
	}

	static bool Run(FAutomationTestBase& Test, bool (*Scenario)(FAutomationTestBase&, UWorld&))
	{
		UWorld* const World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
		if (not Test.TestNotNull(TEXT("Transient fixture world"), World))
		{
			return false;
		}
		ON_SCOPE_EXIT
		{
			World->DestroyWorld(false);
		};
		return Scenario(Test, *World);
	}
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopSortieStopTest, "RTS.Coop.Enemy.SortieStopsOnAirstripLoss",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopSortieStopTest::RunTest(const FString&)
{
	return FCoopSourceStopTestAccess::Run(*this, FCoopSourceStopTestAccess::DestroyAirstrip);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopStalledMusterTest, "RTS.Coop.Enemy.StalledMusterRetries",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopStalledMusterTest::RunTest(const FString&)
{
	return FCoopSourceStopTestAccess::Run(*this, FCoopSourceStopTestAccess::StallMuster);
}

#endif
