// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Music/DynamicMusic/RTSDynamicMusicSubsystem.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "RTS_Survival/Music/DynamicMusic/RTSDynamicMusicSettings.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Music/RTSMusicManager/RTSMusicManager.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace RTSDynamicMusicConstants
{
	// The music manager's audio component is made by the player controller; wait for it this often, this many times.
	constexpr float TakeOverRetrySeconds = 1.f;
	constexpr int32 MaxTakeOverAttempts = 20;

	// Added to the evaluation timer so the score is safely below the exit score when it fires.
	constexpr float EvaluationMarginSeconds = 0.1f;

	// Lowest exit score used in the time-to-drop formula; the score never reaches zero by fading.
	constexpr float MinExitScore = 0.01f;
}

bool URTSDynamicMusicSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld();
}

void URTSDynamicMusicSubsystem::Deinitialize()
{
	StopDynamicMusic();
	Super::Deinitialize();
}

URTSDynamicMusicSubsystem* URTSDynamicMusicSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* const World = GEngine != nullptr
		                            ? GEngine->GetWorldFromContextObject(
			                            WorldContextObject, EGetWorldErrorMode::ReturnNull)
		                            : nullptr;
	return IsValid(World) ? World->GetSubsystem<URTSDynamicMusicSubsystem>() : nullptr;
}

void URTSDynamicMusicSubsystem::StartDynamicMusic(const FRTSDynamicMusicProfile& MissionProfile)
{
	M_MissionProfile = MissionProfile;
	if (bM_IsEnabled)
	{
		return;
	}
	const double NowSeconds = GetGameTimeSeconds();
	bM_IsEnabled = true;
	M_State = ERTSDynamicMusicState::NoCombat;
	M_StateEnterSeconds = NowSeconds;
	M_BattleScore = 0.f;
	M_LastScoreSeconds = NowSeconds;
	M_TakeOverAttempts = 0;
	ScheduleTakeOver(GetDefault<URTSDynamicMusicSettings>()->StartDelaySeconds);
}

void URTSDynamicMusicSubsystem::StopDynamicMusic()
{
	bM_IsEnabled = false;
	bM_HasTakenOverMusic = false;
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_TakeOverTimerHandle);
		World->GetTimerManager().ClearTimer(M_EvaluationTimerHandle);
	}
	DetachFromMusicManager();
}

void URTSDynamicMusicSubsystem::SetMissionProfile(const FRTSDynamicMusicProfile& MissionProfile)
{
	M_MissionProfile = MissionProfile;
	if (not bM_HasTakenOverMusic)
	{
		// Resolved when the system takes the music over.
		return;
	}
	const URTSMusicManager* const MusicManager = GetMusicManager();
	if (not IsValid(MusicManager))
	{
		return;
	}
	ResolveProfile(*MusicManager);
	// The long no combat music may have become available or gone.
	ScheduleNextEvaluation(GetGameTimeSeconds(), *GetDefault<URTSDynamicMusicSettings>());
}

void URTSDynamicMusicSubsystem::HandleUnitEnteredCombat(const URTSComponent& UnitRTSComponent)
{
	const URTSDynamicMusicSettings* const Settings = GetDefault<URTSDynamicMusicSettings>();
	if (Settings->bOnlyCountPlayerUnits
		&& not FRTSPlayerStates::IsLocalPlayer(this, UnitRTSComponent.GetOwningPlayer()))
	{
		return;
	}
	const float UnitScore = GetScoreForUnit(UnitRTSComponent, *Settings);
	if (UnitScore <= 0.f)
	{
		return;
	}
	const double NowSeconds = GetGameTimeSeconds();
	BringScoreUpToDate(NowSeconds, *Settings);
	M_BattleScore = FMath::Min(M_BattleScore + UnitScore, Settings->MaxBattleScore);
	EvaluateState(NowSeconds, *Settings);
}

float URTSDynamicMusicSubsystem::GetScoreForUnit(const URTSComponent& UnitRTSComponent,
                                                 const URTSDynamicMusicSettings& Settings) const
{
	switch (UnitRTSComponent.GetUnitType())
	{
	case EAllUnitType::UNType_Squad:
		return Settings.InfantryScore;
	case EAllUnitType::UNType_Tank:
	case EAllUnitType::UNType_Harvester:
	case EAllUnitType::UNType_Nomadic:
	case EAllUnitType::UNType_Aircraft:
		return Settings.VehicleScore;
	default:
		return Settings.EmplacementScore;
	}
}

void URTSDynamicMusicSubsystem::ScheduleTakeOver(const float DelaySeconds)
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	World->GetTimerManager().SetTimer(M_TakeOverTimerHandle, this, &URTSDynamicMusicSubsystem::TryTakeOverMusic,
	                                  FMath::Max(DelaySeconds, RTSDynamicMusicConstants::EvaluationMarginSeconds),
	                                  false);
}

void URTSDynamicMusicSubsystem::TryTakeOverMusic()
{
	if (not bM_IsEnabled || bM_HasTakenOverMusic)
	{
		return;
	}
	URTSMusicManager* const MusicManager = GetMusicManager();
	if (not IsValid(MusicManager) || not MusicManager->GetCanPlayMusic())
	{
		// No audio component yet (player controller not set up) or no audio device at all; give up quietly after
		// a while, a map without sound must not report errors.
		++M_TakeOverAttempts;
		if (M_TakeOverAttempts < RTSDynamicMusicConstants::MaxTakeOverAttempts)
		{
			ScheduleTakeOver(RTSDynamicMusicConstants::TakeOverRetrySeconds);
		}
		return;
	}
	MusicManager->SetDynamicMusicWorld(GetWorld());
	M_ScriptedMusicReleasedHandle = MusicManager->OnScriptedMusicReleased.AddUObject(
		this, &URTSDynamicMusicSubsystem::OnScriptedMusicReleased);
	M_DynamicMusicPlayedOnceHandle = MusicManager->OnDynamicMusicPlayedOnce.AddUObject(
		this, &URTSDynamicMusicSubsystem::OnDynamicMusicPlayedOnce);
	ResolveProfile(*MusicManager);
	bM_HasTakenOverMusic = true;

	const URTSDynamicMusicSettings* const Settings = GetDefault<URTSDynamicMusicSettings>();
	const double NowSeconds = GetGameTimeSeconds();
	BringScoreUpToDate(NowSeconds, *Settings);
	const bool bIsFighting = M_State >= ERTSDynamicMusicState::Combat;
	PlayMusicForCurrentState(bIsFighting);
	ScheduleNextEvaluation(NowSeconds, *Settings);
}

void URTSDynamicMusicSubsystem::BringScoreUpToDate(const double NowSeconds, const URTSDynamicMusicSettings& Settings)
{
	const double ElapsedSeconds = NowSeconds - M_LastScoreSeconds;
	M_LastScoreSeconds = NowSeconds;
	if (ElapsedSeconds <= 0.0 || M_BattleScore <= 0.f)
	{
		return;
	}
	const double HalfLifeSeconds = FMath::Max(Settings.ScoreHalfLifeSeconds, UE_KINDA_SMALL_NUMBER);
	M_BattleScore *= static_cast<float>(FMath::Pow(0.5, ElapsedSeconds / HalfLifeSeconds));
}

void URTSDynamicMusicSubsystem::EvaluateState(const double NowSeconds, const URTSDynamicMusicSettings& Settings)
{
	const ERTSDynamicMusicState NewState = DetermineState(NowSeconds, Settings);
	const bool bIsFighting = M_State >= ERTSDynamicMusicState::Combat;
	if (NewState == M_State && not bIsFighting)
	{
		// Nothing changed and the long no combat timer already runs.
		return;
	}
	if (NewState != M_State)
	{
		EnterState(NewState, NowSeconds, Settings);
	}
	ScheduleNextEvaluation(NowSeconds, Settings);
}

void URTSDynamicMusicSubsystem::OnEvaluationTimer()
{
	if (not bM_IsEnabled)
	{
		return;
	}
	const URTSDynamicMusicSettings* const Settings = GetDefault<URTSDynamicMusicSettings>();
	const double NowSeconds = GetGameTimeSeconds();
	BringScoreUpToDate(NowSeconds, *Settings);
	const ERTSDynamicMusicState NewState = DetermineState(NowSeconds, *Settings);
	if (NewState != M_State)
	{
		EnterState(NewState, NowSeconds, *Settings);
	}
	ScheduleNextEvaluation(NowSeconds, *Settings);
}

ERTSDynamicMusicState URTSDynamicMusicSubsystem::DetermineState(const double NowSeconds,
                                                                const URTSDynamicMusicSettings& Settings) const
{
	const bool bMayCalmDown = NowSeconds - M_StateEnterSeconds >= Settings.MinSecondsInCombatState;
	switch (M_State)
	{
	case ERTSDynamicMusicState::IntenseCombat:
		return DetermineStateFromIntenseCombat(bMayCalmDown, Settings);
	case ERTSDynamicMusicState::Combat:
		return DetermineStateFromCombat(bMayCalmDown, Settings);
	default:
		return DetermineStateFromNoCombat(NowSeconds, Settings);
	}
}

ERTSDynamicMusicState URTSDynamicMusicSubsystem::DetermineStateFromIntenseCombat(
	const bool bMayCalmDown, const URTSDynamicMusicSettings& Settings) const
{
	if (M_BattleScore >= Settings.IntenseCombatExitScore || not bMayCalmDown)
	{
		return ERTSDynamicMusicState::IntenseCombat;
	}
	return M_BattleScore >= Settings.CombatExitScore
		       ? ERTSDynamicMusicState::Combat
		       : ERTSDynamicMusicState::NoCombat;
}

ERTSDynamicMusicState URTSDynamicMusicSubsystem::DetermineStateFromCombat(
	const bool bMayCalmDown, const URTSDynamicMusicSettings& Settings) const
{
	if (M_BattleScore >= Settings.IntenseCombatEnterScore)
	{
		return ERTSDynamicMusicState::IntenseCombat;
	}
	if (M_BattleScore >= Settings.CombatExitScore || not bMayCalmDown)
	{
		return ERTSDynamicMusicState::Combat;
	}
	return ERTSDynamicMusicState::NoCombat;
}

ERTSDynamicMusicState URTSDynamicMusicSubsystem::DetermineStateFromNoCombat(
	const double NowSeconds, const URTSDynamicMusicSettings& Settings) const
{
	if (M_BattleScore >= Settings.IntenseCombatEnterScore)
	{
		return ERTSDynamicMusicState::IntenseCombat;
	}
	if (M_BattleScore >= Settings.CombatEnterScore)
	{
		return ERTSDynamicMusicState::Combat;
	}
	const bool bLongNoCombatIsDue = M_State == ERTSDynamicMusicState::NoCombat
		&& GetHasLongNoCombatMusic(Settings)
		&& NowSeconds - M_StateEnterSeconds >= Settings.LongNoCombatAfterSeconds;
	return bLongNoCombatIsDue ? ERTSDynamicMusicState::LongNoCombat : M_State;
}

void URTSDynamicMusicSubsystem::EnterState(const ERTSDynamicMusicState NewState, const double NowSeconds,
                                           const URTSDynamicMusicSettings& Settings)
{
	const bool bEscalating = NewState > M_State && NewState >= ERTSDynamicMusicState::Combat;
	if (Settings.bLogStateChanges)
	{
		UE_LOG(LogTemp, Display, TEXT("Dynamic battle music: %s -> %s (battle score %.2f)"),
		       *UEnum::GetValueAsString(M_State), *UEnum::GetValueAsString(NewState), M_BattleScore);
	}
	M_State = NewState;
	M_StateEnterSeconds = NowSeconds;
	PlayMusicForCurrentState(bEscalating);
}

void URTSDynamicMusicSubsystem::ScheduleNextEvaluation(const double NowSeconds,
                                                       const URTSDynamicMusicSettings& Settings)
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	const float SecondsUntilStateCanEnd = GetSecondsUntilStateCanEnd(NowSeconds, Settings);
	if (SecondsUntilStateCanEnd < 0.f)
	{
		World->GetTimerManager().ClearTimer(M_EvaluationTimerHandle);
		return;
	}
	World->GetTimerManager().SetTimer(M_EvaluationTimerHandle, this, &URTSDynamicMusicSubsystem::OnEvaluationTimer,
	                                  SecondsUntilStateCanEnd + RTSDynamicMusicConstants::EvaluationMarginSeconds,
	                                  false);
}

float URTSDynamicMusicSubsystem::GetSecondsUntilStateCanEnd(const double NowSeconds,
                                                            const URTSDynamicMusicSettings& Settings) const
{
	constexpr float NeverEnds = -1.f;
	const float SecondsInState = static_cast<float>(NowSeconds - M_StateEnterSeconds);
	const float MinStateSecondsLeft = FMath::Max(Settings.MinSecondsInCombatState - SecondsInState, 0.f);
	switch (M_State)
	{
	case ERTSDynamicMusicState::IntenseCombat:
		return FMath::Max(GetSecondsUntilScoreDropsTo(Settings.IntenseCombatExitScore, Settings), MinStateSecondsLeft);
	case ERTSDynamicMusicState::Combat:
		return FMath::Max(GetSecondsUntilScoreDropsTo(Settings.CombatExitScore, Settings), MinStateSecondsLeft);
	case ERTSDynamicMusicState::NoCombat:
		return GetHasLongNoCombatMusic(Settings)
			       ? FMath::Max(Settings.LongNoCombatAfterSeconds - SecondsInState, 0.f)
			       : NeverEnds;
	default:
		return NeverEnds;
	}
}

float URTSDynamicMusicSubsystem::GetSecondsUntilScoreDropsTo(const float TargetScore,
                                                             const URTSDynamicMusicSettings& Settings) const
{
	const float SafeTargetScore = FMath::Max(TargetScore, RTSDynamicMusicConstants::MinExitScore);
	if (M_BattleScore <= SafeTargetScore)
	{
		return 0.f;
	}
	// Score(t) = Score * 0.5 ^ (t / HalfLife)  =>  t = HalfLife * log2(Score / Target).
	return Settings.ScoreHalfLifeSeconds * FMath::Log2(M_BattleScore / SafeTargetScore);
}

bool URTSDynamicMusicSubsystem::GetHasLongNoCombatMusic(const URTSDynamicMusicSettings& Settings) const
{
	return Settings.LongNoCombatAfterSeconds > 0.f && not M_ResolvedProfile.LongNoCombatMusicTypes.IsEmpty();
}

void URTSDynamicMusicSubsystem::PlayMusicForCurrentState(const bool bEscalating)
{
	if (not bM_HasTakenOverMusic)
	{
		return;
	}
	URTSMusicManager* const MusicManager = GetMusicManager();
	if (not IsValid(MusicManager))
	{
		return;
	}
	const ERTSMusicType MusicType = PickMusicTypeForCurrentState(*MusicManager);
	const URTSDynamicMusicSettings* const Settings = GetDefault<URTSDynamicMusicSettings>();
	const float FadeOutSeconds = bEscalating ? Settings->EscalateFadeOutSeconds : Settings->CalmFadeOutSeconds;
	const float FadeInSeconds = bEscalating ? Settings->EscalateFadeInSeconds : Settings->CalmFadeInSeconds;
	// A state without music is silence: the playing track fades out and nothing follows it (map ambience only).
	// Refused while a mission's music request is active; OnScriptedMusicReleased plays the state then current.
	const bool bPlayOnce = M_State == ERTSDynamicMusicState::LongNoCombat;
	const bool bPlays = MusicType == ERTSMusicType::None
		                    ? MusicManager->FadeOutDynamicMusic(FadeOutSeconds)
		                    : MusicManager->PlayDynamicMusic(MusicType, FadeOutSeconds, FadeInSeconds, bPlayOnce);
	if (Settings->bLogStateChanges)
	{
		UE_LOG(LogTemp, Display, TEXT("Dynamic battle music: %s for state %s %s"),
		       MusicType == ERTSMusicType::None ? TEXT("silence") : *UEnum::GetValueAsString(MusicType),
		       *UEnum::GetValueAsString(M_State),
		       bPlays
			       ? TEXT("plays")
			       : MusicManager->GetIsScriptedMusicActive()
			       ? TEXT("refused, a mission's music request is active")
			       : TEXT("could not play"));
	}
}

ERTSMusicType URTSDynamicMusicSubsystem::PickMusicTypeForCurrentState(const URTSMusicManager& MusicManager) const
{
	const TArray<ERTSMusicType>& MusicTypes = M_ResolvedProfile.GetMusicTypesForState(M_State);
	if (MusicTypes.IsEmpty())
	{
		return ERTSMusicType::None;
	}
	if (MusicTypes.Num() == 1)
	{
		return MusicTypes[0];
	}
	// Prefer a category other than the playing one, so a state change is heard.
	TArray<ERTSMusicType> OtherMusicTypes = MusicTypes;
	OtherMusicTypes.Remove(MusicManager.GetCurrentMusicType());
	const TArray<ERTSMusicType>& Candidates = OtherMusicTypes.IsEmpty() ? MusicTypes : OtherMusicTypes;
	return Candidates[FMath::RandRange(0, Candidates.Num() - 1)];
}

void URTSDynamicMusicSubsystem::OnScriptedMusicReleased()
{
	if (not bM_IsEnabled)
	{
		return;
	}
	constexpr bool bEscalating = false;
	PlayMusicForCurrentState(bEscalating);
}

void URTSDynamicMusicSubsystem::OnDynamicMusicPlayedOnce()
{
	if (not bM_IsEnabled || M_State != ERTSDynamicMusicState::LongNoCombat)
	{
		return;
	}
	const URTSDynamicMusicSettings* const Settings = GetDefault<URTSDynamicMusicSettings>();
	const double NowSeconds = GetGameTimeSeconds();
	BringScoreUpToDate(NowSeconds, *Settings);
	EnterState(ERTSDynamicMusicState::NoCombat, NowSeconds, *Settings);
	ScheduleNextEvaluation(NowSeconds, *Settings);
}

void URTSDynamicMusicSubsystem::ResolveProfile(const URTSMusicManager& MusicManager)
{
	const ERTSDynamicMusicState AllStates[] = {
		ERTSDynamicMusicState::NoCombat, ERTSDynamicMusicState::LongNoCombat,
		ERTSDynamicMusicState::Combat, ERTSDynamicMusicState::IntenseCombat
	};
	for (const ERTSDynamicMusicState State : AllStates)
	{
		M_ResolvedProfile.GetMusicTypesForState(State) = ResolveMusicTypesForState(State, MusicManager);
	}
}

TArray<ERTSMusicType> URTSDynamicMusicSubsystem::ResolveMusicTypesForState(
	const ERTSDynamicMusicState State, const URTSMusicManager& MusicManager) const
{
	// The map's profile is used as set, so an empty state there is silence; only a fully empty profile takes the
	// project defaults.
	const FRTSDynamicMusicProfile& SourceProfile = M_MissionProfile.GetIsEmpty()
		                                               ? GetDefault<URTSDynamicMusicSettings>()->DefaultProfile
		                                               : M_MissionProfile;
	const TArray<ERTSMusicType>& SourceMusicTypes = SourceProfile.GetMusicTypesForState(State);
	TArray<ERTSMusicType> ResolvedMusicTypes;
	for (const ERTSMusicType MusicType : SourceMusicTypes)
	{
		if (MusicType == ERTSMusicType::None)
		{
			continue;
		}
		if (not MusicManager.GetHasTracksForType(MusicType))
		{
			// Reported once here, instead of on every switch to the state.
			RTSFunctionLibrary::ReportError(
				TEXT("Dynamic battle music: no tracks for music type ") + UEnum::GetValueAsString(MusicType)
				+ TEXT(" used for state ") + UEnum::GetValueAsString(State)
				+ TEXT(". Add tracks in the game instance Blueprint or remove the type from the profile."));
			continue;
		}
		ResolvedMusicTypes.AddUnique(MusicType);
	}
	return ResolvedMusicTypes;
}

URTSMusicManager* URTSDynamicMusicSubsystem::GetMusicManager() const
{
	const UWorld* const World = GetWorld();
	const URTSGameInstance* const RTSGameInstance = IsValid(World) ? World->GetGameInstance<URTSGameInstance>() : nullptr;
	return IsValid(RTSGameInstance) ? RTSGameInstance->GetMusicManager() : nullptr;
}

void URTSDynamicMusicSubsystem::DetachFromMusicManager()
{
	if (not M_ScriptedMusicReleasedHandle.IsValid())
	{
		// Never took the music over, so the manager knows nothing of this world.
		return;
	}
	URTSMusicManager* const MusicManager = GetMusicManager();
	if (IsValid(MusicManager))
	{
		MusicManager->OnScriptedMusicReleased.Remove(M_ScriptedMusicReleasedHandle);
		MusicManager->OnDynamicMusicPlayedOnce.Remove(M_DynamicMusicPlayedOnceHandle);
		MusicManager->SetDynamicMusicWorld(nullptr);
	}
	M_ScriptedMusicReleasedHandle.Reset();
	M_DynamicMusicPlayedOnceHandle.Reset();
}

double URTSDynamicMusicSubsystem::GetGameTimeSeconds() const
{
	const UWorld* const World = GetWorld();
	return IsValid(World) ? World->GetTimeSeconds() : 0.0;
}
