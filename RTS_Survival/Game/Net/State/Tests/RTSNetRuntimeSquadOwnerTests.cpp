#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "../RTSNetClientSquads.h"
#include "../../Orders/RTSOrderSession.h"
#include "../../Start/RTSMatchStart.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopMatchContext.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetRuntimeSquadOwnerTest, "RTS.Net.Squads.RuntimeControllerOwner",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetRuntimeSquadOwnerTest::RunTest(const FString&)
{
	UWorld* const World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("Preview world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};

	ASquadController* const Squad = World->SpawnActor<ASquadController>();
	if (not TestNotNull(TEXT("Replicated controller fixture"), Squad))
	{
		return false;
	}
	constexpr int32 Host = FRTSMatchSlots::Host;
	constexpr int32 Guest = FRTSMatchSlots::Guest;
	constexpr uint32 SquadId = 7;
	constexpr uint64 ControllerGuid = 42;
	FRTSNetRosterSquadState State;
	State.SquadId = SquadId;
	State.Key.NetId = ControllerGuid;
	State.bHasIdentity = true;
	State.OwningPlayer = Guest;

	FRTSNetClientSquads Client;
	Client.M_SquadRows.Add(SquadId);
	auto Match = MakeShared<FRTSMatchStart>();
	Match->Orders = MakeShared<FRTSOrderSession>();
	Match->Coop = MakeShared<FCoopMatchContext>(*Match);
	TestNull(TEXT("Wait for the RTS component"), Client.CacheRuntimeSquad(*Squad, State, &Match.Get()));
	TestNull(TEXT("Unready controller stays uncached"), Client.FindSquadActor(SquadId));

	auto* const Component = NewObject<URTSComponent>(Squad);
	Squad->AddInstanceComponent(Component);
	Component->SetOwningPlayerRuntime(Host);
	TestEqual(TEXT("Controller starts on host"), FRTSPlayers::GetOwningPlayerOfActor(Squad), Host);
	Client.CacheRuntimeSquad(*Squad, State, &Match.Get());
	TestEqual(TEXT("Roster precedes binding"), FRTSPlayers::GetOwningPlayerOfActor(Client.FindSquadActor(SquadId)), Guest);

	const FRTSNetAddress Address{ControllerGuid, ERTSNetAddressKind::Pawn};
	Match->Orders->Resolver.Bindings.FindOrAdd(Address.Key()).Owner = Host;
	Client.M_SquadRows.FindChecked(SquadId).Squad.Reset();
	Client.CacheRuntimeSquad(*Squad, State, &Match.Get());
	TestEqual(TEXT("Newer binding wins on roster replay"), FRTSPlayers::GetOwningPlayerOfActor(Squad), Host);

	Match->Coop.Reset();
	Match->Orders->Resolver.Bindings.Reset();
	Client.M_SquadRows.FindChecked(SquadId).Squad.Reset();
	Client.CacheRuntimeSquad(*Squad, State, &Match.Get());
	TestEqual(TEXT("Other modes keep existing owner"), FRTSPlayers::GetOwningPlayerOfActor(Squad), Host);
	return true;
}

#endif
