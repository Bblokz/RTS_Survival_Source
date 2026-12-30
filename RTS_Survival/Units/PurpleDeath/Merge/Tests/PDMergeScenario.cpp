#include "PDMergeScenario.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "PDMergeGiftsContinuity.h"
#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/View/PDMergeViewSubsystem.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Orders/PDMergeApproach.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Navigation/PathFollowingComponent.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/PathFollowingComponent/TrackPathFollowingComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeRules.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"
#include "GameFramework/DamageType.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTSMapTests/DamageHooks/DamageMapTestHooks.h"
#include "RTS_Survival/Weapons/Projectile/Tests/ProjectileMapTestHooks.h"
#include "UObject/UnrealType.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeActors.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/PDMerge.h"
#include "RTS_Survival/Units/PurpleDeath/Play/Tests/PDUnitsMapTest.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDQuillWalker.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDQuillTurret.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/Reinforcement/SquadReinforcementComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogPDMergeScenario, Log, All);

namespace PDMergeScenario
{
	// Acceptance fixture for the approved starting table. Fail clearly if testing different tuning.
	constexpr int32 PackSize = 6;
	constexpr int32 Full = PackSize * 2;
	constexpr int32 StopAt = 3;
	constexpr int32 SurplusPackIndex = 2;
	constexpr int32 StoppedSurvivors = PackSize - StopAt;
	constexpr double ExitRadiusCm = 400.0;
	constexpr double TimeoutSeconds = 90.0;
	constexpr double StartupSeconds = 4.0;
	constexpr double HoldSeconds = 2.0;
	constexpr float AimDistanceCm = 450.f;
	constexpr int32 HostSlot = 0;
	constexpr int32 PackSlot = 1;
	constexpr int32 Player = 1;

	// PurpleDeathScript starts its own clock after shader warm-up. Odd cues release play.
	// Even cues verify the exact stage for as long as the camera is taking its views.
	TAutoConsoleVariable<int32> CaptureCue(TEXT("pd.MergeCue"), 0, TEXT("PDMergeScenario capture cue"));

	bool TestReach()
	{
		static const bool bRequested = FParse::Param(FCommandLine::Get(), TEXT("PDMergeReachTest"));
		return bRequested;
	}

	bool IsCapture()
	{
		static const bool bCapture = FParse::Param(FCommandLine::Get(), TEXT("PDMergeShots"));
		return bCapture;
	}

	bool WalkerShots()
	{
		static const bool bRequested = IsCapture() && FParse::Param(FCommandLine::Get(), TEXT("PDMergeWalkerShots"));
		return bRequested;
	}

	bool HoldStage(const int32 HostIndex, const int32 Paid)
	{
		return IsCapture() && CaptureCue.GetValueOnGameThread() <= 2 + HostIndex * 10 + 2 * (Paid / StopAt);
	}

	// Only the spawner instance in this test world gets temporary rows, as in UPDUnitsMapTest.
	void AddMissingRows(ARTSAsyncSpawner* const Spawner)
	{
		constexpr uint8 Crawlers = static_cast<uint8>(ESquadSubtype::Squad_PD_Crawlers);
		bool bAdded = false;
		const auto GetIsMissing = [Spawner](const EAllUnitType Type, const uint8 Subtype)
		{
			return not Spawner->GetHasClassForTrainingOption(FTrainingOption(Type, Subtype));
		};
		const FArrayProperty* const Squads = CastField<FArrayProperty>(
			ARTSAsyncSpawner::StaticClass()->FindPropertyByName(TEXT("SetupGerSquads")));
		const FArrayProperty* const Tanks = CastField<FArrayProperty>(
			ARTSAsyncSpawner::StaticClass()->FindPropertyByName(TEXT("SetupMediumGerVehicles")));
		if (Squads == nullptr || Tanks == nullptr)
		{
			return;
		}
		const auto GetClassAt = [](const TCHAR* const Path)
		{
			return TSoftClassPtr<AActor>(FSoftObjectPath(FString(TEXT("/Game/RTS_Survival/Units/PurpleDeath/")) + Path));
		};
		if (GetIsMissing(EAllUnitType::UNType_Squad, Crawlers))
		{
			bAdded = true;
			UE_LOG(LogPDMergeScenario, Display, TEXT("RTS.PDMerge.Scenario missing spawner Blueprint row, added for this run only: Squad_PD_Crawlers"));
			Squads->ContainerPtrToValuePtr<TArray<FSquadTrainingOptionSetup>>(Spawner)->Add(
				{ESquadSubtype::Squad_PD_Crawlers, GetClassAt(TEXT("Crawler/Squad_PD_Crawlers.Squad_PD_Crawlers_C"))});
		}
		TArray<FTankTrainingOptionSetup>& TankRows = *Tanks->ContainerPtrToValuePtr<TArray<FTankTrainingOptionSetup>>(Spawner);
		const TPair<ETankSubtype, const TCHAR*> OurTanks[] = {
			{ETankSubtype::Tank_PD_Ram, TEXT("Ram/BP_PD_Ram.BP_PD_Ram_C")},
			{ETankSubtype::Tank_PD_QuillWalker, TEXT("QuillWalker/BP_PD_QuillWalker.BP_PD_QuillWalker_C")}};
		for (const TPair<ETankSubtype, const TCHAR*>& Tank : OurTanks)
		{
			if (GetIsMissing(EAllUnitType::UNType_Tank, static_cast<uint8>(Tank.Key)))
			{
				bAdded = true;
				UE_LOG(LogPDMergeScenario, Display, TEXT("RTS.PDMerge.Scenario missing spawner Blueprint row, added for this run only: %s"), Tank.Value);
				TankRows.Add({Tank.Key, GetClassAt(Tank.Value)});
			}
		}
		if (bAdded)
		{
			static_cast<AActor*>(Spawner)->PostInitializeComponents();
		}
	}

	bool Submit(ACPPController& Controller, FRTSPlayerCommand& Command)
	{
		FRTSPlayerCommandResult Result;
		FRTSPlayerCommandRouter::Submit(Controller, Command, Result);
		return Result.PendingId == 0 && Result.NumAccepted == 1;
	}

	bool MovePack(ACPPController& Controller, ASquadController& Pack, const FVector& Destination, const bool bReplace)
	{
		FRTSPlayerCommand Command;
		Command.Type = ERTSPlayerCommandType::MoveUnits;
		Command.SetFlag(RTSPlayerCommandFlags::ResetQueue, bReplace);
		FRTSPlayerCommandUnit& Unit = Command.Units.AddDefaulted_GetRef();
		Unit.Unit.Actor = &Pack;
		return GlobalAbilityHelpers::TryFindGroundLocation(&Pack, Destination, Unit.Location) && Submit(Controller, Command);
	}

	bool MatchesRoster(const ASquadController& Pack, const int32 Count)
	{
		const USquadReinforcementComponent* Places = Pack.FindComponentByClass<USquadReinforcementComponent>();
		return IsValid(Places) && Places->GetExpectedSquadUnitCount() == Count
			&& Pack.GetCurrentAliveSquadUnitCountPure() == Count;
	}

	// Inspect the live component on the host. A loaded mesh asset alone cannot prove it was shown.
	bool CheckGraft(AActor& Host, const int32 Paid)
	{
		const TCHAR* const Expected = Host.IsA<APDQuillWalker>() ? PDMergeView::WalkerGraftMeshPath : PDMergeView::RamGraftMeshPath;
		const USkeletalMeshComponent* const Body = PDMergeView::VisibleBody(Host);
		for (const UStaticMeshComponent* const Part : TInlineComponentArray<UStaticMeshComponent*>(&Host))
		{
			const UStaticMesh* const Mesh = IsValid(Part) ? Part->GetStaticMesh() : nullptr;
			if (not IsValid(Mesh) || Mesh->GetPathName() != Expected)
			{
				continue;
			}
			const double SpanCm = 2. * Part->Bounds.BoxExtent.GetMax();
			const bool bOnBody = IsValid(Body) && Part->GetAttachParent() == Body && Part->GetAttachSocketName() == TEXT("body");
			UE_LOG(LogPDMergeScenario, Display,
				TEXT("RTS.PDMerge.Scenario graft host=%s paid=%d mesh=%s visible=%d registered=%d body=%d spanCm=%.1f"),
				*Host.GetName(), Paid, *Mesh->GetName(), Part->GetVisibleFlag(), Part->IsRegistered(), bOnBody, SpanCm);
			return Part->GetVisibleFlag() && Part->IsRegistered() && bOnBody && SpanCm > 100.;
		}
		UE_LOG(LogPDMergeScenario, Display, TEXT("RTS.PDMerge.Scenario missing graft host=%s paid=%d expected=%s"),
			*Host.GetName(), Paid, Expected);
		return false;
	}

	float Health(const AActor& Host)
	{
		const UHealthComponent* const Component = Host.FindComponentByClass<UHealthComponent>();
		return IsValid(Component) ? Component->GetCurrentHealth() : 0.f;
	}
}

bool UPDMergeScenario::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() && World->GetNetMode() == NM_Standalone
		&& (WantsGiftCapture() || FParse::Param(FCommandLine::Get(), TEXT("PDMergeScenario")));
}

TStatId UPDMergeScenario::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPDMergeScenario, STATGROUP_Tickables);
}

bool UPDMergeScenario::GetIsValidHost() const
{
	return M_Host.IsValid();
}

bool UPDMergeScenario::GetIsValidPack() const
{
	return M_Pack.IsValid();
}

void UPDMergeScenario::Enter(const EPhase Phase)
{
	M_Phase = Phase;
	M_PhaseStart = GetWorld()->GetTimeSeconds();
}

void UPDMergeScenario::ClearEnemies()
{
	constexpr double SweepSeconds = 5.0;
	const bool bFirstSweep = M_NextClearSeconds == 0.0;
	M_NextClearSeconds = GetWorld()->GetTimeSeconds() + SweepSeconds;
	FString Names;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		const URTSComponent* const RTS = It->FindComponentByClass<URTSComponent>();
		// Keep the enemy headquarters alive so the match cannot end during the scenario.
		if (not IsValid(RTS) || RTS->GetOwningPlayer() != RTSPlayers::FirstAIPlayer || It->IsA<ANomadicVehicle>())
		{
			continue;
		}
		if (bFirstSweep)
		{
			Names += TEXT(" ") + It->GetName();
		}
		It->Destroy();
	}
	if (bFirstSweep)
	{
		UE_LOG(LogPDMergeScenario, Display, TEXT("RTS.PDMerge.Scenario cleared enemies%s"), *Names);
	}
}

void UPDMergeScenario::LogShot(const FMapTestShellLaunchReport& Shot)
{
	const AActor* const Gun = Cast<AActor>(Shot.WeaponOwner.Get());
	if (bM_FireIssued && Shot.WeaponName == EWeaponName::PD_Quill)
	{
		const APDQuillWalker* Walker = Cast<APDQuillWalker>(M_Host.Get());
		if (IsValid(Walker) && IsValid(Gun) && Gun == Walker->GetQuillTurret() && Walker->GetIsBraced())
		{
			bM_QuillLaunched = true;
			UE_LOG(LogPDMergeScenario, Display, TEXT("RTS.PDMerge.Scenario Walker braced shot=%u yaw=%.1f"),
				Shot.ShellLaunchId, Gun->GetActorRotation().Yaw);
		}
	}
	UE_LOG(LogPDMergeScenario, Display, TEXT("RTS.PDMerge.Scenario launch=%u causer=%s owner=%d weapon=%d"),
		Shot.ShellLaunchId, *GetNameSafe(Shot.WeaponOwner.Get()), FRTSPlayers::GetOwningPlayerOfActor(Gun),
		static_cast<int32>(Shot.WeaponName));
}

void UPDMergeScenario::LogImpact(const FMapTestArmorHitReport& Hit)
{
	// A lethal shell may invalidate the victim weak pointer before the impact report.
	if (M_HostId == 0 || Hit.HitActorUniqueId != M_HostId || Hit.HealthBefore <= Hit.HealthAfter)
	{
		return;
	}
	M_LastShell = FString::Printf(TEXT("launch=%u gun=%s owner=%d weapon=%d amount=%.2f"), Hit.ShellLaunchId,
		*GetNameSafe(Hit.WeaponOwner.Get()), FRTSPlayers::GetOwningPlayerOfActor(Cast<AActor>(Hit.WeaponOwner.Get())),
		static_cast<int32>(Hit.WeaponName), Hit.HealthBefore - Hit.HealthAfter);
	UE_LOG(LogPDMergeScenario, Display, TEXT("RTS.PDMerge.Scenario impact host=%d %s"), M_HostIndex, *M_LastShell);
}

void UPDMergeScenario::LogHostDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType,
	AController* InstigatedBy, AActor* DamageCauser)
{
	M_LastDamage = FString::Printf(TEXT("causer=%s owner=%d amount=%.2f instigator=%s"),
		*GetNameSafe(DamageCauser), FRTSPlayers::GetOwningPlayerOfActor(DamageCauser), Damage, *GetNameSafe(InstigatedBy));
	UE_LOG(LogPDMergeScenario, Display, TEXT("RTS.PDMerge.Scenario damage %s %s"), *GetNameSafe(DamagedActor), *M_LastDamage);
}

void UPDMergeScenario::LogApplied(const FMapTestDamageReport& Hit)
{
	// AHpPawnMaster calls the health component directly, bypassing AActor's damage delegate.
	if (not GetIsValidHost() || Hit.Victim.Get() != M_Host.Get())
	{
		return;
	}
	M_LastShell.Reset();
	M_LastDamage = FString::Printf(TEXT("causer=%s owner=%d amount=%.2f killed=%d"),
		*GetNameSafe(Hit.AttackingActor.Get()), Hit.AttackingPlayer, Hit.AppliedDamage, Hit.bKilled ? 1 : 0);
	UE_LOG(LogPDMergeScenario, Display, TEXT("RTS.PDMerge.Scenario applied host=%d %s"), M_HostIndex, *M_LastDamage);
}

void UPDMergeScenario::UnbindHost()
{
	if (AActor* const Host = M_Host.Get())
	{
		Host->OnTakeAnyDamage.RemoveDynamic(this, &UPDMergeScenario::LogHostDamage);
	}
	M_HostId = 0;
	M_InitialHealth = 0.f;
	M_LastDamage.Reset();
	M_LastShell.Reset();
}

bool UPDMergeScenario::CheckHostHealth()
{
	const AActor* const Host = M_Host.Get();
	const float Current = IsValid(Host) ? PDMergeScenario::Health(*Host) : 0.f;
	const bool bDead = not IsValid(Host) || Host->IsActorBeingDestroyed() || Current <= 0.f;
	if (not bDead && Current == M_InitialHealth)
	{
		return true;
	}
	const FString Reason = FString::Printf(TEXT("%s %.2f -> %.2f %s %s"),
		bDead ? TEXT("host dead") : TEXT("host health changed"), M_InitialHealth, Current,
		M_LastDamage.IsEmpty() ? TEXT("causer=unknown (no damage event)") : *M_LastDamage, *M_LastShell);
	Finish(*Reason);
	return false;
}

void UPDMergeScenario::Finish(const TCHAR* const Error)
{
	UE_LOG(LogPDMergeScenario, Display,
		TEXT("RTS.PDMerge.Scenario RESULT %s host=%d phase=%d paid=%d reason=%s"),
		Error ? TEXT("FAIL") : TEXT("PASS"), M_HostIndex, static_cast<int32>(M_Phase), M_LastPaid,
		Error ? Error : TEXT("both hosts"));
	UnbindHost();
	FProjectileMapTestHooks::OnShellLaunched().RemoveAll(this);
	FProjectileMapTestHooks::OnArmorHit().RemoveAll(this);
	FDamageMapTestHooks::OnDamageApplied().RemoveAll(this);
	Enter(EPhase::Finished);
	if (APlayerController* const Controller = GetWorld()->GetFirstPlayerController())
	{
		Controller->ConsoleCommand(TEXT("quit"));
	}
}

void UPDMergeScenario::Tick(const float DeltaTime)
{
	if (WantsGiftCapture())
	{
		TickGiftCapture();
		return;
	}
	if (M_Phase == EPhase::Finished || not GetWorld()->HasBegunPlay())
	{
		return;
	}
	if (M_HostId != 0 && not CheckHostHealth())
	{
		return;
	}
	if (M_NextClearSeconds > 0.0 && GetWorld()->GetTimeSeconds() >= M_NextClearSeconds)
	{
		ClearEnemies();
	}
	if (PDMergeScenario::IsCapture())
	{
		const int32 Cue = PDMergeScenario::CaptureCue.GetValueOnGameThread();
		if (Cue == 0)
		{
			// Shader compilation can take longer than the ordinary map timeout.
			M_PhaseStart = GetWorld()->GetTimeSeconds();
			return;
		}
		if (Cue % 2 == 0)
		{
			const int32 Stage = Cue / 2 - 1;
			const int32 Expected = (Stage % 5) * PDMergeScenario::StopAt;
			FPDMergeSnapshot State;
			if (not GetIsValidHost() || not PDMerge::Read(*M_Host.Get(), State))
			{
				Finish(TEXT("snapshot unreadable"));
				return;
			}
			if (Stage / 5 != M_HostIndex || State.Paid != Expected || State.Ripe != Expected || State.FeedEndSeconds != 0.0
				|| State.Cast.Shape != EPDGiftShape::None)
			{
				UE_LOG(LogPDMergeScenario, Error, TEXT("capture cue=%d host=%d paid=%d ripe=%.3f"), Cue,
					M_HostIndex, State.Paid, State.Ripe);
				Finish(TEXT("capture stage missed"));
				return;
			}
		}
	}
	if (GetWorld()->GetTimeSeconds() - M_PhaseStart > PDMergeScenario::TimeoutSeconds)
	{
		Finish(TEXT("phase timeout"));
		return;
	}
	ACPPController* const Controller = FRTS_Statics::GetRTSController(GetWorld());
	if (not IsValid(Controller))
	{
		return;
	}
	if (M_Phase == EPhase::Start)
	{
		Start(*Controller);
		return;
	}
	if (M_Phase == EPhase::Spawning)
	{
		AwaitSpawn(*Controller);
		return;
	}
	if (not GetIsValidHost())
	{
		Finish(TEXT("host dead, causer=unknown (host missing)"));
		return;
	}
	if (M_Phase == EPhase::PlainWalker)
	{
		CheckWalkerMotion(*M_Host.Get());
		return;
	}
	CheckProgress(*Controller, *M_Host.Get());
}

void UPDMergeScenario::Start(ACPPController& Controller)
{
	UPlayerStartGameControl* const StartControl = Controller.FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartControl) && StartControl->GetIsWaitingForPlayerToStart())
	{
		StartControl->PlayerStartedGame();
	}
	if (Controller.GetIsGameOnPause())
	{
		Controller.PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	if (GetWorld()->GetTimeSeconds() >= PDMergeScenario::StartupSeconds)
	{
		M_HostIndex = PDMergeScenario::WalkerShots() ? 1 : 0;
		ClearEnemies();
		FProjectileMapTestHooks::OnShellLaunched().AddUObject(this, &UPDMergeScenario::LogShot);
		FProjectileMapTestHooks::OnArmorHit().AddUObject(this, &UPDMergeScenario::LogImpact);
		FDamageMapTestHooks::OnDamageApplied().AddUObject(this, &UPDMergeScenario::LogApplied);
		Spawn(true);
	}
}

void UPDMergeScenario::Spawn(const bool bHost)
{
	using namespace PDMergeScenario;
	const ETankSubtype Tank = M_HostIndex == 0 ? ETankSubtype::Tank_PD_Ram : ETankSubtype::Tank_PD_QuillWalker;
	const FTrainingOption Option = bHost
		? FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(Tank))
		: FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_PD_Crawlers));
	ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(Spawner))
	{
		Finish(TEXT("missing async spawner"));
		return;
	}
	if (M_Phase == EPhase::Start)
	{
		AddMissingRows(Spawner);
	}
	if (not Spawner->GetHasClassForTrainingOption(Option))
	{
		Finish(TEXT("missing base unit spawn row"));
		return;
	}
	const FVector TestPad(-12145.f, -20000.f, 0.f);
	constexpr float LaneSpacingCm = 3000.f;
	constexpr float ApproachCm = 1600.f;
	FVector Position = TestPad + FVector(M_HostIndex * LaneSpacingCm, bHost ? 0.f : -ApproachCm, 0.f);
	if (M_PackIndex == SurplusPackIndex)
	{
		Position += FVector(ApproachCm, ApproachCm, 0.f);
	}
	const FVector Probe = Position;
	if (not GlobalAbilityHelpers::TryFindGroundLocation(this, Probe, Position))
	{
		Finish(TEXT("test pad has no ground"));
		return;
	}
	Enter(EPhase::Spawning);
	const TWeakObjectPtr<UPDMergeScenario> WeakThis(this);
	const bool bRequested = Spawner->AsyncSpawnOptionAtLocation(Option, Position, this, bHost ? HostSlot : PackSlot,
		[WeakThis](const FTrainingOption&, AActor* const Unit, const int32 Slot)
		{
			if (UPDMergeScenario* const Scenario = WeakThis.Get())
			{
				Scenario->OnSpawned(Unit, Slot);
			}
		}, FRotator(0.f, 90.f, 0.f), Player);
	if (not bRequested)
	{
		Finish(TEXT("base unit spawn request refused"));
	}
}

void UPDMergeScenario::OnSpawned(AActor* const Unit, const int32 Slot)
{
	if (M_Phase != EPhase::Spawning)
	{
		return;
	}
	if (not IsValid(Unit))
	{
		Finish(TEXT("spawn returned no unit"));
		return;
	}
	// This fixture creates permanent units. Use the same initial roster path as training.
	PDMerge::Core::MarkPermanentSpawn(*Unit);
	if (Slot == PDMergeScenario::HostSlot)
	{
		M_Host = Unit;
		M_HostId = Unit->GetUniqueID();
		M_InitialHealth = PDMergeScenario::Health(*Unit);
		Unit->OnTakeAnyDamage.AddDynamic(this, &UPDMergeScenario::LogHostDamage);
		if (M_HostIndex == 1 && M_PlainRemaining < 0. && (not PDMergeScenario::IsCapture() || PDMergeScenario::WalkerShots()))
		{
			Enter(EPhase::PlainWalker);
			return;
		}
		Spawn(false);
		return;
	}
	M_Pack = Cast<ASquadController>(Unit);
	if (not GetIsValidPack())
	{
		Finish(TEXT("spawn failed"));
		return;
	}
	if (PDMergeScenario::TestReach() && M_HostIndex == 1 && M_PackIndex == 0)
	{
		// The pack is intentionally idle during the minute-long probe. Consume its delayed rally
		// here, before OnRTSUnitSpawned can send the idle pack back to the spawn anchor.
		M_Pack->SetSpawnRallyOrder([](ASquadController& ProbePack)
		{
			UE_LOG(LogPDMergeScenario, Display, TEXT("RTS.PDMerge.Scenario Walker probe consumed spawn rally pack=%s command=%s"),
				*ProbePack.GetName(), *UEnum::GetValueAsString(ProbePack.GetActiveCommandID()));
			return true;
		});
	}
}

void UPDMergeScenario::AwaitSpawn(ACPPController& Controller)
{
	if (not GetIsValidHost() || not GetIsValidPack() || not M_Pack->GetIsSquadFullyLoadedAndInitialized())
	{
		return;
	}
	FPDMergeSettings Settings;
	if (not PDMerge::GetSettings(*M_Host.Get(), Settings))
	{
		Finish(TEXT("missing or disabled merge row"));
		return;
	}
	// Both registrations run on the subsystem timer after the base units finish loading.
	if (not IsValid(PDMerge::Core::Component(*M_Host.Get())) || not IsValid(PDMerge::Core::Component(*M_Pack.Get())))
	{
		return;
	}
	const EPDGiftShape Expected = M_HostIndex == 0 ? EPDGiftShape::Fan : EPDGiftShape::Wire;
	if (Settings.Capacity != PDMergeScenario::Full || Settings.Weight != 1 || Settings.Shape != Expected
		|| M_Pack->GetCurrentAliveSquadUnitCountPure() != PDMergeScenario::PackSize)
	{
		Finish(TEXT("wrong starting table or roster"));
		return;
	}
	if (PDMergeScenario::TestReach() && M_HostIndex == 1 && M_PackIndex == 0 && not ProbeWalkerGoal(Settings.GapCm))
	{
		return;
	}
	if (PDMergeScenario::HoldStage(M_HostIndex, M_LastPaid))
	{
		return;
	}
	if (M_PackIndex == PDMergeScenario::SurplusPackIndex)
	{
		const FVector Approach = M_Host->GetActorLocation() + FVector(1000.f, 0.f, 0.f);
		if (not PDMergeScenario::MovePack(Controller, *M_Pack.Get(), Approach, true))
		{
			Finish(TEXT("initial move refused"));
			return;
		}
	}
	Feed(Controller, *M_Host.Get(), *M_Pack.Get());
}

// Separate -PDMergeScenario -PDMergeReachTest run. Keep both ordinary rehearsal clocks unchanged.
bool UPDMergeScenario::ProbeWalkerGoal(const float Gap)
{
	const double Current = GetWorld()->GetTimeSeconds();
	if (Current < M_NextProbe)
	{
		return false;
	}
	AActor& Host = *M_Host.Get();
	const TArray<ASquadUnit*>& Pack = M_Pack->GetSquadUnitsForNetRoster();
	PDMergeApproach::FFootprint Footprint;
	if (Pack.IsEmpty() || not PDMergeApproach::GetFootprint(Host, Footprint))
	{
		Finish(TEXT("no Walker probe footprint or donor"));
		return false;
	}
	ASquadUnit* const Donor = M_ProbeStart < 0. ? Pack[0] : M_ProbeDonor.Get();
	if (not IsValid(Donor) || not IsValid(Donor->GetCapsuleComponent()) || not IsValid(Donor->GetCharacterMovement()))
	{
		Finish(TEXT("Walker probe lost donor or movement"));
		return false;
	}
	UCapsuleComponent& Capsule = *Donor->GetCapsuleComponent();
	UCharacterMovementComponent& Movement = *Donor->GetCharacterMovement();
	const AAIController* AI = Cast<AAIController>(Donor->GetController());
	const UPathFollowingComponent* Path = IsValid(AI) ? AI->GetPathFollowingComponent() : nullptr;
	const auto Describe = [&]()
	{
		return FString::Printf(TEXT("goalDeltaCm=%.2f deltaZ=%.2f velocity=%s grounded=%d rvo=%d path=%s"),
			FVector::Dist2D(Donor->GetActorLocation(), M_ProbeGoal), Donor->GetActorLocation().Z - M_ProbeGoal.Z,
			*Movement.Velocity.ToCompactString(), Movement.IsMovingOnGround(), Movement.bUseRVOAvoidance,
			IsValid(Path) ? *Path->GetStatusDesc() : TEXT("none"));
	};
	if (M_ProbeStart < 0.)
	{
		UPDUnitsMapTest::ShowToEverybody(&Host);
		UPDUnitsMapTest::ShowToEverybody(M_Pack.Get());
		for (USkeletalMeshComponent* Mesh : TInlineComponentArray<USkeletalMeshComponent*>(&Host))
		{
			if (IsValid(Mesh) && Mesh->GetFName() == TEXT("TrackMesh"))
			{
				M_ProbeMesh = Mesh;
				break;
			}
		}
		if (not M_ProbeMesh.IsValid())
		{
			Finish(TEXT("Walker probe missing TrackMesh"));
			return false;
		}
		M_ProbeMesh->SetComponentTickInterval(0.f);
		M_ProbeDonor = Donor;
		const FVector Lane = (Donor->GetActorLocation() - Host.GetActorLocation()).GetSafeNormal2D();
		const double Radius = Capsule.GetScaledCapsuleRadius();
		M_ProbeGoal = Footprint.Goal(Lane, Radius + Gap * 0.5);
		FVector Ground;
		if (not GlobalAbilityHelpers::TryFindGroundLocation(this, M_ProbeGoal, Ground))
		{
			Finish(TEXT("no ground below Walker goal"));
			return false;
		}
		// The spawn capsule can still be dropping. Test the actual standing volume at the destination.
		M_ProbeGoal.Z = Ground.Z + Capsule.GetScaledCapsuleHalfHeight()
			+ 0.5 * (UCharacterMovementComponent::MIN_FLOOR_DIST + UCharacterMovementComponent::MAX_FLOOR_DIST);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PDMergeProbe), false, Donor);
		Params.bIgnoreTouches = true;
		TArray<FOverlapResult> Overlaps;
		GetWorld()->OverlapMultiByChannel(Overlaps, M_ProbeGoal, Capsule.GetComponentQuat(), Capsule.GetCollisionObjectType(),
			Capsule.GetCollisionShape(), Params, FCollisionResponseParams(Capsule.GetCollisionResponseToChannels()));
		for (const FOverlapResult& Hit : Overlaps)
		{
			if (Hit.bBlockingHit)
			{
				Finish(*FString::Printf(TEXT("Walker goal solid %s.%s before placement, displacementCm=0"),
					*GetNameSafe(Hit.GetActor()), *GetNameSafe(Hit.GetComponent())));
				return false;
			}
		}
		const FVector SpawnHeightGoal(M_ProbeGoal.X, M_ProbeGoal.Y, Donor->GetActorLocation().Z);
		const bool bOldBlocked = GetWorld()->OverlapBlockingTestByChannel(SpawnHeightGoal, Capsule.GetComponentQuat(),
			Capsule.GetCollisionObjectType(), Capsule.GetCollisionShape(), Params,
			FCollisionResponseParams(Capsule.GetCollisionResponseToChannels()));
		UE_LOG(LogPDMergeScenario, Display,
			TEXT("RTS.PDMerge.Scenario Walker probe clear goal=%s spawnHeightBlocked=%d spawn %s"),
			*M_ProbeGoal.ToCompactString(), bOldBlocked, *Describe());
		Donor->HoldPDMergePosition();
		Movement.StopMovementImmediately();
		if (not Donor->SetActorLocation(M_ProbeGoal, false, nullptr, ETeleportType::TeleportPhysics))
		{
			Finish(*FString::Printf(TEXT("Walker placement failed %s"), *Describe()));
			return false;
		}
		Movement.bForceNextFloorCheck = true;
		M_ProbeRest = Donor->GetActorLocation();
		M_ProbeStart = Current;
		M_ProbeQuietSince = Current;
		UE_LOG(LogPDMergeScenario, Display, TEXT("RTS.PDMerge.Scenario Walker probe placed %s"), *Describe());
		M_NextProbe = Current + 0.1;
		return false;
	}
	if (not M_ProbeMesh.IsValid())
	{
		Finish(TEXT("Walker probe lost live mesh"));
		return false;
	}
	const FVector Here = Donor->GetActorLocation();
	// The camera optimizer can restore a render-only pose policy during a headless run.
	M_ProbeMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	if (not M_ProbeMesh->IsComponentTickEnabled())
	{
		M_ProbeMesh->SetComponentTickEnabled(true);
	}
	const double Drift = FVector::Dist2D(Here, M_ProbeRest);
	if (M_ProbeSamples == 0)
	{
		// Allow floor finding only before the clock starts. Never move the reference during the minute.
		const bool bIdle = not IsValid(Path) || Path->GetStatus() == EPathFollowingStatus::Idle;
		const bool bStable = Movement.IsMovingOnGround() && Movement.Velocity.IsNearlyZero(1.) && Drift <= 1.;
		if (not bIdle || Current - M_ProbeStart > 5. || FVector::Dist2D(Here, M_ProbeGoal) > Capsule.GetScaledCapsuleRadius())
		{
			Finish(*FString::Printf(TEXT("Walker probe placement unsettled %s"), *Describe()));
			return false;
		}
		if (not bStable)
		{
			UE_LOG(LogPDMergeScenario, Display, TEXT("RTS.PDMerge.Scenario Walker probe settling %s"), *Describe());
			M_ProbeRest = Here;
			M_ProbeQuietSince = Current;
		}
		M_NextProbe = Current + 0.1;
		if (not bStable || Current - M_ProbeQuietSince < 0.5)
		{
			return false;
		}
		M_ProbeRest = Here;
		M_FirstProbeFrame = GFrameCounter;
		M_LastPose = M_ProbeMesh->GetBoneTransformRevisionNumber();
		M_ProbeStart = Current;
		M_NextProbe = Current;
		UE_LOG(LogPDMergeScenario, Display, TEXT("RTS.PDMerge.Scenario Walker probe fixed %s"), *Describe());
	}
	else if (Drift > 1.)
	{
		Finish(*FString::Printf(TEXT("stationary Walker probe displaced %.2f cm %s"), Drift, *Describe()));
		return false;
	}
	const TCHAR* Reason = TEXT("");
	if (not PDMergeApproach::GetContact(*Donor, Host, Footprint.Surface(Here), Gap, Pack, &Reason))
	{
		Finish(*FString::Printf(TEXT("stationary Walker contact failed %s driftCm=%.2f %s"), Reason, Drift, *Describe()));
		return false;
	}
	++M_ProbeSamples;
	const uint32 PoseRevision = M_ProbeMesh->GetBoneTransformRevisionNumber();
	M_LivePoses += PoseRevision != M_LastPose ? 1 : 0;
	M_LastPose = PoseRevision;
	// Once settled, sample once per scenario tick. Do not repay missed timers with duplicate samples.
	if (Current - M_ProbeStart < 60.)
	{
		return false;
	}
	const uint64 Frames = GFrameCounter - M_FirstProbeFrame + 1;
	const FString Coverage = FString::Printf(TEXT("seconds=%.2f frames=%llu samples=%d pose_updates=%d driftCm=%.2f"),
		Current - M_ProbeStart, Frames, M_ProbeSamples, M_LivePoses, Drift);
	UE_LOG(LogPDMergeScenario, Display, TEXT("RTS.PDMerge.Scenario Walker goal %s"), *Coverage);
	// A paused or dormant mesh is not a live-pose test. Allow throttled animation and isolated missed ticks.
	if (uint64(M_ProbeSamples) * 10 < Frames * 9 || M_LivePoses * 10 < M_ProbeSamples)
	{
		Finish(*FString::Printf(TEXT("insufficient Walker coverage %s"), *Coverage));
		return false;
	}
	return true;
}

bool UPDMergeScenario::CheckShove(const FPDMergeSnapshot& State)
{
	if (M_ShoveSerial == 0 && State.FeedEndSeconds == 0. && State.Paid == 0)
	{
		return true;
	}
	if (State.Paid != 0)
	{
		if (State.Paid != 1 || not bM_LostContact || not bM_WalkedBack || not bM_Recovered || M_ProbeDonor.IsValid())
		{
			Finish(TEXT("shoved donor did not walk back and pay"));
			return false;
		}
		UE_LOG(LogPDMergeScenario, Display, TEXT("RTS.PDMerge.Scenario shoved donor returned and paid once"));
		return true;
	}
	if (not M_Front.IsValid() || M_Front != M_ProbeDonor || not GetIsValidPack())
	{
		Finish(TEXT("front changed during shove"));
		return false;
	}
	ASquadUnit& Donor = *M_Front.Get();
	if (M_ShoveSerial == 0)
	{
		M_ShoveSerial = M_Pack->GetIsValidCommandData()->GetCurrentCommandExecutionSerial();
		const FVector Away = (Donor.GetActorLocation() - M_Host->GetActorLocation()).GetSafeNormal2D();
		Donor.AddActorWorldOffset(Away * 420., false, nullptr, ETeleportType::TeleportPhysics);
		return true;
	}
	if (not M_Pack->GetDoesCurrentCommandExecutionMatch(EAbilityID::IdPDMerge, M_ShoveSerial))
	{
		Finish(TEXT("shove replaced the active order"));
		return false;
	}
	bM_LostContact |= not bM_InReach && State.FeedEndSeconds == 0.;
	bM_WalkedBack |= bM_LostContact && Donor.GetVelocity().Size2D() > 10.;
	bM_Recovered |= bM_WalkedBack && bM_InReach && State.FeedEndSeconds > 0.;
	return true;
}

void UPDMergeScenario::Feed(ACPPController& Controller, AActor& Host, ASquadController& Pack)
{
	UPDUnitsMapTest::ShowToEverybody(&Host);
	UPDUnitsMapTest::ShowToEverybody(&Pack);
	const FPDMergeQuote Quote = PDMerge::Quote(Pack, Host);
	const int32 Expected = FMath::Min(Pack.GetCurrentAliveSquadUnitCountPure(), PDMergeScenario::Full - M_LastPaid);
	if (Quote.Result != EPDMergeResult::Allowed || Quote.Offer.Limit != Expected)
	{
		Finish(TEXT("incorrect offer"));
		return;
	}
	M_Goals.Reset();
	M_OrderEnd.Reset();
	for (ASquadUnit* Member : Pack.GetSquadUnitsForNetRoster())
	{
		AAIController* AI = IsValid(Member) ? Cast<AAIController>(Member->GetController()) : nullptr;
		UPathFollowingComponent* Path = IsValid(AI) ? AI->GetPathFollowingComponent() : nullptr;
		if (not IsValid(Path))
		{
			continue;
		}
		const TWeakObjectPtr<ASquadUnit> Identity(Member);
		M_Goals.Add(Identity);
		Path->OnRequestFinished.RemoveAll(this);
		Path->OnRequestFinished.AddWeakLambda(this, [this, Identity](FAIRequestID, const FPathFollowingResult& Result)
		{
			if (FGoalSample* Sample = M_Goals.Find(Identity))
			{
				Sample->LastPath = Result.ToString();
			}
		});
	}
	M_Front.Reset();
	M_Contact = TEXT("none");
	bM_Still = false;
	bM_InReach = false;
	M_NextApproachLog = GetWorld()->GetTimeSeconds() + 1.0;
	FRTSPlayerCommand Command;
	Command.Type = ERTSPlayerCommandType::UnitOrder;
	Command.UnitOrderKind = ERTSUnitOrderKind::PDMerge;
	Command.AbilityId = EAbilityID::IdPDMerge;
	Command.Units.AddDefaulted_GetRef().Unit.Actor = &Pack;
	Command.Target.Actor = &Host;
	Command.MergeOffer = MakeShared<FPDMergeOffer>(Quote.Offer);
	const bool bAppend = M_PackIndex == PDMergeScenario::SurplusPackIndex;
	if (bAppend)
	{
		for (ASquadUnit* Member : Pack.GetSquadUnitsForNetRoster())
		{
			const TWeakObjectPtr<ASquadUnit> Identity(Member);
			if (not Quote.Offer.Members.Contains(Identity))
			{
				M_ExpectedSurvivors.AddUnique(Identity);
			}
		}
		if (M_ExpectedSurvivors.Num() != PDMergeScenario::StoppedSurvivors)
		{
			Finish(TEXT("offer did not isolate three surplus Crawlers"));
			return;
		}
	}
	Command.SetFlag(RTSPlayerCommandFlags::ResetQueue, not bAppend);
	if (not PDMergeScenario::Submit(Controller, Command))
	{
		Finish(TEXT("merge refused by router"));
		return;
	}
	if (bAppend)
	{
		const UPDMergeComponent* Intake = GetIsValidHost() ? PDMerge::Core::Component(Host) : nullptr;
		if (not IsValid(Intake) || not GetIsValidPack() || Pack.GetActiveCommandID() != EAbilityID::IdMove
			|| Intake->ReservedPoints() != 0)
		{
			Finish(TEXT("queued Merge displaced the move or reserved too early"));
			return;
		}
		// Separate the exit from the spawn point, approach lane and the other half-pack.
		M_ExitGoal = Host.GetActorLocation() + FVector(1200.f, 1600.f, 0.f);
		if (not PDMergeScenario::MovePack(Controller, Pack, M_ExitGoal, false))
		{
			Finish(TEXT("exit move refused"));
			return;
		}
	}
	Enter(EPhase::Feeding);
}

void UPDMergeScenario::RecordOrderEnd(const ASquadController& Source, const TCHAR* Reason)
{
	if (&Source == M_Pack.Get() && M_OrderEnd.IsEmpty())
	{
		M_OrderEnd = Reason;
		UE_LOG(LogPDMergeScenario, Display, TEXT("RTS.PDMerge.Scenario host=%d pack=%d end=%s lastContact=%s"),
			M_HostIndex, M_PackIndex, Reason, M_Contact);
	}
}

void UPDMergeScenario::RecordGoal(ASquadUnit& Member, const FVector& Goal, const bool bProjected, const bool bMoving)
{
	if (GetIsValidPack() && M_Pack->GetSquadUnitsForNetRoster().Contains(&Member))
	{
		FGoalSample& Sample = M_Goals.FindOrAdd(&Member);
		Sample.Point = Goal;
		Sample.bHasGoal = true;
		Sample.bProjected = bProjected;
		Sample.bMoving = bMoving;
	}
}

void UPDMergeScenario::RecordContact(ASquadController& Source, ASquadUnit& Member,
	const PDMerge::Core::EContact Verdict, const bool bStill, const bool bInReach)
{
	if (&Source != M_Pack.Get())
	{
		return;
	}
	M_Front = &Member;
	bM_Still = bStill;
	bM_InReach = bInReach;
	using PDMerge::Core::EContact;
	switch (Verdict)
	{
	case EContact::Waiting: M_Contact = TEXT("Waiting"); break;
	case EContact::Feeding: M_Contact = TEXT("Feeding"); break;
	case EContact::Due: M_Contact = TEXT("Due"); break;
	case EContact::CancelSource:
		M_Contact = TEXT("CancelSource");
		RecordOrderEnd(Source, TEXT("damage interruption"));
		break;
	}
}

void UPDMergeScenario::LogApproach(const AActor& Host)
{
	const double Current = GetWorld()->GetTimeSeconds();
	if (Current < M_NextApproachLog)
	{
		return;
	}
	M_NextApproachLog = Current + 1.0;
	const bool bActive = GetIsValidPack() && M_Pack->GetActiveCommandID() == EAbilityID::IdPDMerge;
	const UPDMergeComponent* Intake = PDMerge::Core::Component(Host);
	TArray<FObjectKey> Reserved;
	if (GetIsValidPack() && IsValid(Intake))
	{
		for (const PDMerge::Core::FLease& Lease : Intake->M_Intake.CopyLeases())
		{
			if (Lease.Source == FObjectKey(M_Pack.Get()))
			{
				Reserved = Lease.Members;
				break;
			}
		}
	}
	FString Members;
	ASquadUnit* Nearest = nullptr;
	double Best = TNumericLimits<double>::Max();
	if (GetIsValidPack())
	{
		for (ASquadUnit* Member : M_Pack->GetSquadUnitsForNetRoster())
		{
			if (not IsValid(Member) || not Member->IsUnitAlive())
			{
				continue;
			}
			const double Distance = FVector::Dist2D(Member->GetActorLocation(), Host.GetActorLocation());
			if (Distance < Best)
			{
				Nearest = Member;
				Best = Distance;
			}
			const FGoalSample* Sample = M_Goals.Find(Member);
			const bool bGoal = Sample && Sample->bHasGoal;
			const AAIController* AI = Cast<AAIController>(Member->GetController());
			const UPathFollowingComponent* Path = IsValid(AI) ? AI->GetPathFollowingComponent() : nullptr;
			const int32 Rank = Reserved.IndexOfByKey(FObjectKey(Member));
			const UCharacterMovementComponent* Movement = Member->GetCharacterMovement();
			Members += FString::Printf(
				TEXT(" [%s rank=%d hostCm=%.1f distCm=%.1f speedCms=%.1f grounded=%d goal=%s projected=%d moveAccepted=%d path=%s lastResult=%s]"),
				*Member->GetName(), Rank, Distance, bGoal ? FVector::Dist2D(Member->GetActorLocation(), Sample->Point) : -1.0,
				Member->GetVelocity().Size(), IsValid(Movement) && Movement->IsMovingOnGround(),
				bGoal ? *Sample->Point.ToCompactString() : TEXT("none"), bGoal && Sample->bProjected, bGoal && Sample->bMoving,
				IsValid(Path) ? *Path->GetStatusDesc() : TEXT("none"), Sample ? *Sample->LastPath : TEXT("none"));
		}
	}
	const TCHAR* Order = bActive ? TEXT("feeding order") : !M_OrderEnd.IsEmpty() ? *M_OrderEnd
		: GetIsValidPack() ? TEXT("queued or inactive") : TEXT("pack gone");
	UE_LOG(LogPDMergeScenario, Display,
		TEXT("RTS.PDMerge.Scenario host=%d paid=%d active=%d remaining=%d order=%s hostSpeedCms=%.1f nearest=%s lastFront=%s lastContact=%s bStill=%d bInReach=%d%s"),
		M_HostIndex, M_LastPaid, bActive, Reserved.Num(), Order, Host.GetVelocity().Size(), *GetNameSafe(Nearest),
		*GetNameSafe(M_Front.Get()), M_Contact, bM_Still, bM_InReach, *Members);
}

void UPDMergeScenario::CheckProgress(ACPPController& Controller, AActor& Host)
{
	using namespace PDMergeScenario;
	FPDMergeSnapshot State;
	if (not PDMerge::Read(Host, State))
	{
		Finish(TEXT("snapshot unreadable"));
		return;
	}
	if (State.Paid < M_LastPaid || State.Paid > M_LastPaid + 1 || State.Ripe < M_LastRipe
		|| State.Ripe > State.Paid || State.Paid > Full)
	{
		Finish(TEXT("credit skipped, regressed or exceeded payment"));
		return;
	}
	if (PDMergeScenario::TestReach() && M_HostIndex == 1 && M_LastPaid == 0 && not CheckShove(State))
	{
		return;
	}
	if (State.Paid != M_LastPaid)
	{
		if ((State.Paid == StopAt || State.Paid == Full) && not CheckGraft(Host, State.Paid))
		{
			Finish(*FString::Printf(TEXT("invalid visible body graft at %d/%d"), State.Paid, Full));
			return;
		}
		UE_LOG(LogPDMergeScenario, Display, TEXT("RTS.PDMerge.Scenario host=%d paid=%d ripe=%.2f"),
			M_HostIndex, State.Paid, State.Ripe);
	}
	M_LastPaid = State.Paid;
	if (M_Phase == EPhase::Feeding)
	{
		LogApproach(Host);
	}
	M_LastRipe = State.Ripe;
	if (M_PackIndex == SurplusPackIndex && (not M_StoppedPack.IsValid()
		|| not MatchesRoster(*M_StoppedPack.Get(), StoppedSurvivors) || not GetIsValidPack()
		|| not MatchesRoster(*M_Pack.Get(), PackSize + Full - StoppedSurvivors - State.Paid)))
	{
		Finish(TEXT("surplus survivor count or reinforcement capacity changed"));
		return;
	}
	if (M_Phase == EPhase::Resolving)
	{
		if (State.Cast.Shape != EPDGiftShape::None)
		{
			return;
		}
		if (WalkerShots() || (M_HostIndex == 1 && not IsCapture()))
		{
			CheckWalkerMotion(Host);
			return;
		}
		StartNextHost();
		return;
	}
	if (M_Phase == EPhase::Cooling)
	{
		if (State.ReadySeconds != M_TrialReady)
		{
			Finish(TEXT("completion changed trial cooldown"));
			return;
		}
		if (GetWorld()->GetTimeSeconds() >= M_TrialReady && not HoldStage(M_HostIndex, Full))
		{
			CheckCast(Controller, Host);
		}
		return;
	}
	CheckPack(Controller, Host, State);
}

void UPDMergeScenario::CheckPack(ACPPController& Controller, AActor& Host, const FPDMergeSnapshot& State)
{
	using namespace PDMergeScenario;
	const int32 Remaining = GetIsValidPack() ? M_Pack->GetCurrentAliveSquadUnitCountPure() : 0;
	const int32 LeftBehind = M_PackIndex == SurplusPackIndex ? StoppedSurvivors : 0;
	if (Remaining + State.Paid + LeftBehind != (M_PackIndex + 1) * PackSize
		|| (GetIsValidPack() && not MatchesRoster(*M_Pack.Get(), Remaining)))
	{
		Finish(TEXT("roster and paid total disagree"));
		return;
	}
	if (State.Ripe < PackSize && PDMerge::CanSpend(Host) == EPDMergeResult::Allowed)
	{
		Finish(TEXT("trial unlocked too early"));
		return;
	}
	if (M_ResumeAt > 0.0)
	{
		if (State.Paid != M_PackIndex * PackSize + StopAt || not GetIsValidPack())
		{
			Finish(TEXT("payment after stop"));
			return;
		}
		if (GetWorld()->GetTimeSeconds() >= M_ResumeAt && not HoldStage(M_HostIndex, State.Paid))
		{
			M_ResumeAt = 0.0;
			Feed(Controller, Host, *M_Pack.Get());
		}
		return;
	}
	const bool bRamThreeQuarters = IsCapture() && M_HostIndex == 0 && M_PackIndex == 1
		&& State.Paid == PackSize + StopAt && HoldStage(M_HostIndex, State.Paid);
	if (((not bM_StoppedOnce && State.Paid == StopAt) || bRamThreeQuarters) && GetIsValidPack())
	{
		bM_StoppedOnce = true;
		M_ResumeAt = GetWorld()->GetTimeSeconds() + HoldSeconds;
		RecordOrderEnd(*M_Pack.Get(), TEXT("scenario Stop"));
		(void)M_Pack->StopCommand();
		return;
	}
	// On the Walker, stop a second pack at nine. A fresh six should lose only three.
	if (M_HostIndex == 1 && M_PackIndex == 1 && State.Paid == PackSize + StopAt)
	{
		M_StoppedPack = M_Pack;
		RecordOrderEnd(*M_Pack.Get(), TEXT("scenario Stop"));
		(void)M_Pack->StopCommand();
		M_Pack.Reset();
		++M_PackIndex;
		Spawn(false);
		return;
	}
	if (M_PackIndex == SurplusPackIndex)
	{
		if (State.Paid < Full)
		{
			return;
		}
		bM_SawSurvivorsMove |= M_Pack->GetActiveCommandID() == EAbilityID::IdMove;
		bool bAtExit = true;
		for (const TWeakObjectPtr<ASquadUnit>& Identity : M_ExpectedSurvivors)
		{
			ASquadUnit* const Member = Identity.Get();
			if (not IsValid(Member) || not Member->IsUnitAlive() || not M_Pack->GetSquadUnitsForNetRoster().Contains(Member))
			{
				Finish(TEXT("the surplus roster lost a non-consenting Crawler"));
				return;
			}
			bAtExit &= FVector::DistSquared2D(Member->GetActorLocation(), M_ExitGoal) <= FMath::Square(ExitRadiusCm);
		}
		if (not bM_SawSurvivorsMove || not bAtExit || State.Ripe < Full)
		{
			return;
		}
		UE_LOG(LogPDMergeScenario, Display, TEXT("RTS.PDMerge.Scenario exit survivors=%d"), M_ExpectedSurvivors.Num());
	}
	else if (Remaining > 0 || State.Ripe < State.Paid)
	{
		return;
	}
	if (M_PackIndex != SurplusPackIndex && GetIsValidPack())
	{
		Finish(TEXT("empty controller survived"));
		return;
	}
	if (M_PackIndex == 0)
	{
		if (HoldStage(M_HostIndex, PackSize))
		{
			return;
		}
		CheckCast(Controller, Host);
		return;
	}
	if (GetWorld()->GetTimeSeconds() < M_TrialReady && PDMerge::CanSpend(Host) == EPDMergeResult::Allowed)
	{
		Finish(TEXT("completion reset recovery"));
		return;
	}
	Enter(EPhase::Cooling);
}

void UPDMergeScenario::CheckCast(ACPPController& Controller, AActor& Host)
{
	FRTSPlayerCommand Command;
	Command.Type = ERTSPlayerCommandType::UnitOrder;
	Command.UnitOrderKind = ERTSUnitOrderKind::PDGift;
	Command.AbilityId = EAbilityID::IdPDGift;
	Command.Units.AddDefaulted_GetRef().Unit.Actor = &Host;
	Command.CustomType = PDMerge::Crawler;
	Command.Location = Host.GetActorLocation() + Host.GetActorForwardVector() * PDMergeScenario::AimDistanceCm;
	const FVector Probe = Command.Location;
	if (not GlobalAbilityHelpers::TryFindGroundLocation(this, Probe, Command.Location))
	{
		Finish(TEXT("gift test point has no terrain"));
		return;
	}
	if (not PDMergeGiftsTests::CheckContinuity(Host, [&Controller, &Command]()
	{
		return PDMergeScenario::Submit(Controller, Command);
	}))
	{
		Finish(TEXT("gift refused or native action changed during cast"));
		return;
	}
	FPDMergeSnapshot State;
	if (not CheckHostHealth())
	{
		return;
	}
	if (not PDMerge::Read(Host, State))
	{
		Finish(TEXT("snapshot unreadable"));
		return;
	}
	if (State.ReadySeconds <= GetWorld()->GetTimeSeconds() || State.Cast.Shape == EPDGiftShape::None
		|| PDMerge::CanSpend(Host) == EPDMergeResult::Allowed)
	{
		Finish(TEXT("cast missing or double spend allowed"));
		return;
	}
	if (not State.Cast.Aim.Equals(Command.Location, 0.1))
	{
		Finish(TEXT("gift cast moved away from the submitted command point"));
		return;
	}
	if (PDMergeScenario::IsCapture())
	{
		UE_LOG(LogPDMergeScenario, Display, TEXT("RTS.PDMerge.Scenario gift cue=%d host=%d paid=%d"),
			PDMergeScenario::CaptureCue.GetValueOnGameThread(), M_HostIndex, State.Paid);
	}
	if (M_PackIndex == 0)
	{
		if (not State.bTrialSpent)
		{
			Finish(TEXT("missing trial debit"));
			return;
		}
		M_TrialReady = State.ReadySeconds;
		++M_PackIndex;
		M_Pack.Reset();
		Spawn(false);
		return;
	}
	Enter(EPhase::Resolving);
}

// The ordinary run proves arrival after Tripwire. The film also waits for the real turret to fire.
void UPDMergeScenario::CheckWalkerMotion(AActor& Host)
{
	constexpr double DistanceCm = 2500.;
	constexpr double AllowedDifferenceCm = 100.;
	const bool bControl = M_Phase == EPhase::PlainWalker;
	const bool bFilm = PDMergeScenario::WalkerShots() && not bControl;
	const int32 Cue = PDMergeScenario::CaptureCue.GetValueOnGameThread();
	if (bFilm && Cue < 23)
	{
		return;
	}
	APDQuillWalker* const Walker = Cast<APDQuillWalker>(&Host);
	if (bControl && M_WalkIssuedAt < 0.)
	{
		// Let the unmerged Walker finish its own spawn movement before using the same lane and order.
		FPDMergeSnapshot Initial;
		if (GetWorld()->GetTimeSeconds() - M_PhaseStart < 2. || not IsValid(Walker)
			|| not IsValid(Walker->GetQuillTurret()) || Walker->GetActiveCommandID() != EAbilityID::IdIdle
			|| not PDMerge::Read(Host, Initial))
		{
			return;
		}
		if (Initial.Paid != 0 || Initial.Ripe != 0.f || Initial.Cast.Shape != EPDGiftShape::None)
		{
			Finish(TEXT("plain Walker control already has a graft or cast"));
			return;
		}
	}
	if (not IsValid(Walker) || not IsValid(Walker->GetQuillTurret()))
	{
		Finish(TEXT("Walker or native turret missing"));
		return;
	}
	const AAIController* const AI = Cast<AAIController>(Walker->GetController());
	const UTrackPathFollowingComponent* const Path = IsValid(AI)
		? Cast<UTrackPathFollowingComponent>(AI->GetPathFollowingComponent()) : nullptr;
	const double Now = GetWorld()->GetTimeSeconds();
	const FVector Here = Walker->GetActorLocation();
	const double Speed = Walker->GetVelocity().Size2D();
	const bool bStartMove = M_WalkIssuedAt < 0.;
	if (bStartMove)
	{
		M_WalkStart = M_WalkSample = Here;
		M_WalkIssuedAt = M_WalkSampleAt = M_NextWalkLog = Now;
		const FVector Goal = Here + FVector(0., DistanceCm, 0.);
		if (not GlobalAbilityHelpers::TryFindGroundLocation(this, Goal, M_WalkGoal))
		{
			Finish(TEXT("Walker stride has no ground"));
			return;
		}
	}
	const double Travel = FVector::Dist2D(M_WalkStart, Here);
	const double Remaining = FVector::Dist2D(M_WalkGoal, Here);
	const double Elapsed = Now - M_WalkIssuedAt;
	const auto Describe = [&]()
	{
		return FString::Printf(TEXT("sample=%s t=%.2f position=%s travelCm=%.1f remainingCm=%.1f speedCms=%.1f bestSpeedCms=%.1f ")
			TEXT("bestGroundCms=%.1f brace=%d command=%s path=%s lastEnd=%d throttle=%.2f"),
			bControl ? TEXT("plain") : TEXT("merged"), Elapsed, *Here.ToString(), Travel, Remaining, Speed, M_BestSpeed, M_BestGroundSpeed,
			Walker->GetIsBraced(), *UEnum::GetValueAsString(Walker->GetActiveCommandID()),
			IsValid(Path) ? *Path->GetStatusDesc() : TEXT("missing"),
			IsValid(Path) ? static_cast<int32>(Path->GetVehicleAvoidanceState().LastMoveEnd) : -1,
			IsValid(Path) ? Path->GetLastThrottleInput() : 0.f);
	};
	if (bStartMove)
	{
		UE_LOG(LogPDMergeScenario, Display, TEXT("RTS.PDMerge.Scenario Walker stride start=%s goal=%s before %s"),
			*Here.ToString(), *M_WalkGoal.ToString(), *Describe());
		if (not IsValid(Path) || Walker->MoveToLocation(M_WalkGoal, true, FRotator::ZeroRotator) != ECommandQueueError::NoError)
		{
			Finish(*FString::Printf(TEXT("Walker move refused %s"), *Describe()));
			return;
		}
	}
	if (not bM_Arrived)
	{
		M_BestSpeed = FMath::Max(M_BestSpeed, Speed);
		// Track translation independently of the velocity reported by the vehicle's root.
		if (Now - M_WalkSampleAt >= 0.1)
		{
			M_BestGroundSpeed = FMath::Max(M_BestGroundSpeed, FVector::Dist2D(M_WalkSample, Here) / (Now - M_WalkSampleAt));
			M_WalkSample = Here;
			M_WalkSampleAt = Now;
		}
	}
	if (Now >= M_NextWalkLog)
	{
		UE_LOG(LogPDMergeScenario, Display, TEXT("RTS.PDMerge.Scenario Walker motion %s"), *Describe());
		M_NextWalkLog = Now + 1.;
	}
	if (not bM_Arrived)
	{
		bM_SawWalkerPath |= IsValid(Path) && Path->GetStatus() == EPathFollowingStatus::Moving;
		const bool bSettled = bM_SawWalkerPath && IsValid(Path) && Path->GetStatus() == EPathFollowingStatus::Idle
			&& Walker->GetActiveCommandID() == EAbilityID::IdIdle && Speed < 10.;
		if (not bSettled)
		{
			if (Elapsed >= 45. || (bFilm && Cue >= 27))
			{
				Finish(*FString::Printf(TEXT("Walker did not finish its move %s"), *Describe()));
			}
			return;
		}
		if (Path->GetVehicleAvoidanceState().LastMoveEnd != EVehicleMoveEnd::Arrived || Travel < 500.)
		{
			Finish(*FString::Printf(TEXT("Walker path did not succeed %s"), *Describe()));
			return;
		}
		if (bControl)
		{
			M_PlainRemaining = Remaining;
			UE_LOG(LogPDMergeScenario, Display, TEXT("RTS.PDMerge.Scenario Walker control arrived %s"), *Describe());
			// Remove only the test control. Spawn the real recipient on the identical pad with the same yaw.
			UnbindHost();
			M_Host.Reset();
			M_WalkIssuedAt = -1.;
			M_BestSpeed = M_BestGroundSpeed = 0.;
			bM_SawWalkerPath = false;
			if (not Walker->Destroy())
			{
				Finish(TEXT("Walker control did not vacate comparison lane"));
				return;
			}
			Spawn(true);
			return;
		}
		const double Difference = Remaining - M_PlainRemaining;
		UE_LOG(LogPDMergeScenario, Display,
			TEXT("RTS.PDMerge.Scenario Walker comparison plainRemainingCm=%.2f mergedRemainingCm=%.2f differenceCm=%.2f"),
			M_PlainRemaining, Remaining, Difference);
		if (M_PlainRemaining < 0. || Difference >= AllowedDifferenceCm
			|| Travel < DistanceCm - (M_PlainRemaining + AllowedDifferenceCm))
		{
			Finish(*FString::Printf(TEXT("Walker regressed after Tripwire plainRemainingCm=%.2f %s"), M_PlainRemaining, *Describe()));
			return;
		}
		bM_Arrived = true;
		UE_LOG(LogPDMergeScenario, Display, TEXT("RTS.PDMerge.Scenario Walker arrived after full Tripwire %s"), *Describe());
		if (not bFilm)
		{
			Finish();
			return;
		}
	}
	if (Cue < 25)
	{
		return;
	}
	if (not bM_FireIssued)
	{
		// Aim across the chassis and beyond the turret's dead zone.
		const FVector Probe = Here + FVector(-2600., 1500., 0.);
		FVector AimPoint;
		bM_FireIssued = true;
		if (not GlobalAbilityHelpers::TryFindGroundLocation(this, Probe, AimPoint)
			|| Walker->AttackGround(AimPoint, true) != ECommandQueueError::NoError)
		{
			Finish(*FString::Printf(TEXT("Walker film attack ground refused %s"), *Describe()));
			return;
		}
		UE_LOG(LogPDMergeScenario, Display, TEXT("RTS.PDMerge.Scenario Walker travelled=%.1f stop=%s aim=%s"),
			Travel, *Here.ToString(), *AimPoint.ToString());
		return;
	}
	if (Cue >= 27)
	{
		Finish(bM_QuillLaunched ? nullptr : *FString::Printf(TEXT("Walker film missed braced quill launch %s"), *Describe()));
	}
}

void UPDMergeScenario::StartNextHost()
{
	if (M_HostIndex > 0)
	{
		Finish();
		return;
	}
	UnbindHost();
	++M_HostIndex;
	M_Host.Reset();
	M_Pack.Reset();
	M_PackIndex = 0;
	M_LastPaid = 0;
	M_LastRipe = 0.f;
	bM_StoppedOnce = false;
	Spawn(true);
}

#else
void UPDMergeScenario::LogHostDamage(AActor*, float, const UDamageType*, AController*, AActor*) {}
bool UPDMergeScenario::ShouldCreateSubsystem(UObject* Outer) const { return false; }
void UPDMergeScenario::Tick(float DeltaTime) {}
TStatId UPDMergeScenario::GetStatId() const { return TStatId(); }
#endif
