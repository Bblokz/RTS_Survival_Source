#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "UObject/UnrealType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientEvents.h"
#include "RTS_Survival/Behaviours/Derived/BehaviourVehicleStunned/BehVehicleStunned.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventWire.h"
#include "RTS_Survival/Game/Net/Events/RTSNetFeedback.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetFeedbackTests, "RTS.Net.Events.BehaviourFeedback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetFeedbackTests::RunTest(const FString& Parameters)
{
	FRTSFeedbackCatalog Catalog;
	const auto* Defaults = GetDefault<UBehVehicleStunned>();
	const FString Path = Defaults->GetClass()->GetPathName();
	FRTSNetEvent Event;
	Event.Type = ERTSNetEventType::BehaviourFeedback;
	constexpr uint64 PawnId = 42;
	Event.Address.Id = PawnId;
	FRTSNetEventBytes Writer(Event);
	Writer.Put(FRTSFeedbackCatalog::Identity(Path), sizeof(uint64));
	Writer.Put(0, sizeof(uint64));
	TestTrue(TEXT("cosmetic"), Event.Priority() == ERTSNetPriority::Cosmetic);
	TestEqual(TEXT("expires in milliseconds"), Event.LifetimeMs(), 1500u);
	TestTrue(TEXT("valid cue"), FRTSNetEventWire::Valid(Event));
	TestNull(TEXT("unknown class cannot play"), Catalog.Resolve(Event));
	Catalog.Learn(Path);
	TestTrue(TEXT("reliable class hint unlocks held cue"), Catalog.Resolve(Event) == Defaults);
	--Event.Size;
	TestFalse(TEXT("truncated"), FRTSNetEventWire::Valid(Event));
	TestNull(TEXT("short body cannot play"), Catalog.Resolve(Event));
	Event.Size += 2;
	TestFalse(TEXT("wrong size"), FRTSNetEventWire::Valid(Event));
	--Event.Size;
	Event.Body[sizeof(uint64)] = 1;
	TestNull(TEXT("unexpected component template"), Catalog.Resolve(Event));
	FMemory::Memzero(Event.Body);
	TestFalse(TEXT("missing class identity"), FRTSNetEventWire::Valid(Event));
	const FString WrongPath = UObject::StaticClass()->GetPathName();
	Catalog.Learn(WrongPath);
	FRTSNetEventBytes Wrong(Event);
	Wrong.Put(FRTSFeedbackCatalog::Identity(WrongPath), sizeof(uint64));
	Wrong.Put(0, sizeof(uint64));
	TestNull(TEXT("unrelated class"), Catalog.Resolve(Event));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetFeedbackPlayoutTest, "RTS.Net.Events.FeedbackPlayout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetFeedbackPlayoutTest::RunTest(const FString& Parameters)
{
	FRTSNetClientEvents Client;
	FRTSNetBatchHeader Header;
	Header.EntryKind = uint8(ERTSNetBatchEntryKind::Events);
	Header.EntryCount = 1;
	Header.HostStampMs = 1000;
	constexpr uint8 Generation = 9;
	const TArray<uint8> Bytes = {Generation, 20, 0, 0x89, 0x03, 1, 2, 3, 4, 5, 6, 7, 8, 0, 0, 0, 0, 0, 0, 0, 0};
	bool bLoading = true;
	int32 Displays = 0;
	const auto Resolve = [&bLoading](const FRTSNetEvent&)
	{
		FRTSNetEventTarget Target;
		Target.bWait = bLoading;
		return Target;
	};
	const auto Play = [&Displays](const FRTSNetEvent&, AActor*, float, bool)
	{
		++Displays;
	};
	FRTSNetEventPlayout View{1., Resolve, Play};
	TestTrue(TEXT("admitted"), Client.Receive(Header, Bytes, View, Generation) == ERTSNetEventRead::Ok);
	Client.Receive(Header, Bytes, View, Generation);
	Client.Draw(View);
	TestEqual(TEXT("wait for class"), Displays, 0);
	bLoading = false;
	View.RenderSeconds = 1.2;
	Client.Draw(View);
	TestEqual(TEXT("duplicate packet played once"), Displays, 1);
	++Header.BatchNumber;
	bLoading = true;
	Client.Receive(Header, Bytes, View, Generation);
	FRTSNetEvent Feedback;
	Feedback.Type = ERTSNetEventType::BehaviourFeedback;
	constexpr double PastLifetimeSeconds = 0.1;
	View.RenderSeconds = (Header.HostStampMs + Feedback.LifetimeMs()) * 0.001 + PastLifetimeSeconds;
	Client.Draw(View);
	TestEqual(TEXT("unknown class expires"), Client.Expired, int64(1));
	++Header.BatchNumber;
	Header.HostStampMs = 1500;
	Client.Receive(Header, Bytes, View, Generation);
	Client.Reset(View);
	bLoading = false;
	Client.Draw(View);
	TestEqual(TEXT("no replay after reset"), Displays, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetSquadFeedbackTest, "RTS.Net.Events.SquadFeedback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetSquadFeedbackTest::RunTest(const FString& Parameters)
{
	UWorld* const World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("preview world"), World))
	{
		return false;
	}
	// Defer the controller because its gameplay components come from the squad Blueprint.
	auto* const Squad = World->SpawnActorDeferred<ASquadController>(ASquadController::StaticClass(), FTransform::Identity);
	auto* const RosterProperty = FindFProperty<FArrayProperty>(ASquadController::StaticClass(), TEXT("M_TSquadUnits"));
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* const Flank = World->SpawnActor<ASquadUnit>(SpawnParams);
	auto* const Middle = World->SpawnActor<ASquadUnit>(SpawnParams);
	auto* const Rear = World->SpawnActor<ASquadUnit>(SpawnParams);
	if (not TestTrue(TEXT("squad fixtures"), Squad && RosterProperty && Flank && Middle && Rear))
	{
		World->DestroyWorld(false);
		return false;
	}

	TestNull(TEXT("wait for roster instead of showing at controller"), FRTSNetFeedback::GuestAttachment(Squad));
	auto& Roster = *RosterProperty->ContainerPtrToValuePtr<TArray<ASquadUnit*>>(Squad);
	Flank->SetIsHostDrivenPuppet(true);
	Middle->SetIsHostDrivenPuppet(true);
	Rear->SetIsHostDrivenPuppet(true);
	Roster.Add(Flank);
	Roster.Add(Middle);
	Roster.Add(Rear);
	constexpr double DistanceFromSpawnCm = 5000.;
	constexpr double SpacingCm = 200.;
	Flank->SetActorLocation(FVector(DistanceFromSpawnCm - SpacingCm, 0., 0.));
	Middle->SetActorLocation(FVector(DistanceFromSpawnCm, 0., 0.));
	Rear->SetActorLocation(FVector(DistanceFromSpawnCm + SpacingCm, 0., 0.));
	TestTrue(TEXT("attach at moved squad centre"), FRTSNetFeedback::GuestAttachment(Squad) == Middle);
	Middle->SetActorHiddenInGame(true);
	Flank->SetActorHiddenInGame(true);
	TestTrue(TEXT("only visible soldier"), FRTSNetFeedback::GuestAttachment(Squad) == Rear);
	Rear->SetActorHiddenInGame(true);
	TestNull(TEXT("hidden squad has no attachment"), FRTSNetFeedback::GuestAttachment(Squad));
	Roster.Reset();
	World->DestroyWorld(false);
	return true;
}

#endif
