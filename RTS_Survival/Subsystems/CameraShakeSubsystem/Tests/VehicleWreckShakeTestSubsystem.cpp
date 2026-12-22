// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VehicleWreckShakeTestSubsystem.h"

#if RTS_WITH_MAP_TESTS

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Camera/CameraComponent.h"
#include "Camera/CameraModifier_CameraShake.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/Button.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Camera/Shakes/VehicleWreckCameraShake.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/UserSettings/RTSGameUserSettings.h"
#include "RTS_Survival/GameUI/GameDifficultyPicker/W_GameDifficultyPicker.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/Camera/CameraPawn.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Subsystems/CameraShakeSubsystem/RTSCameraShakeSubsystem.h"
#include "RTS_Survival/Subsystems/CameraShakeSubsystem/RTSVehicleWreckShakeSubsystem.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSWreckShakeTest, Log, All);

namespace VehicleWreckShakeTestPrivate
{
	const TCHAR* const TestSwitch = TEXT("VehicleWreckShakeTest");
	const TCHAR* const LightClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Keubel/"
			"Ger_ArmoredCar_Keubel.Ger_ArmoredCar_Keubel_C");
	const TCHAR* const MediumClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/"
			"Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C");
	const TCHAR* const HeavyClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/Maus/"
			"Ger_Vehicle_Maus.Ger_Vehicle_Maus_C");
	const FName DifficultyButtonName(TEXT("M_NormalDifficultyButton"));
	// The flat field the vehicle duel bench and the death blast test use on RTS_ToCopySmall.
	const FVector DefaultArenaLocation(16796.f, -15808.f, 0.f);

	constexpr double HudBuildSeconds = 5.0;
	constexpr float LoadSeconds = 3.f;
	constexpr float LoadTimeoutSeconds = 40.f;
	constexpr float SettleSeconds = 1.f;
	// Longer than the heavy shake (1.3 s) and the cooldown (0.6 s), so cases do not touch.
	constexpr float MeasureSeconds = 2.f;
	// Active shakes are checked this long after the kill: after the 0.1 s merge window.
	constexpr float ActiveCheckSeconds = 0.25f;
	constexpr float SpawnLiftCm = 150.f;
	// Cases run toward -X: the field ends a little past the arena in +X (spawns there were clamped to X ~24600).
	constexpr float CaseSpacingCm = -3000.f;
	constexpr float BurstSpacingCm = 700.f;
	constexpr float CameraZoomCm = 2500.f;
	// Spawned more than this far from its spot: the map moved it, and the case would stack on another.
	constexpr float MaxSpawnDriftCm = 600.f;
	constexpr float OffScreenStepCm = 1000.f;
	constexpr float MaxOffScreenShiftCm = 8000.f;
	// The settle peak must stay below this: nothing else shakes the camera.
	constexpr float QuietPeakDegrees = 0.05f;
	constexpr float MinVisiblePeakDegrees = 0.2f;
	constexpr float GroundTraceUpCm = 5000.f;
	constexpr float GroundTraceDownCm = 20000.f;

	const TCHAR* WeightName(const EVehicleWreckShakeWeight Weight)
	{
		return Weight == EVehicleWreckShakeWeight::Light
			       ? TEXT("light")
			       : Weight == EVehicleWreckShakeWeight::Medium
			       ? TEXT("medium")
			       : TEXT("heavy");
	}
}

bool UVehicleWreckShakeTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() &&
		FParse::Param(FCommandLine::Get(), VehicleWreckShakeTestPrivate::TestSwitch);
}

TStatId UVehicleWreckShakeTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UVehicleWreckShakeTestSubsystem, STATGROUP_Tickables);
}

void UVehicleWreckShakeTestSubsystem::Tick(const float DeltaTime)
{
	using namespace VehicleWreckShakeTestPrivate;
	UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay() || M_Step == EStep::Done)
	{
		return;
	}
	const double RealSeconds = FPlatformTime::Seconds();
	if (M_StartRealSeconds < 0.0)
	{
		M_StartRealSeconds = RealSeconds;
	}
	if (M_Step != EStep::StartGame)
	{
		KeepGameRunning();
	}
	const float InStep = GetGameSeconds() - M_StepStartSeconds;
	switch (M_Step)
	{
	case EStep::StartGame:
		if (RealSeconds - M_StartRealSeconds >= HudBuildSeconds && TryStartGame())
		{
			KeepGameRunning();
			FRTSPlayers::ResetToFreeForAll();
			M_Arena = DefaultArenaLocation;
			float GroundZ = 0.f;
			if (not TryGetGroundZ(M_Arena, GroundZ))
			{
				Finish(TEXT("no_ground"));
				return;
			}
			M_Arena.Z = GroundZ;
			// The machine's saved shake option may be off or scaled: test at on and 1x, never saved.
			if (URTSGameUserSettings* const UserSettings = URTSGameUserSettings::GetMutable())
			{
				UserSettings->SetCameraShakeEnabled(true);
				UserSettings->SetCameraShakeMultiplier(1.f);
			}
			if (UPlayerCameraController* const CameraController = GetCameraController())
			{
				CameraController->SetIsEdgeScrollSuppressed(true);
			}
			CheckClassing();
			CheckProfiles();
			BuildCases();
			EnterStep(EStep::SpawnCase);
		}
		return;
	case EStep::SpawnCase:
		SpawnCase();
		return;
	case EStep::WaitLoaded:
		{
			bool bAllLoaded = true;
			for (const TWeakObjectPtr<ATankMaster>& Vehicle : M_Cases[M_CaseIndex].Vehicles)
			{
				bAllLoaded &= Vehicle.IsValid();
			}
			if (bAllLoaded && InStep >= LoadSeconds)
			{
				const FCase& Case = M_Cases[M_CaseIndex];
				float Drift = 0.f;
				for (const TWeakObjectPtr<ATankMaster>& Vehicle : Case.Vehicles)
				{
					Drift = FMath::Max(Drift, FVector::Dist2D(Vehicle->GetActorLocation(), Case.Spot)
						- BurstSpacingCm * (Case.Vehicles.Num() - 1) * 0.5f);
				}
				Check(Drift <= MaxSpawnDriftCm, Case.Label + TEXT("_spawned_on_spot"),
				      FString::Printf(TEXT("drift=%.0f spot=%s"), Drift, *Case.Spot.ToCompactString()));
				M_OffScreenShiftCm = 0.f;
				bM_OffScreenSeenOnce = false;
				bM_OffScreenConfirmed = false;
				EnterStep(EStep::AimCamera);
			}
			else if (InStep > LoadTimeoutSeconds)
			{
				Check(false, M_Cases[M_CaseIndex].Label + TEXT("_loaded"), TEXT("timeout"));
				NextCase();
			}
			return;
		}
	case EStep::AimCamera:
		if (AimCamera())
		{
			EnterStep(EStep::Settle);
		}
		return;
	case EStep::Settle:
		TickMeasure();
		if (InStep >= SettleSeconds)
		{
			FCase& Case = M_Cases[M_CaseIndex];
			Check(Case.PeakDegrees < QuietPeakDegrees, Case.Label + TEXT("_quiet_before"),
			      FString::Printf(TEXT("peak_deg=%.3f"), Case.PeakDegrees));
			if (Case.Kind == ECaseKind::OffScreen && not bM_OffScreenConfirmed)
			{
				// Shift further and settle again; one step more once the projection puts it off screen, so the
				// hull is clearly off and not on the edge.
				bM_OffScreenConfirmed = M_OffScreenShiftCm > 0.f && GetIsOffScreenByProjection(*Case.Vehicles[0])
					&& bM_OffScreenSeenOnce;
				bM_OffScreenSeenOnce |= GetIsOffScreenByProjection(*Case.Vehicles[0]);
				if (not bM_OffScreenConfirmed)
				{
					EnterStep(EStep::AimCamera);
					return;
				}
			}
			EnterStep(EStep::Kill);
		}
		return;
	case EStep::Kill:
		KillCase();
		return;
	case EStep::Measure:
		TickMeasure();
		if (not bM_ActiveChecked && InStep >= ActiveCheckSeconds && GetIsShakeSettled(InStep))
		{
			bM_ActiveChecked = true;
			const FCase& Case = M_Cases[M_CaseIndex];
			EVehicleWreckShakeWeight ActiveWeight = EVehicleWreckShakeWeight::Light;
			float ActiveScale = 0.f;
			const int32 Active = CountActiveWreckShakes(ActiveWeight, ActiveScale);
			const bool bExpectShake = Case.Kind == ECaseKind::OnScreen || Case.Kind == ECaseKind::Burst;
			const FString Detail = FString::Printf(TEXT("active=%d weight=%s scale=%.2f"), Active,
			                                       WeightName(ActiveWeight), ActiveScale);
			if (bExpectShake)
			{
				Check(Active == 1 && ActiveWeight == Case.ExpectedWeight, Case.Label + TEXT("_one_active_shake"),
				      Detail);
			}
			else
			{
				Check(Active == 0, Case.Label + TEXT("_no_active_shake"), Detail);
			}
		}
		if (InStep >= MeasureSeconds)
		{
			EvaluateCase();
			NextCase();
		}
		return;
	case EStep::Done:
		return;
	}
}

void UVehicleWreckShakeTestSubsystem::BuildCases()
{
	using namespace VehicleWreckShakeTestPrivate;
	auto AddCase = [this](const TCHAR* Label, const ECaseKind Kind, TArray<FString> Paths,
	                      const EVehicleWreckShakeWeight Weight)
	{
		FCase& Case = M_Cases.AddDefaulted_GetRef();
		Case.Label = Label;
		Case.Kind = Kind;
		Case.ClassPaths = MoveTemp(Paths);
		Case.ExpectedWeight = Weight;
	};
	AddCase(TEXT("light_on_screen"), ECaseKind::OnScreen, {LightClassPath}, EVehicleWreckShakeWeight::Light);
	AddCase(TEXT("medium_on_screen"), ECaseKind::OnScreen, {MediumClassPath}, EVehicleWreckShakeWeight::Medium);
	AddCase(TEXT("heavy_on_screen"), ECaseKind::OnScreen, {HeavyClassPath}, EVehicleWreckShakeWeight::Heavy);
	AddCase(TEXT("heavy_off_screen"), ECaseKind::OffScreen, {HeavyClassPath}, EVehicleWreckShakeWeight::Heavy);
	AddCase(TEXT("burst_three"), ECaseKind::Burst, {LightClassPath, MediumClassPath, HeavyClassPath},
	        EVehicleWreckShakeWeight::Heavy);
	AddCase(TEXT("option_off"), ECaseKind::PlayerOptionOff, {MediumClassPath}, EVehicleWreckShakeWeight::Medium);
	AddCase(TEXT("cinematic"), ECaseKind::Cinematic, {MediumClassPath}, EVehicleWreckShakeWeight::Medium);
	AddCase(TEXT("fighter_crash"), ECaseKind::OnScreen, {MediumClassPath}, EVehicleWreckShakeWeight::Medium);
	M_Cases.Last().bIsAircraftCrash = true;
	for (int32 Index = 0; Index < M_Cases.Num(); ++Index)
	{
		M_Cases[Index].Spot = M_Arena + FVector(Index * CaseSpacingCm, 0.f, 0.f);
	}
}

void UVehicleWreckShakeTestSubsystem::CheckClassing()
{
	using W = EVehicleWreckShakeWeight;
	struct FExpect
	{
		ETankSubtype Subtype;
		W Weight;
		const TCHAR* Name;
	};
	const FExpect Expectations[] = {
		{ETankSubtype::Tank_Keubel, W::Light, TEXT("kubelwagen")},
		{ETankSubtype::Tank_Puma, W::Light, TEXT("puma")},
		{ETankSubtype::Tank_Pz38t, W::Light, TEXT("pz38t")},
		{ETankSubtype::Tank_PzI_Harvester, W::Light, TEXT("pz1_harvester")},
		{ETankSubtype::Tank_None, W::Light, TEXT("none")},
		{ETankSubtype::Tank_PzIV_H, W::Medium, TEXT("pz4h")},
		{ETankSubtype::Tank_Stug, W::Medium, TEXT("stug")},
		{ETankSubtype::Tank_T34_Harvester, W::Medium, TEXT("t34_harvester")},
		{ETankSubtype::Tank_PantherG, W::Heavy, TEXT("panther_g")},
		{ETankSubtype::Tank_LightTrain, W::Medium, TEXT("light_train")},
		{ETankSubtype::Tank_MediumTrain, W::Heavy, TEXT("medium_train")},
		{ETankSubtype::Tank_HeavyTrain, W::Heavy, TEXT("heavy_train")},
		{ETankSubtype::Tank_FuelTrain, W::Heavy, TEXT("fuel_train")},
	};
	for (const FExpect& Expect : Expectations)
	{
		const W Got = URTSVehicleWreckShakeSubsystem::GetWeightForTankSubtype(Expect.Subtype);
		Check(Got == Expect.Weight, FString(TEXT("class_")) + Expect.Name,
		      FString::Printf(TEXT("got=%s"), VehicleWreckShakeTestPrivate::WeightName(Got)));
	}
	// Every subtype must classify; the heaviest stays heavy.
	Check(URTSVehicleWreckShakeSubsystem::GetWeightForTankSubtype(ETankSubtype::Tank_Maus) == W::Heavy,
	      TEXT("class_maus"), TEXT(""));
	Check(URTSVehicleWreckShakeSubsystem::GetWeightForAircraftSize(1.f) == W::Medium, TEXT("class_fighter"), TEXT(""));
	Check(URTSVehicleWreckShakeSubsystem::GetWeightForAircraftSize(2.f) == W::Heavy, TEXT("class_bomber"), TEXT(""));
}

void UVehicleWreckShakeTestSubsystem::CheckProfiles()
{
	// Peak rotation and FOV of each profile at scale 1, sampled at 240 Hz.
	const URTSVehicleWreckShakeSettings* const Settings = GetDefault<URTSVehicleWreckShakeSettings>();
	float PreviousPeak = 0.f;
	float PreviousDuration = 0.f;
	for (const EVehicleWreckShakeWeight Weight : {EVehicleWreckShakeWeight::Light, EVehicleWreckShakeWeight::Medium,
	                                              EVehicleWreckShakeWeight::Heavy})
	{
		const FVehicleWreckShakeProfile& Profile = Settings->GetProfile(Weight);
		float PeakDegrees = 0.f;
		float PeakFov = 0.f;
		for (float Time = 0.f; Time <= Profile.DurationSeconds; Time += 1.f / 240.f)
		{
			FRotator Rotation;
			float Fov = 0.f;
			UVehicleWreckShakePattern::EvaluateProfile(Profile, Time, 1.f, Rotation, Fov);
			PeakDegrees = FMath::Max(PeakDegrees, Rotation.Quaternion().GetAngle() * 180.f / UE_PI);
			PeakFov = FMath::Max(PeakFov, Fov);
		}
		const FString Name = FString(TEXT("profile_")) + VehicleWreckShakeTestPrivate::WeightName(Weight);
		Check(PeakDegrees > PreviousPeak && Profile.DurationSeconds > PreviousDuration, Name + TEXT("_rises"),
		      FString::Printf(TEXT("peak_deg=%.2f peak_fov=%.2f duration=%.2f"), PeakDegrees, PeakFov,
		                      Profile.DurationSeconds));
		PreviousPeak = PeakDegrees;
		PreviousDuration = Profile.DurationSeconds;
	}
}

bool UVehicleWreckShakeTestSubsystem::TryStartGame() const
{
	ACPPController* const PlayerController = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	if (not IsValid(PlayerController))
	{
		return false;
	}
	UPlayerStartGameControl* const StartGameControl = PlayerController->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	return true;
}

void UVehicleWreckShakeTestSubsystem::KeepGameRunning() const
{
	TArray<UUserWidget*> Pickers;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), Pickers, UW_GameDifficultyPicker::StaticClass(), false);
	for (UUserWidget* const Picker : Pickers)
	{
		if (not IsValid(Picker) || not IsValid(Picker->WidgetTree) || not Picker->IsInViewport())
		{
			continue;
		}
		if (UButton* const NormalButton = Cast<UButton>(
			Picker->WidgetTree->FindWidget(VehicleWreckShakeTestPrivate::DifficultyButtonName)))
		{
			NormalButton->OnClicked.Broadcast();
		}
	}
	ACPPController* const PlayerController = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	if (IsValid(PlayerController) && PlayerController->GetIsGameOnPause())
	{
		PlayerController->PauseAndLockGame(false);
		PlayerController->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
}

void UVehicleWreckShakeTestSubsystem::EnterStep(const EStep NewStep)
{
	M_Step = NewStep;
	M_StepStartSeconds = GetGameSeconds();
	if (NewStep == EStep::Settle && M_Cases.IsValidIndex(M_CaseIndex))
	{
		M_Cases[M_CaseIndex].PeakDegrees = 0.f;
		M_Cases[M_CaseIndex].PeakFov = 0.f;
	}
}

void UVehicleWreckShakeTestSubsystem::SpawnCase()
{
	using namespace VehicleWreckShakeTestPrivate;
	FCase& Case = M_Cases[M_CaseIndex];
	for (int32 Index = 0; Index < Case.ClassPaths.Num(); ++Index)
	{
		UClass* const VehicleClass = LoadClass<AActor>(nullptr, *Case.ClassPaths[Index]);
		if (not IsValid(VehicleClass))
		{
			Check(false, Case.Label + TEXT("_class"), Case.ClassPaths[Index]);
			continue;
		}
		const float Offset = (Index - (Case.ClassPaths.Num() - 1) * 0.5f) * BurstSpacingCm;
		FVector Spot = Case.Spot + FVector(0.f, Offset, 0.f);
		float GroundZ = Spot.Z;
		(void)TryGetGroundZ(Spot, GroundZ);
		Spot.Z = GroundZ + SpawnLiftCm;
		Case.Vehicles.Add(Cast<ATankMaster>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			*GetWorld(), VehicleClass, FTransform(FRotator::ZeroRotator, Spot), RTSPlayers::HumanPlayer)));
	}
	EnterStep(EStep::WaitLoaded);
}

bool UVehicleWreckShakeTestSubsystem::AimCamera()
{
	using namespace VehicleWreckShakeTestPrivate;
	UPlayerCameraController* const CameraController = GetCameraController();
	FVector PawnLocation;
	FRotator PawnRotation;
	if (not IsValid(CameraController) || not CameraController->GetCameraPawnPose(PawnLocation, PawnRotation))
	{
		Check(false, M_Cases[M_CaseIndex].Label + TEXT("_camera"), TEXT("no_camera_controller"));
		NextCase();
		return false;
	}
	const FCase& Case = M_Cases[M_CaseIndex];
	FVector Target = GetCaseCentre();
	if (Case.Kind == ECaseKind::OffScreen)
	{
		M_OffScreenShiftCm += OffScreenStepCm;
		if (M_OffScreenShiftCm > MaxOffScreenShiftCm)
		{
			Check(false, Case.Label + TEXT("_placed_off_screen"), TEXT("never_off_screen"));
			NextCase();
			return false;
		}
		// Sideways relative to the view: the camera looks elsewhere while the Maus stays close by.
		Target += FRotator(0.f, PawnRotation.Yaw, 0.f).RotateVector(FVector(0.f, M_OffScreenShiftCm, 0.f));
	}
	CameraController->SetCustomCameraZoomLevel(Case.Kind == ECaseKind::Burst ? CameraZoomCm * 1.4f : CameraZoomCm);
	CameraController->ApplyScriptedCameraPose(FVector(Target.X, Target.Y, PawnLocation.Z), PawnRotation);
	return true;
}

void UVehicleWreckShakeTestSubsystem::KillCase()
{
	FCase& Case = M_Cases[M_CaseIndex];
	URTSVehicleWreckShakeSubsystem* const ShakeSubsystem = GetShakeSubsystem();
	M_PlayCountBeforeKill = IsValid(ShakeSubsystem) ? ShakeSubsystem->GetPlayCount() : 0;
	SetGateOverrides(true);
	// Logged with the independent projection and distance, so a pass is not just the gate agreeing with itself.
	if (const ACPPController* const Controller = Cast<ACPPController>(GetWorld()->GetFirstPlayerController()))
	{
		const ACameraPawn* const CameraPawn = Controller->GetCameraPawn();
		for (const TWeakObjectPtr<ATankMaster>& Vehicle : Case.Vehicles)
		{
			if (Vehicle.IsValid() && IsValid(CameraPawn) && IsValid(CameraPawn->GetCameraComponent()))
			{
				float Strength = 0.f;
				FVector Origin;
				FVector Extent;
				Vehicle->GetActorBounds(true, Origin, Extent);
				const EVehicleWreckShakeGate Gate = IsValid(ShakeSubsystem)
					                                    ? ShakeSubsystem->EvaluateGate(
						                                    FBox(Origin - Extent, Origin + Extent), Strength)
					                                    : EVehicleWreckShakeGate::NoCamera;
				UE_LOG(LogRTSWreckShakeTest, Display,
				       TEXT("RTS_WRECK_SHAKE_TEST KILL %s vehicle=%s distance=%.0f off_screen_projection=%d gate=%d"),
				       *Case.Label, *Vehicle->GetName(),
				       FVector::Dist(CameraPawn->GetCameraComponent()->GetComponentLocation(),
				                     Vehicle->GetActorLocation()),
				       GetIsOffScreenByProjection(*Vehicle) ? 1 : 0, static_cast<int32>(Gate));
			}
		}
	}
	// All in one frame: a burst must merge into one shake.
	for (const TWeakObjectPtr<ATankMaster>& Vehicle : Case.Vehicles)
	{
		if (not Vehicle.IsValid())
		{
			continue;
		}
		if (Case.bIsAircraftCrash)
		{
			URTSVehicleWreckShakeSubsystem::RequestWreckShake(
				this, Vehicle->GetComponentsBoundingBox(), URTSVehicleWreckShakeSubsystem::GetWeightForAircraftSize(1.f),
				GetDefault<URTSVehicleWreckShakeSettings>()->AircraftCrashScale);
			continue;
		}
		const UHealthComponent* const Health = Vehicle->FindComponentByClass<UHealthComponent>();
		FDamageEvent KillEvent;
		KillEvent.DamageTypeClass = FRTSWeaponHelpers::GetDamageTypeClass(ERTSDamageType::Kinetic);
		Vehicle->TakeDamage(IsValid(Health) ? Health->GetMaxHealth() * 10.f : 1.e7f, KillEvent, nullptr, nullptr);
	}
	bM_ActiveChecked = false;
	EnterStep(EStep::Measure);
}

bool UVehicleWreckShakeTestSubsystem::GetIsShakeSettled(const float InStep) const
{
	// A long death frame can pass the check time before the merge window flushes: wait a frame past the play.
	constexpr float GiveUpSeconds = 0.8f;
	const URTSVehicleWreckShakeSubsystem* const ShakeSubsystem = GetShakeSubsystem();
	if (InStep >= GiveUpSeconds || not IsValid(ShakeSubsystem))
	{
		return true;
	}
	const FCase& Case = M_Cases[M_CaseIndex];
	const bool bExpectShake = Case.Kind == ECaseKind::OnScreen || Case.Kind == ECaseKind::Burst;
	return not bExpectShake || (ShakeSubsystem->GetPlayCount() > M_PlayCountBeforeKill
		&& ShakeSubsystem->GetLastPlay().GameSeconds < GetGameSeconds());
}

void UVehicleWreckShakeTestSubsystem::TickMeasure()
{
	const ACPPController* const Controller = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	const ACameraPawn* const CameraPawn = IsValid(Controller) ? Controller->GetCameraPawn() : nullptr;
	if (not IsValid(CameraPawn) || not IsValid(CameraPawn->GetCameraComponent())
		|| not IsValid(Controller->PlayerCameraManager))
	{
		return;
	}
	// The shaken view (camera manager) against the unshaken camera component.
	const UCameraComponent* const Camera = CameraPawn->GetCameraComponent();
	const FQuat Shaken = Controller->PlayerCameraManager->GetCameraRotation().Quaternion();
	const FQuat Unshaken = Camera->GetComponentQuat();
	const float Degrees = FMath::RadiansToDegrees(Shaken.AngularDistance(Unshaken));
	const float FovDelta = Controller->PlayerCameraManager->GetFOVAngle() - Camera->FieldOfView;
	FCase& Case = M_Cases[M_CaseIndex];
	Case.PeakDegrees = FMath::Max(Case.PeakDegrees, Degrees);
	Case.PeakFov = FMath::Max(Case.PeakFov, FovDelta);
}

void UVehicleWreckShakeTestSubsystem::EvaluateCase()
{
	using namespace VehicleWreckShakeTestPrivate;
	SetGateOverrides(false);
	const FCase& Case = M_Cases[M_CaseIndex];
	const URTSVehicleWreckShakeSubsystem* const ShakeSubsystem = GetShakeSubsystem();
	if (not IsValid(ShakeSubsystem))
	{
		Check(false, Case.Label + TEXT("_subsystem"), TEXT("missing"));
		return;
	}
	const int32 Plays = ShakeSubsystem->GetPlayCount() - M_PlayCountBeforeKill;
	const FVehicleWreckShakePlayRecord& Last = ShakeSubsystem->GetLastPlay();
	const FString Detail = FString::Printf(
		TEXT("plays=%d weight=%s scale=%.2f merged=%d peak_deg=%.3f peak_fov=%.3f last_gate=%d"), Plays,
		WeightName(Last.Weight), Last.Scale, Last.MergedWrecks, Case.PeakDegrees, Case.PeakFov,
		static_cast<int32>(ShakeSubsystem->GetLastGate()));
	UE_LOG(LogRTSWreckShakeTest, Display, TEXT("RTS_WRECK_SHAKE_TEST CASE %s %s"), *Case.Label, *Detail);
	switch (Case.Kind)
	{
	case ECaseKind::OnScreen:
		Check(Plays == 1 && Last.Weight == Case.ExpectedWeight && Last.MergedWrecks == 1,
		      Case.Label + TEXT("_played"), Detail);
		Check(Case.PeakDegrees >= MinVisiblePeakDegrees, Case.Label + TEXT("_camera_moved"), Detail);
		if (Case.bIsAircraftCrash)
		{
			// A little harder than a tank of the same weight class.
			for (const FCase& Tank : M_Cases)
			{
				if (Tank.Kind == ECaseKind::OnScreen && not Tank.bIsAircraftCrash
					&& Tank.ExpectedWeight == Case.ExpectedWeight)
				{
					Check(Case.PeakDegrees > Tank.PeakDegrees, Case.Label + TEXT("_stronger_than_") + Tank.Label,
					      FString::Printf(TEXT("peak_deg %.3f > %.3f"), Case.PeakDegrees, Tank.PeakDegrees));
				}
			}
			return;
		}
		if (M_CaseIndex > 0 && M_Cases[M_CaseIndex - 1].Kind == ECaseKind::OnScreen)
		{
			const FCase& Lighter = M_Cases[M_CaseIndex - 1];
			Check(Case.PeakDegrees > Lighter.PeakDegrees && Case.PeakFov > Lighter.PeakFov,
			      Case.Label + TEXT("_stronger_than_") + Lighter.Label,
			      FString::Printf(TEXT("peak_deg %.3f > %.3f, peak_fov %.3f > %.3f"), Case.PeakDegrees,
			                      Lighter.PeakDegrees, Case.PeakFov, Lighter.PeakFov));
		}
		return;
	case ECaseKind::Burst:
		{
			const URTSVehicleWreckShakeSettings* const Settings = GetDefault<URTSVehicleWreckShakeSettings>();
			const float MaxExpected = FMath::Min(
				Settings->HeavyScale * (1.f + FMath::Min(Settings->ExtraWreckScaleBonus * 2.f,
				                                         Settings->MaxExtraWreckScaleBonus)),
				Settings->MaxShakeScale);
			Check(Plays == 1 && Last.Weight == EVehicleWreckShakeWeight::Heavy && Last.MergedWrecks == 3
			      && Last.Scale <= MaxExpected + KINDA_SMALL_NUMBER, Case.Label + TEXT("_merged_once"),
			      Detail + FString::Printf(TEXT(" max_scale=%.2f"), MaxExpected));
			return;
		}
	case ECaseKind::OffScreen:
	case ECaseKind::PlayerOptionOff:
	case ECaseKind::Cinematic:
		Check(Plays == 0 && Case.PeakDegrees < QuietPeakDegrees, Case.Label + TEXT("_no_shake"), Detail);
		return;
	}
}

void UVehicleWreckShakeTestSubsystem::NextCase()
{
	SetGateOverrides(false);
	++M_CaseIndex;
	if (M_CaseIndex >= M_Cases.Num())
	{
		Finish(TEXT("all_cases"));
		return;
	}
	EnterStep(EStep::SpawnCase);
}

void UVehicleWreckShakeTestSubsystem::SetGateOverrides(const bool bApply) const
{
	if (not M_Cases.IsValidIndex(M_CaseIndex))
	{
		return;
	}
	const ECaseKind Kind = M_Cases[M_CaseIndex].Kind;
	if (Kind == ECaseKind::PlayerOptionOff)
	{
		if (URTSGameUserSettings* const UserSettings = URTSGameUserSettings::GetMutable())
		{
			UserSettings->SetCameraShakeEnabled(not bApply);
		}
	}
	if (Kind == ECaseKind::Cinematic)
	{
		if (URTSCameraShakeSubsystem* const ProjectileShakes = GetWorld()->GetSubsystem<URTSCameraShakeSubsystem>())
		{
			ProjectileShakes->SetCinematicTakeOverActive(bApply);
		}
	}
}

bool UVehicleWreckShakeTestSubsystem::GetIsOffScreenByProjection(const ATankMaster& Vehicle) const
{
	const APlayerController* const Controller = GetWorld()->GetFirstPlayerController();
	if (not IsValid(Controller))
	{
		return false;
	}
	int32 SizeX = 0;
	int32 SizeY = 0;
	Controller->GetViewportSize(SizeX, SizeY);
	if (SizeX <= 0 || SizeY <= 0)
	{
		return false;
	}
	// Every corner of the hull's box must project outside the viewport (or behind the camera).
	FVector Origin;
	FVector Extent;
	Vehicle.GetActorBounds(true, Origin, Extent);
	for (int32 Corner = 0; Corner < 8; ++Corner)
	{
		const FVector Point = Origin + Extent * FVector(Corner & 1 ? 1.f : -1.f, Corner & 2 ? 1.f : -1.f,
		                                                Corner & 4 ? 1.f : -1.f);
		FVector2D Screen;
		if (Controller->ProjectWorldLocationToScreen(Point, Screen, false)
			&& Screen.X >= 0.f && Screen.X <= SizeX && Screen.Y >= 0.f && Screen.Y <= SizeY)
		{
			return false;
		}
	}
	return true;
}

FVector UVehicleWreckShakeTestSubsystem::GetCaseCentre() const
{
	const FCase& Case = M_Cases[M_CaseIndex];
	FVector Sum = FVector::ZeroVector;
	int32 Count = 0;
	for (const TWeakObjectPtr<ATankMaster>& Vehicle : Case.Vehicles)
	{
		if (Vehicle.IsValid())
		{
			Sum += Vehicle->GetActorLocation();
			++Count;
		}
	}
	return Count > 0 ? Sum / Count : Case.Spot;
}

UPlayerCameraController* UVehicleWreckShakeTestSubsystem::GetCameraController() const
{
	const APlayerController* const Controller = GetWorld()->GetFirstPlayerController();
	return IsValid(Controller) ? Controller->FindComponentByClass<UPlayerCameraController>() : nullptr;
}

URTSVehicleWreckShakeSubsystem* UVehicleWreckShakeTestSubsystem::GetShakeSubsystem() const
{
	return GetWorld()->GetSubsystem<URTSVehicleWreckShakeSubsystem>();
}

int32 UVehicleWreckShakeTestSubsystem::CountActiveWreckShakes(EVehicleWreckShakeWeight& OutWeight,
                                                              float& OutScale) const
{
	const APlayerController* const Controller = GetWorld()->GetFirstPlayerController();
	if (not IsValid(Controller) || not IsValid(Controller->PlayerCameraManager))
	{
		return 0;
	}
	const UCameraModifier_CameraShake* const ShakeModifier = Cast<UCameraModifier_CameraShake>(
		Controller->PlayerCameraManager->FindCameraModifierByClass(UCameraModifier_CameraShake::StaticClass()));
	if (not IsValid(ShakeModifier))
	{
		return 0;
	}
	TArray<FActiveCameraShakeInfo> ActiveShakes;
	ShakeModifier->GetActiveCameraShakes(ActiveShakes);
	int32 Count = 0;
	for (const FActiveCameraShakeInfo& Info : ActiveShakes)
	{
		const UVehicleWreckCameraShake* const WreckShake = Cast<UVehicleWreckCameraShake>(Info.ShakeInstance);
		if (IsValid(WreckShake) && not WreckShake->IsFinished())
		{
			++Count;
			OutWeight = WreckShake->GetWeight();
			OutScale = WreckShake->ShakeScale;
		}
	}
	return Count;
}

void UVehicleWreckShakeTestSubsystem::Check(const bool bCondition, const FString& Name, const FString& Detail)
{
	(bCondition ? M_Passed : M_Failed)++;
	UE_LOG(LogRTSWreckShakeTest, Display, TEXT("RTS_WRECK_SHAKE_TEST CHECK %s %s %s"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), *Name, *Detail);
}

void UVehicleWreckShakeTestSubsystem::Finish(const FString& Reason)
{
	M_Step = EStep::Done;
	SetGateOverrides(false);
	const bool bPass = M_Failed == 0 && M_Passed > 0;
	UE_LOG(LogRTSWreckShakeTest, Display, TEXT("RTS_WRECK_SHAKE_TEST RESULT %s reason=%s passed=%d failed=%d"),
	       bPass ? TEXT("PASS") : TEXT("FAIL"), *Reason, M_Passed, M_Failed);
	FPlatformMisc::RequestExit(false, TEXT("VehicleWreckShakeTest"));
}

bool UVehicleWreckShakeTestSubsystem::TryGetGroundZ(const FVector& Location, float& OutGroundZ) const
{
	using namespace VehicleWreckShakeTestPrivate;
	const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(VehicleWreckShakeTestGround), false);
	FHitResult GroundHit;
	const FVector TraceStart(Location.X, Location.Y, Location.Z + GroundTraceUpCm);
	const FVector TraceEnd(Location.X, Location.Y, Location.Z - GroundTraceDownCm);
	if (not GetWorld()->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, COLLISION_TRACE_LANDSCAPE,
	                                             QueryParams))
	{
		return false;
	}
	OutGroundZ = GroundHit.ImpactPoint.Z;
	return true;
}

float UVehicleWreckShakeTestSubsystem::GetGameSeconds() const
{
	return IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() : 0.f;
}

#else

bool UVehicleWreckShakeTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UVehicleWreckShakeTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UVehicleWreckShakeTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UVehicleWreckShakeTestSubsystem, STATGROUP_Tickables);
}

#endif
