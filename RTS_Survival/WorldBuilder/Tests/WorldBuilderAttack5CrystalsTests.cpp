// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on who gets which Radixite crystal at the start of a co-op match. The comment of ShareCrystals promises every harvester a crystal
// of its own; what cannot be had for all four of them should still be had for as many as possible.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderCoopArrival.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"

namespace WorldBuilderAttack5CrystalsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 1945;
	constexpr int32 Harvesters = WorldBuilderCoopArrival::Players * WorldBuilderCoopArrival::CrystalsPerPlayer;
	constexpr double RangeCm = WorldBuilderCoopArrival::CrystalRangeCm;

	struct FGround
	{
		TArray<FWorldBuilderStart> Starts;
		TArray<FVector2D> Crystals;

		FGround(const FVector2D& Host, const FVector2D& Guest)
		{
			Starts.AddDefaulted_GetRef().Position = Host;
			Starts.AddDefaulted_GetRef().Position = Guest;
		}

		double GetDrive(const int32 Harvester, const int32 Crystal) const
		{
			return FVector2D::Distance(Crystals[Crystal], Starts[Harvester / WorldBuilderCoopArrival::CrystalsPerPlayer].Position);
		}
	};

	/** @return How many harvesters can work at the same time, when the crystals are given out as well as possible. */
	int32 CountMost(const FGround& Ground, const int32 Harvester, const uint32 Taken)
	{
		if (Harvester >= Harvesters)
		{
			return 0;
		}
		int32 Most = CountMost(Ground, Harvester + 1, Taken);
		for (int32 Crystal = 0; Crystal < Ground.Crystals.Num(); ++Crystal)
		{
			const uint32 Bit = 1u << Crystal;
			if ((Taken & Bit) == 0u && Ground.GetDrive(Harvester, Crystal) < RangeCm)
			{
				Most = FMath::Max(Most, 1 + CountMost(Ground, Harvester + 1, Taken | Bit));
			}
		}
		return Most;
	}

	/** @return The longest drive when all four work and that drive is as short as it can be. */
	double FindShortestLongest(const FGround& Ground, const int32 Harvester, const uint32 Taken)
	{
		if (Harvester >= Harvesters)
		{
			return 0.0;
		}
		double Shortest = TNumericLimits<double>::Max();
		for (int32 Crystal = 0; Crystal < Ground.Crystals.Num(); ++Crystal)
		{
			const uint32 Bit = 1u << Crystal;
			if ((Taken & Bit) == 0u)
			{
				const double Rest = FindShortestLongest(Ground, Harvester + 1, Taken | Bit);
				Shortest = FMath::Min(Shortest, FMath::Max(Rest, Ground.GetDrive(Harvester, Crystal)));
			}
		}
		return Shortest;
	}

	/** @return What is wrong with the shares by themselves; empty when they are possible. */
	FString FindProblem(const FGround& Ground, const TArray<int32>& Shares)
	{
		if (Shares.Num() != Harvesters)
		{
			return FString::Printf(TEXT("there are %d shares for %d harvesters"), Shares.Num(), Harvesters);
		}
		TSet<int32> Taken;
		for (int32 Harvester = 0; Harvester < Harvesters; ++Harvester)
		{
			const int32 Crystal = Shares[Harvester];
			if (Crystal == INDEX_NONE)
			{
				continue;
			}
			if (not Ground.Crystals.IsValidIndex(Crystal) || Taken.Contains(Crystal))
			{
				return FString::Printf(TEXT("harvester %d gets crystal %d, which is not there or taken already"), Harvester, Crystal);
			}
			if (Ground.GetDrive(Harvester, Crystal) >= RangeCm)
			{
				return FString::Printf(TEXT("harvester %d is sent %.0f cm away"), Harvester, Ground.GetDrive(Harvester, Crystal));
			}
			Taken.Add(Crystal);
		}
		return FString();
	}

	int32 CountWorking(const TArray<int32>& Shares)
	{
		int32 Working = 0;
		for (const int32 Crystal : Shares)
		{
			Working += Crystal == INDEX_NONE ? 0 : 1;
		}
		return Working;
	}

	void TestMostWork(FAutomationTestBase& Test, const FGround& Ground, const TCHAR* const What)
	{
		const TArray<int32> Shares = WorldBuilderCoopArrival::ShareCrystals(Ground.Crystals, Ground.Starts);
		const FString Problem = FindProblem(Ground, Shares);
		Test.TestTrue(FString::Printf(TEXT("%s: %s"), What, *Problem), Problem.IsEmpty());
		const int32 Most = CountMost(Ground, 0, 0u);
		const int32 Working = CountWorking(Shares);
		Test.TestTrue(FString::Printf(TEXT("%s: %d harvesters have a crystal, but %d could have one"), What, Working, Most), Working == Most);
	}

	/** @return The ground around two starts with three crystals: one that both can reach, and two that only the host can. */
	FGround MakeSharedCrystal()
	{
		FGround Ground(FVector2D(0.0, 0.0), FVector2D(20000.0, 0.0));
		Ground.Crystals = {FVector2D(9000.0, 0.0), FVector2D(0.0, 10000.0), FVector2D(0.0, -10500.0)};
		return Ground;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack5FewCrystalsTest, "RTS.WorldBuilder.Attack5.GuestGetsTheOnlyCrystalInReach",
	WorldBuilderAttack5CrystalsPrivate::Flags)

/** The nearest crystal of the host is the only one that the guest can reach. The host has two others. */
bool FWorldBuilderAttack5FewCrystalsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack5CrystalsPrivate;
	const FGround Ground = MakeSharedCrystal();
	TestEqual(TEXT("Three harvesters can work on this ground"), CountMost(Ground, 0, 0u), 3);
	TestMostWork(*this, Ground, TEXT("Three crystals"));
	const TArray<int32> Shares = WorldBuilderCoopArrival::ShareCrystals(Ground.Crystals, Ground.Starts);
	const bool bGuestWorks = Shares.Num() == Harvesters && (Shares[2] != INDEX_NONE || Shares[3] != INDEX_NONE);
	TestTrue(TEXT("The second player has a harvester that works; now both wait while the host could do without that crystal"), bGuestWorks);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack5FarCrystalTest, "RTS.WorldBuilder.Attack5.FarCrystalTakesNobodysPlace",
	WorldBuilderAttack5CrystalsPrivate::Flags)

/** A crystal that nobody can reach stands far away. It must not change who works near the bases. */
bool FWorldBuilderAttack5FarCrystalTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack5CrystalsPrivate;
	FGround Ground = MakeSharedCrystal();
	Ground.Crystals.Add(FVector2D(0.0, 100000.0));
	TestMostWork(*this, Ground, TEXT("Three crystals and one far away"));

	// Everybody has two of his own: here the far one never mattered.
	FGround Rich(FVector2D(0.0, 0.0), FVector2D(20000.0, 0.0));
	Rich.Crystals = {FVector2D(0.0, 100000.0), FVector2D(-3000.0, 0.0), FVector2D(0.0, 3000.0), FVector2D(23000.0, 0.0),
		FVector2D(20000.0, 3000.0)};
	TestMostWork(*this, Rich, TEXT("Two crystals for each player and one far away"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack5RandomCrystalsTest, "RTS.WorldBuilder.Attack5.CrystalsAgainstEveryPossibility",
	WorldBuilderAttack5CrystalsPrivate::Flags)

bool FWorldBuilderAttack5RandomCrystalsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack5CrystalsPrivate;
	constexpr int32 Grounds = 400;
	constexpr int32 MostCrystals = 7;
	constexpr double HalfSideCm = 22000.0;
	constexpr double NearStartCm = 9000.0;
	constexpr double ToleranceCm = 1.0;
	const FRandomStream Random(Seed);
	const auto MakePlace = [&Random](const double SideCm)
	{
		const double X = Random.FRandRange(-SideCm, SideCm);
		return FVector2D(X, Random.FRandRange(-SideCm, SideCm));
	};
	int32 Idle = 0;
	int32 Long = 0;
	int32 Full = 0;
	for (int32 Each = 0; Each < Grounds; ++Each)
	{
		const FVector2D Host = MakePlace(HalfSideCm);
		FGround Ground(Host, MakePlace(HalfSideCm));
		// On every other ground the crystals stand around the starts, as a mapmaker places them.
		const bool bIsNear = Each % 2 == 0;
		const int32 Crystals = Random.RandRange(0, MostCrystals);
		for (int32 Crystal = 0; Crystal < Crystals; ++Crystal)
		{
			const FVector2D Middle = Ground.Starts[Random.RandRange(0, 1)].Position;
			Ground.Crystals.Add(bIsNear ? Middle + MakePlace(NearStartCm) : MakePlace(HalfSideCm));
		}
		const TArray<int32> Shares = WorldBuilderCoopArrival::ShareCrystals(Ground.Crystals, Ground.Starts);
		const FString Problem = FindProblem(Ground, Shares);
		if (not Problem.IsEmpty())
		{
			AddError(FString::Printf(TEXT("Ground %d: %s"), Each, *Problem));
			return false;
		}
		const int32 Most = CountMost(Ground, 0, 0u);
		Idle += CountWorking(Shares) < Most ? 1 : 0;
		if (Most < Harvesters || CountWorking(Shares) < Harvesters)
		{
			continue;
		}
		++Full;
		double Longest = 0.0;
		for (int32 Harvester = 0; Harvester < Harvesters; ++Harvester)
		{
			Longest = FMath::Max(Longest, Ground.GetDrive(Harvester, Shares[Harvester]));
		}
		Long += Longest > FindShortestLongest(Ground, 0, 0u) + ToleranceCm ? 1 : 0;
	}
	AddInfo(FString::Printf(TEXT("All four harvesters work on %d of %d grounds"), Full, Grounds));
	TestTrue(TEXT("Some grounds have a crystal for everybody"), Full > 0);
	TestTrue(FString::Printf(TEXT("On %d of %d grounds a harvester waits although it could have a crystal"), Idle, Grounds), Idle == 0);
	TestTrue(FString::Printf(TEXT("On %d of %d grounds the longest drive could be shorter"), Long, Full), Long == 0);
	return true;
}

#endif
