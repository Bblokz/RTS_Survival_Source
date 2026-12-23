#include "CoopPlayers.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopCosts.h"

#include "Films/CoopFilmCatalogue.h"
#include "Films/CoopFilmPresenter.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchLink.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/GameUI/Coop/RTSOwnerView.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

bool FCoopPlayers::Bind(ASupplyPoint& Point, UCoopBerlinArrival& Data, UCoopFilmCatalogue& Cuts,
	UCoopFilmPresenter& Local)
{
	if (Bay || not Data.Ready() || not Cuts.Ready())
	{
		return false;
	}
	Bay = FCoopSupplyCoordinator::Bind(Point);
	if (not Bay)
	{
		return false;
	}
	Crane = &Point;
	Army = &Data;
	Catalogue = &Cuts;
	Presenter = &Local;
	Bay->Clock = [Weak = Crane]()
	{
		auto* Live = Weak.Get();
		auto* World = Live ? Live->GetWorld() : nullptr;
		return World ? int64(World->GetTimeSeconds() * RTSOwnerWire::Unity) : int64(0);
	};
	Films.Duration = [Weak = Catalogue](const uint8 Cue)
	{
		return Weak.Get() ? Weak->Cut(Cue).Duration() : int64(0);
	};
	Films.Live = [Weak = Catalogue](const uint8 Cue, const int64 Offset)
	{
		return Weak.Get() ? Weak->Cut(Cue).LiveAfter(Offset) : FCoopFilmWindow();
	};
	return true;
}

bool FCoopPlayers::StartView(ACPPController& Controller, const uint8 Viewer)
{
	auto* Local = Presenter.Get();
	auto* Data = Catalogue.Get();
	if (Viewer < 1 || Viewer > 2 || not Local || not Data || not Local->Bind(Controller, *Data, Viewer))
	{
		return false;
	}
	Controller.FocusCameraOnLocation(Areas[Viewer - 1].Camera.GetLocation());
	// Ger_Berlin opens looking along +X and its title drift is framed for that. The co-op starts are turned.
	auto* Camera = Controller.GetValidPlayerCameraController();
	FVector Location = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	if (IsValid(Camera) && Camera->GetCameraPawnPose(Location, Rotation))
	{
		Camera->ApplyScriptedCameraPoseWithHeight(Location, FRotator::ZeroRotator);
	}
	return true;
}

bool FCoopPlayers::Deploy(UWorld& World, const uint8 Owner)
{
	if (not Arrival.Seat(Owner) || not Army.Get() || not Crane.Get() || Crane->GetWorld() != &World
		|| World.GetNetMode() == NM_Client || Clock.bFrozen)
	{
		return false;
	}
	if (not bM_Deploying)
	{
		bM_Deploying = true;
		M_DeployStamp = Clock.Now;
	}
	return bStarted || not ArrivalDue() || BeginArrival();
}

bool FCoopPlayers::BeginArrival()
{
	auto* World = Crane.Get() ? Crane->GetWorld() : nullptr;
	if (not World || not Army.Get())
	{
		Arrival.Failure = TEXT("Berlin arrival lost its map");
		return false;
	}
	bStarted = true;
	if (not Arrival.Start(*World, *Army.Get(), MakeArrayView(Areas), Clock.Now) && Arrival.Failure.IsEmpty())
	{
		Arrival.Failure = TEXT("Berlin arrival prerequisites failed");
	}
	return Arrival.Failure.IsEmpty();
}

bool FCoopPlayers::ArrivalDue() const
{
	const auto& Film = Films.State();
	if (not ArrivalOffset)
	{
		return true;
	}
	if (not Film.Instance)
	{
		// The film is requested in the same step as the trucks. Without one they still have to come.
		return Clock.Now >= M_DeployStamp + ArrivalOffset;
	}
	return Film.Cue != FCoopFilmDirector::Opening || Film.Phase == ECoopFilmPhase::Finished || Film.Skip
		|| Clock.Now >= Film.Start + ArrivalOffset;
}

bool FCoopPlayers::Settled(const uint8 Owner) const
{
	const auto* Job = Arrival.Seat(Owner);
	return Job && (Job->bGranted || Job->Phase == ECoopHQPhase::Destroyed);
}

bool FCoopPlayers::Step(FRTSMatchStart& Start)
{
	auto* World = Start.World.Get();
	if (not World || not Bay || not Crane.Get() || Crane->GetWorld() != World || not Start.Resume)
	{
		return false;
	}
	const auto& Resume = Start.Resume->Host;
	Clock.Generation = Resume.Generation;
	Clock.Round = Resume.Round;
	Clock.bFrozen = Resume.Fence.bHeld || Start.Resume->Blocked() || World->IsPaused();
	Clock.bGuestConnected = Resume.Phase == ERTSReturnPhase::Running && Start.Link.Get();
	Clock.Now = Resume.Fence.bHeld ? int64(Resume.Fence.Cut.Simulation) : int64(FRTSOwnerView::Simulation(Start));
	Clock.Rate = Start.bHost ? World->GetWorldSettings()->GetEffectiveTimeDilation()
		: double(Start.RateMilli) / RTSOwnerWire::Unity;
	if (not Start.bHost)
	{
		return true;
	}
	const auto Before = Films.State();
	Films.Step(Clock);
	const auto Current = Films.State();
	if (not Clock.bFrozen && Current.Running(Clock.Now) && Catalogue.Get())
	{
		int64 Local = 0;
		const int32 Segment = Catalogue->Cut(Current.Cue).Segment(Clock.Now - Current.Start, Local);
		if (Segment != LastSegment && Before.Phase == Current.Phase && Films.FilmChanged)
		{
			Films.FilmChanged(Current);
		}
		LastSegment = Segment;
	}
	if (not Clock.bFrozen && bM_Deploying && not bStarted && ArrivalDue() && not BeginArrival())
	{
		return false;
	}
	if (not Clock.bFrozen && bStarted)
	{
		if (not Arrival.Step(Clock.Now))
		{
			return false;
		}
		Bay->Step(Arrival.AliveMask(), Arrival.DeployedMask());
	}
	return true;
}

bool FCoopPlayers::Present()
{
	if (not Applied.Instance)
	{
		return true;
	}
	auto* Local = Presenter.Get();
	return Local && Local->Seek(Applied, Clock);
}

bool FCoopPlayers::Publish(ARTSNetStateChannel& Stream, FRTSNetWorldRecord& Out)
{
	RTS_COOP_COST(Supply);
	if (not Bay || not Crane.Get())
	{
		return false;
	}
	auto Row = Bay->Capture([&Stream](ATankMaster* Truck)
	{
		return Stream.OrderAddress(*Truck).Key();
	});
	// Publish the capture slope once per edge. A fresh channel always gets an exact anchor.
	if (Clock.Generation == PublishedGeneration && Row.Generation == Previous.Generation
		&& Row.ProgressOwner == Previous.ProgressOwner && Row.Capturer == Previous.Capturer
		&& Row.Rate == Previous.Rate && (Row.Rate || Row.Fraction == Previous.Fraction))
	{
		Row.Stamp = Previous.Stamp;
		Row.Fraction = Previous.Fraction;
	}
	if (Clock.Generation == PublishedGeneration && Row == Previous)
	{
		return false;
	}
	auto Body = CoopPlayerWire::Bay(Row);
	const auto Key = Stream.OrderAddress(*Crane.Get());
	FCoopBayLook Verified;
	if (not Key.Id || not CoopPlayerWire::ReadBay(Body, Verified))
	{
		// New actor identity may not exist until the next roster pass.
		return false;
	}
	Previous = Row;
	PublishedGeneration = Clock.Generation;
	Out.Kind = ERTSNetWorldRecordKind::CoopSupplyBay;
	Out.Address = Key.Key();
	Out.Version = ++Version;
	Out.Body = MoveTemp(Body.Data);
	return true;
}

bool FCoopPlayers::Restore(const ARTSNetStateChannel& Stream, const FRTSNetWorldRecord& Record)
{
	FCoopBayLook Row;
	FRTSStartWire Body;
	Body.Data = Record.Body;
	if (not Bay || not Crane.Get() || not CoopPlayerWire::ReadBay(Body, Row))
	{
		return false;
	}
	return Bay->Apply(Row, Clock.Now, [&Stream](const uint64 Address)
	{
		const FRTSNetAddress TruckKey{Address >> 2, ERTSNetAddressKind(Address & 3)};
		return Cast<ATankMaster>(Stream.OrderActor(TruckKey));
	});
}

void FCoopPlayers::Shutdown()
{
	if (auto* Local = Presenter.Get())
	{
		Local->Close();
	}
	if (auto* Point = Crane.Get())
	{
		Point->M_CoopBay.Reset();
	}
	if (Bay)
	{
		Bay->Clock = nullptr;
		Bay->SupplyCapture = nullptr;
		Bay.Reset();
	}
	Crane.Reset();
	Presenter.Reset();
}


bool FCoopPlayers::OpeningLive() const
{
	return not Clock.bFrozen && Applied.Cue == FCoopFilmDirector::Opening && Applied.Live(Clock.Now);
}

bool FCoopPlayers::Blocked() const
{
	if (Clock.bFrozen || Applied.Active(Clock.Now))
	{
		return true;
	}
	return bM_Deploying && (Films.BlocksOrders() || not Arrival.OpeningReady());
}

TArray<uint32> FCoopPlayers::FilmFields(const FCoopFilmState& Row, const int64 Stamp) const
{
	TArray<uint32> Fields;
	const auto* Data = Catalogue.Get();
	if (not Data || not Row.Valid() || Row.End > MAX_uint32)
	{
		return Fields;
	}
	int64 Offset = 0;
	const int32 Segment = Row.Running(Stamp) ? Data->Cut(Row.Cue).Segment(Stamp - Row.Start, Offset) : INDEX_NONE;
	Fields =
	{
		Row.Instance, Row.Cue, uint32(Row.Phase), uint32(Row.Subject), uint32(Row.Subject >> 32),
		uint32(Row.Start), uint32(Row.End), uint32(Row.Skip), Row.Votes, uint32(Row.Reason),
		uint32(Segment + 1), uint32(Row.LiveFrom), uint32(Row.LiveUntil)
	};
	return Fields;
}

bool FCoopPlayers::Follows(const FCoopFilmState& Row) const
{
	if (Row.Instance != Applied.Instance)
	{
		return Row.Instance > Applied.Instance;
	}
	if (Applied.Cue != Row.Cue || Applied.Start != Row.Start || Applied.End != Row.End || Applied.Subject != Row.Subject
		|| Row.Phase < Applied.Phase || (Applied.Skip && Applied.Skip != Row.Skip)
		|| (Row.Phase != ECoopFilmPhase::Finished && (Row.Votes & Applied.Votes) != Applied.Votes))
	{
		return false;
	}
	// Live windows only move forward, and none is left after the last.
	return not Row.LiveUntil || (Applied.LiveUntil && Row.LiveUntil >= Applied.LiveUntil);
}

bool FCoopPlayers::OwnWindow(const FCoopFilmState& Row) const
{
	if (not Row.LiveUntil)
	{
		return true;
	}
	const auto Window = Catalogue->Cut(Row.Cue).LiveAfter(Row.LiveFrom - Row.Start);
	return Row.LiveFrom == Row.Start + Window.From && Row.LiveUntil == Row.Start + Window.Until;
}

bool FCoopPlayers::ReadFilmFields(const TConstArrayView<uint32> Fields)
{
	enum EField : int32
	{
		Instance, Cue, Phase, SubjectLo, SubjectHi, StartMs, EndMs, SkipMs, Votes, Reason,
		Segment, LiveStart, LiveEnd, Count
	};
	if (Fields.Num() != Count || Fields[Cue] > FCoopFilmDirector::Sturmovik
		|| Fields[Phase] > uint32(ECoopFilmPhase::Finished) || Fields[Votes] > FCoopFilmDirector::Both
		|| Fields[Reason] > uint32(ECoopFilmEnd::Result))
	{
		return false;
	}
	FCoopFilmState Row;
	Row.Instance = Fields[Instance];
	Row.Cue = uint8(Fields[Cue]);
	Row.Phase = ECoopFilmPhase(Fields[Phase]);
	Row.Subject = Fields[SubjectLo] | (uint64(Fields[SubjectHi]) << 32);
	Row.Start = Fields[StartMs];
	Row.End = Fields[EndMs];
	Row.Skip = Fields[SkipMs];
	Row.Votes = uint8(Fields[Votes]);
	Row.Reason = ECoopFilmEnd(Fields[Reason]);
	Row.LiveFrom = Fields[LiveStart];
	Row.LiveUntil = Fields[LiveEnd];
	if (not Row.Valid() || not Catalogue.Get() || not Follows(Row) || not OwnWindow(Row))
	{
		return false;
	}
	const auto& Cut = Catalogue->Cut(Row.Cue);
	// Both machines froze the same setup, so a film without length is only legal when it was voted away there.
	const int64 Length = Films.bSkipAll ? 0 : Cut.Duration();
	if (Length != Row.End - Row.Start || Fields[Segment] > uint32(Cut.Shots.Num()))
	{
		return false;
	}
	Applied = Row;
	return true;
}

FCoopRow FCoopPlayers::JournalFilm(const FCoopFilmState& Film) const
{
	RTS_COOP_COST(Film);
	const auto Fields = FilmFields(Film, Clock.Now);
	if (Fields.IsEmpty())
	{
		return {};
	}
	constexpr int32 Segment = 10;
	constexpr int32 From = 11;
	constexpr int32 Until = 12;
	return {ECoopRow::Film, Film.Instance,
		{Film.Cue, uint32(Film.Phase), uint32(Film.Subject), uint32(Film.Subject >> 32),
		uint32(Film.Subject != 0), uint32(Film.Start), uint32(Film.End), uint32(Film.Skip),
		Film.Votes, Fields[Segment], Fields[Segment], Fields[From], Fields[Until]}};
}

bool FCoopPlayers::ReadJournal(const FCoopRow& Row)
{
	using R = FCoopRow;
	if (Row.Kind != ECoopRow::Film || not Row.Valid())
	{
		return false;
	}
	const auto& Values = Row.Fields;
	const auto Reason = not Values[R::Skip] ? ECoopFilmEnd::Natural :
		Values[R::Votes] == FCoopFilmDirector::Both ? ECoopFilmEnd::Skipped : ECoopFilmEnd::SubjectLost;
	const TArray<uint32> Fields =
	{
		Row.Id, Values[R::FilmKey], Values[R::FilmPhase], Values[R::SubjectLow], Values[R::SubjectHigh],
		Values[R::Begin], Values[R::End], Values[R::Skip], Values[R::Votes], uint32(Reason),
		Values[R::Segment], Values[R::From], Values[R::Until]
	};
	return ReadFilmFields(Fields);
}
