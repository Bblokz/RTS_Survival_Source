#include "CoopMatchContext.h"
#include "../Berlin/Effects/CoopBerlinEffects.h"
#include "../Berlin/Hud/CoopBerlinHud.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopCosts.h"
#include "CoopFixture.h"
#include "../Players/Films/CoopFilmPresenter.h"
#include "../../Net/Start/RTSMatchStart.h"
#include "../../Net/State/RTSNetMatchBootstrap.h"
#include "CoopEnemyBridge.h"
#include "../../Net/State/RTSNetStateChannel.h"
#include "../../Net/Lobby/RTSLobbyService.h"
#include "../../Net/Players/RTSOwnerSession.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

TSharedPtr<FCoopMatchContext> FCoopMatchContext::Install(FRTSMatchStart& Match, UWorld& World)
{
	const auto* Setup = URTSLobbyService::Frozen(&World);
	if (not World.URL.HasOption(TEXT("RTSCoop")) || not Setup || not Setup->Legal())
	{
		return nullptr;
	}
	auto Context = MakeShared<FCoopMatchContext>(Match);
	if (Setup->Shared.Map == ERTSCoopMap::Berlin)
	{
		return Context;
	}
#if RTS_WITH_MAP_TESTS
	if (RTSLobby::Fixture() && FCoopFixture::Requested())
	{
		Context->Fixture = MakeShared<FCoopFixture>();
		return Context;
	}
#endif
	return nullptr;
}

bool FRTSMatchStart::ReleaseCoop()
{
	auto* Live = World.Get();
	if (not Coop)
	{
		return not M_Inventory.Berlin;
	}
	const auto* Setup = URTSLobbyService::Frozen(Live);
	Coop->Berlin = M_Inventory.Berlin;
	return Live && Setup && Setup->Legal() && Setup->MatchNonce == M_Header.Nonce
		&& Setup->Shared.Package() == UWorld::RemovePIEPrefix(Live->GetOutermost()->GetName())
		&& Coop->Release(*Live, *Setup);
}

bool FRTSMatchStart::CoopBlocked() const
{
	if (CustomCoop)
	{
		return CustomCoop->bIsFinished || CustomCoop->bHoldsOrders;
	}
	if (not Coop || Coop->Fixture)
	{
		return false;
	}
	const auto* Local = Coop->View.Get();
	return not Local || Local->Reader().Fenced() || not Local->Reader().Revision()
		|| (Coop->bArriving && not Coop->Players.OpeningLive()) || Coop->bFinished || Coop->Players.Blocked();
}

bool FCoopMatchContext::Release(UWorld& World, const FRTSCoopMatchSetup& Setup)
{
	auto* Boot = World.GetGameInstance()->GetSubsystem<URTSNetMatchBootstrap>();
	if (bInitialized || not Boot || not Start.Resume || not Start.Owner || not Start.Channel.Get())
	{
		return false;
	}
	Boot->M_CoopMissionView = NewObject<UCoopMissionView>(Boot);
	View = Boot->M_CoopMissionView.Get();
	Missions.WorldGeneration = uint64(Setup.Seed) + 1;
	Missions.Bind(*View.Get(), Start.M_Header.Generation);
	if (Berlin)
	{
		Boot->M_CoopBerlinHud = UCoopBerlinHud::Get(World);
		BerlinHud = Boot->M_CoopBerlinHud.Get();
		if (not BerlinHud.Get())
		{
			return false;
		}
		Boot->M_CoopFilmPresenter = NewObject<UCoopFilmPresenter>(Boot);
		Players.Presenter = Boot->M_CoopFilmPresenter.Get();
		if (Start.Vision)
		{
			Start.Vision->FilmPresenter = Players.Presenter;
		}
		if (not BindBerlin(World, Setup))
		{
			return false;
		}
	}
#if RTS_WITH_MAP_TESTS
	else if (not Fixture || not Fixture->Release(*this, World, Setup))
	{
		return false;
	}
#else
	else
	{
		return false;
	}
#endif
	bInitialized = true;
	Begin();
	return not Start.bHost || Step();
}

void FCoopMatchContext::Begin()
{
	RTS_COOP_COST(Mission);
	if (bFrozen && Start.bHost && View.Get() && Missions.LinkGeneration != Start.M_Header.Generation)
	{
		const auto* Source = Journal();
		FCoopMissionCut Cut;
		Missions.Bind(*View.Get(), Start.M_Header.Generation);
		if (not Source || not Cut.Capture(*Source) || not Cut.Apply(*View.Get(), Missions.LinkGeneration))
		{
			Error = TEXT("HostRebind");
			return;
		}
	}
	if (Enemy && not bFinished)
	{
#if RTS_WITH_MAP_TESTS
		if (Fixture && Fixture->bStandingDown)
		{
			bFrozen = false;
			return;
		}
#endif
		Enemy->Freeze(false);
		Enemy->BeginStep(FRTSOwnerView::Simulation(Start), Start.SimulationTick());
	}
	bFrozen = false;
}

void FCoopMatchContext::Freeze()
{
	if (not bInitialized || bFrozen)
	{
		return;
	}
	bFrozen = true;
	if (Enemy && not bFinished)
	{
		Enemy->Freeze(true);
	}
	Players.Clock.bFrozen = true;
	if (auto* Local = Players.Presenter.Get())
	{
		Local->LostFocus();
		Players.Present();
	}
}

bool FCoopMatchContext::Step()
{
	RTS_COOP_COST(Mission);
	if (not bInitialized || not View.Get() || not Error.IsEmpty())
	{
		return false;
	}
	bFrozen = false;
	Now = uint32(FRTSOwnerView::Simulation(Start));
	if (Enemy && not bFinished)
	{
		Enemy->EndStep();
	}
	if (Berlin && not bFinished && not Players.Step(Start))
	{
		Error = Players.Arrival.Failure;
		return false;
	}
	auto* Stream = Start.Channel.Get();
	CoopMissionWire::FParts Batch;
	if (Start.bHost && not bFinished && not Advance(Batch))
	{
		return false;
	}
	for (const auto& Part : Batch)
	{
		RTS_COOP_COST(Replication);
		if (not Read(Missions.Apply(*View.Get(), Part)) || (Stream && not Stream->QueueCoop(Part)))
		{
			return false;
		}
	}
	FRTSNetWorldRecord Supply;
	if (Berlin && not bFinished && Start.bHost && Stream && Players.Publish(*Stream, Supply) && not Stream->QueueCoop(Supply.Body, true))
	{
		return false;
	}
	if (not PendingBay.IsEmpty())
	{
		ApplyBay();
	}
#if RTS_WITH_MAP_TESTS
	if (Fixture)
	{
		Fixture->Pump(*this);
	}
#endif
	return Sample() && Error.IsEmpty();
}

bool FCoopMatchContext::Sample()
{
	RTS_COOP_COST(Replication);
	auto& Local = *View.Get();
	const auto Visible = [this](const uint64 Address, uint32, uint32)
	{
		const auto* Actor = CoopBindings::ResolveSubject(&Start, Address);
		return IsValid(Actor) && FRTSVisionBindings::Eligible(Actor);
	};
	// Live edges can follow the revision they reference. Visibility can change without a new row.
	constexpr uint32 RefreshMs = 100;
	const bool bRefresh = Berlin && not bFinished && Now - SampleTime >= RefreshMs;
	if ((Local.Reader().Revision() != LastSample || bRefresh) && Local.Sample(Now, Visible, Picture))
	{
		LastSample = Picture.Revision;
		SampleTime = Now;
		if (not ReadPicture())
		{
#if RTS_WITH_MAP_TESTS
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE coop sample refused step=picture"));
#endif
			return false;
		}
	}
	if (Berlin && Picture.Revision)
	{
		PresentPicture();
		Picture.Revision = 0;
	}
	const auto Status = Missions.Retry(Local);
	const bool bRead = Read(Status);
	const bool bPresent = bRead && (not Berlin || bFinished || Players.Present());
#if RTS_WITH_MAP_TESTS
	if (not bPresent)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE coop sample refused step=%s status=%d"),
			bRead ? TEXT("present") : TEXT("read"), int32(Status));
	}
#endif
	return bPresent;
}

bool FCoopMatchContext::ReadPicture()
{
	RTS_COOP_COST(Replication);
	bool bHasFilm = false;
	for (const auto& Row : Picture.Persistent)
	{
		if (Row.Kind == ECoopRow::Match)
		{
			bFinished = Row.Fields[FCoopRow::Result] != 0;
		}
		if (Row.Kind == ECoopRow::Stage && Row.Id == uint32(EBerlinStage::Arrival))
		{
			bArriving = Row.Fields[FCoopRow::State] != uint32(ECoopStageState::Completed);
		}
		bHasFilm |= Row.Kind == ECoopRow::Film;
		if (Row.Kind == ECoopRow::Film && Berlin && not Players.ReadJournal(Row))
		{
			return false;
		}
	}
	if (Berlin && not bHasFilm && Players.Applied.Instance)
	{
		Players.Applied = FCoopFilmState();
		if (auto* LocalFilm = Players.Presenter.Get())
		{
			LocalFilm->Close();
		}
	}
	return true;
}

void FCoopMatchContext::Shutdown()
{
	if (auto* Host = Manager.Get(); Host && Host->M_Effects)
	{
		Host->CloseEffects();
	}
	if (Enemy)
	{
		Enemy->Stop();
		Enemy.Reset();
	}
	Players.Shutdown();
	auto* World = Start.World.Get();
	auto* Game = World ? World->GetGameInstance() : nullptr;
	auto* Boot = Game ? Game->GetSubsystem<URTSNetMatchBootstrap>() : nullptr;
	if (Boot && Boot->M_CoopMissionView.Get() == View.Get())
	{
		if (auto* Hud = BerlinHud.Get())
		{
			Hud->Close();
		}
		Boot->M_CoopBerlinHud = nullptr;
		Boot->M_CoopMissionView = nullptr;
		Boot->M_CoopFilmPresenter = nullptr;
	}
}
