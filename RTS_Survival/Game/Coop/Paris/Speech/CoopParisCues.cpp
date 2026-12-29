// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisCues.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "Misc/PackageName.h"
#include "RTS_Survival/Game/Coop/Missions/View/CoopMissionView.h"
#include "RTS_Survival/GameUI/Portrait/RTSPortraitTypes.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Sound/SoundBase.h"

namespace CoopParisCuesPrivate
{
	const TCHAR* const CataloguePath =
		TEXT("/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Paris/DataAssets/DA_CoopParis_Cues.DA_CoopParis_Cues");

	constexpr bool Once = true;
	constexpr bool Patient = true;

	// Priorities and pauses of Tools/ParisMap/cinema/lines.json. Columns: first line, variants, priority, pause, once, patient.
	constexpr FCoopParisLineGroup Groups[] = {
		{1, 1, 2, 0, Once},
		{2, 2, 2, 30}, {4, 2, 2, 30}, {6, 2, 2, 30},
		{8, 2, 2, 30}, {10, 2, 2, 30}, {12, 2, 2, 30},
		{14, 2, 2, 75}, {16, 2, 2, 75}, {18, 2, 2, 75},
		{20, 2, 2, 90}, {22, 2, 2, 90}, {24, 2, 2, 90},
		{26, 1, 3, 0, Once}, {27, 1, 3, 0, Once}, {28, 1, 3, 0, Once},
		{29, 2, 4, 170},
		{31, 1, 2, 0, Once}, {32, 2, 3, 180}, {34, 2, 2, 120},
		{36, 1, 1, 0, Once}, {37, 1, 1, 0, Once}, {38, 1, 1, 0, Once},
		{39, 2, 1}, {41, 2, 1}, {43, 2, 1},
		{45, 2, 1}, {47, 2, 1}, {49, 2, 1},
		{51, 1, 2, 0, Once},
		// FCoopParisRootAdvice decides how often. In a fight others speak all the time, and without it the units die.
		{52, 1, 2, 0, not Once, Patient},
		{53, 2, 2, 120}, {55, 2, 2, 120}, {57, 2, 2, 120},
		{59, 1, 1, 0, Once}, {60, 1, 3, 0, Once}, {61, 1, 3, 0, Once}, {62, 1, 3, 0, Once}, {63, 1, 4, 0, Once},
		{64, 2, 2}, {66, 2, 2}, {68, 2, 2},
		{70, 1, 1, 0, Once},
		{71, 2, 1, 90}, {73, 1, 1, 120}, {74, 2, 1, 90}, {76, 1, 1, 120},
		{77, 2, 3, 120},
		{79, 1, 3, 0, Once}, {80, 1, 3, 0, Once}, {81, 1, 4, 0, Once}, {82, 1, 2, 0, Once},
		{83, 1, 2, 0, Once}, {84, 1, 1, 0, Once}, {85, 2, 3, 30},
		{87, 1, 1, 0, Once}, {88, 1, 1, 0, Once}, {89, 1, 4, 0, Once},
		{90, 1, 1, 0, Once}, {91, 1, 2, 0, Once}, {92, 1, 4, 0, Once},
		{93, 1, 1, 0, Once}, {94, 1, 1, 0, Once}, {95, 1, 1, 0, Once}, {96, 1, 1, 0, Once}, {97, 1, 2, 0, Once},
		{98, 1, 2, 0, Once}, {99, 1, 2, 0, Once}, {100, 1, 2, 0, Once},
		{101, 2, 2, 60}, {103, 1, 1, 0, Once}, {104, 3, 1}, {107, 1, 2, 0, Once}, {108, 1, 4, 0, Once},
	};

	struct FFilmLines
	{
		ECoopParisFilm Film;
		// First row of the cut that has words, and the line of that row; the next rows have the next lines.
		int32 FirstShot;
		uint16 FirstCue;
		int32 Count;
	};

	constexpr FFilmLines FilmLines[] = {
		// The first shot of the opening is the title.
		{ECoopParisFilm::Opening, 1, 109, 6},
		{ECoopParisFilm::TurnArc, 0, 115, 2},
		{ECoopParisFilm::TurnInvalides, 0, 115, 2},
		{ECoopParisFilm::TurnTower, 0, 115, 2},
		{ECoopParisFilm::Break, 0, 117, 3},
		{ECoopParisFilm::Victory, 0, 120, 2},
		{ECoopParisFilm::DefeatSouth, 0, 122, 1},
		{ECoopParisFilm::DefeatNorth, 0, 123, 1},
	};
}

TConstArrayView<FCoopParisLineGroup> CoopParisCues::GetGroups()
{
	return CoopParisCuesPrivate::Groups;
}

const FCoopParisLineGroup* CoopParisCues::FindGroup(const uint16 Cue)
{
	for (const FCoopParisLineGroup& Group : CoopParisCuesPrivate::Groups)
	{
		if (Cue >= Group.First && Cue < Group.First + Group.Variants)
		{
			return &Group;
		}
	}
	return nullptr;
}

uint8 CoopParisCues::GetPriority(const uint16 Cue)
{
	const FCoopParisLineGroup* const Group = FindGroup(Cue);
	return Group ? Group->Priority : OnlyWhenSilent;
}

ECoopParisLine CoopParisCues::AtCrown(const ECoopParisLine Group, const ECoopParisCrown Crown)
{
	if (Group == ECoopParisLine::Gift)
	{
		// These three stand in the order of the crowns.
		return static_cast<ECoopParisLine>(static_cast<uint16>(Group) + static_cast<uint16>(Crown));
	}
	// The others are listed as Arc, Invalides, Tower.
	constexpr uint16 ArcFirst = 2;
	const uint16 Place = (static_cast<uint16>(Crown) + ArcFirst) % CoopParis::CrownCount;
	const FCoopParisLineGroup* const First = FindGroup(static_cast<uint16>(Group));
	const uint16 Variants = First ? First->Variants : 1;
	return static_cast<ECoopParisLine>(static_cast<uint16>(Group) + Place * Variants);
}

uint16 CoopParisCues::FindFilmCue(const ECoopParisFilm Film, const int32 ShotIndex)
{
	for (const CoopParisCuesPrivate::FFilmLines& Lines : CoopParisCuesPrivate::FilmLines)
	{
		const int32 Place = ShotIndex - Lines.FirstShot;
		if (Lines.Film == Film && Place >= 0 && Place < Lines.Count)
		{
			return static_cast<uint16>(Lines.FirstCue + Place);
		}
	}
	return 0;
}

UCoopCueCatalogue* CoopParisCues::LoadCatalogue()
{
	UCoopCueCatalogue* const Catalogue = LoadObject<UCoopCueCatalogue>(nullptr, CoopParisCuesPrivate::CataloguePath);
	if (not IsValid(Catalogue))
	{
		RTSFunctionLibrary::ReportError(TEXT("Coop Paris: DA_CoopParis_Cues is missing, nobody speaks in this match."));
	}
	return Catalogue;
}

ERTSPortraitTypes CoopParisCues::GetPortrait(const FCoopCueDefinition& Entry)
{
	const UEnum* const Portraits = StaticEnum<ERTSPortraitTypes>();
	const int64 Value = Entry.Portrait.IsNone() ? INDEX_NONE : Portraits->GetValueByName(Entry.Portrait);
	const bool bIsKnown = Value > 0 && Value < Portraits->GetMaxEnumValue();
	return bIsKnown ? static_cast<ERTSPortraitTypes>(Value) : ERTSPortraitTypes::GermanAnnouncer;
}

USoundBase* CoopParisCues::FindRecording(const FCoopCueDefinition& Entry)
{
	// Loading a line that is not recorded yet would write a warning every time it is spoken.
	if (Entry.Audio.IsNull() || not FPackageName::DoesPackageExist(Entry.Audio.ToSoftObjectPath().GetLongPackageName()))
	{
		return nullptr;
	}
	return Entry.Audio.LoadSynchronous();
}
