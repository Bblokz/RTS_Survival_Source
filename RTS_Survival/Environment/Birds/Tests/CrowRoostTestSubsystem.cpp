// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CrowRoostTestSubsystem.h"

#if RTS_WITH_MAP_TESTS

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/DamageType.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Environment/Birds/CrowRoost.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/GameUI/GameDifficultyPicker/W_GameDifficultyPicker.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSCrowRoostTest, Log, All);

namespace CrowRoostTestPrivate
{
	const TCHAR* const TestSwitch = TEXT("CrowRoostTest");
	const TCHAR* const LocationSwitch = TEXT("CrowRoostTestAt=");
	const TCHAR* const TankClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/"
			"Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C");
	const FName DifficultyButtonName(TEXT("M_NormalDifficultyButton"));
	// The flat field the vehicle crush test uses on RTS_ToCopySmall; only used when the map has no roost.
	const FVector DefaultRoostLocation(16796.f, -15808.f, 0.f);

	constexpr double HudBuildSeconds = 5.0;
	constexpr float SettleSeconds = 2.f;
	constexpr float ScatterTimeoutSeconds = 20.f;
	// Inside the default 900 cm trigger radius and clear of the crows on the ground.
	constexpr float UnitOffsetCm = 550.f;
	constexpr float SpawnLiftCm = 150.f;
	constexpr float ShotHalfLengthCm = 200.f;
	constexpr float ShotDamage = 10.f;
	// How long the vehicle may fire at crows before the kills are counted.
	constexpr float RealFireWatchSeconds = 30.f;
	// A crow that died or flew out of sight ends the attack order: the vehicle gets a new crow this often.
	constexpr float RealFireReorderSeconds = 3.f;
}

bool UCrowRoostTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() &&
		FParse::Param(FCommandLine::Get(), CrowRoostTestPrivate::TestSwitch);
}

TStatId UCrowRoostTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UCrowRoostTestSubsystem, STATGROUP_Tickables);
}

void UCrowRoostTestSubsystem::Tick(const float DeltaTime)
{
	using namespace CrowRoostTestPrivate;
	UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay() || M_Step == ECrowRoostTestStep::Done)
	{
		return;
	}
	const double RealSeconds = FPlatformTime::Seconds();
	if (M_StartRealSeconds < 0.0)
	{
		M_StartRealSeconds = RealSeconds;
	}
	if (M_Step != ECrowRoostTestStep::StartGame)
	{
		KeepGameRunning();
	}
	switch (M_Step)
	{
	case ECrowRoostTestStep::StartGame:
		if (RealSeconds - M_StartRealSeconds >= HudBuildSeconds && TryStartGame())
		{
			KeepGameRunning();
			FindOrSpawnRoost();
		}
		return;
	case ECrowRoostTestStep::WaitPerched:
		if (GetGameSeconds() - M_StepStartSeconds >= SettleSeconds && GetIsWorldSoundGapClear())
		{
			PlaceUnitNextToRoost();
		}
		return;
	case ECrowRoostTestStep::WaitScatter:
		TickWaitScatter();
		return;
	case ECrowRoostTestStep::WatchRealFire:
		TickWatchRealFire();
		return;
	case ECrowRoostTestStep::Done:
		return;
	}
}

bool UCrowRoostTestSubsystem::TryStartGame() const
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

void UCrowRoostTestSubsystem::KeepGameRunning() const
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
			Picker->WidgetTree->FindWidget(CrowRoostTestPrivate::DifficultyButtonName)))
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

void UCrowRoostTestSubsystem::FindOrSpawnRoost()
{
	using namespace CrowRoostTestPrivate;
	FVector WantedLocation = DefaultRoostLocation;
	FString At, X, Y;
	const bool bLocationGiven = FParse::Value(FCommandLine::Get(), LocationSwitch, At, false) &&
		At.Split(TEXT(","), &X, &Y);
	if (bLocationGiven)
	{
		WantedLocation = FVector(FCString::Atof(*X), FCString::Atof(*Y), 0.f);
	}
	int32 RoostsOnMap = 0;
	float BestDistanceSquared = TNumericLimits<float>::Max();
	for (TActorIterator<ACrowRoost> RoostIt(GetWorld()); RoostIt; ++RoostIt)
	{
		++RoostsOnMap;
		// With a location given the nearest roost is tested (one in open ground: the vehicle is put next to it),
		// otherwise the first.
		const float DistanceSquared = FVector::DistSquared2D(RoostIt->GetActorLocation(), WantedLocation);
		if (not M_Roost.IsValid() || (bLocationGiven && DistanceSquared < BestDistanceSquared))
		{
			M_Roost = *RoostIt;
			BestDistanceSquared = DistanceSquared;
		}
		UE_LOG(LogRTSCrowRoostTest, Display, TEXT("RTS_CROW_ROOST roost %s at=%s living=%d perched=%d"),
		       *RoostIt->GetName(), *RoostIt->GetActorLocation().ToCompactString(), RoostIt->GetLivingCrowCount(),
		       RoostIt->GetPerchedCrowCount());
	}
	bM_RoostFromMap = M_Roost.IsValid();
	if (not M_Roost.IsValid())
	{
		M_Roost = GetWorld()->SpawnActor<ACrowRoost>(ACrowRoost::StaticClass(), FTransform(WantedLocation));
	}
	UE_LOG(LogRTSCrowRoostTest, Display, TEXT("RTS_CROW_ROOST roosts_on_map=%d spawned_own=%d testing=%s at=%s"),
	       RoostsOnMap, RoostsOnMap == 0 ? 1 : 0, *GetNameSafe(M_Roost.Get()),
	       M_Roost.IsValid() ? *M_Roost->GetActorLocation().ToCompactString() : TEXT("-"));
	if (not M_Roost.IsValid())
	{
		Check(false, TEXT("roost_available"), TEXT("none on the map and spawning one failed"));
		Finish(TEXT("no_roost"));
		return;
	}
	M_Step = ECrowRoostTestStep::WaitPerched;
	M_StepStartSeconds = GetGameSeconds();
}

void UCrowRoostTestSubsystem::PlaceUnitNextToRoost()
{
	using namespace CrowRoostTestPrivate;
	ACrowRoost* const Roost = M_Roost.Get();
	if (not IsValid(Roost))
	{
		Finish(TEXT("roost_lost"));
		return;
	}
	const int32 Living = Roost->GetLivingCrowCount();
	const int32 Perched = Roost->GetPerchedCrowCount();
	Check(Living > 0 && Perched == Living, TEXT("all_crows_perched_before_units_come"),
	      FString::Printf(TEXT("living=%d perched=%d"), Living, Perched));
	if (bM_RoostFromMap)
	{
		int32 ValidSounds = 0;
		for (const TObjectPtr<USoundBase>& Sound : Roost->GetSounds().ScatterSounds)
		{
			ValidSounds += IsValid(Sound) ? 1 : 0;
		}
		Check(ValidSounds > 0 && Roost->GetSounds().Attenuation != nullptr, TEXT("roost_has_scatter_sounds"),
		      FString::Printf(TEXT("sounds=%d attenuation=%s"), ValidSounds,
		                      *GetNameSafe(Roost->GetSounds().Attenuation)));
	}

	// A sitting crow marks the height of the ground (or prop) at the roost.
	FVector CrowLocation = Roost->GetActorLocation();
	Roost->GetLivingCrowBodyLocation(0, CrowLocation);
	FVector UnitLocation = Roost->GetActorLocation() + FVector(UnitOffsetCm, 0.f, 0.f);
	UnitLocation.Z = CrowLocation.Z + SpawnLiftCm;
	UClass* const TankClass = LoadClass<AActor>(nullptr, TankClassPath);
	AActor* const Tank = IsValid(TankClass)
		                     ? FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			                     *GetWorld(), TankClass, FTransform(UnitLocation), RTSPlayers::HumanPlayer)
		                     : nullptr;
	M_Unit = Tank;
	Check(IsValid(Tank), TEXT("unit_spawned_next_to_roost"), UnitLocation.ToCompactString());
	if (not IsValid(Tank))
	{
		Finish(TEXT("no_unit"));
		return;
	}
	M_Step = ECrowRoostTestStep::WaitScatter;
	M_StepStartSeconds = GetGameSeconds();
}

void UCrowRoostTestSubsystem::TickWaitScatter()
{
	const ACrowRoost* const Roost = M_Roost.Get();
	if (not IsValid(Roost))
	{
		Finish(TEXT("roost_lost"));
		return;
	}
	const int32 Living = Roost->GetLivingCrowCount();
	for (int32 CrowIndex = 0; CrowIndex < Living; ++CrowIndex)
	{
		// Nothing died yet, so the living crows are 0..Living-1.
		if (Roost->GetIsCrowFlying(CrowIndex))
		{
			Check(true, TEXT("crows_scattered_from_unit"),
			      FString::Printf(TEXT("after_s=%.2f airborne=%d perched=%d"), GetGameSeconds() - M_StepStartSeconds,
			                      Roost->GetAirborneCrowCount(), Roost->GetPerchedCrowCount()));
			CheckScatterSounds();
			ShootFlyingCrow(CrowIndex);
			return;
		}
	}
	if (GetGameSeconds() - M_StepStartSeconds > CrowRoostTestPrivate::ScatterTimeoutSeconds)
	{
		Check(false, TEXT("crows_scattered_from_unit"), TEXT("timeout"));
		Finish(TEXT("no_scatter"));
	}
}

void UCrowRoostTestSubsystem::CheckScatterSounds()
{
	ACrowRoost* const Roost = M_Roost.Get();
	if (not IsValid(Roost) || not bM_RoostFromMap)
	{
		return;
	}
	const int32 PlayCount = Roost->GetScatterSoundPlayCount();
	Check(PlayCount == 1, TEXT("one_caw_on_scatter"), FString::Printf(TEXT("plays=%d"), PlayCount));
	if (PlayCount > 0)
	{
		M_FirstSoundSeconds = GetGameSeconds();
	}
	// Any other roost of the map: scared inside the world gap it must stay silent.
	ACrowRoost* OtherRoost = nullptr;
	for (TActorIterator<ACrowRoost> RoostIt(GetWorld()); RoostIt; ++RoostIt)
	{
		if (*RoostIt != Roost && RoostIt->GetPerchedCrowCount() > 0)
		{
			OtherRoost = *RoostIt;
			break;
		}
	}
	if (not IsValid(OtherRoost))
	{
		UE_LOG(LogRTSCrowRoostTest, Display, TEXT("RTS_CROW_ROOST INFO no second roost with sitting crows"));
		return;
	}
	const int32 OtherPlaysBefore = OtherRoost->GetScatterSoundPlayCount();
	OtherRoost->ScatterFrom(OtherRoost->GetActorLocation() + FVector(300.f, 0.f, 0.f));
	Check(OtherRoost->GetScatterSoundPlayCount() == OtherPlaysBefore, TEXT("second_roost_silent_inside_world_gap"),
	      FString::Printf(TEXT("roost=%s plays_before=%d plays_after=%d gap_s=%.1f"), *OtherRoost->GetName(),
	                      OtherPlaysBefore, OtherRoost->GetScatterSoundPlayCount(),
	                      OtherRoost->GetSounds().WorldMinGapSeconds));
}

bool UCrowRoostTestSubsystem::GetIsWorldSoundGapClear() const
{
	const ACrowRoost* const Roost = M_Roost.Get();
	return not IsValid(Roost) ||
		ACrowRoost::GetSecondsSinceWorldScatterSound(GetWorld()) > Roost->GetSounds().WorldMinGapSeconds;
}

void UCrowRoostTestSubsystem::ShootFlyingCrow(const int32 CrowIndex)
{
	using namespace CrowRoostTestPrivate;
	ACrowRoost* const Roost = M_Roost.Get();
	FVector BodyLocation = FVector::ZeroVector;
	if (not IsValid(Roost) || not Roost->GetLivingCrowBodyLocation(CrowIndex, BodyLocation))
	{
		Finish(TEXT("crow_lost"));
		return;
	}
	const FVector ShotStart = BodyLocation + FVector(0.f, 0.f, ShotHalfLengthCm);
	const FVector ShotEnd = BodyLocation - FVector(0.f, 0.f, ShotHalfLengthCm);
	const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(CrowRoostTestShot), false);

	// The attack click picks the crow along the cursor ray, or it could never be ordered attacked.
	ACrowHitProxy* const ClickedProxy = ACrowHitProxy::FindCrowOnRay(
		GetWorld(), ShotStart, FVector::DownVector, 2.f * ShotHalfLengthCm);
	Check(IsValid(ClickedProxy) && ClickedProxy->GetRoost() == Roost && ClickedProxy->GetCrowIndex() == CrowIndex,
	      TEXT("crow_body_takes_clicks"), FString::Printf(TEXT("picked=%s"), *GetNameSafe(ClickedProxy)));
	// Move orders, building placement, the minimap and the camera trace visibility for the ground: no crow there.
	FHitResult GroundTraceHit;
	GetWorld()->LineTraceSingleByChannel(GroundTraceHit, ShotStart, ShotEnd, ECC_Visibility, QueryParams);
	Check(Cast<ACrowHitProxy>(GroundTraceHit.GetActor()) == nullptr, TEXT("crow_body_ignores_cursor_trace"),
	      FString::Printf(TEXT("hit=%s"), *GetNameSafe(GroundTraceHit.GetActor())));
	ICommands* const UnitCommands = Cast<ICommands>(M_Unit.Get());
	const bool bOrderAccepted = IsValid(ClickedProxy) && UnitCommands != nullptr &&
		UnitCommands->AttackActor(ClickedProxy, true) == ECommandQueueError::NoError;
	Check(bOrderAccepted, TEXT("unit_takes_attack_order_on_crow"), *GetNameSafe(M_Unit.Get()));

	FHitResult AIShotHit;
	GetWorld()->LineTraceSingleByChannel(AIShotHit, ShotStart, ShotEnd, COLLISION_TRACE_AI_WEAPONS, QueryParams);
	Check(Cast<ACrowHitProxy>(AIShotHit.GetActor()) != nullptr, TEXT("crow_body_blocks_ai_weapons"), TEXT(""));

	FHitResult ShotHit;
	GetWorld()->LineTraceSingleByChannel(ShotHit, ShotStart, ShotEnd, COLLISION_TRACE_HUMAN_WEAPONS, QueryParams);
	ACrowHitProxy* const HitProxy = Cast<ACrowHitProxy>(ShotHit.GetActor());
	const bool bHitThisCrow = IsValid(HitProxy) && HitProxy->GetRoost() == Roost &&
		HitProxy->GetCrowIndex() == CrowIndex;
	Check(bHitThisCrow, TEXT("crow_body_blocks_human_weapons"),
	      FString::Printf(TEXT("hit=%s"), *GetNameSafe(ShotHit.GetActor())));
	if (not bHitThisCrow)
	{
		Finish(TEXT("shot_missed"));
		return;
	}

	const int32 LivingBefore = Roost->GetLivingCrowCount();
	const int32 PlaysBeforeHit = Roost->GetScatterSoundPlayCount();
	const FPointDamageEvent DamageEvent(ShotDamage, ShotHit, FVector::DownVector, UDamageType::StaticClass());
	const float ReportedDamage = HitProxy->TakeDamage(ShotDamage, DamageEvent, nullptr, nullptr);
	const int32 LivingAfter = Roost->GetLivingCrowCount();
	if (bM_RoostFromMap)
	{
		// The poll also scattered the roost again every interval while the vehicle stood there.
		Check(Roost->GetScatterSoundPlayCount() == PlaysBeforeHit && PlaysBeforeHit == 1,
		      TEXT("no_caw_while_unit_stays_or_hit_inside_cooldown"),
		      FString::Printf(TEXT("plays_before_hit=%d plays_after_hit=%d"), PlaysBeforeHit,
		                      Roost->GetScatterSoundPlayCount()));
	}
	Check(LivingAfter == LivingBefore - 1, TEXT("hit_crow_died"),
	      FString::Printf(TEXT("living_before=%d living_after=%d"), LivingBefore, LivingAfter));
	Check(not Roost->GetLivingCrowBodyLocation(CrowIndex, BodyLocation), TEXT("the_hit_crow_is_the_dead_one"),
	      FString::Printf(TEXT("crow=%d"), CrowIndex));
	// Weapons read a returned 0 as "killed a unit" and would play kill feedback for a bird.
	Check(ReportedDamage != 0.f, TEXT("no_kill_credit_for_a_crow"), FString::Printf(TEXT("%.1f"), ReportedDamage));
	StartRealFireWatch();
}

void UCrowRoostTestSubsystem::StartRealFireWatch()
{
	const ACrowRoost* const Roost = M_Roost.Get();
	if (not IsValid(Roost) || Roost->GetLivingCrowCount() == 0)
	{
		Finish(TEXT("done"));
		return;
	}
	M_LivingAtRealFireStart = Roost->GetLivingCrowCount();
	M_RealFireOrders = OrderUnitOntoAnyLivingCrow() ? 1 : 0;
	M_Step = ECrowRoostTestStep::WatchRealFire;
	M_StepStartSeconds = GetGameSeconds();
	M_LastRealFireOrderSeconds = M_StepStartSeconds;
}

void UCrowRoostTestSubsystem::TickWatchRealFire()
{
	using namespace CrowRoostTestPrivate;
	const ACrowRoost* const Roost = M_Roost.Get();
	if (not IsValid(Roost))
	{
		Finish(TEXT("roost_lost"));
		return;
	}
	const float Now = GetGameSeconds();
	const int32 Living = Roost->GetLivingCrowCount();
	if (Living > 0 && Now - M_StepStartSeconds < RealFireWatchSeconds)
	{
		if (Now - M_LastRealFireOrderSeconds >= RealFireReorderSeconds)
		{
			M_LastRealFireOrderSeconds = Now;
			M_RealFireOrders += OrderUnitOntoAnyLivingCrow() ? 1 : 0;
		}
		return;
	}
	if (bM_RoostFromMap && M_FirstSoundSeconds >= 0.f)
	{
		// Kills during the watch may caw again, but only once per cooldown.
		const float Cooldown = FMath::Max(Roost->GetSounds().RoostCooldownSeconds, KINDA_SMALL_NUMBER);
		const int32 MaxPlays = 1 + FMath::FloorToInt((Now - M_FirstSoundSeconds) / Cooldown);
		Check(Roost->GetScatterSoundPlayCount() <= MaxPlays, TEXT("caws_limited_by_roost_cooldown"),
		      FString::Printf(TEXT("plays=%d max=%d seconds=%.1f"), Roost->GetScatterSoundPlayCount(), MaxPlays,
		                      Now - M_FirstSoundSeconds));
	}
	// A measurement, not a verdict: how hard the crows are to hit is a design value.
	UE_LOG(LogRTSCrowRoostTest, Display,
	       TEXT("RTS_CROW_ROOST INFO real_fire kills=%d of=%d seconds=%.1f orders=%d airborne_at_end=%d unit=%s"),
	       M_LivingAtRealFireStart - Living, M_LivingAtRealFireStart, Now - M_StepStartSeconds, M_RealFireOrders,
	       Roost->GetAirborneCrowCount(), *GetNameSafe(M_Unit.Get()));
	Finish(TEXT("done"));
}

bool UCrowRoostTestSubsystem::OrderUnitOntoAnyLivingCrow()
{
	using namespace CrowRoostTestPrivate;
	const ACrowRoost* const Roost = M_Roost.Get();
	ICommands* const UnitCommands = Cast<ICommands>(M_Unit.Get());
	if (not IsValid(Roost) || UnitCommands == nullptr)
	{
		return false;
	}
	const int32 Living = Roost->GetLivingCrowCount();
	for (int32 CrowIndex = 0; CrowIndex < Living; ++CrowIndex)
	{
		FVector BodyLocation = FVector::ZeroVector;
		if (not Roost->GetLivingCrowBodyLocation(CrowIndex, BodyLocation))
		{
			continue;
		}
		ACrowHitProxy* const Proxy = ACrowHitProxy::FindCrowOnRay(
			GetWorld(), BodyLocation + FVector(0.f, 0.f, ShotHalfLengthCm), FVector::DownVector,
			2.f * ShotHalfLengthCm);
		if (IsValid(Proxy) && UnitCommands->AttackActor(Proxy, true) == ECommandQueueError::NoError)
		{
			return true;
		}
	}
	return false;
}

void UCrowRoostTestSubsystem::Check(const bool bCondition, const FString& Name, const FString& Detail)
{
	(bCondition ? M_Passed : M_Failed)++;
	UE_LOG(LogRTSCrowRoostTest, Display, TEXT("RTS_CROW_ROOST CHECK %s %s %s"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), *Name, *Detail);
}

void UCrowRoostTestSubsystem::Finish(const FString& Reason)
{
	M_Step = ECrowRoostTestStep::Done;
	const bool bPass = M_Failed == 0 && M_Passed > 0;
	UE_LOG(LogRTSCrowRoostTest, Display, TEXT("RTS_CROW_ROOST RESULT %s reason=%s passed=%d failed=%d"),
	       bPass ? TEXT("PASS") : TEXT("FAIL"), *Reason, M_Passed, M_Failed);
	FPlatformMisc::RequestExit(false, TEXT("CrowRoostTest"));
}

float UCrowRoostTestSubsystem::GetGameSeconds() const
{
	return IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() : 0.f;
}

#else

bool UCrowRoostTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UCrowRoostTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UCrowRoostTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UCrowRoostTestSubsystem, STATGROUP_Tickables);
}

#endif
