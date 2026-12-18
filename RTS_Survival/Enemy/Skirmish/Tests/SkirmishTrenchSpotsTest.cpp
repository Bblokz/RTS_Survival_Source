#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishTrenchSpots.h"

namespace SkirmishTrenchSpotsTest
{
	FSkirmishTrenchSpot MakeSpot(const int64 PointId, const FVector& Location, const bool bIsFreeGun)
	{
		FSkirmishTrenchSpot Spot;
		Spot.Point.PointId = PointId;
		Spot.Point.Location = Location;
		Spot.bIsFreeEmplacement = bIsFreeGun;
		return Spot;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishTrenchSpotsOrderTest, "RTS.Skirmish.TrenchSpots.GunsFirst",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkirmishTrenchSpotsOrderTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishTrenchSpotsTest;
	const FVector Squad(0, 0, 0);
	const FVector Threat(0, 3000, 0);
	// The gun lies further from the squad than both plain spots, and still comes first.
	TArray<FSkirmishTrenchSpot> Spots = {
		MakeSpot(1, FVector(100, 1000, 0), false),
		MakeSpot(2, FVector(900, 1000, 0), true),
		MakeSpot(3, FVector(300, 1000, 0), false)
	};
	SkirmishTrenchSpots::SortGunsFirst(Spots, Squad);
	TestEqual(TEXT("free gun first"), Spots[0].Point.PointId, static_cast<int64>(2));
	TestEqual(TEXT("then nearest plain spot"), Spots[1].Point.PointId, static_cast<int64>(1));
	const TArray<float> Ranges = {2500.f, 2500.f, 2500.f};
	const TArray<int32> Assignment = SkirmishTrenchSpots::AssignSpotsToSoldiers(Spots, Ranges, Threat);
	TestEqual(TEXT("first soldier takes the gun"), Assignment[0], 0);
	TestTrue(TEXT("every soldier got a spot"), not Assignment.Contains(INDEX_NONE));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishTrenchSpotsRangeTest, "RTS.Skirmish.TrenchSpots.RangeAndSpread",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkirmishTrenchSpotsRangeTest::RunTest(const FString& Parameters)
{
	using namespace SkirmishTrenchSpotsTest;
	const FVector Threat(0, 3000, 0);
	// Spot 1 is 2000 from the threat, spot 2 is 4000 from it, spot 3 is 2863 from it but 2720 along the trench
	// from spot 1, beyond the 2500 spread.
	const TArray<FSkirmishTrenchSpot> Spots = {
		MakeSpot(1, FVector(0, 1000, 0), false),
		MakeSpot(2, FVector(0, -1000, 0), false),
		MakeSpot(3, FVector(2600, 1800, 0), false)
	};
	const TArray<float> ShortRange = {1500.f};
	TestEqual(TEXT("no spot beyond the soldier's range"),
	          SkirmishTrenchSpots::AssignSpotsToSoldiers(Spots, ShortRange, Threat)[0], INDEX_NONE);
	const TArray<float> Ranges = {2500.f, 3000.f, 5000.f};
	const TArray<int32> Assignment = SkirmishTrenchSpots::AssignSpotsToSoldiers(Spots, Ranges, Threat);
	TestEqual(TEXT("first soldier takes the first spot in range"), Assignment[0], 0);
	// Spot 3 is in the second soldier's range but beyond the spread: the squad stays on one stretch.
	TestEqual(TEXT("second soldier skips the spot beyond the spread"), Assignment[1], INDEX_NONE);
	TestEqual(TEXT("long-range soldier takes the spot out of the others' range"), Assignment[2], 1);
	return true;
}

#endif
