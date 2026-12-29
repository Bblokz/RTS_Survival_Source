// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "IpConnection.h"
#include "IpNetDriver.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventWire.h"
#include "RTS_Survival/Units/Tanks/MoveStartSmoke/MoveStartSmoke.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"

namespace RTSNetTankAudioTests
{
	bool RoundTripEngineStart(FRTSNetEvent& Received);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetMoveStartSmokeTest, "RTS.MoveStartSmoke.Network.EngineStart",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetMoveStartSmokeTest::RunTest(const FString&)
{
	FRTSNetEvent Received;
	if (not TestTrue(TEXT("Existing engine packet"), RTSNetTankAudioTests::RoundTripEngineStart(Received)))
	{
		return false;
	}
	UWorld* const World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("Preview world"), World))
	{
		return false;
	}
	auto* const Vehicle = NewObject<ATrackedTankMaster>(World->PersistentLevel.Get());
	int32 Starts = 0;
	TGuardValue<TFunction<void(const ATrackedTankMaster&)>> Observe(UMoveStartSmoke::ObserveStart,
		[Vehicle, &Starts](const ATrackedTankMaster& Source)
		{
			Starts += &Source == Vehicle ? 1 : 0;
		});
	Vehicle->PlayEngineGasSoundEffect();
	TestEqual(TEXT("Local start without sound"), Starts, 1);
	FRTSNetEventPlayArgs Args;
	Args.World = World;
	Args.Target = Vehicle;
	Args.Event = &Received;
	Args.Body = Received.Body;
	Args.NumBytes = Received.Size;
	FRTSNetEventPlayers::Play(Args);
	TestEqual(TEXT("Host ignores replay"), Starts, 1);

	auto* const Driver = NewObject<UIpNetDriver>();
	Driver->ServerConnection = NewObject<UIpConnection>(Driver);
	World->SetNetDriver(Driver);
	Args.bEndStateOnly = true;
	FRTSNetEventPlayers::Play(Args);
	TestEqual(TEXT("End state skips transient smoke"), Starts, 1);
	Args.bEndStateOnly = false;
	Args.LateSeconds = MoveStartSmokeRules::StartWindowSeconds;
	FRTSNetEventPlayers::Play(Args);
	TestEqual(TEXT("Late replay skips smoke"), Starts, 1);
	Args.LateSeconds = 0.f;
	FRTSNetEventPlayers::Play(Args);
	TestEqual(TEXT("Fresh guest start without sound"), Starts, 2);
	World->SetNetDriver(nullptr);
	Driver->ServerConnection = nullptr;
	World->DestroyWorld(false);
	return true;
}

#endif
