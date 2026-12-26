// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderCoopDirector.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "RTS_Survival/Enemy/EnemyDirector/EnemyDirectorUnitOverridesDataAsset.h"
#include "RTS_Survival/Enemy/EnemyDirector/EnemyDirectorUnitOverrideSettings.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Game/Difficulty/GameDifficultySettings/RTSGameDifficultySettings.h"
#include "RTS_Survival/Game/Net/Lobby/RTSLobbyService.h"
#include "RTS_Survival/Game/Net/Players/RTSOwnerSession.h"
#include "RTS_Survival/Game/Net/Resume/RTSResumeSession.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Skirmish/SkirmishMatchSubsystem.h"
#include "RTS_Survival/Skirmish/SkirmishOutcomeSubsystem.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTexts.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTrigger.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderCustomMaps.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderEnemyController.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderMissionSubsystem.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerEffects.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilderCoopHud.h"
#include "UObject/UnrealType.h"
#include "WorldBuilderCoopArrival.h"
#include "WorldBuilderCoopStatus.h"
#include "WorldBuilderNetSkirmish.h"

#define LOCTEXT_NAMESPACE "WorldBuilderCoopDirector"

DEFINE_LOG_CATEGORY_STATIC(LogWorldBuilderCoop, Log, All);

namespace WorldBuilderCoopDirectorPrivate
{
	const FName StatusName(TEXT("CustomMapCoopStatus"));
	constexpr uint8 BothPlayers = 3;
	constexpr double JudgeSeconds = 1.0;
	constexpr float MarkSeconds = 0.5f;
	// Judgements in a row before a victory counts: the last explosion plays first, and a base has a moment to come back.
	constexpr int32 ChecksToWin = 4;
	constexpr int32 HudZOrder = 45;
	constexpr float PlayerStartHeightCm = 100.f;
	// Time for the last status to reach the guest.
	constexpr float LeaveDelaySeconds = 1.5f;

	/** The enemy controller keeps many of its classes in settings of its own; a base may create any of them. */
	void AddClassesOf(const UObject& Object, TArray<FString>& Paths)
	{
		for (TPropertyValueIterator<FSoftClassProperty> It(Object.GetClass(), &Object); It; ++It)
		{
			const bool bIsSaved = not It.Key()->HasAnyPropertyFlags(CPF_Transient | CPF_EditorOnly | CPF_Deprecated);
			const FSoftObjectPath Path = It.Key()->GetPropertyValue(It.Value()).ToSoftObjectPath();
			if (bIsSaved && not Path.IsNull())
			{
				Paths.AddUnique(Path.ToString());
			}
		}
	}

	void AddClassesOfEnemyBase(TArray<FString>& Paths)
	{
		AWorldBuilderBaseController* const Controller = GetMutableDefault<AWorldBuilderBaseController>();
		AddClassesOf(*Controller, Paths);
		TArray<UObject*> Parts;
		Controller->GetDefaultSubobjects(Parts);
		for (const UObject* const Part : Parts)
		{
			AddClassesOf(*Part, Paths);
		}
	}

	/** Any kind of AI player can join a skirmish, and a co-op map says which it has; the Director of Forge brings classes of its own. */
	void AddClassesOfForge(TArray<FString>& Paths)
	{
		const FEnemyDirectorUnitOverrides* const Forge =
			UEnemyDirectorUnitOverrideSettings::FindDirectorUnitOverrides(EEnemyDirector::DirectorOfForge);
		if (not Forge)
		{
			return;
		}
		TMap<FTrainingOption, TSoftClassPtr<AActor>> Classes;
		Forge->CollectUnitClasses(Classes);
		for (const TPair<FTrainingOption, TSoftClassPtr<AActor>>& Class : Classes)
		{
			Paths.AddUnique(Class.Value.ToSoftObjectPath().ToString());
		}
	}
}

bool UWorldBuilderCoopDirector::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

TStatId UWorldBuilderCoopDirector::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWorldBuilderCoopDirector, STATGROUP_Tickables);
}

TArray<FString> UWorldBuilderCoopDirector::ListClasses(const FWorldBuilderDocument& Document)
{
	TArray<FString> Paths;
	if (const UCoopBerlinArrival* const Units = WorldBuilderCoopArrival::LoadUnits())
	{
		for (const TPair<EBerlinArrivalUnit, TSoftClassPtr<AActor>>& Unit : Units->Classes)
		{
			Paths.AddUnique(Unit.Value.ToSoftObjectPath().ToString());
		}
	}
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	for (int32 Index = 0; IsValid(Catalog) && Index < Document.Objects.Num(); ++Index)
	{
		const FWorldBuilderCatalogEntry* const Entry = Catalog->FindEntry(Document.Objects[Index].CatalogId);
		if (Entry && Entry->GetHasOwner())
		{
			Paths.AddUnique(Entry->ActorClass.ToSoftObjectPath().ToString());
		}
	}
	WorldBuilderCoopDirectorPrivate::AddClassesOfEnemyBase(Paths);
	if (Document.Header.Type == EWorldBuilderMapType::Skirmish || Document.Mission.EnemyAI.bIsForge)
	{
		WorldBuilderCoopDirectorPrivate::AddClassesOfForge(Paths);
	}
	return Paths;
}

// ----------------------------------------------------------------------------------------------------------- Start

void UWorldBuilderCoopDirector::InitMatch(const TSharedRef<FWorldBuilderDocument>& Document, UWorldBuilderTerrain& Terrain,
                                          const TArray<TWeakObjectPtr<AActor>>& Objects)
{
	M_Document = Document;
	M_Terrain = &Terrain;
	M_Objects = Objects;
	M_ArrivalUnits = WorldBuilderCoopArrival::LoadUnits();
	const FRTSCoopMatchSetup* const Setup = URTSLobbyService::Frozen(GetWorld());
	if (Setup && Setup->Shared.IsSkirmish())
	{
		M_Skirmish = MakeShared<FWorldBuilderNetSkirmish>(*Setup);
	}
	SpawnPlayerStarts();
	SpawnStatus();
}

int32 UWorldBuilderCoopDirector::GetStartIndex(const int32 Player) const
{
	const int32 Index = Player - 1;
	if (not M_Skirmish.IsValid())
	{
		return Index;
	}
	const TArray<FSkirmishResolvedPlayer>& Players = M_Skirmish->GetPlayers();
	return Players.IsValidIndex(Index) ? Players[Index].StartPosition : INDEX_NONE;
}

void UWorldBuilderCoopDirector::SpawnPlayerStarts() const
{
	using namespace WorldBuilderCoopDirectorPrivate;
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		It->PlayerStartTag = NAME_None;
	}
	for (const uint8 Seat : {FRTSMatchSlots::Host, FRTSMatchSlots::Guest})
	{
		const int32 StartIndex = GetStartIndex(Seat);
		if (not M_Document->Header.Starts.IsValidIndex(StartIndex))
		{
			RTSFunctionLibrary::ReportError(TEXT("Custom co-op map: a player has no start."));
			return;
		}
		const FWorldBuilderStart& Start = M_Document->Header.Starts[StartIndex];
		const FVector Flat(Start.Position, 0.0);
		const FVector Location = Flat + FVector::UpVector * (M_Terrain->GetGroundZ(Flat) + PlayerStartHeightCm);
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SpawnParameters.Name = FName(*FString::Printf(TEXT("CustomMapPlayerStart_%d"), Seat));
		APlayerStart* const PlayerStart =
			GetWorld()->SpawnActor<APlayerStart>(Location, FRotator(0.0, Start.Yaw, 0.0), SpawnParameters);
		if (IsValid(PlayerStart))
		{
			PlayerStart->PlayerStartTag = FName(*LexToString(Seat));
		}
	}
}

void UWorldBuilderCoopDirector::SpawnStatus()
{
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.Name = WorldBuilderCoopDirectorPrivate::StatusName;
	M_Status = GetWorld()->SpawnActor<AWorldBuilderCoopStatus>(SpawnParameters);
	if (not GetIsValidStatus())
	{
		return;
	}
	// Both PCs have it from the start, like an actor that is saved in the level.
	M_Status->bNetStartup = true;
	if (GetWorld()->GetNetMode() == NM_Client)
	{
		// ExchangeNetRoles works once per actor, and the spawn has already used that up.
		M_Status->SwapRoles();
	}
}

bool UWorldBuilderCoopDirector::GetIsValidStatus() const
{
	if (IsValid(M_Status))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_Status"), TEXT("GetIsValidStatus"), this);
	return false;
}

void UWorldBuilderCoopDirector::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (not M_Document.IsValid() || not GetIsValidStatus())
	{
		return;
	}
	const FRTSMatchStart* const Start = FRTSMatchStart::Find(GetWorld());
	if (not Start || not Start->CustomCoop || not Start->bReleased || not Start->Owner.IsValid() || not TryStartView(*Start))
	{
		return;
	}
	if (Start->bHost && not M_Status->GetIsOver())
	{
		M_Status->SetIsFromHost();
		StepHost(*Start);
	}
	Start->CustomCoop->bIsFinished = M_Status->GetIsOver();
	Start->CustomCoop->PlayersOut = M_Status->GetPlayersOut();
	ShowNewTriggers();
	ShowMarks(DeltaTime);
	ShowFilms();
	if (IsValid(M_Hud))
	{
		M_Hud->Refresh(*M_Status, Start->Owner->Local.Seat);
	}
}

bool UWorldBuilderCoopDirector::TryStartView(const FRTSMatchStart& Start)
{
	if (bM_HasView)
	{
		return true;
	}
	ACPPController* const Controller = Start.Owner->Local.Endpoint.Get();
	const int32 StartIndex = GetStartIndex(Start.Owner->Local.Seat);
	if (not IsValid(Controller) || not M_Document->Header.Starts.IsValidIndex(StartIndex))
	{
		return false;
	}
	bM_HasView = true;
	const FVector2D& Position = M_Document->Header.Starts[StartIndex].Position;
	Controller->FocusCameraOnLocation(FVector(Position, M_Terrain->GetGroundZ(FVector(Position, 0.0))));
	ShowHud(*Controller);
	AllowFilms();
	UE_LOG(LogWorldBuilderCoop, Display, TEXT("RTS_CUSTOM_COOP view player=%d start=%d host=%d map=%s"),
	       Start.Owner->Local.Seat, StartIndex, Start.bHost, *M_Document->Header.Name);
	return true;
}

void UWorldBuilderCoopDirector::AllowFilms() const
{
	// The vote of the lobby to skip films does not count: it is hidden on custom maps, and each player can skip here.
	UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	if (IsValid(Mission) && not M_Skirmish.IsValid())
	{
		Mission->AddFilmPlayer();
	}
}

void UWorldBuilderCoopDirector::ShowFilms()
{
	UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	if (not IsValid(Mission) || not IsValid(M_Terrain))
	{
		return;
	}
	if (M_IntroReader.GetBeginsNow(M_Status->GetIsFromHost(), M_Status->GetHasBegunIntro()))
	{
		Mission->PlayCoopIntro(M_Document->Mission, *M_Terrain);
	}
	Mission->AdvanceFilms();
	if (IsValid(M_Hud))
	{
		const bool bIsHidden = Mission->GetScreen().GetIsHoldingView() || Mission->GetFilms().GetIsPlaying();
		M_Hud->SetRenderOpacity(bIsHidden ? 0.f : 1.f);
	}
}

void UWorldBuilderCoopDirector::ShowNewTriggers()
{
	const FWorldBuilderMission& Mission = M_Document->Mission;
	const auto ShowOne = [this, &Mission](const FWorldBuilderShownAction& Shown, const bool bIsOld)
	{
		// Both PCs have the same map, but the numbers came over the net.
		const FWorldBuilderTrigger* const Trigger = Mission.Triggers.IsValidIndex(Shown.Trigger) ? &Mission.Triggers[Shown.Trigger]
		                                                                                         : nullptr;
		const FWorldBuilderStatement* const Listed = Trigger ? Trigger->FindAction(Shown.Action) : nullptr;
		if (not Listed || not IsValid(M_Terrain))
		{
			return;
		}
		const FWorldBuilderStatement Action = WorldBuilderTriggerEffects::Fill(
			WorldBuilderObjectiveTriggers::Resolve(*Trigger, *Listed), Shown);
		if (bIsOld && not WorldBuilderTriggerEffects::GetStaysVisible(Action.Kind))
		{
			return;
		}
		UE_LOG(LogWorldBuilderCoop, Display, TEXT("RTS_CUSTOM_COOP shows trigger %d action %d"), Shown.Trigger, Shown.Action);
		WorldBuilderTriggerEffects::Show(*GetWorld(), *M_Terrain, Mission, Action, Shown);
		if (IsValid(M_Hud))
		{
			M_Hud->ShowObjectiveText(Action);
			M_Hud->NoteEnd(Action);
		}
	};
	M_ShownReader.Read(M_Status->GetShownActions(), M_Status->GetIsFromHost(), ShowOne);
}

void UWorldBuilderCoopDirector::ShowMarks(const float PassedSeconds)
{
	UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	if (M_Status->GetIsOver() && IsValid(Mission))
	{
		Mission->GetScreen().HideCountdown();
		Mission->EndTakeovers();
	}
	if (IsValid(Mission))
	{
		Mission->GetScreen().ShowTimers(*GetWorld(), M_Status->GetIsOver() ? TArray<FWorldBuilderShownTimer>() : M_Status->GetShownTimers());
	}
	M_SecondsUntilMarks -= PassedSeconds;
	if (M_SecondsUntilMarks > 0.f)
	{
		return;
	}
	// The host writes where they are once a second; looking more often also helps a minimap that comes late.
	M_SecondsUntilMarks = WorldBuilderCoopDirectorPrivate::MarkSeconds;
	const TArray<FWorldBuilderTrigger>& Triggers = M_Document->Mission.Triggers;
	for (const FWorldBuilderShownAction& Shown : M_Status->GetShownActions())
	{
		const FWorldBuilderStatement* const Action = Triggers.IsValidIndex(Shown.Trigger)
			                                             ? Triggers[Shown.Trigger].FindAction(Shown.Action) : nullptr;
		if (Action && Action->Kind == EWorldBuilderStatementKind::MarkTarget)
		{
			WorldBuilderTriggerEffects::ShowMark(*GetWorld(), Shown.Trigger, Shown.Action, Action->Icon, Shown.Numbers);
		}
	}
}

void UWorldBuilderCoopDirector::ShowHud(ACPPController& Controller)
{
	M_Hud = CreateWidget<UW_WorldBuilderCoopHud>(&Controller);
	if (not IsValid(M_Hud))
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom co-op map: could not show the objectives."));
		return;
	}
	if (M_Skirmish.IsValid())
	{
		ShowPlayers();
		return;
	}
	TArray<FWorldBuilderObjective> Objectives = M_Document->Mission.Objectives;
	for (int32 Index = 0; Index < Objectives.Num(); ++Index)
	{
		Objectives[Index].Title = WorldBuilderObjectiveTexts::GetTitle(M_Document->Mission, Index).ToString();
		const FString Description = WorldBuilderObjectiveTriggers::GetDescription(M_Document->Mission, Index);
		// As the plate of a mission does.
		Objectives[Index].Description = not Description.TrimStartAndEnd().IsEmpty() ? Description
			: WorldBuilderObjectiveTexts::GetRule(M_Document->Mission.Objectives[Index], M_Document->Mission).ToString();
	}
	if (not M_Document->Mission.GetCanBeWon())
	{
		Objectives.AddDefaulted_GetRef().Title = LOCTEXT("EnemyBase", "Destroy the enemy base").ToString();
	}
	M_Hud->InitObjectives(Objectives);
	for (int32 Index = 0; Index < M_Document->Mission.Objectives.Num(); ++Index)
	{
		M_Hud->SetIsWaiting(Index, WorldBuilderTriggers::GetIsObjectiveHeld(M_Document->Mission, Index));
	}
	M_Hud->AddToViewport(WorldBuilderCoopDirectorPrivate::HudZOrder);
}

void UWorldBuilderCoopDirector::ShowPlayers()
{
	const FRTSMatchStart* const Start = FRTSMatchStart::Find(GetWorld());
	M_Hud->InitPlayers(M_Skirmish->MakeLines(Start->Owner->Local.Seat));
	M_Hud->AddToViewport(WorldBuilderCoopDirectorPrivate::HudZOrder);
}

void UWorldBuilderCoopDirector::LeaveMatch()
{
	if (GetWorld()->GetTimerManager().IsTimerActive(M_LeaveTimer))
	{
		return;
	}
	const bool bStopsGuest = GetWorld()->GetNetMode() != NM_Client && GetIsValidStatus() && not M_Status->GetIsOver();
	if (not bStopsGuest)
	{
		LeaveNow();
		return;
	}
	for (const uint8 Player : {FRTSMatchSlots::Host, FRTSMatchSlots::Guest})
	{
		if (M_Status->GetResultOf(Player) == EWorldBuilderCoopResult::Running)
		{
			M_Status->SetResultOf(Player, EWorldBuilderCoopResult::HostLeft);
		}
	}
	constexpr bool bLoops = false;
	GetWorld()->GetTimerManager().SetTimer(M_LeaveTimer, this, &UWorldBuilderCoopDirector::LeaveNow,
	                                       WorldBuilderCoopDirectorPrivate::LeaveDelaySeconds, bLoops);
}

void UWorldBuilderCoopDirector::LeaveNow() const
{
	if (URTSLobbyService* const Lobby = URTSLobbyService::Active(GetWorld()))
	{
		Lobby->Leave(TEXT("Match left"));
	}
}

// ------------------------------------------------------------------------------------------------------------ Host

void UWorldBuilderCoopDirector::StepHost(const FRTSMatchStart& Start)
{
	const int64 Now = static_cast<int64>(FRTSOwnerView::Simulation(Start));
	if (not M_Arrival.IsValid() && not StartArrival(Now))
	{
		return;
	}
	if (not M_Arrival->Step(Now))
	{
		EndMatch(EWorldBuilderCoopResult::Stopped, M_Arrival->Failure);
		return;
	}
	for (const uint8 Player : {FRTSMatchSlots::Host, FRTSMatchSlots::Guest})
	{
		const FCoopOpening* const Opening = M_Arrival->Seat(Player);
		if (Opening->bGranted || Opening->Phase == ECoopHQPhase::Destroyed)
		{
			Start.CustomCoop->SetSettled(Player);
		}
	}
	if (M_Skirmish.IsValid())
	{
		CheckGuestLeft(Start);
		return;
	}
	if (not bM_HasStartedEnemy && M_Arrival->OpeningReady())
	{
		StartEnemy();
	}
	const UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	if (IsValid(Mission) && Mission->GetHasBegunIntro())
	{
		M_Status->SetHasBegunIntro();
	}
	if (IsValid(Mission) && bM_HasStartedEnemy)
	{
		// More often than the rest, or a clock would jump over a second now and then.
		M_Status->SetShownTimers(Mission->ListShownTimers());
		// Two changes of the light half a second apart take each other's place, so the first must be on its way by then.
		M_Status->SetShownActions(Mission->GetShownActions());
	}
	const double Seconds = GetWorld()->GetTimeSeconds();
	if (Seconds >= M_NextJudgeSeconds)
	{
		M_NextJudgeSeconds = Seconds + WorldBuilderCoopDirectorPrivate::JudgeSeconds;
		JudgeMatch();
	}
}

bool UWorldBuilderCoopDirector::StartArrival(const int64 Now)
{
	M_Arrival = MakeShared<FCoopArrivalDirector>();
	if (not IsValid(M_ArrivalUnits))
	{
		EndMatch(EWorldBuilderCoopResult::Stopped, TEXT("the arriving units are missing"));
		return false;
	}
	FWorldBuilderMapHeader Header = M_Document->Header;
	if (M_Skirmish.IsValid())
	{
		Header.Starts = M_Skirmish->GetHumanStarts(M_Document->Header);
	}
	TArray<FCoopStartArea> Areas;
	FString Error;
	if (not WorldBuilderCoopArrival::MakeAreas(*M_Terrain, Header, *M_ArrivalUnits, M_Objects, Areas, Error))
	{
		EndMatch(EWorldBuilderCoopResult::Stopped, Error);
		return false;
	}
	const FWorldBuilderPlayerRules& Rules = M_Document->Mission.PlayerRules;
	if (Rules.bSetsResources && not M_Skirmish.IsValid())
	{
		M_Arrival->Resources = {Rules.Radixite, Rules.Metal, Rules.VehicleParts};
	}
	if (not M_Arrival->Start(*GetWorld(), *M_ArrivalUnits, Areas, Now))
	{
		EndMatch(EWorldBuilderCoopResult::Stopped, TEXT("arrival refused ") + M_Arrival->Failure);
		return false;
	}
	UE_LOG(LogWorldBuilderCoop, Display, TEXT("RTS_CUSTOM_COOP arrival started"));
	if (M_Skirmish.IsValid())
	{
		StartSkirmish();
	}
	return true;
}

void UWorldBuilderCoopDirector::StartSkirmish()
{
	bM_HasStartedEnemy = true;
	const FRTSCoopMatchSetup* const Setup = URTSLobbyService::Frozen(GetWorld());
	USkirmishMatchSubsystem* const Match = GetWorld()->GetSubsystem<USkirmishMatchSubsystem>();
	if (not Setup || not IsValid(Match))
	{
		EndMatch(EWorldBuilderCoopResult::Stopped, TEXT("the AI players have no match to join"));
		return;
	}
	ApplyDifficulty(*Setup);
	ShareStarts();
	if (not Match->StartSharedAI())
	{
		EndMatch(EWorldBuilderCoopResult::Stopped, TEXT("an AI player could not start"));
		return;
	}
	M_Skirmish->StartJudging(*GetWorld(), *M_Status);
	UE_LOG(LogWorldBuilderCoop, Display, TEXT("RTS_CUSTOM_SKIRMISH started players=%d"), M_Skirmish->GetPlayers().Num());
}

void UWorldBuilderCoopDirector::CheckGuestLeft(const FRTSMatchStart& Start) const
{
	const bool bIsRivalGone = Start.Resume.IsValid() && Start.Resume->Host.Phase == ERTSReturnPhase::Delegated
		&& Start.Resume->Host.Grant.bRivals;
	USkirmishOutcomeSubsystem* const Outcome = GetWorld()->GetSubsystem<USkirmishOutcomeSubsystem>();
	if (not bIsRivalGone || not IsValid(Outcome))
	{
		return;
	}
	// Who leaves has lost, also when an allied AI player fights on.
	if (M_Status->GetResultOf(FRTSMatchSlots::Guest) == EWorldBuilderCoopResult::Running)
	{
		M_Status->SetResultOf(FRTSMatchSlots::Guest, EWorldBuilderCoopResult::Defeat);
	}
	Outcome->Forfeit(FRTSMatchSlots::Guest);
}

void UWorldBuilderCoopDirector::StartEnemy()
{
	bM_HasStartedEnemy = true;
	const FRTSCoopMatchSetup* const Setup = URTSLobbyService::Frozen(GetWorld());
	UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	if (not Setup || not IsValid(Mission))
	{
		EndMatch(EWorldBuilderCoopResult::Stopped, TEXT("the enemy has no match to join"));
		return;
	}
	ApplyDifficulty(*Setup);
	ShareStarts();
	Mission->StartCoopMission(M_Document.ToSharedRef(), *M_Terrain);
	UE_LOG(LogWorldBuilderCoop, Display, TEXT("RTS_CUSTOM_COOP enemy started groups=%d objectives=%d"),
	       M_Document->Mission.Groups.Num(), M_Document->Mission.Objectives.Num());
}

void UWorldBuilderCoopDirector::ApplyDifficulty(const FRTSCoopMatchSetup& Setup) const
{
	const ERTSGameDifficulty Level = Setup.Shared.Difficulty;
	const URTSGameDifficultySettings* const Settings = GetDefault<URTSGameDifficultySettings>();
	const int32* const Percentage = Settings->DifficultyPercentageByLevel.Find(Level);
	FRTSGameDifficulty Difficulty;
	Difficulty.DifficultyLevel = Level;
	Difficulty.DifficultyPercentage = Percentage ? *Percentage : Difficulty.DifficultyPercentage;
	Difficulty.bIsInitialized = true;
	if (URTSGameInstance* const GameInstance = FRTS_Statics::GetRTSGameInstance(this))
	{
		GameInstance->SetSelectedGameDifficulty(Difficulty);
	}
	if (AMissionManager* const Manager = FRTS_Statics::GetGameMissionManager(this))
	{
		Manager->SetMissionDifficulty(Difficulty.DifficultyPercentage, Level);
	}
}

void UWorldBuilderCoopDirector::ShareStarts() const
{
	UWorldBuilderCustomMaps* const CustomMaps = GetWorld()->GetGameInstance()->GetSubsystem<UWorldBuilderCustomMaps>();
	USkirmishMatchSubsystem* const Match = GetWorld()->GetSubsystem<USkirmishMatchSubsystem>();
	UWorldBuilderMapDefinition* const Map = IsValid(CustomMaps) ? CustomMaps->UpdateDefinition(M_Document->Header) : nullptr;
	if (not IsValid(Map) || not IsValid(Match))
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom co-op map: the enemy AI does not know the start positions."));
		return;
	}
	if (M_Skirmish.IsValid())
	{
		Match->ShareStarts(*Map, M_Skirmish->GetPlayers());
		return;
	}
	constexpr int32 PlayersTeam = 1;
	constexpr int32 EnemyTeam = 2;
	TArray<FSkirmishResolvedPlayer> Players;
	for (const uint8 Seat : {FRTSMatchSlots::Host, FRTSMatchSlots::Guest, FRTSMatchSlots::Soviet})
	{
		FSkirmishResolvedPlayer& Player = Players.AddDefaulted_GetRef();
		Player.Player = Seat;
		Player.StartPosition = Seat - 1;
		Player.bIsHuman = Seat != FRTSMatchSlots::Soviet;
		Player.RelationTeam = Player.bIsHuman ? PlayersTeam : EnemyTeam;
	}
	Match->ShareStarts(*Map, Players);
}

// ------------------------------------------------------------------------------------------------------------- End

void UWorldBuilderCoopDirector::JudgeMatch()
{
	if (M_Arrival->AliveMask() != WorldBuilderCoopDirectorPrivate::BothPlayers)
	{
		EndMatch(EWorldBuilderCoopResult::Defeat, TEXT("a headquarters was destroyed"));
		return;
	}
	UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	if (not bM_HasStartedEnemy || not IsValid(Mission))
	{
		return;
	}
	const TArray<int32> ObjectivesLeft = Mission->GetObjectivesLeft();
	M_Status->SetObjectivesLeft(ObjectivesLeft);
	M_Status->SetHappenedTriggers(static_cast<uint32>(Mission->CountHappenedTriggers()));
	const EWorldBuilderOutcome Forced = Mission->GetForcedOutcome();
	if (Forced != EWorldBuilderOutcome::Open)
	{
		const bool bIsWon = Forced == EWorldBuilderOutcome::Won;
		EndMatch(bIsWon ? EWorldBuilderCoopResult::Victory : EWorldBuilderCoopResult::Defeat, TEXT("a trigger ends the match"));
		return;
	}
	if (WorldBuilderObjectives::GetOutcome(M_Document->Mission.Objectives, ObjectivesLeft) == EWorldBuilderOutcome::Lost)
	{
		EndMatch(EWorldBuilderCoopResult::Defeat, TEXT("an objective has failed"));
		return;
	}
	M_ChecksWon = GetIsWon(*Mission, ObjectivesLeft) ? M_ChecksWon + 1 : 0;
	if (M_ChecksWon >= WorldBuilderCoopDirectorPrivate::ChecksToWin)
	{
		EndMatch(EWorldBuilderCoopResult::Victory, TEXT("the enemy is beaten"));
	}
}

bool UWorldBuilderCoopDirector::GetIsWon(UWorldBuilderMissionSubsystem& Mission, const TArray<int32>& ObjectivesLeft) const
{
	// Bonus objectives alone, or things to protect, do not end the match.
	if (not M_Document->Mission.GetCanBeWon())
	{
		return Mission.GetIsEnemyBaseGone();
	}
	return WorldBuilderObjectives::GetOutcome(M_Document->Mission.Objectives, ObjectivesLeft) == EWorldBuilderOutcome::Won;
}

void UWorldBuilderCoopDirector::EndMatch(const EWorldBuilderCoopResult Result, const FString& Reason)
{
	UE_LOG(LogWorldBuilderCoop, Display, TEXT("RTS_CUSTOM_COOP ended result=%d reason=%s"), static_cast<int32>(Result), *Reason);
	if (Result == EWorldBuilderCoopResult::Stopped)
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom co-op map: ") + Reason);
	}
	M_Status->SetResult(Result);
}

#undef LOCTEXT_NAMESPACE
