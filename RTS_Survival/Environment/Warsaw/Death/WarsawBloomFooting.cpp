// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawBloomFooting.h"

#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace WarsawBloomFooting
{
#if !UE_BUILD_SHIPPING
	TAutoConsoleVariable<bool> LayPlates(TEXT("WAR.Death.LayPlates"), true,
	                                     TEXT("0: new blooms get no plates, to compare. The pavement shows through again."));
#endif

	bool GetIsOn()
	{
#if !UE_BUILD_SHIPPING
		return LayPlates.GetValueOnGameThread();
#else
		return true;
#endif
	}

	constexpr float PlateWidthCm = 20.f;
	constexpr float CubeCm = 100.f;
	constexpr int32 CellsPerStep = 6;
	constexpr float StepSeconds = 0.05f;
	// Enough steps for the largest bloom, with a second to spare.
	constexpr float LaySeconds = 4.f;
	constexpr float WatchSeconds = 2.f;
	// The growth never needs this long; if it reads nothing at all, the plates go anyway.
	constexpr float LongestSeconds = 20.f;

	// As FPurpleDeathTerrainProbe::GetStreetLevel looks; the test OverPavement fails when that changes.
	constexpr float RingRadiusCm = 900.f;
	constexpr int32 RingPoints = 12;
	// Higher than this over the middle height of the disc it is a wreck or a wall.
	constexpr float WreckCm = 45.f;
}

UWarsawBloomFooting::UWarsawBloomFooting()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded())
	{
		SetStaticMesh(Cube.Object);
	}
	SetVisibility(false);
	SetCastShadow(false);
	SetCanEverAffectNavigation(false);
	SetGenerateOverlapEvents(false);
	// Only a search for objects of this type finds it, and that is how the growth looks for ground.
	SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	SetCollisionObjectType(ECC_WorldStatic);
	SetCollisionResponseToAllChannels(ECR_Ignore);
	CanCharacterStepUpOn = ECB_No;
}

void UWarsawBloomFooting::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopTimer();
	Super::EndPlay(EndPlayReason);
}

void UWarsawBloomFooting::StopTimer()
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_StepTimer);
	}
}

void UWarsawBloomFooting::Begin(const float ReachCm, const float RipeInSeconds)
{
	UWorld* const World = GetWorld();
	if (not WarsawBloomFooting::GetIsOn() || not IsValid(World) || not IsValid(GetOwner()))
	{
		return;
	}
	PickCells(ReachCm);
	World->GetTimerManager().SetTimer(M_StepTimer, this, &UWarsawBloomFooting::LaySome, WarsawBloomFooting::StepSeconds, true,
	                                    FMath::Max(RipeInSeconds - WarsawBloomFooting::LaySeconds, WarsawBloomFooting::StepSeconds));
}

void UWarsawBloomFooting::Finish(const float ReachCm)
{
	StopTimer();
	if (not WarsawBloomFooting::GetIsOn() || not IsValid(GetWorld()) || not IsValid(GetOwner()))
	{
		return;
	}
	const double StartedAt = FPlatformTime::Seconds();
	if (ReachCm > M_ReachCm)
	{
		PickCells(ReachCm);
	}
	LayUpTo(M_Cells.Num());
	LayRing();
	NoteStep(StartedAt);
	M_NumRead = CountRead();
	M_FinishedAt = GetWorld()->GetTimeSeconds();
	GetWorld()->GetTimerManager().SetTimer(M_StepTimer, this, &UWarsawBloomFooting::WatchReading, WarsawBloomFooting::WatchSeconds, true);
}

void UWarsawBloomFooting::WatchReading()
{
	const int32 NumRead = CountRead();
	const bool bIsReading = NumRead > M_NumRead || NumRead == 0;
	M_NumRead = NumRead;
	if (not bIsReading || GetWorld()->GetTimeSeconds() - M_FinishedAt > WarsawBloomFooting::LongestSeconds)
	{
		Clear();
	}
}

int32 UWarsawBloomFooting::CountRead() const
{
	const UPurpleDeathGrowthSubsystem* const Growth = GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	if (not IsValid(Growth))
	{
		return 0;
	}
	int32 NumRead = 0;
	for (const FVector2D& Cell : M_Cells)
	{
		const int32 Index = Growth->GetField().FindCell(Cell);
		NumRead += Index != INDEX_NONE && Growth->GetField().GetCell(Index).Terrain == FPurpleDeathField::TerrainOpen ? 1 : 0;
	}
	return NumRead;
}

void UWarsawBloomFooting::Clear()
{
	StopTimer();
	M_NumOnRing = 0;
	ClearInstances();
}

void UWarsawBloomFooting::PickCells(const float ReachCm)
{
	// One more ring: the cover slopes down towards the first cell outside.
	constexpr float CellCm = PurpleDeath::CellCm;
	ClearInstances();
	M_Cells.Reset();
	M_DiscHeights.Reset();
	M_NumOnRing = 0;
	M_NextCell = 0;
	M_ReachCm = ReachCm;
	M_Probe.SetWorld(GetWorld());
	M_Probe.Ignore(*GetOwner());
	const FVector2D Middle(GetOwner()->GetActorLocation());
	const FIntPoint MiddleCell(FMath::FloorToInt(Middle.X / CellCm), FMath::FloorToInt(Middle.Y / CellCm));
	const int32 NumCells = FMath::CeilToInt(ReachCm / CellCm) + 1;
	for (int32 Index = 0; Index < FMath::Square(2 * NumCells + 1); ++Index)
	{
		const FIntPoint Offset(Index % (2 * NumCells + 1) - NumCells, Index / (2 * NumCells + 1) - NumCells);
		const FVector2D Cell = (FVector2D(MiddleCell + Offset) + 0.5f) * CellCm;
		if (FVector2D::Distance(Cell, Middle) <= ReachCm + CellCm)
		{
			M_Cells.Add(Cell);
		}
	}
	M_Cells.Sort([&Middle](const FVector2D& Left, const FVector2D& Right)
	{
		return FVector2D::DistSquared(Left, Middle) < FVector2D::DistSquared(Right, Middle);
	});
}

void UWarsawBloomFooting::LaySome()
{
	const double StartedAt = FPlatformTime::Seconds();
	LayUpTo(M_NextCell + WarsawBloomFooting::CellsPerStep);
	NoteStep(StartedAt);
	if (M_NextCell >= M_Cells.Num())
	{
		StopTimer();
	}
}

void UWarsawBloomFooting::NoteStep(const double StartedAt)
{
	const double Ms = (FPlatformTime::Seconds() - StartedAt) * 1000.0;
	++M_NumSteps;
	M_NumSlowSteps += Ms > 1.0 ? 1 : 0;
	M_AllStepsMs += Ms;
	M_LongestStepMs = FMath::Max(M_LongestStepMs, Ms);
}

void UWarsawBloomFooting::LayUpTo(const int32 EndCell)
{
	using namespace WarsawBloomFooting;
	const FVector Middle = GetOwner()->GetActorLocation();
	for (; M_NextCell < FMath::Min(EndCell, M_Cells.Num()); ++M_NextCell)
	{
		const FVector2D& Cell = M_Cells[M_NextCell];
		const float Ground = M_Probe.GetGroundAt(FVector(Cell, Middle.Z));
		if (FVector2D::Distance(Cell, FVector2D(Middle)) <= PurpleDeath::StreetLevelRadiusCm)
		{
			M_DiscHeights.Add(Ground);
		}
		if (not GetIsKnown(Cell))
		{
			LayPlate(Cell, Ground, LiftCm);
			++M_NumLaid;
		}
	}
}

void UWarsawBloomFooting::LayPlate(const FVector2D& Location, const float Ground, const float HeightCm)
{
	using namespace WarsawBloomFooting;
	const FVector Scale(PlateWidthCm / CubeCm, PlateWidthCm / CubeCm, HeightCm / CubeCm);
	AddInstance(FTransform(FRotator::ZeroRotator, FVector(Location, Ground + HeightCm / 2.f), Scale), true);
}

float UWarsawBloomFooting::GetDiscLevel() const
{
	TArray<float> Heights = M_DiscHeights;
	Heights.Sort();
	const float Highest = Heights[Heights.Num() / 2] + WarsawBloomFooting::WreckCm;
	while (Heights.Last() > Highest)
	{
		Heights.Pop(EAllowShrinking::No);
	}
	return Heights.Last() + LiftCm;
}

void UWarsawBloomFooting::LayRing()
{
	using namespace WarsawBloomFooting;
	if (M_DiscHeights.IsEmpty() || M_NumOnRing > 0)
	{
		return;
	}
	const float Level = GetDiscLevel();
	const FVector Middle = GetOwner()->GetActorLocation();
	for (int32 Point = 0; Point < RingPoints; ++Point)
	{
		const float Angle = UE_TWO_PI * Point / RingPoints;
		const FVector OnRing = Middle + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * RingRadiusCm;
		const float Ground = M_Probe.GetGroundAt(OnRing);
		if (Level - Ground > 1.f)
		{
			LayPlate(FVector2D(OnRing), Ground, Level - Ground);
			++M_NumOnRing;
		}
	}
}

void UWarsawBloomFooting::RemoveRing()
{
	// They were laid last.
	for (; M_NumOnRing > 0; --M_NumOnRing)
	{
		(void)RemoveInstance(GetInstanceCount() - 1);
	}
}

bool UWarsawBloomFooting::GetIsKnown(const FVector2D& Cell) const
{
	// Under the cover of an earlier bloom the height is read already.
	const UPurpleDeathGrowthSubsystem* const Growth = GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	return IsValid(Growth) && Growth->IsCovered(FVector(Cell, 0.f));
}
