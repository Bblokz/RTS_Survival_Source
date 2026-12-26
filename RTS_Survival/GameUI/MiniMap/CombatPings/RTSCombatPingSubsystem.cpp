// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSCombatPingSubsystem.h"
#include "RTS_Survival/Game/MatchEvents/RTSMatchEventSubsystem.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"

#include "RTSCombatPingSettings.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/DamageAttacker/RTSDamageAttacker.h"

namespace RTSCombatPingConstants
{
	constexpr uint8 PlayerOwnerIndex = 1;
	constexpr double HitSquareCm = 2000.0;
	// Above this many squares the old hits are forgotten.
	constexpr int32 MaxHitSquares = 256;
	// The same for the units whose last attacker is known.
	constexpr int32 MaxAttackedUnits = 512;

	/** @return The squad of a soldier; every other unit and building is itself. */
	AActor& GetWhole(AActor& Unit)
	{
		const ASquadUnit* const Soldier = Cast<ASquadUnit>(&Unit);
		ASquadController* const Squad = IsValid(Soldier) ? Soldier->GetSquadControllerChecked() : nullptr;
		return IsValid(Squad) ? *Squad : Unit;
	}
}

bool URTSCombatPingSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void URTSCombatPingSubsystem::RecordHit(const URTSComponent& HitUnitRTSComponent)
{
	using namespace RTSCombatPingConstants;
	AActor* const HitUnit = HitUnitRTSComponent.GetOwner();
	if (not IsValid(HitUnit))
	{
		return;
	}
	const double NowSeconds = GetMatchSeconds();
	const FVector2D Place(HitUnit->GetActorLocation());
	const FIntVector Square(FMath::FloorToInt32(Place.X / HitSquareCm), FMath::FloorToInt32(Place.Y / HitSquareCm),
	                        static_cast<int32>(HitUnitRTSComponent.GetOwningPlayer()));
	if (M_LastHits.Num() >= MaxHitSquares && not M_LastHits.Contains(Square))
	{
		for (auto HitIt = M_LastHits.CreateIterator(); HitIt; ++HitIt)
		{
			if (NowSeconds - HitIt.Value().M_MatchSeconds > HitMemorySeconds)
			{
				HitIt.RemoveCurrent();
			}
		}
	}
	FHitRecord& Hit = M_LastHits.FindOrAdd(Square);
	Hit.M_Place = Place;
	Hit.M_MatchSeconds = NowSeconds;
	Hit.M_Unit = HitUnit;
	RecordAttack(*HitUnit, NowSeconds);
	URTSMatchEventSubsystem::ReportHit(*HitUnit);
}

void URTSCombatPingSubsystem::RecordAttack(AActor& HitUnit, const double NowSeconds)
{
	AActor* const Attacker = RTSDamageAttacker::Get();
	if (not IsValid(Attacker) || Attacker == &HitUnit)
	{
		return;
	}
	const TObjectKey<AActor> Whole(&RTSCombatPingConstants::GetWhole(HitUnit));
	if (M_LastAttacks.Num() >= RTSCombatPingConstants::MaxAttackedUnits && not M_LastAttacks.Contains(Whole))
	{
		for (auto AttackIt = M_LastAttacks.CreateIterator(); AttackIt; ++AttackIt)
		{
			if (NowSeconds - AttackIt.Value().M_MatchSeconds > HitMemorySeconds)
			{
				AttackIt.RemoveCurrent();
			}
		}
	}
	FAttack& Attack = M_LastAttacks.FindOrAdd(Whole);
	NoteAttacker(Attack, RTSCombatPingConstants::GetWhole(*Attacker));
	Attack.M_AttackerPlace = FVector2D(Attacker->GetActorLocation());
	Attack.M_MatchSeconds = NowSeconds;
}

void URTSCombatPingSubsystem::NoteAttacker(FAttack& Attack, AActor& Attacker)
{
	if (Attack.M_Attacker == &Attacker)
	{
		return;
	}
	const URTSComponent* const Info = Attacker.FindComponentByClass<URTSComponent>();
	bool bHasName = false;
	const FString Name = IsValid(Info) ? Info->GetDisplayName(bHasName) : FString();
	Attack.M_Attacker = &Attacker;
	Attack.M_AttackerName = bHasName ? Name : FString();
	Attack.M_AttackerUnit = IsValid(Info) ? Info->GetUnitTrainingOption() : FTrainingOption();
	Attack.M_AttackerPlayer = IsValid(Info) ? static_cast<int32>(Info->GetOwningPlayer()) : INDEX_NONE;
}

void URTSCombatPingSubsystem::HandleReplaced(const AActor& Old, AActor& New)
{
	FAttack OnOld;
	const FAttack* const OnNew = M_LastAttacks.Find(&New);
	if (M_LastAttacks.RemoveAndCopyValue(&Old, OnOld) && (not OnNew || OnNew->M_MatchSeconds <= OnOld.M_MatchSeconds))
	{
		M_LastAttacks.Add(&New, OnOld);
	}
	for (TPair<TObjectKey<AActor>, FAttack>& Attack : M_LastAttacks)
	{
		if (Attack.Value.M_Attacker == &Old)
		{
			Attack.Value.M_Attacker = &New;
		}
	}
}

AActor* URTSCombatPingSubsystem::FindHitNear(const int32 Player, const FVector2D& Place, const double RadiusCm,
                                             const double WithinSeconds) const
{
	double LastSeconds = GetMatchSeconds() - WithinSeconds;
	AActor* LastHit = nullptr;
	for (const TPair<FIntVector, FHitRecord>& Hit : M_LastHits)
	{
		const bool bIsLater = Hit.Value.M_MatchSeconds >= LastSeconds;
		if (Hit.Key.Z == Player && bIsLater && Hit.Value.M_Unit.IsValid()
			&& FVector2D::Distance(Hit.Value.M_Place, Place) <= RadiusCm)
		{
			LastSeconds = Hit.Value.M_MatchSeconds;
			LastHit = Hit.Value.M_Unit.Get();
		}
	}
	return LastHit;
}

bool URTSCombatPingSubsystem::GetWasHitNear(const int32 Player, const FVector2D& Place, const double RadiusCm,
                                            const double WithinSeconds) const
{
	const double NowSeconds = GetMatchSeconds();
	for (const TPair<FIntVector, FHitRecord>& Hit : M_LastHits)
	{
		const bool bIsRecent = NowSeconds - Hit.Value.M_MatchSeconds <= WithinSeconds;
		if (Hit.Key.Z == Player && bIsRecent && FVector2D::Distance(Hit.Value.M_Place, Place) <= RadiusCm)
		{
			return true;
		}
	}
	return false;
}

void URTSCombatPingSubsystem::ReportUnitHit(const URTSComponent& HitUnitRTSComponent)
{
	RecordHit(HitUnitRTSComponent);
	if (not FRTSPlayerStates::IsLocalPlayer(this, HitUnitRTSComponent.GetOwningPlayer()))
	{
		return;
	}
	const URTSCombatPingSettings* const Settings = GetDefault<URTSCombatPingSettings>();
	if (not Settings->bEnableCombatPings)
	{
		return;
	}
	const double NowSeconds = GetRealTimeSeconds();
	const bool bWasAlreadyUnderFire = GetWasUnitHitRecently(HitUnitRTSComponent, NowSeconds, *Settings);
	M_LastHitSecondsPerUnit.Add(&HitUnitRTSComponent, NowSeconds);
	if (Settings->bOnlyPingWhenUnitComesUnderFire && bWasAlreadyUnderFire)
	{
		return;
	}
	const AActor* const HitUnit = HitUnitRTSComponent.GetOwner();
	if (not IsValid(HitUnit))
	{
		return;
	}
	RemoveStaleUnitHitRecords(NowSeconds, *Settings);
	TryAddPing(HitUnit->GetActorLocation());
}

bool URTSCombatPingSubsystem::TryAddPing(const FVector& WorldLocation)
{
	const URTSCombatPingSettings* const Settings = GetDefault<URTSCombatPingSettings>();
	const double NowSeconds = GetRealTimeSeconds();
	if (NowSeconds - M_LastPingRealTimeSeconds < Settings->GlobalMinIntervalSeconds)
	{
		return false;
	}
	RemoveExpiredPings(NowSeconds, *Settings);
	if (GetIsAreaSuppressed(WorldLocation, NowSeconds, *Settings)
		|| GetVisiblePingCount(NowSeconds, *Settings) >= Settings->MaxVisiblePings)
	{
		return false;
	}
	FRTSCombatPing& NewPing = M_Pings.AddDefaulted_GetRef();
	NewPing.M_WorldLocation = WorldLocation;
	NewPing.M_SpawnRealTimeSeconds = NowSeconds;
	M_LastPingRealTimeSeconds = NowSeconds;
	return true;
}

void URTSCombatPingSubsystem::AddPreviewPing(const FVector& WorldLocation, const float AgeNowSeconds)
{
	FRTSCombatPing& NewPing = M_Pings.AddDefaulted_GetRef();
	NewPing.M_WorldLocation = WorldLocation;
	NewPing.M_SpawnRealTimeSeconds = GetRealTimeSeconds() - AgeNowSeconds;
}

void URTSCombatPingSubsystem::AddNoticePing(const FVector& WorldLocation)
{
	const double NowSeconds = GetRealTimeSeconds();
	RemoveExpiredPings(NowSeconds, *GetDefault<URTSCombatPingSettings>());
	FRTSCombatPing& NewPing = M_Pings.AddDefaulted_GetRef();
	NewPing.M_WorldLocation = WorldLocation;
	NewPing.M_SpawnRealTimeSeconds = NowSeconds;
	NewPing.bM_IsNotice = true;
}

void URTSCombatPingSubsystem::AddReinforcementsPing(const FVector& WorldLocation, const float DurationSeconds)
{
	AddArrivalPing(ERTSArrivalPingKind::Reinforcements, WorldLocation, DurationSeconds);
}

void URTSCombatPingSubsystem::AddEnemyDivisionPing(const FVector& WorldLocation)
{
	AddArrivalPing(ERTSArrivalPingKind::EnemyDivision, WorldLocation,
	               GetDefault<URTSCombatPingSettings>()->EnemyDivisionPingDurationSeconds);
}

void URTSCombatPingSubsystem::AddArrivalPing(const ERTSArrivalPingKind Kind, const FVector& WorldLocation,
                                             const float DurationSeconds)
{
	if (DurationSeconds <= 0.f)
	{
		return;
	}
	const double NowSeconds = GetRealTimeSeconds();
	M_ReinforcementsPings.RemoveAll([NowSeconds](const FRTSReinforcementsPing& Ping)
	{
		return NowSeconds - Ping.M_SpawnRealTimeSeconds > Ping.M_DurationSeconds;
	});
	FRTSReinforcementsPing& NewPing = M_ReinforcementsPings.AddDefaulted_GetRef();
	NewPing.M_Kind = Kind;
	NewPing.M_WorldLocation = WorldLocation;
	NewPing.M_SpawnRealTimeSeconds = NowSeconds;
	NewPing.M_DurationSeconds = DurationSeconds;
}

void URTSCombatPingSubsystem::ShowMapOrder(const ERTSMapOrderKind Kind, const FVector& WorldLocation)
{
	if (not GetDefault<URTSCombatPingSettings>()->bShowMapOrders)
	{
		return;
	}
	FRTSMapOrderPing& NewOrder = M_LatestMapOrder.Emplace();
	NewOrder.M_Kind = Kind;
	NewOrder.M_WorldLocation = WorldLocation;
	NewOrder.M_SpawnRealTimeSeconds = GetRealTimeSeconds();
}

double URTSCombatPingSubsystem::GetRealTimeSeconds() const
{
	const UWorld* const World = GetWorld();
	return IsValid(World) ? World->GetRealTimeSeconds() : 0.0;
}

double URTSCombatPingSubsystem::GetMatchSeconds() const
{
	const UWorld* const World = GetWorld();
	return IsValid(World) ? World->GetTimeSeconds() : 0.0;
}

void URTSCombatPingSubsystem::RemoveExpiredPings(const double NowSeconds, const URTSCombatPingSettings& Settings)
{
	// A ping is kept while it is drawn and while it still keeps its area quiet.
	const double KeepSeconds = FMath::Max(Settings.PingLifetimeSeconds, Settings.AreaSuppressionSeconds);
	M_Pings.RemoveAll([NowSeconds, KeepSeconds](const FRTSCombatPing& Ping)
	{
		return NowSeconds - Ping.M_SpawnRealTimeSeconds > KeepSeconds;
	});
}

bool URTSCombatPingSubsystem::GetIsAreaSuppressed(const FVector& WorldLocation, const double NowSeconds,
                                                  const URTSCombatPingSettings& Settings) const
{
	// Pings kept for their lifetime may be older than the suppression time; those no longer count.
	const float RadiusSquared = FMath::Square(Settings.AreaSuppressionRadius);
	for (const FRTSCombatPing& Ping : M_Pings)
	{
		const bool bIsRecent = NowSeconds - Ping.M_SpawnRealTimeSeconds <= Settings.AreaSuppressionSeconds;
		if (bIsRecent && not Ping.bM_IsNotice && FVector::DistSquared2D(Ping.M_WorldLocation, WorldLocation) <= RadiusSquared)
		{
			return true;
		}
	}
	return false;
}

int32 URTSCombatPingSubsystem::GetVisiblePingCount(const double NowSeconds,
                                                   const URTSCombatPingSettings& Settings) const
{
	int32 VisiblePingCount = 0;
	for (const FRTSCombatPing& Ping : M_Pings)
	{
		if (not Ping.bM_IsNotice && NowSeconds - Ping.M_SpawnRealTimeSeconds <= Settings.PingLifetimeSeconds)
		{
			++VisiblePingCount;
		}
	}
	return VisiblePingCount;
}

bool URTSCombatPingSubsystem::GetWasUnitHitRecently(const URTSComponent& HitUnitRTSComponent, const double NowSeconds,
                                                    const URTSCombatPingSettings& Settings) const
{
	const double* const LastHitSeconds = M_LastHitSecondsPerUnit.Find(&HitUnitRTSComponent);
	return LastHitSeconds != nullptr && NowSeconds - *LastHitSeconds <= Settings.UnitQuietSecondsBeforeNewPing;
}

void URTSCombatPingSubsystem::RemoveStaleUnitHitRecords(const double NowSeconds,
                                                        const URTSCombatPingSettings& Settings)
{
	// Units that died or have not been hit for a while no longer need a record.
	for (auto RecordIt = M_LastHitSecondsPerUnit.CreateIterator(); RecordIt; ++RecordIt)
	{
		if (not RecordIt.Key().IsValid()
			|| NowSeconds - RecordIt.Value() > Settings.UnitQuietSecondsBeforeNewPing)
		{
			RecordIt.RemoveCurrent();
		}
	}
}
