#include "Misc/Build.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Missions/EnemyMissionPlayers.h"
#include "RTS_Survival/Enemy/FreezeStrike/FreezeStrikeRules.h"
#include "RTS_Survival/Missions/MissionManager/MissionCommandVehicleWarningState.h"

namespace EnemyMissionTests
{
	constexpr FRTSPlayerRoles Solo = {RTSPlayers::HumanPlayerBit, RTSPlayers::AllPlayersMask};
	constexpr FRTSPlayerRoles Coop = FRTSMatchSlots::Roles;
	constexpr uint8 Host = FRTSMatchSlots::Host;
	constexpr uint8 Guest = FRTSMatchSlots::Guest;
	constexpr uint8 GuestBit = 1 << (Guest - 1);
	constexpr uint8 EnemyBit = 1 << (FRTSMatchSlots::Soviet - 1);
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyMissionRolesTest, "RTS.Net.PlayerOne.EnemyMissions.Roles",
	EnemyMissionTests::Flags)

bool FEnemyMissionRolesTest::RunTest(const FString& Parameters)
{
	using namespace EnemyMissionTests;
	using namespace EnemyMissionPlayers;
	TestEqual(TEXT("Roster follows installed roles"), Humans(), FRTSPlayers::CaptureRoles().Human);
	TestEqual(TEXT("Solo AI mask"), Visibility(Solo, false, true), RTSPlayers::AIPlayersMask);
	TestEqual(TEXT("Shared human sight"), Visibility(Coop, true, false), Coop.Human);
	TestEqual(TEXT("Guest excluded from enemy sight"), Visibility(Coop, false, true), EnemyBit);
	TestEqual(TEXT("Combined sight"), Visibility(Coop, true, true), Coop.Active);
	TestEqual(TEXT("No sight"), Visibility(Coop, false, false), uint8(0));
	TestTrue(TEXT("Standalone seat two is AI"), MatchesSide(Guest, false, Solo));
	TestFalse(TEXT("Standalone seat two cannot trigger player area"), MatchesSide(Guest, true, Solo));
	TestTrue(TEXT("Guest triggers player area"), MatchesSide(Guest, true, Coop));
	TestFalse(TEXT("Guest cannot trigger enemy area"), MatchesSide(Guest, false, Coop));
	TestTrue(TEXT("Host triggers player area"), MatchesSide(Host, true, Coop));
	TestTrue(TEXT("Soviet triggers enemy area"), MatchesSide(FRTSMatchSlots::Soviet, false, Coop));
	TestFalse(TEXT("Neutral excluded"), MatchesSide(RTSPlayers::NeutralOwner, false, Coop));
	TestFalse(TEXT("Inactive excluded"), MatchesSide(RTSPlayers::MaxPlayers, false, Coop));
	TestEqual(TEXT("Standalone AI default"), FallbackOwner(Guest, RTSPlayers::FirstAIPlayer), int32(Guest));
	TestEqual(TEXT("Standalone explicit AI"), FallbackOwner(RTSPlayers::MaxPlayers, RTSPlayers::FirstAIPlayer),
		RTSPlayers::MaxPlayers);
	TestEqual(TEXT("Watch Soviet runners"), FallbackOwner(Guest, FRTSMatchSlots::Soviet), int32(FRTSMatchSlots::Soviet));
	TestEqual(TEXT("Solo ability attribution"), EvidenceOwner(INDEX_NONE, Solo), int32(Host));
	TestEqual(TEXT("Guest ability attribution"), EvidenceOwner(Guest, Coop), int32(Guest));
	TestEqual(TEXT("Host ability attribution"), EvidenceOwner(Host, Coop), int32(Host));
	TestEqual(TEXT("Solo support"), SupportOwner(Guest, Solo), int32(Host));
	TestEqual(TEXT("Guest support"), SupportOwner(Guest, Coop), int32(Guest));
	TestEqual(TEXT("Scripted support"), SupportOwner(INDEX_NONE, Coop), int32(Host));
	TestNull(TEXT("Missing authority"), GuestAbilities(nullptr));
	TestFalse(TEXT("Waiting for release"), Ready(true, true, true));
	TestFalse(TEXT("Missing guest baseline"), Ready(false, true, false));
	TestFalse(TEXT("Missing host baseline"), Ready(false, false, true));
	TestTrue(TEXT("Both baselines applied"), Ready(false, true, true));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyMissionObjectivesTest, "RTS.Net.PlayerOne.EnemyMissions.Objectives",
	EnemyMissionTests::Flags)

bool FEnemyMissionObjectivesTest::RunTest(const FString& Parameters)
{
	using namespace EnemyMissionTests;
	using namespace EnemyMissionPlayers;
	int32 Visits = 0;
	const auto Count = [&Visits](const uint8 Player)
	{
		++Visits;
		return int32(Player);
	};
	TestEqual(TEXT("Solo count"), Total(Count, Solo.Human), int32(Host));
	TestEqual(TEXT("Solo visits one bucket"), Visits, 1);
	TestEqual(TEXT("Guest only"), Total(Count, GuestBit), int32(Guest));
	TestEqual(TEXT("Counts combine"), Total(Count, Coop.Human), Host + Guest);
	const auto GuestOwns = [](const uint8 Player)
	{
		return Player == Guest;
	};
	TestFalse(TEXT("Solo recovery sees no guest"), Any(GuestOwns, Solo.Human));
	TestTrue(TEXT("Guest prevents recovery"), Any(GuestOwns, Coop.Human));
	TestFalse(TEXT("Co-op commander or objective loss cannot end match"), AllowDefeat(true, false, false));
	TestFalse(TEXT("A living base vetoes scripted defeat"), AllowDefeat(true, true, true));
	TestTrue(TEXT("Both bases gone"), AllowDefeat(true, true, false));
	TestTrue(TEXT("Solo loss rules remain available"), AllowDefeat(false, false, true));
	TestTrue(TEXT("Solo HQ loss"), AllFallen(Solo.Human, Solo.Human));
	TestFalse(TEXT("Waiting for arrivals"), AllFallen(0, Coop.Human));
	TestFalse(TEXT("Host first"), AllFallen(Solo.Human, Coop.Human));
	TestFalse(TEXT("Guest first"), AllFallen(GuestBit, Coop.Human));
	TestTrue(TEXT("Both HQs fallen"), AllFallen(Coop.Human, Coop.Human));
	TestFalse(TEXT("No seats"), AllFallen(0, 0));
	FMissionCommandVehicleWarningState HostWarning;
	FMissionCommandVehicleWarningState GuestWarning;
	const FMissionCommandVehicleWarningPortraitSettings Portrait = {};
	constexpr float Threshold = 0.5f;
	constexpr float Cooldown = 10.f;
	for (auto* Warning : {&HostWarning, &GuestWarning})
	{
		Warning->Init(nullptr, Threshold, Cooldown, Portrait, nullptr, FVector::ZeroVector,
			FVector::OneVector, nullptr, nullptr, nullptr);
		TestTrue(TEXT("Independent commander warning"), Warning->TryBeginTrigger(0.f, 0.0));
	}
	HostWarning.Reset();
	TestTrue(TEXT("Host loss leaves guest warning active"), GuestWarning.GetIsActive());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyMissionTargetsTest, "RTS.Net.PlayerOne.EnemyMissions.Targets",
	EnemyMissionTests::Flags)

bool FEnemyMissionTargetsTest::RunTest(const FString& Parameters)
{
	using namespace EnemyMissionTests;
	using namespace EnemyMissionPlayers;
	TestEqual(TEXT("Solo fallback"), PickHQ(Solo.Human, Guest), Host);
	TestEqual(TEXT("Guest survives"), PickHQ(GuestBit, Host), Guest);
	TestEqual(TEXT("No living HQ"), PickHQ(0, Host), uint8(0));
	TestEqual(TEXT("First wave"), PickHQ(Coop.Human, Preferred(0)), Host);
	TestEqual(TEXT("Second wave"), PickHQ(Coop.Human, Preferred(1)), Guest);
	TestEqual(TEXT("Next wave"), PickHQ(Coop.Human, Preferred(2)), Host);
	TestNull(TEXT("Missing world"), LivingHQ(nullptr, Host));
	TestNull(TEXT("No target without world"), TargetHQ(nullptr, FRTSMatchSlots::Soviet, Host));
	const FVector First = FVector::ZeroVector;
	const FVector Second(1000., 0., 500.);
	TestEqual(TEXT("Near host"), Nearest(First, First, Second), Host);
	TestEqual(TEXT("Near guest"), Nearest(Second, First, Second), Guest);
	TestEqual(TEXT("Don't offset ground projection"), ArrivalOffset(First, Second), FVector(Second.X, Second.Y, 0.));
	FFreezeStrikeTargetTuning Tuning;
	Tuning.StrikeRadius = 100.f;
	Tuning.HqSafeRadius = 200.f;
	Tuning.bHasHq = true;
	Tuning.HqLocation = First;
	TArray<FFreezeStrikeTargetCandidate> Candidates;
	Candidates.AddDefaulted_GetRef().Location = First;
	Candidates.AddDefaulted_GetRef().Location = Second;
	FVector Result;
	TestTrue(TEXT("Solo has only one safe zone"), FreezeStrikeRules::TryPickTargetCluster(Candidates, Tuning, Result));
	TestEqual(TEXT("Only distant units eligible"), Result, Second);
	Tuning.GuestHqLocation = Second;
	TestFalse(TEXT("Both protected"), FreezeStrikeRules::TryPickTargetCluster(Candidates, Tuning, Result));
	Tuning.bHasHq = false;
	TestTrue(TEXT("Host zone expires"), FreezeStrikeRules::TryPickTargetCluster(Candidates, Tuning, Result));
	TestEqual(TEXT("Guest still protected"), Result, First);
	return true;
}

#endif
