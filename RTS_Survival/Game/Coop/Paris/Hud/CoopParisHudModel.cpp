// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisHudModel.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisMap.h"

#define LOCTEXT_NAMESPACE "CoopParisHud"

namespace CoopParisHudModelPrivate
{
	constexpr float PercentPerShare = 100.f;
	constexpr float StepsPerShare = 1000.f;
	constexpr int64 HeadquartersNewsMs = 10000;
	constexpr int32 EnoughCrowns = 2;

	// The crown is added to the first two.
	constexpr uint32 NestMark = 1;
	constexpr uint32 ArteryMark = 11;
	constexpr uint32 HeartMark = 21;
	constexpr uint32 MetroMark = 22;

	int32 CountCrowns(const FCoopParisSnapshot& Snapshot)
	{
		return FMath::CountBits(Snapshot.GetCountedCrowns());
	}

	int32 GetPercent(const float Share)
	{
		return FMath::Clamp(FMath::CeilToInt32(Share * PercentPerShare), 0, 100);
	}

	int32 GetSecondsUntil(const int64 At, const int64 Now)
	{
		return static_cast<int32>(FMath::DivideAndRoundUp(FMath::Max<int64>(At - Now, 0), CoopParis::MsPerSecond));
	}

	FText AddLine(const FText& Text, const FText& Line)
	{
		return FText::Format(INVTEXT("{0}\n{1}"), Text, Line);
	}

	FText MakeHeadquartersText(const FText& Authored, const FCoopParisSnapshot& Snapshot)
	{
		const FText Format = LOCTEXT("HQAttacked", "The {0} bank HQ is under attack: {1}%");
		FText Text;
		for (uint8 Player = 1; Player <= 2; ++Player)
		{
			if ((Snapshot.AttackedHeadquarters & CoopParis::PlayerBit(Player)) == 0)
			{
				continue;
			}
			const FText Bank = Player == 1 ? LOCTEXT("South", "south") : LOCTEXT("North", "north");
			const FText Line = FText::Format(Format, Bank, Snapshot.HeadquartersPercent[Player - 1]);
			Text = Text.IsEmpty() ? Line : AddLine(Text, Line);
		}
		return Text.IsEmpty() ? Authored : Text;
	}

	/** @return The short names of the crowns in a mask, with commas. */
	FText JoinCrowns(const uint8 Crowns)
	{
		FText Names;
		for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
		{
			const ECoopParisCrown Crown = CoopParis::CrownAt(Index);
			if ((Crowns & CoopParis::Bit(Crown)) != 0)
			{
				const FText Name = CoopParisHudModel::GetShortPlace(Crown);
				Names = Names.IsEmpty() ? Name : FText::Format(INVTEXT("{0}, {1}"), Names, Name);
			}
		}
		return Names;
	}

	FText MakeCrownsText(const FCoopParisSnapshot& Snapshot, const int64 Now, const uint8 LostCrowns)
	{
		const int32 Crowns = CountCrowns(Snapshot);
		FText Format = LOCTEXT("HoldNone",
			"Soviet hold: {0}%\nTake two crowns to bring the hold down.");
		if (Crowns >= EnoughCrowns)
		{
			Format = LOCTEXT("HoldFalls", "Soviet hold: {0}%\nCrowns: {1}/3 ({2})");
		}
		else if (Crowns > 0)
		{
			Format = LOCTEXT("HoldOne", "Soviet hold: {0}%\n"
				"Crowns: {1}/3 ({2}). Take one more to bring the hold down.");
		}
		FText Text = FText::Format(Format, GetPercent(Snapshot.Hold), Crowns, JoinCrowns(Snapshot.GetCountedCrowns()));
		if (LostCrowns != 0)
		{
			const FText Lost = FText::Format(LOCTEXT("CrownLost", "Lost: {0}"), JoinCrowns(LostCrowns));
			Text = AddLine(Text, Lost);
		}
		for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
		{
			const ECoopParisCrown Crown = CoopParis::CrownAt(Index);
			if ((Snapshot.Swallowed & CoopParis::Bit(Crown)) != 0)
			{
				Text = AddLine(Text, FText::Format(
					LOCTEXT("Swallowed", "The Purple Death covers {0}. Clear it to use that crown."),
					CoopParisHudModel::GetPlace(Crown)));
			}
		}
		const int64 GoneAt = Snapshot.SovietHeadquartersGoneAt;
		return GoneAt != 0 && Now < GoneAt + HeadquartersNewsMs
			       ? AddLine(Text, LOCTEXT("SovietHQ", "Soviet HQ destroyed: hold -25%")) : Text;
	}

	FCoopParisStageText MakeNestText(const FCoopParisStageText& Authored, const FCoopParisNestRow& Nest, const int64 Now)
	{
		const FText Place = CoopParisHudModel::GetPlace(Nest.Crown);
		if (Nest.Phase == ECoopParisNestPhase::Warned)
		{
			return {LOCTEXT("Shaking", "The ground is shaking"), FText::Format(
				LOCTEXT("KeepAway", "Keep infantry away from the shaft at {0}: {1} s"),
				Place, GetSecondsUntil(Nest.BurstAt, Now))};
		}
		if (Nest.Phase == ECoopParisNestPhase::Dead)
		{
			constexpr bool bStartsSentence = true;
			return {LOCTEXT("NestDead", "Nest destroyed"), FText::Format(LOCTEXT("NestClear", "{0} is clear."),
				CoopParisHudModel::GetPlace(Nest.Crown, bStartsSentence))};
		}
		if (Nest.Phase != ECoopParisNestPhase::Alive)
		{
			return Authored;
		}
		FText HowTo = LOCTEXT("NestHowTo", "Shoot your way to the shaft. Explosions and fire push the growth back.");
		if (Nest.Roots > 0)
		{
			HowTo = AddLine(HowTo, FText::Format(LOCTEXT("NestRoots", "Its roots protect it. Cut them first: {0} left"), Nest.Roots));
		}
		const FText Health = FText::Format(LOCTEXT("NestHealth", "Nest: {0}%"), Nest.HealthPercent);
		return {FText::Format(LOCTEXT("NestAlive", "Kill the nest at {0}"), Place),
			Nest.HealthPercent == CoopParis::UnknownPercent ? HowTo : AddLine(HowTo, Health)};
	}

	FCoopParisStageText MakeHeartText(const FCoopParisSnapshot& Snapshot)
	{
		const int32 Arteries = FMath::CountBits(Snapshot.LivingArteries & CoopParis::AllCrowns);
		if (Arteries > 0)
		{
			return {LOCTEXT("CutArteries", "Cut the arteries"), FText::Format(LOCTEXT("ArteriesLeft",
				"Shoot the soft part halfway along each artery.\nStill alive: {0}"), Arteries)};
		}
		const FText Where = LOCTEXT("HeartPlace", "It lies under the Tower.");
		const FText Health = FText::Format(LOCTEXT("HeartHealth", "Mother nest: {0}%"), Snapshot.HeartPercent);
		return {LOCTEXT("KillHeart", "Destroy the mother nest"),
			Snapshot.HeartPercent == CoopParis::UnknownPercent ? Where : AddLine(Where, Health)};
	}

	int32 GetMetroSecondsHeld(const FCoopParisSnapshot& Snapshot, const int32 MetroSeconds)
	{
		return FMath::Clamp(static_cast<int32>(Snapshot.MetroHeldMs / CoopParis::MsPerSecond), 0, MetroSeconds);
	}

	FCoopParisStageText MakeMetroText(const FCoopParisStageText& Authored, const FCoopParisSnapshot& Snapshot,
	                                  const int32 MetroSeconds)
	{
		const FText Free = LOCTEXT("FreeBurrowers", "Free the Burrowers");
		const int32 Held = GetMetroSecondsHeld(Snapshot, MetroSeconds);
		switch (Snapshot.Metro)
		{
		case ECoopParisMetroState::Found:
			return {Free, LOCTEXT("MetroFound", "Move infantry to the station entrance.")};
		case ECoopParisMetroState::Opening:
			return {Free, FText::Format(LOCTEXT("MetroOpening", "Opening the door: {0}/{1} s"),
				Held, MetroSeconds)};
		case ECoopParisMetroState::Blocked:
			return {Free, LOCTEXT("MetroBlocked", "The door stays shut while enemies are near.")};
		case ECoopParisMetroState::Freed:
			return {LOCTEXT("MetroFreed", "The Burrowers are free"),
				LOCTEXT("MetroSquads", "Each player gets one Burrower squad.")};
		case ECoopParisMetroState::Lost:
			return {LOCTEXT("MetroLost", "The station is lost"),
				LOCTEXT("MetroReached", "The growth has reached the metro.")};
		default:
			return Authored;
		}
	}

	void AddNestLine(TArray<FCoopParisStateLine>& Lines, const FCoopParisNestRow& Nest, const int64 Now)
	{
		const FText Label = FText::Format(LOCTEXT("NestLine", "Nest, {0}"), CoopParisHudModel::GetShortPlace(Nest.Crown));
		if (Nest.Phase == ECoopParisNestPhase::Warned)
		{
			Lines.Add({Label, FText::Format(LOCTEXT("OpensIn", "opens in {0} s"), GetSecondsUntil(Nest.BurstAt, Now)),
				ECoopParisLineLook::Danger});
		}
		if (Nest.Phase == ECoopParisNestPhase::Alive)
		{
			Lines.Add({Label, Nest.HealthPercent == CoopParis::UnknownPercent ? LOCTEXT("Open", "Open")
				: FText::Format(INVTEXT("{0}%"), Nest.HealthPercent), ECoopParisLineLook::Danger});
		}
		if (Nest.Phase == ECoopParisNestPhase::Dead)
		{
			Lines.Add({Label, LOCTEXT("Destroyed", "Destroyed"), ECoopParisLineLook::Done});
		}
	}

	void AddMetroLine(TArray<FCoopParisStateLine>& Lines, const FCoopParisSnapshot& Snapshot, const int32 MetroSeconds)
	{
		const FText Label = LOCTEXT("MetroDoor", "Metro door");
		if (Snapshot.Metro == ECoopParisMetroState::Opening)
		{
			Lines.Add({Label, FText::Format(LOCTEXT("MetroSeconds", "{0}/{1} s"),
				GetMetroSecondsHeld(Snapshot, MetroSeconds), MetroSeconds), ECoopParisLineLook::Plain});
		}
		if (Snapshot.Metro == ECoopParisMetroState::Blocked)
		{
			Lines.Add({Label, LOCTEXT("MetroStopped", "Enemies near"), ECoopParisLineLook::Danger});
		}
	}

	void AddMotherNestLines(TArray<FCoopParisStateLine>& Lines, const FCoopParisSnapshot& Snapshot, const int64 Now)
	{
		const int32 Arteries = FMath::CountBits(Snapshot.LivingArteries & CoopParis::AllCrowns);
		Lines.Add({LOCTEXT("ArteriesCut", "Arteries cut"),
			FText::Format(INVTEXT("{0}/{1}"), CoopParis::CrownCount - Arteries, CoopParis::CrownCount),
			Arteries > 0 ? ECoopParisLineLook::Plain : ECoopParisLineLook::Done});
		if (Snapshot.HeartPercent != CoopParis::UnknownPercent)
		{
			Lines.Add({LOCTEXT("MotherNest", "Mother nest"), FText::Format(INVTEXT("{0}%"), Snapshot.HeartPercent),
				ECoopParisLineLook::Danger});
		}
		if (Snapshot.NextSurgeAt > Now)
		{
			Lines.Add({LOCTEXT("NextSurge", "Next surge"),
				FText::Format(LOCTEXT("InSeconds", "{0} s"), GetSecondsUntil(Snapshot.NextSurgeAt, Now)),
				ECoopParisLineLook::Danger});
		}
	}

	ECoopParisCrownLook GetLook(const FCoopParisSnapshot& Snapshot, const uint8 Bit)
	{
		if ((Snapshot.Swallowed & Bit) != 0)
		{
			return ECoopParisCrownLook::Swallowed;
		}
		if ((Snapshot.PlayerFlags & Bit) != 0)
		{
			return ECoopParisCrownLook::Players;
		}
		return (Snapshot.SovietFlags & Bit) != 0 ? ECoopParisCrownLook::Soviets : ECoopParisCrownLook::Free;
	}
}

FText CoopParisHudModel::GetPlace(const ECoopParisCrown Crown, const bool bStartsSentence)
{
	switch (Crown)
	{
	case ECoopParisCrown::Tower:
		return bStartsSentence ? LOCTEXT("TowerFirst", "The Tower") : LOCTEXT("Tower", "the Tower");
	case ECoopParisCrown::Arc:
		return bStartsSentence ? LOCTEXT("ArcFirst", "The Arc de Triomphe") : LOCTEXT("Arc", "the Arc de Triomphe");
	default:
		return LOCTEXT("Invalides", "Les Invalides");
	}
}

FCoopParisStageText CoopParisHudModel::MakeStageText(const ECoopParisStage Stage, const FCoopParisStageText& Authored,
                                                     const FCoopParisSnapshot& Snapshot, const int64 Now,
                                                     const int32 MetroSeconds, const uint8 LostCrowns)
{
	using namespace CoopParisHudModelPrivate;
	switch (Stage)
	{
	case ECoopParisStage::KeepHQs:
		return {Authored.Title, MakeHeadquartersText(Authored.Description, Snapshot)};
	case ECoopParisStage::ThreeCrowns:
		return {Authored.Title, MakeCrownsText(Snapshot, Now, LostCrowns)};
	case ECoopParisStage::NestFirst:
	case ECoopParisStage::NestSecond:
	case ECoopParisStage::NestThird:
		return MakeNestText(Authored,
			Snapshot.Nests[static_cast<int32>(Stage) - static_cast<int32>(ECoopParisStage::NestFirst)], Now);
	case ECoopParisStage::MotherNest:
		return MakeHeartText(Snapshot);
	case ECoopParisStage::LastMetro:
		return MakeMetroText(Authored, Snapshot, MetroSeconds);
	default:
		return Authored;
	}
}

FText CoopParisHudModel::GetShortPlace(const ECoopParisCrown Crown)
{
	switch (Crown)
	{
	case ECoopParisCrown::Tower: return LOCTEXT("TowerShort", "Tower");
	case ECoopParisCrown::Arc: return LOCTEXT("ArcShort", "Arc");
	default: return LOCTEXT("InvalidesShort", "Invalides");
	}
}

TArray<FCoopParisStateLine> CoopParisHudModel::MakeStateLines(const FCoopParisSnapshot& Snapshot, const int64 Now,
                                                             const int32 MetroSeconds)
{
	using namespace CoopParisHudModelPrivate;
	TArray<FCoopParisStateLine> Lines;
	if (Snapshot.GetIsOver())
	{
		return Lines;
	}
	for (const FCoopParisNestRow& Nest : Snapshot.Nests)
	{
		AddNestLine(Lines, Nest, Now);
	}
	AddMetroLine(Lines, Snapshot, MetroSeconds);
	if (Snapshot.Phase == ECoopParisPhase::MotherNest)
	{
		AddMotherNestLines(Lines, Snapshot, Now);
	}
	return Lines;
}

TArray<FCoopParisMark> CoopParisHudModel::MakeMarks(const FCoopParisSnapshot& Snapshot, const FCoopParisMap& Map)
{
	using namespace CoopParisHudModelPrivate;
	TArray<FCoopParisMark> Marks;
	if (Snapshot.Phase == ECoopParisPhase::Over)
	{
		return Marks;
	}
	for (const FCoopParisNestRow& Nest : Snapshot.Nests)
	{
		const bool bIsWarned = Nest.Phase == ECoopParisNestPhase::Warned;
		if (bIsWarned || Nest.Phase == ECoopParisNestPhase::Alive)
		{
			Marks.Add({NestMark + static_cast<uint32>(Nest.Crown),
				bIsWarned ? EMinimapIconType::IncomingWaveBadge : EMinimapIconType::AttackTarget, Map.GetNest(Nest.Crown)});
		}
	}
	const bool bIsMetroOpen = Snapshot.Metro == ECoopParisMetroState::Found
		|| Snapshot.Metro == ECoopParisMetroState::Opening || Snapshot.Metro == ECoopParisMetroState::Blocked;
	if (bIsMetroOpen)
	{
		Marks.Add({MetroMark, EMinimapIconType::Objective, Map.Metro});
	}
	if (Snapshot.Phase != ECoopParisPhase::MotherNest)
	{
		return Marks;
	}
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		const ECoopParisCrown Crown = CoopParis::CrownAt(Index);
		if ((Snapshot.LivingArteries & CoopParis::Bit(Crown)) != 0)
		{
			Marks.Add({ArteryMark + Index, EMinimapIconType::AttackTarget, Map.GetWeakSpot(Crown)});
		}
	}
	Marks.Add({HeartMark, EMinimapIconType::EnemyBoss, Map.Heart});
	return Marks;
}

FCoopParisBar CoopParisHudModel::MakeBar(const FCoopParisSnapshot& Snapshot, const bool bIsFilmOnScreen)
{
	using namespace CoopParisHudModelPrivate;
	FCoopParisBar Bar;
	const bool bIsPhase = Snapshot.Phase == ECoopParisPhase::Crowns || Snapshot.Phase == ECoopParisPhase::Breaking;
	Bar.bIsShown = bIsPhase && not bIsFilmOnScreen && not Snapshot.GetIsOver();
	Bar.Percent = GetPercent(Snapshot.Hold);
	Bar.Filled = FMath::Clamp(FMath::RoundToInt32(Snapshot.Hold * StepsPerShare), 0, FMath::RoundToInt32(StepsPerShare));
	if (Snapshot.Loss > 0.f && Bar.Filled > 0)
	{
		Bar.Speed = CountCrowns(Snapshot) == CoopParis::CrownCount ? ECoopParisHoldSpeed::FallingFast
			            : ECoopParisHoldSpeed::Falling;
	}
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		Bar.Crowns[Index] = GetLook(Snapshot, CoopParis::Bit(CoopParis::CrownAt(Index)));
	}
	Bar.Attacked = Snapshot.AttackedCrowns & Snapshot.PlayerFlags & CoopParis::AllCrowns;
	return Bar;
}

FCoopParisStageText CoopParisHudModel::MakeResultText(const FCoopParisSnapshot& Snapshot)
{
	switch (Snapshot.Result)
	{
	case ECoopParisResult::Victory:
		return {LOCTEXT("Victory", "VICTORY"), LOCTEXT("VictoryReason", "The mother nest is dead.")};
	case ECoopParisResult::Defeat:
		return {LOCTEXT("Defeat", "DEFEAT"), Snapshot.LostHeadquarters == 1
			? LOCTEXT("SouthLost", "The south bank HQ was destroyed.")
			: LOCTEXT("NorthLost", "The north bank HQ was destroyed.")};
	case ECoopParisResult::HostLeft:
		return {LOCTEXT("Ended", "MATCH ENDED"), LOCTEXT("HostLeft", "The host left the match.")};
	default:
		return {LOCTEXT("Stopped", "MATCH STOPPED"), LOCTEXT("StoppedReason", "A part of the map could not start.")};
	}
}

bool CoopParisHudModel::GetShowsResult(const FCoopParisSnapshot& Snapshot, const bool bIsFilmOnScreen)
{
	const bool bIsCutShort = Snapshot.Result == ECoopParisResult::Stopped || Snapshot.Result == ECoopParisResult::HostLeft;
	return Snapshot.GetIsOver() && (bIsCutShort || not bIsFilmOnScreen);
}

void FCoopParisCrownNews::Step(const FCoopParisSnapshot& Snapshot, const int64 Now, const bool bIsFilmOnScreen)
{
	if (bIsFilmOnScreen)
	{
		return;
	}
	const uint8 Held = Snapshot.GetCountedCrowns();
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		if ((M_Held & ~Held & CoopParis::Bit(CoopParis::CrownAt(Index))) != 0)
		{
			M_LostAt[Index] = Now;
		}
	}
	M_Held = Held;
}

uint8 FCoopParisCrownNews::GetLost(const FCoopParisSnapshot& Snapshot, const int64 Now) const
{
	uint8 Lost = 0;
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		const uint8 Bit = CoopParis::Bit(CoopParis::CrownAt(Index));
		// The card has its own line about an overgrown crown.
		const bool bIsNews = M_LostAt[Index] != 0 && Now < M_LostAt[Index] + NewsMs;
		Lost |= bIsNews && ((Snapshot.GetCountedCrowns() | Snapshot.Swallowed) & Bit) == 0 ? Bit : 0;
	}
	return Lost;
}

void FCoopParisPlateFades::Step(const FCoopParisSnapshot& Snapshot, const int64 Now)
{
	for (int32 Index = 0; Index < CoopParis::StageCount; ++Index)
	{
		FPlate& Plate = M_Plates[Index];
		const ECoopParisStageState State = Snapshot.Stages[Index];
		const bool bIsActive = State == ECoopParisStageState::Active;
		const bool bIsEnded = State == ECoopParisStageState::Completed || State == ECoopParisStageState::Failed;
		if (Plate.bIsActive && bIsEnded)
		{
			Plate.bHasEnded = true;
			Plate.EndedAt = Now;
		}
		Plate.bIsActive = bIsActive;
		Plate.bHasEnded &= bIsEnded;
	}
}

float FCoopParisPlateFades::GetOpacity(const ECoopParisStage Stage, const int64 Now) const
{
	const FPlate& Plate = M_Plates[static_cast<int32>(Stage) - 1];
	if (Plate.bIsActive)
	{
		return 1.f;
	}
	if (not Plate.bHasEnded)
	{
		return 0.f;
	}
	const int64 Fading = Now - Plate.EndedAt - StayMs;
	return 1.f - FMath::Clamp(static_cast<float>(Fading) / FadeMs, 0.f, 1.f);
}

#undef LOCTEXT_NAMESPACE
