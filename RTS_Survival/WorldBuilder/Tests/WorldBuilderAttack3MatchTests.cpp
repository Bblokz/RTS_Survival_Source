// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on "the unit that set this off" and "the attacker", with the real world of the triggers. A small empty world: no level, and
// units that are nothing but an owner.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Math/RandomStream.h"
#include "RTS_Survival/Game/MatchEvents/RTSMatchEventSubsystem.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/MiniMap/CombatPings/RTSCombatPingSubsystem.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/DamageAttacker/RTSDamageAttacker.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariable.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderMissionSubsystem.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerWorld.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderAttack3MatchPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 1945;
	constexpr int32 HeroId = 1;
	constexpr int32 VillainId = 2;
	constexpr uint8 Human = static_cast<uint8>(RTSPlayers::HumanPlayer);
	constexpr uint8 Enemy = static_cast<uint8>(RTSPlayers::FirstAIPlayer);
	constexpr float LookSeconds = 0.5f;

	/** Keeps the messages about what a real level has and this one has not out of the way: they would stop the test. */
	struct FQuiet
	{
		ELogVerbosity::Type Before;

		FQuiet()
			: Before(LogRTS.GetVerbosity())
		{
			RTSFunctionLibrary::PushModalDialogSuppression();
			LogRTS.SetVerbosity(ELogVerbosity::NoLogging);
		}

		~FQuiet()
		{
			LogRTS.SetVerbosity(Before);
			RTSFunctionLibrary::PopModalDialogSuppression();
		}

		FQuiet(const FQuiet&) = delete;
		FQuiet& operator=(const FQuiet&) = delete;
	};

	struct FMatch
	{
		UWorld* World = nullptr;
		UWorldBuilderMissionSubsystem* Mission = nullptr;
		TSharedRef<FWorldBuilderDocument> Map;
		// Goes before the world does.
		TUniquePtr<FWorldBuilderTriggerWorld> Triggers;

		explicit FMatch(const TArray<FWorldBuilderTrigger>& List)
			: Map(FWorldBuilderDocument::MakeNew(TEXT("Attack"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
		{
			constexpr bool bInformEngine = false;
			constexpr double StartSeconds = 100.0;
			const FQuiet Quiet;
			World = UWorld::CreateWorld(EWorldType::Game, bInformEngine);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->TimeSeconds = StartSeconds;
			World->RealTimeSeconds = StartSeconds;
			Map->Header.Type = EWorldBuilderMapType::Mission;
			Map->Header.Starts.AddDefaulted();
			Map->Mission.Triggers = List;
			Mission = World->GetSubsystem<UWorldBuilderMissionSubsystem>();
			if (IsValid(Mission))
			{
				UWorldBuilderTerrain* const Terrain = NewObject<UWorldBuilderTerrain>();
				Terrain->GetMutableData().Initialise(FIntPoint(4, 4), {TEXT("Ground")});
				Mission->StartMission(Map, *Terrain);
				Triggers = MakeUnique<FWorldBuilderTriggerWorld>(*Mission);
			}
		}

		~FMatch()
		{
			constexpr bool bInformEngine = false;
			const FQuiet Quiet;
			Triggers.Reset();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(bInformEngine);
		}

		FMatch(const FMatch&) = delete;
		FMatch& operator=(const FMatch&) = delete;

		/** @param PausedSeconds During these the game is paused, which stops the time of the match but not the real one. */
		void Pass(const double Seconds, const double PausedSeconds = 0.0) const
		{
			World->TimeSeconds += Seconds;
			World->RealTimeSeconds += Seconds + PausedSeconds;
		}

		AActor* MakeUnit(const uint8 Player) const
		{
			AActor* const Unit = World->SpawnActor<AActor>();
			URTSComponent* const Info = NewObject<URTSComponent>(Unit);
			Unit->AddInstanceComponent(Info);
			Info->SetOwningPlayerRuntime(Player);
			return Unit;
		}

		/** One hit, reported the way the health of a unit does it. */
		void Hit(const AActor* const Unit, const AActor* const Attacker) const
		{
			const URTSComponent* const Info = Unit->FindComponentByClass<URTSComponent>();
			URTSCombatPingSubsystem* const Hits = World->GetSubsystem<URTSCombatPingSubsystem>();
			if (IsValid(Info) && IsValid(Hits))
			{
				const FRTSDamageAttackerScope Scope(Attacker);
				Hits->ReportUnitHit(*Info);
			}
		}

		/** @return The number of what the event was about at this look, or INDEX_NONE when it did not happen exactly once. */
		int32 LookFor(const FWorldBuilderStatement& Event) const
		{
			constexpr bool bNotes = true;
			Triggers->BeginLook();
			const TArray<int32> Numbers = Triggers->ListHappened(Event, bNotes);
			return Numbers.Num() == 1 ? Numbers[0] : INDEX_NONE;
		}
	};

	FWorldBuilderTrigger MakeEach(const int32 Id, const FWorldBuilderStatement& Event, const float PauseSeconds,
	                              const TArray<FWorldBuilderStatement>& Actions)
	{
		FWorldBuilderTrigger Trigger = MakeTrigger(Id, {Event}, Actions);
		Trigger.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
		Trigger.PauseSeconds = PauseSeconds;
		return Trigger;
	}

	FWorldBuilderStatement MakeAnyEvent(const EKind Kind)
	{
		FWorldBuilderStatement Event = MakeStatement(Kind);
		Event.Place.Side = EWorldBuilderTriggerSide::Everybody;
		return Event;
	}

	FWorldBuilderStatement MakeRemember(const int32 VariableId, const int32 Units)
	{
		FWorldBuilderStatement Remember = WorldBuilderStatements::Make(EKind::SetUnitVariable);
		Remember.VariableId = VariableId;
		Remember.TargetKey = Units;
		return Remember;
	}

	TArray<FWorldBuilderVariable> MakeVariables()
	{
		TArray<FWorldBuilderVariable> Variables;
		for (const int32 Id : {HeroId, VillainId})
		{
			FWorldBuilderVariable& Variable = Variables.AddDefaulted_GetRef();
			Variable.Id = Id;
			Variable.Name = FString::Printf(TEXT("Unit %d"), Id);
			Variable.Type = EWorldBuilderVariableType::Unit;
		}
		return Variables;
	}

	/** Triggers that remember units in every way: once, for each hit, after a wait, and in vain. */
	TArray<FWorldBuilderTrigger> MakeCuriousTriggers()
	{
		constexpr float WaitSeconds = 3.f;
		const FWorldBuilderStatement Attacked = MakeAnyEvent(EKind::AnyAttacked);
		const FWorldBuilderStatement Lost = MakeAnyEvent(EKind::AnyLost);
		const FWorldBuilderStatement KeepCause = MakeRemember(HeroId, WorldBuilderFields::Cause);
		const FWorldBuilderStatement KeepAttacker = MakeRemember(VillainId, WorldBuilderFields::Attacker);
		FWorldBuilderTrigger InVain = MakeEach(4, Lost, 1.f, {KeepAttacker});
		FWorldBuilderStatement Never = MakeStatement(EKind::Chance);
		Never.Percent = 0;
		InVain.Conditions = {Never};
		return {MakeTrigger(1, {Attacked}, {KeepCause}), MakeEach(2, Attacked, 2.f, {KeepCause, KeepAttacker}),
			MakeEach(3, Lost, 1.f, {MakeWait(WaitSeconds), KeepAttacker}), InVain};
	}

	/** Ten hits, and now and then a unit that is destroyed and replaced. */
	void Fight(const FMatch& Match, TArray<AActor*>& Units, const FRandomStream& Random, const bool bLosesOne)
	{
		constexpr int32 HitsPerLook = 10;
		for (int32 Each = 0; Each < HitsPerLook; ++Each)
		{
			const int32 Victim = Random.RandRange(0, Units.Num() - 1);
			// Never itself.
			const int32 Attacker = (Victim + Random.RandRange(1, Units.Num() - 1)) % Units.Num();
			Match.Hit(Units[Victim], Units[Attacker]);
		}
		if (not bLosesOne)
		{
			return;
		}
		AActor*& Lost = Units[Random.RandRange(0, Units.Num() - 1)];
		URTSMatchEventSubsystem::ReportLost(*Lost, Lost->GetActorLocation());
		Lost->Destroy();
		Lost = Match.MakeUnit(Random.RandRange(0, 1) == 0 ? Human : Enemy);
	}

	/** @return How many numbers the match still has units for. */
	int32 CountHeld(const FMatch& Match)
	{
		// The numbers count down from below INDEX_NONE; far more than this test needs.
		constexpr int32 LastNumber = -30000;
		int32 Held = 0;
		for (int32 Number = INDEX_NONE - 1; Number >= LastNumber; --Number)
		{
			Held += Match.Mission->CountArrived(Number) > 0 ? 1 : 0;
		}
		return Held;
	}

	bool GetIsReady(FAutomationTestBase& Test, const FMatch& Match)
	{
		return Test.TestTrue(TEXT("The small world has a mission with triggers"), IsValid(Match.Mission) && Match.Triggers.IsValid());
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack3OldAttackerTest, "RTS.WorldBuilder.Attack3.OldAttackerIsNotBlamed",
	WorldBuilderAttack3MatchPrivate::Flags)

bool FWorldBuilderAttack3OldAttackerTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack3MatchPrivate;
	constexpr double LongAfterSeconds = 300.0;
	const FWorldBuilderStatement Attacked = MakeAnyEvent(EKind::AnyAttacked);
	const FMatch Match(TArray<FWorldBuilderTrigger>{MakeTrigger(1, {Attacked}, {MakeWait(1.f)})});
	if (not GetIsReady(*this, Match))
	{
		return false;
	}
	AActor* const Victim = Match.MakeUnit(Human);
	Match.Hit(Victim, Match.MakeUnit(Enemy));
	Match.Pass(LookSeconds);
	const int32 Unit = Match.LookFor(Attacked);
	if (not TestNotEqual(TEXT("Control: the match notes the unit that was hit"), Unit, static_cast<int32>(INDEX_NONE)))
	{
		return false;
	}
	const FWorldBuilderStatement Destroyed = MakeStatement(EKind::TargetDestroyed, Unit);
	const FWorldBuilderStatement Weakened = MakeStatement(EKind::TargetWeakened, Unit);
	const int32 Soon = Match.Triggers->NoteCause(Destroyed, INDEX_NONE);
	TestNotEqual(TEXT("Control: half a second after the hit the attacker is known"), Match.Triggers->GetAttackerOf(Soon),
	             static_cast<int32>(INDEX_NONE));
	Match.Pass(LongAfterSeconds);
	const int32 Weak = Match.Triggers->NoteCause(Weakened, INDEX_NONE);
	TestEqual(TEXT("\"Something is weakened\" five minutes after the only hit with a known attacker (a mine or fire did it): the attacker "
		"must be unknown (-1), as it is for \"any unit is destroyed\" after 10 seconds, but an old enemy is blamed"),
	          Match.Triggers->GetAttackerOf(Weak), static_cast<int32>(INDEX_NONE));
	Victim->Destroy();
	const int32 Late = Match.Triggers->NoteCause(Destroyed, Soon);
	TestEqual(TEXT("\"Something is destroyed\", looked at during the whole match, five minutes after that hit: the attacker must be unknown "
		"(-1), but an old enemy is blamed"), Match.Triggers->GetAttackerOf(Late), static_cast<int32>(INDEX_NONE));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack3PausedAttackerTest, "RTS.WorldBuilder.Attack3.PauseKeepsTheAttacker",
	WorldBuilderAttack3MatchPrivate::Flags)

bool FWorldBuilderAttack3PausedAttackerTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack3MatchPrivate;
	constexpr double PausedSeconds = 30.0;
	const FWorldBuilderStatement Lost = MakeAnyEvent(EKind::AnyLost);
	const FMatch Match(TArray<FWorldBuilderTrigger>{MakeTrigger(1, {Lost}, {MakeWait(1.f)})});
	if (not GetIsReady(*this, Match))
	{
		return false;
	}
	/** @return The number of the attacker of a unit that is shot and destroyed 2 seconds of the match later. */
	const auto ShootAndLose = [&Match, &Lost](const double Paused)
	{
		constexpr double BurnsSeconds = 2.0;
		AActor* const Victim = Match.MakeUnit(Human);
		Match.Hit(Victim, Match.MakeUnit(Enemy));
		Match.Pass(BurnsSeconds, Paused);
		URTSMatchEventSubsystem::ReportLost(*Victim, FVector::ZeroVector);
		Victim->Destroy();
		return Match.Triggers->GetAttackerOf(Match.LookFor(Lost));
	};
	TestNotEqual(TEXT("Control: a unit that burns out 2 seconds after the hit has an attacker"), ShootAndLose(0.0),
	             static_cast<int32>(INDEX_NONE));
	TestNotEqual(TEXT("The same with a pause of half a minute in those 2 seconds: nothing happened meanwhile, but the attacker is unknown (-1)"),
	             ShootAndLose(PausedSeconds), static_cast<int32>(INDEX_NONE));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack3PausedBaseTest, "RTS.WorldBuilder.Attack3.PauseIsNoQuietTime",
	WorldBuilderAttack3MatchPrivate::Flags)

bool FWorldBuilderAttack3PausedBaseTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack3MatchPrivate;
	constexpr double PausedSeconds = 30.0;
	constexpr uint8 Base = WorldBuilderFields::GetOwnerBit(EWorldBuilderOwner::Player1);
	FWorldBuilderStatement Attacked = MakeStatement(EKind::BaseAttacked);
	Attacked.Bases = Base;
	const FMatch Match(TArray<FWorldBuilderTrigger>{MakeEach(1, Attacked, 1.f, {MakeWait(0.1f)})});
	if (not GetIsReady(*this, Match))
	{
		return false;
	}
	FWorldBuilderTriggerRunner Runner(Match.Map->Mission.Triggers, *Match.Triggers, Seed);
	const auto Look = [&Match, &Runner](const double Paused)
	{
		Match.Pass(LookSeconds, Paused);
		Match.Triggers->BeginLook();
		Runner.Advance(LookSeconds);
		Match.Triggers->Advance();
	};
	Look(0.0);
	const AActor* const Building = Match.MakeUnit(Human);
	const AActor* const Attacker = Match.MakeUnit(Enemy);
	Match.Hit(Building, Attacker);
	Look(0.0);
	Match.Hit(Building, Attacker);
	Look(0.0);
	Look(0.0);
	TestEqual(TEXT("Control: an attack of two hits runs the trigger once"), Runner.GetRuns(0), 1);
	Look(PausedSeconds);
	TestTrue(TEXT("The base was hit less than 2 seconds of play ago, with a pause of half a minute in between: it is still under attack"),
	         Match.Triggers->GetIsBaseAttacked(Base));
	Match.Hit(Building, Attacker);
	Look(0.0);
	Look(0.0);
	TestEqual(TEXT("Runs of \"the base is attacked\", which promises to come \"again after a quiet time\": the attack went on, the player only "
		"paused the game"), Runner.GetRuns(0), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack3BothDieTest, "RTS.WorldBuilder.Attack3.KillerDiesInTheSameMoment",
	WorldBuilderAttack3MatchPrivate::Flags)

bool FWorldBuilderAttack3BothDieTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack3MatchPrivate;
	const FWorldBuilderStatement Lost = MakeAnyEvent(EKind::AnyLost);
	const FMatch Match(TArray<FWorldBuilderTrigger>{MakeTrigger(1, {Lost}, {MakeWait(1.f)})});
	if (not GetIsReady(*this, Match))
	{
		return false;
	}
	AActor* const Killer = Match.MakeUnit(Enemy);
	// Made, hit and destroyed between two looks.
	AActor* const Victim = Match.MakeUnit(Human);
	Match.Hit(Victim, Killer);
	URTSMatchEventSubsystem::ReportLost(*Victim, FVector::ZeroVector);
	Victim->Destroy();
	Killer->Destroy();
	Match.Pass(LookSeconds);
	const int32 Unit = Match.LookFor(Lost);
	TestNotEqual(TEXT("A unit that was made and destroyed between two looks is told as lost"), Unit, static_cast<int32>(INDEX_NONE));
	const int32 Attacker = Match.Triggers->GetAttackerOf(Unit);
	TestNotEqual(TEXT("\"The attacker\" is known, although it is destroyed too"), Attacker, static_cast<int32>(INDEX_NONE));
	for (const int32 Key : {Unit, Attacker})
	{
		const int32 Place = Match.Triggers->Execute(0, 0, MakeStatement(EKind::SetPointVariable, Key));
		const TCHAR* const Who = Key == Unit ? TEXT("lost unit") : TEXT("attacker");
		TestNotEqual(FString::Printf(TEXT("The place of the %s can be remembered after its death"), Who), Place, static_cast<int32>(INDEX_NONE));
	}
	TestTrue(TEXT("What was lost still counts as a unit of the player for conditions"),
	         Match.Triggers->GetDoesFit(Unit, MakeStatement(EKind::AnyAttacked).Place));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack3ForgetTest, "RTS.WorldBuilder.Attack3.UnitsAreForgottenAfterTheFight",
	WorldBuilderAttack3MatchPrivate::Flags)

bool FWorldBuilderAttack3ForgetTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack3MatchPrivate;
	constexpr int32 Crowd = 30;
	constexpr int32 FightLooks = 240;
	constexpr int32 LooksPerLoss = 4;
	constexpr int32 QuietLooks = 700;
	constexpr int32 Variables = 2;
	const FMatch Match(MakeCuriousTriggers());
	if (not GetIsReady(*this, Match))
	{
		return false;
	}
	FWorldBuilderTriggerRunner Runner(Match.Map->Mission.Triggers, *Match.Triggers, Seed, MakeVariables());
	const FRandomStream Random(Seed);
	TArray<AActor*> Units;
	for (int32 Index = 0; Index < Crowd; ++Index)
	{
		Units.Add(Match.MakeUnit(Index % 2 == 0 ? Human : Enemy));
	}
	int32 HeldInFight = 0;
	for (int32 Look = 0; Look < FightLooks + QuietLooks; ++Look)
	{
		if (Look < FightLooks)
		{
			Fight(Match, Units, Random, Look % LooksPerLoss == 0);
		}
		Match.Pass(LookSeconds);
		Match.Triggers->BeginLook();
		Runner.Advance(LookSeconds);
		Match.Triggers->Advance();
		HeldInFight = Look == FightLooks - 1 ? CountHeld(Match) : HeldInFight;
	}
	const int32 HeldAfter = CountHeld(Match);
	AddInfo(FString::Printf(TEXT("Runs %d, %d, %d and %d; units held for %d numbers in the fight and %d after it"), Runner.GetRuns(0),
	                        Runner.GetRuns(1), Runner.GetRuns(2), Runner.GetRuns(3), HeldInFight, HeldAfter));
	TestTrue(TEXT("The test means something: triggers ran for hits and for losses, and the match held units for them"),
	         Runner.GetRuns(1) > Variables && Runner.GetRuns(2) > Variables && HeldInFight > Variables);
	TestTrue(FString::Printf(TEXT("Six minutes after the last shot only the two variables hold units, but the match keeps them for %d numbers"),
	                         HeldAfter), HeldAfter <= Variables);
	return true;
}

#endif
