// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on the ground: paint that mixes, fast strokes with the square brush, and slopes at the edge of the map.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderPathing.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderBrush.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderFill.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrainData.h"

namespace WorldBuilderAttack7GroundPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Quads = 64;
	constexpr int32 Middle = Quads / 2;
	constexpr float QuadCm = 100.f;
	constexpr int32 LayerCount = 4;
	constexpr int32 PaintedLayer = 3;
	constexpr int32 UsualRate = 60;

	const FIntPoint NearCorner(2, 2);
	const FIntPoint FarCorner(50, 50);

	FWorldBuilderTerrainData MakeGround()
	{
		FWorldBuilderTerrainData Terrain;
		Terrain.Initialise(FIntPoint(Quads, Quads), {TEXT("Grass"), TEXT("Sand"), TEXT("Mud"), TEXT("Rock")});
		return Terrain;
	}

	FWorldBuilderTerrainData MakeMixedGround(const TArray<uint8>& Mix)
	{
		FWorldBuilderTerrainData Terrain = MakeGround();
		for (int32 Layer = 0; Layer < LayerCount; ++Layer)
		{
			for (uint8& Weight : Terrain.GetMutableWeights(Layer))
			{
				Weight = Mix[Layer];
			}
		}
		return Terrain;
	}

	/** A brush of 20 m in the middle of the map, with the soft edge that the tool begins with. */
	FWorldBuilderBrushStamp MakePaintBrush(const float Strength)
	{
		FWorldBuilderBrushStamp Stamp;
		Stamp.Center = FVector2D(Middle, Middle);
		Stamp.Radius = 20.f;
		Stamp.Falloff = 0.6f;
		Stamp.Strength = Strength;
		return Stamp;
	}

	/** Holds the brush still for one second. */
	void PaintOneSecond(FWorldBuilderTerrainData& Terrain, FWorldBuilderBrushStamp Stamp, const int32 FramesPerSecond)
	{
		Stamp.DeltaSeconds = 1.f / FramesPerSecond;
		for (int32 Frame = 0; Frame < FramesPerSecond; ++Frame)
		{
			WorldBuilderBrush::Paint(Terrain, PaintedLayer, Stamp);
		}
	}

	int32 GetWeightAt(const FWorldBuilderTerrainData& Terrain, const int32 Layer, const int32 FromMiddle)
	{
		return static_cast<int32>(Terrain.GetWeight(Layer, Middle + FromMiddle, Middle));
	}

	/**
	 * @brief Flat ground at both corners with one straight slope between them, across the whole map from edge to edge.
	 * @param RiseCm Per vertex, along both sides of the map.
	 */
	FWorldBuilderTerrainData MakeDiagonalSlope(const float RiseCm, const float TopCm)
	{
		constexpr int32 FootAt = 20;
		FWorldBuilderTerrainData Terrain = MakeGround();
		for (int32 Y = 0; Y <= Quads; ++Y)
		{
			for (int32 X = 0; X <= Quads; ++X)
			{
				Terrain.SetHeight(X, Y, FMath::Clamp((X + Y - FootAt) * RiseCm, 0.f, TopCm));
			}
		}
		return Terrain;
	}

	/** Pulls a cliff from one place to another in a number of frames. */
	FWorldBuilderTerrainData PullCliff(const EWorldBuilderBrushShape Shape, const int32 Frames)
	{
		const FVector2D From(20.0, 24.0);
		const FVector2D To(40.0, 34.0);
		FWorldBuilderTerrainData Terrain = MakeGround();
		FWorldBuilderBrushStamp Stamp;
		Stamp.Shape = Shape;
		Stamp.Radius = 15.f;
		Stamp.PreviousCenter = From;
		for (int32 Frame = 1; Frame <= Frames; ++Frame)
		{
			Stamp.Center = FMath::Lerp(From, To, static_cast<double>(Frame) / Frames);
			WorldBuilderBrush::Sculpt(Terrain, EWorldBuilderSculptMode::CliffUp, Stamp);
			Stamp.PreviousCenter = Stamp.Center;
		}
		return Terrain;
	}

	/** @return How many vertices a pull in one frame leaves much lower than the same pull in many frames. */
	int32 CountGaps(const EWorldBuilderBrushShape Shape)
	{
		constexpr int32 ManyFrames = 40;
		constexpr float MuchLowerCm = 250.f;
		const FWorldBuilderTerrainData Slow = PullCliff(Shape, ManyFrames);
		const FWorldBuilderTerrainData Fast = PullCliff(Shape, 1);
		int32 Gaps = 0;
		for (int32 Index = 0; Index < Slow.GetHeights().Num(); ++Index)
		{
			Gaps += Slow.GetHeights()[Index] - Fast.GetHeights()[Index] > MuchLowerCm ? 1 : 0;
		}
		return Gaps;
	}
}

// The player goes with the soft edge of the brush over ground that is a mix of grass, sand and mud. The added rock must come from
// all of them. Each small step takes one from every layer and gives the rounding to one of them, so that one grows while the
// others vanish: the mix that the player made is gone wherever the soft edge has passed.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack7SoftPaintTest, "RTS.WorldBuilder.Attack7.SoftPaintKeepsTheMix",
	WorldBuilderAttack7GroundPrivate::Flags)

bool FWorldBuilderAttack7SoftPaintTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack7GroundPrivate;
	constexpr int32 InSoftEdge = 18;
	constexpr float UsualStrength = 0.4f;
	constexpr int32 MostApart = 8;
	const TArray<TArray<uint8>> Mixes = {{85, 85, 85, 0}, {128, 127, 0, 0}};
	for (const TArray<uint8>& Mix : Mixes)
	{
		FWorldBuilderTerrainData Terrain = MakeMixedGround(Mix);
		PaintOneSecond(Terrain, MakePaintBrush(UsualStrength), UsualRate);
		const int32 Painted = GetWeightAt(Terrain, PaintedLayer, InSoftEdge);
		if (not TestTrue(FString::Printf(TEXT("The soft edge painted a part, not all: %d of 255"), Painted), Painted > 0 && Painted < 200))
		{
			return false;
		}
		int32 Least = FWorldBuilderTerrainData::FullWeight;
		int32 Most = 0;
		for (int32 Layer = 0; Layer < PaintedLayer; ++Layer)
		{
			const int32 Before = static_cast<int32>(Mix[Layer]);
			const int32 After = GetWeightAt(Terrain, Layer, InSoftEdge);
			TestTrue(FString::Printf(TEXT("Layer %d is not painted, so it does not grow: %d before, %d after"), Layer, Before, After),
			         After <= Before);
			Least = Before > 0 ? FMath::Min(Least, After) : Least;
			Most = Before > 0 ? FMath::Max(Most, After) : Most;
		}
		TestTrue(FString::Printf(TEXT("Layers that were equally strong stay so (at most %d apart): now from %d to %d"), MostApart, Least, Most),
		         Most - Least <= MostApart);
	}
	return true;
}

// Two players paint for one second with the same brush, one on a fast PC and one on a slow PC. The strength says how much one second
// gives, but every frame adds at least one step, so the fast PC paints the soft edge four times as strong. At the lowest strength this
// step is all there is: the soft edge is as strong as the middle, and the slider "Soft edge" does nothing.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack7PaintRateTest, "RTS.WorldBuilder.Attack7.PaintAtEveryFrameRate",
	WorldBuilderAttack7GroundPrivate::Flags)

bool FWorldBuilderAttack7PaintRateTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack7GroundPrivate;
	constexpr int32 InSoftEdge = 18;
	constexpr float WeakStrength = 0.1f;
	constexpr float LeastStrength = 0.02f;
	constexpr int32 SlowRate = 30;
	constexpr int32 FastRate = 120;
	constexpr int32 MostApart = 25;
	const TArray<uint8> OnlyGrass = {255, 0, 0, 0};
	FWorldBuilderTerrainData Slow = MakeMixedGround(OnlyGrass);
	FWorldBuilderTerrainData Fast = MakeMixedGround(OnlyGrass);
	PaintOneSecond(Slow, MakePaintBrush(WeakStrength), SlowRate);
	PaintOneSecond(Fast, MakePaintBrush(WeakStrength), FastRate);
	const int32 SlowMiddle = GetWeightAt(Slow, PaintedLayer, 0);
	const int32 FastMiddle = GetWeightAt(Fast, PaintedLayer, 0);
	TestTrue(FString::Printf(TEXT("The middle of the brush is as strong at 30 as at 120 frames: %d and %d"), SlowMiddle, FastMiddle),
	         SlowMiddle > 0 && FMath::Abs(SlowMiddle - FastMiddle) <= MostApart);
	const int32 SlowEdge = GetWeightAt(Slow, PaintedLayer, InSoftEdge);
	const int32 FastEdge = GetWeightAt(Fast, PaintedLayer, InSoftEdge);
	TestTrue(FString::Printf(TEXT("So is the soft edge, at most %d apart: %d and %d"), MostApart, SlowEdge, FastEdge),
	         FMath::Abs(SlowEdge - FastEdge) <= MostApart);

	FWorldBuilderTerrainData Weak = MakeMixedGround(OnlyGrass);
	PaintOneSecond(Weak, MakePaintBrush(LeastStrength), UsualRate);
	const int32 WeakMiddle = GetWeightAt(Weak, PaintedLayer, 0);
	const int32 WeakEdge = GetWeightAt(Weak, PaintedLayer, InSoftEdge);
	TestTrue(FString::Printf(TEXT("At the lowest strength the soft edge gets less than half of the middle: %d and %d"), WeakEdge, WeakMiddle),
	         WeakEdge * 2 < WeakMiddle);
	return true;
}

// The player pulls a cliff over the map with the square brush, and one frame takes long. A fast stroke must not leave gaps. With the
// round brush it does not; with the square one the way between two frames is narrower, so the wall has notches of several metres.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack7FastCliffTest, "RTS.WorldBuilder.Attack7.FastCliffWithTheSquareBrush",
	WorldBuilderAttack7GroundPrivate::Flags)

bool FWorldBuilderAttack7FastCliffTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack7GroundPrivate;
	constexpr float CliffCm = 500.f;
	const float Top = PullCliff(EWorldBuilderBrushShape::Square, 1).GetHeight(30, 29);
	if (not TestEqual(TEXT("The middle of the way is lifted"), Top, CliffCm))
	{
		return false;
	}
	TestEqual(TEXT("Vertices that a fast stroke with the round brush misses"), CountGaps(EWorldBuilderBrushShape::Circle), 0);
	TestEqual(TEXT("Vertices that a fast stroke with the square brush misses"), CountGaps(EWorldBuilderBrushShape::Square), 0);
	return true;
}

// The player makes a slope of 30 degrees that runs up to the edge of the map and presses "Paint steep ground" for everything above
// 25 degrees. The outermost vertices count as half as steep as they are, so a strip along the edge keeps its old paint.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack7EdgeSlopeTest, "RTS.WorldBuilder.Attack7.SlopeAtTheMapEdge",
	WorldBuilderAttack7GroundPrivate::Flags)

bool FWorldBuilderAttack7EdgeSlopeTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack7GroundPrivate;
	constexpr float Degrees = 30.f;
	constexpr float Close = 0.5f;
	const float RiseCm = QuadCm * FMath::Tan(FMath::DegreesToRadians(Degrees));
	FWorldBuilderTerrainData AlongX = MakeGround();
	FWorldBuilderTerrainData AlongY = MakeGround();
	for (int32 Y = 0; Y <= Quads; ++Y)
	{
		for (int32 X = 0; X <= Quads; ++X)
		{
			AlongX.SetHeight(X, Y, X * RiseCm);
			AlongY.SetHeight(X, Y, Y * RiseCm);
		}
	}
	if (not TestEqual(TEXT("The slope inside the map"), AlongX.GetSlopeDegrees(Middle, Middle, QuadCm), Degrees, Close))
	{
		return false;
	}
	TestEqual(TEXT("The same slope at the south edge"), AlongX.GetSlopeDegrees(0, Middle, QuadCm), Degrees, Close);
	TestEqual(TEXT("The same slope at the north edge"), AlongX.GetSlopeDegrees(Quads, Middle, QuadCm), Degrees, Close);
	TestEqual(TEXT("The same slope at the west edge"), AlongY.GetSlopeDegrees(Middle, 0, QuadCm), Degrees, Close);
	TestEqual(TEXT("The same slope at the east edge"), AlongY.GetSlopeDegrees(Middle, Quads, QuadCm), Degrees, Close);
	return true;
}

// The player closes off a corner with a slope of 47 degrees from one edge of the map to the other. No tank climbs it, but the outermost
// row counts as less steep, so the pathing overlay stays clear behind the slope and the map check finds a way to a start there.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack7EdgeWallTest, "RTS.WorldBuilder.Attack7.SteepSlopeClosesOffTheCorner",
	WorldBuilderAttack7GroundPrivate::Flags)

bool FWorldBuilderAttack7EdgeWallTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack7GroundPrivate;
	constexpr float RiseCm = 75.f;
	constexpr float TopCm = 600.f;
	constexpr int32 OnSlope = 12;
	FWorldBuilderPathingInput Input;
	Input.Terrain = MakeDiagonalSlope(RiseCm, TopCm);
	Input.QuadSizeCm = QuadCm;
	Input.FirstStart = FVector2D(NearCorner);
	const FWorldBuilderPathingMap Map = WorldBuilderPathing::MakeMap(Input);
	const bool bIsSetUp = Map.Get(NearCorner.X, NearCorner.Y) == EWorldBuilderPathing::Free
		&& Map.Get(OnSlope, OnSlope) == EWorldBuilderPathing::Blocked;
	if (not TestTrue(TEXT("The start is on free ground and the slope is too steep"), bIsSetUp))
	{
		return false;
	}
	TestTrue(FString::Printf(TEXT("Behind the slope is cut off (2), and is %d"), static_cast<int32>(Map.Get(FarCorner.X, FarCorner.Y))),
	         Map.Get(FarCorner.X, FarCorner.Y) == EWorldBuilderPathing::CutOff);
	return true;
}

// The player clicks with the bucket on the low ground, which a ramp of 13 degrees closes off from edge to edge; the bucket stops at 12.
// Along the edge of the map the ramp counts as flatter, so the paint runs up there and covers the high ground too.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack7EdgeFillTest, "RTS.WorldBuilder.Attack7.BucketStopsAtTheMapEdge",
	WorldBuilderAttack7GroundPrivate::Flags)

bool FWorldBuilderAttack7EdgeFillTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack7GroundPrivate;
	constexpr float RiseCm = 17.f;
	constexpr float TopCm = 400.f;
	constexpr int32 OnSlope = 12;
	const FWorldBuilderTerrainData Terrain = MakeDiagonalSlope(RiseCm, TopCm);
	const float Slope = Terrain.GetSlopeDegrees(OnSlope, OnSlope, QuadCm);
	if (not TestTrue(FString::Printf(TEXT("The ramp is steeper than the bucket goes: %.1f"), Slope), Slope > WorldBuilderFill::DefaultEdgeDegrees))
	{
		return false;
	}
	const FWorldBuilderFillArea Area =
		WorldBuilderFill::FindArea(Terrain, FVector2D(NearCorner), QuadCm, WorldBuilderFill::DefaultEdgeDegrees);
	TestTrue(TEXT("The low ground is filled"), Area.Vertices.Contains(Terrain.GetVertexIndex(NearCorner.X, NearCorner.Y)));
	TestFalse(FString::Printf(TEXT("The high ground is not filled; %d of %d vertices are"), Area.Vertices.Num(), Terrain.GetHeights().Num()),
	          Area.Vertices.Contains(Terrain.GetVertexIndex(FarCorner.X, FarCorner.Y)));
	return true;
}

// The player turns "Soft edge" to 0 and lifts a hill of 1.5 m with a short click. Its side is one quad wide, so 56 degrees steep and
// higher than any vehicle steps, and in the match no tank gets on it. The slope is measured over two quads and gives 37 degrees: the
// overlay and the map check say that tanks can drive up, so a start or a crystal on top is no problem to them.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack7HardEdgeTest, "RTS.WorldBuilder.Attack7.HillWithAHardEdgeIsAWall",
	WorldBuilderAttack7GroundPrivate::Flags)

bool FWorldBuilderAttack7HardEdgeTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack7GroundPrivate;
	constexpr int32 Frames = 15;
	constexpr float HillCm = 150.f;
	constexpr float Close = 1.f;
	FWorldBuilderPathingInput Input;
	Input.Terrain = MakeGround();
	Input.QuadSizeCm = QuadCm;
	Input.FirstStart = FVector2D(NearCorner);
	FWorldBuilderBrushStamp Stamp;
	Stamp.Center = FVector2D(Middle, Middle);
	Stamp.Radius = 15.f;
	Stamp.Falloff = 0.f;
	Stamp.Strength = 0.4f;
	Stamp.DeltaSeconds = 1.f / UsualRate;
	for (int32 Frame = 0; Frame < Frames; ++Frame)
	{
		WorldBuilderBrush::Sculpt(Input.Terrain, EWorldBuilderSculptMode::Raise, Stamp);
	}
	if (not TestEqual(TEXT("The height of the hill"), Input.Terrain.GetHeight(Middle, Middle), HillCm, Close))
	{
		return false;
	}
	const FWorldBuilderPathingMap Map = WorldBuilderPathing::MakeMap(Input);
	TestTrue(TEXT("The start is on free ground"), Map.Get(NearCorner.X, NearCorner.Y) == EWorldBuilderPathing::Free);
	TestTrue(FString::Printf(TEXT("The top of the hill is cut off (2), and is %d"), static_cast<int32>(Map.Get(Middle, Middle))),
	         Map.Get(Middle, Middle) == EWorldBuilderPathing::CutOff);
	return true;
}

#endif
