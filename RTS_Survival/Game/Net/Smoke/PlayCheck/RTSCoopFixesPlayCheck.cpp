#include "RTSCoopFixesPlayCheck.h"

#include "Engine/World.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "RTS_Survival/Buildings/BarbedWireLine/RTSBarbedWireLine.h"
#include "RTS_Survival/Game/Net/Lobby/RTSCoopLobby.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/Start/RTSStartGate.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/MasterObjects/ActorObjectsMaster.h"
#include "RTS_Survival/Missions/EnemyMissionPlayers.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/ConstructionPreview/BarbedWirePlacement/BarbedWirePlacementComponent.h"
#include "RTS_Survival/Player/ConstructionPreview/StaticMeshPreview/StaticPreviewMesh.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopMatchContext.h"
#include "RTS_Survival/Game/Coop/Players/Films/CoopFilmPresenter.h"
#include "RTS_Survival/Player/PlayerOutlineComponent/PlayerOutlineComponent.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/BuildRadiusComp/BuildRadiusComp.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

// Shared with the guest view check, which finds spots the same way.
namespace RTSGuestViewPlacement
{
	UTrainerComponent* Producer(UWorld& World, uint8 Player);
	TArray<UBuildRadiusComp*> Zones(UWorld& World, uint8 Player);
	TArray<FVector> Spots(UWorld& World, const TArray<UBuildRadiusComp*>& Zones);
}

namespace RTSCoopFixes
{
	constexpr ENomadicSubtype TruckType = ENomadicSubtype::Nomadic_GerMetalVault;
	constexpr double OpeningSeconds = 100.;
	constexpr double PictureSeconds = 3.;
	constexpr double AnswerSeconds = 1.5;
	constexpr int32 MostTries = 6;
	enum EOutlined : int32 { Radixite, Metal, Wreck };

	enum class EAct : uint8
	{
		Trucks, Find, Outline, Shot, HostPauses, GuestOrders, GuestResumes, GuestPauses, HostOrders, HostResumes, Report
	};

	struct FStep
	{
		double At;
		EAct Act;
		int32 Value;
		const TCHAR* Name;
	};

	// Seconds since both players could first give orders. The two machines start this within a second of each other.
	constexpr FStep Steps[] = {
		{1, EAct::Trucks, 0, TEXT("trucks")},
		{3, EAct::Find, Radixite, TEXT("find_radixite")}, {5, EAct::Outline, Radixite, TEXT("radixite")},
		{6, EAct::Shot, 0, TEXT("outline_radixite")},
		{7, EAct::Find, Metal, TEXT("find_metal")}, {9, EAct::Outline, Metal, TEXT("metal")},
		{10, EAct::Shot, 0, TEXT("outline_metal")},
		{11, EAct::Find, Wreck, TEXT("find_wreck")}, {13, EAct::Outline, Wreck, TEXT("wreck")},
		{14, EAct::Shot, 0, TEXT("outline_wreck")},
		{20, EAct::HostPauses, 0, TEXT("host_pauses")}, {23, EAct::Shot, 0, TEXT("pause_by_host")},
		{24, EAct::Report, 0, TEXT("host_pause_before_orders")},
		{25, EAct::GuestOrders, 0, TEXT("guest_orders_in_pause")}, {46, EAct::Report, 0, TEXT("host_pause_after_orders")},
		{47, EAct::Shot, 0, TEXT("pause_guest_ordered")}, {49, EAct::GuestResumes, 0, TEXT("guest_resumes")},
		{54, EAct::GuestPauses, 0, TEXT("guest_pauses")}, {57, EAct::Shot, 0, TEXT("pause_by_guest")},
		{58, EAct::HostOrders, 0, TEXT("host_orders_in_pause")}, {79, EAct::Report, 0, TEXT("guest_pause_after_orders")},
		{80, EAct::Shot, 0, TEXT("pause_host_ordered")},
		{82, EAct::HostResumes, 0, TEXT("host_resumes")}, {86, EAct::Report, 0, TEXT("after_pauses")},
		{146, EAct::Report, 0, TEXT("one_minute_later")}, {147, EAct::Shot, 0, TEXT("one_minute_later")}};
}

void URTSCoopFixesPlayCheck::Picture(const TCHAR* const Name) const
{
	FString Run = TEXT("manual");
	FParse::Value(FCommandLine::Get(), TEXT("NetSmokeRunId="), Run);
	const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Multiplayer/berlin/fixes") / Run
		/ FString::Printf(TEXT("%s_%s.png"), bM_Solo ? TEXT("solo") : bM_Host ? TEXT("host") : TEXT("guest"), Name));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
	FScreenshotRequest::RequestScreenshot(File, true, false);
}

void URTSCoopFixesPlayCheck::RunSolo(ACPPController& Controller, const double Now)
{
	auto* const Start = Controller.FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(Start) && Start->GetIsWaitingForPlayerToStart())
	{
		M_Released = Now;
		bM_Solo = true;
		Start->PlayerStartedGame();
		return;
	}
	if (M_Released > 0 && Now - M_Released < RTSCoopFixes::OpeningSeconds)
	{
		PhotographOpening(Controller, Now);
	}
}

void URTSCoopFixesPlayCheck::VoteAlone(const double Now)
{
	const auto* const Match = FRTSMatchStart::Find(GetWorld());
	auto* const Presenter = Match && Match->Coop ? Match->Coop->Players.Presenter.Get() : nullptr;
	// Late enough for the camera tour, where the line has to share the screen with the place names.
	constexpr double TourSeconds = 30.;
	if (bM_Host || bM_Voted || not Presenter || not Presenter->OnScreen() || Now - M_Released < TourSeconds
		|| not FParse::Param(FCommandLine::Get(), TEXT("FixesOneSkips")))
	{
		return;
	}
	constexpr double HoldSeconds = 1.25;
	bM_Voted = Presenter->DriveHold(HoldSeconds);
}

void URTSCoopFixesPlayCheck::PhotographLobby(const UWorld& World, const double Now)
{
	const auto* const State = World.GetGameState<ARTSCoopLobbyGameState>();
	if (not IsValid(State))
	{
		return;
	}
	if (M_LobbyVotes != State->View.SkipFilms)
	{
		constexpr double DrawSeconds = 0.4;
		M_LobbyVotes = State->View.SkipFilms;
		M_LobbyPictureAt = Now + DrawSeconds;
	}
	if (M_LobbyPictureAt > 0 && Now >= M_LobbyPictureAt)
	{
		M_LobbyPictureAt = 0;
		bM_Host = FParse::Param(FCommandLine::Get(), TEXT("BerlinHost"));
		Picture(*FString::Printf(TEXT("lobby_votes_%d"), M_LobbyVotes));
	}
}

void URTSCoopFixesPlayCheck::PhotographOpening(const ACPPController& Controller, const double Now)
{
	VoteAlone(Now);
	if (Now < M_NextPicture)
	{
		return;
	}
	M_NextPicture = Now + RTSCoopFixes::PictureSeconds;
	FVector Eye;
	FRotator Look;
	Controller.GetPlayerViewPoint(Eye, Look);
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIXES opening picture=%d at=%.1f eye=%s look=%s"), M_Picture,
		Now - M_Released, *Eye.ToCompactString(), *Look.ToCompactString());
	Picture(*FString::Printf(TEXT("opening_%02d"), M_Picture++));
}

void URTSCoopFixesPlayCheck::SpawnTrucks(UWorld& World)
{
	auto* const Spawner = FRTS_Statics::GetAsyncSpawner(&World);
	if (not bM_Host || not IsValid(Spawner))
	{
		return;
	}
	const FTrainingOption Option(EAllUnitType::UNType_Nomadic, uint8(RTSCoopFixes::TruckType));
	for (const uint8 Player : {FRTSMatchSlots::Host, FRTSMatchSlots::Guest})
	{
		const auto Spots = RTSGuestViewPlacement::Spots(World, RTSGuestViewPlacement::Zones(World, Player));
		constexpr double Lift = 100.;
		const bool bAsked = not Spots.IsEmpty() && Spawner->AsyncSpawnOptionForPlayer(Player, Option,
			Spots.Last() + FVector::UpVector * Lift, this, Player,
			[](const FTrainingOption&, AActor*, int32) {}, FRotator::ZeroRotator, Player);
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIXES truck_asked player=%d ok=%d"), int32(Player), int32(bAsked));
	}
}

void URTSCoopFixesPlayCheck::FindOutlined(UWorld& World, ACPPController& Controller, const int32 Kind)
{
	const auto* const Home = EnemyMissionPlayers::LivingHQ(&World, M_Player);
	M_Outlined.Reset();
	if (not IsValid(Home))
	{
		return;
	}
	double Best = TNumericLimits<double>::Max();
	const auto Offer = [this, Home, &Best](AActor* const Actor)
	{
		const double Distance = FVector::DistSquared2D(Actor->GetActorLocation(), Home->GetActorLocation());
		if (Distance < Best && not Actor->IsHidden())
		{
			Best = Distance;
			M_Outlined = Actor;
		}
	};
	for (TActorIterator<AScavengeableObject> It(&World); Kind == RTSCoopFixes::Wreck && It; ++It)
	{
		if (It->GetShowOutline())
		{
			Offer(*It);
		}
	}
	const auto Wanted = Kind == RTSCoopFixes::Metal ? ERTSResourceType::Resource_Metal : ERTSResourceType::Resource_Radixite;
	for (TActorIterator<ACPPResourceMaster> It(&World); Kind != RTSCoopFixes::Wreck && It; ++It)
	{
		const auto* const Resource = It->GetResourceComponent();
		if (IsValid(Resource) && Resource->GetResourceType() == Wanted && Resource->StillContainsResources())
		{
			Offer(*It);
		}
	}
	if (M_Outlined.IsValid())
	{
		Controller.FocusCameraOnLocation(M_Outlined->GetActorLocation());
	}
}

void URTSCoopFixesPlayCheck::ShowOutline(UWorld& World, ACPPController& Controller, const int32 Kind) const
{
	auto* const Target = M_Outlined.Get();
	auto* const Outline = Controller.FindComponentByClass<UPlayerOutlineComponent>();
	if (not IsValid(Target) || not IsValid(Outline))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIXES outline kind=%d ok=0 why=no_target"), Kind);
		return;
	}
	FVector Eye;
	FRotator Look;
	Controller.GetPlayerViewPoint(Eye, Look);
	FVector Middle;
	FVector Extent;
	Target->GetActorBounds(false, Middle, Extent);
	FHitResult Hit;
	constexpr double Past = 1.1;
	World.LineTraceSingleByChannel(Hit, Eye, Eye + (Middle - Eye) * Past, ECC_Visibility);
	Outline->OnNewHoverActor(Target);
	int32 Marked = 0;
	TArray<UPrimitiveComponent*> Parts;
	Target->GetComponents(Parts);
	for (const auto* const Part : Parts)
	{
		Marked += int32(Part->bRenderCustomDepth);
	}
	int32 Effects = 0;
	for (TActorIterator<AActor> It(&World); It; ++It)
	{
		Effects += int32(It->GetClass()->GetName().StartsWith(TEXT("BP_Outliner_World_Actor")));
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIXES outline kind=%d ok=%d marked=%d effects=%d cursor_hits_it=%d hit=%s target=%s"),
		Kind, int32(Marked > 0 && Effects == 1), Marked, Effects, int32(Hit.GetActor() == Target),
		*GetNameSafe(Hit.GetActor()), *GetNameSafe(Target));
}

ANomadicVehicle* URTSCoopFixesPlayCheck::Truck(UWorld& World, const uint8 Player) const
{
	for (TActorIterator<ANomadicVehicle> It(&World); It; ++It)
	{
		const auto* const Identity = It->GetRTSComponent();
		if (IsValid(Identity) && Identity->GetSubtypeAsNomadicSubtype() == RTSCoopFixes::TruckType
			&& FRTSPlayers::GetOwningPlayerOfActor(*It) == Player)
		{
			return *It;
		}
	}
	return nullptr;
}

int32 URTSCoopFixesPlayCheck::Lines(UWorld& World, const uint8 Player) const
{
	int32 Result = 0;
	for (TActorIterator<ARTSBarbedWireLine> It(&World); It; ++It)
	{
		Result += int32(It->GetOwningPlayer() == Player);
	}
	return Result;
}

AActor* URTSCoopFixesPlayCheck::Site(UWorld& World) const
{
	for (TActorIterator<AStaticPreviewMesh> It(&World); It; ++It)
	{
		if (not It->IsHidden())
		{
			return *It;
		}
	}
	return nullptr;
}

void URTSCoopFixesPlayCheck::Place(UWorld& World, ACPPController& Controller, const double Now)
{
	if (M_Placing == EPlacing::None || Now < M_NextTry)
	{
		return;
	}
	M_NextTry = Now + RTSCoopFixes::AnswerSeconds;
	if (M_Placing == EPlacing::Barrier)
	{
		return Barrier(World, Controller);
	}
	Expand(World, Controller);
}

void URTSCoopFixesPlayCheck::Barrier(UWorld& World, ACPPController& Controller)
{
	auto* const Trainer = RTSGuestViewPlacement::Producer(World, M_Player);
	auto* const Placement = Controller.MapTest_GetBarbedWirePlacement();
	const auto Spots = RTSGuestViewPlacement::Spots(World, RTSGuestViewPlacement::Zones(World, M_Player));
	const bool bTaken = Lines(World, M_Player) > M_LinesBefore;
	Controller.StopBarbedWirePlacement();
	if (bTaken || M_Tries >= RTSCoopFixes::MostTries || not IsValid(Trainer) || not IsValid(Placement)
		|| M_Spot + 1 >= Spots.Num())
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIXES barrier player=%d ok=%d tries=%d paused=%d"), int32(M_Player),
			int32(bTaken), M_Tries, int32(World.IsPaused()));
		M_Placing = EPlacing::Truck;
		M_Spot = 0;
		M_Tries = 0;
		return;
	}
	const TMap<ERTSResourceType, int32> Cost = {{ERTSResourceType::Resource_Metal, 5}};
	Placement->MapTest_SetCursorOverride(Spots[M_Spot]);
	Controller.StartBarbedWirePlacement(Trainer, Cost);
	Controller.MapTest_ClickBarbedWireAt(Spots[M_Spot]);
	Placement->MapTest_SetCursorOverride(Spots[M_Spot + 1]);
	Controller.MapTest_ClickBarbedWireAt(Spots[M_Spot + 1]);
	Placement->MapTest_SetCursorOverride({});
	++M_Spot;
	++M_Tries;
}

void URTSCoopFixesPlayCheck::Expand(UWorld& World, ACPPController& Controller)
{
	auto* const Vehicle = Truck(World, M_Player);
	const auto Spots = RTSGuestViewPlacement::Spots(World, RTSGuestViewPlacement::Zones(World, M_Player));
	const auto* const Planned = Site(World);
	if (Planned || M_Tries >= RTSCoopFixes::MostTries || not IsValid(Vehicle) || M_Spot >= Spots.Num())
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIXES expand player=%d ok=%d tries=%d paused=%d"), int32(M_Player),
			int32(Planned != nullptr), M_Tries, int32(World.IsPaused()));
		M_Placing = EPlacing::None;
		return;
	}
	constexpr int32 SpotRejected = 4;
	int32 Answer = SpotRejected;
	while (Answer == SpotRejected && M_Spot < Spots.Num())
	{
		bool bNeededRadius = false;
		Answer = Controller.MapTest_ConvertNomadicAt(Vehicle, Spots[M_Spot++], bNeededRadius);
	}
	++M_Tries;
}

void URTSCoopFixesPlayCheck::Report(UWorld& World, const TCHAR* const Moment) const
{
	int32 Sites = 0;
	int32 Dressed = 0;
	for (TActorIterator<AStaticPreviewMesh> It(&World); It; ++It)
	{
		const auto* const Mesh = It->GetPreviewMeshComponent();
		const bool bSeen = not It->IsHidden() && IsValid(Mesh);
		Sites += int32(bSeen);
		Dressed += int32(bSeen && IsValid(Mesh->GetStaticMesh()));
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIXES sites moment=%s shown=%d with_mesh=%d"), Moment, Sites, Dressed);
	for (const uint8 Player : {FRTSMatchSlots::Host, FRTSMatchSlots::Guest})
	{
		auto* const Vehicle = Truck(World, Player);
		UE_LOG(LogTemp, Display,
			TEXT("RTS_NET_SMOKE FIXES state moment=%s player=%d paused=%d barriers=%d truck=%d ordered=%d building=%d"),
			Moment, int32(Player), int32(World.IsPaused()), Lines(World, Player), int32(IsValid(Vehicle)),
			int32(IsValid(Vehicle) && (Vehicle->GetHasCommandInQueue(EAbilityID::IdCreateBuilding)
				|| not Vehicle->GetIsInTruckMode())),
			int32(IsValid(Vehicle) && Vehicle->GetNomadicStatus() == ENomadStatus::Building));
	}
}

void URTSCoopFixesPlayCheck::Act(UWorld& World, ACPPController& Controller, const int32 Index)
{
	using namespace RTSCoopFixes;
	const auto& Step = Steps[Index];
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FIXES step=%s paused=%d"), Step.Name, int32(World.IsPaused()));
	switch (Step.Act)
	{
	case EAct::Trucks:
		return SpawnTrucks(World);
	case EAct::Find:
		return FindOutlined(World, Controller, Step.Value);
	case EAct::Outline:
		return ShowOutline(World, Controller, Step.Value);
	case EAct::Shot:
		return Picture(Step.Name);
	case EAct::Report:
		if (const auto* const Planned = Site(World))
		{
			Controller.FocusCameraOnLocation(Planned->GetActorLocation());
		}
		return Report(World, Step.Name);
	case EAct::HostPauses:
	case EAct::GuestPauses:
		if (bM_Host == (Step.Act == EAct::HostPauses))
		{
			Controller.PauseGame(ERTSPauseGameOptions::FlipFlop);
		}
		return;
	case EAct::HostResumes:
	case EAct::GuestResumes:
		if (bM_Host == (Step.Act == EAct::HostResumes))
		{
			// As the pause key: each side ends the pause of the other.
			Controller.PauseGame(ERTSPauseGameOptions::FlipFlop);
		}
		return;
	case EAct::HostOrders:
	case EAct::GuestOrders:
		if (bM_Host == (Step.Act == EAct::HostOrders))
		{
			M_Placing = EPlacing::Barrier;
			M_Spot = 0;
			M_Tries = 0;
			M_LinesBefore = Lines(World, M_Player);
		}
	}
}

void URTSCoopFixesPlayCheck::RunSteps(UWorld& World, ACPPController& Controller, const double Now)
{
	using namespace RTSCoopFixes;
	if (M_Step < int32(UE_ARRAY_COUNT(Steps)) && Now - M_Free >= Steps[M_Step].At)
	{
		// One step a frame, so a picture never shows two of them.
		Act(World, Controller, M_Step++);
	}
}
#endif

bool URTSCoopFixesPlayCheck::ShouldCreateSubsystem(UObject* const Outer) const
{
#if RTS_WITH_MAP_TESTS
	const auto* const World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("NetSmokeCoopFixes"))
		&& Super::ShouldCreateSubsystem(Outer);
#else
	return false;
#endif
}

TStatId URTSCoopFixesPlayCheck::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URTSCoopFixesPlayCheck, STATGROUP_Tickables);
}

void URTSCoopFixesPlayCheck::Tick(const float DeltaTime)
{
#if RTS_WITH_MAP_TESTS
	auto* const World = GetWorld();
	const auto* const Match = FRTSMatchStart::Find(World);
	auto* const Controller = Cast<ACPPController>(World->GetFirstPlayerController());
	if (not Match && IsValid(Controller) && FParse::Param(FCommandLine::Get(), TEXT("FixesSoloOpening")))
	{
		return RunSolo(*Controller, FPlatformTime::Seconds());
	}
	if (not Match)
	{
		PhotographLobby(*World, FPlatformTime::Seconds());
	}
	// The long check plays its own orders: there only the lobby pictures are wanted.
	static const bool bLobbyOnly = FParse::Param(FCommandLine::Get(), TEXT("FixesLobbyOnly"));
	if (bLobbyOnly || not Match || not Match->bReleased || FRTSStartGate::Held(World) || not IsValid(Controller))
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (M_Released == 0)
	{
		M_Released = Now;
		bM_Host = Match->bHost;
		M_Player = bM_Host ? FRTSMatchSlots::Host : FRTSMatchSlots::Guest;
		// The mouse of a window off the screen counts as resting on its edge and scrolls the view away.
		if (auto* const Camera = Controller->FindComponentByClass<UPlayerCameraController>())
		{
			Camera->SetIsEdgeScrollSuppressed(true);
		}
	}
	const bool bOpeningSkipped = FParse::Param(FCommandLine::Get(), TEXT("BerlinSkipOpening"));
	if (not bOpeningSkipped && Now - M_Released < RTSCoopFixes::OpeningSeconds)
	{
		return PhotographOpening(*Controller, Now);
	}
	if (M_Free == 0 && not Match->CoopBlocked())
	{
		M_Free = Now;
	}
	if (M_Free > 0)
	{
		Place(*World, *Controller, Now);
		RunSteps(*World, *Controller, Now);
	}
#endif
}
