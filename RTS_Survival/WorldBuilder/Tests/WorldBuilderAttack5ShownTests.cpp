// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on the list with which the host of a co-op match tells both PCs what the triggers show. No level and no net.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTrigger.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderShownActions.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerEffects.h"

namespace WorldBuilderAttack5ShownPrivate
{
	using EKind = EWorldBuilderStatementKind;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr bool bIsHostList = true;
	constexpr int32 MarkTrigger = 0;
	constexpr int32 UnmarkTrigger = 1;
	constexpr int32 FirstPoint = 11;
	constexpr int32 SecondPoint = 12;

	/** The minimap of one PC: the points of the map that have a mark, as WorldBuilderTriggerEffects::Show gives them out. */
	struct FMinimap
	{
		FWorldBuilderShownReader Reader;
		TSet<int32> Marked;

		void Read(const FWorldBuilderShownActions& Host)
		{
			Reader.Read(Host.GetAll(), bIsHostList, [this](const FWorldBuilderShownAction& Shown, bool)
			{
				if (Shown.Numbers.IsEmpty())
				{
					return;
				}
				// The last number is the key of the point.
				if (Shown.Trigger == MarkTrigger)
				{
					Marked.Add(Shown.Numbers.Last());
					return;
				}
				Marked.Remove(Shown.Numbers.Last());
			});
		}

		FString Describe() const
		{
			return FString::JoinBy(Marked.Array(), TEXT(", "), [](const int32 Point) { return FString::FromInt(Point); });
		}

		bool GetHasSame(const FMinimap& Other) const
		{
			return Marked.Num() == Other.Marked.Num() && Marked.Includes(Other.Marked);
		}
	};

	/** The way a text goes over the net: its length, then one byte for each letter, or two when one of them is no plain letter. */
	int32 CountBytes(const FString& Text)
	{
		const int32 Letters = Text.Len() + 1;
		return static_cast<int32>(sizeof(int32)) + (FCString::IsPureAnsi(*Text) ? Letters : Letters * 2);
	}

	/** @return Less than what the whole list takes, which is what somebody who comes back gets at once. */
	int32 CountBytes(const TArray<FWorldBuilderShownAction>& List)
	{
		constexpr int32 PlainNumbers = 3;
		int32 Bytes = 0;
		for (const FWorldBuilderShownAction& Shown : List)
		{
			Bytes += (PlainNumbers + Shown.Numbers.Num() + Shown.Results.Num()) * static_cast<int32>(sizeof(int32));
			for (const FString& Word : Shown.Words)
			{
				Bytes += CountBytes(Word);
			}
		}
		return Bytes;
	}

	/** @return A list as full as it gets of messages that each name this many texts of the longest kind. */
	FWorldBuilderShownActions MakeFullList(const int32 Names, const TCHAR Letter)
	{
		constexpr double Seconds = 1.0;
		constexpr bool bStays = false;
		TArray<FString> Words;
		Words.Init(FString::ChrN(WorldBuilderVariableLimits::MaxTextLength, Letter), Names);
		FWorldBuilderShownActions Host;
		for (int32 Message = 0; Message < FWorldBuilderShownActions::MaxPassing; ++Message)
		{
			Host.Add(MarkTrigger, Message, bStays, Seconds, {}, Words);
		}
		return Host;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack5MovedMarkTest, "RTS.WorldBuilder.Attack5.LateGuestSeesEveryMark",
	WorldBuilderAttack5ShownPrivate::Flags)

/** One line marks the point in a variable. It runs twice, with another point in the variable: both points are marked then. */
bool FWorldBuilderAttack5MovedMarkTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack5ShownPrivate;
	const bool bStays = WorldBuilderTriggerEffects::GetStaysVisible(EKind::MarkPlace);
	FWorldBuilderShownActions Host;
	FMinimap Present;
	Present.Read(Host);
	Host.Add(MarkTrigger, 0, bStays, 1.0, {1000, 0, FirstPoint});
	Present.Read(Host);
	Host.Add(MarkTrigger, 0, bStays, 2.0, {5000, 0, SecondPoint});
	Present.Read(Host);
	TestEqual(TEXT("Who is there all the time sees both marks"), Present.Marked.Num(), 2);
	FMinimap Late;
	Late.Read(Host);
	TestTrue(FString::Printf(TEXT("Who comes back sees marks at the points [%s], but the other player at [%s]"), *Late.Describe(),
	                         *Present.Describe()), Late.GetHasSame(Present));

	// Both in one look: nobody was fast enough to read the first.
	FWorldBuilderShownActions Fast;
	FMinimap Both;
	Both.Read(Fast);
	Fast.Add(MarkTrigger, 0, bStays, 3.0, {1000, 0, FirstPoint});
	Fast.Add(MarkTrigger, 0, bStays, 3.0, {5000, 0, SecondPoint});
	Both.Read(Fast);
	TestTrue(FString::Printf(TEXT("A line that marks two points in one moment, as a loop does, gives marks at [%s] in co-op; alone it gives two"),
	                         *Both.Describe()), Both.Marked.Num() == 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack5TakenMarkTest, "RTS.WorldBuilder.Attack5.LateGuestSeesNoOldMark",
	WorldBuilderAttack5ShownPrivate::Flags)

/** Two lines mark two points; one other line takes them away, one after the other, through a variable. */
bool FWorldBuilderAttack5TakenMarkTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack5ShownPrivate;
	const bool bMarkStays = WorldBuilderTriggerEffects::GetStaysVisible(EKind::MarkPlace);
	const bool bUnmarkStays = WorldBuilderTriggerEffects::GetStaysVisible(EKind::UnmarkPlace);
	FWorldBuilderShownActions Host;
	FMinimap Present;
	Present.Read(Host);
	Host.Add(MarkTrigger, 0, bMarkStays, 1.0, {1000, 0, FirstPoint});
	Host.Add(MarkTrigger, 1, bMarkStays, 1.0, {5000, 0, SecondPoint});
	Present.Read(Host);
	Host.Add(UnmarkTrigger, 0, bUnmarkStays, 2.0, {1000, 0, FirstPoint});
	Present.Read(Host);
	Host.Add(UnmarkTrigger, 0, bUnmarkStays, 3.0, {5000, 0, SecondPoint});
	Present.Read(Host);
	TestEqual(TEXT("Marks that are left for who is there all the time"), Present.Marked.Num(), 0);
	FMinimap Late;
	Late.Read(Host);
	TestTrue(FString::Printf(TEXT("Who comes back still sees marks at [%s], which were taken away"), *Late.Describe()), Late.Marked.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack5BarrageTest, "RTS.WorldBuilder.Attack5.MessageInABarrage",
	WorldBuilderAttack5ShownPrivate::Flags)

/** "Warn the players, then an explosion at each of 64 units": the explosions are no text, so they should not cost the players a text. */
bool FWorldBuilderAttack5BarrageTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack5ShownPrivate;
	constexpr double Seconds = 1.0;
	constexpr int32 MessageTrigger = 7;
	const auto GetIsHeard = [](const int32 Explosions)
	{
		FWorldBuilderShownActions Host;
		FWorldBuilderShownReader Reader;
		const auto Ignore = [](const FWorldBuilderShownAction&, bool) {};
		Reader.Read(Host.GetAll(), bIsHostList, Ignore);
		Host.Add(MessageTrigger, 0, WorldBuilderTriggerEffects::GetStaysVisible(EKind::ShowMessage), Seconds);
		for (int32 Explosion = 0; Explosion < Explosions; ++Explosion)
		{
			Host.Add(MarkTrigger, 0, WorldBuilderTriggerEffects::GetStaysVisible(EKind::ShowExplosion), Seconds, {Explosion, 0});
		}
		bool bIsHeard = false;
		Reader.Read(Host.GetAll(), bIsHostList, [&bIsHeard](const FWorldBuilderShownAction& Shown, bool)
		{
			bIsHeard |= Shown.Trigger == MessageTrigger;
		});
		return bIsHeard;
	};
	TestTrue(TEXT("Both players get a message with 63 explosions after it"), GetIsHeard(FWorldBuilderShownActions::MaxPassing - 1));
	TestTrue(TEXT("Both players get a message with 64 explosions after it; now nobody ever sees it, not even the host"),
	         GetIsHeard(FWorldBuilderShownActions::MaxPassing));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack5NetSizeTest, "RTS.WorldBuilder.Attack5.FullListFitsInOneNetMessage",
	WorldBuilderAttack5ShownPrivate::Flags)

/** The engine does not send a larger change of one actor (net.MaxConstructedPartialBunchSizeBytes): the guest would get nothing more. */
bool FWorldBuilderAttack5NetSizeTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack5ShownPrivate;
	constexpr int32 MostBytes = 64 * 1024;
	constexpr int32 FewNames = 3;
	constexpr int32 ManyNames = 10;
	constexpr TCHAR PlainLetter = TEXT('a');
	constexpr TCHAR CyrillicLetter = static_cast<TCHAR>(0x0416);
	FString Text;
	for (int32 Name = 1; Name <= ManyNames; ++Name)
	{
		Text += WorldBuilderVariableTexts::MakeMark(Name);
	}
	TestTrue(FString::Printf(TEXT("A message has room for %d variables: %d of %d letters"), ManyNames, Text.Len(),
	                         WorldBuilderTriggerLimits::MaxMessageLength), Text.Len() <= WorldBuilderTriggerLimits::MaxMessageLength);
	const int32 Usual = CountBytes(MakeFullList(FewNames, PlainLetter).GetAll());
	TestTrue(FString::Printf(TEXT("A full list of messages with %d names takes %d bytes of %d"), FewNames, Usual, MostBytes), Usual < MostBytes);
	const int32 Large = CountBytes(MakeFullList(ManyNames, CyrillicLetter).GetAll());
	TestTrue(FString::Printf(TEXT("A full list of messages with %d long Cyrillic names takes %d bytes, but the engine sends at most %d"),
	                         ManyNames, Large, MostBytes), Large < MostBytes);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack5EndTextTest, "RTS.WorldBuilder.Attack5.FilledEndTextFits",
	WorldBuilderAttack5ShownPrivate::Flags)

/** The editor stops at 120 letters because the end screen has room for two lines; a text in a variable comes on top of that. */
bool FWorldBuilderAttack5EndTextTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack5ShownPrivate;
	constexpr int32 VariableId = 1;
	const FString Mark = WorldBuilderVariableTexts::MakeMark(VariableId);
	FWorldBuilderStatement EndText = WorldBuilderStatements::Make(EKind::SetEndText);
	EndText.Text = FString::ChrN(WorldBuilderTriggerLimits::MaxEndTextLength - Mark.Len(), TEXT('a')) + Mark;
	FWorldBuilderStatement Kept = EndText;
	WorldBuilderStatements::KeepWithinLimits(Kept);
	TestTrue(TEXT("The editor and a file allow this text"), Kept.Text.Len() == EndText.Text.Len());
	FWorldBuilderShownAction Shown;
	Shown.Words = {FString::ChrN(WorldBuilderVariableLimits::MaxTextLength, TEXT('b'))};
	const FWorldBuilderStatement Filled = WorldBuilderTriggerEffects::Fill(EndText, Shown);
	TestTrue(TEXT("The words are in the text, as far as they fit"), Filled.Text.Contains(TEXT("b")));
	TestTrue(FString::Printf(TEXT("The end screen gets %d letters, but has room for %d"), Filled.Text.Len(),
	                         WorldBuilderTriggerLimits::MaxEndTextLength), Filled.Text.Len() <= WorldBuilderTriggerLimits::MaxEndTextLength);
	return true;
}

#endif
