// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertTalk.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"
#include "RTS_Survival/Missions/Velbert/Hud/VelbertHudModel.h"

namespace VelbertTalkPrivate
{
	// Seconds on the mission clock from the trigger to the line.
	constexpr float OrdersClock = 2.f;
	constexpr float LatestOrdersClock = 30.f;
	constexpr float BunkerReminderClock = 330.f;
	// A film may start with the event; the clock then waits, and the line comes behind the film.
	constexpr float AfterFilm = 2.f;
	// Four seconds after the film of the first lie comes the one of the howitzers; the next task follows behind both.
	constexpr float Lie2GoDelay = 7.f;
	// By then the radio has told that the howitzers drive.
	constexpr float Lie3GoDelay = 8.f;
	constexpr float BlackoutPriceDelay = 2.f;
	constexpr float MagpieDelay = 10.f;
	constexpr float WrecksDelay = 50.f;
	constexpr float PostHintDelay = 4.f;
	constexpr float PhotosDelay = 10.f;
	constexpr float ColumnRideDelay = 10.f;
	constexpr float HillDelay = 4.f;
	constexpr float ColumnLeavesDelay = 8.f;
	constexpr float ScheinDelay = 60.f;
	constexpr float BasketHintDelay = 70.f;
	constexpr float KotthausDelay = 14.f;

	constexpr float TooGoodSeconds = 90.f;
	constexpr float TooGoodRise = 10.f;
	// The gasometer is the fourth dummy of every lie.
	constexpr int32 Gasometer = 4;
	// States of a fire basket.
	constexpr int32 BasketBurns = 1;
	constexpr int32 GrowthLives = 2;
	constexpr int32 GrowthIsDry = 3;
	// The first growth has a film.
	constexpr int32 GrowthsWithFilm = 1;

	constexpr float BridgeHintStageClock = 60.f;
	constexpr float ColumnDarkStageClock = 10.f;
	constexpr float LongDarkSeconds = 90.f;
	constexpr float OutshoneSeconds = 20.f;
	constexpr float HalfConviction = 0.5f;
	constexpr float ThreeMinutes = 180.f;
	constexpr float OneMinute = 60.f;
	// An announcement this much earlier than usual comes from the observation post.
	constexpr float EarlyMargin = 1.f;
	constexpr int32 PostHintFlights = 2;
	constexpr int32 TruckHintTrucks = 2;
	// The guns leave their first place in a film, the second one by radio.
	constexpr int32 LastGunPlace = 2;

	// Variants of the line for a repaired tank.
	constexpr int32 FirstTankLine = 0;
	constexpr int32 PantherLine = 1;
	constexpr int32 OtherTankLine = 2;
	constexpr int32 OtherTankLines = 2;

	const TCHAR* const Prefix = TEXT("Velbert_");

	bool GetStartsWithAny(const FString& Name, const TArray<const TCHAR*>& Starts)
	{
		return Starts.ContainsByPredicate([&Name](const TCHAR* const Start) { return Name.StartsWith(Start); });
	}

	bool GetIsPanther(const ETankSubtype Tank)
	{
		return Tank == ETankSubtype::Tank_PantherD || Tank == ETankSubtype::Tank_PantherG || Tank == ETankSubtype::Tank_PantherII;
	}

	bool GetRisesPast(const float Before, const float Now, const float Mark)
	{
		return Before < Mark && Now >= Mark;
	}

	bool GetFallsPast(const float Before, const float Now, const float Mark)
	{
		return Before > Mark && Now <= Mark;
	}
}

void FVelbertTalk::Begin(const FVelbertNumbers& Numbers, const FVelbertState& State, const FVelbertTalkFacts& Facts)
{
	using namespace VelbertTalkPrivate;
	M_Numbers = Numbers;
	M_LastState = State;
	M_LastFacts = Facts;
	M_Clock = State.Clock;
	M_DarkSince = State.Clock;
	M_NotBelievedSince = State.Clock;
	const bool bIsAtStart = State.Stage == EVelbertStageId::DarkStart;
	bM_HasGivenOrders = not bIsAtStart || State.Clock > LatestOrdersClock;
	bM_KnowsBlackout = not bIsAtStart || State.bIsDark;
}

int32 FVelbertTalk::GetNumber(const FName Group) const
{
	if (Group == TEXT("Velbert_Half_Dead"))
	{
		return M_LastState.GetActiveLie();
	}
	if (Group == TEXT("Velbert_Mill_Lost"))
	{
		return FVelbertState::MillCount - M_LastState.CountStandingMills() - 1;
	}
	if (Group == TEXT("Velbert_TankRepaired"))
	{
		return GetTankVariant();
	}
	return Group == TEXT("Velbert_Death_Again") ? M_GrowthsFreed - VelbertTalkPrivate::GrowthsWithFilm - 1 : INDEX_NONE;
}

TSet<int32> FVelbertTalk::FindPanthers(const FVelbertUnits& Tanks)
{
	TSet<int32> Numbers;
	for (int32 Index = 0; Index < Tanks.Units.Num(); ++Index)
	{
		if (VelbertTalkPrivate::GetIsPanther(Tanks.Units[Index].VehicleSubtype))
		{
			Numbers.Add(Index + 1);
		}
	}
	return Numbers;
}

int32 FVelbertTalk::GetTankVariant() const
{
	using namespace VelbertTalkPrivate;
	if (M_LastTank <= 1)
	{
		return FirstTankLine;
	}
	if (M_Panthers.Contains(M_LastTank))
	{
		return PantherLine;
	}
	// Counted from the numbers, so a checkpoint goes on with the right one.
	int32 OthersBefore = 0;
	for (int32 Tank = 2; Tank < M_LastTank; ++Tank)
	{
		OthersBefore += M_Panthers.Contains(Tank) ? 0 : 1;
	}
	return OtherTankLine + OthersBefore % OtherTankLines;
}

FName FVelbertTalk::GetFollowUp(const FName Group)
{
	if (Group == TEXT("Velbert_Hill_1"))
	{
		return TEXT("Velbert_Hill_2");
	}
	if (Group == TEXT("Velbert_Hill_2"))
	{
		return TEXT("Velbert_Hill_3");
	}
	if (Group == TEXT("Velbert_Bunker_Taken"))
	{
		return TEXT("Velbert_Lie1_HowTo");
	}
	if (Group == TEXT("Velbert_Lie2_Go"))
	{
		return TEXT("Velbert_Forward_Base");
	}
	if (Group == TEXT("Velbert_Lie3_Go"))
	{
		return TEXT("Velbert_Lie3_Road");
	}
	return Group == TEXT("Velbert_Photos_1") ? FName(TEXT("Velbert_Photos_2")) : FName();
}

void FVelbertTalk::Say(const FName Group, const float DelaySeconds)
{
	if (not Group.IsNone())
	{
		M_Due.Add({Group, M_Clock + DelaySeconds});
	}
}

void FVelbertTalk::SayForLie(const TCHAR* const Start, const EVelbertPlace Place, const TCHAR* const End)
{
	const int32 Lie = FVelbertState::GetLieOfPlace(Place);
	if (Lie != INDEX_NONE)
	{
		Say(FName(*FString::Printf(TEXT("%s%d%s"), Start, Lie + 1, End)));
	}
}

TArray<FName> FVelbertTalk::TakeDue(const float Clock)
{
	TArray<FName> Groups;
	for (const FDue& Due : M_Due)
	{
		if (Due.Clock <= Clock && GetIsStillTrue(Due.Group))
		{
			Groups.Add(Due.Group);
		}
	}
	M_Due.RemoveAll([Clock](const FDue& Due) { return Due.Clock <= Clock; });
	return Groups;
}

// ---------------------------------------------------------------------------------------------------------------------
// Is it still true?
// ---------------------------------------------------------------------------------------------------------------------

bool FVelbertTalk::GetIsStillTrue(const FName Group) const
{
	const FString Name = Group.ToString().RightChop(FCString::Strlen(VelbertTalkPrivate::Prefix));
	return GetIsStillTrue_Stage(Name) && GetIsStillTrue_Lie(Name) && GetIsStillTrue_Spotter(Name) && GetIsStillTrue_Salvo(Name);
}

bool FVelbertTalk::GetIsStillTrue_Stage(const FString& Name) const
{
	using namespace VelbertTalkPrivate;
	const EVelbertStageId Stage = M_LastState.Stage;
	if (Name == TEXT("Column_Dark") && M_LastState.bIsDark)
	{
		return false;
	}
	if (GetStartsWithAny(Name, {TEXT("Column_"), TEXT("Clue_"), TEXT("Hill_")}))
	{
		return Stage == EVelbertStageId::GoHome;
	}
	if (Name.StartsWith(TEXT("Hold_")))
	{
		return Stage == EVelbertStageId::HoldWorkshop;
	}
	if (GetStartsWithAny(Name, {TEXT("Orders"), TEXT("Bunker_Reminder")}))
	{
		return Stage == EVelbertStageId::DarkStart;
	}
	if (GetStartsWithAny(Name, {TEXT("Lie3_Go"), TEXT("Lie3_Road"), TEXT("Kotthaus_1943")}))
	{
		return Stage == EVelbertStageId::Lie3;
	}
	return not GetStartsWithAny(Name, {TEXT("Lie2_Go"), TEXT("Forward_Base"), TEXT("Bridge_Hint")}) || Stage == EVelbertStageId::Lie2;
}

bool FVelbertTalk::GetIsStillTrue_Lie(const FString& Name) const
{
	using namespace VelbertTalkPrivate;
	const int32 Lie = M_LastState.GetActiveLie();
	if (Name == TEXT("Bridge_Hint"))
	{
		return not M_LastState.bIsBridgeMended;
	}
	if (Name == TEXT("Post_Hint"))
	{
		return Lie != INDEX_NONE && not M_LastState.GetIsSiteDone(EVelbertSite::ObservationPost);
	}
	if (GetStartsWithAny(Name, {TEXT("Attack_1"), TEXT("Attack_2"), TEXT("Attack_3")}))
	{
		return Name == FString::Printf(TEXT("Attack_%d"), Lie + 1);
	}
	return Lie != INDEX_NONE || not GetStartsWithAny(Name, {TEXT("Attack_Again"), TEXT("LastHall"), TEXT("TooGood"), TEXT("Half_Dead"),
	                                                        TEXT("Wrecks"), TEXT("Truck_Hint"), TEXT("Basket_Hint")});
}

bool FVelbertTalk::GetIsStillTrue_Spotter(const FString& Name) const
{
	using namespace VelbertTalkPrivate;
	if (Name == TEXT("Outshone"))
	{
		return M_LastFacts.bIsLieOutshone;
	}
	if (GetStartsWithAny(Name, {TEXT("Plane_"), TEXT("First_Plane")}))
	{
		return M_LastState.Flight.bIsAnnounced || M_LastState.Flight.bIsFlying;
	}
	if (Name == TEXT("Blackout_Off"))
	{
		return not M_LastState.bIsDark;
	}
	return M_LastState.bIsDark || not GetStartsWithAny(Name, {TEXT("Blackout_"), TEXT("RepairPaused")});
}

bool FVelbertTalk::GetIsStillTrue_Salvo(const FString& Name) const
{
	if (Name == TEXT("Guns_Near"))
	{
		return not M_LastState.Guns.bIsDestroyed && not M_LastState.bIsLieBroken;
	}
	const EVelbertPlace Target = M_LastFacts.ShellsOn != EVelbertPlace::None ? M_LastFacts.ShellsOn : M_LastState.Guns.Target;
	if (Name == TEXT("Salvo_Workshop"))
	{
		return Target == EVelbertPlace::Workshop;
	}
	return Name != TEXT("Salvo_Lie") || M_LastFacts.LiesWithUnits.Contains(Target);
}

// ---------------------------------------------------------------------------------------------------------------------
// Events
// ---------------------------------------------------------------------------------------------------------------------

void FVelbertTalk::Hear(const FVelbertEvent& Event, const FVelbertState& State)
{
	using namespace VelbertTalkPrivate;
	M_Clock = State.Clock;
	switch (Event.Type)
	{
	case EVelbertEventType::StageStarted: Hear_Stage(Event.Stage);
		break;
	case EVelbertEventType::FlightAnnounced: Hear_Announced(Event, State);
		break;
	case EVelbertEventType::FlightStarted: bM_HasReport = false;
		break;
	case EVelbertEventType::PlaceReported: Hear_Report(Event.Place);
		break;
	case EVelbertEventType::FlightOver: Hear_FlightOver(State);
		break;
	case EVelbertEventType::SalvoAimed: Hear_Salvo(Event.Place);
		break;
	// In the last stage nothing is in reach any more; the clue counts there.
	case EVelbertEventType::NothingToShell: Say(Event.Stage == EVelbertStageId::GoHome ? FName() : FName(TEXT("Velbert_No_Guns")));
		break;
	case EVelbertEventType::BlackoutChanged: Hear_Blackout(Event.Number != 0);
		break;
	case EVelbertEventType::LieSwitched: Hear_Lie(Event);
		break;
	case EVelbertEventType::DummyRaised: Say(TEXT("Velbert_Hall_Raised"));
		break;
	case EVelbertEventType::DummyLost: Hear_DummyLost(Event, State);
		break;
	case EVelbertEventType::GunsLeave: Say(Event.Number == LastGunPlace ? FName(TEXT("Velbert_Guns_2")) : FName(), AfterFilm);
		break;
	case EVelbertEventType::AttackDeparts: Hear_Attack(Event);
		break;
	case EVelbertEventType::TruckDeparts: Hear_Truck(State);
		break;
	case EVelbertEventType::TruckLost: Say(TEXT("Velbert_Truck_Lost"));
		break;
	case EVelbertEventType::SiteDone: Hear_Site(Event.Site);
		break;
	// With the last one the mission is lost, and the film says so.
	case EVelbertEventType::MillLost: Say(State.CountStandingMills() > 0 ? FName(TEXT("Velbert_Mill_Lost")) : FName());
		break;
	default: Hear_End(Event);
		break;
	}
}

void FVelbertTalk::Hear_End(const FVelbertEvent& Event)
{
	using namespace VelbertTalkPrivate;
	switch (Event.Type)
	{
	// The grandmother remembers 1943, when nobody marches on the hill.
	case EVelbertEventType::SalvoFired:
		Say(Event.Place == EVelbertPlace::Lie3 && M_LastFacts.Attackers == 0 ? FName(TEXT("Velbert_Kotthaus_1943")) : FName(), KotthausDelay);
		break;
	case EVelbertEventType::ColumnAnnounced: Say(TEXT("Velbert_Column_Warning"), AfterFilm);
		break;
	case EVelbertEventType::ColumnEnters: Say(TEXT("Velbert_Column_Magpie"), ColumnRideDelay);
		break;
	case EVelbertEventType::ClueFound: Hear_Clue(Event);
		break;
	// What was due about the lies and the column is over.
	case EVelbertEventType::LieBroken:
		M_Due.Reset();
		Say(TEXT("Velbert_Hold_Go"), AfterFilm);
		break;
	// RepairPaused says nothing at once: the line about the blackout and its price comes at the same moment (see Watch_Blackout).
	case EVelbertEventType::TankRepaired: Hear_Tank(Event.Number);
		break;
	// The end has its film; nothing else may talk into it.
	case EVelbertEventType::Won:
	case EVelbertEventType::Lost: M_Due.Reset();
		break;
	default:
		break;
	}
}

void FVelbertTalk::Hear_Stage(const EVelbertStageId Stage)
{
	using namespace VelbertTalkPrivate;
	if (Stage == EVelbertStageId::Lie2)
	{
		Say(TEXT("Velbert_Lie2_Go"), Lie2GoDelay);
	}
	if (Stage == EVelbertStageId::Lie3)
	{
		Say(TEXT("Velbert_Lie3_Go"), Lie3GoDelay);
	}
}

void FVelbertTalk::Hear_Announced(const FVelbertEvent& Event, const FVelbertState& State)
{
	using namespace VelbertTalkPrivate;
	const bool bIsFirst = State.Stage == EVelbertStageId::DarkStart && M_FlightsOver == 0;
	if (bIsFirst && not State.bIsDark)
	{
		Say(TEXT("Velbert_First_Plane"));
		return;
	}
	if (Event.Value > M_Numbers.Flights.AnnounceSeconds + EarlyMargin)
	{
		Say(TEXT("Velbert_Plane_Early"));
		return;
	}
	const TArray<EVelbertPlace> Over = VelbertHudModel::FindPlacesUnder(M_Numbers, Event.Number);
	if (Over.Num() > 1)
	{
		Say(TEXT("Velbert_Plane_Row"));
		return;
	}
	if (Over.Contains(EVelbertPlace::Workshop))
	{
		Say(TEXT("Velbert_Plane_Workshop"));
		return;
	}
	SayForLie(TEXT("Velbert_Plane_Lie"), Over.IsEmpty() ? EVelbertPlace::None : Over[0]);
}

void FVelbertTalk::Hear_Report(const EVelbertPlace Place)
{
	bM_HasReport = true;
	const bool bIsWorkshop = Place == EVelbertPlace::Workshop;
	if (not bIsWorkshop && FVelbertState::GetLieOfPlace(Place) == INDEX_NONE)
	{
		return;
	}
	Say(bIsWorkshop ? TEXT("Velbert_Report_Workshop") : TEXT("Velbert_Report_Lie"));
	Say(TEXT("Velbert_Magpie_Who"), VelbertTalkPrivate::MagpieDelay);
}

void FVelbertTalk::Hear_FlightOver(const FVelbertState& State)
{
	using namespace VelbertTalkPrivate;
	++M_FlightsOver;
	if (not bM_HasReport)
	{
		Say(TEXT("Velbert_Report_Nothing"));
	}
	bM_HasReport = false;
	const bool bCanTakePost = State.GetIsSiteDone(EVelbertSite::ControlBunker) && not State.GetIsSiteDone(EVelbertSite::ObservationPost)
		&& State.GetActiveLie() != INDEX_NONE;
	// The cue is said once, so a later flight does it when the second one came too early.
	if (M_FlightsOver >= PostHintFlights && bCanTakePost)
	{
		Say(TEXT("Velbert_Post_Hint"), PostHintDelay);
	}
}

void FVelbertTalk::Hear_Salvo(const EVelbertPlace Place)
{
	if (Place == EVelbertPlace::Workshop)
	{
		Say(TEXT("Velbert_Salvo_Workshop"));
		return;
	}
	if (M_LastFacts.LiesWithUnits.Contains(Place))
	{
		Say(TEXT("Velbert_Salvo_Lie"));
	}
}

void FVelbertTalk::Hear_Blackout(const bool bIsDark)
{
	M_DarkSince = M_Clock;
	if (bIsDark && not bM_KnowsBlackout)
	{
		bM_KnowsBlackout = true;
		Say(TEXT("Velbert_Blackout_Price"), VelbertTalkPrivate::BlackoutPriceDelay);
		return;
	}
	Say(bIsDark ? TEXT("Velbert_Blackout_On") : TEXT("Velbert_Blackout_Off"));
}

void FVelbertTalk::Hear_Lie(const FVelbertEvent& Event)
{
	if (Event.Number == 0)
	{
		return;
	}
	SayForLie(TEXT("Velbert_Lie"), Event.Place, TEXT("_Lit"));
	if (Event.Place == EVelbertPlace::Lie1)
	{
		Say(TEXT("Velbert_Wrecks"), VelbertTalkPrivate::WrecksDelay);
		Say(M_LastFacts.BasketStates.IsEmpty() ? FName() : FName(TEXT("Velbert_Basket_Hint")), VelbertTalkPrivate::BasketHintDelay);
	}
}

void FVelbertTalk::Hear_DummyLost(const FVelbertEvent& Event, const FVelbertState& State)
{
	const int32 Lie = FVelbertState::GetLieOfPlace(Event.Place);
	// When the lie falls with it, the film tells.
	if (not State.Lies.IsValidIndex(Lie) || State.Lies[Lie].bHasFallen)
	{
		return;
	}
	if (State.Lies[Lie].CountStanding() == 0)
	{
		Say(TEXT("Velbert_LastHall"));
		return;
	}
	const bool bIsNews = Event.Number == VelbertTalkPrivate::Gasometer && not bM_KnowsGasometer;
	bM_KnowsGasometer |= bIsNews;
	Say(bIsNews ? TEXT("Velbert_Gasometer_Hit") : TEXT("Velbert_Hall_Hit"));
}

void FVelbertTalk::Hear_Attack(const FVelbertEvent& Event)
{
	if (Event.Number > 1)
	{
		Say(TEXT("Velbert_Attack_Again"));
		return;
	}
	SayForLie(TEXT("Velbert_Attack_"), Event.Place);
}

void FVelbertTalk::Hear_Truck(const FVelbertState& State)
{
	++M_TrucksSent;
	if (M_TrucksSent == VelbertTalkPrivate::TruckHintTrucks && State.Guns.TrucksLost == 0)
	{
		Say(TEXT("Velbert_Truck_Hint"));
	}
}

void FVelbertTalk::Hear_Site(const EVelbertSite Site)
{
	switch (Site)
	{
	case EVelbertSite::ControlBunker:
		Say(TEXT("Velbert_Bunker_Taken"));
		Say(TEXT("Velbert_Schein"), VelbertTalkPrivate::ScheinDelay);
		break;
	case EVelbertSite::ObservationPost:
		Say(TEXT("Velbert_Post_Taken"));
		Say(TEXT("Velbert_Photos_1"), VelbertTalkPrivate::PhotosDelay);
		break;
	case EVelbertSite::BombGraveyard: Say(TEXT("Velbert_Dud"));
		break;
	}
}

void FVelbertTalk::Hear_Tank(const int32 Number)
{
	M_LastTank = Number;
	Say(Number >= M_Numbers.Repair.MostTanks ? FName(TEXT("Velbert_LastTank")) : FName(TEXT("Velbert_TankRepaired")));
}

void FVelbertTalk::Hear_Clue(const FVelbertEvent& Event)
{
	const int32 Left = M_Numbers.Column.CluesToBreak - Event.Number;
	if (Left <= 0)
	{
		// The lie breaks now, and that has a film.
		return;
	}
	const bool bIsUnit = Event.Clue == EVelbertClue::UnitSeen || Event.Clue == EVelbertClue::Attacked;
	Say(bIsUnit ? TEXT("Velbert_Clue_Seen") : TEXT("Velbert_Clue_Light"));
	if (Left == 1)
	{
		Say(TEXT("Velbert_Clue_Two"));
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// State and map
// ---------------------------------------------------------------------------------------------------------------------

void FVelbertTalk::Watch(const FVelbertState& State, const FVelbertTalkFacts& Facts)
{
	M_Clock = State.Clock;
	if (State.GetIsOver())
	{
		return;
	}
	Watch_Start(State);
	Watch_Lie(State);
	Watch_Flight(Facts);
	Watch_Blackout(State, Facts);
	Watch_Column(State);
	Watch_Attacks(Facts);
	Watch_TooGood(State, Facts);
	Watch_Baskets(Facts);
	Watch_Ride(State, Facts);
	M_LastState = State;
	M_LastFacts = Facts;
}

void FVelbertTalk::Watch_Start(const FVelbertState& State)
{
	using namespace VelbertTalkPrivate;
	if (not bM_HasGivenOrders && State.Clock >= OrdersClock)
	{
		bM_HasGivenOrders = true;
		Say(TEXT("Velbert_Orders"));
	}
	const bool bIsReminderDue = GetRisesPast(M_LastState.Clock, State.Clock, BunkerReminderClock);
	if (bIsReminderDue && not State.GetIsSiteDone(EVelbertSite::ControlBunker))
	{
		Say(TEXT("Velbert_Bunker_Reminder"));
	}
}

void FVelbertTalk::Watch_Lie(const FVelbertState& State)
{
	using namespace VelbertTalkPrivate;
	const int32 Lie = State.GetActiveLie();
	if (Lie == INDEX_NONE || M_LastState.Stage != State.Stage)
	{
		return;
	}
	const float Half = M_Numbers.Conviction.Full * HalfConviction;
	if (GetRisesPast(M_LastState.Lies[Lie].Conviction, State.Lies[Lie].Conviction, Half))
	{
		Say(TEXT("Velbert_Half_Dead"));
	}
	const bool bIsHintDue = GetRisesPast(M_LastState.StageClock, State.StageClock, BridgeHintStageClock);
	if (State.Stage == EVelbertStageId::Lie2 && bIsHintDue && not State.bIsBridgeMended)
	{
		Say(TEXT("Velbert_Bridge_Hint"));
	}
}

void FVelbertTalk::Watch_Flight(const FVelbertTalkFacts& Facts)
{
	const bool bIsSoon = VelbertTalkPrivate::GetFallsPast(M_LastFacts.SecondsToFlight, Facts.SecondsToFlight, VelbertTalkPrivate::OutshoneSeconds);
	const bool bIsPlaneComing = bIsSoon && Facts.SecondsToFlight >= 0.f;
	if (bIsPlaneComing && Facts.bIsLieOutshone)
	{
		Say(TEXT("Velbert_Outshone"));
	}
}

void FVelbertTalk::Watch_Blackout(const FVelbertState& State, const FVelbertTalkFacts& Facts)
{
	// While the column is about, dark is right however long it lasts.
	const bool bIsDarkForNothing = State.bIsDark && State.Stage != EVelbertStageId::GoHome && not State.Flight.bIsAnnounced
		&& not State.Flight.bIsFlying;
	if (bIsDarkForNothing && State.Clock - M_DarkSince >= VelbertTalkPrivate::LongDarkSeconds)
	{
		M_DarkSince = State.Clock;
		Say(Facts.bIsTankInWork ? TEXT("Velbert_RepairPaused") : TEXT("Velbert_Blackout_Long"));
	}
}

void FVelbertTalk::Watch_Column(const FVelbertState& State)
{
	using namespace VelbertTalkPrivate;
	if (M_LastState.Stage != State.Stage)
	{
		return;
	}
	const bool bIsDarkDue = GetRisesPast(M_LastState.StageClock, State.StageClock, ColumnDarkStageClock);
	if (State.Stage == EVelbertStageId::GoHome && bIsDarkDue && not State.bIsDark)
	{
		Say(TEXT("Velbert_Column_Dark"));
	}
	if (State.Stage != EVelbertStageId::HoldWorkshop)
	{
		return;
	}
	if (GetFallsPast(M_LastState.HoldLeft, State.HoldLeft, ThreeMinutes))
	{
		Say(TEXT("Velbert_Hold_Three"));
	}
	if (GetFallsPast(M_LastState.HoldLeft, State.HoldLeft, OneMinute))
	{
		Say(TEXT("Velbert_Hold_One"));
	}
}

void FVelbertTalk::Watch_Attacks(const FVelbertTalkFacts& Facts)
{
	if (Facts.bIsHeadquartersHit)
	{
		Say(TEXT("Velbert_HQ_Attacked"));
	}
	if (Facts.bIsMillHit)
	{
		Say(TEXT("Velbert_Mills_Attacked"));
	}
	if (Facts.bAreGunsNear && not M_LastFacts.bAreGunsNear)
	{
		Say(TEXT("Velbert_Guns_Near"));
	}
}

void FVelbertTalk::Watch_TooGood(const FVelbertState& State, const FVelbertTalkFacts& Facts)
{
	using namespace VelbertTalkPrivate;
	if (M_LastFacts.Attackers > 0 && Facts.Attackers == 0)
	{
		M_AttackBeatenAt = State.Clock;
	}
	const int32 Lie = State.GetActiveLie();
	const float Conviction = Lie == INDEX_NONE ? 0.f : State.Lies[Lie].Conviction;
	if (Lie == INDEX_NONE || M_LastState.Stage != State.Stage || Conviction - M_NotBelievedFrom >= TooGoodRise)
	{
		M_NotBelievedSince = State.Clock;
		M_NotBelievedFrom = Conviction;
		return;
	}
	if (State.Clock - M_NotBelievedSince < TooGoodSeconds || M_AttackBeatenAt < M_NotBelievedSince)
	{
		return;
	}
	M_NotBelievedSince = State.Clock;
	M_NotBelievedFrom = Conviction;
	Say(TEXT("Velbert_TooGood"));
}

void FVelbertTalk::Watch_Baskets(const FVelbertTalkFacts& Facts)
{
	using namespace VelbertTalkPrivate;
	for (int32 Index = 0; Index < Facts.BasketStates.Num(); ++Index)
	{
		const int32 Now = Facts.BasketStates[Index];
		const int32 Before = M_LastFacts.BasketStates.IsValidIndex(Index) ? M_LastFacts.BasketStates[Index] : Now;
		if (Before == Now)
		{
			continue;
		}
		if (Now == BasketBurns)
		{
			Say(TEXT("Velbert_Basket_Lit"));
		}
		if (Now == GrowthLives && ++M_GrowthsFreed > GrowthsWithFilm)
		{
			Say(TEXT("Velbert_Death_Again"));
		}
		if (Now == GrowthIsDry && Before == GrowthLives)
		{
			Say(TEXT("Velbert_Death_Dry"));
		}
	}
}

void FVelbertTalk::Watch_Ride(const FVelbertState& State, const FVelbertTalkFacts& Facts)
{
	using namespace VelbertTalkPrivate;
	if (State.Stage != EVelbertStageId::GoHome || M_LastState.Stage != State.Stage)
	{
		return;
	}
	if (Facts.bIsColumnOnBridge && not M_LastFacts.bIsColumnOnBridge)
	{
		Say(TEXT("Velbert_Column_Ride"));
	}
	if (Facts.bIsColumnLooking && not M_LastFacts.bIsColumnLooking)
	{
		Say(TEXT("Velbert_Hill_1"), HillDelay);
	}
	if (Facts.bHasColumnLooked && not M_LastFacts.bHasColumnLooked)
	{
		Say(TEXT("Velbert_Column_Leaves"), ColumnLeavesDelay);
	}
}
