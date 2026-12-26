// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Missions/Warsaw/Data/WarsawData.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Missions/Warsaw/Checkpoints/WarsawCheckpointRules.h"
#include "RTS_Survival/Missions/Warsaw/Data/WarsawFilms.h"

#if WITH_DEV_AUTOMATION_TESTS

/** Tests the assets that Tools/WarsawMap/mission/content/build.sh writes; they fail until it has run once. */
namespace WarsawLayoutTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 1;
	const TCHAR* const Folder = TEXT("/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau/");

	// What the mission code asks the layout for by name.
	const FName AskedPoints[] = {
		TEXT("hq"), TEXT("vault"), TEXT("vision"), TEXT("battery"), TEXT("truck"), TEXT("weigh"), TEXT("dump"),
		TEXT("junction"), TEXT("palmhouse"), TEXT("boats"), TEXT("slip_n"), TEXT("slip_m"), TEXT("slip_s"),
		TEXT("dz_breach"), TEXT("dz_breach_2"), TEXT("dz_assault"), TEXT("pocket_brewery"), TEXT("pocket_power"),
		TEXT("pocket_oldtown"), TEXT("g_gate"), TEXT("g_court")
	};
	const FName AskedPaths[] = {TEXT("convoy"), TEXT("convoy_b"), TEXT("raid_6")};

	template <typename TAsset>
	const TAsset* Load(FAutomationTestBase& Test, const TCHAR* const Name)
	{
		const FString Path = FString::Printf(TEXT("%s%s.%s"), Folder, Name, Name);
		const TAsset* const Asset = LoadObject<TAsset>(nullptr, *Path);
		Test.TestNotNull(FString::Printf(TEXT("%s (run content/build.sh)"), Name), Asset);
		return Asset;
	}

	void TestUnits(FAutomationTestBase& Test, const FString& What, const TArray<FEnemyPlacementUnit>& Units)
	{
		Test.TestFalse(What + TEXT(" is empty"), Units.IsEmpty());
		for (const FEnemyPlacementUnit& Unit : Units)
		{
			Test.TestTrue(What + TEXT(": every unit has a type"), Unit.GetIsSet());
		}
	}

	void TestPockets(FAutomationTestBase& Test, const FWarsawCheckpoint& Row, const FWarsawNumbers& Numbers)
	{
		const FString Name = Row.Name.ToString();
		Test.TestEqual(Name + TEXT(": pockets"), Row.Pockets.Num(), FWarsawState::PocketCount);
		for (const FWarsawPocketState& Pocket : Row.Pockets)
		{
			Test.TestEqual(Name + TEXT(": a pocket is empty exactly when it has fallen"),
			               Pocket.Food <= 0.f, not Pocket.GetIsAlive());
			if (Pocket.GetHasJoined())
			{
				Test.TestTrue(Name + TEXT(": a joined pocket got its trucks"), Pocket.Trucks >= Numbers.TrucksToJoin);
			}
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawLayoutPointsTest, "RTS.Warsaw.Layout.Points", WarsawLayoutTestsPrivate::Flags)

bool FWarsawLayoutPointsTest::RunTest(const FString& Parameters)
{
	using namespace WarsawLayoutTestsPrivate;
	const UWarsawLayout* const Layout = Load<UWarsawLayout>(*this, TEXT("DA_Warschau_Layout"));
	if (Layout == nullptr)
	{
		return false;
	}
	for (const FName Point : AskedPoints)
	{
		TestTrue(Point.ToString(), Layout->Points.Contains(Point));
	}
	for (const FName Path : AskedPaths)
	{
		const FWarsawPath* const Found = Layout->FindPath(Path);
		TestTrue(Path.ToString(), Found != nullptr && Found->Points.Num() > 1);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawLayoutRaidsTest, "RTS.Warsaw.Layout.Raids", WarsawLayoutTestsPrivate::Flags)

bool FWarsawLayoutRaidsTest::RunTest(const FString& Parameters)
{
	using namespace WarsawLayoutTestsPrivate;
	const UWarsawLayout* const Layout = Load<UWarsawLayout>(*this, TEXT("DA_Warschau_Layout"));
	const UWarsawTuning* const Tuning = Load<UWarsawTuning>(*this, TEXT("DA_Warschau_Tuning"));
	const UWarsawForces* const Forces = Load<UWarsawForces>(*this, TEXT("DA_Warschau_Forces"));
	if (Layout == nullptr || Tuning == nullptr || Forces == nullptr)
	{
		return false;
	}
	TSet<EWarsawRaidTarget> Targets;
	for (const FWarsawRaidRow& Row : Tuning->Clock.Raids)
	{
		Targets.Add(Row.Target);
		const FWarsawPath* const Path = Layout->FindPath(Row.Path);
		const bool bEndsThere = Path != nullptr && not Path->Points.IsEmpty() && Path->Points.Last().Equals(Row.Place, 1.0);
		TestTrue(Row.Path.ToString() + TEXT(" ends at the place of its row"), bEndsThere);
		TestTrue(Row.Path.ToString() + TEXT(" has units for its weight"), Forces->RaidsByWeight.IsValidIndex(Row.Weight - 1));
	}
	constexpr int32 AllTargets = 6;
	TestEqual(TEXT("Raid targets"), Targets.Num(), AllTargets);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawLayoutForcesTest, "RTS.Warsaw.Layout.Forces", WarsawLayoutTestsPrivate::Flags)

bool FWarsawLayoutForcesTest::RunTest(const FString& Parameters)
{
	using namespace WarsawLayoutTestsPrivate;
	const UWarsawLayout* const Layout = Load<UWarsawLayout>(*this, TEXT("DA_Warschau_Layout"));
	const UWarsawForces* const Forces = Load<UWarsawForces>(*this, TEXT("DA_Warschau_Forces"));
	if (Layout == nullptr || Forces == nullptr)
	{
		return false;
	}
	for (const FWarsawGarrison& Garrison : Forces->Garrisons)
	{
		const FString Name = Garrison.Point.ToString();
		TestTrue(Name + TEXT(" is a point"), Layout->Points.Contains(Garrison.Point));
		TestTrue(Name + TEXT(" stands at a point"), Garrison.StandAt.IsNone() || Layout->Points.Contains(Garrison.StandAt));
		TestUnits(*this, Name, Garrison.Units);
	}
	for (const FWarsawUnits& Raid : Forces->RaidsByWeight)
	{
		TestUnits(*this, TEXT("Raid"), Raid.Units);
	}
	TestUnits(*this, TEXT("Praga probe"), Forces->PragaProbe.Units);
	TestUnits(*this, TEXT("Late division"), Forces->LateDivision.Units);
	TestFalse(TEXT("Convoy is not set"), Forces->Convoy.IsNull());
	TestFalse(TEXT("Grain truck is not set"), Forces->GrainTruck.IsNull());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawLayoutCheckpointsTest, "RTS.Warsaw.Layout.Checkpoints", WarsawLayoutTestsPrivate::Flags)

bool FWarsawLayoutCheckpointsTest::RunTest(const FString& Parameters)
{
	using namespace WarsawLayoutTestsPrivate;
	const UWarsawLayout* const Layout = Load<UWarsawLayout>(*this, TEXT("DA_Warschau_Layout"));
	const UWarsawTuning* const Tuning = Load<UWarsawTuning>(*this, TEXT("DA_Warschau_Tuning"));
	const UWarsawForces* const Forces = Load<UWarsawForces>(*this, TEXT("DA_Warschau_Forces"));
	const UWarsawCheckpoints* const Checkpoints = Load<UWarsawCheckpoints>(*this, TEXT("DA_Warschau_Checkpoints"));
	if (Layout == nullptr || Tuning == nullptr || Forces == nullptr || Checkpoints == nullptr)
	{
		return false;
	}
	TSet<FName> Names;
	for (const FWarsawCheckpoint& Row : Checkpoints->Checkpoints)
	{
		const FString Name = Row.Name.ToString();
		TestFalse(Name + TEXT(" is there twice"), Names.Contains(Row.Name));
		Names.Add(Row.Name);
		TestTrue(Name + TEXT(": force point"), Layout->Points.Contains(Row.ForcePoint));
		TestPockets(*this, Row, Tuning->Clock);
		for (const FName Dead : Row.DeadGarrisons)
		{
			const bool bIsKnown = Forces->Garrisons.ContainsByPredicate(
				[Dead](const FWarsawGarrison& Garrison) { return Garrison.Point == Dead; });
			TestTrue(FString::Printf(TEXT("%s: %s is a garrison"), *Name, *Dead.ToString()), bIsKnown);
		}
		const FWarsawState State = WarsawCheckpointRules::MakeState(Tuning->Clock, Row, Seed);
		TestEqual(Name + TEXT(": stage"), State.Stage, Row.Stage);
		TestEqual(Name + TEXT(": breached"), State.bIsBreached, Row.bIsBreached);
		TestTrue(Name + TEXT(": the vault still holds"), not State.bIsBreached || State.VaultLeft > 0.f);
	}
	constexpr int32 FewestCheckpoints = 14;
	TestTrue(TEXT("Checkpoints"), Names.Num() >= FewestCheckpoints);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawLayoutWordsTest, "RTS.Warsaw.Layout.CuesAndFilms", WarsawLayoutTestsPrivate::Flags)

bool FWarsawLayoutWordsTest::RunTest(const FString& Parameters)
{
	using namespace WarsawLayoutTestsPrivate;
	const UWarsawCues* const Cues = Load<UWarsawCues>(*this, TEXT("DA_Warschau_Cues"));
	const UWarsawFilms* const Films = Load<UWarsawFilms>(*this, TEXT("DA_Warschau_Films"));
	if (Cues == nullptr || Films == nullptr)
	{
		return false;
	}
	for (const TPair<FName, FWarsawCue>& Cue : Cues->Cues)
	{
		TestFalse(Cue.Key.ToString() + TEXT(" has no line"), Cue.Value.Variants.IsEmpty());
		for (const FWarsawCueLine& Line : Cue.Value.Variants)
		{
			TestFalse(Cue.Key.ToString() + TEXT(" has no words"), Line.Text.IsEmpty());
		}
	}
	for (const TPair<FName, FWarsawFilm>& Film : Films->Films)
	{
		const FString Name = Film.Key.ToString();
		TestFalse(Name + TEXT(" has no shots"), Film.Value.Shots.IsEmpty());
		TestTrue(Name + TEXT(": radio cue"), Film.Value.RadioCue.IsNone() || Cues->Cues.Contains(Film.Value.RadioCue));
	}
	return true;
}

#endif
