// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawRules.h"

namespace WarsawRulesPrivate
{
	constexpr float StepSeconds = 0.25f;

	constexpr EWarsawPocket AllPockets[] = {EWarsawPocket::Brewery, EWarsawPocket::Power, EWarsawPocket::OldTown};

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

void FWarsawRules::Start(const FWarsawNumbers& Numbers, const FWarsawState& State)
{
	M_Numbers = Numbers;
	M_State = State;
	M_Events.Reset();
	M_Rest = 0.f;
}

TArray<FWarsawEvent> FWarsawRules::TakeEvents()
{
	TArray<FWarsawEvent> Events = MoveTemp(M_Events);
	M_Events.Reset();
	return Events;
}

FWarsawEvent& FWarsawRules::Tell(const EWarsawEventType Type)
{
	FWarsawEvent& Event = M_Events.AddDefaulted_GetRef();
	Event.Type = Type;
	Event.Stage = M_State.Stage;
	return Event;
}

float FWarsawRules::Roll()
{
	const FRandomStream Stream(M_State.Seed);
	const float Value = Stream.FRand();
	M_State.Seed = Stream.GetCurrentSeed();
	return Value;
}

void FWarsawRules::Advance(const float Seconds)
{
	using namespace WarsawRulesPrivate;
	M_Rest += FMath::Max(0.f, Seconds);
	while (M_Rest >= StepSeconds && not M_State.GetIsOver())
	{
		M_Rest -= StepSeconds;
		Step(StepSeconds);
	}
}

void FWarsawRules::Step(const float Seconds)
{
	M_State.Clock += Seconds;
	Step_Stage();
	Step_Hunger(Seconds);
	Step_Raids();
	Step_LateDivision();
	Step_Vault(Seconds);
}

void FWarsawRules::Step_Stage()
{
	const bool bIsPragaDone = M_State.bIsHqDeployed && M_State.bIsGrainTruckCaptured;
	if (M_State.Stage == EWarsawStageId::Praga && (bIsPragaDone || M_State.Clock >= M_Numbers.PragaSeconds))
	{
		StartStage(EWarsawStageId::Vistula);
	}
	if (M_State.Stage == EWarsawStageId::Vistula && M_State.GetIsLandingHeld())
	{
		StartStage(EWarsawStageId::Pockets);
	}
	const bool bIsHungerDue = M_State.GetIsLandingHeld() || M_State.Clock >= M_Numbers.LatestHungerSeconds;
	if (bIsHungerDue && M_State.HungerClock < 0.f && not M_State.bIsBreached)
	{
		StartHunger();
	}
}

void FWarsawRules::StartStage(const EWarsawStageId Stage)
{
	M_State.Stage = Stage;
	Tell(EWarsawEventType::StageStarted);
}

void FWarsawRules::StartHunger()
{
	M_State.HungerClock = 0.f;
	Tell(EWarsawEventType::HungerStarted);
}

void FWarsawRules::Step_Hunger(const float Seconds)
{
	if (not M_State.GetIsHungerRunning())
	{
		return;
	}
	M_State.HungerClock += Seconds;
	Step_Food(Seconds);
	Step_Dig(Seconds);
	Step_Convoys();
}

void FWarsawRules::Step_Food(const float Seconds)
{
	for (const EWarsawPocket Pocket : WarsawRulesPrivate::AllPockets)
	{
		FWarsawPocketState& State = M_State.GetPocket(Pocket);
		if (not State.GetIsAlive())
		{
			continue;
		}
		State.Food = FMath::Max(0.f, State.Food - Seconds / M_Numbers.FullFoodSeconds);
		if (State.Food <= 0.f)
		{
			Fall(Pocket);
			continue;
		}
		if (State.Food <= M_Numbers.StarvingFood && not State.bIsStarving)
		{
			State.bIsStarving = true;
			Tell(EWarsawEventType::PocketStarving).Pocket = Pocket;
		}
	}
}

void FWarsawRules::Fall(const EWarsawPocket Pocket)
{
	FWarsawPocketState& State = M_State.GetPocket(Pocket);
	State.Life = EWarsawPocketLife::Fallen;
	State.Food = 0.f;
	State.bIsBlocked = false;
	Tell(EWarsawEventType::PocketFallen).Pocket = Pocket;
}

void FWarsawRules::Step_Dig(const float Seconds)
{
	if (M_State.bIsSecondWayOpen || not M_State.GetPocket(EWarsawPocket::OldTown).GetHasJoined())
	{
		return;
	}
	M_State.DugSeconds += Seconds;
	if (M_State.DugSeconds >= M_Numbers.DigSeconds && M_State.Clock >= M_Numbers.SecondWayEarliestSeconds)
	{
		OpenSecondWayNow();
	}
}

void FWarsawRules::OpenSecondWayNow()
{
	if (M_State.bIsSecondWayOpen)
	{
		return;
	}
	M_State.bIsSecondWayOpen = true;
	Tell(EWarsawEventType::SecondWayOpened);
}

float FWarsawRules::GetConvoySeconds(const FWarsawNumbers& Numbers, const int32 Index)
{
	return Numbers.FirstConvoySeconds + Numbers.ConvoySeconds * Index;
}

int32 FWarsawRules::GetRaidPairCount(const FWarsawNumbers& Numbers)
{
	return Numbers.ConvoyCount / FMath::Max(1, Numbers.ConvoysPerRaidPair);
}

float FWarsawRules::GetRaidPairSeconds(const FWarsawNumbers& Numbers, const int32 Index)
{
	const int32 LastConvoyOfPair = Numbers.ConvoysPerRaidPair * (Index + 1) - 1;
	return GetConvoySeconds(Numbers, LastConvoyOfPair) + Numbers.RaidPairDelaySeconds;
}

float FWarsawRules::GetSecondsToConvoy() const
{
	if (M_State.bIsBreached || M_State.HungerClock < 0.f || M_State.ConvoysSent >= M_Numbers.ConvoyCount)
	{
		return FWarsawState::NotYet;
	}
	return FMath::Max(0.f, GetConvoySeconds(M_Numbers, M_State.ConvoysSent) - M_State.HungerClock);
}

void FWarsawRules::Step_Convoys()
{
	const float SecondsLeft = GetSecondsToConvoy();
	if (SecondsLeft < 0.f)
	{
		return;
	}
	if (M_State.NextRoad == EWarsawRoad::None && SecondsLeft <= M_Numbers.ForecastSeconds)
	{
		M_State.NextRoad = ChooseRoad();
		FWarsawEvent& Event = Tell(EWarsawEventType::RoadChosen);
		Event.Road = M_State.NextRoad;
		Event.Number = M_State.ConvoysSent + 1;
		Event.Value = SecondsLeft;
	}
	if (SecondsLeft <= 0.f)
	{
		SendConvoyNow();
		++M_State.ConvoysSent;
	}
}

void FWarsawRules::KillPocketNow(const EWarsawPocket Pocket)
{
	if (M_State.GetPocket(Pocket).GetIsAlive())
	{
		Fall(Pocket);
	}
}

void FWarsawRules::SendConvoyNow(const EWarsawRoad Wanted)
{
	const EWarsawRoad Planned = M_State.NextRoad == EWarsawRoad::None ? ChooseRoad() : M_State.NextRoad;
	const EWarsawRoad Road = Wanted == EWarsawRoad::None ? Planned : Wanted;
	M_State.Roads.Add(Road);
	M_State.NextRoad = EWarsawRoad::None;
	FWarsawEvent& Event = Tell(EWarsawEventType::ConvoyDeparts);
	Event.Road = Road;
	Event.Number = M_State.Roads.Num();
}

EWarsawRoad FWarsawRules::ChooseRoad()
{
	// Always one roll, so the dice stay in step whatever the outcome.
	const float Value = Roll();
	const int32 MostTimes = FMath::Max(1, M_Numbers.SameRoadMostTimes);
	const int32 Sent = M_State.Roads.Num();
	if (Sent >= MostTimes)
	{
		const EWarsawRoad Last = M_State.Roads.Last();
		bool bIsSame = true;
		for (int32 Back = 1; Back <= MostTimes; ++Back)
		{
			bIsSame = bIsSame && M_State.Roads[Sent - Back] == Last;
		}
		if (bIsSame)
		{
			return Last == EWarsawRoad::South ? EWarsawRoad::River : EWarsawRoad::South;
		}
	}
	const float South = M_State.ThroughRoad == EWarsawRoad::South ? M_Numbers.ThroughRoadWeight : 1.f;
	const float River = M_State.ThroughRoad == EWarsawRoad::River ? M_Numbers.ThroughRoadWeight : 1.f;
	return Value * (South + River) < South ? EWarsawRoad::South : EWarsawRoad::River;
}

void FWarsawRules::Step_Raids()
{
	if (M_State.bIsBreached)
	{
		return;
	}
	const bool bIsLandingRaidDue = M_State.GetIsLandingHeld()
		&& M_State.Clock >= M_State.LandingHeldAt + M_Numbers.LandingRaidSeconds;
	if (bIsLandingRaidDue && not M_State.bIsLandingRaidSent)
	{
		M_State.bIsLandingRaidSent = true;
		Raid(M_State.LandingRaid);
	}
	if (not M_State.bIsPragaProbeSent && M_State.Clock >= M_Numbers.PragaProbeSeconds)
	{
		M_State.bIsPragaProbeSent = true;
		Raid(EWarsawRaidTarget::Praga);
	}
	const bool bHasPairLeft = M_State.HungerClock >= 0.f && M_State.RaidPairsSent < GetRaidPairCount(M_Numbers);
	if (bHasPairLeft && M_State.HungerClock >= GetRaidPairSeconds(M_Numbers, M_State.RaidPairsSent))
	{
		++M_State.RaidPairsSent;
		SendRaidPair();
	}
}

void FWarsawRules::SendRaidPair()
{
	const FWarsawRaidRow* const First = DrawRaid(nullptr);
	if (not First)
	{
		return;
	}
	Raid(First->Target);
	if (const FWarsawRaidRow* const Second = DrawRaid(First))
	{
		Raid(Second->Target);
	}
}

bool FWarsawRules::GetCanRaid(const EWarsawRaidTarget Target) const
{
	if (Target == EWarsawRaidTarget::Praga)
	{
		return false;
	}
	const EWarsawPocket Pocket = WarsawRulesPrivate::GetPocketOfRaid(Target);
	if (Pocket == EWarsawPocket::None)
	{
		return true;
	}
	// A pocket whose road is held already gets no second raid on top.
	const FWarsawPocketState& State = M_State.GetPocket(Pocket);
	return State.GetIsAlive() && not State.bIsBlocked;
}

const FWarsawRaidRow* FWarsawRules::DrawRaid(const FWarsawRaidRow* const FarFrom)
{
	const float Value = Roll();
	TArray<const FWarsawRaidRow*> Rows;
	int32 Total = 0;
	for (const FWarsawRaidRow& Row : M_Numbers.Raids)
	{
		const bool bIsFar = not FarFrom
			|| (FarFrom != &Row && FVector2D::Distance(FarFrom->Place, Row.Place) >= M_Numbers.RaidPairApartCm);
		if (bIsFar && GetCanRaid(Row.Target))
		{
			Rows.Add(&Row);
			Total += Row.Weight;
		}
	}
	float Left = Value * Total;
	for (const FWarsawRaidRow* const Row : Rows)
	{
		Left -= Row->Weight;
		if (Left < 0.f)
		{
			return Row;
		}
	}
	return Rows.IsEmpty() ? nullptr : Rows.Last();
}

int32 FWarsawRules::GetRaidWeight(const EWarsawRaidTarget Target) const
{
	const FWarsawRaidRow* const Row = M_Numbers.Raids.FindByPredicate(
		[Target](const FWarsawRaidRow& Candidate) { return Candidate.Target == Target; });
	return Row ? Row->Weight : 1;
}

void FWarsawRules::Raid(const EWarsawRaidTarget Target)
{
	FWarsawEvent& Event = Tell(EWarsawEventType::RaidDeparts);
	Event.Raid = Target;
	Event.Pocket = WarsawRulesPrivate::GetPocketOfRaid(Target);
	Event.Number = GetRaidWeight(Target);
}

void FWarsawRules::SendRaidNow(const EWarsawRaidTarget Target)
{
	Raid(Target);
}

float FWarsawRules::GetSecondsToLateDivision() const
{
	if (M_State.LateDivisionCalledAt < 0.f || M_State.bIsLateDivisionIn)
	{
		return FWarsawState::NotYet;
	}
	const float Delay = M_State.GetIsSiteDone(EWarsawSite::RailJunction)
		? M_Numbers.LateDivisionWithoutJunctionSeconds : M_Numbers.LateDivisionSeconds;
	return FMath::Max(0.f, M_State.LateDivisionCalledAt + Delay - M_State.Clock);
}

void FWarsawRules::TryCallLateDivision()
{
	const bool bIsGarrisonDead = M_State.bIsGateGarrisonDead || M_State.bIsCourtGarrisonDead;
	if (M_State.LateDivisionCalledAt >= 0.f || not M_State.bIsNearCitadel || not bIsGarrisonDead)
	{
		return;
	}
	M_State.LateDivisionCalledAt = M_State.Clock;
	const float Seconds = GetSecondsToLateDivision();
	Tell(EWarsawEventType::LateDivisionCalled).Value = Seconds;
}

void FWarsawRules::Step_LateDivision()
{
	if (GetSecondsToLateDivision() != 0.f)
	{
		return;
	}
	M_State.bIsLateDivisionIn = true;
	Tell(EWarsawEventType::LateDivisionEnters);
}

void FWarsawRules::Step_Vault(const float Seconds)
{
	if (not M_State.bIsBreached || M_State.GetIsOver())
	{
		return;
	}
	SetVaultLeft(M_State.VaultLeft - Seconds);
	const bool bIsGarrisonDue = M_State.bIsBreachedBySecondWay && not M_State.bIsGateGarrisonInCourt
		&& M_State.VaultTotal - M_State.VaultLeft >= M_Numbers.GateGarrisonSeconds;
	if (bIsGarrisonDue)
	{
		M_State.bIsGateGarrisonInCourt = true;
		Tell(EWarsawEventType::GateGarrisonToCourt);
	}
	if (M_State.VaultLeft <= 0.f)
	{
		constexpr bool bIsWon = false;
		End(bIsWon);
	}
}

void FWarsawRules::SetVaultLeft(const float Seconds)
{
	if (not M_State.bIsBreached)
	{
		return;
	}
	int32 Before[FWarsawState::SiloCount];
	for (int32 Silo = 0; Silo < FWarsawState::SiloCount; ++Silo)
	{
		Before[Silo] = M_State.GetSiloState(Silo);
	}
	M_State.VaultLeft = FMath::Clamp(Seconds, 0.f, M_State.VaultTotal);
	for (int32 Silo = 0; Silo < FWarsawState::SiloCount; ++Silo)
	{
		constexpr int32 Burnt = 2;
		const int32 Now = M_State.GetSiloState(Silo);
		if (Now != Before[Silo])
		{
			Tell(Now == Burnt ? EWarsawEventType::SiloBurnt : EWarsawEventType::SiloBurns).Number = Silo + 1;
		}
	}
}

void FWarsawRules::End(const bool bIsWon)
{
	if (M_State.GetIsOver())
	{
		return;
	}
	M_State.bIsWon = bIsWon;
	M_State.Stage = EWarsawStageId::Ended;
	Tell(bIsWon ? EWarsawEventType::Won : EWarsawEventType::Lost).Value = M_State.GetSeedShare();
}

void FWarsawRules::NoteHqDeployed()
{
	M_State.bIsHqDeployed = true;
}

void FWarsawRules::NoteGrainTruckCaptured()
{
	M_State.bIsGrainTruckCaptured = true;
}

void FWarsawRules::NoteLandingHeld(const EWarsawRaidTarget Raid)
{
	if (M_State.GetIsLandingHeld())
	{
		return;
	}
	M_State.LandingHeldAt = M_State.Clock;
	M_State.LandingRaid = Raid;
	// Whoever crosses before Praga is done has finished Praga.
	if (M_State.Stage == EWarsawStageId::Praga)
	{
		StartStage(EWarsawStageId::Vistula);
	}
}

bool FWarsawRules::NoteTruckDelivered(const EWarsawPocket Pocket)
{
	if (Pocket == EWarsawPocket::None || not M_State.GetPocket(Pocket).GetIsAlive())
	{
		return false;
	}
	Feed(Pocket);
	return true;
}

void FWarsawRules::Feed(const EWarsawPocket Pocket)
{
	const bool bHasBrewery = M_State.GetPocket(EWarsawPocket::Brewery).GetHasJoined();
	FWarsawPocketState& State = M_State.GetPocket(Pocket);
	SetFood(Pocket, State.Food + (bHasBrewery ? M_Numbers.FoodPerTruckWithBrewery : M_Numbers.FoodPerTruck));
	++State.Trucks;
	FWarsawEvent& Event = Tell(EWarsawEventType::PocketFed);
	Event.Pocket = Pocket;
	Event.Number = State.Trucks;
	if (State.Life == EWarsawPocketLife::Hungry && State.Trucks >= M_Numbers.TrucksToJoin)
	{
		State.Life = EWarsawPocketLife::Joined;
		Tell(EWarsawEventType::PocketJoined).Pocket = Pocket;
	}
}

void FWarsawRules::SetFood(const EWarsawPocket Pocket, const float Food)
{
	FWarsawPocketState& State = M_State.GetPocket(Pocket);
	if (not State.GetIsAlive())
	{
		return;
	}
	State.Food = FMath::Clamp(Food, 0.f, 1.f);
	State.bIsStarving = State.bIsStarving && State.Food <= M_Numbers.StarvingFood;
	if (State.Food <= 0.f)
	{
		Fall(Pocket);
	}
}

void FWarsawRules::NoteConvoyThrough(const EWarsawRoad Road)
{
	M_State.ThroughRoad = Road;
}

bool FWarsawRules::NoteConvoyMissing(const int32 Number)
{
	const bool bIsLast = Number == M_State.ConvoysSent && Number == M_State.Roads.Num();
	if (not bIsLast || M_State.bIsBreached || Number == M_LastMissingConvoy)
	{
		return false;
	}
	M_LastMissingConvoy = Number;
	--M_State.ConvoysSent;
	const EWarsawRoad Failed = M_State.Roads.Pop();
	M_State.NextRoad = Failed == EWarsawRoad::South ? EWarsawRoad::River : EWarsawRoad::South;
	return true;
}

void FWarsawRules::SetPocketBlocked(const EWarsawPocket Pocket, const bool bIsBlocked)
{
	if (Pocket == EWarsawPocket::None || not M_State.GetPocket(Pocket).GetIsAlive())
	{
		return;
	}
	M_State.GetPocket(Pocket).bIsBlocked = bIsBlocked;
}

void FWarsawRules::NoteSiteDone(const EWarsawSite Site)
{
	if (M_State.GetIsSiteDone(Site))
	{
		return;
	}
	M_State.Sites.Add(Site);
	Tell(EWarsawEventType::SiteDone).Site = Site;
}

void FWarsawRules::NoteNearCitadel()
{
	M_State.bIsNearCitadel = true;
	TryCallLateDivision();
}

void FWarsawRules::NoteGateGarrisonDead()
{
	M_State.bIsGateGarrisonDead = true;
	TryCallLateDivision();
}

void FWarsawRules::NoteCourtGarrisonDead()
{
	M_State.bIsCourtGarrisonDead = true;
	TryCallLateDivision();
}

void FWarsawRules::NoteBreach(const bool bIsBySecondWay)
{
	if (M_State.bIsBreached || M_State.GetIsOver())
	{
		return;
	}
	M_State.bIsBreached = true;
	M_State.bIsBreachedBySecondWay = bIsBySecondWay;
	M_State.VaultTotal = M_Numbers.VaultSeconds + M_Numbers.VaultSecondsPerPocket * M_State.CountFriends();
	M_State.VaultLeft = M_State.VaultTotal;
	M_State.NextRoad = EWarsawRoad::None;
	Tell(EWarsawEventType::Breached).Value = M_State.VaultTotal;
	StartStage(EWarsawStageId::Citadel);
	Tell(EWarsawEventType::SiloBurns).Number = 1;
}

void FWarsawRules::NoteVaultReached()
{
	if (M_State.bIsBreached && M_State.VaultLeft > 0.f)
	{
		constexpr bool bIsWon = true;
		End(bIsWon);
	}
}

void FWarsawRules::NoteHqLost()
{
	constexpr bool bIsWon = false;
	End(bIsWon);
}

void FWarsawRules::FinishStage()
{
	switch (M_State.Stage)
	{
	case EWarsawStageId::Praga:
		NoteHqDeployed();
		NoteGrainTruckCaptured();
		Step_Stage();
		break;
	case EWarsawStageId::Vistula:
		NoteLandingHeld(EWarsawRaidTarget::IslandNorth);
		Step_Stage();
		break;
	case EWarsawStageId::Pockets:
		{
			constexpr bool bIsBySecondWay = false;
			NoteBreach(bIsBySecondWay);
			break;
		}
	case EWarsawStageId::Citadel:
		NoteVaultReached();
		break;
	default:
		break;
	}
}
