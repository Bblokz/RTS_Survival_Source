// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailRepairRig.h"

#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "ShieldRailRepairCycle.h"
#include "ShieldRailRepairLayout.h"
#include "ShieldRailRepairSettings.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

namespace ShieldRailRepairRigPrivate
{
	using namespace ShieldRailRepairLayout;

	// The whole place of the bay, a hand above the plate.
	const FVector ClickFloorMiddle(0.0, 0.0, 5.0);
	const FVector ClickFloorExtent(545.0, 595.0, 5.0);
	constexpr double ClampGap = 3.0;
	constexpr double ClampNearest = 60.0;
	// Where the two torches are, seen from the middle of the stand and of the low trolley.
	const FVector TorchOnStand(20.0, -125.0, 225.0);
	const FVector TorchOnCreeper(0.0, 115.0, 200.0);
	// Made for a man seen close by; the player looks from high above.
	constexpr double SparkScale = 2.2;
	constexpr double SparkSeconds = 0.35;
	constexpr double WeldLight = 30000.0;
	constexpr float WeldGlow = 60.f;
	// The ball is 1 m wide.
	constexpr double WeldPointScale = 0.16;
	constexpr double WeldLightLeast = 0.35;
	constexpr double WeldLightReach = 450.0;
	const FLinearColor WeldColour(0.55f, 0.78f, 1.f);

	void Move(const TWeakObjectPtr<UStaticMeshComponent>& Part, const FVector& Location, const FRotator& Rotation)
	{
		if (Part.IsValid())
		{
			Part->SetRelativeLocationAndRotation(Location, Rotation);
		}
	}
}

UStaticMeshComponent* FShieldRailRepairRig::AddPart(AActor& Owner, USceneComponent& Parent, UStaticMesh* Mesh)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(&Owner);
	Part->SetMobility(EComponentMobility::Movable);
	Part->SetStaticMesh(Mesh);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetCanEverAffectNavigation(false);
	Part->SetGenerateOverlapEvents(false);
	Part->SetReceivesDecals(false);
	Part->SetupAttachment(&Parent);
	Part->RegisterComponent();
	Owner.AddInstanceComponent(Part);
	M_All.Add(Part);
	return Part;
}

void FShieldRailRepairRig::Create(AActor& Owner, UStaticMeshComponent& Root)
{
	using namespace ShieldRailRepairRigPrivate;
	const UShieldRailRepairSettings& Settings = *GetDefault<UShieldRailRepairSettings>();
	M_Hoops = AddPart(Owner, Root, Settings.Hoops.LoadSynchronous());
	UStaticMeshComponent* Cradle = AddPart(Owner, Root, Settings.Cradle.LoadSynchronous());
	M_Cradle = Cradle;
	for (int32 Pair = 0; Pair < ClampPairs; ++Pair)
	{
		for (FPart& Clamp : M_Clamps[Pair])
		{
			Clamp = AddPart(Owner, *Cradle, Settings.Clamp.LoadSynchronous());
		}
	}
	for (const double X : RingX)
	{
		for (const double Side : {-1.0, 1.0})
		{
			UStaticMeshComponent* Roller = AddPart(Owner, Root, Settings.Roller.LoadSynchronous());
			Roller->SetRelativeLocation(FVector(X, Side * RollerY, RollerZ));
			M_Rollers.Add(Roller);
		}
	}
	M_Stand = AddPart(Owner, Root, Settings.Stand.LoadSynchronous());
	M_Creeper = AddPart(Owner, Root, Settings.Creeper.LoadSynchronous());
	for (int32 Side = 0; Side < 2; ++Side)
	{
		M_Beacons[Side] = AddPart(Owner, Root, Settings.Beacon.LoadSynchronous());
		Move(M_Beacons[Side], Beacons[Side], FRotator::ZeroRotator);
	}
	AddEffects(Owner);
	AddClickFloor(Owner, Root);
	Fit(ClampRest, StandNearest);
	Place(FShieldRailRepairPose());
	ShowWarning(false);
}

void FShieldRailRepairRig::AddClickFloor(AActor& Owner, USceneComponent& Root)
{
	using namespace ShieldRailRepairRigPrivate;
	UBoxComponent* Floor = NewObject<UBoxComponent>(&Owner);
	Floor->SetMobility(EComponentMobility::Movable);
	Floor->SetupAttachment(&Root);
	Floor->SetRelativeLocation(ClickFloorMiddle);
	Floor->SetBoxExtent(ClickFloorExtent);
	Floor->SetCollisionObjectType(ECC_WorldDynamic);
	// Only the line of sight of the cursor: nothing that moves, shoots or looks for a way meets it.
	Floor->SetCollisionResponseToAllChannels(ECR_Ignore);
	Floor->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Floor->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Floor->SetGenerateOverlapEvents(false);
	Floor->SetCanEverAffectNavigation(false);
	Floor->SetHiddenInGame(true);
	Floor->RegisterComponent();
	Owner.AddInstanceComponent(Floor);
	M_ClickFloor = Floor;
}

void FShieldRailRepairRig::AddEffects(AActor& Owner)
{
	using namespace ShieldRailRepairRigPrivate;
	const UShieldRailRepairSettings& Settings = *GetDefault<UShieldRailRepairSettings>();
	const TPair<FPart, FVector> Torches[] = {{M_Stand, TorchOnStand}, {M_Creeper, TorchOnCreeper}};
	for (const TPair<FPart, FVector>& Torch : Torches)
	{
		UNiagaraComponent* Sparks = NewObject<UNiagaraComponent>(&Owner);
		Sparks->SetAutoActivate(false);
		Sparks->SetAsset(Settings.Sparks.LoadSynchronous());
		Sparks->SetupAttachment(Torch.Key.Get());
		Sparks->SetRelativeLocation(Torch.Value);
		Sparks->SetRelativeScale3D(FVector(SparkScale));
		// The effect is made for a man seen close by and is left out for a camera as high as the player's.
		Sparks->SetAllowScalability(false);
		Sparks->RegisterComponent();
		Owner.AddInstanceComponent(Sparks);
		M_Sparks.Add(Sparks);
		AddWeldLight(Owner, *Torch.Key, Torch.Value);
		AddWeldPoint(Owner, *Torch.Key, Torch.Value);
	}
	UAudioComponent* Sound = NewObject<UAudioComponent>(&Owner);
	Sound->SetAutoActivate(false);
	Sound->SetSound(Settings.WeldSound.LoadSynchronous());
	Sound->AttenuationSettings = Settings.Attenuation.LoadSynchronous();
	Sound->SetupAttachment(M_Stand.Get());
	Sound->RegisterComponent();
	Owner.AddInstanceComponent(Sound);
	M_WeldSound = Sound;
}

void FShieldRailRepairRig::AddWeldLight(AActor& Owner, USceneComponent& Holder, const FVector& Place)
{
	using namespace ShieldRailRepairRigPrivate;
	UPointLightComponent* Light = NewObject<UPointLightComponent>(&Owner);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetCastShadows(false);
	Light->SetIntensity(WeldLight);
	Light->SetAttenuationRadius(WeldLightReach);
	Light->SetLightColor(WeldColour);
	Light->SetVisibility(false);
	Light->SetupAttachment(&Holder);
	Light->SetRelativeLocation(Place);
	Light->RegisterComponent();
	Owner.AddInstanceComponent(Light);
	M_WeldLights.Add(Light);
}

void FShieldRailRepairRig::AddWeldPoint(AActor& Owner, USceneComponent& Holder, const FVector& Place)
{
	using namespace ShieldRailRepairRigPrivate;
	const UShieldRailRepairSettings& Settings = *GetDefault<UShieldRailRepairSettings>();
	UStaticMeshComponent* Point = AddPart(Owner, Holder, Settings.WeldPoint.LoadSynchronous());
	Point->SetRelativeLocation(Place);
	Point->SetCastShadow(false);
	Point->SetVisibility(false);
	UMaterialInstanceDynamic* Glow = UMaterialInstanceDynamic::Create(Settings.WeldGlow.LoadSynchronous(), Point);
	if (IsValid(Glow))
	{
		Glow->SetVectorParameterValue(TEXT("Color"), WeldColour);
		Glow->SetScalarParameterValue(TEXT("Glow"), WeldGlow);
		Point->SetMaterial(0, Glow);
	}
	M_WeldPoints.Add(Point);
}

void FShieldRailRepairRig::Destroy()
{
	ShowWelding(false);
	for (const TWeakObjectPtr<UNiagaraComponent>& Sparks : M_Sparks)
	{
		if (Sparks.IsValid())
		{
			Sparks->DestroyComponent();
		}
	}
	for (const TWeakObjectPtr<UPointLightComponent>& Light : M_WeldLights)
	{
		if (Light.IsValid())
		{
			Light->DestroyComponent();
		}
	}
	if (M_WeldSound.IsValid())
	{
		M_WeldSound->DestroyComponent();
	}
	if (M_ClickFloor.IsValid())
	{
		M_ClickFloor->DestroyComponent();
	}
	for (const FPart& Part : M_All)
	{
		if (Part.IsValid())
		{
			Part->DestroyComponent();
		}
	}
	M_Sparks.Reset();
	M_WeldLights.Reset();
	M_WeldPoints.Reset();
	M_Rollers.Reset();
	M_All.Reset();
}

void FShieldRailRepairRig::Fit(const double HalfWidth, const double StandY)
{
	using namespace ShieldRailRepairRigPrivate;
	M_ClampClosed = FMath::Clamp(HalfWidth + ClampGap, ClampNearest, ClampRest);
	M_StandClosed = StandY;
}

void FShieldRailRepairRig::Place(const FShieldRailRepairPose& Pose)
{
	using namespace ShieldRailRepairRigPrivate;
	const double Degrees = Pose.GetRollDegrees();
	const FVector OnAxis(0.0, 0.0, Axis);
	Move(M_Hoops, OnAxis, FRotator(0.0, 0.0, Degrees));
	Move(M_Cradle, OnAxis, FRotator(0.0, 0.0, Degrees));
	for (const FPart& Roller : M_Rollers)
	{
		if (Roller.IsValid())
		{
			Roller->SetRelativeRotation(FRotator(0.0, 0.0, -Degrees * RingOutside / RollerRadius));
		}
	}
	const double ClampY = FMath::Lerp(ClampRest, M_ClampClosed, FMath::SmoothStep(0.0, 1.0, Pose.Clamps));
	for (int32 Pair = 0; Pair < ClampPairs; ++Pair)
	{
		Move(M_Clamps[Pair][0], FVector(ClampX[Pair], ClampY, Deck - Axis), FRotator::ZeroRotator);
		Move(M_Clamps[Pair][1], FVector(ClampX[Pair], -ClampY, Deck - Axis), FRotator(0.0, 180.0, 0.0));
	}
	const double Near = FMath::SmoothStep(0.0, 1.0, Pose.Stand);
	Move(M_Stand, FVector(StandX, FMath::Lerp(StandRest, M_StandClosed, Near), 0.0), FRotator::ZeroRotator);
	Move(M_Creeper, FVector(CreeperX, FMath::Lerp(CreeperRest, CreeperWork, Near), 0.0), FRotator::ZeroRotator);
	PlaySounds(Pose);
}

void FShieldRailRepairRig::PlaySounds(const FShieldRailRepairPose& Pose)
{
	const auto GetHasStarted = [](const double Before, const double Now)
	{
		return (Before <= 0.0 && Now > 0.0) || (Before >= 1.0 && Now < 1.0);
	};
	const UShieldRailRepairSettings& Settings = *GetDefault<UShieldRailRepairSettings>();
	const auto Play = [&](const TSoftObjectPtr<USoundBase>& Sound)
	{
		if (M_Hoops.IsValid())
		{
			UGameplayStatics::PlaySoundAtLocation(
				M_Hoops.Get(), Sound.LoadSynchronous(), M_Hoops->GetComponentLocation(), 1.f, 1.f, 0.f,
				Settings.Attenuation.LoadSynchronous());
		}
	};
	if (GetHasStarted(M_LastRoll, Pose.Roll))
	{
		Play(Settings.RollSound);
	}
	if (GetHasStarted(M_LastClamps, Pose.Clamps))
	{
		Play(Settings.ClampSound);
	}
	M_LastRoll = Pose.Roll;
	M_LastClamps = Pose.Clamps;
}

void FShieldRailRepairRig::ShowWarning(const bool bIsOn) const
{
	for (const FPart& Beacon : M_Beacons)
	{
		if (Beacon.IsValid())
		{
			Beacon->SetVisibility(bIsOn);
		}
	}
}

void FShieldRailRepairRig::ShowWelding(const bool bIsOn)
{
	if (bIsOn)
	{
		Weld();
	}
	if (bIsOn == bM_IsWelding)
	{
		return;
	}
	bM_IsWelding = bIsOn;
	if (not bIsOn)
	{
		for (const TWeakObjectPtr<UNiagaraComponent>& Sparks : M_Sparks)
		{
			if (Sparks.IsValid())
			{
				Sparks->Deactivate();
			}
		}
	}
	for (const TWeakObjectPtr<UPointLightComponent>& Light : M_WeldLights)
	{
		if (Light.IsValid())
		{
			Light->SetVisibility(bIsOn);
		}
	}
	for (const FPart& Point : M_WeldPoints)
	{
		if (Point.IsValid())
		{
			Point->SetVisibility(bIsOn);
		}
	}
	if (M_WeldSound.IsValid())
	{
		M_WeldSound->SetActive(bIsOn, bIsOn);
	}
}

void FShieldRailRepairRig::Weld()
{
	using namespace ShieldRailRepairRigPrivate;
	for (const TWeakObjectPtr<UPointLightComponent>& Light : M_WeldLights)
	{
		if (Light.IsValid())
		{
			Light->SetIntensity(WeldLight * FMath::FRandRange(WeldLightLeast, 1.0));
		}
	}
	for (const FPart& Point : M_WeldPoints)
	{
		if (Point.IsValid())
		{
			Point->SetRelativeScale3D(FVector(WeldPointScale * FMath::FRandRange(WeldLightLeast, 1.0)));
		}
	}
	const double Now = M_Hoops.IsValid() ? M_Hoops->GetWorld()->GetTimeSeconds() : 0.0;
	if (Now < M_NextSparkAt || M_Sparks.IsEmpty())
	{
		return;
	}
	// The effect is one short burst: the torches take turns.
	M_NextSparkAt = Now + SparkSeconds;
	M_NextTorch = (M_NextTorch + 1) % M_Sparks.Num();
	if (M_Sparks[M_NextTorch].IsValid())
	{
		M_Sparks[M_NextTorch]->Activate(true);
	}
}
