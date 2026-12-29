// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertDirector.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "EngineUtils.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "RTS_Survival/Missions/Velbert/Checkpoints/VelbertCheckpointRules.h"
#include "RTS_Survival/Missions/Velbert/Checkpoints/VelbertStartSubsystem.h"
#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"
#include "RTS_Survival/Environment/Velbert/Living/VelbertLivingSubsystem.h"
#include "RTS_Survival/Missions/Velbert/Data/VelbertFilms.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertColumnPart.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertEnemyPart.h"
#include "RTS_Survival/Missions/Velbert/Guns/VelbertGunsPart.h"
#include "RTS_Survival/Missions/Velbert/Guns/VelbertSpotterPart.h"
#include "RTS_Survival/Missions/Velbert/Hud/VelbertScreenPart.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertCommandsPart.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertCameraPart.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertInfantryRingPart.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertLedgerPart.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertPlayerPart.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertRepairPart.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertScenesPart.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertSitesPart.h"
#include "RTS_Survival/Missions/Velbert/Stages/VelbertStage.h"
#include "RTS_Survival/Missions/Velbert/State/VelbertStateful.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace VelbertDirectorPrivate
{
	constexpr float StepSeconds = 0.25f;
	constexpr double TraceTop = 20000.0;
	constexpr double TraceBottom = -5000.0;
	const FVector NavExtent(800.0, 800.0, 20000.0);

	// The baskets (VEL_Demeter_1..3) are left out: the mission runs without them.
	const TCHAR* const Tags[] = {
		TEXT("VEL_Mill_1"), TEXT("VEL_Mill_2"), TEXT("VEL_Mill_3"), TEXT("VEL_Evacuation"),
		TEXT("VEL_Lie_1"), TEXT("VEL_Lie_2"), TEXT("VEL_Lie_3"), TEXT("VEL_Train_1"), TEXT("VEL_Train_2"), TEXT("VEL_Train_3"),
		TEXT("VEL_Dummy_1_1"), TEXT("VEL_Dummy_1_2"), TEXT("VEL_Dummy_1_3"), TEXT("VEL_Dummy_1_4"),
		TEXT("VEL_Dummy_2_1"), TEXT("VEL_Dummy_2_2"), TEXT("VEL_Dummy_2_3"), TEXT("VEL_Dummy_2_4"),
		TEXT("VEL_Dummy_3_1"), TEXT("VEL_Dummy_3_2"), TEXT("VEL_Dummy_3_3"), TEXT("VEL_Dummy_3_4"),
		TEXT("VEL_ControlBunker"), TEXT("VEL_ObservationPost"), TEXT("VEL_BrokenBridge"),
		TEXT("VEL_GunPlace_1"), TEXT("VEL_GunPlace_2"), TEXT("VEL_GunPlace_3")
	};

	constexpr double LongestWaitForDifficulty = 3.0;

	AEnemyController* FindEnemy(const UObject& Context)
	{
		return FRTS_Statics::GetEnemyController(&Context);
	}
}

AVelbertDirector::AVelbertDirector()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Sites = CreateDefaultSubobject<UVelbertSitesPart>(TEXT("Sites"));
	PlayerPart = CreateDefaultSubobject<UVelbertPlayerPart>(TEXT("PlayerPart"));
	Camera = CreateDefaultSubobject<UVelbertCameraPart>(TEXT("Camera"));
	Repair = CreateDefaultSubobject<UVelbertRepairPart>(TEXT("Repair"));
	Commands = CreateDefaultSubobject<UVelbertCommandsPart>(TEXT("Commands"));
	Guns = CreateDefaultSubobject<UVelbertGunsPart>(TEXT("Guns"));
	Spotter = CreateDefaultSubobject<UVelbertSpotterPart>(TEXT("Spotter"));
	EnemyPart = CreateDefaultSubobject<UVelbertEnemyPart>(TEXT("EnemyPart"));
	Column = CreateDefaultSubobject<UVelbertColumnPart>(TEXT("Column"));
	Scenes = CreateDefaultSubobject<UVelbertScenesPart>(TEXT("Scenes"));
	Screen = CreateDefaultSubobject<UVelbertScreenPart>(TEXT("Screen"));
	InfantryRings = CreateDefaultSubobject<UVelbertInfantryRingPart>(TEXT("InfantryRings"));
	Ledger = CreateDefaultSubobject<UVelbertLedgerPart>(TEXT("Ledger"));
}

AVelbertDirector* AVelbertDirector::Get(const UObject* const Context)
{
	const UWorld* const World = IsValid(Context) ? Context->GetWorld() : nullptr;
	if (not IsValid(World))
	{
		return nullptr;
	}
	for (TActorIterator<AVelbertDirector> It(World); It; ++It)
	{
		return *It;
	}
	return nullptr;
}

TArray<UVelbertPart*> AVelbertDirector::GetParts() const
{
	// Sites first: the others ask for its actors. The screen last: it shows what the others did.
	return {Sites, PlayerPart, Camera, Repair, Commands, Guns, Spotter, EnemyPart, Column, Scenes, InfantryRings, Ledger, Screen};
}

void AVelbertDirector::BeginPlay()
{
	Super::BeginPlay();
	if (not GetHasData())
	{
		RTSFunctionLibrary::ReportError(TEXT("Velbert: the director has no data assets. Place BP_VelbertDirector."));
		return;
	}
	constexpr bool bIsLooping = true;
	GetWorldTimerManager().SetTimer(M_Timer, this, &AVelbertDirector::WaitUntilReady,
	                                VelbertDirectorPrivate::StepSeconds, bIsLooping);
}

void AVelbertDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(M_Timer);
	Super::EndPlay(EndPlayReason);
}

bool AVelbertDirector::GetHasData() const
{
	return IsValid(Tuning) && IsValid(Layout) && IsValid(Forces);
}

void AVelbertDirector::WaitUntilReady()
{
	AEnemyController* const Enemy = VelbertDirectorPrivate::FindEnemy(*this);
	const bool bHasPlayer = IsValid(FRTS_Statics::GetRTSController(this));
	if (not IsValid(Enemy) || not bHasPlayer)
	{
		return;
	}
	if (not EnemyPlacement::TryGetGameDifficulty(this, M_Difficulty))
	{
		// The map played on its own, not from the campaign, may never get one.
		if (GetWorld()->GetTimeSeconds() < VelbertDirectorPrivate::LongestWaitForDifficulty)
		{
			return;
		}
		M_Difficulty = ERTSGameDifficulty::Normal;
	}
	M_Enemy = Enemy;
	GetWorldTimerManager().ClearTimer(M_Timer);
	StartMission();
}

void AVelbertDirector::StartMission()
{
	const FVelbertNumbers Numbers = Tuning->MakeClock(M_Difficulty);
	const FVelbertCheckpoint* const Checkpoint = UVelbertStartSubsystem::TakeCheckpoint(*this);
	M_StartCheckpoint = Checkpoint ? Checkpoint->Name : NAME_None;
	M_Rules.Start(Numbers, Checkpoint ? VelbertCheckpointRules::MakeState(Numbers, *Checkpoint)
	                                  : VelbertCheckpointRules::MakeFreshState(Numbers));
	for (UVelbertPart* const Part : GetParts())
	{
		Part->JoinDirector(*this);
	}
	for (UVelbertPart* const Part : GetParts())
	{
		Part->BeginPart();
	}
	ReportMissingActors();
	constexpr bool bIsInstant = true;
	for (UVelbertPart* const Part : GetParts())
	{
		Part->Match(M_Rules.GetState(), bIsInstant);
	}
	if (Checkpoint)
	{
		for (UVelbertPart* const Part : GetParts())
		{
			Part->ApplyCheckpoint(*Checkpoint);
		}
	}
	// The checkpoint at minute 0 is the real beginning, with its film.
	if (not Checkpoint || Checkpoint->Clock <= 0.f)
	{
		M_PlayedInto.Add(EVelbertStageId::DarkStart);
	}
	bM_IsReady = true;
	M_LastStep = GetWorld()->GetTimeSeconds();
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT start checkpoint=%s difficulty=%d"),
	       *M_StartCheckpoint.ToString(), static_cast<int32>(M_Difficulty));
	OnReady.Broadcast();
	constexpr bool bIsLooping = true;
	GetWorldTimerManager().SetTimer(M_Timer, this, &AVelbertDirector::StepMission,
	                                VelbertDirectorPrivate::StepSeconds, bIsLooping);
}

void AVelbertDirector::StepMission()
{
	const double Now = GetWorld()->GetTimeSeconds();
	const float Seconds = static_cast<float>(Now - M_LastStep);
	M_LastStep = Now;
	for (UVelbertPart* const Part : GetParts())
	{
		Part->Step(Seconds);
	}
	// Watching a film costs no time.
	SkipSeconds(GetIsFilmPlaying() ? 0.f : Seconds * M_TimeLapse);
}

void AVelbertDirector::SkipSeconds(const float Seconds)
{
	M_Rules.Advance(Seconds);
	HandOut();
}

void AVelbertDirector::HandOut()
{
	if (bM_IsHandingOut)
	{
		return;
	}
	const TGuardValue<bool> Guard(bM_IsHandingOut, true);
	const TArray<FVelbertEvent> Events = M_Rules.TakeEvents();
	if (Events.IsEmpty())
	{
		return;
	}
	constexpr bool bIsInstant = false;
	for (UVelbertPart* const Part : GetParts())
	{
		Part->Match(M_Rules.GetState(), bIsInstant);
	}
	for (const FVelbertEvent& Event : Events)
	{
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT event %s stage=%s place=%s site=%s clue=%s n=%d v=%.2f clock=%.0f"),
		       *UEnum::GetValueAsString(Event.Type), *UEnum::GetValueAsString(Event.Stage),
		       *UEnum::GetValueAsString(Event.Place), *UEnum::GetValueAsString(Event.Site),
		       *UEnum::GetValueAsString(Event.Clue), Event.Number, Event.Value,
		       M_Rules.GetState().Clock);
		if (Event.Type == EVelbertEventType::StageStarted)
		{
			M_PlayedInto.Add(Event.Stage);
		}
		for (UVelbertPart* const Part : GetParts())
		{
			Part->Hear(Event);
		}
		OnVelbertEvent.Broadcast(Event);
	}
}

const FVelbertFilm* AVelbertDirector::FindFilm(const FName Film) const
{
	return IsValid(Films) ? Films->Films.Find(Film) : nullptr;
}

void AVelbertDirector::NoteFilm(UVelbertStage& Stage, const FName Film)
{
	Camera->Release();
	M_FilmStage = &Stage;
	M_Film = Film;
}

void AVelbertDirector::NoteMainStage(UVelbertStage& Stage)
{
	M_MainStage = &Stage;
}

bool AVelbertDirector::PlayFilm(const FName Film)
{
	return FindFilm(Film) && M_MainStage.IsValid() && M_MainStage->PlayFilm(Film);
}

void AVelbertDirector::CutFilm()
{
	if (GetIsFilmPlaying())
	{
		M_FilmStage->CutFilm();
	}
}

bool AVelbertDirector::GetIsFilmPlaying() const
{
	return M_FilmStage.IsValid() && M_FilmStage->GetIsShowingFilm();
}

FVector AVelbertDirector::GetGround(const FVector2D& Place) const
{
	using namespace VelbertDirectorPrivate;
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

bool AVelbertDirector::TryGetGround(const FName PointId, FVector& OutGround) const
{
	FVector2D Place;
	if (not Layout->TryGetPoint(PointId, Place))
	{
		return false;
	}
	OutGround = GetGround(Place);
	return true;
}

TArray<FVector> AVelbertDirector::GetGroundPath(const FName PathId) const
{
	TArray<FVector> Ground;
	const FVelbertPath* const Path = Layout->FindPath(PathId);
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

AActor* AVelbertDirector::FindTagged(const FName Tag) const
{
	return Sites->FindTagged(Tag);
}

void AVelbertDirector::SetTaggedState(const FName Tag, const int32 State, const bool bInstant) const
{
	AActor* const Actor = FindTagged(Tag);
	if (not IsValid(Actor) || not Actor->Implements<UVelbertStateful>()
		|| IVelbertStateful::Execute_GetVelbertState(Actor) == State)
	{
		return;
	}
	IVelbertStateful::Execute_SetVelbertState(Actor, State, bInstant);
	// Lamps, smoke and fires that follow this actor look at it only now and then; at a checkpoint they must not play what is over.
	if (UVelbertLivingSubsystem* const Living = GetWorld()->GetSubsystem<UVelbertLivingSubsystem>())
	{
		Living->OnHostStateSet(Tag, Actor, bInstant);
	}
}

void AVelbertDirector::ReportMissingActors() const
{
	for (const TCHAR* const Tag : VelbertDirectorPrivate::Tags)
	{
		const AActor* const Actor = FindTagged(FName(Tag));
		if (not IsValid(Actor))
		{
			UE_LOG(LogVelbert, Warning, TEXT("RTS_VELBERT missing actor %s"), Tag);
			continue;
		}
		if (not Actor->Implements<UVelbertStateful>())
		{
			UE_LOG(LogVelbert, Warning, TEXT("RTS_VELBERT %s (%s) has no Velbert state"), Tag, *Actor->GetName());
		}
	}
}
