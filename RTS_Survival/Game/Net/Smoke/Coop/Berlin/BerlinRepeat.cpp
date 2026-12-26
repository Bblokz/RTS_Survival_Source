#include "BerlinInspection.h"

#if RTS_WITH_MAP_TESTS
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/MasterObjects/HealthBase/HPActorObjectsMaster.h"
#include "RTS_Survival/Missions/Berlin/ForgeStation/BerlinForgeStation.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace BerlinRepeat
{
	constexpr float Lethal = 1.0e7f;

	void Kill(AActor* const Unit)
	{
		if (IsValid(Unit))
		{
			UGameplayStatics::ApplyDamage(Unit, Lethal, nullptr, nullptr, UDamageType::StaticClass());
		}
	}

	/**
	 * @brief Defeats the picked attackers: scripted ones and all that count for the limit on attackers. Nobody defends
	 * here, so they would fill that limit and hold back every later train and battalion.
	 */
	void Clear(const FBerlinFrame& Frame, const TFunctionRef<bool(uint64, const FCoopClaim&)> Picks)
	{
		TArray<TWeakObjectPtr<AActor>> Targets;
		const auto& Pressure = Frame.Context.Enemy->Pressure();
		for (const auto& Entry : FBerlinInspection::Claims(*Frame.Context.Enemy)->Rows)
		{
			AActor* const Unit = Entry.Value.Actor.Get();
			const bool bAttacker = Entry.Value.Issuer == ECoopIssuer::ScriptAttack || Pressure.Contains(Entry.Key);
			if (not Unit || not bAttacker || not Picks(Entry.Key, Entry.Value))
			{
				continue;
			}
			if (const auto* const Squad = Cast<ASquadController>(Unit))
			{
				for (auto* const Soldier : Squad->GetSquadUnitsForNetRoster())
				{
					Targets.Add(Soldier);
				}
				continue;
			}
			Targets.Add(Unit);
		}
		for (const auto& Target : Targets)
		{
			Kill(Target.Get());
		}
	}

	/** @brief Seconds per tank over the last few: those that came before this test looked share one time. */
	double Pace(const TMap<uint64, double>& Spawns)
	{
		constexpr int32 Newest = 4;
		TArray<double> Times;
		Spawns.GenerateValueArray(Times);
		Times.Sort();
		Times.RemoveAt(0, FMath::Max(0, Times.Num() - Newest));
		return Times.Num() > 1 ? (Times.Last() - Times[0]) / (Times.Num() - 1) : 0.;
	}
}

bool FBerlinRun::IsRepeatAsked()
{
	return FParse::Param(FCommandLine::Get(), TEXT("BerlinRepeat"));
}

void FBerlinRun::RepeatWar(const FBerlinFrame& Frame)
{
	const bool bDone = Passed.Contains(TEXT("battalion")) && Passed.Contains(TEXT("railcut")) && Passed.Contains(TEXT("forge"));
	if (bDone || Frame.Context.Now < LastAction + BerlinCheck::Second)
	{
		return;
	}
	LastAction = Frame.Context.Now;
	const auto Battalion = FBerlinInspection::Battalion(*Frame.Context.Enemy);
	if (not Battalion)
	{
		return;
	}
	const FName Heavy = Battalion->Spec.Id;
	BerlinRepeat::Clear(Frame, [Heavy](uint64, const FCoopClaim& Claim) { return Claim.Source != Heavy; });
	RepeatBattalion(Frame);
	RepeatTrains(Frame);
	RepeatForge(Frame);
}

void FBerlinRun::RepeatForge(const FBerlinFrame& Frame)
{
	const auto* const Station = ABerlinForgeStation::FindForgeStation(&Frame.World);
	if (not IsValid(Station) || Passed.Contains(TEXT("forge")))
	{
		return;
	}
	if (not bForgeDestroyed)
	{
		bForgeDestroyed = true;
		const TArray<AActor*> Parts = Station->GetTargetActors();
		for (auto* const Part : Parts)
		{
			if (auto* const Building = Cast<AHPActorObjectsMaster>(Part))
			{
				Building->TriggerDestroyActor(ERTSDeathType::Kinetic);
			}
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE BERLIN_REPEAT forge parts=%d"), Parts.Num());
		return;
	}
	const auto* const Bonus = Frame.Row(ECoopRow::Stage, uint32(EBerlinStage::ForgeStation));
	const int32 Aircraft = Station->GetRescueAircraftCount();
	if (Bonus && Bonus->Fields[FCoopRow::State] == uint32(ECoopStageState::Completed) && Aircraft > 0
		&& Station->GetRescueTanksLanded() == Aircraft)
	{
		Check(TEXT("forge"), true, FString::Printf(TEXT("tanks=%d"), Aircraft));
	}
}

void FBerlinRun::RepeatBattalion(const FBerlinFrame& Frame)
{
	const auto Battalion = FBerlinInspection::Battalion(*Frame.Context.Enemy);
	const int32 Which = FMath::Min(Battalion->Wave, 2) - 1;
	for (const uint64 Key : Battalion->Gathering)
	{
		if (Which == 0 || not BattalionSpawns[0].Contains(Key))
		{
			BattalionSpawns[Which].FindOrAdd(Key, Frame.Context.Now / double(BerlinCheck::Second));
		}
	}
	const FName Heavy = Battalion->Spec.Id;
	if (Which == 0 && Battalion->bResolved)
	{
		// The limit on attackers sends a battalion in parts: the rest follows once the first tanks are gone.
		BerlinRepeat::Clear(Frame, [Heavy, &Battalion](const uint64 Key, const FCoopClaim& Claim)
		{
			return Claim.Source == Heavy && not Battalion->Pending.Contains(Key) && not Battalion->Batch.Contains(Key);
		});
	}
	if (Which == 0 || Passed.Contains(TEXT("battalion")))
	{
		return;
	}
	if (not Passed.Contains(TEXT("battalion_attacks")))
	{
		Check(TEXT("battalion_attacks"), BattalionSpawns[0].Num() >= Battalion->Spec.Gather && BattalionSpawns[1].IsEmpty(),
			FString::Printf(TEXT("tanks=%d"), BattalionSpawns[0].Num()));
		BerlinRepeat::Clear(Frame, [Heavy](uint64, const FCoopClaim& Claim) { return Claim.Source == Heavy; });
		return;
	}
	const bool bSecondAttacks = Battalion->bResolved || Battalion->Wave > 2;
	if (BattalionSpawns[1].Num() < Battalion->Spec.Gather || not bSecondAttacks)
	{
		return;
	}
	const double First = BerlinRepeat::Pace(BattalionSpawns[0]);
	const double Second = BerlinRepeat::Pace(BattalionSpawns[1]);
	constexpr double Slower = 1.25;
	constexpr double Tolerance = 0.08;
	Check(TEXT("battalion"), First > 0. && FMath::IsNearlyEqual(Second / First, Slower, Tolerance),
		FString::Printf(TEXT("tanks=%d first=%.1f second=%.1f"), BattalionSpawns[1].Num(), First, Second));
}

void FBerlinRun::RepeatTrains(const FBerlinFrame& Frame)
{
	const auto* const Counter = Frame.Row(ECoopRow::Stage, uint32(EBerlinStage::Counterattack));
	if (not Counter || Counter->Fields[FCoopRow::State] != uint32(ECoopStageState::Completed)
		|| Passed.Contains(TEXT("railcut")))
	{
		return;
	}
	const uint32 Planned = Counter->Fields[FCoopRow::Target];
	uint32 Latest = 0;
	uint32 Brought = 0;
	for (const auto& Train : Frame.Context.Rail)
	{
		Latest = FMath::Max(Latest, Train.Key);
		Brought += Train.Key > Planned ? Train.Value.Unloaded : 0;
	}
	constexpr uint32 Repeats = 2;
	if (not RailCutAt)
	{
		if (Latest < Planned + Repeats || not Brought)
		{
			return;
		}
		Check(TEXT("repeat_trains"), true, FString::Printf(TEXT("planned=%u latest=%u units=%u"), Planned, Latest, Brought));
		TArray<TWeakObjectPtr<AActor>> Targets;
		for (const auto& Target : Frame.Context.Targets)
		{
			if (Cast<AScavengeableObject>(Target.Key.Get()))
			{
				Targets.Add(Target.Key);
			}
		}
		for (const auto& Target : Targets)
		{
			BerlinRepeat::Kill(Target.Get());
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE BERLIN_REPEAT rail yard targets=%d"), Targets.Num());
		RailCutAt = FPlatformTime::Seconds();
		TrainsAtCut = Latest;
		return;
	}
	double Repeat = 0.;
	FParse::Value(FCommandLine::Get(), TEXT("BerlinRailRepeatSeconds="), Repeat);
	constexpr double Missed = 3.;
	if (FPlatformTime::Seconds() - RailCutAt > Missed * Repeat)
	{
		Check(TEXT("railcut"), Latest <= TrainsAtCut, FString::Printf(TEXT("before=%u after=%u"), TrainsAtCut, Latest));
	}
}
#endif
