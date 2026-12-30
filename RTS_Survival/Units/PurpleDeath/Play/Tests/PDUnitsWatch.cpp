// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDUnitsWatch.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDVehicleLegsAnimInstance.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDBurster.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCarrier.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCloud.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawler.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDHuskGrowthComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDHuskSoldier.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDLandingMark.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDLatcher.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDMortarBloom.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDPodTube.h"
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
	LogHusks(*World);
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
		UE_LOG(LogPDUnitsWatch, Display, TEXT("PD_WATCH %s health=%.0f at=%s lying=%d %s"),
		       *It->GetClass()->GetName(), PDUnitsWatchPrivate::GetHealth(**It), *It->GetActorLocation().ToCompactString(),
		       It->GetIsLyingDead(), *DescribeWork(**It));
	}
}

FString UPDUnitsWatch::DescribeWork(const APDVehicle& Creature)
{
	if (const APDQuillWalker* const Walker = Cast<APDQuillWalker>(&Creature))
	{
		const APDQuillTurret* const Quill = Walker->GetQuillTurret();
		return FString::Printf(TEXT("braced=%d quill=%s"), Walker->GetIsBraced(),
		                       IsValid(Quill) ? *Quill->GetQuillDirection().ToCompactString() : TEXT("-"));
	}
	if (const APDMortarBloom* const Bloom = Cast<APDMortarBloom>(&Creature))
	{
		const APDPodTube* const Tube = Bloom->GetPodTube();
		const APDLandingMark* const Mark = IsValid(Tube) ? Tube->GetLastMark() : nullptr;
		return FString::Printf(TEXT("braced=%d marks=%d mark_at=%s"), Bloom->GetIsBraced(), IsValid(Tube) ? Tube->GetNumMarks() : -1,
		                       IsValid(Mark) ? *Mark->GetActorLocation().ToCompactString() : TEXT("-"));
	}
	if (const APDBurster* const Burster = Cast<APDBurster>(&Creature))
	{
		return FString::Printf(TEXT("swells=%d"), Burster->GetIsSwelling());
	}
	if (const APDCloud* const Cloud = Cast<APDCloud>(&Creature))
	{
		return FString::Printf(TEXT("dive=%.2f burn=%.2f ground=%d"), Cloud->GetCloud()->GetDive(), Cloud->GetCloud()->GetBurn(),
		                       Cloud->GetCloud()->GetKnowsGround());
	}
	if (const APDCarrier* const Carrier = Cast<APDCarrier>(&Creature))
	{
		return FString::Printf(TEXT("carries=%d v=%s"), Carrier->GetNumCarried(), *Carrier->GetVelocity().ToCompactString());
	}
	if (const APDLatcher* const Latcher = Cast<APDLatcher>(&Creature))
	{
		const UPDVehicleLegsAnimInstance* const Legs = Latcher->GetLegs();
		return FString::Printf(TEXT("latched=%d on=%s legs_hold=%d legs_there=%d sting=%.2f"),
		                       Latcher->GetIsPartDeployed(DeployedPartChannels::External),
		                       *GetNameSafe(Latcher->GetAttachParentActor()), IsValid(Legs) && Legs->GetIsGrabbing(),
		                       IsValid(Legs) && Legs->GetIsOnGrabTarget(), IsValid(Legs) ? Legs->GetGrabStingDepth() : -1.f);
	}
	return FString();
}

void UPDUnitsWatch::LogHusks(UWorld& World) const
{
	for (TActorIterator<ATankMaster> It(&World); It; ++It)
	{
		if (const UPDHuskGrowthComponent* const Growth = It->FindComponentByClass<UPDHuskGrowthComponent>())
		{
			UE_LOG(LogPDUnitsWatch, Display, TEXT("PD_WATCH %s health=%.0f at=%s growth=%d"), *It->GetClass()->GetName(),
			       PDUnitsWatchPrivate::GetHealth(**It), *It->GetActorLocation().ToCompactString(), Growth->GetNumPieces());
		}
	}
	int32 NumAlive = 0;
	int32 NumWearing = 0;
	int32 NumHeadless = 0;
	for (TActorIterator<APDHuskSoldier> It(&World); It; ++It)
	{
		NumAlive += It->IsUnitAlive() ? 1 : 0;
		NumWearing += It->GetWearsGrowth() ? 1 : 0;
		NumHeadless += It->GetHasHeadBurst() ? 1 : 0;
	}
	if (NumWearing > 0)
	{
		UE_LOG(LogPDUnitsWatch, Display, TEXT("PD_WATCH HuskSoldiers alive=%d wearing=%d heads_burst=%d"), NumAlive, NumWearing,
		       NumHeadless);
	}
}

#else

bool UPDUnitsWatch::ShouldCreateSubsystem(UObject* Outer) const { return false; }
void UPDUnitsWatch::Tick(float DeltaTime) {}
TStatId UPDUnitsWatch::GetStatId() const { return TStatId(); }

#endif
