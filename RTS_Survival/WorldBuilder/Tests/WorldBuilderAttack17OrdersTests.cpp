// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on orders that wait for units which are still on their way: several orders for the same units, given at different moments.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderWaitingAttack.h"

namespace WorldBuilderAttack17OrdersPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 17170;
	constexpr double LookSeconds = 0.5;

	/** A force whose units land one after the other and then load, and orders that a trigger gives them meanwhile. */
	struct FArrival
	{
		static constexpr int32 MostUnits = 6;
		static constexpr int32 MostOrders = 4;

		// In looks, for each unit; they never land before the one in front of them.
		TArray<int32> Lands;
		TArray<int32> IsLoaded;
		// In looks, for each order, the first one first.
		TArray<int32> Given;
		// For each unit the orders that it got, in the order in which it got them.
		TArray<TArray<int32>> Got;

		explicit FArrival(const FRandomStream& Random)
		{
			constexpr int32 MostLooksBetween = 5;
			constexpr int32 MostLooksToLoad = 8;
			int32 Landing = Random.RandRange(0, MostLooksBetween);
			const int32 Units = Random.RandRange(1, MostUnits);
			for (int32 Unit = 0; Unit < Units; ++Unit)
			{
				Lands.Add(Landing);
				IsLoaded.Add(Landing + Random.RandRange(0, MostLooksToLoad));
				Landing += Random.RandRange(0, MostLooksBetween);
			}
			int32 Look = 0;
			const int32 Orders = Random.RandRange(2, MostOrders);
			for (int32 Order = 0; Order < Orders; ++Order)
			{
				Given.Add(Look);
				Look += Random.RandRange(0, MostLooksBetween);
			}
			Got.SetNum(Units);
		}

		TArray<bool> LookAt(const int32 Look) const
		{
			TArray<bool> IsReady;
			for (int32 Unit = 0; Unit < Lands.Num() && Lands[Unit] <= Look; ++Unit)
			{
				IsReady.Add(IsLoaded[Unit] <= Look);
			}
			return IsReady;
		}

		/** One look of the match at all orders that are still waiting, in the order in which they were given. */
		void Advance(TArray<FWorldBuilderWaitingAttack>& Waiting, const int32 Look)
		{
			for (int32 Order = 0; Order < Waiting.Num(); ++Order)
			{
				const bool bIsWaiting = Given[Order] <= Look && not Waiting[Order].GetIsOver();
				for (const int32 Unit : bIsWaiting ? Waiting[Order].Look(LookAt(Look), Look * LookSeconds) : TArray<int32>())
				{
					Got[Unit].Add(Order);
				}
			}
		}

		/** @return The first unit that did not get every order once and in their order, or INDEX_NONE. */
		int32 FindWrong() const
		{
			TArray<int32> Wanted;
			for (int32 Order = 0; Order < Given.Num(); ++Order)
			{
				Wanted.Add(Order);
			}
			return Got.IndexOfByPredicate([&Wanted](const TArray<int32>& Orders) { return Orders != Wanted; });
		}

		FString Describe(const int32 Unit) const
		{
			const auto Join = [](const TArray<int32>& Numbers)
			{
				return FString::JoinBy(Numbers, TEXT(","), [](const int32 Number) { return FString::FromInt(Number); });
			};
			return FString::Printf(TEXT("orders given at looks %s; unit %d of %d lands at look %d and is loaded at %d; it got the orders %s"),
			                       *Join(Given), Unit, Lands.Num(), Lands[Unit], IsLoaded[Unit], *Join(Got[Unit]));
		}
	};
}

// "Send force A. Order it to attack the bridge. Wait 2 s. Then, after that, patrol to the village. Then dig in." The units come one by one
// and load meanwhile. A later order that overtakes an earlier one ends it: the first order throws away what the unit has already.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack17OrderRowTest, "RTS.WorldBuilder.Attack17.OrdersNeverOvertake",
	WorldBuilderAttack17OrdersPrivate::Flags)

bool FWorldBuilderAttack17OrderRowTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack17OrdersPrivate;
	constexpr int32 Arrivals = 1500;
	constexpr int32 Looks = 120;
	const FRandomStream Random(Seed);
	for (int32 Each = 0; Each < Arrivals; ++Each)
	{
		FArrival Arrival(Random);
		TArray<FWorldBuilderWaitingAttack> Waiting;
		for (int32 Order = 0; Order < Arrival.Given.Num(); ++Order)
		{
			Waiting.Emplace(FWorldBuilderSentUnits(), FWorldBuilderGivenOrder());
		}
		for (int32 Look = 0; Look < Looks; ++Look)
		{
			Arrival.Advance(Waiting, Look);
		}
		const int32 Wrong = Arrival.FindWrong();
		if (Wrong != INDEX_NONE)
		{
			AddError(FString::Printf(TEXT("Seed %d, arrival %d: a unit has to get every order once, in the order in which they were given, but: %s"),
			                         Seed, Each, *Arrival.Describe(Wrong)));
			return false;
		}
	}
	return true;
}

#endif
