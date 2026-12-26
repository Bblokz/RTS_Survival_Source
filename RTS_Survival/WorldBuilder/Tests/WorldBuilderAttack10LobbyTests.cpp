// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on the co-op lobby with a map of the world builder: what the host can choose, and what goes over the wire. No level, no files.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "RTS_Survival/Game/Net/Lobby/RTSCoopMatchSetup.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderNetSkirmish.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTextCut.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "Serialization/StructuredArchive.h"

namespace WorldBuilderAttack10LobbyPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 HostPlayer = 1;
	constexpr int32 GuestPlayer = 2;
	constexpr int32 ThirdPlayer = FRTSCoopSkirmish::FirstAI;
	constexpr int32 FourthPlayer = ThirdPlayer + 1;
	constexpr int32 TwoStarts = 2;
	constexpr int32 ThreeStarts = 3;
	constexpr int32 FourStarts = 4;
	constexpr int32 DigestLetters = 64;

	/** @return A lobby with both people in it, in which the host has just chosen a skirmish map with so many starts. */
	FRTSLobbyView MakeLobby(const int32 StartCount)
	{
		FRTSLobbyView View;
		View.Lobby = FGuid(1, 2, 3, 4);
		View.Occupy(RTSLobby::Host, TEXT("Anna"));
		View.Occupy(RTSLobby::Guest, TEXT("Ben"));
		FRTSCoopShared& Shared = View.Setup.Shared;
		Shared.Map = ERTSCoopMap::Custom;
		Shared.Custom.Id = FGuid(5, 6, 7, 8);
		Shared.Custom.Digest = FString::ChrN(DigestLetters, TEXT('a'));
		Shared.Custom.Name = TEXT("River crossing");
		Shared.Custom.StartCount = static_cast<uint8>(StartCount);
		Shared.Custom.bIsSkirmish = true;
		Shared.Skirmish = FRTSCoopSkirmish::MakeFor(StartCount);
		return View;
	}

	/** Lets the host change the skirmish, as the buttons of the lobby do. @return The refusal, empty when it is accepted. */
	FString ChangeSkirmish(FRTSLobbyView& View, const FRTSCoopSkirmish& Skirmish)
	{
		FRTSLobbyRequest Request = View.Request(RTSLobby::Host, ERTSLobbyAction::EditShared);
		Request.Shared.Skirmish = Skirmish;
		return View.Apply(RTSLobby::Host, Request);
	}

	TArray<uint8> Send(const FRTSLobbyView& View)
	{
		FRTSLobbyView Copy = View;
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		bool bIsGood = false;
		Copy.NetSerialize(Writer, nullptr, bIsGood);
		return Bytes;
	}

	bool TryReceive(const TArray<uint8>& Bytes, FRTSLobbyView& OutView)
	{
		FMemoryReader Reader(Bytes);
		bool bIsGood = false;
		OutView.NetSerialize(Reader, nullptr, bIsGood);
		return bIsGood;
	}

	/** @return The numbers of the signs that no name should have, or nothing. */
	FString ListOddSigns(const FString& Text)
	{
		constexpr TCHAR FirstLetter = 0x20;
		FString Odd;
		for (const TCHAR Sign : Text)
		{
			if (Sign < FirstLetter || WorldBuilderTextCut::GetTurnsText(Sign))
			{
				Odd += FString::Printf(TEXT("%04x "), static_cast<uint32>(Sign));
			}
		}
		return Odd;
	}

	FString Describe(const FRTSCoopSkirmish& Skirmish)
	{
		FString Text;
		for (int32 Player = HostPlayer; Player <= FourthPlayer; ++Player)
		{
			const FRTSCoopSkirmishPlayer& Entry = Skirmish.At(Player);
			Text += Entry.bPlays ? FString::Printf(TEXT("[%d: team %d start %d colour %d] "), Player, Entry.Team, Entry.Start, Entry.Palette)
			                     : FString::Printf(TEXT("[%d: nobody] "), Player);
		}
		return Text;
	}

	// ------------------------------------------------------------------------------------------- A host who clicks

	/** What one click did to a copy of the skirmish. */
	struct FClick
	{
		FRTSCoopSkirmish Skirmish;
		FString Name;
	};

	/** Does what one of the settings of a card does, for a player whose card the lobby shows and lets the host change. */
	FClick Click(const FRandomStream& Random, const FRTSLobbyView& View)
	{
		const int32 StartCount = View.Setup.Shared.Custom.StartCount;
		FClick Result{View.Setup.Shared.Skirmish, FString()};
		FRTSCoopSkirmish& Skirmish = Result.Skirmish;
		const int32 Player = Random.RandRange(HostPlayer, StartCount);
		const bool bIsAI = Player >= ThirdPlayer;
		if (bIsAI && not Skirmish.At(Player).bPlays)
		{
			if (Player == ThirdPlayer || Skirmish.At(ThirdPlayer).bPlays)
			{
				Skirmish.AddAI(Player, ESkirmishAIFaction::Random, View.Setup.FreeColour());
				Result.Name = FString::Printf(TEXT("player %d becomes an AI"), Player);
			}
			return Result;
		}
		constexpr int32 KindsOfPeople = 2;
		constexpr int32 KindsOfAI = 4;
		const int32 Kind = Random.RandRange(0, (bIsAI ? KindsOfAI : KindsOfPeople) - 1);
		const uint8 Team = static_cast<uint8>(Random.RandRange(1, RTSPlayers::MaxPlayers));
		const uint8 Start = static_cast<uint8>(Random.RandRange(0, StartCount - 1));
		const uint8 Colour = static_cast<uint8>(Random.RandRange(0, RTSLobby::LastColour));
		switch (Kind)
		{
		case 0:
			Skirmish.SetTeam(Player, Team);
			Result.Name = FString::Printf(TEXT("team %d for player %d"), Team, Player);
			return Result;
		case 1:
			Skirmish.SetStart(Player, Start);
			Result.Name = FString::Printf(TEXT("start %d for player %d"), Start + 1, Player);
			return Result;
		case 2:
			Skirmish.SetPalette(Player, Colour);
			Result.Name = FString::Printf(TEXT("colour %d for player %d"), Colour, Player);
			return Result;
		default:
			Skirmish.RemoveAI(Player);
			Result.Name = FString::Printf(TEXT("no AI for player %d"), Player);
			return Result;
		}
	}

	/** The rules that the docs give the host: somebody to fight, a start for everybody and a colour for everybody. */
	bool GetIsAllowed(const FRTSCoopMatchSetup& Setup, const FRTSCoopSkirmish& Skirmish)
	{
		TSet<int32> Teams;
		TSet<int32> Starts;
		TSet<int32> Colours;
		int32 Players = 0;
		for (int32 Player = HostPlayer; Player <= FourthPlayer; ++Player)
		{
			const FRTSCoopSkirmishPlayer& Entry = Skirmish.At(Player);
			if (not Entry.bPlays)
			{
				continue;
			}
			++Players;
			Teams.Add(Entry.Team);
			Starts.Add(Entry.Start);
			Colours.Add(Player < ThirdPlayer ? Setup.Row(static_cast<uint8>(Player)).Choices.Palette : Entry.Palette);
		}
		return Teams.Num() > 1 && Starts.Num() == Players && Colours.Num() == Players;
	}

	/** Plays one host for a while. @return What went wrong, or nothing. */
	FString ClickAround(const int32 Seed)
	{
		constexpr int32 Clicks = 200;
		const FRandomStream Random(Seed);
		FRTSLobbyView View = MakeLobby(Random.RandRange(TwoStarts, FourStarts));
		for (int32 Index = 0; Index < Clicks; ++Index)
		{
			const FRTSCoopSkirmish Before = View.Setup.Shared.Skirmish;
			const FClick Next = Click(Random, View);
			const bool bIsAllowed = GetIsAllowed(View.Setup, Next.Skirmish);
			const FString Refusal = ChangeSkirmish(View, Next.Skirmish);
			const FString Story = FString::Printf(TEXT("%s, then %s: \"%s\""), *Describe(Before), *Next.Name, *Refusal);
			if (Refusal.IsEmpty() != bIsAllowed)
			{
				return Story + (bIsAllowed ? TEXT(" is refused") : TEXT(" is accepted"));
			}
			if (not (View.Setup.Shared.Skirmish == (bIsAllowed ? Next.Skirmish : Before)))
			{
				return Story + TEXT(" leaves something else in the lobby");
			}
			FRTSLobbyView Received;
			if (not TryReceive(Send(View), Received) || not (Received == View))
			{
				return Story + TEXT(" does not reach the guest");
			}
		}
		return FString();
	}

	// ------------------------------------------------------------------------------------------------- Both PCs

	/** @return The setup as the guest gets it when the match starts: only what the engine sends of a struct. */
	FRTSCoopMatchSetup SendSetup(FRTSCoopMatchSetup Setup)
	{
		constexpr bool bLoadsObjects = false;
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		FObjectAndNameAsStringProxyArchive Out(Writer, bLoadsObjects);
		FRTSCoopMatchSetup::StaticStruct()->SerializeBin(Out, &Setup);
		FRTSCoopMatchSetup Received;
		FMemoryReader Reader(Bytes);
		FObjectAndNameAsStringProxyArchive In(Reader, bLoadsObjects);
		FRTSCoopMatchSetup::StaticStruct()->SerializeBin(In, &Received);
		return Received;
	}

	FString Describe(const FWorldBuilderNetSkirmish& Match)
	{
		FString Text;
		for (const FSkirmishResolvedPlayer& Player : Match.GetPlayers())
		{
			Text += FString::Printf(TEXT("[%d start %d team %d human %d german %d director %d personality %d] "), Player.Player,
			                        Player.StartPosition, Player.RelationTeam, Player.bIsHuman, Player.bStrikeDivision,
			                        static_cast<int32>(Player.EnemyDirector), static_cast<int32>(Player.Personality));
		}
		return Text;
	}

	/** @return What the lists of players on the two PCs say differently or wrongly, or nothing. */
	FString FindWrongLine(const FWorldBuilderNetSkirmish& OnHost, const FWorldBuilderNetSkirmish& OnGuest)
	{
		const TArray<FWorldBuilderNetPlayerLine> HostLines = OnHost.MakeLines(HostPlayer);
		const TArray<FWorldBuilderNetPlayerLine> GuestLines = OnGuest.MakeLines(GuestPlayer);
		if (HostLines.Num() != GuestLines.Num())
		{
			return TEXT("one list is longer");
		}
		TSet<FString> Colours;
		for (int32 Index = 0; Index < HostLines.Num(); ++Index)
		{
			const FWorldBuilderNetPlayerLine& First = HostLines[Index];
			const FWorldBuilderNetPlayerLine& Second = GuestLines[Index];
			const bool bIsAI = First.Player >= ThirdPlayer;
			const bool bIsSameText = First.Text.ToString() == Second.Text.ToString();
			if (First.Player != Second.Player || not First.Colour.Equals(Second.Colour) || bIsSameText != bIsAI)
			{
				return FString::Printf(TEXT("line %d is \"%s\" %s and \"%s\" %s"), Index + 1, *First.Text.ToString(),
				                       *First.Colour.ToString(), *Second.Text.ToString(), *Second.Colour.ToString());
			}
			Colours.Add(First.Colour.ToString());
		}
		return Colours.Num() == HostLines.Num() ? FString() : TEXT("two players have one colour");
	}

	/** @return A setup with everything that the lobby can choose, by chance. */
	FRTSCoopMatchSetup MakeRandomSetup(const FRandomStream& Random)
	{
		constexpr int32 Clicks = 30;
		FRTSLobbyView View = MakeLobby(FourStarts);
		for (int32 Index = 0; Index < Clicks; ++Index)
		{
			(void)ChangeSkirmish(View, Click(Random, View).Skirmish);
		}
		View.Setup.Seed = Random.GetUnsignedInt();
		View.Setup.MatchNonce = FGuid(Random.GetUnsignedInt(), 1, 2, 3);
		return View.Setup;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack10NoAITest, "RTS.WorldBuilder.Attack10.TwoPeopleWithoutAnAI",
	WorldBuilderAttack10LobbyPrivate::Flags)

/**
 * The host picks a skirmish map for three or four players and wants to fight the friend alone: the card of player 3 offers "No AI player".
 * Both people are still in one team then, so the lobby refuses it. Nothing changes and the footer says "Catalogue".
 */
bool FWorldBuilderAttack10NoAITest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack10LobbyPrivate;
	for (const int32 StartCount : {ThreeStarts, FourStarts})
	{
		FRTSLobbyView View = MakeLobby(StartCount);
		FRTSCoopSkirmish Wanted = View.Setup.Shared.Skirmish;
		Wanted.RemoveAI(ThirdPlayer);
		const FString Refusal = ChangeSkirmish(View, Wanted);
		const FRTSCoopSkirmish& Now = View.Setup.Shared.Skirmish;
		TestTrue(FString::Printf(TEXT("Map with %d starts: \"No AI player\" is offered, but the lobby answers \"%s\" and still has %d players"),
		                         StartCount, *Refusal, Now.GetPlayerCount()), Refusal.IsEmpty() && Now.GetPlayerCount() == TwoStarts);
		TestTrue(FString::Printf(TEXT("Map with %d starts: without an AI the two people fight each other, but they are %s"), StartCount,
		                         *Describe(Now)), Now.GetPlayerCount() != TwoStarts || Now.At(HostPlayer).Team != Now.At(GuestPlayer).Team);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack10ClicksTest, "RTS.WorldBuilder.Attack10.HostClicksThroughTheLobby",
	WorldBuilderAttack10LobbyPrivate::Flags)

/** Teams, starts, colours and AI players in any order: what the rules allow is done, what they do not is refused, and the guest sees it. */
bool FWorldBuilderAttack10ClicksTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack10LobbyPrivate;
	constexpr int32 Hosts = 60;
	for (int32 Seed = 1; Seed <= Hosts; ++Seed)
	{
		const FString Problem = ClickAround(Seed);
		if (not TestTrue(FString::Printf(TEXT("Seed %d: %s"), Seed, *Problem), Problem.IsEmpty()))
		{
			return false;
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack10MapNameTest, "RTS.WorldBuilder.Attack10.MapNameOfTheHostIsOneLine",
	WorldBuilderAttack10LobbyPrivate::Flags)

/**
 * A guest reads the name of a map that is not on this PC in the list of the lobby. Files with line breaks or turning signs in the name are
 * cleaned when they are read; the same name that comes over the net from a changed game is shown as it is.
 */
bool FWorldBuilderAttack10MapNameTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack10LobbyPrivate;
	const FString LineBreaks = TEXT("Valley\n\n\n\nThe match starts.");
	const FString Turned = FString(TEXT("Valley ")) + static_cast<TCHAR>(0x202E) + TEXT("reyalp owt rof");
	for (const FString& Name : {LineBreaks, Turned})
	{
		FRTSLobbyView View = MakeLobby(FourStarts);
		View.Setup.Shared.Custom.Name = Name;
		FRTSLobbyView Received;
		const bool bIsAccepted = TryReceive(Send(View), Received);
		const FString Odd = ListOddSigns(Received.Setup.Shared.Custom.Name);
		TestTrue(FString::Printf(TEXT("The guest's lobby shows a map name with the signs %s; expected none, or no lobby at all"), *Odd),
		         not bIsAccepted || Odd.IsEmpty());
	}
	const FString Emoji = FString(TEXT("Caf")) + static_cast<TCHAR>(0x00E9) + static_cast<TCHAR>(0xD83D) + static_cast<TCHAR>(0xDE00);
	FRTSLobbyView Good = MakeLobby(FourStarts);
	Good.Setup.Shared.Custom.Name = Emoji;
	FRTSLobbyView GoodReceived;
	TestTrue(TEXT("An ordinary name arrives as it is"), TryReceive(Send(Good), GoodReceived)
		&& GoodReceived.Setup.Shared.Custom.Name.Equals(Emoji, ESearchCase::CaseSensitive));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack10CutLobbyTest, "RTS.WorldBuilder.Attack10.CutLobbyIsRefused",
	WorldBuilderAttack10LobbyPrivate::Flags)

/** The state of a lobby with a custom map, broken off at any place, must never count as a lobby. */
bool FWorldBuilderAttack10CutLobbyTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack10LobbyPrivate;
	const FRTSLobbyView View = MakeLobby(FourStarts);
	const TArray<uint8> Bytes = Send(View);
	FRTSLobbyView Whole;
	if (not TestTrue(TEXT("The whole state arrives"), TryReceive(Bytes, Whole) && Whole == View))
	{
		return false;
	}
	for (int32 Length = 0; Length < Bytes.Num(); ++Length)
	{
		const TArray<uint8> Cut(Bytes.GetData(), Length);
		FRTSLobbyView Received;
		if (TryReceive(Cut, Received))
		{
			AddError(FString::Printf(TEXT("The first %d of %d bytes are accepted as a lobby"), Length, Bytes.Num()));
			return false;
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack10ChangedLobbyTest, "RTS.WorldBuilder.Attack10.ChangedLobbyIsLegalOrRefused",
	WorldBuilderAttack10LobbyPrivate::Flags)

/** One changed byte: the guest refuses the state, or gets one that a host could have made and that goes on over the wire unchanged. */
bool FWorldBuilderAttack10ChangedLobbyTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack10LobbyPrivate;
	// The engine says this of a yes or no that is neither.
	constexpr int32 AnyNumber = 0;
	AddExpectedError(TEXT("Invalid boolean"), EAutomationExpectedErrorFlags::Contains, AnyNumber);
	FRTSLobbyView View = MakeLobby(FourStarts);
	View.Setup.Shared.Skirmish.AddAI(FourthPlayer, ESkirmishAIFaction::Random, View.Setup.FreeColour());
	const TArray<uint8> Bytes = Send(View);
	int32 Accepted = 0;
	for (int32 Index = 0; Index < Bytes.Num(); ++Index)
	{
		for (const uint8 Change : {0x01, 0x04, 0x80, 0xFF})
		{
			TArray<uint8> Changed = Bytes;
			Changed[Index] ^= Change;
			FRTSLobbyView Received;
			if (not TryReceive(Changed, Received))
			{
				continue;
			}
			++Accepted;
			FRTSLobbyView Again;
			const bool bIsLegal = Received.Setup.Shared.Legal() && Received.Setup.LegalColours()
				&& (not Received.Setup.Shared.IsSkirmish() || GetIsAllowed(Received.Setup, Received.Setup.Shared.Skirmish));
			if (not bIsLegal || not TryReceive(Send(Received), Again) || not (Again == Received))
			{
				AddError(FString::Printf(TEXT("Byte %d changed by %02x is accepted, but gives %s"), Index, Change,
				                         *Describe(Received.Setup.Shared.Skirmish)));
				return false;
			}
		}
	}
	TestTrue(TEXT("Some changes, such as another letter in a name, are fine"), Accepted > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack10HashTest, "RTS.WorldBuilder.Attack10.EveryChoiceIsInTheHash",
	WorldBuilderAttack10LobbyPrivate::Flags)

/** Both PCs only compare the hash of the setup before they start. A choice that is not in it can differ between them all match long. */
bool FWorldBuilderAttack10HashTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack10LobbyPrivate;
	using FSetup = FRTSCoopMatchSetup;
	FSetup Base = MakeLobby(FourStarts).Setup;
	Base.Shared.Skirmish.AddAI(FourthPlayer, ESkirmishAIFaction::Soviet, Base.FreeColour());
	const TArray<TPair<const TCHAR*, TFunction<void(FSetup&)>>> Changes = {
		{TEXT("nothing"), [](FSetup&) {}},
		{TEXT("the map"), [](FSetup& Setup) { Setup.Shared.Custom.Id = FGuid(8, 7, 6, 5); }},
		{TEXT("the version of the map"), [](FSetup& Setup) { Setup.Shared.Custom.Digest[0] = TEXT('b'); }},
		{TEXT("the landscape"), [](FSetup& Setup) { Setup.Shared.Custom.Level = 1; }},
		{TEXT("the kind of map"), [](FSetup& Setup) { Setup.Shared.Custom.bIsSkirmish = false; }},
		{TEXT("the number of starts"), [](FSetup& Setup) { Setup.Shared.Custom.StartCount = ThreeStarts; }},
		{TEXT("the difficulty"), [](FSetup& Setup) { Setup.Shared.Difficulty = ERTSGameDifficulty::Hard; }},
		{TEXT("the team of the host"), [](FSetup& Setup) { Setup.Shared.Skirmish.SetTeam(HostPlayer, FourthPlayer); }},
		{TEXT("the team of the last AI"), [](FSetup& Setup) { Setup.Shared.Skirmish.SetTeam(FourthPlayer, FourthPlayer); }},
		{TEXT("the starts"), [](FSetup& Setup) { Setup.Shared.Skirmish.SetStart(HostPlayer, 1); }},
		{TEXT("the last start"), [](FSetup& Setup) { Setup.Shared.Skirmish.SetStart(HostPlayer, 3); }},
		{TEXT("the colour of an AI"), [](FSetup& Setup) { Setup.Shared.Skirmish.SetPalette(ThirdPlayer, RTSLobby::LastColour); }},
		{TEXT("the army of an AI"), [](FSetup& Setup) { Setup.Shared.Skirmish.SetFaction(ThirdPlayer, ESkirmishAIFaction::Random); }},
		{TEXT("the personality of an AI"),
			[](FSetup& Setup) { Setup.Shared.Skirmish.SetPersonality(FourthPlayer, ESkirmishPersonality::Steamroller); }},
		{TEXT("one AI less"), [](FSetup& Setup) { Setup.Shared.Skirmish.RemoveAI(FourthPlayer); }},
		{TEXT("the colour of the guest"), [](FSetup& Setup) { Setup.Guest.Choices.Palette = RTSLobby::LastColour; }},
		{TEXT("the dice"), [](FSetup& Setup) { ++Setup.Seed; }}
	};
	TMap<FString, FString> Names;
	for (const TPair<const TCHAR*, TFunction<void(FSetup&)>>& Change : Changes)
	{
		FSetup Setup = Base;
		Change.Value(Setup);
		const FString Hash = Setup.Hash();
		const FString* const Same = Names.Find(Hash);
		TestTrue(FString::Printf(TEXT("A setup with a change of %s has the same hash as one with a change of %s"), Change.Key,
		                         Same ? **Same : TEXT("")), Same == nullptr);
		Names.Add(Hash, Change.Key);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack10SamePlayersTest, "RTS.WorldBuilder.Attack10.BothPCsHaveTheSamePlayers",
	WorldBuilderAttack10LobbyPrivate::Flags)

/** Each PC works out for itself who plays, with which army, where and in which colour, also for the armies left to chance. */
bool FWorldBuilderAttack10SamePlayersTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack10LobbyPrivate;
	constexpr int32 Matches = 60;
	FWorldBuilderMapHeader Header;
	for (int32 Index = 0; Index < FourStarts; ++Index)
	{
		Header.Starts.AddDefaulted_GetRef().Position = FVector2D(Index, -Index);
	}
	for (int32 Seed = 1; Seed <= Matches; ++Seed)
	{
		const FRandomStream Random(Seed);
		const FRTSCoopMatchSetup Setup = MakeRandomSetup(Random);
		const FRTSCoopMatchSetup Received = SendSetup(Setup);
		const FWorldBuilderNetSkirmish OnHost(Setup);
		const FWorldBuilderNetSkirmish OnGuest(Received);
		const FString Story = FString::Printf(TEXT("Seed %d, host %s, guest %s"), Seed, *Describe(OnHost), *Describe(OnGuest));
		const FString WrongLine = FindWrongLine(OnHost, OnGuest);
		const TArray<FWorldBuilderStart> Starts = OnHost.GetHumanStarts(Header);
		const bool bStartsRight = Starts.Num() == GuestPlayer
			&& Starts[0].Position.X == Setup.Shared.Skirmish.At(HostPlayer).Start
			&& Starts[1].Position.X == Setup.Shared.Skirmish.At(GuestPlayer).Start;
		const bool bIsSame = TestTrue(Story + TEXT(": the hash is the same"), Received.Hash() == Setup.Hash())
			&& TestTrue(Story, Describe(OnHost) == Describe(OnGuest))
			&& TestTrue(Story + TEXT(": the people arrive at their own starts"), bStartsRight)
			&& TestTrue(Story + TEXT(": ") + WrongLine, WrongLine.IsEmpty());
		if (not bIsSame)
		{
			return false;
		}
	}
	return true;
}

#endif
