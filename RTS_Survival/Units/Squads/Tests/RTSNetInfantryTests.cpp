// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Units/Squads/Net/RTSNetSoldierState.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventWire.h"
#include "RTS_Survival/Units/Squads/SquadControllerHpComp/USquadHealthComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnitHpComp/SquadUnitHealthComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetSquadTotalsTest, "RTS.Net.Infantry.SquadTotals",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetSquadTotalsTest::RunTest(const FString&)
{
	auto* const Squad = NewObject<USquadHealthComponent>();
	auto* const Soldier = NewObject<USquadUnitHealthComponent>();
	constexpr float HostMax = 800.f;
	constexpr float HostNow = 310.f;
	constexpr float SoldierMax = 160.f;
	Squad->SeedUnitSnapshot(Soldier, Soldier->GetMaxHealth(), Soldier->GetCurrentHealth());
	Squad->InitializeFullSquadMax(Soldier->GetMaxHealth());
	Squad->NetCopy_ApplyHealth(HostNow, false);
	Squad->NetCopy_ApplyHealth(HostMax, true);
	TestEqual(TEXT("The host's maximum wins from the soldiers present"), Squad->GetMaxHealth(), HostMax);
	TestEqual(TEXT("Health that came before its maximum"), Squad->GetCurrentHealth(), HostNow);
	Squad->OnUnitStateChanged(Soldier, SoldierMax, SoldierMax, true);
	TestEqual(TEXT("A soldier's row leaves the maximum"), Squad->GetMaxHealth(), HostMax);
	TestEqual(TEXT("A soldier's row leaves the health"), Squad->GetCurrentHealth(), HostNow);
	Squad->ResetUnitSnapshots();
	Squad->InitializeFullSquadMax(SoldierMax);
	Squad->NetCopy_KeepHostTotals();
	TestEqual(TEXT("A joining copy leaves the maximum"), Squad->GetMaxHealth(), HostMax);
	TestEqual(TEXT("A joining copy leaves the health"), Squad->GetCurrentHealth(), HostNow);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetCopyMaxHealthTest, "RTS.Net.Health.CopyKeepsHostMaximum",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetCopyMaxHealthTest::RunTest(const FString&)
{
	constexpr float LocalMax = 360.f;
	constexpr float HostMax = 460.f;
	constexpr float HostNow = 300.f;
	constexpr float BlueprintBonus = 100.f;
	auto* const Health = NewObject<UHealthComponent>();
	Health->SetMaxHealth(LocalMax);
	TestEqual(TEXT("Before the host speaks, local init sets the maximum"), Health->GetMaxHealth(), LocalMax);
	Health->NetCopy_ApplyHealth(HostNow, false);
	Health->NetCopy_ApplyHealth(HostMax, true);
	Health->AddHealth(BlueprintBonus, 0.f);
	Health->SetMaxHealth(LocalMax);
	TestEqual(TEXT("A Blueprint bonus run again leaves the host's maximum"), Health->GetMaxHealth(), HostMax);
	TestEqual(TEXT("Init run again leaves the host's health"), Health->GetCurrentHealth(), HostNow);
	Health->NetCopy_ApplyHealth(HostMax + BlueprintBonus, true);
	TestEqual(TEXT("The host may still change it"), Health->GetMaxHealth(), HostMax + BlueprintBonus);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetInfantryStateTest, "RTS.Net.Infantry.State",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetInfantryStateTest::RunTest(const FString&)
{
	using FState = FRTSNetSoldierState;
	const uint8 Known[] = {0x8c, 0x2d, 0x32, 0x80, 0x09};
	FState State;
	TestTrue(TEXT("Protocol 8 crew vector"), State.Unpack(MakeArrayView(Known)));
	TestTrue(TEXT("Crew"), State.Activity == ERTSNetInfantryActivity::CrewLoop && State.Extra == 9);
	TestTrue(TEXT("Aim and reload"), State.Yaw == 45 && State.ReloadTicks == 50);
	TestEqual(TEXT("Late montage"), State.Remaining(0.25f), 4.75f);
	TestEqual(TEXT("Finished montage"), State.Remaining(8.f), 0.f);
	for (int32 Length = 0; Length < FState::Capacity; ++Length)
	{
		TestFalse(TEXT("Reject prefix"), State.Unpack(MakeArrayView(Known, Length)));
	}
	const uint8 ReloadingCrew[] = {0x88, 0x32, 0x80, 0x22};
	const uint8 WaitingCrew[] = {0x80, 0x80, 0x23};
	const uint8 DeployingCrew[] = {0x80, 0x80, 0x26};
	TestTrue(TEXT("reload keeps crew role"), State.Unpack(MakeArrayView(ReloadingCrew))
		&& State.HasCrewAssignment() && State.Remaining(0.f) == 5.f);
	TestTrue(TEXT("waiting crew can rearm without replaying reload"), State.Unpack(MakeArrayView(WaitingCrew))
		&& State.HasCrewAssignment() && State.ReloadTicks == 0);
	TestTrue(TEXT("deployment must not repeat"), State.Unpack(MakeArrayView(DeployingCrew))
		&& not State.HasCrewAssignment());
	const uint8 Unknown[] = {0x80, 0xf0};
	TestFalse(TEXT("Reject unknown activity"), State.Unpack(MakeArrayView(Unknown)));
	const uint8 BadPose[] = {0x80, 0x09};
	TestFalse(TEXT("Reject unknown pose"), State.Unpack(MakeArrayView(BadPose)));
	const uint8 BadStance[] = {3};
	TestFalse(TEXT("Reject unknown stance"), State.Unpack(MakeArrayView(BadStance)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetInfantryWireTest, "RTS.Net.Infantry.Wire",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetInfantryWireTest::RunTest(const FString&)
{
	using FState = FRTSNetSoldierState;
	constexpr int32 Activities = int32(ERTSNetInfantryActivity::OnGun) + 1;
	constexpr int32 Poses = 9;
	constexpr int32 Combinations = FState::Extended * Activities * Poses;
	for (int32 Sample = 0; Sample < Combinations; ++Sample)
	{
		FState Original;
		Original.Flags = uint8(Sample % FState::Extended);
		if ((Original.Flags & FState::StanceMask) == FState::StanceMask)
		{
			continue;
		}
		Original.Activity = ERTSNetInfantryActivity((Sample / FState::Extended) % Activities);
		Original.Pose = uint8(Sample / (FState::Extended * Activities));
		Original.Yaw = 255;
		Original.ReloadTicks = 47;
		Original.Extra = 255;
		FRTSNetEvent Event;
		Event.Type = ERTSNetEventType::SoldierState;
		Event.Address.Kind = ERTSNetAddressKind::Soldier;
		Event.Address.Id = 98;
		Event.Size = uint8(Original.Pack(Event.Body));
		FState Read;
		uint8 Packed[FState::Capacity];
		if (not FRTSNetEventWire::Valid(Event) || not Read.Unpack(MakeArrayView(Event.Body, Event.Size))
			|| Read.Pack(Packed) != Event.Size || FMemory::Memcmp(Packed, Event.Body, Event.Size) != 0)
		{
			AddError(FString::Printf(TEXT("Soldier body mismatch at %d"), Sample));
			return false;
		}
	}
	return true;
}
#endif
