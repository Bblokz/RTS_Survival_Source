// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertMill.h"

#include "TimerManager.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Environment/Velbert/Workshop/VelbertWorkshopParts.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace VelbertMillConstants
{
	// In the order of EVelbertMillState.
	const FName LookTags[] = {TEXT("Lit"), TEXT("Dark"), TEXT("Destroyed")};
	const FName BurningTag = TEXT("Burning");

	constexpr float BurnFadeSeconds = 12.f;
	constexpr float BurnFadeStepSeconds = 0.2f;
}

AVelbertMill::AVelbertMill(const FObjectInitializer& ObjectInitializer)
	: ADestructableEnvActor(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;
	PrimaryActorTick.bStartWithTickEnabled = false;
	MillRoot = CreateDefaultSubobject<USceneComponent>(TEXT("MillRoot"));
	SetRootComponent(MillRoot);
	StaticMesh = FWarsawVaultProps::CreateMesh(*this, MillRoot, TEXT("StaticMesh"));
	LitMesh = FWarsawVaultProps::CreateMesh(*this, MillRoot, TEXT("LitMesh"));
	DarkMesh = FWarsawVaultProps::CreateMesh(*this, MillRoot, TEXT("DarkMesh"));
	RuinMesh = FWarsawVaultProps::CreateMesh(*this, MillRoot, TEXT("RuinMesh"));
	// Only the house itself is hit; the rest is look.
	LitMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DarkMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RuinMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FWarsawVaultProps::CreateNavBoxes(*this, MillRoot, NavBoxes);
}

void AVelbertMill::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	FWarsawVaultProps::ApplyNavBlocks(NavBlocks, NavBoxes);
	constexpr bool bInstant = true;
	ShowState(bInstant);
	StopBurning(bInstant);
}

void AVelbertMill::BeginPlay()
{
	Super::BeginPlay();
	M_FullHealth = Health;
	SetupCollision();
	constexpr bool bInstant = true;
	ShowState(bInstant);
	StopBurning(bInstant);
}

void AVelbertMill::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearAllTimersForObject(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AVelbertMill::SetVelbertState_Implementation(const int32 State, const bool bInstant)
{
	if (State < static_cast<int32>(EVelbertMillState::Lit) || State > static_cast<int32>(EVelbertMillState::Destroyed))
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Velbert mill %s has no state %d."), *GetName(), State));
		return;
	}
	const EVelbertMillState NewState = static_cast<EVelbertMillState>(State);
	if (NewState == M_State)
	{
		return;
	}
	if (NewState != EVelbertMillState::Destroyed)
	{
		SwitchLight(NewState, bInstant);
		return;
	}
	if (not bInstant && HasActorBegunPlay())
	{
		// Falls like from a shell; OnUnitDies sets the state.
		OnUnitDies(ERTSDeathType::Kinetic);
		return;
	}
	M_State = NewState;
	// Nobody may aim at a ruin that never died from damage.
	SetUnitDying();
	ShowRuin(bInstant);
	OnVelbertStateChanged.Broadcast(M_State, bInstant);
}

void AVelbertMill::SwitchLight(const EVelbertMillState NewState, const bool bInstant)
{
	if (M_State == EVelbertMillState::Destroyed)
	{
		// The blackout switch reaches all mills; only a checkpoint builds one up again.
		if (not bInstant)
		{
			return;
		}
		Restore(NewState);
		return;
	}
	M_State = NewState;
	ShowState(bInstant);
	OnVelbertStateChanged.Broadcast(M_State, bInstant);
	if (bInstant || not HasActorBegunPlay())
	{
		return;
	}
	const FWarsawPropEffect& Effect = NewState == EVelbertMillState::Dark ? CoversDown : CoversUp;
	FWarsawVaultProps::PlayOnce(*this, Effect, SoundAttenuation, SoundConcurrency);
}

void AVelbertMill::OnUnitDies(const ERTSDeathType DeathType)
{
	if (M_State == EVelbertMillState::Destroyed)
	{
		return;
	}
	M_State = EVelbertMillState::Destroyed;
	StartFall();
	Super::OnUnitDies(DeathType);
	constexpr bool bInstant = false;
	OnVelbertStateChanged.Broadcast(M_State, bInstant);
}

float AVelbertMill::TakeDamage(const float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator,
                               AActor* DamageCauser)
{
	const bool bWasRebuiltByCheckpoint = not IsUnitAlive() && M_State != EVelbertMillState::Destroyed;
	if (not bWasRebuiltByCheckpoint)
	{
		return Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	}
	// The engine's death flag has no way back, so the base class ignores hits on a mill that a checkpoint rebuilt.
	Health -= FMath::Max(0.f, DamageAmount - DamageReduction);
	if (Health <= 0.f)
	{
		OnUnitDies(ERTSDeathType::Kinetic);
	}
	return DamageAmount;
}

void AVelbertMill::ShowState(const bool bInstant)
{
	StaticMesh->SetVisibility(not bM_IsRuinShown);
	RuinMesh->SetVisibility(bM_IsRuinShown);
	// While the mill is falling its lights are already out, its walls still stand.
	LitMesh->SetVisibility(M_State == EVelbertMillState::Lit);
	DarkMesh->SetVisibility(not bM_IsRuinShown && M_State != EVelbertMillState::Lit);
	if (bM_IsRuinShown)
	{
		StaticMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	// The parts in the Blueprint; those of the ruin wait for the ruin.
	const bool bIsFalling = M_State == EVelbertMillState::Destroyed && not bM_IsRuinShown;
	const int32 Look = bIsFalling ? static_cast<int32>(EVelbertMillState::Dark) : static_cast<int32>(M_State);
	FVelbertWorkshopParts::ShowLook(*this, VelbertMillConstants::LookTags, Look, bInstant);
}

void AVelbertMill::SetupCollision()
{
	if (bM_IsRuinShown)
	{
		return;
	}
	constexpr bool bOverlapTanks = false;
	SetupComponentCollisions({StaticMesh}, {}, bOverlapTanks);
}

void AVelbertMill::StartFall()
{
	constexpr bool bInstant = false;
	ShowState(bInstant);
	const UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	constexpr bool bLoop = false;
	M_BlastTimers.Reset();
	for (int32 BlastIndex = 0; BlastIndex < Blasts.Num(); ++BlastIndex)
	{
		if (Blasts[BlastIndex].Delay <= 0.f)
		{
			PlayBlast(BlastIndex);
			continue;
		}
		FTimerHandle& Timer = M_BlastTimers.AddDefaulted_GetRef();
		const FTimerDelegate OnBlast = FTimerDelegate::CreateUObject(this, &AVelbertMill::PlayBlast, BlastIndex);
		World->GetTimerManager().SetTimer(Timer, OnBlast, Blasts[BlastIndex].Delay, bLoop);
	}
	if (SwapDelay <= 0.f)
	{
		ShowRuin(bInstant);
		return;
	}
	const FTimerDelegate OnSwap = FTimerDelegate::CreateUObject(this, &AVelbertMill::ShowRuin, bInstant);
	World->GetTimerManager().SetTimer(M_SwapTimer, OnSwap, SwapDelay, bLoop);
}

void AVelbertMill::PlayBlast(const int32 BlastIndex)
{
	if (not Blasts.IsValidIndex(BlastIndex))
	{
		return;
	}
	FWarsawVaultProps::PlayOnce(*this, Blasts[BlastIndex], SoundAttenuation, SoundConcurrency);
}

void AVelbertMill::ShowRuin(const bool bInstant)
{
	bM_IsRuinShown = true;
	ShowState(bInstant);
	if (not bInstant)
	{
		StartBurning();
	}
}

void AVelbertMill::StartBurning()
{
	using namespace VelbertMillConstants;
	UWorld* const World = GetWorld();
	if (not IsValid(World) || BurnSeconds <= 0.f)
	{
		return;
	}
	bM_IsBurning = true;
	M_BurnLightShare = 1.f;
	constexpr bool bShow = true;
	constexpr bool bInstant = false;
	FVelbertWorkshopParts::ShowTagged(*this, BurningTag, bShow, bInstant);
	constexpr bool bLoop = true;
	const float SecondsToFade = FMath::Max(BurnFadeStepSeconds, BurnSeconds - BurnFadeSeconds);
	World->GetTimerManager().SetTimer(M_BurnTimer, this, &AVelbertMill::DimBurningLights, BurnFadeStepSeconds, bLoop, SecondsToFade);
}

void AVelbertMill::DimBurningLights()
{
	using namespace VelbertMillConstants;
	M_BurnLightShare -= BurnFadeStepSeconds / BurnFadeSeconds;
	if (M_BurnLightShare <= 0.f)
	{
		// What is still in the air finishes.
		constexpr bool bInstant = false;
		StopBurning(bInstant);
		return;
	}
	FVelbertWorkshopParts::SetLightShare(*this, BurningTag, M_BurnLightShare);
}

void AVelbertMill::StopBurning(const bool bInstant)
{
	using namespace VelbertMillConstants;
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_BurnTimer);
	}
	bM_IsBurning = false;
	constexpr bool bShow = false;
	FVelbertWorkshopParts::ShowTagged(*this, BurningTag, bShow, bInstant);
	// Ready for the next fall after a checkpoint.
	constexpr float FullShare = 1.f;
	FVelbertWorkshopParts::SetLightShare(*this, BurningTag, FullShare);
}

void AVelbertMill::Restore(const EVelbertMillState NewState)
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearAllTimersForObject(this);
	}
	M_State = NewState;
	bM_IsRuinShown = false;
	if (HasActorBegunPlay())
	{
		Health = M_FullHealth;
		SetupCollision();
	}
	constexpr bool bInstant = true;
	ShowState(bInstant);
	StopBurning(bInstant);
	OnVelbertStateChanged.Broadcast(M_State, bInstant);
}
