// Copyright (C) Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Units/Tanks/CrewEscape/VehicleCrewEscapeSubsystem.h"
#include "RTS_Survival/Game/Net/Events/RTSNetHostEvents.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Units/Tanks/CrewEscape/CrewNet.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Units/Tanks/CrewEscape/CrewEscapeProxy.h"
#include "RTS_Survival/Units/Tanks/CrewEscape/CrewEscapeSettings.h"
#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Behaviours/Derived/Suppression/BehSquadShocked.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/Ragdoll/RTSCorpseSubsystem.h"
#include "RTS_Survival/Units/Ragdoll/RTSRagdollSubsystem.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/SquadUnitAnimInstance.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

DEFINE_LOG_CATEGORY(LogRTSCrewEscape);

namespace CrewEscapeCVars
{
	int32 ForceSurvivors = -1;
	FAutoConsoleVariableRef CVarForceSurvivors(
		TEXT("rts.CrewEscape.ForceSurvivors"), ForceSurvivors,
		TEXT("Testing: every vehicle death lets this many crew out (capped by hatches and size class). -1 rolls."));

	FString ForceKind;
	FAutoConsoleVariableRef CVarForceKind(
		TEXT("rts.CrewEscape.ForceKind"), ForceKind,
		TEXT("Testing: only hatches of this kind (TurretTop, HullTop, Belly, ...) are used. Empty uses all."));

	int32 IgnoreSizeCap = 0;
	FAutoConsoleVariableRef CVarIgnoreSizeCap(
		TEXT("rts.CrewEscape.IgnoreSizeCap"), IgnoreSizeCap,
		TEXT("Testing: ForceSurvivors is not capped by the vehicle's size class."));

	int32 PoseLog = 0;
	FAutoConsoleVariableRef CVarPoseLog(
		TEXT("rts.CrewEscape.PoseLog"), PoseLog,
		TEXT("Testing: log the anim state of revealed escapees a few times a second (RTS_CREW pose lines)."));

	int32 DebugCorpseOnPath = 0;
	FAutoConsoleVariableRef CVarDebugCorpseOnPath(
		TEXT("rts.CrewEscape.DebugCorpseOnPath"), DebugCorpseOnPath,
		TEXT("Testing: lay corpses on each escapee's path (door, crawl line, landing) before he reaches them."));
}

namespace CrewEscapeStatics
{
	// The squad must have loaded its soldiers by then; otherwise the escape is dropped.
	constexpr float SquadLoadTimeoutSeconds = 15.f;
	// Ground is searched this far above and below a point.
	constexpr float GroundTraceUpCm = 400.f;
	constexpr float GroundTraceDownCm = 2000.f;
	// Second, long ground search when the first finds nothing (the point is below the ground or far above it).
	constexpr float GroundRescueTraceCm = 10000.f;
	// Belly and rear crawl-outs sit on the ground plane; a hatch deeper than this is on a part hidden underground.
	constexpr float MaxHatchBelowGroundCm = 50.f;
	// A clip phase shorter than this still runs one frame.
	constexpr float MinPhaseSeconds = 0.05f;
	// Above this drop the landing is a roll; below it, a hard landing is as likely.
	constexpr float RollLandingDropCm = 220.f;
	// Down-scaling of door and side clips is kept within this range, so a wrong socket cannot fling a man.
	constexpr float MinDownScale = 0.3f;
	constexpr float MaxDownScale = 3.f;
	// A second man out of the same hatch turns this many degrees off the first man's line.
	constexpr float MinFanYawDegrees = 25.f;
	constexpr float MaxFanYawDegrees = 40.f;
	constexpr int32 FannedMinCrawlCycles = 3;
	// Emerge_TurretRear's body passes through the turret wall at its start (43 cm doors): he starts this far back
	// inside the turret, eased out while the turret hides him, and is hidden only for the first few frames.
	constexpr float TurretRearHiddenLeadInSeconds = 0.1f;
	constexpr float TurretRearStartInsideCm = 40.f;
	constexpr float TurretRearEaseSeconds = 0.4f;
	// ... and this much lower, so from a raised camera the turret roof hides his torso as he starts out.
	constexpr float TurretRearStartLowCm = 30.f;
	// Roof hatches: he rises into view from deeper in the hatch instead of appearing at the rim (TurretTop pop-in).
	constexpr float RoofRiseInSeconds = 0.3f;
	constexpr float TurretTopRiseInDepthCm = 45.f;
	constexpr float HullTopRiseInDepthCm = 35.f;
	// TurretTop's clip holds still for its first 0.2 s; HullTop starts 0.07 s in, feet 114-118 cm under the rim.
	constexpr float TurretTopClipStartSeconds = 0.2f;
	constexpr float HullTopClipStartSeconds = 0.07f;
	// TurretTop's lowest foot at its clip start, under the rim. The rise-in may only lower him until that foot is
	// DeckClearanceCm above the first wreck surface under the hatch: deeper, his feet show on the deck under the turret
	// overhang (seen on the Pz IV G).
	constexpr float TurretTopFeetUnderRimCm = 137.f;
	constexpr float DeckClearanceCm = 10.f;
	// When his feet already start under that surface (a solid one-piece wreck, e.g. the Tiger), sinking deeper keeps
	// them hidden in the hull, so he rises from this deep: from the cap of 45 cm his head and shoulders still popped
	// in.
	constexpr float SolidTurretRiseInDepthCm = 80.f;
	constexpr float DeckTraceStartUnderRimCm = 5.f;
	constexpr float DeckTraceLengthCm = 400.f;
	// TurretTop: hidden for the first two frames, so the first frame shown is already moving up.
	constexpr float TurretTopHiddenLeadInSeconds = 0.07f;
	// Roof climbs (TurretTop, ring, HullTop): the clip lifts his head through the rim at over 2 m/s; this stretch of
	// clip time plays slower so he reads as climbing out instead of popping up.
	constexpr float RoofClimbSlowFromSeconds = 0.25f;
	constexpr float RoofClimbSlowToSeconds = 0.65f;
	constexpr float RoofClimbSlowRate = 0.55f;
	// Other emerges start inside the vehicle and ease out to the authored start, hidden by the hull meanwhile:
	// open tops rise from behind the walls, side hatches and doors step out, rear and belly crawls come from under it.
	constexpr float OpenTopRiseInDepthCm = 50.f;
	constexpr float DoorwayStartInsideCm = 45.f;
	// Side hatches sit high on the hull side; he also starts this much lower so his head does not show over the hull
	// roof before he steps out (T-35).
	constexpr float SideHatchStartLowCm = 45.f;
	constexpr float UnderHullStartInsideCm = 70.f;
	constexpr float StepOutSeconds = 0.35f;
	// Out of a ground-level hatch the next man waits until the man ahead has crawled this many cycles away (1 left
	// his head on the first man's legs, Panther rear).
	constexpr int32 HatchClearCrawlCycles = 2;
	constexpr float CrawlOutSeconds = 0.6f;
	// A crawl-out's head must start at least this far under the hull edge; the extra set-back is capped.
	constexpr float CrawlOutHeadCoverCm = 25.f;
	constexpr float MaxCrawlOutExtraSetBackCm = 120.f;
	// PoseLog: each emerge logs every tick for this long (emerge_tick lines, to line films up with the clip).
	constexpr float EmergeTickLogSeconds = 0.6f;
	// PoseLog: how far above and below a roof hatch the hatch_gap trace looks for the roof.
	constexpr float HatchGapTraceUpCm = 100.f;
	constexpr float HatchGapTraceDownCm = 150.f;
	const FName HeadBoneName(TEXT("head"));
	// Crawling and landing: a body whose edge (head to feet, see FRTSBodyFootprint) lies closer than this to the
	// line of his pelvis makes him turn off it: half a crawling man's width with elbows and trailing legs out, plus a
	// corpse's splayed arm, which sticks out of its capsule.
	constexpr float BodyClearanceCm = 60.f;
	// Wreck meshes with this in their name are the hull, which the footprint is taken from.
	const TCHAR* const HullMeshNameTag = TEXT("Hull");
	// A crewmate already down, as a footprint from his pelvis along his facing.
	constexpr float CrewmateFeetBehindCm = 95.f;
	constexpr float CrewmateHeadAheadCm = 75.f;
	constexpr float CrewmateRadiusCm = 30.f;
	// How far a body reaches from its pelvis, which the searches are centred on.
	constexpr float BodyReachCm = 110.f;
	// The crawl check starts this far ahead of him: a body he lies beside or has passed does not turn him.
	constexpr float BodyCheckStartAheadCm = 30.f;
	// The stretch checked ahead of him: about one crawl cycle and a body length.
	constexpr float BodyLookAheadCm = 260.f;
	// Jumps: when a body lies on his landing (or the roll after it), the landing slides along the hull edge by these
	// steps, so he does not land on a corpse thrown out by the explosion.
	constexpr float LandingSideStepCm = 100.f;
	constexpr int32 LandingSideSteps = 2;
	constexpr float LandingMinOutsideHullCm = 40.f;
	// Turns tried, smallest first, and the most he may turn off his exit line in total (he must still leave the hull).
	constexpr float BodySteerStepDegrees = 25.f;
	constexpr int32 BodySteerSteps = 3;
	constexpr float MaxBodySteerDegrees = 75.f;
	// The proxy shows a steer as a turn over this long at the start of the cycle.
	constexpr float SteerTurnSeconds = 0.35f;
	// Crawl steers larger than this take proportionally longer, so a 75 degree steer does not whip round. The push-off
	// fan keeps SteerTurnSeconds: a longer blend would outlast the push-off clip and snap at take-off.
	constexpr float SteerTurnReferenceDegrees = 45.f;
	// Testing (rts.CrewEscape.DebugCorpseOnPath): where the corpses go, laid before he can reach them.
	constexpr float DebugCorpseAtDoorCm = 110.f;
	constexpr float DebugCorpseOnCrawlCm = 300.f;
	constexpr float DebugCorpsePastLandingCm = 170.f;
	constexpr float DebugCorpseOutsideHullCm = 60.f;
	// When no turn clears a body, he stops crawling once he is at least this far outside the hull.
	constexpr float BlockedStopOutsideHullCm = 60.f;
	// A man turned off his exit line gains less distance per cycle; he may crawl this many cycles more.
	constexpr int32 SteeredExtraCrawlCycles = 2;
	// A belly or rear crawl starts under the hull (a belly hatch can be 3 m from its edge): more cycles to get clear.
	constexpr int32 UnderHullExtraCrawlCycles = 4;
	// A roof hatch man turns to a side edge only when it is at least this much closer than the edge he faces.
	constexpr float RoofExitTurnSavingCm = 80.f;
	// Unseen deaths: how far to the side of the first man a second man of the same hatch appears.
	constexpr float UnseenFanOffsetCm = 90.f;
	// A death that spawned no wreck with hatches waits this long for a late one before the wreck-less escape.
	constexpr float WrecklessGraceSeconds = 1.f;
	// Wreck-less deaths: the men lie in the open this soon after their start delay (thrown clear by the blast).
	constexpr float WrecklessRevealSeconds = 0.3f;
	// Wreck-less deaths: the men's directions out of the hull spread evenly, each jittered this much.
	constexpr float WrecklessYawJitterDegrees = 30.f;
	// A hull hatch is covered when another wreck part (the dropped turret) takes the space this far above it.
	constexpr float HatchHeadRoomCm = 30.f;
	// Testing aid: how often a revealed man's pose is logged until his squad can be ordered.
	constexpr float PoseLogIntervalSeconds = 0.5f;
	// T_0, the turret ring socket of wreck hulls; the turret toss uses the same name.
	const FName TurretRingSocketName(TEXT("T_0"));
	// The soldier anim BP's full-body montage slot (its death montages use it too).
	const FName ShockSlotName(TEXT("FullBody"));
	// No blend in: the proxy he replaces already lies in P_Prone, a blend would flash his standing idle pose.
	constexpr float LyingBlendInSeconds = 0.f;
	constexpr float LyingBlendOutSeconds = 0.25f;
	// The lying loop ends by itself after this many cycles, should the shock outlast it.
	constexpr int32 LyingMaxLoops = 120;
	constexpr float StandUpBlendInSeconds = 0.25f;
	constexpr float StandUpBlendOutSeconds = 0.3f;
	// The cook-off turret escapee climbs out of the open ring towards a random side.
	constexpr float TurretRingSideYaw = 90.f;
}

// ---------------------------------------------------------------------------------------------------------------------
// Start
// ---------------------------------------------------------------------------------------------------------------------

void UVehicleCrewEscapeSubsystem::OnWreckActorSpawned(AActor* SpawnedActor,
                                                      const TSharedRef<FCrewEscapeRequest>& Request)
{
	if (Request->bConsumed || not IsValid(SpawnedActor))
	{
		return;
	}
	TArray<FCrewHatch> Hatches;
	GatherHatches(*SpawnedActor, Hatches);
	if (Hatches.IsEmpty())
	{
		// One line per death at most; the all-vehicle audit greps it to find wrecks that still lack CrewHatch_ sockets.
		UE_LOG(LogRTSCrewEscape, Log, TEXT("RTS_CREW no_hatches vehicle=%s wreck_part=%s"), *Request->VehicleName,
		       *SpawnedActor->GetClass()->GetName());
		return;
	}
	Request->bConsumed = true;
	UWorld* World = SpawnedActor->GetWorld();
	UVehicleCrewEscapeSubsystem* Subsystem = IsValid(World)
		                                         ? World->GetSubsystem<UVehicleCrewEscapeSubsystem>()
		                                         : nullptr;
	if (not IsValid(Subsystem))
	{
		return;
	}
	Subsystem->StartEscape(*SpawnedActor, *Request);
}

void UVehicleCrewEscapeSubsystem::OnActorsSpawnedDuringDeath(UWorld& World,
                                                             const TArray<TWeakObjectPtr<AActor>>& SpawnedDuringDeath,
                                                             const TSharedRef<FCrewEscapeRequest>& Request)
{
	TArray<FCrewHatch> Hatches;
	for (const TWeakObjectPtr<AActor>& SpawnedActor : SpawnedDuringDeath)
	{
		if (Request->bConsumed)
		{
			return;
		}
		if (not SpawnedActor.IsValid())
		{
			continue;
		}
		Hatches.Reset();
		GatherHatches(*SpawnedActor, Hatches);
		if (not Hatches.IsEmpty())
		{
			OnWreckActorSpawned(SpawnedActor.Get(), Request);
		}
	}
	if (Request->bConsumed || Request->bWreckSpawnPending)
	{
		return;
	}
	UVehicleCrewEscapeSubsystem* Subsystem = World.GetSubsystem<UVehicleCrewEscapeSubsystem>();
	if (not IsValid(Subsystem))
	{
		return;
	}
	FCrewEscapePendingWreckless& Pending = Subsystem->M_PendingWreckless.AddDefaulted_GetRef();
	Pending.Request = Request;
	Pending.SecondsLeft = CrewEscapeStatics::WrecklessGraceSeconds;
}

void UVehicleCrewEscapeSubsystem::GatherHatches(const AActor& Wreck, TArray<FCrewHatch>& OutHatches)
{
	TInlineComponentArray<UStaticMeshComponent*> MeshComponents(&Wreck);
	for (UStaticMeshComponent* MeshComponent : MeshComponents)
	{
		const UStaticMesh* Mesh = IsValid(MeshComponent) ? MeshComponent->GetStaticMesh() : nullptr;
		if (not IsValid(Mesh))
		{
			continue;
		}
		for (const UStaticMeshSocket* Socket : Mesh->Sockets)
		{
			ECrewHatchKind Kind;
			if (not IsValid(Socket) || not CrewEscapeTypes::TryParseHatchSocketName(Socket->SocketName, Kind))
			{
				continue;
			}
			FCrewHatch& Hatch = OutHatches.AddDefaulted_GetRef();
			Hatch.Component = MeshComponent;
			Hatch.SocketName = Socket->SocketName;
			Hatch.Kind = Kind;
		}
	}
}

bool UVehicleCrewEscapeSubsystem::StartEscape(AActor& Wreck, const FCrewEscapeRequest& Request)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		return false;
	}
	const UCrewEscapeSettings* Settings = GetDefault<UCrewEscapeSettings>();
	if (not Settings->bEnabled || Request.SizeClass == ECrewEscapeSizeClass::None)
	{
		return false;
	}
	int32 TurretSurvivors = 0;
	const int32 Survivors = RollSurvivors(Request, TurretSurvivors);
	UE_LOG(LogRTSCrewEscape, Display,
	       TEXT("RTS_CREW roll vehicle=%s class=%s death=%s turret_thrown=%d seen=%d survivors=%d"),
	       *Request.VehicleName, *CrewEscapeTypes::GetSizeClassName(Request.SizeClass),
	       *CrewEscapeTypes::GetDeathKindName(Request.DeathKind), Request.bTurretThrown ? 1 : 0,
	       Request.bIsSeen ? 1 : 0, Survivors);
	if (Survivors <= 0)
	{
		return false;
	}
	FCrewEscapeRun Run;
	Run.RunId = M_NextRunId++;
	Run.Request = Request;
	Run.Wreck = &Wreck;
	Run.bPendingNote = FRTSPlayerStates::NetworkWorlds && FRTSNetHostEvents::Enabled(GetWorld());
	if (Run.bPendingNote)
	{
		Run.AssignmentRolls.Initialize(CrewNet::MakeSeed(Request, TurretSurvivors));
	}
	GatherHatches(Wreck, Run.Hatches);
	FilterHatchesForDeath(Run);
	ComputeFootprint(Run, Wreck);
	if (not AssignEscapees(Run, TurretSurvivors, Survivors - TurretSurvivors))
	{
		UE_LOG(LogRTSCrewEscape, Display, TEXT("RTS_CREW none vehicle=%s reason=no_usable_hatch hatches=%d"),
		       *Request.VehicleName, Run.Hatches.Num());
		return false;
	}
	return LaunchRun(Run);
}

void UVehicleCrewEscapeSubsystem::TickPendingWreckless(const float DeltaTime)
{
	// Copied out first: starting an escape may not touch this array, but keep the loop independent of it anyway.
	TArray<TSharedPtr<FCrewEscapeRequest>> Due;
	for (FCrewEscapePendingWreckless& Pending : M_PendingWreckless)
	{
		Pending.SecondsLeft -= DeltaTime;
		if (Pending.SecondsLeft <= 0.f)
		{
			Due.Add(Pending.Request);
		}
	}
	M_PendingWreckless.RemoveAll([](const FCrewEscapePendingWreckless& Pending)
	{
		return Pending.SecondsLeft <= 0.f;
	});
	for (const TSharedPtr<FCrewEscapeRequest>& Request : Due)
	{
		// A late wreck (a BP delay before its spawn) took the escape in the meantime.
		if (not Request.IsValid() || Request->bConsumed || Request->bWreckSpawnPending)
		{
			continue;
		}
		Request->bConsumed = true;
		StartEscapeWithoutWreck(*Request);
	}
}

bool UVehicleCrewEscapeSubsystem::StartEscapeWithoutWreck(const FCrewEscapeRequest& Request)
{
	const UCrewEscapeSettings* Settings = GetDefault<UCrewEscapeSettings>();
	if ((FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsConnectedClient(GetWorld())) || not Settings->bEnabled || Request.SizeClass == ECrewEscapeSizeClass::None)
	{
		return false;
	}
	int32 TurretSurvivors = 0;
	const int32 Survivors = RollSurvivors(Request, TurretSurvivors);
	UE_LOG(LogRTSCrewEscape, Display,
	       TEXT("RTS_CREW roll vehicle=%s class=%s death=%s turret_thrown=%d seen=%d survivors=%d wreck=none"),
	       *Request.VehicleName, *CrewEscapeTypes::GetSizeClassName(Request.SizeClass),
	       *CrewEscapeTypes::GetDeathKindName(Request.DeathKind), Request.bTurretThrown ? 1 : 0,
	       Request.bIsSeen ? 1 : 0, Survivors);
	if (Survivors <= 0)
	{
		return false;
	}
	FCrewEscapeRun Run;
	Run.RunId = M_NextRunId++;
	Run.Request = Request;
	Run.bNoWreck = true;
	Run.bPendingNote = FRTSPlayerStates::NetworkWorlds && FRTSNetHostEvents::Enabled(GetWorld());
	const float VehicleYaw = Request.VehicleTransform.Rotator().Yaw;
	Run.FootprintFrame = FTransform(FRotator(0.f, VehicleYaw, 0.f), Request.VehicleTransform.GetLocation());
	Run.FootprintBox = Request.VehicleFootprintBox;
	// One hatch-less "exit" per man, spread evenly around the hull: nothing is left to climb out of, so each man
	// lies where the blast threw him, clear of the hull and the fire.
	const float BaseYaw = FMath::FRandRange(0.f, 360.f);
	const FVector Centre = Request.VehicleTransform.GetLocation();
	for (int32 Index = 0; Index < Survivors; ++Index)
	{
		const float ExitYaw = BaseYaw + Index * 360.f / Survivors
			+ FMath::FRandRange(-CrewEscapeStatics::WrecklessYawJitterDegrees,
			                    CrewEscapeStatics::WrecklessYawJitterDegrees);
		FVector RestPoint;
		if (not ProjectRestPoint(EstimateRestPoint(Run, Centre, ExitYaw), RestPoint))
		{
			continue;
		}
		FCrewHatch& Exit = Run.Hatches.AddDefaulted_GetRef();
		Exit.Kind = ECrewHatchKind::Door;
		Exit.Uses = 1;
		Exit.bChecked = true;
		Exit.bUsable = true;
		Exit.RestEstimate = RestPoint;
		FCrewEscapee& Escapee = Run.Escapees.AddDefaulted_GetRef();
		Escapee.HatchIndex = Run.Hatches.Num() - 1;
		Escapee.Kind = Exit.Kind;
		Escapee.StartDelay = Index * FMath::FRandRange(Settings->OtherHatchDelaySeconds.X,
		                                               Settings->OtherHatchDelaySeconds.Y);
		// Faces away from the hull: the unseen reveal turns him by FanYaw off the hull's yaw.
		Escapee.FanYaw = FRotator::NormalizeAxis(ExitYaw - VehicleYaw);
	}
	if (Run.Escapees.IsEmpty())
	{
		UE_LOG(LogRTSCrewEscape, Display, TEXT("RTS_CREW none vehicle=%s reason=no_rest_point wreck=none"),
		       *Request.VehicleName);
		return false;
	}
	return LaunchRun(Run);
}

bool UVehicleCrewEscapeSubsystem::LaunchRun(FCrewEscapeRun& Run)
{
	if (not SpawnCrewSquad(Run))
	{
		return false;
	}
	const int32 RunId = Run.RunId;
	M_Runs.Add(MoveTemp(Run));
	FCrewEscapeRun* AddedRun = FindRun(RunId);
	ASquadController* Squad = AddedRun ? AddedRun->Squad.Get() : nullptr;
	if (not IsValid(Squad))
	{
		return false;
	}
	if (Squad->GetIsSquadFullyLoadedAndInitialized())
	{
		OnCrewSquadLoaded(RunId);
		return true;
	}
	Squad->OnSquadFullyLoaded.AddWeakLambda(this, [this, RunId](ASquadController*)
	{
		OnCrewSquadLoaded(RunId);
	});
	return true;
}

int32 UVehicleCrewEscapeSubsystem::RollSurvivors(const FCrewEscapeRequest& Request, int32& OutTurretSurvivors) const
{
	OutTurretSurvivors = 0;
	const int32 MaxSurvivors = CrewEscapeTypes::GetMaxSurvivors(Request.SizeClass);
	if (CrewEscapeCVars::ForceSurvivors >= 0)
	{
		const int32 Forced = CrewEscapeCVars::IgnoreSizeCap != 0
			                     ? CrewEscapeCVars::ForceSurvivors
			                     : FMath::Min(CrewEscapeCVars::ForceSurvivors, MaxSurvivors);
		// A forced cook-off sends its first man out of the turret, so tests reach that path.
		OutTurretSurvivors = Request.DeathKind == ECrewEscapeDeathKind::AmmoCookOff ? FMath::Min(1, Forced) : 0;
		return Forced;
	}
	if (Request.DeathKind != ECrewEscapeDeathKind::AmmoCookOff)
	{
		return RollRegularSurvivors(Request.SizeClass);
	}
	const UCrewEscapeSettings* Settings = GetDefault<UCrewEscapeSettings>();
	OutTurretSurvivors = FMath::FRand() < Settings->CookOffTurretChance ? 1 : 0;
	const int32 HullSurvivors = RollCookOffHullSurvivors(Request.SizeClass);
	const int32 Total = FMath::Min(OutTurretSurvivors + HullSurvivors, MaxSurvivors);
	OutTurretSurvivors = FMath::Min(OutTurretSurvivors, Total);
	return Total;
}

int32 UVehicleCrewEscapeSubsystem::RollRegularSurvivors(const ECrewEscapeSizeClass SizeClass) const
{
	const UCrewEscapeSettings* Settings = GetDefault<UCrewEscapeSettings>();
	const int32 MaxSurvivors = CrewEscapeTypes::GetMaxSurvivors(SizeClass);
	if (MaxSurvivors <= 0)
	{
		return 0;
	}
	if (MaxSurvivors == 1)
	{
		return FMath::FRand() < Settings->VerySmallChanceOneSurvivor ? 1 : 0;
	}
	float Roll = FMath::FRand();
	if (Roll < Settings->ChanceNoSurvivors)
	{
		return 0;
	}
	Roll -= Settings->ChanceNoSurvivors;
	if (Roll < Settings->ChanceOneSurvivor)
	{
		return 1;
	}
	Roll -= Settings->ChanceOneSurvivor;
	// The rest is split equally over 2..Max.
	const float Rest = FMath::Max(1.f - Settings->ChanceNoSurvivors - Settings->ChanceOneSurvivor, KINDA_SMALL_NUMBER);
	const int32 OtherOutcomes = MaxSurvivors - 1;
	const int32 Outcome = FMath::Clamp(FMath::FloorToInt(Roll / (Rest / OtherOutcomes)), 0, OtherOutcomes - 1);
	return 2 + Outcome;
}

int32 UVehicleCrewEscapeSubsystem::RollCookOffHullSurvivors(const ECrewEscapeSizeClass SizeClass) const
{
	int32 Rolls = 1;
	if (SizeClass == ECrewEscapeSizeClass::Medium || SizeClass == ECrewEscapeSizeClass::Heavy)
	{
		Rolls = 2;
	}
	else if (SizeClass == ECrewEscapeSizeClass::SpecialHeavy)
	{
		Rolls = 3;
	}
	const float Chance = GetDefault<UCrewEscapeSettings>()->CookOffHullChancePerRoll;
	int32 Survivors = 0;
	for (int32 RollIndex = 0; RollIndex < Rolls; ++RollIndex)
	{
		Survivors += FMath::FRand() < Chance ? 1 : 0;
	}
	return Survivors;
}

void UVehicleCrewEscapeSubsystem::FilterHatchesForDeath(FCrewEscapeRun& Run) const
{
	const FCrewEscapeRequest& Request = Run.Request;
	ECrewHatchKind ForcedKind = ECrewHatchKind::TurretTop;
	const bool bHasForcedKind = not CrewEscapeCVars::ForceKind.IsEmpty() && CrewEscapeTypes::TryParseHatchSocketName(
		FName(FString(CrewEscapeTypes::HatchSocketPrefix) + CrewEscapeCVars::ForceKind), ForcedKind);
	Run.Hatches.RemoveAll([&Request, bHasForcedKind, ForcedKind](const FCrewHatch& Hatch)
	{
		if (bHasForcedKind && Hatch.Kind != ForcedKind)
		{
			return true;
		}
		// The thrown turret takes its hatches along.
		const bool bOnThrownTurret = Request.bTurretThrown
			&& (Hatch.Kind == ECrewHatchKind::TurretTop || Hatch.Kind == ECrewHatchKind::TurretRear);
		// The fuel explosion blows the engine deck: nobody gets out at the back or the sides.
		const bool bBlockedByFuelFire = Request.DeathKind == ECrewEscapeDeathKind::FuelExplosion
			&& (Hatch.Kind == ECrewHatchKind::Rear || Hatch.Kind == ECrewHatchKind::Side
				|| Hatch.Kind == ECrewHatchKind::Door);
		return bOnThrownTurret || bBlockedByFuelFire;
	});
	if (Request.bTurretThrown && Request.DeathKind == ECrewEscapeDeathKind::AmmoCookOff && not bHasForcedKind)
	{
		AddTurretRingHatch(Run);
	}
}

void UVehicleCrewEscapeSubsystem::AddTurretRingHatch(FCrewEscapeRun& Run) const
{
	const AActor* Wreck = Run.Wreck.Get();
	if (not IsValid(Wreck))
	{
		return;
	}
	TInlineComponentArray<UStaticMeshComponent*> MeshComponents(Wreck);
	for (UStaticMeshComponent* MeshComponent : MeshComponents)
	{
		if (not IsValid(MeshComponent) || not MeshComponent->DoesSocketExist(CrewEscapeStatics::TurretRingSocketName))
		{
			continue;
		}
		FCrewHatch& Ring = Run.Hatches.AddDefaulted_GetRef();
		Ring.Component = MeshComponent;
		Ring.SocketName = CrewEscapeStatics::TurretRingSocketName;
		Ring.Kind = ECrewHatchKind::TurretRing;
		return;
	}
}

void UVehicleCrewEscapeSubsystem::ComputeFootprint(FCrewEscapeRun& Run, const AActor& Wreck) const
{
	// The hull, not the turret: the turret's box includes the barrel, so in front of the hull the crew would still
	// count as under it and crawl their longest. A mesh named "Hull" wins; failing that, the biggest mesh (a
	// one-piece wreck). The IS-6's turret box (with its long gun) is bigger than its hull's.
	const UStaticMeshComponent* HullComponent = nullptr;
	double HullVolume = -1.0;
	bool bHullIsNamed = false;
	TInlineComponentArray<UStaticMeshComponent*> MeshComponents(&Wreck);
	for (const UStaticMeshComponent* MeshComponent : MeshComponents)
	{
		const UStaticMesh* Mesh = IsValid(MeshComponent) ? MeshComponent->GetStaticMesh() : nullptr;
		if (not IsValid(Mesh))
		{
			continue;
		}
		const bool bIsNamedHull = Mesh->GetName().Contains(CrewEscapeStatics::HullMeshNameTag);
		const double Volume = Mesh->GetBoundingBox().GetVolume() * MeshComponent->GetComponentScale().GetAbsMax();
		const bool bBeatsNamedRank = bIsNamedHull && not bHullIsNamed;
		const bool bSameRankAndBigger = bIsNamedHull == bHullIsNamed && Volume > HullVolume;
		if (bBeatsNamedRank || bSameRankAndBigger)
		{
			HullVolume = Volume;
			HullComponent = MeshComponent;
			bHullIsNamed = bIsNamedHull;
		}
	}
	Run.FootprintFrame = FTransform(FRotator(0.f, Wreck.GetActorRotation().Yaw, 0.f), Wreck.GetActorLocation());
	if (not IsValid(HullComponent))
	{
		Run.FootprintBox = FBox(FVector(-200.f), FVector(200.f));
		return;
	}
	const FTransform ComponentToFrame = HullComponent->GetComponentTransform().GetRelativeTransform(Run.FootprintFrame);
	Run.FootprintBox = HullComponent->GetStaticMesh()->GetBoundingBox().TransformBy(ComponentToFrame);
	UE_LOG(LogRTSCrewEscape, Display, TEXT("RTS_CREW footprint run=%d wreck=%s mesh=%s size=%s at=%s"),
	       Run.RunId, *Wreck.GetName(), *GetNameSafe(HullComponent->GetStaticMesh()),
	       *Run.FootprintBox.GetSize().ToCompactString(), *Wreck.GetActorLocation().ToCompactString());
}

bool UVehicleCrewEscapeSubsystem::AssignEscapees(FCrewEscapeRun& Run, const int32 TurretSurvivors,
                                                 const int32 HullSurvivors) const
{
	const bool bIsCookOff = Run.Request.DeathKind == ECrewEscapeDeathKind::AmmoCookOff;
	// Cars, half-tracks and trucks have no turret: the cook-off's "turret" man leaves the burning compartment
	// through whatever hatch the wreck has.
	const bool bHasTurretHatch = Run.Hatches.ContainsByPredicate([](const FCrewHatch& Hatch)
	{
		return GetIsTurretGroupKind(Hatch.Kind);
	});
	for (int32 Index = 0; Index < TurretSurvivors; ++Index)
	{
		TryAssignOne(Run, true, not bHasTurretHatch);
	}
	for (int32 Index = 0; Index < HullSurvivors; ++Index)
	{
		// A cook-off's hull rolls leave through the hull; any other death uses every hatch.
		TryAssignOne(Run, false, not bIsCookOff);
	}
	// Who leaves first is random, not turret men first.
	Run.Escapees.Sort([](const FCrewEscapee& A, const FCrewEscapee& B)
	{
		return A.StartDelay < B.StartDelay;
	});
	return not Run.Escapees.IsEmpty();
}

bool UVehicleCrewEscapeSubsystem::TryAssignOne(FCrewEscapeRun& Run, const bool bTurretGroup, const bool bAnyGroup) const
{
	const UCrewEscapeSettings* Settings = GetDefault<UCrewEscapeSettings>();
	const FCrewHatchKindWeights& Weights = Settings->GetWeights(Run.Request.SizeClass);
	// Weighted draw over the hatches with room; a hatch that turns out unusable is dropped and the draw repeats.
	for (int32 Attempt = 0; Attempt < Run.Hatches.Num(); ++Attempt)
	{
		float TotalWeight = 0.f;
		TArray<float, TInlineAllocator<16>> HatchWeights;
		for (const FCrewHatch& Hatch : Run.Hatches)
		{
			const bool bInGroup = bAnyGroup || GetIsTurretGroupKind(Hatch.Kind) == bTurretGroup;
			const bool bHasRoom = Hatch.Uses < Settings->MaxCrewPerHatch && (not Hatch.bChecked || Hatch.bUsable);
			const float Weight = bInGroup && bHasRoom ? Weights.GetWeight(Hatch.Kind) : 0.f;
			HatchWeights.Add(Weight);
			TotalWeight += Weight;
		}
		if (TotalWeight <= 0.f)
		{
			return false;
		}
		float Pick = Run.RollAssignment(0.f, TotalWeight);
		int32 PickedIndex = HatchWeights.Num() - 1;
		for (int32 HatchIndex = 0; HatchIndex < HatchWeights.Num(); ++HatchIndex)
		{
			Pick -= HatchWeights[HatchIndex];
			if (Pick <= 0.f && HatchWeights[HatchIndex] > 0.f)
			{
				PickedIndex = HatchIndex;
				break;
			}
		}
		FCrewHatch& Hatch = Run.Hatches[PickedIndex];
		if (not CheckHatchUsable(Run, Hatch))
		{
			continue;
		}
		FCrewEscapee& Escapee = Run.Escapees.AddDefaulted_GetRef();
		Escapee.HatchIndex = PickedIndex;
		Escapee.Kind = Hatch.Kind;
		Escapee.StartDelay = MakeStartDelay(Run, Hatch);
		if (Hatch.Uses > 0)
		{
			// Men 2 and 3 of a hatch fan out to either side, men 4 and 5 twice as far.
			const float FanSide = Hatch.Uses % 2 == 1 ? 1.f : -1.f;
			const int32 FanStep = (Hatch.Uses + 1) / 2;
			Escapee.FanYaw = FanSide * FanStep * Run.RollAssignment(CrewEscapeStatics::MinFanYawDegrees,
			                                                       CrewEscapeStatics::MaxFanYawDegrees);
		}
		++Hatch.Uses;
		return true;
	}
	return false;
}

bool UVehicleCrewEscapeSubsystem::GetIsBelowGround(const FCrewEscapeRun& Run, const FCrewHatch& Hatch,
                                                   const FVector& HatchLocation) const
{
	float GroundZ = 0.f;
	if (not TraceGroundZ(Run, HatchLocation, GroundZ)
		|| HatchLocation.Z >= GroundZ - CrewEscapeStatics::MaxHatchBelowGroundCm)
	{
		return false;
	}
	// A wreck part parked or fallen under the map still carries its sockets.
	UE_LOG(LogRTSCrewEscape, Display, TEXT("RTS_CREW hatch_underground vehicle=%s socket=%s below_cm=%.0f"),
	       *Run.Request.VehicleName, *Hatch.SocketName.ToString(), GroundZ - HatchLocation.Z);
	return true;
}

bool UVehicleCrewEscapeSubsystem::CheckHatchUsable(FCrewEscapeRun& Run, FCrewHatch& Hatch) const
{
	if (Hatch.bChecked)
	{
		return Hatch.bUsable;
	}
	Hatch.bChecked = true;
	FVector HatchLocation;
	float Yaw = 0.f;
	if (not GetHatchWorldTransform(Run, Hatch, HatchLocation, Yaw))
	{
		return false;
	}
	if (GetIsBelowGround(Run, Hatch, HatchLocation))
	{
		return false;
	}
	if (GetIsHatchCovered(Run, Hatch, HatchLocation))
	{
		UE_LOG(LogRTSCrewEscape, Display, TEXT("RTS_CREW hatch_covered vehicle=%s socket=%s"),
		       *Run.Request.VehicleName, *Hatch.SocketName.ToString());
		return false;
	}
	if (Run.bCopy)
	{
		Hatch.RestEstimate = EstimateRestPoint(Run, HatchLocation, Yaw);
		Hatch.bUsable = true;
		return true;
	}
	FVector RestPoint;
	Hatch.bUsable = ProjectRestPoint(EstimateRestPoint(Run, HatchLocation, Yaw), RestPoint);
	Hatch.RestEstimate = RestPoint;
	if (not Hatch.bUsable)
	{
		UE_LOG(LogRTSCrewEscape, Display, TEXT("RTS_CREW hatch_blocked vehicle=%s socket=%s"),
		       *Run.Request.VehicleName, *Hatch.SocketName.ToString());
	}
	return Hatch.bUsable;
}

float UVehicleCrewEscapeSubsystem::MakeStartDelay(FCrewEscapeRun& Run, FCrewHatch& Hatch) const
{
	const UCrewEscapeSettings* Settings = GetDefault<UCrewEscapeSettings>();
	if (Hatch.Uses > 0)
	{
		Hatch.LastStartDelay += Run.RollAssignment(Settings->SameHatchDelaySeconds.X, Settings->SameHatchDelaySeconds.Y);
		return Hatch.LastStartDelay;
	}
	const int32 UsedHatches = Run.Hatches.FilterByPredicate([](const FCrewHatch& Other)
	{
		return Other.Uses > 0;
	}).Num();
	float Delay = Run.RollAssignment(Settings->FirstEmergeDelaySeconds.X, Settings->FirstEmergeDelaySeconds.Y);
	for (int32 Index = 0; Index < UsedHatches; ++Index)
	{
		Delay += Run.RollAssignment(Settings->OtherHatchDelaySeconds.X, Settings->OtherHatchDelaySeconds.Y);
	}
	Hatch.LastStartDelay = Delay;
	return Delay;
}

bool UVehicleCrewEscapeSubsystem::SpawnCrewSquad(FCrewEscapeRun& Run)
{
	const UCrewEscapeSettings* Settings = GetDefault<UCrewEscapeSettings>();
	const TSoftClassPtr<ASquadController>& SquadClassPtr = Run.Request.bIsSovietCrew
		                                                       ? Settings->SovietCrewSquad
		                                                       : Settings->GermanCrewSquad;
	UClass* SquadClass = SquadClassPtr.Get();
	if (SquadClass == nullptr)
	{
		// Only happens when the preload has not finished: a one-off hitch beats a missing crew.
		SquadClass = SquadClassPtr.LoadSynchronous();
	}
	UWorld* World = GetWorld();
	if (SquadClass == nullptr || not IsValid(World))
	{
		RTSFunctionLibrary::ReportError("Crew escape: no crew squad class " + SquadClassPtr.ToString());
		return false;
	}
	FVector Centre = FVector::ZeroVector;
	for (const FCrewEscapee& Escapee : Run.Escapees)
	{
		Centre += Run.Hatches[Escapee.HatchIndex].RestEstimate;
	}
	Centre /= FMath::Max(1, Run.Escapees.Num());
	const int32 SoldierCount = Run.Escapees.Num();
	AActor* SpawnedActor = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*World, SquadClass, FTransform(Centre + FVector(0.f, 0.f, 100.f)), Run.Request.OwningPlayer,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn, [SoldierCount](AActor& Actor)
		{
			ASquadController* Squad = Cast<ASquadController>(&Actor);
			if (not IsValid(Squad))
			{
				return;
			}
			Squad->KeepFirstSquadUnitClasses(SoldierCount);
			Squad->HoldSquadHiddenForTraining();
		});
	ASquadController* Squad = Cast<ASquadController>(SpawnedActor);
	if (not IsValid(Squad))
	{
		RTSFunctionLibrary::ReportError("Crew escape: crew squad did not spawn: " + SquadClassPtr.ToString());
		return false;
	}
	Run.Squad = Squad;
	return true;
}

void UVehicleCrewEscapeSubsystem::OnCrewSquadLoaded(const int32 RunId)
{
	FCrewEscapeRun* Run = FindRun(RunId);
	ASquadController* Squad = Run ? Run->Squad.Get() : nullptr;
	if (not IsValid(Squad) || Run->bSquadReady)
	{
		return;
	}
	TArray<ASquadUnit*> Soldiers = Squad->GetSquadUnitsChecked();
	const int32 Paired = FMath::Min(Soldiers.Num(), Run->Escapees.Num());
	Run->Escapees.SetNum(Paired);
	for (int32 Index = 0; Index < Paired; ++Index)
	{
		Run->Escapees[Index].Unit = Soldiers[Index];
		Soldiers[Index]->HoldHiddenForTraining();
	}
	// Soldiers who join later (reinforcements) spawn as usual.
	Squad->ReleaseSquadHiddenHold();
	if (UCommandData* CommandData = Squad->GetIsValidCommandData())
	{
		CommandData->BeginCommandExecutionHold(this);
	}
	Run->bSquadReady = true;
	UE_LOG(LogRTSCrewEscape, Display, TEXT("RTS_CREW squad run=%d vehicle=%s squad=%s soldiers=%d owner=%d"),
	       Run->RunId, *Run->Request.VehicleName, *Squad->GetName(), Paired, Run->Request.OwningPlayer);
}

// ---------------------------------------------------------------------------------------------------------------------
// Tick
// ---------------------------------------------------------------------------------------------------------------------

void UVehicleCrewEscapeSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	const TArray<FSoftObjectPath> Paths = GetDefault<UCrewEscapeSettings>()->GetAllAssetPaths();
	if (Paths.IsEmpty())
	{
		return;
	}
	M_PreloadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths, FStreamableDelegate(),
		FStreamableManager::DefaultAsyncLoadPriority);
}

void UVehicleCrewEscapeSubsystem::Deinitialize()
{
	for (const FCrewEscapeRun& Run : M_Runs)
	{
		for (const FCrewEscapee& Escapee : Run.Escapees)
		{
			if (ACrewEscapeProxy* Proxy = Escapee.Proxy.Get())
			{
				Proxy->Destroy();
			}
		}
	}
	M_Runs.Reset();
	M_PendingWreckless.Reset();
	if (M_PreloadHandle.IsValid())
	{
		M_PreloadHandle->ReleaseHandle();
		M_PreloadHandle.Reset();
	}
	Super::Deinitialize();
}

TStatId UVehicleCrewEscapeSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UVehicleCrewEscapeSubsystem, STATGROUP_Tickables);
}

bool UVehicleCrewEscapeSubsystem::IsTickable() const
{
	return (not M_Runs.IsEmpty() || not M_PendingWreckless.IsEmpty()) && not IsTemplate();
}

void UVehicleCrewEscapeSubsystem::Tick(const float DeltaTime)
{
	if (not M_PendingWreckless.IsEmpty())
	{
		TickPendingWreckless(DeltaTime);
	}
	for (FCrewEscapeRun& Run : M_Runs)
	{
		TickRun(Run, DeltaTime);
	}
	M_Runs.RemoveAll([](const FCrewEscapeRun& Run)
	{
		return Run.bFinished;
	});
}

void UVehicleCrewEscapeSubsystem::TickRun(FCrewEscapeRun& Run, const float DeltaTime)
{
	Run.ElapsedSeconds += DeltaTime;
	if (Run.bCopy)
	{
		TickCopy(Run, DeltaTime);
		return;
	}
	if (Run.bPendingNote)
	{
		TryNoteEscape(Run);
	}
	ASquadController* Squad = Run.Squad.Get();
	if (not IsValid(Squad) || Squad->IsActorBeingDestroyed())
	{
		AbortRun(Run, TEXT("squad_gone"));
		return;
	}
	if (not Run.bSquadReady)
	{
		if (Run.ElapsedSeconds > CrewEscapeStatics::SquadLoadTimeoutSeconds)
		{
			AbortRun(Run, TEXT("squad_load_timeout"));
		}
		return;
	}
	bool bAllRevealed = true;
	for (FCrewEscapee& Escapee : Run.Escapees)
	{
		TickEscapee(Run, Escapee, DeltaTime);
		bAllRevealed &= Escapee.bRevealed;
	}
	if (not bAllRevealed || not Run.bShockApplied)
	{
		return;
	}
	if (not Run.bStandingUp)
	{
		if (Run.ElapsedSeconds >= Run.LastRevealSeconds + UBehSquadShocked::GetLyingSeconds())
		{
			BeginStandUp(Run);
		}
		return;
	}
	if (not Run.bCoverReleased && Run.ElapsedSeconds >= Run.CoverReleaseSeconds)
	{
		ReleaseCover(Run);
	}
	if (Run.bCoverReleased && not UBehSquadSuppressed::GetIsSquadSuppressed(*Squad))
	{
		FinishRun(Run);
	}
}

void UVehicleCrewEscapeSubsystem::TickEscapee(FCrewEscapeRun& Run, FCrewEscapee& Escapee, const float DeltaTime)
{
	if (Escapee.bRevealed)
	{
		if (CrewEscapeCVars::PoseLog != 0)
		{
			LogRevealedPose(Run, Escapee);
		}
		return;
	}
	if (not Escapee.Unit.IsValid())
	{
		// Died while hidden (cannot normally happen: he has no collision); nothing left to show.
		Escapee.bRevealed = true;
		if (ACrewEscapeProxy* Proxy = Escapee.Proxy.Get())
		{
			Proxy->Destroy();
		}
		return;
	}
	if (Escapee.Phase == ECrewEscapeePhase::Waiting)
	{
		if (Run.ElapsedSeconds >= Escapee.StartDelay && not GetIsHatchStillOccupied(Run, Escapee))
		{
			BeginEscapee(Run, Escapee);
		}
		return;
	}
	Escapee.PhaseTime += DeltaTime;
	if (Escapee.Phase == ECrewEscapeePhase::Unseen)
	{
		if (Escapee.PhaseTime >= Escapee.PhaseDuration)
		{
			RevealEscapee(Run, Escapee, Run.Hatches[Escapee.HatchIndex].RestEstimate + GetFanOffset(Escapee),
			              Escapee.FacingYaw + Escapee.FanYaw);
		}
		return;
	}
	if (Escapee.Phase == ECrewEscapeePhase::Flight)
	{
		UpdateFlight(Escapee);
	}
	else
	{
		UpdateClipPhase(Run, Escapee);
	}
	if (Escapee.PhaseTime >= Escapee.PhaseDuration)
	{
		AdvancePhase(Run, Escapee);
	}
}

namespace CrewEscapeBodySteer
{
	/** @return Clearance from the stretch ahead of Location on Yaw to the closest body edge; skips bodies behind. */
	float GetClearance(const FVector& Location, const float Yaw, const TArray<FRTSBodyFootprint>& Bodies)
	{
		const FVector2D Direction(FRotator(0.f, Yaw, 0.f).Vector());
		const FVector2D Here(Location);
		const FVector2D From = Here + Direction * CrewEscapeStatics::BodyCheckStartAheadCm;
		const FVector2D To = Here + Direction * CrewEscapeStatics::BodyLookAheadCm;
		float Clearance = TNumericLimits<float>::Max();
		for (const FRTSBodyFootprint& Body : Bodies)
		{
			// Wholly behind him: already passed.
			if (FVector2D::DotProduct(Body.Start - Here, Direction) < -Body.RadiusCm
				&& FVector2D::DotProduct(Body.End - Here, Direction) < -Body.RadiusCm)
			{
				continue;
			}
			Clearance = FMath::Min(Clearance, Body.GetDistanceToSegment(From, To));
		}
		return Clearance;
	}

	/**
	 * @brief The smallest turn (25/50/75 degrees, capped in total) whose stretch clears every body; failing that, the
	 * turn with the most room.
	 * @return The clearance of the chosen line.
	 */
	float FindBestTurn(const FVector& Location, const float Yaw, const float SteerYawSoFar,
	                   const TArray<FRTSBodyFootprint>& Bodies, float& OutTurn)
	{
		OutTurn = 0.f;
		float BestClearance = GetClearance(Location, Yaw, Bodies);
		if (BestClearance >= CrewEscapeStatics::BodyClearanceCm)
		{
			return BestClearance;
		}
		for (int32 Step = 1; Step <= CrewEscapeStatics::BodySteerSteps; ++Step)
		{
			for (const float Side : {1.f, -1.f})
			{
				const float Turn = Side * Step * CrewEscapeStatics::BodySteerStepDegrees;
				if (FMath::Abs(SteerYawSoFar + Turn) > CrewEscapeStatics::MaxBodySteerDegrees)
				{
					continue;
				}
				const float Clearance = GetClearance(Location, Yaw + Turn, Bodies);
				if (Clearance > BestClearance + 1.f)
				{
					BestClearance = Clearance;
					OutTurn = Turn;
				}
			}
			if (BestClearance >= CrewEscapeStatics::BodyClearanceCm)
			{
				break;
			}
		}
		return BestClearance;
	}
}

void UVehicleCrewEscapeSubsystem::BeginEscapee(FCrewEscapeRun& Run, FCrewEscapee& Escapee)
{
	const FCrewHatch& Hatch = Run.Hatches[Escapee.HatchIndex];
	FVector HatchLocation;
	float Yaw = 0.f;
	// Checked again now: the part carrying the hatch may have moved since the hatch was picked (a loose turret that
	// fell through the ground); a man climbing out of the ground is worse than one who appears unseen.
	const bool bHasHatch = GetHatchWorldTransform(Run, Hatch, HatchLocation, Yaw)
		&& not GetIsBelowGround(Run, Hatch, HatchLocation);
	Escapee.FacingYaw = bHasHatch ? Yaw : Run.FootprintFrame.Rotator().Yaw;
	Escapee.ExitYaw = Escapee.FacingYaw;
	UAnimSequence* EmergeClip = PickClip(GetDefault<UCrewEscapeSettings>()->GetEmergeClips(Escapee.Kind));
	ACrewEscapeProxy* Proxy = nullptr;
	if (Run.Request.bIsSeen && bHasHatch && IsValid(EmergeClip))
	{
		Proxy = ACrewEscapeProxy::SpawnForSquadUnit(*Escapee.Unit.Get(), HatchLocation, Yaw);
	}
	if (not IsValid(Proxy))
	{
		Escapee.Phase = ECrewEscapeePhase::Unseen;
		Escapee.PhaseTime = 0.f;
		Escapee.PhaseDuration = Run.bNoWreck
			                        ? CrewEscapeStatics::WrecklessRevealSeconds
			                        : GetDefault<UCrewEscapeSettings>()->UnseenEscapeSeconds;
		return;
	}
	Escapee.Proxy = Proxy;
	Escapee.Anchor = HatchLocation;
	Escapee.Location = HatchLocation;
	if (not GetIsRoofKind(Escapee.Kind))
	{
		// Out of a doorway or from under the hull, a second man takes his own line from the start; turning off the
		// first man's line only after the emerge left both crawling through each other.
		Escapee.FacingYaw += Escapee.FanYaw;
		Escapee.bFanApplied = true;
		// A body thrown out at the door (or under the hull exit) would be crawled straight over: start on a line
		// past it. He only now appears, so the turn needs no blend.
		if (CrewEscapeCVars::DebugCorpseOnPath != 0 && Escapee.FanYaw == 0.f)
		{
			// One at the door and one on his crawl line, both down before he shows, as thrown bodies would be.
			LayDebugCorpseAhead(Run, Escapee, HatchLocation, Escapee.FacingYaw,
			                    CrewEscapeStatics::DebugCorpseAtDoorCm);
			LayDebugCorpseAhead(Run, Escapee, HatchLocation, Escapee.FacingYaw,
			                    CrewEscapeStatics::DebugCorpseOnCrawlCm);
		}
		SteerCrawlAroundBodies(Run, Escapee);
		Escapee.TurnBlendYaw = 0.f;
	}
	const bool bIsCrawlOut = Escapee.Kind == ECrewHatchKind::Belly || Escapee.Kind == ECrewHatchKind::Rear;
	const bool bIsDownToGround = Escapee.Kind == ECrewHatchKind::Side || Escapee.Kind == ECrewHatchKind::Door;
	const ECrewEscapeHeight HeightMode = bIsCrawlOut
		                                     ? ECrewEscapeHeight::OnGround
		                                     : bIsDownToGround
		                                     ? ECrewEscapeHeight::DownToGround
		                                     : ECrewEscapeHeight::FromAnchor;
	if (CrewEscapeCVars::PoseLog != 0
		&& (Escapee.Kind == ECrewHatchKind::TurretTop || Escapee.Kind == ECrewHatchKind::HullTop))
	{
		LogRoofHatchGap(Run, Hatch, HatchLocation);
	}
	UE_LOG(LogRTSCrewEscape, Display, TEXT("RTS_CREW emerge run=%d vehicle=%s socket=%s kind=%s clip=%s at=%s"),
	       Run.RunId, *Run.Request.VehicleName, *Hatch.SocketName.ToString(),
	       *CrewEscapeTypes::GetHatchKindName(Escapee.Kind), *EmergeClip->GetName(), *HatchLocation.ToCompactString());
	BeginClipPhase(Run, Escapee, ECrewEscapeePhase::Emerge, EmergeClip, false, HeightMode);
}

void UVehicleCrewEscapeSubsystem::AdvancePhase(FCrewEscapeRun& Run, FCrewEscapee& Escapee)
{
	switch (Escapee.Phase)
	{
	case ECrewEscapeePhase::Emerge:
		AdvanceAfterEmerge(Run, Escapee);
		return;
	case ECrewEscapeePhase::JumpOff:
		BeginFlight(Run, Escapee);
		return;
	case ECrewEscapeePhase::Flight:
		BeginLanding(Run, Escapee);
		return;
	case ECrewEscapeePhase::Land:
		BeginCrawlCycle(Run, Escapee);
		return;
	case ECrewEscapeePhase::Crawl:
		BeginCrawlCycle(Run, Escapee);
		return;
	default:
		return;
	}
}

void UVehicleCrewEscapeSubsystem::AdvanceAfterEmerge(FCrewEscapeRun& Run, FCrewEscapee& Escapee)
{
	// Out of the hatch: a second man of the same hatch heads off at an angle to the first, turning into it as he
	// pushes off (TurnBlendYaw) instead of snapping.
	if (not Escapee.bFanApplied)
	{
		Escapee.FacingYaw += Escapee.FanYaw;
		Escapee.bFanApplied = true;
	}
	Escapee.TurnBlendYaw = GetIsRoofKind(Escapee.Kind) ? Escapee.FanYaw : 0.f;
	if (not GetIsRoofKind(Escapee.Kind))
	{
		// Crawl-outs, doors and side hatches already end on the ground.
		BeginCrawlCycle(Run, Escapee);
		return;
	}
	UAnimSequence* JumpClip = PickClip(GetDefault<UCrewEscapeSettings>()->Clips.JumpOff);
	if (not BeginClipPhase(Run, Escapee, ECrewEscapeePhase::JumpOff, JumpClip, false, ECrewEscapeHeight::FromAnchor))
	{
		BeginFlight(Run, Escapee);
	}
}

void UVehicleCrewEscapeSubsystem::BeginFlight(FCrewEscapeRun& Run, FCrewEscapee& Escapee)
{
	const UCrewEscapeSettings* Settings = GetDefault<UCrewEscapeSettings>();
	const FVector Start = Escapee.Location;
	const FVector Forward = FRotator(0.f, Escapee.FacingYaw, 0.f).Vector();
	const float Distance = GetDistanceToLeaveFootprint(Run, Start, Escapee.FacingYaw) + Settings->LandingMarginCm;
	FVector Landing = Start + Forward * Distance;
	float GroundZ = Start.Z - 200.f;
	TraceGroundZ(Run, Landing, GroundZ);
	const float Drop = Start.Z - GroundZ;
	// A fanned man (not the first out of his hatch) lands hard: the roll's 2 m of travel would carry him through the
	// man who landed before him, unless the drop is too high to land without rolling.
	const bool bFanned = not FMath::IsNearlyZero(Escapee.FanYaw);
	const bool bRoll = Drop > CrewEscapeStatics::RollLandingDropCm || (not bFanned && FMath::RandBool());
	UAnimSequence* LandClip = PickClip(bRoll ? Settings->Clips.LandRoll : Settings->Clips.LandHard);
	if (not IsValid(LandClip))
	{
		LandClip = PickClip(bRoll ? Settings->Clips.LandHard : Settings->Clips.LandRoll);
	}
	Escapee.LandClip = LandClip;
	const float LandTravelCm = IsValid(LandClip)
		                           ? static_cast<float>(
			                           GetClipRootLocation(*LandClip, LandClip->GetPlayLength()).Size2D())
		                           : 0.f;
	if (CrewEscapeCVars::DebugCorpseOnPath != 0)
	{
		LayDebugCorpseAt(Escapee, FVector(Landing.X, Landing.Y, GroundZ), Escapee.FacingYaw);
	}
	if (MoveLandingOffBodies(Run, Escapee, Forward, LandTravelCm, Landing))
	{
		TraceGroundZ(Run, Landing, GroundZ);
	}
	if (CrewEscapeCVars::DebugCorpseOnPath != 0)
	{
		// On his crawl line past the landing roll, down while he is still in the air.
		LayDebugCorpseAhead(Run, Escapee, Landing, Escapee.FacingYaw,
		                    LandTravelCm + CrewEscapeStatics::DebugCorpsePastLandingCm);
	}
	UE_LOG(LogRTSCrewEscape, Display, TEXT("RTS_CREW land soldier=%s clip=%s drop_cm=%.0f fanned=%d"),
	       Escapee.Unit.IsValid() ? *Escapee.Unit->GetName() : TEXT("none"),
	       IsValid(LandClip) ? *LandClip->GetName() : TEXT("none"), Drop, bFanned ? 1 : 0);
	// The landing clip starts with the last bit of the fall: arrive at its start height.
	const float LandClipStartHeight = IsValid(LandClip)
		                                  ? FMath::Max(0.f, static_cast<float>(
			                                  GetClipRootLocation(*LandClip, 0.f).Z
			                                  - GetClipRootLocation(*LandClip, LandClip->GetPlayLength()).Z))
		                                  : 0.f;
	Landing.Z = GroundZ + LandClipStartHeight;
	const float Gravity = Settings->GravityCmPerSecondSquared;
	// Above his own take-off point: the hull mesh's top can be the turret roof, far above a deck hatch.
	const float ApexZ = Start.Z + Settings->JumpApexCm;
	Escapee.FlightStart = Start;
	Escapee.FlightEnd = Landing;
	Escapee.FlightApexZ = ApexZ;
	Escapee.FlightRiseSeconds = FMath::Sqrt(2.f * FMath::Max(0.f, ApexZ - Start.Z) / Gravity);
	const float FallSeconds = FMath::Sqrt(2.f * FMath::Max(0.f, ApexZ - Landing.Z) / Gravity);
	Escapee.Phase = ECrewEscapeePhase::Flight;
	Escapee.PhaseTime = 0.f;
	Escapee.PhaseDuration = FMath::Max(Escapee.FlightRiseSeconds + FallSeconds, CrewEscapeStatics::MinPhaseSeconds);
	if (ACrewEscapeProxy* Proxy = Escapee.Proxy.Get())
	{
		Proxy->PlayClip(PickClip(Settings->Clips.FallLoop), true);
	}
}

bool UVehicleCrewEscapeSubsystem::MoveLandingOffBodies(const FCrewEscapeRun& Run, const FCrewEscapee& Escapee,
                                                       const FVector& Forward, const float LandTravelCm,
                                                       FVector& InOutLanding) const
{
	TArray<FRTSBodyFootprint> Bodies;
	const float SearchRadius = LandTravelCm + CrewEscapeStatics::BodyClearanceCm + CrewEscapeStatics::BodyReachCm
		+ CrewEscapeStatics::LandingSideStepCm * CrewEscapeStatics::LandingSideSteps;
	GatherBodyFootprints(InOutLanding, SearchRadius, Bodies);
	// Crewmates already down (landed, crawling or lying shocked): his roll must not sweep over them.
	AppendCrewmateFootprints(Run, Escapee, InOutLanding, SearchRadius, false, Bodies);
	if (Bodies.IsEmpty())
	{
		return false;
	}
	const FVector2D Direction = FVector2D(Forward).GetSafeNormal();
	const FVector Side = FVector(-Direction.Y, Direction.X, 0.f);
	// Closest body edge to the stretch from the landing to the end of the landing clip.
	auto GetClearance = [&Bodies, &Direction, LandTravelCm](const FVector& Landing)
	{
		const FVector2D From(Landing);
		const FVector2D To = From + Direction * LandTravelCm;
		float Clearance = TNumericLimits<float>::Max();
		for (const FRTSBodyFootprint& Body : Bodies)
		{
			Clearance = FMath::Min(Clearance, Body.GetDistanceToSegment(From, To));
		}
		return Clearance;
	};
	const FVector Original = InOutLanding;
	float BestClearance = GetClearance(Original);
	if (BestClearance >= CrewEscapeStatics::BodyClearanceCm)
	{
		return false;
	}
	FVector Best = Original;
	for (int32 Step = 1; Step <= CrewEscapeStatics::LandingSideSteps; ++Step)
	{
		for (const float Sign : {1.f, -1.f})
		{
			const FVector Candidate = Original + Side * (Sign * Step * CrewEscapeStatics::LandingSideStepCm);
			// A slanted jump (fanned man, skewed hatch) slides partly back over the hull: never land on it.
			if (GetDistanceOutsideFootprint(Run, Candidate) < CrewEscapeStatics::LandingMinOutsideHullCm)
			{
				continue;
			}
			const float Clearance = GetClearance(Candidate);
			if (Clearance > BestClearance)
			{
				BestClearance = Clearance;
				Best = Candidate;
			}
		}
		if (BestClearance >= CrewEscapeStatics::BodyClearanceCm)
		{
			break;
		}
	}
	if (Best.Equals(Original))
	{
		return false;
	}
	UE_LOG(LogRTSCrewEscape, Display, TEXT("RTS_CREW land_moved side_cm=%.0f clearance_cm=%.0f"),
	       static_cast<float>(FVector::DotProduct(Best - Original, Side)), BestClearance);
	InOutLanding = Best;
	return true;
}

void UVehicleCrewEscapeSubsystem::UpdateFlight(FCrewEscapee& Escapee) const
{
	ACrewEscapeProxy* Proxy = Escapee.Proxy.Get();
	if (not IsValid(Proxy))
	{
		return;
	}
	const float Gravity = GetDefault<UCrewEscapeSettings>()->GravityCmPerSecondSquared;
	const float Time = FMath::Min(Escapee.PhaseTime, Escapee.PhaseDuration);
	const float Alpha = Escapee.PhaseDuration > 0.f ? Time / Escapee.PhaseDuration : 1.f;
	FVector Location = FMath::Lerp(Escapee.FlightStart, Escapee.FlightEnd, Alpha);
	if (Time < Escapee.FlightRiseSeconds)
	{
		const float RiseSpeed = Gravity * Escapee.FlightRiseSeconds;
		Location.Z = Escapee.FlightStart.Z + RiseSpeed * Time - 0.5f * Gravity * Time * Time;
	}
	else
	{
		const float FallTime = Time - Escapee.FlightRiseSeconds;
		Location.Z = Escapee.FlightApexZ - 0.5f * Gravity * FallTime * FallTime;
	}
	Escapee.Location = Location;
	Proxy->SetActorLocationAndRotation(Location, FRotator(0.f, Escapee.FacingYaw, 0.f));
	// The fall clip runs forward for half the flight and back for the other half, so it is in its first pose (P_Air,
	// the landing clips' start) again at touchdown.
	const float HalfFlight = 0.5f * Escapee.PhaseDuration;
	Proxy->SetClipTime(HalfFlight - FMath::Abs(Time - HalfFlight));
}

void UVehicleCrewEscapeSubsystem::BeginLanding(FCrewEscapeRun& Run, FCrewEscapee& Escapee)
{
	Escapee.Location = Escapee.FlightEnd;
	if (not BeginClipPhase(Run, Escapee, ECrewEscapeePhase::Land, Escapee.LandClip.Get(), false,
	                       ECrewEscapeHeight::OnGround))
	{
		BeginCrawlCycle(Run, Escapee);
	}
}

void UVehicleCrewEscapeSubsystem::BeginCrawlCycle(FCrewEscapeRun& Run, FCrewEscapee& Escapee)
{
	const UCrewEscapeSettings* Settings = GetDefault<UCrewEscapeSettings>();
	const bool bIsSafe = GetDistanceOutsideFootprint(Run, Escapee.Location) >= Settings->SafeDistanceFromHullCm;
	// At least one cycle: every man crawls a bit away before he lies still. A second man out of the same hatch crawls
	// further along his fanned line, so he does not end on top of the first.
	const int32 MinCycles = FMath::IsNearlyZero(Escapee.FanYaw) ? 1 : CrewEscapeStatics::FannedMinCrawlCycles;
	const bool bIsSteered = not FMath::IsNearlyZero(Escapee.CrawlSteerYaw);
	const bool bIsUnderHullCrawl = Escapee.Kind == ECrewHatchKind::Belly || Escapee.Kind == ECrewHatchKind::Rear;
	const int32 MaxCycles = Settings->MaxCrawlCycles + (bIsSteered ? CrewEscapeStatics::SteeredExtraCrawlCycles : 0)
		+ (bIsUnderHullCrawl ? CrewEscapeStatics::UnderHullExtraCrawlCycles : 0);
	const bool bDone = Escapee.CrawlCycles >= MaxCycles || (Escapee.CrawlCycles >= MinCycles && bIsSafe);
	UAnimSequence* CrawlClip = bDone ? nullptr : PickClip(Settings->Clips.CrawlLoop);
	// A fanned man keeps his minimum cycles even at a body, so the next man out of his hatch does not land on him.
	const bool bMayStopAtBody = FMath::IsNearlyZero(Escapee.FanYaw) || Escapee.CrawlCycles >= MinCycles;
	if (not bDone && SteerCrawlAroundBodies(Run, Escapee) && bMayStopAtBody
		&& GetDistanceOutsideFootprint(Run, Escapee.Location) >= CrewEscapeStatics::BlockedStopOutsideHullCm)
	{
		// Every way on crosses a body: better to lie here, clear of the hull, than to crawl over it.
		UE_LOG(LogRTSCrewEscape, Display, TEXT("RTS_CREW body_stop soldier=%s"),
		       Escapee.Unit.IsValid() ? *Escapee.Unit->GetName() : TEXT("none"));
		// He lies where he is, so drop the turn picked for the crawl he will not do (no snap at the reveal).
		Escapee.FacingYaw -= Escapee.TurnBlendYaw;
		Escapee.CrawlSteerYaw -= Escapee.TurnBlendYaw;
		Escapee.TurnBlendYaw = 0.f;
		CrawlClip = nullptr;
	}
	if (bDone || CrawlClip == nullptr || not BeginClipPhase(Run, Escapee, ECrewEscapeePhase::Crawl, CrawlClip, false,
	                                ECrewEscapeHeight::OnGround))
	{
		RevealEscapee(Run, Escapee, Escapee.Location, Escapee.FacingYaw);
		return;
	}
	++Escapee.CrawlCycles;
}

void UVehicleCrewEscapeSubsystem::LayDebugCorpseAhead(const FCrewEscapeRun& Run, const FCrewEscapee& Escapee,
                                                      const FVector& From, const float Yaw,
                                                      const float DistanceCm) const
{
	const FRotator Facing(0.f, Yaw, 0.f);
	FVector Location = From + Facing.Vector() * DistanceCm + Facing.RotateVector(FVector(0.f, 20.f, 0.f));
	// Clear of the hull, as a thrown body would lie: one laid under an overhang ends up on the deck.
	const float Outside = GetDistanceOutsideFootprint(Run, Location);
	if (Outside < CrewEscapeStatics::DebugCorpseOutsideHullCm)
	{
		Location += Facing.Vector() * (CrewEscapeStatics::DebugCorpseOutsideHullCm - Outside);
	}
	float GroundZ = From.Z;
	TraceGroundZ(Run, Location, GroundZ);
	LayDebugCorpseAt(Escapee, FVector(Location.X, Location.Y, GroundZ), Yaw + 90.f);
}

void UVehicleCrewEscapeSubsystem::LayDebugCorpseAt(const FCrewEscapee& Escapee, const FVector& PelvisLocation,
                                                   const float Yaw) const
{
	const ACrewEscapeProxy* Proxy = Escapee.Proxy.Get();
	URTSCorpseSubsystem* Corpses = GetWorld()->GetSubsystem<URTSCorpseSubsystem>();
	const USkeletalMeshComponent* Body = IsValid(Proxy)
		                                     ? Proxy->FindComponentByClass<USkeletalMeshComponent>()
		                                     : nullptr;
	if (not IsValid(Body) || Corpses == nullptr)
	{
		return;
	}
	FRTSCorpseRequest Request;
	Request.SourceMesh = Body->GetSkeletalMeshAsset();
	Request.Materials = Body->GetMaterials();
	Request.Pelvis = FTransform(FRotator(0.f, Yaw, 0.f), PelvisLocation);
	Request.bMatchPelvis = false;
	const bool bLaid = Corpses->TryAddCorpse(Request);
	UE_LOG(LogRTSCrewEscape, Display, TEXT("RTS_CREW debug_corpse soldier=%s laid=%d"),
	       Escapee.Unit.IsValid() ? *Escapee.Unit->GetName() : TEXT("none"), bLaid ? 1 : 0);
}

bool UVehicleCrewEscapeSubsystem::SteerCrawlAroundBodies(const FCrewEscapeRun& Run, FCrewEscapee& Escapee) const
{
	Escapee.TurnBlendYaw = 0.f;
	Escapee.CrawlBodies.Reset();
	const float SearchRadius = CrewEscapeStatics::BodyLookAheadCm + CrewEscapeStatics::BodyClearanceCm
		+ CrewEscapeStatics::BodyReachCm;
	GatherBodyFootprints(Escapee.Location, SearchRadius, Escapee.CrawlBodies);
	// Only crewmates lying still: men still crawling keep their own fanned lanes, steering round them over-steers.
	AppendCrewmateFootprints(Run, Escapee, Escapee.Location, SearchRadius, true, Escapee.CrawlBodies);
	if (Escapee.CrawlBodies.IsEmpty())
	{
		return false;
	}
	float BestTurn = 0.f;
	const float BestClearance = CrewEscapeBodySteer::FindBestTurn(Escapee.Location, Escapee.FacingYaw,
	                                                              Escapee.CrawlSteerYaw, Escapee.CrawlBodies,
	                                                              BestTurn);
	if (BestClearance >= CrewEscapeStatics::BodyClearanceCm && FMath::IsNearlyZero(BestTurn))
	{
		return false;
	}
	UE_LOG(LogRTSCrewEscape, Display, TEXT("RTS_CREW steer soldier=%s bodies=%d turn=%.0f clearance_cm=%.0f"),
	       Escapee.Unit.IsValid() ? *Escapee.Unit->GetName() : TEXT("none"), Escapee.CrawlBodies.Num(), BestTurn,
	       FMath::Min(BestClearance, 9999.f));
	const bool bBlocked = BestClearance < CrewEscapeStatics::BodyClearanceCm;
	if (FMath::IsNearlyZero(BestTurn))
	{
		return bBlocked;
	}
	Escapee.FacingYaw += BestTurn;
	Escapee.CrawlSteerYaw += BestTurn;
	Escapee.TurnBlendYaw = BestTurn;
	return bBlocked;
}

void UVehicleCrewEscapeSubsystem::AppendCrewmateFootprints(const FCrewEscapeRun& Run, const FCrewEscapee& Self,
                                                           const FVector& Centre, const float Radius,
                                                           const bool bOnlyLying,
                                                           TArray<FRTSBodyFootprint>& OutBodies) const
{
	const float RadiusSquared = FMath::Square(Radius);
	for (const FCrewEscapee& Other : Run.Escapees)
	{
		const bool bIsDown = Other.bRevealed
			|| (not bOnlyLying && (Other.Phase == ECrewEscapeePhase::Land || Other.Phase == ECrewEscapeePhase::Crawl));
		if (&Other == &Self || not bIsDown)
		{
			continue;
		}
		const AActor* Unit = Other.Unit.Get();
		const FVector Location = Other.bRevealed && IsValid(Unit) ? Unit->GetActorLocation() : Other.Location;
		if (FVector::DistSquared2D(Location, Centre) > RadiusSquared)
		{
			continue;
		}
		// A man lying prone, pelvis at Location, along his facing: head ahead, feet behind.
		const FVector2D Along(FRotator(0.f, Other.FacingYaw, 0.f).Vector());
		const FVector2D Pelvis(Location);
		OutBodies.Add({
			Pelvis - Along * CrewEscapeStatics::CrewmateFeetBehindCm,
			Pelvis + Along * CrewEscapeStatics::CrewmateHeadAheadCm, CrewEscapeStatics::CrewmateRadiusCm
		});
	}
}

void UVehicleCrewEscapeSubsystem::GatherBodyFootprints(const FVector& Centre, const float Radius,
                                                       TArray<FRTSBodyFootprint>& OutBodies) const
{
	if (const URTSRagdollSubsystem* Ragdolls = GetWorld()->GetSubsystem<URTSRagdollSubsystem>())
	{
		Ragdolls->GetThrownBodyFootprintsNear(Centre, Radius, OutBodies);
	}
	if (const URTSCorpseSubsystem* Corpses = GetWorld()->GetSubsystem<URTSCorpseSubsystem>())
	{
		Corpses->GetCorpseFootprintsNear(Centre, Radius, OutBodies);
	}
}
bool UVehicleCrewEscapeSubsystem::BeginClipPhase(FCrewEscapeRun& Run, FCrewEscapee& Escapee,
                                                 const ECrewEscapeePhase Phase, UAnimSequence* Clip, const bool bLoop,
                                                 const ECrewEscapeHeight HeightMode)
{
	ACrewEscapeProxy* Proxy = Escapee.Proxy.Get();
	if (not IsValid(Clip) || not IsValid(Proxy))
	{
		return false;
	}
	if (Phase != ECrewEscapeePhase::Emerge)
	{
		// Later clips start where the last one ended, facing where it left him.
		Escapee.Anchor = Escapee.Location;
	}
	Escapee.Phase = Phase;
	Escapee.Clip = Clip;
	Escapee.HeightMode = HeightMode;
	Escapee.PhaseTime = 0.f;
	Escapee.ClipStartTime = 0.f;
	Escapee.EmergeStartOffset = FVector::ZeroVector;
	Escapee.EmergeEaseSeconds = 0.f;
	Escapee.bSlowRoofClimb = false;
	const FVector Outward = FRotator(0.f, Escapee.ExitYaw, 0.f).Vector();
	// The turret ring (turret blown off) plays the turret top clip, so it gets the same rise-in.
	const bool bIsTurretTopClimb = Escapee.Kind == ECrewHatchKind::TurretTop
		|| Escapee.Kind == ECrewHatchKind::TurretRing;
	if (Phase == ECrewEscapeePhase::Emerge && bIsTurretTopClimb)
	{
		Escapee.ClipStartTime = CrewEscapeStatics::TurretTopClipStartSeconds;
		const float FeetZ = Escapee.Anchor.Z - CrewEscapeStatics::TurretTopFeetUnderRimCm;
		const float Room = FeetZ - (GetWreckSurfaceZBelow(Run, Escapee.Anchor) + CrewEscapeStatics::DeckClearanceCm);
		const float Depth = Room < 0.f
			                    ? CrewEscapeStatics::SolidTurretRiseInDepthCm
			                    : FMath::Clamp(Room, 0.f, CrewEscapeStatics::TurretTopRiseInDepthCm);
		Escapee.EmergeStartOffset = FVector(0.f, 0.f, -Depth);
		Escapee.EmergeEaseSeconds = CrewEscapeStatics::RoofRiseInSeconds;
		Escapee.bSlowRoofClimb = true;
		UE_LOG(LogRTSCrewEscape, Display, TEXT("RTS_CREW rise_in soldier=%s depth_cm=%.0f deck_room_cm=%.0f"),
		       Escapee.Unit.IsValid() ? *Escapee.Unit->GetName() : TEXT("none"), Depth, Room);
	}
	else if (Phase == ECrewEscapeePhase::Emerge && Escapee.Kind == ECrewHatchKind::HullTop)
	{
		Escapee.ClipStartTime = CrewEscapeStatics::HullTopClipStartSeconds;
		Escapee.EmergeStartOffset = FVector(0.f, 0.f, -CrewEscapeStatics::HullTopRiseInDepthCm);
		Escapee.EmergeEaseSeconds = CrewEscapeStatics::RoofRiseInSeconds;
		Escapee.bSlowRoofClimb = true;
	}
	else if (Phase == ECrewEscapeePhase::Emerge && Escapee.Kind == ECrewHatchKind::TurretRear)
	{
		Escapee.EmergeStartOffset = -Outward * CrewEscapeStatics::TurretRearStartInsideCm
			- FVector(0.f, 0.f, CrewEscapeStatics::TurretRearStartLowCm);
		Escapee.EmergeEaseSeconds = CrewEscapeStatics::TurretRearEaseSeconds;
	}
	else if (Phase == ECrewEscapeePhase::Emerge && Escapee.Kind == ECrewHatchKind::OpenTop)
	{
		Escapee.EmergeStartOffset = FVector(0.f, 0.f, -CrewEscapeStatics::OpenTopRiseInDepthCm);
		Escapee.EmergeEaseSeconds = CrewEscapeStatics::StepOutSeconds;
	}
	else if (Phase == ECrewEscapeePhase::Emerge
		&& (Escapee.Kind == ECrewHatchKind::Side || Escapee.Kind == ECrewHatchKind::Door))
	{
		Escapee.EmergeStartOffset = -Outward * CrewEscapeStatics::DoorwayStartInsideCm;
		if (Escapee.Kind == ECrewHatchKind::Side)
		{
			Escapee.EmergeStartOffset.Z -= CrewEscapeStatics::SideHatchStartLowCm;
		}
		Escapee.EmergeEaseSeconds = CrewEscapeStatics::StepOutSeconds;
	}
	else if (Phase == ECrewEscapeePhase::Emerge
		&& (Escapee.Kind == ECrewHatchKind::Rear || Escapee.Kind == ECrewHatchKind::Belly))
	{
		Escapee.EmergeStartOffset = -Outward * CrewEscapeStatics::UnderHullStartInsideCm;
		Escapee.EmergeEaseSeconds = CrewEscapeStatics::CrawlOutSeconds;
	}
	Escapee.ClipStartTime = FMath::Min(Escapee.ClipStartTime, Clip->GetPlayLength());
	Escapee.PhaseDuration = FMath::Max(GetPhaseSecondsForClipTime(Escapee, Clip->GetPlayLength()),
	                                   CrewEscapeStatics::MinPhaseSeconds);
	Escapee.DownScale = 1.f;
	if (HeightMode == ECrewEscapeHeight::DownToGround)
	{
		const FVector EndOffset = GetClipRootLocation(*Clip, Clip->GetPlayLength());
		const FVector EndPoint = Escapee.Anchor + FRotator(0.f, Escapee.FacingYaw + Proxy->GetMeshYawOffset(), 0.f)
			.RotateVector(FVector(EndOffset.X, EndOffset.Y, 0.f));
		float GroundZ = 0.f;
		if (EndOffset.Z < -1.f && TraceGroundZ(Run, EndPoint, GroundZ))
		{
			Escapee.DownScale = FMath::Clamp((GroundZ - Escapee.Anchor.Z) / EndOffset.Z,
			                                 CrewEscapeStatics::MinDownScale, CrewEscapeStatics::MaxDownScale);
		}
	}
	Proxy->PlayClip(Clip, bLoop);
	UpdateClipPhase(Run, Escapee);
	// Pose him now: otherwise his first frame shows the previous pose (a standing man on a spawn).
	Proxy->RefreshPose();
	if (Phase == ECrewEscapeePhase::Emerge
		&& (Escapee.Kind == ECrewHatchKind::Rear || Escapee.Kind == ECrewHatchKind::Belly))
	{
		SinkHeadUnderHull(Run, Escapee, *Proxy);
	}
	return true;
}
void UVehicleCrewEscapeSubsystem::SinkHeadUnderHull(FCrewEscapeRun& Run, FCrewEscapee& Escapee,
                                                    ACrewEscapeProxy& Proxy)
{
	const USkeletalMeshComponent* Body = Proxy.FindComponentByClass<USkeletalMeshComponent>();
	if (not IsValid(Body))
	{
		return;
	}
	// A crawl-out whose head already starts past the hull edge pops into view on open ground: set him back further
	// along the hatch's outward line until his head starts under the hull.
	const FVector Head = Body->GetBoneLocation(CrewEscapeStatics::HeadBoneName);
	const float HeadOutsideCm = GetDistanceOutsideFootprint(Run, Head);
	const float ExtraCm = FMath::Min(HeadOutsideCm + CrewEscapeStatics::CrawlOutHeadCoverCm,
	                                 CrewEscapeStatics::MaxCrawlOutExtraSetBackCm);
	if (ExtraCm <= 0.f)
	{
		return;
	}
	Escapee.EmergeStartOffset -= FRotator(0.f, Escapee.ExitYaw, 0.f).Vector() * ExtraCm;
	UpdateClipPhase(Run, Escapee);
	Proxy.RefreshPose();
	UE_LOG(LogRTSCrewEscape, Display, TEXT("RTS_CREW crawl_out_deeper soldier=%s head_outside_cm=%.0f extra_cm=%.0f"),
	       Escapee.Unit.IsValid() ? *Escapee.Unit->GetName() : TEXT("none"), HeadOutsideCm, ExtraCm);
}
void UVehicleCrewEscapeSubsystem::LogEmergeTick(const FCrewEscapee& Escapee, const ACrewEscapeProxy& Proxy,
                                                const float ClipTime)
{
	const USkeletalMeshComponent* Body = Proxy.FindComponentByClass<USkeletalMeshComponent>();
	const float HeadAboveHatchCm = IsValid(Body)
		                               ? static_cast<float>(Body->GetBoneLocation(CrewEscapeStatics::HeadBoneName).Z
			                               - Escapee.Anchor.Z)
		                               : 0.f;
	UE_LOG(LogRTSCrewEscape, Display,
	       TEXT("RTS_CREW emerge_tick soldier=%s phase_t=%.3f clip_t=%.3f head_above_hatch_cm=%.0f hidden=%d "
		       "rendered=%d"),
	       Escapee.Unit.IsValid() ? *Escapee.Unit->GetName() : TEXT("none"), Escapee.PhaseTime, ClipTime,
	       HeadAboveHatchCm, Proxy.IsHidden() ? 1 : 0, Proxy.WasRecentlyRendered(0.05f) ? 1 : 0);
}
float UVehicleCrewEscapeSubsystem::GetClipTimeForPhaseTime(const FCrewEscapee& Escapee, const float PhaseTime)
{
	const float Start = Escapee.ClipStartTime;
	if (not Escapee.bSlowRoofClimb)
	{
		return Start + PhaseTime;
	}
	const float SlowFrom = FMath::Max(Start, CrewEscapeStatics::RoofClimbSlowFromSeconds);
	const float SlowTo = FMath::Max(SlowFrom, CrewEscapeStatics::RoofClimbSlowToSeconds);
	const float PhaseAtSlowFrom = SlowFrom - Start;
	const float PhaseAtSlowTo = PhaseAtSlowFrom + (SlowTo - SlowFrom) / CrewEscapeStatics::RoofClimbSlowRate;
	if (PhaseTime <= PhaseAtSlowFrom)
	{
		return Start + PhaseTime;
	}
	if (PhaseTime <= PhaseAtSlowTo)
	{
		return SlowFrom + (PhaseTime - PhaseAtSlowFrom) * CrewEscapeStatics::RoofClimbSlowRate;
	}
	return SlowTo + (PhaseTime - PhaseAtSlowTo);
}
float UVehicleCrewEscapeSubsystem::GetPhaseSecondsForClipTime(const FCrewEscapee& Escapee, const float ClipTime)
{
	const float Start = Escapee.ClipStartTime;
	const float Plain = FMath::Max(0.f, ClipTime - Start);
	if (not Escapee.bSlowRoofClimb)
	{
		return Plain;
	}
	const float SlowFrom = FMath::Max(Start, CrewEscapeStatics::RoofClimbSlowFromSeconds);
	const float SlowTo = FMath::Max(SlowFrom, CrewEscapeStatics::RoofClimbSlowToSeconds);
	const float SlowPart = FMath::Clamp(ClipTime, SlowFrom, SlowTo) - SlowFrom;
	return Plain + SlowPart * (1.f / CrewEscapeStatics::RoofClimbSlowRate - 1.f);
}
void UVehicleCrewEscapeSubsystem::UpdateClipPhase(const FCrewEscapeRun& Run, FCrewEscapee& Escapee) const
{
	ACrewEscapeProxy* Proxy = Escapee.Proxy.Get();
	const UAnimSequence* Clip = Escapee.Clip.Get();
	if (not IsValid(Proxy) || not IsValid(Clip))
	{
		return;
	}
	const float Time = FMath::Min(GetClipTimeForPhaseTime(Escapee, Escapee.PhaseTime), Clip->GetPlayLength());
	const FVector Root = GetClipRootLocation(*Clip, Time);
	// Emerge clips are authored around the hatch; later clips only move on from where the last one ended.
	const FVector Offset = Escapee.Phase == ECrewEscapeePhase::Emerge ? Root : Root - GetClipRootLocation(*Clip, 0.f);
	const FRotator MeshYaw(0.f, Escapee.FacingYaw + Proxy->GetMeshYawOffset(), 0.f);
	FVector Location = Escapee.Anchor + MeshYaw.RotateVector(FVector(Offset.X, Offset.Y, 0.f));
	switch (Escapee.HeightMode)
	{
	case ECrewEscapeHeight::OnGround:
		{
			float GroundZ = Escapee.Location.Z;
			TraceGroundZ(Run, Location, GroundZ);
			Location.Z = GroundZ + (Root.Z - GetClipRootLocation(*Clip, Clip->GetPlayLength()).Z);
			break;
		}
	case ECrewEscapeHeight::DownToGround:
		Location.Z = Escapee.Anchor.Z + (Offset.Z < 0.f ? Offset.Z * Escapee.DownScale : Offset.Z);
		break;
	case ECrewEscapeHeight::FromAnchor:
	default:
		Location.Z = Escapee.Anchor.Z + Offset.Z;
		break;
	}
	if (Escapee.Phase == ECrewEscapeePhase::Emerge && Escapee.PhaseTime < Escapee.EmergeEaseSeconds)
	{
		// Ease out: quick at first, settling onto the clip's own path as he clears the hatch.
		const float Alpha = Escapee.PhaseTime / Escapee.EmergeEaseSeconds;
		Location += Escapee.EmergeStartOffset * FMath::Square(1.f - Alpha);
	}
	const float Yaw = Escapee.FacingYaw + GetClipRootYaw(*Clip, Time) - GetClipRootYaw(*Clip, Escapee.ClipStartTime);
	Escapee.Location = Location;
	// A crawl that steered round a body turns into its new line over a moment instead of snapping.
	float ShownYaw = Yaw;
	const bool bBlendsTurn = Escapee.Phase == ECrewEscapeePhase::Crawl || Escapee.Phase == ECrewEscapeePhase::JumpOff;
	const float TurnScale = Escapee.Phase == ECrewEscapeePhase::Crawl
		                        ? FMath::Max(1.f, FMath::Abs(Escapee.TurnBlendYaw)
		                                     / CrewEscapeStatics::SteerTurnReferenceDegrees)
		                        : 1.f;
	const float TurnSeconds = CrewEscapeStatics::SteerTurnSeconds * TurnScale;
	if (bBlendsTurn && Escapee.PhaseTime < TurnSeconds)
	{
		ShownYaw -= Escapee.TurnBlendYaw * (1.f - Escapee.PhaseTime / TurnSeconds);
	}
	Proxy->SetActorLocationAndRotation(Location, FRotator(0.f, ShownYaw, 0.f));
	if (Escapee.Phase == ECrewEscapeePhase::Crawl)
	{
		for (const FRTSBodyFootprint& Body : Escapee.CrawlBodies)
		{
			Escapee.MinBodyDistanceCm = FMath::Min(Escapee.MinBodyDistanceCm, Body.GetDistanceTo(FVector2D(Location)));
		}
	}
	Proxy->SetClipTime(Time);
	// A turret rear door is too low for the clip's first steps: he shows once he has eased out of the wall. A turret
	// top hatch hides its first two frames, so he is already climbing when he shows.
	const bool bHiddenLeadIn = Escapee.Phase == ECrewEscapeePhase::Emerge
		&& ((Escapee.Kind == ECrewHatchKind::TurretRear && Time < CrewEscapeStatics::TurretRearHiddenLeadInSeconds)
			|| ((Escapee.Kind == ECrewHatchKind::TurretTop || Escapee.Kind == ECrewHatchKind::TurretRing)
				&& Escapee.PhaseTime < CrewEscapeStatics::TurretTopHiddenLeadInSeconds));
	if (Proxy->IsHidden() != bHiddenLeadIn)
	{
		Proxy->SetActorHiddenInGame(bHiddenLeadIn);
	}
	if (CrewEscapeCVars::PoseLog != 0 && Escapee.Phase == ECrewEscapeePhase::Emerge
		&& Escapee.PhaseTime < CrewEscapeStatics::EmergeTickLogSeconds)
	{
		LogEmergeTick(Escapee, *Proxy, Time);
	}
	if (Escapee.PhaseTime >= Escapee.PhaseDuration)
	{
		// The next clip faces where this one turned him.
		Escapee.FacingYaw = Yaw;
	}
}
void UVehicleCrewEscapeSubsystem::RevealEscapee(FCrewEscapeRun& Run, FCrewEscapee& Escapee, const FVector& FeetLocation,
                                                const float FacingYaw)
{
	Escapee.bRevealed = true;
	Escapee.Phase = ECrewEscapeePhase::Done;
	if (ACrewEscapeProxy* Proxy = Escapee.Proxy.Get())
	{
		Proxy->Destroy();
	}
	if (Run.bCopy)
	{
		return;
	}
	ASquadUnit* Unit = Escapee.Unit.Get();
	ASquadController* Squad = Run.Squad.Get();
	if (not IsValid(Unit) || not IsValid(Squad))
	{
		return;
	}
	FVector RestPoint = FeetLocation;
	FVector NavPoint;
	if (ProjectRestPoint(FeetLocation, NavPoint))
	{
		RestPoint = FVector(NavPoint.X, NavPoint.Y, FeetLocation.Z);
	}
	const UCapsuleComponent* Capsule = Unit->GetCapsuleComponent();
	const float HalfHeight = IsValid(Capsule) ? Capsule->GetScaledCapsuleHalfHeight() : 90.f;
	Unit->OnSquadSpawned(false, 0.f, RestPoint + FVector(0.f, 0.f, HalfHeight));
	Unit->SetActorRotation(FRotator(0.f, FacingYaw, 0.f));
	if (USquadUnitAnimInstance* AnimInstance = Unit->GetAnimBP_SquadUnit())
	{
		// He already lies flat (the proxy ended prone): no lie-down animation.
		AnimInstance->EnterCover(ESquadIdleAnimationPose::ProneCover, true);
	}
	UBehSquadSuppressed::SuppressSquadOf(Squad, UBehSquadShocked::StaticClass());
	Run.bShockApplied = true;
	Run.LastRevealSeconds = Run.ElapsedSeconds;
	PlayShockLying(Escapee);
	UE_LOG(LogRTSCrewEscape, Display,
	       TEXT("RTS_CREW reveal run=%d vehicle=%s soldier=%s at=%s outside_hull_cm=%.0f t=%.2f body_min_cm=%.0f"),
	       Run.RunId, *Run.Request.VehicleName, *Unit->GetName(), *RestPoint.ToCompactString(),
	       GetDistanceOutsideFootprint(Run, RestPoint), Run.ElapsedSeconds,
	       FMath::Min(Escapee.MinBodyDistanceCm, 9999.f));
}
void UVehicleCrewEscapeSubsystem::LogRevealedPose(const FCrewEscapeRun& Run, FCrewEscapee& Escapee) const
{
	const ASquadUnit* Unit = Escapee.Unit.Get();
	if (not IsValid(Unit) || Run.ElapsedSeconds < Escapee.NextPoseLogSeconds)
	{
		return;
	}
	Escapee.NextPoseLogSeconds = Run.ElapsedSeconds + CrewEscapeStatics::PoseLogIntervalSeconds;
	const USquadUnitAnimInstance* AnimInstance = Unit->GetAnimBP_SquadUnit();
	if (not IsValid(AnimInstance))
	{
		return;
	}
	const UAnimMontage* LyingMontage = Escapee.LyingMontage.Get();
	const USkeletalMeshComponent* UnitMesh = Unit->GetMesh();
	const float PelvisHeight = IsValid(UnitMesh)
		                           ? static_cast<float>(UnitMesh->GetBoneLocation(TEXT("pelvis")).Z -
			                           UnitMesh->GetComponentLocation().Z)
		                           : -1.f;
	const UCharacterMovementComponent* Movement = Unit->GetCharacterMovement();
	UE_LOG(LogRTSCrewEscape, Log, TEXT("RTS_CREW pose run=%d soldier=%s idle_pose=%d cover_active=%d move_state=%d "
		       "suppressed=%d lying=%d montage_pos=%.2f slot_weight=%.2f pelvis_cm=%.0f same_anim=%d pause=%d "
		       "tick=%d vis_tick=%d rendered=%d hidden=%d move_mode=%d t=%.2f"), Run.RunId, *Unit->GetName(),
	       static_cast<int32>(AnimInstance->GetIdleAnimationPose()), AnimInstance->GetIsCoverAnimationActive() ? 1 : 0,
	       static_cast<int32>(AnimInstance->GetMovementState()), Unit->GetIsSuppressed() ? 1 : 0,
	       IsValid(LyingMontage) && AnimInstance->Montage_IsPlaying(LyingMontage) ? 1 : 0,
	       IsValid(LyingMontage) ? AnimInstance->Montage_GetPosition(LyingMontage) : -1.f,
	       AnimInstance->GetSlotMontageGlobalWeight(CrewEscapeStatics::ShockSlotName), PelvisHeight,
	       IsValid(UnitMesh) && UnitMesh->GetAnimInstance() == AnimInstance ? 1 : 0,
	       IsValid(UnitMesh) && UnitMesh->bPauseAnims ? 1 : 0,
	       IsValid(UnitMesh) && UnitMesh->IsComponentTickEnabled() ? 1 : 0,
	       IsValid(UnitMesh) ? static_cast<int32>(UnitMesh->VisibilityBasedAnimTickOption) : -1,
	       IsValid(UnitMesh) && UnitMesh->bRecentlyRendered ? 1 : 0, Unit->IsHidden() ? 1 : 0,
	       IsValid(Movement) ? static_cast<int32>(Movement->MovementMode.GetValue()) : -1, Run.ElapsedSeconds);
}
bool UVehicleCrewEscapeSubsystem::GetIsHatchCovered(const FCrewEscapeRun& Run, const FCrewHatch& Hatch,
                                                    const FVector& HatchLocation) const
{
	// Wreck turrets are dropped on a random spot of the hull roof, which can be right on a driver's hatch.
	const AActor* Wreck = Run.Wreck.Get();
	if (Hatch.Kind != ECrewHatchKind::HullTop || not IsValid(Wreck))
	{
		return false;
	}
	const FVector HeadRoomPoint = HatchLocation + FVector::UpVector * CrewEscapeStatics::HatchHeadRoomCm;
	TInlineComponentArray<UStaticMeshComponent*> Parts(Wreck);
	for (const UStaticMeshComponent* Part : Parts)
	{
		if (Part == Hatch.Component.Get() || not IsValid(Part) || not Part->IsVisible())
		{
			continue;
		}
		if (Part->Bounds.GetBox().IsInside(HeadRoomPoint))
		{
			return true;
		}
	}
	return false;
}
FVector UVehicleCrewEscapeSubsystem::GetFanOffset(const FCrewEscapee& Escapee)
{
	if (FMath::IsNearlyZero(Escapee.FanYaw))
	{
		return FVector::ZeroVector;
	}
	const float SideYaw = Escapee.FacingYaw + (Escapee.FanYaw > 0.f ? 90.f : -90.f);
	return FRotator(0.f, SideYaw, 0.f).Vector() * CrewEscapeStatics::UnseenFanOffsetCm;
}
void UVehicleCrewEscapeSubsystem::PlayShockLying(FCrewEscapee& Escapee) const
{
	using namespace CrewEscapeStatics;
	ASquadUnit* Unit = Escapee.Unit.Get();
	USquadUnitAnimInstance* AnimInstance = IsValid(Unit) ? Unit->GetAnimBP_SquadUnit() : nullptr;
	UAnimSequence* LyingClip = PickClip(GetDefault<UCrewEscapeSettings>()->Clips.ShockLying);
	if (not IsValid(AnimInstance) || not IsValid(LyingClip))
	{
		UE_LOG(LogRTSCrewEscape, Warning, TEXT("RTS_CREW lying skipped anim=%d clip=%d"), IsValid(AnimInstance) ? 1 : 0,
		       IsValid(LyingClip) ? 1 : 0);
		return;
	}
	Escapee.LyingMontage = AnimInstance->PlaySlotAnimationAsDynamicMontage(
		LyingClip, ShockSlotName, LyingBlendInSeconds, LyingBlendOutSeconds, 1.f, LyingMaxLoops);
	// Pose him now, in the frame the proxy hides: his mesh may already have ticked this frame in the idle pose.
	if (USkeletalMeshComponent* SoldierMesh = Unit->GetMesh())
	{
		SoldierMesh->TickAnimation(0.f, false);
		SoldierMesh->RefreshBoneTransforms();
	}
	UE_LOG(LogRTSCrewEscape, Display, TEXT("RTS_CREW lying soldier=%s clip=%s montage=%d"), *Unit->GetName(),
	       *LyingClip->GetName(), Escapee.LyingMontage.IsValid() ? 1 : 0);
}
void UVehicleCrewEscapeSubsystem::BeginStandUp(FCrewEscapeRun& Run) const
{
	using namespace CrewEscapeStatics;
	Run.bStandingUp = true;
	const float GetUpSeconds = UBehSquadShocked::GetGetUpSeconds();
	Run.CoverReleaseSeconds = Run.ElapsedSeconds + FMath::Max(0.f, GetUpSeconds - StandUpBlendOutSeconds);
	UAnimSequence* StandUpClip = PickClip(GetDefault<UCrewEscapeSettings>()->Clips.ShockStandUp);
	for (FCrewEscapee& Escapee : Run.Escapees)
	{
		ASquadUnit* Unit = Escapee.Unit.Get();
		USquadUnitAnimInstance* AnimInstance = IsValid(Unit) ? Unit->GetAnimBP_SquadUnit() : nullptr;
		if (not IsValid(AnimInstance))
		{
			continue;
		}
		if (UAnimMontage* LyingMontage = Escapee.LyingMontage.Get())
		{
			AnimInstance->Montage_Stop(StandUpBlendInSeconds, LyingMontage);
		}
		if (IsValid(StandUpClip))
		{
			// Fitted to the shock's get-up time, so the men are up as it ends.
			const float PlayRate = StandUpClip->GetPlayLength() / FMath::Max(GetUpSeconds, MinPhaseSeconds);
			AnimInstance->PlaySlotAnimationAsDynamicMontage(
				StandUpClip, ShockSlotName, StandUpBlendInSeconds, StandUpBlendOutSeconds, PlayRate);
		}
	}
	UE_LOG(LogRTSCrewEscape, Display, TEXT("RTS_CREW stand_up run=%d vehicle=%s t=%.2f cover_release_at=%.2f"),
	       Run.RunId, *Run.Request.VehicleName, Run.ElapsedSeconds, Run.CoverReleaseSeconds);
}
void UVehicleCrewEscapeSubsystem::ReleaseCover(FCrewEscapeRun& Run) const
{
	Run.bCoverReleased = true;
	for (const FCrewEscapee& Escapee : Run.Escapees)
	{
		ASquadUnit* Unit = Escapee.Unit.Get();
		USquadUnitAnimInstance* AnimInstance = IsValid(Unit) ? Unit->GetAnimBP_SquadUnit() : nullptr;
		if (IsValid(AnimInstance) && AnimInstance->GetIdleAnimationPose() == ESquadIdleAnimationPose::ProneCover)
		{
			// Back to the regular idle: the shock's end then has no lying pose left to stand up from.
			AnimInstance->CancelCoverAnimation();
		}
	}
}
void UVehicleCrewEscapeSubsystem::FinishRun(FCrewEscapeRun& Run)
{
	Run.bFinished = true;
	ASquadController* Squad = Run.Squad.Get();
	if (not IsValid(Squad))
	{
		return;
	}
	if (UCommandData* CommandData = Squad->GetIsValidCommandData())
	{
		CommandData->EndCommandExecutionHold(this);
	}
	bool bRegisteredWithAI = false;
	if (FRTSPlayers::IsAIPlayer(Run.Request.OwningPlayer))
	{
		AEnemyController* EnemyController = FRTS_Statics::GetEnemyControllerForPlayer(this, Run.Request.OwningPlayer);
		UEnemyDirectControlComponent* DirectControl = IsValid(EnemyController)
			                                              ? EnemyController->GetEnemyDirectControlComponent()
			                                              : nullptr;
		bRegisteredWithAI = IsValid(DirectControl) && DirectControl->RegisterDirectControlUnit(Squad);
	}
	for (const FCrewEscapee& Escapee : Run.Escapees)
	{
		if (const ASquadUnit* Unit = Escapee.Unit.Get())
		{
			UE_LOG(LogRTSCrewEscape, Display, TEXT("RTS_CREW done_pos run=%d soldier=%s at=%s"), Run.RunId,
			       *Unit->GetName(), *Unit->GetActorLocation().ToCompactString());
		}
	}
	UE_LOG(LogRTSCrewEscape, Display, TEXT("RTS_CREW done run=%d vehicle=%s squad=%s t=%.2f ai_registered=%d"),
	       Run.RunId, *Run.Request.VehicleName, *Squad->GetName(), Run.ElapsedSeconds, bRegisteredWithAI ? 1 : 0);
}
void UVehicleCrewEscapeSubsystem::AbortRun(FCrewEscapeRun& Run, const TCHAR* Reason)
{
	Run.bFinished = true;
	for (const FCrewEscapee& Escapee : Run.Escapees)
	{
		if (ACrewEscapeProxy* Proxy = Escapee.Proxy.Get())
		{
			Proxy->Destroy();
		}
	}
	UE_LOG(LogRTSCrewEscape, Warning, TEXT("RTS_CREW abort run=%d vehicle=%s reason=%s"), Run.RunId,
	       *Run.Request.VehicleName, Reason);
}
// ---------------------------------------------------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------------------------------------------------
bool UVehicleCrewEscapeSubsystem::GetHatchWorldTransform(const FCrewEscapeRun& Run, const FCrewHatch& Hatch,
                                                         FVector& OutLocation, float& OutYaw) const
{
	const UStaticMeshComponent* Component = Hatch.Component.Get();
	if (not IsValid(Component))
	{
		return false;
	}
	const FTransform SocketTransform = Component->GetSocketTransform(Hatch.SocketName);
	OutLocation = SocketTransform.GetLocation();
	OutYaw = SocketTransform.Rotator().Yaw;
	if (Hatch.Kind == ECrewHatchKind::TurretTop || Hatch.Kind == ECrewHatchKind::HullTop
		|| Hatch.Kind == ECrewHatchKind::OpenTop)
	{
		// A round roof hatch lets him out any way: he heads for the nearest hull edge, not along the hull's length.
		const float SocketDistance = GetDistanceToLeaveFootprint(Run, OutLocation, OutYaw);
		float BestDistance = SocketDistance - CrewEscapeStatics::RoofExitTurnSavingCm;
		for (const float Turn : {90.f, -90.f})
		{
			const float Distance = GetDistanceToLeaveFootprint(Run, OutLocation, OutYaw + Turn);
			if (Distance < BestDistance)
			{
				BestDistance = Distance;
				OutYaw = SocketTransform.Rotator().Yaw + Turn;
			}
		}
		return true;
	}
	if (Hatch.Kind != ECrewHatchKind::TurretRing)
	{
		return true;
	}
	// The ring has no exit direction: out to the left or the right of the hull.
	const float SideYaw = FMath::RandBool()
		                      ? CrewEscapeStatics::TurretRingSideYaw
		                      : -CrewEscapeStatics::TurretRingSideYaw;
	OutYaw = Run.FootprintFrame.Rotator().Yaw + SideYaw;
	return true;
}
float UVehicleCrewEscapeSubsystem::GetDistanceToLeaveFootprint(const FCrewEscapeRun& Run, const FVector& Point,
                                                               const float Yaw) const
{
	const FVector LocalPoint = Run.FootprintFrame.InverseTransformPosition(Point);
	const FVector LocalDirection = Run.FootprintFrame.InverseTransformVectorNoScale(FRotator(0.f, Yaw, 0.f).Vector());
	const FBox& Box = Run.FootprintBox;
	// Slab exit of a 2D ray from inside the box; a point already outside needs no distance.
	auto ExitAlongAxis = [](const double Position, const double Direction, const double Min, const double Max)
	{
		if (FMath::IsNearlyZero(Direction))
		{
			return TNumericLimits<double>::Max();
		}
		return Direction > 0.0 ? (Max - Position) / Direction : (Min - Position) / Direction;
	};
	const double ExitX = ExitAlongAxis(LocalPoint.X, LocalDirection.X, Box.Min.X, Box.Max.X);
	const double ExitY = ExitAlongAxis(LocalPoint.Y, LocalDirection.Y, Box.Min.Y, Box.Max.Y);
	return static_cast<float>(FMath::Max(0.0, FMath::Min(ExitX, ExitY)));
}
float UVehicleCrewEscapeSubsystem::GetDistanceOutsideFootprint(const FCrewEscapeRun& Run, const FVector& Point) const
{
	const FVector LocalPoint = Run.FootprintFrame.InverseTransformPosition(Point);
	const FBox& Box = Run.FootprintBox;
	const double DistanceX = FMath::Max3(Box.Min.X - LocalPoint.X, 0.0, LocalPoint.X - Box.Max.X);
	const double DistanceY = FMath::Max3(Box.Min.Y - LocalPoint.Y, 0.0, LocalPoint.Y - Box.Max.Y);
	return static_cast<float>(FMath::Sqrt(DistanceX * DistanceX + DistanceY * DistanceY));
}
bool UVehicleCrewEscapeSubsystem::GetIsHatchStillOccupied(const FCrewEscapeRun& Run, const FCrewEscapee& Escapee)
{
	for (const FCrewEscapee& Other : Run.Escapees)
	{
		// Out of a ground-level hatch the man ahead is still in the way until he has crawled clear of it.
		const bool bIsCrawlingFromHatch = Other.Phase == ECrewEscapeePhase::Crawl
			&& Other.CrawlCycles < CrewEscapeStatics::HatchClearCrawlCycles
			&& not GetIsRoofKind(Other.Kind);
		// Off a roof the man ahead is still over the hatch until he lands: rising under him reads as one man
		// standing on the other.
		const bool bIsJumpingFromHatch = Other.Phase == ECrewEscapeePhase::Flight && GetIsRoofKind(Other.Kind);
		const bool bIsInHatch = Other.Phase == ECrewEscapeePhase::Emerge || Other.Phase == ECrewEscapeePhase::JumpOff
			|| bIsCrawlingFromHatch || bIsJumpingFromHatch;
		if (&Other != &Escapee && Other.HatchIndex == Escapee.HatchIndex && bIsInHatch)
		{
			return true;
		}
	}
	return false;
}
void UVehicleCrewEscapeSubsystem::LogRoofHatchGap(const FCrewEscapeRun& Run, const FCrewHatch& Hatch,
                                                  const FVector& HatchLocation) const
{
	const AActor* Wreck = Run.Wreck.Get();
	if (not IsValid(Wreck))
	{
		return;
	}
	// Straight down from above the hatch: the first wreck surface is the roof (or cupola) around the opening.
	const FVector Start = HatchLocation + FVector(0.f, 0.f, CrewEscapeStatics::HatchGapTraceUpCm);
	const FVector End = HatchLocation - FVector(0.f, 0.f, CrewEscapeStatics::HatchGapTraceDownCm);
	float SurfaceZ = End.Z;
	bool bHit = false;
	// Complex: the simple hulls of wreck parts sit well above or below the visible roof.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(CrewEscapeHatchGap), true);
	TInlineComponentArray<UStaticMeshComponent*> MeshComponents(Wreck);
	for (UStaticMeshComponent* MeshComponent : MeshComponents)
	{
		FHitResult Hit;
		if (IsValid(MeshComponent) && MeshComponent->LineTraceComponent(Hit, Start, End, Params)
			&& Hit.ImpactPoint.Z > SurfaceZ)
		{
			SurfaceZ = Hit.ImpactPoint.Z;
			bHit = true;
		}
	}
	UE_LOG(LogRTSCrewEscape, Display, TEXT("RTS_CREW hatch_gap vehicle=%s socket=%s gap_cm=%.0f hit=%d"),
	       *Run.Request.VehicleName, *Hatch.SocketName.ToString(), HatchLocation.Z - SurfaceZ, bHit ? 1 : 0);
}
float UVehicleCrewEscapeSubsystem::GetWreckSurfaceZBelow(const FCrewEscapeRun& Run, const FVector& HatchLocation) const
{
	const FVector Start = HatchLocation - FVector(0.f, 0.f, CrewEscapeStatics::DeckTraceStartUnderRimCm);
	const FVector End = Start - FVector(0.f, 0.f, CrewEscapeStatics::DeckTraceLengthCm);
	// No wreck part under the hatch: no limit worth knowing; the clip's own depth is used.
	float SurfaceZ = End.Z;
	const AActor* Wreck = Run.Wreck.Get();
	if (not IsValid(Wreck))
	{
		return SurfaceZ;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(CrewEscapeDeck), false);
	TInlineComponentArray<UStaticMeshComponent*> MeshComponents(Wreck);
	for (UStaticMeshComponent* MeshComponent : MeshComponents)
	{
		FHitResult Hit;
		// Simple collision; a trace that starts inside a part (the turret around the hatch) does not count it.
		if (IsValid(MeshComponent) && MeshComponent->LineTraceComponent(Hit, Start, End, Params)
			&& not Hit.bStartPenetrating && Hit.ImpactPoint.Z > SurfaceZ)
		{
			SurfaceZ = Hit.ImpactPoint.Z;
		}
	}
	return SurfaceZ;
}
bool UVehicleCrewEscapeSubsystem::TraceGroundZ(const FCrewEscapeRun& Run, const FVector& Point, float& OutGroundZ) const
{
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(CrewEscapeGround), false);
	// Under the hull is the ground, not the wreck: crawl-outs start beneath it.
	if (const AActor* Wreck = Run.Wreck.Get())
	{
		QueryParams.AddIgnoredActor(Wreck);
	}
	FHitResult Hit;
	const FVector Start = Point + FVector(0.f, 0.f, CrewEscapeStatics::GroundTraceUpCm);
	const FVector End = Point - FVector(0.f, 0.f, CrewEscapeStatics::GroundTraceDownCm);
	const FCollisionObjectQueryParams ObjectParams(ECC_WorldStatic);
	if (World->LineTraceSingleByObjectType(Hit, Start, End, ObjectParams, QueryParams))
	{
		OutGroundZ = static_cast<float>(Hit.ImpactPoint.Z);
		return true;
	}
	// The point may sit below the ground (a hatch socket placed in the wrong part): search the whole column once.
	const FVector HighStart = Point + FVector(0.f, 0.f, CrewEscapeStatics::GroundRescueTraceCm);
	const FVector LowEnd = Point - FVector(0.f, 0.f, CrewEscapeStatics::GroundRescueTraceCm);
	if (not World->LineTraceSingleByObjectType(Hit, HighStart, LowEnd, ObjectParams, QueryParams))
	{
		return false;
	}
	OutGroundZ = static_cast<float>(Hit.ImpactPoint.Z);
	return true;
}
bool UVehicleCrewEscapeSubsystem::ProjectRestPoint(const FVector& Point, FVector& OutPoint) const
{
	UNavigationSystemV1* NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (not IsValid(NavigationSystem))
	{
		// No navmesh (some test maps): take the point as it is.
		OutPoint = Point;
		return true;
	}
	const float MaxOffset = GetDefault<UCrewEscapeSettings>()->MaxRestPointNavOffsetCm;
	FNavLocation NavLocation;
	if (not NavigationSystem->ProjectPointToNavigation(Point, NavLocation, FVector(MaxOffset, MaxOffset, 400.f)))
	{
		return false;
	}
	OutPoint = NavLocation.Location;
	return true;
}
FVector UVehicleCrewEscapeSubsystem::EstimateRestPoint(const FCrewEscapeRun& Run, const FVector& HatchLocation,
                                                       const float Yaw) const
{
	const UCrewEscapeSettings* Settings = GetDefault<UCrewEscapeSettings>();
	const float Distance = GetDistanceToLeaveFootprint(Run, HatchLocation, Yaw) + Settings->SafeDistanceFromHullCm;
	FVector RestPoint = HatchLocation + FRotator(0.f, Yaw, 0.f).Vector() * Distance;
	float GroundZ = 0.f;
	if (TraceGroundZ(Run, RestPoint, GroundZ))
	{
		RestPoint.Z = GroundZ;
	}
	return RestPoint;
}
FCrewEscapeRun* UVehicleCrewEscapeSubsystem::FindRun(const int32 RunId)
{
	return M_Runs.FindByPredicate([RunId](const FCrewEscapeRun& Run)
	{
		return Run.RunId == RunId;
	});
}
UAnimSequence* UVehicleCrewEscapeSubsystem::PickClip(const TArray<TSoftObjectPtr<UAnimSequence>>& Clips) const
{
	TArray<UAnimSequence*, TInlineAllocator<4>> Loaded;
	for (const TSoftObjectPtr<UAnimSequence>& Clip : Clips)
	{
		if (UAnimSequence* LoadedClip = Clip.Get())
		{
			Loaded.Add(LoadedClip);
		}
	}
	return Loaded.IsEmpty() ? nullptr : Loaded[FMath::RandRange(0, Loaded.Num() - 1)];
}
FVector UVehicleCrewEscapeSubsystem::GetClipRootLocation(const UAnimSequence& Clip, const float Time)
{
	// The root bone's parent is the mesh component: its track is the root's place in mesh space.
	return Clip.ExtractRootTrackTransform(FMath::Clamp(Time, 0.f, Clip.GetPlayLength()), nullptr).GetLocation();
}
float UVehicleCrewEscapeSubsystem::GetClipRootYaw(const UAnimSequence& Clip, const float Time)
{
	return Clip.ExtractRootTrackTransform(FMath::Clamp(Time, 0.f, Clip.GetPlayLength()), nullptr).Rotator().Yaw;
}
bool UVehicleCrewEscapeSubsystem::GetIsRoofKind(const ECrewHatchKind Kind)
{
	return Kind == ECrewHatchKind::TurretTop || Kind == ECrewHatchKind::TurretRear || Kind == ECrewHatchKind::HullTop
		|| Kind == ECrewHatchKind::OpenTop || Kind == ECrewHatchKind::TurretRing;
}
bool UVehicleCrewEscapeSubsystem::GetIsTurretGroupKind(const ECrewHatchKind Kind)
{
	return Kind == ECrewHatchKind::TurretTop || Kind == ECrewHatchKind::TurretRear
		|| Kind == ECrewHatchKind::TurretRing;
}
