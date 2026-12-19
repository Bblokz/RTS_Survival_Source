#include "RTSSlotSession.h"
#include "RTSPlayerStatesSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "RTS_Survival/Game/Net/Lobby/RTSLobbyService.h"
#include "RTS_Survival/Game/Net/Start/RTSStartWire.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

namespace RTSSlotSession
{
	bool Configure(UWorld& World, FRTSMatchSlots& Slots)
	{
		const auto* const Service = URTSLobbyService::Active(&World);
		if (World.URL.HasOption(TEXT("RTSCoop")))
		{
			const auto* const Setup = URTSLobbyService::Frozen(&World);
			return Service && Setup && Setup->Legal() && Slots.Configure(*Setup, Service->Revision(),
				Service->Hosting() ? FRTSMatchSlots::Host : FRTSMatchSlots::Guest);
		}
#if RTS_WITH_MAP_TESTS
		FString Run;
		FString Scenario;
		FParse::Value(FCommandLine::Get(), TEXT("M3Case="), Scenario);
		if (not Service && FParse::Value(FCommandLine::Get(), TEXT("NetSmokeRunId="), Run) && not Run.IsEmpty()
			&& not Scenario.StartsWith(TEXT("Lobby")))
		{
			return Slots.ConfigureSmoke(World.GetNetMode() == NM_Client ? FRTSMatchSlots::Guest : FRTSMatchSlots::Host,
				Scenario != TEXT("Slots"));
		}
#endif
		return false;
	}
}

bool FRTSSlotSession::Install(UWorld& World, const uint32 InGeneration)
{
	auto* const Table = World.GetSubsystem<URTSPlayerStatesSubsystem>();
	FRTSMatchSlots Slots;
	if (Token || not Table || not RTSSlotSession::Configure(World, Slots))
	{
		return false;
	}
	Generation = InGeneration;
	Token = Table->InstallMatch(MoveTemp(Slots), Generation);
	return Token != 0;
}

bool FRTSSlotSession::Admit(APlayerController& Controller, const bool bHostSeat) const
{
	const auto* const World = Controller.GetWorld();
	auto* const Table = World ? World->GetSubsystem<URTSPlayerStatesSubsystem>() : nullptr;
	return Table && Table->OwnsMatch(Token)
		&& Table->Admit(bHostSeat ? FRTSMatchSlots::Host : FRTSMatchSlots::Guest, Controller, Generation);
}

bool FRTSSlotSession::Prepare(UWorld& World, FRTSStartWire& Body) const
{
	const auto* const Table = World.GetSubsystem<URTSPlayerStatesSubsystem>();
	const auto* const Slots = URTSPlayerStatesSubsystem::Match(&World);
	if (not Slots || not Table->OwnsMatch(Token) || Slots->Viewer() != FRTSMatchSlots::Host)
	{
		return false;
	}
	Slots->WriteTable(Body);
	return true;
}

bool FRTSSlotSession::Receive(UWorld& World, const FRTSStartWire& Body, FRTSStartWire* Reply, AActor* Endpoint) const
{
	const auto* const Table = World.GetSubsystem<URTSPlayerStatesSubsystem>();
	auto* const Slots = URTSPlayerStatesSubsystem::Match(&World);
	if (not Slots || not Table->OwnsMatch(Token))
	{
		return false;
	}
	if (not Reply)
	{
		return Slots->Binding(FRTSMatchSlots::Guest)->CanAttach(Generation) && Slots->AcceptApplied(Body);
	}
	auto* const Guest = Cast<APlayerController>(Endpoint);
	return IsValid(Guest) && Guest->IsLocalController() && Guest->GetWorld() == &World
		&& Slots->ApplyTable(Body, *Reply) && Admit(*Guest, false);
}

bool FRTSSlotSession::Ready(const UWorld* World) const
{
	const auto* const Slots = URTSPlayerStatesSubsystem::Match(World);
	return Slots && World->GetSubsystem<URTSPlayerStatesSubsystem>()->OwnsMatch(Token) && Slots->Agreed();
}

bool FRTSSlotSession::Activate(UWorld& World) const
{
	return Ready(&World) && World.GetSubsystem<URTSPlayerStatesSubsystem>()->ActivateMatch();
}

void FRTSSlotSession::Shutdown(UWorld* World)
{
	if (auto* const Table = World ? World->GetSubsystem<URTSPlayerStatesSubsystem>() : nullptr)
	{
		Table->ReleaseMatch(Token);
	}
	Token = 0;
}
