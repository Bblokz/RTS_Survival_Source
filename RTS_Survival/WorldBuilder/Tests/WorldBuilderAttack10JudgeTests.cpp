// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack on who wins a skirmish of two people on a custom map, as the host writes it down for both PCs. No level.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "Misc/DefinePrivateMemberPtr.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderCoopStatus.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderNetSkirmish.h"

// The macro for private members has no form for a static function.
using FWorldBuilderAttack10Judge = void (*)(const TArray<FSkirmishResolvedPlayer>&, const TArray<int32>&, AWorldBuilderCoopStatus&);
FWorldBuilderAttack10Judge GWorldBuilderAttack10Judge = nullptr;
template struct UE::Core::Private::TPrivateAccess<&GWorldBuilderAttack10Judge, &FWorldBuilderNetSkirmish::Judge>;

namespace WorldBuilderAttack10JudgePrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Humans = 2;
	constexpr int32 MostPlayers = 4;

	/** One match: who is in which team, and in which order they are knocked out. */
	struct FMatch
	{
		TArray<FSkirmishResolvedPlayer> Players;
		TArray<int32> Order;
	};

	FMatch MakeMatch(const FRandomStream& Random)
	{
		FMatch Match;
		const int32 Count = Random.RandRange(Humans, MostPlayers);
		for (int32 Number = 1; Number <= Count; ++Number)
		{
			FSkirmishResolvedPlayer& Player = Match.Players.AddDefaulted_GetRef();
			Player.Player = Number;
			Player.bIsHuman = Number <= Humans;
			Player.RelationTeam = Random.RandRange(1, Count);
			Match.Order.Insert(Number, Random.RandRange(0, Match.Order.Num()));
		}
		if (Match.Players[0].RelationTeam == Match.Players.Last().RelationTeam)
		{
			// The lobby wants two teams.
			Match.Players.Last().RelationTeam = Match.Players[0].RelationTeam % Count + 1;
		}
		return Match;
	}

	/** @return The teams with somebody who is not out yet. */
	TSet<int32> ListTeamsLeft(const FMatch& Match, const int32 Knocks)
	{
		TSet<int32> Teams;
		for (const FSkirmishResolvedPlayer& Player : Match.Players)
		{
			const int32 Place = Match.Order.Find(Player.Player);
			if (Place >= Knocks)
			{
				Teams.Add(Player.RelationTeam);
			}
		}
		return Teams;
	}

	FString Describe(const FMatch& Match, const int32 Knocks)
	{
		FString Text = TEXT("teams");
		for (const FSkirmishResolvedPlayer& Player : Match.Players)
		{
			Text += FString::Printf(TEXT(" %d"), Player.RelationTeam);
		}
		Text += TEXT(", out");
		for (int32 Index = 0; Index < Knocks; ++Index)
		{
			Text += FString::Printf(TEXT(" %d"), Match.Order[Index]);
		}
		return Text;
	}

	/** Knocks the players out one after the other until one team is left. @return What a person gets wrongly, or nothing. */
	FString Play(const FMatch& Match)
	{
		using EResult = EWorldBuilderCoopResult;
		AWorldBuilderCoopStatus* const Status = NewObject<AWorldBuilderCoopStatus>(GetTransientPackage());
		int32 Knocks = 0;
		TSet<int32> TeamsLeft = ListTeamsLeft(Match, Knocks);
		while (TeamsLeft.Num() > 1)
		{
			const int32 Loser = Match.Order[Knocks++];
			TeamsLeft = ListTeamsLeft(Match, Knocks);
			GWorldBuilderAttack10Judge(Match.Players, {Loser}, *Status);
			for (int32 Human = 1; Human <= Humans; ++Human)
			{
				const bool bIsAlive = TeamsLeft.Contains(Match.Players[Human - 1].RelationTeam);
				const EResult WhenAlive = TeamsLeft.Num() == 1 ? EResult::Victory : EResult::Running;
				const EResult Expected = bIsAlive ? WhenAlive : EResult::Defeat;
				if (Status->GetResultOf(Human) != Expected)
				{
					return FString::Printf(TEXT("%s: person %d has result %d, expected %d"), *Describe(Match, Knocks), Human,
					                       static_cast<int32>(Status->GetResultOf(Human)), static_cast<int32>(Expected));
				}
			}
		}
		return Status->GetIsOver() ? FString() : Describe(Match, Knocks) + TEXT(": one team is left and the match goes on");
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack10JudgeTest, "RTS.WorldBuilder.Attack10.EveryEndOfASkirmish",
	WorldBuilderAttack10JudgePrivate::Flags)

/**
 * "A person loses when the whole team is out and wins when no other team is left, so each gets a result of its own." Any teams, any order:
 * nobody loses while an ally stands, and nobody is left without a result.
 */
bool FWorldBuilderAttack10JudgeTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack10JudgePrivate;
	constexpr int32 Matches = 200;
	for (int32 Seed = 1; Seed <= Matches; ++Seed)
	{
		const FRandomStream Random(Seed);
		const FString Problem = Play(MakeMatch(Random));
		if (not TestTrue(FString::Printf(TEXT("Seed %d, %s"), Seed, *Problem), Problem.IsEmpty()))
		{
			return false;
		}
	}
	return true;
}

#endif
