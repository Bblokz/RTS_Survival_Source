#include "RTS_Survival/Units/PurpleDeath/Merge/Tests/PDMergeGiftsTestSoldier.h"

#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"

APDMergeGiftsTestSoldier::APDMergeGiftsTestSoldier(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	HealthComponent = CreateDefaultSubobject<USquadUnitHealthComponent>(TEXT("GiftTestHealth"));
	RTSComponent = CreateDefaultSubobject<URTSComponent>(TEXT("GiftTestOwnership"));
}

void APDMergeGiftsTestSoldier::Prepare(const uint8 OwningPlayerId, const float Health)
{
	RTSComponent->SetOwningPlayerRuntime(OwningPlayerId);
	HealthComponent->SetMaxHealth(Health);
	HealthComponent->SetCurrentHealth(Health);
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	UCapsuleComponent* const Capsule = GetCapsuleComponent();
	Capsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Capsule->SetCollisionObjectType(FRTSPlayerCollision::GetOwnerObjectChannel(OwningPlayerId));
	Capsule->SetCollisionResponseToAllChannels(ECR_Ignore);
	FRTSPlayerCollision::SetWeaponHitResponses(Capsule, OwningPlayerId);
}

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DataTable.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RTS_Survival/FowSystem/FowComponent/FowComp.h"
#include "RTS_Survival/FowSystem/FowComponent/FowType.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/Visibility/RTSHostVisibilitySubsystem.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeCatalog.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeRow.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeRules.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Gifts/PDMergeGiftQuery.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDPoisonSubsystem.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnitNumbers.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "TimerManager.h"
#include "UObject/StrongObjectPtr.h"

namespace PDMergeGiftsTests
{
	using namespace PDMergeGifts;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	constexpr uint8 Shooter = RTSPlayers::HumanPlayer;
	constexpr uint8 Enemy = RTSPlayers::FirstAIPlayer;
	constexpr float StartHealth = 1000.f;

	bool LoadSettings(FAutomationTestBase& Test, FPDMergeSettings& Fan, FPDMergeSettings& Wire)
	{
		const FString Path = FPaths::ProjectDir() / TEXT("Source/Tools/PurpleDeathMerge/catalog/PDMerge.csv");
		FString CSV;
		if (not Test.TestTrue(TEXT("Read the canonical gift catalog"), FFileHelper::LoadFileToString(CSV, *Path)))
		{
			return false;
		}
		const TStrongObjectPtr<UDataTable> Table(NewObject<UDataTable>());
		Table->RowStruct = FPDMergeRow::StaticStruct();
		const TArray<FString> Problems = Table->CreateTableFromCSVString(CSV);
		for (const FString& Problem : Problems)
		{
			Test.AddError(Problem);
		}
		PDMerge::Catalog::FResolved Catalog;
		Catalog.Load(Table.Get(), false);
		return Test.TestTrue(TEXT("Both production deliveries resolved"),
			Catalog.Get(PDMerge::Ram, Fan) && Catalog.Get(PDMerge::QuillWalker, Wire));
	}

	FPDGiftCast WireCast()
	{
		FPDGiftCast Cast;
		Cast.Shape = EPDGiftShape::Wire;
		Cast.Aim = FVector(450.0, 0.0, 0.0);
		Cast.StartSeconds = 4.0;
		return Cast;
	}

	/** @brief Supplies real collision and health in an isolated world without spawning AI or starting a map. */
	class FHitWorld
	{
	public:
		FHitWorld() : M_World(UWorld::CreateWorld(EWorldType::Game, false))
		{
		}

		~FHitWorld()
		{
			if (IsValid(M_World.Get()))
			{
				M_World->DestroyWorld(false);
			}
		}

		UWorld* Get() const { return M_World.Get(); }

		template <typename TActor>
		TActor* Spawn(const FVector& Position = FVector::ZeroVector) const
		{
			FActorSpawnParameters Params;
			Params.bDeferConstruction = true;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			return M_World->SpawnActor<TActor>(Position, FRotator::ZeroRotator, Params);
		}

		APDMergeGiftsTestSoldier* Soldier(const FVector& Position, const uint8 Owner = Enemy) const
		{
			APDMergeGiftsTestSoldier* const Body = Spawn<APDMergeGiftsTestSoldier>(Position);
			if (IsValid(Body))
			{
				Body->Prepare(Owner, StartHealth);
			}
			return Body;
		}

		AActor* Wall(const FVector& Position, const FVector& Extent) const
		{
			AActor* const WallActor = Spawn<AActor>();
			if (not IsValid(WallActor))
			{
				return nullptr;
			}
			UBoxComponent* const Box = NewObject<UBoxComponent>(WallActor);
			WallActor->AddInstanceComponent(Box);
			WallActor->SetRootComponent(Box);
			Box->SetBoxExtent(Extent);
			Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			Box->SetCollisionResponseToAllChannels(ECR_Block);
			Box->RegisterComponent();
			WallActor->SetActorLocation(Position);
			return WallActor;
		}

	private:
		TStrongObjectPtr<UWorld> M_World;
	};

	FWeaponData PayloadForTest()
	{
		const FWeaponData* const Data = GetMutableDefault<ACPPGameState>()->GetWeaponDataOfPlayer(
			Shooter, EWeaponName::PD_CrawlerSting);
		FWeaponData Payload = Data ? *Data : FWeaponData();
		Payload.DamageFlux = 0;
		return Payload;
	}

	float Health(const ASquadUnit& Soldier)
	{
		return Soldier.GetHealthComponent()->GetCurrentHealth();
	}

	UStaticMeshComponent* AddArmourMesh(ASquadUnit& Soldier, const float Thickness)
	{
		UStaticMesh* const Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		if (not IsValid(Cube))
		{
			return nullptr;
		}
		UStaticMeshComponent* const Body = NewObject<UStaticMeshComponent>(&Soldier);
		Soldier.AddInstanceComponent(Body);
		Body->SetupAttachment(Soldier.GetRootComponent());
		Body->SetStaticMesh(Cube);
		Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Body->SetCollisionResponseToAllChannels(ECR_Ignore);
		// Put the plate in the ordinary weapon trace.
		FRTSPlayerCollision::SetWeaponHitResponses(Body, Enemy);
		Body->RegisterComponent();

		UArmorCalculation* const Armor = NewObject<UArmorCalculation>(&Soldier);
		Soldier.AddInstanceComponent(Armor);
		Armor->RegisterComponent();
		FArmorSettings Plate;
		Plate.ArmorType = EArmorPlate::Plate_Front;
		Plate.ArmorValue = Thickness;
		Plate.ArmorBox = FBox(FVector(-75.0), FVector(75.0));
		Plate.ArmorBoxTransform = FTransform::Identity;
		Armor->InitArmorCalculation(Body, {Plate}, Enemy);
		return Body;
	}

	bool FeedOne(PDMerge::Core::FIntake& Intake, UObject& Source, UObject& Body, const uint64 Serial,
	             const FPDMergeSettings& Settings, double& Seconds)
	{
		const FObjectKey SourceKey(&Source);
		const FObjectKey MemberKey(&Body);
		if (not Intake.Reserve({SourceKey, Serial, Shooter, {MemberKey}}, Settings))
		{
			return false;
		}
		const int32 Steps = FMath::CeilToInt((Settings.SettleSeconds + Settings.FeedSeconds) / Settings.StepSeconds) + 2;
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			Seconds = PDMerge::Core::GameSeconds(Seconds + Settings.StepSeconds);
			if (Intake.Contact(MemberKey, true, true, false, Seconds, Settings) == PDMerge::Core::EContact::Due)
			{
				return Intake.Commit(SourceKey, Serial, MemberKey, true, Seconds, Settings);
			}
		}
		return false;
	}

	bool FeedTo(PDMerge::Core::FIntake& Intake, UObject& Source, const int32 Points,
	            const FPDMergeSettings& Settings, double& Seconds, TArray<TStrongObjectPtr<UObject>>& Bodies)
	{
		while (Intake.Read(Seconds, Settings).Paid < Points)
		{
			const TStrongObjectPtr<UObject>& Body = Bodies.Emplace_GetRef(NewObject<UDataTable>());
			if (not FeedOne(Intake, Source, *Body.Get(), Bodies.Num(), Settings, Seconds))
			{
				return false;
			}
		}
		Seconds += Settings.RipenSecondsPerPoint * Settings.Weight;
		return true;
	}

	void CheckWireTimingAndObstruction(FAutomationTestBase& Test, const FHitWorld& World, const AActor& Host,
	                                  ASquadUnit& First, ASquadUnit& Second, const FPDGiftCast& Cast,
	                                  const FPDMergeSettings& Settings, const FWireSample& Previous,
	                                  const FWireSample& Current)
	{
		AActor* const Wall = World.Wall(FVector(420.0, 95.0, 25.0), FVector(18.0, 30.0, 25.0));
		if (not Test.TestNotNull(TEXT("Wire blocker"), Wall))
		{
			return;
		}
		const TOptional<FGiftCandidate> ClearCrossing = FirstCrossing(Host, Shooter, Cast, Settings, Previous, Current);
		Test.TestTrue(TEXT("A covered earlier crossing cannot beat an unobstructed one"),
			ClearCrossing.IsSet() && ClearCrossing.GetValue().Soldier.Get() == &Second);
		Wall->SetActorEnableCollision(false);

		FWireSample Occupants;
		Occupants.Feet.Add(&Second, FVector(440.0, -190.0, 0.0));
		Occupants.Feet.Add(&First, FVector(440.0, 190.0, 0.0));
		Occupants.Seconds = Arms(Cast, Settings) - 0.001;
		Test.TestFalse(TEXT("Occupants cannot spring the unarmed wire"),
			FirstCrossing(Host, Shooter, Cast, Settings, FWireSample(), Occupants).IsSet());
		Occupants.Seconds = Arms(Cast, Settings);
		const TOptional<FGiftCandidate> Simultaneous = FirstCrossing(Host, Shooter, Cast, Settings, FWireSample(), Occupants);
		ASquadUnit* const Expected = First.GetUniqueID() < Second.GetUniqueID() ? &First : &Second;
		Test.TestTrue(TEXT("Simultaneous occupants use stable identity at arming"),
			Simultaneous.IsSet() && Simultaneous.GetValue().Soldier.Get() == Expected);
		Occupants.Seconds = Expiry(Cast, Settings);
		Test.TestFalse(TEXT("Occupants observed at expiry cannot spring the wire"),
			FirstCrossing(Host, Shooter, Cast, Settings, FWireSample(), Occupants).IsSet());

		FWireSample BeforeExpiry = Previous;
		BeforeExpiry.Seconds = Occupants.Seconds - 0.0625;
		FWireSample AfterExpiry = Current;
		AfterExpiry.Seconds = Occupants.Seconds + 0.125;
		const TOptional<FGiftCandidate> LateSample = FirstCrossing(Host, Shooter, Cast, Settings, BeforeExpiry, AfterExpiry);
		Test.TestTrue(TEXT("A late sample still detects a crossing before expiry"),
			LateSample.IsSet() && LateSample.GetValue().Priority.Metric < Occupants.Seconds);
		BeforeExpiry.Seconds = Occupants.Seconds;
		Test.TestFalse(TEXT("A swept crossing after expiry cannot spring the wire"),
			FirstCrossing(Host, Shooter, Cast, Settings, BeforeExpiry, AfterExpiry).IsSet());
	}

	void CheckInfantryEndpoint(FAutomationTestBase& Test, const FHitWorld& World, const AActor& Host, const FPDGiftCast& Cast)
	{
		APDMergeGiftsTestSoldier* const Soldier = World.Soldier(Cast.Aim);
		if (not Test.TestNotNull(TEXT("Infantry occupying the clicked point"), Soldier))
		{
			return;
		}
		const float HalfHeight = Soldier->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		Soldier->SetActorLocation(Cast.Aim + FVector::UpVector * HalfHeight, false, nullptr, ETeleportType::TeleportPhysics);
		const FVector Clearance = GroundClearance;
		Test.TestFalse(TEXT("The normal weapon ray hits the infantry"),
			HasClearLine(Host, Shooter, Cast.Origin + Clearance, Cast.Aim + Clearance));
		Test.TestTrue(TEXT("A visible soldier at the Fan's clicked endpoint is allowed"), CanPlaceAt(Host, Shooter, Cast));
		Soldier->SetActorHiddenInGame(true);
		Test.TestTrue(TEXT("A hidden soldier cannot reveal itself through a Fan click"), CanPlaceAt(Host, Shooter, Cast));
		Soldier->SetActorHiddenInGame(false);

		FPDGiftCast PastSoldier = Cast;
		PastSoldier.Aim.X += Soldier->GetCapsuleComponent()->GetScaledCapsuleRadius() * 2.0;
		Test.TestTrue(TEXT("A Fan heading beyond a visible soldier is legal"), CanPlaceAt(Host, Shooter, PastSoldier));
		Test.TestFalse(TEXT("The actual weapon ray still contacts that soldier"),
			HasClearLine(Host, Shooter, Cast.Origin + Clearance, PastSoldier.Aim + Clearance));
		APDMergeGiftsTestSoldier* const Front = World.Soldier(FVector(260., 0., HalfHeight));
		if (Test.TestNotNull(TEXT("Second visible soldier along the ray"), Front))
		{
			Test.TestTrue(TEXT("A second visible victim does not occlude the Fan heading"), CanPlaceAt(Host, Shooter, PastSoldier));
			Front->SetActorHiddenInGame(true);
			Test.TestTrue(TEXT("A hidden soldier in front of a visible one is passed"), CanPlaceAt(Host, Shooter, PastSoldier));
			Front->SetActorHiddenInGame(false);
		}
		FPDGiftCast Wire = Cast;
		Wire.Shape = EPDGiftShape::Wire;
		Test.TestFalse(TEXT("A wire does not use the Fan endpoint exception"), CanPlaceAt(Host, Shooter, Wire));
		AActor* const Wall = World.Wall(Cast.Aim + FVector(-2.0, 0.0, 40.0), FVector(1.0, 80.0, 40.0));
		if (Test.TestNotNull(TEXT("Wall between the soldier's front and the click"), Wall))
		{
			CastChecked<UBoxComponent>(Wall->GetRootComponent())->SetCollisionResponseToChannel(COLLISION_TRACE_LANDSCAPE, ECR_Ignore);
			Test.TestTrue(TEXT("Cover inside the soldier's footprint survives both retraces"),
				CheckPlacement(Host, Shooter, Cast) == EPDMergeResult::AimBlocked);
		}
	}

	/** @brief Advances the real poison timers in their own world while automation advances engine frames. */
	class FPoisonRounds : public IAutomationLatentCommand
	{
	public:
		FPoisonRounds(FAutomationTestBase& Test, TSharedRef<FHitWorld> Fixture, AActor& Host, ASquadUnit& Victim,
		              FWeaponData Payload, const float Multiplier)
			: M_Test(Test), M_Fixture(MoveTemp(Fixture)), M_Host(&Host), M_Victim(&Victim),
			  M_Payload(MoveTemp(Payload)), M_Multiplier(Multiplier)
		{
		}

		virtual bool Update() override
		{
			using namespace PDUnitNumbers::Crawler;
			ASquadUnit* const Victim = M_Victim.Get();
			AActor* const Host = M_Host.Get();
			if (not M_Test.TestNotNull(TEXT("Timed poison fixture lived"), Victim) ||
				not M_Test.TestNotNull(TEXT("Timed poison source lived"), Host))
			{
				return true;
			}
			FTimerManager& Timers = M_Fixture->Get()->GetTimerManager();
			if (Timers.HasBeenTickedThisFrame())
			{
				return false;
			}
			constexpr float ClockMargin = 0.01f;
			switch (M_Phase++)
			{
			case 0:
				Timers.Tick(0.f);
				return false;
			case 1:
				Timers.Tick(PoisonSeconds * 0.5f + ClockMargin);
				Renew(*Host, *Victim);
				return false;
			default:
				Timers.Tick(PoisonSeconds + ClockMargin);
				CheckTotal(*Victim);
				return true;
			}
		}

	private:
		void Renew(AActor& Host, ASquadUnit& Victim)
		{
			using namespace PDUnitNumbers::Crawler;
			const float InitialVenom = PoisonDamagePerSecond * PoisonSeconds * 0.5f;
			M_Test.TestEqual(TEXT("First poison interval deals native damage"), Health(Victim),
				StartHealth - M_Payload.BaseDamage * M_Multiplier - InitialVenom, 0.01f);
			const TStrongObjectPtr<UPDMergeGiftHit> Hit(NewObject<UPDMergeGiftHit>());
			Hit->Init(M_Payload, Shooter, M_Multiplier);
			M_Test.TestTrue(TEXT("Second sting refreshes the poison after its first ticks"),
				Hit->Sting(Host, Victim, FVector(0.0, 0.0, 100.0), Victim.GetActorLocation()) == EPDMergeGiftHit::Sting);
		}

		void CheckTotal(const ASquadUnit& Victim)
		{
			using namespace PDUnitNumbers::Crawler;
			const float ExpectedPoison = PoisonDamagePerSecond * PoisonSeconds * 1.5f;
			const float ExpectedDirect = M_Payload.BaseDamage * M_Multiplier * 2.f;
			const float After = Health(Victim);
			M_Test.TestEqual(TEXT("Refresh adds a full single duration without a second stack"),
				After, StartHealth - ExpectedDirect - ExpectedPoison, 0.01f);
			M_Test.TestEqual(TEXT("The refreshed poison expires"), M_Fixture->Get()->GetSubsystem<UPDPoisonSubsystem>()->GetPoisonedCount(), 0);
			M_Test.AddInfo(FString::Printf(TEXT("Health before %.2f after %.2f, expected direct loss %.2f and timed poison %.2f"),
				StartHealth, After, ExpectedDirect, ExpectedPoison));
		}

		FAutomationTestBase& M_Test;
		TSharedRef<FHitWorld> M_Fixture;
		TWeakObjectPtr<AActor> M_Host;
		TWeakObjectPtr<ASquadUnit> M_Victim;
		FWeaponData M_Payload;
		float M_Multiplier;
		int32 M_Phase = 0;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeGiftsArcTest, "RTS.PDMerge.Gifts.Geometry", PDMergeGiftsTests::Flags)

bool FPDMergeGiftsArcTest::RunTest(const FString& Parameters)
{
	using namespace PDMergeGiftsTests;
	FPDMergeSettings Fan;
	FPDMergeSettings Wire;
	if (not LoadSettings(*this, Fan, Wire))
	{
		return false;
	}
	TestEqual(TEXT("Authored fan aim is 45 degrees"), Fan.AimHalfAngleDegrees, 45.f);
	TestEqual(TEXT("Authored fan range is 6 m"), Fan.RangeCm, 600.f);
	TestEqual(TEXT("Authored wire inner limit is 2 m"), Wire.MinRangeCm, 200.f);
	TestEqual(TEXT("Authored wire outer limit is 8 m"), Wire.RangeCm, 800.f);
	FPDGiftCast Cast;
	Cast.Shape = EPDGiftShape::Fan;
	Cast.Origin = FVector(140.0, 0.0, 75.0);
	Cast.Aim = FVector(Cast.Origin.X + Fan.RangeCm, 0.0, 0.0);
	TestTrue(TEXT("The displayed nose-based edge is valid even beyond 6 m from the hull centre"),
		InAimRange(FVector::ForwardVector, Cast, Fan));
	Cast.Aim.X += 1.0;
	TestFalse(TEXT("The fan rejects 1 cm past the nose-based edge"), InAimRange(FVector::ForwardVector, Cast, Fan));
	Cast.Aim = FVector(100.0, 0.0, 0.0);
	TestFalse(TEXT("A click ahead of the hull and behind the nose is outside the arc"),
		InAimRange(FVector::ForwardVector, Cast, Fan));

	const FVector Edge = FVector::ForwardVector.RotateAngleAxis(Fan.AimHalfAngleDegrees, FVector::UpVector);
	Cast.Aim = Cast.Origin + Edge * 250.0;
	TestTrue(TEXT("Aim includes the angular boundary"), InAimRange(FVector::ForwardVector, Cast, Fan));
	TestFalse(TEXT("Turning one degree away puts the same click outside the arc"),
		InAimRange(FVector::ForwardVector.RotateAngleAxis(-1.0, FVector::UpVector), Cast, Fan));
	const FVector FanEdge = Edge.RotateAngleAxis(Fan.FanHalfAngleDegrees, FVector::UpVector);
	TestTrue(TEXT("Frozen fan includes the boundary at its full length"), InFan(Cast, Fan, Cast.Origin + FanEdge * Fan.RangeCm));
	TestFalse(TEXT("Frozen fan excludes a body beyond its tip"), InFan(Cast, Fan, Cast.Origin + Edge * (Fan.RangeCm + 1.0)));
	TestFalse(TEXT("Frozen fan excludes a body behind the aim"), InFan(Cast, Fan, Cast.Origin - Edge * 100.0));

	Cast = WireCast();
	Cast.Aim.X = Wire.MinRangeCm;
	TestTrue(TEXT("Wire includes the inner limit"), InAimRange(FVector::ForwardVector, Cast, Wire));
	Cast.Aim.X -= 1.0;
	TestFalse(TEXT("Wire excludes a click inside the inner limit"), InAimRange(FVector::ForwardVector, Cast, Wire));
	Cast.Aim.X = -Wire.RangeCm;
	TestTrue(TEXT("Wire can aim behind the walker at maximum reach"), InAimRange(FVector::ForwardVector, Cast, Wire));
	Cast.Aim.X -= 1.0;
	TestFalse(TEXT("Wire excludes a click beyond the outer limit"), InAimRange(FVector::ForwardVector, Cast, Wire));
	Cast = WireCast();
	const FVector Across(0.0, Wire.WireLengthCm * 0.5, 0.0);
	const FVector Sweep(Wire.WireWidthCm, 0.0, 0.0);
	double Fraction = 0.0;
	TestTrue(TEXT("Wire includes the end of its transverse strand"),
		FirstWireContact(Cast, Wire, Cast.Aim + Across - Sweep, Cast.Aim + Across + Sweep, Fraction));
	TestFalse(TEXT("A path just outside the length passes the end"),
		FirstWireContact(Cast, Wire, Cast.Aim + Across + FVector::RightVector - Sweep,
		                 Cast.Aim + Across + FVector::RightVector + Sweep, Fraction));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeGiftsWireTest, "RTS.PDMerge.Gifts.WireSweepFirstAndExpiry", PDMergeGiftsTests::Flags)

bool FPDMergeGiftsWireTest::RunTest(const FString& Parameters)
{
	using namespace PDMergeGiftsTests;
	FHitWorld Fixture;
	if (not TestNotNull(TEXT("World"), Fixture.Get()))
	{
		return false;
	}
	AActor* const Host = Fixture.Spawn<AActor>();
	APDMergeGiftsTestSoldier* const First = Fixture.Soldier(FVector(750.0, 190.0, 100.0));
	APDMergeGiftsTestSoldier* const Second = Fixture.Soldier(FVector(750.0, -190.0, 100.0));
	APDMergeGiftsTestSoldier* const Ally = Fixture.Soldier(FVector(750.0, 0.0, 100.0), Shooter);
	if (not TestNotNull(TEXT("Host"), Host) || not TestNotNull(TEXT("First"), First) ||
		not TestNotNull(TEXT("Second"), Second) || not TestNotNull(TEXT("Ally"), Ally))
	{
		return false;
	}
	FPDMergeSettings Fan;
	FPDMergeSettings Settings;
	if (not LoadSettings(*this, Fan, Settings))
	{
		return false;
	}
	const FPDGiftCast Cast = WireCast();
	const double Armed = Arms(Cast, Settings);
	TestEqual(TEXT("The wire arms after 0.6 seconds"), Armed - Cast.StartSeconds, 0.6, 0.0001);
	TestEqual(TEXT("The wire expires six seconds after arming"), Expiry(Cast, Settings) - Armed, 6.0, 0.0001);
	FWireSample Previous;
	Previous.Seconds = Armed;
	Previous.Feet = {{First, FVector(370.0, 190.0, 0.0)}, {Second, FVector(250.0, -190.0, 0.0)}};
	FWireSample Current;
	Current.Seconds = Armed + 0.125;
	Current.Feet = {{Second, FVector(750.0, -190.0, 0.0)}, {First, FVector(750.0, 190.0, 0.0)}, {Ally, Cast.Aim}};
	TOptional<FGiftCandidate> Crossing = FirstCrossing(*Host, Shooter, Cast, Settings, Previous, Current);
	if (not TestTrue(TEXT("A soldier crossing between samples trips the wire"), Crossing.IsSet()))
	{
		return false;
	}
	TestTrue(TEXT("Earliest hostile crossing wins even when enumerated second"), Crossing.GetValue().Soldier.Get() == First);
	TestEqual(TEXT("Contact is at the entry edge"), Crossing.GetValue().Feet.X, Cast.Aim.X - Settings.WireWidthCm * 0.5, 0.001);
	CheckWireTimingAndObstruction(*this, Fixture, *Host, *First, *Second, Cast, Settings, Previous, Current);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeGiftsArmedWindowTest,
	"RTS.PDMerge.Gifts.WireArmedWindowAndSingleSpring", PDMergeGiftsTests::Flags)

bool FPDMergeGiftsArmedWindowTest::RunTest(const FString& Parameters)
{
	using namespace PDMergeGiftsTests;
	FHitWorld Fixture;
	FPDMergeSettings Fan;
	FPDMergeSettings Wire;
	if (not TestNotNull(TEXT("World"), Fixture.Get()) || not LoadSettings(*this, Fan, Wire))
	{
		return false;
	}
	AActor* const Host = Fixture.Spawn<AActor>();
	APDMergeGiftsTestSoldier* const Soldier = Fixture.Soldier(FVector(750.0, 0.0, 100.0));
	if (not TestNotNull(TEXT("Host"), Host) || not TestNotNull(TEXT("Soldier"), Soldier))
	{
		return false;
	}
	const FPDGiftCast Cast = WireCast();
	const double Armed = Arms(Cast, Wire);
	const double Expires = Expiry(Cast, Wire);
	const double Edge = Cast.Aim.X - Wire.WireWidthCm * 0.5;
	const auto Sample = [Soldier](const double Time, const double X)
	{
		FWireSample Result;
		Result.Feet.Add(Soldier, FVector(X, 0.0, 0.0));
		Result.Seconds = Time;
		return Result;
	};
	const FWireSample BeforeArm = Sample(Armed - 0.125, Edge - 50.0);
	TestFalse(TEXT("A complete pass before arming stays harmless even if the next check is late"),
		FirstCrossing(*Host, Shooter, Cast, Wire, BeforeArm, Sample(Armed + 0.125, Edge + 350.0)).IsSet());
	const TOptional<FGiftCandidate> AtArm = FirstCrossing(
		*Host, Shooter, Cast, Wire, BeforeArm, Sample(Armed + 0.125, Edge + 150.0));
	if (TestTrue(TEXT("A soldier who leaves before the first armed check still triggers at arming"), AtArm.IsSet()))
	{
		TestEqual(TEXT("Contact time is the arming boundary"), AtArm.GetValue().Priority.Metric, Armed, 0.000001);
		TestEqual(TEXT("Contact uses the interpolated position at arming"), AtArm.GetValue().Feet.X, Cast.Aim.X, 0.001);
	}

	FWireState Occupied;
	FWireSample Stationary = Sample(Armed - 0.125, Cast.Aim.X);
	TestFalse(TEXT("Standing on an unarmed strand does not spring it"),
		Occupied.Advance(*Host, Shooter, Cast, Wire, Stationary).IsSet());
	Stationary = Sample(Armed + 0.125, Cast.Aim.X);
	const auto StandingHit = Occupied.Advance(*Host, Shooter, Cast, Wire, Stationary);
	if (TestTrue(TEXT("A stationary occupant springs the wire at arming"), StandingHit.IsSet()))
	{
		TestEqual(TEXT("Stationary contact begins at the armed boundary"), StandingHit.GetValue().Priority.Metric, Armed, 0.000001);
	}
	Stationary = Sample(Armed + 0.25, Cast.Aim.X);
	TestFalse(TEXT("Remaining on the spent wire cannot repeat a pulse"),
		Occupied.Advance(*Host, Shooter, Cast, Wire, Stationary).IsSet());

	FWireState Field;
	FWireSample Baseline = Sample(Armed - 0.125, Edge - 180.0);
	TestFalse(TEXT("Pre-arm sample records history without a spring"), Field.Advance(*Host, Shooter, Cast, Wire, Baseline).IsSet());
	FWireSample LateTick = Sample(Armed + 0.375, Edge + 220.0);
	const TOptional<FGiftCandidate> Sweep = Field.Advance(*Host, Shooter, Cast, Wire, LateTick);
	if (TestTrue(TEXT("Delayed first armed check sweeps a path outside both sides"), Sweep.IsSet()))
	{
		TestEqual(TEXT("Sweep enters at the near edge"), Sweep.GetValue().Feet.X, Edge, 0.001);
		TestTrue(TEXT("The crossing occurred after arming and before the delayed check"),
			Sweep.GetValue().Priority.Metric > Armed && Sweep.GetValue().Priority.Metric < LateTick.Seconds);
	}
	TestTrue(TEXT("The wire is disarmed before its effect callbacks"), Field.IsFinished());
	FWireSample AnotherPass = Sample(Armed + 0.5, Cast.Aim.X);
	TestFalse(TEXT("A later occupant cannot spring the same field again"), Field.Advance(*Host, Shooter, Cast, Wire, AnotherPass).IsSet());

	const FWireSample BeforeExpiry = Sample(Expires - 0.125, Edge - 100.0);
	TestTrue(TEXT("Just before expiry still counts on a delayed check"),
		FirstCrossing(*Host, Shooter, Cast, Wire, BeforeExpiry, Sample(Expires + 0.125, Edge + 101.0)).IsSet());
	TestFalse(TEXT("Contact exactly at expiry does not count"),
		FirstCrossing(*Host, Shooter, Cast, Wire, BeforeExpiry, Sample(Expires + 0.125, Edge + 100.0)).IsSet());
	TestFalse(TEXT("Contact just past expiry does not count"),
		FirstCrossing(*Host, Shooter, Cast, Wire, BeforeExpiry, Sample(Expires + 0.125, Edge + 99.0)).IsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeGiftsNearbyTest, "RTS.PDMerge.Gifts.NearbyCandidates", PDMergeGiftsTests::Flags)

bool FPDMergeGiftsNearbyTest::RunTest(const FString& Parameters)
{
	using namespace PDMergeGiftsTests;
	FHitWorld Fixture;
	FPDMergeSettings Fan;
	FPDMergeSettings Wire;
	if (not TestNotNull(TEXT("World"), Fixture.Get()) || not LoadSettings(*this, Fan, Wire))
	{
		return false;
	}
	AActor* const Host = Fixture.Spawn<AActor>();
	APDMergeGiftsTestSoldier* const Crosser = Fixture.Soldier(FVector(280.0, 170.0, 100.0));
	APDMergeGiftsTestSoldier* const Ally = Fixture.Soldier(FVector(300.0, -170.0, 100.0), Shooter);
	APDMergeGiftsTestSoldier* const Distant = Fixture.Soldier(FVector(9000.0, 0.0, 100.0));
	if (not TestNotNull(TEXT("Host"), Host) || not TestNotNull(TEXT("Crosser"), Crosser) ||
		not TestNotNull(TEXT("Ally"), Ally) || not TestNotNull(TEXT("Distant enemy"), Distant))
	{
		return false;
	}
	UBoxComponent* const ExtraBody = NewObject<UBoxComponent>(Crosser);
	Crosser->AddInstanceComponent(ExtraBody);
	ExtraBody->SetupAttachment(Crosser->GetRootComponent());
	ExtraBody->SetCollisionObjectType(FRTSPlayerCollision::GetOwnerObjectChannel(Enemy));
	ExtraBody->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	ExtraBody->RegisterComponent();

	FPDGiftCast FanCast;
	FanCast.Shape = EPDGiftShape::Fan;
	FanCast.Aim = FVector(450.0, 0.0, 0.0);
	const TArray<FGiftCandidate> FanTargets = FindFanCandidates(*Host, Shooter, FanCast, Fan);
	TestTrue(TEXT("Fan overlap yields one eligible soldier despite two colliders"),
		FanTargets.Num() == 1 && FanTargets[0].Soldier.Get() == Crosser);

	const FPDGiftCast Cast = WireCast();
	const double Armed = Arms(Cast, Wire);
	const TWeakObjectPtr<ASquadUnit> CrosserKey(Crosser);
	const FWireSample Before = SampleWireSoldiers(*Host, Shooter, Cast, Wire, FWireSample(), Armed);
	TestTrue(TEXT("Wire overlap keeps the nearby hostile outside its rectangle and skips the ally and distant hostile"),
		Before.Feet.Num() == 1 && Before.Feet.Contains(CrosserKey));
	Crosser->SetActorLocation(FVector(650.0, 170.0, 100.0), false, nullptr, ETeleportType::TeleportPhysics);
	const FWireSample After = SampleWireSoldiers(*Host, Shooter, Cast, Wire, Before, Armed + 0.5);
	TestTrue(TEXT("The two spatial samples catch a full crossing during a hitch"),
		FirstCrossing(*Host, Shooter, Cast, Wire, Before, After).IsSet());
	Crosser->SetActorLocation(FVector(2300.0, 170.0, 100.0), false, nullptr, ETeleportType::TeleportPhysics);
	FWireSample Departures = SampleWireSoldiers(*Host, Shooter, Cast, Wire, After, Armed + 0.75);
	TestTrue(TEXT("A tracked body leaving the search box is still sampled once"),
		Departures.Feet.Contains(CrosserKey) && Departures.Departed.Contains(CrosserKey));
	FWireState Field;
	Field.Advance(*Host, Shooter, Cast, Wire, Departures);
	TestFalse(TEXT("The next baseline drops the departed body"), Field.Previous().Feet.Contains(CrosserKey));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeGiftsPlacementTest, "RTS.PDMerge.Gifts.PlacementVisibility", PDMergeGiftsTests::Flags)

bool FPDMergeGiftsPlacementTest::RunTest(const FString& Parameters)
{
	using namespace PDMergeGiftsTests;
	FHitWorld Fixture;
	if (not TestNotNull(TEXT("World"), Fixture.Get()))
	{
		return false;
	}
	AActor* const Host = Fixture.Spawn<AActor>();
	AActor* const Ground = Fixture.Wall(FVector(400.0, 0.0, -10.0), FVector(600.0, 300.0, 10.0));
	if (not TestNotNull(TEXT("Host"), Host) || not TestNotNull(TEXT("Ground"), Ground))
	{
		return false;
	}
	if (not TestTrue(TEXT("This fixture has no fog manager or active visibility grid"),
		FRTS_Statics::GetFowManager(Host) == nullptr && URTSHostVisibilitySubsystem::GetIfActive(Host) == nullptr))
	{
		return false;
	}
	FPDGiftCast Cast;
	Cast.Shape = EPDGiftShape::Fan;
	Cast.Origin = FVector(0.0, 0.0, 100.0);
	Cast.Aim = FVector(400.0, 0.0, 0.0);
	TestFalse(TEXT("A clear ground trace cannot make up for a missing sight source"), CanPlaceAt(*Host, Shooter, Cast));
	UFowComp* const Vision = NewObject<UFowComp>(Host);
	Host->AddInstanceComponent(Vision);
	Vision->RegisterComponent();
	Vision->SetVisionRadius(600.f);
	TestFalse(TEXT("A passive component with a radius is not a sight source"), CanPlaceAt(*Host, Shooter, Cast));
	Vision->SetVisionOwner(Shooter);
	Vision->StartFow(EFowBehaviour::Fow_Active, true);
	TestTrue(TEXT("The real vision component activates in the isolated world"),
		Vision->IsActive() && Vision->GetIsVisionSource() && Vision->GetVisionOwner() == Shooter);
	TestTrue(TEXT("Open ground inside active own vision is allowed"), CanPlaceAt(*Host, Shooter, Cast));
	Vision->SetVisionRadius(399.f);
	TestTrue(TEXT("Out of sight is distinct from range"), CheckPlacement(*Host, Shooter, Cast) == EPDMergeResult::NoSight);
	Vision->SetVisionRadius(600.f);
	FPDGiftCast Raised = Cast;
	Raised.Aim.Z += 30.0;
	TestTrue(TEXT("An airborne click reports invalid ground"), CheckPlacement(*Host, Shooter, Raised) == EPDMergeResult::InvalidGround);
	CheckInfantryEndpoint(*this, Fixture, *Host, Cast);
	return true;
}

namespace PDMergeGiftsTests
{
	AActor* SightedHost(const FHitWorld& Fixture)
	{
		AActor* const Host = Fixture.Spawn<AActor>();
		if (not IsValid(Host) || not Fixture.Wall(FVector(250., 0., -10.), FVector(600., 400., 10.)))
		{
			return nullptr;
		}
		UFowComp* const Vision = NewObject<UFowComp>(Host);
		Host->AddInstanceComponent(Vision);
		Vision->RegisterComponent();
		Vision->SetVisionRadius(800.f);
		Vision->SetVisionOwner(Shooter);
		Vision->StartFow(EFowBehaviour::Fow_Active, true);
		return Host;
	}

	void CheckBurstCover(FAutomationTestBase& Test, const FHitWorld& Fixture, AActor& Host,
		ASquadUnit& Crosser, const FVector& Contact, const FPDMergeSettings& Wire, const bool bOpen)
	{
		const FVector Feet(450., 0., 0.);
		APDMergeGiftsTestSoldier* const Target = Fixture.Soldier(Feet + FVector(0., 0., 90.));
		if (not Test.TestNotNull(TEXT("Burst target across obstruction"), Target))
		{
			return;
		}
		const TStrongObjectPtr<UPDMergeGiftHit> Hit(NewObject<UPDMergeGiftHit>());
		Hit->Init(PayloadForTest(), Shooter, Wire.DamageMultiplier);
		// Isolate the burst from the strand. Even a contact on the far side must respect this cover.
		TArray<FGiftCandidate> Candidates = {MakeCandidate(*Target, Feet, FVector::DistSquared(Feet, Contact))};
		const int32 Hits = Hit->StingPulse(Contact + GroundClearance, Candidates, Wire.MaxVictims,
			[&Host]() { return &Host; }, &Crosser);
		Test.TestEqual(TEXT("Burst contact count"), Hits, bOpen ? 1 : 0);
		Test.TestEqual(TEXT("Actual native HP loss across cover"), Health(*Target) < StartHealth, bOpen);
	}

	void CheckCoverHeight(FAutomationTestBase& Test, const FPDMergeSettings& Wire, const double Height, const bool bOpen)
	{
		FHitWorld Fixture;
		AActor* const Host = SightedHost(Fixture);
		const double Half = Height * .5;
		// A thin vertical kerb at 15 cm and a broad ridge at 80 cm. The pivot starts just below grade as in Paris.
		AActor* const Cover = Fixture.Wall(FVector(180., 0., Half), FVector(Height == 15. ? 1. : 45., 55., Half));
		if (not Test.TestNotNull(TEXT("Cover host"), Host) || not Test.TestNotNull(TEXT("Aim obstacle"), Cover))
		{
			return;
		}
		FPDGiftCast Placement = WireCast();
		for (const EPDGiftShape Shape : {EPDGiftShape::Wire, EPDGiftShape::Fan})
		{
			Placement.Shape = Shape;
			Placement.Origin.Z = Shape == EPDGiftShape::Fan ? 72. : -1.679;
			const EPDMergeResult Expected = bOpen ? EPDMergeResult::Allowed : EPDMergeResult::AimBlocked;
			Test.TestTrue(*FString::Printf(TEXT("Placement shape=%d height=%.1f"), int32(Shape), Height),
				CheckPlacement(*Host, Shooter, Placement) == Expected);
		}

		const FPDGiftCast Strand = WireCast();
		const FVector Feet(450., 200., 0.);
		APDMergeGiftsTestSoldier* const Body = Fixture.Soldier(Feet + FVector(0., 0., 90.));
		// Close to the secondary target, where a ray rising from the contact to its chest can pass over 60 cm.
		AActor* const Across = Fixture.Wall(FVector(450., 55., Half), FVector(65., Height == 80. ? 20. : 3., Half));
		if (not Test.TestNotNull(TEXT("Crossing body"), Body) || not Test.TestNotNull(TEXT("Strand obstacle"), Across))
		{
			return;
		}
		FWireSample Before;
		Before.Seconds = Arms(Strand, Wire) - .05;
		Before.Feet.Add(Body, Feet);
		FWireSample After = Before;
		After.Seconds += .1;
		Test.TestEqual(*FString::Printf(TEXT("Strand contact height=%.1f"), Height),
			FirstCrossing(*Host, Shooter, Strand, Wire, Before, After).IsSet(), bOpen);
		CheckBurstCover(Test, Fixture, *Host, *Body, Feet, Wire, bOpen);
	}

	void CheckHiddenOccupant(FAutomationTestBase& Test, AActor& Host, ASquadUnit& Occupant,
		const FPDGiftCast& Strand, const FPDMergeSettings& Wire)
	{
		const double Armed = Arms(Strand, Wire);
		FWireState State;
		FWireSample Sample = SampleWireSoldiers(Host, Shooter, Strand, Wire, State.Previous(), Armed - .05);
		Test.TestFalse(TEXT("Occupant cannot spring a growing wire"), State.Advance(Host, Shooter, Strand, Wire, Sample).IsSet());
		Sample = SampleWireSoldiers(Host, Shooter, Strand, Wire, State.Previous(), Armed + .05);
		const auto Hit = State.Advance(Host, Shooter, Strand, Wire, Sample);
		if (not Test.TestTrue(TEXT("Eligible occupant triggers on arm despite being hidden"),
			Hit.IsSet() && Hit.GetValue().Soldier.Get() == &Occupant))
		{
			return;
		}
		Test.TestEqual(TEXT("Occupant time is the arming boundary"), Hit.GetValue().Priority.Metric, Armed, .000001);
		Test.TestFalse(TEXT("The occupant cannot spring a spent wire a second time"),
			State.Advance(Host, Shooter, Strand, Wire, Sample).IsSet());
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeGiftsKneeCover, "RTS.PDMerge.Gifts.KneeCover", PDMergeGiftsTests::Flags)

bool FPDMergeGiftsKneeCover::RunTest(const FString& Parameters)
{
	using namespace PDMergeGiftsTests;
	FPDMergeSettings Fan, Wire;
	if (not LoadSettings(*this, Fan, Wire))
	{
		return false;
	}
	for (const double Height : {1.5, 5., 12., 15., 30., 39., 41., 60., 80.})
	{
		CheckCoverHeight(*this, Wire, Height, Height < 40.);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeGiftsAimBodies, "RTS.PDMerge.Gifts.FanBodyEligibility", PDMergeGiftsTests::Flags)

bool FPDMergeGiftsAimBodies::RunTest(const FString& Parameters)
{
	using namespace PDMergeGiftsTests;
	FPDMergeSettings Fan, Wire;
	FHitWorld Fixture;
	AActor* const Host = SightedHost(Fixture);
	APDMergeGiftsTestSoldier* const Hidden = Fixture.Soldier(FVector(120., 0., 90.));
	APDMergeGiftsTestSoldier* const Ally = Fixture.Soldier(FVector(240., 0., 90.), Shooter);
	APDMergeGiftsTestSoldier* const Dying = Fixture.Soldier(FVector(370., 0., 90.));
	if (not LoadSettings(*this, Fan, Wire) || not TestNotNull(TEXT("Host"), Host)
		|| not TestNotNull(TEXT("Hidden"), Hidden) || not TestNotNull(TEXT("Friendly"), Ally)
		|| not TestNotNull(TEXT("Dying"), Dying))
	{
		return false;
	}
	FPDGiftCast Heading = WireCast();
	Heading.Shape = EPDGiftShape::Fan;
	Heading.Origin.Z = 72.;
	Hidden->SetActorHiddenInGame(true);
	Dying->SetUnitDying();
	Ally->GetCapsuleComponent()->SetCollisionResponseToChannel(FRTSPlayerCollision::GetWeaponTraceChannel(Shooter), ECR_Block);
	TestTrue(TEXT("Fan passes the entire line"), CanPlaceAt(*Host, Shooter, Heading));
	TestTrue(TEXT("A dying soldier alone cannot refuse the click"), not CanHit(*Dying, Shooter));
	TestFalse(TEXT("A friendly cannot take damage"), CanHit(*Ally, Shooter));
	TestEqual(TEXT("A heading check never deals damage"), Health(*Hidden), StartHealth);
	// A fog flag by itself is not damage immunity. Exercise the existing untargetable-body rule at release.
	Hidden->SetCanBeDamaged(false);
	TestTrue(TEXT("Even untargetable bodies pass the click"), CanPlaceAt(*Host, Shooter, Heading));
	TestTrue(TEXT("No excluded body enters the Fan pulse"), FindFanCandidates(*Host, Shooter, Heading, Fan).IsEmpty());
	TestTrue(TEXT("All excluded bodies keep their health"),
		Health(*Hidden) == StartHealth && Health(*Ally) == StartHealth && Health(*Dying) == StartHealth);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeGiftsAimParity, "RTS.PDMerge.Gifts.AimRosterParity", PDMergeGiftsTests::Flags)

bool FPDMergeGiftsAimParity::RunTest(const FString& Parameters)
{
	using namespace PDMergeGiftsTests;
	FPDMergeSettings Fan, Wire;
	FHitWorld Fixture;
	AActor* const Host = SightedHost(Fixture);
	APDMergeGiftsTestSoldier* const Occupant = Fixture.Soldier(FVector(450., 0., 90.));
	if (not LoadSettings(*this, Fan, Wire) || not TestNotNull(TEXT("Host"), Host)
		|| not TestNotNull(TEXT("Hidden hostile"), Occupant))
	{
		return false;
	}
	FPDGiftCast Placement = WireCast();
	Occupant->SetActorHiddenInGame(true);
	for (const EPDGiftShape Shape : {EPDGiftShape::Fan, EPDGiftShape::Wire})
	{
		Placement.Shape = Shape;
		Placement.Origin.Z = Shape == EPDGiftShape::Fan ? 72. : 0.;
		// A concealed slot has a physical actor on authority but no colliding puppet on the guest.
		const EPDMergeResult Authority = CheckPlacement(*Host, Shooter, Placement);
		Occupant->SetActorEnableCollision(false);
		const EPDMergeResult Preview = CheckPlacement(*Host, Shooter, Placement);
		Occupant->SetActorEnableCollision(true);
		TestTrue(TEXT("Concealed and omitted bodies agree"), Authority == EPDMergeResult::Allowed && Preview == Authority);
		Occupant->SetActorHiddenInGame(false);
		const EPDMergeResult Visible = CheckPlacement(*Host, Shooter, Placement);
		TestTrue(TEXT("Only a shown soldier on the wire aim blocks"),
			Visible == (Shape == EPDGiftShape::Wire ? EPDMergeResult::AimBlocked : EPDMergeResult::Allowed));
		Occupant->SetActorHiddenInGame(true);
	}
	CheckHiddenOccupant(*this, *Host, *Occupant, Placement, Wire);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeGiftsCoverTest, "RTS.PDMerge.Gifts.NativeCoverArmourPoison", PDMergeGiftsTests::Flags)

bool FPDMergeGiftsCoverTest::RunTest(const FString& Parameters)
{
	using namespace PDMergeGiftsTests;
	FHitWorld Fixture;
	if (not TestNotNull(TEXT("World"), Fixture.Get()))
	{
		return false;
	}
	AActor* const Host = Fixture.Spawn<AActor>();
	const FVector From(0.0, 0.0, 100.0);
	APDMergeGiftsTestSoldier* const Victim = Fixture.Soldier(FVector(400.0, 0.0, 100.0));
	AActor* const Wall = Fixture.Wall(FVector(200.0, 0.0, 100.0), FVector(20.0, 60.0, 120.0));
	UPDPoisonSubsystem* const Poison = Fixture.Get()->GetSubsystem<UPDPoisonSubsystem>();
	if (not TestNotNull(TEXT("Host"), Host) || not TestNotNull(TEXT("Victim"), Victim) ||
		not TestNotNull(TEXT("Wall"), Wall) || not TestNotNull(TEXT("Native poison subsystem"), Poison))
	{
		return false;
	}
	const FWeaponData Payload = PayloadForTest();
	if (not TestTrue(TEXT("Owner Sting data is populated"), Payload.BaseDamage > 0.f && Payload.ArmorPen > 0.f))
	{
		return false;
	}
	FPDMergeSettings Fan;
	FPDMergeSettings Wire;
	if (not LoadSettings(*this, Fan, Wire))
	{
		return false;
	}
	const float DirectDamage = Fan.DamageMultiplier * Payload.BaseDamage;
	const TStrongObjectPtr<UPDMergeGiftHit> Hit(NewObject<UPDMergeGiftHit>());
	Hit->Init(Payload, Shooter, Fan.DamageMultiplier);
	const FVector Centre = Victim->GetActorLocation();
	TestFalse(TEXT("Weapon obstruction blocks line of sight to the click"), HasClearLine(*Host, Shooter, From, Centre, Victim));
	TestTrue(TEXT("Wall blocks a sting"), Hit->Sting(*Host, *Victim, From, Centre) == EPDMergeGiftHit::Miss);
	TestEqual(TEXT("Cover preserves health"), Health(*Victim), StartHealth);
	TestEqual(TEXT("Cover blocks contact poison"), Poison->GetPoisonedCount(), 0);
	Wall->SetActorEnableCollision(false);
	TestTrue(TEXT("Point is visible when the wall is removed"), HasClearLine(*Host, Shooter, From, Centre, Victim));

	UStaticMeshComponent* const Armour = AddArmourMesh(*Victim, Payload.ArmorPen * 2.f);
	if (not TestNotNull(TEXT("Armour mesh"), Armour))
	{
		return false;
	}
	// Keep the soldier targetable. The cube's front face sits 50 cm ahead of the centre.
	Victim->GetCapsuleComponent()->SetCapsuleRadius(30.f);
	FCollisionQueryParams TraceParams(SCENE_QUERY_STAT(PDMergePlateTest), false, Host);
	FRTSPlayerCollision::ApplyWeaponIgnoreMask(TraceParams, Shooter);
	FHitResult PlateHit;
	if (not TestTrue(TEXT("Armoured soldier is still an eligible target"), CanHit(*Victim, Shooter))
		|| not TestTrue(TEXT("Weapon trace hits the plate before the capsule"),
			Fixture.Get()->LineTraceSingleByChannel(PlateHit, From, Centre,
				FRTSPlayerCollision::GetWeaponTraceChannel(Shooter), TraceParams) && PlateHit.GetComponent() == Armour))
	{
		return false;
	}
	TestTrue(TEXT("Weapon penetration rejects the plate"), Hit->Sting(*Host, *Victim, From, Centre) == EPDMergeGiftHit::Armour);
	TestEqual(TEXT("Armour blocks direct damage"), Health(*Victim), StartHealth);
	TestEqual(TEXT("A nonpenetrating contact still applies normal Crawler venom"), Poison->GetPoisonedCount(), 1);

	UArmorCalculation* const Calculation = Victim->FindComponentByClass<UArmorCalculation>();
	TestTrue(TEXT("Thinner plate installed"), Calculation->SetArmorOfPlateType(Armour, EArmorPlate::Plate_Front, Payload.ArmorPen * 0.25f));
	const EPDMergeGiftHit Result = Hit->Sting(*Host, *Victim, From, Centre);
	TestTrue(TEXT("Thin armour lets the same sting through"), Result == EPDMergeGiftHit::Sting);
	TestEqual(TEXT("Native health took the scaled weapon damage"), Health(*Victim), StartHealth - DirectDamage, 0.01f);
	TestEqual(TEXT("Sting applied native poison"), Poison->GetPoisonedCount(), 1);
	TestTrue(TEXT("Second contact still deals direct damage"), Hit->Sting(*Host, *Victim, From, Centre) == EPDMergeGiftHit::Sting);
	TestEqual(TEXT("Two contacts took direct damage twice"), Health(*Victim), StartHealth - 2.f * DirectDamage, 0.01f);
	TestEqual(TEXT("Repeated sting refreshes a single poison record"), Poison->GetPoisonedCount(), 1);
	AddInfo(FString::Printf(TEXT("Health before %.2f after two stings %.2f, hit result %d, poison records %d"),
		StartHealth, Health(*Victim), static_cast<int32>(Result), Poison->GetPoisonedCount()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeGiftsPoisonTest, "RTS.PDMerge.Gifts.NativePoisonRefreshTicks", PDMergeGiftsTests::Flags)

bool FPDMergeGiftsPoisonTest::RunTest(const FString& Parameters)
{
	using namespace PDMergeGiftsTests;
	const TSharedRef<FHitWorld> Fixture = MakeShared<FHitWorld>();
	if (not TestNotNull(TEXT("World"), Fixture->Get()) ||
		not TestNotNull(TEXT("Native poison subsystem"), Fixture->Get()->GetSubsystem<UPDPoisonSubsystem>()))
	{
		return false;
	}
	AActor* const Host = Fixture->Spawn<AActor>();
	APDMergeGiftsTestSoldier* const Victim = Fixture->Soldier(FVector(400.0, 0.0, 100.0));
	if (not TestNotNull(TEXT("Host"), Host) || not TestNotNull(TEXT("Victim"), Victim))
	{
		return false;
	}
	const FWeaponData Payload = PayloadForTest();
	FPDMergeSettings Fan;
	FPDMergeSettings Wire;
	if (not TestTrue(TEXT("Owner Sting data is populated"), Payload.BaseDamage > 0.f) || not LoadSettings(*this, Fan, Wire))
	{
		return false;
	}
	const TStrongObjectPtr<UPDMergeGiftHit> Hit(NewObject<UPDMergeGiftHit>());
	Hit->Init(Payload, Shooter, Wire.DamageMultiplier);
	if (not TestTrue(TEXT("First sting landed"), Hit->Sting(
		*Host, *Victim, FVector(0.0, 0.0, 100.0), Victim->GetActorLocation()) == EPDMergeGiftHit::Sting))
	{
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FPoisonRounds(*this, Fixture, *Host, *Victim, Payload, Wire.DamageMultiplier));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeGiftsCapTest, "RTS.PDMerge.Gifts.NativePulseCapAndAllies", PDMergeGiftsTests::Flags)

bool FPDMergeGiftsCapTest::RunTest(const FString& Parameters)
{
	using namespace PDMergeGiftsTests;
	FHitWorld Fixture;
	if (not TestNotNull(TEXT("World"), Fixture.Get()))
	{
		return false;
	}
	AActor* const Host = Fixture.Spawn<AActor>();
	if (not TestNotNull(TEXT("Host"), Host))
	{
		return false;
	}
	FPDMergeSettings Fan;
	FPDMergeSettings Wire;
	if (not LoadSettings(*this, Fan, Wire))
	{
		return false;
	}
	const int32 Cap = Wire.MaxVictims;
	TestEqual(TEXT("Fan victim cap is six"), Fan.MaxVictims, 6);
	TestEqual(TEXT("Wire victim cap is six"), Cap, 6);
	constexpr double Radius = 300.0;
	const FVector From(0.0, 0.0, 100.0);
	TArray<FGiftCandidate> Candidates;
	TArray<ASquadUnit*> Enemies;
	for (int32 Index = 0; Index <= Cap; ++Index)
	{
		const FVector Direction = FVector::ForwardVector.RotateAngleAxis(Index * 45.0, FVector::UpVector);
		const FVector Position = From + Direction * (Radius + Index * 20.0);
		APDMergeGiftsTestSoldier* const Soldier = Fixture.Soldier(Position);
		if (not TestNotNull(TEXT("Enemy"), Soldier))
		{
			return false;
		}
		Enemies.Add(Soldier);
		const FVector Feet = Position - FVector::UpVector * Soldier->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		Candidates.Insert(MakeCandidate(*Soldier, Feet, FVector::DistSquared2D(From, Position)), 0);
	}
	APDMergeGiftsTestSoldier* const Ally = Fixture.Soldier(FVector(0.0, -Radius, From.Z), Shooter);
	if (not TestNotNull(TEXT("Ally"), Ally))
	{
		return false;
	}
	const FVector AllyFeet = Ally->GetActorLocation() - FVector::UpVector * Ally->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	Candidates.Add(MakeCandidate(*Ally, AllyFeet, 0.0));
	const TStrongObjectPtr<UPDMergeGiftHit> Hit(NewObject<UPDMergeGiftHit>());
	const FWeaponData Payload = PayloadForTest();
	Hit->Init(Payload, Shooter, Wire.DamageMultiplier);
	TestEqual(TEXT("Exactly six bodies receive contacts"), Hit->StingPulse(From, Candidates, Cap, [Host]() { return Host; }), Cap);
	for (int32 Index = 0; Index < Cap; ++Index)
	{
		TestTrue(TEXT("The nearest six received native damage"), Health(*Enemies[Index]) < StartHealth);
	}
	TestEqual(TEXT("The seventh soldier is untouched"), Health(*Enemies.Last()), StartHealth);
	TestEqual(TEXT("The ally neither took damage nor counted toward the cap"), Health(*Ally), StartHealth);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeGiftsRecoveryTest, "RTS.PDMerge.Gifts.MissKeepsTrialAndCooldown", PDMergeGiftsTests::Flags)

bool FPDMergeGiftsRecoveryTest::RunTest(const FString& Parameters)
{
	using namespace PDMergeGiftsTests;
	FPDMergeSettings Fan;
	FPDMergeSettings Settings;
	if (not LoadSettings(*this, Fan, Settings))
	{
		return false;
	}
	PDMerge::Core::FIntake Intake;
	const TStrongObjectPtr<UObject> Pack(NewObject<UDataTable>());
	TArray<TStrongObjectPtr<UObject>> Bodies;
	double Seconds = 1.0;
	const int32 TrialPoints = FMath::CeilToInt(Settings.Capacity * Settings.TrialFraction);
	if (not TestTrue(TEXT("Real ledger accepts the trial meals"),
		FeedTo(Intake, *Pack.Get(), TrialPoints, Settings, Seconds, Bodies)))
	{
		return false;
	}
	FPDGiftCast Cast = WireCast();
	if (not TestTrue(TEXT("A valid placement spends before finding any target"), Intake.TrySpend(Cast, Seconds, Settings)))
	{
		return false;
	}
	const double Expired = Expiry(Cast, Settings);
	const double Ready = Intake.Read(Seconds, Settings).ReadySeconds;
	TestTrue(TEXT("A stale callback cannot clear the field"), not Intake.EndCast(Cast.Serial + 1));
	TestTrue(TEXT("An empty expired wire clears its own field"), Intake.EndCast(Cast.Serial));
	TestTrue(TEXT("A miss keeps the trial consumed"), Intake.CanSpend(Expired, Settings) == EPDMergeResult::Spent);
	TestEqual(TEXT("Resolving the field leaves the original recovery stamp"), Intake.Read(Expired, Settings).ReadySeconds, Ready);
	Seconds = Expired;
	if (not TestTrue(TEXT("Remaining meals complete the graft"),
		FeedTo(Intake, *Pack.Get(), Settings.Capacity, Settings, Seconds, Bodies)))
	{
		return false;
	}
	TestTrue(TEXT("Completion before ready time still cools"), Intake.CanSpend(Seconds, Settings) == EPDMergeResult::Cooling);
	TestTrue(TEXT("Full gift is ready at the original timestamp"), Intake.CanSpend(Ready, Settings) == EPDMergeResult::Allowed);
	return true;
}

#endif
