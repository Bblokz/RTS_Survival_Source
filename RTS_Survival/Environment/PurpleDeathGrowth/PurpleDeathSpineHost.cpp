// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathSpineHost.h"

#include "Algo/Count.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "PurpleDeathDevour.h"
#include "PurpleDeathGrowthSubsystem.h"
#include "PurpleDeathTarget.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Behaviours/Derived/Suppression/BehSquadKnockedDown.h"
#include "RTS_Survival/Behaviours/Derived/Suppression/InfantryKnockdown.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnits.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/RTSPushDamageEvent.h"

DEFINE_LOG_CATEGORY_STATIC(LogPurpleDeathSpines, Log, All);

namespace PurpleDeathSpineHost
{
	constexpr float LookSeconds = 0.25f;
	constexpr float PlanSeconds = 0.5f;
	// Lines of fire: how many are traced in one look, how long one holds, and when a pair is forgotten that nobody asks for.
	constexpr int32 LinesPerLook = 12;
	constexpr float LineSeconds = 1.5f;
	constexpr float LineForgetSeconds = 20.f;
	constexpr float GunHeightCm = 200.f;
	constexpr float LineHeightShare = 0.2f;
	// So many parts of the growth on one line are looked through; with more the line counts as free.
	constexpr int32 MaxGrowthOnLine = 4;
	// Higher or lower than this above the cover a unit is on a bridge or in a shaft.
	constexpr float TouchHeightCm = 400.f;
	constexpr float BesideCoverCm = 300.f;

	constexpr int32 MaxLancets = 12;
	constexpr int32 MaxTusks = 8;
	constexpr float LancetApartCm = 220.f;
	constexpr float LancetHurtCm = 200.f;
	constexpr float TuskHurtCm = 100.f;
	// The wedge breaks up this much of the half width beside the middle line of the hull.
	constexpr float TuskAtHullEdge = 0.85f;
	// And this much of the half length behind the middle: whoever drives on when the ground swells gets away.
	constexpr float TuskLeastBack = 0.65f;
	constexpr float TuskMostBack = 0.85f;

	constexpr float StandingSeconds = 3.f;
	constexpr float RootSeconds = 1.f;
	// An emergency root that finds no place for this long does not come.
	constexpr float EmergencySeconds = 5.f;
	constexpr float OpenGroundCm = 400.f;
	constexpr float RootOpenGroundCm = 250.f;
	constexpr float ApartCm = 1000.f;
	constexpr float RootApartCm = 700.f;
	constexpr float FromNestCm = 900.f;
	constexpr float FromBoilCm = 600.f;
	constexpr float AmbushNearCm = 700.f;
	constexpr float AmbushFarCm = 950.f;
	constexpr int32 AmbushTries = 12;
	// A nest counts as attacked for this long after a hit.
	constexpr float AttackedSeconds = 6.f;
	// So far from the hull of every vehicle and from every soldier it breaks out.
	constexpr float AmbushFreeCm = 250.f;
	constexpr float RootNearCm = 900.f;
	constexpr float RootFarCm = 2000.f;
	// While a nest opens each root comes up this much further out than the last, or all would stand at the collar.
	constexpr float RootStepCm = 250.f;
	constexpr float RootStepSeconds = 30.f;
	constexpr float MostStepCm = 300.f;
	// A hole that closed again stays free of spines for this long.
	constexpr float AfterHoleSeconds = 15.f;
	constexpr int32 RootTries = 12;
	// More, as half of the ring lies behind the nest.
	constexpr int32 InSightRootTries = 36;
	// Where guns aim at a root, above its foot.
	constexpr float RootAimCm = 310.f;
	// So many tries go to the wished direction before any other will do.
	constexpr int32 AimedRootTries = 8;
	constexpr float RootAimDegrees = 25.f;
	constexpr float AttackSideDegrees = 50.f;
	// A root further than this from the attackers' side counts as standing elsewhere.
	constexpr float ElsewhereDegrees = 80.f;
	constexpr float CordHeightCm = 90.f;
	constexpr float QuillShare = 0.4f;

	constexpr float ScytheHalfArcDegrees = 60.f;
	// The blade is through its arc after this; a unit that comes in behind it by more than the second number is not hit.
	constexpr float SweepEnd = 1.6f;
	constexpr float SweepSlack = 0.1f;
	// Nearer than this the blade goes over the heads.
	constexpr float ScytheInnerCm = 100.f;
	constexpr float QuillRangeCm = 3500.f;
	constexpr float NeedleHalfWidthCm = 90.f;
	// The row leaves this long before the attack starts, so the guest starts it at the same moment.
	constexpr float AttackLeadSeconds = 0.15f;

	constexpr float JoltCmPerSecond = 160.f;
	constexpr float EyeHeightCm = 160.f;
	// What stays of a nest that loses a root spine it depended on.
	constexpr float LeastShare = 0.02f;

	const TCHAR* GetName(const EPurpleDeathSpineKind Kind)
	{
		constexpr const TCHAR* Names[] = {TEXT("lancet"), TEXT("tusk"), TEXT("scythe"), TEXT("quill")};
		return Names[int32(Kind)];
	}

	// The engine's IsUnitAlive is not const.
	bool GetMustRootsBeInSight(const FPurpleDeathSpineNumbers& Numbers)
	{
		int32 Tested = 0;
		if (FParse::Value(FCommandLine::Get(), TEXT("PurpleDeathRootLine="), Tested))
		{
			return Tested != 0;
		}
		return Numbers.bEmergencyRootsInSight;
	}

	bool GetAreAmbushesOn(const FPurpleDeathDifficulty& Difficulty)
	{
#if RTS_WITH_MAP_TESTS
		int32 Tested = 0;
		if (FParse::Value(FCommandLine::Get(), TEXT("PurpleDeathAmbush="), Tested))
		{
			return Tested > 0;
		}
#endif
		return Difficulty.bAmbushes;
	}

	/** @return How far this vehicle or squad shoots, 0 without a weapon. */
	float GetRange(AActor* Unit)
	{
		if (const ATankMaster* const Vehicle = Cast<ATankMaster>(Unit))
		{
			return Vehicle->GetVehicleHighestWeaponRange();
		}
		ASquadController* const Squad = Cast<ASquadController>(Unit);
		return IsValid(Squad) ? Squad->GetSquadRange() : 0.f;
	}

	/** @return The vehicle itself, or the squad of a soldier. */
	AActor* GetWholeUnit(AActor* Unit)
	{
		const ASquadUnit* const Soldier = Cast<ASquadUnit>(Unit);
		return IsValid(Soldier) && Soldier->GetHasSquadController() ? Soldier->GetSquadControllerChecked().Get() : Unit;
	}

	EPurpleDeathOrders GetOrders(AActor* Unit)
	{
		ICommands* const Orders = Cast<ICommands>(Unit);
		return Orders != nullptr ? FPurpleDeathAttackMoves::GetOrders(*Orders) : EPurpleDeathOrders::None;
	}

	bool GetIsAlive(AActor* Unit)
	{
		return IsValid(Unit) && Unit->IsUnitAlive();
	}

	bool GetAimsAtHull(const FPurpleDeathSpineNumbers& Numbers)
	{
		int32 Tested = 0;
		if (FParse::Value(FCommandLine::Get(), TEXT("PurpleDeathAimAtHull="), Tested))
		{
			return Tested != 0;
		}
		return Numbers.bAimsAtHull;
	}

	bool GetDoesScytheThrow(const FPurpleDeathSpineNumbers& Numbers)
	{
		int32 Tested = 0;
		if (FParse::Value(FCommandLine::Get(), TEXT("PurpleDeathScytheThrows="), Tested))
		{
			return Tested != 0;
		}
		return Numbers.bScytheThrowsDown;
	}

	UBehSquadKnockedDown* FindKnockedDown(const ASquadController& Squad)
	{
		const UBehaviourComp* const Behaviours = Squad.GetBehaviourComponentOfSquad();
		return IsValid(Behaviours) ? Cast<UBehSquadKnockedDown>(Behaviours->GetBehaviourByClass(UBehSquadKnockedDown::StaticClass())) : nullptr;
	}

	float GetCooldown(const FPurpleDeathSpineNumbers& Numbers, const EPurpleDeathSpineKind Kind)
	{
		const float Cooldown = Kind == EPurpleDeathSpineKind::Scythe ? Numbers.ScytheCooldown : Numbers.QuillCooldown;
#if RTS_WITH_MAP_TESTS
		// -PurpleDeathSpinePause=1.5 makes the pauses of scythes and quills half as long again in a run.
		float Longer = 1.f;
		(void)FParse::Value(FCommandLine::Get(), TEXT("PurpleDeathSpinePause="), Longer);
		return Cooldown * Longer;
#else
		return Cooldown;
#endif
	}

	/** @return The middle of a hull: the origin of a vehicle lies at the street, where every kerb and bump would count as a wall. */
	FVector GetAimPoint(const UPurpleDeathGrowthSubsystem& Growth, const AActor& Unit)
	{
		const ATankMaster* const Vehicle = Cast<ATankMaster>(&Unit);
		const USkeletalMeshComponent* const Mesh = IsValid(Vehicle) ? Vehicle->GetTankMesh() : nullptr;
		const bool bIsHull = IsValid(Mesh) && GetAimsAtHull(Growth.GetBalance().Spines);
		return bIsHull ? Mesh->Bounds.Origin : Unit.GetActorLocation();
	}
}

void FPurpleDeathSpineHost::Reset()
{
	*this = FPurpleDeathSpineHost();
}

bool FPurpleDeathSpineHost::GetIsUnlocked(const UPurpleDeathGrowthSubsystem& Growth, const EPurpleDeathSpineKind Kind) const
{
	const FPurpleDeathSpineNumbers& Numbers = Growth.GetBalance().Spines;
	const float Area = Growth.GetCoveredSquareMetres();
	switch (Kind)
	{
	case EPurpleDeathSpineKind::Lancet: return true;
	case EPurpleDeathSpineKind::Tusk: return Area >= Numbers.TuskArea;
	case EPurpleDeathSpineKind::Scythe: return Area >= Numbers.ScytheArea;
	default: return Area >= Numbers.QuillArea;
	}
}

void FPurpleDeathSpineHost::Tick(UPurpleDeathGrowthSubsystem& Growth)
{
	using namespace PurpleDeathSpineHost;
	const float Time = Growth.M_Time;
	if (Time >= M_NextLook)
	{
		M_NextLook = Time + LookSeconds;
		CollectVictims(Growth);
		CollectShooters(Growth);
		TraceLines(Growth);
		OfferTargets(Growth);
	}
	if (Time >= M_NextPlan)
	{
		M_NextPlan = Time + PlanSeconds;
		M_Regrows.RemoveAllSwap([Time](const FRegrow& Regrow) { return Time >= Regrow.Time; });
		// A row can add a body to the list, so no reference is held over it.
		for (int32 Index = 0; Index < Growth.M_Bodies.Num(); ++Index)
		{
			PlanBody(Growth, Growth.M_Bodies[Index]);
		}
	}
	TArray<uint16, TInlineAllocator<FPurpleDeathSpineSet::MaxSpines>> Ids;
	for (const FPurpleDeathSpine& Spine : Growth.M_Spines.GetAll())
	{
		Ids.Add(Spine.Id);
	}
	for (const uint16 Id : Ids)
	{
		TickSpine(Growth, Id);
	}
	LandNeedles(Growth);
	TickTargets(Growth);
	TickNestHealth(Growth);
}

// ---- Who can be hurt ----

void FPurpleDeathSpineHost::CollectVictims(UPurpleDeathGrowthSubsystem& Growth)
{
	M_Victims.Reset();
#if RTS_WITH_MAP_TESTS
	M_Victims.Append(M_VictimsForTest);
#endif
	const UGameUnitManager* const Units = FRTS_Statics::GetGameUnitManager(&Growth);
	if (not IsValid(Units) || Growth.M_Field.GetIsEmpty())
	{
		return;
	}
	for (int32 Player = 1; Player <= RTSPlayers::MaxPlayers; ++Player)
	{
		if (not FRTSPlayers::IsPlayerInMask(Player, FRTSPlayers::GetActivePlayersMask()))
		{
			continue;
		}
		for (ASquadUnit* const Soldier : Units->GetSquadUnitsOfPlayerView(uint8(Player)))
		{
			// One in a vehicle or a bunker is attached to it.
			const bool bIsOutside = IsValid(Soldier) && Soldier->IsUnitAlive() && Soldier->GetAttachParentActor() == nullptr;
			if (bIsOutside && not PDUnits::GetIsOfGrowth(Soldier))
			{
				AddVictim(Growth, *Soldier, Player, false);
			}
		}
		for (ATankMaster* const Vehicle : Units->GetTanksOfPlayerView(uint8(Player)))
		{
			const bool bIsThere = IsValid(Vehicle) && Vehicle->IsUnitAlive() && not FPurpleDeathDevour::GetIsTaken(*Vehicle);
			if (bIsThere && not PDUnits::GetIsOfGrowth(Vehicle))
			{
				AddVictim(Growth, *Vehicle, Player, true);
			}
		}
	}
}

void FPurpleDeathSpineHost::AddVictim(UPurpleDeathGrowthSubsystem& Growth, AActor& Unit, const int32 Player,
                                      const bool bIsVehicle)
{
	using namespace PurpleDeathSpineHost;
	const FVector Location = Unit.GetActorLocation();
	const int32 Cell = Growth.M_Field.FindCell(FVector2D(Location));
	if (Cell == INDEX_NONE)
	{
		return;
	}
	FVictim& Victim = M_Victims.AddDefaulted_GetRef();
	Victim.Unit = &Unit;
	Victim.Player = Player;
	Victim.bIsVehicle = bIsVehicle;
	if (bIsVehicle)
	{
		constexpr float LeastHalf = 100.f;
		const USkeletalMeshComponent* const Mesh = CastChecked<ATankMaster>(&Unit)->GetTankMesh();
		const FVector Extent = IsValid(Mesh) ? Mesh->CalcLocalBounds().BoxExtent : FVector(300.f, 150.f, 100.f);
		Victim.HalfSize = FVector2D(FMath::Max3(Extent.X, Extent.Y, double(LeastHalf)),
		                            FMath::Max(FMath::Min(Extent.X, Extent.Y), double(LeastHalf)));
	}
	Victim.Source = FindCoverBeside(Growth, Location, BesideCoverCm);
}

uint8 FPurpleDeathSpineHost::FindCoverBeside(const UPurpleDeathGrowthSubsystem& Growth, const FVector& Location,
                                             const float Radius) const
{
	using namespace PurpleDeathSpineHost;
	const FVector2D Offsets[] = {FVector2D::ZeroVector, FVector2D(Radius, 0.f), FVector2D(-Radius, 0.f),
	                             FVector2D(0.f, Radius), FVector2D(0.f, -Radius)};
	for (const FVector2D& Offset : Offsets)
	{
		const int32 Index = Growth.M_Field.FindCell(FVector2D(Location) + Offset);
		if (Index == INDEX_NONE)
		{
			continue;
		}
		const FPurpleDeathCell& Cell = Growth.M_Field.GetCell(Index);
		if (FPurpleDeathField::GetIsCellCovered(Cell, Growth.M_Time) && not Cell.bIsWithering &&
			FMath::Abs(Cell.Height - Location.Z) < TouchHeightCm)
		{
			return Cell.Source;
		}
	}
	return PurpleDeath::NoSource;
}

// ---- When and where one comes ----

void FPurpleDeathSpineHost::PlanBody(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathBody& Body)
{
	using namespace PurpleDeathSpineHost;
	const FPurpleDeathSpineNumbers& Numbers = Growth.GetBalance().Spines;
	const float Time = Growth.M_Time;
	const bool bFeeds = Body.GetIsAlive() && Body.Kind != EPurpleDeathBodyKind::Artery &&
		Body.Source >= 0 && Body.Source < PurpleDeath::MaxSources;
	if (not bFeeds)
	{
		return;
	}
	const uint8 Source = uint8(Body.Source);
	FPlan& Plan = M_Plans[Source];
	if (Plan.OpenTime != Body.OpenTime)
	{
		Plan = FPlan();
		Plan.OpenTime = Body.OpenTime;
	}
	if (Time >= Plan.NextRoot)
	{
		Plan.NextRoot = Time + RootSeconds;
		PlanRoots(Growth, Body);
	}
	PlanEmergencyRoots(Growth, Body);
	if (GetIsInGrace(Growth, Source))
	{
		return;
	}
	const FPurpleDeathDifficulty& Difficulty = Growth.GetDifficulty();
	const float Area = Growth.M_Census.GetSquareMetres(Source);
	const float Alpha = FMath::Clamp(Area / FMath::Max(Numbers.FullArea, 1.f), 0.f, 1.f);
	const float Often = FMath::Max(Difficulty.SpineNumberMlt, 0.1f);
	const auto GetPause = [&Growth, Alpha, Often](const FVector2f& Seconds)
	{
		return FMath::Lerp(Seconds.X, Seconds.Y, Alpha) / Often * Growth.M_Random.FRandRange(0.8f, 1.2f);
	};
	if (Time >= Plan.NextLancet && TryLancet(Growth, Source))
	{
		Plan.NextLancet = Time + GetPause(Numbers.LancetSeconds);
	}
	if (Time >= Plan.NextTusk && GetIsUnlocked(Growth, EPurpleDeathSpineKind::Tusk) && TryTusk(Growth, Source))
	{
		Plan.NextTusk = Time + GetPause(Numbers.TuskSeconds);
	}
	PlanAmbush(Growth, Body);
	if (Time >= Plan.NextStanding)
	{
		Plan.NextStanding = Time + StandingSeconds;
		PlanStanding(Growth, Body, Area);
	}
}

bool FPurpleDeathSpineHost::GetIsInGrace(const UPurpleDeathGrowthSubsystem& Growth, const uint8 Source) const
{
	const FPurpleDeathBody* const Body = Growth.M_Bodies.FindByPredicate([Source](const FPurpleDeathBody& Other)
	{
		return Other.Source == Source;
	});
	return Body != nullptr && Growth.M_Time < Body->OpenTime + Growth.GetBalance().Spines.GraceSeconds;
}

void FPurpleDeathSpineHost::PlanRoots(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathBody& Body)
{
	const uint8 Source = uint8(Body.Source);
	const int32 NumRoots = Growth.M_Spines.CountRoots(Source) + CountWaiting(Source, true);
	if (Body.Kind != EPurpleDeathBodyKind::Nest || NumRoots >= Growth.GetDifficulty().RootSpines)
	{
		return;
	}
	if (Growth.M_Spines.CountStanding() >= Growth.GetBalance().Spines.MaxStanding)
	{
		// A nest never goes without its roots because older nests used up the number.
		WithdrawOne(Growth);
		return;
	}
	FPlan& Plan = M_Plans[Source];
	const bool bIsReturn = Plan.NumRootsGrown >= Growth.GetDifficulty().RootSpines;
	if (Plan.NumRootsGrown >= Growth.GetDifficulty().RootSpines + Growth.GetDifficulty().RootReturns)
	{
		return;
	}
	const FPurpleDeathSpineNumbers& Numbers = Growth.GetBalance().Spines;
	// One comes back at a time, and none to a nest that is nearly dead.
	const bool bMayReturn = Growth.M_Time >= Plan.NextReturn && Growth.GetHealthShare(Body.Id) >= Numbers.RootsReturnAbove;
	if (bIsReturn && not bMayReturn)
	{
		return;
	}
	if (TryRoot(Growth, Body, false))
	{
		++Plan.NumRootsGrown;
		Plan.NextReturn = Growth.M_Time + Numbers.RootPauseSeconds;
	}
}

void FPurpleDeathSpineHost::PlanEmergencyRoots(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathBody& Body)
{
	if (Body.Kind != EPurpleDeathBodyKind::Nest || not Body.Target.IsValid())
	{
		return;
	}
	const uint8 Source = uint8(Body.Source);
	const FPurpleDeathDifficulty& Difficulty = Growth.GetDifficulty();
	FPlan& Plan = M_Plans[Source];
	const float Share = Growth.GetHealthShare(Body.Id);
	int32 NumDue = 0;
	for (const float Below : PurpleDeath::ClenchesBelow)
	{
		NumDue += Share < Below && NumDue < Difficulty.EmergencyWaves ? 1 : 0;
	}
	if (Plan.NumWaves < NumDue)
	{
		// Once for each clench, and once for a hit that brings it past both.
		Plan.NumWaves = NumDue;
		const int32 NumAttackers = CountAttackers(Growth, Source);
		Plan.NumEmergencyRoots = Difficulty.GetNumEmergencyRoots(NumAttackers);
		Plan.EmergencyUntil = Growth.M_Time + PurpleDeathSpineHost::EmergencySeconds;
		UE_LOG(LogPurpleDeathSpines, Log, TEXT("PD_SPINE emergency %s wave=%d units=%d roots=%d share=%.2f t=%.1f"),
		       *Body.Id.ToString(), NumDue, NumAttackers, Plan.NumEmergencyRoots, Share, Growth.M_Time);
	}
	RaiseEmergencyRoots(Growth, Body);
}

void FPurpleDeathSpineHost::RaiseEmergencyRoots(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathBody& Body)
{
	const uint8 Source = uint8(Body.Source);
	const FPurpleDeathSpineNumbers& Numbers = Growth.GetBalance().Spines;
	const FPurpleDeathDifficulty& Difficulty = Growth.GetDifficulty();
	FPlan& Plan = M_Plans[Source];
	while (Plan.NumEmergencyRoots > 0)
	{
		const bool bIsUsedUp = Difficulty.bEmergencyRootsCount &&
			Plan.NumRootsGrown >= Difficulty.RootSpines + Difficulty.RootReturns;
		if (bIsUsedUp || Growth.M_Time > Plan.EmergencyUntil)
		{
			UE_LOG(LogPurpleDeathSpines, Log, TEXT("PD_SPINE emergency %s misses=%d used_up=%d t=%.1f"), *Body.Id.ToString(),
			       Plan.NumEmergencyRoots, bIsUsedUp ? 1 : 0, Growth.M_Time);
			Plan.NumEmergencyRoots = 0;
			return;
		}
		// Never above the limits: a free one goes first, and the root comes at the next look.
		const bool bNestIsFull = Growth.M_Spines.CountStanding(Source) >= Numbers.MaxStandingPerNest;
		if (bNestIsFull || Growth.M_Spines.CountStanding() >= Numbers.MaxStanding)
		{
			WithdrawOne(Growth, bNestIsFull ? Source : PurpleDeath::NoSource);
			return;
		}
		if (not TryRoot(Growth, Body, true))
		{
			return;
		}
		--Plan.NumEmergencyRoots;
		Plan.NumRootsGrown += Difficulty.bEmergencyRootsCount ? 1 : 0;
	}
}

void FPurpleDeathSpineHost::PlanStanding(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathBody& Body, const float Area)
{
	const FPurpleDeathSpineNumbers& Numbers = Growth.GetBalance().Spines;
	const FPurpleDeathDifficulty& Difficulty = Growth.GetDifficulty();
	const uint8 Source = uint8(Body.Source);
	const int32 NumStanding = Growth.M_Spines.CountStanding(Source);
	if (Growth.M_Spines.CountStanding() >= Numbers.MaxStanding)
	{
		return;
	}
	const int32 Wanted = FMath::Min(FMath::FloorToInt32(Area / FMath::Max(Numbers.AreaPerStandingSpine, 1.f) *
		                                Difficulty.SpineNumberMlt),
	                                Numbers.MaxStandingPerNest);
	if (GetIsUnlocked(Growth, EPurpleDeathSpineKind::Scythe) && NumStanding + CountWaiting(Source, false) < Wanted)
	{
		(void)TryStanding(Growth, Source);
	}
}

void FPurpleDeathSpineHost::PlanAmbush(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathBody& Body)
{
	const FPurpleDeathSpineNumbers& Numbers = Growth.GetBalance().Spines;
	const FPurpleDeathDifficulty& Difficulty = Growth.GetDifficulty();
	if (not PurpleDeathSpineHost::GetAreAmbushesOn(Difficulty) || Body.Kind != EPurpleDeathBodyKind::Nest || not Body.Target.IsValid())
	{
		return;
	}
	const uint8 Source = uint8(Body.Source);
	const float Time = Growth.M_Time;
	FPlan& Plan = M_Plans[Source];
	const float Health = Body.Target->GetHealth();
	const float RootHealth = GetRootHealth(Growth, Source);
	// Who shoots at a root attacks the nest.
	Plan.HitTime = Health < Plan.LastHealth || RootHealth < Plan.LastRootHealth ? Time : Plan.HitTime;
	Plan.LastHealth = Health;
	Plan.LastRootHealth = RootHealth;
	const bool bIsAttacked = Time < Plan.HitTime + PurpleDeathSpineHost::AttackedSeconds;
	if (not bIsAttacked || Time < Plan.NextAmbush)
	{
		return;
	}
	const int32 NumAttackers = CountAttackers(Growth, Source);
	const bool bIsFull = Growth.M_Spines.CountStanding() >= Numbers.MaxStanding ||
		CountAmbushers(Growth, Source) >= Difficulty.GetMostAmbushers(NumAttackers);
	if (not bIsFull && TryAmbush(Growth, Source))
	{
		Plan.NextAmbush = Time + Difficulty.GetAmbushSeconds(NumAttackers);
	}
}

bool FPurpleDeathSpineHost::TryAmbush(UPurpleDeathGrowthSubsystem& Growth, const uint8 Source)
{
	using namespace PurpleDeathSpineHost;
	for (int32 Try = 0; Try < AmbushTries && not M_Victims.IsEmpty(); ++Try)
	{
		const FVictim& Victim = M_Victims[Growth.M_Random.RandHelper(M_Victims.Num())];
		AActor* const Whole = GetIsAlive(Victim.Unit.Get()) ? GetWholeUnit(Victim.Unit.Get()) : nullptr;
		// Not twice in a row for the same one, and only for who stands in the cover, not beside it.
		if (Victim.Source != Source || Whole == nullptr || Whole == M_Plans[Source].LastAmbushed.Get() ||
			not Growth.IsCovered(Victim.Unit->GetActorLocation()))
		{
			continue;
		}
		const FVector Unit = Victim.Unit->GetActorLocation();
		const float Angle = Growth.M_Random.FRandRange(0.f, 360.f);
		const FVector2D Spot(Unit + FRotator(0.f, Angle, 0.f).Vector() * Growth.M_Random.FRandRange(AmbushNearCm, AmbushFarCm));
		if (not GetIsAmbushSpot(Growth, Spot, Unit, Source))
		{
			continue;
		}
		const FVector Foot(Spot, Growth.M_Field.GetCell(Growth.M_Field.FindCell(Spot)).Height);
		M_Plans[Source].LastAmbushed = Whole;
		UE_LOG(LogPurpleDeathSpines, Log, TEXT("PD_SPINE ambush %s units=%d t=%.1f"), *Whole->GetName(), CountAttackers(Growth, Source),
		       Growth.M_Time);
		// It faces the unit it comes for.
		Grow(Growth, EPurpleDeathSpineKind::Scythe, Source, Foot, (Unit - Foot).Rotation().Yaw, false);
		return true;
	}
	return false;
}

bool FPurpleDeathSpineHost::GetIsAmbushSpot(const UPurpleDeathGrowthSubsystem& Growth, const FVector2D& Spot, const FVector& Unit,
                                            const uint8 Source) const
{
	using namespace PurpleDeathSpineHost;
	const bool bIsUnderUnit = M_Victims.ContainsByPredicate([&Spot](const FVictim& Other)
	{
		return Other.Unit.IsValid() &&
			FVector2D::Distance(FVector2D(Other.Unit->GetActorLocation()), Spot) < Other.HalfSize.X + AmbushFreeCm;
	});
	if (bIsUnderUnit || not GetIsStandingSpot(Growth, Spot, Source, false))
	{
		return false;
	}
	const FVector Foot(Spot, Growth.M_Field.GetCell(Growth.M_Field.FindCell(Spot)).Height);
	FHitResult Hit;
	return FMath::Abs(Foot.Z - Unit.Z) <= MostStepCm && not GetIsWallBetween(Growth, Foot + FVector(0.f, 0.f, EyeHeightCm), Unit, Hit);
}

int32 FPurpleDeathSpineHost::CountAmbushers(const UPurpleDeathGrowthSubsystem& Growth, const uint8 Source) const
{
	constexpr float NearCm = 1200.f;
	return Algo::CountIf(Growth.M_Spines.GetAll(), [this, Source](const FPurpleDeathSpine& Spine)
	{
		return Spine.GetStands() && not Spine.bIsRoot && not Spine.GetIsDying() &&
			M_Victims.ContainsByPredicate([&Spine, Source](const FVictim& Victim)
			{
				return Victim.Source == Source && Victim.Unit.IsValid() &&
					FVector::Dist2D(Victim.Unit->GetActorLocation(), Spine.Location) < NearCm;
			});
	});
}

float FPurpleDeathSpineHost::GetRootHealth(const UPurpleDeathGrowthSubsystem& Growth, const uint8 Source) const
{
	float Health = 0.f;
	for (const FPurpleDeathSpine& Spine : Growth.M_Spines.GetAll())
	{
		const APurpleDeathTarget* const Target = Spine.bIsRoot && Spine.Source == Source ? FindTarget(Spine.Id) : nullptr;
		Health += IsValid(Target) ? Target->GetHealth() : 0.f;
	}
	return Health;
}

bool FPurpleDeathSpineHost::GetIsNear(const FVictim& Victim, const FVector& Place, const float Within)
{
	return PurpleDeathSpineHost::GetIsAlive(Victim.Unit.Get()) && FVector::Dist2D(Victim.Unit->GetActorLocation(), Place) <= Within;
}

int32 FPurpleDeathSpineHost::CountAttackers(const UPurpleDeathGrowthSubsystem& Growth, const uint8 Source) const
{
#if RTS_WITH_MAP_TESTS
	if (M_NumAttackersForTest != INDEX_NONE)
	{
		return M_NumAttackersForTest;
	}
#endif
	const FPurpleDeathBody* const Nest = Growth.M_Bodies.FindByPredicate([Source](const FPurpleDeathBody& Body)
	{
		return Body.Kind == EPurpleDeathBodyKind::Nest && Body.Source == Source;
	});
	if (Nest == nullptr)
	{
		return 0;
	}
	const float Within = Growth.GetBalance().Spines.AttackersWithinCm;
	TSet<const AActor*> Units;
	for (const FVictim& Victim : M_Victims)
	{
		if (GetIsNear(Victim, Nest->Location, Within))
		{
			// A squad counts once, however many soldiers it has.
			Units.Add(PurpleDeathSpineHost::GetWholeUnit(Victim.Unit.Get()));
		}
	}
	return Units.Num();
}

// ---- What units shoot by themselves ----

bool FPurpleDeathSpineHost::GetMustOfferNest(const bool bHasRoot, const int32 NumReachNest, const int32 NumReachRoot,
                                             const int32 NumLeftIdle)
{
	// The list is one for all, so the larger part of the group decides: without a root in range the nest is better than nothing.
	return not bHasRoot || NumLeftIdle > 0 || NumReachRoot * 2 < NumReachNest;
}

bool FPurpleDeathSpineHost::GetHidesNest(const FPurpleDeathSpine& Spine, const float Time)
{
	return Spine.bIsRoot && not Spine.GetIsDying() && Time >= Spine.GetJoinTime();
}

bool FPurpleDeathSpineHost::GetIsFought(const TConstArrayView<FAim> Aims, const TConstArrayView<FShooter> Shooters)
{
	return Shooters.ContainsByPredicate([Aims](const FShooter& Shooter)
	{
		return Shooter.Orders != EPurpleDeathOrders::Attacks && Shooter.GetReachesAny(Aims);
	});
}

const FPurpleDeathSpineHost::FShooter* FPurpleDeathSpineHost::FindWithoutAim(
	const FAim& Spine, const TConstArrayView<FAim> Aims, const TConstArrayView<FShooter> Shooters)
{
	return Shooters.FindByPredicate([&Spine, Aims](const FShooter& Shooter) { return GetNeedsSpine(Shooter, Spine, Aims); });
}

bool FPurpleDeathSpineHost::GetNeedsSpine(const FShooter& Shooter, const FAim& Spine, const TConstArrayView<FAim> Aims)
{
	return Shooter.Orders != EPurpleDeathOrders::Attacks && not Shooter.bHasTarget && Shooter.GetReaches(Spine) &&
		not Shooter.GetReachesAny(Aims);
}

TArray<AActor*> FPurpleDeathSpineHost::FindWithAim(const TConstArrayView<FAim> Aims, const TConstArrayView<FShooter> Shooters)
{
	TArray<AActor*> Units;
	for (const FShooter& Shooter : Shooters)
	{
		if (Shooter.Orders != EPurpleDeathOrders::Attacks && Shooter.GetReachesAny(Aims))
		{
			Units.Add(Shooter.Unit.Get());
		}
	}
	return Units;
}

void FPurpleDeathSpineHost::OfferAll(const UPurpleDeathGrowthSubsystem& Growth) const
{
	for (const FPurpleDeathBody& Body : Growth.M_Bodies)
	{
		if (Body.Kind == EPurpleDeathBodyKind::Nest && Body.Target.IsValid())
		{
			Body.Target->SetIsOffered(true);
		}
	}
	for (const TPair<uint16, TWeakObjectPtr<APurpleDeathTarget>>& Entry : M_Targets)
	{
		if (Entry.Value.IsValid())
		{
			Entry.Value->SetIsOffered(true);
		}
	}
}

void FPurpleDeathSpineHost::CollectShooters(const UPurpleDeathGrowthSubsystem& Growth)
{
#if RTS_WITH_MAP_TESTS
	if (not M_ShootersForTest.IsEmpty())
	{
		M_Shooters = M_ShootersForTest;
		return;
	}
#endif
	M_Shooters.Reset();
	TSet<const AActor*> Known;
	for (const FVictim& Victim : M_Victims)
	{
		if (not Victim.Unit.IsValid() || not FRTSPlayers::AreHostile(Victim.Player, Growth.GetGrowthOwner()))
		{
			continue;
		}
		AActor* const Unit = PurpleDeathSpineHost::GetWholeUnit(Victim.Unit.Get());
		if (not Known.Contains(Unit))
		{
			Known.Add(Unit);
			const bool bIsBusy = M_AttackMoves.GetIsBusy(Unit, FPurpleDeathAttackMoves::GetHasTarget(*Unit), Growth.M_Time);
			M_Shooters.Add({Unit, Unit->GetActorLocation(), PurpleDeathSpineHost::GetRange(Unit), PurpleDeathSpineHost::GetOrders(Unit),
			                {}, bIsBusy});
		}
	}
}

bool FPurpleDeathSpineHost::GetIsWayFree(const UWorld& World, const FShooter& Shooter, const FVector& Point, const AActor* const Ignored)
{
	using namespace PurpleDeathSpineHost;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(PurpleDeathLineOfFire), false, Shooter.Unit.Get());
	Query.AddIgnoredActor(Ignored);
	const FVector Muzzle = Shooter.Place + FVector(0.f, 0.f, GunHeightCm);
	// Other parts of the growth in between die or are shot for their own sake, but a wall behind them still counts.
	for (int32 Trace = 0; Trace < MaxGrowthOnLine; ++Trace)
	{
		FHitResult Hit;
		if (not World.LineTraceSingleByChannel(Hit, Muzzle, Point, COLLISION_TRACE_ENEMY, Query))
		{
			return true;
		}
		if (Cast<APurpleDeathTarget>(Hit.GetActor()) == nullptr)
		{
			return false;
		}
		Query.AddIgnoredActor(Hit.GetActor());
	}
	return true;
}

bool FPurpleDeathSpineHost::GetIsLineFree(const FShooter& Shooter, const APurpleDeathTarget& Target)
{
	// Between the four heights at which guns aim: over a pipe or a kerb most shells arrive.
	const float Height = Target.GetHalfSize().Z * PurpleDeathSpineHost::LineHeightShare;
	return GetIsWayFree(*Target.GetWorld(), Shooter, Target.GetActorLocation() + FVector(0.f, 0.f, Height), &Target);
}

void FPurpleDeathSpineHost::TraceLines(const UPurpleDeathGrowthSubsystem& Growth)
{
	using namespace PurpleDeathSpineHost;
	if (not Growth.GetBalance().Spines.bReachNeedsFreeLine)
	{
		return;
	}
	const float Time = Growth.M_Time;
	TArray<TPair<uint32, const APurpleDeathTarget*>, TInlineAllocator<32>> Targets;
	for (const FPurpleDeathBody& Body : Growth.M_Bodies)
	{
		if (Body.Kind == EPurpleDeathBodyKind::Nest && Body.Target.IsValid())
		{
			Targets.Emplace(GetNestKey(Body.Source), Body.Target.Get());
		}
	}
	for (const TPair<uint16, TWeakObjectPtr<APurpleDeathTarget>>& Entry : M_Targets)
	{
		if (Entry.Value.IsValid())
		{
			Targets.Emplace(Entry.Key, Entry.Value.Get());
		}
	}
	for (auto It = M_Lines.CreateIterator(); It; ++It)
	{
		if (Time > It.Value().Time + LineForgetSeconds)
		{
			It.RemoveCurrent();
		}
	}
	int32 NumLeft = LinesPerLook;
	for (FShooter& Shooter : M_Shooters)
	{
		for (const TPair<uint32, const APurpleDeathTarget*>& Target : Targets)
		{
			if (not Shooter.GetIsInRange(Target.Value->GetActorLocation()))
			{
				continue;
			}
			const TPair<TWeakObjectPtr<AActor>, uint32> Key(Shooter.Unit, Target.Key);
			const FLine* const Known = M_Lines.Find(Key);
			bool bIsFree = Known == nullptr || Known->bIsFree;
			if (NumLeft > 0 && (Known == nullptr || Time >= Known->Time + LineSeconds))
			{
				--NumLeft;
				bIsFree = GetIsLineFree(Shooter, *Target.Value);
				M_Lines.Add(Key, {Time, bIsFree});
			}
			if (not bIsFree)
			{
				Shooter.Blocked.Add(Target.Key);
			}
		}
	}
}

void FPurpleDeathSpineHost::OfferTargets(const UPurpleDeathGrowthSubsystem& Growth)
{
	for (const FPurpleDeathBody& Body : Growth.M_Bodies)
	{
		if (Body.Kind == EPurpleDeathBodyKind::Nest && Body.Target.IsValid())
		{
			OfferNest(Growth, Body);
		}
	}
	OfferFreeSpines(Growth);
}

TArray<FPurpleDeathSpineHost::FAim> FPurpleDeathSpineHost::GetJoinedRoots(const UPurpleDeathGrowthSubsystem& Growth, const uint8 Source) const
{
	TArray<FAim> Roots;
	for (const FPurpleDeathSpine& Spine : Growth.M_Spines.GetAll())
	{
		const bool bIsOurs = Spine.Source == Source && GetHidesNest(Spine, Growth.M_Time);
		const APurpleDeathTarget* const Root = bIsOurs ? FindTarget(Spine.Id) : nullptr;
		if (IsValid(Root))
		{
			Roots.Add({Root->GetActorLocation(), Spine.Id});
		}
	}
	return Roots;
}

void FPurpleDeathSpineHost::OfferNest(const UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathBody& Body)
{
	const TArray<FAim> Roots = GetJoinedRoots(Growth, Body.Source);
	int32 NumReachNest = 0;
	int32 NumReachRoot = 0;
	int32 NumLeftIdle = 0;
	TArray<AActor*, TInlineAllocator<16>> ReachRoot;
	for (const FShooter& Shooter : M_Shooters)
	{
		if (not Shooter.GetReaches({Body.Target->GetActorLocation(), GetNestKey(Body.Source)}))
		{
			continue;
		}
		++NumReachNest;
		if (Shooter.GetReachesAny(Roots))
		{
			++NumReachRoot;
			ReachRoot.Add(Shooter.Unit.Get());
			continue;
		}
		NumLeftIdle += Shooter.Orders == EPurpleDeathOrders::None ? 1 : 0;
	}
	const bool bMustOffer = not Growth.GetBalance().Spines.bNestHidesBehindRoots ||
		GetMustOfferNest(not Roots.IsEmpty(), NumReachNest, NumReachRoot, NumLeftIdle);
	if (bMustOffer != Body.Target->GetIsOffered())
	{
		UE_LOG(LogPurpleDeathSpines, Log, TEXT("PD_SPINE nest %s offered=%d roots=%d units=%d reach_root=%d left_idle=%d t=%.1f"),
		       *Body.Id.ToString(), bMustOffer ? 1 : 0, Roots.Num(), NumReachNest, NumReachRoot, NumLeftIdle, Growth.M_Time);
	}
	// One look later: the search of a unit that is let go at once could still find the nest in the old list.
	const bool bHidLastTime = not Body.Target->GetIsOffered();
	Body.Target->SetIsOffered(bMustOffer);
	if (bHidLastTime && not bMustOffer && Growth.GetBalance().Spines.bAttackMovesLeaveNest)
	{
		HandBackAttackMoves(Growth, *Body.Target, ReachRoot);
	}
}

void FPurpleDeathSpineHost::OfferFreeSpines(const UPurpleDeathGrowthSubsystem& Growth)
{
	for (auto It = M_SpineTakers.CreateIterator(); It; ++It)
	{
		if (not IsValid(FindTarget(It.Key())))
		{
			It.RemoveCurrent();
		}
	}
	for (const FPurpleDeathSpine& Spine : Growth.M_Spines.GetAll())
	{
		APurpleDeathTarget* const Target = Spine.bIsRoot || Spine.GetIsDying() ? nullptr : FindTarget(Spine.Id);
		if (IsValid(Target))
		{
			OfferFreeSpine(Growth, Spine, *Target);
		}
	}
}

void FPurpleDeathSpineHost::OfferFreeSpine(const UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathSpine& Spine,
                                           APurpleDeathTarget& Target)
{
	const FPurpleDeathSpineNumbers& Numbers = Growth.GetBalance().Spines;
	const FPurpleDeathBody* const Nest = Growth.M_Bodies.FindByPredicate([&Spine, &Numbers](const FPurpleDeathBody& Body)
	{
		return Body.Kind == EPurpleDeathBodyKind::Nest && Body.Source == Spine.Source && Body.GetIsAlive() &&
			FVector::Dist2D(Body.Location, Spine.Location) <= Numbers.AttackersWithinCm;
	});
	TArray<FAim> Aims;
	if (Nest != nullptr && Numbers.bFreeSpinesHideInFight)
	{
		Aims = GetJoinedRoots(Growth, Spine.Source);
		if (Nest->Target.IsValid() && Nest->Target->GetIsOffered())
		{
			Aims.Add({Nest->Target->GetActorLocation(), GetNestKey(Spine.Source)});
		}
	}
	const bool bIsFought = GetIsFought(Aims, M_Shooters);
	const FAim Aim = {Target.GetActorLocation(), Spine.Id};
	const FShooter* const WithoutAim = bIsFought ? FindWithoutAim(Aim, Aims, M_Shooters) : nullptr;
	if (WithoutAim != nullptr)
	{
		NoteTakers(Aim, Aims);
	}
	const bool bMustOffer = not bIsFought || WithoutAim != nullptr;
	if (bMustOffer != Target.GetIsOffered())
	{
		UE_LOG(LogPurpleDeathSpines, Log, TEXT("PD_SPINE free id=%d offered=%d for=%s t=%.1f"), Spine.Id, bMustOffer ? 1 : 0,
		       WithoutAim != nullptr ? *GetNameSafe(WithoutAim->Unit.Get()) : TEXT("-"), Growth.M_Time);
	}
	// One look later, as with the nest. Whoever it was brought back for stays on it.
	const bool bHidLastTime = not Target.GetIsOffered();
	Target.SetIsOffered(bMustOffer);
	if (bHidLastTime && not bMustOffer && Numbers.bAttackMovesLeaveNest)
	{
		TArray<AActor*> Others = FindWithAim(Aims, M_Shooters);
		const TArray<TWeakObjectPtr<AActor>>* const Takers = M_SpineTakers.Find(Spine.Id);
		Others.RemoveAll([Takers](const AActor* const Unit) { return Takers != nullptr && Takers->Contains(Unit); });
		HandBackAttackMoves(Growth, Target, Others);
	}
}

void FPurpleDeathSpineHost::NoteTakers(const FAim& Spine, const TConstArrayView<FAim> Aims)
{
	TArray<TWeakObjectPtr<AActor>>& Takers = M_SpineTakers.FindOrAdd(uint16(Spine.Key));
	for (const FShooter& Shooter : M_Shooters)
	{
		if (GetNeedsSpine(Shooter, Spine, Aims))
		{
			Takers.AddUnique(Shooter.Unit);
		}
	}
}

void FPurpleDeathSpineHost::HandBackAttackMoves(const UPurpleDeathGrowthSubsystem& Growth, const APurpleDeathTarget& Target,
                                                const TConstArrayView<AActor*> Units)
{
	for (AActor* const Unit : Units)
	{
		if (IsValid(Unit) && M_AttackMoves.HandBack(*Unit, Target, Growth.M_Time))
		{
			UE_LOG(LogPurpleDeathSpines, Log, TEXT("PD_SPINE %s hands back %s t=%.1f"),
			       *Target.GetName(), *Unit->GetName(), Growth.M_Time);
		}
	}
}

// ---- Where a root comes ----

float FPurpleDeathSpineHost::GetWidestGap(TArray<float> Angles)
{
	constexpr float FullTurn = 360.f;
	for (float& Angle : Angles)
	{
		Angle = FRotator::ClampAxis(Angle);
	}
	Angles.Sort();
	float Widest = 0.f;
	float Middle = 0.f;
	for (int32 Index = 0; Index < Angles.Num(); ++Index)
	{
		const float Next = Index + 1 < Angles.Num() ? Angles[Index + 1] : Angles[0] + FullTurn;
		const float Gap = Next - Angles[Index];
		if (Gap > Widest)
		{
			Widest = Gap;
			Middle = Angles[Index] + Gap * 0.5f;
		}
	}
	return FRotator::ClampAxis(Middle);
}

bool FPurpleDeathSpineHost::FindAttackSide(const UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathBody& Nest,
                                           float& OutAngle) const
{
	const float Within = Growth.GetBalance().Spines.AttackersWithinCm;
	FVector2D Sum = FVector2D::ZeroVector;
	int32 NumNear = 0;
	for (const FVictim& Victim : M_Victims)
	{
		if (Victim.Unit.IsValid() && GetIsNear(Victim, Nest.Location, Within))
		{
			Sum += FVector2D(Victim.Unit->GetActorLocation() - Nest.Location).GetSafeNormal();
			++NumNear;
		}
	}
	// Below this they stand all around it and no side is theirs.
	constexpr float LeastAgreement = 0.4f;
	if (NumNear == 0 || Sum.Size() < LeastAgreement * NumNear)
	{
		return false;
	}
	OutAngle = FMath::RadiansToDegrees(FMath::Atan2(Sum.Y, Sum.X));
	return true;
}

float FPurpleDeathSpineHost::GetRootAngle(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathBody& Body) const
{
	using namespace PurpleDeathSpineHost;
	TArray<float> Taken;
	for (const FPurpleDeathSpine& Spine : Growth.M_Spines.GetAll())
	{
		if (Spine.bIsRoot && Spine.Source == Body.Source && not Spine.GetIsDying())
		{
			Taken.Add((Spine.Location - Body.Location).Rotation().Yaw);
		}
	}
	const bool bIsOpening = M_Plans[Body.Source].NumRootsGrown < Growth.GetDifficulty().RootSpines;
	float Side = 0.f;
	if (not bIsOpening && FindAttackSide(Growth, Body, Side))
	{
		const bool bStandsElsewhere = Taken.ContainsByPredicate([Side](const float Angle)
		{
			return FMath::Abs(FMath::FindDeltaAngleDegrees(Side, Angle)) > ElsewhereDegrees;
		});
		// The first one faces them; then one stands where they have to look for it, and the others face them again.
		const float Middle = Taken.IsEmpty() || bStandsElsewhere ? Side : Side + 180.f;
		return Middle + Growth.M_Random.FRandRange(-AttackSideDegrees, AttackSideDegrees);
	}
	return Taken.IsEmpty() ? Growth.M_Random.FRandRange(0.f, 360.f)
		: GetWidestGap(MoveTemp(Taken)) + Growth.M_Random.FRandRange(-RootAimDegrees, RootAimDegrees);
}

void FPurpleDeathSpineHost::WithdrawOne(UPurpleDeathGrowthSubsystem& Growth, const uint8 Source)
{
	const FPurpleDeathSpine* const Free = Growth.M_Spines.GetAll().FindByPredicate([Source](const FPurpleDeathSpine& Spine)
	{
		return Spine.GetStands() && not Spine.GetIsDying() && not Spine.bIsRoot &&
			(Source == PurpleDeath::NoSource || Spine.Source == Source);
	});
	if (Free != nullptr)
	{
		Die(Growth, Free->Id, false);
	}
}

bool FPurpleDeathSpineHost::GetWillReplaceRoot(UPurpleDeathGrowthSubsystem& Growth, const uint8 Source) const
{
	const FPurpleDeathDifficulty& Difficulty = Growth.GetDifficulty();
	const int32 NumLeft = Difficulty.RootSpines + Difficulty.RootReturns - M_Plans[Source].NumRootsGrown;
	// Roots cut before this one come first.
	const int32 NumMissing = Difficulty.RootSpines - Growth.M_Spines.CountRoots(Source);
	return NumLeft > NumMissing;
}

int32 FPurpleDeathSpineHost::CountWaiting(const uint8 Source, const bool bOnlyRoots) const
{
	int32 Count = 0;
	for (const FRegrow& Regrow : M_Regrows)
	{
		Count += Regrow.Source == Source && (Regrow.bIsRoot || not bOnlyRoots) ? 1 : 0;
	}
	return Count;
}

bool FPurpleDeathSpineHost::TryLancet(UPurpleDeathGrowthSubsystem& Growth, const uint8 Source)
{
	using namespace PurpleDeathSpineHost;
	if (Growth.M_Spines.CountKind(EPurpleDeathSpineKind::Lancet) >= MaxLancets || M_Victims.IsEmpty())
	{
		return false;
	}
	const int32 First = Growth.M_Random.RandHelper(M_Victims.Num());
	for (int32 Step = 0; Step < M_Victims.Num(); ++Step)
	{
		const FVictim& Victim = M_Victims[(First + Step) % M_Victims.Num()];
		if (Victim.bIsVehicle || Victim.Source != Source || not GetIsAlive(Victim.Unit.Get()))
		{
			continue;
		}
		FVector Foot = Victim.Unit->GetActorLocation();
		const bool bIsTaken = Growth.M_Spines.GetAll().ContainsByPredicate([&Foot](const FPurpleDeathSpine& Other)
		{
			return not Other.GetIsDying() && FVector::DistSquared2D(Other.Location, Foot) < FMath::Square(LancetApartCm);
		});
		if (bIsTaken)
		{
			continue;
		}
		Foot.Z = Growth.M_Terrain.GetGroundAt(Foot);
		Grow(Growth, EPurpleDeathSpineKind::Lancet, Source, Foot, Growth.M_Random.FRandRange(0.f, 360.f), false);
		return true;
	}
	return false;
}

bool FPurpleDeathSpineHost::TryTusk(UPurpleDeathGrowthSubsystem& Growth, const uint8 Source)
{
	using namespace PurpleDeathSpineHost;
	if (Growth.M_Spines.CountKind(EPurpleDeathSpineKind::Tusk) >= MaxTusks || M_Victims.IsEmpty())
	{
		return false;
	}
	const float Time = Growth.M_Time;
	const float Pause = Growth.GetBalance().Spines.TuskPauseSeconds;
	const int32 First = Growth.M_Random.RandHelper(M_Victims.Num());
	for (int32 Step = 0; Step < M_Victims.Num(); ++Step)
	{
		const FVictim& Victim = M_Victims[(First + Step) % M_Victims.Num()];
		if (not Victim.bIsVehicle || Victim.Source != Source || not GetIsAlive(Victim.Unit.Get()) ||
			Time < M_LastTusk.FindRef(Victim.Unit, -Pause) + Pause)
		{
			continue;
		}
		GrowTusk(Growth, Victim, Source);
		return true;
	}
	for (auto It = M_LastTusk.CreateIterator(); It; ++It)
	{
		if (not It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
	return false;
}

void FPurpleDeathSpineHost::GrowTusk(UPurpleDeathGrowthSubsystem& Growth, const FVictim& Victim, const uint8 Source)
{
	using namespace PurpleDeathSpineHost;
	M_LastTusk.Add(Victim.Unit, Growth.M_Time);
	const FTransform Hull = Victim.Unit->GetActorTransform();
	const float Side = Growth.M_Random.FRand() < 0.5f ? -1.f : 1.f;
	const float Along = -Growth.M_Random.FRandRange(TuskLeastBack, TuskMostBack) * Victim.HalfSize.X;
	const FVector Across = Hull.GetUnitAxis(EAxis::Y).GetSafeNormal2D() * Side;
	FVector Foot = Hull.GetLocation() + Hull.GetUnitAxis(EAxis::X).GetSafeNormal2D() * Along +
		Across * Victim.HalfSize.Y * TuskAtHullEdge;
	Foot.Z = Growth.M_Terrain.GetGroundAt(Foot);
	// It leans towards its own +X: into the hull.
	Grow(Growth, EPurpleDeathSpineKind::Tusk, Source, Foot, (-Across).Rotation().Yaw, false, false,
	     FPurpleDeathTuskHull::Pack(Side > 0.f, Victim.HalfSize));
}

EPurpleDeathSpineKind FPurpleDeathSpineHost::ChooseStandingKind(UPurpleDeathGrowthSubsystem& Growth) const
{
	return GetIsUnlocked(Growth, EPurpleDeathSpineKind::Quill) && Growth.M_Random.FRand() < PurpleDeathSpineHost::QuillShare
		? EPurpleDeathSpineKind::Quill : EPurpleDeathSpineKind::Scythe;
}

bool FPurpleDeathSpineHost::TryRoot(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathBody& Body, const bool bIsQuick)
{
	FVector Foot = FVector::ZeroVector;
	float Angle = 0.f;
	const bool bIsInSight = bIsQuick && PurpleDeathSpineHost::GetMustRootsBeInSight(Growth.GetBalance().Spines) &&
		FindRootSpot(Growth, Body, true, Foot, Angle);
	// A wave is never lost for want of a good place.
	if (not bIsInSight && not FindRootSpot(Growth, Body, false, Foot, Angle))
	{
		return false;
	}
	if (bIsQuick)
	{
		UE_LOG(LogPurpleDeathSpines, Log, TEXT("PD_SPINE emergency %s place=(%.0f,%.0f) in_sight=%d t=%.1f"), *Body.Id.ToString(),
		       Foot.X, Foot.Y, bIsInSight ? 1 : 0, Growth.M_Time);
	}
	Grow(Growth, ChooseStandingKind(Growth), uint8(Body.Source), Foot, Angle, true, bIsQuick);
	return true;
}

bool FPurpleDeathSpineHost::FindRootSpot(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathBody& Body, const bool bInSight,
                                         FVector& OutFoot, float& OutAngle) const
{
	using namespace PurpleDeathSpineHost;
	const uint8 Source = uint8(Body.Source);
	const bool bIsOpening = Growth.M_Time < Body.OpenTime + RootStepSeconds;
	const float Nearest = RootNearCm + (bIsOpening ? RootStepCm * Growth.M_Spines.CountRoots(Source) : 0.f);
	const int32 NumTries = bInSight ? InSightRootTries : RootTries;
	for (int32 Try = 0; Try < NumTries; ++Try)
	{
		const float Angle = Try < AimedRootTries ? GetRootAngle(Growth, Body) : Growth.M_Random.FRandRange(0.f, 360.f);
		const FVector Way = FRotator(0.f, Angle, 0.f).Vector();
		const FVector2D Spot(Body.Location + Way * Growth.M_Random.FRandRange(FMath::Min(Nearest, RootFarCm), RootFarCm));
		if (not GetIsStandingSpot(Growth, Spot, Source, true))
		{
			continue;
		}
		const FVector Foot(Spot, Growth.M_Field.GetCell(Growth.M_Field.FindCell(Spot)).Height);
		const FVector Lift(0.f, 0.f, CordHeightCm);
		FHitResult Hit;
		const bool bIsCordFree = FMath::Abs(Foot.Z - Body.Location.Z) <= MostStepCm &&
			not GetIsWallBetween(Growth, Foot + Lift, Body.Location + Way * PurpleDeath::CollarCm + Lift, Hit);
		if (bIsCordFree && (not bInSight || GetIsInSight(Growth, Body, Foot)))
		{
			OutFoot = Foot;
			OutAngle = Angle;
			return true;
		}
	}
	return false;
}

bool FPurpleDeathSpineHost::GetIsNestBetween(const FVector& Gun, const FVector& Nest, const FVector& Foot, const float HalfWidthCm)
{
	const auto Flat = [](const FVector& Point) { return FVector(Point.X, Point.Y, 0.f); };
	return FMath::PointDistToSegment(Flat(Nest), Flat(Gun), Flat(Foot)) < HalfWidthCm;
}

bool FPurpleDeathSpineHost::GetIsInSight(const UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathBody& Body, const FVector& Foot) const
{
	using namespace PurpleDeathSpineHost;
	const float Within = Growth.GetBalance().Spines.AttackersWithinCm;
	const float NestHalfWidth = Body.Target.IsValid() ? Body.Target->GetHalfSize().X : 0.f;
	int32 NumNear = 0;
	int32 NumFree = 0;
	for (const FShooter& Shooter : M_Shooters)
	{
		if (FVector::DistSquared2D(Shooter.Place, Body.Location) > FMath::Square(Within))
		{
			continue;
		}
		++NumNear;
		// The nest first: it costs no trace.
		const bool bIsFree = not GetIsNestBetween(Shooter.Place, Body.Location, Foot, NestHalfWidth) &&
			GetIsWayFree(*Growth.GetWorld(), Shooter, Foot + FVector(0.f, 0.f, RootAimCm), nullptr);
		NumFree += bIsFree ? 1 : 0;
	}
	return NumFree * 2 >= NumNear;
}

bool FPurpleDeathSpineHost::TryStanding(UPurpleDeathGrowthSubsystem& Growth, const uint8 Source)
{
	for (const int32 Index : Growth.M_Census.GetCandidates(Source))
	{
		const FVector2D Spot = Growth.M_Field.GetCellCentre(Index);
		if (not GetIsStandingSpot(Growth, Spot, Source, false))
		{
			continue;
		}
		const FVector Foot(Spot, Growth.M_Field.GetCell(Index).Height);
		Grow(Growth, ChooseStandingKind(Growth), Source, Foot, Growth.M_Random.FRandRange(0.f, 360.f), false);
		return true;
	}
	return false;
}

bool FPurpleDeathSpineHost::GetIsStandingSpot(const UPurpleDeathGrowthSubsystem& Growth, const FVector2D& Spot,
                                              const uint8 Source, const bool bIsRoot) const
{
	using namespace PurpleDeathSpineHost;
	const FPurpleDeathField& Field = Growth.M_Field;
	const float Free = bIsRoot ? RootOpenGroundCm : OpenGroundCm;
	for (float X = -Free; X <= Free; X += PurpleDeath::CellCm)
	{
		for (float Y = -Free; Y <= Free; Y += PurpleDeath::CellCm)
		{
			const int32 Index = Field.FindCell(Spot + FVector2D(X, Y));
			if (Index == INDEX_NONE)
			{
				return false;
			}
			const FPurpleDeathCell& Cell = Field.GetCell(Index);
			const bool bIsOld = Cell.EarliestRegrow <= 0.f || Growth.M_Time > Cell.EarliestRegrow + AfterHoleSeconds;
			if (not FPurpleDeathField::GetIsCellCovered(Cell, Growth.M_Time) || Cell.bIsWithering || not bIsOld)
			{
				return false;
			}
		}
	}
	const int32 Middle = Field.FindCell(Spot);
	const bool bIsNearNest = Growth.M_Bodies.ContainsByPredicate([&Spot](const FPurpleDeathBody& Body)
	{
		return FVector2D::Distance(Spot, FVector2D(Body.Location)) < FromNestCm;
	});
	if (Field.GetCell(Middle).Source != Source || bIsNearNest)
	{
		return false;
	}
	const float Apart = bIsRoot ? RootApartCm : ApartCm;
	const bool bIsNearOther = Growth.M_Spines.GetAll().ContainsByPredicate([&Spot, Apart](const FPurpleDeathSpine& Other)
	{
		return Other.GetStands() && FVector2D::Distance(Spot, FVector2D(Other.Location)) < Apart;
	});
	return not bIsNearOther && not Growth.M_Boils.ContainsByPredicate([&Spot](const UPurpleDeathGrowthSubsystem::FBoil& Boil)
	{
		return Boil.Target.IsValid() &&
			FVector2D::Distance(Spot, FVector2D(Boil.Target->GetActorLocation())) < FromBoilCm;
	});
}

void FPurpleDeathSpineHost::Grow(UPurpleDeathGrowthSubsystem& Growth, const EPurpleDeathSpineKind Kind, const uint8 Source,
                                 const FVector& Location, const float Yaw, const bool bIsRoot, const bool bIsQuick,
                                 const uint8 TuskHull)
{
	if (Growth.M_Spines.GetAll().Num() >= FPurpleDeathSpineSet::MaxSpines)
	{
		return;
	}
	FPurpleDeathOp Op;
	Op.Type = EPurpleDeathOp::SpineGrow;
	Op.Location = Location;
	Op.Thorn.Id = M_NextId;
	Op.Thorn.Kind = Kind;
	Op.Thorn.bIsRoot = bIsRoot;
	Op.Thorn.bIsQuick = bIsQuick;
	Op.Thorn.Source = Source;
	// Drawn for a tusk as well, or every later choice of the match would be another one.
	const uint8 AnyVariant = uint8(Growth.M_Random.RandHelper(MAX_uint8));
	Op.Thorn.Variant = Kind == EPurpleDeathSpineKind::Tusk ? TuskHull : AnyVariant;
	Op.Thorn.Yaw = Yaw;
	M_NextId = M_NextId == MAX_uint16 ? 1 : M_NextId + 1;
	Growth.SendOp(Op);
	UE_LOG(LogPurpleDeathSpines, Log, TEXT("PD_SPINE grow %s id=%d root=%d nest=%s area=%.0f of %.0f standing=%d t=%.1f"),
	       PurpleDeathSpineHost::GetName(Kind), Op.Thorn.Id, bIsRoot ? 1 : 0, *Growth.FindBodyOfSource(Source).ToString(),
	       Growth.M_Census.GetSquareMetres(Source), Growth.GetCoveredSquareMetres(), Growth.M_Spines.CountStanding(),
	       Growth.M_Time);
}

#if RTS_WITH_MAP_TESTS
void FPurpleDeathSpineHost::SetVictimsForTest(const TArray<AActor*>& Units, const int32 OnlyAttacker)
{
	M_OnlyAttackerForTest = OnlyAttacker;
	M_VictimsForTest.Reset();
	for (AActor* const Unit : Units)
	{
		M_VictimsForTest.AddDefaulted_GetRef().Unit = Unit;
	}
}

void FPurpleDeathSpineHost::GrowForTest(UPurpleDeathGrowthSubsystem& Growth, const EPurpleDeathSpineKind Kind, const FVector& Place)
{
	const int32 Cell = Growth.M_Field.FindCell(FVector2D(Place));
	if (Cell == INDEX_NONE)
	{
		return;
	}
	CollectVictims(Growth);
	const uint8 Source = Growth.M_Field.GetCell(Cell).Source;
	const FVictim* const Tank = M_Victims.FindByPredicate([&Place](const FVictim& Victim)
	{
		return Victim.bIsVehicle && FVector::Dist2D(Victim.Unit->GetActorLocation(), Place) < Victim.HalfSize.X;
	});
	if (Kind == EPurpleDeathSpineKind::Tusk && Tank != nullptr)
	{
		GrowTusk(Growth, FVictim(*Tank), Source);
		return;
	}
	// The height of the cover as for a real one: a script names no height, and a search from 0 ends under a street that lies high.
	Grow(Growth, Kind, Source, FVector(Place.X, Place.Y, Growth.M_Field.GetCell(Cell).Height), 0.f, false);
}
#endif

// ---- What it does ----

void FPurpleDeathSpineHost::TickSpine(UPurpleDeathGrowthSubsystem& Growth, const uint16 Id)
{
	FPurpleDeathSpine* const Spine = Growth.M_Spines.Find(Id);
	if (Spine == nullptr || Spine->GetIsDying())
	{
		return;
	}
	if (Spine->GetStands())
	{
		TickStanding(Growth, Id);
		return;
	}
	if (not Spine->bHasStruck && Growth.M_Time >= Spine->StartTime + Spine->GetHitSeconds())
	{
		Spine->bHasStruck = true;
		// A copy: the row of a hit goes through the set.
		StrikeShort(Growth, FPurpleDeathSpine(*Spine));
	}
}

void FPurpleDeathSpineHost::TickStanding(UPurpleDeathGrowthSubsystem& Growth, const uint16 Id)
{
	using namespace PurpleDeathSpineHost;
	FPurpleDeathSpine& Spine = *Growth.M_Spines.Find(Id);
	const float Time = Growth.M_Time;
	const bool bIsScythe = Spine.Kind == EPurpleDeathSpineKind::Scythe;
	const float FirstHit = bIsScythe ? FPurpleDeathSpine::GetScytheHitSeconds(-ScytheHalfArcDegrees) : Spine.GetHitSeconds();
	if (Spine.AttackTime < PurpleDeath::Never && Spine.DealtAttack != Spine.AttackTime && Time >= Spine.AttackTime + FirstHit)
	{
		// A copy: a hit can change the set.
		const FPurpleDeathSpine Copy = Spine;
		if (not bIsScythe)
		{
			Spine.DealtAttack = Spine.AttackTime;
			ThrowNeedles(Copy);
			return;
		}
		const bool bIsThrough = SweepScythe(Growth, Copy);
		if (FPurpleDeathSpine* const After = bIsThrough ? Growth.M_Spines.Find(Id) : nullptr)
		{
			After->DealtAttack = Copy.AttackTime;
		}
		return;
	}
	if (not Spine.GetIsAtRest(Time))
	{
		return;
	}
	const int32 Cell = Growth.M_Field.FindCell(FVector2D(Spine.Location));
	if (Cell == INDEX_NONE || not FPurpleDeathField::GetIsCellCovered(Growth.M_Field.GetCell(Cell), Time) ||
		Growth.M_Field.GetCell(Cell).bIsWithering)
	{
		Die(Growth, Id, false);
		return;
	}
	// The idle clip passes its first pose every whole second; only there an attack can begin.
	const float NextPose = Spine.RestTime + FMath::CeilToFloat(Time - Spine.RestTime);
	if (NextPose - Time > AttackLeadSeconds || Spine.NextLook >= NextPose || GetIsInGrace(Growth, Spine.Source))
	{
		return;
	}
	Spine.NextLook = NextPose;
	if (Spine.GetMayAttack(NextPose, PurpleDeathSpineHost::GetCooldown(Growth.GetBalance().Spines, Spine.Kind)))
	{
		TryAttack(Growth, FPurpleDeathSpine(Spine), NextPose);
	}
}

float FPurpleDeathSpineHost::GetScytheReachCm(const FPurpleDeathSpineNumbers& Numbers, const bool bIsRoot)
{
	return bIsRoot ? Numbers.RootScytheReachCm : Numbers.ScytheReachCm;
}

const FPurpleDeathSpineHost::FVictim* FPurpleDeathSpineHost::FindVictim(const UPurpleDeathGrowthSubsystem& Growth,
                                                                        const FPurpleDeathSpine& Spine) const
{
	using namespace PurpleDeathSpineHost;
	const float Range = Spine.Kind == EPurpleDeathSpineKind::Scythe ? GetScytheReachCm(Growth.GetBalance().Spines, Spine.bIsRoot)
		: QuillRangeCm;
	const FVector Eye = Spine.Location + FVector(0.f, 0.f, EyeHeightCm);
	TArray<TPair<float, const FVictim*>, TInlineAllocator<32>> InRange;
	for (const FVictim& Victim : M_Victims)
	{
		AActor* const Unit = Victim.Unit.Get();
		if (not GetIsAlive(Unit) || FMath::Abs(Unit->GetActorLocation().Z - Spine.Location.Z) > TouchHeightCm)
		{
			continue;
		}
		const float Distance = FVector::Dist2D(Unit->GetActorLocation(), Spine.Location) - Victim.HalfSize.Y;
		if (Distance < Range)
		{
			InRange.Add({Distance, &Victim});
		}
	}
	InRange.Sort([](const auto& A, const auto& B) { return A.Key < B.Key; });
	// The nearest few only: every one costs a trace.
	constexpr int32 MostTraces = 4;
	for (int32 Index = 0; Index < FMath::Min(InRange.Num(), MostTraces); ++Index)
	{
		if (not GetIsWallBefore(Growth, Eye, *InRange[Index].Value))
		{
			return InRange[Index].Value;
		}
	}
	if (not InRange.IsEmpty())
	{
		UE_LOG(LogPurpleDeathSpines, Verbose, TEXT("PD_SPINE blocked %s id=%d in_range=%d t=%.1f"), GetName(Spine.Kind), Spine.Id,
		       InRange.Num(), Growth.M_Time);
	}
	return nullptr;
}

void FPurpleDeathSpineHost::TryAttack(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathSpine& Spine,
                                      const float AttackTime)
{
#if RTS_WITH_MAP_TESTS
	if (M_OnlyAttackerForTest != INDEX_NONE && M_OnlyAttackerForTest != int32(Spine.Id))
	{
		return;
	}
#endif
	const FVictim* const Victim = FindVictim(Growth, Spine);
	if (Victim == nullptr)
	{
		return;
	}
	FPurpleDeathOp Op;
	Op.Type = EPurpleDeathOp::SpineAttack;
	Op.Thorn.Id = Spine.Id;
	Op.Thorn.AttackTime = AttackTime;
	Op.Thorn.Yaw = (Victim->Unit->GetActorLocation() - Spine.Location).Rotation().Yaw;
	if (Spine.Kind == EPurpleDeathSpineKind::Quill)
	{
		AimNeedles(Growth, Spine, Op.Thorn);
	}
	UE_LOG(LogPurpleDeathSpines, Log, TEXT("PD_SPINE attack %s id=%d %s at %.0f cm t=%.2f"),
	       PurpleDeathSpineHost::GetName(Spine.Kind), Spine.Id, *Victim->Unit->GetClass()->GetName(),
	       FVector::Dist2D(Victim->Unit->GetActorLocation(), Spine.Location), AttackTime);
	Growth.SendOp(Op);
}

int32 FPurpleDeathSpineHost::FindOnLane(const FPurpleDeathSpine& Spine, const float Yaw, const float Reach,
                                        float& OutReach) const
{
	using namespace PurpleDeathSpineHost;
	const FVector Way = FRotator(0.f, Yaw, 0.f).Vector();
	int32 Nearest = INDEX_NONE;
	OutReach = Reach;
	for (int32 Index = 0; Index < M_Victims.Num(); ++Index)
	{
		AActor* const Unit = M_Victims[Index].Unit.Get();
		if (not GetIsAlive(Unit))
		{
			continue;
		}
		const FVector Offset = Unit->GetActorLocation() - Spine.Location;
		const float Along = Offset | Way;
		const float Beside = FMath::Abs(Offset.X * Way.Y - Offset.Y * Way.X);
		const bool bIsInLane = Along > 0.f && Beside < NeedleHalfWidthCm + M_Victims[Index].HalfSize.Y &&
			FMath::Abs(Offset.Z) < TouchHeightCm;
		// One that stands where the needle comes down is still hit by it.
		if (bIsInLane && Along < OutReach + NeedleHalfWidthCm)
		{
			OutReach = FMath::Min(Along, OutReach);
			Nearest = Index;
		}
	}
	return Nearest;
}

void FPurpleDeathSpineHost::AimNeedles(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathSpine& Spine,
                                       FPurpleDeathSpineRow& Row) const
{
	using namespace PurpleDeathSpineHost;
	FPurpleDeathSpine Aimed = Spine;
	Aimed.AttackYaw = Row.Yaw;
	for (int32 Needle = 0; Needle < FPurpleDeathSpine::NumNeedles; ++Needle)
	{
		constexpr float LeastReachShare = 0.6f;
		const float Yaw = Aimed.GetNeedleYaw(Needle);
		const float Furthest = QuillRangeCm * Growth.M_Random.FRandRange(LeastReachShare, 1.f);
		float Reach = Furthest;
		const int32 Struck = FindOnLane(Aimed, Yaw, QuillRangeCm, Reach);
		Reach = Struck != INDEX_NONE ? Reach : Furthest;
		FVector End = Aimed.Location + FRotator(0.f, Yaw, 0.f).Vector() * Reach;
		const int32 Cell = Growth.M_Field.FindCell(FVector2D(End));
		const bool bIsKnown = Cell != INDEX_NONE && Growth.M_Field.GetCell(Cell).Terrain == FPurpleDeathField::TerrainOpen;
		End.Z = Struck != INDEX_NONE ? M_Victims[Struck].Unit->GetActorLocation().Z
			: bIsKnown ? Growth.M_Field.GetCell(Cell).Height : Spine.Location.Z;
		// It comes down on the street under its victim, but only a wall before the body may stop it, not the street itself.
		const FVector Seen(End.X, End.Y, Struck != INDEX_NONE ? GetAimPoint(Growth, *M_Victims[Struck].Unit).Z : End.Z);
		FHitResult Hit;
		if (GetIsWallBetween(Growth, Aimed.GetNeedleStart(), Seen, Hit))
		{
			End = Hit.ImpactPoint;
		}
		Row.Needles.Add({float(FVector::Dist2D(End, Spine.Location)), float(End.Z - Spine.Location.Z)});
	}
}

void FPurpleDeathSpineHost::StrikeShort(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathSpine& Spine)
{
	using namespace PurpleDeathSpineHost;
	const FPurpleDeathSpineNumbers& Numbers = Growth.GetBalance().Spines;
	const bool bIsTusk = Spine.Kind == EPurpleDeathSpineKind::Tusk;
	bool bHitAny = false;
	for (const FVictim& Victim : M_Victims)
	{
		AActor* const Unit = Victim.Unit.Get();
		if (Victim.bIsVehicle != bIsTusk || not GetIsAlive(Unit))
		{
			continue;
		}
		const FVector Offset = Spine.Location - Unit->GetActorLocation();
		if (FMath::Abs(Offset.Z) > TouchHeightCm)
		{
			continue;
		}
		const FVector Local = FRotator(0.f, Unit->GetActorRotation().Yaw, 0.f).UnrotateVector(Offset);
		const float Outside = FVector2D(FMath::Max(FMath::Abs(Local.X) - Victim.HalfSize.X, 0.0),
		                                FMath::Max(FMath::Abs(Local.Y) - Victim.HalfSize.Y, 0.0)).Size();
		if (Outside > (bIsTusk ? TuskHurtCm : LancetHurtCm))
		{
			continue;
		}
		if (bIsTusk)
		{
			Jolt(Victim, Spine.Location);
		}
		bHitAny |= Hurt(Growth, Spine, Victim, bIsTusk ? Numbers.TuskDamage : Numbers.LancetDamage);
	}
	if (bHitAny)
	{
		FPurpleDeathOp Op;
		Op.Type = EPurpleDeathOp::SpineHit;
		Op.Thorn.Id = Spine.Id;
		Growth.SendOp(Op);
	}
}

bool FPurpleDeathSpineHost::GetIsUnderBlade(const UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathSpine& Spine,
                                            const FVictim& Victim) const
{
	using namespace PurpleDeathSpineHost;
	const FVector Offset = Victim.Unit->GetActorLocation() - Spine.Location;
	const float Distance = Offset.Size2D();
	const float ReachCm = GetScytheReachCm(Growth.GetBalance().Spines, Spine.bIsRoot);
	return Distance < ReachCm + Victim.HalfSize.Y && Distance > ScytheInnerCm * Spine.GetSize() && FMath::Abs(Offset.Z) < TouchHeightCm;
}

bool FPurpleDeathSpineHost::SweepScythe(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathSpine& Spine)
{
	using namespace PurpleDeathSpineHost;
	const FPurpleDeathSpineNumbers& Numbers = Growth.GetBalance().Spines;
	const FVector Eye = Spine.Location + FVector(0.f, 0.f, EyeHeightCm);
	const float Since = Growth.M_Time - Spine.AttackTime;
	FSweep& Sweep = M_Sweeps.FindOrAdd(Spine.Id);
	TArray<FVictim, TInlineAllocator<8>> Struck;
	for (const FVictim& Victim : M_Victims)
	{
		AActor* const Unit = Victim.Unit.Get();
		if (not GetIsAlive(Unit) || Sweep.Struck.Contains(Unit) || not GetIsUnderBlade(Growth, Spine, Victim))
		{
			continue;
		}
		const float Beside = FMath::FindDeltaAngleDegrees(Spine.AttackYaw, float((Unit->GetActorLocation() - Spine.Location).Rotation().Yaw));
		const float Passes = FPurpleDeathSpine::GetScytheHitSeconds(Beside);
		const bool bHasPassed = Since >= Passes && Passes > Sweep.Done - SweepSlack;
		if (bHasPassed && FMath::Abs(Beside) <= ScytheHalfArcDegrees && not GetIsWallBefore(Growth, Eye, Victim))
		{
			Struck.Add(Victim);
			Sweep.Struck.Add(Unit);
		}
	}
	Sweep.Done = Since;
	// After this a death can change the lists above.
	for (const FVictim& Victim : Struck)
	{
		const AActor* const Unit = Victim.Unit.Get();
		const bool bCanFall = IsValid(Unit) && not Victim.bIsVehicle;
		const FVector Push = bCanFall ? FPurpleDeathSpine::GetScythePush(Unit->GetActorLocation() - Spine.Location) : FVector::ZeroVector;
		(void)Hurt(Growth, Spine, Victim, Victim.bIsVehicle ? Numbers.ScytheVehicleDamage : Numbers.ScytheInfantryDamage, Push);
	}
	if (GetDoesScytheThrow(Numbers))
	{
		ThrowDown(Spine, Struck);
	}
	const bool bIsThrough = Since >= SweepEnd;
	if (bIsThrough)
	{
		M_Sweeps.Remove(Spine.Id);
	}
	return bIsThrough;
}

void FPurpleDeathSpineHost::ThrowDown(const FPurpleDeathSpine& Scythe, const TConstArrayView<FVictim> Struck)
{
	using namespace PurpleDeathSpineHost;
	// They fall away from a point, so it lies on the side the blade comes from.
	constexpr float BehindCm = 100.f;
	for (const FVictim& Victim : Struck)
	{
		ASquadUnit* const Soldier = Cast<ASquadUnit>(Victim.Unit.Get());
		if (not GetIsAlive(Soldier) || not Soldier->GetHasSquadController() || not FInfantryKnockdown::GetIsSoldierInTheOpen(*Soldier))
		{
			continue;
		}
		ASquadController* const Squad = Soldier->GetSquadControllerChecked();
		const FVector From = Soldier->GetActorLocation() - FPurpleDeathSpine::GetScythePush(Soldier->GetActorLocation() - Scythe.Location) * BehindCm;
		FSweep& Sweep = M_Sweeps.FindOrAdd(Scythe.Id);
		if (Sweep.Thrown.Contains(Squad))
		{
			if (UBehSquadKnockedDown* const Down = FindKnockedDown(*Squad))
			{
				Down->KnockDownSoldier(Soldier, From);
			}
			continue;
		}
		if (UBehSquadSuppressed::GetIsSquadSuppressed(*Squad))
		{
			continue;
		}
		TMap<ASquadController*, TArray<ASquadUnit*>> First;
		First.FindOrAdd(Squad).Add(Soldier);
		(void)FInfantryKnockdown::KnockDownSquads(First, From);
		if (FindKnockedDown(*Squad) == nullptr)
		{
			continue;
		}
		Sweep.Thrown.Add(Squad);
		UE_LOG(LogPurpleDeathSpines, Log, TEXT("PD_SPINE throws scythe id=%d %s"), Scythe.Id, *Squad->GetName());
	}
}

void FPurpleDeathSpineHost::ThrowNeedles(const FPurpleDeathSpine& Spine)
{
	for (int32 Needle = 0; Needle < Spine.Needles.Num(); ++Needle)
	{
		float Reach = 0.f;
		const int32 Struck = FindOnLane(Spine, Spine.GetNeedleYaw(Needle), Spine.Needles[Needle].ReachCm, Reach);
		if (Struck != INDEX_NONE)
		{
			M_Needles.Add({Spine.AttackTime + Spine.GetNeedleHitSeconds(Needle), Spine.Id, M_Victims[Struck]});
		}
	}
}

void FPurpleDeathSpineHost::LandNeedles(UPurpleDeathGrowthSubsystem& Growth)
{
	const FPurpleDeathSpineNumbers& Numbers = Growth.GetBalance().Spines;
	TArray<FFlyingNeedle, TInlineAllocator<FPurpleDeathSpine::NumNeedles>> Landed;
	for (int32 Index = M_Needles.Num() - 1; Index >= 0; --Index)
	{
		if (Growth.M_Time >= M_Needles[Index].HitTime)
		{
			Landed.Add(M_Needles[Index]);
			M_Needles.RemoveAtSwap(Index);
		}
	}
	for (const FFlyingNeedle& Needle : Landed)
	{
		// The quill may be dead or gone by now; what it threw still flies.
		FPurpleDeathSpine Quill;
		Quill.Id = Needle.Id;
		Quill.Kind = EPurpleDeathSpineKind::Quill;
		(void)Hurt(Growth, Quill, Needle.Victim, Needle.Victim.bIsVehicle ? Numbers.NeedleVehicleDamage : Numbers.NeedleInfantryDamage);
	}
}

bool FPurpleDeathSpineHost::Hurt(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathSpine& Spine,
                                 const FVictim& Victim, const float Damage, const FVector& Push)
{
	AActor* const Unit = Victim.Unit.Get();
	if (not PurpleDeathSpineHost::GetIsAlive(Unit) || FPurpleDeathDevour::GetIsTaken(*Unit))
	{
		return false;
	}
	const UHealthComponent* const Health = Unit->FindComponentByClass<UHealthComponent>();
	const float Before = IsValid(Health) ? Health->GetCurrentHealth() : 0.f;
	const float Most = IsValid(Health) ? Health->GetMaxHealth() : 0.f;
	const FString Class = Unit->GetClass()->GetName();
	// A vehicle that the cover nearly has in its grip is swallowed soon and not left behind as an ordinary wreck.
	const float Limited = FPurpleDeathDevour::LimitSpineDamage(*Unit, Damage * Growth.GetDifficulty().SpineDamageMlt);
	if (Limited > 0.f)
	{
		FRTSPushDamageEvent Blow;
		Blow.DamageTypeClass = FRTSWeaponHelpers::GetDamageTypeClass(ERTSDamageType::Kinetic);
		Blow.Direction = Push;
		const FDamageEvent Plain = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic);
		const FDamageEvent& Hit = Push.IsNearlyZero() ? Plain : static_cast<const FDamageEvent&>(Blow);
		(void)Unit->TakeDamage(Limited, Hit, nullptr, nullptr);
	}
	const bool bDied = not PurpleDeathSpineHost::GetIsAlive(Victim.Unit.Get());
	const float After = bDied || not IsValid(Health) ? 0.f : Health->GetCurrentHealth();
	++M_NumHits[int32(Spine.Kind)];
	if (bDied && not Victim.bIsVehicle)
	{
		Growth.M_UnitDamage.NoteInfantryLost(Victim.Player);
	}
	UE_LOG(LogPurpleDeathSpines, Log, TEXT("PD_SPINE hit %s id=%d %s player=%d lost=%.1f left=%.1f of %.0f t=%.1f"),
	       PurpleDeathSpineHost::GetName(Spine.Kind), Spine.Id, *Class, Victim.Player, Before - After, After, Most,
	       Growth.M_Time);
	return true;
}

void FPurpleDeathSpineHost::Jolt(const FVictim& Victim, const FVector& From) const
{
	const ATankMaster* const Vehicle = Cast<ATankMaster>(Victim.Unit.Get());
	USkeletalMeshComponent* const Mesh = IsValid(Vehicle) ? Vehicle->GetTankMesh() : nullptr;
	if (not IsValid(Mesh) || not Mesh->IsSimulatingPhysics())
	{
		return;
	}
	const FVector Push = FVector::UpVector + (Mesh->GetComponentLocation() - From).GetSafeNormal2D() * 0.4f;
	Mesh->AddImpulseAtLocation(Push * PurpleDeathSpineHost::JoltCmPerSecond * Mesh->GetMass(), From);
}

bool FPurpleDeathSpineHost::GetIsWallBetween(const UPurpleDeathGrowthSubsystem& Growth, const FVector& From, const FVector& To,
                                             FHitResult& OutHit)
{
	return Growth.GetWorld()->LineTraceSingleByObjectType(OutHit, From, To, FCollisionObjectQueryParams(ECC_WorldStatic),
	                                                      Growth.M_Terrain.GetQueryParams());
}

bool FPurpleDeathSpineHost::GetIsWallBefore(const UPurpleDeathGrowthSubsystem& Growth, const FVector& From, const FVictim& Victim) const
{
	const FVector Body = PurpleDeathSpineHost::GetAimPoint(Growth, *Victim.Unit);
	FHitResult Hit;
	const bool bIsWall = GetIsWallBetween(Growth, From, Body, Hit);
	if (bIsWall)
	{
		UE_LOG(LogPurpleDeathSpines, Verbose, TEXT("PD_SPINE wall %s %s before %s, %.0f cm above the street, %.0f of %.0f cm away"),
		       *GetNameSafe(Hit.GetActor()), *GetNameSafe(Hit.GetComponent()), *Victim.Unit->GetClass()->GetName(),
		       Hit.ImpactPoint.Z - From.Z + PurpleDeathSpineHost::EyeHeightCm, Hit.Distance, FVector::Dist(From, Body));
	}
	return bIsWall;
}

// ---- Targets and health ----

void FPurpleDeathSpineHost::Die(UPurpleDeathGrowthSubsystem& Growth, const uint16 Id, const bool bWasShot)
{
	const FPurpleDeathSpine* const Spine = Growth.M_Spines.Find(Id);
	if (Spine == nullptr || Spine->GetIsDying())
	{
		return;
	}
	const FPurpleDeathSpineNumbers& Numbers = Growth.GetBalance().Spines;
	const float RootSeconds = Growth.GetDifficulty().GetRootReturnSeconds(CountAttackers(Growth, Spine->Source), Numbers.RootReturnSeconds);
	const float Seconds = Spine->bIsRoot ? RootSeconds : Numbers.RegrowSeconds;
	M_Regrows.Add({Growth.M_Time + Seconds, Spine->Source, Spine->bIsRoot});
	UE_LOG(LogPurpleDeathSpines, Log, TEXT("PD_SPINE die %s id=%d root=%d shot=%d t=%.1f"),
	       PurpleDeathSpineHost::GetName(Spine->Kind), Id, Spine->bIsRoot ? 1 : 0, bWasShot ? 1 : 0, Growth.M_Time);
	FPurpleDeathOp Op;
	Op.Type = EPurpleDeathOp::SpineDie;
	Op.Thorn.Id = Id;
	Op.Thorn.bWasShot = bWasShot;
	Op.Thorn.bComesBack = Spine->bIsRoot && GetWillReplaceRoot(Growth, Spine->Source);
	Growth.SendOp(Op);
}

void FPurpleDeathSpineHost::OnTargetDied(UPurpleDeathGrowthSubsystem& Growth, const uint16 Id)
{
	// The target destroys itself after this call.
	M_Targets.Remove(Id);
	Die(Growth, Id, true);
	TickNestHealth(Growth);
}

APurpleDeathTarget* FPurpleDeathSpineHost::FindTarget(const uint16 Id) const
{
	const TWeakObjectPtr<APurpleDeathTarget>* const Target = M_Targets.Find(Id);
	return Target != nullptr ? Target->Get() : nullptr;
}

void FPurpleDeathSpineHost::RemoveTargets(UPurpleDeathGrowthSubsystem& Growth)
{
	OfferAll(Growth);
	for (const TPair<uint16, TWeakObjectPtr<APurpleDeathTarget>>& Entry : M_Targets)
	{
		if (APurpleDeathTarget* const Target = Entry.Value.Get())
		{
			Target->OnUnitDies.RemoveAll(&Growth);
			Target->Destroy();
		}
	}
	M_Targets.Reset();
}

void FPurpleDeathSpineHost::TickTargets(UPurpleDeathGrowthSubsystem& Growth)
{
	for (auto It = M_Targets.CreateIterator(); It; ++It)
	{
		FPurpleDeathSpine* const Spine = Growth.M_Spines.Find(It.Key());
		APurpleDeathTarget* const Target = It.Value().Get();
		if (Spine != nullptr && not Spine->GetIsDying())
		{
			const bool bWasBurned = IsValid(Target) && Target->TakeFlameNote();
			Spine->BurnUntil = bWasBurned ? Growth.M_Time + Growth.GetBalance().Spines.SpineBurnSeconds : Spine->BurnUntil;
			continue;
		}
		It.RemoveCurrent();
		if (IsValid(Target))
		{
			Target->OnUnitDies.RemoveAll(&Growth);
			Target->Destroy();
		}
	}
	for (const FPurpleDeathSpine& Spine : Growth.M_Spines.GetAll())
	{
		if (GetNeedsTarget(Growth, Spine))
		{
			// One in a frame: each costs up to 3 ms, and spines often rise together.
			MakeTarget(Growth, Spine);
			return;
		}
	}
}

bool FPurpleDeathSpineHost::GetNeedsTarget(const UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathSpine& Spine) const
{
	return Spine.GetStands() && not Spine.GetIsDying() && not M_Targets.Contains(Spine.Id) &&
		Growth.M_Time >= Spine.StartTime + PurpleDeathSpineTimes::StandBulge;
}

void FPurpleDeathSpineHost::MakeTarget(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathSpine& Spine)
{
	Growth.ChooseGrowthOwner();
	const EPurpleDeathTargetKind Scythe = Spine.bIsRoot ? EPurpleDeathTargetKind::RootScythe : EPurpleDeathTargetKind::Scythe;
	const EPurpleDeathTargetKind Kind = Spine.Kind == EPurpleDeathSpineKind::Scythe ? Scythe : EPurpleDeathTargetKind::Quill;
	APurpleDeathTarget* const Target = Growth.SpawnTarget(Kind, Spine.Location, Growth.GetDifficulty().SpineHits, 1.f);
	// Also when none came: it is not tried again every tick.
	M_Targets.Add(Spine.Id, Target);
	if (Target == nullptr)
	{
		return;
	}
	if (Spine.bIsRoot)
	{
		Target->SetHealth(Growth.GetDifficulty().RootHealth, 1.f);
	}
	Target->SetFlameDamageMultiplier(Growth.GetBalance().Spines.SpineFlameMlt);
	Target->OnUnitDies.AddUObject(&Growth, &UPurpleDeathGrowthSubsystem::OnSpineTargetDied, Spine.Id);
	// Before anybody searches: until the next look a new scythe would be found by all.
	OfferFreeSpines(Growth);
}

void FPurpleDeathSpineHost::TickNestHealth(UPurpleDeathGrowthSubsystem& Growth)
{
	const FPurpleDeathSpineNumbers& Numbers = Growth.GetBalance().Spines;
	const float Share = Numbers.RootHealthShare;
	for (FPurpleDeathBody& Body : Growth.M_Bodies)
	{
		if (Body.Kind != EPurpleDeathBodyKind::Nest || not Body.GetIsAlive() || not Body.Target.IsValid())
		{
			continue;
		}
		int32 NumJoined = 0;
		for (const FPurpleDeathSpine& Spine : Growth.M_Spines.GetAll())
		{
			NumJoined += Spine.bIsRoot && Spine.Source == Body.Source && not Spine.GetIsDying() &&
				Growth.M_Time >= Spine.GetJoinTime() ? 1 : 0;
		}
		if (NumJoined == Body.NumRootsJoined)
		{
			continue;
		}
		const float Before = Body.Target->GetHealth();
		const float Changed = Before + (NumJoined - Body.NumRootsJoined) * Share * Body.OwnHealth;
		// Losing a root never kills: a little stays, or what there was if that was less.
		const float Least = FMath::Min(Before, Body.OwnHealth * PurpleDeathSpineHost::LeastShare);
		const float Most = Body.OwnHealth * (1.f + Share * NumJoined);
		Body.NumRootsJoined = NumJoined;
		Body.Target->SetHealthPoints(Most, FMath::Clamp(Changed, Least, Most));
		const float DamageTaken = 1.f - FMath::Min(Numbers.RootShield * NumJoined, Numbers.MostRootShield);
		Body.Target->SetDamageTaken(DamageTaken);
		UE_LOG(LogPurpleDeathSpines, Log, TEXT("PD_SPINE nest_health %s roots=%d health=%.0f of %.0f own=%.0f takes=%.2f t=%.1f"),
		       *Body.Id.ToString(), NumJoined, Body.Target->GetHealth(), Body.Target->GetMaxHealth(), Body.OwnHealth,
		       DamageTaken, Growth.M_Time);
	}
}
