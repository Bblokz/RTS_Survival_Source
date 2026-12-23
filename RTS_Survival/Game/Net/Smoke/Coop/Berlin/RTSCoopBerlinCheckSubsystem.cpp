#include "RTSCoopBerlinCheckSubsystem.h"
#include "BerlinRun.h"

#if RTS_WITH_MAP_TESTS
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Camera/CameraActor.h"
#include "GameFramework/PlayerController.h"
#include "RTS_Survival/Game/Coop/Players/Films/CoopFilmPresenter.h"
#include "RTS_Survival/Game/Net/Players/RTSOwnerSession.h"
#include "RTS_Survival/Game/Net/Resume/RTSResumeSession.h"
#include "RTS_Survival/Game/Net/Smoke/PlayCheck/RTSGuestViewPlayCheck.h"

const FCoopRow* FBerlinFrame::Row(const ECoopRow Kind, const uint32 Id) const
{
	return Reader.Rows().Find((uint64(Kind) << 32) | Id);
}

bool FBerlinFrame::Active(const EBerlinStage Stage) const
{
	const auto* Entry = Row(ECoopRow::Stage, uint32(Stage));
	return Entry && Entry->Fields[FCoopRow::State] == uint32(ECoopStageState::Active);
}

uint32 FBerlinFrame::Progress(const EBerlinStage Stage) const
{
	const auto* Entry = Row(ECoopRow::Stage, uint32(Stage));
	return Entry ? Entry->Fields[FCoopRow::Progress] : 0;
}

void FBerlinRun::Check(const FString& Name, const bool bPass, const FString& Detail)
{
	if (bFailed || (bPass && Passed.Contains(Name)))
	{
		return;
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE BERLIN check=%s side=%s run=%s case=%s %s result=%s"),
		*Name, *Side, *Run, *Scenario, *Detail, bPass ? TEXT("PASS") : TEXT("FAIL"));
	if (not bPass)
	{
		bFailed = true;
		End(false);
		return;
	}
	Passed.Add(Name);
}

void FBerlinRun::End(const bool bSuccess)
{
	constexpr double HostGrace = 4;
	constexpr double GuestGrace = 2;
	ExitAt = FPlatformTime::Seconds() + (bHost ? HostGrace : GuestGrace);
	if (bSuccess)
	{
		const int32 Ensures = FDebug::GetNumEnsureFailures() - EnsuresBefore;
		Check(TEXT("complete"), Ensures == 0, FString::Printf(TEXT("ensures=%d before=%d"), Ensures, EnsuresBefore));
	}
}

void FBerlinRun::Begin(const FBerlinFrame& Frame)
{
	FParse::Value(FCommandLine::Get(), TEXT("BerlinCase="), Scenario);
	FParse::Value(FCommandLine::Get(), TEXT("NetSmokeRunId="), Run);
	bHost = Frame.Context.Start.bHost;
	Side = bHost ? TEXT("host") : TEXT("guest");
	Waiting = FPlatformTime::Seconds();
	EnsuresBefore = FDebug::GetNumEnsureFailures();
	Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Multiplayer/berlin/play"), Run);
	Feedback = FRTSOrderFeedback::Notice.AddSP(AsShared(), &FBerlinRun::Receipt);
	Plan();
	if (Returned(Frame))
	{
		Resume();
		return;
	}
	FGuid Identity;
	Check(TEXT("released"), FGuid::ParseExact(Run, EGuidFormats::Digits, Identity)
		&& Frame.Setup.Shared.Map == ERTSCoopMap::Berlin && Frame.Setup.Legal()
		&& bHost == FParse::Param(FCommandLine::Get(), TEXT("BerlinHost"))
		&& bHost == (Frame.World.GetNetMode() == NM_ListenServer)
		&& bHost == Frame.Context.Enemy.IsValid(), TEXT("hash=") + Frame.Setup.Hash());
}

void FBerlinRun::Plan()
{
	Steps = {TEXT("released"), TEXT("opening"), TEXT("vote1"), TEXT("vote2"), TEXT("skip"),
		TEXT("arrival"), TEXT("orders"), TEXT("hq1"), TEXT("hq2"), TEXT("build1"), TEXT("build2"),
		TEXT("harvest"), TEXT("patrol"), TEXT("quiet")};
	const bool bFull = Scenario == TEXT("Full");
	// Straight to the alarm and the railway trains, without the rewards and supply trucks that take Full ten minutes.
	const bool bTrains = Scenario == TEXT("Trains");
	if (bFull || Scenario == TEXT("Grants"))
	{
		Steps.Add(TEXT("grants"));
	}
	if (bFull || Scenario == TEXT("Supply"))
	{
		Steps.Add(TEXT("supply"));
	}
	if (bFull || bTrains || Scenario == TEXT("Alarm") || Scenario == TEXT("Win"))
	{
		Steps.Append({TEXT("alarm"), TEXT("reichstag"), TEXT("war"), TEXT("waves")});
	}
	if (Scenario == TEXT("Loss"))
	{
		Steps.Add(TEXT("loss"));
	}
	if (Scenario == TEXT("Relay") || bFull || bTrains)
	{
		Steps.Add(TEXT("relay"));
	}
	if (Scenario == TEXT("Win"))
	{
		Steps.Add(TEXT("win"));
	}
	if (Scenario == TEXT("Return"))
	{
		Steps.Add(TEXT("return"));
	}
}

bool FBerlinRun::Returned(const FBerlinFrame& Frame) const
{
	const auto& Session = Frame.Context.Start.Resume;
	return Session && Session->Host.Generation > 1;
}

double FBerlinRun::HoldWarSeconds()
{
	constexpr double SecondsPerMinute = 60.;
	double Minutes = 0.;
	FParse::Value(FCommandLine::Get(), TEXT("BerlinHoldWarMinutes="), Minutes);
	return Minutes * SecondsPerMinute;
}

void FBerlinRun::Resume()
{
	const int32 Last = Steps.IndexOfByKey(TEXT("return"));
	if (Last == INDEX_NONE)
	{
		Check(TEXT("unplanned_return"), false);
		return;
	}
	// The first process world already reported these steps; this one only has to prove the return.
	Passed.Append(Steps);
	Passed.Append({TEXT("submitted"), TEXT("own"), TEXT("foreign")});
	Passed.Remove(TEXT("return"));
	Index = Last;
	bSent = true;
}

void FBerlinRun::Return(const FBerlinFrame& Frame)
{
	auto& Start = Frame.Context.Start;
	if (not Start.Resume)
	{
		Check(TEXT("return"), false, TEXT("reason=session"));
		return;
	}
	if (not Returned(Frame))
	{
		if (not bHost && not bLeft)
		{
			bLeft = true;
			Start.Resume->Lost(Start, Start.Resume->Host.Generation);
		}
		return;
	}
	if (Start.Resume->Blocked() || not Start.Owner || Start.Owner->Local.Phase != EOwnerPhase::Interactive)
	{
		return;
	}
	Check(TEXT("return"), true, FString::Printf(TEXT("generation=%u"), Start.Resume->Host.Generation));
}

bool FBerlinRun::GuestViewRuns(const FBerlinFrame& Frame) const
{
	if (not bHost || Steps[Index] != TEXT("quiet"))
	{
		return false;
	}
	auto* const View = Frame.World.GetSubsystem<URTSGuestViewPlayCheck>();
	return View && not View->RunAndGetIsDone();
}

void FBerlinRun::Vote(const FBerlinFrame& Frame) const
{
	// Let each peer sample the retained vote before allowing the second hold.
	const auto& Film = Frame.Context.Players.Applied;
	const uint8 Expected = bHost ? 0 : BerlinCheck::Host;
	auto* Presenter = Frame.Context.Players.Presenter.Get();
	if (not Presenter || Film.Phase != ECoopFilmPhase::Playing || Film.Votes != Expected
		|| Steps[Index] != (bHost ? TEXT("vote1") : TEXT("vote2")))
	{
		return;
	}
	constexpr double HoldSeconds = 1.25;
	Presenter->DriveHold(HoldSeconds);
}

void FBerlinRun::Film(const FBerlinFrame& Frame)
{
	const auto& Film = Frame.Context.Players.Applied;
	const auto Now = Frame.Context.Players.Clock.Now;
	const auto* const Local = Frame.Context.Players.Presenter.Get();
	const bool bCamera = Local && Local->OnScreen();
	if (Film.Cue == FCoopFilmDirector::Reichstag && Film.Active(Now) && bCamera)
	{
		Check(TEXT("reichstag"), true, FString::Printf(TEXT("start=%lld"), Film.Start));
	}
	if (Film.Cue != FCoopFilmDirector::Opening)
	{
		if (Skip && Now >= Skip && not bCamera)
		{
			Check(TEXT("skip"), true, FString::Printf(TEXT("at=%lld"), Now));
		}
		return;
	}
	Vote(Frame);
	if (Film.Active(Now) && not Opened && bCamera)
	{
		Opened = Film.Instance;
		Check(TEXT("opening"), Film.Votes == 0, FString::Printf(TEXT("start=%lld at=%lld"), Film.Start, Now));
	}
	if (Film.Votes == BerlinCheck::Host)
	{
		Check(TEXT("vote1"), Opened == Film.Instance && not Film.Skip, FString::Printf(TEXT("at=%lld"), Now));
	}
	if (Film.Votes == BerlinCheck::Both)
	{
		Skip = uint32(Film.Skip);
		Check(TEXT("vote2"), Passed.Contains(TEXT("vote1")) && Film.Skip > Film.Start && Film.Skip < Film.End,
			FString::Printf(TEXT("skip=%u"), Skip));
	}
	if (Film.Votes == BerlinCheck::Guest)
	{
		Check(TEXT("vote_order"), false);
	}
}

void FBerlinRun::Observe(const FBerlinFrame& Frame)
{
	using namespace BerlinCheck;
	Film(Frame);
	const auto& Fields = Frame.Match.Fields;
	if (Fields[FCoopRow::HostHQ] == uint32(ECoopHome::Deployed)
		&& Fields[FCoopRow::GuestHQ] == uint32(ECoopHome::Deployed) && not Frame.Context.bArriving)
	{
		Check(TEXT("arrival"), true);
	}
	const uint32 Patrols = Frame.Progress(EBerlinStage::StayUndetected);
	if (Patrols && Frame.Active(EBerlinStage::StayUndetected))
	{
		Check(TEXT("patrol"), true, FString::Printf(TEXT("count=%u"), Patrols));
	}
	for (const auto& Cue : Frame.Context.Picture.Live)
	{
		if (Cue.Kind == ECoopRow::Cue && Cue.Fields[FCoopRow::Asset] == uint32(EBerlinCue::Siren))
		{
			Check(TEXT("siren"), true);
		}
	}
	// The guest view flies, fires and calls strikes near the bases, any of which may raise the alarm.
	if (Fields[FCoopRow::Alarm] && not URTSGuestViewPlayCheck::GetIsAsked())
	{
		Check(TEXT("alarm"), Fields[FCoopRow::Alarm] == uint32(ECoopDiscovery::Forecourt)
			&& Fields[FCoopRow::Phase] >= uint32(ECoopEnemyPhase::AlarmRaised),
			FString::Printf(TEXT("at=%u cause=%u location=%s"), Fields[FCoopRow::AlarmMs], Fields[FCoopRow::Alarm],
				Frame.Context.Enemy ? *Frame.Context.Enemy->Alarm().Fact.Location.ToString() : TEXT("unavailable")));
	}
	if (Fields[FCoopRow::Phase] == uint32(ECoopEnemyPhase::ActiveWar) && not URTSGuestViewPlayCheck::GetIsAsked())
	{
		Check(TEXT("war"), Passed.Contains(TEXT("alarm")));
	}
	if (Fields[FCoopRow::Result])
	{
		const bool bLoss = Scenario == TEXT("Loss");
		const auto Reason = ECoopResult(Fields[FCoopRow::Reason]);
		const bool bGuestOnly = Fields[FCoopRow::HostHQ] != uint32(ECoopHome::Destroyed)
			&& Fields[FCoopRow::GuestHQ] == uint32(ECoopHome::Destroyed);
		Check(bLoss ? TEXT("loss") : TEXT("win"), bLoss ? bGuestOnly && Reason == ECoopResult::HQDestroyed : (Scenario == TEXT("Win") && (Reason == ECoopResult::Rail || Reason == ECoopResult::Relay))
			|| (Steps.Contains(TEXT("relay")) && Reason == ECoopResult::Relay));
	}
}

bool FBerlinRun::Ready(const FString& Step) const
{
	if (Step == TEXT("orders"))
	{
		return Passed.Contains(TEXT("own")) && Passed.Contains(TEXT("foreign"));
	}
	if (Step == TEXT("arrival") && bHost)
	{
		return Passed.Contains(Step) && Passed.Contains(TEXT("force1")) && Passed.Contains(TEXT("force2"));
	}
	if (Step == TEXT("alarm"))
	{
		return Passed.Contains(Step) && Passed.Contains(TEXT("siren"));
	}
	if (Step == TEXT("war") && bHost)
	{
		return Passed.Contains(Step) && Passed.Contains(TEXT("handoff"));
	}
	if (Step == TEXT("grants") && bHost)
	{
		return Passed.Contains(Step) && Passed.Contains(TEXT("delivery"));
	}
	if (Step == TEXT("win"))
	{
		return Passed.Contains(Step) && Passed.Contains(TEXT("cleared")) && (not bHost || Passed.Contains(TEXT("kills")));
	}
	return Passed.Contains(Step) || (not bHost && (Step == TEXT("quiet") || Step == TEXT("harvest") || Step == TEXT("waves")));
}

void FBerlinRun::Tick(const FBerlinFrame& Frame)
{
	if (ExitAt || not Steps.IsValidIndex(Index))
	{
		return;
	}
	Observe(Frame);
	if (bHost && not Passed.Contains(TEXT("harvest")))
	{
		Opening(Frame, BerlinCheck::Host);
		Opening(Frame, BerlinCheck::Guest);
	}
	if (Passed.Contains(TEXT("arrival")) && not bSent)
	{
		Orders(Frame);
	}
	if (not bFailed)
	{
		Construction(Frame);
		Story(Frame);
	}
	if (not bFailed && Passed.Contains(TEXT("arrival")))
	{
		Variants(Frame);
	}
	if (not bFailed && Steps[Index] == TEXT("return"))
	{
		Return(Frame);
	}
	if (not bFailed && Ready(Steps[Index]) && not GuestViewRuns(Frame))
	{
		Synchronize(Frame);
	}
	constexpr double StepLimit = 600;
	constexpr double RailLimit = 2400;
	if (not Steps.IsValidIndex(Index))
	{
		return;
	}
	// Each cooldown starts only after the previous truck leaves the crane.
	constexpr double GuestViewLimit = 1200;
	const bool bGuestView = Steps[Index] == TEXT("quiet") && URTSGuestViewPlayCheck::GetIsAsked();
	const double ExtraWait = bGuestView ? GuestViewLimit : (Steps[Index] == TEXT("supply") ? SupplyGapSeconds : 0);
	const double WarWait = Steps[Index] == TEXT("relay") ? HoldWarSeconds() : 0;
	const double Limit = Steps[Index] == TEXT("win") ? RailLimit : StepLimit + ExtraWait + WarWait;
	if (FPlatformTime::Seconds() - Waiting > Limit)
	{
		Check(Steps[Index], false, TEXT("reason=timeout"));
	}
}
#endif

bool URTSCoopBerlinCheckSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	return Super::ShouldCreateSubsystem(Outer) && FParse::Param(FCommandLine::Get(), TEXT("CoopBerlinCheck"));
#else
	return false;
#endif
}

TStatId URTSCoopBerlinCheckSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URTSCoopBerlinCheckSubsystem, STATGROUP_Tickables);
}

void URTSCoopBerlinCheckSubsystem::Deinitialize()
{
#if RTS_WITH_MAP_TESTS
	if (M_Run)
	{
		FRTSOrderFeedback::Notice.Remove(M_Run->Feedback);
		M_Run.Reset();
	}
#endif
	Super::Deinitialize();
}

void URTSCoopBerlinCheckSubsystem::Tick(float)
{
#if RTS_WITH_MAP_TESTS
	if (M_Run && M_Run->ExitAt)
	{
		if (FPlatformTime::Seconds() >= M_Run->ExitAt)
		{
			FPlatformMisc::RequestExitWithStatus(false, uint8(M_Run->bFailed));
		}
		return;
	}
	auto* World = GetWorld();
	const auto* Setup = URTSLobbyService::Frozen(World);
	auto* Start = Setup ? FRTSMatchStart::Find(World) : nullptr;
	if (not Start || not Start->bReleased || not Start->Coop || not Start->Coop->Berlin)
	{
		return;
	}
	auto& Context = *Start->Coop;
	auto* Stream = Start->Channel.Get();
	const auto* View = Context.View.Get();
	if (not Stream || not View || not Context.bInitialized)
	{
		return;
	}
	const auto& Reader = View->Reader();
	const auto* Match = Reader.Rows().Find((uint64(ECoopRow::Match) << 32) | 1);
	if (not Match || not Match->Valid())
	{
		return;
	}
	const FBerlinFrame Frame{*World, Context, *Setup, *Stream, Reader, *Match};
	if (not M_Run)
	{
		M_Run = MakeShared<FBerlinRun>();
		M_Run->Begin(Frame);
	}
	M_Run->Tick(Frame);
#endif
}
