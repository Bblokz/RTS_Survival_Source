// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertDummy.h"
#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "NiagaraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "TimerManager.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace VelbertDummyConstants
{
	constexpr int32 MaxLamps = 4;
	constexpr float StepSeconds = 0.05f;
	constexpr float SwitchSeconds = 1.4f;
	constexpr float CoolSeconds = 50.f;
	// Ember glow while it burns and what is left of it in the ashes.
	constexpr float HeatFresh = 1.f;
	constexpr float HeatRest = 0.35f;
	// Share of the burn at which the frame begins to fold in on itself.
	constexpr float FoldStart = 0.72f;
	// The lamps burst in the first part of the fire.
	constexpr float LampsOutAt = 0.06f;
	constexpr float SoundFadeSeconds = 4.f;
}

AVelbertDummy::AVelbertDummy(const FObjectInitializer& ObjectInitializer)
	: ADestructableEnvActor(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;
	DummyRoot = CreateDefaultSubobject<USceneComponent>(TEXT("DummyRoot"));
	SetRootComponent(DummyRoot);
	StaticMesh = FVelbertDecoyProps::CreateMesh(*this, DummyRoot, TEXT("StaticMesh"));
	PlotMesh = FVelbertDecoyProps::CreateMesh(*this, DummyRoot, TEXT("PlotMesh"));
	BurntMesh = FVelbertDecoyProps::CreateMesh(*this, DummyRoot, TEXT("BurntMesh"));
	for (int32 Index = 0; Index < VelbertDummyConstants::MaxLamps; ++Index)
	{
		Lights.Add(FVelbertDecoyProps::CreateLamp(*this, DummyRoot, *FString::Printf(TEXT("Lamp%d"), Index)));
	}
	FireLight = FVelbertDecoyProps::CreateLamp(*this, DummyRoot, TEXT("FireLight"));
	FWarsawVaultProps::CreateNavBoxes(*this, DummyRoot, NavBoxes);
}

void AVelbertDummy::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	StaticMesh->SetStaticMesh(StandingAsset);
	PlotMesh->SetStaticMesh(PlotAsset);
	BurntMesh->SetStaticMesh(BurntAsset);
	WriteFixedLook();
	FVelbertDecoyProps::ApplyLamps(Lamps, Lights);
	FVelbertDecoyProps::ApplyLamps({FireLamp}, {FireLight});
	FWarsawVaultProps::ApplyNavBlocks(NavBlocks, NavBoxes);
	ShowRest();
}

void AVelbertDummy::BeginPlay()
{
	Super::BeginPlay();
	M_FullHealth = Health;
	WriteFixedLook();
	SetupCollision();
	ShowRest();
	if (M_State == EVelbertDummyState::Burnt)
	{
		StartSmoulder();
	}
}

void AVelbertDummy::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopChange();
	FWarsawVaultProps::StopLoops(M_Loops);
	Super::EndPlay(EndPlayReason);
}

void AVelbertDummy::SetVelbertState_Implementation(const int32 State, const bool bInstant)
{
	if (State < static_cast<int32>(EVelbertDummyState::EmptyPlot) || State > static_cast<int32>(EVelbertDummyState::Burnt))
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Dummy %s has no state %d."), *GetName(), State));
		return;
	}
	const EVelbertDummyState NewState = static_cast<EVelbertDummyState>(State);
	if (NewState == M_State)
	{
		return;
	}
	const bool bAtOnce = bInstant || not HasActorBegunPlay();
	if (NewState == EVelbertDummyState::Burnt && not bAtOnce)
	{
		// Burns like from a shell; OnUnitDies sets the state.
		OnUnitDies(ERTSDeathType::Kinetic);
		return;
	}
	const EVelbertDummyState OldState = M_State;
	if (bAtOnce || OldState == EVelbertDummyState::Burnt || NewState == EVelbertDummyState::EmptyPlot)
	{
		Rebuild(NewState);
		return;
	}
	M_State = NewState;
	if (OldState == EVelbertDummyState::EmptyPlot)
	{
		SetupCollision();
		StartChange(EChange::Raising, RaiseSeconds);
	}
	else if (M_Change != EChange::Raising)
	{
		StartChange(EChange::Switching, VelbertDummyConstants::SwitchSeconds);
	}
	OnVelbertStateChanged.Broadcast(M_State, bInstant);
}

void AVelbertDummy::OnUnitDies(const ERTSDeathType DeathType)
{
	if (M_State == EVelbertDummyState::Burnt)
	{
		return;
	}
	const bool bWasPlot = M_State == EVelbertDummyState::EmptyPlot;
	M_State = EVelbertDummyState::Burnt;
	Super::OnUnitDies(DeathType);
	StaticMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (bWasPlot)
	{
		// Nothing stood here that could burn down: the bursts hide the change to the burnt look.
		ShowRest();
		StartSmoulder();
		for (const FWarsawPropEffect& Burst : FireBursts)
		{
			FWarsawVaultProps::PlayOnce(*this, Burst, SoundAttenuation, SoundConcurrency);
		}
	}
	else
	{
		StartFire();
	}
	constexpr bool bInstant = false;
	OnVelbertStateChanged.Broadcast(M_State, bInstant);
}

float AVelbertDummy::TakeDamage(const float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator,
                                AActor* DamageCauser)
{
	if (M_State == EVelbertDummyState::EmptyPlot || M_State == EVelbertDummyState::Burnt)
	{
		return 0.f;
	}
	if (IsUnitAlive())
	{
		return Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	}
	// The engine's death flag has no way back, so the base class ignores hits on a dummy that a checkpoint raised again.
	Health -= FMath::Max(0.f, DamageAmount - DamageReduction);
	if (Health <= 0.f)
	{
		OnUnitDies(ERTSDeathType::Kinetic);
	}
	return DamageAmount;
}

void AVelbertDummy::WriteFixedLook()
{
	M_Phase = FVelbertDecoyProps::GetPhase(*this);
	for (UStaticMeshComponent* const Mesh : {StaticMesh.Get(), PlotMesh.Get(), BurntMesh.Get()})
	{
		FVelbertDecoyProps::WriteFixedData(*Mesh, Wear, M_Phase);
	}
}

void AVelbertDummy::ShowRest()
{
	const bool bIsPlot = M_State == EVelbertDummyState::EmptyPlot;
	const bool bIsBurnt = M_State == EVelbertDummyState::Burnt;
	PlotMesh->SetVisibility(bIsPlot);
	StaticMesh->SetVisibility(not bIsPlot && not bIsBurnt);
	BurntMesh->SetVisibility(bIsBurnt);
	M_Glow = M_State == EVelbertDummyState::Lit ? 1.f : 0.f;
	M_Raise = 1.f;
	FVelbertDecoyLook Look;
	Look.Glow = M_Glow;
	Look.Heat = bIsBurnt ? VelbertDummyConstants::HeatRest : 0.f;
	for (UStaticMeshComponent* const Mesh : {StaticMesh.Get(), PlotMesh.Get(), BurntMesh.Get()})
	{
		FVelbertDecoyProps::WriteLook(*Mesh, Look);
		FVelbertDecoyProps::SetShadowsFollow(*Mesh, false);
	}
	FVelbertDecoyProps::DimLamps(Lamps, Lights, M_Glow);
	FVelbertDecoyProps::DimLamps({FireLamp}, {FireLight}, 0.f);
}

void AVelbertDummy::SetupCollision()
{
	if (M_State == EVelbertDummyState::EmptyPlot || M_State == EVelbertDummyState::Burnt)
	{
		StaticMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		return;
	}
	constexpr bool bOverlapTanks = false;
	SetupComponentCollisions({StaticMesh}, {}, bOverlapTanks);
}

void AVelbertDummy::StopChange()
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_StepTimer);
	}
	M_Change = EChange::None;
	if (IsValid(M_FireSound))
	{
		constexpr float Silent = 0.f;
		M_FireSound->FadeOut(VelbertDummyConstants::SoundFadeSeconds, Silent);
	}
	M_FireSound = nullptr;
}

void AVelbertDummy::StartChange(const EChange NewChange, const float Seconds)
{
	StopChange();
	M_Change = NewChange;
	M_ChangeSeconds = FMath::Max(Seconds, VelbertDummyConstants::StepSeconds);
	M_ChangeTime = 0.f;
	M_GlowFrom = M_Glow;
	M_NextLoop = 0;
	M_NextBurst = 0;
	M_NextRaiseEffect = 0;
	const bool bMoves = NewChange == EChange::Raising || NewChange == EChange::Burning;
	FVelbertDecoyProps::SetShadowsFollow(*StaticMesh, bMoves);
	constexpr bool bLoop = true;
	GetWorldTimerManager().SetTimer(M_StepTimer, this, &AVelbertDummy::OnChangeStep, VelbertDummyConstants::StepSeconds, bLoop);
	OnChangeStep();
}

void AVelbertDummy::OnChangeStep()
{
	const float Alpha = FMath::Min(M_ChangeTime / M_ChangeSeconds, 1.f);
	switch (M_Change)
	{
	case EChange::Raising: StepRaise(Alpha); break;
	case EChange::Switching: StepSwitch(Alpha); break;
	case EChange::Burning: StepBurn(Alpha); break;
	case EChange::Cooling: StepCool(Alpha); break;
	default: break;
	}
	M_ChangeTime += VelbertDummyConstants::StepSeconds;
	if (Alpha >= 1.f)
	{
		OnChangeDone();
	}
}

void AVelbertDummy::OnChangeDone()
{
	const EChange Done = M_Change;
	StopChange();
	if (Done == EChange::Raising)
	{
		ShowRest();
		return;
	}
	if (Done != EChange::Burning)
	{
		return;
	}
	ShowRest();
	FWarsawVaultProps::StopLoops(M_Loops);
	StartSmoulder();
	StartChange(EChange::Cooling, VelbertDummyConstants::CoolSeconds);
}

void AVelbertDummy::StepRaise(const float Alpha)
{
	// Poles first, the cloth is hoisted after them: the material splits the one number.
	StaticMesh->SetVisibility(true);
	constexpr float PlotGoneAt = 0.5f;
	PlotMesh->SetVisibility(Alpha < PlotGoneAt);
	FVelbertDecoyLook Look;
	constexpr float Ease = 1.6f;
	M_Raise = FMath::InterpEaseInOut(0.f, 1.f, Alpha, Ease);
	Look.Raise = M_Raise;
	const bool bIsLit = M_State == EVelbertDummyState::Lit;
	constexpr float LampsOnAt = 0.9f;
	Look.Glow = bIsLit ? FVelbertDecoyProps::GetFlicker((Alpha - LampsOnAt) / (1.f - LampsOnAt), M_Phase) : 0.f;
	WriteStandingLook(Look);
	PlayDue(RaiseEffects, M_NextRaiseEffect, M_ChangeTime);
}

void AVelbertDummy::StepSwitch(const float Alpha)
{
	FVelbertDecoyLook Look;
	Look.Glow = M_State == EVelbertDummyState::Lit
		            ? FMath::Max(M_GlowFrom, FVelbertDecoyProps::GetFlicker(Alpha, M_Phase))
		            : M_GlowFrom * FMath::Square(1.f - Alpha);
	WriteStandingLook(Look);
}

void AVelbertDummy::StepBurn(const float Alpha)
{
	using namespace VelbertDummyConstants;
	FVelbertDecoyLook Look;
	Look.Raise = M_Raise;
	Look.Heat = HeatFresh;
	Look.Glow = Alpha < LampsOutAt ? M_GlowFrom * (1.f - Alpha / LampsOutAt) : 0.f;
	Look.Burn = FMath::Min(Alpha / FoldStart, 1.f);
	const float Fold = FMath::Max(0.f, (Alpha - FoldStart) / (1.f - FoldStart));
	Look.Fold = Fold * Fold;
	WriteStandingLook(Look);
	// The heap grows inside while the frame sinks into it.
	const bool bHeapShows = Alpha >= FoldStart;
	BurntMesh->SetVisibility(bHeapShows);
	FVelbertDecoyLook Heap;
	Heap.Heat = HeatFresh;
	Heap.Raise = FMath::Sqrt(Fold);
	FVelbertDecoyProps::WriteLook(*BurntMesh, Heap);

	constexpr float FlickerSpeed = 11.f;
	const float Flicker = 0.82f + 0.18f * FMath::PerlinNoise1D(M_ChangeTime * FlickerSpeed + M_Phase);
	constexpr float FullFireAt = 0.25f;
	const float FireSize = FMath::Min(Alpha / FullFireAt, 1.f) * (1.f - 0.6f * Fold);
	FVelbertDecoyProps::DimLamps({FireLamp}, {FireLight}, FireSize * Flicker);

	while (FireLoops.IsValidIndex(M_NextLoop) && FireLoops[M_NextLoop].Delay <= Alpha)
	{
		if (UNiagaraComponent* const Loop = FWarsawVaultProps::StartLoop(FireLoops[M_NextLoop], DummyRoot))
		{
			M_Loops.Add(Loop);
		}
		++M_NextLoop;
	}
	PlayDue(FireBursts, M_NextBurst, Alpha);
}

void AVelbertDummy::StepCool(const float Alpha)
{
	using namespace VelbertDummyConstants;
	FVelbertDecoyLook Look;
	Look.Heat = FMath::Lerp(HeatFresh, HeatRest, Alpha);
	FVelbertDecoyProps::WriteLook(*BurntMesh, Look);
	constexpr float LightLeft = 0.4f;
	FVelbertDecoyProps::DimLamps({FireLamp}, {FireLight}, LightLeft * FMath::Square(1.f - Alpha));
}

void AVelbertDummy::PlayDue(const TArray<FWarsawPropEffect>& Effects, int32& InOutNext, const float Now)
{
	while (Effects.IsValidIndex(InOutNext) && Effects[InOutNext].Delay <= Now)
	{
		FWarsawVaultProps::PlayOnce(*this, Effects[InOutNext], SoundAttenuation, SoundConcurrency);
		++InOutNext;
	}
}

void AVelbertDummy::StartFire()
{
	// A dummy hit while it goes up burns at the height it has reached.
	StaticMesh->SetVisibility(true);
	PlotMesh->SetVisibility(false);
	StartChange(EChange::Burning, BurnSeconds);
	if (not IsValid(FireSound))
	{
		return;
	}
	constexpr bool bStopWithOwner = true;
	constexpr float Volume = 1.f;
	constexpr float Pitch = 1.f;
	constexpr float StartTime = 0.f;
	const FVector Middle(0.f, 0.f, 300.f);
	M_FireSound = UGameplayStatics::SpawnSoundAttached(FireSound, DummyRoot, NAME_None, Middle, EAttachLocation::KeepRelativeOffset,
	                                                   bStopWithOwner, Volume, Pitch, StartTime, SoundAttenuation, SoundConcurrency);
}

void AVelbertDummy::StartSmoulder()
{
	for (const FWarsawPropEffect& Effect : SmoulderLoops)
	{
		if (UNiagaraComponent* const Loop = FWarsawVaultProps::StartLoop(Effect, DummyRoot))
		{
			M_Loops.Add(Loop);
		}
	}
}

void AVelbertDummy::Rebuild(const EVelbertDummyState NewState)
{
	StopChange();
	FWarsawVaultProps::StopLoops(M_Loops);
	M_State = NewState;
	if (HasActorBegunPlay())
	{
		if (NewState != EVelbertDummyState::Burnt)
		{
			Health = M_FullHealth;
			if (UWallHoleDamageComponent* const Holes = FindComponentByClass<UWallHoleDamageComponent>())
			{
				Holes->ClearAllDamage();
			}
		}
		SetupCollision();
	}
	ShowRest();
	if (NewState == EVelbertDummyState::Burnt && HasActorBegunPlay())
	{
		StartSmoulder();
	}
	constexpr bool bInstant = true;
	OnVelbertStateChanged.Broadcast(M_State, bInstant);
}

void AVelbertDummy::WriteStandingLook(const FVelbertDecoyLook& Look)
{
	M_Glow = Look.Glow;
	FVelbertDecoyProps::WriteLook(*StaticMesh, Look);
	FVelbertDecoyProps::DimLamps(Lamps, Lights, M_Glow);
}
