#include "CoopFixtures.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "../Manifest/CoopEncounterData.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopDataGolden, "RTS.Coop.Data.NativeGoldens",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopDataGolden::RunTest(const FString&)
{
	using namespace CoopEncounter;
	FString Error;
	TestTrue(TEXT("cost switches"), VerifyCosts(Error));
	TestEqual(TEXT("cargo"), Value(TEXT("Aircraft_PE8")), 0);
	TestEqual(TEXT("bomber"), Value(TEXT("Aircraft_PE8_4x1000")), 40);
	TestEqual(TEXT("support"), Value(TEXT("Tank_ZilFuel")), 2);
	TestEqual(TEXT("unknown"), Value(TEXT("missing")), INDEX_NONE);
	constexpr int32 Base[] = {80, 104, 136, 248, 248};
	constexpr int32 Target[] = {112, 146, 191, 348, 348};
	constexpr int32 Actual[] = {112, 148, 192, 348, 348};
	constexpr int32 Flights[] = {2, 3, 3, 5, 5};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Base); ++Index)
	{
		const auto Difficulty = static_cast<ERTSGameDifficulty>(Index);
		const FCoopJob Job = Resolve(CoopFixtures::Reichstag(Difficulty), {});
		TestTrue(TEXT("resolved"), Job.Error.IsEmpty());
		TestEqual(TEXT("original"), Job.OriginalCV, Base[Index]);
		TestEqual(TEXT("target"), Job.Target, Target[Index]);
		TestEqual(TEXT("total"), Job.Total, Actual[Index]);
		TestEqual(TEXT("sortie"), Resolve(CoopFixtures::Sortie(Difficulty), {}).Units.Num(), Flights[Index]);
		if (Difficulty == ERTSGameDifficulty::Normal)
		{
			TestEqual(TEXT("heavy"), Job.FirstCV, 76);
			TestEqual(TEXT("light"), Job.SecondCV, 72);
		}
	}
	const FCoopJob Patrol = Resolve(CoopFixtures::Patrol(false), {});
	const FCoopJob Air = Resolve(CoopFixtures::Patrol(true), {});
	TestEqual(TEXT("ground source"), Patrol.OriginalCV, 48);
	TestEqual(TEXT("ground"), Patrol.Total, 68);
	TestEqual(TEXT("payload source"), Air.OriginalCV, 52);
	TestEqual(TEXT("payload target"), Air.Target, 73);
	TestEqual(TEXT("payload"), Air.Total, 76);
	TestEqual(TEXT("four pads per load"), Air.Capacity, 4);
	TestEqual(TEXT("pads"), Air.Departures, 2);
	if (not TestEqual(TEXT("two full loads"), Air.Units.Num(), 8))
	{
		return false;
	}
	TestEqual(TEXT("last squad fits second load"), Air.Units.Last().Pick.Type, FString(TEXT("Squad_Rus_Okhotnik")));
	TestEqual(TEXT("alternation"), Seat(1, 1), 2);
	return true;
}

namespace CoopProof
{
	static bool Conserved(const FCoopRecipe& Recipe, const FCoopRoll Roll)
	{
		const FCoopJob Job = CoopEncounter::Resolve(Recipe, Roll);
		const FCoopJob Again = CoopEncounter::Resolve(Recipe, Roll);
		const FCoopJob Base = CoopEncounter::Originals(Recipe, Roll);
		if (not Job.Error.IsEmpty() || Job.Originals != Base.Units.Num() || Job.Total < Job.Target ||
			Job.Total != Job.FirstCV + Job.SecondCV || Job.Units.Num() != Again.Units.Num() ||
			Job.Target != (7 * Base.Total + 4) / 5 || Job.Units.Num() < Job.Originals)
		{
			return false;
		}
		int32 Bosses = 0;
		TMap<int32, int32> PerSeat;
		TMap<int32, int32> Loads;
		TSet<int32> Cars;
		int32 Actual[3] = {};
		for (int32 Index = 0; Index < Job.Units.Num(); ++Index)
		{
			const FCoopMember& Unit = Job.Units[Index];
			Bosses += Unit.bBoss;
			if (Unit.Share < 1 || Unit.Share > 2 || Unit.Share != Again.Units[Index].Share ||
				Unit.Pick.Type != Again.Units[Index].Pick.Type ||
				(Index < Job.Originals && Unit.Pick.Type != Base.Units[Index].Pick.Type) ||
				(Index >= Job.Originals && (Unit.Pick.bUnique || not Base.Units.ContainsByPredicate([&Unit](const FCoopMember& Other)
				{
					return not Other.Pick.bUnique && Other.Pick.Type == Unit.Pick.Type;
				}))) || ++PerSeat.FindOrAdd(Unit.Departure * 3 + Unit.Share) > Recipe.PerSeat ||
				++Loads.FindOrAdd(Unit.Departure) > Job.Capacity)
			{
				return false;
			}
			Actual[Unit.Share] += Unit.Value;
			if (Recipe.Group == ECoopGroup::Rail)
			{
				Cars.Add(Unit.Departure * Job.Capacity + Unit.Car);
			}
		}
		return Actual[1] == Job.FirstCV && Actual[2] == Job.SecondCV &&
			(Recipe.Group != ECoopGroup::Rail || Cars.Num() == Job.Units.Num()) &&
			Bosses == int32(Roll.Wave == Recipe.Waves && not Recipe.Boss.Type.IsEmpty());
	}

	static int32 Score(const FCoopJob& Job, const uint32 Mask)
	{
		int32 Difference = 0;
		int32 Count = 0;
		TMap<FString, int32> Mix;
		int32 Squads[2] = {};
		int32 Vehicles[2] = {};
		for (int32 Index = 0; Index < Job.Units.Num(); ++Index)
		{
			const FCoopMember& Unit = Job.Units[Index];
			const int32 Side = (Mask >> Index) & 1;
			const int32 Sign = Side ? 1 : -1;
			Difference += Sign * Unit.Value;
			Count += Sign;
			Mix.FindOrAdd(Unit.Pick.Type) += Sign;
			++(Unit.Pick.Type.StartsWith(TEXT("Squad_")) ? Squads[Side] : Vehicles[Side]);
		}
		if ((Squads[0] + Squads[1] >= 2 && Squads[0] * Squads[1] == 0) ||
			(Vehicles[0] + Vehicles[1] >= 2 && Vehicles[0] * Vehicles[1] == 0))
		{
			return MAX_int32;
		}
		const int32 Radix = Job.Units.Num() + 1;
		int32 Result = (FMath::Abs(Difference) * Radix + FMath::Abs(Count)) * Radix;
		for (const auto& Pair : Mix)
		{
			Result += FMath::Abs(Pair.Value);
		}
		return Result;
	}

	static bool Optimal(FCoopJob Job)
	{
		if (not CoopEncounter::Split(Job))
		{
			return false;
		}
		uint32 Chosen = 0;
		for (int32 Index = 0; Index < Job.Units.Num(); ++Index)
		{
			Chosen |= uint32(Job.Units[Index].Share == 1) << Index;
		}
		const int32 ScoreChosen = Score(Job, Chosen);
		for (uint32 Mask = 1; Mask + 1 < (1u << Job.Units.Num()); ++Mask)
		{
			if (Score(Job, Mask) < ScoreChosen)
			{
				return false;
			}
		}
		return ScoreChosen != MAX_int32;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopDataProperty, "RTS.Coop.Data.RandomAndExhaustive",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopDataProperty::RunTest(const FString&)
{
	constexpr int32 Seeds = 100;
	for (int32 Index = 0; Index <= static_cast<int32>(ERTSGameDifficulty::Ironman); ++Index)
	{
		const auto Difficulty = static_cast<ERTSGameDifficulty>(Index);
		FCoopRecipe Rail = CoopFixtures::Random(ECoopGroup::Rail, Difficulty);
		const FCoopRecipe Muster = CoopFixtures::Random(ECoopGroup::Muster, Difficulty);
		Rail.Capacity = 7;
		Rail.PerSeat = 4;
		for (int32 Seed = 0; Seed < Seeds; ++Seed)
		{
			TestTrue(TEXT("rail"), CoopProof::Conserved(Rail, {Seed, Index, Rail.Waves}));
			TestTrue(TEXT("muster"), CoopProof::Conserved(Muster, {Seed, Index, 1}));
		}
		Rail.Slots[0].Count = Rail.Slots[0].Maximum = 7;
		for (int32 Seed = 0; Seed < Seeds; ++Seed)
		{
			TestTrue(TEXT("exhaustive"), CoopProof::Optimal(CoopEncounter::Originals(Rail, {Seed, 0, 1})));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopDataBoundary, "RTS.Coop.Data.ValidationAndCache",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopDataBoundary::RunTest(const FString&)
{
	using namespace CoopEncounter;
	FCoopRecipe Recipe = CoopFixtures::Patrol(false);
	Recipe.Slots.SetNum(1);
	FCoopPick& Pick = Recipe.Slots[0].Options[0];
	Pick.Type = TEXT("Tank_T34_Harvester");
	TestEqual(TEXT("zero"), Resolve(Recipe, {}).Units.Num(), 2);
	Pick.Type = TEXT("Tank_IS_1");
	Pick.bUnique = true;
	TestTrue(TEXT("needs escort"), Resolve(Recipe, {}).Error.StartsWith(TEXT("MissingEscort")));
	Recipe.Escorts.Add(CoopFixtures::Patrol(false).Slots[2].Options[0]);
	TestEqual(TEXT("ordinary escorts"), Resolve(Recipe, {}).Total, 140);
	Pick.SpawnIndex = Recipe.Points;
	TestTrue(TEXT("bad point"), Resolve(Recipe, {}).Error.StartsWith(TEXT("MissingSpawn")));
	Pick.SpawnIndex = INDEX_NONE;
	Pick.Type = TEXT("Unknown");
	TestTrue(TEXT("unknown"), Resolve(Recipe, {}).Error.StartsWith(TEXT("UnknownCV")));
	const auto MusterSource = CoopFixtures::Random(ECoopGroup::Muster, ERTSGameDifficulty::Hard);
	FCoopEncounterProvider Provider;
	FString Error;
	TestFalse(TEXT("duplicate"), Provider.InstallFixture({MusterSource, MusterSource}, Error));
	TestTrue(TEXT("fixture"), Provider.InstallFixture({MusterSource}, Error));
	const auto Living = Provider.Gather(MusterSource.Source, MusterSource.Difficulty, {});
	if (not TestFalse(TEXT("living"), Living.Units.IsEmpty()))
	{
		return false;
	}
	const auto Job = Provider.ReleaseMuster(MusterSource.Source, MusterSource.Difficulty, {}, {Living.Units[0].Pick});
	TestEqual(TEXT("survivors"), Job.Originals, 1);
	TestEqual(TEXT("retry"), Provider.ReleaseMuster(MusterSource.Source, MusterSource.Difficulty, {}, {}).Total, Job.Total);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopDataOverrides, "RTS.Coop.Data.OverridesAndPosts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopDataOverrides::RunTest(const FString&)
{
	using namespace CoopEncounter;
	FCoopRecipe Recipe = CoopFixtures::Patrol(false);
	Recipe.Slots[1].From = ERTSGameDifficulty::Hard;
	Recipe.Slots[2].From = ERTSGameDifficulty::Brutal;
	TestEqual(TEXT("normal base only"), Originals(Recipe, {}).OriginalCV, 8);
	Recipe.Difficulty = ERTSGameDifficulty::Hard;
	TestEqual(TEXT("hard extra"), Originals(Recipe, {}).OriginalCV, 28);
	Recipe.Difficulty = ERTSGameDifficulty::Ironman;
	TestEqual(TEXT("cumulative"), Originals(Recipe, {}).OriginalCV, 48);
	Recipe.Group = ECoopGroup::Guard;
	Recipe.Slots.SetNum(1);
	Recipe.Slots[0].Count = Recipe.Slots[0].Maximum = 1;
	Recipe.Slots[0].Options[0].Post = TEXT("Gate1");
	FCoopSlot Second = Recipe.Slots[0];
	Second.Options[0].Post = TEXT("Gate2");
	Second.Options[0].Rank = 2;
	Second.Options[0].SpawnIndex = 0;
	Recipe.Slots.Add(Second);
	TestTrue(TEXT("no post"), Resolve(Recipe, {}).Error.StartsWith(TEXT("NoAdjacentPost")));
	Recipe.Slots[1].Options[0].Adjacent.Add(TEXT("Gate3"));
	const FCoopJob Guards = Resolve(Recipe, {});
	if (not TestEqual(TEXT("one extra"), Guards.Units.Num(), 3))
	{
		return false;
	}
	TestEqual(TEXT("adjacent"), Guards.Units.Last().Pick.Post, FString(TEXT("Gate3")));
	TestEqual(TEXT("rank"), Guards.Units.Last().Pick.Rank, 2);
	TestEqual(TEXT("point"), Guards.Units.Last().Pick.SpawnIndex, 0);
	TestEqual(TEXT("local"), Guards.Units.Last().Share, 0);
	Recipe = CoopFixtures::Reichstag(ERTSGameDifficulty::Normal);
	Recipe.Capacity = 13;
	const FCoopJob Compact = Resolve(Recipe, {});
	if (not TestEqual(TEXT("cover gap instead of three squads"), Compact.Units.Num(), 13))
	{
		return false;
	}
	TestEqual(TEXT("smallest covering vehicle"), Compact.Units.Last().Pick.Type, FString(TEXT("Tank_SU_76")));
	Recipe.Capacity = 1;
	TestEqual(TEXT("paired capacity"), Resolve(Recipe, {}).Error, FString(TEXT("UnpairedCapacity")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopDataDigest, "RTS.Coop.Data.CanonicalFields",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopDataDigest::RunTest(const FString&)
{
	FCoopBundle Bundle;
	Bundle.Name = TEXT("Test");
	FCoopEncounterRow& Row = Bundle.Rows.AddDefaulted_GetRef();
	Row.Recipe = CoopFixtures::Reichstag(ERTSGameDifficulty::Normal);
	Row.Golden = CoopEncounter::Resolve(Row.Recipe, {});
	const FString Seal = CoopData::Digest(Bundle);
	TestEqual(TEXT("sha256 length"), Seal.Len(), 64);
	TestEqual(TEXT("same logical data"), CoopData::Digest(Bundle), Seal);
	++Row.Golden.Target;
	TestNotEqual(TEXT("edited output"), CoopData::Digest(Bundle), Seal);
	--Row.Golden.Target;
	Row.Recipe.Slots.Swap(0, 1);
	TestNotEqual(TEXT("authored order"), CoopData::Digest(Bundle), Seal);
	FCoopEncounterProvider Provider;
	FString Error;
	TestFalse(TEXT("missing manifest"), Provider.Install({}, Error));
	TestEqual(TEXT("named missing manifest"), Error, FString(TEXT("PartialManifest")));
	return true;
}
#endif
