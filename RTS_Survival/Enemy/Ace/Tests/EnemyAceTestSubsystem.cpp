// Copyright (C) Bas Blokzijl - All rights reserved.

#include "EnemyAceTestSubsystem.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EnemyAceTestSetupSubsystem.h"
#include "GameFramework/Pawn.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Enemy/Ace/EnemyAceComponent.h"
#include "RTS_Survival/Enemy/Ace/EnemyAceEncounter.h"
#include "RTS_Survival/Enemy/Ace/W_EnemyAcePlate.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/Tests/GrenadeTestHelpers.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSEnemyAceTest, Log, All);

namespace EnemyAceTestPrivate
{
	const TCHAR* const Switch = TEXT("EnemyAceValidate");
	const TCHAR* const VictimPath = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/"
		"PantherG/Ger_Vehicle_PantherG.Ger_Vehicle_PantherG_C");
	const TCHAR* const ResultsFolder = TEXT("EnemyAceTest");

	constexpr double StartDelaySeconds = 8.0;
	constexpr double MaxAceSpawnSeconds = 40.0;
	constexpr double SettleSeconds = 3.0;
	constexpr double MaxKillSeconds = 60.0;
	// A new tank gives vision four seconds after it spawned.
	constexpr double LookAtRingSeconds = 7.0;
	constexpr double MaxBreakOffSeconds = 3.0;
	constexpr double CheckOrdersAfterSeconds = 1.0;
	constexpr double MaxEscapeSeconds = 60.0;
	constexpr double SecondRunSeconds = 6.0;
	constexpr double CheckAfterEndSeconds = 2.0;
	constexpr double PlayerTrySettleSeconds = 8.0;
	constexpr double MaxPlayerFightSeconds = 120.0;
	constexpr int32 PlayerForceSize = 4;

	// Short run, so the whole test takes about a minute.
	constexpr float RunDistance = 5000.f;
	constexpr float VictimDistance = 3000.f;
	constexpr float VictimHealth = 1.f;
	constexpr float AboveBreakOffRatio = 0.5f;
	constexpr float BreakOffRatio = 0.3f;
	// Below the 20% at which vehicles under direct control retreat to a base.
	constexpr float BelowBaseRetreatRatio = 0.1f;
	constexpr float KillDamage = 1000000.f;
	constexpr float MinDrivenDistance = 300.f;
	constexpr float MaxRingDistanceToMuzzle = 200.f;
	constexpr int32 FirstMeetingEscorts = 2;

	const FVector ObserverOffset(0.f, 2200.f, 0.f);
	// Extra rings on the pictures, to judge how several kills read.
	constexpr int32 RingsForPicture = 4;
	constexpr float CloseUpDistance = 450.f;
	constexpr float CloseUpHeight = 220.f;
	constexpr float CloseUpFieldOfView = 60.f;
}

bool UEnemyAceTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* const OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), EnemyAceTestPrivate::Switch);
#else
	return false;
#endif
}

TStatId UEnemyAceTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UEnemyAceTestSubsystem, STATGROUP_Tickables);
}

void UEnemyAceTestSubsystem::Tick(const float DeltaTime)
{
#if RTS_WITH_MAP_TESTS
	UWorld* const World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay() || M_Step == EStep::Finished)
	{
		return;
	}
	if (M_Step == EStep::WaitingForStart)
	{
		TickWaitingForStart();
		return;
	}
	FGrenadeTestHelpers::KeepGameRunning(*World, M_PlayerController.Get());
	KeepObserverHarmless();
	FollowAceWithCameras();
	TickSteps();
#endif
}

void UEnemyAceTestSubsystem::EnterStep(const EStep NextStep)
{
	M_Step = NextStep;
	M_StepStartSeconds = GetWorld()->GetTimeSeconds();
}

double UEnemyAceTestSubsystem::GetSecondsInStep() const
{
	return GetWorld()->GetTimeSeconds() - M_StepStartSeconds;
}

void UEnemyAceTestSubsystem::TickSteps()
{
	switch (M_Step)
	{
	case EStep::WaitingForFirstAce:
		TickWaitingForFirstAce();
		break;
	case EStep::WaitingForKill:
		TickWaitingForKill();
		break;
	case EStep::LookingAtRing:
		TickLookingAtRing();
		break;
	case EStep::WaitingForBreakOff:
		TickWaitingForBreakOff();
		break;
	case EStep::WaitingForEscape:
		TickWaitingForEscape();
		break;
	case EStep::CheckingAfterEscape:
		TickCheckingAfterEscape();
		break;
	case EStep::WaitingForSecondAce:
		TickWaitingForSecondAce();
		break;
	case EStep::SecondRun:
		TickSecondRun();
		break;
	case EStep::CheckingAfterKill:
		TickCheckingAfterKill();
		break;
	case EStep::PlayerTry:
		TickPlayerTry();
		break;
	case EStep::PlayerFight:
		TickPlayerFight();
		break;
	default:
		break;
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// First meeting: a kill ring and the escape
// ---------------------------------------------------------------------------------------------------------------------

void UEnemyAceTestSubsystem::TickWaitingForStart()
{
#if RTS_WITH_MAP_TESTS
	if (GetWorld()->GetRealTimeSeconds() < EnemyAceTestPrivate::StartDelaySeconds
		|| not FGrenadeTestHelpers::TryStartGame(*GetWorld(), M_PlayerController))
	{
		return;
	}
	if (not StartMeeting(EnemyAceTestPrivate::RunDistance))
	{
		Finish();
		return;
	}
	EnterStep(EStep::WaitingForFirstAce);
#endif
}

bool UEnemyAceTestSubsystem::StartMeeting(const float RunDistance)
{
	UEnemyAceTestSetupSubsystem* const Setup = GetSetup();
	constexpr bool bSpawnPlayerTanks = false;
	AEnemyAceEncounter* const Encounter = IsValid(Setup) ? Setup->StartTry(RunDistance, bSpawnPlayerTanks) : nullptr;
	Check(IsValid(Encounter), TEXT("meeting_started"), TEXT(""));
	if (not IsValid(Encounter))
	{
		return false;
	}
	Encounter->OnAceEscaped.AddDynamic(this, &UEnemyAceTestSubsystem::OnAceEscaped);
	Encounter->OnAceKilled.AddDynamic(this, &UEnemyAceTestSubsystem::OnAceKilled);
	M_Encounter = Encounter;
	return true;
}

void UEnemyAceTestSubsystem::TickWaitingForFirstAce()
{
	using namespace EnemyAceTestPrivate;
	KeepEscortSilent();
	const ATankMaster* const Ace = GetAceTank();
	const bool bAllSpawned = IsValid(Ace) && M_Encounter->GetEscorts().Num() == FirstMeetingEscorts;
	if (not bAllSpawned && GetSecondsInStep() < MaxAceSpawnSeconds)
	{
		return;
	}
	if (bAllSpawned && GetSecondsInStep() < SettleSeconds)
	{
		return;
	}
	Check(bAllSpawned, TEXT("ace_and_escort_spawned"), FString::Printf(TEXT("ace=%s"), *GetNameSafe(Ace)));
	if (not bAllSpawned)
	{
		Finish();
		return;
	}
	Check(Ace->IsHidden() && not IsValid(M_Encounter->GetPlate()), TEXT("no_name_plate_before_she_is_seen"),
	      FString::Printf(TEXT("hidden=%d"), Ace->IsHidden()));
	const FVector ToPlayer = (GetSetup()->GetLayout().PlayerLocation - Ace->GetActorLocation()).GetSafeNormal2D();
	M_Victim = GetSetup()->SpawnPlayerTank(VictimPath, Ace->GetActorLocation() + ToPlayer * VictimDistance,
	                                       (-ToPlayer).Rotation().Yaw);
	Check(M_Victim.IsValid(), TEXT("player_tank_spawned"), TEXT(""));
	EnterStep(EStep::WaitingForKill);
}

void UEnemyAceTestSubsystem::TickWaitingForKill()
{
	using namespace EnemyAceTestPrivate;
	KeepEscortSilent();
	const UEnemyAceComponent* const Ace = M_Encounter.IsValid() ? M_Encounter->GetAceComponent() : nullptr;
	if (not IsValid(Ace))
	{
		Check(false, TEXT("ace_alive_until_kill"), TEXT(""));
		Finish();
		return;
	}
	if (Ace->GetKillCount() == 0 && GetSecondsInStep() < MaxKillSeconds)
	{
		// One hit is enough, but it has to come from her own gun.
		if (RTSFunctionLibrary::RTSIsValid(M_Victim.Get()) && IsValid(M_Victim->GetHealthComponent()))
		{
			M_Victim->SetTurretsDisabled();
			M_Victim->GetHealthComponent()->SetCurrentHealth(VictimHealth);
		}
		return;
	}
	CheckKillRing();
	SetAceHealthRatio(AboveBreakOffRatio);
	SpawnObserver();
	StartBarrelCloseUp();
	EnterStep(EStep::LookingAtRing);
}

void UEnemyAceTestSubsystem::CheckKillRing()
{
	const UEnemyAceComponent* const Ace = M_Encounter->GetAceComponent();
	Check(Ace->GetKillCount() == 1, TEXT("kill_counted_once"),
	      FString::Printf(TEXT("kills=%d seconds=%.1f"), Ace->GetKillCount(), GetSecondsInStep()));
	const bool bHasRing = Ace->GetKillRings().Num() == 1 && IsValid(Ace->GetKillRings()[0]);
	Check(bHasRing, TEXT("one_kill_ring"), FString::Printf(TEXT("rings=%d"), Ace->GetKillRings().Num()));
	if (not bHasRing)
	{
		return;
	}
	const UStaticMeshComponent* const Ring = Ace->GetKillRings()[0];
	const USceneComponent* const Gun = Ring->GetAttachParent();
	const FTransform Muzzle = IsValid(Gun) ? Gun->GetSocketTransform(Ring->GetAttachSocketName()) : FTransform::Identity;
	const double DistanceToMuzzle = FVector::Dist(Muzzle.GetLocation(), Ring->GetComponentLocation());
	Check(DistanceToMuzzle < EnemyAceTestPrivate::MaxRingDistanceToMuzzle, TEXT("ring_on_barrel"),
	      FString::Printf(TEXT("socket=%s behind_muzzle=%.0f ring_axis=%s muzzle_x=%s"),
	                      *Ring->GetAttachSocketName().ToString(), DistanceToMuzzle,
	                      *Ring->GetUpVector().ToCompactString(),
	                      *Muzzle.GetUnitAxis(EAxis::X).ToCompactString()));
}

void UEnemyAceTestSubsystem::TickLookingAtRing()
{
	KeepEscortSilent();
	if (GetSecondsInStep() < EnemyAceTestPrivate::LookAtRingSeconds)
	{
		return;
	}
	Check(M_Encounter->GetAceState() == EEnemyAceState::Fighting, TEXT("fights_on_at_half_health"), TEXT(""));
	Check(IsValid(M_Encounter->GetPlate()), TEXT("name_plate_shown"), TEXT(""));
	Check(IsValid(GetAceTank()) && not GetAceTank()->IsHidden(), TEXT("visible_next_to_player_tank"), TEXT(""));
	SaveBarrelCloseUp();
	TakePicture(TEXT("1_ring_and_plate"));
	M_RunStart = GetAceTank()->GetActorLocation();
	EnterStep(EStep::WaitingForBreakOff);
}

void UEnemyAceTestSubsystem::TickWaitingForBreakOff()
{
	using namespace EnemyAceTestPrivate;
	// Hurt one tick after the picture was requested, so it still shows her fighting.
	if (M_Encounter->GetAceState() == EEnemyAceState::Fighting && GetSecondsInStep() < MaxBreakOffSeconds)
	{
		SetAceHealthRatio(BreakOffRatio);
		return;
	}
	if (GetSecondsInStep() < CheckOrdersAfterSeconds)
	{
		return;
	}
	Check(M_Encounter->GetAceState() == EEnemyAceState::Escaping, TEXT("breaks_off_when_hurt"), TEXT(""));
	Check(IsValid(M_Encounter->GetPlate()) && M_Encounter->GetPlate()->GetIsShowingRadioLine(),
	      TEXT("radio_line_shown"), TEXT(""));
	CheckRearguardOrders();
	SetAceHealthRatio(BelowBaseRetreatRatio);
	TakePicture(TEXT("2_break_off"));
	EnterStep(EStep::WaitingForEscape);
}

void UEnemyAceTestSubsystem::CheckRearguardOrders()
{
	int32 Blocking = 0;
	for (const TWeakObjectPtr<AActor>& Escort : M_Encounter->GetEscorts())
	{
		ICommands* const Commands = Cast<ICommands>(Escort.Get());
		Blocking += Commands != nullptr && not Commands->GetIsUnitIdle() ? 1 : 0;
	}
	Check(Blocking == EnemyAceTestPrivate::FirstMeetingEscorts, TEXT("escort_moves_to_block"),
	      FString::Printf(TEXT("escorts_with_orders=%d"), Blocking));
}

void UEnemyAceTestSubsystem::TickWaitingForEscape()
{
	using namespace EnemyAceTestPrivate;
	ATankMaster* const Ace = GetAceTank();
	if (RTSFunctionLibrary::RTSIsValid(Ace) && GetSecondsInStep() < MaxEscapeSeconds)
	{
		if (GetIsUnderDirectControl(Ace))
		{
			Check(false, TEXT("stays_out_of_base_retreat"), TEXT("registered for direct control while escaping"));
			Finish();
		}
		return;
	}
	Check(true, TEXT("stays_out_of_base_retreat"), TEXT(""));
	Check(M_Encounter->GetAceState() == EEnemyAceState::Escaped, TEXT("reaches_exit"),
	      FString::Printf(TEXT("seconds=%.1f straight_line=%.0f m state=%s"), GetSecondsInStep(),
	                      FVector::Dist2D(M_RunStart, M_Encounter->GetExitLocation()) / 100.f,
	                      *UEnum::GetValueAsString(M_Encounter->GetAceState())));
	EnterStep(EStep::CheckingAfterEscape);
}

void UEnemyAceTestSubsystem::TickCheckingAfterEscape()
{
	if (GetSecondsInStep() < EnemyAceTestPrivate::CheckAfterEndSeconds)
	{
		return;
	}
	Check(M_EscapedEvents == 1 && M_KilledEvents == 0, TEXT("escape_reported_once"),
	      FString::Printf(TEXT("escaped=%d killed=%d"), M_EscapedEvents, M_KilledEvents));
	Check(not IsValid(GetAceTank()), TEXT("left_the_map"), TEXT(""));
	if (not StartMeeting(EnemyAceTestPrivate::RunDistance))
	{
		Finish();
		return;
	}
	EnterStep(EStep::WaitingForSecondAce);
}

// ---------------------------------------------------------------------------------------------------------------------
// Second meeting: destroyed on the way
// ---------------------------------------------------------------------------------------------------------------------

void UEnemyAceTestSubsystem::TickWaitingForSecondAce()
{
	using namespace EnemyAceTestPrivate;
	const ATankMaster* const Ace = GetAceTank();
	if (not IsValid(Ace) && GetSecondsInStep() < MaxAceSpawnSeconds)
	{
		return;
	}
	if (GetSecondsInStep() < SettleSeconds)
	{
		return;
	}
	Check(IsValid(Ace), TEXT("second_ace_spawned"), TEXT(""));
	if (not IsValid(Ace))
	{
		Finish();
		return;
	}
	M_RunStart = Ace->GetActorLocation();
	SetAceHealthRatio(BreakOffRatio);
	EnterStep(EStep::SecondRun);
}

void UEnemyAceTestSubsystem::TickSecondRun()
{
	using namespace EnemyAceTestPrivate;
	if (GetSecondsInStep() < SecondRunSeconds)
	{
		return;
	}
	ATankMaster* const Ace = GetAceTank();
	if (not RTSFunctionLibrary::RTSIsValid(Ace))
	{
		Check(false, TEXT("alive_during_second_run"), TEXT(""));
		Finish();
		return;
	}
	const double Driven = FVector::Dist2D(M_RunStart, Ace->GetActorLocation());
	Check(M_Encounter->GetAceState() == EEnemyAceState::Escaping && Driven > MinDrivenDistance,
	      TEXT("drives_for_exit"), FString::Printf(TEXT("driven=%.0f cm in %.1f s"), Driven, GetSecondsInStep()));
	const FDamageEvent Damage;
	Ace->TakeDamage(KillDamage, Damage, nullptr, nullptr);
	EnterStep(EStep::CheckingAfterKill);
}

void UEnemyAceTestSubsystem::TickCheckingAfterKill()
{
	if (GetSecondsInStep() < EnemyAceTestPrivate::CheckAfterEndSeconds)
	{
		return;
	}
	Check(M_EscapedEvents == 1 && M_KilledEvents == 1, TEXT("killed_while_escaping_reported_once"),
	      FString::Printf(TEXT("escaped=%d killed=%d"), M_EscapedEvents, M_KilledEvents));
	Check(M_Encounter->GetAceState() == EEnemyAceState::Killed, TEXT("stays_killed"), TEXT(""));
	StartPlayerTry();
}

// ---------------------------------------------------------------------------------------------------------------------
// The console command, with the player's tanks
// ---------------------------------------------------------------------------------------------------------------------

void UEnemyAceTestSubsystem::StartPlayerTry()
{
	UEnemyAceTestSetupSubsystem* const Setup = GetSetup();
	if (not IsValid(Setup) || not IsValid(GEngine))
	{
		Finish();
		return;
	}
	LookAt(Setup->GetLayout().PlayerLocation);
	GEngine->Exec(GetWorld(), TEXT("RTS.EnemyAce.StartTest"));
	M_Encounter = Setup->GetEncounter();
	EnterStep(EStep::PlayerTry);
}

void UEnemyAceTestSubsystem::TickPlayerTry()
{
	using namespace EnemyAceTestPrivate;
	LookAt(GetSetup()->GetLayout().PlayerLocation);
	if (GetSecondsInStep() < PlayerTrySettleSeconds)
	{
		return;
	}
	const bool bIsReady = IsValid(GetAceTank()) && GetLivingPlayerTanks() == PlayerForceSize;
	Check(bIsReady, TEXT("console_command_starts_fight"),
	      FString::Printf(TEXT("ace=%s player_tanks=%d"), *GetNameSafe(GetAceTank()), GetLivingPlayerTanks()));
	TakePicture(TEXT("3_player_start"));
	if (not bIsReady)
	{
		Finish();
		return;
	}
	const FVector AceLocation = GetAceTank()->GetActorLocation();
	int32 TanksWithOrder = 0;
	for (const TWeakObjectPtr<ATankMaster>& Tank : GetSetup()->GetPlayerTanks())
	{
		constexpr bool bReplaceOrders = true;
		const ECommandQueueError Error = Tank->AttackMoveToLocation(
			AceLocation, bReplaceOrders, (AceLocation - Tank->GetActorLocation()).Rotation());
		TanksWithOrder += Error == ECommandQueueError::NoError ? 1 : 0;
	}
	Check(TanksWithOrder == PlayerForceSize, TEXT("player_tanks_take_orders"),
	      FString::Printf(TEXT("tanks=%d"), TanksWithOrder));
	EnterStep(EStep::PlayerFight);
}

void UEnemyAceTestSubsystem::TickPlayerFight()
{
	const EEnemyAceState State = M_Encounter.IsValid() ? M_Encounter->GetAceState() : EEnemyAceState::Killed;
	const bool bIsOver = State == EEnemyAceState::Escaped || State == EEnemyAceState::Killed
		|| GetLivingPlayerTanks() == 0;
	if (not bIsOver && GetSecondsInStep() < EnemyAceTestPrivate::MaxPlayerFightSeconds)
	{
		return;
	}
	// How it ends is for the owner to judge; an attack move without any micro only has to lead to a fight.
	const UHealthComponent* const Health = IsValid(GetAceTank()) ? GetAceTank()->GetHealthComponent() : nullptr;
	const float AceHealth = IsValid(Health) ? Health->GetHealthPercentage() : 0.f;
	Check(bIsOver || AceHealth < 1.f || GetLivingPlayerTanks() < EnemyAceTestPrivate::PlayerForceSize,
	      TEXT("attack_move_leads_to_fight"),
	      FString::Printf(TEXT("seconds=%.0f state=%s ace_health=%.2f player_tanks_left=%d"), GetSecondsInStep(),
	                      *UEnum::GetValueAsString(State), AceHealth, GetLivingPlayerTanks()));
	Finish();
}

int32 UEnemyAceTestSubsystem::GetLivingPlayerTanks() const
{
	int32 LivingTanks = 0;
	for (const TWeakObjectPtr<ATankMaster>& Tank : GetSetup()->GetPlayerTanks())
	{
		LivingTanks += RTSFunctionLibrary::RTSIsValid(Tank.Get()) ? 1 : 0;
	}
	return LivingTanks;
}

void UEnemyAceTestSubsystem::OnAceEscaped(AEnemyAceEncounter* Encounter)
{
	++M_EscapedEvents;
}

void UEnemyAceTestSubsystem::OnAceKilled(AEnemyAceEncounter* Encounter)
{
	++M_KilledEvents;
}

// ---------------------------------------------------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------------------------------------------------

UEnemyAceTestSetupSubsystem* UEnemyAceTestSubsystem::GetSetup() const
{
	return UWorld::GetSubsystem<UEnemyAceTestSetupSubsystem>(GetWorld());
}

ATankMaster* UEnemyAceTestSubsystem::GetAceTank() const
{
	return M_Encounter.IsValid() ? M_Encounter->GetAceTank() : nullptr;
}

void UEnemyAceTestSubsystem::SetAceHealthRatio(const float HealthRatio) const
{
	const ATankMaster* const Ace = GetAceTank();
	UHealthComponent* const Health = IsValid(Ace) ? Ace->GetHealthComponent() : nullptr;
	if (not IsValid(Health))
	{
		return;
	}
	Health->SetCurrentHealth(Health->GetMaxHealth() * HealthRatio);
}

bool UEnemyAceTestSubsystem::GetIsUnderDirectControl(const AActor* Unit) const
{
	const AEnemyController* const EnemyController = FRTS_Statics::GetEnemyController(this);
	const UEnemyDirectControlComponent* const DirectControl =
		IsValid(EnemyController) ? EnemyController->GetEnemyDirectControlComponent() : nullptr;
	return IsValid(DirectControl) && DirectControl->GetRegisteredDirectControlUnits().Contains(Unit);
}

void UEnemyAceTestSubsystem::KeepEscortSilent() const
{
	if (not M_Encounter.IsValid())
	{
		return;
	}
	// Idle tanks turn their guns on again, so this is repeated every tick.
	for (const TWeakObjectPtr<AActor>& Escort : M_Encounter->GetEscorts())
	{
		if (ATankMaster* const EscortTank = Cast<ATankMaster>(Escort.Get()))
		{
			EscortTank->SetTurretsDisabled();
		}
	}
}

void UEnemyAceTestSubsystem::SpawnObserver()
{
	using namespace EnemyAceTestPrivate;
	const ATankMaster* const Ace = GetAceTank();
	if (not IsValid(Ace) || not FApp::CanEverRender())
	{
		return;
	}
	M_Observer = GetSetup()->SpawnPlayerTank(
		VictimPath, Ace->GetActorTransform().TransformPosition(ObserverOffset), Ace->GetActorRotation().Yaw);
}

void UEnemyAceTestSubsystem::KeepObserverHarmless() const
{
	if (not RTSFunctionLibrary::RTSIsValid(M_Observer.Get()) || not IsValid(M_Observer->GetHealthComponent()))
	{
		return;
	}
	M_Observer->SetTurretsDisabled();
	M_Observer->GetHealthComponent()->SetCurrentHealth(M_Observer->GetHealthComponent()->GetMaxHealth());
}

void UEnemyAceTestSubsystem::StartBarrelCloseUp()
{
#if RTS_WITH_MAP_TESTS
	using namespace EnemyAceTestPrivate;
	UEnemyAceComponent* const Ace = M_Encounter->GetAceComponent();
	if (Ace->GetKillRings().IsEmpty() || not FApp::CanEverRender())
	{
		return;
	}
	Ace->MapTest_AddRings(RingsForPicture);
	ASceneCapture2D* Camera = nullptr;
	UTextureRenderTarget2D* CloseUp = nullptr;
	if (not FGrenadeTestHelpers::CreateCaptureCamera(*GetWorld(), CloseUpFieldOfView, Camera, CloseUp))
	{
		return;
	}
	M_CloseUp = CloseUp;
	M_CloseUpCamera = Camera;
#endif
}

void UEnemyAceTestSubsystem::FollowAceWithCameras() const
{
	using namespace EnemyAceTestPrivate;
	const ATankMaster* const Ace = GetAceTank();
	if (not IsValid(Ace) || not M_CloseUpCamera.IsValid())
	{
		return;
	}
	// Every frame: the edge scroll moves the game camera when the cursor rests on a screen edge.
	LookAt(Ace->GetActorLocation());

	const UEnemyAceComponent* const AceComponent = M_Encounter->GetAceComponent();
	if (not IsValid(AceComponent) || AceComponent->GetKillRings().IsEmpty()
		|| not IsValid(AceComponent->GetKillRings().Last()))
	{
		return;
	}
	const UStaticMeshComponent* const Ring = AceComponent->GetKillRings().Last();
	const FVector RingLocation = Ring->GetComponentLocation();
	const FVector Sideways = FVector::CrossProduct(Ring->GetUpVector(), FVector::UpVector).GetSafeNormal();
	const FVector CameraLocation = RingLocation + Sideways * CloseUpDistance + FVector::UpVector * CloseUpHeight;
	M_CloseUpCamera->SetActorLocationAndRotation(CameraLocation, (RingLocation - CameraLocation).Rotation());
}

void UEnemyAceTestSubsystem::SaveBarrelCloseUp() const
{
#if RTS_WITH_MAP_TESTS
	if (IsValid(M_CloseUp))
	{
		FGrenadeTestHelpers::SaveCapture(*GetWorld(), *M_CloseUp,
		                                 FPaths::ProjectSavedDir() / EnemyAceTestPrivate::ResultsFolder,
		                                 TEXT("0_barrel_close_up.png"));
	}
#endif
}

void UEnemyAceTestSubsystem::LookAt(const FVector& Location) const
{
	APawn* const CameraPawn = M_PlayerController.IsValid() ? M_PlayerController->GetPawn() : nullptr;
	if (IsValid(CameraPawn))
	{
		CameraPawn->SetActorLocation(FVector(Location.X, Location.Y, CameraPawn->GetActorLocation().Z));
	}
}

void UEnemyAceTestSubsystem::TakePicture(const FString& Name) const
{
	if (not FApp::CanEverRender())
	{
		return;
	}
	constexpr bool bShowUi = true;
	constexpr bool bAddFilenameSuffix = false;
	FScreenshotRequest::RequestScreenshot(
		FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / EnemyAceTestPrivate::ResultsFolder / Name + TEXT(".png")),
		bShowUi, bAddFilenameSuffix);
}

void UEnemyAceTestSubsystem::Check(const bool bCondition, const FString& Name, const FString& Detail)
{
	M_Lines.Add(FString::Printf(TEXT("%s %s %s"), bCondition ? TEXT("PASS") : TEXT("FAIL"), *Name, *Detail));
	UE_LOG(LogRTSEnemyAceTest, Display, TEXT("RTS_ACE_TEST %s"), *M_Lines.Last());
	M_Failed += bCondition ? 0 : 1;
}

void UEnemyAceTestSubsystem::Finish()
{
	if (M_Step == EStep::Finished)
	{
		return;
	}
	M_Step = EStep::Finished;
	M_Lines.Add(FString::Printf(TEXT("SUMMARY %s failed=%d"), M_Failed == 0 ? TEXT("PASS") : TEXT("FAIL"), M_Failed));
	UE_LOG(LogRTSEnemyAceTest, Display, TEXT("RTS_ACE_TEST %s"), *M_Lines.Last());
	FFileHelper::SaveStringToFile(
		FString::Join(M_Lines, TEXT("\n")),
		*(FPaths::ProjectSavedDir() / EnemyAceTestPrivate::ResultsFolder / TEXT("results.txt")));
	if (APlayerController* const Controller = GetWorld()->GetFirstPlayerController())
	{
		Controller->ConsoleCommand(TEXT("quit"));
	}
}
