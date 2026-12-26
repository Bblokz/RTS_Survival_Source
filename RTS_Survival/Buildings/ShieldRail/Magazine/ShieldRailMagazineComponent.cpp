// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailMagazineComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailCar.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSupplyComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "ShieldRailMagazineSettings.h"
#include "ShieldRailMagazineWreck.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailMagazine, Log, All);

namespace ShieldRailMagazinePrivate
{
	constexpr double ExpectSeconds = 1.0;
	constexpr double BlinkSeconds = 0.4;
	// A cart that is further from its place than this drives away.
	constexpr double CartTolerance = 200.0;
}

UShieldRailMagazineComponent::UShieldRailMagazineComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

UShieldRailMagazineComponent* UShieldRailMagazineComponent::FindOrAdd(
	AActor& Building, AShieldRailBase& Base, const int32 RegionId)
{
	UShieldRailMagazineComponent* Magazine = Building.FindComponentByClass<UShieldRailMagazineComponent>();
	if (not IsValid(Magazine))
	{
		Magazine = NewObject<UShieldRailMagazineComponent>(&Building);
		Magazine->RegisterComponent();
		Building.AddInstanceComponent(Magazine);
	}
	Magazine->M_Base = &Base;
	Magazine->M_RegionId = RegionId;
	return Magazine;
}

void UShieldRailMagazineComponent::BeginPlay()
{
	Super::BeginPlay();
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		SetComponentTickEnabled(false);
		return;
	}
	if (ABuildingExpansion* Building = GetBuilding())
	{
		Building->OnUnitDies.AddUObject(this, &UShieldRailMagazineComponent::OnBuildingDies);
	}
}

void UShieldRailMagazineComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ABuildingExpansion* Building = GetBuilding())
	{
		Building->OnUnitDies.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

ABuildingExpansion* UShieldRailMagazineComponent::GetBuilding() const
{
	return Cast<ABuildingExpansion>(GetOwner());
}

bool UShieldRailMagazineComponent::GetCanWork() const
{
	ABuildingExpansion* Building = GetBuilding();
	return RTSFunctionLibrary::RTSIsValid(Building) && Building->GetIsStanding() &&
		not UShieldRailSupplyComponent::GetIsCutOff(Building);
}

FVector UShieldRailMagazineComponent::GetCartPlace() const
{
	return GetOwner()->GetActorTransform().TransformPositionNoScale(
		FVector(ShieldRailMagazineLayout::CartX, 0.0, ShieldRailMagazineLayout::PlateTop));
}

void UShieldRailMagazineComponent::SetKind(const EShieldRailShellKind Kind)
{
	M_Kind = Kind;
	M_Rig.ShowKind(Kind);
	UE_LOG(LogShieldRailMagazine, Log, TEXT("SHIELD_RAIL_MAGAZINE building=%s kind=%d"),
	       *GetNameSafe(GetOwner()), static_cast<int32>(Kind));
}

void UShieldRailMagazineComponent::ExpectCart()
{
	M_ExpectedUntil = GetWorld()->GetTimeSeconds() + ShieldRailMagazinePrivate::ExpectSeconds;
}

void UShieldRailMagazineComponent::TakeCart(AShieldRailCar& Car, const int32 Trays, const EShieldRailShellKind Kind)
{
	if (M_Car == &Car)
	{
		return;
	}
	M_Cycle.StopLoad();
	M_Car = &Car;
	M_TraysOnCart = Trays;
	M_KindOnCart = Kind;
}

void UShieldRailMagazineComponent::LetCartGo(const AShieldRailCar& Car)
{
	if (M_Car == &Car)
	{
		M_Car.Reset();
		M_Cycle.StopLoad();
	}
}

void UShieldRailMagazineComponent::TickComponent(
	const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ABuildingExpansion* Building = GetBuilding();
	if (not RTSFunctionLibrary::RTSIsValid(Building) || not Building->GetIsStanding())
	{
		return;
	}
	if (not M_Rig.GetIsMade())
	{
		Raise();
		return;
	}
	const bool bWasAtRest = M_Cycle.GetIsClosed();
	AdvanceCycle(DeltaTime * GetDefault<UShieldRailMagazineSettings>()->SpeedFactor);
	if (not bWasAtRest || not M_Cycle.GetIsClosed())
	{
		ShowPose();
	}
	UpdateProtection();
}

void UShieldRailMagazineComponent::AdvanceCycle(const double Seconds)
{
	const AShieldRailCar* Car = M_Car.Get();
	const bool bIsCartThere = IsValid(Car) && GetCanWork() &&
		FVector::Dist2D(Car->GetActorLocation(), GetCartPlace()) < ShieldRailMagazinePrivate::CartTolerance;
	if (not bIsCartThere && M_Cycle.GetIsLoading())
	{
		M_Cycle.StopLoad();
	}
	const bool bIsCartFull = M_TraysOnCart >= ShieldRailMagazineLayout::TraysPerCart;
	if (bIsCartThere && not bIsCartFull && not M_Cycle.GetIsLoading())
	{
		const FVector Place = GetOwner()->GetActorTransform().InverseTransformPositionNoScale(Car->GetActorLocation());
		M_Cycle.StartLoad(FVector2D(Place), M_TraysOnCart);
	}
	const bool bIsExpected = GetCanWork() && GetWorld()->GetTimeSeconds() < M_ExpectedUntil;
	if (bIsExpected || (bIsCartThere && not bIsCartFull))
	{
		M_Cycle.Open(M_TraysOnCart > 0 && bIsCartThere && not bIsCartFull ? M_KindOnCart : M_Kind);
	}
	else
	{
		M_Cycle.Close();
	}
	M_Cycle.Advance(Seconds);
	if (M_Cycle.GetIsLoading() && M_Cycle.GetLoadedCount() != M_TraysOnCart)
	{
		M_TraysOnCart = M_Cycle.GetLoadedCount();
		M_KindOnCart = M_Cycle.GetKind();
	}
}

void UShieldRailMagazineComponent::Raise()
{
	UStaticMeshComponent* Mesh = GetBuilding()->GetBuildingMeshComponent();
	if (not IsValid(Mesh))
	{
		RTSFunctionLibrary::ReportError(TEXT("Sunken magazine: the building has no mesh."));
		SetComponentTickEnabled(false);
		return;
	}
	Mesh->SetStaticMesh(GetDefault<UShieldRailMagazineSettings>()->Bunker.LoadSynchronous());
	// The slots of the mesh that stood here while it was built are in another order.
	Mesh->EmptyOverrideMaterials();
	M_Rig.Create(*GetOwner(), *Mesh);
	M_Rig.ShowKind(M_Kind);
	ShowPose();
}

void UShieldRailMagazineComponent::ShowPose()
{
	M_Rig.Place(M_Cycle.GetPose(), M_Cycle.GetKind());
	const double Blink = FMath::Fmod(GetWorld()->GetTimeSeconds(), 2.0 * ShieldRailMagazinePrivate::BlinkSeconds);
	M_Rig.ShowWarning(M_Cycle.GetIsWarning() && Blink < ShieldRailMagazinePrivate::BlinkSeconds);
}

void UShieldRailMagazineComponent::UpdateProtection()
{
	const bool bIsClosed = M_Cycle.GetPose().GetIsClosed();
	if (bIsClosed == bM_WasClosed)
	{
		return;
	}
	bM_WasClosed = bIsClosed;
	const UShieldRailMagazineSettings& Settings = *GetDefault<UShieldRailMagazineSettings>();
	if (UHealthComponent* Health = GetOwner()->FindComponentByClass<UHealthComponent>())
	{
		Health->SetDamageReductionMultiplier(bIsClosed ? Settings.DamageFactorClosed : Settings.DamageFactorOpen);
	}
	UE_LOG(LogShieldRailMagazine, Log, TEXT("SHIELD_RAIL_MAGAZINE building=%s closed=%d trays_on_cart=%d"),
	       *GetOwner()->GetName(), bIsClosed ? 1 : 0, M_TraysOnCart);
}

void UShieldRailMagazineComponent::OnBuildingDies()
{
	SetComponentTickEnabled(false);
	const ABuildingExpansion* Building = GetBuilding();
	const UStaticMeshComponent* Mesh = IsValid(Building) ? Building->GetBuildingMeshComponent() : nullptr;
	// One that is still being built holds no shells yet.
	if (not M_Rig.GetIsMade() || not IsValid(Mesh) || not M_Base.IsValid())
	{
		return;
	}
	const AShieldRailCar* Car = M_Car.Get();
	const bool bIsCartThere = IsValid(Car) &&
		FVector::Dist2D(Car->GetActorLocation(), GetCartPlace()) < ShieldRailMagazinePrivate::CartTolerance;
	const FTransform Place(Mesh->GetComponentRotation(), Mesh->GetComponentLocation());
	M_Rig.Destroy();
	AShieldRailMagazineWreck::BlowUp(*M_Base, M_RegionId, Place);
	if (bIsCartThere)
	{
		M_Car->Retire();
	}
	M_Car.Reset();
}
