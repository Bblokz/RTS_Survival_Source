// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "PurpleDeathPartTimer.h"
#include "PurpleDeathGrowthSettings.h"
#include "PurpleDeathGrowthSubsystem.h"
#include "PurpleDeathOrganism.h"
#include "PurpleDeathTarget.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "Tests/PurpleDeathFlameHook.h"

DEFINE_LOG_CATEGORY_STATIC(LogPurpleDeathHost, Log, All);

// The host's half of UPurpleDeathGrowthSubsystem: what the mission asks for, targets, boils, holes and unit damage.
namespace PurpleDeathGrowthHost
{
	constexpr int32 OwnSeat = 4;
	constexpr float ClockRowSeconds = 10.f;
	constexpr float CutRowSeconds = 0.3f;
	constexpr int32 MaxPendingCuts = 200;
	constexpr float SameHoleCm = 100.f;

	constexpr float BoilCheckSeconds = 2.f;
	constexpr float FirstBoilSeconds = 8.f;
	constexpr float BoilMinFromSourceCm = 1500.f;
	constexpr float BoilApartCm = 1600.f;
	constexpr int32 BoilTries = 24;

	// A 75 mm shell tears 3 m, a 150 mm 6 m.
	constexpr float SmallestCalibreMm = 15.f;
	constexpr float HoleCmPerCalibreMm = 4.f;
	constexpr float SmallestHoleCm = 150.f;
	constexpr float LargestHoleCm = 1000.f;
	// 125 kg of TNT, a 250 kg bomb, tears 10 m; the radius grows with the cube root.
	constexpr float BombReferenceGrams = 125000.f;
	constexpr float BombReferenceCm = 1000.f;
	constexpr float SmallestBombHoleCm = 400.f;
	constexpr float LargestBombHoleCm = 2000.f;
	constexpr float FlameHoleCm = 250.f;
	constexpr float FlameStepCm = 350.f;
	// Higher above the cover than this an explosion does not reach it.
	constexpr float HoleHeightCm = 600.f;

	const TCHAR* const NestPrefix = TEXT("Nest_");
	const TCHAR* const ArteryPrefix = TEXT("Artery_");

	float GetBodyRadius(const EPurpleDeathBodyKind Kind)
	{
		constexpr float NestRadius = 430.f;
		constexpr float WeakSpotRadius = 170.f;
		constexpr float HeartRadius = 800.f;
		return Kind == EPurpleDeathBodyKind::Nest ? NestRadius
			: Kind == EPurpleDeathBodyKind::Heart ? HeartRadius : WeakSpotRadius;
	}
}

// ---- Calls of the mission ----

bool UPurpleDeathGrowthSubsystem::GetCanOpen(const FName Id) const
{
	const FPurpleDeathBody* const Body = FindBody(Id);
	return not Id.IsNone() && GetIsHost() && (Body == nullptr || Body->OpenTime >= PurpleDeath::Never);
}

void UPurpleDeathGrowthSubsystem::WarnNest(const FName Id, const FVector& Location, const float Seconds)
{
	if (not GetCanOpen(Id))
	{
		return;
	}
#if RTS_WITH_MAP_TESTS
	// A played match can try the danger before its mission asks for it.
	if (FParse::Param(FCommandLine::Get(), TEXT("PurpleDeathDanger")))
	{
		SetDangerous(true);
	}
#endif
	PrepareWorld();
	FPurpleDeathOp Op;
	Op.Type = EPurpleDeathOp::Warn;
	Op.Id = Id;
	Op.Location = FVector(Location.X, Location.Y, M_Terrain.GetStreetLevel(Location));
	Op.Seconds = Seconds;
	SendOp(Op);
}

bool UPurpleDeathGrowthSubsystem::OpenNest(const FName Id, const FVector& Location, const float ReachCm,
                                           const float FrontCmPerSecond)
{
	if (not GetCanOpen(Id) || ReachCm <= 0.f || FrontCmPerSecond <= 0.f)
	{
		return false;
	}
	PrepareWorld();
	FPurpleDeathOp Op;
	Op.Type = EPurpleDeathOp::OpenNest;
	Op.Id = Id;
	Op.Location = FVector(Location.X, Location.Y, M_Terrain.GetStreetLevel(Location));
	Op.ReachCm = ReachCm;
	Op.SpeedCmPerSecond = FrontCmPerSecond;
	SendOp(Op);
	SpawnBodyTarget(*FindBodyMutable(Id));
	return true;
}

bool UPurpleDeathGrowthSubsystem::OpenArtery(const FName Id, const TArray<FVector>& Spine, const FVector& WeakSpot)
{
	if (not GetCanOpen(Id) || Spine.Num() < 2)
	{
		return false;
	}
	PrepareWorld();
	FVector Nearest = Spine[0];
	for (int32 Point = 1; Point < Spine.Num(); ++Point)
	{
		const FVector OnSpine = FMath::ClosestPointOnSegment(WeakSpot, Spine[Point - 1], Spine[Point]);
		Nearest = FVector::DistSquared2D(OnSpine, WeakSpot) < FVector::DistSquared2D(Nearest, WeakSpot) ? OnSpine : Nearest;
	}
	Nearest.Z = M_Terrain.GetGroundAt(Nearest);
	FPurpleDeathOp Op;
	Op.Type = EPurpleDeathOp::OpenArtery;
	Op.Id = Id;
	Op.Location = Nearest;
	Op.Spine = Spine;
	SendOp(Op);
	SpawnBodyTarget(*FindBodyMutable(Id));
	return true;
}

bool UPurpleDeathGrowthSubsystem::OpenHeart(const FName Id, const FVector& Location, const float ReachCm,
                                            const float SurgeStepCm, const float SurgeCapCm, const float SurgeSeconds)
{
	if (not GetCanOpen(Id) || ReachCm <= 0.f)
	{
		return false;
	}
	PrepareWorld();
	FPurpleDeathOp Op;
	Op.Type = EPurpleDeathOp::OpenHeart;
	Op.Id = Id;
	Op.Location = FVector(Location.X, Location.Y, M_Terrain.GetGroundAt(Location));
	Op.ReachCm = ReachCm;
	Op.SpeedCmPerSecond = M_Balance.Cover.HeartFrontCmPerSecond;
	Op.SurgeStepCm = SurgeStepCm;
	Op.SurgeCapCm = SurgeCapCm;
	Op.Seconds = SurgeSeconds;
	SendOp(Op);
	return true;
}

void UPurpleDeathGrowthSubsystem::SetHeartVulnerable(const FName Id, const bool bVulnerable)
{
	FPurpleDeathBody* const Body = FindBodyMutable(Id);
	const bool bIsHeart = Body != nullptr && Body->GetIsAlive() && Body->Kind == EPurpleDeathBodyKind::Heart;
	if (not GetIsHost() || not bIsHeart || Body->bIsVulnerable == bVulnerable)
	{
		return;
	}
	FPurpleDeathOp Op;
	Op.Type = EPurpleDeathOp::Vulnerable;
	Op.Id = Id;
	Op.bIsVulnerable = bVulnerable;
	SendOp(Op);
	if (bVulnerable)
	{
		SpawnBodyTarget(*Body);
		return;
	}
	RemoveBodyTarget(*Body);
}

void UPurpleDeathGrowthSubsystem::KillGrowth(const FName Id)
{
	if (GetIsHost())
	{
		KillBody(Id, INDEX_NONE);
	}
}

void UPurpleDeathGrowthSubsystem::KillBody(const FName Id, const int32 Killer)
{
	FPurpleDeathBody* const Body = FindBodyMutable(Id);
	if (Body == nullptr || not Body->GetIsAlive())
	{
		return;
	}
	const EPurpleDeathBodyKind Kind = Body->Kind;
	RemoveBodyTarget(*Body);
	FPurpleDeathOp Op;
	Op.Type = EPurpleDeathOp::Kill;
	Op.Id = Id;
	SendOp(Op);
	for (int32 Index = M_Boils.Num() - 1; Index >= 0; --Index)
	{
		// Its boils dry up with it; only ones that were shot tear a hole.
		if (M_Boils[Index].BodyId == Id && M_Boils[Index].Target.IsValid())
		{
			AActor* const Boil = M_Boils[Index].Target.Get();
			M_Boils.RemoveAtSwap(Index);
			Boil->Destroy();
		}
	}
	OnKilled.Broadcast(Id, Killer);

	FString ArteryName = Id.ToString();
	if (Kind == EPurpleDeathBodyKind::Nest && ArteryName.RemoveFromStart(PurpleDeathGrowthHost::NestPrefix))
	{
		KillBody(FName(*(PurpleDeathGrowthHost::ArteryPrefix + ArteryName)), Killer);
	}
	if (Kind != EPurpleDeathBodyKind::Heart)
	{
		return;
	}
	TArray<FName> Orphans;
	for (const FPurpleDeathBody& Other : M_Bodies)
	{
		Orphans.Add(Other.Id);
	}
	for (const FName Orphan : Orphans)
	{
		KillBody(Orphan, INDEX_NONE);
	}
}

void UPurpleDeathGrowthSubsystem::SendOp(FPurpleDeathOp& Op)
{
	Op.Time = M_Time;
	TArray<uint8> Row;
	Op.Encode(Row);
	FPurpleDeathOp AsSent;
	if (not FPurpleDeathOp::Decode(Row, AsSent))
	{
		UE_LOG(LogPurpleDeathHost, Error, TEXT("Row %d for %s cannot be read back."), int32(Op.Type), *Op.Id.ToString());
		return;
	}
	ApplyOp(AsSent);
	OnHostEvent.Broadcast(Row);
}

// ---- Time ----

void UPurpleDeathGrowthSubsystem::TickHost()
{
	TickSurges();
	if (M_Time >= M_NextCutTime && not M_PendingCuts.IsEmpty())
	{
		SendPendingCuts();
	}
	if (M_Time >= M_NextBoilCheckTime)
	{
		M_NextBoilCheckTime = M_Time + PurpleDeathGrowthHost::BoilCheckSeconds;
		TickBoils();
	}
	if (bM_IsDangerous)
	{
		{
			const FPurpleDeathPartTimer Timer(M_Parts.Devour);
			M_Devour.TickHost(*this);
		}
		const FPurpleDeathPartTimer Timer(M_Parts.Spines);
		M_SpineHost.Tick(*this);
	}
	const FPurpleDeathPartTimer Timer(M_Parts.Units);
	FPurpleDeathAppetite Appetite;
	Appetite.SecondsToKillInfantry = M_Balance.Cover.SecondsToKillInfantry;
	Appetite.ExposureSeconds = M_Balance.Cover.ExposureSeconds;
	Appetite.DamageMlt = GetDifficulty().UnitDamageMlt;
	Appetite.VehicleMlt = bM_IsDangerous ? M_Balance.Spines.CoverVehicleMlt : 1.f;
	Appetite.bTakesVehicles = bM_IsDangerous;
	M_UnitDamage.Update(*GetWorld(), M_Field, M_Time, Appetite);
	if (M_Time >= M_NextClockTime)
	{
		M_NextClockTime = M_Time + PurpleDeathGrowthHost::ClockRowSeconds;
		FPurpleDeathOp Op;
		Op.Type = EPurpleDeathOp::Clock;
		SendOp(Op);
	}
}

void UPurpleDeathGrowthSubsystem::TickSurges()
{
	for (int32 Index = 0; Index < M_Bodies.Num(); ++Index)
	{
		const FPurpleDeathBody& Body = M_Bodies[Index];
		if (not Body.GetIsAlive() || M_Time < Body.NextSurgeTime)
		{
			continue;
		}
		FPurpleDeathOp Op;
		Op.Type = EPurpleDeathOp::Surge;
		Op.Id = Body.Id;
		Op.ReachCm = FMath::Min(Body.ReachCm + Body.SurgeStepCm, Body.SurgeCapCm);
		SendOp(Op);
	}
}

const FPurpleDeathDifficulty& UPurpleDeathGrowthSubsystem::GetDifficulty()
{
	if (not M_Difficulty.IsSet())
	{
		ERTSGameDifficulty Difficulty = ERTSGameDifficulty::Normal;
		const bool bIsKnown = EnemyPlacement::TryGetGameDifficulty(this, Difficulty);
#if RTS_WITH_MAP_TESTS
		int32 Tested = int32(Difficulty);
		(void)FParse::Value(FCommandLine::Get(), TEXT("PurpleDeathDifficulty="), Tested);
		Difficulty = ERTSGameDifficulty(Tested);
#endif
		M_Difficulty = Difficulty;
		UE_LOG(LogPurpleDeathHost, Display, TEXT("Difficulty %d%s"), int32(Difficulty),
		       bIsKnown ? TEXT("") : TEXT(" (unknown here, so normal)"));
	}
	return M_Balance.GetDifficulty(M_Difficulty.GetValue());
}

float UPurpleDeathGrowthSubsystem::GetUnitDamageMlt()
{
	return GetDifficulty().UnitDamageMlt;
}

// ---- Targets ----

void UPurpleDeathGrowthSubsystem::ChooseGrowthOwner()
{
	using namespace PurpleDeathGrowthHost;
	if (M_GrowthOwner != INDEX_NONE)
	{
		return;
	}
	const bool bHasRoles = FRTSPlayers::HasMatchRoles();
	if (not bHasRoles)
	{
		// Outside a match every active player is hostile to every other.
		FRTSPlayers::MarkPlayerActive(OwnSeat);
	}
	const bool bSeatIsFree = FRTSPlayers::IsPlayerInMask(OwnSeat, FRTSPlayers::GetActivePlayersMask()) &&
		FRTSPlayers::AreHostile(OwnSeat, RTSPlayers::HumanPlayer);
	M_GrowthOwner = bSeatIsFree ? OwnSeat : FRTSPlayers::EnemySeat();
	UE_LOG(LogPurpleDeathHost, Display, TEXT("PURPLE DEATH OWNER: seat %d (%s; match roles %s, active mask 0x%02x)"),
	       M_GrowthOwner, bSeatIsFree ? TEXT("its own seat, hostile to all") : TEXT("FALLBACK, the seat of the enemy"),
	       bHasRoles ? TEXT("yes") : TEXT("no"), FRTSPlayers::GetActivePlayersMask());
}

APurpleDeathTarget* UPurpleDeathGrowthSubsystem::SpawnTarget(const EPurpleDeathTargetKind Kind, const FVector& Ground,
                                                             const float Hits, const float ShareLeft) const
{
	UClass* const Class = APurpleDeathTarget::GetClassOfKind(Kind);
	const float Height = GetDefault<APurpleDeathTarget>(Class)->GetHalfSize().Z;
	const FTransform Place(Ground + FVector(0.f, 0.f, Height));
	APurpleDeathTarget* const Target = Cast<APurpleDeathTarget>(
		FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*GetWorld(), Class, Place, uint8(M_GrowthOwner)));
	if (not IsValid(Target))
	{
		UE_LOG(LogPurpleDeathHost, Error, TEXT("Target %d was not spawned."), int32(Kind));
		return nullptr;
	}
	Target->SetHealth(UPurpleDeathGrowthSettings::HitsToHealth(Hits), ShareLeft);
	return Target;
}

void UPurpleDeathGrowthSubsystem::SpawnBodyTarget(FPurpleDeathBody& Body)
{
	ChooseGrowthOwner();
	const FPurpleDeathDifficulty& Difficulty = GetDifficulty();
	EPurpleDeathTargetKind Kind = EPurpleDeathTargetKind::Nest;
	float Hits = Difficulty.NestHits;
	if (Body.Kind == EPurpleDeathBodyKind::Artery)
	{
		Kind = EPurpleDeathTargetKind::ArteryWeakSpot;
		Hits = Difficulty.WeakSpotHits;
	}
	if (Body.Kind == EPurpleDeathBodyKind::Heart)
	{
		Kind = EPurpleDeathTargetKind::Heart;
		Hits = Difficulty.HeartHits;
	}
	Body.NextBoilTime = FMath::Max(Body.NextBoilTime, M_Time + PurpleDeathGrowthHost::FirstBoilSeconds);
	APurpleDeathTarget* const Target = SpawnTarget(Kind, Body.Location, Hits, Body.HealthShare);
	if (Target == nullptr)
	{
		return;
	}
	if (bM_IsDangerous && Body.Kind == EPurpleDeathBodyKind::Nest)
	{
		Target->SetHealth(Target->GetMaxHealth() * Difficulty.DangerousNestMlt, Body.HealthShare);
	}
	Body.Target = Target;
	Body.OwnHealth = Target->GetMaxHealth();
	Body.NumRootsJoined = 0;
	Target->OnUnitDies.AddUObject(this, &UPurpleDeathGrowthSubsystem::OnBodyTargetDied, Body.Id);
}

void UPurpleDeathGrowthSubsystem::RemoveBodyTarget(FPurpleDeathBody& Body)
{
	APurpleDeathTarget* const Target = Body.Target.Get();
	Body.Target.Reset();
	if (not IsValid(Target))
	{
		return;
	}
	Body.HealthShare = Target->GetHealthShare();
	Body.bHasBeenHit |= Target->GetHasBeenHit();
	Target->OnUnitDies.RemoveAll(this);
	Target->Destroy();
}

void UPurpleDeathGrowthSubsystem::OnBodyTargetDied(const FName Id)
{
	FPurpleDeathBody* const Body = FindBodyMutable(Id);
	if (Body == nullptr)
	{
		return;
	}
	const int32 Killer = Body->Target.IsValid() ? Body->Target->GetLastAttacker() : INDEX_NONE;
	Body->bHasBeenHit = true;
	Body->HealthShare = 0.f;
	// The target destroys itself after this call.
	Body->Target.Reset();
	KillBody(Id, Killer);
}

// ---- Boils ----

int32 UPurpleDeathGrowthSubsystem::CountBoils(const FName BodyId)
{
	M_Boils.RemoveAllSwap([](const FBoil& Boil) { return not Boil.Target.IsValid(); });
	int32 Count = 0;
	for (const FBoil& Boil : M_Boils)
	{
		Count += Boil.BodyId == BodyId ? 1 : 0;
	}
	return Count;
}

void UPurpleDeathGrowthSubsystem::TickBoils()
{
	const FPurpleDeathCoverNumbers& Numbers = M_Balance.Cover;
	for (FPurpleDeathBody& Body : M_Bodies)
	{
		if (not Body.GetIsAlive() || Body.Kind == EPurpleDeathBodyKind::Artery || M_Time < Body.NextBoilTime)
		{
			continue;
		}
		const int32 MostBoils = Body.Kind == EPurpleDeathBodyKind::Heart ? Numbers.MaxBoilsOfHeart
			: Numbers.MaxBoilsPerNest;
		if (CountBoils(Body.Id) < MostBoils && SpawnBoil(Body))
		{
			// The next one never comes in the same breath.
			Body.NextBoilTime = M_Time + PurpleDeathGrowthHost::FirstBoilSeconds;
		}
	}
}

bool UPurpleDeathGrowthSubsystem::SpawnBoil(FPurpleDeathBody& Body)
{
	TArray<int32> Front;
	M_Field.CollectFrontCells(Body.Source, M_Time, Front);
	for (int32 Try = 0; Try < PurpleDeathGrowthHost::BoilTries && not Front.IsEmpty(); ++Try)
	{
		const int32 Cell = Front[M_Random.RandRange(0, Front.Num() - 1)];
		if (not GetIsBoilSpot(Cell, Body))
		{
			continue;
		}
		ChooseGrowthOwner();
		const FVector Ground(M_Field.GetCellCentre(Cell), M_Field.GetCell(Cell).Height);
		APurpleDeathTarget* const Boil = SpawnTarget(EPurpleDeathTargetKind::Boil, Ground, GetDifficulty().BoilHits, 1.f);
		if (Boil == nullptr)
		{
			return false;
		}
		Boil->OnUnitDies.AddUObject(this, &UPurpleDeathGrowthSubsystem::OnBoilDied, Ground, Body.Id);
		M_Boils.Add({Boil, Body.Id});
		return true;
	}
	return false;
}

bool UPurpleDeathGrowthSubsystem::GetIsBoilSpot(const int32 Cell, const FPurpleDeathBody& Body) const
{
	const FVector2D Spot = M_Field.GetCellCentre(Cell);
	if (FVector2D::Distance(Spot, FVector2D(Body.Location)) < PurpleDeathGrowthHost::BoilMinFromSourceCm)
	{
		return false;
	}
	return not M_Boils.ContainsByPredicate([&Spot](const FBoil& Boil)
	{
		return Boil.Target.IsValid() && FVector2D::Distance(Spot, FVector2D(Boil.Target->GetActorLocation())) <
			PurpleDeathGrowthHost::BoilApartCm;
	});
}

void UPurpleDeathGrowthSubsystem::OnBoilDied(const FVector Location, const FName BodyId)
{
	const FPurpleDeathCoverNumbers& Numbers = M_Balance.Cover;
	AddCut(Location, Numbers.BoilHoleRadiusCm);
	if (FPurpleDeathBody* const Body = FindBodyMutable(BodyId))
	{
		Body->NextBoilTime = M_Time + Numbers.BoilRegrowSeconds;
	}
}

// ---- Weapons ----

UPurpleDeathGrowthSubsystem* UPurpleDeathGrowthSubsystem::FindGrowing(const UObject* WorldContext)
{
	const UWorld* const World = WorldContext != nullptr ? WorldContext->GetWorld() : nullptr;
	UPurpleDeathGrowthSubsystem* const Growth = World != nullptr
		? World->GetSubsystem<UPurpleDeathGrowthSubsystem>() : nullptr;
	const bool bGrows = Growth != nullptr && not Growth->M_Bodies.IsEmpty() && Growth->GetIsHost();
	return bGrows ? Growth : nullptr;
}

void UPurpleDeathGrowthSubsystem::NoteExplosion(const UObject* WorldContext, const FVector& Location,
                                                const float CalibreMm)
{
	using namespace PurpleDeathGrowthHost;
	UPurpleDeathGrowthSubsystem* const Growth = FindGrowing(WorldContext);
	if (Growth == nullptr || CalibreMm < SmallestCalibreMm)
	{
		return;
	}
	const float Radius = FMath::Clamp(CalibreMm * HoleCmPerCalibreMm, SmallestHoleCm, LargestHoleCm);
	Growth->NoteHitOnBodies(Location, Radius);
	Growth->AddCut(Location, Radius);
}

void UPurpleDeathGrowthSubsystem::NoteBomb(const UObject* WorldContext, const FVector& Location, const float TntGrams)
{
	using namespace PurpleDeathGrowthHost;
	UPurpleDeathGrowthSubsystem* const Growth = FindGrowing(WorldContext);
	if (Growth == nullptr || TntGrams <= 0.f)
	{
		return;
	}
	const float Radius = FMath::Clamp(BombReferenceCm * FMath::Pow(TntGrams / BombReferenceGrams, 1.f / 3.f),
	                                  SmallestBombHoleCm, LargestBombHoleCm);
	Growth->NoteHitOnBodies(Location, Radius);
	Growth->AddCut(Location, Radius);
}

#if RTS_WITH_MAP_TESTS
FOnPurpleDeathFlameTick& FPurpleDeathFlameHook::OnFlameTick()
{
	static FOnPurpleDeathFlameTick Delegate;
	return Delegate;
}
#endif

void UPurpleDeathGrowthSubsystem::NoteFlame(const UObject* WorldContext, const FVector& Start, const FVector& Direction,
                                            const float RangeCm)
{
	using namespace PurpleDeathGrowthHost;
	UPurpleDeathGrowthSubsystem* const Growth = FindGrowing(WorldContext);
	if (Growth == nullptr)
	{
		return;
	}
#if RTS_WITH_MAP_TESTS
	FPurpleDeathFlameHook::OnFlameTick().Broadcast(Start, Direction, RangeCm);
#endif
	const FVector Along = Direction.GetSafeNormal2D();
	for (float Distance = FlameStepCm; Distance <= RangeCm; Distance += FlameStepCm)
	{
		Growth->AddCut(Start + Along * Distance, FlameHoleCm);
	}
}

void UPurpleDeathGrowthSubsystem::NoteHitOnBodies(const FVector& Location, const float RadiusCm)
{
	for (FPurpleDeathBody& Body : M_Bodies)
	{
		const float Touching = PurpleDeathGrowthHost::GetBodyRadius(Body.Kind) + RadiusCm;
		Body.bHasBeenHit |= Body.GetIsAlive() && FVector::Dist2D(Body.Location, Location) < Touching;
	}
}

void UPurpleDeathGrowthSubsystem::AddCut(const FVector& Location, const float RadiusCm)
{
	using namespace PurpleDeathGrowthHost;
	const int32 Cell = M_Field.FindCell(FVector2D(Location));
	if (Cell == INDEX_NONE || M_PendingCuts.Num() >= MaxPendingCuts)
	{
		return;
	}
	const bool bIsNear = FMath::Abs(Location.Z - M_Field.GetCell(Cell).Height) < HoleHeightCm;
	const bool bHasCover = M_Field.GetCoveredFraction(FVector2D(Location), RadiusCm, M_Time) > 0.f;
	if (not bHasCover || not bIsNear)
	{
		return;
	}
	const bool bIsKnown = M_PendingCuts.ContainsByPredicate([&Location, RadiusCm](const FPurpleDeathCut& Other)
	{
		return Other.RadiusCm >= RadiusCm && FVector2D::Distance(Other.Location, FVector2D(Location)) < SameHoleCm;
	});
	if (not bIsKnown)
	{
		M_PendingCuts.Add({FVector2D(Location), RadiusCm, GetDifficulty().HoleSeconds});
	}
}

void UPurpleDeathGrowthSubsystem::SendPendingCuts()
{
	M_NextCutTime = M_Time + PurpleDeathGrowthHost::CutRowSeconds;
	FPurpleDeathOp Op;
	Op.Type = EPurpleDeathOp::Cut;
	Op.Cuts = MoveTemp(M_PendingCuts);
	M_PendingCuts.Reset();
	SendOp(Op);
}
