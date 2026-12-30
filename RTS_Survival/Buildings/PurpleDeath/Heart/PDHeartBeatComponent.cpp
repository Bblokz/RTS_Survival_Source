// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDHeartBeatComponent.h"

#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"

UPDHeartBeatComponent::UPDHeartBeatComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UPDHeartBeatComponent::BeginPlay()
{
	Super::BeginPlay();
	M_Health = GetOwner() ? GetOwner()->FindComponentByClass<UHealthComponent>() : nullptr;
	if (GetIsValidHealth())
	{
		M_LastHealth = M_Health->GetCurrentHealth();
	}
}

bool UPDHeartBeatComponent::GetIsValidHealth() const
{
	if (M_Health.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_Health", "GetIsValidHealth", this);
	return false;
}

void UPDHeartBeatComponent::SetMeshes(const TArray<UPrimitiveComponent*>& Meshes)
{
	M_Meshes.Reset();
	for (UPrimitiveComponent* const Mesh : Meshes)
	{
		if (IsValid(Mesh))
		{
			M_Meshes.Add(Mesh);
		}
	}
	ShowPose(M_Beat.GetPose().AsVector());
}

void UPDHeartBeatComponent::SetBeatRate(const float BeatsPerMinute)
{
	M_Beat.SetFixedRate(BeatsPerMinute);
}

void UPDHeartBeatComponent::PlayHardBeat()
{
	M_Beat.PlayHardBeat();
}

void UPDHeartBeatComponent::StartDeath()
{
	M_Beat.StartDeath();
}

float UPDHeartBeatComponent::UpdateHealth(const float DeltaTime)
{
	if (M_Beat.GetIsDying() || not GetIsValidHealth())
	{
		return 1.f;
	}
	const float Health = M_Health->GetCurrentHealth();
	const float MaxHealth = M_Health->GetMaxHealth();
	const bool bIsHurt = Health < M_LastHealth;
	M_SecondsSinceHurt = bIsHurt ? 0.f : M_SecondsSinceHurt + DeltaTime;
	M_LastHealth = Health;
	return MaxHealth > 0.f ? Health / MaxHealth : 1.f;
}

void UPDHeartBeatComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                          FActorComponentTickFunction* const ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const float HealthShare = UpdateHealth(DeltaTime);
	const FVector4 LastPose = M_Beat.GetPose().AsVector();
	const EPDHeartCue Cues = M_Beat.Advance(DeltaTime, Settings, HealthShare, GetIsUnderAttack());
	ShowPose(LastPose);
	PlayCues(Cues);
	if (EnumHasAnyFlags(Cues, EPDHeartCue::Main))
	{
		OnHeartBeat.Broadcast(M_Beat.GetIsHardBeat());
	}
	if (not bM_HasToldSunk && M_Beat.GetHasSunk(Settings))
	{
		bM_HasToldSunk = true;
		SetComponentTickEnabled(false);
		// Last: whoever listens may destroy the heart.
		OnSunk.Broadcast();
	}
}

void UPDHeartBeatComponent::ShowPose(const FVector4& LastPose) const
{
	const FVector4 Pose = M_Beat.GetPose().AsVector();
	for (const TWeakObjectPtr<UPrimitiveComponent>& Mesh : M_Meshes)
	{
		if (Mesh.IsValid())
		{
			Mesh->SetCustomPrimitiveDataVector4(PDHeartPrimitiveData::Pose, Pose);
			Mesh->SetCustomPrimitiveDataVector4(PDHeartPrimitiveData::LastPose, LastPose);
		}
	}
}

void UPDHeartBeatComponent::PlayCues(const EPDHeartCue Cues) const
{
	if (Cues == EPDHeartCue::None)
	{
		return;
	}
	if (EnumHasAnyFlags(Cues, EPDHeartCue::Fore))
	{
		PlaySound(ForeSound);
	}
	if (EnumHasAnyFlags(Cues, EPDHeartCue::Main))
	{
		PlaySound(M_Beat.GetIsDying() ? LastSqueezeSound : MainSound);
	}
	if (EnumHasAnyFlags(Cues, EPDHeartCue::Open))
	{
		PlaySound(OpenSound);
	}
	if (EnumHasAnyFlags(Cues, EPDHeartCue::Sink))
	{
		PlaySound(SinkSound);
	}
}

void UPDHeartBeatComponent::PlaySound(USoundBase* const Sound) const
{
	const AActor* const Heart = GetOwner();
	// Hidden by the fog of war: its sound would give an enemy heart away.
	if (not IsValid(Sound) || not IsValid(Heart) || Heart->IsHidden())
	{
		return;
	}
	constexpr float HeightCm = 350.f;
	const float BeatVolume = M_Beat.GetIsDying() ? 1.f : M_Beat.GetPose().Strength;
	UGameplayStatics::PlaySoundAtLocation(this, Sound, Heart->GetActorLocation() + FVector(0.f, 0.f, HeightCm),
	                                      FRotator::ZeroRotator, Volume * BeatVolume, 1.f, 0.f, Attenuation, Concurrency);
}
