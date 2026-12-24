#include "CoopAttackMarker.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "../Hud/CoopHudModel.h"
#include "../../Enemy/Scripts/CoopEnemySources.h"
#include "RTS_Survival/GameUI/MiniMap/CustomIcons/MinimapIconTypes.h"

namespace CoopAttackMarkerTests
{
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	FCoopDeparture Column(const ECoopSource Kind, const uint64 Ticket, const uint64 Boss = 0)
	{
		FCoopDeparture Departure;
		Departure.Kind = Kind;
		Departure.Source = TEXT("Source");
		Departure.Seat = 1;
		Departure.Tickets = {Ticket};
		if (Boss)
		{
			Departure.Tickets.Add(Boss);
		}
		Departure.Boss = Boss;
		return Departure;
	}

	/** @brief Stand in for claims and actors: a column lives while any of its tickets does. */
	TArray<FCoopRow> Sample(FCoopAttackMarkers& Markers, const TSet<uint64>& Living)
	{
		TArray<FCoopRow> Rows;
		Markers.Sample([&Living](FCoopAttackGroup& Group)
		{
			Group.Track.bPresent = Group.Tickets.ContainsByPredicate([&Living](const uint64 Ticket)
			{
				return Living.Contains(Ticket);
			});
			Group.Track.Location = FVector(-1000. * Group.Tickets[0], 0., 0.);
			return Group.Track.bPresent;
		}, Rows);
		return Rows;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopAttackMarkerArt, "RTS.Coop.Berlin.AttackMarkers.Art", CoopAttackMarkerTests::Flags)

bool FCoopAttackMarkerArt::RunTest(const FString& Parameters)
{
	using namespace CoopAttackMarkerTests;
	using EIcon = EMinimapIconType;
	const auto Check = [this](const ECoopGroupIcon Icon, const EIcon Heading, const EIcon Badge)
	{
		const auto Art = FCoopGroupArt::Of(uint32(Icon));
		TestTrue(TEXT("Solo icon pair"), Art.Heading == Heading && Art.Badge == Badge);
	};
	Check(ECoopGroupIcon::Rail, EIcon::None, EIcon::Train);
	Check(ECoopGroupIcon::Battalion, EIcon::None, EIcon::HeavyTankBattalion);
	Check(ECoopGroupIcon::Boss, EIcon::None, EIcon::EnemyBoss);
	Check(ECoopGroupIcon::Wave, EIcon::IncomingWave, EIcon::IncomingWaveBadge);
	Check(ECoopGroupIcon::Runners, EIcon::IncomingWave, EIcon::IncomingWaveBadge);
	TestTrue(TEXT("Train"), FCoopAttackMarkers::IconOf(ECoopSource::Rail) == ECoopGroupIcon::Rail);
	TestTrue(TEXT("Reichstag wave"), FCoopAttackMarkers::IconOf(ECoopSource::Repeat) == ECoopGroupIcon::Wave);
	TestTrue(TEXT("Heavy tanks"), FCoopAttackMarkers::IconOf(ECoopSource::Muster) == ECoopGroupIcon::Battalion);
	for (const auto Silent : {ECoopSource::Sortie, ECoopSource::Ground, ECoopSource::Air, ECoopSource::Trained, ECoopSource::Post})
	{
		TestFalse(TEXT("Unmarked source"), FCoopAttackMarkers::IconOf(Silent).IsSet());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopAttackMarkerSlots, "RTS.Coop.Berlin.AttackMarkers.Slots", CoopAttackMarkerTests::Flags)

bool FCoopAttackMarkerSlots::RunTest(const FString& Parameters)
{
	using namespace CoopAttackMarkerTests;
	constexpr int32 Shown = FCoopAttackMarkers::Count;
	FCoopAttackMarkers Markers;
	TSet<uint64> Living;
	for (uint64 Ticket = 1; Ticket <= Shown; ++Ticket)
	{
		Markers.Add(Column(ECoopSource::Rail, Ticket));
		Living.Add(Ticket);
	}
	constexpr uint64 Waiting = Shown + 1;
	Markers.Add(Column(ECoopSource::Repeat, Waiting));
	Living.Add(Waiting);
	auto Rows = Sample(Markers, Living);
	TestEqual(TEXT("Full pool, one waits"), Rows.Num(), Shown);
	for (int32 Index = 0; Index < Rows.Num(); ++Index)
	{
		TestTrue(TEXT("Stable public slot"), Rows[Index].Valid() && Rows[Index].Id == FCoopAttackMarkers::First + Index
			&& Rows[Index].Fields[FCoopRow::Policy] == 0 && Rows[Index].Fields[FCoopRow::Icon] == uint32(ECoopGroupIcon::Rail));
	}
	constexpr uint64 Lost = 3;
	Living.Remove(Lost);
	Rows = Sample(Markers, Living);
	const uint32 Slot = FCoopAttackMarkers::First + Lost - 1;
	if (not TestEqual(TEXT("One removal, full pool again"), Rows.Num(), Shown + 1))
	{
		return false;
	}
	TestTrue(TEXT("Removal first"), Rows[0].Kind == ECoopRow::Remove && Rows[0].Id == Slot && Rows[0].Valid());
	TestTrue(TEXT("Waiting column takes the slot"), Rows.Last().Kind == ECoopRow::Marker && Rows.Last().Id == Slot
		&& Rows.Last().Fields[FCoopRow::Icon] == uint32(ECoopGroupIcon::Wave));
	// The busiest match: every runner, cellar, patrol and column row in one snapshot for a returning player.
	FCoopMissionJournal Journal;
	TestTrue(TEXT("Match row"), Journal.Put({ECoopRow::Match, 1, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}}));
	constexpr uint32 Second = 1000;
	for (uint32 Id = 1; Id < FCoopAttackMarkers::First; ++Id)
	{
		// Each kind keeps its own lower limit and refuses the rest. The journal needs every stage to commit a step.
		Journal.Put({ECoopRow::Stage, Id, {0, Id, 1, 0, 1, 1, 0, 0}});
		Journal.Put({ECoopRow::Objective, Id, {1, Id, 1, 0, 1, 1, 0, 0}});
		Journal.Put({ECoopRow::Timer, Id, {0, 0, Second, 0, Second, 0, Second}});
		TestTrue(TEXT("Lower ranges"), Journal.Put({ECoopRow::Marker, Id, {0, 1, 1, 1, 1, 0, 0, 0, 0, 0}}));
	}
	for (const auto& Row : Rows)
	{
		if (Row.Kind == ECoopRow::Remove)
		{
			Journal.Remove(ECoopRow::Marker, Row.Id);
			continue;
		}
		TestTrue(TEXT("Journal accepts the pool"), Journal.Put(Row));
	}
	constexpr int32 Busiest = 1 + 16 + 64 + 32 + CoopMissionWire::LastAttackMarker;
	TestEqual(TEXT("Every row in use"), Journal.Rows().Num(), Busiest);
	CoopMissionWire::FParts Parts;
	TestTrue(TEXT("Step"), Journal.Flush(1, Parts));
	Parts.Reset();
	TestTrue(TEXT("Return snapshot"), Journal.Full(Parts));
	FCoopMissionReader Guest;
	for (const auto& Part : Parts)
	{
		Guest.Receive(Part);
	}
	TestTrue(TEXT("Same rows after a return"), Guest.Rows().OrderIndependentCompareEqual(Journal.Rows()));
	const auto Removals = Sample(Markers, {});
	TestEqual(TEXT("Every column gone"), Removals.Num(), Shown);
	TestTrue(TEXT("Nothing left"), Sample(Markers, {}).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopAttackMarkerRows, "RTS.Coop.Berlin.AttackMarkers.Rows", CoopAttackMarkerTests::Flags)

bool FCoopAttackMarkerRows::RunTest(const FString& Parameters)
{
	using namespace CoopAttackMarkerTests;
	FCoopAttackMarkers Markers;
	constexpr uint64 Escort = 1;
	constexpr uint64 Tank = 2;
	Markers.Add(Column(ECoopSource::Rail, Escort, Tank));
	Markers.Add(Column(ECoopSource::Sortie, Escort));
	auto Rows = Sample(Markers, {Escort, Tank});
	if (not TestEqual(TEXT("Column and its heavy tank only"), Rows.Num(), 2))
	{
		return false;
	}
	TestEqual(TEXT("Train"), Rows[0].Fields[FCoopRow::Icon], uint32(ECoopGroupIcon::Rail));
	TestEqual(TEXT("Heavy tank"), Rows[1].Fields[FCoopRow::Icon], uint32(ECoopGroupIcon::Boss));
	Rows = Sample(Markers, {Escort});
	TestTrue(TEXT("Train outlives the tank"), Rows.Num() == 2 && Rows[0].Kind == ECoopRow::Remove
		&& Rows[1].Fields[FCoopRow::Icon] == uint32(ECoopGroupIcon::Rail));

	FCoopPatrolMarker Track;
	Track.bPresent = true;
	Track.Heading = -90.f;
	Track.Location = FVector(-3116., 33960., 0.);
	const auto Runners = FCoopAttackMarkers::Row(FCoopAttackMarkers::RunnerId, ECoopGroupIcon::Runners,
		EBerlinStage::StopRunners, Track);
	TestTrue(TEXT("Runner row"), Runners.Valid() && Runners.Fields[FCoopRow::OwnerStage] == uint32(EBerlinStage::StopRunners));
	TestTrue(TEXT("Metre steps west and east"), int32(Runners.Fields[FCoopRow::X]) == -3100 && int32(Runners.Fields[FCoopRow::Y]) == 34000);
	TestTrue(TEXT("Runner range"), FCoopAttackMarkers::IsGroup(Runners.Id) && not FCoopPatrolMarker::IsGroup(Runners.Id));
	TestFalse(TEXT("Patrol range excluded"), FCoopAttackMarkers::IsGroup(CoopMissionWire::LastPatrolMarker));
	constexpr uint32 Beyond = CoopMissionWire::LastAttackMarker + 1;
	TestFalse(TEXT("Range ends"), FCoopAttackMarkers::IsGroup(Beyond)
		|| FCoopAttackMarkers::Row(Beyond, ECoopGroupIcon::Rail, EBerlinStage::None, Track).Valid());

	FCoopMissionCodec Packet;
	Packet.Revision = 1;
	Packet.Transaction = 1;
	Packet.Rows = {Runners, Rows[1]};
	CoopMissionWire::FParts Parts;
	FCoopMissionCodec Restored;
	uint8 Part = 0;
	uint8 Total = 0;
	if (not TestTrue(TEXT("Wire"), Packet.Encode(Parts) && Parts.Num() == 1
		&& FCoopMissionCodec::Decode(Parts[0], Restored, Part, Total) && Restored.Rows == Packet.Rows))
	{
		return false;
	}
	FCoopMissionPicture Picture;
	Picture.Persistent = MoveTemp(Restored.Rows);
	FCoopHudModel Guest;
	Guest.Apply(Picture);
	TestTrue(TEXT("Guest shows both"), Guest.Markers.Contains(Runners.Id) && Guest.Markers.Contains(Rows[1].Id));
	Track.bPresent = false;
	const auto Gone = FCoopAttackMarkers::Row(FCoopAttackMarkers::RunnerId, ECoopGroupIcon::Runners,
		EBerlinStage::StopRunners, Track);
	TestTrue(TEXT("Runner removal"), Gone.Valid() && Gone.Kind == ECoopRow::Remove);
	return true;
}
#endif
