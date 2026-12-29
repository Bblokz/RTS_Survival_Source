// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailMedBayTestSubsystem.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#if RTS_WITH_MAP_TESTS
// The weapon headers are not self-contained: these engine types must come first.
#include "GameFramework/DamageType.h"
#include "Sound/SoundBase.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/HUD.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/MedBay/ShieldRailMedBayComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/MedBay/ShieldRailMedBayWreck.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailPlayerStart.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBays.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBaysComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailShed.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/RTSEngagementStance/RTSAggroBehaviour.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailMedBayTest, Log, All);

namespace ShieldRailMedBayTest
{
	const FVector2D HeadquartersSite(16796.0, -15808.0);
	// Free ground, far enough from the HQ and from each other.
	const FVector2D FreeSites[] = {FVector2D(7000.0, -15808.0), FVector2D(7000.0, -5500.0)};
	const TCHAR* const Rifles = TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");
	const TCHAR* const Dozen = TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_LargeMixBasic.Rus_Squad_LargeMixBasic_C");
	const TCHAR* const Gunners = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/MaximMG/Rus_TWSquad_Maxim.Rus_TWSquad_Maxim_C");

	constexpr double StartSeconds = 3.0;
	constexpr double BaysSeconds = 240.0;
	constexpr double SquadSeconds = 40.0;
	constexpr double SettleSeconds = 2.0;
	constexpr double ScenarioSeconds = 75.0;
	constexpr double WalkSeconds = 40.0;
	constexpr double CleanSeconds = 3.0;
	constexpr double ActDelay = 0.8;
	constexpr float HurtShare = 0.35f;
	constexpr double ManRadius = 28.0;
	constexpr double ManHeight = 180.0;
	constexpr float Fatal = 1.0e8f;
	// Longer than the squad needs to be under the hood; its HQ and the bay on it are gone long before.
	constexpr double HeadquartersSeconds = 20.0;
	const FVector Arrival(1300.0, 0.0, 0.0);
	const FVector CompanyArrival(1300.0, -900.0, 0.0);
	// Further away than the bay looks for hurt squads.
	const FVector FarAway(2600.0, -900.0, 0.0);
	const FVector CompanyFarAway(2600.0, 600.0, 0.0);

	const FScenario Scenarios[] = {
		{TEXT("ordered in"), Rifles},
		{TEXT("comes by itself"), Rifles, EBay::Player, true},
		{TEXT("twelve men"), Dozen},
		{TEXT("team weapon beside the bay"), Gunners},
		{TEXT("order while it comes"), Rifles, EBay::Player, false, EMoment::Coming, EAct::WalkFront, ECompany::None, false},
		{TEXT("order while the hood closes"), Dozen, EBay::Player, false, EMoment::Closing, EAct::WalkFront, ECompany::None, false},
		{TEXT("order to the front under the hood"), Dozen, EBay::Player, false, EMoment::Healing, EAct::WalkFront, ECompany::None, false},
		{TEXT("order to the side under the hood"), Dozen, EBay::Player, false, EMoment::Healing, EAct::WalkSide, ECompany::None, false},
		{TEXT("order to the back under the hood"), Rifles, EBay::Player, false, EMoment::Healing, EAct::WalkBack, ECompany::None, false},
		{TEXT("order while the hood opens"), Rifles, EBay::Player, false, EMoment::Opening, EAct::WalkFront},
		{TEXT("stop order on the way"), Rifles, EBay::Player, false, EMoment::Coming, EAct::Stop, ECompany::None, false},
		{TEXT("half of the squad dies"), Rifles, EBay::Player, false, EMoment::Healing, EAct::LoseSome},
		{TEXT("the squad dies"), Rifles, EBay::Player, false, EMoment::Healing, EAct::LoseAll, ECompany::None, false},
		{TEXT("strangers walk in"), Rifles, EBay::Player, false, EMoment::Healing, EAct::StrayMen},
		{TEXT("two squads"), Rifles, EBay::Player, false, EMoment::Healing, EAct::None, ECompany::WaitsForItsTurn},
		{TEXT("the waiting squad leaves"), Rifles, EBay::Player, false, EMoment::Healing, EAct::None, ECompany::WaitsAndLeaves},
		{TEXT("bay of the enemy"), Rifles, EBay::Enemy, true},
		{TEXT("order under the hood of the enemy"), Rifles, EBay::Enemy, false, EMoment::Healing, EAct::WalkFront, ECompany::None, false},
		{TEXT("the bay is destroyed"), Dozen, EBay::Player, false, EMoment::Healing, EAct::BayDestroyed, ECompany::None, false},
		{TEXT("a new bay on the wreck"), Rifles},
		{TEXT("the bay is sold"), Rifles, EBay::Player, false, EMoment::Healing, EAct::BaySold, ECompany::None, false},
		{TEXT("on the HQ"), Dozen, EBay::Headquarters},
		{TEXT("two squads on the HQ"), Rifles, EBay::Headquarters, false, EMoment::Healing, EAct::None, ECompany::WaitsForItsTurn},
		{TEXT("team weapon on the HQ"), Gunners, EBay::Headquarters},
		{TEXT("the HQ is destroyed"), Rifles, EBay::Headquarters, false, EMoment::Healing, EAct::HeadquartersDestroyed, ECompany::None, false}
	};

	/** @return What holds a man up: everything solid within a hand's breadth of him. */
	FString GetTouched(const ASquadUnit& Soldier)
	{
		constexpr float Reach = 8.f;
		constexpr float LiftFromGround = 6.f;
		const UCapsuleComponent* Capsule = Soldier.GetCapsuleComponent();
		const FCollisionShape Shape = FCollisionShape::MakeCapsule(
			Capsule->GetScaledCapsuleRadius() + Reach, Capsule->GetScaledCapsuleHalfHeight() + Reach);
		FCollisionQueryParams Query;
		Query.AddIgnoredActor(&Soldier);
		TArray<FOverlapResult> Hits;
		Soldier.GetWorld()->OverlapMultiByObjectType(
			Hits, Capsule->GetComponentLocation() + FVector(0.0, 0.0, LiftFromGround), FQuat::Identity,
			FCollisionObjectQueryParams(ECC_WorldStatic), Shape, Query);
		FString Names;
		for (const FOverlapResult& Hit : Hits)
		{
			Names += FString::Printf(TEXT(" %s.%s"), *GetNameSafe(Hit.GetActor()), *GetNameSafe(Hit.GetComponent()));
		}
		return Names;
	}

	uint8 GetOwner(const EBay Bay)
	{
		return Bay == EBay::Enemy ? 2 : 1;
	}

	FString GetPictureFolder()
	{
		FString Folder;
		FParse::Value(FCommandLine::Get(), TEXT("ShieldRailMedBayShots="), Folder);
		return Folder;
	}

	void Kill(AActor& Actor)
	{
		Actor.TakeDamage(Fatal, FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic), nullptr, nullptr);
	}

	void Hurt(const ASquadController& Squad)
	{
		for (const ASquadUnit* Soldier : ShieldRailMedSquad::GetLiving(Squad))
		{
			UHealthComponent* Health = Soldier->FindComponentByClass<UHealthComponent>();
			Health->SetCurrentHealth(Health->GetMaxHealth() * HurtShare);
		}
	}
}
#endif

bool UShieldRailMedBayTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("ShieldRailMedBayValidate"));
#else
	return false;
#endif
}

TStatId UShieldRailMedBayTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UShieldRailMedBayTestSubsystem, STATGROUP_Tickables);
}

void UShieldRailMedBayTestSubsystem::Tick(float DeltaSeconds)
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay() || M_Step == EStep::Done)
	{
		return;
	}
	if (M_StepStart < 0.0)
	{
		M_StepStart = World->GetTimeSeconds();
	}
	StartGame();
	WatchCanvas();
	TakePictures();
	switch (M_Step)
	{
	case EStep::Start:
		if (GetStepSeconds() >= ShieldRailMedBayTest::StartSeconds)
		{
			SpawnHeadquarters();
		}
		return;
	case EStep::WaitForBays:
		WaitForBays();
		return;
	case EStep::SpawnSquads:
		SpawnSquads();
		return;
	case EStep::WaitForSquads:
		WaitForSquads();
		return;
	case EStep::Watch:
		Watch();
		return;
	case EStep::WalkAway:
		WalkAway();
		return;
	case EStep::CleanUp:
		CleanUp();
		return;
	default:
		return;
	}
#endif
}

#if RTS_WITH_MAP_TESTS
double UShieldRailMedBayTestSubsystem::GetStepSeconds() const
{
	return GetWorld()->GetTimeSeconds() - M_StepStart;
}

void UShieldRailMedBayTestSubsystem::EnterStep(const EStep Step)
{
	M_Step = Step;
	M_StepStart = GetWorld()->GetTimeSeconds();
}

void UShieldRailMedBayTestSubsystem::Check(const bool bIsRight, const FString& What)
{
	M_FaultCount += bIsRight ? 0 : 1;
	UE_LOG(LogShieldRailMedBayTest, Display, TEXT("RTS_SHIELD_RAIL_MEDBAY %s [%s] %s"), bIsRight ? TEXT("ok") : TEXT("FAULT"),
	       M_Step <= EStep::WaitForBays ? TEXT("start") : GetScenario().Name, *What);
}

void UShieldRailMedBayTestSubsystem::StartGame() const
{
	ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	if (not IsValid(Controller))
	{
		return;
	}
	if (UPlayerStartGameControl* Start = Controller->FindComponentByClass<UPlayerStartGameControl>();
		IsValid(Start) && Start->GetIsWaitingForPlayerToStart())
	{
		Start->PlayerStartedGame();
	}
	if (Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
}

const ShieldRailMedBayTest::FScenario& UShieldRailMedBayTestSubsystem::GetScenario() const
{
	return ShieldRailMedBayTest::Scenarios[FMath::Min<int32>(M_Scenario, UE_ARRAY_COUNT(ShieldRailMedBayTest::Scenarios) - 1)];
}

ABuildingExpansion* UShieldRailMedBayTestSubsystem::GetBay() const
{
	return M_Bays[static_cast<int32>(GetScenario().Bay)].Get();
}

UShieldRailMedBayComponent* UShieldRailMedBayTestSubsystem::GetComponent() const
{
	const ABuildingExpansion* Bay = GetBay();
	return IsValid(Bay) ? Bay->FindComponentByClass<UShieldRailMedBayComponent>() : nullptr;
}

FVector UShieldRailMedBayTestSubsystem::GetPlace(const FVector& InBay) const
{
	const ABuildingExpansion* Bay = GetBay();
	if (not IsValid(Bay))
	{
		return FVector::ZeroVector;
	}
	const FVector Place = Bay->GetBuildingMeshComponent()->GetComponentTransform().TransformPositionNoScale(InBay);
	FVector Ground;
	return GlobalAbilityHelpers::TryFindGroundLocation(this, Place, Ground) ? Ground : Place;
}

void UShieldRailMedBayTestSubsystem::SpawnHeadquarters()
{
	using namespace ShieldRailMedBayTest;
	SpawnFreeBay(EBay::Player);
	SpawnFreeBay(EBay::Enemy);
	FVector Ground;
	const bool bHasGround = GlobalAbilityHelpers::TryFindGroundLocation(this, FVector(HeadquartersSite, 0.0), Ground);
	ANomadicVehicle* Headquarters = bHasGround ? ShieldRailPlayerStart::SpawnHeadquarters(*GetWorld(), Ground) : nullptr;
	Check(IsValid(Headquarters), TEXT("the HQ truck is there"));
	M_Headquarters = Headquarters;
	if (IsValid(Headquarters))
	{
		Headquarters->CreateBuildingAtLocation(Ground, FRotator::ZeroRotator, true);
	}
	EnterStep(EStep::WaitForBays);
}

void UShieldRailMedBayTestSubsystem::SpawnFreeBay(const ShieldRailMedBayTest::EBay Bay)
{
	using namespace ShieldRailMedBayTest;
	const FShieldRailHQBayPlace* Place = ShieldRailHQBays::Find(EBuildingExpansionType::BTX_RusRailMedBay);
	UClass* Class = Place != nullptr ? LoadClass<ABuildingExpansion>(nullptr, *Place->GetClassPath()) : nullptr;
	FVector Ground;
	if (IsValid(Class)
		&& GlobalAbilityHelpers::TryFindGroundLocation(this, FVector(FreeSites[static_cast<int32>(Bay)], 0.0), Ground))
	{
		M_Bays[static_cast<int32>(Bay)] = Cast<ABuildingExpansion>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			*GetWorld(), Class, FTransform(Ground), GetOwner(Bay)));
	}
	Check(M_Bays[static_cast<int32>(Bay)].IsValid(), FString::Printf(TEXT("a bay stands at %s"), *Ground.ToCompactString()));
}

void UShieldRailMedBayTestSubsystem::BuildBayOnHeadquarters()
{
	AShieldRailBase* Base = AShieldRailBase::FindForPlayer(GetWorld(), 1);
	if (not IsValid(Base) || not IsValid(Base->GetShed()))
	{
		return;
	}
	TWeakObjectPtr<ABuildingExpansion>& Bay = M_Bays[static_cast<int32>(ShieldRailMedBayTest::EBay::Headquarters)];
	Bay = UShieldRailHQBaysComponent::FindOrAdd(*Base)->StartBay(EBuildingExpansionType::BTX_RusRailMedBay, {});
	if (Bay.IsValid())
	{
		Check(true, FString::Printf(TEXT("the HQ starts its bay after %.0f s"), GetStepSeconds()));
	}
}

void UShieldRailMedBayTestSubsystem::WaitForBays()
{
	if (ANomadicVehicle* Headquarters = M_Headquarters.Get())
	{
		// Nothing is drawn, so its animations never end by themselves.
		Headquarters->ShippingTest_ForceFinishConversionToBuilding();
	}
	const ABuildingExpansion* Bay = M_Bays[static_cast<int32>(ShieldRailMedBayTest::EBay::Headquarters)].Get();
	if (not IsValid(Bay))
	{
		BuildBayOnHeadquarters();
	}
	const UShieldRailMedBayComponent* Component = IsValid(Bay) ? Bay->FindComponentByClass<UShieldRailMedBayComponent>() : nullptr;
	const bool bIsReady = IsValid(Component) && Component->GetRig().GetIsMade();
	if (bIsReady || GetStepSeconds() > ShieldRailMedBayTest::BaysSeconds)
	{
		Check(bIsReady, FString::Printf(TEXT("the HQ has its med bay after %.0f s"), GetStepSeconds()));
		FParse::Value(FCommandLine::Get(), TEXT("ShieldRailMedBayFirst="), M_Scenario);
		EnterStep(EStep::SpawnSquads);
	}
}

ASquadController* UShieldRailMedBayTestSubsystem::SpawnSquad(const TCHAR* Class, const FVector& InBay) const
{
	UClass* SquadClass = LoadClass<ASquadController>(nullptr, Class);
	const FVector Lift(0.0, 0.0, 100.0);
	return IsValid(SquadClass) ? Cast<ASquadController>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*GetWorld(), SquadClass, FTransform(GetPlace(InBay) + Lift), ShieldRailMedBayTest::GetOwner(GetScenario().Bay))) : nullptr;
}

void UShieldRailMedBayTestSubsystem::SpawnSquads()
{
	using namespace ShieldRailMedBayTest;
	if (M_Scenario >= UE_ARRAY_COUNT(Scenarios))
	{
		Finish();
		return;
	}
	if (not IsValid(GetBay()) && GetScenario().Bay != EBay::Headquarters)
	{
		SpawnFreeBay(GetScenario().Bay);
	}
	if (not IsValid(GetBay()))
	{
		Check(false, TEXT("there is a bay"));
		++M_Scenario;
		return;
	}
	bM_HasActed = false;
	bM_HasCome = false;
	bM_HasClosed = false;
	bM_IsBayGone = false;
	M_MomentStart = -1.0;
	M_CutFrames = 0;
	M_ShellFrames = 0;
	M_JumpCount = 0;
	M_LastPlaces.Reset();
	M_LastIntervals.Reset();
	M_Members[0].Squad = SpawnSquad(GetScenario().Squad, Arrival);
	const bool bHasCompany = GetScenario().Company != ECompany::None || GetScenario().Act == EAct::StrayMen;
	M_Members[1].Squad = bHasCompany ? SpawnSquad(Rifles, CompanyArrival) : nullptr;
	PlaceCamera();
	EnterStep(EStep::WaitForSquads);
}

void UShieldRailMedBayTestSubsystem::WaitForSquads()
{
	bool bAreReady = true;
	for (const FMember& Member : M_Members)
	{
		const ASquadController* Squad = Member.Squad.Get();
		bAreReady &= not IsValid(Squad) || Squad->GetIsSquadFullyLoadedAndInitialized();
	}
	const bool bIsLate = GetStepSeconds() > ShieldRailMedBayTest::SquadSeconds;
	const UShieldRailMedBayComponent* Component = GetComponent();
	bAreReady &= M_Members[0].Squad.IsValid() && IsValid(Component) && Component->GetRig().GetIsMade();
	if (bIsLate)
	{
		Check(false, TEXT("its squads are there"));
		EnterStep(EStep::CleanUp);
		return;
	}
	if (bAreReady && GetStepSeconds() > ShieldRailMedBayTest::SettleSeconds)
	{
		OrderSquads();
		EnterStep(EStep::Watch);
	}
}

void UShieldRailMedBayTestSubsystem::OrderSquads()
{
	using namespace ShieldRailMedBayTest;
	UShieldRailMedBayComponent* Component = GetComponent();
	Check(not Component->GetCanServe(*M_Members[0].Squad) && not Component->OrderInto(*M_Members[0].Squad),
	      TEXT("a healthy squad is refused"));
	for (FMember& Member : M_Members)
	{
		ASquadController* Squad = Member.Squad.Get();
		if (not IsValid(Squad))
		{
			continue;
		}
		Member.Men = ShieldRailMedSquad::GetLiving(*Squad).Num();
		Squad->SetAggroStance(ERTSAggroBehaviour::Stance_Aggressive);
		const bool bIsStray = &Member == &M_Members[1] && GetScenario().Act == EAct::StrayMen;
		if (bIsStray)
		{
			continue;
		}
		Hurt(*Squad);
		if (not GetScenario().bComesByItself)
		{
			Check(Component->OrderInto(*Squad), TEXT("a hurt squad is sent in"));
		}
	}
	const UShieldRailMedBayComponent* Other = nullptr;
	const EBay OtherBay = GetScenario().Bay == EBay::Enemy ? EBay::Headquarters : EBay::Enemy;
	if (const ABuildingExpansion* Bay = M_Bays[static_cast<int32>(OtherBay)].Get())
	{
		Other = Bay->FindComponentByClass<UShieldRailMedBayComponent>();
	}
	Check(not IsValid(Other) || not Other->GetCanServe(*M_Members[0].Squad), TEXT("the bay of another player refuses it"));
	CheckClick();
	if (GetScenario().Bay == EBay::Headquarters)
	{
		CheckHeadquartersWay();
	}
}

void UShieldRailMedBayTestSubsystem::CheckClick()
{
	const FTransform Frame = GetBay()->GetBuildingMeshComponent()->GetComponentTransform();
	const FVector Eye = Frame.TransformPositionNoScale(FVector(1350.0, 0.0, 2200.0));
	const FVector Floor = Frame.TransformPositionNoScale(FVector(250.0, 0.0, 0.0));
	FHitResult Hit;
	GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + (Floor - Eye) * 1.1, ECC_Visibility);
	Check(Hit.GetActor() == GetBay(), FString::Printf(TEXT("a click on the floor hits the bay (%s)"), *GetNameSafe(Hit.GetActor())));
}

void UShieldRailMedBayTestSubsystem::CheckHeadquartersWay()
{
	const FVector Bay = GetBay()->GetActorLocation();
	UE_LOG(LogShieldRailMedBayTest, Display, TEXT("RTS_SHIELD_RAIL_MEDBAY bay of the HQ at %s, ground before it %.0f, in it %.0f"),
	       *Bay.ToCompactString(), GetPlace(ShieldRailMedBayTest::Arrival).Z - Bay.Z, GetPlace(FVector::ZeroVector).Z - Bay.Z);
}

bool UShieldRailMedBayTestSubsystem::GetIsMoment() const
{
	using namespace ShieldRailMedBayTest;
	const UShieldRailMedBayComponent* Component = GetComponent();
	if (not IsValid(Component))
	{
		return false;
	}
	const FShieldRailMedCycle& Cycle = Component->GetCycle();
	switch (GetScenario().When)
	{
	case EMoment::Coming:
		return Cycle.GetStage() == EShieldRailMedStage::Coming;
	case EMoment::Closing:
		return Cycle.GetStage() == EShieldRailMedStage::Treating && not Cycle.GetHood().GetIsOpen();
	case EMoment::Healing:
		return Cycle.GetIsHealing() && Cycle.GetHood().GetIsClosed();
	default:
		return Cycle.GetStage() == EShieldRailMedStage::Opening;
	}
}

void UShieldRailMedBayTestSubsystem::Watch()
{
	using namespace ShieldRailMedBayTest;
	const double Now = GetWorld()->GetTimeSeconds();
	const UShieldRailMedBayComponent* Component = GetComponent();
	if (IsValid(Component) && Component->GetIsWorking() && not bM_HasCome)
	{
		bM_HasCome = true;
		for (const ASquadUnit* Soldier : ShieldRailMedSquad::GetLiving(*Component->GetPatient()))
		{
			UE_LOG(LogShieldRailMedBayTest, Display, TEXT("RTS_SHIELD_RAIL_MEDBAY   feet at %s after %.1f s"),
			       *Component->ToBay(Soldier->GetActorLocation() - FVector(0.0, 0.0,
				       Soldier->GetCapsuleComponent()->GetScaledCapsuleHalfHeight())).ToCompactString(), GetStepSeconds());
		}
	}
	bM_HasClosed |= IsValid(Component) && Component->GetCycle().GetHood().GetIsClosed();
	M_MomentStart = GetIsMoment() ? (M_MomentStart < 0.0 ? Now : M_MomentStart) : -1.0;
	if (not bM_HasActed && M_MomentStart >= 0.0 && Now - M_MomentStart >= ActDelay)
	{
		bM_HasActed = true;
		Act();
	}
	if (GetIsOver() || GetStepSeconds() > ScenarioSeconds)
	{
		CheckEnd();
	}
}

void UShieldRailMedBayTestSubsystem::WatchStep(const ASquadUnit& Soldier)
{
	constexpr double FastestWalk = 900.0;
	constexpr double Slack = 60.0;
	const FVector Now = Soldier.GetActorLocation();
	const FVector* Last = M_LastPlaces.Find(&Soldier);
	const FVector Before = Last != nullptr ? *Last : Now;
	M_LastPlaces.Add(&Soldier, Now);

	UCharacterMovementComponent* Movement = Soldier.GetCharacterMovement();
	if (not IsValid(Movement))
	{
		return;
	}
	// Off screen the optimizer lets a soldier move in rare, long steps, and nullrhi draws nobody at all.
	// The step after a long wait comes one frame later, so the wait of the frame before counts too.
	const float NewInterval = Movement->GetComponentTickInterval();
	const double Interval = FMath::Max(NewInterval, M_LastIntervals.FindRef(&Soldier));
	M_LastIntervals.Add(&Soldier, NewInterval);
	// The optimizer sets its interval again on its own updates, so this is repeated every frame.
	Movement->SetComponentTickIntervalAndCooldown(0.f);
	const double Step = FVector::Dist2D(Before, Now);
	if (Step <= FastestWalk * (GetWorld()->GetDeltaSeconds() + Interval) + Slack)
	{
		return;
	}
	// Beside the bay the squads set an unseen, overdue man on his goal; in the bay it would hide that he cannot get in.
	const FVector2D HalfPlace(400.0, 450.0);
	const FBox2D BayPlace(-HalfPlace, HalfPlace);
	const UShieldRailMedBayComponent* Component = GetComponent();
	const bool bIsInBay = IsValid(Component) && (BayPlace.IsInside(FVector2D(Component->ToBay(Before)))
		|| BayPlace.IsInside(FVector2D(Component->ToBay(Now))));
	M_JumpCount += bIsInBay ? 1 : 0;
	UE_LOG(LogShieldRailMedBayTest, Display,
	       TEXT("RTS_SHIELD_RAIL_MEDBAY   %s moved %.0f cm at once, from %s to %s, frame %.3f s, interval %.2f s"),
	       *Soldier.GetName(), Step, *Before.ToCompactString(), *Now.ToCompactString(),
	       GetWorld()->GetDeltaSeconds(), Interval);
}

void UShieldRailMedBayTestSubsystem::WatchCanvas()
{
	using namespace ShieldRailMedBayTest;
	const UShieldRailMedBayComponent* Component = GetComponent();
	if (M_Step != EStep::Watch || not IsValid(Component) || not Component->GetRig().GetIsMade())
	{
		return;
	}
	const double Angle = Component->GetCycle().GetHood().GetAngle();
	for (const FMember& Member : M_Members)
	{
		if (not Member.Squad.IsValid())
		{
			continue;
		}
		for (const ASquadUnit* Soldier : ShieldRailMedSquad::GetLiving(*Member.Squad))
		{
			const float Half = Soldier->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			WatchStep(*Soldier);
			const FVector Foot = Component->ToBay(Soldier->GetActorLocation() - FVector(0.0, 0.0, Half));
			const bool bIsCut = ShieldRailMedHood::GetCuts(Angle, Foot, ManRadius, ManHeight);
			const bool bIsInShell = ShieldRailMedHood::GetShellCuts(Foot, ManRadius, ManHeight);
			if (bIsCut && M_CutFrames == 0)
			{
				UE_LOG(LogShieldRailMedBayTest, Display, TEXT("RTS_SHIELD_RAIL_MEDBAY   canvas at %.0f through a man at %s"),
				       Angle, *Foot.ToCompactString());
			}
			M_CutFrames += bIsCut ? 1 : 0;
			M_ShellFrames += bIsInShell ? 1 : 0;
		}
	}
}

void UShieldRailMedBayTestSubsystem::Act()
{
	using namespace ShieldRailMedBayTest;
	switch (GetScenario().Act)
	{
	case EAct::StrayMen:
		M_Members[1].Squad->MoveToLocation(GetPlace(FVector(260.0, 0.0, 0.0)), true, FRotator::ZeroRotator);
		return;
	case EAct::BayDestroyed:
		bM_IsBayGone = true;
		Kill(*GetBay());
		return;
	case EAct::BaySold:
		bM_IsBayGone = true;
		GetBay()->Destroy();
		return;
	case EAct::HeadquartersDestroyed:
		bM_IsBayGone = true;
		Kill(*M_Headquarters);
		return;
	default:
		break;
	}
	if (GetScenario().Company == ECompany::WaitsAndLeaves)
	{
		Check(GetComponent()->GetWaitingCount() == 1, TEXT("the other squad waits"));
		M_Members[1].Squad->MoveToLocation(GetPlace(CompanyFarAway), true, FRotator::ZeroRotator);
	}
	if (ASquadController* Squad = M_Members[0].Squad.Get())
	{
		ActOnSquad(*Squad);
	}
}

void UShieldRailMedBayTestSubsystem::ActOnSquad(ASquadController& Squad)
{
	using namespace ShieldRailMedBayTest;
	const TArray<ASquadUnit*> Living = ShieldRailMedSquad::GetLiving(Squad);
	switch (GetScenario().Act)
	{
	case EAct::WalkFront:
		Squad.MoveToLocation(GetPlace(FVector(2600.0, 0.0, 0.0)), true, FRotator::ZeroRotator);
		return;
	case EAct::WalkSide:
		Squad.MoveToLocation(GetPlace(FVector(0.0, -2600.0, 0.0)), true, FRotator::ZeroRotator);
		return;
	case EAct::WalkBack:
		Squad.MoveToLocation(GetPlace(FVector(-2600.0, 0.0, 0.0)), true, FRotator::ZeroRotator);
		return;
	case EAct::Stop:
		Squad.StopCommand();
		return;
	case EAct::LoseSome:
	case EAct::LoseAll:
		for (int32 Man = 0; Man < Living.Num(); Man += GetScenario().Act == EAct::LoseSome ? 2 : 1)
		{
			Kill(*Living[Man]);
		}
		return;
	default:
		return;
	}
}

bool UShieldRailMedBayTestSubsystem::GetIsOver() const
{
	using namespace ShieldRailMedBayTest;
	const bool bMustAct = GetScenario().Act != EAct::None || GetScenario().Company == ECompany::WaitsAndLeaves;
	if (bMustAct && not bM_HasActed)
	{
		return false;
	}
	const UShieldRailMedBayComponent* Component = GetComponent();
	if (GetScenario().Act == EAct::HeadquartersDestroyed && RTSFunctionLibrary::RTSIsValid(GetBay()))
	{
		return GetStepSeconds() > HeadquartersSeconds;
	}
	if (bM_IsBayGone || not IsValid(Component))
	{
		return true;
	}
	const bool bIsEmpty = Component->GetPatient() == nullptr && Component->GetWaitingCount() == 0
		&& Component->GetCycle().GetHood().GetIsOpen();
	return bIsEmpty && (bM_HasCome || not GetScenario().bIsHealed);
}

void UShieldRailMedBayTestSubsystem::CheckEnd()
{
	using namespace ShieldRailMedBayTest;
	if (GetStepSeconds() > ScenarioSeconds)
	{
		LogMen();
	}
	Check(GetStepSeconds() <= ScenarioSeconds, FString::Printf(TEXT("over after %.1f s"), GetStepSeconds()));
	Check(M_CutFrames == 0, FString::Printf(TEXT("the canvas goes through nobody (%d frames)"), M_CutFrames));
	Check(M_JumpCount == 0, FString::Printf(TEXT("nobody is set down in the bay (%d)"), M_JumpCount));
	Check(M_ShellFrames == 0, FString::Printf(TEXT("nobody walks through the back (%d frames)"), M_ShellFrames));
	const bool bIsBeside = FCString::Strcmp(GetScenario().Squad, Gunners) == 0;
	Check(not GetScenario().bIsHealed || bM_HasClosed != bIsBeside, TEXT("the hood came down, but not for a gun crew"));
	if (bM_IsBayGone)
	{
		Check(not RTSFunctionLibrary::RTSIsValid(GetBay()), TEXT("the bay is gone"));
		const bool bHasWreck = static_cast<bool>(TActorIterator<AShieldRailMedBayWreck>(GetWorld()));
		Check(bHasWreck == (GetScenario().Act != EAct::BaySold), TEXT("a destroyed bay leaves a wreck, a sold one none"));
	}
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(M_Members); ++Index)
	{
		ASquadController* Squad = M_Members[Index].Squad.Get();
		if (not IsValid(Squad))
		{
			continue;
		}
		const int32 Men = ShieldRailMedSquad::GetLiving(*Squad).Num();
		const bool bIsKilled = GetScenario().Act == EAct::LoseAll || GetScenario().Act == EAct::LoseSome;
		Check(bIsKilled || Men == M_Members[Index].Men, FString::Printf(TEXT("%d of %d men"), Men, M_Members[Index].Men));
		const bool bHasLeft = Index == 1 && GetScenario().Company == ECompany::WaitsAndLeaves;
		Check(ShieldRailMedSquad::GetIsWhole(*Squad) == (GetScenario().bIsHealed && not bHasLeft) || Men == 0,
		      TEXT("healed when it was not interrupted"));
		if (Men > 0)
		{
			const ECommandQueueError Error = Squad->MoveToLocation(
				GetPlace(Index == 0 ? FarAway : CompanyFarAway), true, FRotator::ZeroRotator);
			Check(Error == ECommandQueueError::NoError, TEXT("it takes an order"));
		}
	}
	EnterStep(EStep::WalkAway);
}

void UShieldRailMedBayTestSubsystem::WalkAway()
{
	using namespace ShieldRailMedBayTest;
	constexpr double Near = 900.0;
	const bool bIsLate = GetStepSeconds() > WalkSeconds;
	bool bHaveArrived = true;
	bool bAreNormal = true;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(M_Members); ++Index)
	{
		const ASquadController* Squad = M_Members[Index].Squad.Get();
		if (not IsValid(Squad))
		{
			continue;
		}
		bAreNormal &= not Squad->GetIsAutomaticCoverBlocked()
			&& Squad->GetEngagementStance() == ERTSAggroBehaviour::Stance_Aggressive;
		for (const ASquadUnit* Soldier : ShieldRailMedSquad::GetLiving(*Squad))
		{
			const FVector Goal = Index == 0 ? FarAway : CompanyFarAway;
			// The bay may be gone; its place on the ground is not needed then.
			const FVector Place = IsValid(GetBay()) ? GetPlace(Goal) : Soldier->GetActorLocation();
			bHaveArrived &= FVector::Dist2D(Soldier->GetActorLocation(), Place) < Near;
			bAreNormal &= not Soldier->IsHidden() && Soldier->GetAttachParentActor() == nullptr && Soldier->GetActorEnableCollision();
		}
	}
	constexpr double GoneSeconds = 8.0;
	const bool bIsBayGoneLongEnough = IsValid(GetBay()) || GetStepSeconds() > GoneSeconds;
	if (not bIsLate && not (bHaveArrived && bIsBayGoneLongEnough))
	{
		return;
	}
	if (not bHaveArrived)
	{
		LogMen();
	}
	Check(bHaveArrived, FString::Printf(TEXT("everybody walks away (%.1f s)"), GetStepSeconds()));
	Check(bAreNormal, TEXT("a normal squad: seen, free, cover and stance as before"));
	for (const FMember& Member : M_Members)
	{
		const TArray<ASquadUnit*> Men = Member.Squad.IsValid() ? ShieldRailMedSquad::GetLiving(*Member.Squad) : TArray<ASquadUnit*>();
		for (ASquadUnit* Soldier : Men)
		{
			Kill(*Soldier);
		}
	}
	EnterStep(EStep::CleanUp);
}

void UShieldRailMedBayTestSubsystem::LogMen() const
{
	const UShieldRailMedBayComponent* Component = GetComponent();
	for (const FMember& Member : M_Members)
	{
		const TArray<ASquadUnit*> Men = Member.Squad.IsValid() ? ShieldRailMedSquad::GetLiving(*Member.Squad) : TArray<ASquadUnit*>();
		for (const ASquadUnit* Soldier : Men)
		{
			const FVector Place = IsValid(Component) ? Component->ToBay(Soldier->GetActorLocation()) : Soldier->GetActorLocation();
			UE_LOG(LogShieldRailMedBayTest, Display, TEXT("RTS_SHIELD_RAIL_MEDBAY   man at %s speed %.0f touches%s"),
			       *Place.ToCompactString(), Soldier->GetVelocity().Size(), *ShieldRailMedBayTest::GetTouched(*Soldier));
		}
	}
}

void UShieldRailMedBayTestSubsystem::CleanUp()
{
	if (GetStepSeconds() < ShieldRailMedBayTest::CleanSeconds)
	{
		return;
	}
	M_Members[0] = FMember();
	M_Members[1] = FMember();
	++M_Scenario;
	const bool bIsOnlyOne = FParse::Param(FCommandLine::Get(), TEXT("ShieldRailMedBayOne"));
	M_Scenario = bIsOnlyOne ? UE_ARRAY_COUNT(ShieldRailMedBayTest::Scenarios) : M_Scenario;
	EnterStep(EStep::SpawnSquads);
}

void UShieldRailMedBayTestSubsystem::Finish()
{
	EnterStep(EStep::Done);
	UE_LOG(LogShieldRailMedBayTest, Display, TEXT("RTS_SHIELD_RAIL_MEDBAY RESULT %s faults=%d"),
	       M_FaultCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_FaultCount);
	FPlatformMisc::RequestExit(false, TEXT("ShieldRailMedBayValidate"));
}

void UShieldRailMedBayTestSubsystem::PlaceCamera()
{
	APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	if (not IsValid(Controller))
	{
		return;
	}
	if (not FParse::Param(FCommandLine::Get(), TEXT("ShieldRailMedBayClose")))
	{
		LookAsThePlayer();
		return;
	}
	// From the open side.
	const FVector Look = GetPlace(FVector(100.0, 0.0, 0.0));
	const FVector Eye = GetPlace(FVector::ZeroVector) + GetBay()->GetActorQuat().RotateVector(FVector(1350.0, -700.0, 1500.0));
	ACameraActor* Camera = Cast<ACameraActor>(M_Camera.Get());
	if (not IsValid(Camera))
	{
		Camera = GetWorld()->SpawnActor<ACameraActor>();
		Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
		Camera->GetCameraComponent()->SetFieldOfView(50.f);
		M_Camera = Camera;
	}
	Camera->SetActorLocationAndRotation(Eye, (Look - Eye).Rotation());
	Controller->SetViewTarget(Camera);
	if (AHUD* Hud = Controller->GetHUD())
	{
		Hud->bShowHUD = false;
	}
}

void UShieldRailMedBayTestSubsystem::LookAsThePlayer() const
{
	constexpr float Zoom = 3200.f;
	ACPPController* Player = FRTS_Statics::GetRTSController(GetWorld());
	if (not IsValid(Player) || not IsValid(Player->GetPawn()))
	{
		return;
	}
	Player->SetViewTarget(Player->GetPawn());
	Player->SetCameraMovementDisabled(false);
	Player->FocusCameraOnLocation(GetPlace(FVector(150.0, 0.0, 0.0)));
	if (UPlayerCameraController* Camera = Player->GetValidPlayerCameraController())
	{
		Camera->SetIsEdgeScrollSuppressed(true);
		Camera->SetCustomCameraZoomLevel(Zoom);
	}
}

void UShieldRailMedBayTestSubsystem::TakePictures()
{
	constexpr double Interval = 1.5;
	const FString Folder = ShieldRailMedBayTest::GetPictureFolder();
	const double Now = GetWorld()->GetTimeSeconds();
	if (Folder.IsEmpty() || M_Step != EStep::Watch || Now < M_NextPicture)
	{
		return;
	}
	M_NextPicture = Now + Interval;
	FScreenshotRequest::RequestScreenshot(
		FString::Printf(TEXT("%s/s%02d_%03d.png"), *Folder, M_Scenario, M_PictureCount++), false, false);
}
#endif
