#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchGameMode.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveEntry.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeOldGuestAdmissionTest, "RTS.PDMerge.Net.OldGuestPreLogin",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeOldGuestAdmissionTest::RunTest(const FString& /*Parameters*/)
{
	UWorld* const World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("PDMergeAdmission"));
	if (not TestNotNull(TEXT("Admission test world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	ARTSMatchGameMode* const Mode = World->SpawnActor<ARTSMatchGameMode>();
	if (not TestNotNull(TEXT("Real match admission"), Mode))
	{
		return false;
	}

	// Do not reserve a real seat. Protocol must be checked before the missing reservation.
	constexpr int32 LiveVersion = FRTSNetWireSetup::CurrentProtocolVersion;
	const auto PreLoginError = [Mode](const int32 Version)
	{
		const FString Options = FString::Printf(TEXT("?RTSProtocol=%d"), Version);
		FString Error;
		Mode->PreLogin(Options, FString(), FUniqueNetIdRepl(), Error);
		return Error;
	};
	TestEqual(TEXT("Previous guest refused at admission"), PreLoginError(LiveVersion - 1), FString(TEXT("Protocol")));
	TestEqual(TEXT("Matching protocol reaches the reservation check"), PreLoginError(LiveVersion), FString(TEXT("Reservation")));
	return true;
}

#endif
