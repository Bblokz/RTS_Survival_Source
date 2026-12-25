// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on what the triggers hear of a match: buildings, hits and regions. A small empty world with actors that are nothing.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Math/RandomStream.h"
#include "RTS_Survival/Game/MatchEvents/RTSMatchEventSubsystem.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderHappened.h"
#include "UObject/ObjectKey.h"

namespace WorldBuilderAttack3EventsPrivate
{
	using EStage = ERTSMatchEventStage;
	using FUnitPlaces = TArray<TPair<FObjectKey, FVector2D>>;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 1945;

	struct FHeardWorld
	{
		UWorld* World = nullptr;
		URTSMatchEventSubsystem* Events = nullptr;
		TArray<EStage> Heard;
		TMap<const AActor*, int32> HitsOf;

		FHeardWorld()
		{
			constexpr bool bInformEngine = false;
			World = UWorld::CreateWorld(EWorldType::Game, bInformEngine);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			Events = World->GetSubsystem<URTSMatchEventSubsystem>();
		}

		~FHeardWorld()
		{
			constexpr bool bInformEngine = false;
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(bInformEngine);
		}

		FHeardWorld(const FHeardWorld&) = delete;
		FHeardWorld& operator=(const FHeardWorld&) = delete;

		/** From now on somebody listens, as the triggers do once the forces of the map have arrived and the intro is over. */
		void Listen()
		{
			Events->OnMatchEvent.AddLambda([this](const FRTSMatchEvent& Event)
			{
				Heard.Add(Event.Stage);
				++HitsOf.FindOrAdd(Event.Unit);
			});
		}

		int32 CountHeard(const EStage Stage) const
		{
			int32 Count = 0;
			for (const EStage Each : Heard)
			{
				Count += Each == Stage ? 1 : 0;
			}
			return Count;
		}
	};

	/** @return How many of the units were not told about exactly this often. */
	int32 CountWrong(const FHeardWorld& Match, const TArray<AActor*>& Units, const int32 Wanted)
	{
		int32 Wrong = 0;
		for (const AActor* const Unit : Units)
		{
			Wrong += Match.HitsOf.FindRef(Unit) == Wanted ? 0 : 1;
		}
		return Wrong;
	}

	void HitAll(const TArray<AActor*>& Units)
	{
		for (AActor* const Unit : Units)
		{
			URTSMatchEventSubsystem::ReportHit(*Unit);
		}
	}

	TArray<AActor*> SpawnUnits(UWorld& World, const int32 Count)
	{
		TArray<AActor*> Units;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Units.Add(World.SpawnActor<AActor>());
		}
		return Units;
	}

	void AddRegion(FWorldBuilderMission& Mission, const int32 Key, const EWorldBuilderRegionShape Shape, const FVector2D& Position,
	               const FVector2D& HalfSize)
	{
		FWorldBuilderPoint& Region = Mission.Points.AddDefaulted_GetRef();
		Region.Key = Key;
		Region.Shape = Shape;
		Region.Position = Position;
		Region.HalfSize = HalfSize;
	}

	constexpr int32 RegionKeys[] = {21, 22, 23, 24};
	constexpr int32 KeyCount = static_cast<int32>(UE_ARRAY_COUNT(RegionKeys));
	constexpr int32 CodesPerUnit = 10;

	/** What a region watch has to tell, worked out from two looks in the slow and plain way. */
	struct FRegionModel
	{
		const FWorldBuilderMission& Mission;
		TArray<FObjectKey> Units;
		// By unit; unset for one that is not on the map.
		TArray<TOptional<FVector2D>> Places;

		bool GetIsIn(const int32 Unit, const int32 Region) const
		{
			const FWorldBuilderPoint* const Shape = Mission.FindRegion(RegionKeys[Region]);
			return Shape && Places[Unit].IsSet() && Shape->GetContains(Places[Unit].GetValue());
		}

		/** @return One number for a crossing, so that lists of them can be compared. */
		static int32 GetCode(const int32 Unit, const int32 Region, const bool bEnters)
		{
			return Unit * CodesPerUnit + Region * 2 + (bEnters ? 1 : 0);
		}

		TArray<bool> ListInside() const
		{
			TArray<bool> Inside;
			for (int32 Index = 0; Index < Units.Num() * KeyCount; ++Index)
			{
				Inside.Add(GetIsIn(Index / KeyCount, Index % KeyCount));
			}
			return Inside;
		}

		void Move(const FRandomStream& Random)
		{
			constexpr double MapCm = 4000.0;
			for (TOptional<FVector2D>& Place : Places)
			{
				const int32 Change = Random.RandRange(0, 9);
				if (Change == 0)
				{
					Place.Reset();
				}
				else if (Change < 5)
				{
					Place = FVector2D(Random.FRandRange(-MapCm, MapCm), Random.FRandRange(-MapCm, MapCm));
				}
			}
		}

		FUnitPlaces ListPlaces() const
		{
			FUnitPlaces Listed;
			for (int32 Unit = 0; Unit < Units.Num(); ++Unit)
			{
				if (Places[Unit].IsSet())
				{
					Listed.Emplace(Units[Unit], Places[Unit].GetValue());
				}
			}
			return Listed;
		}
	};

	TArray<int32> ListCodes(const FRegionModel& Model, const TArray<FWorldBuilderRegionWatch::FCrossing>& Crossings)
	{
		TArray<int32> Codes;
		for (const FWorldBuilderRegionWatch::FCrossing& Crossing : Crossings)
		{
			int32 Region = 0;
			while (Region < KeyCount - 1 && RegionKeys[Region] != Crossing.RegionKey)
			{
				++Region;
			}
			Codes.Add(FRegionModel::GetCode(Model.Units.IndexOfByKey(Crossing.Unit), Region, Crossing.bEnters));
		}
		Codes.Sort();
		return Codes;
	}

	TArray<int32> ListWanted(const TArray<bool>& Before, const TArray<bool>& Now)
	{
		TArray<int32> Codes;
		for (int32 Index = 0; Index < Now.Num(); ++Index)
		{
			if (Before[Index] != Now[Index])
			{
				Codes.Add(FRegionModel::GetCode(Index / KeyCount, Index % KeyCount, Now[Index]));
			}
		}
		Codes.Sort();
		return Codes;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack3EarlyBuildingTest, "RTS.WorldBuilder.Attack3.BuildingBegunBeforeTriggers",
	WorldBuilderAttack3EventsPrivate::Flags)

bool FWorldBuilderAttack3EarlyBuildingTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack3EventsPrivate;
	FHeardWorld Match;
	if (not TestNotNull(TEXT("The match has the events"), Match.Events))
	{
		return false;
	}
	AActor& Early = *Match.World->SpawnActor<AActor>();
	AActor& Dropped = *Match.World->SpawnActor<AActor>();
	AActor& Later = *Match.World->SpawnActor<AActor>();
	AActor& Placed = *Match.World->SpawnActor<AActor>();
	// The player builds at once; the triggers only begin when the forces of the map have arrived and the intro is over.
	URTSMatchEventSubsystem::ReportBuilding(Early, EStage::Started);
	URTSMatchEventSubsystem::ReportBuilding(Dropped, EStage::Started);
	Match.Listen();
	URTSMatchEventSubsystem::ReportBuilding(Later, EStage::Started);
	URTSMatchEventSubsystem::ReportBuilding(Later, EStage::Finished);
	TestEqual(TEXT("Control: a building begun while the triggers run is reported when it is finished"), Match.CountHeard(EStage::Finished), 1);
	URTSMatchEventSubsystem::ReportBuilding(Placed, EStage::Finished);
	TestEqual(TEXT("Control: what stood there at the start and only unfolds is not built"), Match.CountHeard(EStage::Finished), 1);

	Match.Heard.Reset();
	URTSMatchEventSubsystem::ReportBuilding(Early, EStage::Finished);
	TestEqual(TEXT("A building that the player began in the first seconds, before the triggers ran, is finished during the match: the event "
		"\"something is built\" must come once"), Match.CountHeard(EStage::Finished), 1);
	URTSMatchEventSubsystem::ReportBuilding(Dropped, EStage::Cancelled);
	TestEqual(TEXT("The same for one that the player cancels during the match"), Match.CountHeard(EStage::Cancelled), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack3CrowdTest, "RTS.WorldBuilder.Attack3.CrowdIsHitAtOnce",
	WorldBuilderAttack3EventsPrivate::Flags)

bool FWorldBuilderAttack3CrowdTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack3EventsPrivate;
	// More than the list of hits wants to remember.
	constexpr int32 Crowd = 700;
	constexpr int32 Replaced = 100;
	constexpr double Start = 100.0;
	FHeardWorld Match;
	if (not TestNotNull(TEXT("The match has the events"), Match.Events))
	{
		return false;
	}
	Match.Listen();
	TArray<AActor*> Units = SpawnUnits(*Match.World, Crowd);
	Match.World->TimeSeconds = Start;
	HitAll(Units);
	TestEqual(TEXT("Units of a crowd of 700 whose first hit was not told exactly once"), CountWrong(Match, Units, 1), 0);
	Match.World->TimeSeconds = Start + 4.5;
	HitAll(Units);
	TestEqual(TEXT("Units that were told again within 5 seconds, although \"at most every 5 seconds for the same unit\""),
	          CountWrong(Match, Units, 1), 0);
	for (int32 Index = 0; Index < Replaced; ++Index)
	{
		Units[Index]->Destroy();
		Units[Index] = Match.World->SpawnActor<AActor>();
	}
	Match.HitsOf.Reset();
	HitAll(Units);
	Units.SetNum(Replaced);
	TestEqual(TEXT("New units whose first hit was swallowed because of units that are gone"), CountWrong(Match, Units, 1), 0);
	Match.HitsOf.Reset();
	Match.World->TimeSeconds = Start + 10.0;
	HitAll(Units);
	TestEqual(TEXT("Units that are still attacked after more than 5 seconds and were not told again"), CountWrong(Match, Units, 1), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack3RegionTest, "RTS.WorldBuilder.Attack3.RegionsAgainstModel",
	WorldBuilderAttack3EventsPrivate::Flags)

bool FWorldBuilderAttack3RegionTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack3EventsPrivate;
	constexpr int32 UnitCount = 24;
	constexpr int32 Looks = 400;
	FWorldBuilderMission Mission;
	// Two that overlap and one inside another; the last one is not on the map at all.
	AddRegion(Mission, RegionKeys[0], EWorldBuilderRegionShape::Circle, FVector2D(0.0, 0.0), FVector2D(2000.0));
	AddRegion(Mission, RegionKeys[1], EWorldBuilderRegionShape::Box, FVector2D(1500.0, 0.0), FVector2D(1500.0, 800.0));
	AddRegion(Mission, RegionKeys[2], EWorldBuilderRegionShape::Circle, FVector2D(0.0, 0.0), FVector2D(500.0));
	FRegionModel Model{Mission, {}, {}};
	for (int32 Unit = 0; Unit < UnitCount; ++Unit)
	{
		Model.Units.Add(FObjectKey(NewObject<UWorldBuilderCatalog>()));
	}
	Model.Places.SetNum(UnitCount);
	FWorldBuilderRegionWatch Watch;
	for (const int32 Key : RegionKeys)
	{
		Watch.Watch(Key);
	}
	const FRandomStream Random(Seed);
	Model.Move(Random);
	TestEqual(TEXT("Who stands in a region at the start has not entered it"), Watch.Look(Mission, Model.ListPlaces()).Num(), 0);
	int32 Crossed = 0;
	for (int32 Look = 0; Look < Looks; ++Look)
	{
		const TArray<bool> Before = Model.ListInside();
		Model.Move(Random);
		const TArray<int32> Wanted = ListWanted(Before, Model.ListInside());
		const TArray<int32> Told = ListCodes(Model, Watch.Look(Mission, Model.ListPlaces()));
		Crossed += Wanted.Num();
		if (Told != Wanted)
		{
			AddError(FString::Printf(TEXT("Look %d: units crossed %d edges of regions, and the triggers were told of %d or of others"), Look,
			                         Wanted.Num(), Told.Num()));
			return false;
		}
	}
	TestTrue(FString::Printf(TEXT("The test means something: %d crossings"), Crossed), Crossed > Looks);
	return true;
}

#endif
