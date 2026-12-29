// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Vision/RTSVisionBindings.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Units/Tanks/MoveStartSmoke/MoveStartSmokeRules.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMoveStartSmokeSightTest, "RTS.MoveStartSmoke.Sight",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMoveStartSmokeSightTest::RunTest(const FString&)
{
	using namespace MoveStartSmokeRules;
	const FRTSMatchSides Coop;
	constexpr uint8 Host = RTSVision::Host;
	constexpr uint8 Guest = RTSVision::Guest;
	constexpr uint8 Enemy = RTSPlayers::MatchEnemy;
	const uint8 HostBit = FRTSPlayers::GetPlayerBit(Host);
	const uint8 GuestBit = FRTSPlayers::GetPlayerBit(Guest);
	for (const uint8 Viewer : {Host, Guest})
	{
		for (const uint8 Owner : {Host, Guest, Enemy})
		{
			FVisibility Vehicle{true, true, false, false, Coop.GetAreAllied(Viewer, Owner), false};
			TestTrue(TEXT("Seen own, partner or enemy"), Vehicle.AllowsSmoke());
			Vehicle.bShownLocally = false;
			TestFalse(TEXT("Unseen or unsampled, even for allies"), Vehicle.AllowsSmoke());
		}
	}
	FVisibility HostView{true, true, false, false, false, false};
	FVisibility GuestView = HostView;
	HostView.bShownLocally = FRTSVisionBindings::CanSee(true, GuestBit, HostBit, true);
	GuestView.bShownLocally = FRTSVisionBindings::CanSee(true, GuestBit, GuestBit, true);
	TestFalse(TEXT("Host cannot borrow private guest sight"), HostView.AllowsSmoke());
	TestTrue(TEXT("Guest sees the enemy"), GuestView.AllowsSmoke());
	GuestView.bShownLocally = FRTSVisionBindings::CanSee(true, HostBit, GuestBit, true);
	TestFalse(TEXT("Guest cannot borrow private host sight"), GuestView.AllowsSmoke());
	HostView.bShownLocally = FRTSVisionBindings::CanSee(true, GuestBit, HostBit | GuestBit, true);
	GuestView.bShownLocally = FRTSVisionBindings::CanSee(true, HostBit, HostBit | GuestBit, true);
	TestTrue(TEXT("Either source reveals to both allies"), HostView.AllowsSmoke() && GuestView.AllowsSmoke());
	GuestView.bShownLocally = false;
	const bool bStillVisible = KeepVisible(true, GuestView);
	TestFalse(TEXT("Lost sight cuts the hanging burst"), bStillVisible);
	TestTrue(TEXT("Host presentation is independent"), KeepVisible(true, HostView));
	GuestView.bShownLocally = true;
	TestFalse(TEXT("Regaining sight cannot revive old smoke"), KeepVisible(bStillVisible, GuestView));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMoveStartSmokeHiddenTest, "RTS.MoveStartSmoke.Hidden",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMoveStartSmokeHiddenTest::RunTest(const FString&)
{
	using MoveStartSmokeRules::FVisibility;
	FVisibility Vehicle{true, true, false, false, true, false, true};
	TestTrue(TEXT("Own unit ignores enemy sight tags"), Vehicle.AllowsSmoke());
	Vehicle.bAllied = false;
	TestFalse(TEXT("Passive enemy fog tag"), Vehicle.AllowsSmoke());
	Vehicle.bSoloFogTag = false;
	Vehicle.bConcealed = true;
	TestFalse(TEXT("Stealth or ambush"), Vehicle.AllowsSmoke());
	Vehicle.bAllied = true;
	TestTrue(TEXT("Friendly stealth is visible"), Vehicle.AllowsSmoke());
	Vehicle.bHidden = true;
	TestFalse(TEXT("Hidden actor or chassis"), Vehicle.AllowsSmoke());
	Vehicle.bHidden = false;
	Vehicle.bCarried = true;
	TestFalse(TEXT("Aircraft delivery"), Vehicle.AllowsSmoke());
	Vehicle.bCarried = false;
	Vehicle.bAlive = false;
	TestFalse(TEXT("Dead body"), Vehicle.AllowsSmoke());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMoveStartSmokeBudgetTest, "RTS.MoveStartSmoke.OrdersAndBudget",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMoveStartSmokeBudgetTest::RunTest(const FString&)
{
	using namespace MoveStartSmokeRules;
	TestTrue(TEXT("Small playout delay"), IsFresh(StartWindowSeconds * 0.5f));
	TestFalse(TEXT("Late playout"), IsFresh(StartWindowSeconds));
	TestTrue(TEXT("Double order"), IsDuplicate(0.));
	TestTrue(TEXT("Next frame repeat"), IsDuplicate(StartWindowSeconds * 0.5));
	TestFalse(TEXT("New stationary start"), IsDuplicate(StartWindowSeconds));
	constexpr int32 Group = MaxPerFrame;
	constexpr int32 Total = 40;
	constexpr uint64 Frame = 5;
	FBudget Budget;
	for (int32 Index = 0; Index < Group; ++Index)
	{
		TestTrue(TEXT("Room for both sides"), Budget.HasRoom(Frame, Index, Group, Total));
		Budget.Record(Frame);
	}
	TestFalse(TEXT("Group frame full"), Budget.HasRoom(Frame, Group, Group, Total));
	TestTrue(TEXT("New frame"), Budget.HasRoom(Frame + 1, Group, Group, Total));
	TestFalse(TEXT("Global limit"), Budget.HasRoom(Frame + 1, Total, Group, Total));
	TestTrue(TEXT("Expired pair frees room"), Budget.HasRoom(Frame + 1, Total - 1, Group, Total));
	const FVector2D Viewport(1920., 1080.);
	constexpr float MinimumPixels = 24.f;
	TestTrue(TEXT("At screen edge"), InView(FVector2D::ZeroVector, Viewport, MinimumPixels, MinimumPixels));
	TestFalse(TEXT("Too small"), InView(Viewport * 0.5, Viewport, MinimumPixels - 1, MinimumPixels));
	TestFalse(TEXT("Off screen"), InView(Viewport * 2., Viewport, MinimumPixels, MinimumPixels));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMoveStartSmokeQueueTest, "RTS.MoveStartSmoke.Queue.PriorityAndWindow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMoveStartSmokeQueueTest::RunTest(const FString&)
{
	using namespace MoveStartSmokeRules;
	constexpr int32 Capacity = 3;
	constexpr double Now = 1.;
	TStartQueue<int32> Queue;
	Queue.Enqueue({1, 25., Now}, Capacity);
	Queue.Enqueue({2, 4., Now}, Capacity);
	Queue.Enqueue({3, 9., Now}, Capacity);
	TestFalse(TEXT("Drop farther overflow"), Queue.Enqueue({4, 36., Now}, Capacity));
	TestTrue(TEXT("Closer replaces farthest"), Queue.Enqueue({5, 1., Now - 0.3}, Capacity));
	TestFalse(TEXT("Repeat cannot extend guest deadline"), Queue.Enqueue({5, 0., Now}, Capacity));
	Queue.Prune(Now + 0.11);
	TestEqual(TEXT("Network delay counts against wait"), Queue.Pending.Num(), 2);
	FBudget Budget;
	FVisibility Enemy{true, true, false, false, false, false};
	TArray<int32> Played;
	Enemy.bShownLocally = false;
	Queue.Drain(Budget, 1, 0, 1, Capacity, [&Played, Enemy](const auto& Item)
	{
		if (Item.Vehicle == 2 && not Enemy.AllowsSmoke())
		{
			return false;
		}
		Played.Add(Item.Vehicle);
		return true;
	}, [] { return false; });
	TestTrue(TEXT("Lost sight skips nearest without spending its slot"), Played.Num() == 1 && Played[0] == 3 && Queue.Pending.IsEmpty());
	Queue.Enqueue({6, 0., Now}, Capacity);
	Queue.Prune(Now + StartWindowSeconds);
	TestTrue(TEXT("No burst once driving"), Queue.Pending.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMoveStartSmokeSpreadTest, "RTS.MoveStartSmoke.Queue.Group",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMoveStartSmokeSpreadTest::RunTest(const FString&)
{
	using namespace MoveStartSmokeRules;
	constexpr int32 Group = 30;
	constexpr int32 Total = 48;
	constexpr int32 Fps = 20;
	constexpr int32 YieldAfter = 4;
	TStartQueue<int32> Queue;
	for (int32 Id = Group; Id > 0; --Id)
	{
		Queue.Enqueue({Id, double(Id * Id), 0.}, Total);
	}
	FBudget Budget;
	int32 Played = 0;
	const auto Play = [this, &Played](const auto& Item)
	{
		TestEqual(TEXT("Centre first"), Item.Vehicle, ++Played);
		return true;
	};
	const auto Continue = [] { return false; };
	Queue.Drain(Budget, 0, 0, Group, Total, Play, [&Played] { return Played >= YieldAfter; });
	TestEqual(TEXT("Time slice yields with work pending"), Played, YieldAfter);
	Queue.Drain(Budget, 1, Played, Group, Total, Play, Continue);
	Queue.Drain(Budget, 1, Played, Group, Total, Play, Continue);
	TestEqual(TEXT("Multiple drains respect hard cap"), Played, YieldAfter + MaxPerFrame);
	Queue.Drain(Budget, 2, Total, Group, Total, Play, Continue);
	TestEqual(TEXT("No partial pair at total cap"), Played, YieldAfter + MaxPerFrame);
	for (int32 Frame = 3; Frame < Fps * StartWindowSeconds; ++Frame)
	{
		Queue.Prune(double(Frame) / Fps);
		Queue.Drain(Budget, Frame, Played, Group, Total, Play, Continue);
	}
	TestEqual(TEXT("All starts before nav settle"), Played, Group);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMoveStartSmokePlacementTest, "RTS.MoveStartSmoke.Placement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMoveStartSmokePlacementTest::RunTest(const FString&)
{
	using namespace MoveStartSmokeRules;
	const FBox Bounds(FVector(-300., -120., -50.), FVector(380., 160., 150.));
	const FPlacement Tracks{Bounds, false, {}};
	constexpr double RearAxle = -240.;
	const FPlacement Wheels{Bounds, true, RearAxle};
	const FVector Left = Tracks.Contact(-1.);
	const FVector Right = Tracks.Contact(1.);
	TestTrue(TEXT("Rear half"), Left.X < Bounds.GetCenter().X && Left.X > Bounds.Min.X);
	TestTrue(TEXT("Outside edges at ground"), Left.Y == Bounds.Min.Y && Right.Y == Bounds.Max.Y && Left.Z == Bounds.Min.Z);
	TestEqual(TEXT("Tyre at rear axle"), Wheels.Contact(1.).X, RearAxle);
	constexpr float TrackScale = 1.f;
	constexpr float WheelScale = 0.65f;
	const float Size = Tracks.Size(1., TrackScale, WheelScale);
	TestTrue(TEXT("Narrow hull"), Tracks.Size(0.75, TrackScale, WheelScale) < Size);
	TestTrue(TEXT("Wide hull"), Tracks.Size(1.25, TrackScale, WheelScale) > Size);
	TestTrue(TEXT("Smaller wheel burst"), Wheels.Size(1., TrackScale, WheelScale) < Size);
	const FVector Normal = FVector(0.2, -0.3, 1.).GetSafeNormal();
	for (const double Side : {-1., 1.})
	{
		const FVector Point = Tracks.Contact(Side);
		const FTransform Basis = OnGround(Point, Normal, FVector::ForwardVector, Side);
		TestTrue(TEXT("At contact"), Basis.GetLocation().Equals(Point));
		TestTrue(TEXT("Slope up"), Basis.GetUnitAxis(EAxis::Z).Equals(Normal));
		TestTrue(TEXT("Facing forward"), Basis.GetUnitAxis(EAxis::X).X > 0.);
		TestTrue(TEXT("Outwards"), Basis.TransformVector(FVector::RightVector).Y * Side > 0.);
	}
	return true;
}

#endif
