// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderRegionMarks.h"

#include "EngineUtils.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderGuideLines.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "TimerManager.h"

namespace WorldBuilderRegionMarksPrivate
{
	const FLinearColor RegionColor(1.f, 0.62f, 0.12f);
	constexpr float LineWidthCm = 45.f;
	constexpr float IconCheckSeconds = 1.f;
	// The camera is not at the player's base yet, so its distance says nothing.
	constexpr bool bWidensFarLines = false;
}

AWorldBuilderRegionMarks::AWorldBuilderRegionMarks()
{
	PrimaryActorTick.bCanEverTick = false;
	M_Lines = CreateDefaultSubobject<UWorldBuilderGuideLines>(TEXT("Lines"));
	SetRootComponent(M_Lines);
}

void AWorldBuilderRegionMarks::Init(const FWorldBuilderMission& Mission, const UWorldBuilderTerrain& Terrain)
{
	M_Terrain = &Terrain;
	M_Lines->LoadLook();
	for (int32 Index = 0; Index < Mission.Objectives.Num(); ++Index)
	{
		if (not WorldBuilderTriggers::GetIsObjectiveHeld(Mission, Index))
		{
			AddRegion(Mission, Mission.Objectives[Index]);
		}
	}
	M_Lines->FlushLines(WorldBuilderRegionMarksPrivate::bWidensFarLines);
}

void AWorldBuilderRegionMarks::ShowObjective(const FWorldBuilderMission& Mission, const FWorldBuilderObjective& Objective)
{
	AddRegion(Mission, Objective);
	M_Lines->FlushLines(WorldBuilderRegionMarksPrivate::bWidensFarLines);
	StartIconTimer();
}

void AWorldBuilderRegionMarks::AddRegion(const FWorldBuilderMission& Mission, const FWorldBuilderObjective& Objective)
{
	using namespace WorldBuilderRegionMarksPrivate;
	const FWorldBuilderPoint* const Region = Objective.GetNeedsRegion() ? Mission.FindRegion(Objective.PointKey) : nullptr;
	if (not Region || not IsValid(M_Terrain) || M_Regions.Contains(*Region))
	{
		return;
	}
	M_Regions.Add(*Region);
	M_Lines->AddRegion(*M_Terrain, *Region, RegionColor, LineWidthCm);
}

void AWorldBuilderRegionMarks::BeginPlay()
{
	Super::BeginPlay();
	StartIconTimer();
}

void AWorldBuilderRegionMarks::StartIconTimer()
{
	constexpr bool bLoops = true;
	GetWorldTimerManager().SetTimer(M_IconTimerHandle, this, &AWorldBuilderRegionMarks::TryAddIcons,
	                                WorldBuilderRegionMarksPrivate::IconCheckSeconds, bLoops);
}

void AWorldBuilderRegionMarks::TryAddIcons()
{
	const TActorIterator<AFowManager> FowManager(GetWorld());
	if (not FowManager)
	{
		return;
	}
	GetWorldTimerManager().ClearTimer(M_IconTimerHandle);
	for (; M_ShownIcons < M_Regions.Num(); ++M_ShownIcons)
	{
		const FWorldBuilderPoint& Region = M_Regions[M_ShownIcons];
		FMinimapIconTextPayload Label;
		// The minimap refuses an icon with an empty text.
		Label.bAlsoWriteText = not Region.Name.TrimStartAndEnd().IsEmpty();
		Label.Text = FText::FromString(Region.Name);
		Label.TextColor = WorldBuilderRegionMarksPrivate::RegionColor;
		const FName Icon = FowManager->AddCustomMiniMapIcon(FName(TEXT("CustomMapRegion"), Region.Key), EMinimapIconType::Objective,
		                                                    FVector(Region.Position, 0.0), FRotator::ZeroRotator, Label);
		M_IconCount += Icon.IsNone() ? 0 : 1;
	}
}
