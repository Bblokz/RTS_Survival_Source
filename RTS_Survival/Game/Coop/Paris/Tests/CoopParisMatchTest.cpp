// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisMatchTest.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Environment/Paris/ParisMetroStation.h"
#include "RTS_Survival/Game/Coop/Paris/Data/CoopParisData.h"
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisSovietUnits.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisDirector.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisHost.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisStatus.h"
#include "RTS_Survival/Game/Coop/Paris/Films/CoopParisFilms.h"
#include "RTS_Survival/Game/Coop/Paris/Metro/CoopParisMetroPlace.h"
#include "RTS_Survival/Game/Net/Resume/RTSResumeSession.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Music/DynamicMusic/RTSDynamicMusicSubsystem.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/Player/Camera/CameraPawn.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/WorldBuilder/Tests/WorldBuilderTestChecks.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogCoopParisTest, Log, All);

namespace CoopParisMatchTestPrivate
{
	static bool GetWantsPictures()
	{
		static const bool bWantsPictures = FParse::Param(FCommandLine::Get(), TEXT("RTSParisShots"));
		return bWantsPictures;
	}

	const TCHAR* const Argument = TEXT("RTSParisTest=");
	// The guest leaves first, so the host's exit does not cut its last checks short.
	constexpr double GuestExitDelay = 4.0;
	constexpr double HostExitDelay = 25.0;
	constexpr float NestCircleCm = 2000.f;
	constexpr float GrownShare = 0.2f;
	constexpr int32 UnitsPerColumn = 5;

	FString GetCase()
	{
		FString Value;
		FParse::Value(FCommandLine::Get(), Argument, Value);
		return Value;
	}

	/** Squads of the rescued kind; the host also gets one from this test, which goes to the door. */
	int32 CountBurrowers(const UWorld& World, const int32 Player)
	{
		int32 Count = 0;
		for (TActorIterator<ASquadController> It(&World, UCoopParisData::Load()->BurrowerSquad.LoadSynchronous()); It; ++It)
		{
			Count += FRTSPlayers::GetOwningPlayerOfActor(*It) == Player ? 1 : 0;
		}
		return Count;
	}

	/** Seconds after which a step has failed; the films run in full, so most steps get their length on top. */
	double GetTimeLimit(const ECoopParisTestStep Step)
	{
		constexpr double Long = 420.0;
		constexpr double Normal = 150.0;
		constexpr double WholeMatch = 4500.0;
		// The units first have to drive there and find it.
		constexpr double NestFight = 900.0;
		constexpr double NestTimes = 1300.0;
		if (Step == ECoopParisTestStep::PlayLong)
		{
			return WholeMatch;
		}
		if (Step == ECoopParisTestStep::TimeNest || Step == ECoopParisTestStep::WalkShaft)
		{
			return NestTimes;
		}
		if (Step == ECoopParisTestStep::ShootNest || Step == ECoopParisTestStep::ShootArteries || Step == ECoopParisTestStep::AttackMove
			|| Step == ECoopParisTestStep::Swallow || Step == ECoopParisTestStep::FreeCrown)
		{
			return NestFight;
		}
		return Step == ECoopParisTestStep::Arrive || Step == ECoopParisTestStep::GuestReturns ? Long : Normal;
	}

	ANomadicVehicle* FindHeadquarters(const UWorld& World, const int32 Player)
	{
		for (TActorIterator<ANomadicVehicle> It(&World); It; ++It)
		{
			if (FRTSPlayers::GetOwningPlayerOfActor(*It) == Player)
			{
				return *It;
			}
		}
		return nullptr;
	}
}

bool UCoopParisMatchTest::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() && not CoopParisMatchTestPrivate::GetCase().IsEmpty();
}

TStatId UCoopParisMatchTest::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UCoopParisMatchTest, STATGROUP_Tickables);
}

bool UCoopParisMatchTest::GetIsHost() const
{
	return GetWorld()->GetNetMode() != NM_Client;
}

bool UCoopParisMatchTest::GetHasReturned() const
{
	const FRTSMatchStart* const Match = FRTSMatchStart::Find(GetWorld());
	return Match && Match->Resume.IsValid() && Match->Resume->Host.Generation > 1;
}

const FCoopParisSnapshot& UCoopParisMatchTest::GetSnapshot() const
{
	return M_Director->GetStatus()->GetSnapshot();
}

void UCoopParisMatchTest::Check(const bool bCondition, const TCHAR* const Name, const FString& Details)
{
	M_FailedChecks += bCondition ? 0 : 1;
	UE_LOG(LogCoopParisTest, Display, TEXT("RTS_PARIS_TEST check %s %s %s | %s"), GetIsHost() ? TEXT("host") : TEXT("guest"),
	       bCondition ? TEXT("ok") : TEXT("FAILED"), Name, *Details);
}

void UCoopParisMatchTest::StepShaft(const ECoopParisTestStep Step, const double Now)
{
	M_ShaftTest.Watch(*GetWorld(), *M_Director, Now);
	const bool bIsShaftCase = GetIsHost() && CoopParisMatchTestPrivate::GetCase() == TEXT("Shaft");
	if (not bIsShaftCase)
	{
		return;
	}
	if (Step == ECoopParisTestStep::FirstNest || Step == ECoopParisTestStep::WalkShaft)
	{
		M_ShaftTest.StepBurst(*GetWorld(), *M_Director);
	}
	if (Step != ECoopParisTestStep::WalkShaft || M_Director->GetFilms()->GetHoldsScreens())
	{
		return;
	}
	M_ShaftTest.StepOrders(*GetWorld(), *M_Director, Now);
	if (M_ShaftTest.GetIsDone())
	{
		// The dead nest tells both games that the case is over.
		GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>()->KillGrowth(CoopParis::NestId(GetSnapshot().Nests[0].Crown));
	}
}

void UCoopParisMatchTest::Finish(const FString& Reason)
{
	using namespace CoopParisMatchTestPrivate;
	constexpr double LongestStaySeconds = 3.0;
	Check(M_ShaftTest.GetLongestStaySeconds() < LongestStaySeconds, TEXT("nobody_stays_in_a_shaft"),
	      FString::Printf(TEXT("longest=%.1f s"), M_ShaftTest.GetLongestStaySeconds()));
	if (GetIsHost() && GetCase() == TEXT("Long"))
	{
		Check(M_GroundWatch.GetSoldiersSeen() > 0 && M_GroundWatch.GetCount() == 0, TEXT("every_soldier_stands_on_ground_with_a_way"),
		      FString::Printf(TEXT("seen=%d off=%d"), M_GroundWatch.GetSoldiersSeen(), M_GroundWatch.GetCount()));
	}
	if (not GetIsHost() && GetCase() == TEXT("Held"))
	{
		Check(M_JumpWatch.GetJumps() > 0 && M_JumpWatch.GetSlideFrames() == 0, TEXT("a_placed_soldier_jumps_and_does_not_slide"),
		      FString::Printf(TEXT("jumps=%d slide_frames=%d"), M_JumpWatch.GetJumps(), M_JumpWatch.GetSlideFrames()));
	}
	UE_LOG(LogCoopParisTest, Display, TEXT("RTS_PARIS_TEST RESULT %s side=%s case=%s failed=%d %s"),
	       M_FailedChecks == 0 ? TEXT("PASS") : TEXT("FAIL"), GetIsHost() ? TEXT("host") : TEXT("guest"), *GetCase(),
	       M_FailedChecks, *Reason);
	GLog->Flush();
	// The last film and the result panel belong in the pictures.
	constexpr double PicturesDelay = 45.0;
	M_ExitSeconds = FPlatformTime::Seconds() + (GetIsHost() ? HostExitDelay : GuestExitDelay)
		+ (GetWantsPictures() ? PicturesDelay : 0.0);
}

void UCoopParisMatchTest::ChooseSteps()
{
	using EStep = ECoopParisTestStep;
	const FString Case = CoopParisMatchTestPrivate::GetCase();
	M_Steps = {EStep::Arrive};
	if (Case == TEXT("Loss"))
	{
		M_Steps.Add(EStep::Lose);
	}
	else if (Case == TEXT("Quit"))
	{
		M_Steps.Add(EStep::HostQuits);
	}
	else if (Case == TEXT("Long"))
	{
		M_Steps.Add(EStep::PlayLong);
	}
	else if (Case == TEXT("Nest"))
	{
		M_Steps.Append({EStep::TakeCrowns, EStep::FirstNest, EStep::ShootNest});
	}
	else if (Case == TEXT("NestTimes"))
	{
		M_Steps.Append({EStep::TakeCrowns, EStep::FirstNest, EStep::TimeNest});
	}
	else if (Case == TEXT("Shaft"))
	{
		M_Steps.Append({EStep::TakeCrowns, EStep::FirstNest, EStep::WalkShaft});
	}
	else if (Case == TEXT("Held"))
	{
		// Only the host sees how the units fare; the guest waits for the end, which the host brings about.
		M_Steps.Append(GetIsHost() ? TArray<EStep>({EStep::AttackMove, EStep::Lose}) : TArray<EStep>({EStep::PlayLong}));
	}
	else if (Case == TEXT("Artery"))
	{
		// The finale with every nest alive: units cut the arteries and kill the mother nest.
		M_Steps.Append({EStep::TakeCrowns, EStep::FirstNest, EStep::Break, EStep::ShootArteries, EStep::PlayLong});
		M_Bots.SpareNests();
	}
	else if (Case == TEXT("Swallow"))
	{
		// The units leave the first nest alone until it has taken a crown, then they must win it back.
		M_Steps.Append({EStep::TakeCrowns, EStep::FirstNest, EStep::Swallow, EStep::FreeCrown});
		M_Bots.SpareNests();
	}
	else if (Case == TEXT("Return"))
	{
		M_Steps.Append({EStep::TakeCrowns, EStep::FirstNest, EStep::Growth, EStep::GuestLeaves, EStep::GuestReturns});
	}
	else
	{
		M_Steps.Append({EStep::TakeCrowns, EStep::FirstNest, EStep::Growth, EStep::Metro, EStep::Break, EStep::MotherNest, EStep::Win});
	}
	if (not GetIsHost() && GetHasReturned())
	{
		M_Steps = {EStep::GuestReturns};
	}
}

void UCoopParisMatchTest::TakePicture(const double Now)
{
	// The view changes on one turn and is photographed on the next, so that the picture has settled.
	constexpr double TurnSeconds = 2.5;
	if (not CoopParisMatchTestPrivate::GetWantsPictures() || Now < M_NextPictureSeconds)
	{
		return;
	}
	M_NextPictureSeconds = Now + TurnSeconds;
	bM_IsPictureTurn = not bM_IsPictureTurn;
	if (not bM_IsPictureTurn)
	{
		ChangeView();
		return;
	}
	const TCHAR* const Side = GetIsHost() ? TEXT("host") : TEXT("guest");
	const FString Name = FString::Printf(TEXT("%s_%03d_step%d_%s.png"), Side, M_Pictures++, M_Step,
	                                     bM_ShowsMap ? TEXT("map") : TEXT("field"));
	constexpr bool bShowUI = true;
	constexpr bool bAddSuffix = false;
	FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Paris/mission/shots") / Name, bShowUI, bAddSuffix);
}

void UCoopParisMatchTest::ChangeView()
{
	const ACPPController* const Controller = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	UMainGameUI* const Screen = IsValid(Controller) ? Controller->GetMainMenuUI() : nullptr;
	if (not IsValid(Screen))
	{
		return;
	}
	// A film hides the open map and brings it back at its end; the main screen stays hidden then, so close it here.
	if (bM_ShowsMap || not Screen->IsVisible())
	{
		bM_ShowsMap = false;
		Screen->CloseFullMapView();
		LookAtStep();
		return;
	}
	bM_ShowsMap = true;
	Screen->OpenFullMapView();
}

void UCoopParisMatchTest::LookAtStep()
{
	ACPPController* const Controller = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	if (not M_Steps.IsValidIndex(M_Step) || not IsValid(M_Director) || not IsValid(Controller))
	{
		return;
	}
	const FCoopParisMap& Map = M_Director->GetMap();
	switch (M_Steps[M_Step])
	{
	case ECoopParisTestStep::TakeCrowns:
		Controller->FocusCameraOnActor(Map.GetCrown(GetIsHost() ? ECoopParisCrown::Invalides : ECoopParisCrown::Arc));
		break;
	case ECoopParisTestStep::Growth:
		Controller->FocusCameraOnLocation(Map.GetNest(GetSnapshot().Nests[0].Crown));
		break;
	case ECoopParisTestStep::Metro:
		Controller->FocusCameraOnLocation(Map.Metro);
		break;
	case ECoopParisTestStep::MotherNest:
	case ECoopParisTestStep::Win:
		Controller->FocusCameraOnLocation(Map.Heart);
		break;
	default:
		break;
	}
}

bool UCoopParisMatchTest::GetHasGuestSeen(const ECoopParisTestStep Step, const double Now)
{
	if (Step != ECoopParisTestStep::Arrive || not GetIsHost())
	{
		return true;
	}
	// Otherwise the next step changes the match in the same frame, before the guest could check what arrived.
	constexpr double PauseSeconds = 4.0;
	M_ArrivedSeconds = M_ArrivedSeconds > 0.0 ? M_ArrivedSeconds : Now;
	return Now - M_ArrivedSeconds >= PauseSeconds;
}

void UCoopParisMatchTest::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	const double Now = FPlatformTime::Seconds();
	TakePicture(Now);
	if (M_ExitSeconds > 0.0)
	{
		if (Now > M_ExitSeconds)
		{
			FPlatformMisc::RequestExit(false);
		}
		return;
	}
	const FRTSMatchStart* const Match = FRTSMatchStart::Find(GetWorld());
	M_Director = GetWorld()->GetSubsystem<UCoopParisDirector>();
	if (not Match || not Match->bReleased || not IsValid(M_Director) || not M_Director->GetStatus())
	{
		return;
	}
	if (M_Step == INDEX_NONE)
	{
		ChooseSteps();
		M_Step = 0;
		M_StepSeconds = Now;
		Act(M_Steps[0]);
	}
	const ECoopParisTestStep Step = M_Steps[M_Step];
	const bool bUnitsPlay = Step == ECoopParisTestStep::PlayLong || Step == ECoopParisTestStep::ShootNest
		|| Step == ECoopParisTestStep::ShootArteries || Step == ECoopParisTestStep::Swallow || Step == ECoopParisTestStep::FreeCrown;
	if (bUnitsPlay && GetIsHost() && not M_Director->GetFilms()->GetHoldsScreens())
	{
		M_Bots.Step(*GetWorld(), *M_Director, DeltaTime);
		const FCoopParisMap& Map = M_Director->GetMap();
		M_GroundWatch.Step(*GetWorld(), CoopParisSovietUnits::GetGate(Map.SovietBase, Map.GetCrownLocation(ECoopParisCrown::Tower)), Now);
	}
	if (Step == ECoopParisTestStep::PlayLong && GetIsHost() && not M_Director->GetFilms()->GetHoldsScreens())
	{
		HelpToTheEnd(Now);
	}
	if (Step == ECoopParisTestStep::TimeNest && GetIsHost() && not M_Director->GetFilms()->GetHoldsScreens())
	{
		M_NestTimes.Step(*GetWorld(), *M_Director, Now);
	}
	if (Step == ECoopParisTestStep::AttackMove && not M_Director->GetFilms()->GetHoldsScreens())
	{
		M_StuckTest.Step(*GetWorld(), *M_Director, Now);
	}
	const bool bWatchesJumps = not GetIsHost() && CoopParisMatchTestPrivate::GetCase() == TEXT("Held");
	if (bWatchesJumps)
	{
		M_JumpWatch.Step(*GetWorld(), M_Director->GetMap().GetCrownLocation(ECoopParisCrown::Invalides));
	}
	StepShaft(Step, Now);
	if (Step == ECoopParisTestStep::Metro)
	{
		StepCameraCheck(Now);
	}
	if (Step == ECoopParisTestStep::Break)
	{
		M_ArteriesSeen |= GetSnapshot().LivingArteries;
	}
	const bool bIsDone = M_Director->GetStatus()->GetIsFromHost() && GetIsDone(Step) && GetHasGuestSeen(Step, Now);
	if (not bIsDone && Now - M_StepSeconds < CoopParisMatchTestPrivate::GetTimeLimit(Step))
	{
		return;
	}
	const FCoopParisSnapshot& Snapshot = GetSnapshot();
	Check(bIsDone, TEXT("step"), FString::Printf(TEXT("%d after %.0f s phase=%d hold=%.3f result=%d players=%d soviets=%d overgrown=%d metro=%d"),
	                                            static_cast<int32>(Step),
	                                            Now - M_StepSeconds, static_cast<int32>(Snapshot.Phase), Snapshot.Hold,
	                                            static_cast<int32>(Snapshot.Result), Snapshot.PlayerFlags, Snapshot.SovietFlags,
	                                            Snapshot.Swallowed, static_cast<int32>(Snapshot.Metro)));
	if (not bIsDone)
	{
		Finish(TEXT("step ran out of time"));
		return;
	}
	Verify(Step);
	if (++M_Step >= M_Steps.Num())
	{
		Finish(TEXT("complete"));
		return;
	}
	M_StepSeconds = Now;
	Act(M_Steps[M_Step]);
}

void UCoopParisMatchTest::Act(const ECoopParisTestStep Step)
{
	FCoopParisHost* const Host = M_Director->GetHost();
	if (Step == ECoopParisTestStep::GuestLeaves && not GetIsHost())
	{
		Leave();
		return;
	}
	if (not Host)
	{
		return;
	}
	constexpr double ToFirstNest = 210.0;
	constexpr double Everything = 100000.0;
	switch (Step)
	{
	case ECoopParisTestStep::TakeCrowns:
		M_Director->GetMap().GetCrown(ECoopParisCrown::Invalides)->ForceCaptureByPlayer(1);
		M_Director->GetMap().GetCrown(ECoopParisCrown::Arc)->ForceCaptureByPlayer(2);
		break;
	case ECoopParisTestStep::FirstNest:
		Host->DrainHold(ToFirstNest);
		break;
	case ECoopParisTestStep::Metro:
		KillMetroGuards();
		SendSquadToMetro();
		break;
	case ECoopParisTestStep::Break:
		Host->DrainHold(Everything);
		break;
	case ECoopParisTestStep::MotherNest:
		KillArteries();
		break;
	case ECoopParisTestStep::Win:
		GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>()->KillGrowth(CoopParis::HeartId());
		break;
	case ECoopParisTestStep::Lose:
		DestroyGuestHeadquarters();
		break;
	case ECoopParisTestStep::TimeNest:
	case ECoopParisTestStep::WalkShaft:
		// Without a crown the hold stands still, so no second nest and no finale come in between.
		M_Director->GetMap().GetCrown(ECoopParisCrown::Invalides)->ForceCaptureByPlayer(FRTSMatchSlots::Soviet);
		M_Director->GetMap().GetCrown(ECoopParisCrown::Arc)->ForceCaptureByPlayer(FRTSMatchSlots::Soviet);
		break;
	case ECoopParisTestStep::FreeCrown:
		M_Bots.HuntNests();
		break;
	case ECoopParisTestStep::HostQuits:
		M_Director->LeaveMatch();
		break;
	default:
		break;
	}
}

bool UCoopParisMatchTest::GetIsDone(const ECoopParisTestStep Step) const
{
	using namespace CoopParisMatchTestPrivate;
	const FCoopParisSnapshot& Snapshot = GetSnapshot();
	const UPurpleDeathGrowthSubsystem* const Growth = GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	const FVector& Nest = M_Director->GetMap().GetNest(Snapshot.Nests[0].Crown);
	const bool bHasGrown = Growth->GetCoveredFraction(Nest, NestCircleCm) > GrownShare;
	switch (Step)
	{
	case ECoopParisTestStep::Arrive:
		return Snapshot.Phase == ECoopParisPhase::Crowns
			&& CoopParisMatchTestPrivate::FindHeadquarters(*GetWorld(), FRTSMatchSlots::Host)
			&& CoopParisMatchTestPrivate::FindHeadquarters(*GetWorld(), FRTSMatchSlots::Guest);
	case ECoopParisTestStep::TakeCrowns:
		return FMath::CountBits(Snapshot.PlayerFlags) >= 2 && Snapshot.Loss > 0.f;
	case ECoopParisTestStep::FirstNest:
		return Snapshot.Nests[0].Phase == ECoopParisNestPhase::Alive;
	case ECoopParisTestStep::Growth:
		return bHasGrown;
	case ECoopParisTestStep::Metro:
		return Snapshot.Metro == ECoopParisMetroState::Freed
			&& CoopParisMatchTestPrivate::CountBurrowers(*GetWorld(), FRTSMatchSlots::Host) >= 2
			&& CoopParisMatchTestPrivate::CountBurrowers(*GetWorld(), FRTSMatchSlots::Guest) >= 1;
	case ECoopParisTestStep::GuestLeaves:
		return GetIsHost();
	case ECoopParisTestStep::GuestReturns:
		{
			const FRTSMatchStart* const Match = FRTSMatchStart::Find(GetWorld());
			return GetHasReturned() && Match->Resume->Host.Phase == ERTSReturnPhase::Running && bHasGrown;
		}
	case ECoopParisTestStep::ShootNest:
	case ECoopParisTestStep::TimeNest:
	case ECoopParisTestStep::WalkShaft:
		return Snapshot.Nests[0].Phase == ECoopParisNestPhase::Dead;
	case ECoopParisTestStep::AttackMove:
		return M_StuckTest.GetIsDone();
	case ECoopParisTestStep::Swallow:
		return Snapshot.Swallowed != 0;
	case ECoopParisTestStep::FreeCrown:
		return Snapshot.Swallowed == 0 && Snapshot.Nests[0].Phase == ECoopParisNestPhase::Dead;
	case ECoopParisTestStep::Break:
		return Snapshot.Phase == ECoopParisPhase::MotherNest;
	case ECoopParisTestStep::ShootArteries:
	case ECoopParisTestStep::MotherNest:
		return Snapshot.bIsHeartExposed;
	case ECoopParisTestStep::Win:
	case ECoopParisTestStep::Lose:
	case ECoopParisTestStep::HostQuits:
	case ECoopParisTestStep::PlayLong:
		return Snapshot.Result != ECoopParisResult::Running;
	default:
		return false;
	}
}

void UCoopParisMatchTest::Verify(const ECoopParisTestStep Step)
{
	const FCoopParisSnapshot& Snapshot = GetSnapshot();
	switch (Step)
	{
	case ECoopParisTestStep::Arrive:
		VerifyArrival();
		break;
	case ECoopParisTestStep::TakeCrowns:
		VerifyCrowns();
		break;
	case ECoopParisTestStep::Growth:
	case ECoopParisTestStep::GuestReturns:
		VerifyGrowth();
		break;
	case ECoopParisTestStep::Metro:
		VerifyMetro();
		break;
	case ECoopParisTestStep::Break:
		Check(Snapshot.bIsHeartOpen, TEXT("heart_is_open"));
		// Soldiers nearby can shoot one dead before this step ends.
		Check(M_ArteriesSeen == CoopParis::AllCrowns, TEXT("three_arteries"),
		      FString::Printf(TEXT("seen=%d alive=%d"), M_ArteriesSeen, Snapshot.LivingArteries));
		break;
	case ECoopParisTestStep::TimeNest:
		Check(not GetIsHost() || M_NestTimes.GetHasPassed(), TEXT("every_unit_beat_the_nest"));
		break;
	case ECoopParisTestStep::WalkShaft:
		Check(not GetIsHost() || M_ShaftTest.GetHasPassed(), TEXT("units_get_past_the_shaft"));
		break;
	case ECoopParisTestStep::AttackMove:
		Check(M_StuckTest.GetHasPassed(), TEXT("attack_move_never_gets_stuck"));
		break;
	case ECoopParisTestStep::Win:
		Check(Snapshot.Result == ECoopParisResult::Victory, TEXT("victory"));
		break;
	case ECoopParisTestStep::Lose:
		Check(Snapshot.Result == ECoopParisResult::Defeat && Snapshot.LostHeadquarters == 2, TEXT("defeat_of_the_guest"));
		break;
	case ECoopParisTestStep::HostQuits:
		Check(Snapshot.Result == ECoopParisResult::HostLeft, TEXT("host_left"));
		if (not GetIsHost())
		{
			// The way of the result panel's button; the log then shows the main menu.
			M_Director->LeaveMatch();
		}
		break;
	default:
		break;
	}
}

void UCoopParisMatchTest::VerifyArrival()
{
	using namespace CoopParisMatchTestPrivate;
	for (const int32 Player : {1, 2})
	{
		const ANomadicVehicle* const Base = FindHeadquarters(*GetWorld(), Player);
		constexpr double NearCm = 4000.0;
		const FVector Start = M_Director->GetMap().Starts[Player - 1].GetLocation();
		const double Distance = IsValid(Base) ? FVector::Dist2D(Base->GetActorLocation(), Start) : -1.0;
		Check(Distance >= 0.0 && Distance < NearCm, TEXT("headquarters_at_its_start"),
		      FString::Printf(TEXT("player %d, %.0f cm"), Player, Distance));
		const int32 Units = WorldBuilderTestChecks::CountActorsOfPlayer(*GetWorld(), Player);
		Check(Units >= UnitsPerColumn, TEXT("column_arrived"), FString::Printf(TEXT("player %d has %d"), Player, Units));
	}
	Check(GetSnapshot().SovietFlags == CoopParis::AllCrowns, TEXT("soviets_hold_the_crowns"),
	      FString::FromInt(GetSnapshot().SovietFlags));
	const int32 Soviets = WorldBuilderTestChecks::CountActorsOfPlayer(*GetWorld(), FRTSMatchSlots::Soviet);
	Check(Soviets > 0, TEXT("soviets_are_there"), FString::FromInt(Soviets));
	const URTSDynamicMusicSubsystem* const Music = URTSDynamicMusicSubsystem::Get(this);
	Check(IsValid(Music) && Music->GetIsEnabled(), TEXT("battle_music_runs"));
}

void UCoopParisMatchTest::VerifyCrowns()
{
	const FCoopParisMap& Map = M_Director->GetMap();
	const uint8 Invalides = Map.GetCrown(ECoopParisCrown::Invalides)->GetOwningPlayer();
	const uint8 Arc = Map.GetCrown(ECoopParisCrown::Arc)->GetOwningPlayer();
	Check(Invalides == 1 && Arc == 2, TEXT("flags_on_this_screen"), FString::Printf(TEXT("invalides=%d arc=%d"), Invalides, Arc));
}

void UCoopParisMatchTest::VerifyGrowth()
{
	const UPurpleDeathGrowthSubsystem* const Growth = GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	const FCoopParisSnapshot& Snapshot = GetSnapshot();
	const FVector& Nest = M_Director->GetMap().GetNest(Snapshot.Nests[0].Crown);
	constexpr float WideCm = 5000.f;
	Check(Snapshot.Nests[0].Phase == ECoopParisNestPhase::Alive, TEXT("nest_lives"));
	UE_LOG(LogCoopParisTest, Display, TEXT("RTS_PARIS_TEST growth side=%s share=%.3f wide=%.3f"),
	       GetIsHost() ? TEXT("host") : TEXT("guest"),
	       Growth->GetCoveredFraction(Nest, CoopParisMatchTestPrivate::NestCircleCm), Growth->GetCoveredFraction(Nest, WideCm));
}

void UCoopParisMatchTest::VerifyMetro()
{
	const AParisMetroStation* const Station = Cast<AParisMetroStation>(M_Director->GetMap().MetroActor.Get());
	Check(IsValid(Station) && Station->GetIsOpened(), TEXT("station_is_open"));
	VerifyCamera();
}

void UCoopParisMatchTest::StepCameraCheck(const double Now)
{
	// Time for the match to pull the camera back before the look at it.
	constexpr double PullBackSeconds = 0.5;
	const ACPPController* const Controller = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	APawn* const Camera = IsValid(Controller) ? Controller->GetCameraPawn() : nullptr;
	if (M_CameraY.IsSet() || not IsValid(Camera))
	{
		return;
	}
	if (M_Director->GetFilms()->GetHoldsScreens())
	{
		// A film puts the camera back where it found it, which would hide a missing limit.
		M_CameraPushedAt = 0.0;
		return;
	}
	if (M_CameraPushedAt <= 0.0)
	{
		M_CameraPushedAt = Now;
		const double Outside = 2.0 * UCoopParisData::Load()->Camera.LimitYCm;
		Camera->SetActorLocation(FVector(0.0, Outside, Camera->GetActorLocation().Z));
		return;
	}
	if (Now - M_CameraPushedAt > PullBackSeconds)
	{
		M_CameraY = Camera->GetActorLocation().Y;
	}
}

void UCoopParisMatchTest::VerifyCamera()
{
	const double Limit = UCoopParisData::Load()->Camera.LimitYCm;
	// It stops at the edge; a mouse at the border of the window may scroll it on from there.
	constexpr double ScrollCm = 3000.0;
	const double Place = M_CameraY.Get(0.0);
	Check(Place <= Limit + 1.0 && Place > Limit - ScrollCm, TEXT("camera_stops_at_the_limit"),
	      FString::Printf(TEXT("looked=%d y=%.0f limit=%.0f"), M_CameraY.IsSet(), Place, Limit));
}

void UCoopParisMatchTest::KillMetroGuards() const
{
	const double Reach = 2.0 * UCoopParisData::Load()->Metro.HoldRadiusCm;
	TArray<ASquadController*> Guards;
	for (TActorIterator<ASquadController> It(GetWorld()); It; ++It)
	{
		if (FRTSPlayers::GetOwningPlayerOfActor(*It) == FRTSMatchSlots::Soviet
			&& FVector::Dist2D(It->GetActorLocation(), M_Director->GetMap().Metro) < Reach)
		{
			Guards.Add(*It);
		}
	}
	for (ASquadController* const Guard : Guards)
	{
		WorldBuilderTestChecks::DestroyUnit(*Guard);
	}
}

void UCoopParisMatchTest::SendSquadToMetro() const
{
	UClass* const SquadClass = UCoopParisData::Load()->BurrowerSquad.LoadSynchronous();
	if (SquadClass)
	{
		CoopParisMetroPlace::Spawn(*GetWorld(), *SquadClass, M_Director->GetMap().Metro, FRotator::ZeroRotator,
		                           FRTSMatchSlots::Host, {});
	}
}

void UCoopParisMatchTest::KillArteries() const
{
	UPurpleDeathGrowthSubsystem* const Growth = GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		Growth->KillGrowth(CoopParis::ArteryId(CoopParis::CrownAt(Index)));
	}
}

void UCoopParisMatchTest::HelpToTheEnd(const double Now)
{
	static const bool bShowsEnd = FParse::Param(FCommandLine::Get(), TEXT("RTSParisShowsEnd"));
	const FCoopParisSnapshot& Snapshot = GetSnapshot();
	if (not bShowsEnd || Snapshot.Result != ECoopParisResult::Running)
	{
		return;
	}
	const double Seconds = Now - M_StepSeconds;
	if (Snapshot.Phase == ECoopParisPhase::Crowns)
	{
		HelpAgainstHold(Seconds);
	}
	if (not bM_HasHelpedHeart && M_Help.GetHelpsAgainstHeart(Seconds) && Snapshot.Phase == ECoopParisPhase::MotherNest)
	{
		bM_HasHelpedHeart = true;
		UE_LOG(LogCoopParisTest, Display, TEXT("RTS_PARIS_TEST HELPED heart=%d arteries=%d after=%.0f"), Snapshot.HeartPercent, Snapshot.LivingArteries, Seconds);
		KillArteries();
		GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>()->KillGrowth(CoopParis::HeartId());
	}
}

void UCoopParisMatchTest::HelpAgainstHold(const double Seconds)
{
	const float Ceiling = M_Help.GetHoldCeiling(Seconds);
	const float Hold = GetSnapshot().Hold;
	const bool bIsNewStep = Ceiling < M_LastCeiling;
	M_LastCeiling = Ceiling;
	if (not bIsNewStep || Hold <= Ceiling)
	{
		return;
	}
	// A point more than needed, so that rounding never leaves the nest asleep.
	constexpr double Spare = 1.0;
	UE_LOG(LogCoopParisTest, Display, TEXT("RTS_PARIS_TEST HELPED hold=%.3f to=%.2f after=%.0f"), Hold, Ceiling, Seconds);
	FCoopParisHost* const Host = M_Director->GetHost();
	Host->DrainHold((Hold - Ceiling) * Host->GetRules().GetTuning().Hold + Spare);
}

void UCoopParisMatchTest::DestroyGuestHeadquarters() const
{
	constexpr int32 GuestPlayer = 2;
	if (ANomadicVehicle* const Base = CoopParisMatchTestPrivate::FindHeadquarters(*GetWorld(), GuestPlayer))
	{
		WorldBuilderTestChecks::DestroyUnit(*Base);
	}
}

void UCoopParisMatchTest::Leave() const
{
	FRTSMatchStart* const Match = FRTSMatchStart::Find(GetWorld());
	if (Match && Match->Resume.IsValid())
	{
		Match->Resume->Lost(*Match, Match->Resume->Host.Generation);
	}
}

#else

bool UCoopParisMatchTest::ShouldCreateSubsystem(UObject* Outer) const { return false; }
void UCoopParisMatchTest::Tick(float DeltaTime) {}
TStatId UCoopParisMatchTest::GetStatId() const { return TStatId(); }

#endif
