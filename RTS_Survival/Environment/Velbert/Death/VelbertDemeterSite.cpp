// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertDemeterSite.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Environment/Warsaw/Death/WarsawBloomFooting.h"
#include "RTS_Survival/Environment/Warsaw/Death/WarsawGrainBloom.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "VelbertDeathBody.h"
#include "VelbertDeathSubsystem.h"
#include "VelbertDeathTuning.h"

DEFINE_LOG_CATEGORY_STATIC(LogVelbertDemeter, Log, All);

namespace VelbertDemeterSite
{
	const TCHAR* const IdPrefix = TEXT("Velbert_Demeter_");
	constexpr float FireFadeSeconds = 1.5f;
	constexpr float AtOnceSeconds = 0.1f;
	// Only near the canister: the ground a unit stands on when it has to run.
	constexpr float FlameLightReachCm = 1200.f;
}

AVelbertDemeterSite::AVelbertDemeterSite()
{
	PrimaryActorTick.bCanEverTick = false;
	M_Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(M_Root);
	const auto MakeMesh = [this](const TCHAR* Name)
	{
		UStaticMeshComponent* const Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Mesh->SetupAttachment(M_Root);
		return Mesh;
	};
	M_Canister = MakeMesh(TEXT("Canister"));
	M_Basket = MakeMesh(TEXT("Basket"));
	M_Embers = MakeMesh(TEXT("Embers"));
	M_Embers->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_Embers->SetCanEverAffectNavigation(false);
	M_Embers->SetVisibility(false);
	M_Embers->SetCastShadow(false);
	M_Flame = CreateDefaultSubobject<UNiagaraComponent>(TEXT("Flame"));
	M_Flame->SetupAttachment(M_Root);
	M_Flame->SetAutoActivate(false);
	M_FlameLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FlameLight"));
	M_FlameLight->SetupAttachment(M_Root);
	M_FlameLight->SetVisibility(false);
	M_FlameLight->SetCastShadows(false);
	M_FlameLight->SetAttenuationRadius(VelbertDemeterSite::FlameLightReachCm);
	M_FireSound = CreateDefaultSubobject<UAudioComponent>(TEXT("FireSound"));
	M_FireSound->SetupAttachment(M_Root);
	M_FireSound->SetAutoActivate(false);
}

void AVelbertDemeterSite::Setup(const UVelbertDeathTuning* NewTuning, const int32 NewNumber)
{
	Tuning = NewTuning;
	SiteNumber = NewNumber;
}

void AVelbertDemeterSite::BeginPlay()
{
	Super::BeginPlay();
	// Before any funnel of the growth is destroyed: the growth remembers funnels by object number, and an actor made later can
	// get the number of an old one; its ground plates would then not be seen (WarsawPurpleDeath.md).
	(void)GetOrMakeBloom();
	if (UVelbertDeathSubsystem* const Death = GetDeath())
	{
		Death->RegisterSite(this);
	}
}

void AVelbertDemeterSite::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearNext();
	if (UPurpleDeathGrowthSubsystem* const Growth = GetGrowth())
	{
		Growth->OnKilled.Remove(M_KilledHandle);
	}
	M_KilledHandle.Reset();
	Super::EndPlay(EndPlayReason);
}

bool AVelbertDemeterSite::GetIsValidTuning() const
{
	if (IsValid(Tuning))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "Tuning", "GetIsValidTuning", this);
	return false;
}

UPurpleDeathGrowthSubsystem* AVelbertDemeterSite::GetGrowth() const
{
	const UWorld* const World = GetWorld();
	return IsValid(World) ? World->GetSubsystem<UPurpleDeathGrowthSubsystem>() : nullptr;
}

UVelbertDeathSubsystem* AVelbertDemeterSite::GetDeath() const
{
	const UWorld* const World = GetWorld();
	return IsValid(World) ? World->GetSubsystem<UVelbertDeathSubsystem>() : nullptr;
}

FName AVelbertDemeterSite::GetGrowthId() const
{
	return FName(*FString::Printf(TEXT("%s%d_%d"), VelbertDemeterSite::IdPrefix, SiteNumber, M_NumOpened));
}

AWarsawGrainBloom* AVelbertDemeterSite::GetOrMakeBloom()
{
	if (IsValid(M_Bloom))
	{
		return M_Bloom;
	}
	if (not GetIsValidTuning() || not IsValid(Tuning->BloomClass) || not IsValid(GetWorld()))
	{
		return nullptr;
	}
	FActorSpawnParameters Parameters;
	Parameters.ObjectFlags |= RF_Transient;
	Parameters.Owner = this;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	M_Bloom = GetWorld()->SpawnActor<AWarsawGrainBloom>(Tuning->BloomClass, GetActorLocation(), FRotator::ZeroRotator, Parameters);
	if (IsValid(M_Bloom))
	{
		M_Bloom->SetSeed(SiteNumber);
	}
	return M_Bloom;
}

void AVelbertDemeterSite::SetTimer(void (AVelbertDemeterSite::*Next)(), const float Seconds)
{
	GetWorldTimerManager().SetTimer(M_NextTimer, this, Next, FMath::Max(Seconds, KINDA_SMALL_NUMBER), false);
}

void AVelbertDemeterSite::ClearNext()
{
	GetWorldTimerManager().ClearTimer(M_NextTimer);
}

// ---- The basket ----

bool AVelbertDemeterSite::LightBasket()
{
	if (not GetCanLight() || not GetIsValidTuning())
	{
		return false;
	}
	M_State = EVelbertDemeterState::Lit;
	SetTimer(&AVelbertDemeterSite::PutOutBasket, Tuning->BurnSeconds);
	ShowState(false);
	return true;
}

void AVelbertDemeterSite::PutOutBasket()
{
	if (M_State != EVelbertDemeterState::Lit)
	{
		return;
	}
	ClearNext();
	M_State = EVelbertDemeterState::Cold;
	ShowState(false);
}

void AVelbertDemeterSite::Lock()
{
	PutOutBasket();
	bM_IsLocked = true;
}

int32 AVelbertDemeterSite::GetGlow() const
{
	return M_State == EVelbertDemeterState::Lit && IsValid(Tuning) ? Tuning->GlowWhenLit : 0;
}

// ---- The growth ----

bool AVelbertDemeterSite::TearOpen()
{
	const bool bIsWhole = M_State == EVelbertDemeterState::Cold || M_State == EVelbertDemeterState::Lit;
	if (not bIsWhole || not GetIsValidTuning())
	{
		return false;
	}
	M_State = EVelbertDemeterState::Alive;
	ShowState(false);
	StartWarning(Tuning->WarnSeconds, true);
	return true;
}

AWarsawGrainBloom* AVelbertDemeterSite::SeatBloom()
{
	AWarsawGrainBloom* const Bloom = GetOrMakeBloom();
	if (IsValid(Bloom))
	{
		(void)Bloom->SetActorLocation(VelbertDeathBody::FindGround(*GetWorld(), GetActorLocation(), this));
	}
	return Bloom;
}

void AVelbertDemeterSite::StartWarning(const float Seconds, const bool bWithSound)
{
	if (AWarsawGrainBloom* const Bloom = SeatBloom())
	{
		Bloom->StartRipening(Seconds);
	}
	if (bWithSound)
	{
		PlayHere(HissSound);
	}
	SetTimer(&AVelbertDemeterSite::OpenGrowth, Seconds);
}

void AVelbertDemeterSite::OpenGrowth()
{
	UPurpleDeathGrowthSubsystem* const Growth = GetGrowth();
	if (M_State != EVelbertDemeterState::Alive || bM_IsGrowing || not IsValid(Growth) || not GetIsValidTuning())
	{
		return;
	}
	if (not M_KilledHandle.IsValid())
	{
		M_KilledHandle = Growth->OnKilled.AddUObject(this, &AVelbertDemeterSite::OnGrowthKilled);
	}
	AWarsawGrainBloom* const Bloom = GetOrMakeBloom();
	if (IsValid(Bloom))
	{
		Bloom->PrepareGround(Tuning->ReachCm);
	}
	++M_NumOpened;
	if (not Growth->OpenNest(GetGrowthId(), GetActorLocation(), Tuning->ReachCm, Tuning->FrontCmPerSecond))
	{
		UE_LOG(LogVelbertDemeter, Warning, TEXT("VELBERT DEATH: the growth code refused site %d"), SiteNumber);
		BecomeHusk();
		return;
	}
	bM_IsGrowing = true;
	VelbertDeathBody::ReplaceNest(*GetWorld(), GetGrowthId(), *Tuning, Bloom);
	if (IsValid(Bloom))
	{
		Bloom->Open(Tuning->ReachCm);
	}
	SetTimer(&AVelbertDemeterSite::Starve, Tuning->LifeSeconds);
	UE_LOG(LogVelbertDemeter, Display, TEXT("VELBERT DEATH: site %d grows at %s, reach %.0f cm, %.0f s"), SiteNumber,
	       *GetActorLocation().ToCompactString(), Tuning->ReachCm, Tuning->LifeSeconds);
	if (UVelbertDeathSubsystem* const Death = GetDeath())
	{
		Death->NoteGrowthOpened(*this);
	}
}

void AVelbertDemeterSite::Starve()
{
	if (UPurpleDeathGrowthSubsystem* const Growth = GetGrowth())
	{
		// Comes back through OnGrowthKilled.
		Growth->KillGrowth(GetGrowthId());
	}
}

void AVelbertDemeterSite::OnGrowthKilled(const FName GrowthId, const int32 KillerPlayer)
{
	if (not bM_IsGrowing || GrowthId != GetGrowthId())
	{
		return;
	}
	// The player is -1 when it starved, when the mission ended it, or when the last weapon did not name its owner.
	UE_LOG(LogVelbertDemeter, Display, TEXT("VELBERT DEATH: site %d is dead, %.1f s before it starved, last hit by player %d"), SiteNumber,
	       GetGrowthSecondsLeft(), KillerPlayer);
	BecomeHusk();
}

void AVelbertDemeterSite::BecomeHusk()
{
	ClearNext();
	bM_IsGrowing = false;
	M_State = EVelbertDemeterState::Dead;
	if (IsValid(M_Bloom))
	{
		M_Bloom->Wither();
	}
}

void AVelbertDemeterSite::End(const bool bInstant)
{
	if (M_State != EVelbertDemeterState::Alive)
	{
		return;
	}
	if (bM_IsGrowing)
	{
		Starve();
		return;
	}
	BecomeHusk();
	ShowState(bInstant);
}

float AVelbertDemeterSite::GetGrowthSecondsLeft() const
{
	return bM_IsGrowing ? FMath::Max(GetWorldTimerManager().GetTimerRemaining(M_NextTimer), 0.f) : 0.f;
}

// ---- What is seen and heard ----

void AVelbertDemeterSite::ShowState(const bool bInstant)
{
	const bool bIsTorn = M_State == EVelbertDemeterState::Alive || M_State == EVelbertDemeterState::Dead;
	ShowMesh(*M_Canister, bIsTorn ? TornCanister.Get() : WholeCanister.Get());
	ShowMesh(*M_Basket, bIsTorn ? FallenBasket.Get() : StandingBasket.Get());
	ShowFire(M_State == EVelbertDemeterState::Lit, bInstant);
}

void AVelbertDemeterSite::ShowMesh(UStaticMeshComponent& Component, UStaticMesh* Mesh)
{
	if (IsValid(Mesh))
	{
		(void)Component.SetStaticMesh(Mesh);
	}
}

void AVelbertDemeterSite::ShowFire(const bool bBurns, const bool bInstant)
{
	const bool bBurnedBefore = M_Embers->GetVisibleFlag();
	M_Embers->SetVisibility(bBurns);
	M_FlameLight->SetVisibility(bBurns);
	if (bBurns)
	{
		M_Flame->Activate(true);
		M_FireSound->FadeIn(bInstant ? 0.f : VelbertDemeterSite::FireFadeSeconds);
		PlayHere(bInstant || bBurnedBefore ? nullptr : IgniteSound.Get());
		return;
	}
	M_Flame->Deactivate();
	if (M_FireSound->IsPlaying())
	{
		M_FireSound->FadeOut(bInstant ? 0.f : VelbertDemeterSite::FireFadeSeconds, 0.f);
	}
}

void AVelbertDemeterSite::PlayHere(USoundBase* Sound) const
{
	if (not IsValid(Sound))
	{
		return;
	}
	// The fire's attenuation is the one of every sound of this place.
	UGameplayStatics::PlaySoundAtLocation(this, Sound, GetActorLocation(), 1.f, 1.f, 0.f, M_FireSound->AttenuationSettings);
}

void AVelbertDemeterSite::SetVelbertState_Implementation(const int32 State, const bool bInstant)
{
	const EVelbertDemeterState Wanted = static_cast<EVelbertDemeterState>(FMath::Clamp(State, 0, 255));
	if (Wanted == M_State || Wanted >= EVelbertDemeterState::Count || not GetIsValidTuning())
	{
		return;
	}
	if (M_State == EVelbertDemeterState::Alive && Wanted == EVelbertDemeterState::Dead)
	{
		End(bInstant);
		return;
	}
	// In play a canister that burst stays burst; only a checkpoint makes it whole again.
	if (M_State >= EVelbertDemeterState::Alive && not bInstant)
	{
		return;
	}
	if (bInstant)
	{
		ShowInstantly(Wanted);
		return;
	}
	if (Wanted == EVelbertDemeterState::Lit)
	{
		(void)LightBasket();
	}
	else if (Wanted == EVelbertDemeterState::Alive)
	{
		(void)TearOpen();
	}
	else if (Wanted == EVelbertDemeterState::Cold)
	{
		PutOutBasket();
	}
	else
	{
		ClearNext();
		M_State = Wanted;
		ShowState(false);
	}
}

void AVelbertDemeterSite::ShowInstantly(const EVelbertDemeterState Wanted)
{
	if (M_State >= EVelbertDemeterState::Alive)
	{
		ResetForCheckpoint();
	}
	ClearNext();
	M_State = Wanted;
	ShowState(true);
	if (Wanted == EVelbertDemeterState::Lit)
	{
		SetTimer(&AVelbertDemeterSite::PutOutBasket, Tuning->BurnSeconds);
	}
	if (Wanted == EVelbertDemeterState::Alive)
	{
		StartWarning(VelbertDemeterSite::AtOnceSeconds, false);
	}
	AWarsawGrainBloom* const Husk = Wanted == EVelbertDemeterState::Dead ? SeatBloom() : nullptr;
	if (IsValid(Husk))
	{
		Husk->StartRipening(VelbertDemeterSite::AtOnceSeconds);
		Husk->Wither();
	}
}

void AVelbertDemeterSite::ResetForCheckpoint()
{
	ClearNext();
	const bool bWasGrowing = bM_IsGrowing;
	bM_IsGrowing = false;
	if (UPurpleDeathGrowthSubsystem* const Growth = bWasGrowing ? GetGrowth() : nullptr)
	{
		Growth->KillGrowth(GetGrowthId());
	}
	AWarsawGrainBloom* const Old = M_Bloom;
	M_Bloom = nullptr;
	// The new one first, so it cannot get the object number of a destroyed actor of this moment.
	(void)GetOrMakeBloom();
	if (IsValid(Old))
	{
		(void)Old->Destroy();
	}
	M_State = EVelbertDemeterState::Cold;
}
