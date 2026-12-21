#include "BerlinRun.h"

#if RTS_WITH_MAP_TESTS && WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBerlinSnapshotHostHitchTest, "RTS.Net.Coop.Berlin.SnapshotHostHitch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBerlinSnapshotHostHitchTest::RunTest(const FString& Parameters)
{
	// Berlin hq1. The guest crossed the planned deadline before the next host frame existed.
	const FString Step = TEXT("hq1");
	const FString TimeFile = FPaths::CreateTempFilename(*FPaths::ProjectSavedDir(), TEXT("BerlinSnapshot"), TEXT(".time"));
	constexpr double HostReady = 18.497;
	constexpr double LastHostFrame = 18.800;
	constexpr double EarlyGuestFrame = 18.871723;
	constexpr double HostCapture = 19.021;
	constexpr double GuestFrameSeconds = 1.0 / 60.0;
	FBerlinRun HostRun;
	HostRun.bHost = true;
	FBerlinRun GuestRun;
	TestFalse(TEXT("Host starts settling"), HostRun.IsSnapshotDue(Step, TimeFile, HostReady));
	TestFalse(TEXT("Host waits until the deadline"), HostRun.IsSnapshotDue(Step, TimeFile, LastHostFrame));
	TestFalse(TEXT("Guest checks for a stamp while the host settles"),
		GuestRun.IsSnapshotDue(Step, TimeFile, LastHostFrame));
	TestFalse(TEXT("Guest cannot sample a forecast during the stall"),
		GuestRun.IsSnapshotDue(Step, TimeFile, EarlyGuestFrame));
	TestTrue(TEXT("Host captures on recovery"), HostRun.IsSnapshotDue(Step, TimeFile, HostCapture));
	TestFalse(TEXT("Guest waits for the captured stamp even after publication"),
		GuestRun.IsSnapshotDue(Step, TimeFile, HostCapture - GuestFrameSeconds));
	TestEqual(TEXT("Published time is the actual frame"), GuestRun.SampleAt, HostCapture);
	TestTrue(TEXT("Guest captures at the matching render time"), GuestRun.IsSnapshotDue(Step, TimeFile, HostCapture));
	IFileManager::Get().Delete(*TimeFile);
	return true;
}

#endif
