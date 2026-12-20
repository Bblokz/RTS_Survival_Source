#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Components/ChildActorComponent.h"
#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/FactionSystem/FactionSelection/TeamColorPicker/FactionTeamColorPickerLayout.h"
#include "RTS_Survival/Game/Net/Lobby/RTSCoopMatchSetup.h"
#include "RTS_Survival/Game/Net/Start/RTSStartWire.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSLocalViewer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMatchRoleTest, "RTS.Net.Slots.RolesAndReset",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSMatchRoleTest::RunTest(const FString&)
{
	if (FRTSPlayers::HasMatchRoles())
	{
		AddError(TEXT("Run outside a live match"));
		return false;
	}
	constexpr int32 Unset = 222;
	constexpr int32 Worlds = 2;
	FRTSMatchRegistration Registration;
	uint64 Previous = 0;
	constexpr uint8 Friendly[] = {0, 3, 3, 4, 0};
	constexpr uint8 Hostile[] = {0, 4, 4, 3, 0};
	for (int32 WorldIndex = 0; WorldIndex < Worlds; ++WorldIndex)
	{
		const uint64 Token = Registration.Claim();
		TestTrue(TEXT("unique installation"), Token > Previous);
		TestFalse(TEXT("concurrent world denied"), Registration.Claim() != 0);
		TestFalse(TEXT("stale teardown denied"), Registration.Release(Previous));
		FRTSPlayers::InstallMatchRoles(FRTSMatchSlots::Roles);
		const auto Snapshot = FRTSPlayers::CaptureRoles();
		FRTSPlayers::MarkPlayerActive(RTSPlayers::MaxPlayers);
		FRTSPlayers::ResetForNewWorld();
		TestEqual(TEXT("inactive remains absent"), FRTSPlayers::GetActivePlayersMask(), Snapshot.Active);
		for (int32 Player = 0; Player <= RTSPlayers::MaxPlayers; ++Player)
		{
			TestEqual(TEXT("human"), FRTSPlayers::IsHumanPlayer(Player), Player == 1 || Player == 2);
			TestEqual(TEXT("AI"), FRTSPlayers::IsAIPlayer(Player, Snapshot), Player == 3);
			TestEqual(TEXT("controller AI"), FRTSPlayers::IsValidAIPlayer(Player), Player == 3);
			TestEqual(TEXT("channel"), FRTSPlayers::IsCollisionSideA(Player), Player == 1);
			TestEqual(TEXT("friendly"), FRTSPlayers::GetFriendlyMask(Player), Friendly[Player]);
			TestEqual(TEXT("hostile"), FRTSPlayers::GetHostileMask(Player), Hostile[Player]);
		}
		TestFalse(TEXT("unset"), FRTSMatchSlots::ValidWireOwner(Unset));
		TestFalse(TEXT("inactive"), FRTSMatchSlots::ValidOwner(4));
		TestFalse(TEXT("negative"), FRTSMatchSlots::ValidOwner(INDEX_NONE));
		TestFalse(TEXT("no unset role"), FRTSPlayers::IsAIPlayer(Unset));
		TestEqual(TEXT("unset bit"), int32(FRTSPlayers::GetPlayerBit(Unset)), 0);
		TestEqual(TEXT("enemy default"), FRTSMatchSlots::EnemySpawnOwner(2), FRTSMatchSlots::Soviet);
		TestEqual(TEXT("legacy waves and neutral attacks"), FRTSPlayers::EnemySeat(), 3);
		TestEqual(TEXT("authored enemy supply"), int32(FRTSPlayers::AuthoredSupplyOwner(2)), 3);
		TestEqual(TEXT("authored neutral supply"), int32(FRTSPlayers::AuthoredSupplyOwner(0)), 0);
		TestTrue(TEXT("guest may hit neutral"), FRTSPlayers::CanPlayerDamageOwner(2, 0));
		TestFalse(TEXT("enemy cannot hit neutral"), FRTSPlayers::CanPlayerDamageOwner(3, 0));
		TestEqual(TEXT("missing payer"), FRTSPlayers::CommandOwner(INDEX_NONE), INDEX_NONE);
		TestEqual(TEXT("unset payer"), FRTSPlayers::CommandOwner(Unset), INDEX_NONE);
		TestEqual(TEXT("guest payer"), FRTSPlayers::CommandOwner(2), 2);
		TestFalse(TEXT("unresolved cannot skip costs or tech"), FRTSPlayers::HasMatchEconomyExemption(INDEX_NONE));
		TestFalse(TEXT("guest cannot skip costs or tech"), FRTSPlayers::HasMatchEconomyExemption(2));
		TestFalse(TEXT("inactive cannot skip costs or tech"), FRTSPlayers::HasMatchEconomyExemption(4));
		TestTrue(TEXT("AI exemption"), FRTSPlayers::HasMatchEconomyExemption(3));
		TestTrue(TEXT("release"), Registration.Release(Token));
		Previous = Token;
		FRTSPlayers::ClearMatchRoles();
		TestTrue(TEXT("snapshot survives"), FRTSPlayers::IsHumanPlayer(2, Snapshot));
		TestFalse(TEXT("solo human"), FRTSPlayers::IsHumanPlayer(2));
		TestTrue(TEXT("solo AI"), FRTSPlayers::IsAIPlayer(Unset));
		TestEqual(TEXT("legacy fallback"), FRTSPlayers::NormalizePlayer(Unset), RTSPlayers::FirstAIPlayer);
		TestEqual(TEXT("solo supply"), int32(FRTSPlayers::AuthoredSupplyOwner(2)), 2);
		TestEqual(TEXT("solo enemy"), FRTSPlayers::EnemySeat(), 2);
		TestEqual(TEXT("solo fallback payer"), FRTSPlayers::CommandOwner(INDEX_NONE), 1);
		TestTrue(TEXT("solo hostility"), FRTSPlayers::AreHostile(1, 2));
		TestEqual(TEXT("solo active"), FRTSPlayers::GetActivePlayersMask(), RTSPlayers::DefaultActivePlayersMask);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMatchMaskTest, "RTS.Net.Slots.CapturedMasks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSMatchMaskTest::RunTest(const FString&)
{
	const auto CheckMasks = [this](const FRTSPlayerRoles Roles)
	{
		for (int32 Player = 1; Player <= RTSPlayers::MaxPlayers; ++Player)
		{
			const int32 Bit = 1 << (Player - 1);
			const bool bActive = (Roles.Active & Bit) != 0;
			const bool bHuman = (Roles.Human & Bit) != 0;
			TestEqual(TEXT("human bit"), FRTSPlayers::IsHumanPlayer(Player, Roles), bActive && bHuman);
			TestEqual(TEXT("AI bit"), FRTSPlayers::IsAIPlayer(Player, Roles), bActive && not bHuman);
			TestEqual(TEXT("AI seat"), FRTSPlayers::IsValidAIPlayer(Player, Roles), bActive && not bHuman);
		}
	};
	for (uint8 Active = 0; Active <= RTSPlayers::AllPlayersMask; ++Active)
	{
		for (uint8 Humans = 0; Humans <= RTSPlayers::AllPlayersMask; ++Humans)
		{
			CheckMasks({Humans, Active});
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMatchBindingTest, "RTS.Net.Slots.Binding",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSMatchBindingTest::RunTest(const FString&)
{
	FRTSMatchSlots Slots;
	TestNull(TEXT("empty"), Slots.Binding(1));
	if (not TestTrue(TEXT("installed"), Slots.ConfigureSmoke(2, false)))
	{
		return false;
	}
	auto& Guest = *Slots.Binding(2);
	auto& Host = *Slots.Binding(1);
	TestEqual(TEXT("viewer before controllers"), int32(Slots.Viewer()), 2);
	TestFalse(TEXT("P2 no fallback"), RTSLocalViewer::AllowFirstController(true, 2));
	TestFalse(TEXT("P1 no fallback"), RTSLocalViewer::AllowFirstController(true, 1));
	TestTrue(TEXT("solo fallback"), RTSLocalViewer::AllowFirstController(false, 1));
	TestFalse(TEXT("cannot activate empty"), Guest.Activate());
	TestFalse(TEXT("zero generation"), Guest.Bind(0));
	TestTrue(TEXT("host"), Host.Bind(1) && Host.Activate());
	TestTrue(TEXT("admit"), Guest.Bind(1));
	TestTrue(TEXT("attach"), Guest.CanAttach(1));
	TestFalse(TEXT("duplicate"), Guest.Bind(1));
	TestFalse(TEXT("early control"), Slots.Controls(2, 2));
	TestTrue(TEXT("released"), Guest.Activate() && Slots.Controls(2, 2));
	TestFalse(TEXT("no allied control"), Slots.Controls(1, 2));
	auto* const SovietBinding = Slots.Binding(FRTSMatchSlots::Soviet);
	constexpr uint32 FirstGeneration = 1;
	if (not TestTrue(TEXT("active AI seat"), SovietBinding && SovietBinding->Bind(FirstGeneration) && SovietBinding->Activate()))
	{
		return false;
	}
	const int32 HumanSeats[] =
	{
		FRTSMatchSlots::Host,
		FRTSMatchSlots::Guest
	};
	for (const int32 Driver : HumanSeats)
	{
		const int32 Ally = Driver == FRTSMatchSlots::Host ? FRTSMatchSlots::Guest : FRTSMatchSlots::Host;
		TestTrue(TEXT("own inspection"), Slots.CanInspect(Driver, Driver));
		TestTrue(TEXT("allied human inspection"), Slots.CanInspect(Driver, Ally));
		TestFalse(TEXT("no neutral inspection"), Slots.CanInspect(Driver, RTSPlayers::NeutralOwner));
		TestFalse(TEXT("no Soviet inspection"), Slots.CanInspect(Driver, FRTSMatchSlots::Soviet));
		TestEqual(TEXT("box only commands own seat"), Slots.ControlMask(Driver), FRTSPlayers::GetPlayerBit(Driver));
	}
	TestTrue(TEXT("logout"), Guest.Suspend(1));
	TestFalse(TEXT("suspended teammate"), Slots.CanInspect(FRTSMatchSlots::Host, FRTSMatchSlots::Guest));
	TestFalse(TEXT("stale registration"), Guest.CanAttach(1));
	TestTrue(TEXT("temporary control"), Guest.Delegate() && Slots.Controls(1, 2));
	TestTrue(TEXT("box honours takeover"), FRTSPlayers::IsPlayerInMask(FRTSMatchSlots::Guest,
		Slots.ControlMask(FRTSMatchSlots::Host)));
	TestFalse(TEXT("stale return"), Guest.Bind(1));
	TestTrue(TEXT("new connection"), Guest.Bind(2) && Guest.Activate());
	TestFalse(TEXT("stale logout"), Guest.Suspend(1));
	TestFalse(TEXT("grant ended"), Slots.Controls(1, 2));
	TestTrue(TEXT("guest restored"), Slots.Controls(2, 2));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMatchSlotWireTest, "RTS.Net.Slots.Wire",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSMatchSlotWireTest::RunTest(const FString&)
{
	FRTSMatchSlots Host, Guest;
	Host.ConfigureSmoke(1, false);
	Guest.ConfigureSmoke(2, false);
	FRTSStartWire Table, Reply;
	Host.WriteTable(Table);
	const FString Golden = TEXT("010000000703010101010101000000020101020202000000030202FF030000000002");
	TestEqual(TEXT("digest"), Host.Digest(), FString(TEXT("9CA2A131F5DEB8C5F26AB28C1E9D9A2D5228F8F5AEBC30373727361A06187828")));
	TestEqual(TEXT("canonical"), BytesToHex(Table.Data.GetData(), Table.Data.Num()), Golden);
	for (int32 Index = 0; Index < Table.Data.Num(); ++Index)
	{
		auto Changed = Table;
		Changed.Data[Index] ^= 1;
		TestFalse(TEXT("changed row"), Guest.ApplyTable(Changed, Reply));
	}
	auto Extra = Table;
	Extra.Put(0, 1);
	TestFalse(TEXT("trailing"), Guest.ApplyTable(Extra, Reply));
	Extra.Data.Reset();
	TestFalse(TEXT("empty"), Guest.ApplyTable(Extra, Reply));
	TestFalse(TEXT("wrong direction"), Host.ApplyTable(Table, Reply));
	TestTrue(TEXT("apply"), Guest.ApplyTable(Table, Reply));
	TestFalse(TEXT("replay"), Guest.ApplyTable(Table, Reply));
	for (int32 Index = 0; Index < Reply.Data.Num(); ++Index)
	{
		auto Changed = Reply;
		Changed.Data[Index] ^= 1;
		TestFalse(TEXT("wrong ack"), Host.AcceptApplied(Changed));
	}
	TestTrue(TEXT("ack"), Host.AcceptApplied(Reply));
	TestFalse(TEXT("ack replay"), Host.AcceptApplied(Reply));
	TestTrue(TEXT("agreement"), Host.Agreed() && Guest.Agreed());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMatchPaletteTest, "RTS.Net.Slots.PaletteAndChildren",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSMatchPaletteTest::RunTest(const FString&)
{
	const auto Choices = FactionTeamColorPickerLayout::GetTeamColorOptions();
	FRTSLobbyView View;
	View.Revision = 1;
	FRTSLobbyLock Lock;
	Lock.Freeze(View);
	FRTSMatchSlots Slots;
	if (not TestTrue(TEXT("frozen lobby"), Slots.Configure(View.Setup, View.Revision, RTSLobby::Guest)))
	{
		return false;
	}
	TestEqual(TEXT("neutral"), Slots.Paint(0), FLinearColor::Transparent);
	TestEqual(TEXT("Camo"), Slots.Paint(3), FLinearColor::Transparent);
	TestEqual(TEXT("Camo icon"), Slots.Icon(3), FLinearColor::Gray);
	for (int32 Palette = 1; Palette < Choices.Num(); ++Palette)
	{
		View.Setup.Host.Choices.Palette = uint8(Palette);
		View.Setup.Guest.Choices.Palette = Palette == 1 ? 2 : 1;
		FRTSMatchSlots Other;
		TestTrue(TEXT("valid palette"), Other.Configure(View.Setup, View.Revision, RTSLobby::Host));
		TestEqual(TEXT("linear picker"), Other.Paint(1), Choices[Palette].Color);
	}
	View.Setup.Shared.EnemyPalette = View.Setup.Guest.Choices.Palette;
	FRTSMatchSlots Bad;
	TestFalse(TEXT("enemy collision"), Bad.Configure(View.Setup, View.Revision, RTSLobby::Guest));
	auto* const Parent = NewObject<AActor>();
	auto* const EmptyChild = NewObject<UChildActorComponent>(Parent);
	Parent->AddInstanceComponent(EmptyChild);
	auto* const MissingMaterial = NewObject<UStaticMeshComponent>(Parent);
	Parent->AddInstanceComponent(MissingMaterial);
	FRTS_TeamColor::SetTeamColorOnActorAndChildren(Parent, Slots.Paint(2));
	constexpr int32 Alpha = FRTS_TeamColor::TeamColorPrimitiveDataIndex + 3;
	const auto& Data = MissingMaterial->GetCustomPrimitiveData().Data;
	TestTrue(TEXT("material absent"), Data.IsValidIndex(Alpha) && Data[Alpha] == 1.f);
	FRTS_TeamColor::SetTeamColorOnActorAndChildren(Parent, Slots.Paint(3));
	TestTrue(TEXT("clear"), Data.IsValidIndex(Alpha) && Data[Alpha] == 0.f);
	return true;
}

#endif
