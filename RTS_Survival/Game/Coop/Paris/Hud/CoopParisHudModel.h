// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisSnapshot.h"
#include "RTS_Survival/GameUI/MiniMap/CustomIcons/MinimapIconTypes.h"

struct FCoopParisMap;

/** Title and description of a stage plate; the description may hold rich text tags. */
struct FCoopParisStageText
{
	FText Title;
	FText Description;
};

enum class ECoopParisLineLook : uint8
{
	Plain,
	Done,
	Danger
};

/** One line below the crowns in the tactical map: a nest, the metro door, the arteries, the mother nest. */
struct FCoopParisStateLine
{
	FText Label;
	FText Value;
	ECoopParisLineLook Look = ECoopParisLineLook::Plain;

	bool operator==(const FCoopParisStateLine& Other) const
	{
		return Look == Other.Look && Label.EqualTo(Other.Label) && Value.EqualTo(Other.Value);
	}
};

/** One icon on the minimap and in the world. */
struct FCoopParisMark
{
	uint32 Id = 0;
	EMinimapIconType Icon = EMinimapIconType::None;
	FVector Location = FVector::ZeroVector;
};

enum class ECoopParisCrownLook : uint8
{
	Free,
	Players,
	Soviets,
	Swallowed
};

enum class ECoopParisHoldSpeed : uint8
{
	Steady,
	Falling,
	FallingFast
};

/** What the hold bar shows; equal bars need no redraw. */
struct FCoopParisBar
{
	bool bIsShown = false;
	int32 Percent = 100;
	// Tenths of a percent, so that the bar moves smoothly.
	int32 Filled = 1000;
	ECoopParisHoldSpeed Speed = ECoopParisHoldSpeed::Steady;
	ECoopParisCrownLook Crowns[CoopParis::CrownCount] = {};
	uint8 Attacked = 0;

	bool operator==(const FCoopParisBar&) const = default;
};

/** All decisions of the HUD that need no widget. Texts are those of Tools/ParisMap/cinema/stages.json. */
namespace CoopParisHudModel
{
	/** @param bStartsSentence Writes "The Tower" instead of "the Tower". */
	FText GetPlace(ECoopParisCrown Crown, bool bStartsSentence = false);

	/**
	 * @brief The words on the plate of a stage at this moment.
	 * @param Stage Which plate.
	 * @param Authored Texts of the stage Blueprint; they stay where the match has nothing to add.
	 * @param Snapshot State of the match.
	 * @param Now Simulation milliseconds.
	 * @param MetroSeconds How long infantry must stand at the station.
	 * @param LostCrowns A bit per crown that was lost a moment ago; the card names it in red.
	 * @return Title and description.
	 */
	FCoopParisStageText MakeStageText(ECoopParisStage Stage, const FCoopParisStageText& Authored,
	                                  const FCoopParisSnapshot& Snapshot, int64 Now, int32 MetroSeconds,
	                                  uint8 LostCrowns = 0);

	/** @return "Tower", "Arc" or "Invalides", for narrow lines. */
	FText GetShortPlace(ECoopParisCrown Crown);
	/** @return Only lines with news: a nest that sleeps or a station that nobody has found has none. */
	TArray<FCoopParisStateLine> MakeStateLines(const FCoopParisSnapshot& Snapshot, int64 Now, int32 MetroSeconds);
	TArray<FCoopParisMark> MakeMarks(const FCoopParisSnapshot& Snapshot, const FCoopParisMap& Map);
	FCoopParisBar MakeBar(const FCoopParisSnapshot& Snapshot, bool bIsFilmOnScreen);

	/** @return Heading and reason of the last screen. */
	FCoopParisStageText MakeResultText(const FCoopParisSnapshot& Snapshot);
	/** @return False while the film of the end still runs. A match that was cut short does not wait for a film. */
	bool GetShowsResult(const FCoopParisSnapshot& Snapshot, bool bIsFilmOnScreen);
}

/** @brief Remembers for a while which crowns the players lost, because one changed number on a card is easy to miss. */
class FCoopParisCrownNews
{
public:
	static constexpr int64 NewsMs = 15000;

	/** A loss during a film becomes news after it. */
	void Step(const FCoopParisSnapshot& Snapshot, int64 Now, bool bIsFilmOnScreen);
	/** @return A bit per crown; one that was taken back or is overgrown is not in it. */
	uint8 GetLost(const FCoopParisSnapshot& Snapshot, int64 Now) const;

private:
	int64 M_LostAt[CoopParis::CrownCount] = {};
	uint8 M_Held = 0;
};

/** @brief Remembers which plates this PC has shown, so a finished stage fades out and never appears for a returning guest. */
class FCoopParisPlateFades
{
public:
	static constexpr int64 StayMs = 4000;
	static constexpr int64 FadeMs = 800;

	void Step(const FCoopParisSnapshot& Snapshot, int64 Now);
	/** @return 0 when the plate is not on the screen. */
	float GetOpacity(ECoopParisStage Stage, int64 Now) const;

private:
	struct FPlate
	{
		int64 EndedAt = 0;
		bool bIsActive = false;
		bool bHasEnded = false;
	};

	FPlate M_Plates[CoopParis::StageCount];
};
