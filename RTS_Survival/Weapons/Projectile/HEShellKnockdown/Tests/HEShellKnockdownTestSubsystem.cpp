// Copyright (C) Bas Blokzijl - All rights reserved.

#include "HEShellKnockdownTestSubsystem.h"

#if RTS_WITH_MAP_TESTS

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Behaviours/Derived/Suppression/BehSquadKnockedDown.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/GameDifficultyPicker/W_GameDifficultyPicker.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/SquadUnitAnimInstance.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/Projectile/HEShellKnockdown/HEShellKnockdown.h"
#include "RTS_Survival/Weapons/Projectile/HEShellKnockdown/HEShellKnockdownSettings.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponShellType/WeaponShellType.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSHEKnockdownTest, Log, All);

namespace HEShellKnockdownTestPrivate
{
	const TCHAR* const TestSwitch = TEXT("HEShellKnockdownTest");
	const TCHAR* const LocationSwitch = TEXT("HEShellKnockdownTestAt=");
	const TCHAR* const SquadClassPath = TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");
	const FName DifficultyButtonName(TEXT("M_NormalDifficultyButton"));
	// The flat field the vehicle duel bench and the death blast test use on RTS_ToCopySmall.
	const FVector DefaultArenaLocation(16796.f, -15808.f, 0.f);

	constexpr double HudBuildSeconds = 5.0;
	constexpr float UnitLoadTimeoutSeconds = 40.f;
	constexpr float SettleSeconds = 1.f;
	constexpr float CheckAfterSeconds = 0.3f;
	// After the knockdown ends: the squad must be up by then, with most of the recovery window still to run.
	constexpr float RecoverMarginSeconds = 0.5f;
	// Past the recovery window by this much when the last shell lands.
	constexpr float AfterWindowMarginSeconds = 0.3f;
	constexpr float SpawnLiftCm = 150.f;
	// Impact sites stand this far apart, so even the largest radius never reaches another site's squads.
	constexpr float SiteSpacingCm = 3000.f;
	constexpr float SquadSpawnBackCm = 3500.f;
	constexpr float SoldierSpacingCm = 45.f;
	// Hostile shells come from player 2; players 1 and 3 are one team.
	constexpr uint8 HostileShooter = 2;
	constexpr uint8 AllyPlayer = 3;
	constexpr float GroundTraceUpCm = 5000.f;
	constexpr float GroundTraceDownCm = 20000.f;
}

bool UHEShellKnockdownTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() &&
		FParse::Param(FCommandLine::Get(), HEShellKnockdownTestPrivate::TestSwitch);
}

TStatId UHEShellKnockdownTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHEShellKnockdownTestSubsystem, STATGROUP_Tickables);
}

void UHEShellKnockdownTestSubsystem::Tick(const float DeltaTime)
{
	using namespace HEShellKnockdownTestPrivate;
	UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay() || M_Step == EHEShellKnockdownTestStep::Done)
	{
		return;
	}
	const double RealSeconds = FPlatformTime::Seconds();
	if (M_StartRealSeconds < 0.0)
	{
		M_StartRealSeconds = RealSeconds;
	}
	if (M_Step != EHEShellKnockdownTestStep::StartGame)
	{
		KeepGameRunning();
	}
	const float InStep = GetGameSeconds() - M_StepStartSeconds;
	switch (M_Step)
	{
	case EHEShellKnockdownTestStep::StartGame:
		if (RealSeconds - M_StartRealSeconds >= HudBuildSeconds && TryStartGame())
		{
			KeepGameRunning();
			CheckRadii();
			SpawnUnits();
		}
		return;
	case EHEShellKnockdownTestStep::WaitUnits:
		{
			bool bAllLoaded = true;
			for (const FSiteSquad& SiteSquad : M_Squads)
			{
				bAllLoaded &= SiteSquad.Squad.IsValid() && SiteSquad.Squad->GetIsSquadFullyLoadedAndInitialized();
			}
			if (bAllLoaded && InStep > 3.f)
			{
				PlaceSquads();
				return;
			}
			if (InStep > UnitLoadTimeoutSeconds)
			{
				Check(false, TEXT("units_loaded"), TEXT("timeout"));
				Finish(TEXT("units_not_loaded"));
			}
			return;
		}
	case EHEShellKnockdownTestStep::Fire:
		if (InStep >= SettleSeconds)
		{
			Fire();
		}
		return;
	case EHEShellKnockdownTestStep::CheckKnocked:
		if (InStep >= CheckAfterSeconds)
		{
			CheckKnocked();
		}
		return;
	case EHEShellKnockdownTestStep::CheckRecovered:
		if (InStep >= UBehSquadKnockedDown::GetKnockedDownSeconds() + RecoverMarginSeconds)
		{
			CheckRecovered();
		}
		return;
	case EHEShellKnockdownTestStep::FireAfterWindow:
		if (InStep >= UBehSquadKnockedDown::GetRecoveryWindowSeconds() + AfterWindowMarginSeconds)
		{
			FireAfterWindow();
		}
		return;
	case EHEShellKnockdownTestStep::Done:
		return;
	}
}

bool UHEShellKnockdownTestSubsystem::TryStartGame() const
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

void UHEShellKnockdownTestSubsystem::KeepGameRunning() const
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
			Picker->WidgetTree->FindWidget(HEShellKnockdownTestPrivate::DifficultyButtonName)))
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

void UHEShellKnockdownTestSubsystem::CheckRadii()
{
	const UHEShellKnockdownSettings* Settings = UHEShellKnockdownSettings::Get();
	const float Radius50 = FHEShellKnockdown::GetRadius(EWeaponShellType::Shell_HE, 50);
	const float Radius74 = FHEShellKnockdown::GetRadius(EWeaponShellType::Shell_HE, 74);
	const float Radius75 = FHEShellKnockdown::GetRadius(EWeaponShellType::Shell_HE, 75);
	const float Radius88 = FHEShellKnockdown::GetRadius(EWeaponShellType::Shell_HE, 88);
	const float Radius150 = FHEShellKnockdown::GetRadius(EWeaponShellType::Shell_HE, 150);
	const float Radius380 = FHEShellKnockdown::GetRadius(EWeaponShellType::Shell_HE, 380);
	const float Radius600 = FHEShellKnockdown::GetRadius(EWeaponShellType::Shell_HE, 600);
	const FString Curve = FString::Printf(TEXT("50=%.0f 74=%.0f 75=%.0f 88=%.0f 150=%.0f 380=%.0f 600=%.0f"), Radius50,
	                                      Radius74, Radius75, Radius88, Radius150, Radius380, Radius600);
	Check(Radius50 == 0.f && Radius74 == 0.f, TEXT("radius_none_below_75"), Curve);
	Check(FMath::IsNearlyEqual(Radius75, Settings->MinCalibreRadiusCm), TEXT("radius_75_is_min"), Curve);
	Check(Radius75 < Radius88 && Radius88 < Radius150 && Radius150 < Radius380, TEXT("radius_grows_with_calibre"),
	      Curve);
	Check(FMath::IsNearlyEqual(Radius380, Settings->MaxCalibreRadiusCm) && FMath::IsNearlyEqual(Radius600, Radius380),
	      TEXT("radius_capped_at_max"), Curve);
	const float RadiusAP = FHEShellKnockdown::GetRadius(EWeaponShellType::Shell_AP, 150);
	const float RadiusHEAT = FHEShellKnockdown::GetRadius(EWeaponShellType::Shell_HEAT, 150);
	const float RadiusAPHE = FHEShellKnockdown::GetRadius(EWeaponShellType::Shell_APHE, 150);
	Check(RadiusAP == 0.f && RadiusHEAT == 0.f && RadiusAPHE == 0.f, TEXT("radius_only_he"),
	      FString::Printf(TEXT("ap=%.0f heat=%.0f aphe=%.0f"), RadiusAP, RadiusHEAT, RadiusAPHE));
}

void UHEShellKnockdownTestSubsystem::SpawnUnits()
{
	using namespace HEShellKnockdownTestPrivate;
	M_Arena = DefaultArenaLocation;
	FString At;
	if (FParse::Value(FCommandLine::Get(), LocationSwitch, At, false))
	{
		FString X, Y;
		if (At.Split(TEXT(","), &X, &Y))
		{
			M_Arena = FVector(FCString::Atof(*X), FCString::Atof(*Y), 0.f);
		}
	}
	float GroundZ = 0.f;
	if (not TryGetGroundZ(M_Arena, GroundZ))
	{
		Finish(TEXT("no_ground"));
		return;
	}
	M_Arena.Z = GroundZ;
	// Players 1 and 3 are one team, so their squads never fight; player 2 owns no units and fires the hostile shells.
	FRTSPlayers::ResetToFreeForAll();
	FRTSPlayers::SetPlayerTeam(AllyPlayer, RTSPlayers::HumanPlayer);

	UClass* const SquadClass = LoadClass<AActor>(nullptr, SquadClassPath);
	if (not IsValid(SquadClass))
	{
		Finish(TEXT("squad_class_not_found"));
		return;
	}
	M_Sites = {
		{TEXT("he75"), {{EWeaponShellType::Shell_HE, 75, HostileShooter}}},
		{TEXT("he150"), {{EWeaponShellType::Shell_HE, 150, HostileShooter}}},
		{TEXT("he380"), {{EWeaponShellType::Shell_HE, 380, HostileShooter}}},
		{
			TEXT("he50_ap150"),
			{{EWeaponShellType::Shell_HE, 50, HostileShooter}, {EWeaponShellType::Shell_AP, 150, HostileShooter}}
		},
		{TEXT("own_he150"), {{EWeaponShellType::Shell_HE, 150, RTSPlayers::HumanPlayer}}},
	};
	for (int32 Index = 0; Index < M_Sites.Num(); ++Index)
	{
		FVector Site = M_Arena + FVector(0.f, Index * SiteSpacingCm, 0.f);
		float SiteGroundZ = Site.Z;
		(void)TryGetGroundZ(Site, SiteGroundZ);
		Site.Z = SiteGroundZ;
		M_Sites[Index].Location = Site;
	}
	// The 75 mm radius is 200 cm and the 150 mm one 372 cm with the shipped settings: "out" stands between the two.
	M_Squads = {
		{TEXT("he75_close"), 0, 1, 120.f, 1.f, true},
		{TEXT("he75_outside"), 0, AllyPlayer, 300.f, -1.f, false},
		{TEXT("he150_mid"), 1, 1, 300.f, 1.f, true},
		{TEXT("he380_far"), 2, AllyPlayer, 800.f, 1.f, true},
		{TEXT("he50_ap150_close"), 3, 1, 80.f, 1.f, false},
		{TEXT("own_he150_own"), 4, 1, 100.f, 1.f, false},
		{TEXT("own_he150_ally"), 4, AllyPlayer, 100.f, -1.f, false},
	};
	for (int32 Index = 0; Index < M_Squads.Num(); ++Index)
	{
		FSiteSquad& SiteSquad = M_Squads[Index];
		const FVector Spawn = M_Arena + FVector(-SquadSpawnBackCm, Index * 500.f, SpawnLiftCm);
		SiteSquad.Squad = Cast<ASquadController>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			*GetWorld(), SquadClass, FTransform(Spawn), SiteSquad.Player));
	}
	UE_LOG(LogRTSHEKnockdownTest, Display, TEXT("RTS_HE_KNOCKDOWN_TEST spawned arena=%s"),
	       *M_Arena.ToCompactString());
	M_Step = EHEShellKnockdownTestStep::WaitUnits;
	M_StepStartSeconds = GetGameSeconds();
}

void UHEShellKnockdownTestSubsystem::PlaceSquads()
{
	using namespace HEShellKnockdownTestPrivate;
	for (FSiteSquad& SiteSquad : M_Squads)
	{
		const FVector Site = M_Sites[SiteSquad.SiteIndex].Location;
		TArray<ASquadUnit*> Soldiers = SiteSquad.Squad->GetSquadUnitsChecked();
		int32 Index = 0;
		for (ASquadUnit* const Soldier : Soldiers)
		{
			if (not IsValid(Soldier))
			{
				continue;
			}
			FRTSUnitOwnerSpawning::MatchSoldierToSquadOwner(Soldier, SiteSquad.Player);
			// One file across the line to the impact, at the squad's distance along X.
			const float OffsetY = (Index - (Soldiers.Num() - 1) * 0.5f) * SoldierSpacingCm;
			FVector Spot = Site + FVector(SiteSquad.Side * SiteSquad.DistanceCm, OffsetY, 0.f);
			float GroundZ = Spot.Z;
			(void)TryGetGroundZ(Spot, GroundZ);
			Spot.Z = GroundZ + Soldier->GetSimpleCollisionHalfHeight() + 2.f;
			Soldier->Force_TerminateMovement();
			Soldier->SetActorLocation(Spot, false, nullptr, ETeleportType::TeleportPhysics);
			SiteSquad.Soldiers.Add(Soldier);
			++Index;
		}
		UE_LOG(LogRTSHEKnockdownTest, Display, TEXT("RTS_HE_KNOCKDOWN_TEST squad %s player=%d soldiers=%d "
			       "distance_cm=%.0f expect_knocked=%d"), *SiteSquad.Label, SiteSquad.Player, Index,
		       SiteSquad.DistanceCm, SiteSquad.bExpectKnocked ? 1 : 0);
	}
	M_Step = EHEShellKnockdownTestStep::Fire;
	M_StepStartSeconds = GetGameSeconds();
}

void UHEShellKnockdownTestSubsystem::Fire()
{
	for (const FImpactSite& Site : M_Sites)
	{
		for (const FTestShell& Shell : Site.Shells)
		{
			const FHEShellKnockdownResult Result = FHEShellKnockdown::KnockDown(
				GetWorld(), Site.Location, Shell.ShellType, Shell.CalibreMm, Shell.Shooter);
			UE_LOG(LogRTSHEKnockdownTest, Display, TEXT("RTS_HE_KNOCKDOWN_TEST shell site=%s type=%d calibre=%d "
				       "shooter=%d radius_cm=%.0f reached=%d knocked=%d"), *Site.Label,
			       static_cast<int32>(Shell.ShellType), Shell.CalibreMm, Shell.Shooter, Result.RadiusCm,
			       Result.SoldiersReached, Result.SoldiersKnockedDown);
		}
	}
	M_Step = EHEShellKnockdownTestStep::CheckKnocked;
	M_StepStartSeconds = GetGameSeconds();
}

void UHEShellKnockdownTestSubsystem::CheckKnocked()
{
	for (FSiteSquad& SiteSquad : M_Squads)
	{
		SiteSquad.bWasKnockedDown = SiteSquad.Squad.IsValid() && GetIsSquadKnockedDown(*SiteSquad.Squad.Get());
		const FString Detail = FString::Printf(TEXT("knocked=%d expected=%d"), SiteSquad.bWasKnockedDown ? 1 : 0,
		                                       SiteSquad.bExpectKnocked ? 1 : 0);
		Check(SiteSquad.bWasKnockedDown == SiteSquad.bExpectKnocked,
		      SiteSquad.Label + (SiteSquad.bExpectKnocked ? TEXT("_knocked_down") : TEXT("_untouched")), Detail);
	}
	M_Step = EHEShellKnockdownTestStep::CheckRecovered;
	M_StepStartSeconds = GetGameSeconds();
}

void UHEShellKnockdownTestSubsystem::CheckRecovered()
{
	for (const FSiteSquad& SiteSquad : M_Squads)
	{
		if (not SiteSquad.bWasKnockedDown || not SiteSquad.Squad.IsValid())
		{
			continue;
		}
		int32 StillDown = 0;
		int32 StillProne = 0;
		for (const TWeakObjectPtr<ASquadUnit>& WeakSoldier : SiteSquad.Soldiers)
		{
			ASquadUnit* const Soldier = WeakSoldier.Get();
			if (not IsValid(Soldier) || not Soldier->IsUnitAlive())
			{
				continue;
			}
			StillDown += Soldier->GetIsSuppressed() ? 1 : 0;
			const USquadUnitAnimInstance* const AnimInstance = Soldier->GetAnimBP_SquadUnit();
			StillProne += IsValid(AnimInstance) &&
			              AnimInstance->GetIdleAnimationPose() == ESquadIdleAnimationPose::ProneCover
				              ? 1
				              : 0;
		}
		const bool bKnocked = GetIsSquadKnockedDown(*SiteSquad.Squad.Get());
		Check(not bKnocked && StillDown == 0 && StillProne == 0, SiteSquad.Label + TEXT("_up_again"),
		      FString::Printf(TEXT("knocked=%d suppressed=%d prone=%d"), bKnocked ? 1 : 0, StillDown, StillProne));
	}
	// Just up again: inside the recovery window another shell leaves the squad standing.
	FireAtFirstSquad(false, TEXT("he75_close_immune_in_window"));
	M_Step = EHEShellKnockdownTestStep::FireAfterWindow;
	M_StepStartSeconds = GetGameSeconds();
}

void UHEShellKnockdownTestSubsystem::FireAtFirstSquad(const bool bExpectKnocked, const FString& CheckName)
{
	const FSiteSquad& FirstSquad = M_Squads[0];
	const FImpactSite& Site = M_Sites[FirstSquad.SiteIndex];
	const FTestShell& Shell = Site.Shells[0];
	const FHEShellKnockdownResult Result = FHEShellKnockdown::KnockDown(
		GetWorld(), Site.Location, Shell.ShellType, Shell.CalibreMm, Shell.Shooter);
	const bool bKnocked = FirstSquad.Squad.IsValid() && GetIsSquadKnockedDown(*FirstSquad.Squad.Get());
	// The shell must reach the squad, or standing would prove nothing.
	Check(Result.SoldiersReached > 0 && bKnocked == bExpectKnocked, CheckName,
	      FString::Printf(TEXT("reached=%d knocked=%d expected=%d"), Result.SoldiersReached, bKnocked ? 1 : 0,
	                      bExpectKnocked ? 1 : 0));
}

void UHEShellKnockdownTestSubsystem::FireAfterWindow()
{
	FireAtFirstSquad(true, TEXT("he75_close_knocked_after_window"));
	Finish(TEXT("done"));
}

bool UHEShellKnockdownTestSubsystem::GetIsSquadKnockedDown(const ASquadController& Squad)
{
	const UBehaviourComp* const BehaviourComp = Squad.GetBehaviourComponentOfSquad();
	return IsValid(BehaviourComp) && IsValid(BehaviourComp->GetBehaviourByClass(UBehSquadKnockedDown::StaticClass()));
}

void UHEShellKnockdownTestSubsystem::Check(const bool bCondition, const FString& Name, const FString& Detail)
{
	(bCondition ? M_Passed : M_Failed)++;
	UE_LOG(LogRTSHEKnockdownTest, Display, TEXT("RTS_HE_KNOCKDOWN_TEST CHECK %s %s %s"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), *Name, *Detail);
}

void UHEShellKnockdownTestSubsystem::Finish(const FString& Reason)
{
	M_Step = EHEShellKnockdownTestStep::Done;
	const bool bPass = M_Failed == 0 && M_Passed > 0;
	UE_LOG(LogRTSHEKnockdownTest, Display, TEXT("RTS_HE_KNOCKDOWN_TEST RESULT %s reason=%s passed=%d failed=%d"),
	       bPass ? TEXT("PASS") : TEXT("FAIL"), *Reason, M_Passed, M_Failed);
	FPlatformMisc::RequestExit(false, TEXT("HEShellKnockdownTest"));
}

bool UHEShellKnockdownTestSubsystem::TryGetGroundZ(const FVector& Location, float& OutGroundZ) const
{
	using namespace HEShellKnockdownTestPrivate;
	const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(HEShellKnockdownTestGround), false);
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

float UHEShellKnockdownTestSubsystem::GetGameSeconds() const
{
	return IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() : 0.f;
}

#else

bool UHEShellKnockdownTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UHEShellKnockdownTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UHEShellKnockdownTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHEShellKnockdownTestSubsystem, STATGROUP_Tickables);
}

#endif
