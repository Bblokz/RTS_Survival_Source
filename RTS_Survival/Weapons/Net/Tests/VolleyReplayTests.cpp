// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Weapons/Net/RackReplay.h"
#include "RTS_Survival/Weapons/Net/VolleyWire.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSVolleyWireTest, "RTS.Net.Events.VolleyDirection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSVolleyWireTest::RunTest(const FString& Parameters)
{
	constexpr double MaxAngleError = 0.75;
	const FRotator Muzzle(27., -113., 0.);
	const int32 Packed = RTSVolleyWire::Pack(Muzzle, MAX_uint16);
	TestTrue(TEXT("A negative yaw can use the sign bit"), Packed < 0);
	TestEqual(TEXT("The shot id survives rotation packing"), RTSVolleyWire::Payload(Packed), uint16(MAX_uint16));
	TestTrue(TEXT("Muzzle axes quantise within half a step"),
		RTSVolleyWire::Rotation(Packed).Equals(Muzzle, MaxAngleError));
	TestTrue(TEXT("Vertical mortar launch survives a zero payload"),
		RTSVolleyWire::Rotation(RTSVolleyWire::Pack(FVector::UpVector.Rotation(), 0)).Vector().Equals(FVector::UpVector));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSRackWireTest, "RTS.Net.Events.RackMask",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSRackWireTest::RunTest(const FString& Parameters)
{
	using namespace RTSRackReplay;
	TestEqual(TEXT("No rack means no field"), RTSRackReplay::Size(0), 0);
	TestEqual(TEXT("Exact byte"), RTSRackReplay::Size(BitsPerByte), Prefix + 1);
	TestEqual(TEXT("First bit of next rack crosses byte boundary"), RTSRackReplay::Size(BitsPerByte + 1), Prefix + 2);
	TestEqual(TEXT("Excess slots cannot extend the field"), RTSRackReplay::Size(MaxSlots + 1), MaxBytes);

	uint8 Bytes[MaxBytes] = {};
	Bytes[0] = MaxBytes - Prefix;
	WriteHidden(MakeArrayView(Bytes), BitsPerByte - 1);
	WriteHidden(MakeArrayView(Bytes), BitsPerByte);
	WriteHidden(MakeArrayView(Bytes), MaxSlots - 1);
	uint8 Rejoined[MaxBytes] = {};
	Rejoined[0] = Bytes[0];
	for (int32 Slot = 0; Slot < MaxSlots; ++Slot)
	{
		const bool bHidden = Hidden(MakeArrayView(Bytes), Slot);
		TestEqual(TEXT("Slots remain independent"), bHidden,
			Slot == BitsPerByte - 1 || Slot == BitsPerByte || Slot == MaxSlots - 1);
		if (bHidden)
		{
			WriteHidden(MakeArrayView(Rejoined), Slot);
		}
	}
	TestEqual(TEXT("Length prefix excludes itself"), int32(Bytes[0]), MaxBytes - Prefix);
	TestTrue(TEXT("Rejoin reads the identical mask"), FMemory::Memcmp(Bytes, Rejoined, MaxBytes) == 0);
	return true;
}

#endif
