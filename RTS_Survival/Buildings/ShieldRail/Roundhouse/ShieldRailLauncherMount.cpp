// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Buildings/ShieldRail/Roundhouse/ShieldRailLauncherMount.h"

#include "Components/SkeletalMeshComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/Turret/Embedded/EmbeddedTurretsMaster.h"
#include "RTS_Survival/Weapons/Turret/TurretAnimInstance/TurretAnimInstance.h"

UShieldRailLauncherMount* UShieldRailLauncherMount::MountIfNeeded(AActor& Train, ACPPTurretsMaster& Turret)
{
	// As on the truck.
	constexpr float AxisHeight = 100.f;
	constexpr float HalfCircle = 180.f;
	AEmbeddedTurretsMaster* Launcher = Cast<AEmbeddedTurretsMaster>(&Turret);
	if (not IsValid(Launcher))
	{
		return nullptr;
	}
	USkeletalMeshComponent* Mesh = Launcher->FindComponentByClass<USkeletalMeshComponent>();
	if (not IsValid(Mesh))
	{
		RTSFunctionLibrary::ReportError(TEXT("Rail train: a turret without a mesh to turn, ") + Launcher->GetName());
		return nullptr;
	}
	UShieldRailLauncherMount* Mount = NewObject<UShieldRailLauncherMount>(&Train);
	Mount->M_Mesh = Mesh;
	Train.AddInstanceComponent(Mount);
	Mount->RegisterComponent();
	TScriptInterface<IEmbeddedTurretInterface> Owner;
	Owner.SetObject(Mount);
	Owner.SetInterface(Mount);
	// The truck has to turn for its launcher; a wagon cannot, so here the launcher turns all the way round.
	Launcher->InitEmbeddedTurret(Mesh, AxisHeight, false, -HalfCircle, HalfCircle, Owner, true, 0.f);
	return Mount;
}

float UShieldRailLauncherMount::GetCurrentTurretAngle_Implementation() const
{
	return M_Yaw;
}

void UShieldRailLauncherMount::SetTurretAngle_Implementation(const float NewAngle)
{
	M_Yaw = FRotator::NormalizeAxis(NewAngle);
	if (UTurretAnimInstance* Animation = FindAnimation())
	{
		Animation->SetYaw(M_Yaw);
	}
}

void UShieldRailLauncherMount::UpdateTargetPitch_Implementation(const float NewPitch)
{
	if (UTurretAnimInstance* Animation = FindAnimation())
	{
		Animation->SetPitch(NewPitch);
	}
}

// The rails hold the wagon.
bool UShieldRailLauncherMount::TurnBase_Implementation(const float Degrees)
{
	return false;
}

// The rockets leave their rails by themselves.
void UShieldRailLauncherMount::PlaySingleFireAnimation_Implementation(const int32 WeaponIndex)
{
}

void UShieldRailLauncherMount::PlayBurstFireAnimation_Implementation(const int32 WeaponIndex)
{
}

UTurretAnimInstance* UShieldRailLauncherMount::FindAnimation() const
{
	return M_Mesh.IsValid() ? Cast<UTurretAnimInstance>(M_Mesh->GetAnimInstance()) : nullptr;
}
