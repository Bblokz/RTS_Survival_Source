// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"
#include "HAL/IConsoleManager.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTarget.h"
#include "VelbertDeathSubsystem.h"
#include "VelbertDemeterSite.h"

DEFINE_LOG_CATEGORY_STATIC(LogVelbertDeathReport, Log, All);

namespace VelbertDeathCommands
{
	AVelbertDemeterSite* FindSite(const TArray<FString>& Args, const UWorld* World)
	{
		const UVelbertDeathSubsystem* const Death = IsValid(World) ? World->GetSubsystem<UVelbertDeathSubsystem>() : nullptr;
		AVelbertDemeterSite* const Site = IsValid(Death) && Args.Num() > 0 ? Death->FindSite(FCString::Atoi(*Args[0])) : nullptr;
		if (not IsValid(Site))
		{
			UE_LOG(LogVelbertDeathReport, Warning, TEXT("VEL_DEATH no such site; give its number, 1 to 3"));
		}
		return Site;
	}

	void Light(const TArray<FString>& Args, UWorld* World)
	{
		if (AVelbertDemeterSite* const Site = FindSite(Args, World))
		{
			UE_LOG(LogVelbertDeathReport, Display, TEXT("VEL_DEATH light %d: %s"), Site->GetSiteNumber(),
			       Site->LightBasket() ? TEXT("burns") : TEXT("refused"));
		}
	}

	void Salvo(const TArray<FString>& Args, UWorld* World)
	{
		if (const AVelbertDemeterSite* const Site = FindSite(Args, World))
		{
			const bool bTore = IsValid(World->GetSubsystem<UVelbertDeathSubsystem>()->NoteSalvo(Site->GetActorLocation()));
			UE_LOG(LogVelbertDeathReport, Display, TEXT("VEL_DEATH salvo %d: %s"), Site->GetSiteNumber(),
			       bTore ? TEXT("torn") : TEXT("nothing"));
		}
	}

	void End(UWorld* World)
	{
		if (UVelbertDeathSubsystem* const Death = IsValid(World) ? World->GetSubsystem<UVelbertDeathSubsystem>() : nullptr)
		{
			Death->EndAll(false);
		}
	}

	void Report(UWorld* World)
	{
		const UVelbertDeathSubsystem* const Death = IsValid(World) ? World->GetSubsystem<UVelbertDeathSubsystem>() : nullptr;
		const UPurpleDeathGrowthSubsystem* const Growth = IsValid(World) ? World->GetSubsystem<UPurpleDeathGrowthSubsystem>() : nullptr;
		if (not IsValid(Death) || not IsValid(Growth))
		{
			return;
		}
		for (const AVelbertDemeterSite* const Site : Death->GetSites())
		{
			UE_LOG(LogVelbertDeathReport, Display,
			       TEXT("VEL_DEATH %.1f s site %d at %s state %d glow %d left %.1f s health %.2f covered %.2f boils %d"),
			       World->GetTimeSeconds(), Site->GetSiteNumber(), *Site->GetActorLocation().ToCompactString(),
			       static_cast<int32>(Site->GetState()), Site->GetGlow(), Site->GetGrowthSecondsLeft(),
			       Growth->GetHealthShare(Site->GetGrowthId()), Growth->GetCoveredFraction(Site->GetActorLocation(), 1800.f),
			       Growth->GetNumBoils());
		}
	}

	FAutoConsoleCommandWithWorldAndArgs LightCommand(
		TEXT("VEL.Death.Light"), TEXT("<1-3>: lights this fire basket."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Light));
	FAutoConsoleCommandWithWorldAndArgs SalvoCommand(
		TEXT("VEL.Death.Salvo"), TEXT("<1-3>: as if a howitzer salvo landed on this canister."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Salvo));
	FAutoConsoleCommandWithWorld EndCommand(
		TEXT("VEL.Death.End"), TEXT("Dries every growth and locks every basket."), FConsoleCommandWithWorldDelegate::CreateStatic(&End));
	FAutoConsoleCommandWithWorld ReportCommand(
		TEXT("VEL.Death.Report"), TEXT("Logs state, health and cover of every canister."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&Report));
}

#endif
