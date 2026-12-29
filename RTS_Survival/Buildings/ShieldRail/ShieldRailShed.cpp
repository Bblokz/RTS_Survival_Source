// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailShed.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicleNavFootprint.h"
#include "ShieldRailBase.h"
#include "ShieldRailCar.h"
#include "ShieldRailDerrick.h"
#include "ShieldRailExit.h"
#include "ShieldRailHatch.h"
#include "ShieldRailHQBays.h"
#include "ShieldRailSettings.h"
#include "ShieldRailTrafficComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailShed, Log, All);

namespace ShieldRailShedPrivate
{
	constexpr double SlideDistance = 345.0;
	constexpr double DoorSeconds = 2.2;
	constexpr double OpenEnough = 0.97;
	// The whole building is below the ground at the start.
	constexpr double RiseHeight = 2850.0;
	// The building stands before the vehicle says that it is finished, which is when paths are made round it.
	constexpr double RisePart = 0.9;
	constexpr double SearchSeconds = 0.5;
	// The truck sets out some way behind its place.
	constexpr double LargestOffset = 2500.0;
	// The top of the platform over the ground, as in the mesh.
	constexpr double FloorHeight = 12.0;
	const FVector LightPlace(300.0, 0.0, 560.0);
	// Over the dome, below the boom.
	const FVector HealthBarPlace(-540.0, 0.0, 1900.0);
	// The base round the HQ in which a building site keeps the derrick busy.
	constexpr double WorkDistance = 12000.0;

	/** @brief Where a part of the old building goes; parts without a place are taken away. */
	struct FDecorationPlace
	{
		const TCHAR* Name;
		TOptional<FVector> Place;
	};

	const TArray<FDecorationPlace>& GetDecoration()
	{
		// The gun on the tall tower, turret and base as far apart as in the Blueprint; a guard on the roof between the two
		// towers, one at the stores, and one on both sides of the hall's door.
		static const TArray<FDecorationPlace> Decoration = {
			{TEXT("HQ_RoofDeck"), {}},
			{TEXT("HQ_RoofDeckLegPosY"), {}},
			{TEXT("HQ_RoofDeckLegNegY"), {}},
			{TEXT("HQ_CamoNetHall"), {}},
			{TEXT("HQ_CamoNetYard"), {}},
			{TEXT("HQ_BoforsBase"), FVector(-1340.0, 1360.0, 1352.0)},
			{TEXT("RoofBofors"), FVector(-1412.6, 1379.2, 1410.2)},
			{TEXT("HQ_GuardRoof"), FVector(-680.0, 1380.0, 657.0)},
			{TEXT("HQ_GuardYard"), FVector(560.0, 1000.0, FloorHeight)},
			{TEXT("HQ_GuardDoorRight"), FVector(1300.0, 480.0, FloorHeight)},
			{TEXT("HQ_GuardDoorLeft"), FVector(1330.0, -560.0, FloorHeight)}
		};
		return Decoration;
	}

	UStaticMeshComponent* SetUpMesh(UStaticMeshComponent* Mesh, USceneComponent* Parent)
	{
		Mesh->SetupAttachment(Parent);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetReceivesDecals(false);
		return Mesh;
	}
}

AShieldRailShed::AShieldRailShed()
{
	using ShieldRailShedPrivate::SetUpMesh;
	PrimaryActorTick.bCanEverTick = true;
	SetCanBeDamaged(false);
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	M_DoorLeft = SetUpMesh(CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DoorLeft")), GetRootComponent());
	M_DoorRight = SetUpMesh(CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DoorRight")), GetRootComponent());
	M_Lamps = SetUpMesh(CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Lamps")), GetRootComponent());
	M_RisingBuilding = SetUpMesh(CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RisingBuilding")), GetRootComponent());
	M_RisingBuilding->SetVisibility(false);
	M_Derrick = CreateDefaultSubobject<UShieldRailDerrick>(TEXT("Derrick"));
	M_Derrick->SetupAttachment(GetRootComponent());
	M_Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	M_Light->SetupAttachment(GetRootComponent());
	M_Light->SetRelativeLocation(ShieldRailShedPrivate::LightPlace);
	M_Light->SetCastShadows(false);
	M_Light->SetLightColor(FLinearColor(1.f, 0.6f, 0.3f));
	M_Light->SetAttenuationRadius(1000.f);
	M_Light->SetVisibility(false);
}

AShieldRailShed* AShieldRailShed::SpawnShed(AShieldRailBase& Base)
{
	AShieldRailShed* Shed = Base.GetWorld()->SpawnActor<AShieldRailShed>();
	if (not IsValid(Shed))
	{
		return nullptr;
	}
	Shed->M_Base = &Base;
	Shed->SetUpMeshes();
	Shed->SetActorHiddenInGame(true);
	return Shed;
}

void AShieldRailShed::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	M_Storage.Remove();
	Super::EndPlay(EndPlayReason);
}

bool AShieldRailShed::GetIsValidBase() const
{
	if (M_Base.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_Base", "GetIsValidBase", this);
	return false;
}

void AShieldRailShed::SetUpMeshes()
{
	const UShieldRailSettings& Settings = *GetDefault<UShieldRailSettings>();
	M_DoorLeft->SetStaticMesh(Settings.ShedDoorLeft.LoadSynchronous());
	M_DoorRight->SetStaticMesh(Settings.ShedDoorRight.LoadSynchronous());
	M_Lamps->SetStaticMesh(Settings.ShedLamps.LoadSynchronous());
	M_RisingBuilding->SetStaticMesh(Settings.ShedBuilding.LoadSynchronous());
	M_Derrick->SetUp();
	MoveDoors(false, 0.0);
}

bool AShieldRailShed::GetIsOpen() const
{
	return M_State == EShieldRailShedState::Standing && M_DoorAlpha >= ShieldRailShedPrivate::OpenEnough;
}

ANomadicVehicle* AShieldRailShed::FindHeadquarters(const FShieldRailPlatform& Platform) const
{
	using namespace ShieldRailShedPrivate;
	for (TActorIterator<ANomadicVehicle> Vehicle(GetWorld()); Vehicle; ++Vehicle)
	{
		const URTSComponent* Unit = Vehicle->GetRTSComponent();
		const bool bIsOurs = IsValid(Unit) && Unit->GetOwningPlayer() == M_Base->GetOwningPlayer();
		if (bIsOurs && Vehicle->IsUnitAlive() &&
			FVector2D::Distance(FVector2D(Vehicle->GetActorLocation()), Platform.Region.Centre) < LargestOffset)
		{
			return *Vehicle;
		}
	}
	return nullptr;
}

void AShieldRailShed::DressHeadquarters(ANomadicVehicle& Headquarters) const
{
	UStaticMesh* Building = GetDefault<UShieldRailSettings>()->ShedBuilding.LoadSynchronous();
	if (not IsValid(Building))
	{
		RTSFunctionLibrary::ReportError(TEXT("Shield rail shed: its building mesh cannot be loaded."));
		return;
	}
	Headquarters.SetReplacementBuilding(*Building, ShieldRailShedPrivate::HealthBarPlace);
	MoveDecoration(Headquarters);
	PaintTeamColor();
	UE_LOG(LogShieldRailShed, Log, TEXT("SHIELD_RAIL_SHED player=%d hq=%s"), M_Base->GetOwningPlayer(),
	       *Headquarters.GetName());
}

void AShieldRailShed::MoveDecoration(const ANomadicVehicle& Headquarters) const
{
	TInlineComponentArray<USceneComponent*> Components(&Headquarters);
	for (const ShieldRailShedPrivate::FDecorationPlace& Decoration : ShieldRailShedPrivate::GetDecoration())
	{
		USceneComponent** Component = Components.FindByPredicate([&Decoration](const USceneComponent* Candidate)
		{
			return IsValid(Candidate) && Candidate->GetName() == Decoration.Name;
		});
		if (Component == nullptr)
		{
			continue;
		}
		if (Decoration.Place.IsSet())
		{
			(*Component)->SetRelativeLocation(Decoration.Place.GetValue());
			continue;
		}
		(*Component)->DestroyComponent();
	}
}

void AShieldRailShed::PaintTeamColor() const
{
	const FVector4 Paint(FRTS_TeamColor::GetTeamColorOfPlayer(this, M_Base->GetOwningPlayer()));
	for (UStaticMeshComponent* Mesh : {M_DoorLeft.Get(), M_DoorRight.Get()})
	{
		Mesh->SetCustomPrimitiveDataVector4(FRTS_TeamColor::TeamColorPrimitiveDataIndex, Paint);
	}
	M_Derrick->Paint(Paint);
}

EShieldRailShedState AShieldRailShed::ReadState()
{
	ANomadicVehicle* Headquarters = M_Headquarters.Get();
	if (not IsValid(Headquarters) || not Headquarters->IsUnitAlive())
	{
		return EShieldRailShedState::Lost;
	}
	switch (Headquarters->GetNomadicStatus())
	{
	case ENomadStatus::Building:
		return EShieldRailShedState::Standing;
	case ENomadStatus::CreatingBuildingMeshAnim:
		return EShieldRailShedState::Rising;
	default:
		return EShieldRailShedState::NoHeadquarters;
	}
}

void AShieldRailShed::SetState(const EShieldRailShedState State)
{
	if (M_State == State)
	{
		return;
	}
	M_State = State;
	M_RiseSeconds = 0.0;
	if (State != EShieldRailShedState::Standing)
	{
		M_Storage.Remove();
	}
	const bool bIsShown = State == EShieldRailShedState::Rising || State == EShieldRailShedState::Standing;
	SetActorHiddenInGame(not bIsShown);
	if (not bIsShown)
	{
		return;
	}
	PaintTeamColor();
	ShowRising(State == EShieldRailShedState::Rising);
	M_Lamps->SetRelativeLocation(FVector::ZeroVector);
	M_Derrick->SetHeight(0.0);
	PlaceDoors(0.0);
	if (State == EShieldRailShedState::Standing)
	{
		ShieldRailHatch::Man(*M_Headquarters);
	}
}

bool AShieldRailShed::PlaceBuilding() const
{
	ANomadicVehicle* Headquarters = M_Headquarters.Get();
	UStaticMeshComponent* Building = IsValid(Headquarters) ? Headquarters->GetAttachToMeshComponent() : nullptr;
	const FVector Place = GetActorLocation();
	const FRotator Facing = GetActorRotation();
	if (not IsValid(Building) || (Building->GetComponentLocation().Equals(Place, 1.0) &&
		Building->GetComponentRotation().Equals(Facing, 0.1)))
	{
		return false;
	}
	Building->SetWorldLocationAndRotation(Place, Facing);
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		// Its lanes for trained units went along.
		FNomadicVehicleNavFootprint::SetFootprintEnabled(*Headquarters, true);
	}
	return true;
}

void AShieldRailShed::Rise(const double Seconds)
{
	using namespace ShieldRailShedPrivate;
	M_RiseSeconds += Seconds;
	const double Duration = FMath::Max(M_Headquarters->GetMeshAnimationSeconds() * RisePart, KINDA_SMALL_NUMBER);
	const FVector Depth(0.0, 0.0, -RiseHeight * (1.0 - FMath::SmoothStep(0.0, 1.0, M_RiseSeconds / Duration)));
	M_RisingBuilding->SetRelativeLocation(Depth);
	M_Lamps->SetRelativeLocation(Depth);
	M_Derrick->SetHeight(Depth.Z);
	PlaceDoors(Depth.Z);
}

void AShieldRailShed::ShowRising(const bool bIsRising) const
{
	M_RisingBuilding->SetVisibility(bIsRising);
	UStaticMeshComponent* Building = M_Headquarters->GetAttachToMeshComponent();
	if (IsValid(Building))
	{
		Building->SetHiddenInGame(bIsRising);
	}
}

bool AShieldRailShed::GetIsCarNearDoor(const FShieldRailPlatform& Platform) const
{
	const UShieldRailTrafficComponent* Traffic = M_Base->GetTraffic();
	if (IsValid(Traffic) && Traffic->GetIsCartBeforeDoor())
	{
		return true;
	}
	for (TActorIterator<AShieldRailCar> Car(GetWorld()); Car; ++Car)
	{
		if (ShieldRailExit::GetIsInHall(Platform.Region, FVector2D(Car->GetActorLocation())))
		{
			return true;
		}
	}
	return false;
}

void AShieldRailShed::PlaceDoors(const double Height) const
{
	const double Slide = FMath::SmoothStep(0.0, 1.0, M_DoorAlpha) * ShieldRailShedPrivate::SlideDistance;
	M_DoorLeft->SetRelativeLocation(FVector(0.0, -Slide, Height));
	M_DoorRight->SetRelativeLocation(FVector(0.0, Slide, Height));
}

void AShieldRailShed::MoveDoors(const bool bToOpen, const double Seconds)
{
	using namespace ShieldRailShedPrivate;
	const double LastAlpha = M_DoorAlpha;
	M_DoorAlpha = FMath::Clamp(M_DoorAlpha + (bToOpen ? Seconds : -Seconds) / DoorSeconds, 0.0, 1.0);
	if (M_DoorAlpha == LastAlpha && Seconds > 0.0)
	{
		return;
	}
	PlaceDoors(0.0);
	M_Light->SetVisibility(M_DoorAlpha > 0.0);
	const bool bShowsOpen = M_DoorAlpha >= OpenEnough;
	if (bShowsOpen != LastAlpha >= OpenEnough || Seconds <= 0.0)
	{
		const UShieldRailSettings& Settings = *GetDefault<UShieldRailSettings>();
		const TSoftObjectPtr<UMaterialInterface>& Glass = bShowsOpen ? Settings.ShedLampOpen : Settings.ShedLampClosed;
		M_Lamps->SetMaterialByName(TEXT("MI_ShieldRail_Lamp_Green"), Glass.LoadSynchronous());
	}
}

FVector AShieldRailShed::GetHealthBarPlace()
{
	return ShieldRailShedPrivate::HealthBarPlace;
}

void AShieldRailShed::MoveDerrick(const double Seconds)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now >= M_NextWorkSearchSeconds)
	{
		M_NextWorkSearchSeconds = Now + ShieldRailShedPrivate::SearchSeconds;
		bM_IsWorkGoingOn = FindWorkGoingOn();
	}
	M_Derrick->Advance(Seconds, bM_IsWorkGoingOn);
}

bool AShieldRailShed::FindWorkGoingOn() const
{
	// Not by the tenants of the base: a guest of a co-op match only knows the buildings themselves.
	for (TActorIterator<ABuildingExpansion> Building(GetWorld()); Building; ++Building)
	{
		const URTSComponent* Unit = Building->GetRTSComponent();
		const bool bIsNearAndOurs = IsValid(Unit) && Unit->GetOwningPlayer() == M_Base->GetOwningPlayer() &&
			FVector::Dist2D(Building->GetActorLocation(), GetActorLocation()) < ShieldRailShedPrivate::WorkDistance;
		if (bIsNearAndOurs && (not Building->GetIsStanding() || ShieldRailHQBays::GetIsServing(**Building)))
		{
			return true;
		}
	}
	return false;
}

void AShieldRailShed::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const FShieldRailPlatform* Platform = GetIsValidBase() ? M_Base->GetState().FindHQ() : nullptr;
	if (Platform == nullptr)
	{
		return;
	}
	if (not M_Headquarters.IsValid())
	{
		const double Now = GetWorld()->GetTimeSeconds();
		if (Now >= M_NextSearchSeconds)
		{
			M_NextSearchSeconds = Now + ShieldRailShedPrivate::SearchSeconds;
			M_Headquarters = FindHeadquarters(*Platform);
			if (M_Headquarters.IsValid())
			{
				DressHeadquarters(*M_Headquarters.Get());
			}
		}
		SetState(M_Headquarters.IsValid() || M_State == EShieldRailShedState::NoHeadquarters
			         ? EShieldRailShedState::NoHeadquarters
			         : EShieldRailShedState::Lost);
		return;
	}
	SetState(ReadState());
	if (M_State != EShieldRailShedState::Rising && M_State != EShieldRailShedState::Standing)
	{
		return;
	}
	const FVector Place(Platform->Region.Centre, Platform->TopHeight - ShieldRailShedPrivate::FloorHeight);
	SetActorLocationAndRotation(Place, FRotator(0.0, Platform->Region.YawDegrees, 0.0));
	const bool bIsBuildingMoved = PlaceBuilding();
	if (M_State == EShieldRailShedState::Rising)
	{
		Rise(DeltaSeconds);
		return;
	}
	M_Storage.Update(*M_Headquarters.Get(), bIsBuildingMoved);
	MoveDoors(GetIsCarNearDoor(*Platform), DeltaSeconds);
	MoveDerrick(DeltaSeconds);
}
