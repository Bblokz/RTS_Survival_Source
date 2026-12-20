#include "CoopPatrolMarker.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "../Hud/CoopHudModel.h"
#include "../../Enemy/Scripts/CoopEnemySources.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopBerlinPatrolRows, "RTS.Coop.Berlin.Patrol.Markers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopBerlinPatrolRows::RunTest(const FString& Parameters)
{
	FCoopMissionPicture Picture;
	FCoopPatrolMarker Marker;
	Marker.Location = FVector(-3116., 33915., 0.);
	Marker.Heading = -90.f;
	Marker.bPresent = true;
	for (uint32 Index = 0; Index < FCoopPatrolMarker::Count; ++Index)
	{
		const auto Row = Marker.Row(Index);
		TestTrue(TEXT("Public group row"), Row.Valid() && Row.Fields[FCoopRow::Policy] == 0);
		TestEqual(TEXT("Signed west coordinate"), int32(Row.Fields[FCoopRow::X]), int32(Marker.Location.X));
		const float Yaw = FRotator::DecompressAxisFromShort(uint16(Row.Fields[FCoopRow::Label]));
		TestTrue(TEXT("Heading survives compression"), FMath::IsNearlyZero(FRotator::NormalizeAxis(Yaw - Marker.Heading)));
		Picture.Persistent.Add(Row);
	}
	TestFalse(TEXT("Cellar and runner range excluded"), FCoopPatrolMarker::IsGroup(CoopBerlin::MaxRunners));
	TestFalse(TEXT("No fifth group"), Marker.Row(FCoopPatrolMarker::Count).Valid());
	FCoopMissionCodec Packet;
	constexpr uint32 InitialRevision = 1;
	Packet.Revision = InitialRevision;
	Packet.Transaction = InitialRevision;
	Packet.Rows = Picture.Persistent;
	CoopMissionWire::FParts Parts;
	if (not TestTrue(TEXT("Encode patrols"), Packet.Encode(Parts) && Parts.Num() == 1))
	{
		return false;
	}
	FCoopMissionCodec Restored;
	uint8 Part = 0;
	uint8 Count = 0;
	if (not TestTrue(TEXT("Decode group IDs and positions"), FCoopMissionCodec::Decode(Parts[0], Restored, Part, Count)
		&& Restored.Rows == Picture.Persistent))
	{
		return false;
	}
	FCoopHudModel Host;
	FCoopHudModel Guest;
	constexpr uint8 HostSeat = 1;
	constexpr uint8 GuestSeat = 2;
	Host.Apply(Picture, HostSeat);
	Picture.Persistent = MoveTemp(Restored.Rows);
	Guest.Apply(Picture, GuestSeat);
	TestEqual(TEXT("Distinct group rows"), Host.Markers.Num(), int32(FCoopPatrolMarker::Count));
	TestTrue(TEXT("Same rows on return"), Guest.Markers.OrderIndependentCompareEqual(Host.Markers));
	TArray<TWeakObjectPtr<AActor>> Empty;
	Marker.Sample(Empty);
	const auto Removal = Marker.Row(FCoopPatrolMarker::AirIndex);
	TestTrue(TEXT("Last loss removes air group"), Removal.Valid() && Removal.Kind == ECoopRow::Remove);
	Picture.Persistent.Pop();
	Guest.Apply(Picture, GuestSeat);
	TestFalse(TEXT("Absent group disappears"), Guest.Markers.Contains(Removal.Id));
	TestEqual(TEXT("Ground groups remain"), Guest.Markers.Num(), int32(CoopBerlin::PatrolCount));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopBerlinPadCompletion, "RTS.Coop.Berlin.Patrol.PadCompletion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopBerlinPadCompletion::RunTest(const FString& Parameters)
{
	FCoopScriptJob Job;
	Job.Spec.Kind = ECoopSource::Air;
	Job.bAllPadsLaunched = true;
	constexpr uint64 Ticket = 1;
	Job.Batch.Add(Ticket);
	TestFalse(TEXT("Allow the landing to finish"), Job.WaitingForAirCompletion());
	Job.Batch.Reset();
	TestTrue(TEXT("Protect the next load until AirFinished"), Job.WaitingForAirCompletion());
	Job.bAllPadsLaunched = false;
	TestFalse(TEXT("Completed load releases pads"), Job.WaitingForAirCompletion());
	return true;
}
#endif
