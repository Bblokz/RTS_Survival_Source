#include "CoopMatchContext.h"
#include "../Berlin/Effects/CoopBerlinEffects.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopCosts.h"
#include "CoopFixture.h"
#include "Engine/World.h"
#include "../../Net/Lobby/RTSLobbyService.h"
#include "../../Net/Resume/RTSReturnLobby.h"
#include "../../Net/Start/RTSMatchStart.h"
#include "../../Net/Players/RTSOwnerSession.h"
#include "CoopEnemyBridge.h"
#include "../../Net/State/RTSNetStateChannel.h"
#include "../Players/Films/CoopFilmCatalogue.h"
#include "../Players/Films/CoopFilmPresenter.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace CoopBindings
{
	/** Shows never-explored ground dimly, as Ger_Berlin does; its mission manager is not on the co-op map. */
	void RevealUnexploredFog(const UWorld& World)
	{
		constexpr float SinglePlayerReveal = 0.1f;
		if (auto* Fog = FRTS_Statics::GetFowManager(&World); IsValid(Fog))
		{
			Fog->SetUnexploredFogReveal(SinglePlayerReveal);
		}
	}

	template<class T>
	T* Asset(const UCoopBerlinMap& Map)
	{
		T* Found = nullptr;
		for (const auto& Item : Map.Dependencies)
		{
			auto* Candidate = Cast<T>(Item.Get());
			if (Found && Candidate)
			{
				return nullptr;
			}
			Found = Candidate ? Candidate : Found;
		}
		return Found;
	}

	bool Inventory(const UCoopBerlinMap& Map)
	{
		TArray<FString> Copies;
		TArray<FString> Dependencies;
		for (const auto& Entry : Map.Stages)
		{
			FString Name = Entry.Asset.ToSoftObjectPath().GetAssetName();
			if (not Name.RemoveFromEnd(TEXT("_C")))
			{
				return false;
			}
			Copies.Add(MoveTemp(Name));
		}
		for (const auto& AssetPath : Map.Dependencies)
		{
			Dependencies.Add(AssetPath.ToString());
		}
		return ACoopMissionManager::ValidInventory(Map.ReviewedSources, Copies, Dependencies);
	}

	bool Areas(const ACoopBerlinBindings& Root, const FRTSCoopMatchSetup& Setup, FCoopPlayers& Players)
	{
		for (uint8 Owner = 1; Owner <= CoopBerlin::Seats; ++Owner)
		{
			const int32 Id = Setup.Row(Owner).StartId;
			auto* Start = Root.Start(Id).Get();
			auto* Field = Root.Source(*FString::Printf(TEXT("Coop.Field.%d"), Id)).Get();
			if (not Start || not Field || not Players.Areas[Owner - 1].Read(*Start, *Field))
			{
				return false;
			}
		}
		return true;
	}
}

bool FCoopMatchContext::Validate(UWorld& World, FCoopBerlinGate& Gate)
{
	auto* Root = FCoopMapValidator::Bindings(World);
	auto* Map = Root ? Root->Definition.Get() : nullptr;
	if (not Map || not Map->SovietController.Get() || not CoopBindings::Inventory(*Map)
		|| not CheckSources(*Root, Gate))
	{
		return false;
	}
	const auto* Relay = Cast<ASupplyPoint>(Root->Source(TEXT("BP_Berlin_RelayFlag")).Get());
	if (not Relay || Relay->GetSupplyPointSettings().bRunsSupplies
		|| not ASupplyPoint::UsesMissionCapture(true, Relay->Tags)
		|| Root->Source(TEXT("Coop.Field.1")) == Root->Source(TEXT("Coop.Field.2"))
		|| Root->Start(1) == Root->Start(2))
	{
		Gate.Error = TEXT("RelayOrDuplicatedStart");
		return false;
	}
	auto* Host = Cast<ACoopMissionManager>(Root->Source(TEXT("Coop.Manager")).Get());
	auto* Army = CoopBindings::Asset<UCoopBerlinArrival>(*Map);
	auto* Cuts = CoopBindings::Asset<UCoopFilmCatalogue>(*Map);
	auto* Cues = CoopBindings::Asset<UCoopCueCatalogue>(*Map);
	auto* Crane = Cast<ASupplyPoint>(Root->Source(TEXT("SupplyPoint_Crane")).Get());
	if (not Host || not Host->ValidateStages() || not Cues || not Cues->Validate() || not Army || not Army->Ready()
		|| not Cuts || not Cuts->Ready() || not Crane || not Crane->GetSupplyPointSettings().bRunsSupplies
		|| Crane->GetOwningPlayer() || Gate.Provider.Digest().IsEmpty())
	{
		return false;
	}
#if WITH_EDITOR
	FString BadGraph;
	if (not Host->AuditGraphs(BadGraph))
	{
		Gate.Error = BadGraph;
		return false;
	}
#endif
	return true;
}

bool FCoopMatchContext::BindBerlin(UWorld& World, const FRTSCoopMatchSetup& Setup)
{
	auto* Root = FCoopMapValidator::Bindings(World);
	auto* Map = Root ? Root->Definition.Get() : nullptr;
	auto* Local = Players.Presenter.Get();
	auto* Viewer = Start.Owner->Local.Endpoint.Get();
	if (not Map || not Local || not Viewer || not CoopBindings::Areas(*Root, Setup, Players))
	{
		Error = TEXT("StartAreas");
		return false;
	}
	auto* Army = CoopBindings::Asset<UCoopBerlinArrival>(*Map);
	auto* Cuts = CoopBindings::Asset<UCoopFilmCatalogue>(*Map);
	auto* Crane = Cast<ASupplyPoint>(Root->Source(TEXT("SupplyPoint_Crane")).Get());
	if (not Army || not Cuts || not Crane || not Players.Bind(*Crane, *Army, *Cuts, *Local)
		|| not Players.StartView(*Viewer, Start.Owner->Local.Seat))
	{
		Error = TEXT("ArrivalOrFilms");
		return false;
	}
	Players.Films.bSkipAll = Setup.bSkipFilms;
	Local->OtherName = [WeakWorld = TWeakObjectPtr<UWorld>(&World)]()
	{
		const auto* const Lobby = WeakWorld.IsValid() ? URTSLobbyService::Active(WeakWorld.Get()) : nullptr;
		return Lobby && Lobby->Return ? Lobby->Return->Name : FString();
	};
	const TWeakPtr<FCoopMatchContext> Weak = Start.Coop;
	Local->SubjectAt = [Weak](const uint64 Address, const int64 Stamp) -> TOptional<FVector>
	{
		auto Context = Weak.Pin();
		const auto* Actor = CoopBindings::ResolveSubject(Context ? &Context->Start : nullptr, Address);
		if (not IsValid(Actor) || not Context->Start.bHost || Stamp != Context->Players.Clock.Now)
		{
			// A delayed guest replica cannot supply the live host pose. Use the reviewed route.
			return {};
		}
		return Actor->GetActorLocation();
	};
	Local->Send = [Weak](const FCoopFilmVote Ballot)
	{
		if (auto Context = Weak.Pin())
		{
			Context->Vote(Ballot);
		}
	};
	CoopBindings::RevealUnexploredFog(World);
	Manager = Cast<ACoopMissionManager>(Root->Source(TEXT("Coop.Manager")).Get());
	if (not Start.bHost)
	{
		return Manager.Get() != nullptr;
	}
	BindPlayers();
	if (not Manager.Get() || not StartEnemy(*Root, Setup))
	{
		Error = Error.IsEmpty() ? FString(TEXT("SovietStart")) : Error;
		return false;
	}
	if (ReleaseMissions(*Root, Setup))
	{
		return true;
	}
	Error = Error.IsEmpty() ? FString(TEXT("MissionRelease")) : Error;
	return false;
}

bool FCoopMatchContext::ReleaseMissions(const ACoopBerlinBindings& Root, const FRTSCoopMatchSetup& Setup)
{
	const auto* Map = Root.Definition.Get();
	const auto* Train = Recipes.Find(RailSource);
	if (not Map || not Train || not Map->RoofGuns.Contains(Setup.Shared.Difficulty))
	{
		return false;
	}
	FBerlinRules Rules;
	Rules.Guns = Map->RoofGuns.FindRef(Setup.Shared.Difficulty);
	Rules.Prep = Train->Schedule.FirstMs;
	Rules.RailGap = Train->Schedule.IntervalMs;
	Rules.Waves = Train->Waves;
	auto* Host = Manager.Get();
	if (not Host || not Missions.Release(*Host, Rules))
	{
		return false;
	}
	Host->M_Effects = MakeShared<FCoopBerlinEffects>();
	Host->M_Relay = Cast<ASupplyPoint>(Root.Source(TEXT("BP_Berlin_RelayFlag")).Get());
	if (not Host->GetIsValidRelay() || not Host->M_Effects->Bind(*this, Root))
	{
		Host->CloseEffects();
		Error = TEXT("BerlinEffects");
		return false;
	}
	return true;
}

void FCoopMatchContext::BindPlayers()
{
	Players.Films.FilmChanged = [this](const FCoopFilmState Film)
	{
		if (Film.Phase != ECoopFilmPhase::Finished)
		{
			Next.FilmChanged = Players.JournalFilm(Film);
		}
	};
	Players.Films.Finished = [this](const uint32 Instance, ECoopFilmEnd)
	{
		Next.Finished = Instance;
	};
	Players.Bay->SupplyCapture = [this](const uint32 Generation, uint8)
	{
		Next.SupplyCapture = Generation;
	};
	Players.Arrival.HQChanged = [this](const uint8 Owner, const ECoopHQPhase State)
	{
		if (Owner < 1 || Owner > CoopBerlin::Seats || State == ECoopHQPhase::Pending)
		{
			return;
		}
		uint32& Life = Homes[Owner - 1];
		if (not Life || State == ECoopHQPhase::Mobile)
		{
			++Life;
		}
		const auto Home = State == ECoopHQPhase::Ready ? ECoopHome::Deployed :
			State == ECoopHQPhase::Destroyed ? ECoopHome::Destroyed : ECoopHome::Mobile;
		Missions.Facts.HQChanged(Owner, Life, Home);
	};
}

bool FCoopMatchContext::Advance(CoopMissionWire::FParts& Batch)
{
	RTS_COOP_COST(Mission);
#if RTS_WITH_MAP_TESTS
	if (Fixture)
	{
		return Fixture->Advance(*this, Batch);
	}
#endif
	auto* Host = Manager.Get();
	auto* Units = Host ? FRTS_Statics::GetGameUnitManager(Host) : nullptr;
	if (not IsValid(Units) || not Enemy || not Host->M_Effects)
	{
		return false;
	}
	RefreshSubjects();
	const auto Effects = Host->M_Effects;
	Effects->Sample(*this);
	FBerlinMissionFrame Frame = MoveTemp(Next);
	Next = FBerlinMissionFrame();
	Frame.Generation = Missions.WorldGeneration;
	Frame.Tick = Start.SimulationTick();
	Frame.Now = Now;
	Frame.bOpeningReady = Players.Arrival.OpeningReady();
	Frame.Near[uint32(EBerlinStage::ForgeStation)] = ForgeSight;
	Frame.Alarm = Alarm;
	Frame.Phase = Phase;
	Frame.SourcesEnded = Ended;
	Frame.RunnerSet = Runners;
	Frame.FleeingCount = Fleeing.Num();
	Frame.bFled |= not Runners.IsEmpty();
	for (const auto Occurrence : ChangedRail)
	{
		Frame.RailProgress.Add(Rail.FindRef(Occurrence));
	}
	ChangedRail.Reset();
	return Missions.Step(*Host, MoveTemp(Frame), *this, Batch);
}

void FCoopMatchContext::Deploy(const uint32 Owner, uint32)
{
	// Ger_Berlin brings its headquarters truck in at this moment, so the title shows the same dark ground.
	constexpr int64 TruckInOpening = 18800;
	Players.ArrivalOffset = TruckInOpening;
#if RTS_WITH_MAP_TESTS
	Players.ArrivalOffset = Fixture ? 0 : TruckInOpening;
#endif
	auto* World = Start.World.Get();
	if (not World || not Players.Deploy(*World, uint8(Owner)))
	{
		Error = TEXT("Deployment");
	}
}

void FCoopMatchContext::RequestFilm(const uint32 Cue, const EBerlinStage Cause, const uint32 Stamp)
{
	if (not Players.Films.RequestFilm({uint8(Cue), uint64(Cause), Stamp, 0}))
	{
		Error = TEXT("Film");
	}
}

void FCoopMatchContext::ArmWatch(uint32)
{
	Enemy->ArmWatch();
}

void FCoopMatchContext::StartSource(const uint32 Source, const uint32 Occurrence, const uint32 Stamp)
{
	if (not Source || Source > CoopBerlin::PatrolCount || not Enemy->StartSource(Patrol[Source - 1], Occurrence, Stamp))
	{
		Error = TEXT("Patrol");
	}
}

void FCoopMatchContext::StopSource(const uint32 Source, const uint32 Occurrence, uint32)
{
	if (Source && Source <= CoopBerlin::PatrolCount)
	{
		Enemy->StopSource(Patrol[Source - 1], Occurrence);
	}
}

void FCoopMatchContext::StartRail(const uint32 Occurrence, const uint32 Stamp)
{
	if (not Enemy->StartRail(RailSource, Occurrence, Stamp))
	{
		const auto* Train = Recipes.Find(RailSource);
		if (Train && int32(Occurrence) > Train->Waves)
		{
			// A repeat is skipped while the train before it still has units to bring.
			UE_LOG(LogTemp, Display, TEXT("COOP_BERLIN rail repeat %u skipped"), Occurrence);
			return;
		}
		Error = TEXT("Rail");
	}
}

void FCoopMatchContext::StopMatch(ECoopResult, uint32)
{
	bFinished = true;
	if (auto* Host = Manager.Get(); Host && Host->M_Effects)
	{
		Host->CloseEffects();
	}
	Enemy->Stop();
	Players.Films.Cancel();
}
