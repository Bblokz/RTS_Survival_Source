// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/SupplyPoints/SupplyCapture.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSupplyCaptureTest, "RTS.Net.PlayerOne.Supply.Capture",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSupplyCaptureTest::RunTest(const FString&)
{
	using namespace SupplyCapture;
	constexpr FRTSPlayerRoles Solo{RTSPlayers::HumanPlayerBit, RTSPlayers::AllPlayersMask};
	constexpr FRTSPlayerRoles Match = FRTSMatchSlots::Roles;
	constexpr int32 Host = FRTSMatchSlots::Host;
	constexpr int32 Guest = FRTSMatchSlots::Guest;
	constexpr int32 Enemy = FRTSMatchSlots::Soviet;
	TestTrue(TEXT("Solo trigger"), ScavengeOverlap(false) == ETriggerOverlapLogic::OverlapPlayer);
	TestTrue(TEXT("Co-op trigger"), ScavengeOverlap(true) == ETriggerOverlapLogic::OverlapBoth);
	TestTrue(TEXT("Solo station"), FRTSPlayers::IsHumanPlayer(Host, Solo));
	TestFalse(TEXT("Standalone AI"), FRTSPlayers::IsHumanPlayer(Guest, Solo));
	TestTrue(TEXT("Host capture"), FRTSPlayers::IsHumanPlayer(Host, Match));
	TestTrue(TEXT("Guest capture"), FRTSPlayers::IsHumanPlayer(Guest, Match));
	TestFalse(TEXT("Enemy cannot scavenge for team"), FRTSPlayers::IsHumanPlayer(Enemy, Match));
	TestFalse(TEXT("Neutral station"), FRTSPlayers::IsHumanPlayer(RTSPlayers::NeutralOwner, Match));
	TestEqual(TEXT("Authored Soviet knockout"), int32(FRTSPlayers::AuthoredSupplyOwner(Guest)),
	          FRTSPlayers::HasMatchRoles() ? Enemy : Guest);
	TestEqual(TEXT("Explicit host knockout"), int32(FRTSPlayers::AuthoredSupplyOwner(Host)), Host);
	TestTrue(TEXT("Placed legacy enemy gate"), IsLegacyEnemyGate(true, Guest, Guest));
	TestFalse(TEXT("Spawned guest gate"), IsLegacyEnemyGate(false, Guest, Guest));
	TestFalse(TEXT("Custom allowed player"), IsLegacyEnemyGate(true, Guest, Host));
	TestFalse(TEXT("Host gate"), IsLegacyEnemyGate(true, Host, Guest));
	TestEqual(TEXT("Solo convoy"), CaptorMask(Host, Solo), Solo.Human);
	TestEqual(TEXT("Explicit guest"), CaptorMask(Guest, Match), FRTSPlayers::GetPlayerBit(Guest));
	const uint8 Humans = CaptorMask(Host, Match);
	TestEqual(TEXT("Both humans can capture"), Humans, Match.Human);
	constexpr float RadiusSquared = 100.0f;
	constexpr double NearSquared = 25.0;
	const UGameUnitManager* EmptyRoster = NewObject<UGameUnitManager>();
	TestEqual(TEXT("No squads"), FindClosestCaptor(*EmptyRoster, Humans, FVector::ZeroVector, RadiusSquared, false),
	          INDEX_NONE);
	TestEqual(TEXT("No squads or tanks"), FindClosestCaptor(*EmptyRoster, Humans, FVector::ZeroVector, RadiusSquared, true),
	          INDEX_NONE);
	FCaptor Winner{RadiusSquared};
	Winner.Consider(Enemy, 0.0, Humans);
	Winner.Consider(Guest, RadiusSquared + 1.0, Humans);
	TestEqual(TEXT("No eligible unit"), Winner.Owner, INDEX_NONE);
	Winner.Consider(Guest, RadiusSquared, Humans);
	TestEqual(TEXT("Guest on boundary"), Winner.Owner, Guest);
	Winner.Consider(Host, NearSquared, Humans);
	TestEqual(TEXT("Closer host"), Winner.Owner, Host);
	Winner.Consider(Guest, 0.0, Humans);
	TestEqual(TEXT("Closer guest"), Winner.Owner, Guest);
	Winner.Consider(Host, 0.0, Humans);
	Winner.Consider(Guest, 0.0, Humans);
	TestEqual(TEXT("Tie independent of order"), Winner.Owner, Host);
	return true;
}

#endif
