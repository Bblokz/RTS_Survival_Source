#if WITH_DEV_AUTOMATION_TESTS
#include "../RTSOrderRules.h"
#include "../../Players/RTSOwnerSession.h"
#include "../../Resume/RTSControlGrant.h"
#include "../../Resume/RTSFreezeGuard.h"
#include "../../Resume/RTSFacetReadback.h"
#include "../../Vision/RTSVisionBindings.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "Components/SceneComponent.h"

namespace RTSAuthorityTests
{
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSAuthorityTargets, "RTS.Net.Orders.TargetAuthority", RTSAuthorityTests::Flags)
bool FRTSAuthorityTargets::RunTest(const FString&)
{
	using namespace RTSOrderRules;
	constexpr uint8 Vehicle = uint8(ETowedActorTarget::TowVehicle);
	constexpr uint8 Gun = uint8(ETowedActorTarget::TowTeamWeapon);
	TestTrue(TEXT("own vehicle"), CanTow(2, 2, false, Vehicle));
	TestFalse(TEXT("allied vehicle"), CanTow(2, 1, false, Vehicle));
	TestFalse(TEXT("vehicle forged as crew"), CanTow(2, 2, false, Gun));
	TestFalse(TEXT("team gun forged as vehicle"), CanTow(2, 2, true, Vehicle));
	TestTrue(TEXT("matching crew"), CanTow(2, 2, true, Gun));
	TestTrue(TEXT("visible rally"), RallyTarget(true, true));
	TestFalse(TEXT("rally target left sight"), RallyTarget(false, true));
	TestFalse(TEXT("rally target no longer usable"), RallyTarget(true, false));
	TestFalse(TEXT("enemy transport"), CargoAccess(true, false));
	TestFalse(TEXT("enemy in neutral building"), CargoAccess(false, true));
	TestTrue(TEXT("empty neutral building"), CargoAccess(false, false));
	TestTrue(TEXT("own home"), HasHome(2, 2, true));
	TestFalse(TEXT("cannot retreat to ally"), HasHome(2, 1, true));
	TestFalse(TEXT("destroyed home"), HasHome(2, 2, false));
	TestTrue(TEXT("deployed"), CanPack(true, false));
	TestFalse(TEXT("already truck"), CanPack(false, false));
	TestFalse(TEXT("being sold"), CanPack(true, true));
	TestTrue(TEXT("conversion"), CanCancel(EAbilityID::IdConvertToVehicle, false, false));
	TestFalse(TEXT("mandatory"), CanCancel(EAbilityID::IdCreateBuilding, true, false));
	TestFalse(TEXT("unload"), CanCancel(EAbilityID::IdHarvestResource, false, false));
	TestFalse(TEXT("selling"), CanCancel(EAbilityID::IdCreateBuilding, false, true));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSAuthorityOrders, "RTS.Net.Orders.GeometryAndCapabilities", RTSAuthorityTests::Flags)
bool FRTSAuthorityOrders::RunTest(const FString&)
{
	using namespace RTSOrderRules;
	FRTSOrderIntent Request;
	Request.Type = ERTSPlayerCommandType::ExecuteGlobalAbility;
	Request.Point = FVector::ZeroVector;
	Request.Yaw = 0;
	TestTrue(TEXT("immediate spies"), Targetless(Request));
	Request.Point = FVector(100, 100, 0);
	TestFalse(TEXT("forged spies location"), Targetless(Request));
	Request.Type = ERTSPlayerCommandType::UnitOrder;
	Request.Kind = ERTSUnitOrderKind::RotateTowards;
	Request.Subtype = 1;
	TestTrue(TEXT("first turns east"), Facing(FVector(0, 100, 0), Request).IsNearlyZero());
	TestTrue(TEXT("second turns north"), FMath::IsNearlyEqual(Facing(FVector(100, 0, 0), Request).Yaw, 90.));
	Request.Subtype = 0;
	TestTrue(TEXT("drag retains fixed angle"), Facing(FVector::ZeroVector, Request).IsNearlyZero());
	TestFalse(TEXT("no formation on rotate"), UsesPlanner(Request));
	Request.Kind = ERTSUnitOrderKind::MarchToLocation;
	TestTrue(TEXT("march uses host formation"), UsesPlanner(Request));
	Request.Kind = ERTSUnitOrderKind::PatrolToLocation;
	TestTrue(TEXT("patrol uses host formation"), UsesPlanner(Request));
	TestFalse(TEXT("drag off map"), InMap(FVector(150, 0, 0), 100.));
	TestFalse(TEXT("generated member off map"), InMap(FVector(0, -101, 0), 100.));
	TestTrue(TEXT("inside"), InMap(FVector(0, -99, 0), 100.));
	const auto Weapon = WithIdentity(1, NewObject<USceneComponent>());
	const auto Replacement = WithIdentity(1, NewObject<USceneComponent>());
	TestNotEqual(TEXT("replacement weapon"), Weapon, Replacement);
	TestNotEqual(TEXT("removed socket attachment"), WithIdentity(Weapon, GetTransientPackage()), WithIdentity(Weapon, nullptr));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSAuthoritySeats, "RTS.Net.Owner.ReviewSeats", RTSAuthorityTests::Flags)
bool FRTSAuthoritySeats::RunTest(const FString&)
{
	FRTSMatchSlots Slots;
	TestTrue(TEXT("configure"), Slots.ConfigureSmoke(1, false));
	TestTrue(TEXT("German guest crew"), FRTSMatchSlots::GermanCrew(&Slots, 2));
	TestFalse(TEXT("Soviet enemy crew"), FRTSMatchSlots::GermanCrew(&Slots, 3));
	TestFalse(TEXT("legacy skirmish"), FRTSMatchSlots::GermanCrew(nullptr, 2));
	TestTrue(TEXT("P2 mission ability"), FRTSMatchSlots::GuestAuthority(true, 2));
	TestFalse(TEXT("AI never gets human manager"), FRTSMatchSlots::GuestAuthority(false, 2));
	TestFalse(TEXT("no co-op tech pause"), FRTSPlayers::MenuCanPause(FRTSMatchSlots::Roles));
	TestTrue(TEXT("solo tech pause"), FRTSPlayers::MenuCanPause({1, 3}));
	TestTrue(TEXT("AI spies can see P2"), FRTSPlayers::IsPlayerInMask(2, FRTSMatchSlots::Roles.Human));
	TestTrue(TEXT("registered faction"), RTSOrderRules::AllowResearch(true, true, true));
	TestFalse(TEXT("foreign tree"), RTSOrderRules::AllowResearch(true, true, false));
	TestFalse(TEXT("illegal loadout"), RTSOrderRules::AllowResearch(false, true, true));
	TestFalse(TEXT("unregistered effect"), RTSOrderRules::AllowResearch(true, false, true));
	FRTSControlGrant Grant;
	TestFalse(TEXT("normal P1 cannot focus P2"), Grant.SetFocus(2));
	Grant.bDelegated = true;
	TestTrue(TEXT("rebind P2"), Grant.SetFocus(2) && Grant.Focus == 2);
	TestTrue(TEXT("rebind P1"), Grant.SetFocus(1) && Grant.Focus == 1);
	TestTrue(TEXT("128th job"), FRTSOwnerView::FitsQueue(127, 127, 200));
	TestFalse(TEXT("129th job"), FRTSOwnerView::FitsQueue(128, 128, 200));
	TestFalse(TEXT("shared capacity"), FRTSOwnerView::FitsQueue(1, 600, 1500));
	FRTSOwnerSession Session;
	TestTrue(TEXT("initial capture"), Session.CaptureDue(0, 1));
	TestFalse(TEXT("clean owner"), Session.CaptureDue(0.1, 1));
	TestTrue(TEXT("dirty binding"), Session.CaptureDue(0.12, 2));
	Session.View.bQueueChanged = true;
	TestFalse(TEXT("burst bounded"), Session.CaptureDue(0.13, 2));
	TestTrue(TEXT("dirty retained"), Session.CaptureDue(0.2, 2));
	TestTrue(TEXT("passive audit"), Session.CaptureDue(0.5, 2));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSAuthorityFence, "RTS.Net.Resume.AppliedState", RTSAuthorityTests::Flags)
bool FRTSAuthorityFence::RunTest(const FString&)
{
	TArray<uint8> Observed = {1};
	TestFalse(TEXT("no wall on plain actor"), FRTSFacetReadback::Read(*GetMutableDefault<AActor>(), ERTSNetFacet::Holes, Observed));
	TestTrue(TEXT("no input echo"), Observed.IsEmpty());
	FRTSFreezeGuard Fence;
	TestFalse(TEXT("cinematic input remains locked"), Fence.CanRestoreInput(true, true));
	Fence.bRestoreInput = true;
	TestFalse(TEXT("replacement controller"), Fence.CanRestoreInput(true, false));
	TestTrue(TEXT("resume prior controls"), Fence.CanRestoreInput(true, true));
	Fence.Token = 42;
	Fence.bHeld = true;
	int32 Completed = 0;
	Fence.Complete({TWeakObjectPtr<UObject>(GetTransientPackage()), 42, [&Completed](UObject&)
	{
		++Completed;
	}});
	TestEqual(TEXT("effect waits"), Completed, 0);
	Fence.Drain();
	TestEqual(TEXT("effect applied after release"), Completed, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSVisionCoverageTest, "RTS.Net.Vision.DirtyCoverage", RTSAuthorityTests::Flags)
bool FRTSVisionCoverageTest::RunTest(const FString&)
{
	FRTSVisionBindings Vision;
	constexpr int32 Side = RTSVision::Side;
	Vision.M_Grid.Init(FVector2D::ZeroVector, Side, Side);
	Vision.M_Coverage.Init(0, Side * Side * RTSVision::Enemy);
	Vision.M_Sources.Add({FVector2D(0., 0.), 25.f, 1});
	Vision.M_Sources.Add({FVector2D(5., 5.), 25.f, 1});
	Vision.M_Sources.Add({FVector2D(-5., -5.), 25.f, 2});
	Vision.M_SourceKeys = {{0, 1, 1}, {0, 2, 2}, {0, 3, 3}};
	Vision.UpdateCoverage();
	Vision.UpdateCoverage();
	TestTrue(TEXT("static coverage untouched"), Vision.M_DirtyCells.IsEmpty());
	Vision.M_Sources[2].Location.X += 1.;
	Vision.UpdateCoverage();
	TestTrue(TEXT("one cell movement changes edges only"), Vision.M_DirtyCells.Num() > 0 && Vision.M_DirtyCells.Num() < 100);
	Vision.M_Sources.Swap(0, 2);
	Vision.M_SourceKeys.Swap(0, 2);
	Vision.UpdateCoverage();
	TestTrue(TEXT("reordering without movement touches no cells"), Vision.M_DirtyCells.IsEmpty());
	Vision.M_Sources.Swap(0, 2);
	Vision.M_SourceKeys.Swap(0, 2);
	Vision.M_SourceKeys.RemoveAt(0);
	Vision.M_Sources.RemoveAt(0);
	Vision.M_Sources[1].Location.X = 140.;
	Vision.UpdateCoverage();
	FRTSVisibilityGrid Reference;
	Reference.Init(FVector2D::ZeroVector, Side, Side);
	Reference.StampCircle(FVector2D(5., 5.), 25.f, 1);
	Reference.StampCircle(FVector2D(140., -5.), 25.f, 2);
	for (int32 Index = 0; Index < Side * Side; ++Index)
	{
		const FVector2D Point(2 * (Index % Side) - Side + 1, 2 * (Index / Side) - Side + 1);
		if (Vision.M_Grid.GetMaskAtLocation(Point) != Reference.GetMaskAtLocation(Point))
		{
			AddError(TEXT("dirty coverage differs from full raster"));
			return false;
		}
	}
	Vision.M_Viewer = RTSVision::Host;
	Vision.M_Sources.Reset();
	Vision.M_SourceKeys.Reset();
	Vision.M_Sources.Add({FVector2D::ZeroVector, 100.f, 1});
	Vision.M_SourceKeys.Add(FRTSVisionKey{0, 4, 4});
	Vision.UpdateCoverage();
	TestTrue(TEXT("large circle has deferred edges"), not Vision.M_Edges.IsEmpty());
	TestTrue(TEXT("bounded first slice"), Vision.M_DirtyCells.Num() <= 4096);
	for (int32 Slice = 0; Slice < 4; ++Slice)
	{
		Vision.UpdateCoverage();
	}
	TestTrue(TEXT("backlog drained"), Vision.M_Edges.IsEmpty());
	Vision.M_Sources[0].Location.X = 0.5;
	Vision.UpdateCoverage();
	TestTrue(TEXT("subcell jitter"), Vision.M_DirtyCells.IsEmpty());
	Vision.M_Sources[0].Location.X = 2.;
	Vision.UpdateCoverage();
	TestTrue(TEXT("cumulative cell move"), not Vision.M_DirtyCells.IsEmpty());
	FRTSMineKnowledge Knowledge;
	Knowledge.Reset(RTSVision::Enemy, 4);
	TestFalse(TEXT("concealed before contact"), Knowledge.View(2, 10).bEnabled);
	TestTrue(TEXT("contact"), Knowledge.Reveal(2, 0, 10) && Knowledge.View(2, 11).bEnabled);
	TestFalse(TEXT("no implicit P1 grant"), Knowledge.View(1, 11).bEnabled);
	return true;
}
#endif
