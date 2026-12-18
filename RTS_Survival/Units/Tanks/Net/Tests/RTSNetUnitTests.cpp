#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/VehicleModules/VehicleModuleBalance.h"
#include "RTS_Survival/Units/Tanks/Net/RTSNetUnitValues.h"
#include "RTS_Survival/Units/Tanks/WreckTurretToss/WreckRolls.h"
#include "RTS_Survival/Units/Tanks/CrewEscape/CrewNet.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetHealthFieldTest, "RTS.Net.Vehicles.Health",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetHealthFieldTest::RunTest(const FString&)
{
	using namespace RTSNetUnitValues;
	uint8 Bytes[3] = {};
	for (const int32 Points : {0, 1, 255, 256, Extension - 1, Extension, 65535, 65536, MaxPoints})
	{
		const int32 Length = WriteHealth(float(Points), MakeArrayView(Bytes));
		TestEqual(TEXT("Width"), Length, Points < Extension ? 2 : 3);
		TestEqual(TEXT("Round trip"), ReadHealth(MakeArrayView(Bytes, Length)), Points);
		TestEqual(TEXT("Truncated"), ReadHealth(MakeArrayView(Bytes, Length - 1)), INDEX_NONE);
	}
	TestEqual(TEXT("Short destination"), WriteHealth(Extension, MakeArrayView(Bytes, 2)), 0);
	TestEqual(TEXT("300 HP width"), WriteHealth(300.f, MakeArrayView(Bytes)), 2);
	TestEqual(TEXT("300 low"), Bytes[0], uint8(0x2c));
	TestEqual(TEXT("300 high"), Bytes[1], uint8(1));
	WriteHealth(-10.f, MakeArrayView(Bytes));
	TestEqual(TEXT("No negative HP"), ReadHealth(MakeArrayView(Bytes, 2)), 0);
	WriteHealth(1.e8f, MakeArrayView(Bytes));
	TestEqual(TEXT("Saturate"), ReadHealth(MakeArrayView(Bytes)), MaxPoints);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetCrewProgressTest, "RTS.Net.Vehicles.CrewTimer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetCrewProgressTest::RunTest(const FString&)
{
	using namespace RTSNetUnitValues;
	TestTrue(TEXT("Late progress"), FMath::IsNearlyEqual(Progress(51, 100, 2.f), 0.4f));
	TestEqual(TEXT("New rate paused"), Progress(102, 0, 30.f), 0.4f);
	TestEqual(TEXT("Upper clamp"), Progress(255, 50, 1.f), 1.f);
	TestEqual(TEXT("Lower clamp"), Progress(0, -50, 1.f), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetWreckRollTest, "RTS.Net.Vehicles.WreckRolls",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetWreckRollTest::RunTest(const FString&)
{
	constexpr int32 Seed = 52097;
	constexpr float Radius = 30.f;
	FRandomStream Host(Seed);
	FRandomStream Client(Seed);
	TGuardValue<FRandomStream*> HostScope(WreckRolls::Active, &Host);
	const FVector2D Offset = WreckRolls::Disc(Radius);
	TestTrue(TEXT("Shift inside disc"), Offset.Size() <= Radius);
	FVector ClientSpin;
	{
		TGuardValue<FRandomStream*> ClientScope(WreckRolls::Active, &Client);
		TestTrue(TEXT("Repeatable turret shift"), WreckRolls::Disc(Radius).Equals(Offset));
		ClientSpin = WreckRolls::VRand();
	}
	TestTrue(TEXT("Outer stream restored"), ClientSpin.Equals(WreckRolls::VRand()));
	FCrewEscapeRequest Request;
	Request.SizeClass = ECrewEscapeSizeClass::SpecialHeavy;
	Request.DeathKind = ECrewEscapeDeathKind::AmmoCookOff;
	Request.bTurretThrown = true;
	const uint16 Packed = CrewNet::MakeSeed(Request, 1);
	TestEqual(TEXT("Size"), (Packed >> CrewNet::SizeShift) & 7, int32(Request.SizeClass));
	TestEqual(TEXT("Kind"), (Packed >> CrewNet::DeathShift) & 3, int32(Request.DeathKind));
	TestTrue(TEXT("Thrown"), (Packed & CrewNet::Thrown) != 0);
	TestTrue(TEXT("Turret survivor"), (Packed & CrewNet::TurretSurvivor) != 0);
	return true;
}

namespace RTSNetVehicleDamage
{
	float DecodeShare(uint8 Packed, EVehicleModuleTypes Type);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetModuleFractionTest, "RTS.Net.Vehicles.ModuleFraction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetModuleFractionTest::RunTest(const FString&)
{
	using namespace VehicleModuleBalance;
	constexpr int32 Steps = 1000;
	constexpr int32 MaxShare = 63;
	for (int32 Slot = 1; Slot < ModuleTypeCount; ++Slot)
	{
		const auto Type = EVehicleModuleTypes(Slot);
		for (int32 Sample = 0; Sample <= Steps; ++Sample)
		{
			const float Share = float(Sample) / Steps;
			const auto State = GetModuleStateForHealth01(Type, Share);
			const uint8 Packed = uint8(State) | uint8(FMath::RoundToInt(Share * MaxShare) << 2);
			const float Decoded = RTSNetVehicleDamage::DecodeShare(Packed, Type);
			TestTrue(TEXT("Module share within one step"), FMath::Abs(Share - Decoded) <= 1.f / MaxShare);
			TestEqual(TEXT("Module threshold survives quantisation"), uint8(GetModuleStateForHealth01(Type, Decoded)), uint8(State));
		}
	}
	return true;
}

#endif
