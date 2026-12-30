#if WITH_DEV_AUTOMATION_TESTS

#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "Engine/DataTable.h"
#include "UObject/StrongObjectPtr.h"

namespace PDMergeRemoteCoreTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	FPDMergeSettings Settings()
	{
		FPDMergeSettings Result;
		Result.Shape = EPDGiftShape::Fan;
		Result.Capacity = 12;
		Result.Weight = 1;
		Result.MaxSources = 2;
		Result.TrialFraction = 0.5f;
		Result.RipenSecondsPerPoint = 1.f;
		Result.SettleSeconds = 1.f;
		Result.StepSeconds = 0.25f;
		Result.FeedSeconds = 1.f;
		Result.QuietSeconds = 1.f;
		return Result;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeRemoteCoreProjection, "RTS.PDMerge.Core.RemoteProjection",
	PDMergeRemoteCoreTests::Flags)

bool FPDMergeRemoteCoreProjection::RunTest(const FString&)
{
	TStrongObjectPtr<UPDMergeComponent> State(NewObject<UPDMergeComponent>());
	State->M_Settings = PDMergeRemoteCoreTests::Settings();

	FPDMergeSnapshot Projection;
	Projection.Paid = 6;
	Projection.Ripe = 6.f;
	Projection.bTrialSpent = true;
	Projection.FeedStartSeconds = 20.0;
	Projection.FeedEndSeconds = 21.0;
	Projection.Revision = 8;
	TestFalse(TEXT("authority cannot install a guest snapshot"), State->StoreRemote(Projection, true, 1, 20.25));
	State->bM_RemoteOnly = true;
	TestTrue(TEXT("return installs the spent trial and contact baseline"), State->StoreRemote(Projection, true, 1, 20.25));
	TestEqual(TEXT("the projected spent trial remains spent"),
		PDMerge::Core::GiftAvailability(State->M_Remote, 20.25, State->M_Settings), EPDMergeResult::Spent);
	TestTrue(TEXT("the returned contact suppresses the initial donor lunge"), State->bM_RemoteSilentFeed);
	FPDGiftCast Gift;
	TestFalse(TEXT("a guest component cannot spend"), State->TrySpend(Gift));
	TestEqual(TEXT("installation has no authority payment"), State->M_Intake.Read(20.25, State->M_Settings).Paid, 0);

	++Projection.Revision;
	TestTrue(TEXT("a newer view can retain the same contact"), State->StoreRemote(Projection, false, 1, 20.5));
	TestTrue(TEXT("an update to the returned contact still suppresses the lunge"), State->bM_RemoteSilentFeed);
	++Projection.Revision;
	Projection.FeedStartSeconds = 22.0;
	Projection.FeedEndSeconds = 23.0;
	TestTrue(TEXT("a different contact updates the projection"), State->StoreRemote(Projection, false, 1, 22.0));
	TestFalse(TEXT("a new live contact can begin a lunge"), State->bM_RemoteSilentFeed);

	State->OnOwnerChanged(1, 2);
	TestFalse(TEXT("capture invalidates the previously installed view"), State->bM_RemoteCurrent);
	TestFalse(TEXT("a captured host rejects a duplicate baseline"), State->StoreRemote(Projection, true, 2, 22.0));
	FPDMergeSnapshot Clear;
	Clear.Revision = Projection.Revision + 1;
	TestTrue(TEXT("a newer visibility clear for the current owner installs"), State->StoreRemote(Clear, true, 2, 22.0));
	TestFalse(TEXT("a stale pre-clear view cannot restore a paid trial"), State->StoreRemote(Projection, true, 2, 22.0));
	TestEqual(TEXT("the cleared view stays unpaid"), State->M_Remote.Paid, 0);
	TestEqual(TEXT("the cleared view has no active feed"), State->M_Remote.FeedEndSeconds, 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeRemoteCoreLinks, "RTS.PDMerge.Core.RemoteSourceLinks",
	PDMergeRemoteCoreTests::Flags)

bool FPDMergeRemoteCoreLinks::RunTest(const FString&)
{
	FPDMergeSourceSnapshot Projected;
	Projected.Host = GetMutableDefault<AActor>();
	Projected.FeedingMember = GetMutableDefault<ASquadUnit>();
	Projected.ExecutionSerial = 99;
	Projected.Phase = EPDMergePhase::Feeding;
	Projected.PhaseStartSeconds = 10.0;
	Projected.PhaseDueSeconds = 11.0;
	Projected.ClosedMembers = 3;

	PDMerge::Core::FilterGuestSource(Projected, true, false);
	TestTrue(TEXT("a permitted host link survives an unavailable member binding"), Projected.Host.IsValid());
	TestFalse(TEXT("the lost member binding clears the previous donor"), Projected.FeedingMember.IsValid());
	TestEqual(TEXT("the timed feed survives for the permitted link"), Projected.PhaseDueSeconds, 11.0);
	TestEqual(TEXT("the guest projection carries no queue serial"), Projected.ExecutionSerial, uint64{0});

	PDMerge::Core::FilterGuestSource(Projected, false, false);
	TestFalse(TEXT("revoking a host binding removes its reference"), Projected.Host.IsValid());
	TestEqual(TEXT("the unlinked source reports idle"), Projected.Phase, EPDMergePhase::None);
	TestEqual(TEXT("the lost link clears the start"), Projected.PhaseStartSeconds, 0.0);
	TestEqual(TEXT("the lost link clears the deadline"), Projected.PhaseDueSeconds, 0.0);
	TestEqual(TEXT("the permitted pack keeps its closed total"), Projected.ClosedMembers, uint8{3});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeRemoteCoreSourceChanges, "RTS.PDMerge.Core.SourceChangeBatch",
	PDMergeRemoteCoreTests::Flags)

bool FPDMergeRemoteCoreSourceChanges::RunTest(const FString&)
{
	TStrongObjectPtr<UPDMergeComponent> State(NewObject<UPDMergeComponent>());
	TStrongObjectPtr<UObject> FirstSource(NewObject<UDataTable>());
	TStrongObjectPtr<UObject> FirstMember(NewObject<UDataTable>());
	TStrongObjectPtr<UObject> SecondSource(NewObject<UDataTable>());
	TStrongObjectPtr<UObject> SecondMember(NewObject<UDataTable>());
	State->M_Settings = PDMergeRemoteCoreTests::Settings();
	const PDMerge::Core::FLease First{FObjectKey(FirstSource.Get()), 11, 1, {FObjectKey(FirstMember.Get())}};
	const PDMerge::Core::FLease Second{FObjectKey(SecondSource.Get()), 12, 1, {FObjectKey(SecondMember.Get())}};
	if (not TestTrue(TEXT("first pack reserves"), State->M_Intake.Reserve(First, State->M_Settings))
		|| not TestTrue(TEXT("second pack reserves"), State->M_Intake.Reserve(Second, State->M_Settings)))
	{
		return false;
	}

	FPDMergeSourceSnapshot Projected;
	TestTrue(TEXT("the second pack starts with a waiting view"),
		State->M_Intake.ReadSource(Second.Source, Second.Serial, Second.Owner, Second.Owner, State->M_Settings, Projected));
	TestEqual(TEXT("the second pack is waiting"), Projected.Phase, EPDMergePhase::Waiting);

	TestFalse(TEXT("a stale release leaves the current lease and sends nothing"),
		State->ReleaseTrackedLease(First.Source, Second.Serial));
	TestTrue(TEXT("stale release emits no dirty source"), State->M_DirtySources.IsEmpty());
	TestTrue(TEXT("current release removes the first original's claim"), State->ReleaseTrackedLease(First.Source, First.Serial));
	TestTrue(TEXT("lost claim dirties the outgoing pack"), State->M_DirtySources.Contains(First.Source));
	TestTrue(TEXT("promotion dirties the waiting pack"), State->M_DirtySources.Contains(Second.Source));
	TestTrue(TEXT("the surviving original is now front"),
		State->M_Intake.FrontMember(Second.Source, Second.Serial) == Second.Members[0]);
	TestTrue(TEXT("the promoted pack still has a view"),
		State->M_Intake.ReadSource(Second.Source, Second.Serial, Second.Owner, Second.Owner, State->M_Settings, Projected));
	TestEqual(TEXT("promotion changes waiting to approach"), Projected.Phase, EPDMergePhase::Approaching);
	TestEqual(TEXT("release returns one point of room"), State->M_Intake.Room(State->M_Settings), 11);
	TestEqual(TEXT("release makes no payment"), State->M_Intake.Read(30.0, State->M_Settings).Paid, 0);

	TestTrue(TEXT("pruning the last available original clears the promoted lease"),
		State->DropTrackedMember(Second.Source, Second.Serial, Second.Members[0]));
	TestEqual(TEXT("repeated dirties for the same pack coalesce"), State->M_DirtySources.Num(), 2);
	TestFalse(TEXT("no queued reservation survives the prune"), State->M_Intake.HasIntake());
	State->FlushSourceChanges();
	TestTrue(TEXT("standalone flush discards local dirties"), State->M_DirtySources.IsEmpty());
	return true;
}

#endif
