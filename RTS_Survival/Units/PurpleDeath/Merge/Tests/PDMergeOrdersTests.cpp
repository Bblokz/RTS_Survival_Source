#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommand.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeRules.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Orders/PDMergeApproach.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Orders/PDMergeOrder.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/UI/PDMergePanel.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawlerSquad.h"
#include "RTS_Survival/Units/Squads/Reinforcement/SquadReinforcementComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "UObject/StrongObjectPtr.h"

#include "RTS_Survival/Units/PurpleDeath/Merge/Tests/PDMergeOrdersTestAccess.h"

namespace
{
	constexpr uint64 OrdersFixtureSerial = 23;
	constexpr uint64 OrdersSecondSerial = 24;
	constexpr uint8 OrdersFixtureOwner = 1;
	constexpr double OrdersFixtureDue = 1.75;

	FPDMergeSettings Settings()
	{
		FPDMergeSettings Result;
		Result.Shape = EPDGiftShape::Fan;
		Result.Capacity = 4;
		Result.Weight = 1;
		Result.MaxSources = 2;
		Result.TrialFraction = 0.5f;
		Result.StepSeconds = 0.25f;
		Result.SettleSeconds = 0.25f;
		Result.FeedSeconds = 0.5f;
		Result.GrowthFeedSeconds = 0.25f;
		Result.RipenSecondsPerPoint = 0.5f;
		return Result;
	}

	PDMerge::Core::EContact FeedUntilDue(PDMerge::Core::FIntake& Intake, const FObjectKey Member,
		const FPDMergeSettings& Rules, const double TimeOffset = 0.0)
	{
		PDMerge::Core::EContact Result = PDMerge::Core::EContact::Waiting;
		for (double Now = 1.0; Now <= OrdersFixtureDue; Now += Rules.StepSeconds)
		{
			Result = Intake.Contact(Member, true, true, false, Now + TimeOffset, Rules);
		}
		return Result;
	}

	AActor* AddBox(UWorld& World, const FVector& Position, const FVector& Extent)
	{
		AActor* Actor = World.SpawnActor<AActor>();
		if (not IsValid(Actor))
		{
			return nullptr;
		}
		UBoxComponent* Box = NewObject<UBoxComponent>(Actor);
		Actor->SetRootComponent(Box);
		Actor->AddInstanceComponent(Box);
		Box->SetBoxExtent(Extent);
		Box->SetCollisionProfileName(TEXT("BlockAll"));
		Box->RegisterComponent();
		Actor->SetActorLocation(Position);
		return Actor;
	}

	/** @brief Records real queue progression without a world or locomotion. */
	class FQueueFixture final : public ICommands
	{
	public:
		explicit FQueueFixture(AActor* OwnerActor = nullptr) : M_OwnerActor(OwnerActor)
		{
			M_Data->InitCommandData(this);
			M_Data->SetPlayerResourceManger(M_Resources.Get());
			M_Data->SetAbilities({FAbilityHelpers::CreateAbilityEntryFromId(EAbilityID::IdMove),
				FAbilityHelpers::CreateAbilityEntryFromId(EAbilityID::IdPDMerge)});
		}

		~FQueueFixture()
		{
			FPDMergeOrdersTestAccess::Clear(*M_Data);
		}

		virtual FVector GetOwnerLocation() const override { return FVector::ZeroVector; }
		virtual AActor* GetOwnerActor() override { return M_OwnerActor.Get(); }
		virtual FString GetOwnerName() const override { return TEXT("PDMergeOrdersQueueFixture"); }
		virtual UCommandData* GetIsValidCommandData() override { return M_Data.Get(); }

		FVector LastGoal = FVector::ZeroVector;
		int32 NativeStops = 0;
		TFunction<void()> OnMoveTerminated;

	protected:
		virtual void ExecuteMoveCommand(const FVector Goal) override { LastGoal = Goal; }
		virtual void ExecuteStopCommand() override { ++NativeStops; }
		virtual void TerminateMoveCommand() override
		{
			if (OnMoveTerminated)
			{
				OnMoveTerminated();
			}
		}
		virtual void SetUnitToIdleSpecificLogic() override {}
		virtual void StopBehaviourTree() override {}
		virtual void StopMovement() override {}

	private:
		TWeakObjectPtr<AActor> M_OwnerActor;
		TStrongObjectPtr<UPlayerResourceManager> M_Resources{NewObject<UPlayerResourceManager>()};
		TStrongObjectPtr<UCommandData> M_Data{NewObject<UCommandData>()};
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeOrdersBlockedContact, "RTS.PDMerge.Orders.Approach.BlockedOrRaisedHull",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeOrdersBlockedContact::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("Preview world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	TestNotNull(TEXT("Floor"), AddBox(*World, FVector(0., 0., -10.), FVector(1000., 1000., 10.)));
	AActor* Host = AddBox(*World, FVector(260., 0., 75.), FVector(50., 50., 75.));
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ASquadUnit* Member = World->SpawnActor<ASquadUnit>(Spawn);
	if (not TestNotNull(TEXT("Host geometry"), Host) || not TestNotNull(TEXT("Donor capsule"), Member))
	{
		return false;
	}
	UCapsuleComponent* Capsule = Member->GetCapsuleComponent();
	Capsule->SetCollisionProfileName(TEXT("Pawn"));
	Member->SetActorLocation(FVector(0., 0., Capsule->GetScaledCapsuleHalfHeight()));
	Member->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	PDMergeApproach::FFootprint Footprint;
	if (not TestTrue(TEXT("A real hull footprint is found"), PDMergeApproach::GetFootprint(*Host, Footprint)))
	{
		return false;
	}
	const FVector Surface = Footprint.Surface(Member->GetActorLocation());
	constexpr float GapLimit = 200.f;
	TestTrue(TEXT("Grounded donor reaches the hull over clear ground"), PDMergeApproach::GetContact(*Member, *Host, Surface, GapLimit));
	ASquadUnit* Crossing = World->SpawnActor<ASquadUnit>(Spawn);
	if (not TestNotNull(TEXT("Waiting packmate"), Crossing))
	{
		return false;
	}
	UCapsuleComponent* CrossingBody = Crossing->GetCapsuleComponent();
	CrossingBody->SetCollisionProfileName(TEXT("Pawn"));
	CrossingBody->SetCollisionResponseToChannel(Capsule->GetCollisionObjectType(), ECR_Overlap);
	CrossingBody->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Crossing->SetActorLocation(FVector(80., 0., Capsule->GetScaledCapsuleHalfHeight()));
	const TArray<ASquadUnit*> Pack = {Member, Crossing};
	const TCHAR* Reason = TEXT("");
	TestFalse(TEXT("Reproduce visibility obstruction with a stationary donor and host"),
		PDMergeApproach::GetContact(*Member, *Host, Surface, GapLimit, {}, &Reason));
	TestEqual(TEXT("Only the visibility trace blocks"), FString(Reason), FString(TEXT("visibility obstruction")));
	TestTrue(TEXT("A crossing packmate cannot break the lunge"),
		PDMergeApproach::GetContact(*Member, *Host, Surface, GapLimit, Pack));
	AActor* Wall = AddBox(*World, FVector(140., 0., 75.), FVector(15., 200., 75.));
	if (not TestNotNull(TEXT("Obstruction"), Wall))
	{
		return false;
	}
	TestFalse(TEXT("The wall behind the packmate still blocks"), PDMergeApproach::GetContact(*Member, *Host, Surface, GapLimit, Pack));
	Wall->SetActorEnableCollision(false);
	Crossing->SetActorEnableCollision(false);
	Member->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	TestFalse(TEXT("A falling body cannot make contact"), PDMergeApproach::GetContact(*Member, *Host, Surface, GapLimit));
	Member->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	Host->AddActorWorldOffset(FVector(0., 0., 150.));
	if (TestTrue(TEXT("The raised hull still has a footprint"), PDMergeApproach::GetFootprint(*Host, Footprint)))
	{
		TestFalse(TEXT("A short diagonal gap does not reach an airborne hull"),
			PDMergeApproach::GetContact(*Member, *Host, Footprint.Surface(Member->GetActorLocation()), 300.f));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeOrdersWalkerGround, "RTS.PDMerge.Orders.Approach.WalkerGroundFootprint",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeOrdersWalkerGround::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("Preview world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr,
		TEXT("/Game/RTS_Survival/Units/PurpleDeath/QuillWalker/SK_PD_QuillWalker.SK_PD_QuillWalker"));
	AActor* Host = World->SpawnActor<AActor>();
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ASquadUnit* Member = World->SpawnActor<ASquadUnit>(Spawn);
	if (not TestNotNull(TEXT("Walker chassis"), Mesh) || not TestNotNull(TEXT("Walker"), Host)
		|| not TestNotNull(TEXT("Donor"), Member)
		|| not TestNotNull(TEXT("Ground"), AddBox(*World, FVector(0., 0., -10.), FVector(1500., 1500., 10.))))
	{
		return false;
	}
	USkeletalMeshComponent* Hull = NewObject<USkeletalMeshComponent>(Host, TEXT("HitBody"));
	Host->SetRootComponent(Hull);
	Host->AddInstanceComponent(Hull);
	Hull->SetSkeletalMeshAsset(Mesh);
	Hull->SetCollisionProfileName(TEXT("BlockAll"));
	Hull->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Hull->RegisterComponent();
	Host->SetActorRotation(FRotator(0., 37., 0.));
	PDMergeApproach::FFootprint Footprint;
	if (not TestTrue(TEXT("Walker HitBody footprint"), PDMergeApproach::GetFootprint(*Host, Footprint)))
	{
		return false;
	}
	UCapsuleComponent* Capsule = Member->GetCapsuleComponent();
	Capsule->SetCollisionProfileName(TEXT("Pawn"));
	const double Height = Capsule->GetScaledCapsuleHalfHeight();
	const double Radius = Capsule->GetScaledCapsuleRadius();
	const FBox OldBox = RTSVehicleFootprint::GetChassisCollisionBox(Hull, Hull->GetComponentTransform());
	TestTrue(TEXT("The old centre seed misses ground with the donor projection extent"),
		OldBox.GetCenter().Z > Height + Member->GetCharacterMovement()->MaxStepHeight);
	const FVector Lane = -Host->GetActorForwardVector();
	constexpr float GapLimit = 200.f;
	const FVector Goal = Footprint.Goal(Lane, Radius + GapLimit * 0.5);
	TestTrue(TEXT("Front goal on the movement plane"), FMath::IsNearlyZero(Goal.Z));
	TestTrue(TEXT("Rear goal clears the rotated collision footprint by the requested standoff"),
		FMath::IsNearlyEqual((Goal - Footprint.Centre).Dot(Lane), Footprint.Size.HalfLength + Radius + 100., 0.01));
	for (int32 Angle = 0; Angle < 360; ++Angle)
	{
		const FVector Direction = Lane.RotateAngleAxis(Angle, FVector::UpVector);
		const FVector AimPoint = Footprint.Goal(Direction, Radius + GapLimit * 0.5);
		const double Clearance = FVector::Dist2D(AimPoint, Footprint.Surface(AimPoint)) - Radius;
		TestTrue(TEXT("Even a corner goal has half the reach left"), FMath::IsNearlyEqual(Clearance, 100., 0.01));
	}
	const FVector Waiting = PDMergeApproach::WaitingPoint(Footprint.Centre, Lane,
		Footprint.Size.GetCornerRadius() + GapLimit, 3.0 * Radius, 0);
	TestTrue(TEXT("Waiting pack is on that same plane"), FMath::IsNearlyZero(Waiting.Z));
	const FVector Edge = Footprint.Surface(Goal);
	Member->SetActorLocation(Edge + Lane * (Radius + GapLimit - 1.) + FVector::UpVector * Height);
	Member->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	TestTrue(TEXT("Only the horizontal gap counts on clear shared ground"),
		PDMergeApproach::GetContact(*Member, *Host, Footprint.Surface(Member->GetActorLocation()), GapLimit));
	Member->AddActorWorldOffset(Lane * 2.);
	PDMergeApproach::FProgress ContactProgress;
	const auto HasReach = [&]()
	{
		return PDMergeApproach::GetContact(*Member, *Host, Footprint.Surface(Member->GetActorLocation()),
			ContactProgress.ReachLimit(GapLimit, Radius));
	};
	TestFalse(TEXT("One centimetre past entry is outside"), HasReach());
	ContactProgress.IsExpired(1., GapLimit, true, 15.f);
	TestTrue(TEXT("One centimetre past entry retains an existing contact"), HasReach());
	Member->AddActorWorldOffset(Lane * Radius);
	TestFalse(TEXT("Beyond the exit radius requires another approach"), HasReach());
	TestFalse(TEXT("Shove starts a new return path"), ContactProgress.IsExpired(2., 500.f, false, 15.f));
	TestFalse(TEXT("Return progress counts from the shove"), ContactProgress.IsExpired(16., 400.f, false, 15.f));
	TestTrue(TEXT("A still blocked path times out"), ContactProgress.IsExpired(31., 400.f, false, 15.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeOrdersApproachDeadline, "RTS.PDMerge.Orders.Approach.FrontOnlyTimeout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeOrdersApproachDeadline::RunTest(const FString&)
{
	PDMergeApproach::FProgress Approach;
	constexpr float Timeout = 2.f;
	TestFalse(TEXT("The first out-of-reach step begins the deadline"), Approach.IsExpired(20., 400.f, false, Timeout));
	TestFalse(TEXT("Real progress renews the deadline"), Approach.IsExpired(21.5, 100.f, false, Timeout));
	TestFalse(TEXT("Moving away does not count as progress"), Approach.IsExpired(22., 150.f, false, Timeout));
	TestTrue(TEXT("An obstructed front cannot refresh forever"), Approach.IsExpired(23.5, 150.f, false, Timeout));
	Approach.Reset();
	TestFalse(TEXT("Time behind another pack is free"), Approach.IsExpired(200., 150.f, false, Timeout));
	TestFalse(TEXT("Being in range does not consume path time"), Approach.IsExpired(203., 0.f, true, Timeout));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeOrdersHandoff, "RTS.PDMerge.Orders.Approach.HandoffAtVariableFrameRates",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeOrdersHandoff::RunTest(const FString&)
{
	using namespace PDMerge::Core;
	const TStrongObjectPtr<UObject> Source(NewObject<UDataTable>());
	const TStrongObjectPtr<UObject> FirstBody(NewObject<UDataTable>());
	const TStrongObjectPtr<UObject> SecondBody(NewObject<UDataTable>());
	const FObjectKey SourceKey(Source.Get());
	const FObjectKey First(FirstBody.Get());
	const FObjectKey Second(SecondBody.Get());
	FPDMergeSettings Rules = Settings();
	Rules.StepSeconds = 0.1f;
	Rules.SettleSeconds = 0.3f;
	Rules.FeedSeconds = 1.2f;
	Rules.RepathSeconds = 0.6f;
	Rules.TimeoutSeconds = 15.f;
	constexpr double Radius = 42.;
	constexpr double Spacing = 3. * Radius;
	const FVector Lane = FVector::ForwardVector;
	for (int32 Index = 2; Index < 6; ++Index)
	{
		const FVector Before = PDMergeApproach::WaitingPoint(FVector::ZeroVector, Lane, 480., Spacing,
			PDMergeApproach::WaitingSlot(Index, 1));
		const FVector After = PDMergeApproach::WaitingPoint(FVector::ZeroVector, Lane, 480., Spacing,
			PDMergeApproach::WaitingSlot(Index, 2));
		TestEqual(TEXT("No waiter crosses the centre when the next member closes"), After.Y, Before.Y);
		TestTrue(TEXT("Waiters advance a whole row along the same side"), FMath::IsNearlyEqual(Before.X - After.X, Spacing));
	}

	for (int32 Mode = 0; Mode < 3; ++Mode)
	{
		FIntake Intake;
		TestTrue(TEXT("Reserve both originals"), Intake.Reserve({SourceKey, OrdersFixtureSerial, OrdersFixtureOwner,
			{First, Second}}, Rules));
		PDMergeApproach::FProgress Approach;
		double Elapsed = 0.;
		double NextCheck = Rules.StepSeconds;
		double NextMove = 0.;
		double Handoff = 0.;
		double Retry = 0.;
		int32 Frame = 0;
		while (Elapsed < 8. && Intake.HasIntake())
		{
			const bool bShortFrame = Mode == 1 || (Mode == 2 && Frame % 2 == 0);
			Elapsed += bShortFrame ? 1. / 900. : 1. / 30.;
			++Frame;
			if (Elapsed < NextCheck)
			{
				continue;
			}
			NextCheck += Rules.StepSeconds;
			const FObjectKey Current = Intake.FrontMember(SourceKey, OrdersFixtureSerial);
			const bool bFirst = Current == First;
			// The second path was accepted but makes no progress. Only trying a new flank frees it.
			const bool bReached = bFirst || Retry > 0.;
			const float Gap = bReached ? 142.f : 420.f;
			if (Approach.IsExpired(Elapsed, Gap, bReached, Rules.TimeoutSeconds))
			{
				AddError(TEXT("A promoted giver inherited a stale deadline"));
				return false;
			}
			if (not bReached && Elapsed >= NextMove)
			{
				NextMove = Elapsed + Rules.RepathSeconds;
				if (Approach.IsStalledAtRepath(FVector(610., 126., 0.), Radius))
				{
					Retry = Elapsed;
				}
			}
			if (Intake.Contact(Current, bReached, bReached, false, Elapsed, Rules) != EContact::Due)
			{
				continue;
			}
			TestTrue(TEXT("Debit just the current member"), Intake.Commit(SourceKey, OrdersFixtureSerial, Current, true, Elapsed, Rules));
			if (bFirst)
			{
				Handoff = Elapsed;
				TestTrue(TEXT("Payment promotes the second original"), Intake.FrontMember(SourceKey, OrdersFixtureSerial) == Second);
				Approach.Reset();
			}
		}
		TestTrue(TEXT("Retry waits for the scheduled repath and occurs before the deadline"),
			Handoff > 0. && Retry - Handoff >= Rules.RepathSeconds && Retry - Handoff < 2. * Rules.RepathSeconds);
		TestEqual(TEXT("Two contacts complete at every simulation rate"), Intake.Read(Elapsed, Rules).Paid, 2);
		TestFalse(TEXT("No claim after the last original"), Intake.HasIntake());

		Approach.Reset();
		Elapsed = 0.;
		NextMove = 0.;
		while (Elapsed < 16.)
		{
			const bool bShortFrame = Mode == 1 || (Mode == 2 && Frame % 2 == 0);
			Elapsed += bShortFrame ? 1. / 900. : 1. / 30.;
			++Frame;
			if (Elapsed >= NextMove)
			{
				NextMove = Elapsed + Rules.RepathSeconds;
				Approach.IsStalledAtRepath(FVector::ZeroVector, Radius);
			}
			if (Approach.IsExpired(Elapsed, 420.f, false, Rules.TimeoutSeconds))
			{
				break;
			}
		}
		TestTrue(TEXT("Flank retries do not renew a blocked front"), Elapsed >= 15. && Elapsed < 15.1);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeOrdersConsentPrefix, "RTS.PDMerge.Orders.Approach.ConsentPrefixSurvivesReorder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeOrdersConsentPrefix::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("Preview world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ASquadUnit* First = World->SpawnActor<ASquadUnit>(Spawn);
	ASquadUnit* Second = World->SpawnActor<ASquadUnit>(Spawn);
	ASquadUnit* Newcomer = World->SpawnActor<ASquadUnit>(Spawn);
	if (not TestNotNull(TEXT("First body"), First) || not TestNotNull(TEXT("Second body"), Second)
		|| not TestNotNull(TEXT("New arrival"), Newcomer))
	{
		return false;
	}
	const FPDMergeOffer Original{{First, Second, Newcomer}, 2};
	const FPDMergeOffer Reordered{{Newcomer, Second, First}, 3};
	const FPDMergeOffer Kept = PDMergeOrders::RestrictOffer(Original, Reordered);
	TestEqual(TEXT("The preview ceiling stays fixed"), Kept.Limit, 2);
	TestTrue(TEXT("The original order wins"), Kept.Members == TArray<TWeakObjectPtr<ASquadUnit>>({First, Second}));
	const FPDMergeOffer AfterLoss{{Newcomer, Second}, 2};
	const FPDMergeOffer Reduced = PDMergeOrders::RestrictOffer(Original, AfterLoss);
	TestEqual(TEXT("The missing body reduces the offer"), Reduced.Limit, 1);
	TestTrue(TEXT("A body beyond the consented prefix never substitutes"), Reduced.Members.Num() == 1
		&& Reduced.Members[0].Get() == Second);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeOrdersCommitRejectsStale, "RTS.PDMerge.Orders.Commit.RejectsStaleAndUnremovable",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeOrdersCommitRejectsStale::RunTest(const FString&)
{
	using namespace PDMerge::Core;
	const TStrongObjectPtr<UObject> Source(NewObject<UDataTable>());
	const TStrongObjectPtr<UObject> Body(NewObject<UDataTable>());
	const FObjectKey SourceKey(Source.Get());
	const FObjectKey BodyKey(Body.Get());
	const FPDMergeSettings Rules = Settings();
	FIntake Intake;
	TestTrue(TEXT("Reserve the original donor"), Intake.Reserve({SourceKey, OrdersFixtureSerial, OrdersFixtureOwner, {BodyKey}}, Rules));
	TestEqual(TEXT("Contact reaches the final tick"), FeedUntilDue(Intake, BodyKey, Rules), EContact::Due);
	TestFalse(TEXT("A failed removal preflight prevents payment"), Intake.Commit(SourceKey, OrdersFixtureSerial, BodyKey, false, OrdersFixtureDue, Rules));
	TestFalse(TEXT("Old execution cannot commit the same body"), Intake.Commit(SourceKey, OrdersSecondSerial, BodyKey, true, OrdersFixtureDue, Rules));
	TestEqual(TEXT("Both failures leave the ledger empty"), Intake.Read(OrdersFixtureDue, Rules).Paid, 0);
	TestTrue(TEXT("Valid removal pays exactly once"), Intake.Commit(SourceKey, OrdersFixtureSerial, BodyKey, true, OrdersFixtureDue, Rules));
	TestFalse(TEXT("Reentry cannot pay again"), Intake.Commit(SourceKey, OrdersFixtureSerial, BodyKey, true, OrdersFixtureDue, Rules));
	TestEqual(TEXT("One body produced one point"), Intake.Read(OrdersFixtureDue, Rules).Paid, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeOrdersStopOrSupersede, "RTS.PDMerge.Orders.Commit.StopVersusSupersede",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeOrdersStopOrSupersede::RunTest(const FString&)
{
	using namespace PDMerge::Core;
	const TStrongObjectPtr<UObject> Source(NewObject<UDataTable>());
	const TStrongObjectPtr<UObject> WaitingSource(NewObject<UDataTable>());
	const TStrongObjectPtr<UObject> Body(NewObject<UDataTable>());
	const TStrongObjectPtr<UObject> WaitingBody(NewObject<UDataTable>());
	const FObjectKey SourceKey(Source.Get());
	const FObjectKey WaitingKey(WaitingSource.Get());
	const FObjectKey BodyKey(Body.Get());
	const FObjectKey WaitingBodyKey(WaitingBody.Get());
	const FPDMergeSettings Rules = Settings();
	FIntake Intake;
	TestTrue(TEXT("First lease"), Intake.Reserve({SourceKey, OrdersFixtureSerial, OrdersFixtureOwner, {BodyKey}}, Rules));
	TestTrue(TEXT("Waiting lease"), Intake.Reserve({WaitingKey, OrdersSecondSerial, OrdersFixtureOwner, {WaitingBodyKey}}, Rules));
	TestTrue(TEXT("A waiting source has no front member"), Intake.FrontMember(WaitingKey, OrdersSecondSerial) == FObjectKey());
	TestEqual(TEXT("The first donor is due"), FeedUntilDue(Intake, BodyKey, Rules), EContact::Due);
	TestTrue(TEXT("Superseding the giver releases its own order"), Intake.Release(SourceKey, OrdersFixtureSerial));
	TestTrue(TEXT("The waiting donor is still next"), Intake.FrontMember(WaitingKey, OrdersSecondSerial) == WaitingBodyKey);
	TestFalse(TEXT("The superseded contact cannot pay"), Intake.Commit(SourceKey, OrdersFixtureSerial, BodyKey, true, OrdersFixtureDue, Rules));
	TestTrue(TEXT("Host Stop cancels the rest of the line"), Intake.Stop());
	TestFalse(TEXT("The other source now has no lease"), Intake.HasLease(WaitingKey, OrdersSecondSerial));
	TestTrue(TEXT("The giver can reserve again"), Intake.Reserve({SourceKey, OrdersSecondSerial, OrdersFixtureOwner, {BodyKey}}, Rules));
	TestEqual(TEXT("An unreached donor is still approaching"), Intake.Contact(BodyKey, false, true, false, 3., Rules),
		EContact::Waiting);
	TestFalse(TEXT("An old execution cannot release the replacement lease"), Intake.Release(SourceKey, OrdersFixtureSerial));
	TestTrue(TEXT("Cancellation can release the replacement during approach"), Intake.Release(SourceKey, OrdersSecondSerial));
	TestEqual(TEXT("Approach cancellation leaves the ledger empty"), Intake.Read(3., Rules).Paid, 0);

	FQueueFixture Queue;
	const FVector OldGoal(100., 0., 0.);
	const FVector NewGoal(200., 0., 0.);
	const FVector ShiftGoal(300., 0., 0.);
	Queue.MoveToLocation(OldGoal, false, FRotator::ZeroRotator);
	const uint64 OldSerial = Queue.GetIsValidCommandData()->GetCurrentCommandExecutionSerial();
	Queue.MoveToLocation(NewGoal, true, FRotator::ZeroRotator);
	Queue.MoveToLocation(ShiftGoal, false, FRotator::ZeroRotator);
	TestFalse(TEXT("A stale completion cannot advance even an order of the same kind"),
		Queue.TryDoneExecutingCommand(EAbilityID::IdMove, OldSerial));
	TestEqual(TEXT("The replacement remains active"), Queue.LastGoal, NewGoal);
	const uint64 NewSerial = Queue.GetIsValidCommandData()->GetCurrentCommandExecutionSerial();
	TestTrue(TEXT("The matching completion advances the queue"), Queue.TryDoneExecutingCommand(EAbilityID::IdMove, NewSerial));
	TestEqual(TEXT("The Shift order follows"), Queue.LastGoal, ShiftGoal);
	const uint64 ShiftSerial = Queue.GetIsValidCommandData()->GetCurrentCommandExecutionSerial();
	Queue.StopCommand();
	TestFalse(TEXT("Stop invalidates the active serial"), Queue.TryDoneExecutingCommand(EAbilityID::IdMove, ShiftSerial));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeOrdersGrowthCancelled, "RTS.PDMerge.Orders.Growth.CancelledLungeDoesNotRipen",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeOrdersGrowthCancelled::RunTest(const FString&)
{
	using namespace PDMerge::Core;
	const TStrongObjectPtr<UObject> Source(NewObject<UDataTable>());
	const TStrongObjectPtr<UObject> Body(NewObject<UDataTable>());
	const FObjectKey SourceKey(Source.Get());
	const FObjectKey BodyKey(Body.Get());
	const FPDMergeSettings Rules = Settings();
	FIntake Intake;
	TestTrue(TEXT("Reserve"), Intake.Reserve({SourceKey, OrdersFixtureSerial, OrdersFixtureOwner, {BodyKey}}, Rules));
	Intake.Contact(BodyKey, true, true, false, 1., Rules);
	TestEqual(TEXT("The lunge starts"), Intake.Contact(BodyKey, true, true, false, 1.25, Rules), EContact::Feeding);
	TestEqual(TEXT("Leaving clear reach interrupts this attempt"), Intake.Contact(BodyKey, false, true, false, 1.5, Rules), EContact::Waiting);
	TestTrue(TEXT("Lease remains until explicit stop"), Intake.HasLease(SourceKey, OrdersFixtureSerial));
	Intake.Stop();
	TestFalse(TEXT("The cancelled body is never consumed"), Intake.Commit(SourceKey, OrdersFixtureSerial, BodyKey, true, OrdersFixtureDue, Rules));
	TestEqual(TEXT("No later maturation"), Intake.Read(50., Rules).Ripe, 0.f);
	FPDGiftCast Gift;
	Gift.Shape = Rules.Shape;
	TestFalse(TEXT("No gift from cancelled growth"), Intake.TrySpend(Gift, 50., Rules));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeResumeContact, "RTS.PDMerge.Orders.Approach.SingleLostStep",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeResumeContact::RunTest(const FString&)
{
	using namespace PDMerge::Core;
	const TStrongObjectPtr<UObject> First(NewObject<UDataTable>());
	const TStrongObjectPtr<UObject> Second(NewObject<UDataTable>());
	const TStrongObjectPtr<UObject> FirstBody(NewObject<UDataTable>());
	const TStrongObjectPtr<UObject> SecondBody(NewObject<UDataTable>());
	const FObjectKey SourceKey(First.Get()), NextKey(Second.Get()), MemberKey(FirstBody.Get()), NextMember(SecondBody.Get());
	const FPDMergeSettings Rules = Settings();
	FIntake Intake;
	TestTrue(TEXT("First lease"), Intake.Reserve({SourceKey, OrdersFixtureSerial, OrdersFixtureOwner, {MemberKey}}, Rules));
	TestTrue(TEXT("Waiting lease"), Intake.Reserve({NextKey, OrdersSecondSerial, OrdersFixtureOwner, {NextMember}}, Rules));
	Intake.Contact(MemberKey, true, true, false, 1., Rules);
	TestEqual(TEXT("Feeding"), Intake.Contact(MemberKey, true, true, false, 1.25, Rules), EContact::Feeding);
	TestEqual(TEXT("Lose one sample"), Intake.Contact(MemberKey, false, false, false, 1.5, Rules), EContact::Waiting);
	TestTrue(TEXT("No active watch"), Intake.InReachMember() == FObjectKey());
	TestEqual(TEXT("Old lunge cleared"), Intake.Read(1.5, Rules).FeedEndSeconds, 0.);
	TestTrue(TEXT("Same donor"), Intake.FrontMember(SourceKey, OrdersFixtureSerial) == MemberKey);
	TestTrue(TEXT("Other pack still reserved"), Intake.HasLease(NextKey, OrdersSecondSerial));
	TestEqual(TEXT("Fresh settle"), Intake.Contact(MemberKey, true, true, false, 1.75, Rules), EContact::Waiting);
	TestFalse(TEXT("Old due time cannot pay"), Intake.Commit(SourceKey, OrdersFixtureSerial, MemberKey, true, 1.75, Rules));
	TestEqual(TEXT("Feed restarts"), Intake.Contact(MemberKey, true, true, false, 2., Rules), EContact::Feeding);
	Intake.Contact(MemberKey, true, true, false, 2.25, Rules);
	TestEqual(TEXT("Full new interval"), Intake.Contact(MemberKey, true, true, false, 2.5, Rules), EContact::Due);
	TestTrue(TEXT("The same member pays once"), Intake.Commit(SourceKey, OrdersFixtureSerial, MemberKey, true, 2.5, Rules));
	TestTrue(TEXT("Waiting pack promoted"), Intake.FrontMember(NextKey, OrdersSecondSerial) == NextMember);
	TestEqual(TEXT("One payment"), Intake.Read(2.5, Rules).Paid, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeOrdersCardSlot, "RTS.PDMerge.Orders.Commit.GiftSlotAndSuppression",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeOrdersCardSlot::RunTest(const FString&)
{
	FQueueFixture Queue;
	UCommandData* Data = Queue.GetIsValidCommandData();
	Data->SetAbilities({FAbilityHelpers::CreateAbilityEntryFromId(EAbilityID::IdStop)});
	TestFalse(TEXT("A full card refuses a gift"), PDMergeOrders::HasGiftSlot(*Data));
	Data->EnsureAbilitySlot(1);
	TestTrue(TEXT("A free generic slot admits"), PDMergeOrders::HasGiftSlot(*Data));
	TestTrue(TEXT("The slot is then occupied by a normal grant"), Data->AddAbility(EAbilityID::IdAttack, 1));
	const TStrongObjectPtr<UObject> Suppressor(NewObject<UDataTable>());
	const EAbilityID Hidden[] = { EAbilityID::IdAttack };
	FAbilitySuppressionHandle Hold = Data->BeginAbilitySuppression(Suppressor.Get(), Hidden);
	TestFalse(TEXT("A suppressed entry still occupies its slot"), PDMergeOrders::HasGiftSlot(*Data));
	Data->EndAbilitySuppression(Hold);
	TestTrue(TEXT("Remove the normal grant"), Data->RemoveAbility(EAbilityID::IdAttack));
	FUnitAbilityEntry Gift = FAbilityHelpers::CreateAbilityEntryFromId(EAbilityID::IdPDGift);
	Gift.CustomType = PDMerge::Crawler;
	TestTrue(TEXT("Place the Sting subtype in the slot"), Data->AddAbility(Gift, INDEX_NONE));
	TestTrue(TEXT("A gift already occupying its slot keeps the slot"), PDMergeOrders::HasGiftSlot(*Data));
	TestTrue(TEXT("Remove Sting"), Data->RemoveAbility(EAbilityID::IdPDGift, PDMerge::Crawler));
	if (TestTrue(TEXT("The final slot belongs to CrewRepair"), Data->ReserveCrewRepairAbilitySlot()))
	{
		TArray<FUnitAbilityEntry> FullCard = Data->GetAbilities();
		for (int32 Index = 0; Index < FullCard.Num() - 1; ++Index)
		{
			FullCard[Index].AbilityId = EAbilityID::IdStop;
		}
		Data->SetAbilities(FullCard);
		TestFalse(TEXT("The empty CrewRepair reservation cannot fit a gift"), PDMergeOrders::HasGiftSlot(*Data));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeUICardSlotTest, "RTS.PDMerge.UI.FullSuppressedAndRepairSlots",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeUICardSlotTest::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("Fixture world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	APDCrawlerSquad* const Actor = World->SpawnActor<APDCrawlerSquad>();
	if (not TestNotNull(TEXT("Card owner"), Actor))
	{
		return false;
	}
	// Preview worlds skip the controller's PostInitializeComponents command setup.
	const TStrongObjectPtr<UPlayerResourceManager> Resources(NewObject<UPlayerResourceManager>());
	FPDMergeOrdersTestAccess::SeedPack(*Actor, *Resources, {});
	ICommands& Commands = *Actor;
	UCommandData* const Data = Commands.GetIsValidCommandData();
	if (not TestNotNull(TEXT("Runtime card"), Data))
	{
		return false;
	}
	const int32 Slots = DeveloperSettings::GamePlay::ActionUI::MaxAbilitiesForActionUI;
	TArray<FUnitAbilityEntry> Entries;
	Entries.SetNum(Slots);
	for (int32 Index = 0; Index < Slots - 1; ++Index)
	{
		Entries[Index].AbilityId = EAbilityID::IdMove;
	}
	Entries[0] = FAbilityHelpers::CreateAbilityEntryFromId(EAbilityID::IdStop);
	Data->SetAbilities(Entries);
	TestTrue(TEXT("An open generic slot fits the future gift"), PDMerge::CanFitGift(*Actor));
	TestTrue(TEXT("Reserve the final repair slot"), Data->ReserveCrewRepairAbilitySlot());
	TestFalse(TEXT("An empty reserved repair slot cannot fit the gift"), PDMerge::CanFitGift(*Actor));
	const EAbilityID Suppress[]{EAbilityID::IdStop};
	FAbilitySuppressionHandle Handle = Data->BeginAbilitySuppression(Actor, Suppress);
	TestFalse(TEXT("Suppression hides Stop"), PDMergeUI::HasCard(*Actor, EAbilityID::IdStop, 0));
	TestFalse(TEXT("A visually empty suppressed slot still cannot fit the gift"), PDMerge::CanFitGift(*Actor));
	Data->EndAbilitySuppression(Handle);
	TestTrue(TEXT("Stop survives release"), PDMergeUI::HasCard(*Actor, EAbilityID::IdStop, 0));
	Entries[1].AbilityId = EAbilityID::IdPDGift;
	Entries[1].CustomType = PDMergeUI::GiftSubtype;
	Data->SetAbilities(Entries);
	TestTrue(TEXT("Previously granted subtype fits its own slot"), PDMerge::CanFitGift(*Actor));
	TestFalse(TEXT("A different subtype never matches the card"), PDMergeUI::HasCard(*Actor, EAbilityID::IdPDGift, 0));
	TestTrue(TEXT("Crawler subtype matches the effective card"),
		PDMergeUI::HasCard(*Actor, EAbilityID::IdPDGift, PDMergeUI::GiftSubtype));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeOrdersGiftPoint, "RTS.PDMerge.Orders.Router.GiftCommandPoint",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeOrdersGiftPoint::RunTest(const FString&)
{
	FRTSPlayerCommand Command;
	Command.Type = ERTSPlayerCommandType::UnitOrder;
	Command.UnitOrderKind = ERTSUnitOrderKind::PDGift;
	Command.AbilityId = EAbilityID::IdPDGift;
	Command.CustomType = PDMerge::Crawler;
	Command.Location = FVector(130., 240., 45.);
	Command.Units.AddDefaulted();
	FVector Point = FVector::ZeroVector;
	TestTrue(TEXT("A Gift carries its point on the command"), PDMergeOrders::ReadGiftPoint(Command, Point));
	TestEqual(TEXT("The zero unit location does not shadow it"), Point, Command.Location);
	Command.CustomType = PDMerge::Crawler + 1;
	TestFalse(TEXT("Unknown subtype is rejected"), PDMergeOrders::ReadGiftPoint(Command, Point));
	Command.CustomType = PDMerge::Crawler;
	Command.SetFlag(RTSPlayerCommandFlags::ResetQueue, true);
	TestFalse(TEXT("Gift cannot replace the host's queue"), PDMergeOrders::ReadGiftPoint(Command, Point));
	Command.SetFlag(RTSPlayerCommandFlags::ResetQueue, false);
	Command.MergeOffer = MakeShared<FPDMergeOffer>();
	TestFalse(TEXT("Gift cannot carry a consent offer"), PDMergeOrders::ReadGiftPoint(Command, Point));
	Command.MergeOffer.Reset();

	UWorld* World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("Preview world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	AActor* Target = World->SpawnActor<AActor>();
	if (not TestNotNull(TEXT("Unexpected target"), Target))
	{
		return false;
	}
	Command.Target.Actor = Target;
	TestFalse(TEXT("Gift cannot carry a target actor"), PDMergeOrders::ReadGiftPoint(Command, Point));
	Target->Destroy();
	TestFalse(TEXT("A destroyed target field is still unexpected"), PDMergeOrders::ReadGiftPoint(Command, Point));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeOrdersQueueProjection, "RTS.PDMerge.Orders.Queue.LiveProjectionAndReplacement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeOrdersQueueProjection::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("Preview world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	AActor* OwnerActor = World->SpawnActor<AActor>();
	AActor* Host = World->SpawnActor<AActor>();
	AActor* OtherHost = World->SpawnActor<AActor>();
	if (not TestNotNull(TEXT("Queue owner"), OwnerActor) || not TestNotNull(TEXT("Host"), Host)
		|| not TestNotNull(TEXT("Other host"), OtherHost))
	{
		return false;
	}
	FQueueFixture Unit(OwnerActor);
	UCommandData& Data = *Unit.GetIsValidCommandData();
	const TStrongObjectPtr<UObject> Hold(NewObject<UDataTable>());
	Data.BeginCommandExecutionHold(Hold.Get());
	const int32 Held = FPDMergeOrdersTestAccess::QueueMerge(Data, *Host);
	Unit.MoveToLocation(FVector(400., 0., 0.), false, FRotator::ZeroRotator);
	const int32 Tail = FPDMergeOrdersTestAccess::QueueMerge(Data, *OtherHost);
	TArray<FQueueCommand> Orders;
	Orders.AddDefaulted();
	Data.CopyPDMergeOrders(Orders);
	if (TestEqual(TEXT("The held front and the tail are copied"), Orders.Num(), 2))
	{
		TestEqual(TEXT("Held entry keeps its original ID"), Orders[0].CustomType, Held);
		TestTrue(TEXT("Held entry keeps the weak target"), Orders[0].TargetActor.Get() == Host);
		TestEqual(TEXT("Tail keeps execution order"), Orders[1].CustomType, Tail);
	}
	Unit.ClearQueuedCommandsAfterActive();
	TestFalse(TEXT("Clearing the Shift tail drops its payload"), PDMergeOrders::HasOffer(Data, Tail));
	Data.CopyPDMergeOrders(Orders);
	TestEqual(TEXT("Tail cancellation preserves the held entry"), Orders.Num(), 1);
	Unit.SetUnitToIdle();
	TestFalse(TEXT("Reset drops the held entry's payload"), PDMergeOrders::HasOffer(Data, Held));
	const int32 Replacement = FPDMergeOrdersTestAccess::QueueMerge(Data, *Host);
	Data.CopyPDMergeOrders(Orders);
	if (TestEqual(TEXT("Only the replacement is visible on the same host"), Orders.Num(), 1))
	{
		TestEqual(TEXT("Host equality cannot revive the superseded offer"), Orders[0].CustomType, Replacement);
		TestTrue(TEXT("Replacement still refers to the same host"), Orders[0].TargetActor.Get() == Host);
	}
	FQueueFixture OtherQueue(OwnerActor);
	TestFalse(TEXT("Offer IDs are owned by their queue"), PDMergeOrders::HasOffer(*OtherQueue.GetIsValidCommandData(), Replacement));
	PDMergeOrders::DropOffer(*OtherQueue.GetIsValidCommandData(), Replacement);
	TestTrue(TEXT("Another queue cannot drop this offer"), PDMergeOrders::HasOffer(Data, Replacement));
	Host->Destroy();
	Data.CopyPDMergeOrders(Orders);
	TestTrue(TEXT("A dead target never appears in the projection"), Orders.IsEmpty());
	Unit.StopCommand();
	TestEqual(TEXT("An ordinary actor still executes its own Stop"), Unit.NativeStops, 1);
	TestFalse(TEXT("Stop drops the held offer even after target loss"), PDMergeOrders::HasOffer(Data, Replacement));

	Data.EndCommandExecutionHold(Hold.Get());
	Unit.MoveToLocation(FVector(400., 0., 0.), false, FRotator::ZeroRotator);
	const uint64 MoveSerial = Data.GetCurrentCommandExecutionSerial();
	FPDMergeOffer Rejected;
	TestEqual(TEXT("Rejected reset-Merge leaves the running order in place"),
		Unit.MergeInto(*OtherHost, Rejected, true), ECommandQueueError::AbilityNotAllowed);
	TestTrue(TEXT("The ordinary move keeps its original serial"),
		Unit.GetDoesCurrentCommandExecutionMatch(EAbilityID::IdMove, MoveSerial));
	Unit.OnMoveTerminated = [OwnerActor]() { OwnerActor->Destroy(); };
	Unit.StopCommand();
	TestEqual(TEXT("An unrelated Stop still dispatches if its owner is destroyed during termination"), Unit.NativeStops, 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeOrdersOwnerTeardown, "RTS.PDMerge.Orders.Queue.OwnerTeardownDropsTail",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeOrdersOwnerTeardown::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("Preview world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	APDCrawlerSquad* Squad = World->SpawnActor<APDCrawlerSquad>();
	AActor* Host = World->SpawnActor<AActor>();
	if (not TestNotNull(TEXT("Squad"), Squad) || not TestNotNull(TEXT("Host fixture"), Host))
	{
		return false;
	}
	const TStrongObjectPtr<UPlayerResourceManager> Resources(NewObject<UPlayerResourceManager>());
	UCommandData& Data = FPDMergeOrdersTestAccess::SeedPack(*Squad, *Resources, {});
	const TStrongObjectPtr<UObject> Hold(NewObject<UDataTable>());
	Data.BeginCommandExecutionHold(Hold.Get());
	const int32 Past = FPDMergeOrdersTestAccess::QueueMerge(Data, *Host);
	const int32 Front = FPDMergeOrdersTestAccess::QueueMerge(Data, *Host);
	const int32 Tail = FPDMergeOrdersTestAccess::QueueMerge(Data, *Host);
	FPDMergeOrdersTestAccess::Advance(Data);
	TArray<FQueueCommand> Orders;
	Data.CopyPDMergeOrders(Orders);
	TestEqual(TEXT("Past entries are omitted even before queue compaction"), Orders.Num(), 2);
	TestFalse(TEXT("Normal advancement owns no past payload"), PDMergeOrders::HasOffer(Data, Past));
	TestTrue(TEXT("Both pending entries own their offers"),
		PDMergeOrders::HasOffer(Data, Front) && PDMergeOrders::HasOffer(Data, Tail));
	PDMergeOrders::Abandon(*Squad, &Data);
	Data.CopyPDMergeOrders(Orders);
	TestTrue(TEXT("EndPlay cleanup hides all entries before command data collection"), Orders.IsEmpty());
	TestFalse(TEXT("The front payload is released"), PDMergeOrders::HasOffer(Data, Front));
	TestFalse(TEXT("The never-executed Shift payload is released"), PDMergeOrders::HasOffer(Data, Tail));
	FPDMergeOrdersTestAccess::Clear(Data);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeOrdersWaitingSpacing, "RTS.PDMerge.Orders.Approach.SameLanePacks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeOrdersWaitingSpacing::RunTest(const FString&)
{
	constexpr int32 FullPack = 6;
	constexpr double FirstSpacing = 90.;
	constexpr double SecondSpacing = 120.;
	const FVector Centre(50., 70., 0.);
	const FVector Lane = FVector(1., 1., 0.).GetSafeNormal2D();
	const double FirstDepth = PDMergeApproach::WaitingPackDepth(FullPack, FirstSpacing);
	TArray<FVector> FirstPack;
	for (int32 Index = 0; Index < FullPack; ++Index)
	{
		FirstPack.Add(PDMergeApproach::WaitingPoint(Centre, Lane, 200., FirstSpacing, Index));
	}
	for (int32 Index = 0; Index < FullPack; ++Index)
	{
		const FVector Goal = PDMergeApproach::WaitingPoint(Centre, Lane, 200. + FirstDepth, SecondSpacing, Index);
		for (const FVector& FirstGoal : FirstPack)
		{
			TestTrue(TEXT("The second pack stays outside every row of the first pack"),
				FVector::Dist2D(Goal, FirstGoal) >= SecondSpacing - UE_KINDA_SMALL_NUMBER);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeOrdersRealRetirement, "RTS.PDMerge.Orders.Commit.SilentSquadRetirement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeOrdersRealRetirement::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("Preview world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	APDCrawlerSquad* Squad = World->SpawnActor<APDCrawlerSquad>();
	AActor* Host = World->SpawnActor<AActor>();
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ASquadUnit* First = World->SpawnActor<ASquadUnit>(Spawn);
	ASquadUnit* Last = World->SpawnActor<ASquadUnit>(Spawn);
	if (not TestNotNull(TEXT("Squad"), Squad) || not TestNotNull(TEXT("Host fixture"), Host)
		|| not TestNotNull(TEXT("First member"), First) || not TestNotNull(TEXT("Last member"), Last))
	{
		return false;
	}
	const TStrongObjectPtr<UPlayerResourceManager> Resources(NewObject<UPlayerResourceManager>());
	UCommandData& Data = FPDMergeOrdersTestAccess::SeedPack(*Squad, *Resources, {First, Last});
	const TStrongObjectPtr<UObject> Hold(NewObject<UDataTable>());
	Data.BeginCommandExecutionHold(Hold.Get());
	const int32 Held = FPDMergeOrdersTestAccess::QueueMerge(Data, *Host);
	using EQueueError = ECommandQueueError;
	const FVector FollowUp(700., 300., 0.);
	TestEqual(TEXT("A movement order is queued behind Merge"), Squad->MoveToLocation(FollowUp, false, FRotator::ZeroRotator),
		EQueueError::NoError);
	const int32 Tail = FPDMergeOrdersTestAccess::QueueMerge(Data, *Host);
	Squad->GetSquadReinforcementComponent()->AddExpectedSquadUnitClass(First->GetClass());
	TestEqual(TEXT("Only the genuine prior casualty can be replaced"), FPDMergeOrdersTestAccess::Missing(*Squad), 1);

	int32 CombatDeaths = 0;
	int32 SquadDestructions = 0;
	First->OnUnitDies.AddLambda([&CombatDeaths]() { ++CombatDeaths; });
	Last->OnUnitDies.AddLambda([&CombatDeaths]() { ++CombatDeaths; });
	const FDelegateHandle Observer = World->AddOnActorDestroyedHandler(FOnActorDestroyed::FDelegate::CreateLambda(
		[Squad, &SquadDestructions](AActor* Destroyed)
		{
			if (Destroyed == Squad)
			{
				++SquadDestructions;
			}
		}));
	ON_SCOPE_EXIT
	{
		World->RemoveOnActorDestroyedHandler(Observer);
	};
	using namespace PDMerge::Core;
	const FPDMergeSettings Rules = Settings();
	const FObjectKey SourceKey(Squad);
	const FObjectKey FirstKey(First);
	const FObjectKey LastKey(Last);
	FIntake Intake;
	TestTrue(TEXT("The two remaining bodies are consented"), Intake.Reserve({SourceKey, OrdersFixtureSerial, OrdersFixtureOwner, {FirstKey, LastKey}}, Rules));
	TestEqual(TEXT("First body is due"), FeedUntilDue(Intake, FirstKey, Rules), EContact::Due);
	TestFalse(TEXT("A failed preflight pays nothing"), Intake.Commit(SourceKey, OrdersFixtureSerial, FirstKey, false, OrdersFixtureDue, Rules));
	TestEqual(TEXT("No body or capacity is lost when payment is refused"), FPDMergeOrdersTestAccess::Missing(*Squad), 1);
	if (not TestTrue(TEXT("First payment requires the real retirement preflight"),
		Intake.Commit(SourceKey, OrdersFixtureSerial, FirstKey, Squad->CanRetirePDMergeMember(*First), OrdersFixtureDue, Rules)))
	{
		return false;
	}
	Squad->RetirePDMergeMember(*First);
	TestEqual(TEXT("Partial retirement does not destroy the squad"), SquadDestructions, 0);
	TestEqual(TEXT("Paid living body does not add a replacement"), FPDMergeOrdersTestAccess::Missing(*Squad), 1);
	TestEqual(TEXT("The survivor remains in the roster once"), Squad->GetSquadUnitsForNetRoster().Num(), 1);
	const int32 Completions = FPDMergeOrdersTestAccess::Completed(*Squad);
	Squad->OnSquadUnitCommandComplete(EAbilityID::IdMove);
	TestEqual(TEXT("Stale movement reports do not count as Merge arrivals"), FPDMergeOrdersTestAccess::Completed(*Squad),
		Completions);
	TArray<FQueueCommand> Orders;
	Data.CopyPDMergeOrders(Orders);
	if (TestEqual(TEXT("Partial payment leaves both queued offers"), Orders.Num(), 2))
	{
		TestEqual(TEXT("Current entry retains ownership"), Orders[0].CustomType, Held);
		TestEqual(TEXT("Later entry retains ownership"), Orders[1].CustomType, Tail);
	}
	TestTrue(TEXT("The queued move survives"), Data.GetHasQueuedMovementCommandAfterActive());

	constexpr double NextMealOffset = 2.0;
	TestEqual(TEXT("The second body is due on its own step"), FeedUntilDue(Intake, LastKey, Rules, NextMealOffset), EContact::Due);
	if (not TestTrue(TEXT("Last payment requires the real retirement preflight"),
		Intake.Commit(SourceKey, OrdersFixtureSerial, LastKey, Squad->CanRetirePDMergeMember(*Last), OrdersFixtureDue + NextMealOffset, Rules)))
	{
		return false;
	}
	Squad->RetirePDMergeMember(*Last);
	TestEqual(TEXT("Only the empty pack emits one destruction"), SquadDestructions, 1);
	TestEqual(TEXT("Both retirements bypass combat death"), CombatDeaths, 0);
	TestFalse(TEXT("Destroyed pack no longer owns the held offer"), PDMergeOrders::HasOffer(Data, Held));
	TestFalse(TEXT("Destroyed pack no longer owns the never-started tail"), PDMergeOrders::HasOffer(Data, Tail));
	return true;
}

#endif
