// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawTalk.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

namespace WarsawTalkPrivate
{
	// Seconds from the trigger to the line, from the tables of WarsawVoiceLines.md.
	constexpr float ContactDelay = 8.f;
	constexpr float LatestContactClock = 60.f;
	constexpr float ReminderClock = 210.f;
	constexpr float RationDelay = 10.f;
	constexpr float AliveDelay = 20.f;
	constexpr float FallenDelay = 10.f;
	constexpr float BatteryHowToDelay = 8.f;
	// Behind the message that a raid has dug in on that road.
	constexpr float TruckBlockedDelay = 6.f;
	// The film of the breach starts in this time; the clock then waits for its end.
	constexpr float BurnDelay = 1.f;

	// The second warning of a pocket; the first is FWarsawNumbers::StarvingFood.
	constexpr float AlmostEmptyFood = 0.1f;
	constexpr float HalfDug = 0.5f;
	constexpr int32 CountedTrucks = 8;
	// A raid that has not arrived by now was beaten on its way.
	constexpr float LongestRaidSeconds = 300.f;
	constexpr int32 LastSpokenSilo = 3;

	struct FTrustLine
	{
		int32 Deliveries;
		float DelaySeconds;
		const TCHAR* Group;
	};

	constexpr FTrustLine TrustLines[] = {
		{1, 15.f, TEXT("Warsaw_Trust_1")},
		{1, 60.f, TEXT("Warsaw_PalmHint")},
		{5, 30.f, TEXT("Warsaw_Trust_2")},
		{10, 30.f, TEXT("Warsaw_Trust_3")}
	};

	int32 CountDeliveries(const FWarsawState& State)
	{
		int32 Count = 0;
		for (const FWarsawPocketState& Pocket : State.Pockets)
		{
			Count += Pocket.Trucks;
		}
		return Count;
	}

	int32 CountMissing(const TMap<uint32, EWarsawPocket>& Trucks, const TMap<uint32, EWarsawPocket>& Among)
	{
		int32 Count = 0;
		for (const TPair<uint32, EWarsawPocket>& Truck : Trucks)
		{
			Count += Among.Contains(Truck.Key) ? 0 : 1;
		}
		return Count;
	}

	/** @return Where a truck drives that was not there before; they all leave for the same pocket. */
	EWarsawPocket GetGoalOfNew(const FWarsawTalkFacts& Before, const FWarsawTalkFacts& Now)
	{
		for (const TPair<uint32, EWarsawPocket>& Truck : Now.Trucks)
		{
			if (not Before.Trucks.Contains(Truck.Key))
			{
				return Truck.Value;
			}
		}
		return EWarsawPocket::None;
	}

	int32 CountLife(const FWarsawState& State, const EWarsawPocketLife Life)
	{
		int32 Count = 0;
		for (const FWarsawPocketState& Pocket : State.Pockets)
		{
			Count += Pocket.Life == Life ? 1 : 0;
		}
		return Count;
	}

	/** Two pockets never call at once. With the same food the first one speaks. */
	bool GetIsEmptiest(const FWarsawState& State, const int32 Wanted)
	{
		const float Mine = State.Pockets[Wanted].Food;
		for (int32 Index = 0; Index < State.Pockets.Num(); ++Index)
		{
			const FWarsawPocketState& Other = State.Pockets[Index];
			const bool bIsBefore = Other.Food < Mine || (Other.Food == Mine && Index < Wanted);
			if (Other.GetIsAlive() && bIsBefore)
			{
				return false;
			}
		}
		return true;
	}

	EWarsawPocket GetPocketOfRaid(const EWarsawRaidTarget Target)
	{
		switch (Target)
		{
		case EWarsawRaidTarget::Power: return EWarsawPocket::Power;
		case EWarsawRaidTarget::Brewery: return EWarsawPocket::Brewery;
		case EWarsawRaidTarget::OldTown: return EWarsawPocket::OldTown;
		default: return EWarsawPocket::None;
		}
	}
}

void FWarsawTalk::Begin(const FWarsawNumbers& Numbers, const FWarsawState& State, const FWarsawTalkFacts& Facts)
{
	using namespace WarsawTalkPrivate;
	M_Numbers = Numbers;
	M_LastState = State;
	M_LastFacts = Facts;
	M_Clock = State.Clock;
	M_TrucksCaptured = CountDeliveries(State) + Facts.Trucks.Num();
	bM_HasMadeContact = State.bIsHqDeployed || State.Clock >= LatestContactClock;
	bM_HasReminded = State.bIsGrainTruckCaptured || State.Clock >= ReminderClock;
	bM_HasConvoyTruck = M_TrucksCaptured > 1;
	bM_AreConvoysOver = State.ConvoysSent >= Numbers.ConvoyCount && Facts.RunningConvoys == 0;
	for (int32 Index = 0; Index < FWarsawState::PocketCount; ++Index)
	{
		M_HasSaidHungry[Index] = State.Pockets[Index].Food <= Numbers.StarvingFood;
		M_HasSaidStarving[Index] = State.Pockets[Index].Food <= AlmostEmptyFood;
	}
}

FName FWarsawTalk::ForPocket(const TCHAR* const Start, const EWarsawPocket Pocket)
{
	switch (Pocket)
	{
	case EWarsawPocket::Brewery: return FName(FString(Start) + TEXT("Brewery"));
	case EWarsawPocket::Power: return FName(FString(Start) + TEXT("Power"));
	case EWarsawPocket::OldTown: return FName(FString(Start) + TEXT("OldTown"));
	default: return NAME_None;
	}
}

FName FWarsawTalk::GetFollowUp(const FName Group, const FWarsawState& State)
{
	if (Group == TEXT("Warsaw_Contact_1"))
	{
		return TEXT("Warsaw_Contact_2");
	}
	if (Group == TEXT("Warsaw_Contact_2"))
	{
		return TEXT("Warsaw_Contact_3");
	}
	if (Group == TEXT("Warsaw_Grain_HowTo"))
	{
		return TEXT("Warsaw_Grain_Why");
	}
	if (Group == TEXT("Warsaw_PalmHouse_1"))
	{
		return TEXT("Warsaw_PalmHouse_2");
	}
	const bool bHasHelpers = State.CountFriends() > 0;
	return Group == TEXT("Warsaw_Citadel_Warning") && bHasHelpers ? FName(TEXT("Warsaw_Citadel_Buckets")) : FName();
}

void FWarsawTalk::Say(const TCHAR* const Group, const float DelaySeconds)
{
	M_Due.Add({{FName(Group), 0}, M_Clock + DelaySeconds});
}

void FWarsawTalk::SayForPocket(const TCHAR* const Start, const EWarsawPocket Pocket, const int32 Number)
{
	if (Pocket != EWarsawPocket::None)
	{
		M_Due.Add({{ForPocket(Start, Pocket), Number}, M_Clock});
	}
}

TArray<FWarsawSaying> FWarsawTalk::TakeDue(const float Clock)
{
	TArray<FWarsawSaying> Sayings;
	for (const FDue& Due : M_Due)
	{
		if (Due.Clock <= Clock)
		{
			Sayings.Add(Due.Saying);
		}
	}
	M_Due.RemoveAll([Clock](const FDue& Due) { return Due.Clock <= Clock; });
	return Sayings;
}

void FWarsawTalk::NoteSaid(const FName Group, const FWarsawState& State)
{
	M_Clock = State.Clock;
	if (Group == TEXT("Warsaw_Battery") && not State.GetIsSiteDone(EWarsawSite::AmmoDump))
	{
		Say(TEXT("Warsaw_Battery_HowTo"), WarsawTalkPrivate::BatteryHowToDelay);
	}
}

void FWarsawTalk::Hear(const FWarsawEvent& Event, const FWarsawState& State)
{
	M_Clock = State.Clock;
	switch (Event.Type)
	{
	case EWarsawEventType::PocketFed: SayForPocket(TEXT("Warsaw_Delivered_"), Event.Pocket, Event.Number);
		break;
	case EWarsawEventType::RoadChosen:
	case EWarsawEventType::ConvoyDeparts: Hear_Convoy(Event, State);
		break;
	case EWarsawEventType::RaidDeparts: Hear_Raid(Event, State);
		break;
	case EWarsawEventType::SiteDone: Hear_Site(Event.Site);
		break;
	case EWarsawEventType::LateDivisionCalled:
		Say(State.GetIsSiteDone(EWarsawSite::RailJunction) ? TEXT("Warsaw_Division_Delayed") : TEXT("Warsaw_Division_Called"));
		break;
	case EWarsawEventType::LateDivisionEnters: Say(TEXT("Warsaw_Division_Arrived"));
		break;
	case EWarsawEventType::Breached: Say(TEXT("Warsaw_Burn_Go"), WarsawTalkPrivate::BurnDelay);
		break;
	case EWarsawEventType::GateGarrisonToCourt: Say(TEXT("Warsaw_GateGarrison"));
		break;
	case EWarsawEventType::SiloBurnt: Hear_Silo(Event.Number);
		break;
	// The end has its film; nothing else may talk into it.
	case EWarsawEventType::Won:
	case EWarsawEventType::Lost: M_Due.Reset();
		break;
	default:
		break;
	}
}

void FWarsawTalk::Hear_Convoy(const FWarsawEvent& Event, const FWarsawState& State)
{
	const bool bIsRiver = Event.Road == EWarsawRoad::River;
	if (Event.Type == EWarsawEventType::RoadChosen)
	{
		if (State.GetIsSiteDone(EWarsawSite::WeighStation))
		{
			M_ForetoldConvoy = Event.Number;
			Say(bIsRiver ? TEXT("Warsaw_Weigh_NextRiver") : TEXT("Warsaw_Weigh_NextSouth"));
		}
		return;
	}
	M_CapturedSinceConvoy = 0;
	if (Event.Number != M_ForetoldConvoy)
	{
		Say(bIsRiver ? TEXT("Warsaw_Convoy_River") : TEXT("Warsaw_Convoy_South"));
	}
}

void FWarsawTalk::Hear_Raid(const FWarsawEvent& Event, const FWarsawState& State)
{
	if (Event.Raid == EWarsawRaidTarget::Praga)
	{
		Say(TEXT("Warsaw_Praga_Probe"));
		return;
	}
	const bool bIsLandingRaid = State.bIsLandingRaidSent && not M_LastState.bIsLandingRaidSent
		&& Event.Raid == State.LandingRaid;
	if (bIsLandingRaid)
	{
		Say(TEXT("Warsaw_LandingRaid"));
		return;
	}
	M_Raids.Add(Event.Raid, {State.Clock, M_LastFacts.EnemiesAt.FindRef(Event.Raid)});
}

void FWarsawTalk::Hear_Site(const EWarsawSite Site)
{
	switch (Site)
	{
	case EWarsawSite::WeighStation: Say(TEXT("Warsaw_Weigh_Taken"));
		break;
	case EWarsawSite::AmmoDump: Say(TEXT("Warsaw_Dump_Blown"));
		break;
	case EWarsawSite::RailJunction: Say(TEXT("Warsaw_Junction_Blown"));
		break;
	case EWarsawSite::PalmHouse: Say(TEXT("Warsaw_PalmHouse_1"));
		break;
	case EWarsawSite::Boats: Say(TEXT("Warsaw_Boats"));
		break;
	}
}

void FWarsawTalk::Hear_Silo(const int32 Silo)
{
	// With the last one the mission is lost, and the film says so.
	if (Silo >= 1 && Silo <= WarsawTalkPrivate::LastSpokenSilo)
	{
		Say(*FString::Printf(TEXT("Warsaw_Silo_%d"), Silo));
	}
}

void FWarsawTalk::Watch(const FWarsawState& State, const FWarsawTalkFacts& Facts)
{
	M_Clock = State.Clock;
	if (State.GetIsOver())
	{
		return;
	}
	Watch_Praga(State, Facts);
	Watch_Trucks(State, Facts);
	Watch_Convoys(State, Facts);
	Watch_Pockets(State);
	Watch_Raids(State, Facts);
	Watch_Trust(State);
	Watch_Citadel(State);
	M_LastState = State;
	M_LastFacts = Facts;
}

void FWarsawTalk::Watch_Praga(const FWarsawState& State, const FWarsawTalkFacts& Facts)
{
	using namespace WarsawTalkPrivate;
	if (not bM_HasMadeContact && (State.bIsHqDeployed || State.Clock >= LatestContactClock))
	{
		bM_HasMadeContact = true;
		Say(TEXT("Warsaw_Contact_1"), State.bIsHqDeployed ? ContactDelay : 0.f);
	}
	if (not bM_HasReminded && State.Clock >= ReminderClock)
	{
		bM_HasReminded = true;
		if (not State.bIsGrainTruckCaptured)
		{
			Say(TEXT("Warsaw_GrainTruck_Reminder"));
		}
	}
	if (M_LastFacts.bHasIslandPost && not Facts.bHasIslandPost)
	{
		Say(TEXT("Warsaw_River_Island"));
	}
	if (Facts.bIsHeadquartersHit)
	{
		Say(TEXT("Warsaw_HQ_Attacked"));
	}
}

void FWarsawTalk::Watch_Trucks(const FWarsawState& State, const FWarsawTalkFacts& Facts)
{
	using namespace WarsawTalkPrivate;
	const int32 Gone = CountMissing(M_LastFacts.Trucks, Facts.Trucks);
	const int32 Seen = CountMissing(Facts.Trucks, M_LastFacts.Trucks);
	// In the vault no grain counts any more: a truck that arrives there is not eaten, but not lost either.
	if (Gone > CountDeliveries(State) - CountDeliveries(M_LastState) && not State.bIsBreached)
	{
		Say(TEXT("Warsaw_Truck_Lost"));
	}
	if (Facts.TrucksAtBlockedRoads.Difference(M_LastFacts.TrucksAtBlockedRoads).Num() > 0)
	{
		Say(TEXT("Warsaw_Truck_Blocked"), TruckBlockedDelay);
	}
	const int32 Expected = FMath::Min(Seen, M_ExpectedTrucks);
	const int32 New = Seen - Expected;
	M_ExpectedTrucks -= Expected;
	M_TrucksCaptured += Expected;
	bM_HasConvoyTruck |= M_TrucksCaptured > 1;
	if (New == 0)
	{
		return;
	}
	const int32 Before = M_TrucksCaptured;
	M_TrucksCaptured += New;
	if (Before < CountedTrucks && M_TrucksCaptured >= CountedTrucks)
	{
		Say(TEXT("Warsaw_Director_Count"));
	}
	M_CapturedSinceConvoy += New;
	Watch_NewTruck(State, GetGoalOfNew(M_LastFacts, Facts));
}

void FWarsawTalk::Watch_NewTruck(const FWarsawState& State, const EWarsawPocket Pocket)
{
	// The flag also rises with a truck of a convoy when the player left the one in Praga standing.
	const bool bIsStranded = State.bIsGrainTruckCaptured && not M_LastState.bIsGrainTruckCaptured && State.ConvoysSent == 0;
	if (bIsStranded)
	{
		Say(TEXT("Warsaw_GrainTruck_Taken"));
		return;
	}
	SayForPocket(TEXT("Warsaw_Truck_To_"), Pocket);
	if (not bM_HasConvoyTruck && State.ConvoysSent > 0)
	{
		bM_HasConvoyTruck = true;
		Say(TEXT("Warsaw_Director_Ration"), WarsawTalkPrivate::RationDelay);
	}
}

void FWarsawTalk::Watch_Convoys(const FWarsawState& State, const FWarsawTalkFacts& Facts)
{
	if (Facts.EscapedConvoys > M_LastFacts.EscapedConvoys && M_CapturedSinceConvoy == 0)
	{
		Say(TEXT("Warsaw_Convoy_Lost"));
	}
	const bool bIsLastGone = State.ConvoysSent >= M_Numbers.ConvoyCount && Facts.RunningConvoys == 0;
	if (bIsLastGone && not bM_AreConvoysOver && not State.bIsBreached)
	{
		bM_AreConvoysOver = true;
		Say(TEXT("Warsaw_Convoys_Over"));
	}
}

void FWarsawTalk::Watch_Pockets(const FWarsawState& State)
{
	using namespace WarsawTalkPrivate;
	for (int32 Index = 0; Index < FWarsawState::PocketCount; ++Index)
	{
		const EWarsawPocket Pocket = static_cast<EWarsawPocket>(Index);
		const FWarsawPocketState& Now = State.Pockets[Index];
		if (not Now.GetIsAlive())
		{
			continue;
		}
		if (State.GetIsHungerRunning())
		{
			Watch_Food(State, Pocket);
		}
		const bool bWasBlocked = M_LastState.Pockets[Index].bIsBlocked;
		if (Now.bIsBlocked && not bWasBlocked)
		{
			SayForPocket(TEXT("Warsaw_DugIn_"), Pocket);
		}
		if (bWasBlocked && not Now.bIsBlocked)
		{
			Say(TEXT("Warsaw_RoadClear"));
		}
	}
	if (CountLife(M_LastState, EWarsawPocketLife::Joined) == 0 && CountLife(State, EWarsawPocketLife::Joined) > 0)
	{
		Say(TEXT("Warsaw_Director_Alive"), AliveDelay);
	}
	if (CountLife(M_LastState, EWarsawPocketLife::Fallen) == 0 && CountLife(State, EWarsawPocketLife::Fallen) > 0)
	{
		Say(TEXT("Warsaw_Director_Fallen"), FallenDelay);
	}
}

void FWarsawTalk::Watch_Food(const FWarsawState& State, const EWarsawPocket Pocket)
{
	using namespace WarsawTalkPrivate;
	const int32 Index = static_cast<int32>(Pocket);
	const float Food = State.GetPocket(Pocket).Food;
	const bool bIsHungry = Food <= M_Numbers.StarvingFood;
	const bool bIsStarving = Food <= AlmostEmptyFood;
	M_HasSaidHungry[Index] = M_HasSaidHungry[Index] && bIsHungry;
	M_HasSaidStarving[Index] = M_HasSaidStarving[Index] && bIsStarving;
	if (not bIsHungry || not GetIsEmptiest(State, Index))
	{
		return;
	}
	if (bIsStarving && not M_HasSaidStarving[Index])
	{
		M_HasSaidStarving[Index] = true;
		// The milder message has no place behind this one.
		M_HasSaidHungry[Index] = true;
		SayForPocket(TEXT("Warsaw_Starving_"), Pocket);
	}
	if (not M_HasSaidHungry[Index])
	{
		M_HasSaidHungry[Index] = true;
		SayForPocket(TEXT("Warsaw_Hungry_"), Pocket);
	}
}

void FWarsawTalk::Watch_Raids(const FWarsawState& State, const FWarsawTalkFacts& Facts)
{
	using namespace WarsawTalkPrivate;
	for (auto Raid = M_Raids.CreateIterator(); Raid; ++Raid)
	{
		const EWarsawRaidTarget Target = Raid.Key();
		const EWarsawPocket Pocket = GetPocketOfRaid(Target);
		const bool bIsPocketGone = Pocket != EWarsawPocket::None && not State.GetPocket(Pocket).GetIsAlive();
		if (bIsPocketGone || State.Clock - Raid.Value().LeftAt > LongestRaidSeconds)
		{
			Raid.RemoveCurrent();
			continue;
		}
		const int32 Enemies = Facts.EnemiesAt.FindRef(Target);
		if (Enemies <= Raid.Value().FewestAtGoal)
		{
			Raid.Value().FewestAtGoal = Enemies;
			continue;
		}
		Raid.RemoveCurrent();
		if (Pocket != EWarsawPocket::None)
		{
			SayForPocket(TEXT("Warsaw_Attack_"), Pocket);
			continue;
		}
		Say(TEXT("Warsaw_Crossing_Raided"));
		if (Facts.UnderPowerGuns.Contains(Target) && State.GetPocket(EWarsawPocket::Power).GetHasJoined())
		{
			Say(TEXT("Warsaw_Crossing_Guns"));
		}
	}
}

void FWarsawTalk::Watch_Trust(const FWarsawState& State)
{
	using namespace WarsawTalkPrivate;
	const int32 Before = CountDeliveries(M_LastState);
	const int32 Now = CountDeliveries(State);
	for (const FTrustLine& Line : TrustLines)
	{
		if (Before < Line.Deliveries && Now >= Line.Deliveries)
		{
			Say(Line.Group, Line.DelaySeconds);
		}
	}
}

void FWarsawTalk::Watch_Citadel(const FWarsawState& State)
{
	using namespace WarsawTalkPrivate;
	if (State.bIsBreached)
	{
		return;
	}
	if (State.bIsNearCitadel && not M_LastState.bIsNearCitadel)
	{
		Say(TEXT("Warsaw_Citadel_Warning"));
	}
	const bool bWasAhead = M_LastState.bIsNearCitadel || M_LastState.Stage == EWarsawStageId::Citadel;
	const bool bIsAhead = State.bIsNearCitadel || State.Stage == EWarsawStageId::Citadel;
	if (bIsAhead && not bWasAhead && not State.GetIsSiteDone(EWarsawSite::AmmoDump))
	{
		// The same line as after the first shells; it comes once in a match, whichever is first.
		Say(TEXT("Warsaw_Battery_HowTo"), BatteryHowToDelay);
	}
	const float Half = M_Numbers.DigSeconds * HalfDug;
	if (M_LastState.DugSeconds < Half && State.DugSeconds >= Half && not State.bIsSecondWayOpen)
	{
		Say(TEXT("Warsaw_SecondWay_Digging"));
	}
}
