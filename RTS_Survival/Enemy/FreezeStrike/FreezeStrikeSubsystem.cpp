// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FreezeStrikeSubsystem.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "Kismet/GameplayStatics.h"
#include "Containers/Ticker.h"

#include "Engine/AssetManager.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/FreezeStrike/BehVehicleFrozen.h"
#include "RTS_Survival/Enemy/FreezeStrike/FreezeStrikeSettings.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/RadixiteNuke/RadixiteNuke.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PortraitManager/PortraitManager.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

namespace FreezeStrikeConstants
{
	// The Soviet AI of a campaign mission.
	constexpr int32 FiringPlayer = RTSPlayers::FirstAIPlayer;
	// How often the schedule looks whether a strike is due; a strike is a rare event, seconds do not matter.
	constexpr float SchedulePollSeconds = 2.f;
	// The shell's actor counts its warning in ticks and lands a frame or two after the plain timer.
	constexpr float EffectAfterLandingSeconds = 0.05f;
	// The strike actor stays at least this long after the landing, so its flash and ground ring can fade.
	constexpr float MinSecondsAfterLanding = 3.f;
	// Where the smaller bursts land, as part of the strike radius, and over how long they go off.
	constexpr float RingEffectMinRadiusFraction = 0.45f;
	constexpr float RingEffectMaxRadiusFraction = 0.85f;
	constexpr float RingEffectMaxDelaySeconds = 0.4f;

#if !UE_BUILD_SHIPPING
	// -FreezeStrikeDebug: one strike a little after the map started, on any mission map.
	const TCHAR* const DebugStrikeSwitch = TEXT("FreezeStrikeDebug");
	// -FreezeStrikeCount=N: run the real schedule with N strikes as if the world map had launched the mission.
	const TCHAR* const DebugCountSwitch = TEXT("FreezeStrikeCount=");
#endif

	/** The frost asset when the setup script has made it, else the existing stand-in. */
	template <typename AssetType>
	TSoftObjectPtr<AssetType> ResolveVisual(const TSoftObjectPtr<AssetType>& FrostAsset,
	                                       const TSoftObjectPtr<AssetType>& Fallback)
	{
		if (not FrostAsset.IsNull() && FPackageName::DoesPackageExist(FrostAsset.GetLongPackageName()))
		{
			return FrostAsset;
		}
		return Fallback;
	}

	FFreezeStrikeScheduleTuning MakeScheduleTuning(const UFreezeStrikeSettings& Settings)
	{
		FFreezeStrikeScheduleTuning Tuning;
		Tuning.FirstStrikeDelaySeconds = Settings.FirstStrikeDelaySeconds;
		Tuning.MinSecondsBetweenStrikes = Settings.MinSecondsBetweenStrikes;
		Tuning.StrikeTimeJitterSeconds = Settings.StrikeTimeJitterSeconds;
		return Tuning;
	}

	/** The V2 rocket's actor with every kind of damage off: it only shows the warning, the fall and the mark. */
	FRadixiteNukeSettings MakeStrikeActorSettings(const UFreezeStrikeSettings& Settings)
	{
		FRadixiteNukeSettings StrikeSettings;
		StrikeSettings.WarningSeconds = Settings.WarningSeconds;
		// The actor lands the shell after max(warning, fall): a fall longer than the warning would delay the landing.
		StrikeSettings.FallSeconds = FMath::Min(Settings.ShellFallSeconds, Settings.WarningSeconds);
		StrikeSettings.FallStartHeight = Settings.ShellFallStartHeight;
		StrikeSettings.ArcApproachDistance = 0.f;
		StrikeSettings.CoreDamage = 0.f;
		StrikeSettings.BlastDamage = 0.f;
		StrikeSettings.RadiationDamagePerPulse = 0.f;
		// The "radiation" time is how long the ground mark fades (scalar Glow); its pulses never come.
		StrikeSettings.RadiationSeconds = Settings.IcedGroundSeconds;
		StrikeSettings.RadiationPulseSeconds = Settings.IcedGroundSeconds + 1.f;
		return StrikeSettings;
	}

	FRadixiteNukeVisuals MakeStrikeActorVisuals(const UFreezeStrikeSettings& Settings)
	{
		FRadixiteNukeVisuals Visuals;
		Visuals.WarheadMesh = Settings.ShellMesh;
		Visuals.WarheadScale = Settings.ShellScale;
		Visuals.WarheadRotation = Settings.ShellRotation;
		Visuals.WarheadSmokeTrailEffect = Settings.ShellTrailEffect;
		Visuals.WarheadTrailScale = Settings.ShellTrailScale;
		Visuals.DetonationEffect = Settings.ImpactEffect;
		Visuals.DetonationEffectScale = Settings.ImpactEffectScale;
		Visuals.WarningAreaMaterial = ResolveVisual(Settings.WarningAreaMaterial,
		                                            Settings.WarningAreaMaterialFallback);
		Visuals.ShockwaveMaterial = ResolveVisual(Settings.ShockwaveMaterial, Settings.ShockwaveMaterialFallback);
		Visuals.ScarMaterial = ResolveVisual(Settings.IcedGroundDecalMaterial,
		                                     Settings.IcedGroundDecalMaterialFallback);
		Visuals.WarningSound = Settings.WarningSound;
		Visuals.bWarningSound2D = true;
		Visuals.DetonationSound = Settings.ImpactSound;
		Visuals.FlashColor = Settings.FlashColor;
		Visuals.FlashIntensity = Settings.FlashIntensity;
		if (Settings.ImpactRingEffect.IsNull() || Settings.ImpactRingEffectCount <= 0)
		{
			return Visuals;
		}
		FRadixiteNukeDetonationLayer RingLayer;
		RingLayer.Effect = Settings.ImpactRingEffect;
		RingLayer.Count = Settings.ImpactRingEffectCount;
		RingLayer.Scale = Settings.ImpactRingEffectScale;
		RingLayer.MaxDelaySeconds = RingEffectMaxDelaySeconds;
		RingLayer.MinRadiusFraction = RingEffectMinRadiusFraction;
		RingLayer.MaxRadiusFraction = RingEffectMaxRadiusFraction;
		Visuals.DetonationLayers.Add(RingLayer);
		return Visuals;
	}

	/** The strike actor reads its assets with Get(): everything it shows has to be in memory first. */
	TArray<FSoftObjectPath> GetAssetsToLoad(const FRadixiteNukeVisuals& Visuals)
	{
		TArray<FSoftObjectPath> Assets = {
			Visuals.WarheadMesh.ToSoftObjectPath(),
			Visuals.WarheadSmokeTrailEffect.ToSoftObjectPath(),
			Visuals.DetonationEffect.ToSoftObjectPath(),
			Visuals.WarningAreaMaterial.ToSoftObjectPath(),
			Visuals.ShockwaveMaterial.ToSoftObjectPath(),
			Visuals.ScarMaterial.ToSoftObjectPath(),
			Visuals.WarningSound.ToSoftObjectPath(),
			Visuals.DetonationSound.ToSoftObjectPath()
		};
		for (const FRadixiteNukeDetonationLayer& Layer : Visuals.DetonationLayers)
		{
			Assets.Add(Layer.Effect.ToSoftObjectPath());
		}
		Assets.RemoveAll([](const FSoftObjectPath& Asset)
		{
			return Asset.IsNull();
		});
		return Assets;
	}

	/** A structure the firing player's strike reaches: built, alive and owned by an enemy of that player. */
	bool GetIsHostileStandingStructure(ABuildingExpansion& Structure, const uint8 TargetPlayersMask)
	{
		return Structure.IsUnitAlive() && Structure.GetIsStanding()
			&& FRTSPlayers::IsPlayerInMask(FRTSPlayers::GetOwningPlayerOfActor(&Structure), TargetPlayersMask);
	}

	FFreezeStrikeTargetCandidate MakeTargetCandidate(const AActor& Unit, const float Weight)
	{
		FFreezeStrikeTargetCandidate Candidate;
		Candidate.Location = Unit.GetActorLocation();
		Candidate.Weight = Weight;
		return Candidate;
	}

	EFreezeStrikeUnitKind GetVehicleKind(const ATankMaster& Vehicle)
	{
		const ANomadicVehicle* NomadicVehicle = Cast<ANomadicVehicle>(&Vehicle);
		if (IsValid(NomadicVehicle) && not NomadicVehicle->GetIsInTruckMode())
		{
			return EFreezeStrikeUnitKind::DeployedBuilding;
		}
		return EFreezeStrikeUnitKind::Vehicle;
	}

#if !UE_BUILD_SHIPPING
	void FireDebugStrikeInWorld(UWorld* World)
	{
		UFreezeStrikeSubsystem* FreezeStrikeSubsystem = IsValid(World)
			                                                ? World->GetSubsystem<UFreezeStrikeSubsystem>()
			                                                : nullptr;
		if (not IsValid(FreezeStrikeSubsystem))
		{
			return;
		}
		FreezeStrikeSubsystem->FireDebugStrike();
	}

	FAutoConsoleCommandWithWorld GFreezeStrikeDebugCommand(
		TEXT("RTS.FreezeStrike.Debug"),
		TEXT("Fires one Soviet freeze strike at the biggest group of player units (else the HQ, else the camera)."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&FireDebugStrikeInWorld));
#endif
}

UFreezeStrikeSubsystem* UFreezeStrikeSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = IsValid(WorldContextObject) ? WorldContextObject->GetWorld() : nullptr;
	return IsValid(World) ? World->GetSubsystem<UFreezeStrikeSubsystem>() : nullptr;
}

bool UFreezeStrikeSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

void UFreezeStrikeSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	OnWorldBeginPlay_StartMissionSchedule(InWorld);
	OnWorldBeginPlay_ScheduleDebugStrike(InWorld);
}

void UFreezeStrikeSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearAllTimersForObject(this);
	}
	M_LoadHandles.Reset();
	Super::Deinitialize();
}

void UFreezeStrikeSubsystem::OnWorldBeginPlay_StartMissionSchedule(UWorld& InWorld)
{
	M_Schedule = FFreezeStrikeScheduleState();
	M_Schedule.StrikesAllowed = GetMissionStrikesAllowed(InWorld, M_Schedule.Seed);
	if (M_Schedule.StrikesAllowed <= 0)
	{
		// Not a mission on frozen ground: no timer, nothing loaded, nothing runs.
		return;
	}
	InWorld.GetTimerManager().SetTimer(
		M_ScheduleTimerHandle,
		FTimerDelegate::CreateUObject(this, &UFreezeStrikeSubsystem::TickSchedule),
		FreezeStrikeConstants::SchedulePollSeconds,
		true);
}

void UFreezeStrikeSubsystem::StartColdMortarBattery(AActor* ColdMortar)
{
	UWorld* World = GetWorld();
	if (not IsValid(ColdMortar) || not IsValid(World))
	{
		return;
	}

	const URTSGameInstance* GameInstance = FRTS_Statics::GetRTSGameInstance(this);
	M_ColdMortar = ColdMortar;
	bM_IsColdMortarBattery = true;
	M_Schedule = FFreezeStrikeScheduleState();
	// No count: the mortar fires until the player destroys it.
	M_Schedule.StrikesAllowed = MAX_int32;
	M_Schedule.Seed = IsValid(GameInstance) ? GameInstance->GetWorldMissionContext().OperationSeed : 0;
	World->GetTimerManager().SetTimer(
		M_ScheduleTimerHandle,
		FTimerDelegate::CreateUObject(this, &UFreezeStrikeSubsystem::TickSchedule),
		FreezeStrikeConstants::SchedulePollSeconds,
		true);
	UE_LOG(LogTemp, Display, TEXT("RTS_FREEZESTRIKE cold mortar battery started: first strike after %.0f s, then every %.0f s"),
	       GetScheduleTuning().FirstStrikeDelaySeconds, GetScheduleTuning().MinSecondsBetweenStrikes);
}

FFreezeStrikeScheduleTuning UFreezeStrikeSubsystem::GetScheduleTuning() const
{
	const UFreezeStrikeSettings* Settings = GetDefault<UFreezeStrikeSettings>();
	if (not bM_IsColdMortarBattery)
	{
		return FreezeStrikeConstants::MakeScheduleTuning(*Settings);
	}

	FFreezeStrikeScheduleTuning Tuning;
	Tuning.FirstStrikeDelaySeconds = Settings->MortarFirstStrikeDelaySeconds;
	Tuning.MinSecondsBetweenStrikes = Settings->MortarSecondsBetweenStrikes;
	Tuning.StrikeTimeJitterSeconds = Settings->MortarStrikeTimeJitterSeconds;
	return Tuning;
}

void UFreezeStrikeSubsystem::OnWorldBeginPlay_ScheduleDebugStrike(UWorld& InWorld)
{
#if !UE_BUILD_SHIPPING
	if (not FParse::Param(FCommandLine::Get(), FreezeStrikeConstants::DebugStrikeSwitch))
	{
		return;
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_FREEZESTRIKE debug strike scheduled in %.0f s of game time"),
	       GetDefault<UFreezeStrikeSettings>()->DebugStrikeDelaySeconds);
	// Headless runs: the game starts paused, and a paused world runs no timers. Only with its own switch.
	if (FParse::Param(FCommandLine::Get(), TEXT("FreezeStrikeDebugUnpause")))
	{
		constexpr float UnpauseAfterRealSeconds = 5.f;
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float)
		{
			UGameplayStatics::SetGamePaused(GetWorld(), false);
			return false;
		}), UnpauseAfterRealSeconds);
	}
	FTimerHandle DebugStrikeTimerHandle;
	InWorld.GetTimerManager().SetTimer(
		DebugStrikeTimerHandle,
		FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			FireDebugStrike();
		}),
		GetDefault<UFreezeStrikeSettings>()->DebugStrikeDelaySeconds,
		false);
#endif
}

int32 UFreezeStrikeSubsystem::GetMissionStrikesAllowed(const UWorld& InWorld, int32& OutSeed) const
{
	const UFreezeStrikeSettings* Settings = GetDefault<UFreezeStrikeSettings>();
	OutSeed = 0;
#if !UE_BUILD_SHIPPING
	int32 DebugStrikeCount = 0;
	if (FParse::Value(FCommandLine::Get(), FreezeStrikeConstants::DebugCountSwitch, DebugStrikeCount))
	{
		constexpr bool bTreatAsCampaignOperation = true;
		return FreezeStrikeRules::GetStrikesAllowed(DebugStrikeCount, bTreatAsCampaignOperation,
		                                            bTreatAsCampaignOperation, Settings->MaxStrikesPerMission);
	}
#endif
	const URTSGameInstance* GameInstance = FRTS_Statics::GetRTSGameInstance(&InWorld);
	if (not IsValid(GameInstance))
	{
		return 0;
	}
	const FWorldMissionContext MissionContext = GameInstance->GetWorldMissionContext();
	// The game instance keeps the context while the world map itself is loaded; strikes belong to the operation level.
	const FString LevelShortName = FPackageName::GetShortName(
		UWorld::RemovePIEPrefix(InWorld.GetOutermost()->GetName()));
	const bool bIsOperationLevel = MissionContext.OperationLevelShortName.IsEmpty()
		|| LevelShortName.Equals(MissionContext.OperationLevelShortName, ESearchCase::IgnoreCase);
	OutSeed = MissionContext.OperationSeed;
	return FreezeStrikeRules::GetStrikesAllowed(MissionContext.FreezeStrikeCount,
	                                            MissionContext.GetIsCampaignOperation(), bIsOperationLevel,
	                                            Settings->MaxStrikesPerMission);
}

void UFreezeStrikeSubsystem::TickSchedule()
{
	if (FreezeStrikeRules::GetIsScheduleSpent(M_Schedule))
	{
		StopSchedule();
		return;
	}
	// A dying mortar still exists as an actor; RTSIsValid treats it as dead.
	if (bM_IsColdMortarBattery && not RTSFunctionLibrary::RTSIsValidWeak(M_ColdMortar))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_FREEZESTRIKE cold mortar destroyed after %d strikes: battery silent"),
		       M_Schedule.StrikesFired);
		StopSchedule();
		return;
	}
	// The hangar before the mission is not mission time.
	if (FRTS_Statics::GetIsInPreGameHangar(this))
	{
		return;
	}
	const UFreezeStrikeSettings* Settings = GetDefault<UFreezeStrikeSettings>();
	M_Schedule.MissionSeconds += FreezeStrikeConstants::SchedulePollSeconds;
	if (not FreezeStrikeRules::GetShouldFireStrike(M_Schedule, GetScheduleTuning()))
	{
		return;
	}
	// The mortar on the map fires at the biggest group wherever it stands; the counted strikes wait for a worthy one.
	const bool bIgnoreClusterLimits = bM_IsColdMortarBattery;
	FVector TargetLocation = FVector::ZeroVector;
	if (not TryPickTarget(bIgnoreClusterLimits, FreezeStrikeConstants::FiringPlayer, TargetLocation)
		|| not FireStrikeAt(TargetLocation))
	{
		// The strike is kept for a later, better moment.
		M_Schedule.RetryNotBeforeMissionSeconds = M_Schedule.MissionSeconds + Settings->NoTargetRetrySeconds;
		return;
	}
	M_Schedule.StrikesFired++;
	M_Schedule.LastStrikeMissionSeconds = M_Schedule.MissionSeconds;
}

void UFreezeStrikeSubsystem::StopSchedule()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ScheduleTimerHandle);
	}
}

FFreezeStrikeOrder::FFreezeStrikeOrder()
	: FiringPlayer(FreezeStrikeConstants::FiringPlayer)
{
}

bool UFreezeStrikeSubsystem::TryPickStructureTarget(const int32 FiringPlayer, const TArray<FVector>& RecentTargets,
                                                    FVector& OutTargetLocation) const
{
	const UFreezeStrikeSettings* Settings = GetDefault<UFreezeStrikeSettings>();
	TArray<FFreezeStrikeTargetCandidate> Structures;
	CollectStructureCandidates(FiringPlayer, Structures);
	FFreezeStrikeStructureTuning Tuning;
	Tuning.StrikeRadius = Settings->StrikeRadius;
	Tuning.RecentTargetWeightFactor = Settings->RecentTargetWeightFactor;
	return FreezeStrikeRules::TryPickStructureTarget(Structures, RecentTargets, Tuning, OutTargetLocation);
}

bool UFreezeStrikeSubsystem::TryPickUnitTarget(const int32 FiringPlayer, FVector& OutTargetLocation) const
{
	// The mortar has nothing better to do: any group of units is worth the shell.
	constexpr bool bIgnoreClusterLimits = true;
	return TryPickTarget(bIgnoreClusterLimits, FiringPlayer, OutTargetLocation);
}

void UFreezeStrikeSubsystem::CollectStructureCandidates(const int32 FiringPlayer,
                                                        TArray<FFreezeStrikeTargetCandidate>& OutCandidates) const
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	const UFreezeStrikeSettings* Settings = GetDefault<UFreezeStrikeSettings>();
	const uint8 TargetPlayersMask = FRTSPlayers::GetHostileMask(FiringPlayer);
	for (TActorIterator<ABuildingExpansion> Structure(World); Structure; ++Structure)
	{
		if (not FreezeStrikeConstants::GetIsHostileStandingStructure(**Structure, TargetPlayersMask))
		{
			continue;
		}
		const bool bIsDefense = Structure->GetIsFieldDefense() || not Structure->GetTurrets().IsEmpty();
		OutCandidates.Add(FreezeStrikeConstants::MakeTargetCandidate(
			**Structure, bIsDefense ? Settings->DefenseTargetWeight : Settings->StructureTargetWeight));
	}

	const UGameUnitManager* GameUnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(GameUnitManager))
	{
		return;
	}
	// The HQ and every other truck that stands as a building.
	const TArray<ATankMaster*> Vehicles = GameUnitManager->GetTanksOfPlayers(TargetPlayersMask);
	for (const ATankMaster* Vehicle : Vehicles)
	{
		if (not IsValid(Vehicle)
			|| FreezeStrikeConstants::GetVehicleKind(*Vehicle) != EFreezeStrikeUnitKind::DeployedBuilding)
		{
			continue;
		}
		OutCandidates.Add(FreezeStrikeConstants::MakeTargetCandidate(*Vehicle, Settings->StructureTargetWeight));
	}
}

bool UFreezeStrikeSubsystem::TryPickTarget(const bool bIgnoreClusterLimits, const int32 FiringPlayer,
                                           FVector& OutTargetLocation) const
{
	const UGameUnitManager* GameUnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(GameUnitManager))
	{
		return false;
	}
	const UFreezeStrikeSettings* Settings = GetDefault<UFreezeStrikeSettings>();
	TArray<FFreezeStrikeTargetCandidate> Candidates;
	CollectTargetCandidates(*GameUnitManager, FiringPlayer, Candidates);

	FFreezeStrikeTargetTuning Tuning;
	Tuning.StrikeRadius = Settings->StrikeRadius;
	if (bIgnoreClusterLimits)
	{
		return FreezeStrikeRules::TryPickTargetCluster(Candidates, Tuning, OutTargetLocation);
	}
	Tuning.MinClusterWeight = Settings->MinClusterWeight;
	Tuning.HqSafeRadius = Settings->HqSafeRadius;
	const ANomadicVehicle* PlayerHq = GameUnitManager->GetPlayerHQ();
	Tuning.bHasHq = IsValid(PlayerHq);
	Tuning.HqLocation = Tuning.bHasHq ? PlayerHq->GetActorLocation() : FVector::ZeroVector;
	return FreezeStrikeRules::TryPickTargetCluster(Candidates, Tuning, OutTargetLocation);
}

void UFreezeStrikeSubsystem::CollectTargetCandidates(const UGameUnitManager& GameUnitManager,
                                                     const int32 FiringPlayer,
                                                     TArray<FFreezeStrikeTargetCandidate>& OutCandidates) const
{
	const UFreezeStrikeSettings* Settings = GetDefault<UFreezeStrikeSettings>();
	const uint8 TargetPlayersMask = FRTSPlayers::GetHostileMask(FiringPlayer);
	const TArray<ATankMaster*> Vehicles = GameUnitManager.GetTanksOfPlayers(TargetPlayersMask);
	for (const ATankMaster* Vehicle : Vehicles)
	{
		// A deployed building is neither frozen nor a reason to fire.
		if (not IsValid(Vehicle)
			|| FreezeStrikeConstants::GetVehicleKind(*Vehicle) != EFreezeStrikeUnitKind::Vehicle)
		{
			continue;
		}
		OutCandidates.Add(FreezeStrikeConstants::MakeTargetCandidate(*Vehicle, Settings->VehicleTargetWeight));
	}
	const TArray<ASquadUnit*> Soldiers = GameUnitManager.GetSquadUnitsOfPlayers(TargetPlayersMask);
	for (const ASquadUnit* Soldier : Soldiers)
	{
		if (not IsValid(Soldier))
		{
			continue;
		}
		OutCandidates.Add(FreezeStrikeConstants::MakeTargetCandidate(*Soldier, Settings->SoldierTargetWeight));
	}
}

bool UFreezeStrikeSubsystem::FireDebugStrike()
{
	constexpr bool bIgnoreClusterLimits = true;
	FVector TargetLocation = FVector::ZeroVector;
	if (not TryPickTarget(bIgnoreClusterLimits, FreezeStrikeConstants::FiringPlayer, TargetLocation)
		&& not TryGetDebugFallbackTarget(TargetLocation))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_FREEZESTRIKE debug strike found no target"));
		return false;
	}
	return FireStrikeAt(TargetLocation);
}

bool UFreezeStrikeSubsystem::TryGetDebugFallbackTarget(FVector& OutTargetLocation) const
{
	const UGameUnitManager* GameUnitManager = FRTS_Statics::GetGameUnitManager(this);
	const ANomadicVehicle* PlayerHq = IsValid(GameUnitManager) ? GameUnitManager->GetPlayerHQ() : nullptr;
	if (IsValid(PlayerHq))
	{
		OutTargetLocation = PlayerHq->GetActorLocation();
		return true;
	}
	const UWorld* World = GetWorld();
	const APlayerController* PlayerController = IsValid(World) ? World->GetFirstPlayerController() : nullptr;
	const APawn* CameraPawn = IsValid(PlayerController) ? PlayerController->GetPawn() : nullptr;
	if (not IsValid(CameraPawn))
	{
		return false;
	}
	// FireStrikeAt drops the location onto the landscape under the camera.
	OutTargetLocation = CameraPawn->GetActorLocation();
	return true;
}

bool UFreezeStrikeSubsystem::FireStrikeAt(const FVector& TargetLocation, const FFreezeStrikeOrder& Order)
{
	// A client fires no freeze strike: false is the answer of a strike that could not start.
	if (FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		return false;
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_FREEZESTRIKE warning at (%.0f, %.0f, %.0f)"), TargetLocation.X, TargetLocation.Y,
	       TargetLocation.Z);
	if (not IsValid(GetWorld()))
	{
		return false;
	}
	FVector GroundZero = TargetLocation;
	GlobalAbilityHelpers::TryFindGroundLocation(this, TargetLocation, GroundZero);

	const FRadixiteNukeVisuals Visuals = FreezeStrikeConstants::MakeStrikeActorVisuals(
		*GetDefault<UFreezeStrikeSettings>());
	const TArray<FSoftObjectPath> AssetsToLoad = FreezeStrikeConstants::GetAssetsToLoad(Visuals);
	PlayWarningVoiceLine();
	if (AssetsToLoad.IsEmpty())
	{
		// Every asset slot was emptied: the strike still lands, unseen.
		OnStrikeAssetsLoaded(GroundZero, Visuals, Order);
		return true;
	}
	TWeakObjectPtr<UFreezeStrikeSubsystem> WeakThis(this);
	M_LoadHandles.Add(UAssetManager::GetStreamableManager().RequestAsyncLoad(
		AssetsToLoad,
		FStreamableDelegate::CreateLambda([WeakThis, GroundZero, Visuals, Order]()
		{
			if (WeakThis.IsValid())
			{
				WeakThis->OnStrikeAssetsLoaded(GroundZero, Visuals, Order);
			}
		})));
	return true;
}

void UFreezeStrikeSubsystem::OnStrikeAssetsLoaded(const FVector& GroundZero, const FRadixiteNukeVisuals& Visuals,
                                                  const FFreezeStrikeOrder& Order)
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	const UFreezeStrikeSettings* Settings = GetDefault<UFreezeStrikeSettings>();
	// The effect does not depend on the actor: a strike whose visuals failed to spawn still lands.
	ScheduleStrikeEffect(GroundZero, Order);
	ARadixiteNuke* StrikeActor = World->SpawnActor<ARadixiteNuke>(ARadixiteNuke::StaticClass(), GroundZero,
	                                                              FRotator::ZeroRotator);
	if (not IsValid(StrikeActor))
	{
		return;
	}
	StrikeActor->StartNuke(GroundZero, Settings->StrikeRadius,
	                       Settings->StrikeRadius * Settings->WarningInnerMarkerFraction,
	                       FreezeStrikeConstants::MakeStrikeActorSettings(*Settings), Visuals,
	                       static_cast<uint8>(Order.FiringPlayer));
	// The actor never removes itself; its end is the end of the iced ground.
	StrikeActor->SetLifeSpan(Settings->WarningSeconds
		+ FMath::Max(Settings->IcedGroundSeconds, FreezeStrikeConstants::MinSecondsAfterLanding));
}

void UFreezeStrikeSubsystem::ScheduleStrikeEffect(const FVector& GroundZero, const FFreezeStrikeOrder& Order)
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	FTimerHandle EffectTimerHandle;
	World->GetTimerManager().SetTimer(
		EffectTimerHandle,
		FTimerDelegate::CreateWeakLambda(this, [this, GroundZero, Order]()
		{
			ApplyStrikeEffect(GroundZero, Order);
		}),
		GetDefault<UFreezeStrikeSettings>()->WarningSeconds + FreezeStrikeConstants::EffectAfterLandingSeconds,
		false);
}

void UFreezeStrikeSubsystem::ApplyStrikeEffect(const FVector& GroundZero, const FFreezeStrikeOrder& Order) const
{
	const UGameUnitManager* GameUnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(GameUnitManager))
	{
		return;
	}
	FreezeVehiclesInStrike(*GameUnitManager, GroundZero, Order.FiringPlayer);
	DamageSoldiersInStrike(*GameUnitManager, GroundZero, Order.FiringPlayer);
	if (Order.bAffectsStructures)
	{
		AffectStructuresInStrike(GroundZero, Order.FiringPlayer);
	}
	// For headless checks: the strike landed and its effect was applied.
	UE_LOG(LogTemp, Display, TEXT("RTS_FREEZESTRIKE landed at (%.0f, %.0f, %.0f)"), GroundZero.X, GroundZero.Y,
	       GroundZero.Z);
}

void UFreezeStrikeSubsystem::FreezeVehiclesInStrike(const UGameUnitManager& GameUnitManager,
                                                    const FVector& GroundZero, const int32 FiringPlayer) const
{
	const UFreezeStrikeSettings* Settings = GetDefault<UFreezeStrikeSettings>();
	const uint8 TargetPlayersMask = FRTSPlayers::GetHostileMask(FiringPlayer);
	// A copy: freezing idles the vehicle, and nothing it calls back into may change the list being walked.
	const TArray<ATankMaster*> Vehicles = GameUnitManager.GetTanksOfPlayers(TargetPlayersMask);
	for (ATankMaster* Vehicle : Vehicles)
	{
		if (not IsValid(Vehicle))
		{
			continue;
		}
		const FVector VehicleLocation = Vehicle->GetActorLocation();
		const EFreezeStrikeUnitEffect Effect = FreezeStrikeRules::GetUnitEffect(
			FreezeStrikeConstants::GetVehicleKind(*Vehicle),
			FreezeStrikeRules::GetIsInsideStrike(VehicleLocation, GroundZero, Settings->StrikeRadius));
		const float FreezeSeconds = FreezeStrikeRules::GetVehicleFreezeSeconds(
			VehicleLocation, GroundZero, Settings->StrikeRadius, Settings->VehicleFreezeSeconds,
			Settings->EdgeFreezeFraction);
		if (Effect != EFreezeStrikeUnitEffect::FreezeInPlace || FreezeSeconds <= 0.f)
		{
			continue;
		}
		UBehaviourComp* BehaviourComponent = Vehicle->FindComponentByClass<UBehaviourComp>();
		if (not IsValid(BehaviourComponent))
		{
			continue;
		}
		BehaviourComponent->AddBehaviourWithDuration(UBehVehicleFrozen::StaticClass(), FreezeSeconds);
	}
}

void UFreezeStrikeSubsystem::DamageSoldiersInStrike(const UGameUnitManager& GameUnitManager,
                                                    const FVector& GroundZero, const int32 FiringPlayer) const
{
	const UFreezeStrikeSettings* Settings = GetDefault<UFreezeStrikeSettings>();
	AActor* DamageCauser = GetDamageCauser(FiringPlayer);
	if (Settings->InfantryDamage <= 0.f || not IsValid(DamageCauser))
	{
		return;
	}
	const uint8 TargetPlayersMask = FRTSPlayers::GetHostileMask(FiringPlayer);
	FRTSBlastDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBlastDamageEvent(ERTSDamageType::Kinetic, GroundZero);
	// A copy: a soldier that dies leaves the manager's own list while it is walked.
	const TArray<ASquadUnit*> Soldiers = GameUnitManager.GetSquadUnitsOfPlayers(TargetPlayersMask);
	for (ASquadUnit* Soldier : Soldiers)
	{
		if (not IsValid(Soldier))
		{
			continue;
		}
		const EFreezeStrikeUnitEffect Effect = FreezeStrikeRules::GetUnitEffect(
			EFreezeStrikeUnitKind::Soldier,
			FreezeStrikeRules::GetIsInsideStrike(Soldier->GetActorLocation(), GroundZero, Settings->StrikeRadius));
		if (Effect != EFreezeStrikeUnitEffect::Damage)
		{
			continue;
		}
		AActor& SoldierActor = *Soldier;
		SoldierActor.TakeDamage(Settings->InfantryDamage, DamageEvent, DamageCauser->GetInstigatorController(),
		                        DamageCauser);
	}
}

void UFreezeStrikeSubsystem::AffectStructuresInStrike(const FVector& GroundZero, const int32 FiringPlayer) const
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	const UFreezeStrikeSettings* Settings = GetDefault<UFreezeStrikeSettings>();
	const uint8 TargetPlayersMask = FRTSPlayers::GetHostileMask(FiringPlayer);
	// Collected first: a structure that dies of the damage leaves the world while it is walked.
	TArray<ABuildingExpansion*> StructuresInStrike;
	for (TActorIterator<ABuildingExpansion> Structure(World); Structure; ++Structure)
	{
		if (FreezeStrikeConstants::GetIsHostileStandingStructure(**Structure, TargetPlayersMask)
			&& FreezeStrikeRules::GetIsInsideStrike(Structure->GetActorLocation(), GroundZero, Settings->StrikeRadius))
		{
			StructuresInStrike.Add(*Structure);
		}
	}

	int32 DefensesFrozen = 0;
	int32 StructuresDamaged = 0;
	for (ABuildingExpansion* Structure : StructuresInStrike)
	{
		DefensesFrozen += AffectStructuresInStrike_FreezeDefense(*Structure) ? 1 : 0;
		StructuresDamaged += AffectStructuresInStrike_Damage(*Structure, GroundZero, FiringPlayer) ? 1 : 0;
	}
	// For headless checks: what the strike did to the structures it covered.
	UE_LOG(LogTemp, Display, TEXT("RTS_FREEZESTRIKE structures inStrike=%d defensesFrozen=%d damaged=%d"),
	       StructuresInStrike.Num(), DefensesFrozen, StructuresDamaged);
}

bool UFreezeStrikeSubsystem::AffectStructuresInStrike_FreezeDefense(ABuildingExpansion& Defense) const
{
	const UFreezeStrikeSettings* Settings = GetDefault<UFreezeStrikeSettings>();
	const TArray<ACPPTurretsMaster*> Turrets = Defense.GetTurrets();
	if (Settings->DefenseFreezeSeconds <= 0.f || Turrets.IsEmpty())
	{
		return false;
	}
	for (ACPPTurretsMaster* Turret : Turrets)
	{
		if (IsValid(Turret))
		{
			Turret->DisableTurret();
		}
	}
	TWeakObjectPtr<ABuildingExpansion> WeakDefense(&Defense);
	FTimerHandle ThawTimerHandle;
	GetWorld()->GetTimerManager().SetTimer(
		ThawTimerHandle,
		FTimerDelegate::CreateWeakLambda(this, [WeakDefense]()
		{
			// A defense that was destroyed or taken down while frozen keeps its guns off.
			if (not WeakDefense.IsValid() || not WeakDefense->IsUnitAlive() || not WeakDefense->GetIsStanding())
			{
				return;
			}
			for (ACPPTurretsMaster* Turret : WeakDefense->GetTurrets())
			{
				if (IsValid(Turret))
				{
					constexpr bool bUseLastTarget = false;
					Turret->SetAutoEngageTargets(bUseLastTarget);
				}
			}
		}),
		Settings->DefenseFreezeSeconds,
		false);
	return true;
}

bool UFreezeStrikeSubsystem::AffectStructuresInStrike_Damage(ABuildingExpansion& Structure,
                                                             const FVector& GroundZero,
                                                             const int32 FiringPlayer) const
{
	const UFreezeStrikeSettings* Settings = GetDefault<UFreezeStrikeSettings>();
	const UHealthComponent* HealthComponent = Structure.GetHealthComponent();
	AActor* DamageCauser = GetDamageCauser(FiringPlayer);
	if (Settings->StructureDamageHealthFraction <= 0.f || not IsValid(HealthComponent) || not IsValid(DamageCauser))
	{
		return false;
	}
	FRTSBlastDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBlastDamageEvent(ERTSDamageType::Kinetic, GroundZero);
	const float Damage = HealthComponent->GetMaxHealth() * Settings->StructureDamageHealthFraction;
	AActor& StructureActor = Structure;
	StructureActor.TakeDamage(Damage, DamageEvent, DamageCauser->GetInstigatorController(), DamageCauser);
	return true;
}

AActor* UFreezeStrikeSubsystem::GetDamageCauser(const int32 FiringPlayer) const
{
	AEnemyController* EnemyController = FRTS_Statics::GetEnemyControllerForPlayer(this, FiringPlayer);
	if (IsValid(EnemyController))
	{
		return EnemyController;
	}
	return FRTS_Statics::GetRTSController(this);
}

void UFreezeStrikeSubsystem::PlayWarningVoiceLine() const
{
	const UFreezeStrikeSettings* Settings = GetDefault<UFreezeStrikeSettings>();
	if (Settings->WarningVoiceLines.IsEmpty())
	{
		// No lines recorded yet: the ring is the warning.
		return;
	}
	const int32 LineIndex = FMath::RandRange(0, Settings->WarningVoiceLines.Num() - 1);
	USoundBase* VoiceLine = Settings->WarningVoiceLines[LineIndex].LoadSynchronous();
	UPlayerPortraitManager* PortraitManager = FRTS_Statics::GetPlayerPortraitManager(this);
	if (not IsValid(VoiceLine) || not IsValid(PortraitManager))
	{
		return;
	}
	PortraitManager->PlayPortrait(Settings->WarningPortraitType, VoiceLine);
}
