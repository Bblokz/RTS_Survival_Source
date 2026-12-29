// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RuinSwapProbe.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Game/Net/Resume/RTSResumeSession.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponSystems.h"

DEFINE_LOG_CATEGORY_STATIC(LogRuinSwapProbe, Log, All);

namespace RuinSwapProbePrivate
{
	// The guest leaves 60 s after both play together (URuinFallProbe), by the clock of the match. One death a second from
	// shortly before that until the world stops, because the host notices the loss some seconds later and a body lies for
	// about 4.5 s: some are then 1 to 3 s old.
	constexpr double FirstDeathAt = 57.;
	constexpr double LastDeathAt = 80.;
	constexpr double DeathSeconds = 1.;
	// By the clock of the match, so that host and guest list their weapons at the same moment.
	constexpr double WeaponSeconds = 10.;

	int32 GetWantedLeaves()
	{
		int32 Leaves = 0;
		FParse::Value(FCommandLine::Get(), TEXT("RTSRuinFallLeaves="), Leaves);
		return Leaves;
	}

	/** Only the lists of weapons, for a match that must not lose soldiers to a test. */
	bool GetOnlyLists()
	{
		return FParse::Param(FCommandLine::Get(), TEXT("RTSRuinFallWeapons"));
	}

	int32 GetWeaponValue(const ASquadUnit& Soldier)
	{
		const UWeaponState* const Weapon = Soldier.GetWeaponState();
		return IsValid(Weapon) ? Global_GetWeaponValue(Weapon->GetRawWeaponData().WeaponName) : INDEX_NONE;
	}

	/** @return The clock both sides share; it stands still before the match begins and while the guest is away. */
	double GetMatchSeconds(const UWorld& World)
	{
		const AGameStateBase* const State = World.GetGameState();
		return State != nullptr ? State->GetServerWorldTimeSeconds() : 0.;
	}
}

bool URuinSwapProbe::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return World != nullptr && World->IsGameWorld() && RuinSwapProbePrivate::GetWantedLeaves() > 0
		&& (FParse::Param(FCommandLine::Get(), TEXT("RTSRuinFallSwap")) || RuinSwapProbePrivate::GetOnlyLists());
}

TStatId URuinSwapProbe::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URuinSwapProbe, STATGROUP_Tickables);
}

ASquadUnit* URuinSwapProbe::FindBestArmed(ASquadController& Squad)
{
	ASquadUnit* Best = nullptr;
	int32 Highest = INDEX_NONE;
	int32 Lowest = TNumericLimits<int32>::Max();
	for (ASquadUnit* const Soldier : Squad.GetSquadUnitsChecked())
	{
		const int32 Value = IsValid(Soldier) && Soldier->IsUnitAlive() ? RuinSwapProbePrivate::GetWeaponValue(*Soldier) : INDEX_NONE;
		if (Value < 0)
		{
			continue;
		}
		Lowest = FMath::Min(Lowest, Value);
		Best = Value > Highest ? Soldier : Best;
		Highest = FMath::Max(Highest, Value);
	}
	return Highest > Lowest ? Best : nullptr;
}

void URuinSwapProbe::KillOne()
{
	for (TActorIterator<ASquadController> It(GetWorld()); It; ++It)
	{
		ASquadUnit* const Soldier = FindBestArmed(**It);
		if (Soldier == nullptr)
		{
			continue;
		}
		// Its weapon is gone after the death; the revision rises exactly when the changed weapon is noted for the guest.
		const uint16 Before = Soldier->NetCopy_WeaponRevision();
		const FString Weapon = GetNameSafe(Soldier->GetInfantryWeapon());
		const FString Squad = It->GetName();
		Soldier->TriggerDestroyActor(ERTSDeathType::Kinetic);
		const bool bNoted = Soldier->NetCopy_WeaponRevision() != Before;
		UE_LOG(LogRuinSwapProbe, Display, TEXT("RTS_RUINSWAP dies t=%.1f squad=%s soldier=%s weapon=%s noted=%d"),
		       M_Seconds - M_TogetherSince, *Squad, *GetNameSafe(Soldier), *Weapon, bNoted);
		M_Bodies.Add({Soldier, M_Seconds, bNoted});
		return;
	}
	UE_LOG(LogRuinSwapProbe, Display, TEXT("RTS_RUINSWAP no squad left with different weapons"));
}

void URuinSwapProbe::LogBodies()
{
	int32 Lying = 0;
	int32 Noted = 0;
	FString Ages;
	for (const FBody& Body : M_Bodies)
	{
		const ASquadUnit* const Soldier = Body.Soldier.Get();
		if (IsValid(Soldier) && not Soldier->IsActorBeingDestroyed())
		{
			++Lying;
			Noted += Body.bNoted ? 1 : 0;
			Ages += FString::Printf(TEXT(" %.1f"), M_Seconds - Body.DiedAt);
		}
	}
	UE_LOG(LogRuinSwapProbe, Display, TEXT("RTS_RUINSWAP guest gone: died=%d still lying=%d of these with a noted weapon=%d seconds since death:%s"),
	       M_Bodies.Num(), Lying, Noted, *Ages);
	M_Bodies.Reset();
}

void URuinSwapProbe::LogWeapons() const
{
	struct FKind
	{
		int32 Count = 0;
		FVector Place = FVector::ZeroVector;
	};
	TMap<FString, FKind> Kinds;
	for (TActorIterator<ASquadUnit> It(GetWorld()); It; ++It)
	{
		if (not It->IsUnitAlive())
		{
			continue;
		}
		const AInfantryWeaponMaster* const Weapon = It->GetInfantryWeapon();
		FKind& Kind = Kinds.FindOrAdd(It->GetClass()->GetName() + TEXT(" has ") + GetNameSafe(IsValid(Weapon) ? Weapon->GetClass() : nullptr));
		++Kind.Count;
		Kind.Place = It->GetActorLocation();
	}
	Kinds.KeySort([](const FString& A, const FString& B) { return A < B; });
	const TCHAR* const Side = GetWorld()->GetNetMode() == NM_Client ? TEXT("guest") : TEXT("host");
	for (const TPair<FString, FKind>& Kind : Kinds)
	{
		UE_LOG(LogRuinSwapProbe, Display, TEXT("RTS_RUINSWAP weapons %s t=%.0f %s: %d, one at %s"), Side, M_Seconds, *Kind.Key, Kind.Value.Count,
		       *Kind.Value.Place.ToCompactString());
	}
}

void URuinSwapProbe::Tick(const float DeltaTime)
{
	using namespace RuinSwapProbePrivate;
	Super::Tick(DeltaTime);
	M_Seconds = GetMatchSeconds(*GetWorld());
	const FRTSMatchStart* const Match = FRTSMatchStart::Find(GetWorld());
	if (Match == nullptr || not Match->Resume.IsValid())
	{
		return;
	}
	const int32 Step = FMath::FloorToInt32(M_Seconds / WeaponSeconds);
	if (Match->Resume->Host.Phase == ERTSReturnPhase::Running && Step != M_WeaponStep)
	{
		M_WeaponStep = Step;
		LogWeapons();
	}
	if (GetWorld()->GetNetMode() == NM_Client || GetOnlyLists())
	{
		return;
	}
	if (Match->Resume->Host.Phase != ERTSReturnPhase::Running)
	{
		if (not M_Bodies.IsEmpty())
		{
			LogBodies();
		}
		M_TogetherSince = -1.;
		return;
	}
	M_TogetherSince = M_TogetherSince < 0. ? M_Seconds : M_TogetherSince;
	const double Together = M_Seconds - M_TogetherSince;
	const bool bIsTime = Together > FirstDeathAt && Together < LastDeathAt && M_Seconds > M_NextDeath;
	if (bIsTime && int32(Match->Resume->Host.Generation) <= GetWantedLeaves())
	{
		M_NextDeath = M_Seconds + DeathSeconds;
		KillOne();
	}
}

#else

bool URuinSwapProbe::ShouldCreateSubsystem(UObject* Outer) const { return false; }
void URuinSwapProbe::Tick(float DeltaTime) { Super::Tick(DeltaTime); }
TStatId URuinSwapProbe::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(URuinSwapProbe, STATGROUP_Tickables); }

#endif
