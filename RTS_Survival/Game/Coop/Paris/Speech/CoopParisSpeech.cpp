// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisSpeech.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

namespace CoopParisSpeechPrivate
{
	constexpr uint8 SouthPlayer = 1;
	constexpr uint8 NorthPlayer = 2;
	// Below this health the call for help goes to both players.
	constexpr uint8 LastHelpPercent = 35;
	constexpr uint8 HalfPercent = 50;
	constexpr int64 OrdersDelaySeconds = 2;
	constexpr int64 ContestedSeconds = 2;
	// Leaves room for the lines about the capture itself and about two crowns.
	constexpr int64 GiftDelaySeconds = 12;
	// The line about the hold is this long; the warning about the nest would cut it off.
	constexpr int64 HoldLineSeconds = 6;
	constexpr int64 DecisionDelaySeconds = 3;
	constexpr int64 HowToDelaySeconds = 20;
	constexpr int64 HazmatDelaySeconds = 5;
	constexpr int64 FirstCallSeconds = 120;
	constexpr int64 AdvisorAfterCallSeconds = 8;
	constexpr int64 SecondCallSeconds = 360;
	constexpr int64 ThirdCallSeconds = 45;
	// The lines before these two take longer than the 8 s of the script, and a line of this priority would then be lost.
	constexpr int64 WhoDelaySeconds = 15;
	constexpr int64 BurrowersOnNestSeconds = 20;
	constexpr int64 ArteryWhereSeconds = 15;
	// Long enough to hear the line and step back.
	constexpr int64 SurgeNoticeSeconds = 5;
	constexpr int32 HeartImmuneLines = 2;

	/** @return Whether a bit that was not set is set now. */
	bool GetIsNew(const uint8 Before, const uint8 Now, const uint8 Bit)
	{
		return (Now & Bit) != 0 && (Before & Bit) == 0;
	}

	int32 Count(const uint8 Mask)
	{
		return FMath::CountBits(Mask & CoopParis::AllCrowns);
	}

	bool GetIsStationOpenForCalls(const FCoopParisSnapshot& Snapshot)
	{
		return Snapshot.Metro != ECoopParisMetroState::Freed && Snapshot.Metro != ECoopParisMetroState::Lost;
	}

	uint32 MakeKey(const ECoopParisLine Line, const uint8 Audience)
	{
		constexpr uint32 AudienceShift = 16;
		return static_cast<uint32>(Line) | (static_cast<uint32>(Audience) << AudienceShift);
	}
}

void FCoopParisSpeech::Step(const FCoopParisSpeechFacts& Facts, TArray<FCoopParisSpokenCue>& OutCues)
{
	if (Facts.Snapshot == nullptr)
	{
		return;
	}
	const FCoopParisSnapshot& Snapshot = *Facts.Snapshot;
	if (not bM_HasLast)
	{
		bM_HasLast = true;
		M_Last = Snapshot;
		M_LastHeldByPlayers = Snapshot.PlayerFlags;
		return;
	}
	if (Facts.bIsFilmRunning || Snapshot.GetIsOver() || Snapshot.Phase == ECoopParisPhase::Over)
	{
		// What changes during a film is still a change after it, except a fight that nobody could watch.
		FMemory::Memzero(M_ContestedSince);
		return;
	}
	M_Now = Facts.Now;
	M_Out = &OutCues;
	StepStart(Facts);
	StepCrowns(Facts);
	StepStrikes(Facts);
	StepHeadquarters(Snapshot);
	StepHold(Snapshot);
	StepNests(Snapshot);
	StepGrowth(Facts);
	StepMetro(Facts);
	StepArteries(Facts);
	StepHeart(Facts);
	M_Out = nullptr;
	M_Last = Snapshot;
}

FCoopParisSpeech::FGroupClock& FCoopParisSpeech::GetClock(const ECoopParisLine Line, const uint8 Audience)
{
	return M_Clocks.FindOrAdd(CoopParisSpeechPrivate::MakeKey(Line, Audience));
}

int64 FCoopParisSpeech::GetSpokenAt(const ECoopParisLine Line) const
{
	const FGroupClock* const Clock = M_Clocks.Find(CoopParisSpeechPrivate::MakeKey(Line, CoopParis::BothPlayers));
	return Clock ? Clock->LastAt : 0;
}

bool FCoopParisSpeech::GetIsDue(const int64 Since, const int64 DelaySeconds) const
{
	return Since != 0 && M_Now >= Since + DelaySeconds * CoopParis::MsPerSecond;
}

bool FCoopParisSpeech::GetMaySpeak(const FCoopParisLineGroup& Group, const FGroupClock& Clock) const
{
	if (Clock.Spoken == 0)
	{
		return true;
	}
	return not Group.bIsOnce && M_Now >= Clock.LastAt + Group.PauseSeconds * CoopParis::MsPerSecond;
}

bool FCoopParisSpeech::Speak(const ECoopParisLine Line, const uint8 Audience, const bool bTakesTurns)
{
	const uint16 First = static_cast<uint16>(Line);
	const FCoopParisLineGroup* const Group = CoopParisCues::FindGroup(First);
	FGroupClock& Clock = GetClock(Line, Audience);
	if (Group == nullptr || not GetMaySpeak(*Group, Clock))
	{
		return false;
	}
	FCoopParisSpokenCue& Row = M_Out->AddDefaulted_GetRef();
	Row.Cue = static_cast<uint16>(First + (bTakesTurns ? Clock.Spoken % Group->Variants : 0));
	Row.Audience = Audience;
	Clock.LastAt = M_Now;
	++Clock.Spoken;
	return true;
}

void FCoopParisSpeech::StepStart(const FCoopParisSpeechFacts& Facts)
{
	using namespace CoopParisSpeechPrivate;
	if (GetIsDue(Facts.OpeningOverAt, OrdersDelaySeconds))
	{
		Speak(ECoopParisLine::Orders);
	}
	for (const uint8 Player : {SouthPlayer, NorthPlayer})
	{
		if ((Facts.ConcordeOrders & CoopParis::PlayerBit(Player)) != 0)
		{
			Speak(ECoopParisLine::Concorde, CoopParis::PlayerBit(Player));
		}
	}
}

void FCoopParisSpeech::StepCrowns(const FCoopParisSpeechFacts& Facts)
{
	const FCoopParisSnapshot& Snapshot = *Facts.Snapshot;
	if (Snapshot.Phase != ECoopParisPhase::Crowns)
	{
		return;
	}
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		StepCrown(Facts, CoopParis::CrownAt(Index));
	}
	StepHeldCount(Snapshot);
	M_LastGrowthNear = Facts.GrowthNearCrowns;
}

void FCoopParisSpeech::StepCrown(const FCoopParisSpeechFacts& Facts, const ECoopParisCrown Crown)
{
	using namespace CoopParisSpeechPrivate;
	const FCoopParisSnapshot& Snapshot = *Facts.Snapshot;
	const uint8 Bit = CoopParis::Bit(Crown);
	const bool bIsPlayers = (Snapshot.PlayerFlags & Bit) != 0;
	if (GetIsNew(M_Last.GetCountedCrowns(), Snapshot.GetCountedCrowns(), Bit))
	{
		Speak(CoopParisCues::AtCrown(ECoopParisLine::Taken, Crown));
		int64& FirstHeldAt = M_FirstHeldAt[static_cast<int32>(Crown)];
		FirstHeldAt = FirstHeldAt == 0 ? M_Now : FirstHeldAt;
	}
	if (GetIsNew(M_Last.SovietFlags, Snapshot.SovietFlags, Bit) && (M_LastHeldByPlayers & Bit) != 0)
	{
		Speak(CoopParisCues::AtCrown(ECoopParisLine::Lost, Crown));
	}
	if (GetIsNew(M_Last.Swallowed, Snapshot.Swallowed, Bit))
	{
		// The second text promises the crown back, which is only true for its last holder.
		Speak(CoopParisCues::AtCrown(ECoopParisLine::Swallowed, Crown), CoopParis::BothPlayers, bIsPlayers);
	}
	if (GetIsNew(M_LastGrowthNear, Facts.GrowthNearCrowns, Bit) && (Snapshot.Swallowed & Bit) == 0)
	{
		Speak(CoopParisCues::AtCrown(ECoopParisLine::GrowthNear, Crown));
	}
	if (bIsPlayers)
	{
		M_LastHeldByPlayers |= Bit;
	}
	else if ((Snapshot.SovietFlags & Bit) != 0)
	{
		M_LastHeldByPlayers &= ~Bit;
	}
	StepContested(Snapshot, Crown);
	StepGift(Crown);
}

void FCoopParisSpeech::StepContested(const FCoopParisSnapshot& Snapshot, const ECoopParisCrown Crown)
{
	using namespace CoopParisSpeechPrivate;
	int64& Since = M_ContestedSince[static_cast<int32>(Crown)];
	if ((Snapshot.AttackedCrowns & Snapshot.GetCountedCrowns() & CoopParis::Bit(Crown)) == 0)
	{
		Since = 0;
		return;
	}
	Since = Since == 0 ? M_Now : Since;
	if (GetIsDue(Since, ContestedSeconds))
	{
		Speak(CoopParisCues::AtCrown(ECoopParisLine::Contested, Crown));
	}
}

void FCoopParisSpeech::StepGift(const ECoopParisCrown Crown)
{
	if (GetIsDue(M_FirstHeldAt[static_cast<int32>(Crown)], CoopParisSpeechPrivate::GiftDelaySeconds))
	{
		Speak(CoopParisCues::AtCrown(ECoopParisLine::Gift, Crown));
	}
}

void FCoopParisSpeech::StepHeldCount(const FCoopParisSnapshot& Snapshot)
{
	constexpr int32 Enough = 2;
	const int32 Before = CoopParisSpeechPrivate::Count(M_Last.GetCountedCrowns());
	const int32 Now = CoopParisSpeechPrivate::Count(Snapshot.GetCountedCrowns());
	if (Now == Before)
	{
		return;
	}
	if (Now >= Enough && Before < Enough)
	{
		Speak(ECoopParisLine::HoldTwo);
	}
	if (Now == CoopParis::CrownCount)
	{
		Speak(ECoopParisLine::HoldThree);
	}
	if (Now < Enough && Before >= Enough)
	{
		Speak(ECoopParisLine::HoldStopped);
	}
}

void FCoopParisSpeech::StepHold(const FCoopParisSnapshot& Snapshot)
{
	struct FThreshold
	{
		float Share;
		ECoopParisLine Line;
	};
	constexpr FThreshold Lowest[] = {
		{0.25f, ECoopParisLine::Hold25}, {0.5f, ECoopParisLine::Hold50}, {0.75f, ECoopParisLine::Hold75}};
	if (Snapshot.Phase != ECoopParisPhase::Crowns)
	{
		return;
	}
	for (const FThreshold& Threshold : Lowest)
	{
		if (Snapshot.Hold <= Threshold.Share && M_Last.Hold > Threshold.Share)
		{
			// A big loss can pass two at once; only the lower one is still true.
			Speak(Threshold.Line);
			return;
		}
	}
}

void FCoopParisSpeech::StepStrikes(const FCoopParisSpeechFacts& Facts)
{
	using namespace CoopParisSpeechPrivate;
	for (const uint8 Player : {SouthPlayer, NorthPlayer})
	{
		if ((Facts.StrikeRecharged & CoopParis::PlayerBit(Player)) != 0)
		{
			Speak(ECoopParisLine::StrikeReady, CoopParis::PlayerBit(Player));
		}
	}
}

void FCoopParisSpeech::StepHeadquarters(const FCoopParisSnapshot& Snapshot)
{
	using namespace CoopParisSpeechPrivate;
	if (Snapshot.SovietHeadquartersGoneAt != 0 && M_Last.SovietHeadquartersGoneAt == 0)
	{
		Speak(ECoopParisLine::SovietHeadquartersDown);
	}
	for (const uint8 Player : {SouthPlayer, NorthPlayer})
	{
		const uint8 Percent = Snapshot.HeadquartersPercent[Player - 1];
		if ((Snapshot.AttackedHeadquarters & CoopParis::PlayerBit(Player)) == 0 || Percent == 0)
		{
			continue;
		}
		const bool bIsSouth = Player == SouthPlayer;
		if (Percent < LastHelpPercent)
		{
			Speak(bIsSouth ? ECoopParisLine::HelpLastSouth : ECoopParisLine::HelpLastNorth);
			continue;
		}
		// The owner sees the attack; the call is for the partner.
		const uint8 Partner = bIsSouth ? NorthPlayer : SouthPlayer;
		Speak(bIsSouth ? ECoopParisLine::HelpSouth : ECoopParisLine::HelpNorth, CoopParis::PlayerBit(Partner));
	}
}

void FCoopParisSpeech::StepNests(const FCoopParisSnapshot& Snapshot)
{
	StepNestWarnings(Snapshot);
	for (int32 Ordinal = 0; Ordinal < CoopParis::CrownCount; ++Ordinal)
	{
		const FCoopParisNestRow& Nest = Snapshot.Nests[Ordinal];
		if (Nest.Phase == M_Last.Nests[Ordinal].Phase)
		{
			continue;
		}
		if (Nest.Phase == ECoopParisNestPhase::Dead)
		{
			Speak(CoopParisCues::AtCrown(ECoopParisLine::NestDead, Nest.Crown));
		}
		// The film tells about the first one.
		if (Nest.Phase == ECoopParisNestPhase::Alive && Ordinal > 0)
		{
			Speak(CoopParisCues::AtCrown(ECoopParisLine::NestOpen, Nest.Crown));
		}
	}
}

void FCoopParisSpeech::StepNestWarnings(const FCoopParisSnapshot& Snapshot)
{
	const int64 HoldLineAt = FMath::Max3(GetSpokenAt(ECoopParisLine::Hold75), GetSpokenAt(ECoopParisLine::Hold50),
	                                     GetSpokenAt(ECoopParisLine::Hold25));
	if (HoldLineAt != 0 && not GetIsDue(HoldLineAt, CoopParisSpeechPrivate::HoldLineSeconds))
	{
		return;
	}
	for (int32 Ordinal = 0; Ordinal < CoopParis::CrownCount; ++Ordinal)
	{
		const FCoopParisNestRow& Nest = Snapshot.Nests[Ordinal];
		const uint8 Bit = static_cast<uint8>(1 << Ordinal);
		if (Nest.Phase != ECoopParisNestPhase::Warned || (M_WarnedNests & Bit) != 0)
		{
			continue;
		}
		M_WarnedNests |= Bit;
		Speak(CoopParisCues::AtCrown(ECoopParisLine::NestWarning, Nest.Crown));
		constexpr int32 Second = 1;
		if (Ordinal == Second && CoopParisSpeechPrivate::GetIsStationOpenForCalls(Snapshot))
		{
			Speak(ECoopParisLine::MetroLastCall);
		}
	}
}

void FCoopParisSpeech::StepRootAdvice(const FCoopParisSpeechFacts& Facts)
{
	const FCoopParisSnapshot& Snapshot = *Facts.Snapshot;
	const uint8 Fighters = M_RootAdvice.Step(M_Now, Snapshot.Nests, Facts.NestHitters);
	if (Fighters != 0)
	{
		Speak(ECoopParisLine::NestHowTo, Fighters);
	}
	const auto GetIsDead = [](const FCoopParisNestRow& Nest) { return Nest.Phase == ECoopParisNestPhase::Dead; };
	const uint8 Untold = M_RootAdvice.GetUntold();
	if (Untold != 0 && GetIsDue(Facts.TurnOverAt, CoopParisSpeechPrivate::HowToDelaySeconds)
		&& not MakeArrayView(Snapshot.Nests).ContainsByPredicate(GetIsDead))
	{
		Speak(ECoopParisLine::NestHowTo, Untold);
		M_RootAdvice.NoteTold(Untold, M_Now);
	}
}

void FCoopParisSpeech::StepGrowth(const FCoopParisSpeechFacts& Facts)
{
	using namespace CoopParisSpeechPrivate;
	if (GetIsDue(Facts.TurnOverAt, DecisionDelaySeconds) && Facts.Snapshot->Phase == ECoopParisPhase::Crowns)
	{
		Speak(ECoopParisLine::TurnDecision);
	}
	StepRootAdvice(Facts);
	if (Facts.bHasLostInfantryToGrowth)
	{
		Speak(ECoopParisLine::FirstInfantryLost);
	}
	if (GetIsDue(GetSpokenAt(ECoopParisLine::FirstInfantryLost), HazmatDelaySeconds)
		&& GetSpokenAt(ECoopParisLine::HazmatHave) == 0 && GetSpokenAt(ECoopParisLine::HazmatNone) == 0)
	{
		Speak(Facts.bHasHazmatInfantry ? ECoopParisLine::HazmatHave : ECoopParisLine::HazmatNone);
	}
	if (Facts.bHasGrowthOnTanks)
	{
		Speak(ECoopParisLine::GrowthOnTanks);
	}
	if (Facts.bHasHarvestLostPost)
	{
		Speak(ECoopParisLine::HarvestLosesPost);
	}
}

void FCoopParisSpeech::StepMetro(const FCoopParisSpeechFacts& Facts)
{
	using namespace CoopParisSpeechPrivate;
	StepMetroCalls(Facts);
	StepMetroDoor(*Facts.Snapshot);
	if (GetIsDue(M_FreedAt, WhoDelaySeconds))
	{
		Speak(ECoopParisLine::MetroWho);
	}
	if (Facts.bHasLivingBurrowers && GetIsDue(Facts.BreakOverAt, BurrowersOnNestSeconds))
	{
		Speak(ECoopParisLine::MetroMotherNest);
	}
}

void FCoopParisSpeech::StepMetroCalls(const FCoopParisSpeechFacts& Facts)
{
	using namespace CoopParisSpeechPrivate;
	if (Facts.Snapshot->Metro != ECoopParisMetroState::Unknown)
	{
		return;
	}
	if (GetIsDue(Facts.OpeningOverAt, FirstCallSeconds))
	{
		Speak(ECoopParisLine::MetroCall1);
	}
	if (GetIsDue(GetSpokenAt(ECoopParisLine::MetroCall1), AdvisorAfterCallSeconds))
	{
		Speak(ECoopParisLine::MetroAdvisor);
	}
	if (GetIsDue(Facts.OpeningOverAt, SecondCallSeconds))
	{
		Speak(ECoopParisLine::MetroCall2);
	}
	if (GetIsDue(Facts.TurnOverAt, ThirdCallSeconds))
	{
		Speak(ECoopParisLine::MetroCall3);
	}
}

void FCoopParisSpeech::StepMetroDoor(const FCoopParisSnapshot& Snapshot)
{
	const ECoopParisMetroState State = Snapshot.Metro;
	if (State == ECoopParisMetroState::Blocked && Snapshot.MetroHeldMs > 0)
	{
		Speak(ECoopParisLine::MetroContested);
	}
	if (State == M_Last.Metro)
	{
		return;
	}
	const bool bIsFirstNestOut = Snapshot.Nests[0].Phase == ECoopParisNestPhase::Alive
		|| Snapshot.Nests[0].Phase == ECoopParisNestPhase::Dead;
	switch (State)
	{
	case ECoopParisMetroState::Found:
		Speak(ECoopParisLine::MetroNear);
		break;
	case ECoopParisMetroState::Opening:
		Speak(ECoopParisLine::MetroHold);
		break;
	case ECoopParisMetroState::Freed:
		M_FreedAt = M_Now;
		Speak(bIsFirstNestOut ? ECoopParisLine::MetroFreedLate : ECoopParisLine::MetroFreedEarly);
		break;
	case ECoopParisMetroState::Lost:
		Speak(ECoopParisLine::MetroLost);
		break;
	default:
		break;
	}
}

void FCoopParisSpeech::StepArteries(const FCoopParisSpeechFacts& Facts)
{
	using namespace CoopParisSpeechPrivate;
	if (Facts.BreakOverAt == 0)
	{
		return;
	}
	const uint8 Living = Facts.Snapshot->LivingArteries & CoopParis::AllCrowns;
	if (M_ArteriesToldAt == 0)
	{
		constexpr ECoopParisLine ByCount[] = {ECoopParisLine::ArteriesNone, ECoopParisLine::ArteriesOne,
			ECoopParisLine::ArteriesTwo, ECoopParisLine::ArteriesThree};
		M_ArteriesToldAt = M_Now;
		M_LastArteries = Living;
		Speak(ByCount[Count(Living)]);
		return;
	}
	if (Living != 0 && not Facts.bHasArteryBeenHit && GetIsDue(M_ArteriesToldAt, ArteryWhereSeconds))
	{
		Speak(ECoopParisLine::ArteryWhere);
	}
	const uint8 Cut = M_LastArteries & ~Living;
	M_LastArteries = Living;
	if (Cut != 0 && Living == 0)
	{
		Speak(ECoopParisLine::HeartVulnerable);
		return;
	}
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		const ECoopParisCrown Crown = CoopParis::CrownAt(Index);
		if ((Cut & CoopParis::Bit(Crown)) != 0)
		{
			Speak(CoopParisCues::AtCrown(ECoopParisLine::ArteryCut, Crown));
		}
	}
}

void FCoopParisSpeech::StepHeart(const FCoopParisSpeechFacts& Facts)
{
	using namespace CoopParisSpeechPrivate;
	const FCoopParisSnapshot& Snapshot = *Facts.Snapshot;
	if (Facts.bHasRetreatLeftMap)
	{
		Speak(ECoopParisLine::HarvestRetreat);
	}
	if (Snapshot.Phase != ECoopParisPhase::MotherNest)
	{
		return;
	}
	// The fact stays true after the first hit, so without a limit this would go on every minute.
	if (Facts.bHasHeartImmuneHits && Snapshot.LivingArteries != 0
		&& GetClock(ECoopParisLine::HeartImmune, CoopParis::BothPlayers).Spoken < HeartImmuneLines)
	{
		Speak(ECoopParisLine::HeartImmune);
	}
	StepSurge(Facts);
	// Unknown is above every percentage.
	if (Snapshot.HeartPercent <= HalfPercent)
	{
		Speak(ECoopParisLine::HeartHalf);
	}
}

void FCoopParisSpeech::StepSurge(const FCoopParisSpeechFacts& Facts)
{
	const int64 Left = Facts.Snapshot->NextSurgeAt - M_Now;
	const int32 Next = Facts.SurgeCount + 1;
	// The time of a surge is corrected a little while it nears, so the surge itself is remembered and not its time.
	if (Left <= 0 || Left > CoopParisSpeechPrivate::SurgeNoticeSeconds * CoopParis::MsPerSecond || M_AnnouncedSurge == Next)
	{
		return;
	}
	M_AnnouncedSurge = Next;
	Speak(ECoopParisLine::Surge);
}
