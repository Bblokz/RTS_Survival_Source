// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on what the people see and hear of the triggers, and on orders that wait for their units. No level.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderFilms.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderShownActions.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerLog.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderWaitingAttack.h"

namespace WorldBuilderAttack3ShownPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 1945;
	constexpr int32 MarkTrigger = 0;
	constexpr int32 MessageTrigger = 1;
	constexpr int32 MarkedPlaces = 12;
	constexpr double LookSeconds = 0.5;

	/** One PC of a co-op match, with what it has on its minimap. */
	struct FScreen
	{
		FWorldBuilderShownReader Reader;
		// By place: the action that came last, which put a mark there or took it away.
		TArray<int32> Marks;
		TArray<int32> Messages;
		int32 LastSerial = 0;
		bool bIsInOrder = true;

		FScreen()
		{
			Marks.Init(INDEX_NONE, MarkedPlaces);
		}

		void Read(const FWorldBuilderShownActions& Host)
		{
			constexpr bool bIsFromHost = true;
			Reader.Read(Host.GetAll(), bIsFromHost, [this](const FWorldBuilderShownAction& Shown, const bool bIsOld)
			{
				bIsInOrder &= Shown.Serial > LastSerial;
				LastSerial = Shown.Serial;
				if (Shown.Trigger == MarkTrigger)
				{
					Marks[Shown.Action / 2] = Shown.Action;
				}
				else if (not bIsOld)
				{
					Messages.Add(Shown.Action);
				}
			});
		}
	};

	/** The host of the match. */
	struct FHost
	{
		FWorldBuilderShownActions Shown;
		TArray<int32> Marks;
		// Since the person who is there from the start has read the list.
		TArray<int32> Unread;
		int32 LastMessage = 0;
		double Seconds = 0.0;

		FHost()
		{
			Marks.Init(INDEX_NONE, MarkedPlaces);
		}

		void DoSomething(const FRandomStream& Random)
		{
			constexpr bool bStays = true;
			if (Random.RandRange(0, 1) == 0)
			{
				const int32 Action = Random.RandRange(0, MarkedPlaces * 2 - 1);
				Marks[Action / 2] = Action;
				Shown.Add(MarkTrigger, Action, bStays, Seconds);
				return;
			}
			++LastMessage;
			Unread.Add(LastMessage);
			Shown.Add(MessageTrigger, LastMessage, not bStays, Seconds);
		}
	};

	/** The screen of one player, as FWorldBuilderFilms uses its clock. */
	struct FFilmScreen
	{
		FWorldBuilderFilmClock Clock;
		int32 Queued = 0;
		bool bIsPlaying = false;
		double EndSeconds = 0.0;
		double FreeSince = -100.0;
		int32 InARow = 0;
		int32 MostInARow = 0;
		int32 Played = 0;

		void Advance(const double Seconds, const float NextLength)
		{
			constexpr double RestSeconds = 5.0;
			if (bIsPlaying && Seconds >= EndSeconds)
			{
				bIsPlaying = false;
				--Queued;
				FreeSince = Seconds;
				Clock.End(Seconds, Queued == 0);
			}
			if (bIsPlaying || Queued == 0)
			{
				return;
			}
			InARow = Seconds - FreeSince >= RestSeconds ? 1 : InARow + 1;
			MostInARow = FMath::Max(MostInARow, InARow);
			bIsPlaying = true;
			++Played;
			EndSeconds = Seconds + NextLength;
			Clock.Begin(Seconds, NextLength);
		}
	};

	const FWorldBuilderTriggerLogLine* FindLine(const FWorldBuilderTriggerLog& Log, const EWorldBuilderTriggerLogKind Kind,
	                                            const int32 Trigger, const int32 Statement, const float Seconds)
	{
		return Log.GetLines().FindByPredicate([=](const FWorldBuilderTriggerLogLine& Line)
		{
			return Line.Kind == Kind && Line.Trigger == Trigger && Line.Statement == Statement && Line.LastSeconds == Seconds;
		});
	}

	/** @return What is wrong with the list as a whole, or nothing. */
	FString FindProblem(const FWorldBuilderTriggerLog& Log)
	{
		const TArray<FWorldBuilderTriggerLogLine>& Lines = Log.GetLines();
		for (int32 Index = 0; Index < Lines.Num(); ++Index)
		{
			if (Lines[Index].LastSeconds < Lines[Index].Seconds || Lines[Index].Times < 1)
			{
				return FString::Printf(TEXT("line %d happened %d times from %.1f to %.1f"), Index, Lines[Index].Times, Lines[Index].Seconds,
				                       Lines[Index].LastSeconds);
			}
			if (Index > 0 && Lines[Index].Seconds < Lines[Index - 1].Seconds)
			{
				return FString::Printf(TEXT("line %d is older than the one before it"), Index);
			}
		}
		return FString();
	}

	/** The units of one arrival: when each lands, and how likely it is ready at a look after that. */
	struct FArrival
	{
		TArray<int32> LandsAtLook;
		TArray<int32> ReadyLooks;
		TArray<int32> Orders;

		explicit FArrival(const FRandomStream& Random)
		{
			constexpr int32 MostUnits = 8;
			constexpr int32 MostLooks = 50;
			int32 Look = Random.RandRange(0, 5);
			const int32 Units = Random.RandRange(1, MostUnits);
			for (int32 Unit = 0; Unit < Units; ++Unit)
			{
				LandsAtLook.Add(Look);
				Look += Random.RandRange(0, MostLooks / MostUnits);
			}
			ReadyLooks.SetNumZeroed(Units);
			Orders.SetNumZeroed(Units);
		}

		TArray<bool> LookAt(const int32 Look, const FRandomStream& Random)
		{
			TArray<bool> IsReady;
			for (int32 Unit = 0; Unit < LandsAtLook.Num() && LandsAtLook[Unit] <= Look; ++Unit)
			{
				IsReady.Add(Random.RandRange(0, 3) > 0);
				ReadyLooks[Unit] += IsReady[Unit] ? 1 : 0;
			}
			return IsReady;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack3ScreensTest, "RTS.WorldBuilder.Attack3.BothScreensSayTheSame",
	WorldBuilderAttack3ShownPrivate::Flags)

bool FWorldBuilderAttack3ScreensTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack3ShownPrivate;
	constexpr int32 Looks = 3000;
	constexpr int32 LooksPerLateComer = 50;
	constexpr int32 LooksPerBurst = 97;
	const FRandomStream Random(Seed);
	FHost Host;
	FScreen Present;
	Present.Read(Host.Shown);
	for (int32 Look = 0; Look < Looks; ++Look)
	{
		Host.Seconds += LookSeconds;
		const int32 Actions = Look % LooksPerBurst == 0 ? FWorldBuilderShownActions::MaxPassing : Random.RandRange(0, 4);
		for (int32 Action = 0; Action < Actions; ++Action)
		{
			Host.DoSomething(Random);
		}
		Host.Shown.ForgetOld(Host.Seconds);
		// The list comes over the net, so not at every look.
		if (Random.RandRange(0, 2) == 0)
		{
			continue;
		}
		Present.Messages.Reset();
		Present.Read(Host.Shown);
		const bool bCanTell = Host.Unread.Num() <= FWorldBuilderShownActions::MaxPassing;
		const bool bHasAll = not bCanTell || Present.Messages == Host.Unread;
		if (not bHasAll || not Present.bIsInOrder || Present.Marks != Host.Marks)
		{
			AddError(FString::Printf(TEXT("Look %d: the second player got %d of %d new messages, in order: %d, and the same marks as the host: %d"),
			                         Look, Present.Messages.Num(), Host.Unread.Num(), Present.bIsInOrder, Present.Marks == Host.Marks));
			return false;
		}
		Host.Unread.Reset();
		if (Look % LooksPerLateComer != 0)
		{
			continue;
		}
		FScreen Late;
		Late.Read(Host.Shown);
		if (Late.Marks != Host.Marks || not Late.Messages.IsEmpty())
		{
			AddError(FString::Printf(TEXT("Look %d: who comes back late has other marks than the host, or got %d old messages"), Look,
			                         Late.Messages.Num()));
			return false;
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack3LogTest, "RTS.WorldBuilder.Attack3.LastMatchAfterHours",
	WorldBuilderAttack3ShownPrivate::Flags)

bool FWorldBuilderAttack3LogTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack3ShownPrivate;
	using ELogKind = EWorldBuilderTriggerLogKind;
	constexpr int32 Entries = 20000;
	constexpr int32 Triggers = 60;
	const TArray<ELogKind> Kinds = {ELogKind::Ran, ELogKind::Held, ELogKind::Skipped};
	const TSharedRef<FWorldBuilderDocument> Map =
		FWorldBuilderDocument::MakeNew(TEXT("Attack"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
	FWorldBuilderTriggerLog Log(Map, INDEX_NONE);
	const FRandomStream Random(Seed);
	int32 News = 0;
	for (int32 Entry = 0; Entry < Entries; ++Entry)
	{
		const float Seconds = static_cast<float>(Entry) * 0.5f;
		const ELogKind Kind = Kinds[Random.RandRange(0, Kinds.Num() - 1)];
		const int32 Trigger = Random.RandRange(0, Triggers - 1);
		const int32 Statement = Random.RandRange(0, 2);
		News += Log.Add(Kind, Trigger, Seconds, Statement) ? 1 : 0;
		if (not FindLine(Log, Kind, Trigger, Statement, Seconds))
		{
			AddError(FString::Printf(TEXT("Entry %d: what trigger %d did at %.1f s is not in \"Last match\""), Entry, Trigger, Seconds));
			return false;
		}
	}
	TestTrue(FString::Printf(TEXT("The log has %d lines, at most %d"), Log.GetLines().Num(), FWorldBuilderTriggerLog::MaxLines),
	         Log.GetLines().Num() <= FWorldBuilderTriggerLog::MaxLines);
	TestEqual(TEXT("Lines that are there and lines that had no room, against lines that were new"),
	          Log.GetLines().Num() + Log.GetDropped(), News);
	TestEqual(TEXT("The order and the times of the lines"), FindProblem(Log), FString());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack3FilmTest, "RTS.WorldBuilder.Attack3.FilmsLeaveTheScreen",
	WorldBuilderAttack3ShownPrivate::Flags)

bool FWorldBuilderAttack3FilmTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack3ShownPrivate;
	constexpr int32 Matches = 60;
	constexpr int32 Looks = 2000;
	constexpr int32 MostFilms = 4;
	constexpr double RestSeconds = 5.0;
	const FRandomStream Random(Seed);
	for (int32 Match = 0; Match < Matches; ++Match)
	{
		FFilmScreen Screen;
		// From a trigger that asks at every look to one that asks now and then.
		const int32 AsksOneIn = 1 + Match % 20;
		double Seconds = Random.FRandRange(0.0, 10.0);
		for (int32 Look = 0; Look < Looks; ++Look)
		{
			Seconds += LookSeconds;
			const bool bAsks = Random.RandRange(1, AsksOneIn) == 1;
			const bool bHasRested = Screen.Queued == 0 && Seconds - Screen.FreeSince >= RestSeconds;
			const bool bGets = bAsks && Screen.Clock.TryAsk(Seconds);
			if (bAsks && bHasRested && not bGets)
			{
				AddError(FString::Printf(TEXT("Match %d: the screen was free for %.1f s, and a film was refused"), Match,
				                         Seconds - Screen.FreeSince));
				return false;
			}
			Screen.Queued += bGets ? 1 : 0;
			Screen.Advance(Seconds, static_cast<float>(Random.FRandRange(0.5, 8.0)));
		}
		if (Screen.MostInARow > MostFilms || Screen.Played < MostFilms)
		{
			AddError(FString::Printf(TEXT("Match %d: %d films in a row without 5 seconds for the player (at most %d); %d films in all"), Match,
			                         Screen.MostInARow, MostFilms, Screen.Played));
			return false;
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack3WaitingOrderTest, "RTS.WorldBuilder.Attack3.OrderReachesEveryUnitOnce",
	WorldBuilderAttack3ShownPrivate::Flags)

bool FWorldBuilderAttack3WaitingOrderTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack3ShownPrivate;
	constexpr int32 Arrivals = 400;
	constexpr int32 MostLooks = 200;
	const FRandomStream Random(Seed);
	for (int32 Each = 0; Each < Arrivals; ++Each)
	{
		FArrival Arrival(Random);
		FWorldBuilderWaitingAttack Order{FWorldBuilderSentUnits(), FWorldBuilderGivenOrder()};
		int32 LastLook = 0;
		for (int32 Look = 0; Look < MostLooks && not Order.GetIsOver(); ++Look)
		{
			LastLook = Look;
			for (const int32 Unit : Order.Look(Arrival.LookAt(Look, Random), Look * LookSeconds))
			{
				++Arrival.Orders[Unit];
				const bool bIsEarly = not Order.GetIsOver() && Arrival.ReadyLooks[Unit] < FWorldBuilderWaitingAttack::LooksUntilOrder;
				if (bIsEarly)
				{
					AddError(FString::Printf(TEXT("Arrival %d: unit %d got its order after %d looks at which it was ready"), Each, Unit,
					                         Arrival.ReadyLooks[Unit]));
					return false;
				}
			}
		}
		for (int32 Unit = 0; Unit < Arrival.Orders.Num(); ++Unit)
		{
			const int32 Wanted = Arrival.LandsAtLook[Unit] <= LastLook ? 1 : 0;
			if (Arrival.Orders[Unit] != Wanted)
			{
				AddError(FString::Printf(TEXT("Arrival %d: unit %d landed at look %d of %d and got the order %d times"), Each, Unit,
				                         Arrival.LandsAtLook[Unit], LastLook, Arrival.Orders[Unit]));
				return false;
			}
		}
	}
	return true;
}

#endif
