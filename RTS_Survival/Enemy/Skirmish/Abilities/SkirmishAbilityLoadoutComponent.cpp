// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishAbilityLoadoutComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/PackageName.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Enemy/Skirmish/Difficulty/SkirmishDifficultyBonusComponent.h"
#include "RTS_Survival/Enemy/Skirmish/Perception/SkirmishPerceptionComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishScoutingComponent.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GlobalAbilitySystem/DevSettings/RTSGlobalAbilitySettings.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/Skirmish/SkirmishMatchSubsystem.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace SkirmishAbilityLoadoutPrivate
{
	const TCHAR* const DefaultSettingsPath =
		TEXT("/Game/RTS_Survival/Blueprints/Player/EnemySkirmish/DA_SkirmishAbilityLoadouts.DA_SkirmishAbilityLoadouts");
	constexpr float DrawRetrySeconds = 1.f;
	// The difficulty component gives up well before this; the loadout then plays as on Normal.
	constexpr int32 MaxDifficultyAttempts = 45;
	constexpr double SecondsPerMinute = 60.0;
	// Recon flies to at most this many of the hostile structures it knows, so the pick is not swamped by one base.
	constexpr int32 MaxReconTargets = 6;

	FString GetAbilityName(const EGlobalAbility Ability)
	{
		return StaticEnum<EGlobalAbility>()->GetNameStringByValue(static_cast<int64>(Ability));
	}

	FString GetDifficultyName(const ERTSGameDifficulty Difficulty)
	{
		return StaticEnum<ERTSGameDifficulty>()->GetNameStringByValue(static_cast<int64>(Difficulty));
	}

	void AddStructuresOfPlayer(const UGameUnitManager& UnitManager, const int32 Player, TArray<FVector>& OutStructures)
	{
		const uint8 PlayerIndex = static_cast<uint8>(Player);
		for (ABuildingExpansion* const Building : UnitManager.GetPlayerBxps(PlayerIndex))
		{
			if (IsValid(Building) && Building->IsUnitAlive())
			{
				OutStructures.Add(Building->GetActorLocation());
			}
		}
		for (ATankMaster* const Tank : UnitManager.GetTanksOfPlayerView(PlayerIndex))
		{
			if (IsValid(Tank) && Tank->IsUnitAlive() && Tank->IsA<ANomadicVehicle>())
			{
				OutStructures.Add(Tank->GetActorLocation());
			}
		}
	}
}

USkirmishAbilityLoadoutComponent::USkirmishAbilityLoadoutComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	Settings = TSoftObjectPtr<USkirmishAbilityLoadoutSettings>(
		FSoftObjectPath(SkirmishAbilityLoadoutPrivate::DefaultSettingsPath));
}

void USkirmishAbilityLoadoutComponent::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_LoadTuning();
	BeginPlay_RemoveCandidatesWithoutTemplate();
	UWorld* const World = GetWorld();
	const ASkirmishEnemyController* const Controller = GetController();
	if (not IsValid(World) || not IsValid(Controller) || not Controller->HasAuthority() || FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	M_MatchStartTime = World->GetTimeSeconds();
	World->GetTimerManager().SetTimer(M_DrawTimer, this, &USkirmishAbilityLoadoutComponent::TryDrawLoadout,
	                                 SkirmishAbilityLoadoutPrivate::DrawRetrySeconds, true);
}

void USkirmishAbilityLoadoutComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_DrawTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void USkirmishAbilityLoadoutComponent::BeginPlay_LoadTuning()
{
	M_Tuning = FSkirmishAbilityLoadoutTuning();
	// A missing asset is the normal case until one is made: the code defaults stand.
	if (Settings.IsNull() || not FPackageName::DoesPackageExist(Settings.GetLongPackageName()))
	{
		return;
	}
	const USkirmishAbilityLoadoutSettings* const Loaded = Settings.LoadSynchronous();
	if (IsValid(Loaded))
	{
		M_Tuning = Loaded->Tuning;
	}
}

void USkirmishAbilityLoadoutComponent::BeginPlay_RemoveCandidatesWithoutTemplate()
{
	using namespace SkirmishAbilityLoadoutPrivate;
	const URTSGlobalAbilitySettings* const AbilitySettings = GetDefault<URTSGlobalAbilitySettings>();
	const UGlobalAbilitySetDataAsset* const Templates = IsValid(AbilitySettings)
		                                                    ? AbilitySettings->GlobalAbilityDataAsset.LoadSynchronous()
		                                                    : nullptr;
	if (not IsValid(Templates))
	{
		return;
	}
	// A candidate the game has no ability for would fill its slot with nothing; the slot draws from the rest.
	for (FSkirmishAbilitySlot& Slot : M_Tuning.Slots)
	{
		Slot.Candidates.RemoveAll([Templates, &Slot](const FSkirmishAbilityCandidate& Candidate)
		{
			if (Templates->FindAbilityTemplate(Candidate.Ability))
			{
				return false;
			}
			UE_LOG(LogTemp, Warning, TEXT("RTS_SKIRMISH_ABILITY_LOADOUT slot=%s missing_template=%s: not drawn"),
			       *Slot.SlotName.ToString(), *GetAbilityName(Candidate.Ability));
			return true;
		});
	}
}

double USkirmishAbilityLoadoutComponent::GetMatchSeconds() const
{
	const UWorld* const World = GetWorld();
	return IsValid(World) ? World->GetTimeSeconds() - M_MatchStartTime : 0.0;
}

ASkirmishEnemyController* USkirmishAbilityLoadoutComponent::GetController() const
{
	return Cast<ASkirmishEnemyController>(GetOwner());
}

void USkirmishAbilityLoadoutComponent::TryDrawLoadout()
{
	using namespace SkirmishAbilityLoadoutPrivate;
	ASkirmishEnemyController* const Controller = GetController();
	if (not IsValid(Controller))
	{
		GetWorld()->GetTimerManager().ClearTimer(M_DrawTimer);
		return;
	}
	if (Controller->GetIsStrikeDivision())
	{
		// The Strike Division sends no global abilities of its own.
		GetWorld()->GetTimerManager().ClearTimer(M_DrawTimer);
		return;
	}
	ERTSGameDifficulty Difficulty = ERTSGameDifficulty::Normal;
	if (not TryGetDifficulty(Difficulty))
	{
		return;
	}
	GetWorld()->GetTimerManager().ClearTimer(M_DrawTimer);
	M_Difficulty = Difficulty;
	const int32 Seed = GetDrawSeed();
	FRandomStream Random(Seed);
	M_Drawn = SkirmishAbilityLoadoutRules::DrawLoadout(M_Tuning, Difficulty, Random);
	bM_IsLoadoutDrawn = true;
	LoadDrawnAbilities(*Controller);
	const FSkirmishAbilityDifficultyTiming& Timing = M_Tuning.GetTiming(Difficulty);
	for (const FSkirmishDrawnAbility& Drawn : M_Drawn)
	{
		const FSkirmishAbilitySlot& Slot = M_Tuning.Slots[Drawn.SlotIndex];
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ABILITY_LOADOUT player=%d slot=%s ability=%s unlock_minute=%.2f "
			       "building=%s"), Controller->GetControlledPlayer(), *Slot.SlotName.ToString(),
		       *GetAbilityName(Drawn.Ability), SkirmishAbilityLoadoutRules::GetUnlockSeconds(Slot, Timing) / SecondsPerMinute,
		       *Global_GetBxpTypeEnumAsString(Drawn.RequiredBuilding));
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ABILITY_LOADOUT player=%d difficulty=%s slots=%d seed=%d "
		       "cooldown_mlt=%.2f strike_gap=%.0fs base_targets_from=%.1f"), Controller->GetControlledPlayer(),
	       *GetDifficultyName(Difficulty), M_Drawn.Num(), Seed, Timing.CooldownMultiplier,
	       Timing.MinSecondsBetweenStrikes, Timing.BaseTargetsFromMinutes);
}

bool USkirmishAbilityLoadoutComponent::TryGetDifficulty(ERTSGameDifficulty& OutDifficulty) const
{
	const ASkirmishEnemyController* const Controller = GetController();
	const USkirmishDifficultyBonusComponent* const Bonus = IsValid(Controller)
		                                                       ? Controller->FindComponentByClass<
			                                                       USkirmishDifficultyBonusComponent>()
		                                                       : nullptr;
	if (IsValid(Bonus) && Bonus->GetIsBonusApplied())
	{
		OutDifficulty = Bonus->GetAppliedDifficulty();
		return true;
	}
	const double WaitedSeconds = GetMatchSeconds();
	if (WaitedSeconds < SkirmishAbilityLoadoutPrivate::MaxDifficultyAttempts * SkirmishAbilityLoadoutPrivate::DrawRetrySeconds)
	{
		return false;
	}
	UE_LOG(LogTemp, Warning, TEXT("RTS_SKIRMISH_ABILITY_LOADOUT owner=%s no difficulty known; the loadout of Normal "
		       "applies."), *GetNameSafe(GetOwner()));
	OutDifficulty = ERTSGameDifficulty::Normal;
	return true;
}

int32 USkirmishAbilityLoadoutComponent::GetDrawSeed() const
{
	// Tests: -SkirmishAbilitySeed=7 repeats a draw.
	int32 Seed = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("SkirmishAbilitySeed="), Seed))
	{
		const ASkirmishEnemyController* const Controller = GetController();
		return Seed + (IsValid(Controller) ? Controller->GetControlledPlayer() : 0);
	}
	return FMath::Rand();
}

void USkirmishAbilityLoadoutComponent::LoadDrawnAbilities(ASkirmishEnemyController& Controller)
{
	TArray<FEnemyGlobalAbilityLoadoutEntry> Loadout;
	for (const FSkirmishDrawnAbility& Drawn : M_Drawn)
	{
		FEnemyGlobalAbilityLoadoutEntry Entry;
		Entry.AbilityType = Drawn.Ability;
		Loadout.Add(Entry);
	}
	Controller.SetEnemyGlobalAbilityLoadout(Loadout);
	UGlobalAbilitiesManager* const Manager = Controller.GetEnemyGlobalAbilitiesManager();
	if (IsValid(Manager))
	{
		ApplyCooldownMultiplier(*Manager);
	}
}

void USkirmishAbilityLoadoutComponent::ApplyCooldownMultiplier(UGlobalAbilitiesManager& Manager) const
{
	const float CooldownMultiplier = M_Tuning.GetTiming(M_Difficulty).CooldownMultiplier;
	for (UGlobalAbility* const Ability : Manager.GetLoadedAbilities())
	{
		if (not IsValid(Ability))
		{
			continue;
		}
		FEnemyGlobalAbilityLoadoutEntry Entry;
		Entry.AbilityType = Ability->GetAbilityType();
		const int32 BaseCooldown = Ability->GetAbilityCosts().CoolDownTime;
		Entry.CooldownTimeOverride = FMath::Max(1, FMath::CeilToInt32(BaseCooldown * CooldownMultiplier));
		Manager.ApplyCooldownOverride(Ability, Entry);
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ABILITY_LOADOUT ability=%s cooldown=%d->%d"),
		       *SkirmishAbilityLoadoutPrivate::GetAbilityName(Entry.AbilityType), BaseCooldown,
		       Ability->GetAbilityCosts().CoolDownTime);
	}
}

const FSkirmishDrawnAbility* USkirmishAbilityLoadoutComponent::FindDrawn(const EGlobalAbility Ability) const
{
	return M_Drawn.FindByPredicate([Ability](const FSkirmishDrawnAbility& Drawn)
	{
		return Drawn.Ability == Ability;
	});
}

bool USkirmishAbilityLoadoutComponent::GetIsUnlocked(const FSkirmishDrawnAbility& Drawn,
                                                     const UGameUnitManager& UnitManager, const int32 Player) const
{
	const FSkirmishAbilitySlot& Slot = M_Tuning.Slots[Drawn.SlotIndex];
	if (GetMatchSeconds() < SkirmishAbilityLoadoutRules::GetUnlockSeconds(Slot, M_Tuning.GetTiming(M_Difficulty)))
	{
		return false;
	}
	return Drawn.RequiredBuilding == EBuildingExpansionType::BXT_Invalid
		|| UnitManager.GetHasBxpOfTypeForPlayer(static_cast<uint8>(Player), Drawn.RequiredBuilding);
}

bool USkirmishAbilityLoadoutComponent::GetIsStrikeGapOpen() const
{
	UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	const double Now = World->GetTimeSeconds();
	if (Now - M_LastStrikeTime < M_Tuning.GetTiming(M_Difficulty).MinSecondsBetweenStrikes)
	{
		return false;
	}
	// With several AIs: one strike at a time, so they cannot all strike the same player at once.
	for (TActorIterator<ASkirmishEnemyController> Other(World); Other; ++Other)
	{
		const USkirmishAbilityLoadoutComponent* const OtherLoadout =
			*Other != GetOwner() ? Other->FindComponentByClass<USkirmishAbilityLoadoutComponent>() : nullptr;
		if (IsValid(OtherLoadout) && Now - OtherLoadout->GetLastStrikeTime() < M_Tuning.SharedStrikeGapSeconds)
		{
			return false;
		}
	}
	return true;
}

void USkirmishAbilityLoadoutComponent::FilterOptions(const TArray<UGlobalAbility*>& AvailableAbilities,
                                                     TArray<TTuple<UGlobalAbility*, FVector>>& InOutOptions) const
{
	const ASkirmishEnemyController* const Controller = GetController();
	const UGameUnitManager* const UnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not bM_IsLoadoutDrawn || not IsValid(Controller) || not IsValid(UnitManager))
	{
		InOutOptions.Reset();
		return;
	}
	AddReconTargets(AvailableAbilities, InOutOptions);
	const int32 Player = Controller->GetControlledPlayer();
	TArray<FVector> HostileStructures;
	TArray<FVector> OwnStructures;
	GatherStructures(*UnitManager, Player, HostileStructures, OwnStructures);
	const FSkirmishAbilityDifficultyTiming& Timing = M_Tuning.GetTiming(M_Difficulty);
	const double MatchSeconds = GetMatchSeconds();
	const bool bStrikeGapOpen = GetIsStrikeGapOpen();
	FRejectedOptions Rejected;
	Rejected.Offered = InOutOptions.Num();
	InOutOptions.RemoveAll([&](const TTuple<UGlobalAbility*, FVector>& Option)
	{
		const UGlobalAbility* const Ability = Option.Get<0>();
		const FSkirmishDrawnAbility* const Drawn = IsValid(Ability) ? FindDrawn(Ability->GetAbilityType()) : nullptr;
		if (not Drawn || not GetIsUnlocked(*Drawn, *UnitManager, Player))
		{
			++Rejected.Locked;
			return true;
		}
		const FSkirmishAbilitySlot& Slot = M_Tuning.Slots[Drawn->SlotIndex];
		if (Slot.bIsStrike && not bStrikeGapOpen)
		{
			++Rejected.StrikeGap;
			return true;
		}
		if (not GetIsRepeatAllowed(Drawn->SlotIndex, Slot))
		{
			++Rejected.Repeat;
			return true;
		}
		const ESkirmishAbilityTarget Target = SkirmishAbilityLoadoutRules::ClassifyTarget(
			Option.Get<1>(), HostileStructures, OwnStructures, M_Tuning.BaseRadius, M_Tuning.DefensiveRadius);
		const bool bMayHit = SkirmishAbilityLoadoutRules::GetMayHitTarget(Slot, Timing, Target, MatchSeconds);
		Rejected.Target += bMayHit ? 0 : 1;
		return not bMayHit;
	});
	LogRejectedOptions(Rejected, InOutOptions.Num());
}

void USkirmishAbilityLoadoutComponent::LogRejectedOptions(const FRejectedOptions& Rejected, const int32 Kept) const
{
	using namespace SkirmishAbilityLoadoutPrivate;
	// Game seconds between two lines: enough to read why strikes stay out without flooding the log.
	constexpr double LogIntervalSeconds = 60.0;
	const double Now = GetMatchSeconds();
	if (Rejected.Offered == 0 || Now < M_NextRejectLogTime)
	{
		return;
	}
	M_NextRejectLogTime = Now + LogIntervalSeconds;
	const ASkirmishEnemyController* const Controller = GetController();
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ABILITY_OPTIONS player=%d minute=%.2f offered=%d kept=%d locked=%d "
		       "strike_gap=%d repeat=%d target_not_allowed=%d"),
	       IsValid(Controller) ? Controller->GetControlledPlayer() : INDEX_NONE, Now / SecondsPerMinute, Rejected.Offered,
	       Kept, Rejected.Locked, Rejected.StrikeGap, Rejected.Repeat, Rejected.Target);
}

bool USkirmishAbilityLoadoutComponent::GetIsRepeatAllowed(const int32 SlotIndex, const FSkirmishAbilitySlot& Slot) const
{
	const double* const LastUse = M_LastSlotUseTime.Find(SlotIndex);
	return LastUse == nullptr || GetMatchSeconds() - *LastUse >= Slot.MinSecondsBetweenUses;
}

void USkirmishAbilityLoadoutComponent::AddReconTargets(const TArray<UGlobalAbility*>& AvailableAbilities,
                                                       TArray<TTuple<UGlobalAbility*, FVector>>& InOutOptions) const
{
	TArray<UGlobalAbility*> ReconAbilities;
	for (UGlobalAbility* const Ability : AvailableAbilities)
	{
		const FSkirmishDrawnAbility* const Drawn = IsValid(Ability) ? FindDrawn(Ability->GetAbilityType()) : nullptr;
		if (Drawn && not M_Tuning.Slots[Drawn->SlotIndex].bIsStrike)
		{
			ReconAbilities.Add(Ability);
		}
	}
	if (ReconAbilities.IsEmpty())
	{
		return;
	}
	TArray<FVector> Targets = GetKnownHostileStructureLocations();
	if (Targets.Num() > SkirmishAbilityLoadoutPrivate::MaxReconTargets)
	{
		Targets.SetNum(SkirmishAbilityLoadoutPrivate::MaxReconTargets);
	}
	for (UGlobalAbility* const Ability : ReconAbilities)
	{
		for (const FVector& Target : Targets)
		{
			InOutOptions.Emplace(Ability, Target);
		}
	}
}

TArray<FVector> USkirmishAbilityLoadoutComponent::GetKnownHostileStructureLocations() const
{
	TArray<FVector> Locations;
	const ASkirmishEnemyController* const Controller = GetController();
	if (not IsValid(Controller))
	{
		return Locations;
	}
	if (const USkirmishScoutingComponent* const Scouting = Controller->FindComponentByClass<USkirmishScoutingComponent>())
	{
		Locations = Scouting->GetKnownHostileStructureLocations();
	}
	if (const USkirmishPerceptionComponent* const Perception =
		Controller->FindComponentByClass<USkirmishPerceptionComponent>())
	{
		Locations.Append(Perception->GetKnownHostileStructureLocations());
	}
	if (not Locations.IsEmpty())
	{
		return Locations;
	}
	// Nothing found yet: look where a hostile base can start, as a player who knows the map would.
	const UWorld* const World = GetWorld();
	const USkirmishMatchSubsystem* const Match = IsValid(World) ? World->GetSubsystem<USkirmishMatchSubsystem>() : nullptr;
	return IsValid(Match) ? Match->GetStartLocationsToSearch(Controller->GetControlledPlayer()) : Locations;
}

void USkirmishAbilityLoadoutComponent::GatherStructures(const UGameUnitManager& UnitManager, const int32 Player,
                                                        TArray<FVector>& OutHostile, TArray<FVector>& OutOwn) const
{
	using namespace SkirmishAbilityLoadoutPrivate;
	AddStructuresOfPlayer(UnitManager, Player, OutOwn);
	const uint8 HostileMask = FRTSPlayers::GetActiveHostileMask(Player);
	for (int32 Other = RTSPlayers::HumanPlayer; Other <= RTSPlayers::MaxPlayers; ++Other)
	{
		if (FRTSPlayers::IsPlayerInMask(Other, HostileMask))
		{
			AddStructuresOfPlayer(UnitManager, Other, OutHostile);
		}
	}
}

void USkirmishAbilityLoadoutComponent::OnAbilityExecuted(const UGlobalAbility& Ability, const FVector& TargetLocation)
{
	using namespace SkirmishAbilityLoadoutPrivate;
	const FSkirmishDrawnAbility* const Drawn = FindDrawn(Ability.GetAbilityType());
	const ASkirmishEnemyController* const Controller = GetController();
	const UGameUnitManager* const UnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not Drawn || not IsValid(Controller) || not IsValid(UnitManager))
	{
		return;
	}
	const FSkirmishAbilitySlot& Slot = M_Tuning.Slots[Drawn->SlotIndex];
	if (Slot.bIsStrike)
	{
		M_LastStrikeTime = GetWorld()->GetTimeSeconds();
	}
	M_LastSlotUseTime.Add(Drawn->SlotIndex, GetMatchSeconds());
	TArray<FVector> HostileStructures;
	TArray<FVector> OwnStructures;
	GatherStructures(*UnitManager, Controller->GetControlledPlayer(), HostileStructures, OwnStructures);
	FSkirmishAbilityExecution Execution;
	Execution.SlotName = Slot.SlotName;
	Execution.Ability = Drawn->Ability;
	Execution.Target = SkirmishAbilityLoadoutRules::ClassifyTarget(
		TargetLocation, HostileStructures, OwnStructures, M_Tuning.BaseRadius, M_Tuning.DefensiveRadius);
	Execution.bIsStrike = Slot.bIsStrike;
	Execution.MatchSeconds = GetMatchSeconds();
	Execution.UnlockSeconds = SkirmishAbilityLoadoutRules::GetUnlockSeconds(Slot, M_Tuning.GetTiming(M_Difficulty));
	M_Executions.Add(Execution);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ABILITY player=%d slot=%s ability=%s target=%s at=(%.0f,%.0f) "
		       "minute=%.2f unlock_minute=%.2f executed=%d"), Controller->GetControlledPlayer(),
	       *Slot.SlotName.ToString(), *GetAbilityName(Drawn->Ability),
	       SkirmishAbilityLoadoutRules::GetTargetName(Execution.Target), TargetLocation.X, TargetLocation.Y,
	       Execution.MatchSeconds / SecondsPerMinute, Execution.UnlockSeconds / SecondsPerMinute, M_Executions.Num());
}
