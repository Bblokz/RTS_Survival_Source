#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "IpConnection.h"
#include "IpNetDriver.h"
#include "Sound/SoundWave.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventWire.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetTankVelocityTest, "RTS.Net.Events.TankAudio.DrawnVelocity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetTankVelocityTest::RunTest(const FString&)
{
	auto* const Tank = NewObject<ATrackedTankMaster>();
	auto* const TankRoot = NewObject<USceneComponent>(Tank);
	if (not TestTrue(TEXT("Kinematic root"), Tank->SetRootComponent(TankRoot)))
	{
		return false;
	}
	const FVector DrawnVelocity(-220., 40., 5.);
	TankRoot->ComponentVelocity = DrawnVelocity;
	TestEqual(TEXT("Standalone keeps pawn movement"), Tank->GetVelocity(), Tank->APawn::GetVelocity());
	Tank->bM_NetTankClient = true;
	TestEqual(TEXT("Guest follows drawn motion"), Tank->GetVelocity(), DrawnVelocity);
	TankRoot->ComponentVelocity = FVector::ZeroVector;
	TestEqual(TEXT("Guest returns to idle"), Tank->GetVelocity(), FVector::ZeroVector);
	return true;
}

namespace RTSNetTankAudioTests
{
	bool RoundTripEngineStart(FRTSNetEvent& Received)
	{
		constexpr uint64 TankId = 42;
		constexpr uint8 UnusedParam = 0;
		constexpr int32 GenerationBytes = 1;
		FRTSNetEvent Sent;
		Sent.Type = ERTSNetEventType::OneShot;
		Sent.Address.Kind = ERTSNetAddressKind::Pawn;
		Sent.Address.Id = TankId;
		FRTSNetEventBytes Writer(Sent);
		Writer.Put(uint8(ERTSNetOneShot::EngineStart));
		Writer.Put(UnusedParam);
		if (not Writer.Point(FVector::ZeroVector))
		{
			return false;
		}

		FRTSNetBatchHeader Header;
		Header.EntryCount = 1;
		Header.EntryKind = uint8(Sent.BatchKind());
		TArray<uint8> Bytes;
		Bytes.SetNumZeroed(GenerationBytes + FRTSNetEventWire::MaxEntryBytes);
		const int32 Written = FRTSNetEventWire::Write(Sent, Header.HostStampMs, Bytes.GetData() + GenerationBytes);
		if (Written <= 0)
		{
			return false;
		}
		Bytes.SetNum(GenerationBytes + Written);
		TArray<FRTSNetEvent> Events;
		if (FRTSNetEventWire::Read(Header, Bytes, Events) != ERTSNetEventRead::Ok || Events.Num() != Header.EntryCount)
		{
			return false;
		}
		Received = Events[0];
		return Received.Type == Sent.Type && Received.Address.Key() == Sent.Address.Key();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetEngineStartTest, "RTS.Net.Events.TankAudio.EngineStart",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetEngineStartTest::RunTest(const FString&)
{
	FRTSNetEvent Received;
	if (not TestTrue(TEXT("Pawn one-shot round trip"), RTSNetTankAudioTests::RoundTripEngineStart(Received)))
	{
		return false;
	}
	UWorld* const World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("Preview world"), World))
	{
		return false;
	}
	auto* const Tank = NewObject<ATrackedTankMaster>(World->PersistentLevel.Get());
	auto* const Audio = NewObject<UAudioComponent>(Tank);
	auto* const GasSound = NewObject<USoundWave>(Tank);
	Tank->M_EngineGasSoundComponent = Audio;
	Tank->M_EngineGasSound = GasSound;

	FRTSNetEventPlayArgs Args;
	Args.World = World;
	Args.Target = Tank;
	Args.Event = &Received;
	Args.Body = Received.Body;
	Args.NumBytes = Received.Size;
	FRTSNetEventPlayers::Play(Args);
	TestNull(TEXT("Standalone ignores replay"), Audio->GetSound());

	// The driver derives client mode from ServerConnection. No socket or gameplay startup is needed.
	auto* const Driver = NewObject<UIpNetDriver>();
	Driver->ServerConnection = NewObject<UIpConnection>(Driver);
	World->SetNetDriver(Driver);
	Args.bEndStateOnly = true;
	FRTSNetEventPlayers::Play(Args);
	TestNull(TEXT("End state skips transient audio"), Audio->GetSound());
	Args.bEndStateOnly = false;
	FRTSNetEventPlayers::Play(Args);
	TestTrue(TEXT("Guest player selects the tank gas sound"), Audio->GetSound() == GasSound);
	World->SetNetDriver(nullptr);
	Driver->ServerConnection = nullptr;
	World->DestroyWorld(false);
	return true;
}

#endif
