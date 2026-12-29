// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertLivingProp.h"

#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/LightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "RTS_Survival/Collapse/CollapseFXParameters.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"
#include "TimerManager.h"
#include "VelbertLivingSubsystem.h"

namespace VelbertLivingPropConstants
{
	constexpr float FadeInSeconds = 0.25f;
	constexpr float FadeOutSeconds = 0.4f;
	// The loop goes on a little beyond the distance at which it starts, so that it does not flutter at the edge.
	constexpr float KeepFactor = 1.12f;
	// A wreck's fire sinks in this many steps; the shader fades between them.
	constexpr int32 BurnSteps = 4;
	const FVector DustOffset = FVector(0.0, 0.0, 40.0);
}

AVelbertLivingProp::AVelbertLivingProp(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	MainMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MainMesh"));
	MainMesh->SetupAttachment(RootComponent);
	MainMesh->SetCanEverAffectNavigation(false);
	MainMesh->SetGenerateOverlapEvents(false);
	MainMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MainMesh->SetReceivesDecals(false);
	Sound = CreateDefaultSubobject<UAudioComponent>(TEXT("Sound"));
	Sound->SetupAttachment(RootComponent);
	Sound->bAutoActivate = false;
	NavBlock = CreateDefaultSubobject<UBoxComponent>(TEXT("NavBlock"));
	NavBlock->SetupAttachment(RootComponent);
	NavBlock->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NavBlock->SetGenerateOverlapEvents(false);
	NavBlock->SetCanEverAffectNavigation(false);
}

void AVelbertLivingProp::BeginPlay()
{
	Super::BeginPlay();
	if (not GetIsValidMainMesh())
	{
		return;
	}
	if (PhaseSeconds < 0.f)
	{
		PhaseSeconds = FMath::FRandRange(0.f, VelbertLivingClock::LoopSeconds);
	}
	M_Motion.Start(*MainMesh, PhaseSeconds, GetWorld()->GetTimeSeconds());
	ApplyLook(DefaultLook, true);
	BeginPlay_SetupFalling();
	BeginPlay_SetupHost();
}

void AVelbertLivingProp::BeginPlay_SetupFalling()
{
	if (not bCanBeHit)
	{
		return;
	}
	SetupComponentCollisions({MainMesh}, {}, true);
	ConfigureVerticalCollapse(MainMesh, Fall.TipSpeedScale, Fall.Sound, Fall.Attenuation, Fall.Concurrency);
	SetupCrushDestructionOverlap(MainMesh, Fall.CrushedBy, ECrushDeathType::VerticalCollapse);
}

void AVelbertLivingProp::BeginPlay_SetupHost()
{
	if (UVelbertLivingSubsystem* const Living = GetWorld()->GetSubsystem<UVelbertLivingSubsystem>())
	{
		Living->RegisterProp(this);
	}
	if (not IsValid(HangsOn))
	{
		return;
	}
	HangsOn->OnDestroyed.AddUniqueDynamic(this, &AVelbertLivingProp::OnHangsOnDestroyed);
	if (ADestructableEnvActor* const House = Cast<ADestructableEnvActor>(HangsOn))
	{
		M_HangsOnDiedHandle = House->OnDestructableEnvActorDied.AddUObject(this, &AVelbertLivingProp::OnHangsOnDied);
	}
}

void AVelbertLivingProp::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ADestructableEnvActor* const House = Cast<ADestructableEnvActor>(HangsOn);
	if (IsValid(House))
	{
		House->OnDestructableEnvActorDied.Remove(M_HangsOnDiedHandle);
	}
	const UWorld* const World = GetWorld();
	UVelbertLivingSubsystem* const Living = World ? World->GetSubsystem<UVelbertLivingSubsystem>() : nullptr;
	if (Living != nullptr)
	{
		Living->UnregisterProp(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AVelbertLivingProp::ApplyHostState(const int32 State, const bool bInstant)
{
	if (bM_IsFalling || not GetIsValidMainMesh())
	{
		return;
	}
	const FVelbertLivingLook* const Look = LookPerHostState.Find(State);
	StopBurningDown();
	ApplyLook(Look != nullptr ? *Look : DefaultLook, bInstant);
	StartBurningDown(bInstant);
}

void AVelbertLivingProp::StartBurningDown(const bool bInstant)
{
	const bool bBurnsOnWreck = M_Look.bIsVisible && M_Look.bHasEffects && M_Look.Soot > 0.f;
	if (not bBurnsOnWreck)
	{
		return;
	}
	if (bInstant)
	{
		ShowBurntOut(true);
		return;
	}
	M_BurnStepsLeft = VelbertLivingPropConstants::BurnSteps;
	GetWorldTimerManager().SetTimer(M_BurnTimer, this, &AVelbertLivingProp::OnBurnStep,
	                                BurnDownSeconds / VelbertLivingPropConstants::BurnSteps, true);
}

void AVelbertLivingProp::StopBurningDown()
{
	M_BurnStepsLeft = 0;
	GetWorldTimerManager().ClearTimer(M_BurnTimer);
}

void AVelbertLivingProp::OnBurnStep()
{
	--M_BurnStepsLeft;
	if (M_BurnStepsLeft <= 0 || not GetIsValidMainMesh())
	{
		StopBurningDown();
		ShowBurntOut(false);
		return;
	}
	const float Share = static_cast<float>(M_BurnStepsLeft) / VelbertLivingPropConstants::BurnSteps;
	M_Motion.SetGlow(*MainMesh, M_Look.Glow * Share, GetWorld()->GetTimeSeconds(), false);
	SetLightShare(Share);
}

void AVelbertLivingProp::ShowBurntOut(const bool bInstant)
{
	FVelbertLivingLook BurntOut = M_Look;
	BurntOut.bRuns = false;
	BurntOut.bSounds = false;
	BurntOut.bHasEffects = false;
	BurntOut.Glow = 0.f;
	ApplyLook(BurntOut, bInstant);
}

void AVelbertLivingProp::SetLightShare(const float Share) const
{
	TInlineComponentArray<ULightComponent*> Lights(this);
	for (ULightComponent* const Light : Lights)
	{
		const ULightComponent* const Full = Cast<ULightComponent>(Light->GetArchetype());
		if (Full != nullptr)
		{
			Light->SetIntensity(Full->Intensity * Share);
		}
	}
}

void AVelbertLivingProp::ApplyLook(const FVelbertLivingLook& Look, const bool bInstant)
{
	M_Look = Look;
	const double Now = GetWorld()->GetTimeSeconds();
	MainMesh->SetVisibility(Look.bIsVisible);
	M_Motion.SetRuns(*MainMesh, Look.bRuns, Now, bInstant);
	M_Motion.SetGlow(*MainMesh, Look.Glow, Now, bInstant);
	MainMesh->SetCustomPrimitiveDataFloat(VelbertLivingSlots::Soot, Look.Soot);
	ShowEffects(Look.bHasEffects && Look.bIsVisible, bInstant);
	if (not Look.bSounds && Sound->IsPlaying())
	{
		Sound->FadeOut(VelbertLivingPropConstants::FadeOutSeconds, 0.f);
	}
}

void AVelbertLivingProp::ShowEffects(const bool bShow, const bool bInstant) const
{
	TInlineComponentArray<UNiagaraComponent*> Effects(this);
	for (UNiagaraComponent* const Effect : Effects)
	{
		if (bShow)
		{
			Effect->Activate();
		}
		else if (bInstant)
		{
			Effect->DeactivateImmediate();
		}
		else
		{
			Effect->Deactivate();
		}
	}
	SetLightShare(1.f);
	TInlineComponentArray<ULightComponent*> Lights(this);
	for (ULightComponent* const Light : Lights)
	{
		Light->SetVisibility(bShow);
	}
}

void AVelbertLivingProp::UpdateSound(const bool bHasPlayer, const FVector& Ear)
{
	if (bM_IsFalling || not IsValid(Sound) || not IsValid(Sound->Sound))
	{
		return;
	}
	const bool bIsPlaying = Sound->IsPlaying();
	const float Reach = HearDistance * (bIsPlaying ? VelbertLivingPropConstants::KeepFactor : 1.f);
	const bool bIsNear = FVector::DistSquared(Ear, Sound->GetComponentLocation()) < FMath::Square(Reach);
	const bool bIsWanted = bHasPlayer && bIsNear && M_Look.bSounds && M_Look.bIsVisible;
	if (bIsWanted == bIsPlaying)
	{
		return;
	}
	if (bIsWanted)
	{
		Sound->FadeIn(VelbertLivingPropConstants::FadeInSeconds, 1.f, GetLoopSecond());
		return;
	}
	Sound->FadeOut(VelbertLivingPropConstants::FadeOutSeconds, 0.f);
}

bool AVelbertLivingProp::GetIsSounding() const
{
	return IsValid(Sound) && Sound->IsPlaying();
}

float AVelbertLivingProp::GetLoopSecond() const
{
	return M_Motion.GetLoopSecond(GetWorld()->GetTimeSeconds());
}

void AVelbertLivingProp::OnHangsOnDestroyed(AActor* DestroyedActor)
{
	OnHangsOnDied();
}

void AVelbertLivingProp::OnHangsOnDied()
{
	// While the level is torn down every host is destroyed as well; nothing may fall then.
	const UWorld* const World = GetWorld();
	if (World == nullptr || World->bIsTearingDown || IsActorBeingDestroyed())
	{
		return;
	}
	TriggerDestroyActor(ERTSDeathType::Kinetic);
}

void AVelbertLivingProp::OnUnitDies(const ERTSDeathType DeathType)
{
	const bool bWasAlive = IsUnitAlive();
	Super::OnUnitDies(DeathType);
	if (bWasAlive)
	{
		SinkAway(DeathType);
	}
}

void AVelbertLivingProp::SinkAway(const ERTSDeathType DeathType)
{
	if (bM_IsFalling || not GetIsValidMainMesh())
	{
		return;
	}
	bM_IsFalling = true;
	StopBurningDown();
	if (Sound->IsPlaying())
	{
		Sound->FadeOut(VelbertLivingPropConstants::FadeInSeconds, 0.f);
	}
	ShowEffects(false, false);
	M_Motion.SetGlow(*MainMesh, 0.f, GetWorld()->GetTimeSeconds(), false);
	// Crushed: the base class already tips it away from the tank.
	if (DeathType != ERTSDeathType::Scavenging && bCanBeHit)
	{
		VerticalCollapseInRandomDirection();
	}
	FRTSVerticalCollapseSettings Settings;
	Settings.DeltaZ = Fall.SinkDepth;
	Settings.CollapseTime = Fall.SinkSeconds;
	Settings.bDestroyPostVerticalCollapse = true;
	FCollapseFX Effect;
	Effect.CollapseVfx = Fall.Dust;
	Effect.FxLocationOffset = VelbertLivingPropConstants::DustOffset;
	VerticalDestruction(Settings, Effect);
}

bool AVelbertLivingProp::GetIsValidMainMesh() const
{
	if (IsValid(MainMesh))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "MainMesh", "GetIsValidMainMesh", this);
	return false;
}
