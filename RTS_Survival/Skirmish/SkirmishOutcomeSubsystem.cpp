// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishOutcomeSubsystem.h"

#include "EngineUtils.h"
// The enemy controller headers are not self-contained: these engine types must come first when this file compiles alone.
#include "AI/Navigation/NavigationTypes.h"
#include "Engine/World.h"
#include "Sound/SoundAttenuation.h"
#include "TimerManager.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailPlayerHQComponent.h"
#include "RTS_Survival/Audio/RTSVoiceLines/RTSVoicelines.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishConstructionComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Missions/Defeat/RTSDefeatType.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/PlayerAudioController/PlayerAudioController.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Types/MovePlayerCameraTypes.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "SkirmishMatchSubsystem.h"
#include "SkirmishSetupTypes.h"

DEFINE_LOG_CATEGORY_STATIC(LogSkirmishOutcome, Log, All);

namespace SkirmishOutcomeConstants
{
	constexpr float CheckIntervalSeconds = 1.f;
	// Production must stay gone this long: a ZIL turning into an outpost, a truck packing up or an async spawn can
	// leave a player without production for a moment.
	constexpr double KnockoutConfirmSeconds = 3.0;
	// A player that never owned production is judged after this long anyway, so a match cannot stall on it.
	constexpr double UnarmedKnockoutSeconds = 240.0;
	// Between a knockout and the first explosion of the knocked-out player's leftovers.
	constexpr float SelfDestructWarningSeconds = 10.f;
	constexpr float ChainStepSeconds = 0.25f;
	constexpr int32 DestroyedPerStep = 2;
	// Late arrivals (trainer spawns, air drops) join the chain at each rescan.
	constexpr double ChainRescanSeconds = 2.0;
	// Rescans that must find nothing before a chain ends.
	constexpr int32 EmptyRescansToFinish = 2;
	// A chain stops after this long even if something survives (an invulnerable unit).
	constexpr double ChainMaxSeconds = 120.0;
	constexpr float KillDamage = 10000000.f;
	constexpr float CameraPanSeconds = 2.f;
	// Between the final knockout and the end screen: the pan, the announcer and (victory) the last chain play first.
	constexpr float VictoryScreenDelaySeconds = 6.f;
	constexpr float DefeatScreenDelaySeconds = 5.f;
}

namespace SkirmishOutcomePrivate
{
	bool IsSovietProductionType(const EBuildingExpansionType Type)
	{
		switch (Type)
		{
		case EBuildingExpansionType::BTX_RusAssemblyYard:
		case EBuildingExpansionType::BTX_RusBarracks:
		case EBuildingExpansionType::BTX_RusFactory:
		case EBuildingExpansionType::BTX_RusPlatformFactory:
		case EBuildingExpansionType::BTX_RusIndustrialRefinery:
		case EBuildingExpansionType::BTX_RusResearchCenter:
		case EBuildingExpansionType::BTX_RusConstructionCrane:
		case EBuildingExpansionType::BTX_RusAirControlTower:
		case EBuildingExpansionType::BTX_RusAirDropField:
			return true;
		default:
			return false;
		}
	}

	/** @return Whether the expansion exists in the world: placeholders of an owner's slots are not buildings yet. */
	bool IsPlacedExpansion(const ABuildingExpansion& Expansion)
	{
		switch (Expansion.GetBuildingExpansionStatus())
		{
		case EBuildingExpansionStatus::BXS_NotUnlocked:
		case EBuildingExpansionStatus::BXS_UnlockedButNotBuild:
		case EBuildingExpansionStatus::BXS_LookingForPlacement:
			return false;
		default:
			return true;
		}
	}

	int32 GetOwningPlayer(const AActor& Actor)
	{
		const URTSComponent* RTS = Actor.FindComponentByClass<URTSComponent>();
		return IsValid(RTS) ? RTS->GetOwningPlayer() : INDEX_NONE;
	}

	bool IsGermanHQ(const AActor& Actor)
	{
		if (not Actor.IsA<ANomadicVehicle>())
		{
			return false;
		}
		const URTSComponent* RTS = Actor.FindComponentByClass<URTSComponent>();
		const bool bIsShieldRailHQ = Actor.FindComponentByClass<UShieldRailPlayerHQComponent>() != nullptr;
		return bIsShieldRailHQ ||
			(IsValid(RTS) && RTS->GetSubtypeAsNomadicSubtype() == ENomadicSubtype::Nomadic_GerHq);
	}
}

bool USkirmishOutcomeSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void USkirmishOutcomeSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_CheckTimer);
		World->GetTimerManager().ClearTimer(M_ChainTimer);
		World->GetTimerManager().ClearTimer(M_EndScreenTimer);
	}
	Super::Deinitialize();
}

double USkirmishOutcomeSubsystem::GetNow() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetTimeSeconds() : 0.0;
}

void USkirmishOutcomeSubsystem::StartWatchingResolvedPlayers(const TArray<FSkirmishResolvedPlayer>& Players)
{
	TArray<FSkirmishOutcomePlayerSetup> Setups;
	for (const FSkirmishResolvedPlayer& Player : Players)
	{
		FSkirmishOutcomePlayerSetup& Setup = Setups.AddDefaulted_GetRef();
		Setup.Player = Player.Player;
		Setup.Team = Player.RelationTeam;
		Setup.bIsHuman = Player.bIsHuman;
	}
	StartWatching(Setups);
}

void USkirmishOutcomeSubsystem::StartWatchingForNetwork(const TArray<FSkirmishResolvedPlayer>& Players,
                                                        TFunction<void(const TArray<int32>&)> OnKnockedOut)
{
	M_OnKnockedOut = MoveTemp(OnKnockedOut);
	StartWatchingResolvedPlayers(Players);
}

void USkirmishOutcomeSubsystem::Forfeit(const int32 Player)
{
	FWatchedPlayer* const Watched = FindWatchedPlayer(Player);
	if (M_Outcome != ESkirmishOutcome::Running || not Watched || Watched->bKnockedOut)
	{
		return;
	}
	KnockOut(*Watched);
	EvaluateMatchEnd({Player});
}

void USkirmishOutcomeSubsystem::StartWatching(const TArray<FSkirmishOutcomePlayerSetup>& Players)
{
	UWorld* World = GetWorld();
	if (not World || M_Outcome == ESkirmishOutcome::Victory || M_Outcome == ESkirmishOutcome::Defeat)
	{
		return;
	}
	if (not Players.ContainsByPredicate([](const FSkirmishOutcomePlayerSetup& Setup) { return Setup.bIsHuman; }))
	{
		RTSFunctionLibrary::ReportError(TEXT("Skirmish outcome: no human among the watched players; nothing is judged."));
		return;
	}
	M_Players.Reset();
	for (const FSkirmishOutcomePlayerSetup& Setup : Players)
	{
		M_Players.AddDefaulted_GetRef().Setup = Setup;
		UE_LOG(LogSkirmishOutcome, Display, TEXT("RTS_SKIRMISH_OUTCOME watch player=%d team=%d human=%d"),
		       Setup.Player, Setup.Team, Setup.bIsHuman ? 1 : 0);
	}
	M_Outcome = ESkirmishOutcome::Running;
	M_WatchStartedAt = GetNow();
	World->GetTimerManager().SetTimer(M_CheckTimer, this, &USkirmishOutcomeSubsystem::CheckPlayers,
	                                  SkirmishOutcomeConstants::CheckIntervalSeconds, true);
}

USkirmishOutcomeSubsystem::FWatchedPlayer* USkirmishOutcomeSubsystem::FindWatchedPlayer(const int32 Player)
{
	return M_Players.FindByPredicate([Player](const FWatchedPlayer& Watched) { return Watched.Setup.Player == Player; });
}

const USkirmishOutcomeSubsystem::FWatchedPlayer* USkirmishOutcomeSubsystem::FindWatchedPlayer(const int32 Player) const
{
	return M_Players.FindByPredicate([Player](const FWatchedPlayer& Watched) { return Watched.Setup.Player == Player; });
}

bool USkirmishOutcomeSubsystem::GetIsPlayerKnockedOut(const int32 Player) const
{
	const FWatchedPlayer* Watched = FindWatchedPlayer(Player);
	return Watched && Watched->bKnockedOut;
}

bool USkirmishOutcomeSubsystem::GetIsPlayerArmed(const int32 Player) const
{
	const FWatchedPlayer* Watched = FindWatchedPlayer(Player);
	return Watched && Watched->bArmed;
}

bool USkirmishOutcomeSubsystem::GetIsSelfDestructRunning(const int32 Player) const
{
	return M_Chains.ContainsByPredicate([Player](const FSelfDestructChain& Chain) { return Chain.Player == Player; });
}

bool USkirmishOutcomeSubsystem::GetIsProductionAsset(AActor* Actor)
{
	using namespace SkirmishOutcomePrivate;
	if (not RTSFunctionLibrary::RTSIsValid(Actor))
	{
		return false;
	}
	// Every German base building is a nomadic vehicle; packed or deployed, it can (re)build the base.
	if (Actor->IsA<ANomadicVehicle>() || Actor->ActorHasTag(SkirmishConstruction::ExpansionTruckTag))
	{
		return true;
	}
	const ABuildingExpansion* Expansion = Cast<ABuildingExpansion>(Actor);
	if (not Expansion || not IsPlacedExpansion(*Expansion))
	{
		return false;
	}
	return Expansion->ActorHasTag(SkirmishConstruction::OutpostTag)
		|| IsSovietProductionType(Expansion->GetBuildingExpansionType());
}

TArray<AActor*> USkirmishOutcomeSubsystem::GetProductionAssets(const int32 Player) const
{
	TArray<AActor*> Assets;
	const UGameUnitManager* Units = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(Units) || Player < 0 || Player > MAX_uint8)
	{
		return Assets;
	}
	const uint8 PlayerId = static_cast<uint8>(Player);
	for (ATankMaster* Tank : Units->GetPlayerTanks(PlayerId))
	{
		if (GetIsProductionAsset(Tank))
		{
			Assets.Add(Tank);
		}
	}
	for (ABuildingExpansion* Expansion : Units->GetPlayerBxps(PlayerId))
	{
		if (GetIsProductionAsset(Expansion))
		{
			Assets.Add(Expansion);
		}
	}
	return Assets;
}

TArray<AActor*> USkirmishOutcomeSubsystem::GetLivingOwnedActors(const int32 Player) const
{
	TArray<AActor*> Owned;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		AActor* Actor = *It;
		if (SkirmishOutcomePrivate::GetOwningPlayer(*Actor) != Player
			|| not IsValid(Actor->FindComponentByClass<UHealthComponent>())
			|| not RTSFunctionLibrary::RTSIsValid(Actor))
		{
			continue;
		}
		Owned.Add(Actor);
	}
	return Owned;
}

void USkirmishOutcomeSubsystem::CheckPlayers()
{
	if (M_Outcome != ESkirmishOutcome::Running)
	{
		return;
	}
	const double Now = GetNow();
	// Several players can fall in one check (the unarmed fallback judges every never-armed player at once).
	TArray<int32> KnockedOutNow;
	for (FWatchedPlayer& Watched : M_Players)
	{
		if (Watched.bKnockedOut)
		{
			continue;
		}
		UpdatePlayer(Watched, Now);
		if (Watched.bKnockedOut)
		{
			KnockedOutNow.Add(Watched.Setup.Player);
		}
	}
	if (KnockedOutNow.Num() > 0)
	{
		EvaluateMatchEnd(KnockedOutNow);
	}
}

void USkirmishOutcomeSubsystem::UpdatePlayer(FWatchedPlayer& Watched, const double Now)
{
	const TArray<AActor*> Production = GetProductionAssets(Watched.Setup.Player);
	if (Production.Num() > 0)
	{
		if (not Watched.bArmed)
		{
			UE_LOG(LogSkirmishOutcome, Display, TEXT("RTS_SKIRMISH_OUTCOME armed player=%d production=%d after=%.0fs"),
			       Watched.Setup.Player, Production.Num(), Now - M_WatchStartedAt);
		}
		Watched.bArmed = true;
		Watched.EmptySince = -1.0;
		// With one piece left this is where the last one falls; with several any of them will do.
		Watched.LastProductionLocation = Production[0]->GetActorLocation();
		Watched.bHasLastProductionLocation = true;
		Watched.bLastProductionWasHQ = Production.Num() == 1 && SkirmishOutcomePrivate::IsGermanHQ(*Production[0]);
		return;
	}
	if (not Watched.bArmed && Now - M_WatchStartedAt < SkirmishOutcomeConstants::UnarmedKnockoutSeconds)
	{
		return;
	}
	if (Watched.EmptySince < 0.0)
	{
		Watched.EmptySince = Now;
		return;
	}
	if (Now - Watched.EmptySince >= SkirmishOutcomeConstants::KnockoutConfirmSeconds)
	{
		KnockOut(Watched);
	}
}

void USkirmishOutcomeSubsystem::KnockOut(FWatchedPlayer& Watched)
{
	Watched.bKnockedOut = true;
	UE_LOG(LogSkirmishOutcome, Display,
	       TEXT("RTS_SKIRMISH_OUTCOME knockout player=%d team=%d human=%d armed=%d at=(%.0f,%.0f,%.0f) after=%.0fs"),
	       Watched.Setup.Player, Watched.Setup.Team, Watched.Setup.bIsHuman ? 1 : 0, Watched.bArmed ? 1 : 0,
	       Watched.LastProductionLocation.X, Watched.LastProductionLocation.Y, Watched.LastProductionLocation.Z,
	       GetNow() - M_WatchStartedAt);
	if (not Watched.Setup.bIsHuman)
	{
		StopAIController(Watched.Setup.Player);
	}
}

void USkirmishOutcomeSubsystem::StopAIController(const int32 Player) const
{
	TArray<ASkirmishEnemyController*> Controllers;
	for (TActorIterator<ASkirmishEnemyController> It(GetWorld()); It; ++It)
	{
		if (It->GetControlledPlayer() == Player)
		{
			Controllers.Add(*It);
		}
	}
	for (ASkirmishEnemyController* Controller : Controllers)
	{
		UE_LOG(LogSkirmishOutcome, Display, TEXT("RTS_SKIRMISH_OUTCOME removed controller %s (player %d)"),
		       *Controller->GetName(), Player);
		Controller->Destroy();
	}
}

void USkirmishOutcomeSubsystem::EvaluateMatchEnd(const TArray<int32>& KnockedOutNow)
{
	using namespace SkirmishOutcomeConstants;
	if (M_OnKnockedOut)
	{
		for (const int32 Player : KnockedOutNow)
		{
			StartSelfDestruct(Player, SelfDestructWarningSeconds);
		}
		M_OnKnockedOut(KnockedOutNow);
		return;
	}
	const FWatchedPlayer* Human = M_Players.FindByPredicate([](const FWatchedPlayer& Watched)
	{
		return Watched.Setup.bIsHuman;
	});
	if (not Human)
	{
		return;
	}
	if (Human->bKnockedOut)
	{
		// The human's knockout decides the match whatever else fell in the same check.
		BeginMatchEnd(false, *Human);
		return;
	}
	const bool bEnemyLeft = M_Players.ContainsByPredicate([Human](const FWatchedPlayer& Watched)
	{
		return not Watched.bKnockedOut && Watched.Setup.Team != Human->Setup.Team;
	});
	// The final knockout: no warning, the leftovers go while the camera looks on.
	const float Delay = bEnemyLeft ? SelfDestructWarningSeconds : 0.f;
	const FWatchedPlayer* Focus = nullptr;
	for (const int32 Player : KnockedOutNow)
	{
		StartSelfDestruct(Player, Delay);
		const FWatchedPlayer* Watched = FindWatchedPlayer(Player);
		// The camera goes to a fallen enemy rather than a fallen ally.
		if (Watched && (not Focus || Watched->Setup.Team != Human->Setup.Team))
		{
			Focus = Watched;
		}
	}
	if (not bEnemyLeft && Focus)
	{
		BeginMatchEnd(true, *Focus);
	}
}

void USkirmishOutcomeSubsystem::StartSelfDestruct(const int32 Player, const float DelaySeconds)
{
	if (GetIsSelfDestructRunning(Player))
	{
		return;
	}
	FSelfDestructChain& Chain = M_Chains.AddDefaulted_GetRef();
	Chain.Player = Player;
	Chain.StartedAt = GetNow() + DelaySeconds;
	Chain.NextRescanAt = Chain.StartedAt;
	UE_LOG(LogSkirmishOutcome, Display, TEXT("RTS_SKIRMISH_OUTCOME self_destruct player=%d in=%.0fs owned=%d"),
	       Player, DelaySeconds, GetLivingOwnedActors(Player).Num());
	ScheduleChainTick();
}

void USkirmishOutcomeSubsystem::ScheduleChainTick()
{
	UWorld* World = GetWorld();
	if (World && not World->GetTimerManager().IsTimerActive(M_ChainTimer))
	{
		World->GetTimerManager().SetTimer(M_ChainTimer, this, &USkirmishOutcomeSubsystem::TickChains,
		                                  SkirmishOutcomeConstants::ChainStepSeconds, true);
	}
}

void USkirmishOutcomeSubsystem::RescanChain(FSelfDestructChain& Chain, const double Now) const
{
	Chain.NextRescanAt = Now + SkirmishOutcomeConstants::ChainRescanSeconds;
	TArray<AActor*> Owned = GetLivingOwnedActors(Chain.Player);
	if (Owned.Num() == 0)
	{
		++Chain.EmptyRescans;
		return;
	}
	Chain.EmptyRescans = 0;
	// The chain spreads out from where the player's base fell.
	const FWatchedPlayer* Watched = FindWatchedPlayer(Chain.Player);
	const FVector Origin = Watched ? Watched->LastProductionLocation : FVector::ZeroVector;
	Owned.Sort([&Origin](const AActor& A, const AActor& B)
	{
		return FVector::DistSquared2D(A.GetActorLocation(), Origin) < FVector::DistSquared2D(B.GetActorLocation(), Origin);
	});
	Chain.Pending.Reset();
	for (AActor* Actor : Owned)
	{
		Chain.Pending.Add(Actor);
	}
}

void USkirmishOutcomeSubsystem::TickChains()
{
	using namespace SkirmishOutcomeConstants;
	const double Now = GetNow();
	for (int32 Index = M_Chains.Num() - 1; Index >= 0; --Index)
	{
		FSelfDestructChain& Chain = M_Chains[Index];
		if (Now < Chain.StartedAt)
		{
			continue;
		}
		if (Now >= Chain.NextRescanAt)
		{
			RescanChain(Chain, Now);
		}
		int32 DestroyedThisStep = 0;
		while (DestroyedThisStep < DestroyedPerStep && Chain.Pending.Num() > 0)
		{
			AActor* Actor = Chain.Pending[0].Get();
			Chain.Pending.RemoveAt(0);
			// Somebody else can have taken a gun over since the last scan.
			if (not RTSFunctionLibrary::RTSIsValid(Actor) || SkirmishOutcomePrivate::GetOwningPlayer(*Actor) != Chain.Player)
			{
				continue;
			}
			DestroyForSelfDestruct(*Actor);
			++DestroyedThisStep;
			++Chain.Destroyed;
		}
		const bool bFinished = Chain.Pending.Num() == 0 && Chain.EmptyRescans >= EmptyRescansToFinish;
		const bool bTimedOut = Now - Chain.StartedAt > ChainMaxSeconds;
		if (bFinished || bTimedOut)
		{
			UE_LOG(LogSkirmishOutcome, Display,
			       TEXT("RTS_SKIRMISH_OUTCOME self_destruct_done player=%d destroyed=%d survivors=%d timed_out=%d"),
			       Chain.Player, Chain.Destroyed, GetLivingOwnedActors(Chain.Player).Num(), bTimedOut ? 1 : 0);
			M_Chains.RemoveAt(Index);
		}
	}
	if (M_Chains.Num() == 0)
	{
		GetWorld()->GetTimerManager().ClearTimer(M_ChainTimer);
	}
}

void USkirmishOutcomeSubsystem::DestroyForSelfDestruct(AActor& Actor) const
{
	// Damage instead of Destroy: the normal death plays (explosion, wreck, crew), and no instigator gets the credit.
	FRTSBlastDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBlastDamageEvent(
		ERTSDamageType::Kinetic, Actor.GetActorLocation());
	Actor.TakeDamage(SkirmishOutcomeConstants::KillDamage, DamageEvent, nullptr, nullptr);
}

void USkirmishOutcomeSubsystem::BeginMatchEnd(const bool bVictory, const FWatchedPlayer& Focus)
{
	using namespace SkirmishOutcomeConstants;
	M_Outcome = bVictory ? ESkirmishOutcome::Victory : ESkirmishOutcome::Defeat;
	GetWorld()->GetTimerManager().ClearTimer(M_CheckTimer);
	UE_LOG(LogSkirmishOutcome, Display, TEXT("RTS_SKIRMISH_OUTCOME end=%s focus_player=%d after=%.0fs"),
	       bVictory ? TEXT("victory") : TEXT("defeat"), Focus.Setup.Player, GetNow() - M_WatchStartedAt);
	if (Focus.bHasLastProductionLocation)
	{
		PanCameraTo(Focus.LastProductionLocation);
	}
	// There is no victory announcer line yet; the victory music plays with the end screen. The defeat line has no
	// recording in the player controller's announcer data yet (2026-12-10): skipped until it is set up, instead of
	// reporting a missing line. The building loss line of the dying HQ plays either way.
	if (not bVictory && Focus.bLastProductionWasHQ)
	{
		UPlayerAudioController* Audio = FRTS_Statics::GetPlayerAudioController(this);
		if (Audio && Audio->GetHasAnnouncerVoiceLine(EAnnouncerVoiceLineType::DefeatLostHQ))
		{
			Audio->PlayAnnouncerVoiceLine(EAnnouncerVoiceLineType::DefeatLostHQ, true, true);
		}
	}
	FTimerDelegate ShowScreen = FTimerDelegate::CreateUObject(this, &USkirmishOutcomeSubsystem::ShowEndScreen, bVictory);
	GetWorld()->GetTimerManager().SetTimer(M_EndScreenTimer, ShowScreen,
	                                       bVictory ? VictoryScreenDelaySeconds : DefeatScreenDelaySeconds, false);
}

void USkirmishOutcomeSubsystem::PanCameraTo(const FVector& Location) const
{
	UPlayerCameraController* Camera = FRTS_Statics::GetPlayerCameraController(this);
	if (not IsValid(Camera))
	{
		return;
	}
	FMovePlayerCamera Move;
	Move.MoveToLocation = Location;
	Move.TimeToMove = SkirmishOutcomeConstants::CameraPanSeconds;
	Move.TimeCameraInputDisabled = SkirmishOutcomeConstants::CameraPanSeconds;
	Camera->MoveCameraOverTime(Move);
}

void USkirmishOutcomeSubsystem::ShowEndScreen(const bool bVictory)
{
	++M_EndScreenRequests;
	UE_LOG(LogSkirmishOutcome, Display, TEXT("RTS_SKIRMISH_OUTCOME end_screen=%s requests=%d"),
	       bVictory ? TEXT("victory") : TEXT("defeat"), M_EndScreenRequests);
	AMissionManager* Missions = FRTS_Statics::GetGameMissionManager(this);
	if (not IsValid(Missions))
	{
		RTSFunctionLibrary::ReportError(TEXT("Skirmish outcome: the map has no mission manager to show the end screen."));
		return;
	}
	if (bVictory)
	{
		Missions->TriggerVictoryWithReason(true, NSLOCTEXT("SkirmishOutcome", "VictoryReason", "All enemies defeated"));
		return;
	}
	Missions->TriggerDefeat(ERTSDefeatType::SkirmishEliminated);
}
