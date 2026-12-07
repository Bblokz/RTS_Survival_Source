// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CrewEscapeSettings.h"

#include "Animation/AnimSequence.h"
#include "RTS_Survival/Units/SquadController.h"

namespace CrewEscapeSettingsPrivate
{
	const TCHAR* const ClipFolder = TEXT("/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/CrewEscape/");

	/** @return One soft clip per name, all in the crew escape folder; the subsystem picks one at random per escapee. */
	TArray<TSoftObjectPtr<UAnimSequence>> MakeClipList(std::initializer_list<const TCHAR*> ClipNames)
	{
		TArray<TSoftObjectPtr<UAnimSequence>> Clips;
		for (const TCHAR* const ClipName : ClipNames)
		{
			const FString AssetName(ClipName);
			const FString Path = FString(ClipFolder) + AssetName + TEXT(".") + AssetName;
			Clips.Add(TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(Path)));
		}
		return Clips;
	}

	void AddClipPaths(const TArray<TSoftObjectPtr<UAnimSequence>>& Clips, TArray<FSoftObjectPath>& OutPaths)
	{
		for (const TSoftObjectPtr<UAnimSequence>& Clip : Clips)
		{
			if (not Clip.IsNull())
			{
				OutPaths.AddUnique(Clip.ToSoftObjectPath());
			}
		}
	}
}

float FCrewHatchKindWeights::GetWeight(const ECrewHatchKind Kind) const
{
	switch (Kind)
	{
	case ECrewHatchKind::TurretTop:
	case ECrewHatchKind::TurretRing:
		return TurretTop;
	case ECrewHatchKind::TurretRear:
		return TurretRear;
	case ECrewHatchKind::HullTop:
		return HullTop;
	case ECrewHatchKind::Belly:
		return Belly;
	case ECrewHatchKind::Rear:
		return Rear;
	case ECrewHatchKind::Side:
		return Side;
	case ECrewHatchKind::Door:
		return Door;
	case ECrewHatchKind::OpenTop:
		return OpenTop;
	default:
		return 0.f;
	}
}

UCrewEscapeSettings::UCrewEscapeSettings()
{
	using namespace CrewEscapeSettingsPrivate;
	GermanCrewSquad = TSoftClassPtr<ASquadController>(FSoftObjectPath(
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Ger/TankCrew/Squad_Ger_TankCrew.Squad_Ger_TankCrew_C")));
	SovietCrewSquad = TSoftClassPtr<ASquadController>(FSoftObjectPath(
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/TankCrew/Squad_Rus_TankCrew.Squad_Rus_TankCrew_C")));

	Clips.EmergeTurretTop = MakeClipList({TEXT("AN_CrewEscape_Emerge_TurretTop")});
	Clips.EmergeTurretRear = MakeClipList({TEXT("AN_CrewEscape_Emerge_TurretRear")});
	Clips.EmergeHullTop = MakeClipList({TEXT("AN_CrewEscape_Emerge_HullTop")});
	Clips.EmergeSide = MakeClipList({TEXT("AN_CrewEscape_Emerge_Side"), TEXT("AN_CrewEscape_Emerge_Side_B")});
	Clips.EmergeDoor = MakeClipList({
		TEXT("AN_CrewEscape_Emerge_Door"), TEXT("AN_CrewEscape_Emerge_Door_B"), TEXT("AN_CrewEscape_Emerge_Door_C")});
	Clips.EmergeOpenTop = MakeClipList({TEXT("AN_CrewEscape_Emerge_OpenTop")});
	Clips.EmergeCrawl = MakeClipList({TEXT("AN_CrewEscape_Emerge_Crawl")});
	Clips.JumpOff = MakeClipList({TEXT("AN_CrewEscape_JumpOff")});
	Clips.FallLoop = MakeClipList({TEXT("AN_CrewEscape_FallLoop")});
	Clips.LandRoll = MakeClipList({TEXT("AN_CrewEscape_Land_Roll")});
	Clips.LandHard = MakeClipList({TEXT("AN_CrewEscape_Land_Hard")});
	Clips.CrawlLoop = MakeClipList({TEXT("AN_CrewEscape_CrawlLoop")});
	Clips.ShockLying = MakeClipList({TEXT("AN_CrewEscape_ShockLying")});
	Clips.ShockStandUp = MakeClipList({TEXT("AN_CrewEscape_ShockStandUp")});

	// Small and medium crews use every hatch alike.
	MediumVehicleWeights.Belly = 1.5f;
	MediumVehicleWeights.Rear = 1.5f;
	// Heavy hulls: the roof burns, so crews crawl out underneath or behind.
	HeavyVehicleWeights.HullTop = 0.2f;
	HeavyVehicleWeights.TurretRear = 0.7f;
	HeavyVehicleWeights.TurretTop = 0.6f;
	HeavyVehicleWeights.OpenTop = 0.5f;
	HeavyVehicleWeights.Belly = 4.f;
	HeavyVehicleWeights.Rear = 3.f;
	HeavyVehicleWeights.Side = 1.5f;
}

const FCrewHatchKindWeights& UCrewEscapeSettings::GetWeights(const ECrewEscapeSizeClass SizeClass) const
{
	switch (SizeClass)
	{
	case ECrewEscapeSizeClass::Heavy:
	case ECrewEscapeSizeClass::SpecialHeavy:
		return HeavyVehicleWeights;
	case ECrewEscapeSizeClass::Medium:
		return MediumVehicleWeights;
	default:
		return SmallVehicleWeights;
	}
}

const TArray<TSoftObjectPtr<UAnimSequence>>& UCrewEscapeSettings::GetEmergeClips(const ECrewHatchKind Kind) const
{
	switch (Kind)
	{
	case ECrewHatchKind::TurretTop:
	case ECrewHatchKind::TurretRing:
		return Clips.EmergeTurretTop;
	case ECrewHatchKind::TurretRear:
		return Clips.EmergeTurretRear;
	case ECrewHatchKind::HullTop:
		return Clips.EmergeHullTop;
	case ECrewHatchKind::Side:
		return Clips.EmergeSide;
	case ECrewHatchKind::Door:
		return Clips.EmergeDoor;
	case ECrewHatchKind::OpenTop:
		return Clips.EmergeOpenTop;
	case ECrewHatchKind::Belly:
	case ECrewHatchKind::Rear:
	default:
		return Clips.EmergeCrawl;
	}
}

TArray<FSoftObjectPath> UCrewEscapeSettings::GetAllAssetPaths() const
{
	using namespace CrewEscapeSettingsPrivate;
	TArray<FSoftObjectPath> Paths;
	for (const TSoftClassPtr<ASquadController>& Squad : {GermanCrewSquad, SovietCrewSquad})
	{
		if (not Squad.IsNull())
		{
			Paths.AddUnique(Squad.ToSoftObjectPath());
		}
	}
	for (const TArray<TSoftObjectPtr<UAnimSequence>>* ClipList : {
		     &Clips.EmergeTurretTop, &Clips.EmergeTurretRear, &Clips.EmergeHullTop, &Clips.EmergeSide,
		     &Clips.EmergeDoor, &Clips.EmergeOpenTop, &Clips.EmergeCrawl, &Clips.JumpOff, &Clips.FallLoop,
		     &Clips.LandRoll, &Clips.LandHard, &Clips.CrawlLoop, &Clips.ShockLying, &Clips.ShockStandUp
	     })
	{
		AddClipPaths(*ClipList, Paths);
	}
	return Paths;
}
