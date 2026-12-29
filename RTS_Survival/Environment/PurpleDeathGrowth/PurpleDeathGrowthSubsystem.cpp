// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathGrowthSubsystem.h"

#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Misc/App.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "PurpleDeathGround.h"
#include "PurpleDeathGrowthSettings.h"
#include "PurpleDeathOrganism.h"
#include "PurpleDeathPartTimer.h"
#include "PurpleDeathSpeaker.h"
#include "PurpleDeathSpineView.h"
#include "PurpleDeathTarget.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Subsystems/CameraShakeSubsystem/RTSCameraShakeSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogPurpleDeath, Log, All);

// What happens to the bodies on host and guest alike; what only the host does is in PurpleDeathGrowthHost.cpp and
// the rejoin state in PurpleDeathGrowthState.cpp.
namespace PurpleDeathGrowth
{
	constexpr int32 GroundTracesPerTick = 48;
	constexpr float HeartWitherStartSeconds = 4.f;
	constexpr float HeartWitherCmPerSecond = 1500.f;
	// A guest further off than this jumps to the host's clock; below it, it eases over.
	constexpr float ClockSnapSeconds = 2.f;
	constexpr float ClockEaseShare = 0.25f;
	constexpr float SpineStepCm = 400.f;
	// The longest withering, a nest at full reach, takes about 40 s.
	constexpr float SleepAfterDeathSeconds = 60.f;
	// The last of a dangerous nest dries after some 40 seconds, and its coat thins out for 22 more.
	constexpr float DangerousSleepSeconds = 75.f;
	constexpr float WarnShockSeconds = 2.4f;
	constexpr int32 WarnFirstCalibre = 30;
	constexpr int32 WarnLastCalibre = 105;
	constexpr int32 BurstCalibre = 210;
	constexpr int32 HeartCalibre = 240;
	constexpr int32 SurgeCalibre = 105;
	constexpr float HeartDustScale = 1.8f;
	constexpr float SurgeDustScale = 0.8f;
	// Older than this it is history: a guest that catches up sees it, but does not hear it.
	constexpr float MaxCueAgeSeconds = 1.f;
}

bool UPurpleDeathGrowthSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

void UPurpleDeathGrowthSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	FollowSettings();
}

void UPurpleDeathGrowthSubsystem::Deinitialize()
{
	M_Devour.Reset();
	M_Field.SetTerrain(nullptr);
	M_Bodies.Empty();
	M_Boils.Empty();
	Super::Deinitialize();
}

TStatId UPurpleDeathGrowthSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPurpleDeathGrowthSubsystem, STATGROUP_Tickables);
}

bool UPurpleDeathGrowthSubsystem::IsTickable() const
{
	return not M_Bodies.IsEmpty() && not GetIsAsleep();
}

bool UPurpleDeathGrowthSubsystem::GetIsAsleep() const
{
	const float Awake = bM_IsDangerous ? PurpleDeathGrowth::DangerousSleepSeconds : PurpleDeathGrowth::SleepAfterDeathSeconds;
	return not M_Bodies.ContainsByPredicate([this, Awake](const FPurpleDeathBody& Body)
	{
		return Body.DeathTime >= PurpleDeath::Never || M_Time < Body.DeathTime + Awake;
	});
}

void UPurpleDeathGrowthSubsystem::Tick(const float DeltaTime)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(UPurpleDeathGrowthSubsystem::Tick);
	Super::Tick(DeltaTime);
	const double Start = FPlatformTime::Seconds();
	M_Parts = FTickParts();
	FollowSettings();
	M_Time += DeltaTime;
	{
		const FPurpleDeathPartTimer Timer(M_Parts.Field);
		(void)M_Field.Advance(M_Time, PurpleDeathGrowth::GroundTracesPerTick);
	}
	if (bM_IsDangerous)
	{
		const FPurpleDeathPartTimer Timer(M_Parts.Shared);
		TickDanger();
	}
	TickWarnings(DeltaTime);
	for (const FPurpleDeathBody& Body : M_Bodies)
	{
		if (Body.Organism.IsValid())
		{
			Body.Organism->UpdatePose(Body, M_Time);
		}
	}
	if (GetIsHost())
	{
		TickHost();
	}
	{
		const FPurpleDeathPartTimer Timer(M_Parts.Picture);
		TickGround();
		TickSpineView();
	}
	{
		const FPurpleDeathPartTimer Timer(M_Parts.Sounds);
		TickSounds();
	}
	if (bM_IsDangerous && GetIsAsleep())
	{
		ClearSpines();
		M_Devour.Sleep();
	}
	if (GetIsAsleep() && M_Ground.IsValid())
	{
		M_Ground->Destroy();
		M_Ground.Reset();
	}
	if (GetIsAsleep() && M_Speaker.IsValid())
	{
		M_Speaker->Destroy();
		M_Speaker.Reset();
	}
	if (bM_IsDangerous && GetIsAsleep())
	{
		// For the next nest.
		PrepareLooks();
	}
	constexpr double MsPerSecond = 1000.0;
	M_LastTickMs = float((FPlatformTime::Seconds() - Start) * MsPerSecond);
	NoteSlowTick();
}

void UPurpleDeathGrowthSubsystem::NoteSlowTick() const
{
#if RTS_WITH_MAP_TESTS
	constexpr float SlowMs = 2.f;
	if (not bM_IsDangerous || M_LastTickMs < SlowMs)
	{
		return;
	}
	UE_LOG(LogPurpleDeath, Log,
	       TEXT("PD_SLOW ms=%.1f field=%.1f shared=%.1f devour=%.1f spines=%.1f units=%.1f picture=%.1f sounds=%.1f t=%.2f"),
	       M_LastTickMs, M_Parts.Field, M_Parts.Shared, M_Parts.Devour, M_Parts.Spines, M_Parts.Units, M_Parts.Picture,
	       M_Parts.Sounds, M_Time);
#endif
}

void UPurpleDeathGrowthSubsystem::MakeGround()
{
	FActorSpawnParameters Parameters;
	Parameters.ObjectFlags |= RF_Transient;
	M_Ground = GetWorld()->SpawnActor<APurpleDeathGround>(Parameters);
	if (M_Ground.IsValid())
	{
		M_Ground->SetIsWet(bM_IsDangerous);
	}
}

void UPurpleDeathGrowthSubsystem::TickGround()
{
	if (not FApp::CanEverRender() || M_Field.GetIsEmpty())
	{
		return;
	}
	if (not M_Ground.IsValid())
	{
		MakeGround();
	}
	if (M_Ground.IsValid())
	{
		M_Ground->Update(M_Field, M_Time);
	}
}

void UPurpleDeathGrowthSubsystem::TickWarnings(const float DeltaTime) const
{
	using namespace PurpleDeathGrowth;
	for (const FPurpleDeathBody& Body : M_Bodies)
	{
		const float Since = M_Time - Body.WarnTime;
		if (Body.OpenTime < PurpleDeath::Never || Since < 0.f || Since > Body.WarnSeconds)
		{
			continue;
		}
		const bool bIsNewShock = FMath::FloorToInt(Since / WarnShockSeconds) !=
			FMath::FloorToInt((Since - DeltaTime) / WarnShockSeconds);
		if (bIsNewShock)
		{
			const float Share = Since / FMath::Max(Body.WarnSeconds, 1.f);
			ShakeGround(Body.Location, FMath::Lerp(WarnFirstCalibre, WarnLastCalibre, Share));
		}
	}
}

void UPurpleDeathGrowthSubsystem::ShakeGround(const FVector& Location, const int32 CalibreMm) const
{
	URTSCameraShakeSubsystem* const Shakes = GetWorld()->GetSubsystem<URTSCameraShakeSubsystem>();
	if (not IsValid(Shakes))
	{
		return;
	}
	FRTSCameraShakeRequest Request;
	Request.M_WorldLocation = Location;
	Request.M_CalibreMm = CalibreMm;
	Request.M_EventType = ERTSCameraShakeEventType::Explosion;
	Shakes->RequestExplosionShake(Request);
}

void UPurpleDeathGrowthSubsystem::LoadDust()
{
	if (FApp::CanEverRender() && not M_DustLoad.IsValid())
	{
		M_DustLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(
			UPurpleDeathGrowthSettings::Get().BurstDust.ToSoftObjectPath());
	}
}

void UPurpleDeathGrowthSubsystem::PlayDust(const FVector& Location, const float Scale) const
{
	if (not M_DustLoad.IsValid())
	{
		return;
	}
	UNiagaraSystem* const Dust = Cast<UNiagaraSystem>(M_DustLoad->GetLoadedAsset());
	if (IsValid(Dust))
	{
		(void)UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), Dust, Location, FRotator::ZeroRotator, FVector(Scale));
	}
}

const APurpleDeathSpeaker* UPurpleDeathGrowthSubsystem::GetSpeaker() const
{
	return M_Speaker.Get();
}

void UPurpleDeathGrowthSubsystem::LoadSounds()
{
	const TSoftObjectPtr<UPurpleDeathSoundSet>& Sounds = UPurpleDeathGrowthSettings::Get().Sounds;
	if (not M_SoundLoad.IsValid() && not Sounds.IsNull() && GetWorld()->GetNetMode() != NM_DedicatedServer)
	{
		M_SoundLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Sounds.ToSoftObjectPath());
	}
}

void UPurpleDeathGrowthSubsystem::NoteCue(const EPurpleDeathCue Cue, const FVector& Street, const float Time,
                                          const float Volume)
{
	M_PendingCues.Add({Cue, Street, Time, Volume});
}

void UPurpleDeathGrowthSubsystem::NoteDeathCue(const FPurpleDeathBody& Body, const float Time)
{
	if (Body.Kind != EPurpleDeathBodyKind::Artery)
	{
		NoteCue(Body.Kind == EPurpleDeathBodyKind::Heart ? EPurpleDeathCue::HeartDeath : EPurpleDeathCue::NestDeath,
		        Body.Location, Time);
		return;
	}
	// An artery that dies together with its nest dries up; only one that was shot bursts.
	const bool bDiesWithOther = M_Bodies.ContainsByPredicate([Time](const FPurpleDeathBody& Other)
	{
		return Other.Kind != EPurpleDeathBodyKind::Artery && Other.DeathTime == Time;
	});
	if (not bDiesWithOther)
	{
		NoteCue(EPurpleDeathCue::WeakSpotBurst, Body.Location, Time);
	}
}

void UPurpleDeathGrowthSubsystem::TickSounds()
{
	UPurpleDeathSoundSet* const Sounds = M_SoundLoad.IsValid()
		? Cast<UPurpleDeathSoundSet>(M_SoundLoad->GetLoadedAsset()) : nullptr;
	const TArray<FPendingCue> Cues = MoveTemp(M_PendingCues);
	M_PendingCues.Reset();
	if (not IsValid(Sounds))
	{
		return;
	}
	if (not M_Speaker.IsValid())
	{
		FActorSpawnParameters Parameters;
		Parameters.ObjectFlags |= RF_Transient;
		M_Speaker = GetWorld()->SpawnActor<APurpleDeathSpeaker>(Parameters);
		if (not M_Speaker.IsValid())
		{
			return;
		}
		M_Speaker->Setup(*Sounds);
	}
	if (bM_IsDangerous)
	{
		SetSoundScene();
	}
	M_Speaker->Update(M_Bodies, M_Field, M_Time);
	for (const FPendingCue& Pending : Cues)
	{
		if (M_Time - Pending.Time < PurpleDeathGrowth::MaxCueAgeSeconds)
		{
			(void)M_Speaker->PlayCue(Pending.Cue, Pending.Street, FMath::Max(M_Time - Pending.Time, 0.f), Pending.Volume);
		}
	}
}

bool UPurpleDeathGrowthSubsystem::GetIsHost() const
{
	return not bM_FollowsHost && not FRTSNetRole::GetIsConnectedClient(GetWorld());
}

const FPurpleDeathBody* UPurpleDeathGrowthSubsystem::FindBody(const FName Id) const
{
	return M_Bodies.FindByPredicate([Id](const FPurpleDeathBody& Body) { return Body.Id == Id; });
}

FPurpleDeathBody* UPurpleDeathGrowthSubsystem::FindBodyMutable(const FName Id)
{
	return M_Bodies.FindByPredicate([Id](const FPurpleDeathBody& Body) { return Body.Id == Id; });
}

void UPurpleDeathGrowthSubsystem::PrepareWorld()
{
	M_Terrain.SetWorld(GetWorld());
	M_Field.SetTerrain(&M_Terrain);
	FollowSettings();
	LoadDust();
	LoadSounds();
}

// ---- Balance ----

void UPurpleDeathGrowthSubsystem::SetTuning(const UPurpleDeathTuning* Tuning)
{
#if RTS_WITH_MAP_TESTS
	// The project settings can be changed on the command line, an asset cannot.
	if (FParse::Param(FCommandLine::Get(), TEXT("PurpleDeathProjectSettings")))
	{
		UE_LOG(LogPurpleDeath, Display, TEXT("RTS_PD_TUNING ignored, the project settings count"));
		return;
	}
#endif
	bM_HasTuning = IsValid(Tuning);
	if (not bM_HasTuning)
	{
		FollowSettings();
		UE_LOG(LogPurpleDeath, Error, TEXT("The tuning asset of this map is missing, the project settings count."));
		return;
	}
	M_Balance = Tuning->MakeBalance();
	UE_LOG(LogPurpleDeath, Display, TEXT("RTS_PD_TUNING asset=%s %s"), *Tuning->GetName(), *Tuning->Describe());
}

void UPurpleDeathGrowthSubsystem::FollowSettings()
{
	if (not bM_HasTuning)
	{
		M_Balance = FPurpleDeathBalance::FromSettings();
	}
}

// ---- Queries ----

bool UPurpleDeathGrowthSubsystem::IsCovered(const FVector& Location) const
{
	return M_Field.GetIsCovered(FVector2D(Location), M_Time);
}

float UPurpleDeathGrowthSubsystem::GetCoveredFraction(const FVector& Centre, const float RadiusCm) const
{
	return M_Field.GetCoveredFraction(FVector2D(Centre), RadiusCm, M_Time);
}

float UPurpleDeathGrowthSubsystem::GetSecondsUntilCovered(const FVector& Location) const
{
	return M_Field.GetSecondsUntilCovered(FVector2D(Location), M_Time);
}

bool UPurpleDeathGrowthSubsystem::IsCoveredSoon(const FVector& Location, const float WithinSeconds) const
{
	return GetSecondsUntilCovered(Location) <= WithinSeconds;
}

float UPurpleDeathGrowthSubsystem::GetHealthShare(const FName Id) const
{
	const FPurpleDeathBody* const Body = FindBody(Id);
	if (Body == nullptr || not Body->GetIsAlive())
	{
		return -1.f;
	}
	return Body->Target.IsValid() ? Body->Target->GetHealthShare() : Body->HealthShare;
}

float UPurpleDeathGrowthSubsystem::GetSecondsToSurge(const FName Id) const
{
	const FPurpleDeathBody* const Body = FindBody(Id);
	const bool bIsDue = Body != nullptr && Body->GetIsAlive() && Body->NextSurgeTime < PurpleDeath::Never;
	return bIsDue ? FMath::Max(Body->NextSurgeTime - M_Time, 0.f) : -1.f;
}

int32 UPurpleDeathGrowthSubsystem::GetSurgeCount(const FName Id) const
{
	const FPurpleDeathBody* const Body = FindBody(Id);
	return Body != nullptr ? Body->NumSurges : 0;
}

bool UPurpleDeathGrowthSubsystem::GetHasBeenHit(const FName Id) const
{
	const FPurpleDeathBody* const Body = FindBody(Id);
	return Body != nullptr && (Body->bHasBeenHit || (Body->Target.IsValid() && Body->Target->GetHasBeenHit()));
}

int32 UPurpleDeathGrowthSubsystem::GetInfantryLost(const int32 Player) const
{
	return M_UnitDamage.GetInfantryLost(Player);
}

float UPurpleDeathGrowthSubsystem::GetVehicleDamageSeconds(const int32 Player) const
{
	return M_UnitDamage.GetVehicleDamageSeconds(Player);
}

// ---- Rows ----

bool UPurpleDeathGrowthSubsystem::ApplyHostEvent(const TConstArrayView<uint8> Row)
{
	FPurpleDeathOp Op;
	if (not FPurpleDeathOp::Decode(Row, Op))
	{
		UE_LOG(LogPurpleDeath, Warning, TEXT("A row of %d bytes from the host is not readable."), Row.Num());
		return false;
	}
	bM_FollowsHost = true;
	PrepareWorld();
	FollowHostClock(Op.Time);
	ApplyOp(Op);
	return true;
}

void UPurpleDeathGrowthSubsystem::FollowHostClock(const float HostTime)
{
	const float Behind = HostTime - M_Time;
	const bool bJump = FMath::Abs(Behind) > PurpleDeathGrowth::ClockSnapSeconds;
	M_Time = bJump ? HostTime : M_Time + Behind * PurpleDeathGrowth::ClockEaseShare;
}

void UPurpleDeathGrowthSubsystem::ApplyOp(const FPurpleDeathOp& Op)
{
	switch (Op.Type)
	{
	case EPurpleDeathOp::Clock:
		return;
	case EPurpleDeathOp::Cut:
		M_Field.Cut(Op.Time, Op.Cuts);
		for (const FPurpleDeathCut& Hole : Op.Cuts)
		{
			if (M_Ground.IsValid())
			{
				M_Ground->PaintSoon(M_Field, Hole.Location, Hole.RadiusCm);
			}
		}
		return;
	case EPurpleDeathOp::OpenNest:
		ApplyOpen(Op, EPurpleDeathBodyKind::Nest);
		return;
	case EPurpleDeathOp::OpenArtery:
		ApplyOpen(Op, EPurpleDeathBodyKind::Artery);
		return;
	case EPurpleDeathOp::OpenHeart:
		ApplyOpen(Op, EPurpleDeathBodyKind::Heart);
		return;
	case EPurpleDeathOp::SpineGrow:
	case EPurpleDeathOp::SpineAttack:
	case EPurpleDeathOp::SpineDie:
	case EPurpleDeathOp::SpineHit:
	case EPurpleDeathOp::Danger:
	case EPurpleDeathOp::Reopen:
	case EPurpleDeathOp::Devour:
		ApplyDangerOp(Op);
		return;
	default:
		ApplyOpToBody(Op);
		return;
	}
}

void UPurpleDeathGrowthSubsystem::ApplyOpToBody(const FPurpleDeathOp& Op)
{
	if (Op.Type == EPurpleDeathOp::Warn)
	{
		FPurpleDeathBody* const Known = FindBodyMutable(Op.Id);
		FPurpleDeathBody& Body = Known != nullptr ? *Known : M_Bodies.AddDefaulted_GetRef();
		Body.Id = Op.Id;
		Body.Location = Op.Location;
		Body.WarnTime = Op.Time;
		Body.WarnSeconds = Op.Seconds;
		SpawnOrganism(Body);
		return;
	}
	FPurpleDeathBody* const Body = FindBodyMutable(Op.Id);
	if (Body == nullptr || not Body->GetIsAlive())
	{
		return;
	}
	if (Op.Type == EPurpleDeathOp::Kill)
	{
		ApplyKill(*Body, Op.Time);
		return;
	}
	if (Op.Type == EPurpleDeathOp::Vulnerable)
	{
		Body->bIsVulnerable = Op.bIsVulnerable;
		Body->ShellTime = Op.Time;
		if (Body->Organism.IsValid())
		{
			Body->Organism->SetStopsShots(not Op.bIsVulnerable);
		}
		return;
	}
	// A surge.
	Body->ReachCm = Op.ReachCm;
	++Body->NumSurges;
	Body->LastSurgeTime = Op.Time;
	Body->NextSurgeTime = Op.ReachCm < Body->SurgeCapCm ? Op.Time + Body->SurgeSeconds : PurpleDeath::Never;
	M_Field.SetReach(Op.Time, Body->Source, Op.ReachCm);
	ShakeGround(Body->Location, PurpleDeathGrowth::SurgeCalibre);
	PlayDust(Body->Location, PurpleDeathGrowth::SurgeDustScale);
	NoteCue(EPurpleDeathCue::Surge, Body->Location, Op.Time);
}

void UPurpleDeathGrowthSubsystem::ApplyOpen(const FPurpleDeathOp& Op, const EPurpleDeathBodyKind Kind)
{
	FPurpleDeathBody* const Known = FindBodyMutable(Op.Id);
	FPurpleDeathBody& Body = Known != nullptr ? *Known : M_Bodies.AddDefaulted_GetRef();
	Body.Id = Op.Id;
	Body.Kind = Kind;
	Body.Location = Op.Location;
	Body.Spine = Op.Spine;
	Body.OpenTime = Op.Time;
	Body.ReachCm = Op.ReachCm;
	if (Kind != EPurpleDeathBodyKind::Artery)
	{
		Body.Source = M_Field.OpenSource(Op.Time, Op.Location, Op.ReachCm, FMath::Max(Op.ReachCm, Op.SurgeCapCm),
		                                 Op.SpeedCmPerSecond);
		PlayDust(Op.Location, Kind == EPurpleDeathBodyKind::Heart ? PurpleDeathGrowth::HeartDustScale : 1.f);
		ShakeGround(Op.Location, Kind == EPurpleDeathBodyKind::Heart ? PurpleDeathGrowth::HeartCalibre
		                                                             : PurpleDeathGrowth::BurstCalibre);
		NoteCue(Kind == EPurpleDeathBodyKind::Heart ? EPurpleDeathCue::HeartBurst : EPurpleDeathCue::NestBurst,
		        Op.Location, Op.Time);
	}
	if (Kind == EPurpleDeathBodyKind::Heart)
	{
		Body.SurgeStepCm = Op.SurgeStepCm;
		Body.SurgeCapCm = Op.SurgeCapCm;
		Body.SurgeSeconds = Op.Seconds;
		const bool bSurges = Op.SurgeStepCm > 0.f && Op.Seconds > 0.f && Op.SurgeCapCm > Op.ReachCm;
		Body.NextSurgeTime = bSurges ? Op.Time + Op.Seconds : PurpleDeath::Never;
	}
	SpawnOrganism(Body);
	if (Kind == EPurpleDeathBodyKind::Heart && Body.Organism.IsValid())
	{
		Body.Organism->SetStopsShots(true);
	}
}

void UPurpleDeathGrowthSubsystem::ApplyKill(FPurpleDeathBody& Body, const float Time)
{
	Body.DeathTime = Time;
	Body.NextSurgeTime = PurpleDeath::Never;
	NoteDeathCue(Body, Time);
	KillSpinesOf(Body, Time);
	if (Body.Organism.IsValid())
	{
		Body.Organism->SetStopsShots(false);
	}
	// With the heart everything goes at the speed of the victory film, also what the nests still held.
	const bool bHeartIsDead = M_Bodies.ContainsByPredicate([](const FPurpleDeathBody& Other)
	{
		return Other.Kind == EPurpleDeathBodyKind::Heart && Other.DeathTime < PurpleDeath::Never;
	});
	FPurpleDeathWither Wither;
	if (bHeartIsDead)
	{
		Wither.StartSeconds = PurpleDeathGrowth::HeartWitherStartSeconds;
		Wither.CmPerSecond = PurpleDeathGrowth::HeartWitherCmPerSecond;
	}
	M_Field.KillSource(Time, Body.Source, Wither);
}

void UPurpleDeathGrowthSubsystem::SpawnOrganism(FPurpleDeathBody& Body)
{
	if (Body.Organism.IsValid())
	{
		return;
	}
	const TArray<FVector> Ground = GetGroundOnSpine(Body);
	const FVector Location = Ground.IsEmpty() ? Body.Location : Ground[0];
	FActorSpawnParameters Parameters;
	Parameters.ObjectFlags |= RF_Transient;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APurpleDeathOrganism* const Organism = GetWorld()->SpawnActor<APurpleDeathOrganism>(Location, FRotator::ZeroRotator,
	                                                                                    Parameters);
	if (not IsValid(Organism))
	{
		return;
	}
	Organism->Setup(Body, Ground);
	Body.Organism = Organism;
	M_Terrain.Ignore(*Organism);
}

TArray<FVector> UPurpleDeathGrowthSubsystem::GetGroundOnSpine(const FPurpleDeathBody& Body) const
{
	TArray<FVector> Points;
	for (int32 Corner = 1; Corner < Body.Spine.Num(); ++Corner)
	{
		const FVector& From = Body.Spine[Corner - 1];
		const FVector& To = Body.Spine[Corner];
		const int32 NumSteps = FMath::Max(FMath::CeilToInt(FVector::Dist2D(From, To) / PurpleDeathGrowth::SpineStepCm), 1);
		for (int32 Step = Corner == 1 ? 0 : 1; Step <= NumSteps; ++Step)
		{
			Points.Add(FMath::Lerp(From, To, float(Step) / NumSteps));
		}
	}
	for (FVector& Point : Points)
	{
		// Over a shaft the artery lies at the street level of the nest it comes from.
		const FPurpleDeathBody* const Nest = M_Bodies.FindByPredicate([&Point](const FPurpleDeathBody& Other)
		{
			return Other.Kind != EPurpleDeathBodyKind::Artery &&
				FVector::Dist2D(Other.Location, Point) < PurpleDeath::StreetLevelRadiusCm;
		});
		Point.Z = Nest != nullptr ? Nest->Location.Z : M_Terrain.GetGroundAt(Point);
	}
	return Points;
}
