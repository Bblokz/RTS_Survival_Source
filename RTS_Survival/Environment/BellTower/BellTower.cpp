// Copyright (C) Bas Blokzijl - All rights reserved.


#include "RTS_Survival/Environment/BellTower/BellTower.h"
#include "RTS_Survival/Game/Net/Seeding/RTSSeededMapRoll.h"
#include "RTS_Survival/Procedural/LandscapeDivider/RTSLandscapeDivider.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Environment/Net/RTSWorldEvent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "Components/AudioComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "RTS_Survival/Environment/Birds/CrowRoost.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace BellTowerConstants
{
	// Stage shares are compared with a little slack so a stage at exactly the floor share is reached at the floor.
	constexpr float StageShareTolerance = 1.e-4f;
	// Strikes counted a little past LastStrikeSeconds still fire their dust (the ring clock steps per frame).
	constexpr float StrikeCountSlackSeconds = 0.1f;
}

ABellTower::ABellTower(const FObjectInitializer& ObjectInitializer)
	: ADestructableEnvActor(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	Health = MaxHealth;
	DamageReduction = 0.f;
}

void ABellTower::BeginPlay()
{
	Super::BeginPlay();
	Health = MaxHealth;
	SetActorTickEnabled(false);
	BeginPlay_FindBells();
	BeginPlay_FindClockHands();
	BeginPlay_SetHoleComponentsMaxHealth();
	BeginPlay_ScheduleFirstRing();
}

void ABellTower::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_RingTimerHandle);
	}
	if (IsValid(M_PealAudio))
	{
		M_PealAudio->OnAudioPlaybackPercentNative.RemoveAll(this);
		M_PealAudio->Stop();
	}
	Super::EndPlay(EndPlayReason);
}

void ABellTower::BeginPlay_FindBells()
{
	M_BellComponents.Reset(Bells.Num());
	M_BellRestRotations.Reset(Bells.Num());
	TInlineComponentArray<USceneComponent*> SceneComponents(this);
	for (const FBellTowerBell& Bell : Bells)
	{
		USceneComponent* Found = nullptr;
		for (USceneComponent* const Candidate : SceneComponents)
		{
			if (IsValid(Candidate) && Candidate->GetFName() == Bell.ComponentName)
			{
				Found = Candidate;
				break;
			}
		}
		if (not Found)
		{
			RTSFunctionLibrary::ReportError("ABellTower " + GetName() + ": no bell component named " +
				Bell.ComponentName.ToString());
		}
		M_BellComponents.Add(Found);
		M_BellRestRotations.Add(Found ? Found->GetRelativeRotation().Quaternion() : FQuat::Identity);
	}
}

void ABellTower::BeginPlay_FindClockHands()
{
	M_ClockHandComponents.Reset(ClockHands.Num());
	TInlineComponentArray<USceneComponent*> SceneComponents(this);
	for (const FBellTowerClockHand& Hand : ClockHands)
	{
		USceneComponent* Found = nullptr;
		for (USceneComponent* const Candidate : SceneComponents)
		{
			if (IsValid(Candidate) && Candidate->GetFName() == Hand.ComponentName)
			{
				Found = Candidate;
				break;
			}
		}
		if (not Found)
		{
			RTSFunctionLibrary::ReportError("ABellTower " + GetName() + ": no clock hand component named " +
				Hand.ComponentName.ToString());
		}
		M_ClockHandComponents.Add(Found);
	}
}

void ABellTower::BeginPlay_SetHoleComponentsMaxHealth()
{
	// The hole budget is the share of MaxHealth lost; tell the components the real maximum before the first hit.
	TInlineComponentArray<UWallHoleDamageComponent*> HoleComponents(this);
	for (UWallHoleDamageComponent* const HoleComponent : HoleComponents)
	{
		if (IsValid(HoleComponent))
		{
			HoleComponent->SetOwnerMaxHealth(MaxHealth);
		}
	}
}

void ABellTower::BeginPlay_ScheduleFirstRing()
{
	if (not IsValid(RingSettings.Sound))
	{
		RTSFunctionLibrary::ReportError("ABellTower " + GetName() + ": RingSettings.Sound is not set; it never rings.");
		return;
	}
	ScheduleNextRing(RingSettings.FirstRingDelayMin, RingSettings.FirstRingDelayMax);
}

void ABellTower::ScheduleNextRing(const float DelayMin, const float DelayMax)
{
	UWorld* const World = GetWorld();
	if (not World)
	{
		return;
	}
	const float Minimum = FMath::Min(DelayMin, DelayMax);
	const float Maximum = FMath::Max(DelayMin, DelayMax);
	float Interval;
	if (FRTSNetRole::GetIsNetworkedMatch(World))
	{
		const auto* const Divider = FRTS_Statics::GetRTSLandscapeDivider(this);
		const int32 Seed = IsValid(Divider) ? Divider->GetMapSeed() : 0;
		const FRandomStream Stream(FRTSSeededMapRoll::MakeSeedOfPlace(Seed, GetActorLocation()) + M_NetRing++);
		Interval = Stream.FRandRange(Minimum, Maximum);
	}
	else
	{
		Interval = FMath::FRandRange(Minimum, Maximum);
	}
	const float Delay = FMath::Max(1.f, Interval);
	FTimerDelegate RingDelegate;
	RingDelegate.BindWeakLambda(this, [this]()
	{
		OnRingTimer();
	});
	World->GetTimerManager().SetTimer(M_RingTimerHandle, RingDelegate, Delay, false);
}

void ABellTower::OnRingTimer()
{
	StartPeal();
	ScheduleNextRing(RingSettings.RingIntervalMin, RingSettings.RingIntervalMax);
}

void ABellTower::RingNow()
{
	StartPeal();
}

void ABellTower::StartPeal()
{
	if (M_PealState.bIsRinging || not IsValid(RingSettings.Sound))
	{
		return;
	}
	M_PealState.bIsRinging = true;
	M_PealState.bSoundStarted = false;
	M_PealState.RingTime = -RingSettings.PreRollSeconds;
	M_PealState.LastStrikeIndexPerBell.Init(INDEX_NONE, Bells.Num());
	SetActorTickEnabled(true);
	if (RingSettings.PreRollSeconds <= 0.f)
	{
		StartPealSound();
	}
}

void ABellTower::StartPealSound()
{
	M_PealState.bSoundStarted = true;
	UAudioComponent* const Audio = GetOrCreatePealAudio();
	if (IsValid(Audio))
	{
		Audio->SetWorldLocation(GetActorTransform().TransformPosition(RingSettings.SoundOffset));
		Audio->Play();
	}
	AdvanceClockHands();
	ScatterNearbyCrows();
}

UAudioComponent* ABellTower::GetOrCreatePealAudio()
{
	if (IsValid(M_PealAudio))
	{
		return M_PealAudio;
	}
	UAudioComponent* const Audio = NewObject<UAudioComponent>(this, TEXT("PealAudio"));
	if (not IsValid(Audio))
	{
		return nullptr;
	}
	Audio->bAutoActivate = false;
	Audio->bAutoDestroy = false;
	Audio->SetSound(RingSettings.Sound);
	Audio->SetVolumeMultiplier(RingSettings.Volume);
	Audio->AttenuationSettings = RingSettings.Attenuation;
	if (IsValid(RingSettings.Concurrency))
	{
		Audio->ConcurrencySet.Add(RingSettings.Concurrency);
	}
	Audio->SetUsingAbsoluteLocation(true);
	Audio->RegisterComponent();
	// Bound before the first Play: the component only tracks the playback percent when a listener exists at Play.
	Audio->OnAudioPlaybackPercentNative.AddUObject(this, &ABellTower::OnPealPlaybackPercent);
	M_PealAudio = Audio;
	return Audio;
}

void ABellTower::OnPealPlaybackPercent(const UAudioComponent* AudioComponent, const USoundWave* PlayingWave,
                                       const float Percent)
{
	if (not M_PealState.bIsRinging || not M_PealState.bSoundStarted || not IsValid(RingSettings.Sound))
	{
		return;
	}
	const float Duration = RingSettings.Sound->GetDuration();
	if (Duration <= 0.f || Duration >= INDEFINITELY_LOOPING_DURATION)
	{
		return;
	}
	// The audio clock wins: game-speed changes or a late sound start would otherwise drift the swing off the strikes.
	M_PealState.RingTime = FMath::Clamp(Percent, 0.f, 1.f) * Duration;
}

void ABellTower::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (not M_PealState.bIsRinging)
	{
		SetActorTickEnabled(false);
		return;
	}
	M_PealState.RingTime += DeltaSeconds;
	if (not M_PealState.bSoundStarted && M_PealState.RingTime >= 0.f)
	{
		StartPealSound();
	}
	UpdateBells();
	if (M_PealState.RingTime > RingSettings.LastStrikeSeconds + RingSettings.RingOutSeconds)
	{
		FinishPeal();
	}
}

void ABellTower::FinishPeal()
{
	M_PealState.bIsRinging = false;
	for (int32 BellIndex = 0; BellIndex < M_BellComponents.Num(); ++BellIndex)
	{
		if (IsValid(M_BellComponents[BellIndex]) && M_BellRestRotations.IsValidIndex(BellIndex))
		{
			M_BellComponents[BellIndex]->SetRelativeRotation(M_BellRestRotations[BellIndex]);
		}
	}
	SetActorTickEnabled(false);
}

float ABellTower::GetSwingEnvelope(const float RingTime) const
{
	if (RingTime < 0.f)
	{
		if (RingSettings.PreRollSeconds <= 0.f)
		{
			return 1.f;
		}
		const float Alpha = FMath::Clamp(1.f + RingTime / RingSettings.PreRollSeconds, 0.f, 1.f);
		return FMath::SmoothStep(0.f, 1.f, Alpha);
	}
	if (RingTime <= RingSettings.LastStrikeSeconds)
	{
		return 1.f;
	}
	const float Fade = FMath::Clamp(1.f - (RingTime - RingSettings.LastStrikeSeconds) / RingSettings.RingOutSeconds,
	                                0.f, 1.f);
	return Fade * Fade;
}

float ABellTower::GetBellAngleAtRingTime(const int32 BellIndex, const float RingTime) const
{
	if (not Bells.IsValidIndex(BellIndex) || RingSettings.SwingPeriodSeconds <= 0.f)
	{
		return 0.f;
	}
	const FBellTowerBell& Bell = Bells[BellIndex];
	// cos peaks at the first strike and every half period after it: the bell is at the end of its swing on a strike.
	const float Phase = 2.f * PI * (RingTime - Bell.FirstStrikeSeconds) / RingSettings.SwingPeriodSeconds;
	return Bell.SwingAmplitudeDegrees * GetSwingEnvelope(RingTime) * FMath::Cos(Phase);
}

void ABellTower::UpdateBells()
{
	for (int32 BellIndex = 0; BellIndex < M_BellComponents.Num(); ++BellIndex)
	{
		USceneComponent* const BellComponent = M_BellComponents[BellIndex];
		if (not IsValid(BellComponent) || not M_BellRestRotations.IsValidIndex(BellIndex))
		{
			continue;
		}
		const float AngleRadians = FMath::DegreesToRadians(GetBellAngleAtRingTime(BellIndex, M_PealState.RingTime));
		const FQuat Swing(FVector::XAxisVector, AngleRadians);
		BellComponent->SetRelativeRotation(M_BellRestRotations[BellIndex] * Swing);
		UpdateBellStrikes(BellIndex);
	}
}

void ABellTower::UpdateBellStrikes(const int32 BellIndex)
{
	const FBellTowerBell& Bell = Bells[BellIndex];
	const float StrikeSpacing = RingSettings.SwingPeriodSeconds * 0.5f;
	const float SinceFirst = M_PealState.RingTime - Bell.FirstStrikeSeconds;
	const bool bInStrikeWindow = SinceFirst >= 0.f
		&& M_PealState.RingTime <= RingSettings.LastStrikeSeconds + BellTowerConstants::StrikeCountSlackSeconds;
	if (Bell.SwingAmplitudeDegrees <= 0.f || StrikeSpacing <= 0.f || not bInStrikeWindow
		|| not M_PealState.LastStrikeIndexPerBell.IsValidIndex(BellIndex))
	{
		return;
	}
	const int32 StrikeIndex = FMath::FloorToInt(SinceFirst / StrikeSpacing);
	if (StrikeIndex == M_PealState.LastStrikeIndexPerBell[BellIndex])
	{
		return;
	}
	M_PealState.LastStrikeIndexPerBell[BellIndex] = StrikeIndex;
	SpawnStrikeDust(M_BellComponents[BellIndex]);
}

void ABellTower::SpawnStrikeDust(const USceneComponent* const BellComponent) const
{
	if (not IsValid(RingSettings.StrikeDust) || not IsValid(BellComponent)
		|| FMath::FRand() > RingSettings.StrikeDustChance)
	{
		return;
	}
	const FVector DustLocation = BellComponent->GetComponentLocation() + RingSettings.StrikeDustOffset;
	UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), RingSettings.StrikeDust, DustLocation);
}

void ABellTower::AdvanceClockHands() const
{
	for (int32 HandIndex = 0; HandIndex < M_ClockHandComponents.Num(); ++HandIndex)
	{
		USceneComponent* const Hand = M_ClockHandComponents[HandIndex];
		if (not IsValid(Hand) || not ClockHands.IsValidIndex(HandIndex))
		{
			continue;
		}
		const FQuat Step(FVector::YAxisVector, FMath::DegreesToRadians(ClockHands[HandIndex].DegreesPerRing));
		Hand->SetRelativeRotation(Hand->GetRelativeRotation().Quaternion() * Step);
	}
}

void ABellTower::ScatterNearbyCrows() const
{
	UWorld* const World = GetWorld();
	if (not World || RingSettings.CrowScatterRadius <= 0.f)
	{
		return;
	}
	const FVector TowerLocation = GetActorLocation();
	const float RadiusSquared = FMath::Square(RingSettings.CrowScatterRadius);
	for (TActorIterator<ACrowRoost> It(World); It; ++It)
	{
		ACrowRoost* const Roost = *It;
		if (IsValid(Roost) && FVector::DistSquared2D(Roost->GetActorLocation(), TowerLocation) <= RadiusSquared)
		{
			Roost->ScatterFrom(TowerLocation);
		}
	}
}

// ------------------------------------------------------------------ health and damage stages

float ABellTower::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator,
                             AActor* DamageCauser)
{
	// A client deals no damage here: the host decides. Never 0: weapons treat 0 as a kill.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return DamageAmount;
	}
	if (DamageReduction > 0.f)
	{
		DamageAmount = FMath::Max(0.f, DamageAmount - DamageReduction);
	}
	if (DamageAmount <= 0.f)
	{
		return 0.f;
	}
	const float HealthBefore = Health;
	// The floor keeps HealthAfter above zero, so the hole components always cut a hole and never collapse the mesh.
	Health = FMath::Max(GetHealthFloor(), Health - DamageAmount);
	ForwardDamageToHoleComponents(DamageAmount, DamageEvent, DamageCauser, HealthBefore, Health);
	DropPassedDamageStages();
	return DamageAmount;
}

void ABellTower::OnUnitDies(const ERTSDeathType DeathType)
{
	// Deliberately no Super call: the tower stays standing and keeps ringing.
	Health = FMath::Max(Health, GetHealthFloor());
	DropPassedDamageStages();
}

void ABellTower::DropPassedDamageStages()
{
	const float HealthShare = MaxHealth > 0.f ? Health / MaxHealth : 1.f;
	while (DamageStages.IsValidIndex(M_DamageStagesReached)
		&& HealthShare <= DamageStages[M_DamageStagesReached].HealthShare + BellTowerConstants::StageShareTolerance)
	{
		const int32 StageIndex = M_DamageStagesReached;
		++M_DamageStagesReached;
		if (FRTSPlayerStates::NetworkWorlds && RTSWorldEvent::IsHost(GetWorld()))
		{
			const uint8 State[] = {uint8(M_DamageStagesReached)};
			RTSWorldEvent::Publish(*this, ERTSNetFacet::Stage, M_NetBreakVersion, State, State);
		}
		DropStagePieces(DamageStages[StageIndex]);
	}
}

void ABellTower::DropStagePieces(const FBellTowerDamageStage& Stage, const bool bEffects)
{
	if (Stage.ComponentTag.IsNone())
	{
		return;
	}
	TInlineComponentArray<UPrimitiveComponent*> Primitives(this);
	TArray<UPrimitiveComponent*> Pieces;
	for (UPrimitiveComponent* const Primitive : Primitives)
	{
		if (IsValid(Primitive) && Primitive->ComponentHasTag(Stage.ComponentTag))
		{
			Pieces.Add(Primitive);
		}
	}
	if (Pieces.IsEmpty())
	{
		RTSFunctionLibrary::ReportError("ABellTower " + GetName() + ": no component tagged " +
			Stage.ComponentTag.ToString());
		return;
	}
	// Staged: dropping a piece detaches it, which would change the component list mid-iteration.
	for (UPrimitiveComponent* const Piece : Pieces)
	{
		if (not bEffects)
		{
			Piece->SetVisibility(false, true);
			Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			continue;
		}
		DropPiece(Piece);
	}
}

void ABellTower::DropPiece(UPrimitiveComponent* const Piece)
{
	const FVector TowerAxis = GetActorLocation();
	const FVector PieceCentre = Piece->Bounds.Origin;
	PlayBreakEffects(PieceCentre);
	Piece->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	Piece->SetMobility(EComponentMobility::Movable);
	// Lands on the ground and the walls only: no unit, projectile or trace ever meets a falling piece.
	Piece->SetCollisionObjectType(ECC_PhysicsBody);
	Piece->SetCollisionResponseToAllChannels(ECR_Ignore);
	Piece->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Piece->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	Piece->SetSimulatePhysics(true);
	if (not Piece->IsSimulatingPhysics())
	{
		// No simple collision on the mesh: it cannot fall, so it just goes.
		RTSFunctionLibrary::ReportError("ABellTower " + GetName() + ": " + Piece->GetName() +
			" cannot simulate physics (no simple collision?); hidden instead.");
		Piece->SetVisibility(false, true);
		Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		return;
	}
	FVector Outward = (PieceCentre - TowerAxis).GetSafeNormal2D();
	if (Outward.IsNearlyZero())
	{
		Outward = FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), 0.f).GetSafeNormal();
	}
	Piece->SetPhysicsLinearVelocity(Outward * DropSettings.OutwardSpeed + FVector::UpVector * DropSettings.UpSpeed);
	Piece->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * DropSettings.SpinDegreesPerSecond);
	UWorld* const World = GetWorld();
	if (not World)
	{
		return;
	}
	FTimerHandle SettleHandle;
	FTimerDelegate SettleDelegate;
	const TWeakObjectPtr<UPrimitiveComponent> WeakPiece(Piece);
	SettleDelegate.BindWeakLambda(this, [this, WeakPiece]()
	{
		SettlePiece(WeakPiece);
	});
	World->GetTimerManager().SetTimer(SettleHandle, SettleDelegate, DropSettings.SettleSeconds, false);
}

void ABellTower::SettlePiece(const TWeakObjectPtr<UPrimitiveComponent> WeakPiece) const
{
	if (not WeakPiece.IsValid())
	{
		return;
	}
	UPrimitiveComponent* const Piece = WeakPiece.Get();
	Piece->SetSimulatePhysics(false);
	Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// Bounds, not the component location: a piece's pivot is the tower origin, metres away from its stone.
	if (FVector::Dist2D(Piece->Bounds.Origin, GetActorLocation()) > DropSettings.MaxDriftCm)
	{
		Piece->SetVisibility(false, true);
	}
}

void ABellTower::PlayBreakEffects(const FVector& WorldLocation) const
{
	if (IsValid(DropSettings.BreakEffect))
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), DropSettings.BreakEffect, WorldLocation);
	}
	if (IsValid(DropSettings.BreakSound))
	{
		UGameplayStatics::PlaySoundAtLocation(this, DropSettings.BreakSound, WorldLocation, FRotator::ZeroRotator, 1.f,
		                                      1.f, 0.f, DropSettings.BreakSoundAttenuation);
	}
}
