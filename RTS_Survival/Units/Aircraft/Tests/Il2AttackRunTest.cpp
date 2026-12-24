// Copyright (C) Bas Blokzijl - All rights reserved.

// -Il2AttackRunValidate: a pair of Il-2s strafes one enemy tank with the strafe ability's settings, from the front, the
// side and the rear, and turns back for a second dive. Their first pass, cannons and rockets together, must destroy a
// Panzer IV and take about a third of a Tiger's health. -Il2AttackRunOnly=N flies trial N alone,
// -Il2AttackRunCapture=<folder> saves pictures; -Il2CannonDamageMlt= and -AircraftRocketDamage= try other strengths.
#include "AircraftTestSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "EngineUtils.h"
#include "Camera/CameraActor.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/GlobalAbilitySystem/DevSettings/GlobalAbilitySetDataAsset.h"
#include "RTS_Survival/GlobalAbilitySystem/DevSettings/RTSGlobalAbilitySettings.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/AircraftStrafing/GA_AircraftStrafing.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilityType/EGlobalAbilityType.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/FStrafeAircraftSettings/FStrafeAircraftSettings.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/BombComponent/BombComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSIl2AttackRun, Log, All);

namespace Il2AttackRunPrivate
{
	const TCHAR* const Il2ClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/Sturmovic/Rus_Aircraft_Sturmovic.Rus_Aircraft_Sturmovic_C");
	const TCHAR* const TankFolder = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/");
	const TCHAR* const PanzerIV = TEXT("Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C");
	const TCHAR* const Tiger = TEXT("Ger_Heavy/Tiger/Ger_Vehicle_TigerH1.Ger_Vehicle_TigerH1_C");
	// Heading of the tank against the approach: tail on, broadside, nose on, and two quarter views.
	constexpr float TankYaws[] = {0.f, 90.f, 180.f, 145.f, 40.f};
	constexpr int32 YawCount = UE_ARRAY_COUNT(TankYaws);
	// The same set with plain attack orders at the end: a pair of trained Il-2s, one trial per tank.
	constexpr int32 TrialCount = YawCount * 2 + 2;

	constexpr uint8 TankPlayer = 1;
	constexpr uint8 AircraftPlayer = 2;
	constexpr float SpawnDistanceCm = 13000.f;
	constexpr float PairSpacingCm = 900.f;
	constexpr float OrderDelaySeconds = 0.3f;
	constexpr float TrialTimeoutSeconds = 45.f;
	// Rounds and rockets in the air when the dive ends still count for it.
	constexpr float AfterDiveSeconds = 1.5f;
	constexpr float BetweenTrialsSeconds = 0.5f;
	constexpr float MaxMarkErrorCm = 250.f;
	constexpr float WreckRadiusCm = 2000.f;

	// What a pair's first pass has to do.
	constexpr float MinPanzerIVKillShare = 0.7f;
	constexpr float MinTigerDamageShare = 0.2f;
	constexpr float MaxTigerDamageShare = 0.5f;
	constexpr int32 MinRocketsPerPass = 3;

	struct FTrial
	{
		bool bIsTiger;
		bool bIsAttackOrder;
		float TankYaw;
		float ApproachYaw;
	};

	FTrial GetTrial(const int32 Index)
	{
		const bool bIsAttackOrder = Index >= YawCount * 2;
		const int32 TankIndex = bIsAttackOrder ? Index - YawCount * 2 : Index / YawCount;
		return {TankIndex == 1, bIsAttackOrder, bIsAttackOrder ? 90.f : TankYaws[Index % YawCount],
		        static_cast<float>(Index * 47 % 360)};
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

	int32 GetRockets(const AAircraftMaster* Aircraft)
	{
		const UBombComponent* const Rack = IsValid(Aircraft) ? Aircraft->FindComponentByClass<UBombComponent>() : nullptr;
		return IsValid(Rack) ? Rack->GetActiveBombCount() : 0;
	}

	/** Every trial uses the same spot: the wreck of the tank before it would stop the rounds meant for the next one. */
	void RemoveWrecks(UWorld& World, const FVector& Anchor)
	{
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			if (It->GetClass()->GetName().StartsWith(TEXT("Env_Dest_"))
				&& FVector::Dist2D(It->GetActorLocation(), Anchor) < WreckRadiusCm)
			{
				It->Destroy();
			}
		}
	}

	const UGA_AircraftStrafing* GetStrafeAbility()
	{
		UGlobalAbilitySetDataAsset* const Abilities =
			GetDefault<URTSGlobalAbilitySettings>()->GlobalAbilityDataAsset.LoadSynchronous();
		return IsValid(Abilities)
			       ? Cast<UGA_AircraftStrafing>(
				       Abilities->GetGLobalAbilityForTypeAsCopyFromTemplate(EGlobalAbility::GA_2xIl2Strafing))
			       : nullptr;
	}

	// The player's camera: high beside the target, relative to it with X along the approach.
	const FVector GameCameraLocation(-1200.f, -3300.f, 3300.f);
	const FVector GameCameraLookAt(-1300.f, 0.f, 600.f);

	void PlacePlayerCamera(UWorld& World, const FTransform& Frame)
	{
		APlayerController* const Player = World.GetFirstPlayerController();
		const FVector Location = Frame.TransformPosition(GameCameraLocation);
		ACameraActor* const Camera = World.SpawnActor<ACameraActor>(
			Location, (Frame.TransformPosition(GameCameraLookAt) - Location).Rotation());
		if (IsValid(Player) && IsValid(Camera))
		{
			Player->SetViewTarget(Camera);
		}
	}
}

void UAircraftTestSubsystem::StartIl2AttackRun()
{
	EnterPhase(EAircraftTestPhase::Il2AttackRunRunning);
	FString CaptureDirectory;
	if (FParse::Value(FCommandLine::Get(), TEXT("Il2AttackRunCapture="), CaptureDirectory))
	{
		M_CaptureRig.Init(*GetWorld(), CaptureDirectory);
	}
	FParse::Value(FCommandLine::Get(), TEXT("Il2AttackRunOnly="), M_Il2Run.Trial);
	Il2AttackRun_StartTrial();
}

void UAircraftTestSubsystem::Il2AttackRun_StartTrial()
{
	using namespace Il2AttackRunPrivate;
	RemoveWrecks(*GetWorld(), M_Anchor);
	const FTrial Trial = GetTrial(M_Il2Run.Trial);
	M_Il2Run.StartTrial(GetNow());
	const FRotator Approach(0.f, Trial.ApproachYaw, 0.f);
	if (M_CaptureRig.GetIsEnabled())
	{
		PlacePlayerCamera(*GetWorld(), FTransform(Approach, M_Anchor));
	}
	M_Il2Run.Tank = SpawnUnitForPlayer(FString(TankFolder) + (Trial.bIsTiger ? Tiger : PanzerIV),
	                                   FTransform(FRotator(0.f, Trial.ApproachYaw + Trial.TankYaw, 0.f), M_Anchor),
	                                   TankPlayer);
	if (M_Il2Run.Tank.IsValid())
	{
		// The fog of war marks what the AI players see on the graphics card: a run with -nullrhi has no fog, and the
		// aircraft would find nothing to turn back for. With graphics the next fog update decides again.
		M_Il2Run.Tank->Tags.AddUnique(DeveloperSettings::GamePlay::FoW::TagUnitInEnemyVision);
	}
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(M_Il2Run.Aircraft); ++Index)
	{
		const FVector Offset(-SpawnDistanceCm, (Index == 0 ? -0.5f : 0.5f) * PairSpacingCm,
		                     AircraftStrafeHeights::MinCruiseClearanceAboveTarget);
		M_Il2Run.Aircraft[Index].Actor = Cast<AAircraftMaster>(SpawnUnitForPlayer(
			Il2ClassPath, FTransform(Approach, M_Anchor + Approach.RotateVector(Offset)), AircraftPlayer));
		if (not M_Il2Run.Aircraft[Index].Actor.IsValid())
		{
			Check(false, TEXT("il2_aircraft_spawned"));
			Finish();
			return;
		}
	}
	M_Il2Run.StartHealth = GetHealth(M_Il2Run.Tank.Get());
	if (M_Il2Run.StartHealth <= 0.f)
	{
		Check(false, TEXT("il2_tank_spawned"));
		Finish();
	}
}

void UAircraftTestSubsystem::Il2AttackRun_OrderAttack()
{
	using namespace Il2AttackRunPrivate;
	const FTrial Trial = GetTrial(M_Il2Run.Trial);
	M_Il2Run.bIsOrdered = true;
	AActor* const Tank = M_Il2Run.Tank.Get();
	const UGA_AircraftStrafing* const Ability = GetStrafeAbility();
	if (not IsValid(Ability) || not IsValid(Tank))
	{
		Check(false, TEXT("il2_strafe_ability"));
		Finish();
		return;
	}
	const FAircraftStrafingGlobalAbilitySettings& Strafing = Ability->GetStrafingSettings();
	const FVector Approach = FRotator(0.f, Trial.ApproachYaw, 0.f).Vector();
	FRandomStream Random(M_Il2Run.Trial);
	FVector Mark = Tank->GetActorLocation() + FRotator(0.f, Random.FRandRange(0.f, 360.f), 0.f).Vector()
		* Random.FRandRange(0.f, MaxMarkErrorCm);
	Mark.Z = M_Anchor.Z;
	for (FIl2AttackRunState::FAircraftRun& Run : M_Il2Run.Aircraft)
	{
		Run.StartRockets = GetRockets(Run.Actor.Get());
		if (Trial.bIsAttackOrder)
		{
			Check(Run.Actor->AttackActor(Tank, true) == ECommandQueueError::NoError, TEXT("il2_attack_order_accepted"));
			continue;
		}
		FStrafeAircraftSettings Settings(Mark, Mark + Approach * Strafing.StrafeLength, Strafing.StrafePointTotalLerpTime,
		                                 Strafing.TotalStrafeTime, Mark + Approach * SpawnDistanceCm);
		Settings.bDropBombsAtPullOut = false;
		Run.Actor->StrafeLocation(Settings, Strafing.AttackMoveSettings);
	}
	if (M_Il2Run.Trial == 0)
	{
		UE_LOG(LogRTSIl2AttackRun, Display, TEXT("RTS_AIRCRAFT_TEST IL2_ABILITY strafe_seconds=%.1f length=%.0f rockets=%d"),
		       Strafing.TotalStrafeTime, Strafing.StrafeLength, M_Il2Run.Aircraft[0].StartRockets);
	}
}

void UAircraftTestSubsystem::TickIl2AttackRun()
{
	using namespace Il2AttackRunPrivate;
	const float Now = GetNow();
	if (Now < M_Il2Run.StartTime)
	{
		return;
	}
	if (M_Il2Run.bIsWaitingForNextTrial)
	{
		Il2AttackRun_StartTrial();
		return;
	}
	if (not M_Il2Run.bIsOrdered)
	{
		if (Now - M_Il2Run.StartTime >= OrderDelaySeconds)
		{
			Il2AttackRun_OrderAttack();
		}
		return;
	}
	bool bIsFirstPassOver = true;
	bool bHasEveryoneDivedTwice = true;
	for (FIl2AttackRunState::FAircraftRun& Run : M_Il2Run.Aircraft)
	{
		const AAircraftMaster* const Aircraft = Run.Actor.Get();
		const bool bIsDiving = IsValid(Aircraft) && Aircraft->GetIsFlyingAttackDive();
		if (bIsDiving && not Run.bIsDiving)
		{
			Run.DiveStarts.Add(Now);
		}
		if (not bIsDiving && Run.bIsDiving)
		{
			Run.DiveEnds.Add(Now);
		}
		Run.bIsDiving = bIsDiving;
		bIsFirstPassOver &= Run.DiveEnds.Num() > 0 && Now - Run.DiveEnds[0] >= AfterDiveSeconds;
		bHasEveryoneDivedTwice &= Run.DiveEnds.Num() > 1 && Now - Run.DiveEnds[1] >= AfterDiveSeconds;
	}
	Il2AttackRun_Capture();
	const float Health = GetHealth(M_Il2Run.Tank.Get());
	if (bIsFirstPassOver && M_Il2Run.HealthAfterFirstPass < 0.f)
	{
		M_Il2Run.HealthAfterFirstPass = Health;
		for (const FIl2AttackRunState::FAircraftRun& Run : M_Il2Run.Aircraft)
		{
			M_Il2Run.RocketsInFirstPass += Run.StartRockets - GetRockets(Run.Actor.Get());
		}
	}
	const bool bIsTankGone = bIsFirstPassOver && Health <= 0.f;
	if (bIsTankGone || bHasEveryoneDivedTwice || Now - M_Il2Run.StartTime >= TrialTimeoutSeconds)
	{
		Il2AttackRun_FinishTrial();
	}
}

void UAircraftTestSubsystem::Il2AttackRun_FinishTrial()
{
	using namespace Il2AttackRunPrivate;
	const FTrial Trial = GetTrial(M_Il2Run.Trial);
	const float Health = GetHealth(M_Il2Run.Tank.Get());
	const float FirstPassDamage = M_Il2Run.StartHealth - M_Il2Run.HealthAfterFirstPass;
	FString Dives;
	bool bHasTurnedBack = true;
	// The units of the test map shoot at the pair: an aircraft they brought down cannot turn back.
	bool bIsAircraftLost = false;
	for (FIl2AttackRunState::FAircraftRun& Run : M_Il2Run.Aircraft)
	{
		Dives += FString::Printf(TEXT(" dives=%d gap=%.1f"), Run.DiveStarts.Num(),
		                         Run.DiveStarts.Num() > 1 ? Run.DiveStarts[1] - Run.DiveEnds[0] : -1.f);
		bHasTurnedBack &= Run.DiveStarts.Num() > 1;
		bIsAircraftLost |= not RTSFunctionLibrary::RTSIsValid(Run.Actor.Get());
		if (Run.Actor.IsValid())
		{
			Run.Actor->Destroy();
		}
	}
	UE_LOG(LogRTSIl2AttackRun, Display,
	       TEXT("RTS_AIRCRAFT_TEST IL2_RUN trial=%d tank=%s yaw=%.0f attack_order=%d first_pass_damage=%.0f/%.0f ")
	       TEXT("rockets=%d health_at_end=%.0f aircraft_lost=%d%s"),
	       M_Il2Run.Trial, Trial.bIsTiger ? TEXT("Tiger") : TEXT("PanzerIV"), Trial.TankYaw, Trial.bIsAttackOrder,
	       FirstPassDamage, M_Il2Run.StartHealth, M_Il2Run.RocketsInFirstPass, Health, bIsAircraftLost, *Dives);
	if (M_Il2Run.Tank.IsValid())
	{
		M_Il2Run.Tank->Destroy();
	}
	FIl2AttackRunState::FTotals& Totals = Trial.bIsTiger ? M_Il2Run.TigerTotals : M_Il2Run.PanzerIVTotals;
	++Totals.Trials;
	Totals.Kills += M_Il2Run.HealthAfterFirstPass <= 0.f ? 1 : 0;
	Totals.DamageShare += FirstPassDamage / M_Il2Run.StartHealth;
	M_Il2Run.FewestRockets = FMath::Min(M_Il2Run.FewestRockets, M_Il2Run.RocketsInFirstPass);
	// A tank that died in the first pass leaves nothing to turn back for.
	M_Il2Run.MissedSecondDives += Health > 0.f && not bHasTurnedBack && not bIsAircraftLost ? 1 : 0;

	int32 OnlyTrial = INDEX_NONE;
	const bool bIsSingleTrial = FParse::Value(FCommandLine::Get(), TEXT("Il2AttackRunOnly="), OnlyTrial);
	if (not bIsSingleTrial && ++M_Il2Run.Trial < TrialCount)
	{
		// The next trial starts from the tick, once this one's aircraft are gone.
		M_Il2Run.bIsWaitingForNextTrial = true;
		M_Il2Run.StartTime = GetNow() + BetweenTrialsSeconds;
		return;
	}
	Check(M_Il2Run.MissedSecondDives == 0, TEXT("il2_turns_back_for_a_second_dive"),
	      FString::Printf(TEXT("missed=%d"), M_Il2Run.MissedSecondDives));
	Check(M_Il2Run.FewestRockets >= MinRocketsPerPass, TEXT("il2_fires_rockets_in_the_first_pass"),
	      FString::Printf(TEXT("fewest=%d"), M_Il2Run.FewestRockets));
	if (not bIsSingleTrial)
	{
		const FIl2AttackRunState::FTotals& Panzers = M_Il2Run.PanzerIVTotals;
		const FIl2AttackRunState::FTotals& Tigers = M_Il2Run.TigerTotals;
		const float TigerShare = Tigers.DamageShare / Tigers.Trials;
		Check(static_cast<float>(Panzers.Kills) / Panzers.Trials >= MinPanzerIVKillShare,
		      TEXT("il2_pair_destroys_a_panzer_iv_in_one_pass"),
		      FString::Printf(TEXT("killed=%d/%d"), Panzers.Kills, Panzers.Trials));
		Check(TigerShare >= MinTigerDamageShare && TigerShare <= MaxTigerDamageShare && Tigers.Kills == 0,
		      TEXT("il2_pair_takes_a_third_of_a_tiger"),
		      FString::Printf(TEXT("mean_share=%.2f killed=%d/%d"), TigerShare, Tigers.Kills, Tigers.Trials));
	}
	Finish();
}

void UAircraftTestSubsystem::Il2AttackRun_Capture()
{
	using namespace Il2AttackRunPrivate;
	const FIl2AttackRunState::FAircraftRun& Lead = M_Il2Run.Aircraft[0];
	if (not M_CaptureRig.GetIsEnabled() || not Lead.Actor.IsValid())
	{
		return;
	}
	const float Now = GetNow();
	// One picture set on the way in, for the rockets under the wings, then several through the first run.
	constexpr float ApproachCaptureSeconds = 1.5f;
	constexpr float RunCaptureSeconds[] = {0.2f, 0.5f, 0.7f, 0.9f, 1.1f, 1.3f, 1.6f, 2.f};
	const bool bIsApproach = Lead.DiveStarts.IsEmpty();
	if (not bIsApproach && not M_Il2Run.bIsCapturingRun)
	{
		M_Il2Run.bIsCapturingRun = true;
		M_Il2Run.CaptureCount = 0;
	}
	if (bIsApproach
		    ? M_Il2Run.CaptureCount > 0 || Now - M_Il2Run.StartTime < ApproachCaptureSeconds
		    : M_Il2Run.CaptureCount >= UE_ARRAY_COUNT(RunCaptureSeconds)
		    || Now - Lead.DiveStarts[0] < RunCaptureSeconds[M_Il2Run.CaptureCount])
	{
		return;
	}
	const FString Label = FString::Printf(TEXT("t%02d_%s%d"), M_Il2Run.Trial, bIsApproach ? TEXT("in") : TEXT("run"),
	                                      M_Il2Run.CaptureCount++);
	const TArray<FB4HowitzerCameraView> Close = {
		{TEXT("Side"), FVector(300.f, -1500.f, 250.f), FVector(100.f, 0.f, 0.f), 55.f},
		{TEXT("Under"), FVector(900.f, 650.f, -330.f), FVector(80.f, 120.f, -20.f), 50.f},
	};
	M_CaptureRig.CaptureViews(*GetWorld(), Lead.Actor->GetActorTransform(), Close, Label);
	const TArray<FB4HowitzerCameraView> Game = {
		{TEXT("Game"), GameCameraLocation, GameCameraLookAt, 60.f},
		{TEXT("Target"), FVector(500.f, -1500.f, 700.f), FVector(-200.f, 0.f, 200.f), 60.f},
	};
	const FTrial Trial = GetTrial(M_Il2Run.Trial);
	M_CaptureRig.CaptureViews(*GetWorld(), FTransform(FRotator(0.f, Trial.ApproachYaw, 0.f), M_Anchor), Game, Label);
}

#endif
