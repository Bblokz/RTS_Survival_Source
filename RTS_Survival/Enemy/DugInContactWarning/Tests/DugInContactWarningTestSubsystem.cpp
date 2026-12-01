// Copyright (C) Bas Blokzijl - All rights reserved.

#include "DugInContactWarningTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "RTS_Survival/Enemy/DugInContactWarning/DugInContactWarningSubsystem.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/Tests/GrenadeTestHelpers.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSDugInContact, Log, All);

namespace DugInContactTestPrivate
{
	const TCHAR* const ValidateSwitch = TEXT("DugInContactValidate");
	const TCHAR* const LocationSwitch = TEXT("DugInContactAt=");
	const TCHAR* const Su85ClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/SU85/"
		"Rus_Vehicle_Su85.Rus_Vehicle_Su85_C");
	const TCHAR* const PlayerTankClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/"
		"Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C");
	constexpr uint8 PlayerOwner = 1;
	constexpr uint8 EnemyOwner = 2;

	constexpr double HudBuildSeconds = 5.0;
	constexpr double MaxStartRealSeconds = 90.0;
	constexpr double MaxRunRealSeconds = 600.0;

	constexpr float SettleSeconds = 3.f;
	constexpr float MaxDigInSeconds = 60.f;
	constexpr float MaxContactSeconds = 60.f;
	constexpr float ReleaseCheckSeconds = 2.f;

	// Layout, in centimetres. The SU-85s face +X; the attacker drives in from the front.
	constexpr float SecondSu85Offset = 3000.f;
	// Far away and with its weapons held, so the player's own dug-in tank fights nobody.
	constexpr float PlayerDugInOffset = 12000.f;
	constexpr float AttackerStartOffset = 3000.f;
	constexpr float FacingNegativeX = 180.f;
	constexpr float TestDamage = 1.f;
}

// ---------------------------------------------------------------------------------------------------------------
// Subsystem lifecycle

bool UDugInContactWarningTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), DugInContactTestPrivate::ValidateSwitch);
}

void UDugInContactWarningTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// Error dialogs stall unattended runs; they still reach the log.
	RTSFunctionLibrary::PushModalDialogSuppression();
	bM_IsSuppressingErrorDialogs = true;
	bM_IsActive = true;
	M_StartRealSeconds = FPlatformTime::Seconds();
	UE_LOG(LogRTSDugInContact, Display, TEXT("RTS_DUGINCONTACT started"));
}

void UDugInContactWarningTestSubsystem::Deinitialize()
{
	if (bM_IsSuppressingErrorDialogs)
	{
		RTSFunctionLibrary::PopModalDialogSuppression();
		bM_IsSuppressingErrorDialogs = false;
	}
	Super::Deinitialize();
}

TStatId UDugInContactWarningTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDugInContactWarningTestSubsystem, STATGROUP_Tickables);
}

float UDugInContactWarningTestSubsystem::GetGameSeconds() const
{
	return IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() : 0.f;
}

float UDugInContactWarningTestSubsystem::GetSecondsInStep() const
{
	return GetGameSeconds() - M_StepStartGameSeconds;
}

void UDugInContactWarningTestSubsystem::EnterStep(const EDugInContactTestStep NewStep)
{
	M_Step = NewStep;
	M_StepStartGameSeconds = GetGameSeconds();
}

void UDugInContactWarningTestSubsystem::Check(const bool bCondition, const TCHAR* Description, const FString& Details)
{
	(bCondition ? M_PassedCheckCount : M_FailedCheckCount)++;
	UE_LOG(LogRTSDugInContact, Display, TEXT("RTS_DUGINCONTACT check=%s %s %s (t=%.1f)"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), Description, *Details, GetGameSeconds());
}

void UDugInContactWarningTestSubsystem::Finish(const TCHAR* Reason)
{
	if (bM_IsFinished)
	{
		return;
	}
	bM_IsFinished = true;
	EnterStep(EDugInContactTestStep::Done);
	UE_LOG(LogRTSDugInContact, Display,
	       TEXT("RTS_DUGINCONTACT RESULT %s passed=%d failed=%d reason=%s game_t=%.1f real_s=%.0f"),
	       M_FailedCheckCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_PassedCheckCount, M_FailedCheckCount, Reason,
	       GetGameSeconds(), FPlatformTime::Seconds() - M_StartRealSeconds);
	FPlatformMisc::RequestExit(false, TEXT("DugInContactWarningTest"));
}

void UDugInContactWarningTestSubsystem::Tick(const float DeltaTime)
{
	using namespace DugInContactTestPrivate;
	UWorld* World = GetWorld();
	if (not bM_IsActive || bM_IsFinished || not IsValid(World))
	{
		return;
	}
	const double RealSeconds = FPlatformTime::Seconds() - M_StartRealSeconds;
	if (M_Step == EDugInContactTestStep::WaitingForGameStart)
	{
		TickWaitingForGameStart(RealSeconds);
		return;
	}
	FGrenadeTestHelpers::KeepGameRunning(*World, M_PlayerController.Get());
	if (RealSeconds > MaxRunRealSeconds)
	{
		Check(false, TEXT("finished_in_time"), TEXT(""));
		Finish(TEXT("timeout"));
		return;
	}
	if (ATrackedTankMaster* const PlayerDugIn = M_PlayerDugInTank.Get())
	{
		// Idle tanks set their turrets to auto-engage again, so this is repeated every tick.
		PlayerDugIn->SetTurretsDisabled();
	}
	switch (M_Step)
	{
	case EDugInContactTestStep::SettlingBeforeDigIn:
		TickSettlingBeforeDigIn();
		break;
	case EDugInContactTestStep::WaitingForDigIn:
		TickWaitingForDigIn();
		break;
	case EDugInContactTestStep::WaitingForContact:
		TickWaitingForContact();
		break;
	case EDugInContactTestStep::CheckingRelease:
		TickCheckingRelease();
		break;
	default:
		break;
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Helpers

ATrackedTankMaster* UDugInContactWarningTestSubsystem::SpawnTank(const TCHAR* ClassPath, const FVector& Location,
                                                                const float Yaw, const uint8 OwningPlayer,
                                                                const TCHAR* Label) const
{
	ATrackedTankMaster* Tank = Cast<ATrackedTankMaster>(FGrenadeTestHelpers::SpawnUnitForPlayer(
		*GetWorld(), ClassPath, FTransform(FRotator(0.f, Yaw, 0.f), Location), OwningPlayer));
	const URTSComponent* const TankRTSComponent = IsValid(Tank) ? Tank->GetRTSComponent() : nullptr;
	UE_LOG(LogRTSDugInContact, Display, TEXT("RTS_DUGINCONTACT spawned %s=%s owner=%d subtype=%s at %s"), Label,
	       IsValid(Tank) ? *Tank->GetName() : TEXT("nothing"), OwningPlayer,
	       IsValid(TankRTSComponent) ? *UEnum::GetValueAsString(TankRTSComponent->GetSubtypeAsTankSubtype()) : TEXT("-"),
	       IsValid(Tank) ? *Tank->GetActorLocation().ToCompactString() : TEXT("-"));
	return Tank;
}

bool UDugInContactWarningTestSubsystem::GetIsTankDugIn(const ATrackedTankMaster* Tank)
{
	const UDigInComponent* const DigIn = IsValid(Tank) ? Tank->GetDigInComponent() : nullptr;
	return IsValid(DigIn) && DigIn->GetIsDugIn();
}

// ---------------------------------------------------------------------------------------------------------------
// Steps

void UDugInContactWarningTestSubsystem::TickWaitingForGameStart(const double RealSeconds)
{
	using namespace DugInContactTestPrivate;
	if (RealSeconds > MaxStartRealSeconds)
	{
		Check(false, TEXT("game_started"), TEXT(""));
		Finish(TEXT("no_start"));
		return;
	}
	UWorld& World = *GetWorld();
	if (RealSeconds < HudBuildSeconds || not FGrenadeTestHelpers::TryStartGame(World, M_PlayerController))
	{
		return;
	}
	if (not FGrenadeTestHelpers::FindTestSpot(World, LocationSwitch, M_Centre))
	{
		Check(false, TEXT("test_spot_found"), TEXT("pass -DugInContactAt=X,Y"));
		Finish(TEXT("no_spot"));
		return;
	}
	UE_LOG(LogRTSDugInContact, Display, TEXT("RTS_DUGINCONTACT centre %s"), *M_Centre.ToCompactString());
	M_FirstSu85 = SpawnTank(Su85ClassPath, M_Centre, 0.f, EnemyOwner, TEXT("su85_first"));
	M_SecondSu85 = SpawnTank(Su85ClassPath, M_Centre + FVector(0.f, SecondSu85Offset, 0.f), 0.f, EnemyOwner,
	                         TEXT("su85_second"));
	M_PlayerDugInTank = SpawnTank(PlayerTankClassPath, M_Centre - FVector(0.f, PlayerDugInOffset, 0.f), 0.f,
	                              PlayerOwner, TEXT("player_dug_in"));
	const bool bAllSpawned = M_FirstSu85.IsValid() && M_SecondSu85.IsValid() && M_PlayerDugInTank.IsValid();
	Check(bAllSpawned, TEXT("tanks_spawned"), TEXT(""));
	if (not bAllSpawned)
	{
		Finish(TEXT("spawn_failed"));
		return;
	}
	EnterStep(EDugInContactTestStep::SettlingBeforeDigIn);
}

void UDugInContactWarningTestSubsystem::TickSettlingBeforeDigIn()
{
	if (GetSecondsInStep() < DugInContactTestPrivate::SettleSeconds)
	{
		return;
	}
	const TWeakObjectPtr<ATrackedTankMaster> TanksToDigIn[] = {M_FirstSu85, M_SecondSu85, M_PlayerDugInTank};
	for (const TWeakObjectPtr<ATrackedTankMaster>& WeakTank : TanksToDigIn)
	{
		ATrackedTankMaster* const Tank = WeakTank.Get();
		const bool bHasDigIn = IsValid(Tank) && IsValid(Tank->GetDigInComponent());
		const ECommandQueueError Error = bHasDigIn ? Tank->DigIn(true) : ECommandQueueError::AbilityNotAllowed;
		Check(Error == ECommandQueueError::NoError, TEXT("dig_in_order_accepted"),
		      FString::Printf(TEXT("tank=%s error=%s"), IsValid(Tank) ? *Tank->GetName() : TEXT("-"),
		                      *UEnum::GetValueAsString(Error)));
		if (Error != ECommandQueueError::NoError)
		{
			Finish(TEXT("no_dig_in"));
			return;
		}
	}
	EnterStep(EDugInContactTestStep::WaitingForDigIn);
}

void UDugInContactWarningTestSubsystem::TickWaitingForDigIn()
{
	const bool bAllDugIn = GetIsTankDugIn(M_FirstSu85.Get()) && GetIsTankDugIn(M_SecondSu85.Get())
		&& GetIsTankDugIn(M_PlayerDugInTank.Get());
	if (not bAllDugIn)
	{
		if (GetSecondsInStep() > DugInContactTestPrivate::MaxDigInSeconds)
		{
			Check(false, TEXT("dug_in_in_time"), TEXT(""));
			Finish(TEXT("dig_in_timeout"));
		}
		return;
	}
	Check(true, TEXT("dug_in_in_time"), FString::Printf(TEXT("seconds=%.1f"), GetSecondsInStep()));
	CheckSilentBeforeContact();
	SpawnPlayerAttacker();
	EnterStep(EDugInContactTestStep::WaitingForContact);
}

void UDugInContactWarningTestSubsystem::CheckSilentBeforeContact()
{
	const UDugInContactWarningSubsystem* const ContactWarning = UDugInContactWarningSubsystem::Get(GetWorld());
	Check(IsValid(ContactWarning), TEXT("subsystem_exists"), TEXT(""));
	if (not IsValid(ContactWarning))
	{
		Finish(TEXT("no_subsystem"));
		return;
	}
	// Both enemy SU-85s, not the player's own dug-in tank.
	Check(ContactWarning->GetNumWatchedTanks() == 2, TEXT("only_enemy_su85s_watched"),
	      FString::Printf(TEXT("watched=%d"), ContactWarning->GetNumWatchedTanks()));
	Check(not ContactWarning->GetHasPlayedWarning(), TEXT("silent_after_dig_in"), TEXT(""));

	// A hit dealt by another enemy unit is no contact with the player.
	FDamageEvent EnemyDamage;
	M_SecondSu85->TakeDamage(DugInContactTestPrivate::TestDamage, EnemyDamage, nullptr, M_FirstSu85.Get());
	Check(not ContactWarning->GetHasPlayedWarning()
	      && ContactWarning->GetLastResult() == EDugInContactWarningResult::NotHumanContact,
	      TEXT("enemy_damage_stays_silent"),
	      FString::Printf(TEXT("result=%d"), static_cast<int32>(ContactWarning->GetLastResult())));
}

void UDugInContactWarningTestSubsystem::SpawnPlayerAttacker()
{
	using namespace DugInContactTestPrivate;
	M_PlayerAttacker = SpawnTank(PlayerTankClassPath, M_Centre + FVector(AttackerStartOffset, 0.f, 0.f),
	                             FacingNegativeX, PlayerOwner, TEXT("player_attacker"));
	Check(M_PlayerAttacker.IsValid(), TEXT("attacker_spawned"), TEXT(""));
	if (not M_PlayerAttacker.IsValid())
	{
		Finish(TEXT("attacker_spawn_failed"));
	}
}

void UDugInContactWarningTestSubsystem::TickWaitingForContact()
{
	const UDugInContactWarningSubsystem* const ContactWarning = UDugInContactWarningSubsystem::Get(GetWorld());
	if (not IsValid(ContactWarning))
	{
		Finish(TEXT("no_subsystem"));
		return;
	}
	if (not ContactWarning->GetHasPlayedWarning())
	{
		if (GetSecondsInStep() > DugInContactTestPrivate::MaxContactSeconds)
		{
			Check(false, TEXT("warning_played_on_contact"),
			      FString::Printf(TEXT("last_result=%d"), static_cast<int32>(ContactWarning->GetLastResult())));
			Finish(TEXT("no_contact_warning"));
		}
		return;
	}
	Check(ContactWarning->GetLastResult() == EDugInContactWarningResult::Played, TEXT("warning_played_on_contact"),
	      FString::Printf(TEXT("seconds=%.1f"), GetSecondsInStep()));
	Check(ContactWarning->GetNumWatchedTanks() == 0, TEXT("all_tanks_released"),
	      FString::Printf(TEXT("watched=%d"), ContactWarning->GetNumWatchedTanks()));

	// The second SU-85 was released: a player hit on it must not reach the subsystem any more.
	FDamageEvent PlayerDamage;
	if (M_SecondSu85.IsValid() && M_PlayerAttacker.IsValid())
	{
		M_SecondSu85->TakeDamage(DugInContactTestPrivate::TestDamage, PlayerDamage, nullptr, M_PlayerAttacker.Get());
	}
	EnterStep(EDugInContactTestStep::CheckingRelease);
}

void UDugInContactWarningTestSubsystem::TickCheckingRelease()
{
	if (GetSecondsInStep() < DugInContactTestPrivate::ReleaseCheckSeconds)
	{
		return;
	}
	const UDugInContactWarningSubsystem* const ContactWarning = UDugInContactWarningSubsystem::Get(GetWorld());
	const bool bStillPlayedOnce = IsValid(ContactWarning)
		&& ContactWarning->GetLastResult() == EDugInContactWarningResult::Played;
	Check(bStillPlayedOnce, TEXT("released_tank_no_longer_reports"),
	      FString::Printf(TEXT("last_result=%d"),
	                      IsValid(ContactWarning) ? static_cast<int32>(ContactWarning->GetLastResult()) : -1));
	Finish(TEXT("done"));
}

#else

bool UDugInContactWarningTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UDugInContactWarningTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
}

void UDugInContactWarningTestSubsystem::Deinitialize()
{
	Super::Deinitialize();
}

void UDugInContactWarningTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UDugInContactWarningTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDugInContactWarningTestSubsystem, STATGROUP_Tickables);
}

#endif
