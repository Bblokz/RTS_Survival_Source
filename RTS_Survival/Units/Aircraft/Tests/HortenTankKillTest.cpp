// Copyright (C) Bas Blokzijl - All rights reserved.

// -HortenTankKillValidate: one Ho 229 makes one run at one enemy T-34 and the tank must be dead when that first run is
// over. Every T-34 gun version is attacked from the front, the side and the rear, standing and driving, with the strafe
// ability's settings and with a plain attack order (a trained Ho 229). -HortenTankKillRepeats=N flies the set N times,
// -HortenTankKillOnly=N flies trial N alone, -HortenTankKillCapture=<folder> saves pictures of each run.
#include "AircraftTestSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "EngineUtils.h"
#include "Camera/CameraActor.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/GlobalAbilitySystem/DevSettings/GlobalAbilitySetDataAsset.h"
#include "RTS_Survival/GlobalAbilitySystem/DevSettings/RTSGlobalAbilitySettings.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/AircraftStrafing/GA_AircraftStrafing.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilityType/EGlobalAbilityType.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/FStrafeAircraftSettings/FStrafeAircraftSettings.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/AircraftWeapon/AircraftWeapon.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSHortenTankKill, Log, All);

namespace HortenTankKillPrivate
{
	const TCHAR* const HortenClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Aircraft/GerAircraft/HO229/Ger_Aircraft_Horten229_Airborne.Ger_Aircraft_Horten229_Airborne_C");
	const TCHAR* const T34Folder = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/");
	const TCHAR* const T34Names[] = {TEXT("Rus_Vehicle_T3476"), TEXT("Rus_Vehicle_T3485"), TEXT("Rus_Vehicle_T34100")};
	// Heading of the tank against the aircraft's approach: tail on, broadside, nose on, and a quarter view.
	constexpr float TankYaws[] = {0.f, 90.f, 180.f, 145.f};
	enum class EOrder : uint8 { Strafe, StrafeDriving, Attack, Num };

	constexpr uint8 HumanPlayer = 1;
	constexpr uint8 EnemyPlayer = 2;
	constexpr int32 TrialsPerSet = UE_ARRAY_COUNT(T34Names) * UE_ARRAY_COUNT(TankYaws) * static_cast<int32>(EOrder::Num);
	constexpr float SpawnDistanceCm = 15000.f;
	constexpr float OrderDelaySeconds = 0.3f;
	constexpr float TrialTimeoutSeconds = 45.f;
	// Rounds in the air when the dive ends still count for it.
	constexpr float AfterDiveSeconds = 1.5f;
	constexpr float BetweenTrialsSeconds = 0.5f;
	// How far off the tank the player clicks.
	constexpr float MaxMarkErrorCm = 250.f;
	constexpr float DriveDistanceCm = 4000.f;

	struct FTrial
	{
		const TCHAR* TankName;
		float TankYaw;
		EOrder Order;
		float ApproachYaw;
	};

	FTrial GetTrial(const int32 Index)
	{
		constexpr int32 TankCount = UE_ARRAY_COUNT(T34Names);
		constexpr int32 YawCount = UE_ARRAY_COUNT(TankYaws);
		return {
			T34Names[Index % TankCount], TankYaws[Index / TankCount % YawCount],
			static_cast<EOrder>(Index / (TankCount * YawCount) % static_cast<int32>(EOrder::Num)),
			// Another approach every trial, so relief around the anchor does not decide the result.
			static_cast<float>(Index * 47 % 360)
		};
	}

	int32 GetTrialCount()
	{
		int32 Repeats = 1;
		FParse::Value(FCommandLine::Get(), TEXT("HortenTankKillRepeats="), Repeats);
		return TrialsPerSet * FMath::Max(Repeats, 1);
	}

	float GetHealth(const AActor* Target)
	{
		if (not RTSFunctionLibrary::RTSIsValid(const_cast<AActor*>(Target)))
		{
			return 0.f;
		}
		const UHealthComponent* const Health = Target->FindComponentByClass<UHealthComponent>();
		return IsValid(Health) ? Health->GetCurrentHealth() : 0.f;
	}

	/** Every trial uses the same spot: the wrecks of the tanks before it would stop the rounds meant for the next one. */
	void RemoveWrecks(UWorld& World)
	{
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			if (It->GetClass()->GetName().StartsWith(TEXT("Env_Dest_T34")))
			{
				It->Destroy();
			}
		}
	}

	// The player's camera: high over the target, relative to it with X along the approach.
	const FVector GameCameraLocation(-1200.f, -3300.f, 3300.f);
	const FVector GameCameraLookAt(-1300.f, 0.f, 600.f);

	/** The rounds are drawn facing the player's camera, so for the "Game" pictures it stands where they are taken. */
	void PlacePlayerCamera(UWorld& World, const FTransform& Frame)
	{
		APlayerController* const Player = World.GetFirstPlayerController();
		const FVector Location = Frame.TransformPosition(GameCameraLocation);
		const FRotator Rotation = (Frame.TransformPosition(GameCameraLookAt) - Location).Rotation();
		ACameraActor* const Camera = World.SpawnActor<ACameraActor>(Location, Rotation);
		if (IsValid(Player) && IsValid(Camera))
		{
			Player->SetViewTarget(Camera);
		}
	}

	int32 GetMagazine(const AAircraftMaster* Aircraft)
	{
		UAircraftWeapon* const Weapons = IsValid(Aircraft) ? Aircraft->FindComponentByClass<UAircraftWeapon>() : nullptr;
		return IsValid(Weapons) && not Weapons->GetWeapons().IsEmpty() && IsValid(Weapons->GetWeapons()[0])
			       ? Weapons->GetWeapons()[0]->GetCurrentMagCapacity()
			       : 0;
	}

	const UGA_AircraftStrafing* GetStrafeAbility()
	{
		const URTSGlobalAbilitySettings* const Settings = GetDefault<URTSGlobalAbilitySettings>();
		UGlobalAbilitySetDataAsset* const Abilities = Settings->GlobalAbilityDataAsset.LoadSynchronous();
		return IsValid(Abilities)
			       ? Cast<UGA_AircraftStrafing>(
				       Abilities->GetGLobalAbilityForTypeAsCopyFromTemplate(EGlobalAbility::GA_2xHortentrafing))
			       : nullptr;
	}
}

void UAircraftTestSubsystem::StartHortenTankKill()
{
	EnterPhase(EAircraftTestPhase::HortenTankKillRunning);
	FString CaptureDirectory;
	if (FParse::Value(FCommandLine::Get(), TEXT("HortenTankKillCapture="), CaptureDirectory))
	{
		M_CaptureRig.Init(*GetWorld(), CaptureDirectory);
	}
	FParse::Value(FCommandLine::Get(), TEXT("HortenTankKillOnly="), M_TankKillTrial);
	M_TankKillTrial = FMath::Max(M_TankKillTrial, 0);
	HortenTankKill_StartTrial();
}

void UAircraftTestSubsystem::HortenTankKill_StartTrial()
{
	using namespace HortenTankKillPrivate;
	RemoveWrecks(*GetWorld());
	const FTrial Trial = GetTrial(M_TankKillTrial);
	M_TankKillTrialStart = GetNow();
	M_TankKillDiveStart = -1.f;
	M_TankKillDiveEnd = -1.f;
	bM_TankKillOrdered = false;
	M_TankKillCaptureCount = 0;
	if (M_CaptureRig.GetIsEnabled())
	{
		PlacePlayerCamera(*GetWorld(), FTransform(FRotator(0.f, Trial.ApproachYaw, 0.f), M_Anchor));
	}
	const FVector Approach = FRotator(0.f, Trial.ApproachYaw, 0.f).Vector();
	const FString TankPath = FString::Printf(TEXT("%s%s.%s_C"), T34Folder, Trial.TankName, Trial.TankName);
	M_TankKillTarget = SpawnUnitForPlayer(
		TankPath, FTransform(FRotator(0.f, Trial.ApproachYaw + Trial.TankYaw, 0.f), M_Anchor), EnemyPlayer);
	const FVector AircraftLocation = M_Anchor - Approach * SpawnDistanceCm
		+ FVector::UpVector * AircraftStrafeHeights::MinCruiseClearanceAboveTarget;
	M_TankKillAircraft = Cast<AAircraftMaster>(SpawnUnitForPlayer(
		HortenClassPath, FTransform(Approach.Rotation(), AircraftLocation), HumanPlayer));
	M_TankKillStartHealth = GetHealth(M_TankKillTarget.Get());
	if (not M_TankKillAircraft.IsValid() || M_TankKillStartHealth <= 0.f)
	{
		Check(false, TEXT("tank_kill_units_spawned"), TankPath);
		Finish();
	}
}

void UAircraftTestSubsystem::HortenTankKill_OrderAttack()
{
	using namespace HortenTankKillPrivate;
	const FTrial Trial = GetTrial(M_TankKillTrial);
	bM_TankKillOrdered = true;
	M_TankKillStartMagazine = GetMagazine(M_TankKillAircraft.Get());
	AActor* const Tank = M_TankKillTarget.Get();
	if (Trial.Order == EOrder::Attack)
	{
		const ECommandQueueError Error = M_TankKillAircraft->AttackActor(Tank, true);
		Check(Error == ECommandQueueError::NoError, TEXT("tank_kill_attack_order_accepted"));
		return;
	}
	if (ATankMaster* const Vehicle = Cast<ATankMaster>(Tank); Trial.Order == EOrder::StrafeDriving && IsValid(Vehicle))
	{
		Vehicle->MoveToLocation(Tank->GetActorLocation() + Tank->GetActorForwardVector() * DriveDistanceCm, true,
		                        Tank->GetActorRotation());
	}
	const UGA_AircraftStrafing* const Ability = GetStrafeAbility();
	if (not IsValid(Ability))
	{
		Check(false, TEXT("tank_kill_strafe_ability"));
		Finish();
		return;
	}
	FRandomStream Random(M_TankKillTrial);
	FVector Mark = Tank->GetActorLocation() + FRotator(0.f, Random.FRandRange(0.f, 360.f), 0.f).Vector()
		* Random.FRandRange(0.f, MaxMarkErrorCm);
	Mark.Z = M_Anchor.Z;
	const FAircraftStrafingGlobalAbilitySettings& Strafing = Ability->GetStrafingSettings();
	const FVector Approach = FRotator(0.f, Trial.ApproachYaw, 0.f).Vector();
	FStrafeAircraftSettings Settings(Mark, Mark + Approach * Strafing.StrafeLength, Strafing.StrafePointTotalLerpTime,
	                                 Strafing.TotalStrafeTime, Mark + Approach * SpawnDistanceCm);
	M_TankKillAircraft->StrafeLocation(Settings, Strafing.AttackMoveSettings);
}

void UAircraftTestSubsystem::TickHortenTankKill()
{
	using namespace HortenTankKillPrivate;
	const float Now = GetNow();
	if (Now < M_TankKillTrialStart)
	{
		return;
	}
	if (not M_TankKillAircraft.IsValid())
	{
		if (M_TankKillDiveEnd < 0.f && M_TankKillStartHealth > 0.f)
		{
			Check(false, TEXT("tank_kill_aircraft_alive"));
			Finish();
			return;
		}
		HortenTankKill_StartTrial();
		return;
	}
	if (not bM_TankKillOrdered)
	{
		if (Now - M_TankKillTrialStart >= OrderDelaySeconds)
		{
			HortenTankKill_OrderAttack();
		}
		return;
	}
	const bool bIsDiving = M_TankKillAircraft->GetIsFlyingAttackDive();
	if (bIsDiving && M_TankKillDiveStart < 0.f)
	{
		M_TankKillDiveStart = Now;
		M_TankKillCaptureCount = 0;
	}
	if (not bIsDiving && M_TankKillDiveStart >= 0.f && M_TankKillDiveEnd < 0.f)
	{
		M_TankKillDiveEnd = Now;
	}
	HortenTankKill_Capture();
	const bool bIsRunOver = M_TankKillDiveEnd >= 0.f && Now - M_TankKillDiveEnd >= AfterDiveSeconds;
	if (bIsRunOver || Now - M_TankKillTrialStart >= TrialTimeoutSeconds)
	{
		HortenTankKill_FinishTrial();
	}
}

void UAircraftTestSubsystem::HortenTankKill_FinishTrial()
{
	using namespace HortenTankKillPrivate;
	const FTrial Trial = GetTrial(M_TankKillTrial);
	const float Health = GetHealth(M_TankKillTarget.Get());
	const FString Description = FString::Printf(
		TEXT("trial=%d tank=%s tank_yaw=%.0f order=%d health=%.0f/%.0f volleys=%d dive_seconds=%.2f"),
		M_TankKillTrial, Trial.TankName, Trial.TankYaw, static_cast<int32>(Trial.Order), Health, M_TankKillStartHealth,
		M_TankKillStartMagazine - GetMagazine(M_TankKillAircraft.Get()),
		M_TankKillDiveStart < 0.f ? -1.f : M_TankKillDiveEnd - M_TankKillDiveStart);
	UE_LOG(LogRTSHortenTankKill, Display, TEXT("RTS_AIRCRAFT_TEST TANK_KILL %s %s"),
	       Health <= 0.f ? TEXT("KILLED") : TEXT("SURVIVED"), *Description);
	if (Health > 0.f)
	{
		M_TankKillSurvivors.Add(Description);
	}
	M_TankKillAircraft->Destroy();
	if (M_TankKillTarget.IsValid())
	{
		M_TankKillTarget->Destroy();
	}
	const int32 TrialCount = GetTrialCount();
	int32 OnlyTrial = INDEX_NONE;
	const bool bIsSingleTrial = FParse::Value(FCommandLine::Get(), TEXT("HortenTankKillOnly="), OnlyTrial);
	++M_TankKillTrial;
	if (not bIsSingleTrial && M_TankKillTrial < TrialCount)
	{
		// The next trial starts from the tick, once this one's aircraft is gone.
		M_TankKillDiveEnd = FMath::Max(M_TankKillDiveEnd, 0.f);
		M_TankKillTrialStart = GetNow() + BetweenTrialsSeconds;
		return;
	}
	const int32 Flown = bIsSingleTrial ? 1 : TrialCount;
	Check(M_TankKillSurvivors.IsEmpty(), TEXT("tank_kill_every_first_run_kills"),
	      FString::Printf(TEXT("killed=%d/%d survivors: %s"), Flown - M_TankKillSurvivors.Num(), Flown,
	                      *FString::Join(M_TankKillSurvivors, TEXT(" | "))));
	Finish();
}

void UAircraftTestSubsystem::HortenTankKill_Capture()
{
	using namespace HortenTankKillPrivate;
	if (not M_CaptureRig.GetIsEnabled())
	{
		return;
	}
	const float Now = GetNow();
	// One picture set on the way in, then several through the run and the pull-out.
	constexpr float ApproachCaptureSeconds = 2.5f;
	constexpr float RunCaptureSeconds[] = {0.15f, 0.45f, 0.75f, 1.05f, 1.35f, 1.9f};
	const bool bIsApproach = M_TankKillDiveStart < 0.f;
	if (bIsApproach ? M_TankKillCaptureCount > 0 || Now - M_TankKillTrialStart < ApproachCaptureSeconds
		    : M_TankKillCaptureCount >= UE_ARRAY_COUNT(RunCaptureSeconds)
		    || Now - M_TankKillDiveStart < RunCaptureSeconds[M_TankKillCaptureCount])
	{
		return;
	}
	const FTrial Trial = GetTrial(M_TankKillTrial);
	const FString Label = FString::Printf(TEXT("t%02d_%s%d"), M_TankKillTrial, bIsApproach ? TEXT("in") : TEXT("run"),
	                                      M_TankKillCaptureCount++);
	const TArray<FB4HowitzerCameraView> Close = {
		{TEXT("Tail"), FVector(-1300.f, 700.f, 620.f), FVector(-120.f, 0.f, 190.f), 45.f},
		{TEXT("Side"), FVector(200.f, -2300.f, 500.f), FVector(200.f, 0.f, 150.f), 50.f},
		{TEXT("Nozzle"), FVector(-520.f, 330.f, 330.f), FVector(-140.f, 60.f, 192.f), 45.f},
	};
	M_CaptureRig.CaptureViews(*GetWorld(), M_TankKillAircraft->GetActorTransform(), Close, Label);
	const TArray<FB4HowitzerCameraView> Game = {
		{TEXT("Game"), GameCameraLocation, GameCameraLookAt, 60.f},
		{TEXT("Target"), FVector(500.f, -1500.f, 700.f), FVector(-200.f, 0.f, 200.f), 60.f},
	};
	M_CaptureRig.CaptureViews(*GetWorld(), FTransform(FRotator(0.f, Trial.ApproachYaw, 0.f), M_Anchor), Game, Label);
}

#endif
