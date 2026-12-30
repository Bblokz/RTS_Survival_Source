// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDCloudChimneyComponent.h"

#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "RTS_Survival/Collapse/CollapseFXParameters.h"
#include "RTS_Survival/Collapse/DestroySpawnActorsParameters.h"
#include "RTS_Survival/Collapse/FRTS_Collapse/FRTS_Collapse.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"

const FName UPDCloudChimneyComponent::MoveTag = TEXT("PDChimney");
const FName UPDCloudChimneyComponent::WitherTag = TEXT("PDWither");

UPDCloudChimneyComponent::UPDCloudChimneyComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UPDCloudChimneyComponent::BeginPlay()
{
	Super::BeginPlay();
	if (FindMeshes() == 0)
	{
		RTSFunctionLibrary::ReportError("The chimney " + GetNameSafe(GetOwner()) + " needs a mesh with the tag PDChimney");
	}
	M_Motion.StartAt(FMath::FRand(), Settings);
	M_LastPose = M_Motion.GetPose().AsVector();
	ShowPose();
}

int32 UPDCloudChimneyComponent::FindMeshes()
{
	M_Moving.Reset();
	M_Withering.Reset();
	TInlineComponentArray<UStaticMeshComponent*> Meshes(GetOwner());
	for (UStaticMeshComponent* const Mesh : Meshes)
	{
		if (Mesh->ComponentHasTag(MoveTag))
		{
			M_Moving.Add(Mesh);
		}
		if (Mesh->ComponentHasTag(WitherTag))
		{
			M_Withering.Add(Mesh);
		}
	}
	return M_Moving.Num();
}

bool UPDCloudChimneyComponent::GetHasEverySoundAndEffect() const
{
	return BreathSound && ReleaseSound && FallSound && WakeSound && Attenuation && Concurrency && BreathEffect && BurstEffect;
}

void UPDCloudChimneyComponent::Release()
{
	M_Motion.Release();
}

void UPDCloudChimneyComponent::SetAsleep(const bool bNewAsleep)
{
	M_Motion.SetAsleep(bNewAsleep);
}

void UPDCloudChimneyComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                             FActorComponentTickFunction* const ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	// Read here and not told by the building, because the copy on a co-op guest dies without the events of the host.
	AActor* const Chimney = GetOwner();
	if (not M_Motion.GetIsDying() && IsValid(Chimney) && not Chimney->IsUnitAlive())
	{
		StartDeathWithOwner();
	}
	const EPDChimneyState OldState = M_Motion.GetState();
	M_LastPose = M_Motion.GetPose().AsVector();
	M_Motion.Advance(DeltaTime, Settings);
	ShowPose();
	PlayStateSound(OldState);
	PlayPuffs();
	if (M_Motion.GetState() == EPDChimneyState::Dead)
	{
		SetComponentTickEnabled(false);
		// Last: it destroys the building.
		LeaveHusk();
	}
}

void UPDCloudChimneyComponent::StartDeathWithOwner()
{
	const UHealthComponent* const Health = GetOwner()->FindComponentByClass<UHealthComponent>();
	if (IsValid(Health))
	{
		Health->MakeHealthBarInvisible();
	}
	M_Motion.StartDeath();
}

void UPDCloudChimneyComponent::ShowPose()
{
	const FVector4 Pose = M_Motion.GetPose().AsVector();
	for (const TWeakObjectPtr<UPrimitiveComponent>& Mesh : M_Moving)
	{
		if (Mesh.IsValid())
		{
			Mesh->SetCustomPrimitiveDataVector4(PDChimneyPrimitiveData::Pose, Pose);
			Mesh->SetCustomPrimitiveDataVector4(PDChimneyPrimitiveData::LastPose, M_LastPose);
		}
	}
	if (Pose.W <= 0.0)
	{
		return;
	}
	// The ring is the ground of the Living Heart: a pose without a beat, whose last number is the withering.
	const FVector4 GroundPose(0.0, 0.0, 0.0, Pose.W);
	for (const TWeakObjectPtr<UPrimitiveComponent>& Mesh : M_Withering)
	{
		if (Mesh.IsValid())
		{
			Mesh->SetCustomPrimitiveDataVector4(PDChimneyPrimitiveData::Pose, GroundPose);
			Mesh->SetCustomPrimitiveDataVector4(PDChimneyPrimitiveData::LastPose, GroundPose);
		}
	}
}

void UPDCloudChimneyComponent::PlayPuffs()
{
	const AActor* const Chimney = GetOwner();
	const FPDChimneyPlayed& Played = M_Motion.GetPlayed();
	const double LoopSeconds = Settings.LoopRows / Settings.RowsPerSecond;
	const bool bIsRelease = Played.Clip == EPDChimneyClip::Release;
	bool bHasBurst = false;
	for (const FPDChimneyPuff& Puff : Puffs)
	{
		if (not IsValid(Chimney) || not Played.GetPasses(Puff, LoopSeconds))
		{
			continue;
		}
		bHasBurst |= bIsRelease;
		// Hidden by the fog of war: a cloud above it would give an enemy chimney away.
		if (Chimney->IsHidden())
		{
			continue;
		}
		const FTransform& Building = Chimney->GetActorTransform();
		const FVector Place = Building.TransformPosition(Puff.Place);
		const FRotator Turn = FRotationMatrix::MakeFromZ(Building.TransformVectorNoScale(Puff.Up)).Rotator();
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, bIsRelease ? BurstEffect : BreathEffect, Place, Turn);
		if (not bIsRelease)
		{
			PlaySound(BreathSound, Place);
		}
	}
	if (not bIsRelease)
	{
		bM_HasToldRelease = false;
	}
	else if (bHasBurst && not bM_HasToldRelease)
	{
		bM_HasToldRelease = true;
		OnRelease.Broadcast();
	}
}

void UPDCloudChimneyComponent::PlayStateSound(const EPDChimneyState OldState) const
{
	const EPDChimneyState State = M_Motion.GetState();
	if (State == OldState || not IsValid(GetOwner()))
	{
		return;
	}
	constexpr float HeightCm = 500.f;
	const FVector Place = GetOwner()->GetActorLocation() + FVector(0.f, 0.f, HeightCm);
	switch (State)
	{
	case EPDChimneyState::Releasing:
		PlaySound(ReleaseSound, Place);
		break;
	case EPDChimneyState::FallingAsleep:
		PlaySound(FallSound, Place);
		break;
	case EPDChimneyState::Dying:
		// One that lies already falls no more.
		if (OldState != EPDChimneyState::Asleep)
		{
			PlaySound(FallSound, Place);
		}
		break;
	case EPDChimneyState::Waking:
		PlaySound(WakeSound, Place);
		break;
	default:
		break;
	}
}

void UPDCloudChimneyComponent::PlaySound(USoundBase* const Sound, const FVector& Place) const
{
	if (not IsValid(Sound) || not IsValid(GetOwner()) || GetOwner()->IsHidden())
	{
		return;
	}
	UGameplayStatics::PlaySoundAtLocation(this, Sound, Place, FRotator::ZeroRotator, Volume, 1.f, 0.f, Attenuation, Concurrency);
}

void UPDCloudChimneyComponent::LeaveHusk() const
{
	AActor* const Chimney = GetOwner();
	if (not IsValid(Chimney))
	{
		return;
	}
	FDestroySpawnActorsParameters Remains;
	Remains.DelayTillDestroyActor = 0.f;
	if (GetHasHusk())
	{
		// The place of the building is added to this, its rotation is not.
		FDestroySpawnActor Husk;
		Husk.ActorToSpawn = HuskClass;
		Husk.SpawnTransform.SetRotation(Chimney->GetActorQuat());
		Remains.ActorsToSpawn.Add(Husk);
	}
	FRTS_Collapse::OnDestroySpawnActors(Chimney, Remains, FCollapseFX());
}
