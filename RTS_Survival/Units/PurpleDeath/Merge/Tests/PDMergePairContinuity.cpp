#include "RTS_Survival/Units/PurpleDeath/Merge/Tests/PDMergePair.h"

#if RTS_WITH_MAP_TESTS
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "CoreGlobals.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Math/InverseRotationMatrix.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "SceneView.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderSession.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Net/Vision/RTSVisionBindings.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/RTSEngagementStance/RTSAggroBehaviour.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/SquadTargetAcquisition/SquadTargetAcquisition.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeActors.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/PDMerge.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawler.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawlerSquad.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDRam.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDQuillWalker.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace PDMergePair
{
	bool AddRows(ARTSAsyncSpawner& Spawner, TArray<FString>& Added);
}

namespace PDMergePairContinuity
{
	constexpr int32 CohortSize = 100;
	constexpr int32 PackSize = 6;
	constexpr int32 MarchWitnesses = 8;
	constexpr int32 QuietMovingLimit = 2;
	// Longer than the scale driver's five-second repeat order period.
	constexpr double QuietSeconds = 7.0;
	constexpr double ReportSeconds = 5.;
	// The near scale formation occupies X 6500..12550 and Y -19550..-14550 on RTS_ToCopySmall.
	const FVector MarchView(9500., -17000., 5900.);
	const FRotator MarchRotation(-89., 0., 0.);
	constexpr float MarchFov = 100.f;
	constexpr uint64 WindowUs = 1000000;
	constexpr uint32 WindowFrames = 20;
	constexpr double MaxFrameGap = 0.75;
	constexpr double ScreenMargin = 0.05;
	constexpr double WitnessDriftCm = 100.0;
	constexpr double Microseconds = 1000000.0;
	constexpr uint8 Hold = uint8(ERTSAggroBehaviour::Stance_HoldPosition);
	constexpr uint8 Aggressive = uint8(ERTSAggroBehaviour::Stance_Aggressive);
	const FVector CrawlerPad(-12145., -21600., 0.);

	uint64 WallUs()
	{
		return uint64(FPlatformTime::Seconds() * Microseconds);
	}

	bool NoMergeActors(UWorld& World)
	{
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			if (It->IsA<APDCrawlerSquad>() || It->IsA<APDCrawler>() || It->IsA<APDRam>() || It->IsA<APDQuillWalker>())
			{
				return false;
			}
		}
		return true;
	}

	bool ProjectView(const ACPPController& Controller, FSceneViewProjectionData& Out, bool& bNative)
	{
		const ULocalPlayer* Player = Controller.GetLocalPlayer();
		const APlayerCameraManager* Camera = Controller.PlayerCameraManager;
		if (not IsValid(Player) || not IsValid(Camera) || not IsValid(Controller.GetViewTarget()))
		{
			return false;
		}
		if (Player->ViewportClient && Player->ViewportClient->Viewport
			&& Player->GetProjectionData(Player->ViewportClient->Viewport, Out) && Out.IsValidViewRectangle())
		{
			bNative = true;
			return true;
		}

		// NullRHI can lack a sized viewport. Use the same camera and engine projection at the requested size.
		int32 Width = 0;
		int32 Height = 0;
		if (not FParse::Value(FCommandLine::Get(), TEXT("ResX="), Width) || Width <= 0
			|| not FParse::Value(FCommandLine::Get(), TEXT("ResY="), Height) || Height <= 0)
		{
			return false;
		}
		FMinimalViewInfo View = Camera->GetCameraCacheView();
		if (View.Location.ContainsNaN() || View.Rotation.ContainsNaN() || not FMath::IsFinite(View.FOV) || View.FOV <= 0.f)
		{
			return false;
		}
		const FIntRect Rect(0, 0, Width, Height);
		Out.SetViewRectangle(Rect);
		Out.ViewOrigin = View.Location;
		Out.ViewRotationMatrix = FInverseRotationMatrix(View.Rotation) * FMatrix(
			FPlane(0, 0, 1, 0), FPlane(1, 0, 0, 0), FPlane(0, 1, 0, 0), FPlane(0, 0, 0, 1));
		FMinimalViewInfo::CalculateProjectionMatrixGivenViewRectangle(View, Player->AspectRatioAxisConstraint, Rect, Out);
		bNative = false;
		return Out.IsValidViewRectangle();
	}

	bool Shown(const FRTSNetClientSoldier& Soldier, ASquadUnit*& Out)
	{
		Out = Cast<ASquadUnit>(Soldier.Puppet.Get());
		if (not IsValid(Out) || Out->IsActorBeingDestroyed() || Out->IsHidden() || not Out->IsUnitAlive()
			|| not Out->GetIsHostDrivenPuppet() || not Soldier.bHasDrawn || Soldier.bJumpsAtNextDraw
			|| Soldier.bIsHidden || Soldier.bIsPuppetHidden
			|| Soldier.bDeathExpected || Soldier.bDeathPlayed || not FRTSVisionBindings::Eligible(Out))
		{
			return false;
		}
		const USkeletalMeshComponent* Mesh = Out->GetMesh();
		return IsValid(Mesh) && Mesh->IsRegistered() && Mesh->IsVisible() && Mesh->ShouldRender()
			&& IsValid(Mesh->GetSkeletalMeshAsset()) && Mesh->Bounds.SphereRadius > 0.0;
	}

	bool OnScreen(const ASquadUnit& Unit, const FIntRect& Rect, const FMatrix& ViewProjection)
	{
		FVector2D Pixel;
		if (not FSceneView::ProjectWorldToScreen(Unit.GetMesh()->Bounds.Origin, Rect, ViewProjection, Pixel))
		{
			return false;
		}
		const double X = (Pixel.X - Rect.Min.X) / Rect.Width();
		const double Y = (Pixel.Y - Rect.Min.Y) / Rect.Height();
		return X >= ScreenMargin && X <= 1.0 - ScreenMargin && Y >= ScreenMargin && Y <= 1.0 - ScreenMargin;
	}

	bool OrdinaryGuestSquad(const ASquadController* Squad)
	{
		return IsValid(Squad) && not Squad->IsActorBeingDestroyed() && not Squad->IsA<APDCrawlerSquad>()
			&& PDMerge::Core::Owner(*Squad) == FRTSMatchSlots::Guest;
	}
}

void UPDMergePair::TickContinuity(FRTSMatchStart& Start, ACPPController& Controller, const bool bPoll)
{
	auto& Case = M_Continuity;
	ARTSNetStateChannel* Channel = Start.Channel.Get();
	if (Case.Connection == 0)
	{
		if (not FParse::Param(FCommandLine::Get(), TEXT("NetSmokeDriveScale"))
			|| not PDMergePairContinuity::NoMergeActors(*GetWorld()))
		{
			Finish(TEXT("continuity_requires_ordinary_scale_start"));
			return;
		}
		Case.Connection = Start.Slots.Generation;
		Case.Channel = Channel;
	}
	if (Case.Connection != Start.Slots.Generation || Case.Channel.Get() != Channel || Start.Barrier.Proposal.Epoch != M_Epoch)
	{
		Finish(TEXT("continuity_channel_changed"));
		return;
	}
	const bool bComplete = bM_Host ? bPoll && TickContinuityHost(Start) : TickContinuityGuest(Start, Controller, bPoll);
	if (bComplete && not bM_Finished)
	{
		Finish(nullptr);
	}
}

bool UPDMergePair::TickContinuityHost(FRTSMatchStart& Start)
{
	using namespace PDMergePairContinuity;
	auto& Case = M_Continuity;
	const auto& Roster = Start.Channel->GetHostSquads().GetRoster();
	if (Roster.GetStats().ResetRecords != 0 || Roster.GetStats().FullResends != 0)
	{
		Finish(TEXT("continuity_unexpected_host_roster_reset"));
		return false;
	}
	M_PairWait = Case.bSpawnRequested ? TEXT("continuity_first_pack_row_or_guest_done") : TEXT("continuity_guest_hold_then_aggressive");
	if (Case.bSpawnRequested)
	{
		if (Case.CrawlerBodies.IsEmpty() ? not ReadContinuityRow(Start) : not CheckContinuityPack(Start))
		{
			return false;
		}
		const ASquadController* Marker = Case.Marker.Get();
		if (not OrdinaryGuestSquad(Marker))
		{
			Finish(TEXT("continuity_ready_marker_lost"));
			return false;
		}
		const uint32 Request = Start.Orders->Remote.Processed();
		if (Request > Case.ReadyRequest && Marker->GetEngagementStance() == ERTSAggroBehaviour::Stance_HoldPosition)
		{
			Log(TEXT("continuity_host_done"), FString::Printf(TEXT("request=%u marker=%llu pack=%llu wall_us=%llu resets=0 resends=0"),
				Request, Case.MarkerKey, Case.PackKey, WallUs()));
			return true;
		}
		return false;
	}
	for (const auto& Entry : Start.Orders->Resolver.Bindings)
	{
		auto* Squad = Cast<ASquadController>(Entry.Value.Actor.Get());
		if (Entry.Value.Owner != FRTSMatchSlots::Guest || not OrdinaryGuestSquad(Squad)
			|| not IsValid(Squad->FindComponentByClass<USquadTargetAcquisition>()))
		{
			continue;
		}
		const uint8 Current = uint8(Squad->GetEngagementStance());
		const uint8 Before = Case.MarkerStances.FindRef(Entry.Key);
		Case.MarkerStances.Add(Entry.Key, Current);
		if (Before == Hold && Current == Aggressive)
		{
			Case.Marker = Squad;
			Case.MarkerKey = Entry.Key;
			break;
		}
	}
	if (Case.Marker.IsValid())
	{
		Case.ReadyRequest = Start.Orders->Remote.Processed();
		Case.BaselineGeneration = Roster.GetGeneration();
		if (not Case.ReadyRequest || not Case.BaselineGeneration || Roster.GetLastMergeResetGeneration()
			|| not NoMergeActors(*GetWorld()))
		{
			Finish(TEXT("continuity_not_first_crawler"));
			return false;
		}
		Log(TEXT("continuity_host_ready"), FString::Printf(TEXT("request=%u marker=%llu connection=%u roster=%u wall_us=%llu resets=0 resends=0"),
			Case.ReadyRequest, Case.MarkerKey, Case.Connection, Case.BaselineGeneration, WallUs()));
		SpawnContinuityPack();
	}
	return false;
}

void UPDMergePair::SpawnContinuityPack()
{
	using namespace PDMergePairContinuity;
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	const FTrainingOption Option(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_PD_Crawlers));
	FVector Ground;
	TArray<FString> Added;
	if (not IsValid(Spawner) || (not Spawner->GetHasClassForTrainingOption(Option) && not PDMergePair::AddRows(*Spawner, Added))
		|| not Spawner->GetHasClassForTrainingOption(Option) || not GlobalAbilityHelpers::TryFindGroundLocation(this, CrawlerPad, Ground))
	{
		Finish(TEXT("continuity_crawler_pad_or_training_row"));
		return;
	}
	if (not PreloadSpawnClass(*Spawner, Option, APDCrawlerSquad::StaticClass()))
	{
		return;
	}
	auto& Case = M_Continuity;
	Case.bSpawnRequested = true;
	const TWeakObjectPtr<UPDMergePair> WeakThis(this);
	Log(TEXT("continuity_spawn"), FString::Printf(TEXT("marker=%llu wall_us=%llu temporary=%d"), Case.MarkerKey, WallUs(),
		Added.Contains(TEXT("Crawlers")) ? 1 : 0));
	WatchSpawn(*Spawner, Option, 0);
	if (not Spawner->AsyncSpawnOptionAtLocation(Option, Ground, this, 0,
		[WeakThis](const FTrainingOption&, AActor* Unit, int32 Slot)
		{
			UPDMergePair* Pair = WeakThis.Get();
			if (not IsValid(Pair) || not Pair->ReceivedSpawn(Unit, Slot))
			{
				return;
			}
			auto* Pack = Cast<APDCrawlerSquad>(Unit);
			if (not IsValid(Pack) || PDMerge::Core::Owner(*Pack) != FRTSMatchSlots::Guest)
			{
				Pair->Finish(TEXT("continuity_crawler_spawn_mismatch"));
				return;
			}
			PDMerge::Core::MarkPermanentSpawn(*Pack);
			Pair->M_Continuity.Pack = Pack;
		}, FRotator(0., 90., 0.), FRTSMatchSlots::Guest))
	{
		Finish(TEXT("continuity_crawler_spawn_refused"));
	}
}

void UPDMergePair::FindContinuityCohort(const FRTSMatchStart& Start, const ACPPController& Controller)
{
	using namespace PDMergePairContinuity;
	auto& Case = M_Continuity;
	FSceneViewProjectionData View;
	bool bNative = false;
	const double Now = FPlatformTime::Seconds();
	if (not ProjectView(Controller, View, bNative))
	{
		Case.StillSince = 0.0;
		M_PairWait = TEXT("continuity_projection_unavailable");
		if (Now >= Case.NextReport)
		{
			Case.NextReport = Now + ReportSeconds;
			UE_LOG(LogTemp, Display, TEXT("PDMerge continuity projection=0 on_screen=0 moving=0 candidates=0 markers=0 sawMarch=%d quiet=0"), Case.bSawMarch);
		}
		return;
	}
	const FIntRect Rect = View.GetConstrainedViewRect();
	const FMatrix Matrix = View.ComputeViewProjectionMatrix();
	const auto& Guest = Start.Channel->GetClientSquads();
	const auto& Table = Guest.GetTable();
	TArray<FContinuityWitness> Candidates;
	int32 Moving = 0;
	int32 ShownCount = 0;
	int32 OnScreenCount = 0;
	TMap<uint32, TWeakObjectPtr<ASquadController>> Markers;
	for (int32 Index = 0; Index < Table.Num(); ++Index)
	{
		const auto& Soldier = Table.GetSoldier(Index);
		ASquadUnit* Puppet = nullptr;
		if (not Shown(Soldier, Puppet) || Puppet->IsA<APDCrawler>())
		{
			continue;
		}
		++ShownCount;
		const uint32 SquadId = Soldier.SlotId.SquadId;
		if (OnScreen(*Puppet, Rect, Matrix))
		{
			++OnScreenCount;
			Moving += Soldier.bWasDrawnMoving ? 1 : 0;
			if (not Soldier.bWasDrawnMoving && Soldier.SinceGeneration)
			{
				Candidates.Add({SquadId, {Soldier.SlotId.Slot, Soldier.SinceGeneration, Puppet}, Puppet->GetActorLocation()});
			}
		}
		else if (ASquadController* Squad = Guest.FindSquadActor(SquadId); OrdinaryGuestSquad(Squad)
			&& FRTSPlayerStates::CanControlInMatch(&Controller, FRTSMatchSlots::Guest))
		{
			Markers.FindOrAdd(SquadId) = Squad;
		}
	}
	Case.bSawMarch |= Moving >= MarchWitnesses;
	const bool bQuiet = Case.bSawMarch && Moving <= QuietMovingLimit && Candidates.Num() >= CohortSize;
	Case.PeakCandidates = FMath::Max(Case.PeakCandidates, Candidates.Num());
	Case.StillSince = bQuiet ? (Case.StillSince > 0. ? Case.StillSince : Now) : 0.;
	const double Quiet = bQuiet ? Now - Case.StillSince : 0.;
	M_PairWait = not Case.bSawMarch ? TEXT("continuity_eight_marching")
		: Moving > QuietMovingLimit ? TEXT("continuity_more_than_two_moving")
		: Candidates.Num() < CohortSize ? TEXT("continuity_100_standing")
		: Quiet < QuietSeconds ? TEXT("continuity_seven_quiet_seconds")
		: not Guest.HasMergeRosterAnchor() ? TEXT("continuity_anchor") : TEXT("continuity_offscreen_controlled_marker");
	if (Now >= Case.NextReport)
	{
		Case.NextReport = Now + ReportSeconds;
		UE_LOG(LogTemp, Display, TEXT("PDMerge continuity projection=1 native=%d camera=%s table=%d shown=%d on_screen=%d moving=%d candidates=%d markers=%d sawMarch=%d quiet=%.2f need=%s"),
			bNative, *View.ViewOrigin.ToString(), Table.Num(), ShownCount, OnScreenCount, Moving, Candidates.Num(),
			Markers.Num(), Case.bSawMarch, Quiet, M_PairWait);
	}
	if (Quiet < QuietSeconds)
	{
		return;
	}
	Candidates.SetNum(CohortSize);
	for (const auto& Entry : Markers)
	{
		FRTSOrderAddress Binding;
		if (Entry.Value.IsValid()
			&& not Candidates.ContainsByPredicate([&Entry](const FContinuityWitness& Body) { return Body.SquadId == Entry.Key; })
			&& Start.Orders->Resolver.Lookup(*Start.Channel.Get(), Entry.Value.Get(), Binding))
		{
			Case.Marker = Entry.Value;
			Case.MarkerKey = Binding.Address.Key();
			break;
		}
	}
	if (not Case.Marker.IsValid() || not Guest.HasMergeRosterAnchor())
	{
		return;
	}
	if (not NoMergeActors(*GetWorld()))
	{
		Finish(TEXT("continuity_crawler_preceded_guest_baseline"));
		return;
	}
	M_PairWait = nullptr;
	Case.Step = EContinuityStep::Pre;
	Case.Cohort = MoveTemp(Candidates);
	Case.Minimum = Case.Cohort.Num();
	Case.FirstFrame = GFrameCounter;
	Case.FirstUs = WallUs();
	Case.Resets = Guest.GetRoster().GetStats().Resets;
	Case.BaselineGeneration = Guest.GetRosterGeneration();
	Case.bNativeProjection = bNative;
	Log(TEXT("continuity_baseline"), FString::Printf(TEXT("marker=%llu connection=%u pre=%d frame=%llu wall_us=%llu roster=%u resets=%lld native=%d"),
		Case.MarkerKey, Case.Connection, Case.Minimum, Case.FirstFrame, Case.FirstUs, Case.BaselineGeneration, Case.Resets, bNative));
	for (const FContinuityWitness& Witness : Case.Cohort)
	{
		Log(TEXT("continuity_witness"), FString::Printf(TEXT("squad=%u slot=%u slot_gen=%u puppet=%u"),
			Witness.SquadId, Witness.Body.Slot, Witness.Body.Generation, Witness.Body.Actor->GetUniqueID()));
	}
}

bool UPDMergePair::SampleContinuity(const FRTSMatchStart& Start, const ACPPController& Controller)
{
	using namespace PDMergePairContinuity;
	auto& Case = M_Continuity;
	FSceneViewProjectionData View;
	bool bNative = false;
	const double Now = FPlatformTime::Seconds();
	const auto& Guest = Start.Channel->GetClientSquads();
	if ((Case.Frames && (GFrameCounter != Case.LastFrame + 1 || Now - Case.LastSample > MaxFrameGap))
		|| not Guest.HasMergeRosterAnchor() || Guest.GetRoster().GetStats().Resets != 0
		|| not ProjectView(Controller, View, bNative) || Case.bNativeProjection != bNative)
	{
		Log(TEXT("continuity_violation"), FString::Printf(TEXT("frame=%llu previous=%llu gap_us=%lld"),
			GFrameCounter, Case.LastFrame, int64((Now - Case.LastSample) * Microseconds)));
		Finish(TEXT("continuity_sample_gap_reset_or_camera_loss"));
		return false;
	}
	const FIntRect Rect = View.GetConstrainedViewRect();
	const FMatrix Matrix = View.ComputeViewProjectionMatrix();
	const auto& Table = Guest.GetTable();
	int32 Count = 0;
	const FContinuityWitness* Lost = nullptr;
	for (const FContinuityWitness& Witness : Case.Cohort)
	{
		const int32 Index = Table.FindIndex({Witness.SquadId, Witness.Body.Slot});
		const FRTSNetClientSoldier* Entry = Index == INDEX_NONE ? nullptr : &Table.GetSoldier(Index);
		ASquadUnit* Puppet = nullptr;
		if (Entry && Entry->SinceGeneration == Witness.Body.Generation && Shown(*Entry, Puppet)
			&& Puppet == Witness.Body.Actor.Get()
			&& FVector::DistSquared2D(Puppet->GetActorLocation(), Witness.Place) <= FMath::Square(WitnessDriftCm)
			&& OnScreen(*Puppet, Rect, Matrix))
		{
			++Count;
		}
		else if (not Lost)
		{
			Lost = &Witness;
		}
	}
	if (Case.Frames)
	{
		Case.MaxGapUs = FMath::Max(Case.MaxGapUs, uint64((Now - Case.LastSample) * Microseconds));
	}
	++Case.Frames;
	Case.LastFrame = GFrameCounter;
	Case.LastSample = Now;
	Case.LastShown = Count;
	Case.Minimum = FMath::Min(Case.Minimum, Count);
	if (Lost)
	{
		Log(TEXT("continuity_violation"), FString::Printf(TEXT("frame=%llu squad=%u slot=%u slot_gen=%u shown=%d"),
			Case.LastFrame, Lost->SquadId, Lost->Body.Slot, Lost->Body.Generation, Count));
		Finish(TEXT("continuity_original_witness_lost"));
		return false;
	}
	return true;
}

bool UPDMergePair::SendContinuityStance(ACPPController& Controller, const uint8 Stance)
{
	auto* Marker = M_Continuity.Marker.Get();
	if (not PDMergePairContinuity::OrdinaryGuestSquad(Marker)
		|| not FRTSPlayerStates::CanControlInMatch(&Controller, FRTSMatchSlots::Guest))
	{
		Finish(TEXT("continuity_marker_not_controlled"));
		return false;
	}
	FRTSPlayerCommand Command;
	Command.Type = ERTSPlayerCommandType::SetAggroStance;
	Command.CustomType = Stance;
	Command.Units.AddDefaulted_GetRef().Unit.Actor = Marker;
	if (not Expect(*Marker, static_cast<int32>(Command.Type)))
	{
		return false;
	}
	FRTSPlayerCommandResult Result;
	FRTSPlayerCommandRouter::Submit(Controller, Command, Result);
	if (not Result.PendingId || M_Request != Result.PendingId || M_ExpectedKey != M_Continuity.MarkerKey)
	{
		Finish(TEXT("continuity_marker_router_refused"));
		return false;
	}
	return not bM_Finished;
}

void UPDMergePair::ContinuityReceipt(UWorld& World, const FRTSOrderIntent& Intent, const FRTSOrderReceipt& Result)
{
	using namespace PDMergePairContinuity;
	const EContinuityStep Step = M_Continuity.Step;
	const bool bReady = Step == EContinuityStep::Ready || Step == EContinuityStep::Watch;
	const uint8 Expected = bReady ? Aggressive : Hold;
	if (bM_Host || (Step != EContinuityStep::Arm && not bReady && Step != EContinuityStep::Done)
		|| Intent.Type != ERTSPlayerCommandType::SetAggroStance || Intent.Subtype != Expected || not bM_WaitingReceipt)
	{
		return;
	}
	Receipt(World, Intent, Result);
	if (bM_WaitingReceipt || bM_Finished)
	{
		return;
	}
	const TCHAR* Stage = Step == EContinuityStep::Arm ? TEXT("arm") : bReady ? TEXT("ready") : TEXT("done");
	Log(TEXT("continuity_signal"), FString::Printf(TEXT("stage=%s request=%u tick=%u marker=%llu stance=%u wall_us=%llu"),
		Stage, Result.Id, Result.Tick, M_Continuity.MarkerKey, Expected, WallUs()));
	if (bReady)
	{
		M_Continuity.bReadyAccepted = true;
	}
}

bool UPDMergePair::ReadContinuityRow(const FRTSMatchStart& Start)
{
	using namespace PDMergePairContinuity;
	auto& Case = M_Continuity;
	auto* Pack = Case.Pack.Get();
	const auto& Guest = Start.Channel->GetClientSquads();
	if (not bM_Host && not IsValid(Pack))
	{
		for (const auto& Entry : Guest.GetRoster().GetSquads())
		{
			if (auto* Crawler = Cast<APDCrawlerSquad>(Guest.FindSquadActor(Entry.Key)); IsValid(Crawler))
			{
				Case.Pack = Pack = Crawler;
				break;
			}
		}
	}
	if (not IsValid(Pack) || PDMerge::Core::Owner(*Pack) != FRTSMatchSlots::Guest)
	{
		return false;
	}
	TArray<FBody> Bodies;
	uint32 SquadId = 0;
	FRTSOrderAddress Key;
	if (not ReadBodies(Start, *Pack, SquadId, Bodies) || Bodies.Num() != PackSize
		|| not Start.Orders->Resolver.Lookup(*Start.Channel.Get(), Pack, Key))
	{
		return false;
	}
	const auto& HostRoster = Start.Channel->GetHostSquads().GetRoster();
	const uint32 RosterGeneration = bM_Host ? HostRoster.GetGeneration() : Guest.GetRosterGeneration();
	const uint32 Anchor = bM_Host ? HostRoster.GetLastMergeResetGeneration() : Guest.GetMergeAnchorGeneration();
	if (not Anchor || RosterGeneration <= Case.BaselineGeneration
		|| (bM_Host && (Anchor <= Case.BaselineGeneration || not PDMerge::Core::HasPermanentOrigin(*Pack))))
	{
		Finish(TEXT("continuity_no_new_reliable_crawler_row"));
		return false;
	}
	for (const FBody& Body : Bodies)
	{
		const AActor* Actor = Body.Actor.Get();
		if (not IsValid(Actor) || not Actor->IsA<APDCrawler>() || Body.Generation <= Case.BaselineGeneration
			|| (bM_Host && not PDMerge::Core::HasPermanentOrigin(*Actor)))
		{
			Finish(TEXT("continuity_invalid_crawler_original"));
			return false;
		}
	}
	if (not bM_Host && not ContinuityCrawlerShown(*Start.Channel.Get(), SquadId, Bodies))
	{
		return false;
	}
	Case.SquadId = SquadId;
	Case.PackKey = Key.Address.Key();
	Case.CrawlerBodies = MoveTemp(Bodies);
	Case.RowFrame = GFrameCounter;
	Case.RowUs = WallUs();
	Log(TEXT("continuity_row"), FString::Printf(TEXT("pack=%llu squad=%u owner=%d count=%d roster=%u anchor=%u frame=%llu wall_us=%llu"),
		Case.PackKey, SquadId, FRTSMatchSlots::Guest, PackSize, RosterGeneration, Anchor, Case.RowFrame, Case.RowUs));
	for (const FBody& Body : Case.CrawlerBodies)
	{
		Log(TEXT("continuity_body"), FString::Printf(TEXT("pack=%llu squad=%u slot=%u slot_gen=%u"),
			Case.PackKey, SquadId, Body.Slot, Body.Generation));
	}
	return true;
}

bool UPDMergePair::ContinuityCrawlerShown(const ARTSNetStateChannel& Channel, const uint32 SquadId, TConstArrayView<FBody> Bodies) const
{
	const auto& Table = Channel.GetClientSquads().GetTable();
	for (const FBody& Body : Bodies)
	{
		const int32 Index = Table.FindIndex({SquadId, Body.Slot});
		ASquadUnit* Puppet = nullptr;
		if (Index == INDEX_NONE || not PDMergePairContinuity::Shown(Table.GetSoldier(Index), Puppet)
			|| Puppet != Body.Actor.Get())
		{
			return false;
		}
	}
	return true;
}

bool UPDMergePair::CheckContinuityPack(const FRTSMatchStart& Start)
{
	const auto& Case = M_Continuity;
	auto* Pack = Case.Pack.Get();
	TArray<FBody> Current;
	uint32 SquadId = 0;
	if (not IsValid(Pack) || not ReadBodies(Start, *Pack, SquadId, Current)
		|| SquadId != Case.SquadId || Current.Num() != Case.CrawlerBodies.Num()
		|| (not bM_Host && not ContinuityCrawlerShown(*Start.Channel.Get(), SquadId, Current)))
	{
		Finish(TEXT("continuity_crawler_roster_lost"));
		return false;
	}
	for (const FBody& Body : Current)
	{
		if (not Case.CrawlerBodies.ContainsByPredicate([&Body](const FBody& Old)
			{ return Old.Slot == Body.Slot && Old.Generation == Body.Generation && Old.Actor == Body.Actor; }))
		{
			Finish(TEXT("continuity_crawler_member_replaced"));
			return false;
		}
	}
	return true;
}

bool UPDMergePair::TickContinuityGuest(FRTSMatchStart& Start, ACPPController& Controller, const bool bPoll)
{
	using namespace PDMergePairContinuity;
	auto& Case = M_Continuity;
	if (Case.Step == EContinuityStep::Qualify && bPoll)
	{
		if (not Case.Camera.IsValid())
		{
			auto* Camera = GetWorld()->SpawnActor<ACameraActor>(MarchView, MarchRotation);
			if (not IsValid(Camera) || not IsValid(Camera->GetCameraComponent()))
			{
				Finish(TEXT("continuity_camera_spawn_failed"));
				return false;
			}
			Camera->GetCameraComponent()->SetFieldOfView(MarchFov);
			Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
			Case.Camera = Camera;
		}
		if (Controller.GetViewTarget() != Case.Camera.Get())
		{
			M_PairWait = TEXT("continuity_camera_target");
			const double Now = FPlatformTime::Seconds();
			if (Now >= Case.NextReport)
			{
				Case.NextReport = Now + ReportSeconds;
				UE_LOG(LogTemp, Display, TEXT("PDMerge continuity view_target=%s expected=%s waiting_for_camera=1"),
					*GetNameSafe(Controller.GetViewTarget()), *GetNameSafe(Case.Camera.Get()));
			}
			Controller.SetViewTarget(Case.Camera.Get());
			Case.StillSince = 0.;
			return false;
		}
		FindContinuityCohort(Start, Controller);
	}
	if (Case.Cohort.IsEmpty() || bM_Finished || not SampleContinuity(Start, Controller))
	{
		return false;
	}
	switch (Case.Step)
	{
	case EContinuityStep::Pre:
		if (Case.Frames >= WindowFrames && WallUs() - Case.FirstUs >= WindowUs)
		{
			if (not NoMergeActors(*GetWorld()))
			{
				Finish(TEXT("continuity_pre_window_already_had_crawler"));
				return false;
			}
			Case.Step = EContinuityStep::Arm;
			SendContinuityStance(Controller, Hold);
		}
		return false;
	case EContinuityStep::Arm:
		if (not bM_WaitingReceipt)
		{
			Case.Step = EContinuityStep::Ready;
			Case.ReadyUs = WallUs();
			if (SendContinuityStance(Controller, Aggressive))
			{
				Case.ReadyRequest = M_Request;
				Log(TEXT("continuity_ready_sent"), FString::Printf(TEXT("request=%u marker=%llu frame=%llu wall_us=%llu"),
					Case.ReadyRequest, Case.MarkerKey, Case.LastFrame, Case.ReadyUs));
			}
		}
		return false;
	case EContinuityStep::Ready:
		if (bPoll && ReadContinuityRow(Start))
		{
			Case.Step = EContinuityStep::Watch;
		}
		return false;
	case EContinuityStep::Watch:
		if (bPoll && not CheckContinuityPack(Start))
		{
			return false;
		}
		if (Case.bReadyAccepted && Case.LastFrame - Case.RowFrame + 1 >= WindowFrames && WallUs() - Case.RowUs >= WindowUs)
		{
			Case.Step = EContinuityStep::Done;
			Case.DoneUs = WallUs();
			SendContinuityStance(Controller, Hold);
		}
		return false;
	case EContinuityStep::Done:
		if (bM_WaitingReceipt || not CheckContinuityPack(Start))
		{
			return false;
		}
		Log(TEXT("continuity_summary"), FString::Printf(TEXT("request=%u marker=%llu pack=%llu pre=%d min=%d post=%d first=%llu row=%llu last=%llu frames=%u max_gap_us=%llu violations=0 resets=0 done_sent_us=%llu wall_us=%llu"),
			M_Request, Case.MarkerKey, Case.PackKey, Case.Cohort.Num(), Case.Minimum, Case.LastShown,
			Case.FirstFrame, Case.RowFrame, Case.LastFrame, Case.Frames, Case.MaxGapUs, Case.DoneUs, WallUs()));
		return true;
	case EContinuityStep::Qualify:
		return false;
	}
	return false;
}
#endif
