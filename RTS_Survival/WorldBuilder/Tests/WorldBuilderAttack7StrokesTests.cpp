// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on whole strokes: what a stroke reports as changed, undo of many strokes, and the ground that the landscape gets.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderBrush.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrainData.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrainTextures.h"

namespace WorldBuilderAttack7StrokesPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 LayerCount = 4;
	constexpr int32 SculptModes = 8;

	TArray<FName> GetLayers()
	{
		return {TEXT("Grass"), TEXT("Sand"), TEXT("Mud"), TEXT("Rock")};
	}

	bool GetIsSameGround(const FWorldBuilderTerrainData& One, const FWorldBuilderTerrainData& Other)
	{
		bool bIsSame = One.GetHeights() == Other.GetHeights() && One.GetLayerCount() == Other.GetLayerCount();
		for (int32 Layer = 0; bIsSame && Layer < One.GetLayerCount(); ++Layer)
		{
			bIsSame = One.GetWeights(Layer) == Other.GetWeights(Layer);
		}
		return bIsSame;
	}

	int32 AddUpWeights(const FWorldBuilderTerrainData& Terrain, const int32 Index)
	{
		int32 Total = 0;
		for (int32 Layer = 0; Layer < Terrain.GetLayerCount(); ++Layer)
		{
			Total += Terrain.GetWeights(Layer)[Index];
		}
		return Total;
	}

	/** One stroke of a few frames, with places up to 20 m outside the map. */
	struct FStroke
	{
		FStroke(FRandomStream& Random, const int32 Quads)
			: M_Quads(Quads)
		{
			constexpr float MaxRadius = 25.f;
			bIsPaint = Random.RandRange(0, 2) == 0;
			Mode = static_cast<EWorldBuilderSculptMode>(Random.RandRange(0, SculptModes - 1));
			Layer = Random.RandRange(0, LayerCount - 1);
			Stamp.Radius = Random.FRandRange(1.f, MaxRadius);
			Stamp.Falloff = Random.FRandRange(0.f, 1.f);
			Stamp.Strength = Random.FRandRange(0.02f, 1.f);
			Stamp.Shape = Random.RandRange(0, 1) == 0 ? EWorldBuilderBrushShape::Circle : EWorldBuilderBrushShape::Square;
			Stamp.DeltaSeconds = Random.FRandRange(0.005f, 0.2f);
			Stamp.CliffHeightCm = Random.FRandRange(200.f, 1500.f);
			Stamp.StrokeStart = FindPlace(Random);
		}

		FIntRect Pull(FRandomStream& Random, FWorldBuilderTerrainData& Terrain)
		{
			constexpr int32 Frames = 4;
			Stamp.StrokeStartHeightCm = Terrain.GetInterpolatedHeight(Stamp.StrokeStart);
			FIntRect Changed;
			for (int32 Frame = 0; Frame < Frames; ++Frame)
			{
				Stamp.Center = Frame == 0 ? Stamp.StrokeStart : FindPlace(Random);
				Stamp.RampEndHeightCm = Terrain.GetInterpolatedHeight(Stamp.Center);
				Changed = WorldBuilderBrush::UnionRects(Changed, bIsPaint
					                                                 ? WorldBuilderBrush::Paint(Terrain, Layer, Stamp)
					                                                 : WorldBuilderBrush::Sculpt(Terrain, Mode, Stamp));
				Stamp.PreviousCenter = Stamp.Center;
			}
			return Changed;
		}

		FString Describe() const
		{
			return FString::Printf(TEXT("%s %d, %s brush of %.1f m from %s"), bIsPaint ? TEXT("paint layer") : TEXT("sculpt mode"),
			                       bIsPaint ? Layer : static_cast<int32>(Mode),
			                       Stamp.Shape == EWorldBuilderBrushShape::Circle ? TEXT("round") : TEXT("square"), Stamp.Radius,
			                       *Stamp.StrokeStart.ToString());
		}

	private:
		FVector2D FindPlace(FRandomStream& Random) const
		{
			constexpr float OutsideM = 20.f;
			return FVector2D(Random.FRandRange(-OutsideM, M_Quads + OutsideM), Random.FRandRange(-OutsideM, M_Quads + OutsideM));
		}

		int32 M_Quads;
		bool bIsPaint = false;
		EWorldBuilderSculptMode Mode = EWorldBuilderSculptMode::Raise;
		int32 Layer = 0;
		FWorldBuilderBrushStamp Stamp;
	};

	/** @return What is wrong with the ground after a stroke, or nothing. */
	FString FindFault(const FWorldBuilderTerrainData& Before, const FWorldBuilderTerrainData& After, const FIntRect& Changed)
	{
		const int32 Width = After.GetVertexCount().X;
		for (int32 Index = 0; Index < After.GetHeights().Num(); ++Index)
		{
			const FIntPoint Vertex(Index % Width, Index / Width);
			const float Height = After.GetHeights()[Index];
			const bool bIsInLimits = Height >= FWorldBuilderTerrainData::MinHeightCm && Height <= FWorldBuilderTerrainData::MaxHeightCm;
			if (not bIsInLimits || AddUpWeights(After, Index) != FWorldBuilderTerrainData::FullWeight)
			{
				return FString::Printf(TEXT("%s: height %f, all paint together %d"), *Vertex.ToString(), Height, AddUpWeights(After, Index));
			}
			bool bIsSame = Height == Before.GetHeights()[Index];
			for (int32 Layer = 0; Layer < LayerCount; ++Layer)
			{
				bIsSame &= After.GetWeights(Layer)[Index] == Before.GetWeights(Layer)[Index];
			}
			if (not bIsSame && not Changed.Contains(Vertex))
			{
				return FString::Printf(TEXT("%s changed outside the reported part"), *Vertex.ToString());
			}
		}
		return FString();
	}

	/** Hills and a random mix of paint. */
	void Roughen(FRandomStream& Random, FWorldBuilderTerrainData& Terrain)
	{
		for (int32 Index = 0; Index < Terrain.GetHeights().Num(); ++Index)
		{
			Terrain.GetMutableHeights()[Index] =
				Random.FRandRange(FWorldBuilderTerrainData::MinHeightCm, FWorldBuilderTerrainData::MaxHeightCm);
			for (int32 Layer = 0; Layer < Terrain.GetLayerCount(); ++Layer)
			{
				const int32 Weight = Random.RandRange(0, FWorldBuilderTerrainData::FullWeight);
				Terrain.SetLayerWeight(Layer, Index, static_cast<uint8>(Weight));
			}
		}
	}

	/** @return How many texels on the shared border of two patches differ, over all mips. */
	int32 CountBorderFaults(const FWorldBuilderMipChain& First, const FWorldBuilderMipChain& Second, const bool bIsBesideInX)
	{
		int32 Faults = 0;
		for (int32 Mip = 0; Mip < First.Num(); ++Mip)
		{
			const int32 Size = FMath::RoundToInt32(FMath::Sqrt(static_cast<float>(First[Mip].Num())));
			for (int32 Along = 0; Along < Size; ++Along)
			{
				const int32 Last = bIsBesideInX ? Along * Size + Size - 1 : (Size - 1) * Size + Along;
				const int32 Start = bIsBesideInX ? Along * Size : Along;
				Faults += First[Mip][Last] == Second[Mip][Start] ? 0 : 1;
			}
		}
		return Faults;
	}
}

// The player makes many strokes with every tool, also across the edge of the map, and takes all of them back. What a stroke changes
// outside the part that it reports stays on the map after undo and is not shown on the screen.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack7RandomStrokesTest, "RTS.WorldBuilder.Attack7.RandomStrokesAndUndo",
	WorldBuilderAttack7StrokesPrivate::Flags)

bool FWorldBuilderAttack7RandomStrokesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack7StrokesPrivate;
	constexpr int32 Quads = 40;
	constexpr int32 Strokes = 60;
	for (int32 Seed = 1; Seed <= 4; ++Seed)
	{
		FRandomStream Random(Seed);
		FWorldBuilderDocument Document;
		FWorldBuilderTerrainData& Terrain = Document.Terrain;
		Terrain.Initialise(FIntPoint(Quads, Quads), GetLayers());
		const FWorldBuilderTerrainData First = Terrain;
		FWorldBuilderHistory History;
		for (int32 Index = 0; Index < Strokes; ++Index)
		{
			const FWorldBuilderTerrainData Before = Terrain;
			FStroke Stroke(Random, Quads);
			const FIntRect Changed = Stroke.Pull(Random, Terrain);
			const FString Fault = FindFault(Before, Terrain, Changed);
			if (not TestTrue(FString::Printf(TEXT("Seed %d, stroke %d (%s): %s"), Seed, Index, *Stroke.Describe(), *Fault), Fault.IsEmpty()))
			{
				return false;
			}
			FWorldBuilderEdit Edit;
			FWorldBuilderHistory::RecordTerrain(Before, Terrain, Changed, Edit);
			History.Add(MoveTemp(Edit));
		}
		const FWorldBuilderTerrainData Last = Terrain;
		while (History.Undo(Document, Terrain)) {}
		TestTrue(FString::Printf(TEXT("Seed %d: undo of everything gives the flat map"), Seed), GetIsSameGround(Terrain, First));
		while (History.Redo(Document, Terrain)) {}
		TestTrue(FString::Printf(TEXT("Seed %d: redo of everything gives the last map"), Seed), GetIsSameGround(Terrain, Last));
	}
	return true;
}

// The landscape is drawn in patches of 63 m, each with smaller pictures of itself for far away. Where two patches do not have the same
// height, light or paint on the border that they share, the player sees a crack or a line through the map when zooming out.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack7PatchBorderTest, "RTS.WorldBuilder.Attack7.PatchesMeetAtEveryDistance",
	WorldBuilderAttack7StrokesPrivate::Flags)

bool FWorldBuilderAttack7PatchBorderTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack7StrokesPrivate;
	constexpr int32 PatchQuads = WorldBuilderLimits::ComponentQuads;
	constexpr int32 Vertices = PatchQuads + 1;
	constexpr int32 Seed = 63;
	const FVector Scale(100.0, 100.0, 100.0);
	FRandomStream Random(Seed);
	FWorldBuilderTerrainData Terrain;
	Terrain.Initialise(FIntPoint(PatchQuads, PatchQuads) * 2, GetLayers());
	Roughen(Random, Terrain);
	WorldBuilderTerrainTextures::FChannelLayers Channels;
	for (int32 Layer = 0; Layer < LayerCount; ++Layer)
	{
		Channels[Layer] = Layer;
	}
	const FWorldBuilderMipChain Heights =
		WorldBuilderTerrainTextures::BuildHeightMips(Terrain, FIntPoint::ZeroValue, Vertices, Scale);
	const FWorldBuilderMipChain Weights =
		WorldBuilderTerrainTextures::BuildWeightMips(Terrain, FIntPoint::ZeroValue, Vertices, Channels);
	if (not TestTrue(TEXT("There are smaller pictures"), Heights.Num() > 1 && Weights.Num() == Heights.Num()))
	{
		return false;
	}
	for (const bool bIsBesideInX : {true, false})
	{
		const FIntPoint Beside = bIsBesideInX ? FIntPoint(PatchQuads, 0) : FIntPoint(0, PatchQuads);
		TestEqual(TEXT("Seed 63: places where the ground of two patches does not meet"), CountBorderFaults(
			          Heights, WorldBuilderTerrainTextures::BuildHeightMips(Terrain, Beside, Vertices, Scale), bIsBesideInX), 0);
		TestEqual(TEXT("Seed 63: places where the paint of two patches does not meet"), CountBorderFaults(
			          Weights, WorldBuilderTerrainTextures::BuildWeightMips(Terrain, Beside, Vertices, Channels), bIsBesideInX), 0);
	}
	return true;
}

// The player opens a painted map after its landscape got other layers. Paint that the landscape still has must stay, and what it lost
// becomes its first layer; a vertex with too little or too much paint is black or glows.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack7OtherLayersTest, "RTS.WorldBuilder.Attack7.PaintOnALandscapeWithOtherLayers",
	WorldBuilderAttack7StrokesPrivate::Flags)

bool FWorldBuilderAttack7OtherLayersTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack7StrokesPrivate;
	constexpr int32 Quads = 40;
	constexpr int32 Seed = 12;
	constexpr int32 OldRock = 3;
	constexpr int32 NewRock = 2;
	const FIntPoint Size(Quads, Quads);
	FRandomStream Random(Seed);
	FWorldBuilderTerrainData Saved;
	Saved.Initialise(Size, GetLayers());
	Roughen(Random, Saved);
	UWorldBuilderTerrain* const Landscape = NewObject<UWorldBuilderTerrain>();
	Landscape->GetMutableData().Initialise(Size, {TEXT("Snow"), TEXT("Ice"), TEXT("Rock")});
	Landscape->LoadData(Saved);
	const FWorldBuilderTerrainData& Loaded = Landscape->GetData();
	TestTrue(TEXT("The heights stay"), Loaded.GetHeights() == Saved.GetHeights());
	TestTrue(TEXT("The rock stays"), Loaded.GetWeights(NewRock) == Saved.GetWeights(OldRock));
	int32 Wrong = 0;
	for (int32 Index = 0; Index < Loaded.GetHeights().Num(); ++Index)
	{
		Wrong += AddUpWeights(Loaded, Index) == FWorldBuilderTerrainData::FullWeight ? 0 : 1;
	}
	TestEqual(TEXT("Seed 12: vertices with too much or too little paint"), Wrong, 0);
	return true;
}

#endif
