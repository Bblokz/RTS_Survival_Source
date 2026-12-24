// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSVehicleWreckShakeSubsystem.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "RTS_Survival/Camera/Shakes/VehicleWreckCameraShake.h"
#include "RTS_Survival/Game/UserSettings/RTSGameUserSettings.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/Camera/CameraPawn.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Subsystems/CameraShakeSubsystem/RTSCameraShakeSubsystem.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/TrainUnit/TrainUnit.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSWreckShake, Log, All);

namespace VehicleWreckShakeSubsystemPrivate
{
	constexpr float DefaultAspect = 16.f / 9.f;
	// Bigger aircraft than this size effect scale (span over a fighter's) count as heavy wrecks.
	constexpr float HeavyAircraftSizeScale = 1.4f;

	const TCHAR* GetWeightName(const EVehicleWreckShakeWeight Weight)
	{
		switch (Weight)
		{
		case EVehicleWreckShakeWeight::Light:
			return TEXT("light");
		case EVehicleWreckShakeWeight::Heavy:
			return TEXT("heavy");
		case EVehicleWreckShakeWeight::Medium:
		default:
			return TEXT("medium");
		}
	}

	const TCHAR* GetGateName(const EVehicleWreckShakeGate Gate)
	{
		switch (Gate)
		{
		case EVehicleWreckShakeGate::Accepted:
			return TEXT("accepted");
		case EVehicleWreckShakeGate::Disabled:
			return TEXT("disabled");
		case EVehicleWreckShakeGate::Cinematic:
			return TEXT("cinematic");
		case EVehicleWreckShakeGate::PlayerOptionOff:
			return TEXT("player_option_off");
		case EVehicleWreckShakeGate::MainMenu:
			return TEXT("main_menu");
		case EVehicleWreckShakeGate::NoCamera:
			return TEXT("no_camera");
		case EVehicleWreckShakeGate::OffScreen:
			return TEXT("off_screen");
		case EVehicleWreckShakeGate::TooFar:
		default:
			return TEXT("too_far");
		}
	}
}

bool URTSVehicleWreckShakeSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() && not IsRunningDedicatedServer();
}

TStatId URTSVehicleWreckShakeSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URTSVehicleWreckShakeSubsystem, STATGROUP_Tickables);
}

void URTSVehicleWreckShakeSubsystem::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (M_Pending.IsEmpty())
	{
		return;
	}
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	const float MergeWindow = GetDefault<URTSVehicleWreckShakeSettings>()->MergeWindowSeconds;
	if (World->GetTimeSeconds() - M_WindowStartSeconds >= MergeWindow)
	{
		Flush();
	}
}

void URTSVehicleWreckShakeSubsystem::RequestWreckShake(const UObject* WorldContext, const FBox& WreckBounds,
                                                       const EVehicleWreckShakeWeight Weight,
                                                       const float StrengthMultiplier)
{
	const UWorld* World = IsValid(WorldContext) ? WorldContext->GetWorld() : nullptr;
	URTSVehicleWreckShakeSubsystem* const Subsystem = IsValid(World)
		                                                  ? World->GetSubsystem<URTSVehicleWreckShakeSubsystem>()
		                                                  : nullptr;
	if (not IsValid(Subsystem))
	{
		return;
	}
	Subsystem->QueueWreck(WreckBounds, Weight, StrengthMultiplier);
}

void URTSVehicleWreckShakeSubsystem::RequestWreckShakeForTank(const ATankMaster& Tank)
{
	// Hidden: under fog of war (or never shown), so the player is not looking at it.
	if (Tank.IsHidden())
	{
		return;
	}
	EVehicleWreckShakeWeight Weight = EVehicleWreckShakeWeight::Light;
	const URTSComponent* const RTSComponent = Tank.GetRTSComponent();
	// Only tanks store a tank subtype; nomadic trucks keep theirs in the same field, and they are light wrecks.
	const bool bHasTankSubtype = IsValid(RTSComponent) && RTSComponent->GetUnitType() == EAllUnitType::UNType_Tank;
	const ETankSubtype Subtype = bHasTankSubtype ? RTSComponent->GetSubtypeAsTankSubtype() : ETankSubtype::Tank_None;
	if (bHasTankSubtype)
	{
		Weight = GetWeightForTankSubtype(Subtype);
	}
	if (Tank.IsA<ATrainUnit>() && not GetIsTrainSubtype(Subtype))
	{
		// A train without a train subtype: heavy, the brief's default for trains.
		Weight = EVehicleWreckShakeWeight::Heavy;
	}
	FVector Origin;
	FVector Extent;
	Tank.GetActorBounds(true, Origin, Extent);
	RequestWreckShake(&Tank, FBox(Origin - Extent, Origin + Extent), Weight);
}

EVehicleWreckShakeWeight URTSVehicleWreckShakeSubsystem::GetWeightForTankSubtype(const ETankSubtype TankSubtype)
{
	switch (TankSubtype)
	{
	// Not in the weight helpers below.
	case ETankSubtype::Tank_PzI_Harvester:
		return EVehicleWreckShakeWeight::Light;
	case ETankSubtype::Tank_T34_Harvester:
	case ETankSubtype::Tank_PzIV_Harvester:
		return EVehicleWreckShakeWeight::Medium;
	// A train of any class is heavier than any tank; only the light train is a step down.
	case ETankSubtype::Tank_LightTrain:
		return EVehicleWreckShakeWeight::Medium;
	case ETankSubtype::Tank_MediumTrain:
	case ETankSubtype::Tank_HeavyTrain:
	case ETankSubtype::Tank_FuelTrain:
		return EVehicleWreckShakeWeight::Heavy;
	default:
		break;
	}
	// Tank destroyers are listed under their weight class as well.
	if (Global_GetIsHeavyTank(TankSubtype))
	{
		return EVehicleWreckShakeWeight::Heavy;
	}
	if (Global_GetIsMediumTank(TankSubtype))
	{
		return EVehicleWreckShakeWeight::Medium;
	}
	// Light tanks, armoured cars and anything unclassified (Tank_None).
	return EVehicleWreckShakeWeight::Light;
}

bool URTSVehicleWreckShakeSubsystem::GetIsTrainSubtype(const ETankSubtype TankSubtype)
{
	return TankSubtype == ETankSubtype::Tank_LightTrain || TankSubtype == ETankSubtype::Tank_MediumTrain
		|| TankSubtype == ETankSubtype::Tank_HeavyTrain || TankSubtype == ETankSubtype::Tank_FuelTrain;
}

EVehicleWreckShakeWeight URTSVehicleWreckShakeSubsystem::GetWeightForAircraftSize(const float SizeEffectScale)
{
	return SizeEffectScale >= VehicleWreckShakeSubsystemPrivate::HeavyAircraftSizeScale
		       ? EVehicleWreckShakeWeight::Heavy
		       : EVehicleWreckShakeWeight::Medium;
}

void URTSVehicleWreckShakeSubsystem::QueueWreck(const FBox& WreckBounds, const EVehicleWreckShakeWeight Weight,
                                                const float StrengthMultiplier)
{
	using namespace VehicleWreckShakeSubsystemPrivate;
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	float DistanceStrength = 0.f;
	M_LastGate = EvaluateGate(WreckBounds, DistanceStrength);
	UE_LOG(LogRTSWreckShake, Verbose, TEXT("RTS_WRECK_SHAKE REQUEST weight=%s at=%s gate=%s strength=%.2f"),
	       GetWeightName(Weight), *WreckBounds.GetCenter().ToCompactString(), GetGateName(M_LastGate),
	       DistanceStrength);
	if (M_LastGate != EVehicleWreckShakeGate::Accepted)
	{
		return;
	}
	if (M_Pending.IsEmpty())
	{
		M_WindowStartSeconds = World->GetTimeSeconds();
	}
	M_Pending.Add({Weight, DistanceStrength * StrengthMultiplier});
}

EVehicleWreckShakeGate URTSVehicleWreckShakeSubsystem::EvaluateGate(const FBox& WreckBounds,
                                                                   float& OutDistanceStrength) const
{
	OutDistanceStrength = 0.f;
	const URTSVehicleWreckShakeSettings* const Settings = GetDefault<URTSVehicleWreckShakeSettings>();
	if (not Settings->bEnableWreckShake)
	{
		return EVehicleWreckShakeGate::Disabled;
	}
	const UWorld* World = GetWorld();
	const URTSCameraShakeSubsystem* const ProjectileShakes = IsValid(World)
		                                                         ? World->GetSubsystem<URTSCameraShakeSubsystem>()
		                                                         : nullptr;
	if (IsValid(ProjectileShakes) && ProjectileShakes->GetIsCinematicTakeOverActive())
	{
		return EVehicleWreckShakeGate::Cinematic;
	}
	const URTSGameUserSettings* const UserSettings = URTSGameUserSettings::Get();
	if (UserSettings == nullptr || not UserSettings->GetCameraShakeEnabled())
	{
		return EVehicleWreckShakeGate::PlayerOptionOff;
	}
	FVector ViewLocation;
	FRotator ViewRotation;
	float FovDegrees = 90.f;
	float Aspect = VehicleWreckShakeSubsystemPrivate::DefaultAspect;
	EVehicleWreckShakeGate ViewGate = EVehicleWreckShakeGate::Accepted;
	if (not GetViewForGate(ViewLocation, ViewRotation, FovDegrees, Aspect, ViewGate))
	{
		return ViewGate;
	}
	if (not GetIsInFrustum(WreckBounds, ViewLocation, ViewRotation, FovDegrees, Aspect, Settings->FrustumMarginDegrees))
	{
		return EVehicleWreckShakeGate::OffScreen;
	}
	const float Distance = FVector::Dist(ViewLocation, WreckBounds.GetCenter());
	if (Distance > Settings->MaxDistanceCm)
	{
		return EVehicleWreckShakeGate::TooFar;
	}
	const float FadeRange = FMath::Max(Settings->MaxDistanceCm - Settings->FullStrengthDistanceCm, 1.f);
	const float FadeAlpha = FMath::Clamp((Distance - Settings->FullStrengthDistanceCm) / FadeRange, 0.f, 1.f);
	OutDistanceStrength = FMath::Lerp(1.f, Settings->FarStrength, FadeAlpha);
	return EVehicleWreckShakeGate::Accepted;
}

void URTSVehicleWreckShakeSubsystem::Flush()
{
	using namespace VehicleWreckShakeSubsystemPrivate;
	const URTSVehicleWreckShakeSettings* const Settings = GetDefault<URTSVehicleWreckShakeSettings>();
	const UWorld* World = GetWorld();
	APlayerController* const PlayerController = GetLocalPlayerController();
	TArray<FPendingWreck> Wrecks = MoveTemp(M_Pending);
	M_Pending.Reset();
	M_WindowStartSeconds = -1.f;
	if (Wrecks.IsEmpty() || not IsValid(World) || not IsValid(PlayerController)
		|| not IsValid(PlayerController->PlayerCameraManager))
	{
		return;
	}
	// The heaviest wreck plays; among equals the closest (strongest).
	FPendingWreck Best = Wrecks[0];
	for (const FPendingWreck& Wreck : Wrecks)
	{
		if (Wreck.Weight > Best.Weight || (Wreck.Weight == Best.Weight && Wreck.Strength > Best.Strength))
		{
			Best = Wreck;
		}
	}
	const float Now = World->GetTimeSeconds();
	const bool bInCooldown = M_LastPlay.GameSeconds >= 0.f && Now - M_LastPlay.GameSeconds < Settings->CooldownSeconds;
	if (bInCooldown && Best.Weight <= M_LastPlay.Weight)
	{
		UE_LOG(LogRTSWreckShake, Verbose, TEXT("RTS_WRECK_SHAKE SKIP cooldown weight=%s last=%s"),
		       GetWeightName(Best.Weight), GetWeightName(M_LastPlay.Weight));
		return;
	}
	const URTSGameUserSettings* const UserSettings = URTSGameUserSettings::Get();
	const float UserMultiplier = UserSettings == nullptr
		                             ? 1.f
		                             : FMath::Clamp(UserSettings->GetCameraShakeMultiplier(),
		                                            RTSGameUserSettingsRanges::MinCameraShakeMultiplier,
		                                            RTSGameUserSettingsRanges::MaxCameraShakeMultiplier);
	const float Bonus = FMath::Min(Settings->ExtraWreckScaleBonus * (Wrecks.Num() - 1),
	                               Settings->MaxExtraWreckScaleBonus);
	const float Scale = FMath::Clamp(
		Settings->GetWeightScale(Best.Weight) * Best.Strength * (1.f + Bonus) * UserMultiplier,
		0.f, Settings->MaxShakeScale);
	if (Scale <= KINDA_SMALL_NUMBER)
	{
		return;
	}
	APlayerCameraManager* const CameraManager = PlayerController->PlayerCameraManager;
	// One wreck shake at a time: a lighter one still playing blends out under the new one.
	for (const EVehicleWreckShakeWeight Other : {EVehicleWreckShakeWeight::Light, EVehicleWreckShakeWeight::Medium,
	                                             EVehicleWreckShakeWeight::Heavy})
	{
		if (Other != Best.Weight)
		{
			CameraManager->StopAllInstancesOfCameraShake(UVehicleWreckCameraShake::GetShakeClassForWeight(Other), false);
		}
	}
	CameraManager->StartCameraShake(UVehicleWreckCameraShake::GetShakeClassForWeight(Best.Weight), Scale,
	                                ECameraShakePlaySpace::CameraLocal);
	M_LastPlay = {Best.Weight, Scale, Wrecks.Num(), Now};
	++M_PlayCount;
	UE_LOG(LogRTSWreckShake, Log, TEXT("RTS_WRECK_SHAKE PLAY weight=%s scale=%.2f merged=%d strength=%.2f"),
	       GetWeightName(Best.Weight), Scale, Wrecks.Num(), Best.Strength);
}

APlayerController* URTSVehicleWreckShakeSubsystem::GetLocalPlayerController() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? World->GetFirstPlayerController() : nullptr;
}

bool URTSVehicleWreckShakeSubsystem::GetViewForGate(FVector& OutLocation, FRotator& OutRotation, float& OutFovDegrees,
                                                    float& OutAspect, EVehicleWreckShakeGate& OutGate) const
{
	OutGate = EVehicleWreckShakeGate::NoCamera;
	const APlayerController* const PlayerController = GetLocalPlayerController();
	if (not IsValid(PlayerController) || not IsValid(PlayerController->PlayerCameraManager))
	{
		return false;
	}
	if (GEngine != nullptr && IsValid(GEngine->GameViewport))
	{
		FVector2D ViewportSize;
		GEngine->GameViewport->GetViewportSize(ViewportSize);
		if (ViewportSize.X > 1.f && ViewportSize.Y > 1.f)
		{
			OutAspect = ViewportSize.X / ViewportSize.Y;
		}
	}
	const ACPPController* const RTSController = Cast<ACPPController>(PlayerController);
	if (IsValid(RTSController) && RTSController->GetIsMainMenuController())
	{
		if (not GetDefault<URTSVehicleWreckShakeSettings>()->bShakeInMainMenu)
		{
			OutGate = EVehicleWreckShakeGate::MainMenu;
			return false;
		}
	}
	else if (IsValid(RTSController))
	{
		// The unshaken RTS camera, so a shake playing now does not move the frustum.
		const ACameraPawn* const CameraPawn = RTSController->GetCameraPawn();
		const UCameraComponent* const Camera = IsValid(CameraPawn) ? CameraPawn->GetCameraComponent() : nullptr;
		if (IsValid(Camera))
		{
			OutLocation = Camera->GetComponentLocation();
			OutRotation = Camera->GetComponentRotation();
			OutFovDegrees = Camera->FieldOfView;
			OutGate = EVehicleWreckShakeGate::Accepted;
			return true;
		}
	}
	const APlayerCameraManager* const CameraManager = PlayerController->PlayerCameraManager;
	OutLocation = CameraManager->GetCameraLocation();
	OutRotation = CameraManager->GetCameraRotation();
	OutFovDegrees = CameraManager->GetFOVAngle();
	OutGate = EVehicleWreckShakeGate::Accepted;
	return true;
}

bool URTSVehicleWreckShakeSubsystem::GetIsInFrustum(const FBox& WreckBounds, const FVector& ViewLocation,
                                                    const FRotator& ViewRotation, const float FovDegrees,
                                                    const float Aspect, const float MarginDegrees)
{
	if (WreckBounds.IsInsideOrOn(ViewLocation))
	{
		return true;
	}
	// UE's FOV is horizontal; the vertical half angle follows from the aspect ratio.
	const float Margin = FMath::DegreesToRadians(MarginDegrees);
	const float HalfHorizontal = FMath::DegreesToRadians(FovDegrees * 0.5f) + Margin;
	const float HalfVertical = FMath::Atan(FMath::Tan(FMath::DegreesToRadians(FovDegrees * 0.5f))
		/ FMath::Max(Aspect, 0.1f)) + Margin;
	const FVector Centre = WreckBounds.GetCenter();
	const FVector Extent = WreckBounds.GetExtent();
	// Centre and the eight corners: any of them on screen means the player sees part of the hull.
	for (int32 Corner = -1; Corner < 8; ++Corner)
	{
		const FVector Point = Corner < 0
			                      ? Centre
			                      : Centre + Extent * FVector(Corner & 1 ? 1.f : -1.f, Corner & 2 ? 1.f : -1.f,
			                                                  Corner & 4 ? 1.f : -1.f);
		const FVector Local = ViewRotation.UnrotateVector(Point - ViewLocation);
		if (Local.X <= 0.f)
		{
			continue;
		}
		if (FMath::Atan2(FMath::Abs(Local.Y), Local.X) <= HalfHorizontal
			&& FMath::Atan2(FMath::Abs(Local.Z), Local.X) <= HalfVertical)
		{
			return true;
		}
	}
	return false;
}
