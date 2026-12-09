// Copyright (C) Bas Blokzijl - All rights reserved.

#include "InfantryVeterancyTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

FString FInfantryVeterancyTestStats::ToString() const
{
	return FString::Printf(TEXT("hp=%.1f speed=%.1f vision=%.1f acc=%d reload=%.3f dmg=%.2f"), MaxHealth, WalkSpeed,
	                       VisionRadius, Accuracy, ReloadSpeed, Damage);
}

#if RTS_WITH_MAP_TESTS

#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "UnrealClient.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/Image.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Behaviours/Behaviour.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Game/GameSettings/VeterancyFXSettings.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/Healthbar/W_HealthBar.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadControllerHpComp/USquadHealthComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSInfantryVeterancyTest, Log, All);

namespace InfantryVeterancyTestPrivate
{
	constexpr int32 TestPlayer = 1;
	constexpr int32 ExpectedLevelCount = 5;
	constexpr float StartDelaySeconds = 3.f;
	constexpr float SpawnTimeoutSeconds = 30.f;
	constexpr float SpawnSettleSeconds = 3.f;
	// Behaviours are added on the behaviour component's next tick and rank icons load async.
	constexpr float PromotionSettleSeconds = 4.f;
	constexpr float CameraTraceLength = 500000.f;
	constexpr float SquadSpacing = 900.f;
	// The second German squad stands beside the first, so both promotion effects are in one close-up.
	constexpr float SecondPlayerSquadOffset = 450.f;
	// Seconds after a promotion at which its effect is pictured; it is checked at the first.
	constexpr float PromotionEffectPictureSeconds[] = {0.35f, 1.0f, 2.0f};
	// From then on the test camera has the view again, in time for the rank picture.
	constexpr float GameCameraEndSeconds = 2.6f;
	// The zoomed-in pictures are taken at this part of the camera's base spring arm length.
	constexpr float GameCameraCloseZoomFraction = 0.35f;
	// An effect is spawned at its squad's centre plus the experience component's offset; soldiers shuffle a little.
	constexpr float PromotionEffectSpotTolerance = 200.f;
	constexpr int32 MaxExperienceGrantSteps = 20000;
	constexpr float RelativeTolerance = 0.01f;

	// "Rifleman drill" (BP_Beh_InfantryExpLvl1..5).
	constexpr float AccuracyMlt = 1.10f;
	constexpr float WalkSpeedMlt = 1.10f;
	constexpr float ReloadMlt = 0.80f;
	constexpr float HealthMlt = 1.20f;
	constexpr float DamageMlt = 1.15f;
	constexpr float VisionMlt = 1.15f;

	bool GetIsNear(const float Actual, const float Expected)
	{
		return FMath::Abs(Actual - Expected) <= FMath::Max(0.01f, FMath::Abs(Expected) * RelativeTolerance);
	}
}

bool UInfantryVeterancyTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), TEXT("InfantryVeterancyValidate"));
}

TStatId UInfantryVeterancyTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UInfantryVeterancyTestSubsystem, STATGROUP_Tickables);
}

void UInfantryVeterancyTestSubsystem::Tick(const float DeltaTime)
{
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	HoldFireOfAllSquads();
	if (bM_ShowsGameCamera)
	{
		ViewFromGameCamera(GetSquadsCentre());
	}
	else if (M_TestSquads.Num() > 0 && M_TestSquads[0].Squad.IsValid())
	{
		ViewFrom(M_TestSquads[0].Squad->GetActorLocation(), 1400.f, -35.f);
	}
	switch (M_Phase)
	{
	case EInfantryVeterancyTestPhase::WaitingForStart:
		TickWaitingForStart();
		return;
	case EInfantryVeterancyTestPhase::WaitingForSquads:
		TickWaitingForSquads();
		return;
	case EInfantryVeterancyTestPhase::Promoting:
		PromoteAllSquadsOneLevel();
		return;
	case EInfantryVeterancyTestPhase::CheckingPromotion:
		TickCheckingPromotion();
		return;
	case EInfantryVeterancyTestPhase::CheckingReinforcement:
		TickCheckingReinforcement();
		return;
	case EInfantryVeterancyTestPhase::Finished:
		return;
	}
}

void UInfantryVeterancyTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	if (bCondition)
	{
		++M_PassedCheckCount;
		UE_LOG(LogRTSInfantryVeterancyTest, Display, TEXT("RTS_INFVET_TEST CHECK PASS %s %s"), *Description, *Details);
		return;
	}
	++M_FailedCheckCount;
	UE_LOG(LogRTSInfantryVeterancyTest, Error, TEXT("RTS_INFVET_TEST CHECK FAIL %s %s"), *Description, *Details);
}

float UInfantryVeterancyTestSubsystem::GetNow() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? World->GetTimeSeconds() : 0.f;
}

void UInfantryVeterancyTestSubsystem::EnterPhase(const EInfantryVeterancyTestPhase NewPhase)
{
	M_Phase = NewPhase;
	M_PhaseStartSeconds = GetNow();
}

void UInfantryVeterancyTestSubsystem::Finish()
{
	const bool bPassed = M_FailedCheckCount == 0 && M_PassedCheckCount > 0;
	UE_LOG(LogRTSInfantryVeterancyTest, Display, TEXT("RTS_INFVET_TEST RESULT %s passed=%d failed=%d"),
	       bPassed ? TEXT("PASS") : TEXT("FAIL"), M_PassedCheckCount, M_FailedCheckCount);
	M_Phase = EInfantryVeterancyTestPhase::Finished;
	if (APlayerController* Controller = FRTS_Statics::GetRTSController(GetWorld()))
	{
		Controller->ConsoleCommand(TEXT("quit"));
	}
}

void UInfantryVeterancyTestSubsystem::TickWaitingForStart()
{
	using namespace InfantryVeterancyTestPrivate;
	ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	if (not IsValid(Controller))
	{
		return;
	}
	// The map boots paused behind the start-game widget; start it as the player's "Press To Start" does.
	UPlayerStartGameControl* StartGameControl = Controller->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	if (Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	if (M_StartSeconds < 0.f)
	{
		M_StartSeconds = GetNow();
		return;
	}
	if (GetNow() - M_StartSeconds < StartDelaySeconds)
	{
		return;
	}
	if (not FindAnchor(M_Anchor))
	{
		Check(false, TEXT("found_ground_anchor"));
		Finish();
		return;
	}
	if (UWorld* World = GetWorld())
	{
		M_Camera = World->SpawnActor<ACameraActor>();
	}
	EnterPhase(EInfantryVeterancyTestPhase::WaitingForSquads);
	SpawnTestSquad(ESquadSubtype::Squad_Ger_JagerTruppKar98k, TEXT("ger"), TEXT("Ger_InfantryRank_"), M_Anchor);
	SpawnTestSquad(ESquadSubtype::Squad_Rus_Mosin, TEXT("rus"), TEXT("Rus_"),
	               M_Anchor + FVector(SquadSpacing, 0.f, 0.f));
	// Promoted in the same tick as the first German squad: each must show its own promotion effect.
	SpawnTestSquad(ESquadSubtype::Squad_Ger_JagerTruppKar98k, TEXT("ger2"), TEXT("Ger_InfantryRank_"),
	               M_Anchor + FVector(0.f, SecondPlayerSquadOffset, 0.f));
}

bool UInfantryVeterancyTestSubsystem::FindAnchor(FVector& OutAnchor) const
{
	using namespace InfantryVeterancyTestPrivate;
	const UWorld* World = GetWorld();
	const APlayerController* Controller = FRTS_Statics::GetRTSController(World);
	if (not IsValid(Controller) || not IsValid(Controller->PlayerCameraManager))
	{
		return false;
	}
	const FVector CameraLocation = Controller->PlayerCameraManager->GetCameraLocation();
	const FVector CameraForward = Controller->PlayerCameraManager->GetCameraRotation().Vector();
	FHitResult GroundHit;
	if (not World->LineTraceSingleByChannel(GroundHit, CameraLocation, CameraLocation + CameraForward * CameraTraceLength,
	                                        ECC_Visibility))
	{
		return false;
	}
	return GlobalAbilityHelpers::TryFindGroundLocation(this, GroundHit.Location, OutAnchor);
}

void UInfantryVeterancyTestSubsystem::SpawnTestSquad(const ESquadSubtype Subtype, const FString& Label,
                                                     const FString& ExpectedIconSetName, const FVector& Location)
{
	using namespace InfantryVeterancyTestPrivate;
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(Spawner))
	{
		Check(false, TEXT("async_spawner_found"));
		Finish();
		return;
	}
	const int32 SquadIndex = M_TestSquads.AddDefaulted();
	M_TestSquads[SquadIndex].Label = Label;
	M_TestSquads[SquadIndex].ExpectedIconSetName = ExpectedIconSetName;
	FVector SpawnLocation = Location;
	GlobalAbilityHelpers::TryFindGroundLocation(this, Location, SpawnLocation);
	TWeakObjectPtr<UInfantryVeterancyTestSubsystem> WeakThis(this);
	const bool bRequested = Spawner->AsyncSpawnOptionAtLocation(
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(Subtype)),
		SpawnLocation,
		this,
		0,
		[WeakThis, SquadIndex](const FTrainingOption&, AActor* SpawnedActor, const int32)
		{
			if (not WeakThis.IsValid() || not WeakThis->M_TestSquads.IsValidIndex(SquadIndex))
			{
				return;
			}
			WeakThis->M_TestSquads[SquadIndex].Squad = Cast<ASquadController>(SpawnedActor);
		},
		FRotator::ZeroRotator);
	Check(bRequested, Label + TEXT("_spawn_requested"), UEnum::GetValueAsString(Subtype));
}

void UInfantryVeterancyTestSubsystem::TickWaitingForSquads()
{
	using namespace InfantryVeterancyTestPrivate;
	bool bAllLoaded = true;
	for (const FInfantryVeterancyTestSquad& TestSquad : M_TestSquads)
	{
		const ASquadController* Squad = TestSquad.Squad.Get();
		bAllLoaded &= IsValid(Squad) && Squad->GetIsSquadFullyLoadedAndInitialized();
	}
	if (not bAllLoaded)
	{
		if (GetNow() - M_PhaseStartSeconds >= SpawnTimeoutSeconds)
		{
			Check(false, TEXT("squads_loaded"));
			Finish();
		}
		return;
	}
	if (GetNow() - M_PhaseStartSeconds < SpawnSettleSeconds)
	{
		return;
	}
	for (FInfantryVeterancyTestSquad& TestSquad : M_TestSquads)
	{
		const TArray<ASquadUnit*> Soldiers = TestSquad.Squad->GetSquadUnitsChecked();
		TestSquad.TrackedSoldier = Soldiers.IsEmpty() ? nullptr : Soldiers[0];
		const bool bReadBaseStats = GetSoldierStats(TestSquad.TrackedSoldier.Get(), TestSquad.BaseStats);
		Check(bReadBaseStats, TestSquad.Label + TEXT("_base_stats"), TestSquad.BaseStats.ToString());
		CheckExperienceLevels(TestSquad);
	}
	LogPromotionEffectSetup();
	RequestScreenshot(TEXT("Rank_None"));
	EnterPhase(EInfantryVeterancyTestPhase::Promoting);
}

void UInfantryVeterancyTestSubsystem::CheckExperienceLevels(const FInfantryVeterancyTestSquad& TestSquad)
{
	using namespace InfantryVeterancyTestPrivate;
	const URTSExperienceComp* Experience = TestSquad.Squad->GetExperienceComponent();
	if (not IsValid(Experience))
	{
		Check(false, TestSquad.Label + TEXT("_has_experience_component"));
		return;
	}
	FString Thresholds;
	bool bStrictlyIncreasing = true;
	for (int32 LevelIndex = 0; LevelIndex < Experience->GetLevelCount(); ++LevelIndex)
	{
		const int32 Needed = Experience->GetCumulativeExperienceNeededForLevel(LevelIndex);
		Thresholds += FString::Printf(TEXT("%d "), Needed);
		if (LevelIndex > 0)
		{
			bStrictlyIncreasing &= Needed > Experience->GetCumulativeExperienceNeededForLevel(LevelIndex - 1);
		}
	}
	Check(Experience->GetLevelCount() == ExpectedLevelCount, TestSquad.Label + TEXT("_level_count"), Thresholds);
	// Tier-1 infantry used to reach levels 3 and 4 at the same experience, skipping rank 3.
	Check(bStrictlyIncreasing, TestSquad.Label + TEXT("_thresholds_strictly_increasing"), Thresholds);
	Check(Experience->LevelUpBehaviourPerLevel.Num() == ExpectedLevelCount, TestSquad.Label + TEXT("_level_up_list"),
	      FString::Printf(TEXT("%d entries"), Experience->LevelUpBehaviourPerLevel.Num()));
}

void UInfantryVeterancyTestSubsystem::PromoteAllSquadsOneLevel()
{
	++M_PromotedLevel;
	M_EffectPictureCount = 0;
	// The effect is pictured as the player sees it: zoomed in, and every second level at the base zoom.
	bM_ShowsGameCamera = true;
	bM_IsGameCameraZoomedIn = M_PromotedLevel % 2 == 0;
	for (const FInfantryVeterancyTestSquad& TestSquad : M_TestSquads)
	{
		PromoteSquadOneLevel(TestSquad);
	}
	EnterPhase(EInfantryVeterancyTestPhase::CheckingPromotion);
}

void UInfantryVeterancyTestSubsystem::PromoteSquadOneLevel(const FInfantryVeterancyTestSquad& TestSquad)
{
	using namespace InfantryVeterancyTestPrivate;
	ASquadController* Squad = TestSquad.Squad.Get();
	URTSExperienceComp* Experience = IsValid(Squad) ? Squad->GetExperienceComponent() : nullptr;
	if (not IsValid(Experience))
	{
		return;
	}
	// One experience point at a time, so a promotion never skips a level by itself.
	for (int32 Step = 0; Step < MaxExperienceGrantSteps && Experience->GetCurrentLevel() < M_PromotedLevel; ++Step)
	{
		Experience->ReceiveExperience(1.f);
	}
}

void UInfantryVeterancyTestSubsystem::TickCheckingPromotion()
{
	using namespace InfantryVeterancyTestPrivate;
	const float SecondsSincePromotion = GetNow() - M_PhaseStartSeconds;
	if (TickPromotionEffectPictures(SecondsSincePromotion))
	{
		return;
	}
	if (SecondsSincePromotion >= GameCameraEndSeconds)
	{
		bM_ShowsGameCamera = false;
	}
	if (SecondsSincePromotion < PromotionSettleSeconds)
	{
		return;
	}
	CheckPromotionEffectsReleased();
	for (FInfantryVeterancyTestSquad& TestSquad : M_TestSquads)
	{
		CheckPromotedSquad(TestSquad);
	}
	RequestScreenshot(FString::Printf(TEXT("Rank_%d"), M_PromotedLevel + 1));
	if (M_PromotedLevel + 1 < ExpectedLevelCount)
	{
		EnterPhase(EInfantryVeterancyTestPhase::Promoting);
		return;
	}
	StartReinforcementCheck();
}

bool UInfantryVeterancyTestSubsystem::TickPromotionEffectPictures(const float SecondsSincePromotion)
{
	using namespace InfantryVeterancyTestPrivate;
	if (M_EffectPictureCount >= UE_ARRAY_COUNT(PromotionEffectPictureSeconds))
	{
		return false;
	}
	if (SecondsSincePromotion < PromotionEffectPictureSeconds[M_EffectPictureCount])
	{
		return true;
	}
	if (M_EffectPictureCount == 0)
	{
		CheckPromotionEffects();
	}
	RequestScreenshot(FString::Printf(TEXT("PromotionEffect_Rank_%d_%s_%dms"), M_PromotedLevel + 1,
	                                  bM_IsGameCameraZoomedIn ? TEXT("ZoomedIn") : TEXT("BaseZoom"),
	                                  FMath::RoundToInt32(PromotionEffectPictureSeconds[M_EffectPictureCount] * 1000.f)));
	++M_EffectPictureCount;
	return true;
}

void UInfantryVeterancyTestSubsystem::LogPromotionEffectSetup() const
{
	const UVeterancyFXSettings* Settings = UVeterancyFXSettings::Get();
	const UNiagaraSystem* System = IsValid(Settings) ? Settings->M_VeterancyNiagaraSystem.Get() : nullptr;
	if (not IsValid(System))
	{
		UE_LOG(LogRTSInfantryVeterancyTest, Display, TEXT("RTS_INFVET_TEST effect system not loaded"));
		return;
	}
	UE_LOG(LogRTSInfantryVeterancyTest, Display,
	       TEXT("RTS_INFVET_TEST effect system=%s looping=%d max_pool_size=%d active_duration=%.1f player_squads=%d"),
	       *System->GetName(), System->IsLooping() ? 1 : 0, static_cast<int32>(System->MaxPoolSize),
	       Settings->M_VeterancyFXActiveDuration, GetPlayerSquadCount());
}

TArray<UNiagaraComponent*> UInfantryVeterancyTestSubsystem::FindEmittingPromotionEffects() const
{
	TArray<UNiagaraComponent*> Effects;
	const UVeterancyFXSettings* Settings = UVeterancyFXSettings::Get();
	const UNiagaraSystem* System = IsValid(Settings) ? Settings->M_VeterancyNiagaraSystem.Get() : nullptr;
	if (not IsValid(System))
	{
		return Effects;
	}
	for (TObjectIterator<UNiagaraComponent> ComponentIt; ComponentIt; ++ComponentIt)
	{
		UNiagaraComponent* Component = *ComponentIt;
		if (not IsValid(Component) || Component->GetWorld() != GetWorld() || Component->GetAsset() != System)
		{
			continue;
		}
		// A released effect is asked to stop and lets its last particles die; it no longer counts.
		if (Component->IsActive() && Component->GetRequestedExecutionState() == ENiagaraExecutionState::Active)
		{
			Effects.Add(Component);
		}
	}
	return Effects;
}

int32 UInfantryVeterancyTestSubsystem::GetPlayerSquadCount() const
{
	int32 PlayerSquadCount = 0;
	for (const FInfantryVeterancyTestSquad& TestSquad : M_TestSquads)
	{
		const URTSComponent* RTSComponent = TestSquad.Squad.IsValid() ? TestSquad.Squad->GetRTSComponent() : nullptr;
		PlayerSquadCount += IsValid(RTSComponent) && FRTSPlayers::IsHumanPlayer(RTSComponent->GetOwningPlayer()) ? 1 : 0;
	}
	return PlayerSquadCount;
}

float UInfantryVeterancyTestSubsystem::GetDistanceToNearestPlayerSquadEffectSpot(const FVector& Location) const
{
	float NearestDistance = TNumericLimits<float>::Max();
	for (const FInfantryVeterancyTestSquad& TestSquad : M_TestSquads)
	{
		const ASquadController* Squad = TestSquad.Squad.Get();
		const URTSComponent* RTSComponent = IsValid(Squad) ? Squad->GetRTSComponent() : nullptr;
		const URTSExperienceComp* Experience = IsValid(Squad) ? Squad->GetExperienceComponent() : nullptr;
		if (not IsValid(RTSComponent) || not IsValid(Experience)
			|| not FRTSPlayers::IsHumanPlayer(RTSComponent->GetOwningPlayer()))
		{
			continue;
		}
		const FVector EffectSpot = Squad->GetActorLocation() + Experience->M_VeterancyFXLocationOffset;
		NearestDistance = FMath::Min(NearestDistance, static_cast<float>(FVector::Dist(Location, EffectSpot)));
	}
	return NearestDistance;
}

FVector UInfantryVeterancyTestSubsystem::GetSquadsCentre() const
{
	FVector Sum = FVector::ZeroVector;
	int32 SquadCount = 0;
	for (const FInfantryVeterancyTestSquad& TestSquad : M_TestSquads)
	{
		if (TestSquad.Squad.IsValid())
		{
			Sum += TestSquad.Squad->GetActorLocation();
			++SquadCount;
		}
	}
	return SquadCount > 0 ? Sum / static_cast<float>(SquadCount) : M_Anchor;
}

void UInfantryVeterancyTestSubsystem::CheckPromotionEffects()
{
	const FString Prefix = FString::Printf(TEXT("level%d_promotion_effect"), M_PromotedLevel + 1);
	const TArray<UNiagaraComponent*> Effects = FindEmittingPromotionEffects();
	const int32 PlayerSquadCount = GetPlayerSquadCount();
	// Squads promoted in the same tick: with one shared component only the last promoted squad showed the effect.
	Check(Effects.Num() == PlayerSquadCount && PlayerSquadCount > 0, Prefix + TEXT("_one_per_promoted_player_squad"),
	      FString::Printf(TEXT("effects=%d player_squads=%d"), Effects.Num(), PlayerSquadCount));
	for (UNiagaraComponent* Effect : Effects)
	{
		CheckPromotionEffectDrawn(Effect, Prefix);
		if (M_SeenEffectComponents.Contains(Effect))
		{
			++M_ReusedEffectComponentCount;
			continue;
		}
		M_SeenEffectComponents.Add(Effect);
	}
}

void UInfantryVeterancyTestSubsystem::CheckPromotionEffectDrawn(const UNiagaraComponent* Effect,
                                                                const FString& Prefix)
{
	using namespace InfantryVeterancyTestPrivate;
	const AActor* EffectOwner = Effect->GetOwner();
	const FVector Location = Effect->GetComponentLocation();
	const float DistanceToSquad = GetDistanceToNearestPlayerSquadEffectSpot(Location);
	const FString Details = FString::Printf(
		TEXT("%s registered=%d should_render=%d owner=%s owner_hidden=%d at=(%.0f,%.0f,%.0f) from_squad_spot=%.0fcm bounds_radius=%.0fcm"),
		*Effect->GetName(), Effect->IsRegistered() ? 1 : 0, Effect->ShouldRender() ? 1 : 0, *GetNameSafe(EffectOwner),
		IsValid(EffectOwner) && EffectOwner->IsHidden() ? 1 : 0, Location.X, Location.Y, Location.Z, DistanceToSquad,
		Effect->Bounds.SphereRadius);
	Check(Effect->IsRegistered() && Effect->ShouldRender(), Prefix + TEXT("_drawn"), Details);
	Check(DistanceToSquad <= PromotionEffectSpotTolerance, Prefix + TEXT("_at_its_squad"), Details);
}

void UInfantryVeterancyTestSubsystem::CheckPromotionEffectsReleased()
{
	const FString Prefix = FString::Printf(TEXT("level%d_promotion_effect"), M_PromotedLevel + 1);
	const int32 StillEmittingCount = FindEmittingPromotionEffects().Num();
	FString SeenComponents;
	for (const TWeakObjectPtr<UNiagaraComponent>& SeenComponent : M_SeenEffectComponents)
	{
		const UNiagaraComponent* Component = SeenComponent.Get();
		SeenComponents += IsValid(Component)
			                  ? FString::Printf(TEXT(" %s:active=%d,pool_state=%d"), *Component->GetName(),
			                                    Component->IsActive() ? 1 : 0,
			                                    static_cast<int32>(Component->PoolingMethod))
			                  : TEXT(" gone");
	}
	Check(StillEmittingCount == 0, Prefix + TEXT("_released_after_its_duration"),
	      FString::Printf(TEXT("still_emitting=%d seen:%s"), StillEmittingCount, *SeenComponents));
}

void UInfantryVeterancyTestSubsystem::CheckPromotedSquad(FInfantryVeterancyTestSquad& TestSquad)
{
	const FString Prefix = FString::Printf(TEXT("%s_level%d"), *TestSquad.Label, M_PromotedLevel + 1);
	if (not TestSquad.Squad.IsValid())
	{
		Check(false, Prefix + TEXT("_squad_alive"));
		return;
	}
	const URTSExperienceComp* Experience = TestSquad.Squad->GetExperienceComponent();
	const int32 Level = IsValid(Experience) ? Experience->GetCurrentLevel() : INDEX_NONE;
	Check(Level == M_PromotedLevel, Prefix + TEXT("_reached"), FString::Printf(TEXT("level=%d soldiers=%d"), Level,
	      TestSquad.Squad.IsValid() ? TestSquad.Squad->GetSquadUnitsChecked().Num() : 0));
	CheckLevelUpBehaviour(TestSquad);
	CheckRankIcon(TestSquad);
	FInfantryVeterancyTestStats Stats;
	if (not GetSoldierStats(TestSquad.TrackedSoldier.Get(), Stats))
	{
		Check(false, Prefix + TEXT("_stats_readable"), TEXT("tracked soldier gone"));
		return;
	}
	CheckStatsMatchLevel(TestSquad, Stats, Prefix);
	TestSquad.PromotedStats = Stats;
}

void UInfantryVeterancyTestSubsystem::CheckLevelUpBehaviour(const FInfantryVeterancyTestSquad& TestSquad)
{
	const FString Prefix = FString::Printf(TEXT("%s_level%d"), *TestSquad.Label, M_PromotedLevel + 1);
	const UBehaviourComp* BehaviourComponent = TestSquad.Squad->GetBehaviourComponentOfSquad();
	if (not IsValid(BehaviourComponent))
	{
		Check(false, Prefix + TEXT("_behaviour_component"));
		return;
	}
	FString Present;
	int32 ExperienceBehaviourCount = 0;
	bool bHasThisLevel = false;
	const FString ExpectedClassName = FString::Printf(TEXT("BP_Beh_InfantryExpLvl%d_C"), M_PromotedLevel + 1);
	for (const UBehaviour* Behaviour : BehaviourComponent->GetBehaviours())
	{
		if (not IsValid(Behaviour))
		{
			continue;
		}
		const FString ClassName = Behaviour->GetClass()->GetName();
		Present += ClassName + TEXT(" ");
		ExperienceBehaviourCount += ClassName.StartsWith(TEXT("BP_Beh_InfantryExpLvl")) ? 1 : 0;
		bHasThisLevel |= ClassName == ExpectedClassName;
	}
	Check(bHasThisLevel, Prefix + TEXT("_behaviour_added"), Present);
	Check(ExperienceBehaviourCount == M_PromotedLevel + 1, Prefix + TEXT("_one_behaviour_per_level"), Present);
}

void UInfantryVeterancyTestSubsystem::CheckRankIcon(const FInfantryVeterancyTestSquad& TestSquad)
{
	const FString Prefix = FString::Printf(TEXT("%s_level%d"), *TestSquad.Label, M_PromotedLevel + 1);
	const USquadHealthComponent* SquadHealth = TestSquad.Squad->FindComponentByClass<USquadHealthComponent>();
	const UW_HealthBar* HealthBar = IsValid(SquadHealth) ? SquadHealth->GetHealthBarWidget() : nullptr;
	const UImage* RankImage = IsValid(HealthBar) ? HealthBar->GetRankIconImage() : nullptr;
	if (not IsValid(RankImage))
	{
		Check(false, Prefix + TEXT("_rank_image_exists"),
		      IsValid(HealthBar) ? HealthBar->GetClass()->GetName() : TEXT("no health bar"));
		return;
	}
	const ESlateVisibility Visibility = RankImage->GetVisibility();
	const bool bVisible = Visibility != ESlateVisibility::Hidden && Visibility != ESlateVisibility::Collapsed;
	const UObject* Resource = RankImage->GetBrush().GetResourceObject();
	const FString ResourceName = IsValid(Resource) ? Resource->GetName() : TEXT("none");
	const FString ExpectedRank = FString::Printf(TEXT("Rank_%d"), M_PromotedLevel + 1);
	Check(bVisible, Prefix + TEXT("_rank_icon_visible"), UEnum::GetValueAsString(Visibility));
	Check(ResourceName.Contains(TestSquad.ExpectedIconSetName) && ResourceName.Contains(ExpectedRank),
	      Prefix + TEXT("_rank_icon_brush"), FString::Printf(TEXT("%s (want %s*%s)"), *ResourceName,
	                                                         *TestSquad.ExpectedIconSetName, *ExpectedRank));
}

void UInfantryVeterancyTestSubsystem::CheckStatsMatchLevel(const FInfantryVeterancyTestSquad& TestSquad,
                                                           const FInfantryVeterancyTestStats& Stats,
                                                           const FString& Prefix)
{
	using namespace InfantryVeterancyTestPrivate;
	const FInfantryVeterancyTestStats& Base = TestSquad.BaseStats;
	const int32 Level = M_PromotedLevel;
	const int32 ExpectedAccuracy = Level >= 0
		                               ? Base.Accuracy + FMath::CeilToInt(Base.Accuracy * (AccuracyMlt - 1.f))
		                               : Base.Accuracy;
	const float ExpectedSpeed = Base.WalkSpeed * (Level >= 1 ? WalkSpeedMlt : 1.f);
	const float ExpectedReload = Base.ReloadSpeed * (Level >= 2 ? ReloadMlt : 1.f);
	const float ExpectedHealth = Base.MaxHealth * (Level >= 3 ? HealthMlt : 1.f);
	const float ExpectedDamage = Base.Damage * (Level >= 4 ? DamageMlt : 1.f);
	const float ExpectedVision = Base.VisionRadius * (Level >= 4 ? VisionMlt : 1.f);
	const FString Details = FString::Printf(TEXT("got [%s] base [%s]"), *Stats.ToString(), *Base.ToString());
	Check(Stats.Accuracy == ExpectedAccuracy, Prefix + TEXT("_accuracy"),
	      FString::Printf(TEXT("want %d %s"), ExpectedAccuracy, *Details));
	Check(GetIsNear(Stats.WalkSpeed, ExpectedSpeed), Prefix + TEXT("_walk_speed"),
	      FString::Printf(TEXT("want %.1f %s"), ExpectedSpeed, *Details));
	Check(GetIsNear(Stats.ReloadSpeed, ExpectedReload), Prefix + TEXT("_reload"),
	      FString::Printf(TEXT("want %.3f %s"), ExpectedReload, *Details));
	Check(GetIsNear(Stats.MaxHealth, ExpectedHealth), Prefix + TEXT("_max_health"),
	      FString::Printf(TEXT("want %.1f %s"), ExpectedHealth, *Details));
	Check(GetIsNear(Stats.Damage, ExpectedDamage), Prefix + TEXT("_damage"),
	      FString::Printf(TEXT("want %.2f %s"), ExpectedDamage, *Details));
	Check(GetIsNear(Stats.VisionRadius, ExpectedVision), Prefix + TEXT("_vision"),
	      FString::Printf(TEXT("want %.1f %s"), ExpectedVision, *Details));
}

void UInfantryVeterancyTestSubsystem::StartReinforcementCheck()
{
	// The squad re-applies its data values to every soldier when it finished reinforcing; before the fix that
	// wiped the veterancy health, speed and vision bonuses.
	for (const FInfantryVeterancyTestSquad& TestSquad : M_TestSquads)
	{
		if (ASquadController* Squad = TestSquad.Squad.Get())
		{
			Squad->OnSquadFullyReinforced();
		}
	}
	EnterPhase(EInfantryVeterancyTestPhase::CheckingReinforcement);
}

void UInfantryVeterancyTestSubsystem::TickCheckingReinforcement()
{
	using namespace InfantryVeterancyTestPrivate;
	if (GetNow() - M_PhaseStartSeconds < PromotionSettleSeconds)
	{
		return;
	}
	for (const FInfantryVeterancyTestSquad& TestSquad : M_TestSquads)
	{
		FInfantryVeterancyTestStats Stats;
		const FString Prefix = TestSquad.Label + TEXT("_after_reinforce");
		if (not GetSoldierStats(TestSquad.TrackedSoldier.Get(), Stats))
		{
			Check(false, Prefix + TEXT("_stats_readable"), TEXT("tracked soldier gone"));
			continue;
		}
		// Same as level 5 (M_PromotedLevel is still the last level): no bonus lost, none applied twice.
		CheckStatsMatchLevel(TestSquad, Stats, Prefix);
	}
	// Ten promotions of player squads went through the pool; far fewer components than that must have served them.
	Check(M_ReusedEffectComponentCount > 0, TEXT("promotion_effect_components_reused_from_pool"),
	      FString::Printf(TEXT("components_seen=%d reuses=%d"), M_SeenEffectComponents.Num(),
	                      M_ReusedEffectComponentCount));
	RequestScreenshot(TEXT("AfterReinforce"));
	Finish();
}

bool UInfantryVeterancyTestSubsystem::GetSoldierStats(const ASquadUnit* Soldier,
                                                      FInfantryVeterancyTestStats& OutStats)
{
	if (not IsValid(Soldier))
	{
		return false;
	}
	const UHealthComponent* Health = Soldier->GetHealthComponent();
	const UCharacterMovementComponent* Movement = Soldier->GetCharacterMovement();
	const UFowComp* Fow = Soldier->FindComponentByClass<UFowComp>();
	const UWeaponState* Weapon = Soldier->GetWeaponState();
	if (not IsValid(Health) || not IsValid(Movement) || not IsValid(Fow) || not IsValid(Weapon))
	{
		return false;
	}
	const FWeaponData& WeaponData = Weapon->GetRawWeaponData();
	OutStats.MaxHealth = Health->GetMaxHealth();
	OutStats.WalkSpeed = Movement->MaxWalkSpeed;
	OutStats.VisionRadius = Fow->GetVisionRadius();
	OutStats.Accuracy = WeaponData.Accuracy;
	OutStats.ReloadSpeed = WeaponData.ReloadSpeed;
	OutStats.Damage = WeaponData.BaseDamage;
	return true;
}

void UInfantryVeterancyTestSubsystem::ViewFrom(const FVector& Focus, const float Distance, const float Pitch) const
{
	APlayerController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	if (not IsValid(Controller) || not IsValid(M_Camera))
	{
		return;
	}
	const FRotator ViewRotation(Pitch, 135.f, 0.f);
	M_Camera->SetActorLocationAndRotation(Focus - ViewRotation.Vector() * Distance, ViewRotation);
	// The game's own camera takes the view back; it is handed to the test camera again every frame.
	Controller->SetViewTarget(M_Camera);
}

void UInfantryVeterancyTestSubsystem::ViewFromGameCamera(const FVector& Focus)
{
	ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	if (not IsValid(Controller))
	{
		return;
	}
	Controller->SetViewTarget(Controller->GetPawn());
	// The camera only moves while unlocked; it is locked again so the machine's cursor does not scroll it away.
	Controller->SetCameraMovementDisabled(false);
	// Focusing puts the camera back at its base zoom, so the test's zoom is set after it.
	Controller->FocusCameraOnLocation(Focus);
	if (const UPlayerCameraController* CameraController = Controller->GetValidPlayerCameraController())
	{
		FRotator ArmRotation;
		if (M_GameCameraBaseArmLength < 0.f
			&& CameraController->GetScriptedCameraArmState(M_GameCameraBaseArmLength, ArmRotation))
		{
			UE_LOG(LogRTSInfantryVeterancyTest, Display, TEXT("RTS_INFVET_TEST game camera base arm length=%.0f"),
			       M_GameCameraBaseArmLength);
		}
		// The scripted-shot zoom: it also applies while the camera is locked.
		const float ZoomFraction = bM_IsGameCameraZoomedIn
			                           ? InfantryVeterancyTestPrivate::GameCameraCloseZoomFraction
			                           : 1.f;
		if (M_GameCameraBaseArmLength > 0.f)
		{
			CameraController->ApplyScriptedCameraArmLength(M_GameCameraBaseArmLength * ZoomFraction);
		}
	}
	Controller->SetCameraMovementDisabled(true);
}

void UInfantryVeterancyTestSubsystem::HoldFireOfAllSquads() const
{
	for (const FInfantryVeterancyTestSquad& TestSquad : M_TestSquads)
	{
		ASquadController* Squad = TestSquad.Squad.Get();
		if (not IsValid(Squad) || not Squad->GetIsSquadFullyLoadedAndInitialized())
		{
			continue;
		}
		for (const ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
		{
			AInfantryWeaponMaster* Weapon = IsValid(Soldier) ? Soldier->GetInfantryWeapon() : nullptr;
			if (IsValid(Weapon))
			{
				Weapon->DisableWeaponSearch();
			}
		}
	}
}

void UInfantryVeterancyTestSubsystem::RequestScreenshot(const FString& Label)
{
	const FString FileName = FPaths::ProjectSavedDir() / TEXT("InfantryVeterancyTest") /
		FString::Printf(TEXT("%02d_%s.png"), M_ScreenshotCount++, *Label);
	FScreenshotRequest::RequestScreenshot(FileName, true, false);
}

#else

bool UInfantryVeterancyTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const { return false; }
void UInfantryVeterancyTestSubsystem::Tick(float DeltaTime) {}
TStatId UInfantryVeterancyTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UInfantryVeterancyTestSubsystem, STATGROUP_Tickables);
}

#endif
