// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertRules.h"

namespace VelbertRulesPrivate
{
	constexpr float StepSeconds = 0.25f;
	constexpr int32 PlaceCount = static_cast<int32>(EVelbertPlace::None);
	const TArray<FVector2D> NoLine;

	EVelbertStageId GetStageAfter(const int32 Lie)
	{
		switch (Lie)
		{
		case 0: return EVelbertStageId::Lie2;
		case 1: return EVelbertStageId::Lie3;
		default: return EVelbertStageId::GoHome;
		}
	}
}

void FVelbertRules::Start(const FVelbertNumbers& Numbers, const FVelbertState& State)
{
	M_Numbers = Numbers;
	M_State = State;
	M_Events.Reset();
	M_Rest = 0.f;
	bM_ColumnSeesUnit = false;
	for (FVelbertRing& Ring : M_Rings)
	{
		Ring = FVelbertRing();
	}
}

TArray<FVelbertEvent> FVelbertRules::TakeEvents()
{
	TArray<FVelbertEvent> Events = MoveTemp(M_Events);
	M_Events.Reset();
	return Events;
}

FVelbertEvent& FVelbertRules::Tell(const EVelbertEventType Type)
{
	FVelbertEvent& Event = M_Events.AddDefaulted_GetRef();
	Event.Type = Type;
	Event.Stage = M_State.Stage;
	return Event;
}

void FVelbertRules::Advance(const float Seconds)
{
	using namespace VelbertRulesPrivate;
	M_Rest += FMath::Max(0.f, Seconds);
	while (M_Rest >= StepSeconds && not M_State.GetIsOver())
	{
		M_Rest -= StepSeconds;
		Step(StepSeconds);
	}
}

void FVelbertRules::Step(const float Seconds)
{
	M_State.Clock += Seconds;
	M_State.StageClock += Seconds;
	Step_Blackout(Seconds);
	Step_Flight(Seconds);
	Step_Guns(Seconds);
	Step_Trucks();
	Step_Conviction(Seconds);
	Step_Attacks();
	Step_Column(Seconds);
	Step_Hold(Seconds);
	Step_Repair(Seconds);
}

void FVelbertRules::StartStage(const EVelbertStageId Stage)
{
	M_State.Stage = Stage;
	M_State.StageClock = 0.f;
	M_State.AttacksSent = 0;
	M_State.Flight.FlownInStage = 0;
	(void)Tell(EVelbertEventType::StageStarted);
}

void FVelbertRules::End(const bool bIsWon)
{
	if (M_State.GetIsOver())
	{
		return;
	}
	M_State.bIsWon = bIsWon;
	M_State.Stage = EVelbertStageId::Ended;
	(void)Tell(bIsWon ? EVelbertEventType::Won : EVelbertEventType::Lost);
}

// ----- Glow -----

float FVelbertRules::GetGlow(const EVelbertPlace Place) const
{
	const FVelbertGlowNumbers& Glow = M_Numbers.Glow;
	if (Place == EVelbertPlace::Workshop)
	{
		return M_State.bIsDark ? Glow.WorkshopDark : Glow.WorkshopLit;
	}
	if (const int32 Lie = FVelbertState::GetLieOfPlace(Place); Lie != INDEX_NONE)
	{
		const FVelbertLieState& State = M_State.Lies[Lie];
		return State.bIsLit && not State.bHasFallen ? Glow.LieRing + Glow.PerDummy * State.CountStanding() : 0.f;
	}
	const int32 Basket = FVelbertState::GetBasketOfPlace(Place);
	return Basket != INDEX_NONE && M_State.LitBaskets[Basket] ? Glow.Basket : 0.f;
}

void FVelbertRules::OrderBlackout(const bool bIsDark)
{
	if (M_State.GetIsOver() || M_State.bWantsBlackout == bIsDark)
	{
		return;
	}
	M_State.bWantsBlackout = bIsDark;
	M_State.SwitchLeft = M_State.bIsDark == bIsDark ? 0.f : M_Numbers.Glow.BlackoutSeconds;
	Tell(EVelbertEventType::BlackoutOrdered).Number = bIsDark ? 1 : 0;
}

void FVelbertRules::Step_Blackout(const float Seconds)
{
	if (M_State.bWantsBlackout == M_State.bIsDark)
	{
		return;
	}
	M_State.SwitchLeft = FMath::Max(0.f, M_State.SwitchLeft - Seconds);
	if (M_State.SwitchLeft <= 0.f)
	{
		M_State.bIsDark = M_State.bWantsBlackout;
		Tell(EVelbertEventType::BlackoutChanged).Number = M_State.bIsDark ? 1 : 0;
	}
}

bool FVelbertRules::GetCanSwitchLie(const int32 Lie) const
{
	return M_State.Lies.IsValidIndex(Lie) && not M_State.GetIsOver() && not M_State.Lies[Lie].bHasFallen
		&& M_State.GetIsSiteDone(EVelbertSite::ControlBunker);
}

bool FVelbertRules::SwitchLie(const int32 Lie, const bool bIsLit)
{
	if (not GetCanSwitchLie(Lie) || M_State.Lies[Lie].bIsLit == bIsLit)
	{
		return false;
	}
	M_State.Lies[Lie].bIsLit = bIsLit;
	FVelbertEvent& Event = Tell(EVelbertEventType::LieSwitched);
	Event.Place = FVelbertState::GetPlaceOfLie(Lie);
	Event.Number = bIsLit ? 1 : 0;
	return true;
}

bool FVelbertRules::GetCanRaiseDummy(const int32 Lie, const int32 Dummy) const
{
	return GetCanSwitchLie(Lie) && M_State.Lies[Lie].Dummies.IsValidIndex(Dummy)
		&& M_State.Lies[Lie].Dummies[Dummy] == EVelbertDummy::EmptyPlot;
}

bool FVelbertRules::RaiseDummy(const int32 Lie, const int32 Dummy)
{
	if (not GetCanRaiseDummy(Lie, Dummy))
	{
		return false;
	}
	M_State.Lies[Lie].Dummies[Dummy] = EVelbertDummy::Standing;
	FVelbertEvent& Event = Tell(EVelbertEventType::DummyRaised);
	Event.Place = FVelbertState::GetPlaceOfLie(Lie);
	Event.Number = Dummy + 1;
	return true;
}

void FVelbertRules::SetBasketLit(const int32 Basket, const bool bIsLit)
{
	if (M_State.LitBaskets.IsValidIndex(Basket))
	{
		M_State.LitBaskets[Basket] = bIsLit;
	}
}

// ----- Flights -----

const TArray<FVector2D>& FVelbertRules::GetLinePoints(const int32 Line) const
{
	return M_Numbers.Flights.Lines.IsValidIndex(Line) ? M_Numbers.Flights.Lines[Line].Points : VelbertRulesPrivate::NoLine;
}

float FVelbertRules::GetLength(const TArray<FVector2D>& Line)
{
	double Length = 0.0;
	for (int32 Index = 1; Index < Line.Num(); ++Index)
	{
		Length += FVector2D::Distance(Line[Index - 1], Line[Index]);
	}
	return static_cast<float>(Length);
}

FVelbertPass FVelbertRules::FindPass(const TArray<FVector2D>& Line, const FVector2D& Place)
{
	FVelbertPass Best;
	double Before = 0.0;
	for (int32 Index = 1; Index < Line.Num(); ++Index)
	{
		const FVector2D Way = Line[Index] - Line[Index - 1];
		const double Length = Way.Size();
		const double Share = Length > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Place - Line[Index - 1], Way) / (Length * Length), 0.0, 1.0) : 0.0;
		const float Distance = static_cast<float>(FVector2D::Distance(Place, Line[Index - 1] + Way * Share));
		if (Distance < Best.DistanceCm)
		{
			Best.DistanceCm = Distance;
			Best.AlongCm = static_cast<float>(Before + Length * Share);
		}
		Before += Length;
	}
	return Best;
}

int32 FVelbertRules::PickLine() const
{
	const FVelbertStageFlights* const Row = M_Numbers.Flights.Stages.FindByPredicate(
		[this](const FVelbertStageFlights& Candidate) { return Candidate.Stage == M_State.Stage; });
	return Row && not Row->Lines.IsEmpty() ? Row->Lines[M_State.Flight.FlownInStage % Row->Lines.Num()] : 0;
}

float FVelbertRules::GetSecondsToFlight() const
{
	const bool bIsNoneLeft = M_State.GetIsOver() || M_State.bIsLieBroken;
	return bIsNoneLeft || M_State.Flight.bIsFlying ? FVelbertState::NotYet : FMath::Max(0.f, M_State.Flight.StartsAt - M_State.Clock);
}

void FVelbertRules::Step_Flight(const float Seconds)
{
	if (M_State.bIsLieBroken)
	{
		// He knows where we are; nobody searches any more.
		return;
	}
	FVelbertFlightState& Flight = M_State.Flight;
	if (Flight.bIsFlying)
	{
		Step_Fly(Seconds);
		return;
	}
	const float Lead = M_Numbers.Flights.AnnounceSeconds
		+ (M_State.GetIsSiteDone(EVelbertSite::ObservationPost) ? M_Numbers.Flights.ObservationSeconds : 0.f);
	const float Left = Flight.StartsAt - M_State.Clock;
	if (not Flight.bIsAnnounced && Left <= Lead)
	{
		Flight.bIsAnnounced = true;
		Flight.Line = PickLine();
		FVelbertEvent& Event = Tell(EVelbertEventType::FlightAnnounced);
		Event.Number = Flight.Line;
		Event.Value = FMath::Max(0.f, Left);
	}
	if (Left <= 0.f)
	{
		Flight.bIsFlying = true;
		Flight.FlownCm = 0.f;
		Flight.Reports.Reset();
		Tell(EVelbertEventType::FlightStarted).Number = Flight.Line;
	}
}

void FVelbertRules::Step_Fly(const float Seconds)
{
	FVelbertFlightState& Flight = M_State.Flight;
	const TArray<FVector2D>& Line = GetLinePoints(Flight.Line);
	const float Before = Flight.FlownCm;
	Flight.FlownCm += M_Numbers.Flights.PlaneCms * Seconds;
	for (int32 Index = 0; Index < FMath::Min(VelbertRulesPrivate::PlaceCount, M_Numbers.Places.Num()); ++Index)
	{
		const EVelbertPlace Place = static_cast<EVelbertPlace>(Index);
		const FVelbertPass Pass = FindPass(Line, M_Numbers.Places[Index]);
		// The first point counts too, so that a place at the start of the line is not missed.
		const bool bIsNow = Pass.AlongCm <= Flight.FlownCm && (Pass.AlongCm > Before || Before <= 0.f);
		const float Glow = GetGlow(Place);
		if (not bIsNow || Pass.DistanceCm > M_Numbers.Flights.SightCm || Glow < M_Numbers.Glow.LeastSeen)
		{
			continue;
		}
		Flight.Reports.Add(Place, Glow);
		FVelbertEvent& Event = Tell(EVelbertEventType::PlaceReported);
		Event.Place = Place;
		Event.Value = Glow;
	}
	if (Flight.FlownCm >= GetLength(Line))
	{
		EndFlight();
	}
}

void FVelbertRules::EndFlight()
{
	FVelbertFlightState& Flight = M_State.Flight;
	Tell(EVelbertEventType::FlightOver).Number = Flight.Line;
	const TMap<EVelbertPlace, float> Reports = Flight.Reports;
	PlanNextFlight();
	if (M_State.Column.bIsOnMap && Reports.Contains(EVelbertPlace::Workshop))
	{
		AddClues(EVelbertClue::WorkshopReported, 1);
	}
	if (Reports.IsEmpty() || M_State.bIsLieBroken)
	{
		return;
	}
	const EVelbertPlace Target = ChooseTarget(Reports);
	if (Target == EVelbertPlace::None)
	{
		(void)Tell(EVelbertEventType::NothingToShell);
		return;
	}
	Aim(Target);
}

void FVelbertRules::PlanNextFlight()
{
	FVelbertFlightState& Flight = M_State.Flight;
	Flight.bIsFlying = false;
	Flight.bIsAnnounced = false;
	Flight.FlownCm = 0.f;
	++Flight.FlownInStage;
	Flight.StartsAt += M_Numbers.Flights.EverySeconds;
	// After a flight by console the rhythm starts from now.
	if (Flight.StartsAt < M_State.Clock)
	{
		Flight.StartsAt = M_State.Clock + M_Numbers.Flights.EverySeconds;
	}
}

TMap<EVelbertPlace, float> FVelbertRules::PredictReports(const int32 Line) const
{
	TMap<EVelbertPlace, float> Reports;
	const TArray<FVector2D>& Points = GetLinePoints(Line);
	for (int32 Index = 0; Index < FMath::Min(VelbertRulesPrivate::PlaceCount, M_Numbers.Places.Num()); ++Index)
	{
		const EVelbertPlace Place = static_cast<EVelbertPlace>(Index);
		const float Glow = GetGlow(Place);
		if (Glow >= M_Numbers.Glow.LeastSeen && FindPass(Points, M_Numbers.Places[Index]).DistanceCm <= M_Numbers.Flights.SightCm)
		{
			Reports.Add(Place, Glow);
		}
	}
	return Reports;
}

// ----- Guns -----

bool FVelbertRules::GetIsInReach(const EVelbertPlace Place, const int32 GunPlace) const
{
	const int32 Index = static_cast<int32>(Place);
	if (Place != EVelbertPlace::Workshop || M_Numbers.Mills.IsEmpty())
	{
		return M_Numbers.Places.IsValidIndex(Index) && GetIsSpotInReach(M_Numbers.Places[Index], GunPlace);
	}
	for (int32 Mill = 0; Mill < M_Numbers.Mills.Num(); ++Mill)
	{
		const bool bIsLost = M_State.LostMills.IsValidIndex(Mill) && M_State.LostMills[Mill];
		if (not bIsLost && GetIsSpotInReach(M_Numbers.Mills[Mill], GunPlace))
		{
			return true;
		}
	}
	return false;
}

bool FVelbertRules::GetIsSpotInReach(const FVector2D& Spot, const int32 GunPlace) const
{
	const FVelbertGunNumbers& Guns = M_Numbers.Guns;
	const int32 First = GunPlace * FVelbertGunNumbers::PadsPerPlace;
	const int32 Last = First + FVelbertGunNumbers::PadsPerPlace - 1;
	if (GunPlace < 0 || not Guns.Pads.IsValidIndex(Last))
	{
		return Guns.Places.IsValidIndex(GunPlace) && FVector2D::Distance(Spot, Guns.Places[GunPlace]) <= Guns.RangeCm;
	}
	const TArray<bool>& Lost = M_State.Guns.LostGuns;
	for (int32 Pad = First; Pad <= Last; ++Pad)
	{
		const bool bIsLost = Lost.IsValidIndex(Pad - First) && Lost[Pad - First];
		if (not bIsLost && FVector2D::Distance(Spot, Guns.Pads[Pad]) <= Guns.RangeCm)
		{
			return true;
		}
	}
	return false;
}

EVelbertPlace FVelbertRules::ChooseTarget(const TMap<EVelbertPlace, float>& Reports) const
{
	EVelbertPlace Best = EVelbertPlace::None;
	float Brightest = 0.f;
	if (M_State.Guns.bIsDestroyed || M_State.Guns.bIsMoving)
	{
		return Best;
	}
	// In the order of the places with >=, so that a lie as bright as the workshop draws the guns.
	for (int32 Index = 0; Index < VelbertRulesPrivate::PlaceCount; ++Index)
	{
		const EVelbertPlace Place = static_cast<EVelbertPlace>(Index);
		const float* const Glow = Reports.Find(Place);
		if (Glow && *Glow >= Brightest && GetIsInReach(Place, M_State.Guns.Place))
		{
			Best = Place;
			Brightest = *Glow;
		}
	}
	return Best;
}

int32 FVelbertRules::GetShellsOfNextSalvo() const
{
	const FVelbertGunNumbers& Guns = M_Numbers.Guns;
	return FMath::Max(Guns.LeastShells, Guns.Shells - Guns.ShellsPerTruck * M_State.Guns.TrucksLost);
}

void FVelbertRules::Aim(const EVelbertPlace Place)
{
	M_State.Guns.Target = Place;
	M_State.Guns.AimLeft = M_Numbers.Guns.AimSeconds;
	FVelbertEvent& Event = Tell(EVelbertEventType::SalvoAimed);
	Event.Place = Place;
	Event.Number = GetShellsOfNextSalvo();
	Event.Value = M_State.Guns.AimLeft;
}

void FVelbertRules::Step_Guns(const float Seconds)
{
	FVelbertGunState& Guns = M_State.Guns;
	if (Guns.bIsMoving)
	{
		Guns.MovingSeconds += Seconds;
		if (Guns.MovingSeconds >= M_Numbers.Guns.LongestMoveSeconds)
		{
			NoteGunsReady();
		}
		return;
	}
	if (Guns.Target == EVelbertPlace::None)
	{
		return;
	}
	Guns.AimLeft = FMath::Max(0.f, Guns.AimLeft - Seconds);
	if (Guns.AimLeft > 0.f)
	{
		return;
	}
	FVelbertEvent& Event = Tell(EVelbertEventType::SalvoFired);
	Event.Place = Guns.Target;
	Event.Number = GetShellsOfNextSalvo();
	Guns.Target = EVelbertPlace::None;
	Guns.TrucksLost = 0;
}

void FVelbertRules::SendGunsTo(const int32 Place)
{
	FVelbertGunState& Guns = M_State.Guns;
	Guns.Target = EVelbertPlace::None;
	Guns.AimLeft = 0.f;
	Guns.Place = Place;
	Guns.bIsMoving = true;
	Guns.MovingSeconds = 0.f;
	Tell(EVelbertEventType::GunsLeave).Number = Place;
}

void FVelbertRules::NoteGunsReady()
{
	FVelbertGunState& Guns = M_State.Guns;
	if (not Guns.bIsMoving || Guns.bIsDestroyed)
	{
		return;
	}
	Guns.bIsMoving = false;
	Guns.NextTruckAt = FMath::Max(Guns.NextTruckAt, M_State.Clock + M_Numbers.Guns.TruckAfterMoveSeconds);
	Tell(EVelbertEventType::GunsReady).Number = Guns.Place;
}

void FVelbertRules::NoteGunsDestroyed()
{
	FVelbertGunState& Guns = M_State.Guns;
	if (Guns.bIsDestroyed || M_State.GetIsOver())
	{
		return;
	}
	Guns.bIsDestroyed = true;
	Guns.bIsMoving = false;
	Guns.Target = EVelbertPlace::None;
	// Dead guns were no trick: he looks for who did it.
	BreakLie();
}

void FVelbertRules::Step_Trucks()
{
	const FVelbertGunState& Guns = M_State.Guns;
	const bool bIsQuiet = Guns.bIsMoving || Guns.bIsDestroyed || M_State.bIsLieBroken || M_State.Stage == EVelbertStageId::GoHome;
	if (not bIsQuiet && M_State.Clock >= Guns.NextTruckAt)
	{
		SendTruckNow();
	}
}

void FVelbertRules::SendTruckNow()
{
	M_State.Guns.NextTruckAt = M_State.Clock + M_Numbers.Guns.TruckEverySeconds;
	Tell(EVelbertEventType::TruckDeparts).Number = M_State.Guns.Place;
}

void FVelbertRules::NoteTruckLost()
{
	if (M_State.GetIsOver())
	{
		return;
	}
	++M_State.Guns.TrucksLost;
	Tell(EVelbertEventType::TruckLost).Number = GetShellsOfNextSalvo();
}

// ----- Conviction -----

void FVelbertRules::SetRing(const int32 Lie, const FVelbertRing& Ring)
{
	if (M_State.Lies.IsValidIndex(Lie))
	{
		M_Rings[Lie] = Ring;
	}
}

float FVelbertRules::GetConvictionRate(const int32 Lie) const
{
	const FVelbertConvictionNumbers& Numbers = M_Numbers.Conviction;
	const FVelbertRing& Ring = M_Rings[Lie];
	const bool bIsFight = Ring.bHasPlayer && Ring.bHasShield;
	float Rate = 0.f;
	if (Ring.bHasShield && not Ring.bHasPlayer)
	{
		Rate = Numbers.AlonePerSecond;
	}
	else if (not bIsFight && M_State.Lies[Lie].CountStanding() == 0)
	{
		Rate = Numbers.EmptyPerSecond;
	}
	const bool bIsPatienceOver = M_State.StageClock >= Numbers.PatienceSeconds;
	return bIsPatienceOver ? FMath::Max(Rate, Numbers.ImpatientPerSecond) : Rate;
}

void FVelbertRules::Step_Conviction(const float Seconds)
{
	const int32 Lie = M_State.GetActiveLie();
	if (Lie == INDEX_NONE)
	{
		return;
	}
	FVelbertLieState& State = M_State.Lies[Lie];
	State.Conviction = FMath::Min(M_Numbers.Conviction.Full, State.Conviction + GetConvictionRate(Lie) * Seconds);
	if (State.Conviction >= M_Numbers.Conviction.Full)
	{
		Fall(Lie);
	}
}

void FVelbertRules::NoteGunLost(const int32 Gun)
{
	if (Gun < 0 || Gun >= FVelbertGunNumbers::PadsPerPlace)
	{
		return;
	}
	M_State.Guns.LostGuns.SetNumZeroed(FVelbertGunNumbers::PadsPerPlace);
	M_State.Guns.LostGuns[Gun] = true;
}

void FVelbertRules::NoteDummyBurnt(const int32 Lie, const int32 Dummy)
{
	const bool bIsStanding = M_State.Lies.IsValidIndex(Lie) && M_State.Lies[Lie].Dummies.IsValidIndex(Dummy)
		&& M_State.Lies[Lie].Dummies[Dummy] == EVelbertDummy::Standing;
	if (not bIsStanding)
	{
		return;
	}
	FVelbertLieState& State = M_State.Lies[Lie];
	State.Dummies[Dummy] = EVelbertDummy::Burnt;
	State.Conviction += M_Numbers.Conviction.PerDummy;
	FVelbertEvent& Event = Tell(EVelbertEventType::DummyLost);
	Event.Place = FVelbertState::GetPlaceOfLie(Lie);
	Event.Number = Dummy + 1;
	Event.Value = State.Conviction;
}

void FVelbertRules::NoteWreck(const int32 Lie)
{
	if (not M_State.Lies.IsValidIndex(Lie) || M_State.Lies[Lie].bHasFallen)
	{
		return;
	}
	FVelbertLieState& State = M_State.Lies[Lie];
	const float Room = FMath::Max(0.f, M_Numbers.Conviction.MostFromWrecks - State.FromWrecks);
	const float Added = FMath::Min(Room, M_Numbers.Conviction.PerWreck);
	State.FromWrecks += Added;
	State.Conviction += Added;
}

void FVelbertRules::Fall(const int32 Lie)
{
	FVelbertLieState& State = M_State.Lies[Lie];
	State.bHasFallen = true;
	State.bIsLit = false;
	State.Conviction = M_Numbers.Conviction.Full;
	for (EVelbertDummy& Dummy : State.Dummies)
	{
		Dummy = Dummy == EVelbertDummy::Standing ? EVelbertDummy::Burnt : Dummy;
	}
	Tell(EVelbertEventType::LieFallen).Place = FVelbertState::GetPlaceOfLie(Lie);
	const bool bIsLast = Lie + 1 >= FVelbertState::LieCount;
	StartStage(VelbertRulesPrivate::GetStageAfter(Lie));
	if (not bIsLast)
	{
		SendGunsTo(Lie + 1);
		return;
	}
	M_State.Guns.Target = EVelbertPlace::None;
	M_State.Column.WarnLeft = M_Numbers.Column.WarnSeconds;
	Tell(EVelbertEventType::ColumnAnnounced).Value = M_State.Column.WarnLeft;
}

void FVelbertRules::Step_Attacks()
{
	const FVelbertAttackNumbers& Attacks = M_Numbers.Attacks;
	const int32 Lie = FVelbertState::GetLieOfStage(M_State.Stage);
	const float Later = Attacks.LaterSeconds.IsValidIndex(Lie) ? Attacks.LaterSeconds[Lie] : 0.f;
	if (GetIsLieStage() && M_State.StageClock >= Attacks.FirstSeconds + Later + Attacks.AgainSeconds * M_State.AttacksSent)
	{
		SendAttackNow();
	}
}

void FVelbertRules::SendAttackNow()
{
	++M_State.AttacksSent;
	FVelbertEvent& Event = Tell(EVelbertEventType::AttackDeparts);
	Event.Place = FVelbertState::GetPlaceOfLie(FMath::Max(0, M_State.GetActiveLie()));
	Event.Number = M_State.AttacksSent;
}

// ----- Column and the end -----

void FVelbertRules::Step_Column(const float Seconds)
{
	if (M_State.Stage != EVelbertStageId::GoHome)
	{
		return;
	}
	FVelbertColumnState& Column = M_State.Column;
	if (not Column.bIsOnMap && not Column.bIsGone)
	{
		Column.WarnLeft = FMath::Max(0.f, Column.WarnLeft - Seconds);
		if (Column.WarnLeft <= 0.f)
		{
			Column.bIsOnMap = true;
			(void)Tell(EVelbertEventType::ColumnEnters);
		}
		return;
	}
	Column.LitSeconds += M_State.bIsDark ? 0.f : Seconds;
	Column.SeenSeconds += bM_ColumnSeesUnit ? Seconds : 0.f;
	if (Column.LitSeconds >= M_Numbers.Column.LitSecondsPerClue)
	{
		Column.LitSeconds = 0.f;
		AddClues(EVelbertClue::WorkshopLit, 1);
	}
	if (Column.SeenSeconds >= M_Numbers.Column.SeenSecondsPerClue)
	{
		Column.SeenSeconds = -M_Numbers.Column.SeenGraceSeconds;
		AddClues(EVelbertClue::UnitSeen, 1);
	}
}

void FVelbertRules::AddClues(const EVelbertClue Clue, const int32 Count)
{
	if (M_State.Stage != EVelbertStageId::GoHome)
	{
		return;
	}
	M_State.Column.Clues += Count;
	M_State.Column.LastClue = Clue;
	FVelbertEvent& Event = Tell(EVelbertEventType::ClueFound);
	Event.Clue = Clue;
	Event.Number = M_State.Column.Clues;
	if (M_State.Column.Clues >= M_Numbers.Column.CluesToBreak)
	{
		BreakLie();
	}
}

void FVelbertRules::NoteColumnAttacked()
{
	if (M_State.Column.bIsOnMap)
	{
		AddClues(EVelbertClue::Attacked, M_Numbers.Column.CluesPerAttack);
	}
}

void FVelbertRules::SetColumnSees(const bool bSeesUnit)
{
	bM_ColumnSeesUnit = bSeesUnit;
}

void FVelbertRules::NoteColumnGone()
{
	if (M_State.Stage != EVelbertStageId::GoHome || not M_State.Column.bIsOnMap)
	{
		return;
	}
	M_State.Column.bIsOnMap = false;
	M_State.Column.bIsGone = true;
	(void)Tell(EVelbertEventType::ColumnGone);
	constexpr bool bIsWon = true;
	End(bIsWon);
}

void FVelbertRules::BreakLie()
{
	if (M_State.bIsLieBroken || M_State.GetIsOver())
	{
		return;
	}
	M_State.bIsLieBroken = true;
	// Nothing is left to hide: light again, and with it production.
	OrderBlackout(false);
	M_State.HoldLeft = M_Numbers.Column.HoldSeconds;
	M_State.Guns.Target = EVelbertPlace::None;
	M_State.Flight.bIsFlying = false;
	M_State.Flight.bIsAnnounced = false;
	Tell(EVelbertEventType::LieBroken).Value = M_State.HoldLeft;
	StartStage(EVelbertStageId::HoldWorkshop);
}

void FVelbertRules::Step_Hold(const float Seconds)
{
	if (M_State.Stage != EVelbertStageId::HoldWorkshop)
	{
		return;
	}
	M_State.HoldLeft = FMath::Max(0.f, M_State.HoldLeft - Seconds);
	if (M_State.HoldLeft <= 0.f)
	{
		(void)Tell(EVelbertEventType::WorkshopSafe);
		constexpr bool bIsWon = true;
		End(bIsWon);
	}
}

// ----- The workshop gives tanks back -----

bool FVelbertRules::GetIsRepairOver() const
{
	const FVelbertColumnState& Column = M_State.Column;
	return M_State.Repair.TanksDone >= M_Numbers.Repair.MostTanks || Column.bIsOnMap || Column.bIsGone || M_State.bIsLieBroken
		|| M_State.GetIsOver();
}

bool FVelbertRules::GetMayTankLeave(const FVelbertState& State)
{
	const bool bIsColumnWatching = State.Column.bIsOnMap && not State.bIsLieBroken;
	return not State.GetIsOver() && not bIsColumnWatching;
}

float FVelbertRules::GetRepairRate() const
{
	return GetIsRepairOver() || M_State.bIsDark ? 0.f : M_Numbers.Repair.PointsPerMill * M_State.CountStandingMills();
}

float FVelbertRules::GetRepairShare() const
{
	return FMath::Clamp(M_State.Repair.Points / FMath::Max(1.f, M_Numbers.Repair.PointsPerTank), 0.f, 1.f);
}

void FVelbertRules::Step_Repair(const float Seconds)
{
	if (GetIsRepairOver())
	{
		return;
	}
	const float Rate = GetRepairRate();
	if (Rate > 0.f)
	{
		AddRepair(Rate * Seconds);
		return;
	}
	if (not M_State.Repair.bIsPauseTold)
	{
		M_State.Repair.bIsPauseTold = true;
		Tell(EVelbertEventType::RepairPaused).Place = EVelbertPlace::Workshop;
	}
}

void FVelbertRules::AddRepair(const float Points)
{
	FVelbertRepairState& Repair = M_State.Repair;
	if (GetIsRepairOver())
	{
		return;
	}
	Repair.Points += Points;
	if (Repair.Points < M_Numbers.Repair.PointsPerTank)
	{
		return;
	}
	Repair.Points = 0.f;
	++Repair.TanksDone;
	FVelbertEvent& Event = Tell(EVelbertEventType::TankRepaired);
	Event.Place = EVelbertPlace::Workshop;
	Event.Number = Repair.TanksDone;
}

void FVelbertRules::NoteHqDeployed()
{
	M_State.bIsHqDeployed = true;
}

void FVelbertRules::NoteHqLost()
{
	if (M_State.GetIsOver())
	{
		return;
	}
	M_State.bIsHqLost = true;
	constexpr bool bIsWon = false;
	End(bIsWon);
}

void FVelbertRules::NoteMillLost(const int32 Mill)
{
	if (M_State.GetIsOver() || not M_State.LostMills.IsValidIndex(Mill) || M_State.LostMills[Mill])
	{
		return;
	}
	M_State.LostMills[Mill] = true;
	Tell(EVelbertEventType::MillLost).Number = Mill + 1;
	if (M_State.CountStandingMills() == 0)
	{
		constexpr bool bIsWon = false;
		End(bIsWon);
	}
}

void FVelbertRules::NoteSiteDone(const EVelbertSite Site)
{
	if (M_State.GetIsOver() || M_State.GetIsSiteDone(Site))
	{
		return;
	}
	M_State.Sites.Add(Site);
	Tell(EVelbertEventType::SiteDone).Site = Site;
	if (Site == EVelbertSite::ControlBunker && M_State.Stage == EVelbertStageId::DarkStart)
	{
		StartStage(EVelbertStageId::Lie1);
	}
}

void FVelbertRules::NoteBridgeMended()
{
	if (M_State.bIsBridgeMended || M_State.GetIsOver())
	{
		return;
	}
	M_State.bIsBridgeMended = true;
	(void)Tell(EVelbertEventType::BridgeMended);
}

// ----- Developer shortcuts -----

void FVelbertRules::FlyNow(const int32 Line)
{
	if (M_State.bIsLieBroken || M_State.GetIsOver() || not M_Numbers.Flights.Lines.IsValidIndex(Line))
	{
		return;
	}
	FVelbertFlightState& Flight = M_State.Flight;
	Flight.Line = Line;
	Flight.StartsAt = M_State.Clock;
	Flight.bIsAnnounced = true;
	Flight.bIsFlying = false;
}

void FVelbertRules::AimNow(const EVelbertPlace Place)
{
	if (not M_State.Guns.bIsDestroyed && not M_State.Guns.bIsMoving && not M_State.GetIsOver() && GetIsInReach(Place, M_State.Guns.Place))
	{
		Aim(Place);
	}
}

void FVelbertRules::SetConviction(const int32 Lie, const float Conviction)
{
	if (M_State.Lies.IsValidIndex(Lie) && not M_State.Lies[Lie].bHasFallen)
	{
		M_State.Lies[Lie].Conviction = FMath::Clamp(Conviction, 0.f, M_Numbers.Conviction.Full);
	}
}

void FVelbertRules::AddClueNow()
{
	AddClues(EVelbertClue::UnitSeen, 1);
}

void FVelbertRules::SetHoldLeft(const float Seconds)
{
	M_State.HoldLeft = FMath::Max(0.f, Seconds);
}

void FVelbertRules::FinishStage()
{
	switch (M_State.Stage)
	{
	case EVelbertStageId::DarkStart:
		NoteSiteDone(EVelbertSite::ControlBunker);
		return;
	case EVelbertStageId::GoHome:
		M_State.Column.bIsOnMap = true;
		NoteColumnGone();
		return;
	case EVelbertStageId::HoldWorkshop:
		SetHoldLeft(0.f);
		return;
	default:
		SetConviction(FMath::Max(0, M_State.GetActiveLie()), M_Numbers.Conviction.Full);
	}
}
