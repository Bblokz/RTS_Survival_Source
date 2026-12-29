// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertHudModel.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#define LOCTEXT_NAMESPACE "VelbertHudModel"

namespace VelbertHudModelPrivate
{
	constexpr float FullPercent = 100.f;
	constexpr int32 SecondsPerMinute = 60;
	// Guns that were told to fire and have not begun by now will not fire any more.
	constexpr float LongestWaitForGuns = 5.f;

	// A share of 100 points in 900 must fill the first of nine parts, whatever the rounding does.
	constexpr float ShareSlack = 0.001f;

	const TCHAR* const WorkshopPoint = TEXT("workshop");

	struct FSiteMark
	{
		EVelbertSite Site;
		const TCHAR* Point;
		EMinimapIconType Icon;
	};

	const FSiteMark ControlBunker = {EVelbertSite::ControlBunker, TEXT("control"), EMinimapIconType::Objective};
	const FSiteMark SideSites[] = {
		{EVelbertSite::ObservationPost, TEXT("post"), EMinimapIconType::AttackTarget},
		{EVelbertSite::BombGraveyard, TEXT("graveyard"), EMinimapIconType::Scavenge}
	};

	/** Rounded up, so that 0 always means over. */
	int32 ToWhole(const float Seconds)
	{
		return FMath::Max(0, FMath::CeilToInt32(Seconds));
	}

	EVelbertRingHolder GetHolder(const FVelbertRing& Ring)
	{
		if (Ring.bHasPlayer && Ring.bHasShield)
		{
			return EVelbertRingHolder::Both;
		}
		if (Ring.bHasPlayer)
		{
			return EVelbertRingHolder::Player;
		}
		return Ring.bHasShield ? EVelbertRingHolder::Shield : EVelbertRingHolder::Nobody;
	}

	FVelbertWorkshopRow MakeWorkshop(const FVelbertRules& Rules)
	{
		const FVelbertState& State = Rules.GetState();
		FVelbertWorkshopRow Row;
		Row.bIsDark = State.bIsDark;
		Row.bWantsDark = State.bWantsBlackout;
		Row.Glow = FMath::RoundToInt32(Rules.GetGlow(EVelbertPlace::Workshop));
		Row.MillsStanding = State.CountStandingMills();
		return Row;
	}

	EVelbertRepairPause GetRepairPause(const FVelbertRules& Rules)
	{
		if (Rules.GetRepairRate() > 0.f)
		{
			return EVelbertRepairPause::None;
		}
		if (Rules.GetState().CountStandingMills() == 0)
		{
			return EVelbertRepairPause::NoMill;
		}
		return Rules.GetState().bIsDark ? EVelbertRepairPause::Blackout : EVelbertRepairPause::None;
	}

	FVelbertRepairRow MakeRepair(const FVelbertRules& Rules)
	{
		FVelbertRepairRow Row;
		Row.bIsShown = not Rules.GetIsRepairOver();
		if (not Row.bIsShown)
		{
			return Row;
		}
		Row.Percent = VelbertHudModel::CountFull(Rules.GetRepairShare(), static_cast<int32>(FullPercent));
		Row.TanksDone = Rules.GetState().Repair.TanksDone;
		Row.MostTanks = Rules.GetNumbers().Repair.MostTanks;
		Row.Pause = GetRepairPause(Rules);
		return Row;
	}

	FVelbertLieRow MakeLie(const FVelbertRules& Rules, const FVelbertHudFacts& Facts)
	{
		FVelbertLieRow Row;
		const FVelbertState& State = Rules.GetState();
		const int32 Active = State.GetActiveLie();
		if (not State.Lies.IsValidIndex(Active) || not State.GetIsSiteDone(EVelbertSite::ControlBunker))
		{
			return Row;
		}
		const FVelbertLieState& Lie = State.Lies[Active];
		Row.Lie = Active;
		Row.bIsLit = Lie.bIsLit;
		Row.bCanSwitch = Rules.GetCanSwitchLie(Active);
		Row.Glow = FMath::RoundToInt32(Rules.GetGlow(FVelbertState::GetPlaceOfLie(Active)));
		const float Full = FMath::Max(1.f, Rules.GetNumbers().Conviction.Full);
		// Rounded down: 100 is only reached when the lie falls.
		Row.ConvictionPercent = FMath::Clamp(FMath::FloorToInt32(Lie.Conviction / Full * FullPercent), 0, static_cast<int32>(FullPercent));
		Row.Ring = GetHolder(Facts.Ring);
		for (int32 Dummy = 0; Dummy < FVelbertLieState::DummyCount; ++Dummy)
		{
			Row.Dummies.Add(Lie.GetDummyState(Dummy));
		}
		Row.bHasEmptyPlot = VelbertHudModel::FindEmptyPlot(Lie) != INDEX_NONE;
		Row.RaiseRefusal = Facts.RaiseRefusal;
		Row.DummyPrice = Facts.DummyPrice;
		Row.bHasBasket = Facts.bHasBasket;
		Row.bIsBasketLit = Facts.bHasBasket && Facts.bIsBasketLit;
		return Row;
	}

	EVelbertForecast GetForecast(const FVelbertRules& Rules, const TMap<EVelbertPlace, float>& Reports, const EVelbertPlace Target)
	{
		const FVelbertState& State = Rules.GetState();
		if (Reports.IsEmpty())
		{
			return EVelbertForecast::NothingSeen;
		}
		if (State.Stage == EVelbertStageId::GoHome && Reports.Contains(EVelbertPlace::Workshop))
		{
			return EVelbertForecast::Clue;
		}
		if (State.Guns.bIsMoving)
		{
			return EVelbertForecast::GunsMoving;
		}
		return Target == EVelbertPlace::None ? EVelbertForecast::TooFar : EVelbertForecast::Target;
	}

	FVelbertFlightRow MakeFlight(const FVelbertRules& Rules)
	{
		FVelbertFlightRow Row;
		const FVelbertState& State = Rules.GetState();
		Row.bIsShown = not State.bIsLieBroken;
		if (not Row.bIsShown)
		{
			return Row;
		}
		Row.bIsFlying = State.Flight.bIsFlying;
		Row.Seconds = Row.bIsFlying ? 0 : ToWhole(Rules.GetSecondsToFlight());
		// Before that the state still holds the line of the last flight.
		if (not State.Flight.bIsAnnounced && not Row.bIsFlying)
		{
			return Row;
		}
		Row.Over = VelbertHudModel::FindPlacesUnder(Rules.GetNumbers(), State.Flight.Line);
		const TMap<EVelbertPlace, float> Reports = VelbertHudModel::PredictFlight(Rules);
		Row.Target = Rules.ChooseTarget(Reports);
		Row.Forecast = GetForecast(Rules, Reports, Row.Target);
		return Row;
	}

	FVelbertSalvoRow MakeSalvo(const FVelbertRules& Rules, const FVelbertSalvoFacts& Facts)
	{
		FVelbertSalvoRow Row;
		const FVelbertState& State = Rules.GetState();
		const bool bIsInAir = Facts.InAirOn != EVelbertPlace::None;
		const bool bIsAiming = State.Guns.Target != EVelbertPlace::None;
		// In the last stage nothing is left in their reach.
		const bool bAreGunsAtWork = not State.bIsLieBroken && not State.Guns.bIsDestroyed && State.Stage != EVelbertStageId::GoHome;
		Row.bIsShown = bAreGunsAtWork || bIsInAir || bIsAiming;
		Row.Shells = bIsInAir ? Facts.ShellsInAir : Rules.GetShellsOfNextSalvo();
		Row.Target = bIsInAir ? Facts.InAirOn : State.Guns.Target;
		if (Row.Target != EVelbertPlace::None)
		{
			const float Known = bIsInAir ? 0.f : State.Guns.AimLeft;
			Row.Seconds = ToWhole(Facts.SecondsToImpact >= 0.f ? Facts.SecondsToImpact : Known);
		}
		return Row;
	}

	FVelbertBridgeRow MakeBridge(const FVelbertState& State, const FVelbertHudFacts& Facts)
	{
		FVelbertBridgeRow Row;
		Row.bIsShown = not State.bIsBridgeMended && State.GetActiveLie() != INDEX_NONE
			&& State.GetIsSiteDone(EVelbertSite::ControlBunker);
		if (Row.bIsShown)
		{
			Row.Refusal = Facts.BridgeRefusal;
			Row.Price = Facts.BridgePrice;
		}
		return Row;
	}

	FVelbertEndRow MakeEnd(const FVelbertRules& Rules)
	{
		FVelbertEndRow Row;
		const FVelbertState& State = Rules.GetState();
		if (State.Stage == EVelbertStageId::HoldWorkshop)
		{
			Row.Part = EVelbertEndPart::HoldWorkshop;
			Row.Seconds = ToWhole(State.HoldLeft);
			return Row;
		}
		if (State.Stage != EVelbertStageId::GoHome)
		{
			return Row;
		}
		Row.Part = State.Column.bIsOnMap ? EVelbertEndPart::ColumnHere : EVelbertEndPart::ColumnComes;
		Row.Seconds = State.Column.bIsOnMap ? 0 : ToWhole(State.Column.WarnLeft);
		Row.CluesToBreak = Rules.GetNumbers().Column.CluesToBreak;
		Row.Clues = FMath::Min(State.Column.Clues, Row.CluesToBreak);
		return Row;
	}

	// ----- Marks -----

	FVelbertMark& AddMark(TArray<FVelbertMark>& Marks, const FString& Name, const EMinimapIconType Icon)
	{
		FVelbertMark& Mark = Marks.AddDefaulted_GetRef();
		Mark.Id = FName(TEXT("Velbert_") + Name);
		Mark.Icon = Icon;
		return Mark;
	}

	FText GetShellsText(const FVelbertSalvoRow& Salvo)
	{
		return FText::Format(LOCTEXT("ShellsMark", "Shells {0}"), VelbertHudModel::GetTimeText(Salvo.Seconds));
	}

	/** A salvo changes the sign of the place itself: a second one would lie on the same spot. */
	void WarnOfSalvo(FVelbertMark& Mark, const EVelbertPlace Place, const FVelbertSalvoRow& Salvo)
	{
		if (Salvo.Target != Place)
		{
			return;
		}
		Mark.Icon = EMinimapIconType::IncomingWaveBadge;
		Mark.Name = GetShellsText(Salvo);
		Mark.Tone = EVelbertTone::Alarm;
	}

	/** The name of the workshop, with the next tank while somebody works on it. */
	FText GetWorkshopName(const FVelbertRepairRow& Repair)
	{
		const FText Name = VelbertHudModel::GetPlaceName(EVelbertPlace::Workshop);
		const bool bIsWorking = Repair.bIsShown && Repair.Pause == EVelbertRepairPause::None;
		return bIsWorking ? FText::Format(LOCTEXT("WorkshopMark", "{0}, tank {1} %"), Name, Repair.Percent) : Name;
	}

	void AddWorkshopMark(TArray<FVelbertMark>& Marks, const FVelbertRules& Rules, const FVelbertSalvoRow& Salvo)
	{
		const FVelbertState& State = Rules.GetState();
		const bool bIsObjective = State.Stage == EVelbertStageId::HoldWorkshop;
		FVelbertMark& Mark = AddMark(Marks, WorkshopPoint, bIsObjective ? EMinimapIconType::Objective : EMinimapIconType::SupplyFlag_GerBreakthrough);
		Mark.Point = WorkshopPoint;
		Mark.Name = GetWorkshopName(MakeRepair(Rules));
		Mark.Tone = State.bIsDark ? EVelbertTone::Safe : EVelbertTone::Lit;
		WarnOfSalvo(Mark, EVelbertPlace::Workshop, Salvo);
	}

	void AddLieMark(TArray<FVelbertMark>& Marks, const FVelbertState& State, const FVelbertSalvoRow& Salvo)
	{
		const int32 Active = State.GetActiveLie();
		if (not State.Lies.IsValidIndex(Active))
		{
			return;
		}
		const EVelbertPlace Place = FVelbertState::GetPlaceOfLie(Active);
		const FString Point = FString::Printf(TEXT("lie_%d"), Active + 1);
		FVelbertMark& Mark = AddMark(Marks, Point, EMinimapIconType::Objective);
		Mark.Point = FName(*Point);
		Mark.Name = VelbertHudModel::GetPlaceName(Place);
		Mark.Tone = State.Lies[Active].bIsLit ? EVelbertTone::Lit : EVelbertTone::Plain;
		WarnOfSalvo(Mark, Place, Salvo);
	}

	/** A fire basket, or a lie of another stage that the player left lit. */
	void AddOtherTarget(TArray<FVelbertMark>& Marks, const FVelbertRules& Rules, const FVelbertSalvoRow& Salvo)
	{
		const bool bHasSign = Salvo.Target == EVelbertPlace::Workshop
			|| (Salvo.Target != EVelbertPlace::None && FVelbertState::GetLieOfPlace(Salvo.Target) == Rules.GetState().GetActiveLie()
				&& Rules.GetState().GetActiveLie() != INDEX_NONE);
		const TArray<FVector2D>& Places = Rules.GetNumbers().Places;
		if (bHasSign || Salvo.Target == EVelbertPlace::None || not Places.IsValidIndex(static_cast<int32>(Salvo.Target)))
		{
			return;
		}
		FVelbertMark& Mark = AddMark(Marks, TEXT("salvo"), EMinimapIconType::IncomingWaveBadge);
		Mark.Place = Places[static_cast<int32>(Salvo.Target)];
		Mark.Name = GetShellsText(Salvo);
		Mark.Tone = EVelbertTone::Alarm;
	}

	FText GetSiteName(const EVelbertSite Site)
	{
		switch (Site)
		{
		case EVelbertSite::ControlBunker: return LOCTEXT("ControlBunker", "Control bunker");
		case EVelbertSite::ObservationPost: return LOCTEXT("ObservationPost", "Observation post");
		default: return LOCTEXT("BombGraveyard", "Old bombs");
		}
	}

	void AddSiteMark(TArray<FVelbertMark>& Marks, const FVelbertState& State, const FSiteMark& Site)
	{
		if (State.GetIsSiteDone(Site.Site))
		{
			return;
		}
		FVelbertMark& Mark = AddMark(Marks, Site.Point, Site.Icon);
		Mark.Point = Site.Point;
		Mark.Name = GetSiteName(Site.Site);
	}

	void AddSiteMarks(TArray<FVelbertMark>& Marks, const FVelbertState& State)
	{
		if (State.bIsLieBroken)
		{
			return;
		}
		AddSiteMark(Marks, State, ControlBunker);
		if (not State.GetIsSiteDone(EVelbertSite::ControlBunker))
		{
			// One goal at a time.
			return;
		}
		for (const FSiteMark& Site : SideSites)
		{
			AddSiteMark(Marks, State, Site);
		}
	}

	void AddPlaneMark(TArray<FVelbertMark>& Marks, const FVelbertRules& Rules, const FVelbertMapFacts& Facts)
	{
		const TCHAR* const Id = TEXT("plane");
		if (Facts.Plane.IsSet())
		{
			FVelbertMark& Mark = AddMark(Marks, Id, EMinimapIconType::IncomingWave);
			Mark.Place = Facts.Plane.GetValue();
			Mark.Yaw = Facts.PlaneYaw;
			return;
		}
		const FVelbertFlightState& Flight = Rules.GetState().Flight;
		const TArray<FVelbertFlightLine>& Lines = Rules.GetNumbers().Flights.Lines;
		if (not Flight.bIsAnnounced || Flight.bIsFlying || not Lines.IsValidIndex(Flight.Line) || Lines[Flight.Line].Points.Num() < 2)
		{
			return;
		}
		// Announced: the arrow waits where the plane comes in and points along its line.
		const TArray<FVector2D>& Points = Lines[Flight.Line].Points;
		const FVector2D Way = Points[1] - Points[0];
		FVelbertMark& Mark = AddMark(Marks, Id, EMinimapIconType::IncomingWave);
		Mark.Place = Points[0];
		Mark.Yaw = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X)));
	}

	void AddShieldMarks(TArray<FVelbertMark>& Marks, const FVelbertMapFacts& Facts)
	{
		if (Facts.Guns.IsSet())
		{
			FVelbertMark& Mark = AddMark(Marks, TEXT("howitzers"), EMinimapIconType::SupplyFlag_DirectorOfShield);
			Mark.Place = Facts.Guns.GetValue();
			Mark.Name = LOCTEXT("Howitzers", "Howitzers");
			Mark.Tone = EVelbertTone::Alarm;
		}
		for (int32 Index = 0; Index < Facts.Trucks.Num(); ++Index)
		{
			AddMark(Marks, FString::Printf(TEXT("truck_%d"), Index + 1), EMinimapIconType::SupplyTruck).Place = Facts.Trucks[Index];
		}
		// It drives close together: one sign for all.
		if (not Facts.Column.IsEmpty())
		{
			FVelbertMark& Mark = AddMark(Marks, TEXT("column"), EMinimapIconType::Convoy);
			Mark.Place = Facts.Column[0];
			Mark.Name = LOCTEXT("Column", "Column");
			Mark.Tone = EVelbertTone::Alarm;
		}
		if (Facts.SeenUnit.IsSet())
		{
			FVelbertMark& Mark = AddMark(Marks, TEXT("seen_unit"), EMinimapIconType::IncomingWaveBadge);
			Mark.Place = Facts.SeenUnit.GetValue();
			Mark.Name = LOCTEXT("SeenUnit", "Seen by the column");
			Mark.Tone = EVelbertTone::Alarm;
		}
	}

	FText GetKindText(const ERTSResourceType Kind)
	{
		switch (Kind)
		{
		case ERTSResourceType::Resource_Radixite: return LOCTEXT("Radixite", "Radixite");
		case ERTSResourceType::Resource_Metal: return LOCTEXT("Metal", "Metal");
		case ERTSResourceType::Resource_VehicleParts: return LOCTEXT("VehicleParts", "Vehicle Parts");
		case ERTSResourceType::Resource_Fuel: return LOCTEXT("Fuel", "Fuel");
		case ERTSResourceType::Resource_Ammo: return LOCTEXT("Ammo", "Ammo");
		default: return FText::FromString(Global_GetResourceTypeDisplayString(Kind));
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Salvo
// ---------------------------------------------------------------------------------------------------------------------

void FVelbertSalvoWatch::NoteFired(const EVelbertPlace Target, const int32 Shells)
{
	M_Facts.InAirOn = Target;
	M_Facts.ShellsInAir = Shells;
	bM_HasBegun = false;
	M_WaitedSeconds = 0.f;
}

void FVelbertSalvoWatch::Look(const bool bIsInAir, const float SecondsToImpact, const float Seconds)
{
	M_Facts.SecondsToImpact = SecondsToImpact;
	if (M_Facts.InAirOn == EVelbertPlace::None)
	{
		return;
	}
	bM_HasBegun |= bIsInAir;
	M_WaitedSeconds += Seconds;
	const bool bNeverCame = not bM_HasBegun && M_WaitedSeconds >= VelbertHudModelPrivate::LongestWaitForGuns;
	if (bNeverCame || (bM_HasBegun && not bIsInAir))
	{
		M_Facts.InAirOn = EVelbertPlace::None;
		M_Facts.ShellsInAir = 0;
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Model
// ---------------------------------------------------------------------------------------------------------------------

FVelbertHudModel VelbertHudModel::Make(const FVelbertRules& Rules, const FVelbertHudFacts& Facts)
{
	using namespace VelbertHudModelPrivate;
	FVelbertHudModel Model;
	const FVelbertState& State = Rules.GetState();
	Model.bIsShown = not State.GetIsOver();
	if (not Model.bIsShown)
	{
		return Model;
	}
	Model.bHasPanel = State.GetIsSiteDone(EVelbertSite::ControlBunker);
	Model.Workshop = MakeWorkshop(Rules);
	Model.Repair = MakeRepair(Rules);
	Model.Lie = MakeLie(Rules, Facts);
	Model.Flight = MakeFlight(Rules);
	Model.Salvo = MakeSalvo(Rules, Facts.Salvo);
	Model.Bridge = MakeBridge(State, Facts);
	Model.End = MakeEnd(Rules);
	return Model;
}

TArray<FVelbertMark> VelbertHudModel::MakeMarks(const FVelbertRules& Rules, const FVelbertMapFacts& Facts)
{
	using namespace VelbertHudModelPrivate;
	TArray<FVelbertMark> Marks;
	const FVelbertState& State = Rules.GetState();
	if (State.GetIsOver())
	{
		return Marks;
	}
	const FVelbertSalvoRow Salvo = MakeSalvo(Rules, Facts.Salvo);
	AddWorkshopMark(Marks, Rules, Salvo);
	AddLieMark(Marks, State, Salvo);
	AddOtherTarget(Marks, Rules, Salvo);
	AddSiteMarks(Marks, State);
	AddPlaneMark(Marks, Rules, Facts);
	AddShieldMarks(Marks, Facts);
	return Marks;
}

TArray<EVelbertPlace> VelbertHudModel::FindPlacesUnder(const FVelbertNumbers& Numbers, const int32 Line)
{
	TArray<EVelbertPlace> Found;
	if (not Numbers.Flights.Lines.IsValidIndex(Line))
	{
		return Found;
	}
	const int32 Last = static_cast<int32>(EVelbertPlace::Lie3);
	for (int32 Index = 0; Index <= Last && Numbers.Places.IsValidIndex(Index); ++Index)
	{
		const FVelbertPass Pass = FVelbertRules::FindPass(Numbers.Flights.Lines[Line].Points, Numbers.Places[Index]);
		if (Pass.DistanceCm <= Numbers.Flights.SightCm)
		{
			Found.Add(static_cast<EVelbertPlace>(Index));
		}
	}
	return Found;
}

TMap<EVelbertPlace, float> VelbertHudModel::PredictFlight(const FVelbertRules& Rules)
{
	const FVelbertFlightState& Flight = Rules.GetState().Flight;
	const FVelbertNumbers& Numbers = Rules.GetNumbers();
	TMap<EVelbertPlace, float> Reports = Rules.PredictReports(Flight.Line);
	if (not Flight.bIsFlying || not Numbers.Flights.Lines.IsValidIndex(Flight.Line))
	{
		return Reports;
	}
	// Behind the plane only counts what it saw, not what glows there now.
	const TArray<FVector2D>& Points = Numbers.Flights.Lines[Flight.Line].Points;
	for (auto Report = Reports.CreateIterator(); Report; ++Report)
	{
		const FVector2D& Place = Numbers.Places[static_cast<int32>(Report.Key())];
		if (FVelbertRules::FindPass(Points, Place).AlongCm <= Flight.FlownCm)
		{
			Report.RemoveCurrent();
		}
	}
	Reports.Append(Flight.Reports);
	return Reports;
}

bool VelbertHudModel::GetIsLieOutshone(const FVelbertRules& Rules)
{
	const TMap<EVelbertPlace, float> Reports = PredictFlight(Rules);
	const float* const Lie = Reports.Find(FVelbertState::GetPlaceOfLie(Rules.GetState().GetActiveLie()));
	const float* const Workshop = Reports.Find(EVelbertPlace::Workshop);
	return Lie && Workshop && *Workshop > *Lie && Rules.ChooseTarget(Reports) == EVelbertPlace::Workshop;
}

int32 VelbertHudModel::CountFull(const float Share, const int32 Parts)
{
	return FMath::Clamp(FMath::FloorToInt32(Share * Parts + VelbertHudModelPrivate::ShareSlack), 0, Parts);
}

int32 VelbertHudModel::FindEmptyPlot(const FVelbertLieState& Lie)
{
	return Lie.bHasFallen ? INDEX_NONE : Lie.Dummies.Find(EVelbertDummy::EmptyPlot);
}

bool VelbertHudModel::GetIsSeen(const FVector& Place, const TArray<FVector>& Units, const float SightCm)
{
	return Units.ContainsByPredicate([&Place, SightCm](const FVector& Unit)
	{
		return FVector::DistSquared2D(Unit, Place) <= FMath::Square(static_cast<double>(SightCm));
	});
}

TArray<FVelbertPrice> VelbertHudModel::MakePrice(const TMap<ERTSResourceType, int32>& Cost)
{
	TArray<FVelbertPrice> Price;
	for (const TPair<ERTSResourceType, int32>& Row : Cost)
	{
		if (Row.Value > 0)
		{
			Price.Add({Row.Key, Row.Value});
		}
	}
	Price.Sort([](const FVelbertPrice& Left, const FVelbertPrice& Right) { return Left.Kind < Right.Kind; });
	return Price;
}

// ---------------------------------------------------------------------------------------------------------------------
// Texts
// ---------------------------------------------------------------------------------------------------------------------

FText VelbertHudModel::GetPlaceName(const EVelbertPlace Place)
{
	if (const int32 Lie = FVelbertState::GetLieOfPlace(Place); Lie != INDEX_NONE)
	{
		return FText::Format(LOCTEXT("Lie", "Lie {0}"), Lie + 1);
	}
	if (const int32 Basket = FVelbertState::GetBasketOfPlace(Place); Basket != INDEX_NONE)
	{
		return FText::Format(LOCTEXT("Basket", "Fire basket {0}"), Basket + 1);
	}
	return Place == EVelbertPlace::Workshop ? LOCTEXT("Workshop", "Workshop") : FText();
}

FText VelbertHudModel::GetGlowText(const bool bIsLit, const int32 Glow)
{
	return bIsLit ? FText::Format(LOCTEXT("Lit", "Lit, glow {0}"), Glow) : FText::Format(LOCTEXT("Dark", "Dark, glow {0}"), Glow);
}

FText VelbertHudModel::GetBlackoutNote(const FVelbertWorkshopRow& Row)
{
	if (Row.bWantsDark != Row.bIsDark)
	{
		return Row.bWantsDark ? LOCTEXT("GoingDark", "Lamps go out") : LOCTEXT("GoingLit", "Lamps go on");
	}
	return Row.bIsDark ? LOCTEXT("StandsStill", "Production stands still") : LOCTEXT("WouldStop", "Blackout stops production");
}

FText VelbertHudModel::GetRepairTitle(const FVelbertRepairRow& Row)
{
	return FText::Format(LOCTEXT("NextTank", "Next tank {0} %"), Row.Percent);
}

FText VelbertHudModel::GetRepairCount(const FVelbertRepairRow& Row)
{
	return FText::Format(LOCTEXT("TanksDone", "{0} of {1} done"), Row.TanksDone, Row.MostTanks);
}

FText VelbertHudModel::GetRepairNote(const FVelbertRepairRow& Row)
{
	switch (Row.Pause)
	{
	case EVelbertRepairPause::Blackout: return LOCTEXT("PausedDark", "Paused: blackout");
	case EVelbertRepairPause::NoMill: return LOCTEXT("PausedNoMill", "Paused: no mill stands");
	default: return FText();
	}
}

FText VelbertHudModel::GetDummyText(const EVelbertDummy Dummy)
{
	switch (Dummy)
	{
	case EVelbertDummy::EmptyPlot: return LOCTEXT("EmptyPlot", "Empty");
	case EVelbertDummy::Burnt: return LOCTEXT("Burnt", "Burnt");
	default: return LOCTEXT("Standing", "Stands");
	}
}

FText VelbertHudModel::GetRingText(const EVelbertRingHolder Holder)
{
	switch (Holder)
	{
	case EVelbertRingHolder::Player: return LOCTEXT("RingOurs", "Ours");
	case EVelbertRingHolder::Shield: return LOCTEXT("RingShield", "Shield");
	case EVelbertRingHolder::Both: return LOCTEXT("RingFight", "Fighting");
	default: return LOCTEXT("RingNobody", "Nobody");
	}
}

FText VelbertHudModel::GetRaiseNote(const FVelbertLieRow& Row)
{
	return Row.bHasEmptyPlot ? GetRefusalText(Row.RaiseRefusal) : LOCTEXT("NoPlot", "No empty plot left");
}

FText VelbertHudModel::GetRefusalText(const EVelbertRefusal Refusal)
{
	switch (Refusal)
	{
	case EVelbertRefusal::NoPanel: return LOCTEXT("NoPanel", "Take the control bunker");
	case EVelbertRefusal::NotNow: return LOCTEXT("NotNow", "Not possible now");
	case EVelbertRefusal::TooExpensive: return LOCTEXT("TooExpensive", "Not enough resources");
	case EVelbertRefusal::NobodyThere: return LOCTEXT("NobodyThere", "Move a unit to the bridge");
	default: return FText();
	}
}

FText VelbertHudModel::GetPriceText(const TArray<FVelbertPrice>& Price)
{
	TArray<FText> Parts;
	for (const FVelbertPrice& Row : Price)
	{
		Parts.Add(FText::Format(LOCTEXT("PricePart", "{0} {1}"), Row.Amount, VelbertHudModelPrivate::GetKindText(Row.Kind)));
	}
	return Parts.IsEmpty() ? LOCTEXT("Free", "Free") : FText::Join(LOCTEXT("PriceGap", ", "), Parts);
}

FText VelbertHudModel::GetCourseText(const FVelbertFlightRow& Row)
{
	if (Row.Forecast == EVelbertForecast::Unknown)
	{
		return LOCTEXT("CourseUnknown", "Course not known yet");
	}
	TArray<FText> Lies;
	for (const EVelbertPlace Place : Row.Over)
	{
		if (const int32 Lie = FVelbertState::GetLieOfPlace(Place); Lie != INDEX_NONE)
		{
			Lies.Add(FText::AsNumber(Lie + 1));
		}
	}
	const bool bHasWorkshop = Row.Over.Contains(EVelbertPlace::Workshop);
	if (Lies.IsEmpty())
	{
		return bHasWorkshop ? LOCTEXT("OverWorkshop", "Over the workshop") : LOCTEXT("OverNothing", "Over empty land");
	}
	const FText Numbers = FText::Join(LOCTEXT("LieGap", ", "), Lies);
	if (bHasWorkshop)
	{
		return FText::Format(LOCTEXT("OverBoth", "Over workshop, lie {0}"), Numbers);
	}
	return FText::Format(LOCTEXT("OverLies", "Over lie {0}"), Numbers);
}

FText VelbertHudModel::GetForecastText(const FVelbertFlightRow& Row)
{
	switch (Row.Forecast)
	{
	case EVelbertForecast::NothingSeen: return LOCTEXT("WouldSeeNothing", "Would see nothing");
	case EVelbertForecast::GunsMoving: return LOCTEXT("GunsMoving", "No salvo: guns on the road");
	case EVelbertForecast::TooFar: return LOCTEXT("TooFar", "No salvo: out of range");
	case EVelbertForecast::Clue: return LOCTEXT("WouldBeClue", "Would report the workshop");
	case EVelbertForecast::Target: return FText::Format(LOCTEXT("WouldShell", "Would shell: {0}"), GetPlaceName(Row.Target));
	default: return FText();
	}
}

FText VelbertHudModel::GetSalvoTitle(const FVelbertSalvoRow& Row)
{
	if (Row.Target == EVelbertPlace::None)
	{
		return LOCTEXT("NextSalvo", "Next salvo");
	}
	return FText::Format(LOCTEXT("SalvoOn", "{0} shells: {1}"), Row.Shells, GetPlaceName(Row.Target));
}

FText VelbertHudModel::GetSalvoValue(const FVelbertSalvoRow& Row)
{
	return Row.Target == EVelbertPlace::None ? FText::Format(LOCTEXT("Shells", "{0} shells"), Row.Shells) : GetTimeText(Row.Seconds);
}

FText VelbertHudModel::GetEndTitle(const FVelbertEndRow& Row)
{
	switch (Row.Part)
	{
	case EVelbertEndPart::ColumnComes: return LOCTEXT("ColumnComes", "Column arrives in");
	case EVelbertEndPart::ColumnHere: return LOCTEXT("ColumnHere", "Inspection column");
	case EVelbertEndPart::HoldWorkshop: return LOCTEXT("Hold", "Hold the workshop");
	default: return FText();
	}
}

FText VelbertHudModel::GetEndValue(const FVelbertEndRow& Row)
{
	if (Row.Part == EVelbertEndPart::ColumnHere)
	{
		return FText::Format(LOCTEXT("Clues", "Clues {0}/{1}"), Row.Clues, Row.CluesToBreak);
	}
	return Row.Part == EVelbertEndPart::None ? FText() : GetTimeText(Row.Seconds);
}

FText VelbertHudModel::GetEndNote(const FVelbertEndRow& Row, const bool bIsDark)
{
	if (Row.Part == EVelbertEndPart::None)
	{
		return FText();
	}
	if (Row.Part == EVelbertEndPart::HoldWorkshop)
	{
		return LOCTEXT("HoldNote", "Then its tanks drive out");
	}
	return bIsDark ? LOCTEXT("ColumnNote", "Do not shoot, clear the road") : LOCTEXT("ColumnLit", "The workshop is still lit");
}

FText VelbertHudModel::GetTimeText(const int32 Seconds)
{
	using namespace VelbertHudModelPrivate;
	const int32 Left = FMath::Max(0, Seconds);
	return FText::FromString(FString::Printf(TEXT("%d:%02d"), Left / SecondsPerMinute, Left % SecondsPerMinute));
}

#undef LOCTEXT_NAMESPACE
