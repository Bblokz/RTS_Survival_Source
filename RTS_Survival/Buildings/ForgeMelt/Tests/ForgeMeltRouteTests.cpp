// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/ForgeMelt/ForgeMeltRoute.h"

/** The terrains and expected routes are the same as in the prototype, Saved/ForgeMeltKit/part5 (terrains.py, golden_cpp.py). */
namespace ForgeMeltRouteTestHelpers
{
	using FHeight = TFunction<double(double, double)>;

	// What the planner promises about ground that stands over a bed or a step.
	constexpr double BedAllowance = 25.0;
	constexpr double StepAllowance = 8.0;
	constexpr double LargestStepGap = 300.0;
	constexpr double LargestFall = 0.6;
	constexpr double Rounding = 0.01;
	constexpr int32 RandomCaseCount = 300;

	struct FExpectedPart
	{
		// Zero for a flow channel.
		int32 StepCount = 0;
		double LineEnd = 0.0;
		double EndBed = 0.0;
	};

	struct FCase
	{
		FString Name;
		FHeight Height;
		FForgeMeltCurve Curve;
		EForgeMeltRefusal Refusal = EForgeMeltRefusal::None;
		TArray<FExpectedPart> Parts;
	};

	double GetLinearRamp(const double X, const double From, const double To)
	{
		return FMath::Clamp((X - From) / (To - From), 0.0, 1.0);
	}

	double GetRamp(const double X, const double From, const double To)
	{
		const double Alpha = GetLinearRamp(X, From, To);
		return Alpha * Alpha * (3.0 - 2.0 * Alpha);
	}

	double GetRoughness(const double X, const double Y)
	{
		return 8.0 * FMath::Sin(X * 0.021 + Y * 0.013) + 7.0 * FMath::Sin(X * 0.0437 - Y * 0.029 + 1.3) +
			5.0 * FMath::Sin(X * 0.083 + Y * 0.061 + 2.1);
	}

	/** @param Segments Length and curvature of each. The curve starts at zero along +X. */
	FForgeMeltCurve MakeCurve(const TArray<FVector2D>& Segments)
	{
		FForgeMeltCurve Curve;
		FVector2D Start = FVector2D::ZeroVector;
		double Yaw = 0.0;
		for (const FVector2D& LengthAndCurvature : Segments)
		{
			FForgeMeltSegment Segment;
			Segment.Start = Start;
			Segment.Yaw = Yaw;
			Segment.Length = LengthAndCurvature.X;
			Segment.Curvature = LengthAndCurvature.Y;
			Curve.Segments.Add(Segment);
			Start = Segment.GetPoint(Segment.Length);
			Yaw = Segment.GetYawAt(Segment.Length);
		}
		return Curve;
	}

	FForgeMeltTerrain MakeTerrain(const FHeight& Height)
	{
		FForgeMeltTerrain Terrain;
		Terrain.GroundHeight = [Height](const FVector2D& Point) { return Height(Point.X, Point.Y); };
		return Terrain;
	}

	TArray<FCase> MakeNamedCases()
	{
		const FForgeMeltCurve Straight = MakeCurve({FVector2D(16000.0, 0.0)});
		TArray<FCase> Cases;
		const auto AddCase = [&Cases](
			const TCHAR* Name, const FForgeMeltCurve& Curve, const FHeight& Height, const EForgeMeltRefusal Refusal,
			const TArray<FExpectedPart>& Parts)
		{
			Cases.Add({Name, Height, Curve, Refusal, Parts});
		};
		constexpr EForgeMeltRefusal Allowed = EForgeMeltRefusal::None;
		AddCase(TEXT("Flat"), Straight, [](double X, double Y) { return 0.0; }, Allowed,
		        {{0, 16000.0, 0.0}});
		AddCase(TEXT("SlopeDown"), Straight, [](double X, double Y) { return -0.08 * X; }, Allowed,
		        {{0, 16000.0, -1280.0}});
		AddCase(TEXT("SlopeUp"), Straight, [](double X, double Y) { return 0.05 * X; }, EForgeMeltRefusal::TooSteep,
		        {{0, 16000.0, 800.0}});
		AddCase(TEXT("Ridge"), Straight, [](double X, double Y)
		        {
			        return 500.0 * GetRamp(X, 4000.0, 7000.0) - 500.0 * GetRamp(X, 8000.0, 11000.0);
		        }, Allowed,
		        {{0, 3400.0, 0.0}, {4, 5520.0, 480.0}, {0, 16000.0, 0.0}});
		AddCase(TEXT("Dip"), Straight, [](double X, double Y)
		        {
			        return -600.0 * GetRamp(X, 3000.0, 5500.0) + 600.0 * GetRamp(X, 8000.0, 10500.0);
		        }, Allowed,
		        {{0, 16000.0, 0.0}});
		AddCase(TEXT("DeepDip"), Straight, [](double X, double Y)
		        {
			        return -1800.0 * GetRamp(X, 2000.0, 7000.0) + 1800.0 * GetRamp(X, 9000.0, 14500.0);
		        }, Allowed,
		        {{0, 9700.0, -1420.0}, {12, 14060.0, 19.7}, {0, 16000.0, 0.0}});
		AddCase(TEXT("Terrace"), Straight, [](double X, double Y)
		        {
			        return 300.0 * GetRamp(X, 3000.0, 4500.0) + 300.0 * GetRamp(X, 8500.0, 10000.0);
		        }, Allowed,
		        {
			        {0, 2300.0, 0.0}, {3, 4140.0, 300.0}, {0, 7800.0, 300.0}, {3, 9640.0, 600.0},
			        {0, 16000.0, 600.0}
		        });
		AddCase(TEXT("Cliff"), Straight, [](double X, double Y) { return 900.0 * GetLinearRamp(X, 7000.0, 7300.0); },
		        EForgeMeltRefusal::TooSteep,
		        {{0, 4900.0, 0.0}, {3, 6740.0, 300.0}, {0, 7800.0, 900.0}, {0, 16000.0, 900.0}});
		AddCase(TEXT("LongHill"), MakeCurve({FVector2D(30000.0, 0.0)}), [](double X, double Y)
		        {
			        return 3000.0 * GetLinearRamp(X, 3000.0, 25000.0);
		        }, Allowed,
		        {
			        {0, 1900.0, 0.0}, {3, 3740.0, 360.0}, {0, 4900.0, 360.0}, {4, 7020.0, 820.9},
			        {0, 8300.0, 820.9}, {4, 10420.0, 1284.5}, {0, 11700.0, 1284.5}, {4, 13820.0, 1748.2},
			        {0, 15100.0, 1748.2}, {4, 17220.0, 2211.8}, {0, 18500.0, 2211.8}, {4, 20620.0, 2675.5},
			        {0, 21900.0, 2675.5}, {3, 23740.0, 3000.0}, {0, 30000.0, 3000.0}
		        });
		AddCase(TEXT("Rough"), Straight, &GetRoughness, Allowed,
		        {{0, 16000.0, -0.2}});
		AddCase(TEXT("ValleyThenHill"), Straight, [](double X, double Y)
		        {
			        return -400.0 * GetRamp(X, 2500.0, 5000.0) + 900.0 * GetRamp(X, 7000.0, 11500.0);
		        }, Allowed,
		        {{0, 8300.0, 0.0}, {4, 10420.0, 480.0}, {0, 16000.0, 480.0}});
		AddCase(TEXT("HillOnBend"),
		        MakeCurve({FVector2D(5500.0, 0.0), FVector2D(2200.0, 1.0 / 1600.0), FVector2D(5000.0, 0.0)}),
		        [](double X, double Y) { return 450.0 * GetRamp(X, 6300.0, 8800.0); }, Allowed,
		        {
			        {0, 2500.0, 0.0}, {2, 4060.0, 204.5}, {0, 7800.0, 204.5}, {2, 9360.0, 331.9},
			        {2, 10920.0, 401.6}, {0, 12700.0, 369.4}
		        });
		AddCase(TEXT("CliffDown"), Straight, [](double X, double Y)
		{
			return -800.0 * GetLinearRamp(X, 7000.0, 7100.0);
		}, Allowed,
		        {{0, 16000.0, -800.0}});
		AddCase(TEXT("DeepCliffDown"), Straight, [](double X, double Y)
		{
			return -2600.0 * GetLinearRamp(X, 7000.0, 7100.0);
		}, EForgeMeltRefusal::TooHigh,
		        {{0, 16000.0, -2600.0}});
		AddCase(TEXT("LowBump"), Straight, [](double X, double Y) { return 40.0 * GetRamp(X, 5000.0, 7000.0); }, Allowed,
		        {{0, 4800.0, 0.0}, {2, 6360.0, 40.0}, {0, 16000.0, 40.0}});
		AddCase(TEXT("SideSlope"), Straight, [](double X, double Y)
		{
			return 0.15 * Y + 300.0 * GetRamp(X, 6000.0, 8500.0);
		}, EForgeMeltRefusal::TooSteep,
		        {{0, 8100.0, 284.9}, {0, 9100.0, 305.5}, {0, 16000.0, 305.5}});
		AddCase(TEXT("SlopeAfterFlat"), Straight, [](double X, double Y) { return 0.05 * FMath::Max(0.0, X - 3000.0); },
		        Allowed,
		        {
			        {0, 2400.0, 0.0}, {2, 3960.0, 148.0}, {0, 5300.0, 148.0}, {2, 6860.0, 293.0},
			        {0, 8200.0, 293.0}, {2, 9760.0, 438.0}, {0, 11100.0, 438.0}, {2, 12660.0, 583.0},
			        {0, 13880.0, 583.0}, {4, 16000.0, 670.0}
		        });
		AddCase(TEXT("EndsOnHill"), MakeCurve({FVector2D(9500.0, 0.0)}), [](double X, double Y)
		{
			return 0.18 * FMath::Max(0.0, X - 6000.0);
		}, Allowed,
		        {{0, 5260.0, 0.0}, {8, 8500.0, 692.6}, {0, 9500.0, 659.2}});
		AddCase(TEXT("RoughHill"), Straight, [](double X, double Y)
		{
			return GetRoughness(X, Y) + 700.0 * GetRamp(X, 5000.0, 10000.0);
		}, Allowed,
		        {{0, 4700.0, 11.1}, {9, 8220.0, 703.1}, {0, 16000.0, 699.8}});
		return Cases;
	}

	/** The same numbers as in the prototype, on every machine. */
	struct FRandomNumbers
	{
		uint32 Value = 0;

		explicit FRandomNumbers(const uint32 Seed) : Value(Seed * 2654435761u + 12345u)
		{
		}

		double Get(const double From, const double To)
		{
			constexpr double Range = 16777216.0;
			Value = Value * 1664525u + 1013904223u;
			return From + (To - From) * (static_cast<double>(Value >> 8) / Range);
		}
	};

	struct FWave
	{
		double Height = 0.0;
		double Length = 0.0;
		double Phase = 0.0;
		double Skew = 0.0;
	};

	struct FHeightStep
	{
		double Height = 0.0;
		double Start = 0.0;
		double End = 0.0;
	};

	FHeight MakeRandomHeight(FRandomNumbers& Random)
	{
		const double Slope = Random.Get(-0.05, 0.05);
		TArray<FWave> Waves;
		for (int32 WaveIndex = 0; WaveIndex < 3; ++WaveIndex)
		{
			FWave& Wave = Waves.AddDefaulted_GetRef();
			Wave.Height = Random.Get(0.0, 200.0);
			Wave.Length = Random.Get(3000.0, 15000.0);
			Wave.Phase = Random.Get(0.0, 6.28);
			Wave.Skew = Random.Get(-1.0, 1.0);
		}
		TArray<FHeightStep> Steps;
		for (int32 StepIndex = 0; StepIndex < 2; ++StepIndex)
		{
			FHeightStep& Step = Steps.AddDefaulted_GetRef();
			Step.Start = Random.Get(2000.0, 16000.0);
			Step.Height = Random.Get(-800.0, 800.0);
			Step.End = Step.Start + Random.Get(1500.0, 6000.0);
		}
		const double Roughness = Random.Get(0.0, 0.8);
		return [Slope, Waves, Steps, Roughness](const double X, const double Y)
		{
			double Height = Slope * X + Roughness * GetRoughness(X, Y);
			for (const FWave& Wave : Waves)
			{
				Height += Wave.Height * FMath::Sin((X + Wave.Skew * Y) * 6.283185307 / Wave.Length + Wave.Phase);
			}
			for (const FHeightStep& Step : Steps)
			{
				Height += Step.Height * GetRamp(X, Step.Start, Step.End);
			}
			return Height;
		};
	}

	FCase MakeRandomCase(const int32 Seed)
	{
		FRandomNumbers Random(static_cast<uint32>(Seed));
		FCase Case;
		Case.Name = FString::Printf(TEXT("Random %d"), Seed);
		Case.Height = MakeRandomHeight(Random);
		TArray<FVector2D> Segments;
		Segments.Add(FVector2D(Random.Get(4000.0, 9000.0), 0.0));
		for (int32 BendIndex = 0; BendIndex < 2; ++BendIndex)
		{
			const double Curvature = 1.0 / Random.Get(1200.0, 4000.0);
			const double Side = Random.Get(0.0, 1.0) < 0.5 ? -1.0 : 1.0;
			const double Turn = Random.Get(0.2, 0.8);
			Segments.Add(FVector2D(Turn / Curvature, Side * Curvature));
			Segments.Add(FVector2D(Random.Get(1500.0, 8000.0), 0.0));
		}
		if (Seed % 3 == 0)
		{
			Segments = {FVector2D(Random.Get(8000.0, 24000.0), 0.0)};
		}
		Case.Curve = MakeCurve(Segments);
		return Case;
	}

	FForgeMeltRoute Plan(const FCase& Case, const TOptional<double>& StartBed = TOptional<double>())
	{
		return ForgeMeltRoute::PlanRoute(Case.Curve, MakeTerrain(Case.Height), StartBed);
	}

	bool GetIsPartRefused(const FForgeMeltRoute& Route, const FForgeMeltRoutePart& Part)
	{
		return Route.Failures.ContainsByPredicate([&Part](const FForgeMeltFailure& Failure)
		{
			return Failure.StartDistance < Part.LineEnd - 1.0 && Failure.EndDistance > Part.LineStart + 1.0;
		});
	}

	/** @return The first rule a flow channel breaks; empty when it is right. */
	FString FindFlowError(const FForgeMeltRoutePart& Part, const bool bEndsInPool)
	{
		const double Length = Part.LineEnd - Part.LineStart;
		if (Length < ForgeMeltRules::ShortestFlowChannel - Rounding)
		{
			return TEXT("a flow channel is too short");
		}
		for (int32 KnotIndex = 0; KnotIndex < Part.Knots.Num(); ++KnotIndex)
		{
			const FForgeMeltKnot& Knot = Part.Knots[KnotIndex];
			const FForgeMeltKnot& Previous = Part.Knots[FMath::Max(0, KnotIndex - 1)];
			const double Fall = Previous.Bed - Knot.Bed;
			if (Fall < -1.0e-6)
			{
				return TEXT("the bed rises");
			}
			if (Fall > LargestFall * (Knot.Distance - Previous.Distance) + Rounding)
			{
				return TEXT("the bed falls too steeply");
			}
			if (Knot.Bed < Knot.Ground - BedAllowance - Rounding)
			{
				return TEXT("the bed is below the ground");
			}
			if (Knot.Bed > Knot.Ground + ForgeMeltRules::LargestPierHeight + 1.0 + Rounding)
			{
				return TEXT("the piers are too high");
			}
			const bool bIsAtStartPool = Knot.Distance <= ForgeMeltKit::PoolRadius;
			const bool bIsAtEndPool = bEndsInPool && Knot.Distance >= Length - ForgeMeltKit::PoolRadius;
			if ((bIsAtStartPool && FMath::Abs(Knot.Bed - Part.Knots[0].Bed) > Rounding) ||
				(bIsAtEndPool && FMath::Abs(Knot.Bed - Part.Knots.Last().Bed) > Rounding))
			{
				return TEXT("the bed is not level at a pool");
			}
		}
		return FString();
	}

	FString FindStairError(const FForgeMeltRoutePart& Part)
	{
		const double Length = Part.LineEnd - Part.LineStart;
		if (Part.StepCount < ForgeMeltRules::SmallestStepCount || Part.Knots.Num() != Part.StepCount + 2)
		{
			return TEXT("a stair has a wrong number of steps");
		}
		if (not FMath::IsNearlyEqual(Length, ForgeMeltRoute::GetStairLength(Part.StepCount), Rounding))
		{
			return TEXT("a stair has a wrong length");
		}
		if (Part.Curve.GetSmallestRadius() < 1.0e6)
		{
			return TEXT("a stair stands on a bend");
		}
		const double Rise = (Part.Knots.Last().Bed - Part.Knots[0].Bed) / Part.StepCount;
		if (Rise < ForgeMeltRules::SmallestStepRise - Rounding || Rise > ForgeMeltRules::LargestStepRise + Rounding)
		{
			return TEXT("a step rises too little or too much");
		}
		for (int32 StepIndex = 0; StepIndex < Part.StepCount; ++StepIndex)
		{
			const double Level = Part.Knots[0].Bed + Rise * StepIndex;
			const double Gap = Level - Part.Knots[StepIndex + 1].Ground;
			if (Gap < -StepAllowance - Rounding || Gap > LargestStepGap + Rounding)
			{
				return TEXT("a step is buried or hangs too high");
			}
		}
		return FString();
	}

	/** @return The first rule a route breaks; the rules of a channel are only for parts without a failure. */
	FString FindError(const FForgeMeltRoute& Route, const double LineLength)
	{
		double Distance = 0.0;
		for (int32 PartIndex = 0; PartIndex < Route.Parts.Num(); ++PartIndex)
		{
			const FForgeMeltRoutePart& Part = Route.Parts[PartIndex];
			if (Part.Knots.Num() < 2 || not FMath::IsNearlyEqual(Part.LineStart, Distance, Rounding))
			{
				return TEXT("there is a gap between two parts");
			}
			const double Length = Part.LineEnd - Part.LineStart;
			if (not FMath::IsNearlyEqual(Part.Curve.GetLength(), Length, Rounding) ||
				Part.Knots[0].Distance != 0.0 || not FMath::IsNearlyEqual(Part.Knots.Last().Distance, Length, Rounding))
			{
				return TEXT("the curve or the knots do not cover the part");
			}
			if (PartIndex > 0 &&
				not FMath::IsNearlyEqual(Part.Knots[0].Bed, Route.Parts[PartIndex - 1].Knots.Last().Bed, Rounding))
			{
				return TEXT("two parts meet at different levels");
			}
			Distance = Part.LineEnd;
			if (GetIsPartRefused(Route, Part))
			{
				continue;
			}
			const FString PartError = Part.Kind == EForgeMeltChannelKind::Stair
				                          ? FindStairError(Part)
				                          : FindFlowError(Part, PartIndex + 1 < Route.Parts.Num());
			if (not PartError.IsEmpty())
			{
				return PartError;
			}
		}
		return FMath::IsNearlyEqual(Distance, LineLength, Rounding) ? FString() : TEXT("it does not reach the end");
	}

	bool GetIsSame(const FForgeMeltRoute& First, const FForgeMeltRoute& Second)
	{
		if (First.Parts.Num() != Second.Parts.Num() || First.Failures.Num() != Second.Failures.Num())
		{
			return false;
		}
		for (int32 PartIndex = 0; PartIndex < First.Parts.Num(); ++PartIndex)
		{
			const FForgeMeltRoutePart& FirstPart = First.Parts[PartIndex];
			const FForgeMeltRoutePart& SecondPart = Second.Parts[PartIndex];
			if (FirstPart.LineEnd != SecondPart.LineEnd || FirstPart.StepCount != SecondPart.StepCount ||
				FirstPart.Knots.Num() != SecondPart.Knots.Num() ||
				FirstPart.Knots.Last().Bed != SecondPart.Knots.Last().Bed)
			{
				return false;
			}
		}
		return true;
	}

	bool GetHasStair(const FForgeMeltRoute& Route, const FForgeMeltRoutePart& Stair)
	{
		return Route.Parts.ContainsByPredicate([&Stair](const FForgeMeltRoutePart& Part)
		{
			return Part.StepCount == Stair.StepCount && FMath::IsNearlyEqual(Part.LineStart, Stair.LineStart, Rounding) &&
				FMath::IsNearlyEqual(Part.Knots.Last().Bed, Stair.Knots.Last().Bed, Rounding);
		});
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltRouteKnownTerrainsTest, "RTS.ForgeMelt.Route.KnownTerrains",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltRouteKnownTerrainsTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltRouteTestHelpers;
	constexpr double LineTolerance = 1.0;
	constexpr double BedTolerance = 0.2;
	const TArray<FCase> Cases = MakeNamedCases();
	for (const FCase& Case : Cases)
	{
		const FForgeMeltRoute Route = Plan(Case);
		TestEqual(Case.Name + TEXT(": rules"), FindError(Route, Case.Curve.GetLength()), FString());
		TestTrue(Case.Name + TEXT(": refusal"), Route.GetRefusal() == Case.Refusal);
		if (not TestEqual(Case.Name + TEXT(": parts"), Route.Parts.Num(), Case.Parts.Num()))
		{
			continue;
		}
		for (int32 PartIndex = 0; PartIndex < Case.Parts.Num(); ++PartIndex)
		{
			const FString What = FString::Printf(TEXT("%s, part %d: "), *Case.Name, PartIndex);
			const FForgeMeltRoutePart& Part = Route.Parts[PartIndex];
			TestEqual(What + TEXT("steps"), Part.StepCount, Case.Parts[PartIndex].StepCount);
			TestEqual(What + TEXT("end"), Part.LineEnd, Case.Parts[PartIndex].LineEnd, LineTolerance);
			TestEqual(What + TEXT("bed"), Part.Knots.Last().Bed, Case.Parts[PartIndex].EndBed, BedTolerance);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltRouteRandomTerrainsTest, "RTS.ForgeMelt.Route.RandomTerrains",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltRouteRandomTerrainsTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltRouteTestHelpers;
	int32 RefusedCount = 0;
	int32 StairCount = 0;
	int32 StepCount = 0;
	for (int32 Seed = 1; Seed <= RandomCaseCount; ++Seed)
	{
		const FCase Case = MakeRandomCase(Seed);
		const FForgeMeltRoute Route = Plan(Case);
		TestEqual(Case.Name + TEXT(": rules"), FindError(Route, Case.Curve.GetLength()), FString());
		TestTrue(Case.Name + TEXT(": the same again"), GetIsSame(Route, Plan(Case)));
		RefusedCount += Route.Failures.IsEmpty() ? 0 : 1;
		for (const FForgeMeltRoutePart& Part : Route.Parts)
		{
			StairCount += Part.Kind == EForgeMeltChannelKind::Stair ? 1 : 0;
			StepCount += Part.StepCount;
		}
	}
	// Counted by the prototype on the same terrains.
	TestEqual(TEXT("Refused lines"), RefusedCount, 165);
	TestEqual(TEXT("Stairs"), StairCount, 402);
	TestEqual(TEXT("Steps"), StepCount, 1145);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltRouteStartBedTest, "RTS.ForgeMelt.Route.StartBed",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltRouteStartBedTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltRouteTestHelpers;
	for (int32 Seed = 1; Seed <= RandomCaseCount; ++Seed)
	{
		FCase Case = MakeRandomCase(Seed);
		// Lines of any length, also ones that are too short.
		FRandomNumbers Random(static_cast<uint32>(Seed) + 5000u);
		Case.Curve = Case.Curve.GetPart(0.0, Random.Get(20.0, Case.Curve.GetLength()));
		for (const double Offset : {-200.0, -22.0, 250.0, 1500.0})
		{
			const double StartBed = Case.Height(0.0, 0.0) + Offset;
			const FForgeMeltRoute Route = Plan(Case, StartBed);
			const FString What = FString::Printf(TEXT("%s, start at %.0f: "), *Case.Name, Offset);
			TestEqual(What + TEXT("rules"), FindError(Route, Case.Curve.GetLength()), FString());
			TestTrue(What + TEXT("it starts at the given level"),
			         Route.Parts.Num() > 0 && Route.Parts[0].Knots[0].Bed == StartBed);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltRouteRefusalsTest, "RTS.ForgeMelt.Route.Refusals",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltRouteRefusalsTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltRouteTestHelpers;
	FCase Short;
	Short.Curve = MakeCurve({FVector2D(900.0, 0.0)});
	Short.Height = [](double X, double Y) { return 0.0; };
	TestTrue(TEXT("Nine metres is too short"), Plan(Short).GetRefusal() == EForgeMeltRefusal::TooShort);
	Short.Curve = FForgeMeltCurve();
	TestTrue(TEXT("A line of no length is too short"), Plan(Short).GetRefusal() == EForgeMeltRefusal::TooShort);

	// Bends all the way, over a hill: there is no straight stretch anywhere.
	FCase Bend;
	Bend.Curve = MakeCurve({FVector2D(9000.0, 1.0 / 4000.0)});
	Bend.Height = [](double X, double Y) { return 400.0 * GetRamp(Y, 1500.0, 4000.0); };
	const FForgeMeltRoute BendRoute = Plan(Bend);
	TestTrue(TEXT("A stair needs straight track"), BendRoute.GetRefusal() == EForgeMeltRefusal::StairOnBend);
	TestTrue(TEXT("The refused line is still shown in full"),
	         BendRoute.Parts.Num() > 0 &&
	         FMath::IsNearlyEqual(BendRoute.Parts.Last().LineEnd, Bend.Curve.GetLength(), Rounding));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltRouteBlockedTest, "RTS.ForgeMelt.Route.Blocked",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltRouteBlockedTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltRouteTestHelpers;
	const FForgeMeltCurve Curve = MakeCurve({FVector2D(8000.0, 0.0)});
	const FVector2D HalfExtent(300.0, 300.0);
	FForgeMeltTerrain Terrain;
	Terrain.BlockedAreas = {FForgeMeltObstacle::MakeBox(FVector2D(4000.0, 600.0), 0.0, HalfExtent)};
	TestTrue(TEXT("Three metres beside the line is free"),
	         ForgeMeltRoute::PlanRoute(Curve, Terrain, TOptional<double>()).Failures.IsEmpty());
	Terrain.BlockedAreas = {FForgeMeltObstacle::MakeBox(FVector2D(4000.0, 500.0), 0.0, HalfExtent)};
	const FForgeMeltRoute Route = ForgeMeltRoute::PlanRoute(Curve, Terrain, TOptional<double>());
	TestEqual(TEXT("Two metres is not, in one stretch"), Route.Failures.Num(), 1);
	TestTrue(TEXT("It is called blocked"), Route.GetRefusal() == EForgeMeltRefusal::Blocked);
	TestTrue(TEXT("The stretch covers the area and not much more"),
	         Route.Failures.Num() == 1 && Route.Failures[0].StartDistance <= 3700.0 &&
	         Route.Failures[0].StartDistance >= 3300.0 && Route.Failures[0].EndDistance >= 4300.0 &&
	         Route.Failures[0].EndDistance <= 4700.0);

	// The foot pool of the stair on this hill is at 3400 and wider than a channel.
	Terrain.GroundHeight = [](const FVector2D& Point) { return 500.0 * GetRamp(Point.X, 4000.0, 7000.0); };
	Terrain.BlockedAreas = {FForgeMeltObstacle::MakeBox(FVector2D(3400.0, 430.0), 0.0, FVector2D(50.0, 100.0))};
	TestTrue(TEXT("A new pool needs more room"),
	         ForgeMeltRoute::PlanRoute(MakeCurve({FVector2D(16000.0, 0.0)}), Terrain, TOptional<double>()).GetRefusal() ==
	         EForgeMeltRefusal::Blocked);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltRouteStableTest, "RTS.ForgeMelt.Route.StaysWhileDrawing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltRouteStableTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltRouteTestHelpers;
	constexpr double DrawStep = 100.0;
	// Nearer to the end than this a stair may still move, because the hill it climbs is not drawn yet.
	constexpr double SettledLength = 7000.0;
	const TArray<FCase> Cases = MakeNamedCases();
	for (const FCase& Case : Cases)
	{
		int32 MovedCount = 0;
		FForgeMeltRoute Previous;
		for (double Length = 1000.0; Length <= Case.Curve.GetLength(); Length += DrawStep)
		{
			const FForgeMeltRoute Route = ForgeMeltRoute::PlanRoute(
				Case.Curve.GetPart(0.0, Length), MakeTerrain(Case.Height), TOptional<double>());
			for (const FForgeMeltRoutePart& Part : Previous.Parts)
			{
				const bool bIsSettledStair = Part.Kind == EForgeMeltChannelKind::Stair &&
					Part.LineEnd < Length - DrawStep - SettledLength;
				MovedCount += bIsSettledStair && not GetHasStair(Route, Part) ? 1 : 0;
			}
			Previous = Route;
		}
		TestEqual(Case.Name + TEXT(": settled stairs that moved"), MovedCount, 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltRouteCostTest, "RTS.ForgeMelt.Route.SamplesAndTime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltRouteCostTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltRouteTestHelpers;
	const FForgeMeltCurve Curve = MakeCurve({FVector2D(20000.0, 0.0)});
	TSet<FVector2D> Seen;
	int32 SampleCount = 0;
	FForgeMeltTerrain Terrain;
	Terrain.GroundHeight = [&Seen, &SampleCount](const FVector2D& Point)
	{
		Seen.Add(Point);
		++SampleCount;
		return 0.12 * FMath::Max(0.0, Point.X - 3000.0);
	};
	ForgeMeltRoute::PlanRoute(Curve, Terrain, TOptional<double>());
	TestEqual(TEXT("No spot is sampled twice"), Seen.Num(), SampleCount);
	TestTrue(TEXT("200 metres take about 300 samples"), SampleCount <= 320);

	Terrain.GroundHeight = [](const FVector2D& Point) { return 0.12 * FMath::Max(0.0, Point.X - 3000.0); };
	constexpr int32 RunCount = 50;
	const double StartSeconds = FPlatformTime::Seconds();
	for (int32 RunIndex = 0; RunIndex < RunCount; ++RunIndex)
	{
		ForgeMeltRoute::PlanRoute(Curve, Terrain, TOptional<double>());
	}
	const double Milliseconds = (FPlatformTime::Seconds() - StartSeconds) * 1000.0 / RunCount;
	AddInfo(FString::Printf(TEXT("Planning 200 m of hill takes %.3f ms"), Milliseconds));
	// The goal is well under 2 ms in an optimised build; this limit also has to hold without optimisation.
	TestTrue(TEXT("Planning is quick enough for every mouse move"), Milliseconds < 20.0);
	return true;
}

#endif
