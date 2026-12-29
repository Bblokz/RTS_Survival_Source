// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDUnitsWatch.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawler.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDQuillTurret.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDQuillWalker.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDVehicle.h"

DEFINE_LOG_CATEGORY_STATIC(LogPDUnitsWatch, Log, All);

namespace PDUnitsWatchPrivate
{
	float GetHealth(const AActor& Unit)
	{
		const UHealthComponent* const Health = Unit.FindComponentByClass<UHealthComponent>();
		return IsValid(Health) ? Health->GetCurrentHealth() : -1.f;
	}
}

bool UPDUnitsWatch::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("PDUnitsWatch"));
}

TStatId UPDUnitsWatch::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPDUnitsWatch, STATGROUP_Tickables);
}

void UPDUnitsWatch::Tick(const float DeltaTime)
{
	UWorld* const World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay() || World->GetTimeSeconds() < M_NextLog)
	{
		return;
	}
	constexpr double LogEverySeconds = 1.0;
	M_NextLog = World->GetTimeSeconds() + LogEverySeconds;
	LogCrawlers(*World);
	LogVehicles(*World);
}

void UPDUnitsWatch::LogCrawlers(UWorld& World) const
{
	int32 NumAlive = 0;
	float Health = 0.f;
	FVector Sum = FVector::ZeroVector;
	for (TActorIterator<APDCrawler> It(&World); It; ++It)
	{
		if (not It->IsUnitAlive())
		{
			continue;
		}
		++NumAlive;
		Health += PDUnitsWatchPrivate::GetHealth(**It);
		Sum += It->GetActorLocation();
	}
	if (NumAlive > 0)
	{
		UE_LOG(LogPDUnitsWatch, Display, TEXT("PD_WATCH Crawlers alive=%d health=%.0f centre=%s"), NumAlive, Health,
		       *(Sum / NumAlive).ToCompactString());
	}
}

void UPDUnitsWatch::LogVehicles(UWorld& World) const
{
	for (TActorIterator<APDVehicle> It(&World); It; ++It)
	{
		const APDQuillWalker* const Walker = Cast<APDQuillWalker>(*It);
		const APDQuillTurret* const Quill = IsValid(Walker) ? Walker->GetQuillTurret() : nullptr;
		UE_LOG(LogPDUnitsWatch, Display, TEXT("PD_WATCH %s health=%.0f at=%s lying=%d braced=%d quill=%s"),
		       *It->GetClass()->GetName(), PDUnitsWatchPrivate::GetHealth(**It), *It->GetActorLocation().ToCompactString(),
		       It->GetIsLyingDead(), IsValid(Walker) && Walker->GetIsBraced(),
		       IsValid(Quill) ? *Quill->GetQuillDirection().ToCompactString() : TEXT("-"));
	}
}

#else

bool UPDUnitsWatch::ShouldCreateSubsystem(UObject* Outer) const { return false; }
void UPDUnitsWatch::Tick(float DeltaTime) {}
TStatId UPDUnitsWatch::GetStatId() const { return TStatId(); }

#endif
