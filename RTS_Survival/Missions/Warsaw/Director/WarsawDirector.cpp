// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawDirector.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "EngineUtils.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "RTS_Survival/Missions/Warsaw/Checkpoints/WarsawCheckpointRules.h"
#include "RTS_Survival/Missions/Warsaw/Checkpoints/WarsawStartSubsystem.h"
#include "RTS_Survival/Missions/Warsaw/Data/WarsawData.h"
#include "RTS_Survival/Missions/Warsaw/Data/WarsawFilms.h"
#include "RTS_Survival/Missions/Warsaw/Enemy/WarsawEnemyPart.h"
#include "RTS_Survival/Missions/Warsaw/Hud/WarsawScreenPart.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawConvoysPart.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawPlayerPart.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawSitesPart.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawTrucksPart.h"
#include "RTS_Survival/Missions/Warsaw/Poles/WarsawPolesPart.h"
#include "RTS_Survival/Missions/Warsaw/Stages/WarsawStage.h"
#include "RTS_Survival/Missions/Warsaw/State/WarsawStateful.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace WarsawDirectorPrivate
{
	constexpr float StepSeconds = 0.25f;
	constexpr double TraceTop = 20000.0;
	constexpr double TraceBottom = -5000.0;
	const FVector NavExtent(800.0, 800.0, 20000.0);

	const TCHAR* const Tags[] = {
		TEXT("WAR_Silo_1"), TEXT("WAR_Silo_2"), TEXT("WAR_Silo_3"), TEXT("WAR_Silo_4"), TEXT("WAR_MainGate"),
		TEXT("WAR_SecondWay"), TEXT("WAR_Pocket_Brewery"), TEXT("WAR_Pocket_Power"), TEXT("WAR_Pocket_OldTown"),
		TEXT("WAR_Weigh"), TEXT("WAR_Dump"), TEXT("WAR_Junction"), TEXT("WAR_PalmHouse")
	};

	constexpr double LongestWaitForDifficulty = 3.0;

	AEnemyController* FindEnemy(const UObject& Context)
	{
		return FRTS_Statics::GetEnemyController(&Context);
	}
}

AWarsawDirector::AWarsawDirector()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Sites = CreateDefaultSubobject<UWarsawSitesPart>(TEXT("Sites"));
	PlayerPart = CreateDefaultSubobject<UWarsawPlayerPart>(TEXT("PlayerPart"));
	Trucks = CreateDefaultSubobject<UWarsawTrucksPart>(TEXT("Trucks"));
	Convoys = CreateDefaultSubobject<UWarsawConvoysPart>(TEXT("Convoys"));
	EnemyPart = CreateDefaultSubobject<UWarsawEnemyPart>(TEXT("EnemyPart"));
	Poles = CreateDefaultSubobject<UWarsawPolesPart>(TEXT("Poles"));
	Screen = CreateDefaultSubobject<UWarsawScreenPart>(TEXT("Screen"));
}

AWarsawDirector* AWarsawDirector::Get(const UObject* const Context)
{
	const UWorld* const World = IsValid(Context) ? Context->GetWorld() : nullptr;
	if (not IsValid(World))
	{
		return nullptr;
	}
	for (TActorIterator<AWarsawDirector> It(World); It; ++It)
	{
		return *It;
	}
	return nullptr;
}

TArray<UWarsawPart*> AWarsawDirector::GetParts() const
{
	// Sites first: the others ask for its actors. The screen last: it shows what the others did.
	return {Sites, PlayerPart, Trucks, Convoys, EnemyPart, Poles, Screen};
}

void AWarsawDirector::BeginPlay()
{
	Super::BeginPlay();
	if (not GetHasData())
	{
		RTSFunctionLibrary::ReportError(TEXT("Warsaw: the director has no data assets. Place BP_WarsawDirector."));
		return;
	}
	constexpr bool bIsLooping = true;
	GetWorldTimerManager().SetTimer(M_Timer, this, &AWarsawDirector::WaitUntilReady,
	                                WarsawDirectorPrivate::StepSeconds, bIsLooping);
}

void AWarsawDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(M_Timer);
	Super::EndPlay(EndPlayReason);
}

bool AWarsawDirector::GetHasData() const
{
	return IsValid(Tuning) && IsValid(Layout) && IsValid(Forces);
}

void AWarsawDirector::WaitUntilReady()
{
	AEnemyController* const Enemy = WarsawDirectorPrivate::FindEnemy(*this);
	const bool bHasPlayer = IsValid(FRTS_Statics::GetRTSController(this));
	if (not IsValid(Enemy) || not bHasPlayer)
	{
		return;
	}
	if (not EnemyPlacement::TryGetGameDifficulty(this, M_Difficulty))
	{
		// The map played on its own, not from the campaign, may never get one.
		if (GetWorld()->GetTimeSeconds() < WarsawDirectorPrivate::LongestWaitForDifficulty)
		{
			return;
		}
		M_Difficulty = ERTSGameDifficulty::Normal;
	}
	M_Enemy = Enemy;
	GetWorldTimerManager().ClearTimer(M_Timer);
	StartMission();
}

void AWarsawDirector::StartMission()
{
	const FWarsawNumbers Numbers = Tuning->MakeClock(M_Difficulty);
	const FWarsawCheckpoint* const Checkpoint = UWarsawStartSubsystem::TakeCheckpoint(*this);
	const int32 Seed = UWarsawStartSubsystem::GetSeed(*this);
	M_StartCheckpoint = Checkpoint ? Checkpoint->Name : NAME_None;
	M_Rules.Start(Numbers, Checkpoint ? WarsawCheckpointRules::MakeState(Numbers, *Checkpoint, Seed)
	                                  : WarsawCheckpointRules::MakeFreshState(Numbers, Seed));
	for (UWarsawPart* const Part : GetParts())
	{
		Part->JoinDirector(*this);
	}
	for (UWarsawPart* const Part : GetParts())
	{
		Part->BeginPart();
	}
	ReportMissingActors();
	constexpr bool bIsInstant = true;
	for (UWarsawPart* const Part : GetParts())
	{
		Part->Match(M_Rules.GetState(), bIsInstant);
	}
	if (Checkpoint)
	{
		for (UWarsawPart* const Part : GetParts())
		{
			Part->ApplyCheckpoint(*Checkpoint);
		}
	}
	// The checkpoint at minute 0 is the real beginning, with its film.
	if (not Checkpoint || Checkpoint->Clock <= 0.f)
	{
		M_PlayedInto.Add(EWarsawStageId::Praga);
	}
	bM_IsReady = true;
	M_LastStep = GetWorld()->GetTimeSeconds();
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW start checkpoint=%s difficulty=%d seed=%d"),
	       *M_StartCheckpoint.ToString(), static_cast<int32>(M_Difficulty), Seed);
	OnReady.Broadcast();
	constexpr bool bIsLooping = true;
	GetWorldTimerManager().SetTimer(M_Timer, this, &AWarsawDirector::StepMission,
	                                WarsawDirectorPrivate::StepSeconds, bIsLooping);
}

void AWarsawDirector::StepMission()
{
	const double Now = GetWorld()->GetTimeSeconds();
	const float Seconds = static_cast<float>(Now - M_LastStep);
	M_LastStep = Now;
	for (UWarsawPart* const Part : GetParts())
	{
		Part->Step(Seconds);
	}
	// Watching a film costs no seed and no food.
	SkipSeconds(GetIsFilmPlaying() ? 0.f : Seconds * M_TimeLapse);
}

void AWarsawDirector::SkipSeconds(const float Seconds)
{
	M_Rules.Advance(Seconds);
	HandOut();
}

void AWarsawDirector::HandOut()
{
	if (bM_IsHandingOut)
	{
		return;
	}
	const TGuardValue<bool> Guard(bM_IsHandingOut, true);
	const TArray<FWarsawEvent> Events = M_Rules.TakeEvents();
	if (Events.IsEmpty())
	{
		return;
	}
	constexpr bool bIsInstant = false;
	for (UWarsawPart* const Part : GetParts())
	{
		Part->Match(M_Rules.GetState(), bIsInstant);
	}
	for (const FWarsawEvent& Event : Events)
	{
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW event %s stage=%s pocket=%s road=%s raid=%s site=%s n=%d v=%.2f clock=%.0f"),
		       *UEnum::GetValueAsString(Event.Type), *UEnum::GetValueAsString(Event.Stage),
		       *UEnum::GetValueAsString(Event.Pocket), *UEnum::GetValueAsString(Event.Road),
		       *UEnum::GetValueAsString(Event.Raid), *UEnum::GetValueAsString(Event.Site), Event.Number, Event.Value,
		       M_Rules.GetState().Clock);
		if (Event.Type == EWarsawEventType::StageStarted)
		{
			M_PlayedInto.Add(Event.Stage);
		}
		for (UWarsawPart* const Part : GetParts())
		{
			Part->Hear(Event);
		}
		OnWarsawEvent.Broadcast(Event);
	}
}

const FWarsawFilm* AWarsawDirector::FindFilm(const FName Film) const
{
	return IsValid(Films) ? Films->Films.Find(Film) : nullptr;
}

void AWarsawDirector::NoteFilm(UWarsawStage& Stage)
{
	M_FilmStage = &Stage;
}

void AWarsawDirector::CutFilm()
{
	if (GetIsFilmPlaying())
	{
		M_FilmStage->CutFilm();
	}
}

bool AWarsawDirector::GetIsFilmPlaying() const
{
	return M_FilmStage.IsValid() && M_FilmStage->GetIsShowingFilm();
}

FVector AWarsawDirector::GetGround(const FVector2D& Place) const
{
	using namespace WarsawDirectorPrivate;
	const FVector Top(Place, TraceTop);
	const FVector Bottom(Place, TraceBottom);
	FHitResult Hit;
	const FCollisionObjectQueryParams Static(ECC_WorldStatic);
	const bool bIsHit = GetWorld()->LineTraceSingleByObjectType(Hit, Top, Bottom, Static);
	const FVector Seen = bIsHit ? Hit.ImpactPoint : FVector(Place, 0.0);
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FNavLocation Found;
	const bool bIsOnNav = IsValid(Navigation) && Navigation->ProjectPointToNavigation(Seen, Found, NavExtent);
	return bIsOnNav ? Found.Location : Seen;
}

bool AWarsawDirector::TryGetGround(const FName PointId, FVector& OutGround) const
{
	FVector2D Place;
	if (not Layout->TryGetPoint(PointId, Place))
	{
		return false;
	}
	OutGround = GetGround(Place);
	return true;
}

TArray<FVector> AWarsawDirector::GetGroundPath(const FName PathId) const
{
	TArray<FVector> Ground;
	const FWarsawPath* const Path = Layout->FindPath(PathId);
	if (not Path)
	{
		return Ground;
	}
	for (const FVector2D& Point : Path->Points)
	{
		Ground.Add(GetGround(Point));
	}
	return Ground;
}

AActor* AWarsawDirector::FindTagged(const FName Tag) const
{
	return Sites->FindTagged(Tag);
}

void AWarsawDirector::SetTaggedState(const FName Tag, const int32 State, const bool bInstant) const
{
	AActor* const Actor = FindTagged(Tag);
	if (not IsValid(Actor) || not Actor->Implements<UWarsawStateful>()
		|| IWarsawStateful::Execute_GetWarsawState(Actor) == State)
	{
		return;
	}
	IWarsawStateful::Execute_SetWarsawState(Actor, State, bInstant);
}

void AWarsawDirector::ReportMissingActors() const
{
	for (const TCHAR* const Tag : WarsawDirectorPrivate::Tags)
	{
		const AActor* const Actor = FindTagged(FName(Tag));
		if (not IsValid(Actor))
		{
			UE_LOG(LogWarsaw, Warning, TEXT("RTS_WARSAW missing actor %s"), Tag);
			continue;
		}
		if (not Actor->Implements<UWarsawStateful>())
		{
			UE_LOG(LogWarsaw, Warning, TEXT("RTS_WARSAW %s (%s) has no Warsaw state"), Tag, *Actor->GetName());
		}
	}
}
