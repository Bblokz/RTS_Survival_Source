// Copyright (C) Bas Blokzijl - All rights reserved.

#include "AddOnArmorPanelsComponent.h"

#include "AddOnArmorPanelDebris.h"
#include "Components/ChildActorComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceArrayFunctionLibrary.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace AddOnArmorPanelsComponentConstants
{
	// Shot-off panels leave the hull's face, drift away from the impact along the hull and get a small upward kick.
	constexpr float MinOutwardSpeed = 250.f;
	constexpr float MaxOutwardSpeed = 450.f;
	constexpr float MaxSpreadSpeed = 150.f;
	constexpr float MinUpKick = 120.f;
	constexpr float MaxUpKick = 320.f;
	// Tumble, in rad/s.
	constexpr float MinSpinSpeed = 4.f;
	constexpr float MaxSpinSpeed = 14.f;
	// How far below the burst the ground is searched for.
	constexpr float GroundTraceDepth = 2000.f;
	// The death blast throws the remaining panels harder than a hit, and pushes them along the killing shot.
	constexpr float DeathBlastSpeedScale = 1.6f;
	constexpr float DeathKillShotPushSpeed = 200.f;
}

UAddOnArmorPanelsComponent::UAddOnArmorPanelsComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	M_DebrisSystem = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(AddOnArmorPanelDebris::SystemPath));

	// Side skirts: each side's panels cover the upper and lower side plates of the hull.
	FAddOnArmorPanelZoneSettings LeftZone;
	LeftZone.Side = EAddOnArmorPanelSide::Left;
	LeftZone.CoveredPlateTypes = {EArmorPlate::Plate_SideLeft, EArmorPlate::Plate_SideLowerLeft};
	FAddOnArmorPanelZoneSettings RightZone;
	RightZone.Side = EAddOnArmorPanelSide::Right;
	RightZone.CoveredPlateTypes = {EArmorPlate::Plate_SideRight, EArmorPlate::Plate_SideLowerRight};
	M_ZoneSettings = {LeftZone, RightZone};
}

void UAddOnArmorPanelsComponent::InstallAddOnArmorZones(UArmorCalculation* ArmorCalculation)
{
	// The tank may retry its module finalization; the zones install (or report their setup error) once.
	if (M_ArmorCalculation.IsValid())
	{
		return;
	}
	M_ArmorCalculation = ArmorCalculation;
	const UAddOnArmorPanelLayout* Layout = nullptr;
	M_PanelMesh = FindPanelMesh(Layout);
	if (not GetIsValidArmorCalculation() || not GetIsValidPanelMesh())
	{
		return;
	}
	M_ArmorMesh = FindArmorMesh(*ArmorCalculation);
	if (not M_ArmorMesh.IsValid())
	{
		RTSFunctionLibrary::ReportError(TEXT("UAddOnArmorPanelsComponent: neither the panel mesh nor a parent of it is")
			TEXT(" registered for armour on ") + GetNameSafe(GetOwner())
			+ TEXT("; set up the hull (or turret) armour before the module setup completes."));
		return;
	}
	if (not CachePanelCentres(*M_PanelMesh, *Layout))
	{
		return;
	}
	CacheDebris(*Layout);
	CacheArmorOffSoundWeight();
	for (const FAddOnArmorPanelZoneSettings& Settings : M_ZoneSettings)
	{
		(void)InstallZone(Settings);
	}
	if (M_TakenDownPanelMask != 0)
	{
		ApplyTakenDownZones();
		WriteHiddenPanelMask();
	}
	M_ZoneHitHandle = ArmorCalculation->GetOnAddOnArmorZoneHit().AddUObject(
		this, &UAddOnArmorPanelsComponent::OnAddOnArmorZoneHit);
}

void UAddOnArmorPanelsComponent::OnAddOnArmorModuleStateChanged(const FModuleStateChange& Change)
{
	const int32 ZoneIndex = FindZoneIndexByModuleId(Change.ModuleId);
	if (ZoneIndex == INDEX_NONE)
	{
		return;
	}
	SyncZoneFromModuleState(ZoneIndex, true);
}

void UAddOnArmorPanelsComponent::SyncAllZonesFromModuleState(const bool bThrowDebris)
{
	for (int32 ZoneIndex = 0; ZoneIndex < M_Zones.Num(); ++ZoneIndex)
	{
		SyncZoneFromModuleState(ZoneIndex, bThrowDebris);
	}
}

void UAddOnArmorPanelsComponent::BlowOffIntactPanelsOnDeath(const FVector& KillShotDirection)
{
	if (bM_HasBlownOffPanelsOnDeath)
	{
		return;
	}
	bM_HasBlownOffPanelsOnDeath = true;
	UnbindZoneHit();
	const int32 PreviousMask = M_HiddenPanelMask;
	const FVector ShotPush = KillShotDirection.GetSafeNormal()
		* AddOnArmorPanelsComponentConstants::DeathKillShotPushSpeed;
	bool bHasPlayedSound = false;
	for (FAddOnArmorPanelZoneState& Zone : M_Zones)
	{
		const int32 PreviousHiddenCount = Zone.HiddenPanelOrder.Num();
		while (HidePanelClosestToLastHit(Zone))
		{
		}
		const int32 NewlyHiddenCount = Zone.HiddenPanelOrder.Num() - PreviousHiddenCount;
		if (NewlyHiddenCount <= 0)
		{
			continue;
		}
		// One clang for the whole blast; the death explosion carries the rest.
		if (not bHasPlayedSound)
		{
			PlayArmorOffSound(Zone);
			bHasPlayedSound = true;
		}
		ThrowPanelDebris(Zone, MakeArrayView(Zone.HiddenPanelOrder).Slice(PreviousHiddenCount, NewlyHiddenCount),
		                 AddOnArmorPanelsComponentConstants::DeathBlastSpeedScale, ShotPush);
	}
	if (M_HiddenPanelMask != PreviousMask)
	{
		WriteHiddenPanelMask();
		M_OnAddOnArmorPanelsChanged.Broadcast(M_HiddenPanelMask, true);
	}
}

void UAddOnArmorPanelsComponent::RegrowZones(const float HealthFraction)
{
	if (bM_HasBlownOffPanelsOnDeath || not GetIsValidArmorCalculation())
	{
		return;
	}
	for (int32 ZoneIndex = 0; ZoneIndex < M_Zones.Num(); ++ZoneIndex)
	{
		// A gain within one state sends no transition, so the panels are synced here.
		if (M_ArmorCalculation->RegrowAddOnArmorModule(M_Zones[ZoneIndex].ModuleId, HealthFraction))
		{
			SyncZoneFromModuleState(ZoneIndex, false);
		}
	}
}

bool UAddOnArmorPanelsComponent::GetIsSideIntact(const EAddOnArmorPanelSide MeshSide) const
{
	for (int32 PanelIndex = 0; PanelIndex < M_PanelMeshSides.Num(); ++PanelIndex)
	{
		if (M_PanelMeshSides[PanelIndex] == MeshSide && (M_HiddenPanelMask & (1 << PanelIndex)) != 0)
		{
			return false;
		}
	}
	return true;
}

bool UAddOnArmorPanelsComponent::GetHasIntactPanels(const EAddOnArmorPanelSide Side) const
{
	return M_Zones.ContainsByPredicate([this, Side](const FAddOnArmorPanelZoneState& Zone)
	{
		return Zone.PanelIndices.ContainsByPredicate([this, Side](const int32 PanelIndex)
		{
			return (M_HiddenPanelMask & (1 << PanelIndex)) == 0 && GetPanelVehicleSide(PanelIndex) == Side;
		});
	});
}

TArray<FVector> UAddOnArmorPanelsComponent::GetPanelWorldCentres() const
{
	TArray<FVector> WorldCentres;
	// Listeners may ask while the vehicle is being torn down; that is no error.
	if (not M_PanelMesh.IsValid())
	{
		return WorldCentres;
	}
	for (int32 PanelIndex = 0; PanelIndex < M_PanelCentres.Num(); ++PanelIndex)
	{
		WorldCentres.Add(GetPanelWorldCentre(PanelIndex));
	}
	return WorldCentres;
}

bool UAddOnArmorPanelsComponent::KnockOffPanel(const int32 PanelIndex)
{
	const int32 ZoneIndex = M_Zones.IndexOfByPredicate([PanelIndex](const FAddOnArmorPanelZoneState& Zone)
	{
		return Zone.PanelIndices.Contains(PanelIndex) && not Zone.HiddenPanelOrder.Contains(PanelIndex);
	});
	if (bM_HasBlownOffPanelsOnDeath || ZoneIndex == INDEX_NONE || not GetIsValidArmorCalculation())
	{
		return false;
	}
	FAddOnArmorPanelZoneState& Zone = M_Zones[ZoneIndex];
	const TGuardValue<int32> KnockOffGuard(M_PanelToKnockOff, PanelIndex);
	// Debris flies from the last hit, so the hit is put on this panel's centre.
	Zone.LastHitPosition = M_PanelCentres[PanelIndex];
	Zone.bHasLastHit = true;
	const int32 PanelCount = Zone.PanelIndices.Num();
	const int32 HiddenCount = Zone.HiddenPanelOrder.Num() + 1;
	// Half a panel above the step of GetHiddenPanelTarget, so rounding cannot take one more or one less.
	constexpr float HalfPanel = 0.5f;
	const float NewHealth01 = HiddenCount >= PanelCount ? 0.f : 1.f - (HiddenCount - HalfPanel) / PanelCount;
	(void)M_ArmorCalculation->LowerAddOnArmorModuleTo(Zone.ModuleId, NewHealth01);
	// A loss within one state sends no transition, so the panels are synced here.
	SyncZoneFromModuleState(ZoneIndex, true);
	return (M_HiddenPanelMask & (1 << PanelIndex)) != 0;
}

void UAddOnArmorPanelsComponent::SetPanelCentreOverride(const int32 PanelIndex, const FVector& MeshSpaceCentre)
{
	// The zones are sorted by the centres of the layout, so those stay until the zones are installed.
	if (not M_Zones.IsEmpty() && M_PanelCentres.IsValidIndex(PanelIndex))
	{
		M_PanelCentres[PanelIndex] = MeshSpaceCentre;
	}
}

void UAddOnArmorPanelsComponent::SetPanelsTakenDown(const int32 PanelMask)
{
	if (M_TakenDownPanelMask == PanelMask)
	{
		return;
	}
	M_TakenDownPanelMask = PanelMask;
	// Before the zones install, or on a vehicle that is being torn down, there is nothing to switch.
	if (M_Zones.IsEmpty() || not M_ArmorCalculation.IsValid() || not M_PanelMesh.IsValid())
	{
		return;
	}
	ApplyTakenDownZones();
	WriteHiddenPanelMask();
}

void UAddOnArmorPanelsComponent::ApplyTakenDownZones() const
{
	if (not GetIsValidArmorCalculation())
	{
		return;
	}
	const int32 PanelsNotOnVehicle = M_HiddenPanelMask | M_TakenDownPanelMask;
	for (const FAddOnArmorPanelZoneState& Zone : M_Zones)
	{
		int32 ZoneMask = 0;
		for (const int32 PanelIndex : Zone.PanelIndices)
		{
			ZoneMask |= 1 << PanelIndex;
		}
		const bool bIsTakenDown =
			(ZoneMask & M_TakenDownPanelMask) != 0 && (ZoneMask & PanelsNotOnVehicle) == ZoneMask;
		M_ArmorCalculation->SetAddOnArmorTakenDown(Zone.ModuleId, bIsTakenDown);
	}
}

void UAddOnArmorPanelsComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnbindZoneHit();
	Super::EndPlay(EndPlayReason);
}

void UAddOnArmorPanelsComponent::UnbindZoneHit()
{
	if (M_ArmorCalculation.IsValid() && M_ZoneHitHandle.IsValid())
	{
		M_ArmorCalculation->GetOnAddOnArmorZoneHit().Remove(M_ZoneHitHandle);
	}
	M_ZoneHitHandle.Reset();
}

bool UAddOnArmorPanelsComponent::GetIsValidPanelMesh() const
{
	if (M_PanelMesh.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_PanelMesh",
		"GetIsValidPanelMesh",
		GetOwner());
	return false;
}

bool UAddOnArmorPanelsComponent::GetIsValidArmorCalculation() const
{
	if (M_ArmorCalculation.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_ArmorCalculation",
		"GetIsValidArmorCalculation",
		GetOwner());
	return false;
}

bool UAddOnArmorPanelsComponent::GetIsValidDebrisSystem() const
{
	if (IsValid(M_LoadedDebrisSystem))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_LoadedDebrisSystem",
		"GetIsValidDebrisSystem",
		GetOwner());
	return false;
}

UStaticMeshComponent* UAddOnArmorPanelsComponent::FindPanelMesh(const UAddOnArmorPanelLayout*& OutLayout) const
{
	OutLayout = nullptr;
	for (UStaticMeshComponent* MeshComponent : GetPanelMeshCandidates())
	{
		UStaticMesh* Mesh = IsValid(MeshComponent) ? MeshComponent->GetStaticMesh() : nullptr;
		if (not IsValid(Mesh) || GetIsPanelMeshClaimed(MeshComponent))
		{
			continue;
		}
		OutLayout = Mesh->GetAssetUserData<UAddOnArmorPanelLayout>();
		if (IsValid(OutLayout))
		{
			return MeshComponent;
		}
	}
	return nullptr;
}

TArray<UStaticMeshComponent*> UAddOnArmorPanelsComponent::GetPanelMeshCandidates() const
{
	TArray<UStaticMeshComponent*> Candidates;
	const AActor* const Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return Candidates;
	}
	if (not bM_IsOnTurret)
	{
		Owner->GetComponents(Candidates);
		return Candidates;
	}
	const TInlineComponentArray<UChildActorComponent*> TurretMounts(Owner);
	for (const UChildActorComponent* const TurretMount : TurretMounts)
	{
		const AActor* const Turret = IsValid(TurretMount) ? TurretMount->GetChildActor() : nullptr;
		if (not IsValid(Turret))
		{
			continue;
		}
		const TInlineComponentArray<UStaticMeshComponent*> TurretMeshes(Turret);
		Candidates.Append(TurretMeshes);
	}
	return Candidates;
}

bool UAddOnArmorPanelsComponent::GetIsPanelMeshClaimed(const UStaticMeshComponent* PanelMesh) const
{
	const TInlineComponentArray<UAddOnArmorPanelsComponent*> PanelComponents(GetOwner());
	return PanelComponents.ContainsByPredicate([this, PanelMesh](const UAddOnArmorPanelsComponent* const Panels)
	{
		return Panels != this && IsValid(Panels) && Panels->M_PanelMesh.Get() == PanelMesh;
	});
}

UMeshComponent* UAddOnArmorPanelsComponent::FindArmorMesh(const UArmorCalculation& ArmorCalculation) const
{
	if (bM_IsOnTurret)
	{
		return FindTurretArmorMesh(ArmorCalculation);
	}
	// Panels baked into the hull share its armour; a bolted-on panel mesh covers the plates of the mesh it hangs on.
	for (USceneComponent* Component = M_PanelMesh.Get(); IsValid(Component); Component = Component->GetAttachParent())
	{
		UMeshComponent* const Mesh = Cast<UMeshComponent>(Component);
		if (IsValid(Mesh) && ArmorCalculation.GetIsMeshRegisteredForArmor(Mesh))
		{
			return Mesh;
		}
	}
	// A panel mesh beside the hull (both on the track mesh): the hull registers its armour first, turrets later.
	return ArmorCalculation.GetArmorSetup().MeshWithArmor0.Get();
}

UMeshComponent* UAddOnArmorPanelsComponent::FindTurretArmorMesh(const UArmorCalculation& ArmorCalculation) const
{
	const AActor* const Turret = M_PanelMesh->GetOwner();
	// Stays on the turret actor: the attach chain goes on to the hull mesh, whose plates these panels do not cover.
	for (USceneComponent* Component = M_PanelMesh.Get(); IsValid(Component) && Component->GetOwner() == Turret;
	     Component = Component->GetAttachParent())
	{
		UMeshComponent* const Mesh = Cast<UMeshComponent>(Component);
		if (IsValid(Mesh) && ArmorCalculation.GetIsMeshRegisteredForArmor(Mesh))
		{
			return Mesh;
		}
	}
	// The armour is often registered on a separate collision mesh beside the panel mesh.
	const FArmorSetup ArmorSetup = ArmorCalculation.GetArmorSetup();
	for (UMeshComponent* const Mesh : {
		     ArmorSetup.MeshWithArmor0.Get(), ArmorSetup.MeshWithArmor1.Get(), ArmorSetup.MeshWithArmor2.Get(),
		     ArmorSetup.MeshWithArmor3.Get()
	     })
	{
		if (IsValid(Mesh) && Mesh->GetOwner() == Turret)
		{
			return Mesh;
		}
	}
	return nullptr;
}

bool UAddOnArmorPanelsComponent::CachePanelCentres(const UStaticMeshComponent& PanelMesh,
                                                   const UAddOnArmorPanelLayout& Layout)
{
	const TArray<FAddOnArmorPanel>& Panels = Layout.GetPanels();
	if (Panels.IsEmpty() || Panels.Num() > AddOnArmorPanelMask::MaxPanelsPerMesh)
	{
		RTSFunctionLibrary::ReportError(FString::Printf(
			TEXT("UAddOnArmorPanelsComponent: the panel layout of %s has %d panels (1 to %d supported)."),
			*GetNameSafe(PanelMesh.GetStaticMesh()), Panels.Num(), AddOnArmorPanelMask::MaxPanelsPerMesh));
		return false;
	}
	M_PanelCentres.Reset();
	M_PanelMeshSides.Reset();
	for (const FAddOnArmorPanel& Panel : Panels)
	{
		M_PanelCentres.Add(Panel.MeshSpaceCentre);
		M_PanelMeshSides.Add(Panel.Side);
	}
	return true;
}

FVector UAddOnArmorPanelsComponent::GetPanelWorldCentre(const int32 PanelIndex) const
{
	if (not GetIsValidPanelMesh() || not M_PanelCentres.IsValidIndex(PanelIndex))
	{
		return FVector::ZeroVector;
	}
	return M_PanelMesh->GetComponentTransform().TransformPosition(M_PanelCentres[PanelIndex]);
}

EAddOnArmorPanelSide UAddOnArmorPanelsComponent::GetPanelZoneSide(const int32 PanelIndex) const
{
	// A turning turret has no fixed left and right on the vehicle.
	return bM_IsOnTurret ? M_PanelMeshSides[PanelIndex] : GetPanelVehicleSide(PanelIndex);
}

EAddOnArmorPanelSide UAddOnArmorPanelsComponent::GetPanelVehicleSide(const int32 PanelIndex) const
{
	// The vehicle's side, not the mesh's: hull components can be mounted rotated on the actor.
	const FVector OwnerSpaceCentre = GetOwner()->GetActorTransform().InverseTransformPosition(
		GetPanelWorldCentre(PanelIndex));
	return OwnerSpaceCentre.Y < 0.0 ? EAddOnArmorPanelSide::Left : EAddOnArmorPanelSide::Right;
}

FVector UAddOnArmorPanelsComponent::GetPanelOutwardDirection(const int32 PanelIndex,
                                                             const FTransform& MeshTransform) const
{
	const bool bIsMeshRightSide = M_PanelMeshSides[PanelIndex] == EAddOnArmorPanelSide::Right;
	const FVector SideDirection(0.0, bIsMeshRightSide ? 1.0 : -1.0, 0.0);
	// Turret panels also hang on the front and rear, so they fly away from the turret's centre.
	const FVector MeshDirection = bM_IsOnTurret
		? M_PanelCentres[PanelIndex].GetSafeNormal2D(UE_SMALL_NUMBER, SideDirection)
		: SideDirection;
	return MeshTransform.GetRotation().RotateVector(MeshDirection);
}

void UAddOnArmorPanelsComponent::CacheDebris(const UAddOnArmorPanelLayout& Layout)
{
	M_PanelDebrisMeshes.Reset();
	M_OwnSideDebrisMask = 0;
	int32 PanelsWithoutDebris = 0;
	for (int32 PanelIndex = 0; PanelIndex < Layout.GetPanels().Num(); ++PanelIndex)
	{
		bool bIsOwnSideMesh = false;
		UStaticMesh* const DebrisMesh = Layout.GetDebrisMeshForPanel(PanelIndex, bIsOwnSideMesh);
		M_PanelDebrisMeshes.Add(DebrisMesh);
		M_OwnSideDebrisMask |= bIsOwnSideMesh ? 1 << PanelIndex : 0;
		PanelsWithoutDebris += IsValid(DebrisMesh) ? 0 : 1;
	}
	if (PanelsWithoutDebris > 0)
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("UAddOnArmorPanelsComponent: the panel hull %s of %s has no")
			TEXT(" debris panel mesh for %d panels, so they vanish without debris when shot off. Cut one panel out with")
			TEXT(" RTS.AddOnArmor.ExtractPanelDebris (AddOnArmorPanels/AGENTS.md)."),
			*GetNameSafe(M_PanelMesh->GetStaticMesh()), *GetNameSafe(GetOwner()), PanelsWithoutDebris));
	}
	if (PanelsWithoutDebris == M_PanelDebrisMeshes.Num())
	{
		return;
	}
	M_LoadedDebrisSystem = M_DebrisSystem.LoadSynchronous();
	(void)GetIsValidDebrisSystem();
}

void UAddOnArmorPanelsComponent::CacheArmorOffSoundWeight()
{
	const URTSComponent* const RTSComponent = GetOwner()->FindComponentByClass<URTSComponent>();
	if (not IsValid(RTSComponent))
	{
		RTSFunctionLibrary::ReportWarning(TEXT("UAddOnArmorPanelsComponent: ") + GetNameSafe(GetOwner())
			+ TEXT(" has no RTS component; shot-off panels play the medium armour-off sound."));
		return;
	}
	M_ArmorOffSoundWeight = UAddOnArmorPanelAudioSubsystem::GetSoundWeightForTank(
		RTSComponent->GetSubtypeAsTankSubtype());
}

bool UAddOnArmorPanelsComponent::InstallZone(const FAddOnArmorPanelZoneSettings& Settings)
{
	FAddOnArmorPanelZoneState Zone;
	for (int32 PanelIndex = 0; PanelIndex < M_PanelCentres.Num(); ++PanelIndex)
	{
		if (Settings.bCoversBothSides || GetPanelZoneSide(PanelIndex) == Settings.Side)
		{
			Zone.PanelIndices.Add(PanelIndex);
		}
	}
	if (Zone.PanelIndices.IsEmpty() || Settings.CoveredPlateTypes.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(TEXT("UAddOnArmorPanelsComponent: a zone without panels or covered plates on ")
			+ GetNameSafe(GetOwner()));
		return false;
	}

	UArmorCalculation* ArmorCalculation = M_ArmorCalculation.Get();
	TArray<FAddOnArmorPlateBinding> CoveredPlates;
	for (const EArmorPlate PlateType : Settings.CoveredPlateTypes)
	{
		// Not every hull registers every side plate type (some have no lower side box); cover the ones it has.
		if (not ArmorCalculation->SetAddOnArmorOfPlateType(M_ArmorMesh.Get(), PlateType, Settings.AddOnArmorValue))
		{
			RTSFunctionLibrary::ReportWarning(TEXT("UAddOnArmorPanelsComponent: ") + UEnum::GetValueAsString(PlateType)
				+ TEXT(" is not registered on the armour mesh of ") + GetNameSafe(GetOwner()) + TEXT("; the zone skips it."));
			continue;
		}
		FAddOnArmorPlateBinding Binding;
		Binding.MeshWithArmor = M_ArmorMesh.Get();
		Binding.PlateType = PlateType;
		CoveredPlates.Add(Binding);
	}
	if (CoveredPlates.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(TEXT("UAddOnArmorPanelsComponent: none of a zone's plate types is registered on the")
			TEXT(" armour mesh of ") + GetNameSafe(GetOwner()) + TEXT("; the zone is not installed."));
		return false;
	}

	FVehicleModuleSetup ModuleSetup;
	ModuleSetup.Type = EVehicleModuleTypes::AddOnArmor;
	// Installation and coverage failures are reported by the armour calculation.
	if (not ArmorCalculation->SetupModule(ModuleSetup, Zone.ModuleId)
		|| not ArmorCalculation->SetAddOnArmorPlateCoverage(Zone.ModuleId, CoveredPlates))
	{
		return false;
	}
	M_Zones.Add(Zone);
	return true;
}

void UAddOnArmorPanelsComponent::OnAddOnArmorZoneHit(const int32 ModuleId, const FVector& HullLocalHitPosition)
{
	const int32 ZoneIndex = FindZoneIndexByModuleId(ModuleId);
	if (ZoneIndex == INDEX_NONE || not GetIsValidPanelMesh())
	{
		return;
	}
	FAddOnArmorPanelZoneState& Zone = M_Zones[ZoneIndex];
	Zone.LastHitPosition = M_PanelMesh->GetComponentTransform().InverseTransformPosition(
		GetOwner()->GetActorTransform().TransformPosition(HullLocalHitPosition));
	Zone.bHasLastHit = true;
	SyncZoneFromModuleState(ZoneIndex, true);
}

int32 UAddOnArmorPanelsComponent::FindZoneIndexByModuleId(const int32 ModuleId) const
{
	if (ModuleId == INDEX_NONE)
	{
		return INDEX_NONE;
	}
	return M_Zones.IndexOfByPredicate([ModuleId](const FAddOnArmorPanelZoneState& Zone)
	{
		return Zone.ModuleId == ModuleId;
	});
}

void UAddOnArmorPanelsComponent::SyncZoneFromModuleState(const int32 ZoneIndex, const bool bThrowDebris)
{
	// A dead tank's panels are gone; a late transition must not bring any back.
	if (bM_HasBlownOffPanelsOnDeath)
	{
		return;
	}
	if (not GetIsValidArmorCalculation() || not M_Zones.IsValidIndex(ZoneIndex))
	{
		return;
	}
	FAddOnArmorPanelZoneState& Zone = M_Zones[ZoneIndex];
	const int32 TargetHiddenCount = GetHiddenPanelTarget(
		M_ArmorCalculation->GetModuleSnapshot(Zone.ModuleId), Zone.PanelIndices.Num());
	const int32 PreviousMask = M_HiddenPanelMask;
	const int32 PreviousHiddenCount = Zone.HiddenPanelOrder.Num();
	while (Zone.HiddenPanelOrder.Num() < TargetHiddenCount && HidePanelClosestToLastHit(Zone))
	{
	}
	while (Zone.HiddenPanelOrder.Num() > TargetHiddenCount)
	{
		RestoreLastHiddenPanel(Zone);
	}
	if (M_HiddenPanelMask == PreviousMask)
	{
		return;
	}
	WriteHiddenPanelMask();
	if (M_TakenDownPanelMask != 0)
	{
		ApplyTakenDownZones();
	}
	const int32 NewlyHiddenCount = Zone.HiddenPanelOrder.Num() - PreviousHiddenCount;
	const bool bThrowsDebris = bThrowDebris && NewlyHiddenCount > 0;
	if (bThrowsDebris)
	{
		// Before the debris: a hull without a debris panel still clangs.
		PlayArmorOffSound(Zone);
		ThrowPanelDebris(Zone, MakeArrayView(Zone.HiddenPanelOrder).Slice(PreviousHiddenCount, NewlyHiddenCount));
	}
	// Last: a listener may change the zone's health again.
	M_OnAddOnArmorPanelsChanged.Broadcast(M_HiddenPanelMask, bThrowsDebris);
}

int32 UAddOnArmorPanelsComponent::GetHiddenPanelTarget(const FVehicleModuleSnapshot& Snapshot, const int32 PanelCount)
{
	if (not Snapshot.bInstalled || Snapshot.State == EVehicleModuleState::Healthy || PanelCount <= 0)
	{
		return 0;
	}
	if (Snapshot.State == EVehicleModuleState::Destroyed || Snapshot.MaxHp <= 0.f)
	{
		return PanelCount;
	}
	const float LostHealth01 = 1.f - FMath::Clamp(Snapshot.CurrentHp / Snapshot.MaxHp, 0.f, 1.f);
	const int32 ProportionalCount = FMath::CeilToInt32(LostHealth01 * PanelCount);
	// A damaged zone always shows its damage and keeps one panel; only a destroyed zone loses them all.
	return FMath::Max(1, FMath::Min(ProportionalCount, PanelCount - 1));
}

bool UAddOnArmorPanelsComponent::HidePanelClosestToLastHit(FAddOnArmorPanelZoneState& Zone)
{
	int32 ClosestPanel = Zone.PanelIndices.Contains(M_PanelToKnockOff) ? M_PanelToKnockOff : INDEX_NONE;
	M_PanelToKnockOff = INDEX_NONE;
	if (ClosestPanel == INDEX_NONE)
	{
		// Panels that hang on the vehicle go before the ones the crew carried away.
		ClosestPanel = FindPanelClosestToLastHit(Zone, M_TakenDownPanelMask);
	}
	if (ClosestPanel == INDEX_NONE)
	{
		ClosestPanel = FindPanelClosestToLastHit(Zone, 0);
	}
	if (ClosestPanel == INDEX_NONE)
	{
		return false;
	}
	Zone.HiddenPanelOrder.Add(ClosestPanel);
	M_HiddenPanelMask |= 1 << ClosestPanel;
	return true;
}

int32 UAddOnArmorPanelsComponent::FindPanelClosestToLastHit(const FAddOnArmorPanelZoneState& Zone,
                                                            const int32 IgnoredPanelMask) const
{
	const FVector Anchor = GetZoneHitWorldLocation(Zone);
	int32 ClosestPanel = INDEX_NONE;
	float ClosestDistanceSquared = TNumericLimits<float>::Max();
	for (const int32 PanelIndex : Zone.PanelIndices)
	{
		const float DistanceSquared = FVector::DistSquared(GetPanelWorldCentre(PanelIndex), Anchor);
		const bool bIsIgnored = (IgnoredPanelMask & (1 << PanelIndex)) != 0;
		if (bIsIgnored || Zone.HiddenPanelOrder.Contains(PanelIndex) || DistanceSquared >= ClosestDistanceSquared)
		{
			continue;
		}
		ClosestPanel = PanelIndex;
		ClosestDistanceSquared = DistanceSquared;
	}
	return ClosestPanel;
}

void UAddOnArmorPanelsComponent::RestoreLastHiddenPanel(FAddOnArmorPanelZoneState& Zone)
{
	const int32 PanelIndex = Zone.HiddenPanelOrder.Pop(EAllowShrinking::No);
	M_HiddenPanelMask &= ~(1 << PanelIndex);
}

FVector UAddOnArmorPanelsComponent::GetZoneWorldCentre(const FAddOnArmorPanelZoneState& Zone) const
{
	FVector Sum = FVector::ZeroVector;
	for (const int32 PanelIndex : Zone.PanelIndices)
	{
		Sum += GetPanelWorldCentre(PanelIndex);
	}
	return Zone.PanelIndices.IsEmpty() ? Sum : Sum / Zone.PanelIndices.Num();
}

FVector UAddOnArmorPanelsComponent::GetZoneHitWorldLocation(const FAddOnArmorPanelZoneState& Zone) const
{
	if (not Zone.bHasLastHit || not M_PanelMesh.IsValid())
	{
		return GetZoneWorldCentre(Zone);
	}
	return M_PanelMesh->GetComponentTransform().TransformPosition(Zone.LastHitPosition);
}

void UAddOnArmorPanelsComponent::WriteHiddenPanelMask() const
{
	if (not GetIsValidPanelMesh())
	{
		return;
	}
	M_PanelMesh->SetCustomPrimitiveDataFloat(AddOnArmorPanelMask::HiddenPanelsPrimitiveDataIndex,
	                                         static_cast<float>(M_HiddenPanelMask | M_TakenDownPanelMask));
}

void UAddOnArmorPanelsComponent::ThrowPanelDebris(const FAddOnArmorPanelZoneState& Zone,
                                                  const TConstArrayView<int32> PanelIndices, const float SpeedScale,
                                                  const FVector& ExtraVelocity) const
{
	// A hull without a debris panel was reported once when the zones installed; its debris system is then not loaded.
	if (PanelIndices.IsEmpty() || not IsValid(M_LoadedDebrisSystem) || not GetIsValidPanelMesh())
	{
		return;
	}
	const AActor* const Owner = GetOwner();
	// Fog of war hides enemy tanks; their debris would give their position away.
	if (Owner->IsHidden())
	{
		return;
	}
	const FVector HitLocation = GetZoneHitWorldLocation(Zone);
	// One burst per debris mesh: User.DebrisMesh is one mesh per Niagara component.
	TArray<int32, TInlineAllocator<AddOnArmorPanelMask::MaxPanelsPerMesh>> PendingPanels(PanelIndices.GetData(), PanelIndices.Num());
	// Panels the crew carried away do not fly off the vehicle.
	PendingPanels.RemoveAll([this](const int32 PanelIndex)
	{
		return (M_TakenDownPanelMask & (1 << PanelIndex)) != 0;
	});
	while (not PendingPanels.IsEmpty())
	{
		UStaticMesh* const BurstMesh = M_PanelDebrisMeshes.IsValidIndex(PendingPanels[0])
			? M_PanelDebrisMeshes[PendingPanels[0]].Get()
			: nullptr;
		TArray<int32, TInlineAllocator<AddOnArmorPanelMask::MaxPanelsPerMesh>> BurstPanels;
		for (int32 PendingIndex = PendingPanels.Num() - 1; PendingIndex >= 0; --PendingIndex)
		{
			const int32 PanelIndex = PendingPanels[PendingIndex];
			const UStaticMesh* const PanelMesh = M_PanelDebrisMeshes.IsValidIndex(PanelIndex)
				? M_PanelDebrisMeshes[PanelIndex].Get()
				: nullptr;
			if (PanelMesh == BurstMesh)
			{
				BurstPanels.Insert(PanelIndex, 0);
				PendingPanels.RemoveAt(PendingIndex, EAllowShrinking::No);
			}
		}
		if (IsValid(BurstMesh))
		{
			SpawnDebrisBurst(HitLocation, BurstMesh, BurstPanels, SpeedScale, ExtraVelocity);
		}
	}
}

void UAddOnArmorPanelsComponent::SpawnDebrisBurst(const FVector& HitLocation, UStaticMesh* const DebrisMesh,
                                                  const TConstArrayView<int32> PanelIndices, const float SpeedScale,
                                                  const FVector& ExtraVelocity) const
{
	using namespace AddOnArmorPanelDebris;
	using namespace AddOnArmorPanelsComponentConstants;
	if (PanelIndices.IsEmpty() || not GetIsValidDebrisSystem())
	{
		return;
	}
	const AActor* const Owner = GetOwner();
	const FTransform MeshTransform = M_PanelMesh->GetComponentTransform();
	const FQuat MeshRotation = MeshTransform.GetRotation();
	const double PieceScale = MeshTransform.GetMaximumAxisScale();
	const FVector OwnerVelocity = Owner->GetVelocity();
	const int32 PieceCount = FMath::Min(PanelIndices.Num(), MaxPiecesPerBurst);
	TArray<FVector4> Starts;
	TArray<FVector4> Velocities;
	TArray<FVector4> Spins;
	TArray<FVector4> Orientations;
	FVector BurstCentre = FVector::ZeroVector;
	for (int32 PieceIndex = 0; PieceIndex < PieceCount; ++PieceIndex)
	{
		const int32 PanelIndex = PanelIndices[PieceIndex];
		const bool bIsMeshRightSide = M_PanelMeshSides[PanelIndex] == EAddOnArmorPanelSide::Right;
		const bool bIsOwnSideMesh = (M_OwnSideDebrisMask & (1 << PanelIndex)) != 0;
		const FVector Centre = MeshTransform.TransformPosition(M_PanelCentres[PanelIndex]);
		const FVector Outward = GetPanelOutwardDirection(PanelIndex, MeshTransform);
		// The shared debris mesh is a left-side panel; a right-side panel is the same plate turned around. A panel's own
		// mesh already hangs on its side.
		const FQuat Orientation = bIsMeshRightSide && not bIsOwnSideMesh
			? MeshRotation * FQuat(FVector::UpVector, UE_PI)
			: MeshRotation;
		const FVector Velocity = Outward * (FMath::FRandRange(MinOutwardSpeed, MaxOutwardSpeed) * SpeedScale)
			+ (Centre - HitLocation).GetSafeNormal() * FMath::FRandRange(0.f, MaxSpreadSpeed)
			+ FVector::UpVector * (FMath::FRandRange(MinUpKick, MaxUpKick) * SpeedScale)
			+ OwnerVelocity + ExtraVelocity;
		Starts.Add(FVector4(Centre, PieceScale));
		Velocities.Add(FVector4(Velocity, 0.0));
		Spins.Add(FVector4(FMath::VRand(), FMath::FRandRange(MinSpinSpeed, MaxSpinSpeed)));
		Orientations.Add(FVector4(Orientation.X, Orientation.Y, Orientation.Z, Orientation.W));
		BurstCentre += Centre;
	}
	BurstCentre /= PieceCount;
	UNiagaraComponent* const Burst = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
		GetWorld(), M_LoadedDebrisSystem, BurstCentre, FRotator::ZeroRotator, FVector::OneVector, false, false,
		ENCPoolMethod::AutoRelease, false);
	if (not IsValid(Burst))
	{
		return;
	}
	Burst->SetVariableStaticMesh(DebrisMeshParameter, DebrisMesh);
	Burst->SetVariableInt(PieceCountParameter, PieceCount);
	Burst->SetVariableFloat(GroundHeightParameter, GetGroundHeightBelow(BurstCentre));
	UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayVector4(Burst, PieceStartParameter, Starts);
	UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayVector4(Burst, PieceVelocityParameter, Velocities);
	UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayVector4(Burst, PieceSpinParameter, Spins);
	UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayVector4(Burst, PieceOrientationParameter, Orientations);
	Burst->Activate(true);
}

void UAddOnArmorPanelsComponent::PlayArmorOffSound(const FAddOnArmorPanelZoneState& Zone) const
{
	const AActor* const Owner = GetOwner();
	// Fog of war hides enemy tanks; the clang would give their position away.
	if (not IsValid(Owner) || Owner->IsHidden())
	{
		return;
	}
	const UWorld* const World = GetWorld();
	UAddOnArmorPanelAudioSubsystem* const AudioSubsystem = IsValid(World)
		? World->GetSubsystem<UAddOnArmorPanelAudioSubsystem>()
		: nullptr;
	if (not IsValid(AudioSubsystem))
	{
		return;
	}
	const FVector HitLocation = GetZoneHitWorldLocation(Zone);
	AudioSubsystem->PlayArmorOffSound(M_ArmorOffSoundWeight, HitLocation);
}

float UAddOnArmorPanelsComponent::GetGroundHeightBelow(const FVector& WorldLocation) const
{
	const AActor* const Owner = GetOwner();
	const UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return static_cast<float>(Owner->GetActorLocation().Z);
	}
	FHitResult GroundHit;
	const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(AddOnArmorDebrisGround), false, Owner);
	const FVector TraceEnd = WorldLocation - FVector(0.0, 0.0, AddOnArmorPanelsComponentConstants::GroundTraceDepth);
	if (World->LineTraceSingleByChannel(GroundHit, WorldLocation, TraceEnd, COLLISION_TRACE_LANDSCAPE, QueryParams))
	{
		return static_cast<float>(GroundHit.ImpactPoint.Z);
	}
	return static_cast<float>(Owner->GetActorLocation().Z);
}
