// Copyright (C) Bas Blokzijl - All rights reserved.

// Long random work with the undo history: objects that one step changes several times, beside a plain list of all maps, and the tools for roads,
// lights and fog with mirroring on. Those tools make components in the whole editor, so here they run without it.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderLamp.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderRoad.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderAutoMirror.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderFogEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderLampEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMirror.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderRoadEditor.h"

namespace WorldBuilderAttack25HistoryPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr bool bIsFinal = true;
	const FName BarrelId(TEXT("WBAttack25_barrel"));

	/** Makes steps that add, change and take away objects, some of them the same object again. */
	class FObjectWork
	{
	public:
		explicit FObjectWork(const int32 Seed)
			: M_Random(Seed)
		{
			M_States.Add(Document.Objects);
		}

		/** @return What went wrong, or nothing. */
		FString DoOne()
		{
			constexpr int32 Sides = 10;
			constexpr int32 UndoBelow = 3;
			constexpr int32 RedoBelow = 5;
			const int32 Dice = M_Random.RandRange(0, Sides - 1);
			if (Dice >= RedoBelow)
			{
				AddStep();
				return Compare(TEXT("a new step"));
			}
			return Go(Dice < UndoBelow);
		}

		FString Go(const bool bIsUndo)
		{
			const bool bIsDone = (bIsUndo ? History.Undo(Document, Document.Terrain) : History.Redo(Document, Document.Terrain)) != nullptr;
			M_Position += not bIsDone ? 0 : bIsUndo ? -1 : 1;
			return Compare(bIsUndo ? TEXT("undo") : TEXT("redo"));
		}

		FWorldBuilderDocument Document;
		FWorldBuilderHistory History;

	private:
		FString Compare(const TCHAR* const What) const
		{
			const bool bIsSame = M_States.IsValidIndex(M_Position) && M_States[M_Position] == Document.Objects;
			return bIsSame ? FString()
				       : FString::Printf(TEXT("after %s at step %d there are %d objects, and they are not those of that moment"), What, M_Position,
				                         Document.Objects.Num());
		}

		void AddStep()
		{
			constexpr int32 MostChanges = 12;
			FWorldBuilderEdit Edit;
			for (int32 Left = M_Random.RandRange(1, MostChanges); Left > 0; --Left)
			{
				ChangeOne(Edit);
			}
			History.Add(MoveTemp(Edit));
			M_States.SetNum(++M_Position);
			M_States.Add(Document.Objects);
		}

		/** One change in three takes the object that the step has changed before. */
		void ChangeOne(FWorldBuilderEdit& Edit)
		{
			constexpr int32 LastWay = 3;
			constexpr double StepCm = 100.0;
			const int32 Way = M_Random.RandRange(0, LastWay);
			const bool bIsSameAgain = not Edit.Objects.IsEmpty() && Edit.Objects.Last().After.IsSet() && M_Random.RandRange(0, 2) == 0;
			if (not bIsSameAgain && (Way <= 1 || Document.Objects.IsEmpty()))
			{
				FWorldBuilderObject Added;
				Added.CatalogId = BarrelId;
				Added.Position = FVector2D(M_Random.RandRange(-9, 9) * StepCm, 0.0);
				Added.Key = Document.AddObject(Added);
				Edit.Objects.Add({TOptional<FWorldBuilderObject>(), Added});
				return;
			}
			const int32 Key = bIsSameAgain ? Edit.Objects.Last().After->Key
				: Document.Objects[M_Random.RandRange(0, Document.Objects.Num() - 1)].Key;
			FWorldBuilderObject* const Object = Document.FindObject(Key);
			const FWorldBuilderObject Before = *Object;
			if (Way == LastWay)
			{
				Edit.Objects.Add({Before, TOptional<FWorldBuilderObject>()});
				(void)Document.RemoveObject(Key);
				return;
			}
			Object->Position.Y += StepCm;
			Edit.Objects.Add({Before, *Object});
		}

		FRandomStream M_Random;
		TArray<TArray<FWorldBuilderObject>> M_States;
		int32 M_Position = 0;
	};
}

/**
 * Steps that add, move and delete many objects, and some objects several times in one step, as the mirror does when a start is deleted. After any
 * number of undos and redos the list of objects is the one of that moment, in the same order.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack25ObjectListTest, "RTS.WorldBuilder.Attack25.ObjectsBesideAPlainList",
	WorldBuilderAttack25HistoryPrivate::Flags)

bool FWorldBuilderAttack25ObjectListTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack25HistoryPrivate;
	constexpr int32 FirstSeed = 2510;
	constexpr int32 Players = 20;
	constexpr int32 Actions = 250;
	constexpr bool bIsUndo = true;
	for (int32 Seed = FirstSeed; Seed < FirstSeed + Players; ++Seed)
	{
		FObjectWork Work(Seed);
		FString Fault;
		int32 Action = 0;
		for (; Fault.IsEmpty() && Action < Actions; ++Action)
		{
			Fault = Work.DoOne();
		}
		while (Fault.IsEmpty() && Work.History.GetCanUndo())
		{
			Fault = Work.Go(bIsUndo);
		}
		while (Fault.IsEmpty() && Work.History.GetCanRedo())
		{
			Fault = Work.Go(not bIsUndo);
		}
		TestTrue(FString::Printf(TEXT("Seed %d, after %d actions: %s"), Seed, Action, *Fault), Fault.IsEmpty());
	}
	return true;
}

namespace WorldBuilderAttack25HistoryPrivate
{
	/** The tools for roads, lights and fog with their history, and a mirror that copies each step as the editor does it. */
	class FToolWork
	{
	public:
		explicit FToolWork(const int32 Seed)
			: M_Random(Seed)
		{
			constexpr int32 Ways = 4;
			constexpr int32 Sides = 8;
			// A file without an id is no map.
			Document.Header.Id = FGuid::NewGuid();
			Document.Header.Type = EWorldBuilderMapType::Mission;
			Document.Header.ComponentsPerSide = WorldBuilderLimits::SmallMapComponents;
			M_Options = FWorldBuilderMirrorOptions::MakeFor(EWorldBuilderMapType::Mission);
			M_Options.Way = static_cast<EWorldBuilderMirrorWay>(Seed % Ways);
			M_Options.Side = static_cast<EWorldBuilderMirrorSide>(M_Random.RandRange(0, Sides - 1));
			const auto Keep = [this](FWorldBuilderEdit&& Edit) { AddEdit(MoveTemp(Edit)); };
			M_Roads.Begin(Document, Keep, [] {});
			M_Lamps.Begin(Document, [](const FVector2D&) { return 0.0; }, Keep, [] {});
			M_Fog.Begin(Document, Keep, [] {});
			M_States.Add({Document, 0});
		}

		/** @return What went wrong, or nothing. */
		FString DoOne()
		{
			constexpr int32 Sides = 20;
			constexpr int32 UndoBelow = 4;
			constexpr int32 RedoBelow = 7;
			const int32 Dice = M_Random.RandRange(0, Sides - 1);
			if (Dice < RedoBelow)
			{
				return GoTo(M_Position + (Dice < UndoBelow ? -1 : 1));
			}
			const uint32 Before = M_History.GetRevision();
			M_Done.Add(Act());
			Finish();
			if (M_History.GetRevision() != Before)
			{
				M_States.SetNum(++M_Position);
				M_States.Add({Document, M_History.GetUndoCount()});
			}
			return Check();
		}

		FString GoAllTheWay()
		{
			const FString Back = GoTo(0);
			return Back.IsEmpty() ? GoTo(M_States.Num() - 1) : Back;
		}

		FWorldBuilderDocument Document;

	private:
		struct FMoment
		{
			FWorldBuilderDocument Map;
			int32 Edits = 0;
		};

		void AddEdit(FWorldBuilderEdit&& Edit)
		{
			FWorldBuilderEdit Copy;
			(void)WorldBuilderAutoMirror::CopyContent(M_Options, [](const FName) { return FVector2D::ZeroVector; }, Edit, Document, Copy);
			Copy.bFollowsPrevious = true;
			M_History.Add(MoveTemp(Edit));
			M_History.Add(MoveTemp(Copy));
			M_Roads.CheckSelection();
			M_Fog.CheckSelection();
			M_Lamps.CheckSelection();
		}

		void Finish()
		{
			M_Roads.FinishEdit();
			M_Fog.FinishEdit();
			M_Lamps.FinishEdit();
		}

		FString GoTo(const int32 Wanted)
		{
			const int32 Position = FMath::Clamp(Wanted, 0, M_States.Num() - 1);
			while (M_History.GetCanUndo() && M_History.GetUndoCount() > M_States[Position].Edits)
			{
				(void)M_History.Undo(Document, Document.Terrain);
			}
			while (M_History.GetCanRedo() && M_History.GetUndoCount() < M_States[Position].Edits)
			{
				(void)M_History.Redo(Document, Document.Terrain);
			}
			M_Roads.CheckSelection();
			M_Fog.CheckSelection();
			M_Lamps.CheckSelection();
			M_Done.Add(FString::Printf(TEXT("from step %d to %d"), M_Position, Position));
			M_Position = Position;
			return Check();
		}

		FVector2D AnyPlace() const
		{
			constexpr double StepCm = 450.0;
			// Now and then a little beside the map.
			const int32 Most = FMath::CeilToInt32(Document.Header.GetHalfExtentCm() / StepCm);
			return FVector2D(M_Random.RandRange(-Most, Most) * StepCm, M_Random.RandRange(-Most, Most) * StepCm);
		}

		template <typename ElementType>
		int32 AnyKey(const TArray<ElementType>& Things) const
		{
			return Things.IsEmpty() ? INDEX_NONE : Things[M_Random.RandRange(0, Things.Num() - 1)].Key;
		}

		FString Act()
		{
			constexpr int32 LastTool = 2;
			switch (M_Random.RandRange(0, LastTool))
			{
			case 0: return ActOnRoads();
			case 1: return ActOnLamps();
			default: return ActOnFog();
			}
		}

		FString ActOnRoads()
		{
			constexpr int32 LastAct = 7;
			constexpr float LeastCm = 300.f;
			constexpr float MostCm = 1500.f;
			const int32 Way = M_Random.RandRange(0, LastAct);
			switch (Way)
			{
			case 0: M_Roads.SelectRoad(AnyKey(Document.Roads)); M_Roads.DeleteSelected(); return TEXT("delete a road");
			case 1:
				M_Roads.SelectRoad(AnyKey(Document.Roads));
				M_Roads.SetKind(M_Random.RandRange(0, 1) == 0 ? EWorldBuilderRoadKind::Cobbles : EWorldBuilderRoadKind::Asphalt);
				return TEXT("kind of a road");
			case 2:
				M_Roads.SelectRoad(AnyKey(Document.Roads));
				M_Roads.SetWidth(M_Random.FRandRange(LeastCm, MostCm), bIsFinal);
				return TEXT("width of a road");
			case 3: M_Roads.SelectRoad(AnyKey(Document.Roads)); return TEXT("select a road");
			default: break;
			}
			const bool bStartsNew = Way == LastAct;
			M_Roads.Press(AnyPlace(), bStartsNew);
			M_Roads.Hold(AnyPlace());
			M_Roads.Release();
			return bStartsNew ? TEXT("begin a road") : TEXT("click and pull with the road tool");
		}

		FString ActOnLamps()
		{
			constexpr int32 LastAct = 5;
			constexpr double EyeCm = 5000.0;
			constexpr bool bPlacesMore = true;
			switch (M_Random.RandRange(0, LastAct))
			{
			case 0: M_Lamps.Select(AnyKey(Document.Lamps)); M_Lamps.DeleteSelected(); return TEXT("delete a light");
			case 1: M_Lamps.Select(AnyKey(Document.Lamps)); M_Lamps.DuplicateSelected(); return TEXT("duplicate a light");
			case 2: M_Lamps.Select(AnyKey(Document.Lamps)); M_Lamps.RotateSelected(30.f); return TEXT("turn a light");
			case 3:
				M_Lamps.Select(AnyKey(Document.Lamps));
				M_Lamps.ChangeShown([](FWorldBuilderLamp& Lamp) { Lamp.Look.HeightCm += 90.f; }, bIsFinal);
				return TEXT("height of a light");
			default: break;
			}
			const FVector2D Place = AnyPlace();
			M_Lamps.StartPlacing(EWorldBuilderLampKind::Searchlight);
			(void)M_Lamps.Press({FVector(Place, EyeCm), FVector::DownVector, Place}, not bPlacesMore);
			M_Lamps.Hold(AnyPlace());
			M_Lamps.Release();
			return TEXT("place a light and pull it");
		}

		FString ActOnFog()
		{
			constexpr int32 LastAct = 4;
			constexpr bool bPlacesMore = true;
			switch (M_Random.RandRange(0, LastAct))
			{
			case 0: M_Fog.Select(AnyKey(Document.Fog)); M_Fog.DeleteSelected(); return TEXT("delete fog");
			case 1: M_Fog.Select(AnyKey(Document.Fog)); M_Fog.DuplicateSelected(); return TEXT("duplicate fog");
			case 2: M_Fog.Select(AnyKey(Document.Fog)); M_Fog.RotateSelected(30.f); return TEXT("turn fog");
			default: break;
			}
			M_Fog.SetIsPlacing(true);
			M_Fog.Press(AnyPlace(), not bPlacesMore);
			M_Fog.Hold(AnyPlace());
			M_Fog.Release();
			return TEXT("place fog and pull it");
		}

		FString Check() const
		{
			constexpr double SlackCm = 1.0;
			constexpr int32 LastShown = 6;
			const double Edge = Document.Header.GetHalfExtentCm() + SlackCm;
			const FWorldBuilderDocument& Then = M_States[M_Position].Map;
			TArray<FString> Faults;
			const auto Note = [&Faults](const bool bIsRight, const TCHAR* const Fault)
			{
				if (not bIsRight)
				{
					Faults.AddUnique(Fault);
				}
			};
			Note(Then.Roads == Document.Roads, TEXT("the roads are not those of that moment"));
			Note(Then.Lamps == Document.Lamps, TEXT("the lights are not those of that moment"));
			Note(Then.Fog == Document.Fog, TEXT("the fog is not that of that moment"));
			TSet<int32> Keys;
			for (const FWorldBuilderRoad& Road : Document.Roads)
			{
				Keys.Add(Road.Key);
				Note(Road.Points.Num() > 1 && Road.Points.Num() <= WorldBuilderRoadLimits::MaxPoints, TEXT("a road has a wrong number of points"));
				Note(not Road.Points.ContainsByPredicate([Edge](const FVector2D& Point) { return Point.GetAbsMax() > Edge; }),
				     TEXT("a road leaves the map"));
			}
			for (const FWorldBuilderLamp& Lamp : Document.Lamps)
			{
				Keys.Add(Lamp.Key);
				Note(Lamp.Position.GetAbsMax() <= Edge, TEXT("a light is beside the map"));
			}
			for (const FWorldBuilderFog& Square : Document.Fog)
			{
				Keys.Add(Square.Key);
				Note(Square.Position.GetAbsMax() <= Edge, TEXT("fog is beside the map"));
			}
			Note(Keys.Num() == Document.Roads.Num() + Document.Lamps.Num() + Document.Fog.Num(), TEXT("two things have one key"));
			Note(Document.Roads.Num() <= WorldBuilderRoadLimits::MaxRoads, TEXT("there are too many roads"));
			Note(Document.Lamps.Num() <= WorldBuilderLampLimits::MaxLamps, TEXT("there are too many lights"));
			Note(Document.Fog.Num() <= WorldBuilderFogLimits::MaxSquares, TEXT("there is too much fog"));
			const int32 First = FMath::Max(0, M_Done.Num() - LastShown);
			const TArray<FString> Last(M_Done.GetData() + First, M_Done.Num() - First);
			return Faults.IsEmpty() ? FString()
				       : FString::Printf(TEXT("%s, after %d actions, the last ones: %s"), *FString::Join(Faults, TEXT("; ")), M_Done.Num(),
				                         *FString::Join(Last, TEXT(" > ")));
		}

		FRandomStream M_Random;
		FWorldBuilderMirrorOptions M_Options;
		FWorldBuilderHistory M_History;
		FWorldBuilderRoadEditor M_Roads;
		FWorldBuilderLampEditor M_Lamps;
		FWorldBuilderFogEditor M_Fog;
		TArray<FMoment> M_States;
		TArray<FString> M_Done;
		int32 M_Position = 0;
	};

	/** @return What is lost when the map is saved and opened, or nothing. */
	FString FindSaveFault(const FWorldBuilderDocument& Document)
	{
		FWorldBuilderDocument Map = Document;
		const int32 Quads = Map.Header.ComponentsPerSide * WorldBuilderLimits::ComponentQuads;
		Map.Terrain.Initialise(FIntPoint(Quads, Quads), {FName(TEXT("Grass"))});
		FText Error;
		const TSharedPtr<FWorldBuilderDocument> Opened = FWorldBuilderDocument::FromBytes(Map.ToBytes(), Error);
		if (not Opened)
		{
			return FString::Printf(TEXT("the saved map does not open: %s"), *Error.ToString());
		}
		const bool bHasAll = Opened->Roads.Num() == Map.Roads.Num() && Opened->Lamps.Num() == Map.Lamps.Num()
			&& Opened->Fog.Num() == Map.Fog.Num();
		const TArray<uint8> Bytes = Opened->ToBytes();
		const TSharedPtr<FWorldBuilderDocument> Again = FWorldBuilderDocument::FromBytes(Bytes, Error);
		const bool bIsStable = Again && Again->ToBytes() == Bytes;
		return bHasAll ? bIsStable ? FString() : FString(TEXT("saved once more it is another file"))
			       : FString::Printf(TEXT("of %d roads, %d lights and %d fog there are %d, %d and %d after opening"), Map.Roads.Num(),
			                         Map.Lamps.Num(), Map.Fog.Num(), Opened->Roads.Num(), Opened->Lamps.Num(), Opened->Fog.Num());
	}
}

/**
 * Mirroring is on, in each of its four ways, and the player works with the tools for roads, lights and fog until the map is full of them. Roads cross
 * the seam and are cut, lights are pulled over it. Every step goes back and forth as a whole, the limits hold for the copies too, and the map opens.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack25ToolWorkTest, "RTS.WorldBuilder.Attack25.LongWorkWithRoadsLightsAndFog",
	WorldBuilderAttack25HistoryPrivate::Flags)

bool FWorldBuilderAttack25ToolWorkTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack25HistoryPrivate;
	constexpr int32 FirstSeed = 2800;
	constexpr int32 Players = 12;
	// Below the 200 steps that the history keeps.
	constexpr int32 Actions = 190;
	for (int32 Seed = FirstSeed; Seed < FirstSeed + Players; ++Seed)
	{
		FToolWork Work(Seed);
		FString Fault;
		for (int32 Action = 0; Fault.IsEmpty() && Action < Actions; ++Action)
		{
			Fault = Work.DoOne();
		}
		Fault = Fault.IsEmpty() ? Work.GoAllTheWay() : Fault;
		Fault = Fault.IsEmpty() ? FindSaveFault(Work.Document) : Fault;
		TestTrue(FString::Printf(TEXT("Seed %d, %d roads, %d lights, %d fog: %s"), Seed, Work.Document.Roads.Num(), Work.Document.Lamps.Num(),
		                         Work.Document.Fog.Num(), *Fault), Fault.IsEmpty());
	}
	return true;
}

#endif
