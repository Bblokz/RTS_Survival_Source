// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderRegionMarks.h"

#include "EngineUtils.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderGuideLines.h"
#include "TimerManager.h"

namespace WorldBuilderRegionMarksPrivate
{
	const FLinearColor RegionColor(1.f, 0.62f, 0.12f);
	constexpr float LineWidthCm = 45.f;
	constexpr float IconCheckSeconds = 1.f;
}

AWorldBuilderRegionMarks::AWorldBuilderRegionMarks()
{
	PrimaryActorTick.bCanEverTick = false;
	M_Lines = CreateDefaultSubobject<UWorldBuilderGuideLines>(TEXT("Lines"));
	SetRootComponent(M_Lines);
}

void AWorldBuilderRegionMarks::Init(const FWorldBuilderMission& Mission, const UWorldBuilderTerrain& Terrain)
{
	using namespace WorldBuilderRegionMarksPrivate;
	M_Lines->LoadLook();
	for (const FWorldBuilderObjective& Objective : Mission.Objectives)
	{
		const FWorldBuilderPoint* const Region = Objective.GetNeedsRegion() ? Mission.FindRegion(Objective.PointKey) : nullptr;
		if (Region && not M_Regions.Contains(*Region))
		{
			M_Regions.Add(*Region);
			M_Lines->AddRegion(Terrain, *Region, RegionColor, LineWidthCm);
		}
	}
	// The camera is not at the player's base yet, so its distance says nothing.
	constexpr bool bWidensFarLines = false;
	M_Lines->FlushLines(bWidensFarLines);
}

void AWorldBuilderRegionMarks::BeginPlay()
{
	Super::BeginPlay();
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
	for (const FWorldBuilderPoint& Region : M_Regions)
	{
		FMinimapIconTextPayload Label;
		Label.bAlsoWriteText = true;
		Label.Text = FText::FromString(Region.Name);
		Label.TextColor = WorldBuilderRegionMarksPrivate::RegionColor;
		const FName Icon = FowManager->AddCustomMiniMapIcon(FName(TEXT("CustomMapRegion"), Region.Key), EMinimapIconType::Objective,
		                                                    FVector(Region.Position, 0.0), FRotator::ZeroRotator, Label);
		M_IconCount += Icon.IsNone() ? 0 : 1;
	}
}
