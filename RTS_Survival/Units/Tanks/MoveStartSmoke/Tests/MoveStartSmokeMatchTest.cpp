// Copyright (C) Bas Blokzijl - All rights reserved.

#include "MoveStartSmokeMatchTest.h"

#if RTS_WITH_MAP_TESTS && WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "RenderTimer.h"
#include "RHI.h"
#include "RHIStats.h"
#include "ShaderCompiler.h"
#include "UnrealClient.h"
#include "RTS_Survival/Environment/GroundSurface/RTSGroundSurfaceSettings.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowType.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeClientTracks.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/Tests/GrenadeTestHelpers.h"
#include "RTS_Survival/Units/Tanks/MoveStartSmoke/MoveStartSmoke.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

// Reuse the production decisions in NullRHI, where no render component is allocated.
namespace MoveStartSmoke
{
	MoveStartSmokeRules::FVisibility Visibility(ATrackedTankMaster& Vehicle);
	MoveStartSmokeRules::FPlacement Placement(const USkeletalMeshComponent& Mesh);
	bool Ground(const USkeletalMeshComponent& Mesh, const MoveStartSmokeRules::FPlacement& Hull,
		const FTransform& Pose, double Side, FTransform& OutTransform);
}

/** @brief A camera and a simultaneous order to a contiguous part of the parked fleet. */
struct FMoveSmokeTake
{
	const TCHAR* Name;
	int32 First;
	int32 Count;
	int32 Trial;
	int32 Metres;
	EGroundSurfaceType Tint = EGroundSurfaceType::Sand;
};

namespace MoveStartSmokeMatchTest
{
	constexpr int32 Panzer = 0;
	constexpr int32 Slope = 2;
	constexpr int32 Enemy = 4;
	constexpr int32 Fleet = 5;
	constexpr int32 Platoon = 12;
	constexpr int32 Stress = 30;
	constexpr int32 Off = -1;
	constexpr int32 TrialA = 0;
	constexpr int32 TrialB = 1;
	constexpr int32 TrialC = 2;
	constexpr int32 Fogged = 0;
	constexpr int32 Revealed = 1;
	constexpr int32 Fps = 20;
	constexpr int32 AimFrames = 3 * Fps;
	constexpr int32 DispatchFrames = 8;
	constexpr int32 ActiveFrame = 7;
	constexpr int32 LostFrame = 10;
	constexpr int32 RegainedFrame = 15;
	constexpr int32 CompleteFrame = 50;
	constexpr int32 ReclaimedFrame = 56 + DispatchFrames;
	constexpr int32 FirstSample = 4;
	constexpr int32 LastSample = 21;
	constexpr double Milliseconds = 1000.;
	constexpr double BudgetSeconds = 80.;
	constexpr double BootSeconds = 6.;
	constexpr int32 SettleFrames = 5 * Fps;
	constexpr double ContactTolerance = 3.;
	constexpr double CameraPitch = -50.;
	constexpr double TraceHeight = 20000.;
	constexpr double Lane = 550.;
	constexpr double Row = 950.;
	constexpr double Lift = 40.;
	constexpr int32 Pair = 2;
	constexpr int32 FleetColumns = 10;
	constexpr int32 GroupColumns = 6;

	// None is the snow preview. The map itself stays sand throughout.
	constexpr FMoveSmokeTake Takes[] =
	{
		{TEXT("Off_20"), Panzer, Pair, Off, 20},
		{TEXT("Off_8"), Panzer, Pair, Off, 8},
		{TEXT("A_20"), Panzer, Pair, TrialA, 20},
		{TEXT("A_8"), Panzer, Pair, TrialA, 8},
		{TEXT("A_grass"), Panzer, Pair, TrialA, 20, EGroundSurfaceType::Grass},
		{TEXT("A_snow"), Panzer, Pair, TrialA, 20, EGroundSurfaceType::None},
		{TEXT("B_20"), Panzer, Pair, TrialB, 20},
		{TEXT("B_8"), Panzer, Pair, TrialB, 8},
		{TEXT("B_grass"), Panzer, Pair, TrialB, 20, EGroundSurfaceType::Grass},
		{TEXT("B_snow"), Panzer, Pair, TrialB, 20, EGroundSurfaceType::None},
		{TEXT("C_20"), Panzer, Pair, TrialC, 20},
		{TEXT("C_8"), Panzer, Pair, TrialC, 8},
		{TEXT("C_grass"), Panzer, Pair, TrialC, 20, EGroundSurfaceType::Grass},
		{TEXT("C_snow"), Panzer, Pair, TrialC, 20, EGroundSurfaceType::None},
		{TEXT("Slope"), Slope, Pair, TrialB, 20},
		{TEXT("Unseen"), Enemy, 1, Fogged, 20},
		{TEXT("Seen"), Enemy, 1, Revealed, 20},
		{TEXT("Group"), Fleet, Platoon, TrialB, 35},
		{TEXT("Baseline"), Fleet, Stress, Off, 35},
		{TEXT("Cost"), Fleet, Stress, TrialB, 35}
	};

	IConsoleVariable* Switch()
	{
		return IConsoleManager::Get().FindConsoleVariable(TEXT("rts.MoveStartSmoke"));
	}

	FLinearColor Tint(const EGroundSurfaceType Surface)
	{
		const auto* Definition = URTSGroundSurfaceSettings::Get()->FindSurfaceDefinition(Surface);
		if (Surface == EGroundSurfaceType::None || not Definition)
		{
			return FLinearColor(1.35f, 1.48f, 1.60f, 0.90f);
		}
		FLinearColor Color = Definition->SmokeLook.SmokeTint;
		Color.A = Definition->SmokeLook.SmokeOpacity;
		return Color;
	}

	FVector Site(const int32 Index)
	{
		constexpr double FlatY = 25000.;
		constexpr double Separation = 17000.;
		if (Index == Enemy)
		{
			return FVector(Separation, FlatY, 0.);
		}
		if (Index >= Fleet)
		{
			const int32 Slot = Index - Fleet;
			return FVector(-Separation - Row * (Slot / FleetColumns), FlatY + Lane * (Slot % FleetColumns), 0.);
		}
		const FVector Center = Index >= Slope ? FVector(9200., -6100., 0.) : FVector(0., FlatY, 0.);
		return Center + FVector::RightVector * Lane * (Index % Pair - 0.5);
	}

	ATrackedTankMaster* Spawn(UWorld& World, const int32 Index, UClass* Class)
	{
		const FVector XY = Site(Index);
		const FVector Up = FVector::UpVector * TraceHeight;
		FHitResult Hit;
		if (not Class || not World.LineTraceSingleByChannel(Hit, XY + Up, XY - Up, COLLISION_TRACE_LANDSCAPE))
		{
			return nullptr;
		}
		const FQuat Facing = FRotationMatrix::MakeFromZX(Hit.ImpactNormal, FVector::ForwardVector).ToQuat();
		const uint8 Owner = Index == Enemy ? RTSPlayers::FirstAIPlayer : RTSPlayers::HumanPlayer;
		const FTransform Pose(Facing, Hit.ImpactPoint + FVector::UpVector * Lift);
		return Cast<ATrackedTankMaster>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(World, Class, Pose, Owner));
	}

	void Halt(ATrackedTankMaster& Vehicle)
	{
		Vehicle.StopCommand();
		if (auto* Mesh = Vehicle.GetTankMesh(); IsValid(Mesh) && Mesh->IsSimulatingPhysics())
		{
			Mesh->SetPhysicsLinearVelocity(FVector::ZeroVector);
			Mesh->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
		}
	}

	void ClearDrivingDust(ATrackedTankMaster& Vehicle)
	{
		static const FName DrivingDust(TEXT("NS_Track_Smokes"));
		TInlineComponentArray<UNiagaraComponent*> Effects(&Vehicle);
		for (auto* Effect : Effects)
		{
			if (IsValid(Effect) && IsValid(Effect->GetAsset()) && Effect->GetAsset()->GetFName() == DrivingDust)
			{
				Effect->DeactivateImmediate();
			}
		}
	}

	void AddMove(ATrackedTankMaster& Vehicle, FRTSPlayerCommand& Command)
	{
		constexpr double Distance = 2400.;
		auto& Order = Command.Units.AddDefaulted_GetRef();
		Order.Unit.Actor = &Vehicle;
		Order.Location = Vehicle.GetActorLocation() + FVector::ForwardVector * Distance;
		Order.Rotation = FRotator::ZeroRotator;
		Command.Location = Order.Location;
	}
}

bool UMoveStartSmokeMatchTest::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("RTSMoveStartSmokeTest"));
}

void UMoveStartSmokeMatchTest::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	bM_Lan = FParse::Param(FCommandLine::Get(), TEXT("RTSMatch"));
	UMoveStartSmoke::ObserveStart = [Weak = TWeakObjectPtr<UMoveStartSmokeMatchTest>(this)](const ATrackedTankMaster& Unit)
	{
		if (auto* Test = Weak.Get(); Test && Unit.GetWorld() == Test->GetWorld())
		{
			Test->Observe(Unit);
		}
	};
	if (bM_Lan)
	{
		return;
	}
	M_Boot = FPlatformTime::Seconds();
	RTSFunctionLibrary::PushModalDialogSuppression();
	M_OriginalSystem = GetDefault<URTSMoveStartSmokeSettings>()->System;
	M_OriginalCVar = MoveStartSmokeMatchTest::Switch()->GetInt();
	MoveStartSmokeMatchTest::Switch()->Set(0, ECVF_SetByCode);
	FParse::Value(FCommandLine::Get(), TEXT("SmokeOut="), M_Output);
	TArray<AActor*> ShowTanks;
	UGameplayStatics::GetAllActorsWithTag(&World, TEXT("RunningGearShow"), ShowTanks);
	for (auto* Tank : ShowTanks)
	{
		Tank->Destroy();
	}
}

void UMoveStartSmokeMatchTest::Deinitialize()
{
	if (M_Boot > 0.)
	{
		GetMutableDefault<URTSMoveStartSmokeSettings>()->System = M_OriginalSystem;
		MoveStartSmokeMatchTest::Switch()->Set(M_OriginalCVar, ECVF_SetByCode);
		UMoveStartSmoke::TestTint.Reset();
		RTSFunctionLibrary::PopModalDialogSuppression();
	}
	UMoveStartSmoke::ObserveStart = nullptr;
	Super::Deinitialize();
}

void UMoveStartSmokeMatchTest::Observe(const ATrackedTankMaster& Vehicle)
{
	if (not bM_Lan)
	{
		M_Observed.Add(FObjectKey(&Vehicle));
		++M_Events;
		return;
	}
	if (GetWorld()->GetNetMode() != NM_Client && M_LanEnemies.IsEmpty() && not M_LanHandle.IsValid())
	{
		constexpr float SettleSeconds = 6.f;
		GetWorld()->GetTimerManager().SetTimer(M_LanHandle, this, &UMoveStartSmokeMatchTest::SpawnLanEnemies, SettleSeconds, false);
	}
	// IsUnitAlive is non-const in this engine. Only read the same presentation decision the renderer uses.
	const bool bShown = MoveStartSmoke::Visibility(const_cast<ATrackedTankMaster&>(Vehicle)).AllowsSmoke();
	UE_LOG(LogTemp, Display, TEXT("MOVE_SMOKE_LAN side=%s id=%llu time=%.4f owner=%d %s"),
		GetWorld()->GetNetMode() == NM_Client ? TEXT("guest") : TEXT("host"), RTSNetSmoke::GetNetIdOfActor(*GetWorld(), Vehicle),
		FPlatformTime::Seconds(), FRTSPlayers::GetOwningPlayerOfActor(&Vehicle), bShown ? TEXT("shown") : TEXT("not shown"));
}

void UMoveStartSmokeMatchTest::SpawnLanEnemies()
{
	using namespace MoveStartSmokeMatchTest;
	constexpr float VisionSeconds = 8.f;
	UClass* const Class = LoadClass<ATrackedTankMaster>(nullptr,
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C"));
	for (const FVector& Place : {FVector(5500., 0., 0.), FVector(33000., -33000., 0.)})
	{
		const FVector Up = FVector::UpVector * TraceHeight;
		FHitResult Hit;
		if (not Class || not GetWorld()->LineTraceSingleByChannel(Hit, Place + Up, Place - Up, COLLISION_TRACE_LANDSCAPE))
		{
			continue;
		}
		const FTransform Pose(FRotator::ZeroRotator, Hit.ImpactPoint + FVector::UpVector * Lift);
		M_LanEnemies.Add(Cast<ATrackedTankMaster>(
			FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*GetWorld(), Class, Pose, RTSPlayers::MatchEnemy)));
	}
	GetWorld()->GetTimerManager().SetTimer(M_LanHandle, this, &UMoveStartSmokeMatchTest::OrderLanEnemies, VisionSeconds, true);
}

void UMoveStartSmokeMatchTest::OrderLanEnemies()
{
	constexpr double Distance = 1500.;
	for (int32 Index = 0; Index < M_LanEnemies.Num(); ++Index)
	{
		if (auto* const Enemy = M_LanEnemies[Index].Get())
		{
			UE_LOG(LogTemp, Display, TEXT("MOVE_SMOKE_LAN_ENEMY %s id=%llu"), Index == 0 ? TEXT("near") : TEXT("far"),
				RTSNetSmoke::GetNetIdOfActor(*GetWorld(), *Enemy));
			const FVector Goal = Enemy->GetActorLocation() + Enemy->GetActorForwardVector() * Distance;
			Enemy->MoveToLocation(Goal, true, FRotator::ZeroRotator, false);
		}
	}
}

const FMoveSmokeTake& UMoveStartSmokeMatchTest::Current() const
{
	return *M_Plan[M_Take];
}

void UMoveStartSmokeMatchTest::Check(const bool bPass, const TCHAR* What)
{
	M_Errors += int32(not bPass);
	UE_LOG(LogTemp, Display, TEXT("MOVE_SMOKE %s %s %s"), bPass ? TEXT("PASS") : TEXT("FAIL"),
		M_Plan.IsValidIndex(M_Take) ? Current().Name : TEXT("setup"), What);
}

void UMoveStartSmokeMatchTest::Finish()
{
	bM_Done = true;
	UE_LOG(LogTemp, Display, TEXT("MOVE_SMOKE RESULT %s errors=%d elapsed=%.2fs"),
		M_Errors ? TEXT("FAIL") : TEXT("PASS"), M_Errors, FPlatformTime::Seconds() - M_Boot);
	FPlatformMisc::RequestExitWithStatus(false, M_Errors ? 1 : 0);
}

bool UMoveStartSmokeMatchTest::SpawnFleet(UWorld& World)
{
	using namespace MoveStartSmokeMatchTest;
	const FString Base = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/");
	const FString TankPath = Base + TEXT("TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C");
	const FString TruckPath = Base + TEXT("SupplyTruck/BP_Ger_OpelSupplyTruck.BP_Ger_OpelSupplyTruck_C");
	auto* Tank = LoadClass<ATrackedTankMaster>(nullptr, *TankPath);
	auto* Truck = LoadClass<ATrackedTankMaster>(nullptr, *TruckPath);
	for (int32 Index = 0; Index < Fleet + Stress; ++Index)
	{
		const bool bTruck = Index >= Fleet ? (Index - Fleet) % Pair == 1 : Index % Pair == 1;
		auto* Unit = Spawn(World, Index, bTruck ? Truck : Tank);
		const int32 Owner = Index == Enemy ? RTSPlayers::FirstAIPlayer : RTSPlayers::HumanPlayer;
		if (not IsValid(Unit) || not IsValid(Unit->GetTankMesh()) || FRTSPlayers::GetOwningPlayerOfActor(Unit) != Owner)
		{
			UE_LOG(LogTemp, Error, TEXT("MOVE_SMOKE spawn failed slot=%d"), Index);
			return false;
		}
		M_Units.Add(Unit);
	}
	for (const auto& Take : Takes)
	{
		if (not GUsingNullRHI || (Take.Metres >= 20 && Take.Tint == EGroundSurfaceType::Sand))
		{
			M_Plan.Add(&Take);
		}
	}
	if (GUsingNullRHI)
	{
		return true;
	}
	for (const TCHAR* Letter : {TEXT("A"), TEXT("B"), TEXT("C")})
	{
		const FString Name = FString(TEXT("NS_MoveStartSmoke_")) + Letter;
		const FString Path = Base + TEXT("TrackBasedVehicle/TrackSmoke/MoveStart/") + Name + TEXT(".") + Name;
		UNiagaraSystem* System = LoadObject<UNiagaraSystem>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		// The trials exist only while a look is being chosen (PICK in move_recipe.py); otherwise the final one is shown.
		System = IsValid(System) ? System : GetDefault<URTSMoveStartSmokeSettings>()->System.LoadSynchronous();
		if (not IsValid(System))
		{
			return false;
		}
		M_Trials.Add(System);
	}
	M_Camera = World.SpawnActor<ACameraActor>();
	GEngine->Exec(&World, TEXT("showflag.PostProcessMaterial 0"));
	return M_Camera.Get() != nullptr;
}

void UMoveStartSmokeMatchTest::WaitForGame(UWorld& World)
{
	using namespace MoveStartSmokeMatchTest;
	if (FPlatformTime::Seconds() - M_Boot < BootSeconds || not FGrenadeTestHelpers::TryStartGame(World, M_Player) || World.IsPaused())
	{
		return;
	}
	if (not bM_Spawned)
	{
		bM_Spawned = SpawnFleet(World);
		Check(bM_Spawned, TEXT("spawn owned Panzer IV G, Opel, enemy and platoon"));
		if (not bM_Spawned)
		{
			Finish();
		}
		return;
	}
	if (++M_Frame < SettleFrames || (not GUsingNullRHI && GShaderCompilingManager && GShaderCompilingManager->GetNumRemainingJobs() > 0))
	{
		return;
	}
	for (const auto& Weak : M_Units)
	{
		auto* Unit = Weak.Get();
		if (not Unit || not Unit->IsUnitAlive() || not IsValid(Unit->GetTankMesh()))
		{
			Check(false, TEXT("lost vehicle during settle"));
			Finish();
			return;
		}
		M_Homes.Add(Unit->GetActorTransform());
	}
	auto* Fog = M_Units[Enemy]->GetFowComponent();
	if (not IsValid(Fog) || Fog->GetFowBehaviour() == EFowBehaviour::Fow_Active)
	{
		Check(false, TEXT("enemy has no passive fog component"));
		Finish();
		return;
	}
	// Supply deterministic visibility samples to the actual solo callback, including on a machine without GPU fog.
	Fog->StopFowParticipation();
	Fog->OnFowVisibilityUpdated(0.f);
	M_Take = 0;
	Prepare(*World.GetSubsystem<UMoveStartSmoke>());
}

void UMoveStartSmokeMatchTest::Prepare(UMoveStartSmoke& Smoke)
{
	using namespace MoveStartSmokeMatchTest;
	const auto& Take = Current();
	M_Frame = -AimFrames;
	M_Cost = FCost();
	M_Contacts.Reset();
	M_Leases.Reset();
	M_StartFrames.Reset();
	M_Completed = 0;
	M_Events = 0;
	Switch()->Set(0, ECVF_SetByCode);
	if (not GUsingNullRHI && Take.Trial != Off)
	{
		GetMutableDefault<URTSMoveStartSmokeSettings>()->System = M_Trials[Take.Trial].Get();
		Smoke.M_System = nullptr;
		Smoke.bM_LoadAttempted = false;
	}
	UMoveStartSmoke::TestTint = Tint(Take.Tint);
	for (int32 Slot = 0; Slot < Take.Count; ++Slot)
	{
		const int32 Index = Take.First + Slot;
		auto* Unit = M_Units[Index].Get();
		if (not Unit || not Unit->IsUnitAlive() || not IsValid(Unit->GetTankMesh()))
		{
			Check(false, TEXT("missing participant"));
			Finish();
			return;
		}
		Halt(*Unit);
		ClearDrivingDust(*Unit);
	}
	for (int32 Slot = 0; Slot < Take.Count; ++Slot)
	{
		const int32 Index = Take.First + Slot;
		FTransform Home = M_Homes[Index];
		if (Take.Count == Platoon)
		{
			constexpr double ClearLane = 6000.;
			Home.SetLocation(M_Homes[Fleet].GetLocation() + FVector(ClearLane - Row * (Slot / GroupColumns), Lane * (Slot % GroupColumns), 0.));
		}
		M_Units[Index]->SetActorTransform(Home, false, nullptr, ETeleportType::TeleportPhysics);
	}
	if (Take.First == Enemy)
	{
		auto* Fog = M_Units[Enemy]->GetFowComponent();
		if (not IsValid(Fog))
		{
			Check(false, TEXT("missing fog component"));
			Finish();
			return;
		}
		Fog->OnFowVisibilityUpdated(Take.Trial == Fogged ? 0.f : 1.f);
	}
}

void UMoveStartSmokeMatchTest::Aim(const FMoveSmokeTake& Take)
{
	using namespace MoveStartSmokeMatchTest;
	auto* Camera = M_Camera.Get();
	auto* Player = M_Player.Get();
	if (not Camera || not Player)
	{
		return;
	}
	if (M_Frame < 0)
	{
		constexpr double CmPerMetre = 100.;
		constexpr double RearOffset = 155.;
		constexpr int32 Detail = 8;
		constexpr float PlayFov = 60.f;
		constexpr float DetailFov = 74.f;
		constexpr float GroupFov = 72.f;
		constexpr float StressFov = 90.f;
		const auto* First = M_Units[Take.First].Get();
		const auto* Last = M_Units[Take.First + Take.Count - 1].Get();
		if (not First || not Last)
		{
			return;
		}
		FVector AimAt = (First->GetActorLocation() + Last->GetActorLocation()) * 0.5;
		AimAt.X -= Take.Metres == Detail ? RearOffset : 0.;
		const FRotator Rotation(CameraPitch, 0., 0.);
		Camera->SetActorLocationAndRotation(AimAt - Rotation.Vector() * (Take.Metres * CmPerMetre), Rotation);
		const float Wide = Take.Count == Stress ? StressFov : GroupFov;
		Camera->GetCameraComponent()->SetFieldOfView(Take.Count >= Platoon ? Wide : (Take.Metres == Detail ? DetailFov : PlayFov));
		Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
	}
	Player->SetViewTarget(Camera);
	if (Player->GetHUD())
	{
		Player->SetCinematicMode(true, true, true, true, true);
	}
}

void UMoveStartSmokeMatchTest::Issue(UMoveStartSmoke& Smoke)
{
	using namespace MoveStartSmokeMatchTest;
	const auto& Take = Current();
	const bool bEnemy = Take.First == Enemy;
	const bool bExpected = Take.Trial != Off && not (bEnemy && Take.Trial == Fogged);
	FRTSPlayerCommand Command;
	Command.Type = ERTSPlayerCommandType::MoveUnits;
	Command.IssuingPlayer = bEnemy ? RTSPlayers::FirstAIPlayer : RTSPlayers::HumanPlayer;
	Command.SetFlag(RTSPlayerCommandFlags::ResetQueue, true);
	Command.SetFlag(RTSPlayerCommandFlags::ForceFinalRotation, true);

	for (int32 Index = Take.First; Index < Take.First + Take.Count; ++Index)
	{
		auto* Unit = M_Units[Index].Get();
		if (not Unit || not IsValid(Unit->GetTankMesh()))
		{
			Check(false, TEXT("lost unit before order"));
			Finish();
			return;
		}
		// Eliminate residual settling velocity, especially on the hillside.
		Halt(*Unit);
		ClearDrivingDust(*Unit);
		AddMove(*Unit, Command);
	}
	UE_LOG(LogTemp, Display, TEXT("MOVE_SMOKE RESET %s events=%d leases=%d pending=%d"),
		Take.Name, M_Events, Smoke.M_Bursts.Num(), Smoke.M_Queue.Pending.Num());
	Check(Smoke.M_Bursts.IsEmpty() && Smoke.M_Queue.Pending.IsEmpty(), TEXT("clean before order"));
	M_Observed.Reset();
	M_Events = 0;
	Smoke.TestStartSeconds = 0.;
	Smoke.TestPeakSeconds = 0.;
	Smoke.TestPeakVehicles = 0;
	M_OrderTime = GetWorld()->GetTimeSeconds();
	Switch()->Set(Take.Trial == Off ? 0 : 1, ECVF_SetByCode);
	FRTSPlayerCommandResult Result;
	const double Begin = FPlatformTime::Seconds();
	FRTSPlayerCommandRouter::Submit(*M_Player.Get(), Command, Result);
	M_Cost.OrderMs = (FPlatformTime::Seconds() - Begin) * Milliseconds;
	Check(int32(Result.NumAccepted) == Take.Count && M_Events == Take.Count, TEXT("one engine start per unit in MoveUnits"));
	UE_LOG(LogTemp, Display, TEXT("MOVE_SMOKE START %s orders=%d events=%d queued=%d order_ms=%.4f tint=%s"), Take.Name, Take.Count,
		M_Events, Smoke.M_Queue.Pending.Num(), M_Cost.OrderMs, *UMoveStartSmoke::TestTint.GetValue().ToString());
	if (bEnemy)
	{
		Check(M_Units[Enemy]->IsHidden() != bExpected, TEXT("enemy fog state before order"));
	}
	bM_Visible = bExpected;
	Check(Smoke.M_Queue.Pending.Num() == (bExpected && not GUsingNullRHI ? Take.Count : 0), TEXT("queued pair count"));
}

namespace MoveStartSmokeMatchTest
{
	bool CorrectSide(const USkeletalMeshComponent& Mesh, const FTransform& Pose, const double Side,
		const UNiagaraComponent* Effect, const UNiagaraSystem* System)
	{
		const auto Hull = MoveStartSmoke::Placement(Mesh);
		FTransform Contact;
		if (not MoveStartSmoke::Ground(Mesh, Hull, Pose, Side, Contact))
		{
			return false;
		}
		const FVector Point = Effect ? Effect->GetComponentLocation() : Contact.GetLocation();
		const FVector Local = Pose.InverseTransformPosition(Point);
		constexpr double LateralTolerance = 25.;
		const FVector Offset = Local - Hull.Bounds.GetCenter();
		if (Offset.X >= 0. || Local.X < Hull.Bounds.Min.X || FMath::Abs(Offset.Y * Side - Hull.Bounds.GetExtent().Y) > LateralTolerance)
		{
			return false;
		}
		if (GUsingNullRHI)
		{
			return true;
		}
		constexpr double MinimumAlignment = 0.99;
		return IsValid(Effect) && Effect->GetAsset() == System && Effect->PoolingMethod == ENCPoolMethod::ManualRelease
			&& Point.Equals(Contact.GetLocation(), ContactTolerance) && Effect->GetComponentScale().Y * Side > 0.
			&& Effect->GetUpVector().Dot(Contact.GetUnitAxis(EAxis::Z)) > MinimumAlignment;
	}
}

void UMoveStartSmokeMatchTest::CheckNullQueue(const int32 Accepted)
{
	using namespace MoveStartSmokeRules;
	const auto& Settings = *GetDefault<URTSMoveStartSmokeSettings>();
	TStartQueue<int32> Queue;
	for (int32 Index = 0; Index < Accepted; ++Index)
	{
		Queue.Enqueue({Index, double(Index), 0.}, Settings.MaxActiveVehicles);
	}
	FBudget Budget;
	int32 Count = 0;
	for (int32 Frame = 0; Frame < MoveStartSmokeMatchTest::DispatchFrames; ++Frame)
	{
		Queue.Prune(double(Frame) / MoveStartSmokeMatchTest::Fps);
		Queue.Drain(Budget, Frame, Count, Settings.VehiclesPerFrame, Settings.MaxActiveVehicles,
			[&Count](const auto&)
			{
				++Count;
				return true;
			}, [] { return false; });
	}
	Check(Count == Accepted, TEXT("NullRHI eligible orders fit in dispatch window"));
}

void UMoveStartSmokeMatchTest::CheckDispatch(const UMoveStartSmoke& Smoke)
{
	using namespace MoveStartSmokeMatchTest;
	const auto& Take = Current();
	const auto& Settings = *GetDefault<URTSMoveStartSmokeSettings>();
	const int32 FrameCap = FMath::Min(Settings.VehiclesPerFrame, MoveStartSmokeRules::MaxPerFrame);
	UE_LOG(LogTemp, Display, TEXT("MOVE_SMOKE START_COST %s peak_ms=%.4f total_ms=%.4f peak_vehicles=%d"),
		Take.Name, Smoke.TestPeakSeconds * Milliseconds, Smoke.TestStartSeconds * Milliseconds, Smoke.TestPeakVehicles);
	Check(Smoke.M_Queue.Pending.IsEmpty(), TEXT("queue drained before driving"));
	Check(Smoke.TestPeakVehicles <= FrameCap && Smoke.M_Bursts.Num() <= Settings.MaxActiveVehicles, TEXT("within caps"));
	Check(Smoke.M_Bursts.Num() == (bM_Visible && not GUsingNullRHI ? Take.Count : 0),
		GUsingNullRHI ? TEXT("NullRHI has no leases") : TEXT("rendered pair count"));
	CheckPairs(Smoke);
}

void UMoveStartSmokeMatchTest::CheckPairs(const UMoveStartSmoke& Smoke)
{
	using namespace MoveStartSmokeMatchTest;
	const auto& Take = Current();
	const auto& Settings = *GetDefault<URTSMoveStartSmokeSettings>();
	bool bCorrect = true;
	int32 Accepted = 0;
	for (int32 Index = Take.First; Index < Take.First + Take.Count; ++Index)
	{
		auto* Unit = M_Units[Index].Get();
		const auto* Burst = Smoke.M_Bursts.FindByPredicate([Unit](const FMoveStartSmokeBurst& Item)
		{
			return Item.Vehicle.Get() == Unit;
		});
		bCorrect &= Unit && M_Observed.Contains(FObjectKey(Unit));
		const bool bAllowed = Unit && Switch()->GetInt() && MoveStartSmoke::Visibility(*Unit).AllowsSmoke();
		bCorrect &= bAllowed == bM_Visible && (GUsingNullRHI || bool(Burst) == bAllowed);
		if (not bAllowed || not IsValid(Unit->GetTankMesh()))
		{
			continue;
		}
		++Accepted;
		const auto& Mesh = *Unit->GetTankMesh();
		const auto* System = M_Trials.IsValidIndex(Take.Trial) ? M_Trials[Take.Trial].Get() : nullptr;
		for (const double Side : {-1., 1.})
		{
			auto* Effect = Burst ? (Side < 0. ? Burst->Left.Get() : Burst->Right.Get()) : nullptr;
			bCorrect &= CorrectSide(Mesh, Burst ? Burst->TestPose : Mesh.GetComponentTransform(), Side, Effect, System);
			if (Effect && Burst)
			{
				const double Delay = Burst->StartSeconds - M_OrderTime;
				bCorrect &= MoveStartSmokeRules::IsFresh(float(Delay));
				M_StartFrames.Add(FMath::RoundToInt(Delay * Fps));
				M_Leases.Add(Effect);
				M_Contacts.Add(Effect->GetComponentLocation());
			}
		}
	}
	Check(bCorrect && Accepted == (bM_Visible ? Take.Count : 0), GUsingNullRHI ? TEXT("eligible orders and ground contacts")
		: TEXT("left and right at rear ground contacts with correct system"));
	UE_LOG(LogTemp, Display, TEXT("MOVE_SMOKE COUNTS %s eligible=%d systems=%d frameCap=%d totalCap=%d"),
		Take.Name, Accepted, M_Leases.Num(), Settings.VehiclesPerFrame, Settings.MaxActiveVehicles);
	if (GUsingNullRHI)
	{
		CheckNullQueue(Accepted);
	}
}

void UMoveStartSmokeMatchTest::CheckFog(UMoveStartSmoke& Smoke)
{
	using namespace MoveStartSmokeMatchTest;
	auto* Unit = M_Units[Enemy].Get();
	if (not Unit || not IsValid(Unit->GetFowComponent()))
	{
		Check(false, TEXT("enemy disappeared"));
		return;
	}
	const bool bLost = M_Frame == LostFrame;
	if (M_Frame != ActiveFrame)
	{
		Unit->GetFowComponent()->OnFowVisibilityUpdated(bLost ? 0.f : 1.f);
	}
	const bool bExpectedVisible = M_Frame == ActiveFrame;
	bM_Visible = MoveStartSmokeRules::KeepVisible(bM_Visible, MoveStartSmoke::Visibility(*Unit));
	bool bCorrect = Unit->IsHidden() == bLost && bM_Visible == bExpectedVisible;
	if (not GUsingNullRHI)
	{
		// Ask the very same per-view pass this frame, before the next visibility sample can arrive.
		TSet<FPrimitiveComponentId> Hidden;
		auto* Player = M_Player.Get();
		if (not Player || not IsValid(Player->PlayerCameraManager) || M_Leases.Num() != Pair || Smoke.M_Bursts.Num() != 1)
		{
			Check(false, TEXT("missing fog test pair or player"));
			return;
		}
		Player->BuildHiddenComponentList(Player->PlayerCameraManager->GetCameraLocation(), Hidden);
		bCorrect &= Smoke.M_Bursts[0].bVisible == bExpectedVisible;
		for (const auto& Weak : M_Leases)
		{
			const auto* Effect = Weak.Get();
			bCorrect &= Effect && Hidden.Contains(Effect->GetPrimitiveSceneId()) != bExpectedVisible;
		}
	}
	Check(bCorrect, bExpectedVisible ? TEXT("seen") : (bLost ? TEXT("hidden this frame") : TEXT("stays gone after reveal")));
}

void UMoveStartSmokeMatchTest::CheckExclusions(UMoveStartSmoke& Smoke)
{
	using namespace MoveStartSmokeMatchTest;
	auto* Unit = M_Units[Enemy].Get();
	auto* Carrier = M_Units[Panzer].Get();
	if (not Unit || not Carrier || not IsValid(Unit->GetTankMesh()))
	{
		Check(false, TEXT("missing exclusion subjects"));
		return;
	}
	const auto Suppressed = [this, &Smoke, Unit]()
	{
		const int32 Before = M_Events;
		UMoveStartSmoke::TryStart(*Unit, 0.f);
		return M_Events == Before + 1 && not MoveStartSmoke::Visibility(*Unit).AllowsSmoke()
			&& Smoke.M_Bursts.IsEmpty() && Smoke.M_Queue.Pending.IsEmpty();
	};
	Halt(*Unit);
	Check(MoveStartSmoke::Visibility(*Unit).AllowsSmoke() && Smoke.M_Bursts.IsEmpty(), TEXT("visible before exclusions"));
	Unit->SetActorHiddenInGame(true);
	Check(Suppressed(), TEXT("actor hidden without fog"));
	Unit->SetActorHiddenInGame(false);
	Unit->GetTankMesh()->SetSimulatePhysics(false);
	const bool bAttached = Unit->AttachToActor(Carrier, FAttachmentTransformRules::KeepWorldTransform);
	Check(bAttached && Unit->GetAttachParentActor() == Carrier && Suppressed(), TEXT("carried"));
	Unit->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	Check(MoveStartSmoke::Visibility(*Unit).AllowsSmoke(), TEXT("detached and visible"));
	Unit->SetUnitDying();
	Check(Suppressed(), TEXT("dead"));
}

void UMoveStartSmokeMatchTest::Picture()
{
	using namespace MoveStartSmokeMatchTest;
	const auto& Take = Current();
	if (GUsingNullRHI || Take.Count == Stress || Take.First == Enemy)
	{
		return;
	}
	constexpr int32 Shots[] = {2, 7, 14, 24, 36};
	for (const int32 Frame : Shots)
	{
		if (Frame != M_Frame)
		{
			continue;
		}
		const double Elapsed = GetWorld()->GetTimeSeconds() - M_OrderTime;
		constexpr double ClockTolerance = 0.002;
		Check(FMath::IsNearlyEqual(Elapsed, double(Frame) / Fps, ClockTolerance) && not FScreenshotRequest::IsScreenshotRequested(),
			TEXT("fixed screenshot time"));
		const FString Name = FString::Printf(TEXT("%s_%02d.png"), Take.Name, Frame);
		if (Frame == ActiveFrame && Take.First == Panzer && M_Player.Get())
		{
			for (const auto& Contact : M_Contacts)
			{
				FVector2D Pixel = FVector2D::ZeroVector;
				M_Player->ProjectWorldLocationToScreen(Contact, Pixel);
				UE_LOG(LogTemp, Display, TEXT("MOVE_SMOKE PIXEL %s %.1f %.1f"), Take.Name, Pixel.X, Pixel.Y);
			}
		}
		FScreenshotRequest::RequestScreenshot(M_Output / Name, false, false);
		UE_LOG(LogTemp, Display, TEXT("MOVE_SMOKE FRAME %s t=%.4f"), *Name, Elapsed);
	}
}

void UMoveStartSmokeMatchTest::SampleCost()
{
	using namespace MoveStartSmokeMatchTest;
	if (GUsingNullRHI || M_Frame < FirstSample || M_Frame > LastSample)
	{
		return;
	}
	++M_Cost.Samples;
	M_Cost.GameMs += FPlatformTime::ToMilliseconds(GGameThreadTime);
	M_Cost.GpuMs += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
	M_Cost.Draws += GNumDrawCallsRHI[0];
}

void UMoveStartSmokeMatchTest::CheckLeases()
{
	using namespace MoveStartSmokeMatchTest;
	bool bCorrect = true;
	int32 Inspected = 0;
	for (int32 Index = 0; Index < M_Leases.Num(); ++Index)
	{
		const int32 Age = M_Frame - M_StartFrames[Index];
		const int32 ActiveAt = Current().Count >= Platoon ? FMath::Max(ActiveFrame, DispatchFrames - M_StartFrames[Index]) : ActiveFrame;
		if (Age != ActiveAt && Age != CompleteFrame)
		{
			continue;
		}
		++Inspected;
		const auto* Effect = M_Leases[Index].Get();
		const bool bDone = Age == CompleteFrame;
		bCorrect &= Effect && Effect->IsComplete() == bDone && (bDone || Effect->IsActive())
			&& Effect->GetComponentLocation().Equals(M_Contacts[Index], ContactTolerance);
		M_Completed += int32(bDone);
	}
	if (Inspected > 0)
	{
		Check(bCorrect, M_Frame >= CompleteFrame ? TEXT("complete in place before pool release") : TEXT("active after dispatch"));
	}
}

void UMoveStartSmokeMatchTest::Step(UMoveStartSmoke& Smoke)
{
	using namespace MoveStartSmokeMatchTest;
	const auto& Take = Current();
	if (M_Frame == 0)
	{
		Issue(Smoke);
		return;
	}
	const int32 CheckFrame = Take.Count >= Platoon ? DispatchFrames : ActiveFrame;
	if (M_Frame == CheckFrame)
	{
		CheckDispatch(Smoke);
	}
	if (Take.First == Enemy && Take.Trial == Revealed && (M_Frame == ActiveFrame || M_Frame == LostFrame || M_Frame == RegainedFrame))
	{
		CheckFog(Smoke);
	}
	CheckLeases();
	if (Take.Count == Stress)
	{
		SampleCost();
	}
	if (Take.First == Panzer && M_Frame == CompleteFrame)
	{
		constexpr double MinimumTravelCm = 25.;
		for (int32 Index = 0; Index < Pair; ++Index)
		{
			const auto* Unit = M_Units[Index].Get();
			Check(Unit && FVector::Dist2D(Unit->GetActorLocation(), M_Homes[Index].GetLocation()) > MinimumTravelCm,
				Index == Panzer ? TEXT("Panzer drove away") : TEXT("Opel drove away"));
		}
	}
	Picture();
	if (M_Frame == ReclaimedFrame)
	{
		EndTake(Smoke);
	}
}

void UMoveStartSmokeMatchTest::EndTake(UMoveStartSmoke& Smoke)
{
	using namespace MoveStartSmokeMatchTest;
	const auto& Take = Current();
	if (not M_Leases.IsEmpty())
	{
		Check(M_Completed == M_Leases.Num(), TEXT("checked every completion"));
		int32 Pooled = 0;
		for (const auto& Weak : M_Leases)
		{
			const auto* Effect = Weak.Get();
			Pooled += int32(Effect && Effect->PoolingMethod == ENCPoolMethod::FreeInPool);
		}
		const int32 Capacity = M_Trials.IsValidIndex(Take.Trial) ? int32(M_Trials[Take.Trial]->MaxPoolSize) : 0;
		Check(Smoke.M_Bursts.IsEmpty() && Pooled == M_Leases.Num(), TEXT("returned to Niagara pool"));
		UE_LOG(LogTemp, Display, TEXT("MOVE_SMOKE POOL %s returned=%d acquired=%d capacity=%d"), Take.Name, Pooled, M_Leases.Num(), Capacity);
	}
	if (Take.First == Enemy && Take.Trial == Revealed)
	{
		CheckExclusions(Smoke);
	}
	if (Take.Count == Stress)
	{
		const double Divisor = FMath::Max(1, M_Cost.Samples);
		UE_LOG(LogTemp, Display, TEXT("MOVE_SMOKE PERF %s systems=%d orders_ms=%.4f samples=%d frame_draws=%.2f game_ms=%.4f gpu_ms=%.4f"),
			Take.Name, M_Leases.Num(), M_Cost.OrderMs, M_Cost.Samples, M_Cost.Draws / Divisor, M_Cost.GameMs / Divisor, M_Cost.GpuMs / Divisor);
	}
	if (++M_Take == M_Plan.Num())
	{
		Finish();
		return;
	}
	Prepare(Smoke);
}

void UMoveStartSmokeMatchTest::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	using namespace MoveStartSmokeMatchTest;
	if (bM_Lan || bM_Done || M_Boot <= 0.)
	{
		return;
	}
	auto* World = GetWorld();
	auto* Smoke = World->GetSubsystem<UMoveStartSmoke>();
	if (not Smoke || FPlatformTime::Seconds() - M_Boot > BudgetSeconds)
	{
		Check(false, TEXT("missing smoke subsystem or timeout"));
		Finish();
		return;
	}
	if (M_Take == INDEX_NONE)
	{
		WaitForGame(*World);
		return;
	}
	auto* Player = M_Player.Get();
	if (not Player || (not GUsingNullRHI && not M_Camera.Get()))
	{
		Check(false, TEXT("lost local view"));
		Finish();
		return;
	}
	if (World->IsPaused() || Player->GetIsGameOnPause())
	{
		FGrenadeTestHelpers::KeepGameRunning(*World, Player);
		return;
	}
	Aim(Current());
	if (++M_Frame >= 0)
	{
		Step(*Smoke);
	}
}

#else

bool UMoveStartSmokeMatchTest::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UMoveStartSmokeMatchTest::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
}

void UMoveStartSmokeMatchTest::Deinitialize()
{
	Super::Deinitialize();
}

void UMoveStartSmokeMatchTest::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
}

#endif

TStatId UMoveStartSmokeMatchTest::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMoveStartSmokeMatchTest, STATGROUP_Tickables);
}
