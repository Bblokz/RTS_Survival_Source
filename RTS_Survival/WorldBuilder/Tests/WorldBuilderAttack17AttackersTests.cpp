// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on who was hit and who did it: squads that man a gun, attackers that die at once, and units that die long after a trigger
// has noted them. A small empty world: no level, and units that are nothing but an owner, a type and a place.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/SceneComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Math/RandomStream.h"
#include "RTS_Survival/Game/MatchEvents/RTSMatchEventSubsystem.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/MiniMap/CombatPings/RTSCombatPingSubsystem.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/DamageAttacker/RTSDamageAttacker.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderMissionSubsystem.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerWorld.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "UObject/UnrealType.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderAttack17AttackersPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;
	using ESide = EWorldBuilderTriggerSide;
	using EType = EWorldBuilderSearchType;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr uint8 Human = static_cast<uint8>(RTSPlayers::HumanPlayer);
	constexpr uint8 Enemy = static_cast<uint8>(RTSPlayers::FirstAIPlayer);
	constexpr int32 Nobody = INDEX_NONE;
	constexpr float LookSeconds = 0.5f;
	constexpr int32 NorthKey = 101;
	constexpr int32 SouthKey = 102;
	const FVector2D North(20000.0, 0.0);
	const FVector2D South(-20000.0, 0.0);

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

	void AddRegion(FWorldBuilderMission& Mission, const int32 Key, const TCHAR* const Name, const FVector2D& Position)
	{
		constexpr double RadiusCm = 5000.0;
		FWorldBuilderPoint& Region = Mission.Points.AddDefaulted_GetRef();
		Region.Key = Key;
		Region.Name = Name;
		Region.Position = Position;
		Region.Shape = EWorldBuilderRegionShape::Circle;
		Region.HalfSize = FVector2D(RadiusCm);
	}

	FWorldBuilderStatement MakeAnyEvent(const EKind Kind)
	{
		FWorldBuilderStatement Event = MakeStatement(Kind);
		Event.Place.Side = ESide::Everybody;
		return Event;
	}

	/** A match with one trigger that listens to these events, and two regions far from each other. */
	struct FMatch
	{
		UWorld* World = nullptr;
		UWorldBuilderMissionSubsystem* Mission = nullptr;
		TSharedRef<FWorldBuilderDocument> Map;
		// Goes before the world does.
		TUniquePtr<FWorldBuilderTriggerWorld> Triggers;

		explicit FMatch(const TArray<FWorldBuilderStatement>& Events)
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
			AddRegion(Map->Mission, NorthKey, TEXT("North"), North);
			AddRegion(Map->Mission, SouthKey, TEXT("South"), South);
			Map->Mission.Triggers = {MakeTrigger(1, Events, {MakeWait(1.f)})};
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

		void Pass(const double Seconds) const
		{
			World->TimeSeconds += Seconds;
			World->RealTimeSeconds += Seconds;
		}

		static URTSComponent& GiveOwner(AActor& Unit, const uint8 Player)
		{
			URTSComponent* const Info = NewObject<URTSComponent>(&Unit);
			Unit.AddInstanceComponent(Info);
			Info->SetOwningPlayerRuntime(Player);
			return *Info;
		}

		AActor* MakeTank(const uint8 Player, const ETankSubtype Tank, const FVector2D& Place = FVector2D::ZeroVector) const
		{
			AActor* const Unit = World->SpawnActor<AActor>();
			USceneComponent* const Root = NewObject<USceneComponent>(Unit);
			Root->SetMobility(EComponentMobility::Movable);
			Unit->SetRootComponent(Root);
			Unit->SetActorLocation(FVector(Place, 0.0));
			URTSComponent& Info = GiveOwner(*Unit, Player);
			Info.SetUnitType(EAllUnitType::UNType_Tank);
			Info.SetUnitSubtype(ENomadicSubtype::Nomadic_None, Tank);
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

		static void Lose(AActor* const Unit)
		{
			URTSMatchEventSubsystem::ReportLost(*Unit, Unit->GetActorLocation());
			Unit->Destroy();
		}

		/** What the game does when a squad mans a gun: the squad goes on as another actor, and the old one goes away. */
		AActor* ManGun(AActor* const Old, const uint8 Player, const ETankSubtype Tank) const
		{
			AActor* const New = MakeTank(Player, Tank, FVector2D(Old->GetActorLocation()));
			Triggers->HandleReplaced(*Old, *New);
			Old->Destroy();
			return New;
		}

		/** @return The numbers of what the event was about at this look. */
		TArray<int32> LookForAll(const FWorldBuilderStatement& Event) const
		{
			constexpr bool bNotes = true;
			Triggers->BeginLook();
			return Triggers->ListHappened(Event, bNotes);
		}

		/** @return The same number when it happened exactly once, or Nobody. */
		int32 LookFor(const FWorldBuilderStatement& Event) const
		{
			const TArray<int32> Numbers = LookForAll(Event);
			return Numbers.Num() == 1 ? Numbers[0] : Nobody;
		}

		FString GetName(const int32 Number) const
		{
			return Number == Nobody ? FString(TEXT("(nobody)")) : Triggers->GetNameOf(Number).Get(TEXT("(unknown)"));
		}
	};

	FWorldBuilderPlace MakeSearch(const ESide Side, const EType Type = EType::Any, const int32 RegionKey = INDEX_NONE)
	{
		FWorldBuilderPlace Search;
		Search.Side = Side;
		Search.Type = Type;
		Search.RegionKey = RegionKey;
		return Search;
	}

	bool GetIsReady(FAutomationTestBase& Test, const FMatch& Match)
	{
		return Test.TestTrue(TEXT("The small world has a mission with triggers"), IsValid(Match.Mission) && Match.Triggers.IsValid());
	}
}

// Trigger: "Any unit is attacked: send the reserve against the attacker." A squad is shot at while it runs to an empty gun, and mans it
// in the same half second. The squad is told as attacked, but nobody seems to have shot at it: the action is skipped.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack17GunHitTest, "RTS.WorldBuilder.Attack17.HitSquadMansAGun",
	WorldBuilderAttack17AttackersPrivate::Flags)

bool FWorldBuilderAttack17GunHitTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack17AttackersPrivate;
	const FWorldBuilderStatement Attacked = MakeAnyEvent(EKind::AnyAttacked);
	const FMatch Match({Attacked});
	if (not GetIsReady(*this, Match))
	{
		return false;
	}
	const AActor* const Attacker = Match.MakeTank(Enemy, ETankSubtype::Tank_KV_1);
	Match.Hit(Match.MakeTank(Human, ETankSubtype::Tank_Pz38t), Attacker);
	Match.Pass(LookSeconds);
	TestNotEqual(TEXT("Control: the attacker of a unit that stays the same actor is known"),
	             Match.Triggers->GetAttackerOf(Match.LookFor(Attacked)), Nobody);
	AActor* const Squad = Match.MakeTank(Human, ETankSubtype::Tank_Pz38t);
	Match.Hit(Squad, Attacker);
	(void)Match.ManGun(Squad, Human, ETankSubtype::Tank_PzII_F);
	Match.Pass(LookSeconds);
	const int32 Hit = Match.LookFor(Attacked);
	TestNotEqual(TEXT("The squad that has manned a gun is still told as attacked"), Hit, Nobody);
	TestEqual(TEXT("The attacker of a squad that manned a gun right after the hit (\"for the triggers it stays the same one\")"),
	          Match.GetName(Match.Triggers->GetAttackerOf(Hit)), Global_GetTankDisplayName(ETankSubtype::Tank_KV_1));
	return true;
}

// Trigger: "Any unit is destroyed: message with the name of the attacker." A squad under fire mans a gun and is wiped out three seconds
// later by the same burst. The message does not come, because the match has forgotten who shot at the squad.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack17GunLostTest, "RTS.WorldBuilder.Attack17.GunCrewIsLost",
	WorldBuilderAttack17AttackersPrivate::Flags)

bool FWorldBuilderAttack17GunLostTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack17AttackersPrivate;
	constexpr double DiesAfterSeconds = 3.0;
	const FWorldBuilderStatement Attacked = MakeAnyEvent(EKind::AnyAttacked);
	const FWorldBuilderStatement Lost = MakeAnyEvent(EKind::AnyLost);
	const FMatch Match({Attacked, Lost});
	if (not GetIsReady(*this, Match))
	{
		return false;
	}
	const AActor* const Attacker = Match.MakeTank(Enemy, ETankSubtype::Tank_KV_1);
	/** @return The name of who destroyed a squad that was hit once, a few seconds before. */
	const auto HitAndLose = [&Match, &Attacked, &Lost, Attacker](const bool bMansGun)
	{
		AActor* Squad = Match.MakeTank(Human, ETankSubtype::Tank_Pz38t);
		Match.Hit(Squad, Attacker);
		Match.Pass(LookSeconds);
		(void)Match.LookFor(Attacked);
		Squad = bMansGun ? Match.ManGun(Squad, Human, ETankSubtype::Tank_PzII_F) : Squad;
		Match.Pass(DiesAfterSeconds);
		Match.Lose(Squad);
		return Match.GetName(Match.Triggers->GetAttackerOf(Match.LookFor(Lost)));
	};
	const FString Wanted = Global_GetTankDisplayName(ETankSubtype::Tank_KV_1);
	constexpr bool bMansGun = true;
	TestEqual(TEXT("Control: the attacker of a squad that dies 3 seconds after the hit"), HitAndLose(not bMansGun), Wanted);
	TestEqual(TEXT("The same when the squad has manned a gun in those 3 seconds"), HitAndLose(bMansGun), Wanted);
	return true;
}

// Trigger: "Any unit is attacked: Alarms + 1", or a message. The hint promises at most once every 5 seconds for the same unit. A squad
// that mans a gun under fire counts a second time at once.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack17GunTwiceTest, "RTS.WorldBuilder.Attack17.GunCrewIsAttackedOnce",
	WorldBuilderAttack17AttackersPrivate::Flags)

bool FWorldBuilderAttack17GunTwiceTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack17AttackersPrivate;
	constexpr double SoonSeconds = 1.0;
	constexpr double LaterSeconds = 5.0;
	const FWorldBuilderStatement Attacked = MakeAnyEvent(EKind::AnyAttacked);
	const FMatch Match({Attacked});
	if (not GetIsReady(*this, Match))
	{
		return false;
	}
	const AActor* const Attacker = Match.MakeTank(Enemy, ETankSubtype::Tank_KV_1);
	/** @return How often a unit that is hit once now is told as attacked. */
	const auto CountHit = [&Match, &Attacked, Attacker](const AActor* const Unit, const double AfterSeconds)
	{
		Match.Pass(AfterSeconds);
		Match.Hit(Unit, Attacker);
		return Match.LookForAll(Attacked).Num();
	};
	const AActor* const Stays = Match.MakeTank(Human, ETankSubtype::Tank_Pz38t);
	TestEqual(TEXT("Control: the first hit"), CountHit(Stays, SoonSeconds), 1);
	TestEqual(TEXT("Control: a second hit after 1 second does not count"), CountHit(Stays, SoonSeconds), 0);
	AActor* const Squad = Match.MakeTank(Human, ETankSubtype::Tank_Pz38t);
	TestEqual(TEXT("The first hit on the squad"), CountHit(Squad, SoonSeconds), 1);
	const AActor* const Crew = Match.ManGun(Squad, Human, ETankSubtype::Tank_PzII_F);
	TestEqual(TEXT("Attacks told for a hit 1 second later, when the squad has manned a gun (\"at most every 5 seconds for the same unit\")"),
	          CountHit(Crew, SoonSeconds), 0);
	TestEqual(TEXT("When the fire goes on after those 5 seconds it counts again"), CountHit(Crew, LaterSeconds), 1);
	return true;
}

// Trigger: "The HQ is weakened: if the attacker is a light tank then ..., else ...", with the name of the attacker in a message. First a
// light tank shoots, then a heavy one, which is destroyed in the same half second. The message names the light tank for the last shot.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack17OtherAttackerTest, "RTS.WorldBuilder.Attack17.DeadAttackerIsNotTheOneBefore",
	WorldBuilderAttack17AttackersPrivate::Flags)

bool FWorldBuilderAttack17OtherAttackerTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack17AttackersPrivate;
	const FWorldBuilderStatement Attacked = MakeAnyEvent(EKind::AnyAttacked);
	const FMatch Match({Attacked});
	if (not GetIsReady(*this, Match))
	{
		return false;
	}
	const AActor* const Victim = Match.MakeTank(Human, ETankSubtype::Tank_PzIV_H);
	Match.Hit(Victim, Match.MakeTank(Enemy, ETankSubtype::Tank_Pz38t));
	Match.Pass(LookSeconds);
	const FWorldBuilderStatement Weakened = MakeStatement(EKind::TargetWeakened, Match.LookFor(Attacked));
	const FString First = Global_GetTankDisplayName(ETankSubtype::Tank_Pz38t);
	const FWorldBuilderPlace LightTank = MakeSearch(ESide::Enemy, EType::LightTanks);
	// The runner looks at this event all the time, long before it happens, and always with the number of the look before.
	const int32 Known = Match.Triggers->NoteCause(Weakened, INDEX_NONE);
	TestEqual(TEXT("Control: the first attacker is known"), Match.GetName(Match.Triggers->GetAttackerOf(Known)), First);
	TestTrue(TEXT("Control: it is a light tank"), Match.Triggers->GetDoesFit(Match.Triggers->GetAttackerOf(Known), LightTank));
	AActor* const Second = Match.MakeTank(Enemy, ETankSubtype::Tank_KV_1);
	Match.Hit(Victim, Second);
	Second->Destroy();
	Match.Pass(LookSeconds);
	const int32 Now = Match.Triggers->NoteCause(Weakened, Known);
	const int32 Attacker = Match.Triggers->GetAttackerOf(Now);
	TestNotEqual(TEXT("The name of the attacker, when a KV-1 fired the last shot and is destroyed: that of the tank which shot before it"),
	             Match.GetName(Attacker), First);
	TestFalse(TEXT("\"The attacker is a light tank\" after the shot of a KV-1 that is destroyed"), Match.Triggers->GetDoesFit(Attacker, LightTank));
	return true;
}

// Trigger: "Any unit is destroyed, if the attacker is a unit of the enemy: message 'Avenged ...'." Both tanks shoot each other at the same
// moment. The hint of "A unit matches" says that a destroyed unit is as it was just before, but this attacker is nothing at all.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack17DeadAttackerTest, "RTS.WorldBuilder.Attack17.DeadAttackerIsAsItWas",
	WorldBuilderAttack17AttackersPrivate::Flags)

bool FWorldBuilderAttack17DeadAttackerTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack17AttackersPrivate;
	const FWorldBuilderStatement Lost = MakeAnyEvent(EKind::AnyLost);
	const FMatch Match({Lost});
	if (not GetIsReady(*this, Match))
	{
		return false;
	}
	/** @return The number of who destroyed a tank. */
	const auto Duel = [&Match, &Lost](const bool bBothDie)
	{
		AActor* const Victim = Match.MakeTank(Human, ETankSubtype::Tank_PzIV_H);
		AActor* const Killer = Match.MakeTank(Enemy, ETankSubtype::Tank_Pz38t);
		Match.Hit(Victim, Killer);
		Match.Lose(Victim);
		if (bBothDie)
		{
			Killer->Destroy();
		}
		Match.Pass(LookSeconds);
		return Match.Triggers->GetAttackerOf(Match.LookFor(Lost));
	};
	const FString Wanted = Global_GetTankDisplayName(ETankSubtype::Tank_Pz38t);
	const FWorldBuilderPlace LightTank = MakeSearch(ESide::Enemy, EType::LightTanks);
	constexpr bool bBothDie = true;
	const int32 Survivor = Duel(not bBothDie);
	TestEqual(TEXT("Control: the name of an attacker that lives"), Match.GetName(Survivor), Wanted);
	TestTrue(TEXT("Control: it is a light tank of the enemy"), Match.Triggers->GetDoesFit(Survivor, LightTank));
	const int32 Dead = Duel(bBothDie);
	TestNotEqual(TEXT("The match knows that there was an attacker"), Dead, Nobody);
	TestEqual(TEXT("The name of an attacker that was destroyed at the same moment"), Match.GetName(Dead), Wanted);
	TestTrue(TEXT("\"The attacker is a light tank of the enemy\", for one that was destroyed at the same moment (\"a destroyed unit is as it was "
		"just before\")"), Match.Triggers->GetDoesFit(Dead, LightTank));
	return true;
}

// Trigger: "Any unit is attacked: order all tanks to attack the attacker." One soldier of a squad fires the shot and falls right after it.
// The rest of his squad stands there and shoots on, but the order goes nowhere: "a squad is one unit".
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack17SoldierTest, "RTS.WorldBuilder.Attack17.SquadOutlivesItsMarksman",
	WorldBuilderAttack17AttackersPrivate::Flags)

bool FWorldBuilderAttack17SoldierTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack17AttackersPrivate;
	const FWorldBuilderStatement Attacked = MakeAnyEvent(EKind::AnyAttacked);
	const FMatch Match({Attacked});
	const FObjectProperty* const SquadOfSoldier = FindFProperty<FObjectProperty>(ASquadUnit::StaticClass(), TEXT("M_SquadController"));
	if (not GetIsReady(*this, Match) || not TestNotNull(TEXT("A soldier knows his squad"), SquadOfSoldier))
	{
		return false;
	}
	// The squad has no Blueprint and so no parts of its own; it says so in the log.
	const FQuiet Quiet;
	ASquadController* const Squad = Match.World->SpawnActor<ASquadController>();
	FActorSpawnParameters Anywhere;
	Anywhere.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ASquadUnit* const Marksman = Match.World->SpawnActor<ASquadUnit>(Anywhere);
	if (not TestTrue(TEXT("There is a squad with a soldier"), IsValid(Squad) && IsValid(Marksman)))
	{
		return false;
	}
	(void)FMatch::GiveOwner(*Squad, Enemy);
	(void)FMatch::GiveOwner(*Marksman, Enemy);
	SquadOfSoldier->SetObjectPropertyValue_InContainer(Marksman, Squad);
	/** @return How many units an order about the attacker of a tank that is hit now would find. */
	const auto CountAttackers = [&Match, &Attacked, Marksman](const bool bDies)
	{
		Match.Hit(Match.MakeTank(Human, ETankSubtype::Tank_PzIV_H), Marksman);
		if (bDies)
		{
			(void)Marksman->Destroy();
		}
		Match.Pass(LookSeconds);
		return Match.Mission->CountArrived(Match.Triggers->GetAttackerOf(Match.LookFor(Attacked)));
	};
	constexpr bool bDies = true;
	TestEqual(TEXT("Control: the attacker is one squad"), CountAttackers(not bDies), 1);
	TestEqual(TEXT("The soldier who fired is gone at the next look, his squad is not: units that are \"the attacker\""), CountAttackers(bDies), 1);
	return true;
}

// Trigger: "Any unit is attacked: remember the unit as Hero", and later "if Hero is in the region South". Hero drives from North to South
// and is destroyed there. The hint says that a destroyed unit is as it was just before, but the condition finds it in North.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack17LastPlaceTest, "RTS.WorldBuilder.Attack17.DestroyedUnitIsWhereItDied",
	WorldBuilderAttack17AttackersPrivate::Flags)

bool FWorldBuilderAttack17LastPlaceTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack17AttackersPrivate;
	const FWorldBuilderStatement Attacked = MakeAnyEvent(EKind::AnyAttacked);
	const FMatch Match({Attacked});
	if (not GetIsReady(*this, Match))
	{
		return false;
	}
	AActor* const Unit = Match.MakeTank(Human, ETankSubtype::Tank_PzIV_H, North);
	Match.Hit(Unit, Match.MakeTank(Enemy, ETankSubtype::Tank_KV_1));
	const int32 Cause = Match.LookFor(Attacked);
	const int32 Hero = Match.Triggers->Execute(0, 0, MakeStatement(EKind::SetUnitVariable, Cause));
	const FWorldBuilderPlace InNorth = MakeSearch(ESide::Everybody, EType::Any, NorthKey);
	const FWorldBuilderPlace InSouth = MakeSearch(ESide::Everybody, EType::Any, SouthKey);
	TestTrue(TEXT("Control: it is hit in North"), Match.Triggers->GetDoesFit(Hero, InNorth));
	Unit->SetActorLocation(FVector(South, 0.0));
	TestTrue(TEXT("Control: alive it is in South"), Match.Triggers->GetDoesFit(Hero, InSouth));
	// Several looks at which the match sees where it is.
	for (int32 Look = 0; Look < 4; ++Look)
	{
		Match.Pass(LookSeconds);
		Match.Triggers->BeginLook();
		Match.Triggers->Advance();
	}
	Unit->Destroy();
	TestTrue(TEXT("\"Hero is in South\" after it was destroyed there"), Match.Triggers->GetDoesFit(Hero, InSouth));
	TestFalse(TEXT("\"Hero is in North\" after it was destroyed in South"), Match.Triggers->GetDoesFit(Hero, InNorth));
	TestTrue(TEXT("\"The attacked unit is in South\", asked after a wait by the run that the hit began"),
	         Match.Triggers->GetDoesFit(Cause, InSouth));
	return true;
}

// Trigger: "A unit is trained: ..." for one kind of unit. The match knows only what is trained, not yet the unit, and has to come to the
// same kinds as for units that stand on the map: "Vehicles: everything that drives, also trucks and harvesters".
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack17TrainedTest, "RTS.WorldBuilder.Attack17.TrainedUnitsHaveTheirKind",
	WorldBuilderAttack17AttackersPrivate::Flags)

bool FWorldBuilderAttack17TrainedTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack17AttackersPrivate;
	struct FCase
	{
		const TCHAR* Name;
		FTrainingOption Option;
		TArray<EType> Types;
	};
	const auto MakeOption = [](const EAllUnitType Type, const auto Subtype) { return FTrainingOption(Type, static_cast<uint8>(Subtype)); };
	const TArray<FCase> Cases = {
		{TEXT("KV-1"), MakeOption(EAllUnitType::UNType_Tank, ETankSubtype::Tank_KV_1),
			{EType::Any, EType::HeavyTanks, EType::Vehicles, EType::Tanks}},
		{TEXT("Puma"), MakeOption(EAllUnitType::UNType_Tank, ETankSubtype::Tank_Puma), {EType::Any, EType::ArmoredCars, EType::Vehicles}},
		{TEXT("harvester"), MakeOption(EAllUnitType::UNType_Harvester, 0), {EType::Any, EType::Vehicles}},
		{TEXT("truck"), MakeOption(EAllUnitType::UNType_Nomadic, ENomadicSubtype::Nomadic_GerBarracks), {EType::Any, EType::Vehicles}},
		{TEXT("scavengers"), MakeOption(EAllUnitType::UNType_Squad, ESquadSubtype::Squad_Ger_Scavengers), {EType::Any, EType::Infantry}},
		{TEXT("Pak 40"), MakeOption(EAllUnitType::UNType_Squad, ESquadSubtype::Squad_Ger_PaK40), {EType::Any, EType::TeamWeapons}},
		{TEXT("Ju 87"), MakeOption(EAllUnitType::UNType_Aircraft, EAircraftSubtype::Aircraft_Ju87), {EType::Any, EType::Aircraft}}};
	FWorldBuilderStatement Trained = MakeAnyEvent(EKind::UnitTrained);
	Trained.Stage = EWorldBuilderStage::Finished;
	const FMatch Match({Trained});
	if (not GetIsReady(*this, Match))
	{
		return false;
	}
	AActor* const Trainer = Match.MakeTank(Human, ETankSubtype::Tank_None);
	for (const FCase& Case : Cases)
	{
		AActor* const Unit = Match.MakeTank(Human, ETankSubtype::Tank_None);
		URTSMatchEventSubsystem::ReportTraining(Trainer, Case.Option, ERTSMatchEventStage::Finished, Unit);
		Unit->Destroy();
		Match.Triggers->BeginLook();
		for (const EType Type : {EType::Any, EType::Infantry, EType::TeamWeapons, EType::ArmoredCars, EType::LightTanks, EType::MediumTanks,
			EType::HeavyTanks, EType::Aircraft, EType::Vehicles, EType::Tanks})
		{
			constexpr bool bNotes = true;
			Trained.Place = MakeSearch(ESide::Players, Type);
			const TArray<int32> Numbers = Match.Triggers->ListHappened(Trained, bNotes);
			const FString What = FString::Printf(TEXT("a trained %s and search type %d"), Case.Name, static_cast<int32>(Type));
			TestEqual(TEXT("Times that the event happens for ") + What, Numbers.Num(), Case.Types.Contains(Type) ? 1 : 0);
			const bool bFits = Numbers.IsEmpty() || Match.Triggers->GetDoesFit(Numbers[0], Trained.Place);
			TestTrue(TEXT("The trained unit still matches after its death: ") + What, bFits);
		}
	}
	return true;
}

namespace WorldBuilderAttack17AttackersPrivate
{
	constexpr int32 Seed = 1717;

	/** One unit of the player, also after it is gone, and what a trigger has to know about it. */
	struct FTarget
	{
		AActor* Unit = nullptr;
		ETankSubtype Tank = ETankSubtype::Tank_None;
		double CountedSeconds = -1000.0;
		double HitSeconds = -1000.0;
		FString Attacker;
	};

	/** A long fight, and next to it plain lists of what the triggers have to be told. */
	struct FBattle
	{
		const FMatch& Match;
		FRandomStream Random;
		TArray<AActor*> Attackers;
		// Those that are gone stay in it.
		TArray<FTarget> Targets;
		// The places in Targets of those that live.
		TArray<int32> Living;
		TArray<int32> Attacked;
		TArray<int32> Lost;
		int32 Crews = 0;
		// What happened since the look before.
		FString Script;

		explicit FBattle(const FMatch& InMatch)
			: Match(InMatch)
			, Random(Seed)
		{
			for (const ETankSubtype Tank : {ETankSubtype::Tank_KV_1, ETankSubtype::Tank_KV_2, ETankSubtype::Tank_T34_76, ETankSubtype::Tank_T34_85})
			{
				Attackers.Add(Match.MakeTank(Enemy, Tank));
			}
			for (const ETankSubtype Tank : {ETankSubtype::Tank_Pz38t, ETankSubtype::Tank_PzII_F, ETankSubtype::Tank_PzIII_J,
				ETankSubtype::Tank_PzIV_H, ETankSubtype::Tank_Tiger})
			{
				AddTarget(Tank);
			}
		}

		double GetNow() const { return Match.World->GetTimeSeconds(); }

		void AddTarget(const ETankSubtype Tank)
		{
			FTarget& Target = Targets.AddDefaulted_GetRef();
			Target.Tank = Tank;
			Target.Unit = Match.MakeTank(Human, Tank);
			Living.Add(Targets.Num() - 1);
		}

		void HitOne(const int32 Index)
		{
			constexpr double SecondsBetweenHits = 5.0;
			FTarget& Target = Targets[Index];
			const AActor* const Attacker = Attackers[Random.RandRange(0, Attackers.Num() - 1)];
			bool bHasName = false;
			Target.Attacker = Attacker->FindComponentByClass<URTSComponent>()->GetDisplayName(bHasName);
			Target.HitSeconds = GetNow();
			if (GetNow() - Target.CountedSeconds >= SecondsBetweenHits)
			{
				Target.CountedSeconds = GetNow();
				Attacked.Add(Index);
			}
			Match.Hit(Target.Unit, Attacker);
			Script += FString::Printf(TEXT(" %s hits %s;"), *Target.Attacker, *GetName(Index));
		}

		/** One thing that happens in the fight. */
		void Step()
		{
			constexpr double StepSeconds = 0.25;
			constexpr int32 Dice = 20;
			constexpr int32 LossUpTo = 2;
			constexpr int32 GunUpTo = 4;
			constexpr int32 QuietUpTo = 10;
			Match.Pass(StepSeconds * Random.RandRange(0, 3));
			const int32 Thrown = Random.RandRange(1, Dice);
			const int32 Index = Living[Random.RandRange(0, Living.Num() - 1)];
			if (Thrown <= LossUpTo)
			{
				Script += FString::Printf(TEXT(" %s is lost;"), *GetName(Index));
				Lost.Add(Index);
				Match.Lose(Targets[Index].Unit);
				Living.Remove(Index);
				AddTarget(Targets[Index].Tank);
				return;
			}
			if (Thrown <= GunUpTo)
			{
				Script += FString::Printf(TEXT(" %s mans a gun;"), *GetName(Index));
				Targets[Index].Unit = Match.ManGun(Targets[Index].Unit, Human, Targets[Index].Tank);
				++Crews;
				return;
			}
			if (Thrown > QuietUpTo)
			{
				HitOne(Index);
			}
		}

		FString GetName(const int32 Index) const { return Global_GetTankDisplayName(Targets[Index].Tank); }

		/** @return "unit by attacker" for each, as it has to be told at this moment. */
		FString DescribeWanted(const TArray<int32>& Indices) const
		{
			constexpr double AttackerSeconds = 10.0;
			FString Words;
			for (const int32 Index : Indices)
			{
				const bool bIsKnown = GetNow() - Targets[Index].HitSeconds <= AttackerSeconds;
				Words += FString::Printf(TEXT("[%s by %s]"), *GetName(Index), bIsKnown ? *Targets[Index].Attacker : TEXT("nobody"));
			}
			return Words;
		}

		/** @return The same as the triggers are told it. */
		FString DescribeTold(const FWorldBuilderStatement& Event) const
		{
			constexpr bool bNotes = true;
			FString Words;
			for (const int32 Number : Match.Triggers->ListHappened(Event, bNotes))
			{
				const int32 Attacker = Match.Triggers->GetAttackerOf(Number);
				const FString Who = Attacker == Nobody ? FString(TEXT("nobody")) : Match.GetName(Attacker);
				Words += FString::Printf(TEXT("[%s by %s]"), *Match.GetName(Number), *Who);
				Match.Triggers->ForgetCause(Number);
			}
			return Words;
		}
	};
}

// A long fight in which squads are hit, man guns, are lost and replaced by others. Every hit and every loss that a trigger is told of has
// to be about the right unit and the right attacker, whatever came before it.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack17BattleTest, "RTS.WorldBuilder.Attack17.FightAgainstModel",
	WorldBuilderAttack17AttackersPrivate::Flags)

bool FWorldBuilderAttack17BattleTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack17AttackersPrivate;
	constexpr int32 Looks = 500;
	constexpr int32 StepsPerLook = 4;
	const FWorldBuilderStatement Attacked = MakeAnyEvent(EKind::AnyAttacked);
	const FWorldBuilderStatement Lost = MakeAnyEvent(EKind::AnyLost);
	const FMatch Match({Attacked, Lost});
	if (not GetIsReady(*this, Match))
	{
		return false;
	}
	FBattle Battle(Match);
	int32 Told = 0;
	for (int32 Look = 0; Look < Looks; ++Look)
	{
		for (int32 Step = 0; Step < StepsPerLook; ++Step)
		{
			Battle.Step();
		}
		Match.Triggers->BeginLook();
		const FString WantedWords = Battle.DescribeWanted(Battle.Attacked) + TEXT(" lost ") + Battle.DescribeWanted(Battle.Lost);
		const FString ToldWords = Battle.DescribeTold(Attacked) + TEXT(" lost ") + Battle.DescribeTold(Lost);
		if (WantedWords != ToldWords)
		{
			AddError(FString::Printf(TEXT("Seed %d, look %d:%s\nhas to be told as: attacked %s\nbut is told as: attacked %s"), Seed, Look,
			                         *Battle.Script, *WantedWords, *ToldWords));
			return false;
		}
		Told += Battle.Attacked.Num() + Battle.Lost.Num();
		Battle.Attacked.Reset();
		Battle.Lost.Reset();
		Battle.Script.Reset();
		Match.Triggers->Advance();
	}
	TestTrue(FString::Printf(TEXT("The test means something: %d things told, %d squads manned a gun"), Told, Battle.Crews),
	         Told > Looks / 2 && Battle.Crews > StepsPerLook);
	return true;
}

#endif
