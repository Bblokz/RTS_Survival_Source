// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDEggComponent.h"

#include "Engine/World.h"
#include "TimerManager.h"

const TCHAR* const UPDEggComponent::MeshPath = TEXT("/Game/RTS_Survival/Buildings/PurpleDeath/Egg/SM_PD_Egg.SM_PD_Egg");

UPDEggComponent::UPDEggComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetCollisionProfileName(TEXT("NoCollision"));
	SetCanEverAffectNavigation(false);
	bReceivesDecals = false;
}

void UPDEggComponent::OnRegister()
{
	Super::OnRegister();
	if (M_State == EPDEggState::Ripe)
	{
		// Every egg at another moment of its loop, or all of them stir together.
		PlayClip(PDEggClips::Idle, 1.f, FMath::FRand() * PDEggClips::Idle.GetSeconds());
		return;
	}
	SendClock();
}

void UPDEggComponent::StartGrowing(const float Seconds, const float Progress)
{
	if (Seconds <= 0.f || Progress >= 1.f)
	{
		SetRipe();
		return;
	}
	M_GrowSeconds = Seconds;
	M_GrowthAtStart = FMath::Max(Progress, 0.f);
	M_GrowStartTime = GetNow();
	bM_IsPaused = false;

	const float ClipSeconds = PDEggClips::Regrow.GetSeconds();
	PlayClip(PDEggClips::Regrow, ClipSeconds / Seconds, M_GrowthAtStart * ClipSeconds);
	SetEndTimer(&UPDEggComponent::SetRipe, Seconds * (1.f - M_GrowthAtStart));
	EnterState(EPDEggState::Growing);
}

void UPDEggComponent::PauseGrowing()
{
	if (M_State != EPDEggState::Growing || bM_IsPaused)
	{
		return;
	}
	M_GrowthAtStart = GetGrowth();
	bM_IsPaused = true;
	StopTimers();
	M_Clock.Freeze(M_Clock.GetRow(GetNow()), GetNow());
	SendClock();
}

void UPDEggComponent::ResumeGrowing()
{
	if (M_State == EPDEggState::Growing && bM_IsPaused)
	{
		StartGrowing(M_GrowSeconds, M_GrowthAtStart);
	}
}

void UPDEggComponent::SetRipe()
{
	if (M_State == EPDEggState::Ripe)
	{
		return;
	}
	StopTimers();
	// Growing ends in the first shape of the idle clip; an egg that is put there has no shape to go on from.
	const float StartSeconds = M_State == EPDEggState::Growing ? 0.f : FMath::FRand() * PDEggClips::Idle.GetSeconds();
	PlayClip(PDEggClips::Idle, 1.f, StartSeconds);
	EnterState(EPDEggState::Ripe);
}

bool UPDEggComponent::Hatch()
{
	if (M_State != EPDEggState::Ripe)
	{
		return false;
	}
	PlayClip(PDEggClips::Hatch);
	SetEndTimer(&UPDEggComponent::SetEmpty, PDEggClips::Hatch.GetSeconds());
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().SetTimer(M_OpenTimer, this, &UPDEggComponent::TellOpened, OpenSeconds, false);
	}
	EnterState(EPDEggState::Hatching);
	return true;
}

void UPDEggComponent::Kill()
{
	if (M_State == EPDEggState::Empty || M_State == EPDEggState::Dying)
	{
		return;
	}
	StopTimers();
	// A bud is too small for the clip, which begins with a whole egg: it shrinks back into the cup.
	constexpr float WholeEnough = 0.75f;
	constexpr float ShrinkSeconds = 0.3f;
	if (GetGrowth() < WholeEnough)
	{
		M_Clock.Freeze(PDEggClips::Regrow.StartRow, GetNow());
		SendClock();
		SetEndTimer(&UPDEggComponent::SetEmpty, ShrinkSeconds);
	}
	else
	{
		PlayClip(PDEggClips::Destroyed);
		SetEndTimer(&UPDEggComponent::SetEmpty, PDEggClips::Destroyed.GetSeconds());
	}
	EnterState(EPDEggState::Dying);
}

void UPDEggComponent::SetEmpty()
{
	StopTimers();
	M_Clock.Freeze(PDEggClips::Regrow.StartRow, GetNow());
	SendClock();
	EnterState(EPDEggState::Empty);
}

float UPDEggComponent::GetGrowth() const
{
	if (M_State == EPDEggState::Empty)
	{
		return 0.f;
	}
	if (M_State != EPDEggState::Growing)
	{
		return 1.f;
	}
	const float Grown = bM_IsPaused ? 0.f : (GetNow() - M_GrowStartTime) / M_GrowSeconds;
	return FMath::Clamp(M_GrowthAtStart + Grown, 0.f, 1.f);
}

float UPDEggComponent::GetNow() const
{
	const UWorld* const World = GetWorld();
	return World ? World->GetTimeSeconds() : 0.f;
}

void UPDEggComponent::EnterState(const EPDEggState NewState)
{
	if (M_State == NewState)
	{
		return;
	}
	M_State = NewState;
	// Not the visibility: a building uses that to choose which cups are seen.
	SetHiddenInGame(NewState == EPDEggState::Empty);
	OnStateChanged.Broadcast(this, NewState);
	OnStateChangedNative.Broadcast(this, NewState);
}

void UPDEggComponent::PlayClip(const FPDEggClip& Clip, const float Speed, const float StartSeconds)
{
	M_Clock.Play(Clip, GetNow(), Speed, StartSeconds);
	SendClock();
}

void UPDEggComponent::SendClock()
{
	SetCustomPrimitiveDataVector4(PDEggPrimitiveData::Clip, M_Clock.GetClipValues());
	SetCustomPrimitiveDataVector4(PDEggPrimitiveData::Blend, M_Clock.GetBlendValues());
}

void UPDEggComponent::StopTimers()
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_EndTimer);
		World->GetTimerManager().ClearTimer(M_OpenTimer);
	}
}

void UPDEggComponent::SetEndTimer(void (UPDEggComponent::*const WhenDone)(), const float Seconds)
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().SetTimer(M_EndTimer, this, WhenDone, FMath::Max(Seconds, KINDA_SMALL_NUMBER), false);
	}
}

void UPDEggComponent::TellOpened()
{
	OnOpened.Broadcast(this);
	OnOpenedNative.Broadcast(this);
}
