#include "RTSOwnerSmoke.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "../../Players/RTSControllerBinding.h"
#include "../RTSNetSmokeFight.h"
#include "RTS_Survival/Player/PlayerError/PlayerError.h"
#include "RTS_Survival/Audio/RTSVoiceLines/RTSVoicelines.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Game/Net/Players/RTSOwnerSession.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderSession.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/Camera/CameraPawn.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "EngineUtils.h"

void FRTSOwnerSmoke::Install()
{
#if RTS_WITH_MAP_TESTS
	FString Case;
	FString Run;
	bEnabled = FParse::Value(FCommandLine::Get(), TEXT("NetSmokeRunId="), Run) && FParse::Value(FCommandLine::Get(), TEXT("M3Case="), Case)
		&& Case == TEXT("Owner") && not Run.IsEmpty();
	bObserveReturn = Case.StartsWith(TEXT("Resume")) && not Run.IsEmpty();
#endif
}

FRTSOwnerSmoke* FRTSOwnerSmoke::Get(const UObject* Context)
{
	auto* Session = Context ? FRTSOwnerSession::Find(Context->GetWorld()) : nullptr;
	return Session && (Session->Smoke.bEnabled || Session->Smoke.bObserveReturn) ? &Session->Smoke : nullptr;
}

void FRTSOwnerSmoke::Gap(const ERTSControl Kind, FRTSStartWire& Body)
{
	constexpr int32 BaseOffset = 5;
	if (not bGap && Kind == RTSOwnerWire::Delta && Body.Data.IsValidIndex(Body.Cursor + BaseOffset))
	{
		Body.Data[Body.Cursor + BaseOffset] ^= 1;
		bGap = true;
	}
}

FString FRTSOwnerSmoke::WalletDigest(const UPlayerResourceManager& Manager)
{
	FOwnerFrame Wallet;
	for (const auto& Pair : Manager.M_PlayerResources)
	{
		Wallet.Values.Add({EOwnerField::Resource, 0, uint32(Pair.Key)}, FOwnerValue{Pair.Value.Amount, Pair.Value.Storage});
	}
	Wallet.Values.Add({EOwnerField::Energy}, FOwnerValue{Manager.GetPlayerEnergySupply(), Manager.GetPlayerEnergyDemand()});
	return Wallet.Digest();
}

void FRTSOwnerSmoke::Step(FRTSMatchStart& Start)
{
	auto& Session = *Start.Owner;
	auto* Viewer = Session.Local.Endpoint.Get();
	if (not IsValid(Viewer) || not IsValid(Viewer->GetPlayerResourceManager()) || Session.Local.Phase != EOwnerPhase::Interactive || bSummary)
	{
		return;
	}
	const double Now = Start.World->GetTimeSeconds();
	if (not bStarted)
	{
		bStarted = true;
		NextAction = Now + 2;
		if (Start.bHost)
		{
			InitialWallet = WalletDigest(*Viewer->GetPlayerResourceManager());
			auto* Other = FRTSPlayerStates::GetResourceManagerOfPlayer(Start.World.Get(), FRTSMatchSlots::Guest);
			bDifferent = IsValid(Other) && InitialWallet != WalletDigest(*Other);
		}
		BeforeSelection = PointerHash(Viewer->GetPrimarySelectedUnit());
		if (auto* Camera = Viewer->GetCameraPawn())
		{
			InitialCamera = Camera->GetActorLocation();
		}
	}
	if (Start.bHost)
	{
		bP1Changed |= InitialWallet != WalletDigest(*Viewer->GetPlayerResourceManager());
		if (Sent < 5 && Now >= 3 + Sent)
		{
			SendVoice(Start);
		}
		if (Now >= NextSample && (Snapshots < 20 || Timers < 30))
		{
			NextSample = Now + 0.15;
			Session.RequireRevision();
		}
	}
	else if (Now >= NextAction && Session.View.Pending.IsEmpty())
	{
		NextAction = Now + 0.5;
		Drive(Start, *Viewer);
	}
	constexpr double EndSeconds = 105;
	if (Now >= EndSeconds)
	{
		Summary(Start);
		bSummary = true;
	}
}

void FRTSOwnerSmoke::SendVoice(FRTSMatchStart& Start)
{
	for (const auto& Pair : Start.Orders->Resolver.Bindings)
	{
		auto* Unit = Pair.Value.Actor.Get();
		if (Pair.Value.Owner != FRTSMatchSlots::Guest || not Unit || not Unit->ActorHasTag(TEXT("OwnerHarvester")))
		{
			continue;
		}
		FRTSNetEventNotes::NotePlayerNotice(FRTSMatchSlots::Guest, ERTSNetNoticeKind::Voice,
			uint8(ERTSVoiceLine::SelectAnnoyed), Unit);
		++Sent;
		return;
	}
}

void FRTSOwnerSmoke::Observe(FRTSMatchStart& Start, const FOwnerFrame& Frame)
{
	if (Frame.Revision <= LastSample || Frame.Revision <= 2 || bSummary)
	{
		return;
	}
	LastSample = Frame.Revision;
	auto* Wallet = FRTSPlayerStates::GetResourceManagerOfPlayer(Start.World.Get(), FRTSMatchSlots::Guest);
	auto* Tech = FRTSPlayerStates::GetTechManagerOfPlayer(Start.World.Get(), FRTSMatchSlots::Guest);
	if (not IsValid(Wallet) || not IsValid(Tech))
	{
		return;
	}
	if (Snapshots < 20)
	{
		const auto Name = FString::Printf(TEXT("OwnerSnapshot_%d"), ++Snapshots);
		FOwnerFrame Actual = Frame;
		for (auto& Pair : Actual.Values)
		{
			if (Pair.Key.Field == EOwnerField::Energy)
			{
				Pair.Value.Amount = Wallet->GetPlayerEnergySupply();
				Pair.Value.Capacity = Wallet->GetPlayerEnergyDemand();
			}
			if (Pair.Key.Field != EOwnerField::Resource)
			{
				continue;
			}
			Pair.Value.Amount = Wallet->GetResourceAmount(ERTSResourceType(Pair.Key.Id));
			Pair.Value.Capacity = Wallet->GetResourceStorage(ERTSResourceType(Pair.Key.Id));
		}
		Start.Smoke.Row(*Name, Frame.Digest(), Actual.Digest(), FString::Printf(TEXT("revision=%u"), Frame.Revision));
	}
	if (Timers >= 30)
	{
		return;
	}
	for (const auto& Pair : Frame.Values)
	{
		if (Pair.Key.Field != EOwnerField::Pending || not Pair.Value.Timer.Duration)
		{
			continue;
		}
		const auto Name = FString::Printf(TEXT("OwnerTimer_%d"), ++Timers);
		const auto Now = FMath::Max(Frame.Stamp, FRTSOwnerView::Simulation(Start));
		const int32 Elapsed = FMath::RoundToInt(Tech->GetResearchProgress(ETechnology(Pair.Key.Id)) * Pair.Value.Timer.Duration);
		Start.Smoke.Row(*Name, LexToString(Pair.Value.Timer.Display(Now)), LexToString(Elapsed),
			FString::Printf(TEXT("revision=%u stamp=%llu tech=%u"), Frame.Revision, Now, Pair.Key.Id));
		break;
	}
}

void FRTSOwnerSmoke::Summary(FRTSMatchStart& Start)
{
	const auto& Session = *Start.Owner;
	auto* Viewer = Session.Local.Endpoint.Get();
	int32 Controllers = 0;
	int32 LocalCount = 0;
	int32 Pools = 0;
	for (TActorIterator<AActor> It(Start.World.Get()); It; ++It)
	{
		if (const auto* Controller = Cast<ACPPController>(*It))
		{
			++Controllers;
			LocalCount += Controller->IsLocalController();
		}
		Pools += It->GetName().StartsWith(TEXT("RTS_PooledSpatialAudioOwner"));
	}
	const auto Count = [&Start](const TCHAR* Name, const int32 Expected, const int32 Value)
	{
		Start.Smoke.Row(Name, LexToString(Expected), LexToString(Value));
	};
	Count(TEXT("OwnerControllers"), Start.bHost ? 2 : 1, Controllers);
	Count(TEXT("OwnerLocal"), 1, LocalCount);
	Count(TEXT("OwnerPoolRequests"), 1, Session.Local.PoolRequests);
	Count(TEXT("OwnerPoolExcess"), 0, FMath::Max(0, Pools - 1));
	Count(TEXT("OwnerRemotePools"), 0, Session.Remote.PoolRequests);
	Count(TEXT("OwnerRemoteUI"), 0, Session.Remote.UserInterfaces);
	Count(TEXT("OwnerRemoteInput"), 0, Session.Remote.InputBindings);
	Count(TEXT("OwnerVoice"), Start.bHost ? 0 : 5, Voices);
	Count(TEXT("OwnerGuestSimulation"), 0, GuestSimulation);
	Count(TEXT("OwnerSeat"), Start.bHost ? 1 : 2, Session.Local.Seat);
	Count(TEXT("OwnerP1Leaks"), 0, bP1Changed);
	Count(TEXT("OwnerDistinct"), Start.bHost, bDifferent);
	Count(TEXT("OwnerDuplicateListener"), 0, bExtraListener);
	Count(TEXT("OwnerRepairs"), 1, Start.bHost ? Session.Publisher.Repairs() : uint32(bGap));
	Count(TEXT("OwnerDeliveries"), Start.bHost ? 2 : 0, Deliveries);
	Count(TEXT("OwnerJobs"), Start.bHost ? 2 : 0, CompletedJobs);
	Count(TEXT("OwnerResearch"), Start.bHost ? 1 : 0, ResearchCompletions);
	Count(TEXT("OwnerReopen"), Start.bHost ? 0 : 10, Reopens);
	Count(TEXT("OwnerAccepted"), Start.bHost ? 0 : 10, Accepted);
	Count(TEXT("OwnerPending"), 0, Session.View.Pending.Num());
	const auto* Camera = Viewer->GetCameraPawn();
	Count(TEXT("OwnerCamera"), 1, IsValid(Camera) && (not Start.bHost || Camera->GetActorLocation().Equals(InitialCamera)));
	Count(TEXT("OwnerSelection"), 1, Start.bHost ? BeforeSelection == PointerHash(Viewer->GetPrimarySelectedUnit())
		: IsValid(Viewer->GetPrimarySelectedUnit()));
}

void FRTSOwnerSmoke::TrainingCompleted(UTrainerComponent& Trainer, const AActor& TrainedActor)
{
	const int32 Seat = FRTSPlayers::GetOwningPlayerOfActor(&TrainedActor);
#if RTS_WITH_MAP_TESTS
	if (FRTSNetSmokeFight::LoadDrive())
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LOAD_TRAINED seat=%d unit=%s"), Seat, *TrainedActor.GetName());
	}
#endif
	if (Seat == FRTSMatchSlots::Guest)
	{
		if (auto* Smoke = Get(&Trainer))
		{
			++(FRTSControllerBinding::ReadOnly(&Trainer) ? Smoke->GuestSimulation : Smoke->CompletedJobs);
		}
	}
}
