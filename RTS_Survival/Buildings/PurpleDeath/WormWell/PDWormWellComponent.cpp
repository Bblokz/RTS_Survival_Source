// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDWormWellComponent.h"

#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Buildings/PurpleDeath/PDBuildingEnd.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"

const FName UPDWormWellComponent::MoveTag = TEXT("PDWormWell");
const FName UPDWormWellComponent::WitherTag = TEXT("PDWither");

namespace PDWormWellPrivate
{
	void SendPose(const TArray<TWeakObjectPtr<UPrimitiveComponent>>& Meshes, const FVector4& Pose, const FVector4& LastPose)
	{
		for (const TWeakObjectPtr<UPrimitiveComponent>& Mesh : Meshes)
		{
			if (Mesh.IsValid())
			{
				Mesh->SetCustomPrimitiveDataVector4(PDWormWellPrimitiveData::Pose, Pose);
				Mesh->SetCustomPrimitiveDataVector4(PDWormWellPrimitiveData::LastPose, LastPose);
			}
		}
	}
}

UPDWormWellComponent::UPDWormWellComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	Settings.LoopRows = 96;
	// It has no release, so the sleep lies directly below the loop.
	Settings.ReleaseRows = 0;
	Settings.SleepRows = 25;
	Settings.RowsPerSecond = 6.f;
}

void UPDWormWellComponent::BeginPlay()
{
	Super::BeginPlay();
	if (FindMeshes() == 0)
	{
		RTSFunctionLibrary::ReportError("The worm well " + GetNameSafe(GetOwner()) + " needs a mesh with the tag PDWormWell");
	}
	M_Motion.StartAt(FMath::FRand(), Settings);
	M_LastPose = M_Motion.GetPose().AsVector();
	ShowPose();
}

int32 UPDWormWellComponent::FindMeshes()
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

bool UPDWormWellComponent::GetHasEverySound() const
{
	return SwallowSound && FallSound && WakeSound && Attenuation && Concurrency;
}

void UPDWormWellComponent::SetAsleep(const bool bNewAsleep)
{
	M_Motion.SetAsleep(bNewAsleep);
}

void UPDWormWellComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                         FActorComponentTickFunction* const ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	// Read here and not told by the building, because the copy on a co-op guest dies without the events of the host.
	AActor* const Well = GetOwner();
	if (not M_Motion.GetIsDying() && IsValid(Well) && not Well->IsUnitAlive())
	{
		StartDeathWithOwner();
	}
	const EPDChimneyState OldState = M_Motion.GetState();
	M_LastPose = M_Motion.GetPose().AsVector();
	M_Motion.Advance(DeltaTime, Settings);
	ShowPose();
	PlayStateSound(OldState);
	PlaySwallows();
	if (M_Motion.GetState() == EPDChimneyState::Dead)
	{
		SetComponentTickEnabled(false);
		// Last: it destroys the building.
		LeaveHusk();
	}
}

void UPDWormWellComponent::StartDeathWithOwner()
{
	PDBuilding::HideHealthBar(*GetOwner());
	M_Motion.StartDeath();
}

void UPDWormWellComponent::ShowPose() const
{
	const FVector4 Pose = M_Motion.GetPose().AsVector();
	PDWormWellPrivate::SendPose(M_Moving, Pose, M_LastPose);
	if (Pose.W > 0.0)
	{
		// The ring is the ground of the Living Heart: a pose without a beat, whose last number is the withering.
		const FVector4 GroundPose(0.0, 0.0, 0.0, Pose.W);
		PDWormWellPrivate::SendPose(M_Withering, GroundPose, GroundPose);
	}
}

void UPDWormWellComponent::PlaySwallows() const
{
	if (M_Motion.GetState() != EPDChimneyState::Swaying)
	{
		return;
	}
	const double LoopSeconds = Settings.LoopRows / Settings.RowsPerSecond;
	for (const FPDWormWellSwallow& Swallow : Swallows)
	{
		FPDChimneyPuff Moment;
		Moment.Seconds = Swallow.Seconds;
		if (M_Motion.GetPlayed().GetPasses(Moment, LoopSeconds))
		{
			PlaySound(SwallowSound, Swallow.Mouth);
		}
	}
}

void UPDWormWellComponent::PlayStateSound(const EPDChimneyState OldState) const
{
	const EPDChimneyState State = M_Motion.GetState();
	if (State == OldState)
	{
		return;
	}
	const FVector BetweenTheNecks(0.f, 0.f, 200.f);
	// One that sleeps already does not empty itself again when it dies.
	const bool bEmpties = State == EPDChimneyState::FallingAsleep
		|| (State == EPDChimneyState::Dying && OldState != EPDChimneyState::Asleep);
	if (bEmpties)
	{
		PlaySound(FallSound, BetweenTheNecks);
	}
	else if (State == EPDChimneyState::Waking)
	{
		PlaySound(WakeSound, BetweenTheNecks);
	}
}

void UPDWormWellComponent::PlaySound(USoundBase* const Sound, const FVector& LocalPlace) const
{
	const AActor* const Well = GetOwner();
	if (IsValid(Well))
	{
		PDBuilding::PlaySound(*Well, Sound, LocalPlace, {Attenuation, Concurrency, Volume});
	}
}

void UPDWormWellComponent::LeaveHusk() const
{
	AActor* const Well = GetOwner();
	if (IsValid(Well))
	{
		PDBuilding::LeaveHusk(*Well, HuskClass);
	}
}
