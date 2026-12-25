// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on undo together with mirroring: starts with their units, whole maps that are mirrored, and random work with the mirror on.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderAutoMirror.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMirror.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStartOwners.h"

namespace WorldBuilderAttack4UndoPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 1944;
	// Well inside the smallest map.
	constexpr float ReachCm = 18000.f;
	const FName Kinds[] = {FName(TEXT("tree")), FName(TEXT("house")), FName(TEXT("rock"))};

	// The pivot of every thing of these maps is its middle.
	const auto GetNoOffset = [](const FName) { return FVector2D::ZeroVector; };

	EWorldBuilderOwner GetPlayer(const int32 Start)
	{
		return static_cast<EWorldBuilderOwner>(static_cast<int32>(EWorldBuilderOwner::Player1) + Start);
	}

	/** Everything of a map that mirroring can change. */
	struct FContent
	{
		TArray<FWorldBuilderObject> Objects;
		TArray<FWorldBuilderStart> Starts;
		TArray<FWorldBuilderRoad> Roads;
		TArray<FWorldBuilderFog> Fog;
		TArray<FWorldBuilderLamp> Lamps;
		FWorldBuilderMission Mission;

		explicit FContent(const FWorldBuilderDocument& Document)
			: Objects(Document.Objects)
			, Starts(Document.Header.Starts)
			, Roads(Document.Roads)
			, Fog(Document.Fog)
			, Lamps(Document.Lamps)
			, Mission(Document.Mission)
		{
		}

		/** @return The names of the parts that differ; empty when all is the same. */
		FString Compare(const FContent& Other) const
		{
			FString Different;
			const auto Note = [&Different](const bool bIsSame, const TCHAR* const Part)
			{
				Different += bIsSame ? FString() : FString(Part) + TEXT(" ");
			};
			Note(Objects == Other.Objects, TEXT("objects"));
			Note(Starts == Other.Starts, TEXT("starts"));
			Note(Roads == Other.Roads, TEXT("roads"));
			Note(Fog == Other.Fog, TEXT("fog"));
			Note(Lamps == Other.Lamps, TEXT("lights"));
			Note(Mission.Points == Other.Mission.Points, TEXT("points"));
			Note(Mission.Groups == Other.Mission.Groups, TEXT("forces"));
			Note(Mission == Other.Mission, TEXT("mission"));
			return Different.TrimEnd();
		}
	};

	/** A map on which every edit is copied to the other parts, and goes into the history as the editor does it. */
	struct FMirroredMap
	{
		FWorldBuilderDocument Document;
		FWorldBuilderMirrorOptions Options;
		FWorldBuilderHistory History;

		explicit FMirroredMap(const EWorldBuilderMapType Type)
		{
			Document.Header.Type = Type;
			Document.Header.ComponentsPerSide = WorldBuilderLimits::SmallMapComponents;
			Options = FWorldBuilderMirrorOptions::MakeFor(Type);
		}

		FText Add(FWorldBuilderEdit&& Edit)
		{
			FWorldBuilderEdit Copy;
			const FText Problem = WorldBuilderAutoMirror::CopyContent(Options, GetNoOffset, Edit, Document, Copy);
			Copy.bFollowsPrevious = true;
			History.Add(MoveTemp(Edit));
			History.Add(MoveTemp(Copy));
			return Problem;
		}

		/** Takes back one whole step, as Ctrl+Z does. @return False when there was none. */
		bool Undo()
		{
			const FWorldBuilderEdit* Edit = History.Undo(Document, Document.Terrain);
			const bool bHasUndone = Edit != nullptr;
			while (Edit && Edit->bFollowsPrevious)
			{
				Edit = History.Undo(Document, Document.Terrain);
			}
			return bHasUndone;
		}

		bool Redo()
		{
			const bool bHasRedone = History.Redo(Document, Document.Terrain) != nullptr;
			while (History.GetDoesNextFollow())
			{
				(void)History.Redo(Document, Document.Terrain);
			}
			return bHasRedone;
		}
	};

	FVector2D MakePlace(const FRandomStream& Random)
	{
		return FVector2D(Random.FRandRange(-ReachCm, ReachCm), Random.FRandRange(-ReachCm, ReachCm));
	}

	/** @return A place that lies on a line through the middle now and then: there a thing can be its own copy. */
	FVector2D MakePlaceNearAxis(const FRandomStream& Random)
	{
		const FVector2D Place = MakePlace(Random);
		constexpr int32 WaysToPlace = 7;
		switch (Random.RandRange(0, WaysToPlace))
		{
		case 0: return FVector2D(0.0, Place.Y);
		case 1: return FVector2D(Place.X, 0.0);
		case 2: return FVector2D(Place.X, Place.X);
		case 3: return FVector2D(Place.X, -Place.X);
		default: return Place;
		}
	}

	FString Describe(const FWorldBuilderMirrorOptions& Options)
	{
		return FString::Printf(TEXT("way %d, side %d"), static_cast<int32>(Options.Way), static_cast<int32>(Options.Side));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack4UndoTwiceTest, "RTS.WorldBuilder.Attack4.UndoOfObjectChangedTwice",
	WorldBuilderAttack4UndoPrivate::Flags)

/** One edit can change an object twice; the copy of a deleted start does so with the units of the players. */
bool FWorldBuilderAttack4UndoTwiceTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack4UndoPrivate;
	FWorldBuilderDocument Document;
	FWorldBuilderObject Unit;
	Unit.CatalogId = Kinds[0];
	Unit.Owner = EWorldBuilderOwner::Player1;
	const int32 Key = Document.AddObject(Unit);
	const FWorldBuilderObject First = *Document.FindObject(Key);
	FWorldBuilderObject Second = First;
	Second.Owner = EWorldBuilderOwner::Player2;
	FWorldBuilderObject Third = First;
	Third.Owner = EWorldBuilderOwner::Player3;
	FWorldBuilderEdit Edit;
	Edit.Objects.Add({First, Second});
	Edit.Objects.Add({Second, Third});
	*Document.FindObject(Key) = Third;
	FWorldBuilderHistory History;
	History.Add(MoveTemp(Edit));
	(void)History.Undo(Document, Document.Terrain);
	const FWorldBuilderObject* const Undone = Document.FindObject(Key);
	TestEqual(TEXT("Undo gives a unit that one edit changed from player 1 to 2 to 3 back to player"),
	          Undone ? static_cast<int32>(Undone->Owner) : 0, static_cast<int32>(EWorldBuilderOwner::Player1));
	(void)History.Redo(Document, Document.Terrain);
	const FWorldBuilderObject* const Redone = Document.FindObject(Key);
	TestEqual(TEXT("Redo gives it again to player"), Redone ? static_cast<int32>(Redone->Owner) : 0,
	          static_cast<int32>(EWorldBuilderOwner::Player3));
	return true;
}

namespace WorldBuilderAttack4UndoPrivate
{
	/** A fair map for four players with one unit of each. */
	void AddStartsWithUnits(FMirroredMap& Map)
	{
		const FVector2D SouthWest(-10000.0, -4000.0);
		for (const FWorldBuilderMirrorMap& Part : WorldBuilderMirror::GetMaps(Map.Options))
		{
			const FVector2D Place = Part.Apply(SouthWest);
			FWorldBuilderObject Unit;
			Unit.CatalogId = Kinds[0];
			Unit.Position = Place;
			Unit.Owner = GetPlayer(Map.Document.Header.Starts.Num());
			Map.Document.Header.Starts.Add({Place, 0.f});
			(void)Map.Document.AddObject(Unit);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack4UndoStartTest, "RTS.WorldBuilder.Attack4.UndoOfMirroredStartDeletion",
	WorldBuilderAttack4UndoPrivate::Flags)

/** Deletes a start of a skirmish map with four-way mirroring, which takes all its twins along, and takes that back. */
bool FWorldBuilderAttack4UndoStartTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack4UndoPrivate;
	constexpr int32 Players = 4;
	for (const EWorldBuilderMirrorWay Way : {EWorldBuilderMirrorWay::TurnFour, EWorldBuilderMirrorWay::FlipFour})
	{
		for (int32 Deleted = 0; Deleted < Players; ++Deleted)
		{
			FMirroredMap Map(EWorldBuilderMapType::Skirmish);
			Map.Options.Way = Way;
			Map.Options.Side = EWorldBuilderMirrorSide::SouthWest;
			AddStartsWithUnits(Map);
			const FContent Before(Map.Document);
			FWorldBuilderEdit Edit;
			Edit.StartsBefore = Map.Document.Header.Starts;
			WorldBuilderStartOwners::RemoveStart(Map.Document, Deleted, Edit);
			Edit.StartsAfter = Map.Document.Header.Starts;
			(void)Map.Add(MoveTemp(Edit));
			const FContent After(Map.Document);
			(void)Map.Undo();
			const FString Name = FString::Printf(TEXT(" (start %d, %s)"), Deleted + 1, *Describe(Map.Options));
			TestEqual(TEXT("What is not as before after undoing the deletion of a start; units went to other players") + Name,
			          *FContent(Map.Document).Compare(Before), TEXT(""));
			(void)Map.Redo();
			TestEqual(TEXT("What redo does differently") + Name, *FContent(Map.Document).Compare(After), TEXT(""));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack4PlayersApartTest, "RTS.WorldBuilder.Attack4.MirrorKeepsPlayersApart",
	WorldBuilderAttack4UndoPrivate::Flags)

/** Makes a map for four into one for two. The units of a player without a start must not become those of another player. */
bool FWorldBuilderAttack4PlayersApartTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack4UndoPrivate;
	FWorldBuilderDocument Document;
	Document.Header.Type = EWorldBuilderMapType::Skirmish;
	Document.Header.ComponentsPerSide = WorldBuilderLimits::SmallMapComponents;
	// Only the first one lies in the south, and its copy takes the place of the last one.
	Document.Header.Starts.Add({FVector2D(-10000.0, 0.0), 0.f});
	Document.Header.Starts.Add({FVector2D(15000.0, 15000.0), 0.f});
	Document.Header.Starts.Add({FVector2D(15000.0, -15000.0), 0.f});
	Document.Header.Starts.Add({FVector2D(10000.0, 500.0), 0.f});
	const auto AddUnit = [&Document](const EWorldBuilderOwner Owner, const double East)
	{
		FWorldBuilderObject Unit;
		Unit.CatalogId = Kinds[0];
		Unit.Position = FVector2D(-9000.0, East);
		Unit.Owner = Owner;
		return Document.AddObject(Unit);
	};
	const int32 OfGonePlayer = AddUnit(EWorldBuilderOwner::Player2, 5000.0);
	const int32 OfLastPlayer = AddUnit(EWorldBuilderOwner::Player4, -5000.0);
	FWorldBuilderMirrorOptions Options = FWorldBuilderMirrorOptions::MakeFor(EWorldBuilderMapType::Skirmish);
	Options.Way = EWorldBuilderMirrorWay::Turn;
	Options.Side = EWorldBuilderMirrorSide::South;
	FWorldBuilderEdit Edit;
	WorldBuilderMirror::MirrorContent(Options, GetNoOffset, Document, Edit);
	const FWorldBuilderObject* const Gone = Document.FindObject(OfGonePlayer);
	const FWorldBuilderObject* const Last = Document.FindObject(OfLastPlayer);
	if (not TestTrue(TEXT("Two starts and both units of the source side are left"), Document.Header.Starts.Num() == 2 && Gone && Last))
	{
		return false;
	}
	TestEqual(TEXT("Player 4, whose start stays as the second one, is now player"), static_cast<int32>(Last->Owner), 2);
	TestNotEqual(TEXT("The unit of player 2, whose start is gone, fights for the old player 4 now; both units belong to player"),
	             static_cast<int32>(Gone->Owner), static_cast<int32>(Last->Owner));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack4StartOnSeamTest, "RTS.WorldBuilder.Attack4.StartOverTheMirrorLine",
	WorldBuilderAttack4UndoPrivate::Flags)

/** Drags a start onto the line of the mirror, lets go, and drags it away again. */
bool FWorldBuilderAttack4StartOnSeamTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack4UndoPrivate;
	const FVector2D Home(-10000.0, 5000.0);
	const FVector2D OnSeam(0.0, 5000.0);
	FMirroredMap Map(EWorldBuilderMapType::Skirmish);
	Map.Options.Way = EWorldBuilderMirrorWay::Flip;
	Map.Options.Side = EWorldBuilderMirrorSide::South;
	const TArray<FWorldBuilderMirrorMap> Parts = WorldBuilderMirror::GetMaps(Map.Options);
	if (not TestTrue(TEXT("The place lies on the line, so it is its own copy"), Parts.Num() == 2 && Parts[1].Apply(OnSeam).Equals(OnSeam)))
	{
		return false;
	}
	TArray<FWorldBuilderStart>& Starts = Map.Document.Header.Starts;
	Starts.Add({Home, 0.f});
	Starts.Add({Parts[1].Apply(Home), 0.f});
	const TArray<FWorldBuilderStart> Before = Starts;
	const FVector2D Away(-12000.0, 7000.0);
	for (const FVector2D& Place : {OnSeam, Away})
	{
		FWorldBuilderEdit Edit;
		Edit.StartsBefore = Starts;
		Starts[0].Position = Place;
		Edit.StartsAfter = Starts;
		(void)Map.Add(MoveTemp(Edit));
		AddInfo(FString::Printf(TEXT("Starts after the drag to %s: %d"), *Place.ToString(), Starts.Num()));
	}
	TestEqual(TEXT("Starts of a map for two after one was dragged over the line and back"), Starts.Num(), 2);
	TestTrue(TEXT("The other start mirrors the one that was dragged"),
	         WorldBuilderMirror::FindStart(Starts, Parts[1].Apply(Away), WorldBuilderMirror::SamePlaceCm) != INDEX_NONE);
	while (Map.Undo())
	{
		// Back to the first map.
	}
	TestTrue(TEXT("Undo brings both starts back"), Starts == Before);
	return true;
}

namespace WorldBuilderAttack4UndoPrivate
{
	constexpr int32 ThingsPerMap = 14;
	constexpr int32 FewThings = 4;

	void AddForces(FWorldBuilderDocument& Document, const FRandomStream& Random)
	{
		for (int32 Index = 0; Index < FewThings; ++Index)
		{
			FWorldBuilderPoint& Point = Document.Mission.Points.AddDefaulted_GetRef();
			Point.Key = Document.TakeKey();
			Point.Name = FString::Printf(TEXT("Place %d"), Index + 1);
			Point.Position = MakePlaceNearAxis(Random);
			FWorldBuilderGroup Force;
			Force.Type = EWorldBuilderGroupType::Patrol;
			Force.PointKey = Point.Key;
			Force.Position = Point.Position;
			Force.Yaw = static_cast<float>(Random.RandRange(0, 359));
			Force.Units.Add({Kinds[0], Index + 1});
			Force.Route.Add({MakePlace(Random), INDEX_NONE});
			Force.Route.Add({MakePlace(Random), INDEX_NONE});
			(void)Document.AddGroup(Force);
		}
		Document.Mission.FollowPoints();
	}

	/** @return A mission with a bit of everything, partly on the lines of the mirrors. */
	TSharedRef<FWorldBuilderDocument> MakeFullMap(const FRandomStream& Random)
	{
		const TSharedRef<FWorldBuilderDocument> Document = MakeShared<FWorldBuilderDocument>();
		Document->Header.Type = EWorldBuilderMapType::Mission;
		Document->Header.ComponentsPerSide = WorldBuilderLimits::SmallMapComponents;
		Document->Header.Starts.Add({FVector2D(-15000.0, -15000.0), 0.f});
		for (int32 Index = 0; Index < ThingsPerMap; ++Index)
		{
			FWorldBuilderObject Object;
			Object.CatalogId = Kinds[Random.RandRange(0, static_cast<int32>(UE_ARRAY_COUNT(Kinds)) - 1)];
			Object.Position = MakePlaceNearAxis(Random);
			Object.Yaw = static_cast<float>(Random.RandRange(0, 359));
			(void)Document->AddObject(Object);
		}
		for (int32 Index = 0; Index < FewThings; ++Index)
		{
			FWorldBuilderFog& Fog = Document->Fog.AddDefaulted_GetRef();
			Fog.Key = Document->TakeKey();
			Fog.Position = MakePlaceNearAxis(Random);
			FWorldBuilderLamp& Lamp = Document->Lamps.AddDefaulted_GetRef();
			Lamp.Key = Document->TakeKey();
			Lamp.Position = MakePlaceNearAxis(Random);
			FWorldBuilderRoad& Road = Document->Roads.AddDefaulted_GetRef();
			Road.Key = Document->TakeKey();
			Road.Points = {MakePlace(Random), MakePlace(Random), MakePlace(Random)};
		}
		AddForces(*Document, Random);
		return Document;
	}

	TArray<FWorldBuilderMirrorOptions> ListOptions()
	{
		TArray<FWorldBuilderMirrorOptions> All;
		const auto Add = [&All](const EWorldBuilderMirrorWay Way, const EWorldBuilderMirrorSide Side)
		{
			FWorldBuilderMirrorOptions& Options = All.Add_GetRef(FWorldBuilderMirrorOptions::MakeFor(EWorldBuilderMapType::Mission));
			Options.Way = Way;
			Options.Side = Side;
			Options.bForces = true;
			Options.bStarts = false;
		};
		for (const EWorldBuilderMirrorSide Side : {EWorldBuilderMirrorSide::South, EWorldBuilderMirrorSide::East, EWorldBuilderMirrorSide::SouthWest})
		{
			Add(EWorldBuilderMirrorWay::Turn, Side);
			Add(EWorldBuilderMirrorWay::Flip, Side);
		}
		for (const EWorldBuilderMirrorSide Side : {EWorldBuilderMirrorSide::SouthWest, EWorldBuilderMirrorSide::NorthEast})
		{
			Add(EWorldBuilderMirrorWay::TurnFour, Side);
			Add(EWorldBuilderMirrorWay::FlipFour, Side);
		}
		return All;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack4MirrorTwiceTest, "RTS.WorldBuilder.Attack4.MirrorTwiceAndUndo",
	WorldBuilderAttack4UndoPrivate::Flags)

/** "Mirroring twice changes nothing", and undo brings the map back; also with things on the lines of the mirrors. */
bool FWorldBuilderAttack4MirrorTwiceTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack4UndoPrivate;
	constexpr int32 MapsPerOption = 5;
	int32 Mirrored = 0;
	for (const FWorldBuilderMirrorOptions& Options : ListOptions())
	{
		for (int32 Turn = 0; Turn < MapsPerOption; ++Turn)
		{
			const FRandomStream Random(Seed + Turn);
			const TSharedRef<FWorldBuilderDocument> Document = MakeFullMap(Random);
			if (not WorldBuilderMirror::FindProblem(*Document, Options, GetNoOffset).IsEmpty())
			{
				continue;
			}
			++Mirrored;
			const FString Name = FString::Printf(TEXT(" (%s, map %d)"), *Describe(Options), Turn);
			const FContent Before(*Document);
			FWorldBuilderHistory History;
			FWorldBuilderEdit Edit;
			WorldBuilderMirror::MirrorContent(Options, GetNoOffset, *Document, Edit);
			History.Add(MoveTemp(Edit));
			const FContent Once(*Document);
			FWorldBuilderEdit Again;
			WorldBuilderMirror::MirrorContent(Options, GetNoOffset, *Document, Again);
			TestEqual(TEXT("What changes when a mirrored map is mirrored again") + Name, *FContent(*Document).Compare(Once), TEXT(""));
			History.Add(MoveTemp(Again));
			while (History.Undo(*Document, Document->Terrain))
			{
				// Back to the first map.
			}
			TestEqual(TEXT("What undo does not bring back") + Name, *FContent(*Document).Compare(Before), TEXT(""));
		}
	}
	TestTrue(FString::Printf(TEXT("Most maps can be mirrored: %d"), Mirrored), Mirrored > ListOptions().Num());
	return true;
}

namespace WorldBuilderAttack4UndoPrivate
{
	enum class EAct : uint8
	{
		Add,
		Move,
		Delete
	};

	/** Adds, moves or deletes one thing of a list. */
	template <typename ElementType>
	void ChangeList(TArray<ElementType>& Things, const FRandomStream& Random, FWorldBuilderDocument& Document,
	                const TFunctionRef<void(ElementType&)> Prepare)
	{
		constexpr int32 LastAct = 3;
		const int32 Wanted = Random.RandRange(0, LastAct);
		const EAct Act = Things.IsEmpty() || Wanted > static_cast<int32>(EAct::Delete) ? EAct::Add : static_cast<EAct>(Wanted);
		if (Act == EAct::Add)
		{
			ElementType& Added = Things.AddDefaulted_GetRef();
			Added.Key = Document.TakeKey();
			Added.Position = MakePlaceNearAxis(Random);
			Prepare(Added);
			return;
		}
		const int32 Chosen = Random.RandRange(0, Things.Num() - 1);
		if (Act == EAct::Delete)
		{
			Things.RemoveAt(Chosen);
			return;
		}
		Things[Chosen].Position = MakePlaceNearAxis(Random);
	}

	FWorldBuilderEdit ChangeObject(FWorldBuilderDocument& Document, const FRandomStream& Random)
	{
		const TArray<FWorldBuilderObject> Before = Document.Objects;
		TArray<FWorldBuilderObject> After = Before;
		ChangeList<FWorldBuilderObject>(After, Random, Document, [&Random](FWorldBuilderObject& Object)
		{
			Object.CatalogId = Kinds[Random.RandRange(0, static_cast<int32>(UE_ARRAY_COUNT(Kinds)) - 1)];
		});
		FWorldBuilderEdit Edit;
		for (const FWorldBuilderObject& Old : Before)
		{
			const FWorldBuilderObject* const New = After.FindByPredicate([&Old](const FWorldBuilderObject& Each) { return Each.Key == Old.Key; });
			if (not New)
			{
				Edit.Objects.Add({Old, TOptional<FWorldBuilderObject>()});
			}
			else if (*New != Old)
			{
				Edit.Objects.Add({Old, *New});
			}
		}
		if (After.Num() > Before.Num())
		{
			Edit.Objects.Add({TOptional<FWorldBuilderObject>(), After.Last()});
		}
		Document.Objects = After;
		return Edit;
	}

	FWorldBuilderEdit ChangeOneThing(FWorldBuilderDocument& Document, const FRandomStream& Random)
	{
		FWorldBuilderEdit Edit;
		constexpr int32 LastKind = 3;
		switch (Random.RandRange(0, LastKind))
		{
		case 0:
			Edit.FogBefore = Document.Fog;
			ChangeList<FWorldBuilderFog>(Document.Fog, Random, Document, [](FWorldBuilderFog&) {});
			Edit.FogAfter = Document.Fog;
			return Edit;
		case 1:
			Edit.LampsBefore = Document.Lamps;
			ChangeList<FWorldBuilderLamp>(Document.Lamps, Random, Document, [](FWorldBuilderLamp&) {});
			Edit.LampsAfter = Document.Lamps;
			return Edit;
		case 2:
			Edit.MissionBefore = Document.Mission;
			ChangeList<FWorldBuilderPoint>(Document.Mission.Points, Random, Document, [&Document](FWorldBuilderPoint& Point)
			{
				Point.Name = Document.Mission.MakePointName(TEXT("Place"));
			});
			Edit.MissionAfter = Document.Mission;
			return Edit;
		default: return ChangeObject(Document, Random);
		}
	}

	/** @return The first thing without its twin on another part of the map, or an empty text. */
	template <typename ElementType>
	FString FindLonely(const TArray<ElementType>& Things, const FWorldBuilderMirrorOptions& Options, const TCHAR* const Name)
	{
		constexpr double NearCm = WorldBuilderMirror::SamePlaceCm * 2.0;
		for (const FWorldBuilderMirrorMap& Part : WorldBuilderMirror::GetMaps(Options))
		{
			for (const ElementType& Thing : Things)
			{
				const FVector2D Place = Part.Apply(Thing.Position);
				if (not Things.ContainsByPredicate([&Place](const ElementType& Each) { return Each.Position.Equals(Place, NearCm); }))
				{
					return FString::Printf(TEXT("the %s at %s has nothing at %s"), Name, *Thing.Position.ToString(), *Place.ToString());
				}
			}
		}
		return FString();
	}

	FString FindLonelyOnMap(const FWorldBuilderDocument& Document, const FWorldBuilderMirrorOptions& Options)
	{
		const FString Found[] = {
			FindLonely(Document.Objects, Options, TEXT("object")), FindLonely(Document.Fog, Options, TEXT("fog")),
			FindLonely(Document.Lamps, Options, TEXT("light")), FindLonely(Document.Mission.Points, Options, TEXT("point"))
		};
		for (const FString& Lonely : Found)
		{
			if (not Lonely.IsEmpty())
			{
				return Lonely;
			}
		}
		return FString();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack4MirrorWorkTest, "RTS.WorldBuilder.Attack4.RandomWorkWithMirrorOn",
	WorldBuilderAttack4UndoPrivate::Flags)

/** On a map that was empty when the mirror was switched on every thing has its twins, whatever is added, moved or deleted. */
bool FWorldBuilderAttack4MirrorWorkTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack4UndoPrivate;
	constexpr int32 StepsPerMap = 40;
	for (const FWorldBuilderMirrorOptions& Options : ListOptions())
	{
		FMirroredMap Map(EWorldBuilderMapType::Mission);
		Map.Options = Options;
		const FContent Empty(Map.Document);
		const FRandomStream Random(Seed);
		FString Lonely;
		for (int32 Step = 0; Step < StepsPerMap && Lonely.IsEmpty(); ++Step)
		{
			const FText Problem = Map.Add(ChangeOneThing(Map.Document, Random));
			if (not TestEqual(TEXT("The mirror refuses nothing on a map with room, ") + Describe(Options), *Problem.ToString(), TEXT("")))
			{
				return false;
			}
			const FContent Now(Map.Document);
			(void)Map.Undo();
			(void)Map.Redo();
			TestEqual(FString::Printf(TEXT("What undo and redo of step %d change, %s"), Step, *Describe(Options)),
			          *FContent(Map.Document).Compare(Now), TEXT(""));
			Lonely = FindLonelyOnMap(Map.Document, Options);
			TestEqual(FString::Printf(TEXT("A thing without its twin after step %d, %s"), Step, *Describe(Options)), *Lonely, TEXT(""));
		}
		const FContent Last(Map.Document);
		while (Map.Undo())
		{
			// Back to the empty map.
		}
		TestEqual(TEXT("What undoing all leaves behind, ") + Describe(Options), *FContent(Map.Document).Compare(Empty), TEXT(""));
		while (Map.Redo())
		{
			// And forward again.
		}
		TestEqual(TEXT("What redoing all does differently, ") + Describe(Options), *FContent(Map.Document).Compare(Last), TEXT(""));
	}
	return true;
}

#endif
