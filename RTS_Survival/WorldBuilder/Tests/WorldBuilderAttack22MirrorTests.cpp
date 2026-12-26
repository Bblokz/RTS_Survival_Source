// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on "Mirror once": every way and side of the ground, things that stand on top of each other, regions on the mirror line, and
// a map that is mirrored again after the player changed something.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderLamp.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderRoad.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMirror.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrainData.h"

namespace WorldBuilderAttack22MirrorPrivate
{
	using EWay = EWorldBuilderMirrorWay;
	using ESide = EWorldBuilderMirrorSide;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 2212;
	constexpr int32 SideCount = 8;
	constexpr double CloseCm = 20.0;
	const FName Crate(TEXT("attack22_crate"));
	const FName House(TEXT("attack22_house"));
	const FName Tank(TEXT("attack22_tank"));
	const FVector2D South(-8000.0, 3000.0);
	const FVector2D North(8000.0, 3000.0);
	const EWay AllWays[] = {EWay::Turn, EWay::Flip, EWay::TurnFour, EWay::FlipFour};

	// The pivot of every thing of these maps is its middle.
	const auto GetNoOffset = [](const FName) { return FVector2D::ZeroVector; };

	void MakeSmall(FWorldBuilderDocument& Document)
	{
		Document.Header.Type = EWorldBuilderMapType::Mission;
		Document.Header.ComponentsPerSide = WorldBuilderLimits::SmallMapComponents;
	}

	/** @return Options that copy everything but the starts. */
	FWorldBuilderMirrorOptions MakeOptions(const EWay Way, const ESide Side)
	{
		FWorldBuilderMirrorOptions Options = FWorldBuilderMirrorOptions::MakeFor(EWorldBuilderMapType::Mission);
		Options.Way = Way;
		Options.Side = Side;
		Options.bForces = true;
		return Options;
	}

	FWorldBuilderEdit Mirror(const FWorldBuilderMirrorOptions& Options, FWorldBuilderDocument& Document)
	{
		FWorldBuilderEdit Edit;
		WorldBuilderMirror::MirrorContent(Options, GetNoOffset, Document, Edit);
		return Edit;
	}

	int32 AddThing(FWorldBuilderDocument& Document, const FName Kind, const FVector2D& Place, const float LiftCm = 0.f)
	{
		FWorldBuilderObject Object;
		Object.CatalogId = Kind;
		Object.Position = Place;
		Object.LiftCm = LiftCm;
		return Document.AddObject(Object);
	}

	int32 AddGuard(FWorldBuilderDocument& Document, const FVector2D& Place, const int32 Tanks)
	{
		FWorldBuilderGroup Force;
		Force.Type = EWorldBuilderGroupType::Guard;
		Force.Position = Place;
		Force.Units.Add({Tank, Tanks});
		return Document.AddGroup(Force);
	}

	int32 AddLamp(FWorldBuilderDocument& Document, const FVector2D& Place)
	{
		FWorldBuilderLamp& Lamp = Document.Lamps.AddDefaulted_GetRef();
		Lamp.Key = Document.TakeKey();
		Lamp.Position = Place;
		return Lamp.Key;
	}

	int32 AddFog(FWorldBuilderDocument& Document, const FVector2D& Place)
	{
		FWorldBuilderFog& Square = Document.Fog.AddDefaulted_GetRef();
		Square.Key = Document.TakeKey();
		Square.Position = Place;
		return Square.Key;
	}

	template <typename ElementType>
	TArray<const ElementType*> ListAt(const TArray<ElementType>& Things, const FVector2D& Place)
	{
		TArray<const ElementType*> Found;
		for (const ElementType& Thing : Things)
		{
			if (FVector2D::Distance(Thing.Position, Place) < CloseCm)
			{
				Found.Add(&Thing);
			}
		}
		return Found;
	}

	/** @return The key of the only thing at this place, or INDEX_NONE. */
	template <typename ElementType>
	int32 FindOnly(const TArray<ElementType>& Things, const FVector2D& Place)
	{
		const TArray<const ElementType*> Found = ListAt(Things, Place);
		return Found.Num() == 1 ? Found[0]->Key : INDEX_NONE;
	}

	template <typename ElementType>
	bool GetHasKey(const TArray<ElementType>& Things, const int32 Key)
	{
		return Things.ContainsByPredicate([Key](const ElementType& Thing) { return Thing.Key == Key; });
	}

	/** One thing of each kind in the south of a map. */
	struct FOneOfEach
	{
		explicit FOneOfEach(FWorldBuilderDocument& Document)
			: Object(AddThing(Document, House, South))
			, Force(AddGuard(Document, South, FewTanks))
			, Lamp(AddLamp(Document, South))
			, Fog(AddFog(Document, South))
		{
		}

		/** Turns the house, sends more tanks, and makes the light and the fog weaker, all in the south only. */
		void Change(FWorldBuilderDocument& Document) const
		{
			constexpr float QuarterTurn = 90.f;
			constexpr float Weak = 0.3f;
			Document.FindObject(Object)->Yaw = QuarterTurn;
			for (FWorldBuilderGroup& Group : Document.Mission.Groups)
			{
				Group.Units[0].Count = Group.Key == Force ? ManyTanks : Group.Units[0].Count;
			}
			for (FWorldBuilderLamp& Each : Document.Lamps)
			{
				Each.Look.Brightness = Each.Key == Lamp ? Weak : Each.Look.Brightness;
			}
			for (FWorldBuilderFog& Each : Document.Fog)
			{
				Each.Look.Density = Each.Key == Fog ? Weak : Each.Look.Density;
			}
		}

		static constexpr int32 FewTanks = 4;
		static constexpr int32 ManyTanks = 6;
		int32 Object;
		int32 Force;
		int32 Lamp;
		int32 Fog;
	};

	FString Describe(const FWorldBuilderMirrorOptions& Options)
	{
		return FString::Printf(TEXT("way %d, side %d, seam %.0f m"), static_cast<int32>(Options.Way), static_cast<int32>(Options.Side),
		                       Options.SeamM);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack22StackTest, "RTS.WorldBuilder.Attack22.MirrorAStack",
	WorldBuilderAttack22MirrorPrivate::Flags)

/**
 * Three equal crates on top of each other: placed on one square of the grid and raised with "Raise or sink". After "Mirror once" the
 * other side has to have three crates too, not only the first one.
 */
bool FWorldBuilderAttack22StackTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack22MirrorPrivate;
	constexpr float CrateCm = 100.f;
	constexpr int32 Crates = 3;
	const FVector2D Place(-8000.0, -3000.0);
	for (const EWay Way : AllWays)
	{
		const FWorldBuilderMirrorOptions Options = MakeOptions(Way, ESide::SouthWest);
		FWorldBuilderDocument Document;
		MakeSmall(Document);
		for (int32 Index = 0; Index < Crates; ++Index)
		{
			(void)AddThing(Document, Crate, Place, CrateCm * Index);
		}
		(void)Mirror(Options, Document);
		for (const FWorldBuilderMirrorMap& Map : WorldBuilderMirror::GetMaps(Options))
		{
			TestEqual(FString::Printf(TEXT("%s: crates of the stack at %s"), *Describe(Options), *Map.Apply(Place).ToString()),
			          ListAt(Document.Objects, Map.Apply(Place)).Num(), Crates);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack22AgainTest, "RTS.WorldBuilder.Attack22.TargetsAfterMirroringAgain",
	WorldBuilderAttack22MirrorPrivate::Flags)

/**
 * The player mirrors, makes the northern house and force targets of an objective, improves the southern half and mirrors once more.
 * "What already stands where a copy goes stays, with its key, so objectives keep their targets."
 */
bool FWorldBuilderAttack22AgainTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack22MirrorPrivate;
	const FWorldBuilderMirrorOptions Options = MakeOptions(EWay::Flip, ESide::South);
	FWorldBuilderDocument Document;
	MakeSmall(Document);
	const FOneOfEach Laid(Document);
	(void)Mirror(Options, Document);
	const int32 HouseTwin = FindOnly(Document.Objects, North);
	const int32 ForceTwin = FindOnly(Document.Mission.Groups, North);
	const int32 LampTwin = FindOnly(Document.Lamps, North);
	const int32 FogTwin = FindOnly(Document.Fog, North);
	const bool bIsMirrored = HouseTwin != INDEX_NONE && ForceTwin != INDEX_NONE && LampTwin != INDEX_NONE && FogTwin != INDEX_NONE;
	if (not TestTrue(TEXT("The first time everything gets one twin"), bIsMirrored))
	{
		return false;
	}
	FWorldBuilderObjective& Objective = Document.Mission.Objectives.AddDefaulted_GetRef();
	Objective.Title = TEXT("Destroy the northern post");
	Objective.Targets = {HouseTwin, ForceTwin};
	Laid.Change(Document);
	(void)Mirror(Options, Document);
	const TArray<int32>& Targets = Document.Mission.Objectives[0].Targets;
	TestTrue(TEXT("The southern house was turned: the northern one is still a target of the objective"), Targets.Contains(HouseTwin));
	TestTrue(TEXT("The southern force got more tanks: the northern one is still a target of the objective"), Targets.Contains(ForceTwin));
	TestTrue(TEXT("The southern light became weaker: a trigger can still turn the northern one on"), GetHasKey(Document.Lamps, LampTwin));
	TestTrue(TEXT("The southern fog became thinner: a trigger can still show the northern one"), GetHasKey(Document.Fog, FogTwin));
	const TArray<const FWorldBuilderGroup*> Forces = ListAt(Document.Mission.Groups, North);
	TestTrue(TEXT("The northern force follows the change of the southern one"),
	         Forces.Num() == 1 && Forces[0]->Units[0].Count == FOneOfEach::ManyTanks);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack22DoubleTest, "RTS.WorldBuilder.Attack22.MirrorAgainWithoutClearing",
	WorldBuilderAttack22MirrorPrivate::Flags)

/**
 * The same with "Clear the other side first" off. Where a copy goes there stands one already, so it may not become two: four tanks
 * and six more on one spot is not what the south has.
 */
bool FWorldBuilderAttack22DoubleTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack22MirrorPrivate;
	FWorldBuilderMirrorOptions Options = MakeOptions(EWay::Flip, ESide::South);
	Options.bClearRest = false;
	FWorldBuilderDocument Document;
	MakeSmall(Document);
	const FOneOfEach Laid(Document);
	(void)Mirror(Options, Document);
	Laid.Change(Document);
	(void)Mirror(Options, Document);
	TestEqual(TEXT("Houses on the place of the northern house"), ListAt(Document.Objects, North).Num(), 1);
	TestEqual(TEXT("Forces on the place of the northern force"), ListAt(Document.Mission.Groups, North).Num(), 1);
	TestEqual(TEXT("Lights on the place of the northern light"), ListAt(Document.Lamps, North).Num(), 1);
	TestEqual(TEXT("Squares of fog on the place of the northern one"), ListAt(Document.Fog, North).Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack22LineRegionTest, "RTS.WorldBuilder.Attack22.RegionOnTheMirrorLine",
	WorldBuilderAttack22MirrorPrivate::Flags)

/**
 * A long narrow region over the bridge in the middle of the map. Mirroring copies one part onto the others; the region is its own copy
 * and may not turn a quarter, or triggers watch the river instead of the bridge. A second time changes nothing.
 */
bool FWorldBuilderAttack22LineRegionTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack22MirrorPrivate;
	const FVector2D Bridge(3000.0, 800.0);
	const TPair<EWay, ESide> Choices[] = {
		{EWay::Turn, ESide::South}, {EWay::Flip, ESide::South}, {EWay::Flip, ESide::SouthWest}, {EWay::TurnFour, ESide::SouthWest},
		{EWay::FlipFour, ESide::SouthWest}, {EWay::FlipFour, ESide::South}
	};
	for (const TPair<EWay, ESide>& Choice : Choices)
	{
		const FWorldBuilderMirrorOptions Options = MakeOptions(Choice.Key, Choice.Value);
		FWorldBuilderDocument Document;
		MakeSmall(Document);
		FWorldBuilderPoint& Region = Document.Mission.Points.AddDefaulted_GetRef();
		Region.Key = Document.TakeKey();
		Region.Name = TEXT("Bridge");
		Region.Shape = EWorldBuilderRegionShape::Box;
		Region.HalfSize = Bridge;
		(void)Mirror(Options, Document);
		const TArray<FWorldBuilderPoint> Once = Document.Mission.Points;
		if (TestEqual(Describe(Options) + TEXT(": regions in the middle"), Once.Num(), 1))
		{
			TestEqual(Describe(Options) + TEXT(": half of the size of the region over the bridge"), Once[0].HalfSize, Bridge);
		}
		(void)Mirror(Options, Document);
		TestTrue(Describe(Options) + TEXT(": mirroring twice changes nothing"), Document.Mission.Points == Once);
	}
	return true;
}

namespace WorldBuilderAttack22MirrorPrivate
{
	constexpr float QuadCm = 200.f;

	FWorldBuilderTerrainData MakeHills(const FRandomStream& Random)
	{
		constexpr int32 Quads = 16;
		constexpr float HighestCm = 3000.f;
		FWorldBuilderTerrainData Terrain;
		Terrain.Initialise(FIntPoint(Quads, Quads), {FName(TEXT("Grass")), FName(TEXT("Rock")), FName(TEXT("Mud"))});
		for (int32 Index = 0; Index < Terrain.GetHeights().Num(); ++Index)
		{
			const int32 Rock = Random.RandRange(0, FWorldBuilderTerrainData::FullWeight);
			const int32 Mud = Random.RandRange(0, FWorldBuilderTerrainData::FullWeight - Rock);
			Terrain.GetMutableHeights()[Index] = Random.FRandRange(-HighestCm, HighestCm);
			Terrain.GetMutableWeights(0)[Index] = static_cast<uint8>(FWorldBuilderTerrainData::FullWeight - Rock - Mud);
			Terrain.GetMutableWeights(1)[Index] = static_cast<uint8>(Rock);
			Terrain.GetMutableWeights(2)[Index] = static_cast<uint8>(Mud);
		}
		return Terrain;
	}

	/** @return What is wrong with one vertex of a mirrored map, or an empty text. */
	FString FindGroundFault(const FWorldBuilderMirrorOptions& Options, const FWorldBuilderTerrainData& Before,
	                        const FWorldBuilderTerrainData& Now, const FIntPoint& Vertex)
	{
		constexpr float CmPerMetre = 100.f;
		const int32 Last = Now.GetVertexCount().X - 1;
		const float Height = Now.GetHeight(Vertex.X, Vertex.Y);
		int32 Paint = 0;
		for (int32 Layer = 0; Layer < Now.GetLayerCount(); ++Layer)
		{
			Paint += Now.GetWeight(Layer, Vertex.X, Vertex.Y);
		}
		if (not FMath::IsFinite(Height) || Paint != FWorldBuilderTerrainData::FullWeight)
		{
			return FString::Printf(TEXT("height %f and paint %d of 255"), Height, Paint);
		}
		const FIntPoint FromMiddle = Vertex * 2 - FIntPoint(Last, Last);
		for (const FWorldBuilderMirrorMap& Map : WorldBuilderMirror::GetMaps(Options))
		{
			const FIntPoint Twin = (Map.Apply(FromMiddle) + FIntPoint(Last, Last)) / 2;
			if (Now.GetHeight(Twin.X, Twin.Y) != Height)
			{
				return FString::Printf(TEXT("height %f, but %f on the other side"), Height, Now.GetHeight(Twin.X, Twin.Y));
			}
		}
		const double Depth = WorldBuilderMirror::GetDepth(Options, FVector2D(FromMiddle) * 0.5 * QuadCm);
		const bool bIsCopied = Depth > Options.SeamM * CmPerMetre * 0.5 + 1.0;
		const float Old = Before.GetHeight(Vertex.X, Vertex.Y);
		return bIsCopied && not FMath::IsNearlyEqual(Height, Old, 0.1f)
			       ? FString::Printf(TEXT("height %f in the part that is copied, where the player made %f"), Height, Old)
			       : FString();
	}

	FString FindGroundFault(const FWorldBuilderMirrorOptions& Options)
	{
		const FRandomStream Random(Seed);
		const FWorldBuilderTerrainData Before = MakeHills(Random);
		FWorldBuilderTerrainData Terrain = Before;
		WorldBuilderMirror::MirrorTerrain(Options, QuadCm, Terrain);
		const int32 Width = Terrain.GetVertexCount().X;
		for (int32 Index = 0; Index < Terrain.GetHeights().Num(); ++Index)
		{
			const FIntPoint Vertex(Index % Width, Index / Width);
			const FString Fault = FindGroundFault(Options, Before, Terrain, Vertex);
			if (not Fault.IsEmpty())
			{
				return FString::Printf(TEXT("vertex %d, %d: %s"), Vertex.X, Vertex.Y, *Fault);
			}
		}
		const FWorldBuilderTerrainData Once = Terrain;
		WorldBuilderMirror::MirrorTerrain(Options, QuadCm, Terrain);
		bool bIsSame = Terrain.GetHeights() == Once.GetHeights();
		for (int32 Layer = 0; Layer < Terrain.GetLayerCount(); ++Layer)
		{
			bIsSame &= Terrain.GetWeights(Layer) == Once.GetWeights(Layer);
		}
		return bIsSame ? FString() : FString(TEXT("mirroring twice changes the ground"));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack22GroundTest, "RTS.WorldBuilder.Attack22.GroundForEveryWayAndSide",
	WorldBuilderAttack22MirrorPrivate::Flags)

/** Every button of the dialog with every width of the seam: the sides are equal, painted in full, and the copied part stays as it was. */
bool FWorldBuilderAttack22GroundTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack22MirrorPrivate;
	for (const EWay Way : AllWays)
	{
		for (int32 Side = 0; Side < SideCount; ++Side)
		{
			for (const float SeamM : {0.f, 1.f, 6.f, 30.f})
			{
				FWorldBuilderMirrorOptions Options = MakeOptions(Way, static_cast<ESide>(Side));
				Options.SeamM = SeamM;
				const FString Fault = FindGroundFault(Options);
				TestTrue(FString::Printf(TEXT("%s, seed %d: %s"), *Describe(Options), Seed, *Fault), Fault.IsEmpty());
			}
		}
	}
	return true;
}

namespace WorldBuilderAttack22MirrorPrivate
{
	FVector2D MakePlace(const FRandomStream& Random)
	{
		constexpr float FarthestCm = 20000.f;
		return FVector2D(Random.FRandRange(-FarthestCm, FarthestCm), Random.FRandRange(-FarthestCm, FarthestCm));
	}

	void FillAtRandom(FWorldBuilderDocument& Document, const FRandomStream& Random)
	{
		constexpr int32 ThingsPerKind = 6;
		for (int32 Index = 0; Index < ThingsPerKind; ++Index)
		{
			(void)AddThing(Document, Index % 2 == 0 ? Crate : House, MakePlace(Random));
			(void)AddLamp(Document, MakePlace(Random));
			(void)AddFog(Document, MakePlace(Random));
			(void)AddGuard(Document, MakePlace(Random), Index + 1);
			FWorldBuilderPoint& Point = Document.Mission.Points.AddDefaulted_GetRef();
			Point.Key = Document.TakeKey();
			Point.Name = FString::Printf(TEXT("Place %d"), Index + 1);
			Point.Position = MakePlace(Random);
			FWorldBuilderRoad& Road = Document.Roads.AddDefaulted_GetRef();
			Road.Key = Document.TakeKey();
			Road.Points = {MakePlace(Random), MakePlace(Random), MakePlace(Random)};
		}
	}

	/** Adds what is missing or stands elsewhere to the text. */
	template <typename ElementType>
	void FindLost(const TArray<ElementType>& Before, const TArray<ElementType>& Now, const TCHAR* const Kind, FString& OutLost)
	{
		for (const ElementType& Old : Before)
		{
			if (not Now.Contains(Old))
			{
				OutLost += FString::Printf(TEXT("%s %d; "), Kind, Old.Key);
			}
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack22KeepTest, "RTS.WorldBuilder.Attack22.NothingIsLostWithoutClearing",
	WorldBuilderAttack22MirrorPrivate::Flags)

/** With "Clear the other side first" off nothing that the player made may go or change, and a second time changes nothing. */
bool FWorldBuilderAttack22KeepTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack22MirrorPrivate;
	for (const EWay Way : AllWays)
	{
		for (int32 Side = 0; Side < SideCount; ++Side)
		{
			FWorldBuilderMirrorOptions Options = MakeOptions(Way, static_cast<ESide>(Side));
			Options.bClearRest = false;
			const FRandomStream Random(Seed + Side);
			FWorldBuilderDocument Document;
			MakeSmall(Document);
			FillAtRandom(Document, Random);
			const FWorldBuilderDocument Before = Document;
			(void)Mirror(Options, Document);
			FString Lost;
			FindLost(Before.Objects, Document.Objects, TEXT("object"), Lost);
			FindLost(Before.Lamps, Document.Lamps, TEXT("light"), Lost);
			FindLost(Before.Fog, Document.Fog, TEXT("fog"), Lost);
			FindLost(Before.Mission.Groups, Document.Mission.Groups, TEXT("force"), Lost);
			FindLost(Before.Mission.Points, Document.Mission.Points, TEXT("point"), Lost);
			const FString Name = FString::Printf(TEXT("%s, seed %d"), *Describe(Options), Seed + Side);
			TestTrue(FString::Printf(TEXT("%s: what is gone or changed: %s"), *Name, *Lost), Lost.IsEmpty());
			const FWorldBuilderEdit Again = Mirror(Options, Document);
			TestTrue(Name + TEXT(": mirroring twice changes nothing"), Again.GetIsEmpty());
		}
	}
	return true;
}

#endif
