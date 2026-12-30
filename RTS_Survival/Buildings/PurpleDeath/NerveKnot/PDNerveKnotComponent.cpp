// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDNerveKnotComponent.h"

#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Buildings/PurpleDeath/PDBuildingEnd.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"

const FName UPDNerveKnotComponent::MoveTag = TEXT("PDKnot");
const FName UPDNerveKnotComponent::WitherTag = TEXT("PDWither");

UPDNerveKnotComponent::UPDNerveKnotComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UPDNerveKnotComponent::BeginPlay()
{
	Super::BeginPlay();
	if (FindMeshes() == 0)
	{
		RTSFunctionLibrary::ReportError("The nerve knot " + GetNameSafe(GetOwner()) + " needs a mesh with the tag PDKnot");
	}
	M_Motion.StartAt(FMath::FRand(), Settings);
	M_LastPose = M_Motion.GetPose().AsVector();
	ShowPose();
}

int32 UPDNerveKnotComponent::FindMeshes()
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

bool UPDNerveKnotComponent::GetHasEverySound() const
{
	return TurnSound && AlarmSound && ResearchSound && FallSound && WakeSound && Attenuation && Concurrency;
}

void UPDNerveKnotComponent::FeelEnemy(const FVector EnemyLocation)
{
	const AActor* const Knot = GetOwner();
	if (not IsValid(Knot))
	{
		return;
	}
	const FVector Local = Knot->GetActorTransform().InverseTransformPosition(EnemyLocation);
	// Right on top of it there is no side to point at.
	constexpr double NearestCm = 1.0;
	if (Local.SizeSquared2D() < FMath::Square(NearestCm) || not M_Motion.FeelEnemy(FMath::Atan2(Local.Y, Local.X)))
	{
		return;
	}
	PlaySound(AlarmSound);
	OnAlarm.Broadcast(EnemyLocation);
}

void UPDNerveKnotComponent::SetResearching(const bool bNewResearching)
{
	M_Motion.SetResearching(bNewResearching);
}

void UPDNerveKnotComponent::SetAsleep(const bool bNewAsleep)
{
	M_Motion.SetAsleep(bNewAsleep);
}

void UPDNerveKnotComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                          FActorComponentTickFunction* const ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	AActor* const Knot = GetOwner();
	// Read here and not told by the building, because the copy on a co-op guest dies without the events of the host.
	if (not M_Motion.GetIsDying() && IsValid(Knot) && not Knot->IsUnitAlive())
	{
		PDBuilding::HideHealthBar(*Knot);
		M_Motion.StartDeath();
	}
	const EPDKnotState OldState = M_Motion.GetState();
	const double OldRow = M_Motion.GetPose().Row;
	M_LastPose = M_Motion.GetPose().AsVector();
	M_LastAlarm = M_Motion.GetAlarm().AsVector();
	M_Motion.Advance(DeltaTime, Settings);
	ShowPose();
	PlayStateSound(OldState);
	PlayLoopSounds(OldState, OldRow);
	if (M_Motion.GetState() == EPDKnotState::Dead)
	{
		SetComponentTickEnabled(false);
		if (IsValid(Knot))
		{
			// Last: it destroys the building.
			PDBuilding::LeaveHusk(*Knot, HuskClass);
		}
	}
}

void UPDNerveKnotComponent::ShowPose()
{
	const FVector4 Pose = M_Motion.GetPose().AsVector();
	for (const TWeakObjectPtr<UPrimitiveComponent>& Mesh : M_Moving)
	{
		if (Mesh.IsValid())
		{
			Mesh->SetCustomPrimitiveDataVector4(PDKnotPrimitiveData::Pose, Pose);
			Mesh->SetCustomPrimitiveDataVector4(PDKnotPrimitiveData::LastPose, M_LastPose);
			Mesh->SetCustomPrimitiveDataVector4(PDKnotPrimitiveData::Alarm, M_Motion.GetAlarm().AsVector());
			Mesh->SetCustomPrimitiveDataVector4(PDKnotPrimitiveData::LastAlarm, M_LastAlarm);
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
			Mesh->SetCustomPrimitiveDataVector4(PDKnotPrimitiveData::Pose, GroundPose);
			Mesh->SetCustomPrimitiveDataVector4(PDKnotPrimitiveData::LastPose, GroundPose);
		}
	}
}

void UPDNerveKnotComponent::PlayStateSound(const EPDKnotState OldState) const
{
	const EPDKnotState State = M_Motion.GetState();
	if (State == OldState)
	{
		return;
	}
	// One that lies already falls no more when it dies.
	if (State == EPDKnotState::FallingAsleep || (State == EPDKnotState::Dying && OldState != EPDKnotState::Asleep))
	{
		PlaySound(FallSound);
	}
	else if (State == EPDKnotState::Waking)
	{
		PlaySound(WakeSound);
	}
}

void UPDNerveKnotComponent::PlayLoopSounds(const EPDKnotState OldState, const double OldRow) const
{
	const EPDKnotState State = M_Motion.GetState();
	const double Row = M_Motion.GetPose().Row;
	const bool bHasStartedAgain = Row < OldRow;
	if (State == EPDKnotState::Researching && (OldState != State || bHasStartedAgain))
	{
		PlaySound(ResearchSound);
	}
	// While it points at an enemy it does not turn to another side.
	if (State != EPDKnotState::Listening || OldState != State || bHasStartedAgain || M_Motion.GetAlarm().GetIsActive())
	{
		return;
	}
	for (const float Seconds : TurnSeconds)
	{
		const double TurnRow = Seconds * Settings.RowsPerSecond;
		if (OldRow < TurnRow && TurnRow <= Row)
		{
			PlaySound(TurnSound);
		}
	}
}

void UPDNerveKnotComponent::PlaySound(USoundBase* const Sound) const
{
	const AActor* const Knot = GetOwner();
	if (not IsValid(Knot))
	{
		return;
	}
	PDBuilding::FSoundSettings How;
	How.Attenuation = Attenuation;
	How.Concurrency = Concurrency;
	How.Volume = Volume;
	const FVector Crown(0.f, 0.f, 600.f);
	PDBuilding::PlaySound(*Knot, Sound, Crown, How);
}
