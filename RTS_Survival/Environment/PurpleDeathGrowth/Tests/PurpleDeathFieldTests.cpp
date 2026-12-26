// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/Compression.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathField.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace PurpleDeathFieldTests
{
	constexpr float NestReach = 9000.f;
	constexpr float NestSpeed = 50.f;
	constexpr float LongEnough = 600.f;
	constexpr float StepSeconds = 0.5f;
	const FVector NestLocation(100.f, 100.f, 0.f);

	/** Flat ground with a wall along one X that has a single gate, and a shaft under the origin. */
	class FTestTerrain final : public IPurpleDeathTerrain
	{
	public:
		float WallX = MAX_flt;
		float GateHalfWidth = 0.f;
		bool bHasShaft = false;

		virtual FPurpleDeathTerrainSample Sample(const FVector& From, const FVector2D& Location) override
		{
			FPurpleDeathTerrainSample Ground;
			const bool bIsWall = FMath::Abs(Location.X - WallX) < PurpleDeath::CellCm && FMath::Abs(Location.Y) > GateHalfWidth;
			Ground.bIsOpen = not bIsWall;
			Ground.Height = bHasShaft && Location.Size() < PurpleDeath::CollarCm ? -600.f : 0.f;
			return Ground;
		}
	};

	void Run(FPurpleDeathField& Field, const float From, const float To)
	{
		for (float Time = From; Time <= To; Time += StepSeconds)
		{
			(void)Field.Advance(Time);
		}
	}

	float FurthestCovered(const FPurpleDeathField& Field, const FVector& From, const float Time)
	{
		float Furthest = 0.f;
		for (int32 Index = 0; Index < Field.GetNumCells(); ++Index)
		{
			if (FPurpleDeathField::GetIsCellCovered(Field.GetCell(Index), Time))
			{
				Furthest = FMath::Max(Furthest, float(FVector2D::Distance(Field.GetCellCentre(Index), FVector2D(From))));
			}
		}
		return Furthest;
	}

	int32 CountDifferent(const FPurpleDeathField& A, const FPurpleDeathField& B, const float Time)
	{
		if (A.GetSize() != B.GetSize())
		{
			return MAX_int32;
		}
		int32 Different = 0;
		for (int32 Index = 0; Index < A.GetNumCells(); ++Index)
		{
			Different += FPurpleDeathField::GetIsCellCovered(A.GetCell(Index), Time) !=
				FPurpleDeathField::GetIsCellCovered(B.GetCell(Index), Time) ? 1 : 0;
		}
		return Different;
	}
}

constexpr EAutomationTestFlags PurpleDeathTestFlags =
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathSpreadTest, "RTS.PurpleDeath.Field.Spreads", PurpleDeathTestFlags)

bool FPurpleDeathSpreadTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathFieldTests;
	FPurpleDeathField Field;
	const int32 Source = Field.OpenSource(10.f, NestLocation, NestReach, NestReach, NestSpeed);
	TestEqual(TEXT("first source"), Source, 0);
	TestFalse(TEXT("nothing before the burst"), Field.GetIsCovered(FVector2D(NestLocation), 9.f));
	TestTrue(TEXT("collar at once"), Field.GetIsCovered(FVector2D(NestLocation), 11.5f));
	int32 Previous = 0;
	for (float Time = 10.f; Time < 220.f; Time += 10.f)
	{
		(void)Field.Advance(Time);
		const int32 Covered = Field.CountCovered(Time);
		TestTrue(TEXT("never shrinks by itself"), Covered >= Previous);
		Previous = Covered;
	}
	// The asked speed is the mean speed of the front once the burst is over.
	const auto MeanRadius = [&Field](const float Time)
	{
		return FMath::Sqrt(Field.CountCovered(Time) * FMath::Square(PurpleDeath::CellCm) / UE_PI);
	};
	FPurpleDeathField Wide;
	(void)Wide.OpenSource(0.f, NestLocation, 20000.f, 20000.f, NestSpeed);
	Run(Wide, 0.f, 240.f);
	const float At60 = FMath::Sqrt(Wide.CountCovered(60.f) * FMath::Square(PurpleDeath::CellCm) / UE_PI);
	const float At220 = FMath::Sqrt(Wide.CountCovered(220.f) * FMath::Square(PurpleDeath::CellCm) / UE_PI);
	const float Speed = (At220 - At60) / 160.f;
	AddInfo(FString::Printf(TEXT("front speed %.1f cm/s asked %.1f; radius after 10 s %.0f cm, 60 s %.0f, 180 s %.0f"),
	                        Speed, NestSpeed, MeanRadius(20.f), MeanRadius(70.f), MeanRadius(190.f)));
	TestTrue(TEXT("front speed within 12 percent"), FMath::Abs(Speed / NestSpeed - 1.f) < 0.12f);
	TestTrue(TEXT("the burst shows in the first ten seconds"), MeanRadius(20.f) > 1100.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathReachTest, "RTS.PurpleDeath.Field.ReachCap", PurpleDeathTestFlags)

bool FPurpleDeathReachTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathFieldTests;
	FPurpleDeathField Field;
	const int32 Source = Field.OpenSource(0.f, NestLocation, NestReach, 2.f * NestReach, 200.f);
	Run(Field, 0.f, LongEnough);
	const float Furthest = FurthestCovered(Field, NestLocation, LongEnough);
	TestTrue(TEXT("never past the reach"), Furthest <= NestReach);
	TestTrue(TEXT("gets close to the reach"), Furthest > 0.85f * NestReach);
	const int32 AtRest = Field.CountCovered(LongEnough);
	const uint32 Revision = Field.GetRevision();
	(void)Field.Advance(LongEnough + 60.f);
	TestEqual(TEXT("a field at rest does no work"), Field.GetRevision(), Revision);

	Field.SetReach(LongEnough + 60.f, Source, NestReach + 2000.f);
	(void)Field.Advance(LongEnough + 60.f);
	const int32 AtSurge = Field.CountCovered(LongEnough + 60.f);
	TestTrue(TEXT("a surge does not jump"), AtSurge == AtRest);
	Run(Field, LongEnough + 60.f, LongEnough + 90.f);
	const float AfterSurge = FurthestCovered(Field, NestLocation, LongEnough + 90.f);
	TestTrue(TEXT("a surge goes further"), AfterSurge > Furthest + 500.f);
	TestTrue(TEXT("but not past the new reach"), AfterSurge <= NestReach + 2000.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathHeartInNestTest, "RTS.PurpleDeath.Field.HeartInsideNest", PurpleDeathTestFlags)

bool FPurpleDeathHeartInNestTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathFieldTests;
	constexpr float HeartReach = 12000.f;
	constexpr float SurgeReach = 14000.f;
	constexpr float Speed = 200.f;
	constexpr float Between = 3000.f;
	const FVector HeartLocation = NestLocation + FVector(Between, 0.f, 0.f);
	FPurpleDeathField Field;
	(void)Field.OpenSource(0.f, NestLocation, NestReach, NestReach, Speed);
	Run(Field, 0.f, LongEnough);
	const int32 Heart = Field.OpenSource(LongEnough, HeartLocation, HeartReach, SurgeReach, Speed);
	const float Grown = LongEnough + 120.f;
	Run(Field, LongEnough, Grown);
	const float AtRest = FurthestCovered(Field, NestLocation, Grown);
	TestTrue(TEXT("a heart inside a nest's cover spreads past it"), AtRest > Between + 0.84f * HeartReach);
	TestTrue(TEXT("not past its own reach"), FurthestCovered(Field, HeartLocation, Grown) <= HeartReach);

	Field.SetReach(Grown, Heart, SurgeReach);
	const float Surged = Grown + 60.f;
	Run(Field, Grown, Surged);
	TestTrue(TEXT("its surge shows too"), FurthestCovered(Field, NestLocation, Surged) > AtRest + 1000.f);

	Field.KillSource(Surged, Heart, FPurpleDeathWither());
	const float Withered = Surged + 200.f;
	Run(Field, Surged, Withered);
	TestTrue(TEXT("what only the heart fed is gone"), FurthestCovered(Field, NestLocation, Withered) <= NestReach);
	TestTrue(TEXT("the nest keeps its ground"), Field.GetIsCovered(FVector2D(NestLocation), Withered));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathCutTest, "RTS.PurpleDeath.Field.CutAndRegrow", PurpleDeathTestFlags)

bool FPurpleDeathCutTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathFieldTests;
	FPurpleDeathField Field;
	(void)Field.OpenSource(0.f, NestLocation, NestReach, NestReach, NestSpeed);
	Run(Field, 0.f, 300.f);
	const FVector2D Hit(4000.f, 1000.f);
	TestTrue(TEXT("covered before the shot"), Field.GetIsCovered(Hit, 300.f));
	Field.Cut(300.f, {FPurpleDeathCut{Hit, 600.f, 12.f}});
	TestFalse(TEXT("open right after"), Field.GetIsCovered(Hit, 300.f));
	(void)Field.Advance(309.f);
	TestFalse(TEXT("held open"), Field.GetIsCovered(Hit, 309.f));
	TestTrue(TEXT("the AI knows it comes back"), Field.GetSecondsUntilCovered(Hit, 309.f) > 0.f);
	Run(Field, 309.f, 345.f);
	TestTrue(TEXT("closed again"), Field.GetIsCovered(Hit, 345.f));

	// From the edges inward: the middle closes last.
	const int32 Middle = Field.FindCell(Hit);
	const int32 Edge = Field.FindCell(Hit + FVector2D(500.f, 0.f));
	TestTrue(TEXT("the middle closes after the edge"), Field.GetCell(Middle).Arrival > Field.GetCell(Edge).Arrival);

	// The nest's own ground cannot be cut, and shells elsewhere do not stop the front.
	Field.Cut(400.f, {FPurpleDeathCut{FVector2D(NestLocation), 2000.f, 12.f}});
	TestTrue(TEXT("collar stays"), Field.GetIsCovered(FVector2D(NestLocation), 400.f));
	FPurpleDeathField Quiet;
	FPurpleDeathField Shelled;
	(void)Quiet.OpenSource(0.f, NestLocation, NestReach, NestReach, NestSpeed);
	(void)Shelled.OpenSource(0.f, NestLocation, NestReach, NestReach, NestSpeed);
	for (float Time = 0.f; Time < 100.f; Time += StepSeconds)
	{
		(void)Quiet.Advance(Time);
		Shelled.Cut(Time, {FPurpleDeathCut{FVector2D(900.f, 100.f), 150.f, 12.f}});
	}
	const FVector2D FarSide(-2300.f, 100.f);
	const float QuietArrival = Quiet.GetCell(Quiet.FindCell(FarSide)).Arrival;
	const float ShelledArrival = Shelled.GetCell(Shelled.FindCell(FarSide)).Arrival;
	TestTrue(TEXT("fire on one side leaves the other side alone"), FMath::Abs(QuietArrival - ShelledArrival) < 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathWitherTest, "RTS.PurpleDeath.Field.Wither", PurpleDeathTestFlags)

bool FPurpleDeathWitherTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathFieldTests;
	FPurpleDeathField Field;
	const FVector Second(10000.f, 100.f, 0.f);
	const int32 First = Field.OpenSource(0.f, NestLocation, NestReach, NestReach, NestSpeed);
	const int32 Other = Field.OpenSource(0.f, Second, NestReach, NestReach, NestSpeed);
	Run(Field, 0.f, LongEnough);
	const FVector2D Near(-1500.f, 100.f);
	const FVector2D Far(-6000.f, 100.f);
	const FVector2D Shared(3500.f, 100.f);
	Field.KillSource(LongEnough, First, FPurpleDeathWither());
	TestTrue(TEXT("still there at first"), Field.GetIsCovered(Near, LongEnough + 1.f));
	Run(Field, LongEnough, LongEnough + 14.f);
	TestFalse(TEXT("near ground dries first"), Field.GetIsCovered(Near, LongEnough + 14.f));
	TestTrue(TEXT("far ground later"), Field.GetIsCovered(Far, LongEnough + 14.f));
	Run(Field, LongEnough + 14.f, LongEnough + 60.f);
	TestFalse(TEXT("then all of it"), Field.GetIsCovered(Far, LongEnough + 60.f));
	TestTrue(TEXT("a living nest keeps what it reaches"), Field.GetIsCovered(Shared, LongEnough + 60.f));

	// The film of the victory: the heart's cover is gone about seventeen seconds after the kill.
	Field.KillSource(LongEnough + 60.f, Other, FPurpleDeathWither{4.f, 1500.f});
	Run(Field, LongEnough + 60.f, LongEnough + 80.f);
	TestEqual(TEXT("nothing is left"), Field.CountCovered(LongEnough + 80.f), 0);
	const float Never = Field.GetSecondsUntilCovered(Shared, LongEnough + 80.f);
	TestTrue(TEXT("and nothing comes back"), Never >= PurpleDeath::Never);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathTerrainTest, "RTS.PurpleDeath.Field.Terrain", PurpleDeathTestFlags)

bool FPurpleDeathTerrainTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathFieldTests;
	FTestTerrain Terrain;
	Terrain.WallX = 3000.f;
	Terrain.GateHalfWidth = 400.f;
	Terrain.bHasShaft = true;
	FPurpleDeathField Field;
	Field.SetTerrain(&Terrain);
	(void)Field.OpenSource(0.f, NestLocation, NestReach, NestReach, NestSpeed);
	Run(Field, 0.f, LongEnough);
	TestFalse(TEXT("a wall is not covered"), Field.GetIsCovered(FVector2D(3000.f, 2000.f), LongEnough));
	TestTrue(TEXT("the ground behind it is, through the gate"), Field.GetIsCovered(FVector2D(3500.f, 2000.f), LongEnough));
	const float Before = Field.GetCell(Field.FindCell(FVector2D(2500.f, 2500.f))).Arrival;
	const float Behind = Field.GetCell(Field.FindCell(FVector2D(3500.f, 2500.f))).Arrival;
	TestTrue(TEXT("the way round takes longer"), Behind > Before + 25.f);
	const FPurpleDeathCell& Shaft = Field.GetCell(Field.FindCell(FVector2D(NestLocation)));
	TestEqual(TEXT("street level over the shaft"), Shaft.Height, 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathFractionTest, "RTS.PurpleDeath.Field.CoveredFraction", PurpleDeathTestFlags)

bool FPurpleDeathFractionTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathFieldTests;
	FTestTerrain Terrain;
	Terrain.WallX = 2000.f;
	Terrain.GateHalfWidth = 300.f;
	FPurpleDeathField Field;
	Field.SetTerrain(&Terrain);
	TestEqual(TEXT("no growth, nothing covered"), Field.GetCoveredFraction(FVector2D(2000.f, 0.f), 1500.f, 0.f), 0.f);
	(void)Field.OpenSource(0.f, NestLocation, NestReach, NestReach, NestSpeed);
	float Previous = 0.f;
	for (float Time = 0.f; Time < 300.f; Time += 5.f)
	{
		(void)Field.Advance(Time);
		const float Fraction = Field.GetCoveredFraction(FVector2D(2000.f, 0.f), 1500.f, Time);
		TestTrue(TEXT("rises from 0 to 1"), Fraction >= Previous && Fraction <= 1.f);
		Previous = Fraction;
	}
	TestTrue(TEXT("a building inside the circle does not keep it below 1"), Previous > 0.999f);
	const float FarAway = Field.GetCoveredFraction(FVector2D(90000.f, 0.f), 1500.f, 300.f);
	TestEqual(TEXT("far away"), FarAway, 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathFieldRestoreTest, "RTS.PurpleDeath.Field.Restore", PurpleDeathTestFlags)

bool FPurpleDeathFieldRestoreTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathFieldTests;
	FPurpleDeathField Host;
	const int32 First = Host.OpenSource(0.f, FVector(16200.f, -2700.f, 0.f), NestReach, NestReach, NestSpeed);
	(void)Host.OpenSource(20.f, FVector(-16200.f, 1600.f, 0.f), NestReach, NestReach, NestSpeed);
	(void)Host.OpenSource(40.f, FVector(-9000.f, -10300.f, 0.f), NestReach, NestReach, NestSpeed);
	Run(Host, 40.f, 150.f);
	Host.Cut(150.f, {FPurpleDeathCut{FVector2D(14000.f, -2700.f), 600.f, 12.f}});
	Host.KillSource(152.f, First, FPurpleDeathWither());
	(void)Host.OpenSource(155.f, FVector(-9000.f, 0.f, 0.f), 11000.f, 15000.f, 100.f);
	Run(Host, 155.f, 160.f);

	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes);
	TestTrue(TEXT("writes"), Host.Serialize(Writer));
	FPurpleDeathField Guest;
	FMemoryReader Reader(Bytes);
	TestTrue(TEXT("reads"), Guest.Serialize(Reader));
	int32 Packed = FCompression::CompressMemoryBound(NAME_Zlib, Bytes.Num());
	TArray<uint8> Small;
	Small.SetNumUninitialized(Packed);
	(void)FCompression::CompressMemory(NAME_Zlib, Small.GetData(), Packed, Bytes.GetData(), Bytes.Num());
	AddInfo(FString::Printf(TEXT("state %d cells: %d bytes, %d packed"), Host.GetNumCells(), Bytes.Num(), Packed));

	TestEqual(TEXT("same cover at once"), CountDifferent(Host, Guest, 160.f), 0);
	for (float Time = 160.f; Time <= 260.f; Time += StepSeconds)
	{
		(void)Host.Advance(Time);
		(void)Guest.Advance(Time);
	}
	const int32 Different = CountDifferent(Host, Guest, 260.f);
	AddInfo(FString::Printf(TEXT("%d of %d cells differ 100 s later"), Different, Host.GetNumCells()));
	TestTrue(TEXT("and still the same later"), Different <= 20);

	Bytes.SetNum(Bytes.Num() / 2);
	FPurpleDeathField Broken;
	FMemoryReader HalfReader(Bytes);
	TestFalse(TEXT("half a state is refused"), Broken.Serialize(HalfReader));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathFieldManyCutsTest, "RTS.PurpleDeath.Field.ManyCuts", PurpleDeathTestFlags)

bool FPurpleDeathFieldManyCutsTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathFieldTests;
	FPurpleDeathField Quick;
	FPurpleDeathField Thorough;
	for (FPurpleDeathField* const Field : {&Quick, &Thorough})
	{
		(void)Field->OpenSource(0.f, FVector::ZeroVector, NestReach, NestReach, NestSpeed);
		(void)Field->OpenSource(3.f, FVector(6000.f, 2000.f, 0.f), NestReach, NestReach, NestSpeed);
	}
	FRandomStream Random(1976);
	int32 Worst = 0;
	for (float Time = 5.f; Time < 125.f; Time += 0.7f)
	{
		const FVector2D Place(Random.FRandRange(-5000.f, 9000.f), Random.FRandRange(-5000.f, 6000.f));
		const FPurpleDeathCut Hole{Place, Random.FRandRange(150.f, 900.f), Random.FRandRange(2.f, 12.f)};
		Quick.Cut(Time, {Hole});
		Thorough.Cut(Time, {Hole});
		// Setting the reach it already has starts the whole wave again, which is the simple and slow way.
		Thorough.SetReach(Time, 0, NestReach);
		Worst = FMath::Max(Worst, CountDifferent(Quick, Thorough, Time));
	}
	AddInfo(FString::Printf(TEXT("171 holes, %d cells covered, at most %d cells differ from the full restart"),
	                        Quick.CountCovered(125.f), Worst));
	TestTrue(TEXT("a cut leaves the same field as a full restart"), Worst <= 5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathFieldCostTest, "RTS.PurpleDeath.Field.Cost", PurpleDeathTestFlags)

bool FPurpleDeathFieldCostTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathFieldTests;
	FPurpleDeathField Field;
	(void)Field.OpenSource(0.f, FVector(16200.f, -2700.f, 0.f), NestReach, NestReach, NestSpeed);
	(void)Field.OpenSource(0.f, FVector(-16200.f, 1600.f, 0.f), NestReach, NestReach, NestSpeed);
	(void)Field.OpenSource(0.f, FVector(-9000.f, -10300.f, 0.f), NestReach, NestReach, NestSpeed);
	(void)Field.OpenSource(0.f, FVector(-9000.f, 0.f, 0.f), 11000.f, 15000.f, 100.f);
	constexpr float FrameSeconds = 1.f / 60.f;
	constexpr int32 FramesPerCut = 30;
	double Total = 0.0;
	double Worst = 0.0;
	TArray<double> CutSeconds;
	int32 Frames = 0;
	for (float Time = 1.f; Time < 121.f; Time += FrameSeconds)
	{
		const double Start = FPlatformTime::Seconds();
		(void)Field.Advance(Time, 64);
		const double Middle = FPlatformTime::Seconds();
		if (Frames % FramesPerCut == 0)
		{
			Field.Cut(Time, {FPurpleDeathCut{FVector2D(-9000.f + 10.f * Frames, 3000.f), 350.f, 12.f}});
			CutSeconds.Add(FPlatformTime::Seconds() - Middle);
		}
		const double Spent = FPlatformTime::Seconds() - Start;
		Total += Spent;
		Worst = FMath::Max(Worst, Spent);
		++Frames;
	}
	CutSeconds.Sort();
	const double MiddleCut = CutSeconds[CutSeconds.Num() / 2] * 1000.0;
	AddInfo(FString::Printf(TEXT("%d cells, 4 sources, 2 cuts/s: mean %.4f ms, worst %.3f ms, middle cut %.3f ms, worst cut %.3f ms"),
	                        Field.GetNumCells(), Total / Frames * 1000.0, Worst * 1000.0, MiddleCut, CutSeconds.Last() * 1000.0));
	// The worst one also holds whatever else the machine did in that moment.
	TestTrue(TEXT("a cut costs less than half a millisecond"), MiddleCut < 0.5);
	return true;
}

#endif
