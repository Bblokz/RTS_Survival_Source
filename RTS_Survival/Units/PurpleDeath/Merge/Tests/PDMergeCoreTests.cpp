#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/DataTable.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Weapons/WeaponData/RTSDamageTypes/RTSDamageTypes.h"
#include "UObject/UnrealType.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeActors.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeCatalog.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeRow.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeRules.h"
#include "UObject/StrongObjectPtr.h"

namespace PDMergeCoreTests
{
	using namespace PDMerge;
	using namespace PDMerge::Core;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr uint8 FixtureOwner = 1;
	constexpr uint64 FixtureSerial = 1;

	TStrongObjectPtr<UDataTable> LoadFixture(FAutomationTestBase& Test)
	{
		TStrongObjectPtr<UDataTable> Table(NewObject<UDataTable>());
		Table->RowStruct = FPDMergeRow::StaticStruct();
		const FString Path = FPaths::ProjectDir() / TEXT("Source/Tools/PurpleDeathMerge/catalog/PDMerge.csv");
		FString CSV;
		if (not Test.TestTrue(TEXT("read the canonical table CSV without loading an asset"),
			FFileHelper::LoadFileToString(CSV, *Path)))
		{
			return {};
		}
		const TArray<FString> Problems = Table->CreateTableFromCSVString(CSV);
		for (const FString& Problem : Problems)
		{
			Test.AddError(Problem);
		}
		return Table;
	}

	bool LoadSettings(FAutomationTestBase& Test, FPDMergeSettings& Settings, const uint8 Host = Ram)
	{
		const TStrongObjectPtr<UDataTable> Table = LoadFixture(Test);
		Catalog::FResolved Catalog;
		Catalog.Load(Table.Get(), false);
		return Test.TestTrue(TEXT("fixture resolves enabled pair"), Catalog.Get(Host, Settings));
	}

	struct FActors
	{
		TArray<TStrongObjectPtr<UObject>> Objects;

		FObjectKey Add()
		{
			TStrongObjectPtr<UObject>& Object = Objects.Emplace_GetRef(NewObject<UDataTable>());
			return FObjectKey(Object.Get());
		}

		FLease Offer(const int32 Count, const uint64 Execution = FixtureSerial)
		{
			FLease Lease;
			Lease.Source = Add();
			Lease.Serial = Execution;
			Lease.Owner = FixtureOwner;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				Lease.Members.Add(Add());
			}
			return Lease;
		}
	};

	EContact Sample(FIntake& Intake, const FObjectKey Member, const FPDMergeSettings& Settings,
		double& Clock, const bool bOnGrowth = false)
	{
		Clock = GameSeconds(Clock + Settings.StepSeconds);
		return Intake.Contact(Member, true, true, bOnGrowth, Clock, Settings);
	}

	EContact ApproachUntilFeed(FIntake& Intake, const FObjectKey Member, const FPDMergeSettings& Settings,
		double& Clock, const bool bOnGrowth = false)
	{
		const double Deadline = Clock + Settings.TimeoutSeconds;
		EContact Verdict = EContact::Waiting;
		while (Clock < Deadline && Verdict == EContact::Waiting)
		{
			Verdict = Sample(Intake, Member, Settings, Clock, bOnGrowth);
		}
		return Verdict;
	}

	bool IsUnlinked(const FPDMergeSourceSnapshot& Snapshot)
	{
		return Snapshot.Phase == EPDMergePhase::None && Snapshot.ExecutionSerial == 0 && not Snapshot.Host.IsValid()
			&& not Snapshot.FeedingMember.IsValid() && Snapshot.PhaseStartSeconds == 0.0 && Snapshot.PhaseDueSeconds == 0.0;
	}

	bool AdvanceToDebit(FIntake& Intake, const FObjectKey Member, const FPDMergeSettings& Settings, double& Clock)
	{
		const double Deadline = Clock + Settings.TimeoutSeconds;
		while (Clock < Deadline)
		{
			if (Sample(Intake, Member, Settings, Clock) == EContact::Due)
			{
				return true;
			}
		}
		return false;
	}

	bool Feed(FIntake& Intake, const FLease& Lease, const FPDMergeSettings& Settings, double& Clock,
		TSet<FObjectKey>& PaidActors)
	{
		const FObjectKey Member = Intake.FrontMember(Lease.Source, Lease.Serial);
		if (not Member.ResolveObjectPtr())
		{
			return false;
		}
		const double Deadline = Clock + Settings.TimeoutSeconds;
		while (Clock < Deadline)
		{
			if (Sample(Intake, Member, Settings, Clock) == EContact::Due)
			{
				const bool bCommitted = Intake.Commit(Lease.Source, Lease.Serial, Member, true, Clock, Settings);
				const bool bPreviouslyPaid = PaidActors.Contains(Member);
				if (bCommitted)
				{
					PaidActors.Add(Member);
				}
				return bCommitted && not bPreviouslyPaid;
			}
		}
		return false;
	}

	bool Replay(FAutomationTestBase& Test, const FPDMergeSettings& Settings, const TArray<int32>& Packs)
	{
		FActors Actors;
		FIntake Intake;
		TSet<FObjectKey> PaidActors;
		double Clock = 1.0;
		for (const int32 Count : Packs)
		{
			const int32 PaidBefore = Intake.Read(Clock, Settings).Paid;
			const int32 ExpectedBodies = FMath::Min(Count, BodiesFor(Settings.Capacity - PaidBefore, Settings.Weight));
			const FLease Lease = Actors.Offer(Count);
			if (not Test.TestTrue(TEXT("reserve pack"), Intake.Reserve(Lease, Settings)))
			{
				return false;
			}
			while (Intake.HasLease(Lease.Source, Lease.Serial))
			{
				if (not Test.TestTrue(TEXT("each retirement token pays once"), Feed(Intake, Lease, Settings, Clock, PaidActors)))
				{
					return false;
				}
			}
			Test.TestEqual(TEXT("each pack pays only its remaining room"),
				Intake.Read(Clock, Settings).Paid - PaidBefore, ExpectedBodies * Settings.Weight);
		}
		const FPDMergeSnapshot State = Intake.Read(Clock + Settings.RipenSecondsPerPoint, Settings);
		Test.TestEqual(TEXT("full price in bodies"), PaidActors.Num(), 12);
		Test.TestEqual(TEXT("full paid"), State.Paid, Settings.Capacity);
		Test.TestEqual(TEXT("full ripe after final point catches up"), State.Ripe, static_cast<float>(Settings.Capacity));
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeCoreCatalog, "RTS.PDMerge.Core.CatalogAndInvalidRows", PDMergeCoreTests::Flags)
bool FPDMergeCoreCatalog::RunTest(const FString& Parameters)
{
	using namespace PDMergeCoreTests;
	TStrongObjectPtr<UDataTable> Table = LoadFixture(*this);
	if (not Table.IsValid())
	{
		return false;
	}
	Catalog::FResolved Catalog;
	FPDMergeSettings Fan;
	FPDMergeSettings Wire;
	Catalog.Load(Table.Get(), false);
	TestTrue(TEXT("Ram delivery resolves"), Catalog.Get(Ram, Fan) && Fan.Shape == EPDGiftShape::Fan);
	TestTrue(TEXT("Walker delivery resolves"), Catalog.Get(QuillWalker, Wire) && Wire.Shape == EPDGiftShape::Wire);
	TestEqual(TEXT("Ram price"), BodiesFor(Fan.Capacity, Fan.Weight), 12);
	TestEqual(TEXT("Walker price"), BodiesFor(Wire.Capacity, Wire.Weight), 12);
	TestFalse(TEXT("Crawler has zero receiving seats"), Catalog.Get(Crawler, Fan));

	const FName FanKey(TEXT("4_12"));
	const FPDMergeRow* Original = Table->FindRow<FPDMergeRow>(FanKey, TEXT("fixture"));
	if (not TestNotNull(TEXT("source delivery row"), Original))
	{
		return false;
	}
	FPDMergeRow Broken = *Original;
	Broken.DelaySeconds = -1.f;
	Table->AddRow(FanKey, Broken);
	Catalog.Load(Table.Get(), false);
	TestFalse(TEXT("malformed Fan resolves no gameplay settings"), Catalog.Get(Ram, Fan));
	TestTrue(TEXT("valid Wire remains enabled"), Catalog.Get(QuillWalker, Wire));
	FActors Actors;
	FIntake Intake;
	TestFalse(TEXT("absent settings cannot reserve a donor"), Intake.Reserve(Actors.Offer(1), Fan));
	FPDGiftCast Cast;
	TestFalse(TEXT("absent settings cannot start a cast"), Intake.TrySpend(Cast, 1.0, Fan));
	Table->RemoveRow(FName(TEXT("4")));
	Catalog.Load(Table.Get(), false);
	TestFalse(TEXT("missing Sting payload disables both pairs"), Catalog.Get(QuillWalker, Wire));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeCoreApproach, "RTS.PDMerge.Core.ApproachReservations", PDMergeCoreTests::Flags)
bool FPDMergeCoreApproach::RunTest(const FString& Parameters)
{
	using namespace PDMergeCoreTests;
	FPDMergeSettings Settings;
	if (not LoadSettings(*this, Settings))
	{
		return false;
	}
	FActors Actors;
	FIntake Intake;
	const FLease First = Actors.Offer(6);
	const FLease Second = Actors.Offer(7);
	const FLease Third = Actors.Offer(1);
	FLease Pending = First;
	Pending.Serial = 0;
	TestFalse(TEXT("a queued promise holds no room"), Intake.Reserve(Pending, Settings));
	TestTrue(TEXT("first active source reserves"), Intake.Reserve(First, Settings));
	TestTrue(TEXT("same-kind second source reserves remaining room"), Intake.Reserve(Second, Settings));
	TestFalse(TEXT("duplicate source cannot acquire another lease"), Intake.Reserve(First, Settings));
	TestFalse(TEXT("later overflow is rejected"), Intake.Reserve(Third, Settings));
	TestEqual(TEXT("capacity accounts for reservations"), Intake.ReservedPoints(Settings), 12);
	TestTrue(TEXT("first accepted source has its first offered member"), Intake.FrontMember(First.Source, FixtureSerial) == First.Members[0]);
	TestFalse(TEXT("waiting source cannot contact"), Intake.FrontMember(Second.Source, FixtureSerial).ResolveObjectPtr() != nullptr);
	TestFalse(TEXT("stale release is harmless"), Intake.Release(First.Source, FixtureSerial + 1));
	TestTrue(TEXT("loss drops exactly the designated front candidate"), Intake.DropMember(First.Source, FixtureSerial, First.Members[0]));
	TestTrue(TEXT("next surviving offered ID advances"), Intake.FrontMember(First.Source, FixtureSerial) == First.Members[1]);
	TestTrue(TEXT("release opens room for another source"), Intake.Release(First.Source, FixtureSerial) && Intake.Reserve(Third, Settings));
	TestFalse(TEXT("repeated release is empty"), Intake.Release(First.Source, FixtureSerial));
	TestTrue(TEXT("acceptance order survives release"), Intake.FrontMember(Second.Source, FixtureSerial) == Second.Members[0]);
	TestFalse(TEXT("an unoffered reinforcement cannot enter a lease"), Intake.DropMember(Second.Source, FixtureSerial, Actors.Add()));
	TestTrue(TEXT("host Stop releases the full line"), Intake.Stop());
	TestFalse(TEXT("empty host Stop is idempotent"), Intake.Stop());
	TestEqual(TEXT("zero-payment seat is free"), Intake.Room(Settings), Settings.Capacity);
	FPDMergeSettings ShortLine = Settings;
	ShortLine.MaxSources = 1;
	const FLease Leader = Actors.Offer(1);
	FLease Follower = Actors.Offer(1);
	Follower.Members.Insert(Leader.Members[0], 0);
	TestTrue(TEXT("leader can reserve one body"), Intake.Reserve(Leader, ShortLine));
	TestTrue(TEXT("one waiting source is admitted"), Intake.Reserve(Follower, ShortLine));
	TestEqual(TEXT("overlapping identity cannot reserve twice"), Intake.ReservedPoints(ShortLine), 2);
	TestFalse(TEXT("waiting source bound applies even with room left"), Intake.Reserve(Third, ShortLine));
	TestTrue(TEXT("released body can be reassigned to a new lease"), Intake.Release(Leader.Source, FixtureSerial));
	FLease Reassigned = Third;
	Reassigned.Members[0] = Leader.Members[0];
	TestTrue(TEXT("new serial or source may explicitly consent the released body"), Intake.Reserve(Reassigned, ShortLine));
	TestTrue(TEXT("original survivor is the follower's front"), Intake.FrontMember(Follower.Source, FixtureSerial) == Follower.Members.Last());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeCoreContact, "RTS.PDMerge.Core.ApproachContactAndInterruption", PDMergeCoreTests::Flags)
bool FPDMergeCoreContact::RunTest(const FString& Parameters)
{
	using namespace PDMergeCoreTests;
	FPDMergeSettings Settings;
	if (not LoadSettings(*this, Settings))
	{
		return false;
	}
	const FVector AtLimit(Settings.SettleSpeedCms, 0.0, 0.0);
	TestTrue(TEXT("exact settle speed is accepted"), IsSettled(AtLimit, FVector::ZeroVector, Settings.SettleSpeedCms));
	TestFalse(TEXT("vertical movement above the limit breaks settling"),
		IsSettled(FVector::ZeroVector, FVector(0.0, 0.0, Settings.SettleSpeedCms + 1.f), Settings.SettleSpeedCms));
	FActors Actors;
	FIntake Intake;
	const FLease Lease = Actors.Offer(2);
	Intake.Reserve(Lease, Settings);
	const FObjectKey Member = Lease.Members[0];
	double Clock = 1.0;
	TestTrue(TEXT("false reach before contact keeps the approach"), Intake.Contact(Member, false, false, false, Clock, Settings) == EContact::Waiting);
	Sample(Intake, Member, Settings, Clock);
	Clock = GameSeconds(Clock + Settings.StepSeconds);
	Intake.Contact(Member, true, false, false, Clock, Settings);
	TestTrue(TEXT("moving within reach restarts settling"), Sample(Intake, Member, Settings, Clock) == EContact::Waiting);
	const double SettleDeadline = Clock + Settings.TimeoutSeconds;
	while (Clock < SettleDeadline && Sample(Intake, Member, Settings, Clock, true) == EContact::Waiting)
	{
	}
	if (not TestTrue(TEXT("continuous settled contact begins feed"), Clock < SettleDeadline))
	{
		return false;
	}
	const FPDMergeSnapshot Feeding = Intake.Read(Clock, Settings);
	TestEqual(TEXT("living growth selects the initial short contact"),
		GameSeconds(Feeding.FeedEndSeconds - Feeding.FeedStartSeconds), GameSeconds(Settings.GrowthFeedSeconds));
	Sample(Intake, Member, Settings, Clock, false);
	TestEqual(TEXT("loss of growth does not change current due time"), Intake.Read(Clock, Settings).FeedEndSeconds, Feeding.FeedEndSeconds);
	Intake.Hit(Member, Clock, Settings);
	TestEqual(TEXT("HP loss removes active feed immediately"), Intake.Read(Clock, Settings).FeedEndSeconds, 0.0);
	TestEqual(TEXT("interrupted feed cannot mature"), Intake.Read(Clock + Settings.CooldownSeconds, Settings).Ripe, 0.f);
	TestTrue(TEXT("next sample remains quiet after a hit"), Sample(Intake, Member, Settings, Clock) == EContact::Waiting);
	const double RestartDeadline = Clock + Settings.QuietSeconds + Settings.SettleSeconds + Settings.FeedSeconds;
	while (Clock < RestartDeadline && Sample(Intake, Member, Settings, Clock) == EContact::Waiting)
	{
	}
	const FPDMergeSnapshot Restart = Intake.Read(Clock, Settings);
	TestEqual(TEXT("next contact uses the longer duration off growth"),
		GameSeconds(Restart.FeedEndSeconds - Restart.FeedStartSeconds), GameSeconds(Settings.FeedSeconds));
	Clock = GameSeconds(Clock + Settings.StepSeconds);
	Intake.Contact(Member, true, false, false, Clock, Settings);
	TestEqual(TEXT("movement during feeding clears the due time"), Intake.Read(Clock, Settings).FeedEndSeconds, 0.0);
	const double FirstHit = Clock;
	EContact Verdict = EContact::Waiting;
	while (Clock < GameSeconds(FirstHit + Settings.InterruptSeconds))
	{
		Intake.Hit(Member, Clock, Settings);
		Verdict = Sample(Intake, Member, Settings, Clock);
	}
	TestTrue(TEXT("sustained HP loss dismisses that source"), Verdict == EContact::CancelSource);
	TestTrue(TEXT("a lost sample alone cannot dismiss the line"), Intake.Contact(Member, false, false, false, Clock, Settings) == EContact::Waiting);
	TestEqual(TEXT("no interruption creates credit"), Intake.Read(Clock, Settings).Paid, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeCoreCommit, "RTS.PDMerge.Core.CommitPreflightAndReentry", PDMergeCoreTests::Flags)
bool FPDMergeCoreCommit::RunTest(const FString& Parameters)
{
	using namespace PDMergeCoreTests;
	FPDMergeSettings Settings;
	if (not LoadSettings(*this, Settings))
	{
		return false;
	}
	FActors Actors;
	FIntake Intake;
	const FLease Lease = Actors.Offer(2);
	Intake.Reserve(Lease, Settings);
	const FObjectKey Member = Lease.Members[0];
	double Clock = 1.0;
	TestTrue(TEXT("exactly one quarter HP qualifies"), IsEligibleHealth(25.f, 100.f, Settings.MinHealthFraction));
	TestFalse(TEXT("wounded donor below one quarter is ineligible"), IsEligibleHealth(24.99f, 100.f, Settings.MinHealthFraction));
	TestFalse(TEXT("zero HP is ineligible even with no wound gate"), IsEligibleHealth(0.f, 100.f, 0.f));
	TestTrue(TEXT("unchanged owner can commit"), IsCurrentOwner(FixtureOwner, FixtureOwner, FixtureOwner));
	TestFalse(TEXT("captured host cancels intake"), IsCurrentOwner(FixtureOwner, FixtureOwner, FixtureOwner + 1));
	TestFalse(TEXT("captured donor cancels intake"), IsCurrentOwner(FixtureOwner, FixtureOwner + 1, FixtureOwner));
	const double CommitDeadline = Clock + Settings.TimeoutSeconds;
	while (Clock < CommitDeadline && Sample(Intake, Member, Settings, Clock) != EContact::Due)
	{
	}
	if (not TestTrue(TEXT("continuous feed reaches a commit"), Clock < CommitDeadline))
	{
		return false;
	}
	TestFalse(TEXT("failed retirement preflight pays nothing"), Intake.Commit(Lease.Source, FixtureSerial, Member, false, Clock, Settings));
	TestFalse(TEXT("wrong execution serial pays nothing"), Intake.Commit(Lease.Source, FixtureSerial + 1, Member, true, Clock, Settings));
	TestFalse(TEXT("different member generation pays nothing"), Intake.Commit(Lease.Source, FixtureSerial, Actors.Add(), true, Clock, Settings));
	TestFalse(TEXT("last sample cannot be reused later"), Intake.Commit(Lease.Source, FixtureSerial, Member, true, Clock + Settings.StepSeconds, Settings));
	Intake.Hit(Member, Clock, Settings);
	TestFalse(TEXT("damage on last tick wins"), Intake.Commit(Lease.Source, FixtureSerial, Member, true, Clock, Settings));
	TestTrue(TEXT("last-tick casualty advances to original survivor"), Intake.DropMember(Lease.Source, FixtureSerial, Member));
	TSet<FObjectKey> Paid;
	TestTrue(TEXT("survivor pays exactly once"), Feed(Intake, Lease, Settings, Clock, Paid));
	TestEqual(TEXT("credits survive source release from retirement"), Intake.Read(Clock, Settings).Paid, Settings.Weight);
	TestFalse(TEXT("reentrant source release sees the exhausted lease"), Intake.Release(Lease.Source, FixtureSerial));
	TestFalse(TEXT("reentrant replay cannot pay again"), Intake.Commit(Lease.Source, FixtureSerial, Lease.Members[1], true, Clock, Settings));
	TestEqual(TEXT("only one real body paid"), Paid.Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeCoreGrowth, "RTS.PDMerge.Core.GrowthSplitAndTrial", PDMergeCoreTests::Flags)
bool FPDMergeCoreGrowth::RunTest(const FString& Parameters)
{
	using namespace PDMergeCoreTests;
	FPDMergeSettings Settings;
	FPDMergeSettings Wire;
	if (not LoadSettings(*this, Settings) || not LoadSettings(*this, Wire, QuillWalker))
	{
		return false;
	}
	Replay(*this, Settings, {4, 6, 6});
	Replay(*this, Wire, {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1});
	FActors Actors;
	FIntake Intake;
	TSet<FObjectKey> Paid;
	double Clock = 1.0;
	const FLease First = Actors.Offer(6);
	Intake.Reserve(First, Settings);
	for (int32 Index = 0; Index < First.Members.Num(); ++Index)
	{
		if (not TestTrue(TEXT("first six bodies pay"), Feed(Intake, First, Settings, Clock, Paid)))
		{
			return false;
		}
	}
	FPDGiftCast Cast;
	Cast.Shape = Settings.Shape;
	TestTrue(TEXT("six paid alone cannot cast"), Intake.CanSpend(Clock, Settings) == EPDMergeResult::Growing);
	TestFalse(TEXT("unripe attempt does not stamp a serial"), Intake.TrySpend(Cast, Clock, Settings));
	Clock = GameSeconds(Clock + Settings.RipenSecondsPerPoint);
	TestTrue(TEXT("six ripe unlocks the trial"), Intake.TrySpend(Cast, Clock, Settings));
	const FPDMergeSnapshot Trial = Intake.Read(Clock, Settings);
	TestTrue(TEXT("trial and serial are committed before effects"), Trial.bTrialSpent && Trial.Cast.Serial == Cast.Serial && Cast.Serial != 0);
	TestFalse(TEXT("wrong serial cannot end the field"), Intake.EndCast(Cast.Serial + 1));
	TestTrue(TEXT("matching serial ends only its own field"), Intake.EndCast(Cast.Serial));
	TestEqual(TEXT("ending field leaves recovery"), Intake.Read(Clock, Settings).ReadySeconds, Trial.ReadySeconds);
	TestTrue(TEXT("spent trial stays empty after cooldown when tissue is half ripe"),
		Intake.CanSpend(Trial.ReadySeconds + 1.0, Settings) == EPDMergeResult::Spent);
	const FLease Second = Actors.Offer(7);
	Intake.Reserve(Second, Settings);
	while (Intake.HasLease(Second.Source, FixtureSerial))
	{
		if (not TestTrue(TEXT("remaining six pay after spending"), Feed(Intake, Second, Settings, Clock, Paid)))
		{
			return false;
		}
		if (Paid.Num() == 9)
		{
			const double NineRipe = GameSeconds(Clock + Settings.RipenSecondsPerPoint);
			TestTrue(TEXT("nine ripe points do not grant a second trial"),
				Intake.CanSpend(NineRipe, Settings) == EPDMergeResult::Spent);
		}
	}
	TestEqual(TEXT("surplus body retains its identity and never pays"), Paid.Num(), 12);
	TestFalse(TEXT("last surplus body was unused"), Paid.Contains(Second.Members.Last()));
	Clock = GameSeconds(Clock + Settings.RipenSecondsPerPoint);
	TestTrue(TEXT("full ripeness preserves trial flag"), Intake.Read(Clock, Settings).bTrialSpent);
	TestTrue(TEXT("full ripeness does not reset cooldown"), Intake.CanSpend(Clock, Settings) == EPDMergeResult::Cooling);
	TestTrue(TEXT("full host can cast again only after shared recovery"), Intake.TrySpend(Cast, Trial.ReadySeconds, Settings));
	TestTrue(TEXT("repeat cast has a new serial"), Cast.Serial != Trial.Cast.Serial);
	const double NextReady = Intake.Read(Trial.ReadySeconds, Settings).ReadySeconds;
	TestTrue(TEXT("one live field locks a ready host"), Intake.CanSpend(NextReady, Settings) == EPDMergeResult::Busy);
	TestFalse(TEXT("old expiry cannot clear the new field"), Intake.EndCast(Trial.Cast.Serial));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeCoreClippedCredit, "RTS.PDMerge.Core.GrowthClippedCreditAndQuarters", PDMergeCoreTests::Flags)
bool FPDMergeCoreClippedCredit::RunTest(const FString& Parameters)
{
	using namespace PDMergeCoreTests;
	FPDMergeSettings Settings;
	if (not LoadSettings(*this, Settings))
	{
		return false;
	}
	// Deliberate one-seat counterexample whose last body has surplus weight.
	Settings.Capacity = 6;
	Settings.Weight = 4;
	FActors Actors;
	FIntake Intake;
	TSet<FObjectKey> Paid;
	double Clock = 1.0;
	const FLease Lease = Actors.Offer(3);
	TestTrue(TEXT("reserve the ceiling of capacity over weight"), Intake.Reserve(Lease, Settings));
	TestTrue(TEXT("first heavy meal commits"), Feed(Intake, Lease, Settings, Clock, Paid));
	TestEqual(TEXT("points are paid before any ripening"), Intake.Read(Clock, Settings).Ripe, 0.f);
	const double FirstQuarterClock = Clock + 1.5 * Settings.RipenSecondsPerPoint;
	TestEqual(TEXT("analytic first quarter is fractional"), Intake.Read(FirstQuarterClock, Settings).Ripe, 1.5f);
	TestTrue(TEXT("second heavy meal commits"), Feed(Intake, Lease, Settings, Clock, Paid));
	TestEqual(TEXT("surplus credit is clipped to capacity"), Intake.Read(Clock, Settings).Paid, 6);
	const float RipeAtSecond = Intake.Read(Clock, Settings).Ripe;
	TestTrue(TEXT("already ripe progress survives the next payment"), RipeAtSecond > 3.f && RipeAtSecond < 4.f);
	const double ToThirdQuarter = (4.5 - RipeAtSecond) * Settings.RipenSecondsPerPoint;
	TestTrue(TEXT("second meal passes through the third quarter"),
		FMath::IsNearlyEqual(Intake.Read(Clock + ToThirdQuarter, Settings).Ripe, 4.5f));
	const double ToFull = (6.0 - RipeAtSecond) * Settings.RipenSecondsPerPoint;
	TestTrue(TEXT("just below full stays below full"), Intake.Read(Clock + ToFull - 0.001, Settings).Ripe < 6.f);
	TestEqual(TEXT("full ripening caps at paid"), Intake.Read(Clock + Settings.CooldownSeconds, Settings).Ripe, 6.f);
	TestEqual(TEXT("exactly two bodies pay"), Paid.Num(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeCoreOrigin, "RTS.PDMerge.Core.PermanentInitialRoster", PDMergeCoreTests::Flags)
bool FPDMergeCoreOrigin::RunTest(const FString& Parameters)
{
	using namespace PDMergeCoreTests;
	FActors Actors;
	const FObjectKey First = Actors.Add();
	const FObjectKey Second = Actors.Add();
	const FObjectKey Replacement = Actors.Add();
	const TArray<FObjectKey> InitialMembers = {First, Second};
	const TArray<FObjectKey> LaterMembers = {First, Replacement};
	FInitialCrawlerRoster Early;
	Early.Capture(false, {First});
	TestTrue(TEXT("mark requested before load cannot certify partial roster"), Early.TakeMembers(InitialMembers).IsEmpty());
	Early.Capture(true, {First, Second});
	const TArray<FObjectKey> EarlyMembers = Early.TakeMembers(InitialMembers);
	TestTrue(TEXT("first completed load certifies both initial identities"),
		EarlyMembers.Num() == 2 && EarlyMembers.Contains(First) && EarlyMembers.Contains(Second));
	Early.Capture(true, {First, Replacement});
	TestTrue(TEXT("subsequent roster refresh cannot certify a replacement"), Early.TakeMembers(InitialMembers).IsEmpty());

	FInitialCrawlerRoster Late;
	Late.Capture(true, {First, Second});
	Late.Capture(true, {First, Replacement});
	const TArray<FObjectKey> LateMembers = Late.TakeMembers(LaterMembers);
	TestTrue(TEXT("late mark qualifies only the surviving initial member"), LateMembers.Num() == 1 && LateMembers.Contains(First));
	TestFalse(TEXT("original member that left the pack cannot be marked late"), LateMembers.Contains(Second));
	TestFalse(TEXT("late mark never includes a replacement"), LateMembers.Contains(Replacement));
	TestTrue(TEXT("provenance is applied at most once"), Late.TakeMembers(LaterMembers).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeCoreGiftGrant, "RTS.PDMerge.Core.CommitRequiresGiftGrant", PDMergeCoreTests::Flags)
bool FPDMergeCoreGiftGrant::RunTest(const FString& Parameters)
{
	using namespace PDMergeCoreTests;
	FPDMergeSettings Settings;
	if (not LoadSettings(*this, Settings))
	{
		return false;
	}
	FActors Actors;
	TStrongObjectPtr<UPDMergeComponent> State(NewObject<UPDMergeComponent>());
	TStrongObjectPtr<UPDMergeComponent> SourceState(NewObject<UPDMergeComponent>());
	State->M_Settings = Settings;
	FIntake& Intake = State->M_Intake;
	const FLease Lease = Actors.Offer(1);
	Intake.Reserve(Lease, Settings);
	const FObjectKey Member = Lease.Members[0];
	double Clock = 1.0;
	const double Deadline = Clock + Settings.TimeoutSeconds;
	while (Clock < Deadline && Sample(Intake, Member, Settings, Clock) != EContact::Due)
	{
	}
	if (not TestTrue(TEXT("fixture reaches the final contact sample"), Clock < Deadline))
	{
		return false;
	}
	TStrongObjectPtr<UCommandData> Card(NewObject<UCommandData>());
	FUnitAbilityEntry Gift;
	Gift.AbilityId = EAbilityID::IdPDGift;
	Gift.CustomType = Crawler;
	TestFalse(TEXT("failed installation leaves no gift grant"), HasGiftGrant(*Card.Get()));
	TestFalse(TEXT("empty grant pays nothing"), State->CreditReadyMember(*SourceState.Get(), Lease.Source, FixtureSerial, Member, true, Card.Get(), Clock));
	Card->SetAbilities({Gift});
	TestTrue(TEXT("production query recognizes the exact Crawler grant"), HasGiftGrant(*Card.Get()));
	Card->SetAbilities({});
	TestFalse(TEXT("grant that vanished at the final check pays nothing"),
		State->CreditReadyMember(*SourceState.Get(), Lease.Source, FixtureSerial, Member, true, Card.Get(), Clock));
	State->Stop();
	const FPDMergeSnapshot Cancelled = Intake.Read(Clock, Settings);
	TestEqual(TEXT("unpaid slot is not retained by paid progress"), Cancelled.Paid, 0);
	TestEqual(TEXT("unpaid slot is not retained by active contact"), Cancelled.FeedEndSeconds, 0.0);
	TestEqual(TEXT("failed/vanished grants leave no ripe tissue"), Cancelled.Ripe, 0.f);
	TestEqual(TEXT("failed/vanished grants and cancellation close nothing"), SourceState->GetClosedMembers(), uint8{0});

	FLease PaidLease = Actors.Offer(2, FixtureSerial + 1);
	PaidLease.Source = Lease.Source;
	Intake.Reserve(PaidLease, Settings);
	Card->SetAbilities({Gift});
	const FObjectKey PaidMember = PaidLease.Members[0];
	if (not TestTrue(TEXT("new lease has a valid last contact sample"), AdvanceToDebit(Intake, PaidMember, Settings, Clock)))
	{
		return false;
	}
	TestTrue(TEXT("successful debit closes a slot before any retirement callback"),
		State->CreditReadyMember(*SourceState.Get(), PaidLease.Source, PaidLease.Serial, PaidMember, true, Card.Get(), Clock));
	TestEqual(TEXT("closed count belongs to the pack"), SourceState->GetClosedMembers(), uint8{1});
	TestEqual(TEXT("host carries no pack closed count"), State->GetClosedMembers(), uint8{0});
	TestFalse(TEXT("duplicate debit cannot close another slot"),
		State->CreditReadyMember(*SourceState.Get(), PaidLease.Source, PaidLease.Serial, PaidMember, true, Card.Get(), Clock));
	Intake.DropMember(PaidLease.Source, PaidLease.Serial, PaidLease.Members[1]);
	TestFalse(TEXT("loss of the remaining body leaves no active lease"), Intake.HasLease(PaidLease.Source, PaidLease.Serial));
	SourceState->OnOwnerChanged(FixtureOwner, FixtureOwner + 1);
	TestEqual(TEXT("closed count survives idle, casualty and capture"), SourceState->GetClosedMembers(), uint8{1});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeCoreHealthWatch, "RTS.PDMerge.Core.ApproachHealthWatch", PDMergeCoreTests::Flags)
bool FPDMergeCoreHealthWatch::RunTest(const FString& Parameters)
{
	using namespace PDMergeCoreTests;
	FPDMergeSettings Settings;
	if (not LoadSettings(*this, Settings))
	{
		return false;
	}
	TStrongObjectPtr<UPDMergeComponent> State(NewObject<UPDMergeComponent>());
	TStrongObjectPtr<UHealthComponent> HostHealth(NewObject<UHealthComponent>());
	TStrongObjectPtr<UHealthComponent> FirstHealth(NewObject<UHealthComponent>());
	TStrongObjectPtr<UHealthComponent> SurvivorHealth(NewObject<UHealthComponent>());
	TStrongObjectPtr<UHealthComponent> NextHealth(NewObject<UHealthComponent>());
	HostHealth->SetMaxHealth(100.f);
	FirstHealth->SetMaxHealth(100.f);
	SurvivorHealth->SetMaxHealth(100.f);
	NextHealth->SetMaxHealth(100.f);
	State->M_Settings = Settings;
	FIntake& Intake = State->M_Intake;
	FActors Actors;
	const FLease First = Actors.Offer(2);
	const FLease Next = Actors.Offer(1);
	const FObjectKey Member = First.Members[0];
	const FObjectKey Survivor = First.Members[1];
	const FObjectKey NextMember = Next.Members[0];
	Intake.Reserve(First, Settings);
	Intake.Reserve(Next, Settings);
	double Clock = 0.0;
	if (not TestTrue(TEXT("first member is feeding"), ApproachUntilFeed(Intake, Member, Settings, Clock) == EContact::Feeding))
	{
		return false;
	}
	State->WatchHealth(Member, HostHealth.Get(), FirstHealth.Get());
	const double FirstDue = Intake.Read(Clock, Settings).FeedEndSeconds;
	float Damage = 0.f;
	FirstHealth->TakeDamage(Damage, ERTSDamageType::Kinetic);
	TestEqual(TEXT("zero applied damage leaves contact intact"), Intake.Read(Clock, Settings).FeedEndSeconds, FirstDue);
	Damage = 10.f;
	FirstHealth->TakeDamage(Damage, ERTSDamageType::Kinetic);
	FirstHealth->Heal(10.f);
	TestEqual(TEXT("health returned before the next approach sample"), FirstHealth->GetCurrentHealth(), 100.f);
	TestEqual(TEXT("real damage event still cleared feed"), Intake.Read(Clock, Settings).FeedEndSeconds, 0.0);
	TestTrue(TEXT("hit imposes quiet before the next sample"), Sample(Intake, Member, Settings, Clock) == EContact::Waiting);

	const uint32 OldEpoch = State->M_HealthWatchEpoch;
	Intake.DropMember(First.Source, FixtureSerial, Member);
	State->Changed();
	TestFalse(TEXT("lost member health unbound while the source survives"), FirstHealth->GetOnHealthLost().IsBound());
	TestFalse(TEXT("host watch unbound between front members"), HostHealth->GetOnHealthLost().IsBound());
	if (not TestTrue(TEXT("surviving reserved member takes the front"),
		ApproachUntilFeed(Intake, Survivor, Settings, Clock) == EContact::Feeding))
	{
		return false;
	}
	State->WatchHealth(Survivor, HostHealth.Get(), SurvivorHealth.Get());
	const double SurvivorDue = Intake.Read(Clock, Settings).FeedEndSeconds;
	State->OnHealthLost(Member, OldEpoch);
	State->OnHealthLost(Member, State->M_HealthWatchEpoch);
	Damage = 10.f;
	FirstHealth->TakeDamage(Damage, ERTSDamageType::Kinetic);
	TestEqual(TEXT("old callback and subsequent old-member damage leave survivor feeding"),
		Intake.Read(Clock, Settings).FeedEndSeconds, SurvivorDue);

	Intake.Release(First.Source, FixtureSerial);
	State->Changed();
	TestFalse(TEXT("source release unbinds its member while another source waits"), SurvivorHealth->GetOnHealthLost().IsBound());
	if (not TestTrue(TEXT("next source can feed"), ApproachUntilFeed(Intake, NextMember, Settings, Clock) == EContact::Feeding))
	{
		return false;
	}
	State->WatchHealth(NextMember, HostHealth.Get(), NextHealth.Get());
	Damage = 10.f;
	HostHealth->TakeDamage(Damage, ERTSDamageType::Kinetic);
	HostHealth->Heal(10.f);
	TestEqual(TEXT("host health loss also clears the current feed"), Intake.Read(Clock, Settings).FeedEndSeconds, 0.0);
	State->OnOwnerChanged(FixtureOwner, FixtureOwner + 1);
	TestFalse(TEXT("host owner change releases the remaining source"), Intake.HasLease(Next.Source, FixtureSerial));
	TestFalse(TEXT("host owner change unbinds the new member"), NextHealth->GetOnHealthLost().IsBound());
	TestFalse(TEXT("host owner change unbinds host HP"), HostHealth->GetOnHealthLost().IsBound());
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeCoreSourceProjection, "RTS.PDMerge.Core.SourceProjection", PDMergeCoreTests::Flags)
bool FPDMergeCoreSourceProjection::RunTest(const FString& Parameters)
{
	using namespace PDMergeCoreTests;
	FPDMergeSettings Settings;
	if (not LoadSettings(*this, Settings))
	{
		return false;
	}
	FActors Actors;
	FIntake Intake;
	const FLease First = Actors.Offer(3);
	const FLease Second = Actors.Offer(1, FixtureSerial + 1);
	const FObjectKey Member = First.Members[0];
	FPDMergeSourceSnapshot View;
	View.ExecutionSerial = 99;
	View.ClosedMembers = 99;
	const ASquadController* Unclassified = GetDefault<ASquadController>();
	TestFalse(TEXT("public read rejects an unclassified source"), PDMerge::ReadSource(*Unclassified, View));
	TestTrue(TEXT("invalid read clears reused output"), IsUnlinked(View) && View.ClosedMembers == 0);
	TestFalse(TEXT("queued promise has no source link"),
		Intake.ReadSource(First.Source, First.Serial, FixtureOwner, FixtureOwner, Settings, View));

	Intake.Reserve(First, Settings);
	Intake.Reserve(Second, Settings);
	const auto ReadFirst = [&]()
	{
		return Intake.ReadSource(First.Source, First.Serial, FixtureOwner, FixtureOwner, Settings, View);
	};
	const auto ReadSecond = [&]()
	{
		return Intake.ReadSource(Second.Source, Second.Serial, FixtureOwner, FixtureOwner, Settings, View);
	};
	TestTrue(TEXT("only the front approaches"), ReadFirst() && View.Phase == EPDMergePhase::Approaching);
	TestTrue(TEXT("second lease waits without phase times"), ReadSecond() && View.Phase == EPDMergePhase::Waiting
		&& View.ExecutionSerial == Second.Serial && View.PhaseStartSeconds == 0.0 && View.PhaseDueSeconds == 0.0);
	TestFalse(TEXT("stale execution is refused"), Intake.ReadSource(First.Source, Second.Serial, FixtureOwner, FixtureOwner, Settings, View));
	TestTrue(TEXT("serial rejection clears reused output"), IsUnlinked(View));
	TestFalse(TEXT("changed source owner is refused"),
		Intake.ReadSource(First.Source, First.Serial, FixtureOwner + 1, FixtureOwner, Settings, View));
	TestFalse(TEXT("changed host owner is refused"),
		Intake.ReadSource(First.Source, First.Serial, FixtureOwner, FixtureOwner + 1, Settings, View));
	TestTrue(TEXT("projection never mutates a lease"), ReadFirst() && View.ExecutionSerial == First.Serial);

	double Clock = 1.0;
	Sample(Intake, Member, Settings, Clock);
	TestTrue(TEXT("settling publishes its recorded start and due time"), ReadFirst() && View.Phase == EPDMergePhase::Settling
		&& View.PhaseStartSeconds == Clock && View.PhaseDueSeconds == GameSeconds(Clock + Settings.SettleSeconds)
		&& not View.FeedingMember.IsValid());
	Intake.Hit(Member, Clock, Settings);
	TestTrue(TEXT("settling hit clears both times"), ReadFirst() && View.Phase == EPDMergePhase::Approaching
		&& View.PhaseStartSeconds == 0.0 && View.PhaseDueSeconds == 0.0);
	if (not TestTrue(TEXT("front can settle again after quiet"),
		ApproachUntilFeed(Intake, Member, Settings, Clock, true) == EContact::Feeding))
	{
		return false;
	}
	const double GrowthDue = GameSeconds(Clock + Settings.GrowthFeedSeconds);
	TestTrue(TEXT("feeding projects the frozen growth duration"), ReadFirst() && View.Phase == EPDMergePhase::Feeding
		&& View.PhaseStartSeconds == Clock && View.PhaseDueSeconds == GrowthDue);
	Sample(Intake, Member, Settings, Clock, false);
	TestTrue(TEXT("a later off-growth sample keeps the original due time"), ReadFirst() && View.PhaseDueSeconds == GrowthDue);
	Clock = GameSeconds(Clock + Settings.StepSeconds);
	Intake.Contact(Member, true, false, false, Clock, Settings);
	TestTrue(TEXT("movement within reach clears feeding"), ReadFirst() && View.Phase == EPDMergePhase::Approaching
		&& View.PhaseStartSeconds == 0.0 && View.PhaseDueSeconds == 0.0 && not View.FeedingMember.IsValid());
	Intake.DropMember(First.Source, First.Serial, Member);
	TestTrue(TEXT("pruning the old member keeps the original lease undated"), ReadFirst() && View.Phase == EPDMergePhase::Approaching);
	TestTrue(TEXT("next original member is front after prune"), Intake.FrontMember(First.Source, First.Serial) == First.Members[1]);

	const FObjectKey Survivor = First.Members[1];
	if (not TestTrue(TEXT("replacement front can reach debit"), AdvanceToDebit(Intake, Survivor, Settings, Clock)))
	{
		return false;
	}
	Intake.Hit(Survivor, Clock, Settings);
	TestTrue(TEXT("final-time damage invalidates the previous feeding projection"), ReadFirst() && View.Phase == EPDMergePhase::Approaching);
	if (not TestTrue(TEXT("quiet re-approach reaches debit"), AdvanceToDebit(Intake, Survivor, Settings, Clock)))
	{
		return false;
	}
	TestTrue(TEXT("partial payment keeps the lease for its next original member"),
		Intake.Commit(First.Source, First.Serial, Survivor, true, Clock, Settings)
		&& ReadFirst() && View.Phase == EPDMergePhase::Approaching);
	Intake.Release(First.Source, First.Serial);
	TestTrue(TEXT("release advances the waiting source without inheriting times"), ReadSecond()
		&& View.Phase == EPDMergePhase::Approaching && View.ExecutionSerial == Second.Serial && View.PhaseDueSeconds == 0.0);
	Intake.Stop();
	TestFalse(TEXT("host stop removes the remaining link"), ReadSecond());
	TestTrue(TEXT("stop leaves an empty lease projection"), IsUnlinked(View));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeCoreCatalogDigest, "RTS.PDMerge.Core.CatalogDigest", PDMergeCoreTests::Flags)
bool FPDMergeCoreCatalogDigest::RunTest(const FString& Parameters)
{
	using namespace PDMergeCoreTests;
	const TStrongObjectPtr<UDataTable> Original = LoadFixture(*this);
	if (not Original.IsValid())
	{
		return false;
	}
	Catalog::FResolved Catalog;
	Catalog.Load(Original.Get(), false);
	const uint32 OriginalDigest = Catalog.GetDigest();
	TestTrue(TEXT("loaded production fixture has a digest"), OriginalDigest != 0);

	TStrongObjectPtr<UDataTable> Reordered(NewObject<UDataTable>());
	Reordered->RowStruct = FPDMergeRow::StaticStruct();
	const TArray<FName> Keys = Original->GetRowNames();
	for (int32 Index = Keys.Num() - 1; Index >= 0; --Index)
	{
		const FPDMergeRow* Row = Original->FindRow<FPDMergeRow>(Keys[Index], TEXT("fixture"), false);
		if (not TestNotNull(TEXT("production row is present"), Row))
		{
			return false;
		}
		Reordered->AddRow(Keys[Index], *Row);
	}
	Catalog.Load(Reordered.Get(), false);
	TestEqual(TEXT("row insertion order is immaterial"), Catalog.GetDigest(), OriginalDigest);

	const FName FanKey(TEXT("4_12"));
	const FPDMergeRow* FanRow = Reordered->FindRow<FPDMergeRow>(FanKey, TEXT("fixture"), false);
	if (not TestNotNull(TEXT("Fan row is present"), FanRow))
	{
		return false;
	}
	FPDMergeRow Fan = *FanRow;
	uint32 DelayBits = 0;
	FMemory::Memcpy(&DelayBits, &Fan.DelaySeconds, sizeof(DelayBits));
	++DelayBits;
	FMemory::Memcpy(&Fan.DelaySeconds, &DelayBits, sizeof(DelayBits));
	Reordered->AddRow(FanKey, Fan);
	TestEqual(TEXT("already loaded digest is cached"), Catalog.GetDigest(), OriginalDigest);
	Catalog.Load(Reordered.Get(), false);
	TestNotEqual(TEXT("even a one-step float change changes the digest"), Catalog.GetDigest(), OriginalDigest);

	const FName RamKey(TEXT("12"));
	const FPDMergeRow* HostRow = Reordered->FindRow<FPDMergeRow>(RamKey, TEXT("fixture"), false);
	if (not TestNotNull(TEXT("Ram row is present"), HostRow))
	{
		return false;
	}
	FPDMergeRow Host = *HostRow;
	Host.Tier = 2;
	Host.Seats = 34;
	Reordered->AddRow(RamKey, Host);
	Catalog.Load(Reordered.Get(), false);
	const uint32 FirstAdjacentDigest = Catalog.GetDigest();
	Host.Tier = 23;
	Host.Seats = 4;
	Reordered->AddRow(RamKey, Host);
	Catalog.Load(Reordered.Get(), false);
	TestNotEqual(TEXT("adjacent integer values are framed separately"), Catalog.GetDigest(), FirstAdjacentDigest);

	Catalog.Load(nullptr, false);
	FPDMergeSettings Empty;
	TestEqual(TEXT("missing table clears the digest to its fallback"), Catalog.GetDigest(), uint32{0});
	TestFalse(TEXT("missing table clears the resolved pair"), Catalog.Get(Ram, Empty));
	TestFalse(TEXT("a failed load is not cacheable"), Catalog.IsLoaded());
	Catalog.Load(Original.Get(), false);
	TestTrue(TEXT("a later valid load recovers the digest and both hosts"), Catalog.IsLoaded()
		&& Catalog.GetDigest() == OriginalDigest && Catalog.Get(Ram, Empty) && Catalog.Get(QuillWalker, Empty));
	return true;
}


#if WITH_EDITOR
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeCoreCsvRoundTrip, "RTS.PDMerge.Core.CatalogCsvRoundTrip", PDMergeCoreTests::Flags)
bool FPDMergeCoreCsvRoundTrip::RunTest(const FString& Parameters)
{
	using namespace PDMergeCoreTests;
	const TStrongObjectPtr<UDataTable> Original = LoadFixture(*this);
	if (not Original.IsValid())
	{
		return false;
	}
	TStrongObjectPtr<UDataTable> Copy(NewObject<UDataTable>());
	Copy->RowStruct = FPDMergeRow::StaticStruct();
	const TArray<FString> Problems = Copy->CreateTableFromCSVString(Original->GetTableAsCSV());
	for (const FString& Problem : Problems)
	{
		AddError(Problem);
	}
	TestEqual(TEXT("same row count after Unreal CSV export and import"), Copy->GetRowNames().Num(), Original->GetRowNames().Num());
	for (const FName Key : Original->GetRowNames())
	{
		const FPDMergeRow* Before = Original->FindRow<FPDMergeRow>(Key, TEXT("fixture"), false);
		const FPDMergeRow* After = Copy->FindRow<FPDMergeRow>(Key, TEXT("round trip"), false);
		TestTrue(FString::Printf(TEXT("all typed fields round trip for %s"), *Key.ToString()),
			Before && After && FPDMergeRow::StaticStruct()->CompareScriptStruct(Before, After, PPF_None));
	}
	return Problems.IsEmpty();
}
#endif

#endif

