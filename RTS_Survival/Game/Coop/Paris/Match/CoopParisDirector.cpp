// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisDirector.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "Components/BoxComponent.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/Camera/CameraPawn.h"

#include "CoopParisHost.h"
#include "CoopParisStatus.h"
#include "RTS_Survival/Enemy/EnemyDirector/EnemyDirector.h"
#include "RTS_Survival/Enemy/EnemyDirector/EnemyDirectorPlayersSubsystem.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Interfaces/AttackMove/AttackMoveSight.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Game/Coop/Paris/Data/CoopParisData.h"
#include "RTS_Survival/Game/Coop/Paris/Films/CoopParisFilmCatalogue.h"
#include "RTS_Survival/Game/Coop/Paris/Films/CoopParisFilms.h"
#include "RTS_Survival/Game/Coop/Paris/Gifts/CoopParisGifts.h"
#include "RTS_Survival/Game/Coop/Paris/Hud/CoopParisHud.h"
#include "RTS_Survival/Game/Coop/Paris/Metro/CoopParisMetro.h"
#include "RTS_Survival/Game/Coop/Paris/Stages/CoopParisMissionManager.h"
#include "RTS_Survival/Game/Coop/Players/Arrival/CoopArrivalDirector.h"
#include "RTS_Survival/Game/Net/Lobby/RTSLobbyService.h"
#include "RTS_Survival/Game/Net/Players/RTSOwnerSession.h"
#include "RTS_Survival/Game/Net/Resume/RTSResumeSession.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/GameUI/Coop/RTSOwnerView.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderCoopArrival.h"

CSV_DEFINE_CATEGORY(CoopParis, true);

namespace CoopParisDirectorPrivate
{
	// Never-explored ground shows dimly, as on the Berlin map.
	constexpr float UnexploredReveal = 0.1f;
	// Time for the last status to reach the guest.
	constexpr float LeaveDelaySeconds = 1.5f;
	const FName CameraLimit(TEXT("CoopParis"));
	// Higher than any ground or camera.
	constexpr double CameraBoxHeightCm = 50000.0;
}

bool UCoopParisDirector::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

TStatId UCoopParisDirector::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UCoopParisDirector, STATGROUP_Tickables);
}

bool UCoopParisDirector::GetIsParisMatch(const UWorld& World)
{
	const FRTSCoopMatchSetup* const Setup = URTSLobbyService::Frozen(&World);
	return Setup && World.URL.HasOption(TEXT("RTSCoop")) && Setup->Shared.Map == ERTSCoopMap::Paris;
}

void UCoopParisDirector::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	bM_IsParisMatch = GetIsParisMatch(InWorld);
	if (not bM_IsParisMatch)
	{
		return;
	}
	M_Status = ACoopParisStatus::Create(InWorld);
	// Only the host makes the Soviet controller; the guest needs the director for the emblems on the vehicles.
	if (auto* const Directors = InWorld.GetSubsystem<UEnemyDirectorPlayersSubsystem>())
	{
		Directors->SetPlayerEnemyDirector(FRTSMatchSlots::Soviet, EEnemyDirector::DirectorOfHarvest);
	}
	LoadParts();
}

void UCoopParisDirector::LoadParts()
{
	M_Data = UCoopParisData::Load();
	M_ArrivalUnits = WorldBuilderCoopArrival::LoadUnits();
	M_FilmCatalogue = UCoopParisFilmCatalogue::Load();
	M_Manager = ACoopParisMissionManager::FindOrCreate(*GetWorld());
	const bool bHasStages = IsValid(M_Manager) && M_Manager->GetHasAllStages();
	if (not M_Map.Read(*GetWorld(), M_MapError))
	{
		RTSFunctionLibrary::ReportError(TEXT("Coop Paris: ") + M_MapError);
	}
	else if (not bHasStages)
	{
		M_MapError = TEXT("the mission manager is missing or incomplete");
	}
}

void UCoopParisDirector::Deinitialize()
{
	M_Host.Reset();
	if (IsValid(M_Hud))
	{
		M_Hud->Close();
	}
	if (IsValid(M_Films))
	{
		M_Films->Close();
	}
	if (IsValid(M_Gifts))
	{
		M_Gifts->Stop();
	}
	Super::Deinitialize();
}

bool UCoopParisDirector::GetIsValidStatus() const
{
	if (IsValid(M_Status))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_Status"), TEXT("GetIsValidStatus"), this);
	return false;
}

void UCoopParisDirector::Tick(const float DeltaTime)
{
	CSV_SCOPED_TIMING_STAT(CoopParis, Director);
	Super::Tick(DeltaTime);
	if (not bM_IsParisMatch || not GetIsValidStatus())
	{
		return;
	}
	FRTSMatchStart* const Match = FRTSMatchStart::Find(GetWorld());
	if (not Match || not Match->CustomCoop || not Match->bReleased || not Match->Owner.IsValid() || not TryStartView(*Match))
	{
		return;
	}
	const int64 Now = static_cast<int64>(FRTSOwnerView::Simulation(*Match));
	M_Films->Step(*Match);
	KeepCameraInside();
	Match->CustomCoop->bHoldsOrders = M_Films->GetHoldsScreens();
	if (M_Host.IsValid())
	{
		M_Host->Step(*Match, Now);
		const bool bIsGuestThere = Match->Resume.IsValid() && Match->Link.IsValid()
			&& Match->Resume->Host.Phase == ERTSReturnPhase::Running;
		M_GrowthLink.StepHost(Now, bIsGuestThere ? Match->Resume->Host.Generation : 0, bIsGuestThere);
	}
	const FCoopParisSnapshot& Snapshot = M_Status->GetSnapshot();
	Match->CustomCoop->bIsFinished |= Snapshot.GetIsOver() || Snapshot.Phase == ECoopParisPhase::Over;
	Show(*Match, Now);
}

bool UCoopParisDirector::TryStartView(FRTSMatchStart& Match)
{
	if (bM_HasView)
	{
		return true;
	}
	ACPPController* const Controller = Match.Owner->Local.Endpoint.Get();
	const uint8 Player = Match.Owner->Local.Seat;
	const FRTSCoopMatchSetup* const Setup = URTSLobbyService::Frozen(GetWorld());
	if (not IsValid(Controller) || Player < 1 || Player > 2 || not Setup)
	{
		return false;
	}
	bM_HasView = true;
	Controller->FocusCameraOnLocation(M_Map.Starts[Player - 1].GetLocation());
	LimitCamera(*Controller);
	if (AFowManager* const Fog = FRTS_Statics::GetFowManager(this))
	{
		Fog->SetUnexploredFogReveal(CoopParisDirectorPrivate::UnexploredReveal);
	}
	M_Films = NewObject<UCoopParisFilms>(this);
	if (IsValid(M_FilmCatalogue))
	{
		M_Films->Start(*Controller, *M_FilmCatalogue, *M_Status, Player, Setup->bSkipFilms);
	}
	M_Gifts = NewObject<UCoopParisGifts>(this);
	M_Gifts->Start(M_Map, *M_Data, Player);
	UPurpleDeathGrowthSubsystem* const Growth = GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	if (IsValid(Growth))
	{
		// On both PCs: the guest runs the clocks of the swallowed vehicles itself.
		Growth->SetTuning(M_Data->NestTuning);
		M_GrowthLink.Start(*Growth, *M_Status);
	}
	if (Match.bHost)
	{
		StartHost(Match);
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_PARIS view player=%d host=%d map=%s"), Player, Match.bHost,
	       M_MapError.IsEmpty() ? TEXT("ok") : *M_MapError);
	return true;
}

void UCoopParisDirector::LimitCamera(ACPPController& Controller)
{
	using namespace CoopParisDirectorPrivate;
	UPlayerCameraController* const Camera = Controller.FindComponentByClass<UPlayerCameraController>();
	AActor* const Box = GetWorld()->SpawnActor<AActor>();
	if (not IsValid(Camera) || not IsValid(Box) || not IsValid(M_Data))
	{
		RTSFunctionLibrary::ReportError(TEXT("Coop Paris: the camera has no limit north and south."));
		return;
	}
	UBoxComponent* const Shape = NewObject<UBoxComponent>(Box);
	Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Shape->SetBoxExtent(FVector(M_Data->Camera.LimitXCm, M_Data->Camera.LimitYCm, CameraBoxHeightCm));
	Box->SetRootComponent(Shape);
	Shape->RegisterComponent();
	M_CameraBox = Box;
	FCameraBoundaryRegistrationParams Limit;
	Limit.M_BoundaryId = CameraLimit;
	Limit.M_BoundaryActor = Box;
	const bool bIsLimited = Camera->RegisterAdditionalCameraBoundary(Limit);
	M_Viewer = &Controller;
	UE_LOG(LogTemp, Display, TEXT("RTS_PARIS camera limited=%d x=%.0f y=%.0f"), bIsLimited, M_Data->Camera.LimitXCm,
	       M_Data->Camera.LimitYCm);
}

void UCoopParisDirector::KeepCameraInside() const
{
	// The second player's camera is a local pawn that the controller does not possess, so GetPawn() finds nothing there.
	APawn* const Camera = M_Viewer.IsValid() ? M_Viewer->GetCameraPawn() : nullptr;
	if (not IsValid(Camera) || M_Films->GetHoldsScreens())
	{
		return;
	}
	const FVector Place = Camera->GetActorLocation();
	const FVector Inside(FMath::Clamp<double>(Place.X, -M_Data->Camera.LimitXCm, M_Data->Camera.LimitXCm),
	                     FMath::Clamp<double>(Place.Y, -M_Data->Camera.LimitYCm, M_Data->Camera.LimitYCm), Place.Z);
	if (not Inside.Equals(Place))
	{
		Camera->SetActorLocation(Inside);
	}
}

void UCoopParisDirector::StartHud(const FRTSMatchStart& Match)
{
	ACPPController* const Controller = Match.Owner->Local.Endpoint.Get();
	if (bM_HasHud || not IsValid(Controller) || not IsValid(M_Manager))
	{
		return;
	}
	if (not IsValid(M_Hud))
	{
		M_Hud = NewObject<UCoopParisHud>(this);
	}
	bM_HasHud = M_Hud->Start(*Controller, *M_Manager, M_Map, Match.Owner->Local.Seat);
}

void UCoopParisDirector::StartHost(FRTSMatchStart& Match)
{
	MakeDefinition();
	// Quays, houses and the slopes of the crowns stop most shots here, and nobody shall stand before them for ever.
	GetWorld()->GetSubsystem<UAttackMoveRule>()->SetIsOn(true);
	FCoopParisHostParts Parts;
	Parts.World = GetWorld();
	Parts.Data = M_Data;
	Parts.ArrivalUnits = M_ArrivalUnits;
	Parts.Status = M_Status;
	Parts.Films = M_Films;
	Parts.Gifts = M_Gifts;
	Parts.Growth = GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	Parts.Definition = M_Definition;
	// Without its map the match stops at once, with a message on both screens.
	Parts.Map = M_MapError.IsEmpty() ? &M_Map : nullptr;
	M_Host = MakeShared<FCoopParisHost>();
	M_Host->Start(Parts, Match);
}

void UCoopParisDirector::MakeDefinition()
{
	M_Definition = NewObject<UCoopParisMapDefinition>(this);
	for (const FTransform& Start : M_Map.Starts)
	{
		FSkirmishStartPosition& Position = M_Definition->StartPositions.AddDefaulted_GetRef();
		Position.Location = Start.GetLocation();
		Position.Yaw = static_cast<float>(Start.Rotator().Yaw);
	}
	FSkirmishStartPosition& Soviet = M_Definition->StartPositions.AddDefaulted_GetRef();
	Soviet.Location = M_Map.SovietBase;
	Soviet.Yaw = static_cast<float>(M_Map.SovietBaseRotation.Yaw);
}

void UCoopParisDirector::Show(FRTSMatchStart& Match, const int64 Now)
{
	const FCoopParisSnapshot& Snapshot = M_Status->GetSnapshot();
	if (not M_Status->GetIsFromHost())
	{
		return;
	}
	M_Gifts->Step(Snapshot.Phase == ECoopParisPhase::Over ? 0 : Snapshot.GetCountedCrowns(), Now);
	const bool bIsMetroOpen = Snapshot.Metro == ECoopParisMetroState::Freed;
	if (bM_ShowsMetroOpen != bIsMetroOpen)
	{
		bM_ShowsMetroOpen = bIsMetroOpen;
		FCoopParisMetro::ShowStation(M_Map, bIsMetroOpen);
	}
	ShowCatacombs(Snapshot);
	if (IsValid(M_Manager))
	{
		M_Manager->ShowStates(Snapshot);
	}
	StartHud(Match);
	if (not bM_HasHud)
	{
		return;
	}
	FCoopParisHudFrame Frame;
	Frame.Now = Now;
	Frame.bIsFilmOnScreen = M_Films->GetHoldsScreens();
	Frame.Snapshot = &Snapshot;
	Frame.Cues = &M_Status->GetCues();
	M_Hud->Show(Frame);
}

void UCoopParisDirector::ShowCatacombs(const FCoopParisSnapshot& Snapshot) const
{
	const UPurpleDeathGrowthSubsystem* const Growth = GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	uint8 BurstNests = 0;
	for (const FCoopParisNestRow& Nest : Snapshot.Nests)
	{
		// The nest opens in the world a moment after the rules count it, when the seal breaks in its film.
		const bool bIsOpen = Nest.Phase == ECoopParisNestPhase::Dead
			|| (Nest.Phase == ECoopParisNestPhase::Alive && IsValid(Growth) && Growth->FindBody(CoopParis::NestId(Nest.Crown)));
		BurstNests |= bIsOpen ? CoopParis::Bit(Nest.Crown) : 0;
	}
	M_Map.ShowBursts(BurstNests);
}

void UCoopParisDirector::LeaveMatch()
{
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	if (Timers.IsTimerActive(M_LeaveTimer))
	{
		return;
	}
	if (not M_Host.IsValid() || M_Host->GetIsOver())
	{
		LeaveNow();
		return;
	}
	M_Host->Abandon();
	constexpr bool bLoops = false;
	Timers.SetTimer(M_LeaveTimer, this, &UCoopParisDirector::LeaveNow, CoopParisDirectorPrivate::LeaveDelaySeconds, bLoops);
}

void UCoopParisDirector::LeaveNow() const
{
	if (URTSLobbyService* const Lobby = URTSLobbyService::Active(GetWorld()))
	{
		Lobby->Leave(TEXT("Match left"));
	}
}
