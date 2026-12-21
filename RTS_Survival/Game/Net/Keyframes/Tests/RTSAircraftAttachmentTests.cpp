#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AircraftDropTypes.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSAircraftAttachment.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSAircraftAttachmentTest, "RTS.Net.Keyframes.Aircraft.SlungTank",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSAircraftAttachmentTest::RunTest(const FString& Parameters)
{
	constexpr double PositionToleranceCm = 0.01;
	const FTransform Aircraft(FRotator(16.0, 5.0, -2.0), FVector(-1282.0, -53498.0, 2754.0));
	const FTransform Sling(FRotator(1.0, 0.0, 0.0), FVector(12.0, 6.0, -AircraftRopeSling::DefaultHangDistance));
	const FTransform Tank = Sling * Aircraft;
	const FTransform Guest(RTSAircraftAttachment::RenderRotation(Aircraft.Rotator().Yaw), Aircraft.GetLocation());
	FRepAttachment Attachment;
	Attachment.LocationOffset = Sling.GetLocation();
	Attachment.RotationOffset = Sling.Rotator();
	RTSAircraftAttachment::SetPayloadOffsets(Aircraft, Tank, Attachment);
	const FTransform Drawn = FTransform(Attachment.RotationOffset, Attachment.LocationOffset) * Guest;
	TestTrue(TEXT("Yaw-only carrier reproduces the suspended tank position"),
		Drawn.GetLocation().Equals(Tank.GetLocation(), PositionToleranceCm));
	TestTrue(TEXT("Bank and sway survive the frame change"), Drawn.GetRotation().Equals(Tank.GetRotation()));
	RTSAircraftAttachment::SetPayloadOffsets(Guest, Sling * Guest, Attachment);
	TestTrue(TEXT("Level flight preserves the original attachment"),
		FTransform(Attachment.RotationOffset, Attachment.LocationOffset).Equals(Sling));
	return true;
}

#endif
