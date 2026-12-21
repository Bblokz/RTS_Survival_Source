// Copyright (c) Bas Blokzijl. All rights reserved.
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/ChildActorComponent.h"
#include "EngineUtils.h"
#include "RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/BulletStream/BulletStreamComponent.h"
#include "RTS_Survival/Weapons/BulletStream/WeaponStateBulletStream.h"
#include "Sound/SoundWave.h"
#include "UnrealClient.h"

namespace BulletStreamTest
{
	constexpr int32 BurstSize = 42;

	ANomadicVehicle* FindTruck(UWorld* World)
	{
		for (TActorIterator<ANomadicVehicle> It(World); It; ++It)
		{
			const URTSComponent* Owner = It->GetRTSComponent();
			if (Owner && Owner->GetOwningPlayer() == 1 && It->GetClass()->GetName().Contains(TEXT("Ger_HQ_Truck")))
			{
				return *It;
			}
		}
		return nullptr;
	}

	ANomadicVehicle* SpawnTruck(UWorld* World)
	{
		const FVector Anchor(16796.f, -15808.f, 0.f);
		FVector Ground;
		UClass* TruckClass = LoadClass<ANomadicVehicle>(nullptr, TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/SKDFZ-7/Ger_HQ_Truck.Ger_HQ_Truck_C"));
		if (not TruckClass || not GlobalAbilityHelpers::TryFindGroundLocation(World, Anchor, Ground))
		{
			return nullptr;
		}
		const FTransform Transform(FRotator::ZeroRotator, Ground);
		ANomadicVehicle* Truck = World->SpawnActorDeferred<ANomadicVehicle>(TruckClass, Transform, nullptr,
			nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (not Truck)
		{
			return nullptr;
		}
		if (const FBoolProperty* StartBuilt = FindFProperty<FBoolProperty>(
			ANomadicVehicle::StaticClass(), TEXT("bStartAsConvertedToBuilding")))
		{
			StartBuilt->SetPropertyValue_InContainer(Truck, true);
		}
		Truck->FinishSpawning(Transform);
		return Truck;
	}

	ACPPTurretsMaster* FindMount(ANomadicVehicle& Truck)
	{
		TInlineComponentArray<UChildActorComponent*> Mounts(&Truck);
		for (UChildActorComponent* Mount : Mounts)
		{
			if (Mount->GetFName() == TEXT("FrontMG42"))
			{
				return Cast<ACPPTurretsMaster>(Mount->GetChildActor());
			}
		}
		return nullptr;
	}

	void Unpause(ACPPController& Controller)
	{
		UPlayerStartGameControl* Start = Controller.FindComponentByClass<UPlayerStartGameControl>();
		if (Start && Start->GetIsWaitingForPlayerToStart())
		{
			Start->PlayerStartedGame();
		}
		if (Controller.GetIsGameOnPause())
		{
			Controller.PauseGame(ERTSPauseGameOptions::ForceUnpause);
		}
	}

	bool Finish(const TCHAR* Result)
	{
		UE_LOG(LogTemp, Display, TEXT("HQ_STREAM_TEST %s"), Result);
		FPlatformMisc::RequestExit(false);
		return false;
	}

	/** @brief Exercise a complete burst and interrupt the next one on the real deployed HQ. */
	struct FRun
	{
		double StartedAt = -1.;
		double DeployedAt = -1.;
		double FinishedBurstAt = -1.;
		double InterruptedAt = -1.;
		int32 Ammo = 0;
		int32 LoopId = INDEX_NONE;
		int32 Pictures = 0;
		int32 Frame = 0;
		double FirstShot = -1.;
		const bool bRecord = FParse::Param(FCommandLine::Get(), TEXT("HQStreamCapture"));
		bool bOrdered = false;
		bool bCheckedCooldown = false;

		FVector Aim(ACPPController& Controller, AActor& Turret, UWeaponState& State)
		{
			const FVector Start = State.GetWeaponMeshComponent()->GetSocketLocation(State.GetWeaponSocket());
			const FVector Forward = Turret.GetActorForwardVector().GetSafeNormal2D();
			constexpr float Distance = 1150.f;
			FVector Target = Start + Forward * Distance;
			GlobalAbilityHelpers::TryFindGroundLocation(&Turret, Start + Forward * Distance, Target);
			const FVector Center = (Start + Target) * .5;
			const FVector Eye = Center + Turret.GetActorRightVector() * 1740 + Forward * 1080 + FVector::UpVector * 1550;
			ACameraActor* Camera = Controller.GetWorld()->SpawnActor<ACameraActor>(Eye, (Center - Eye).Rotation());
			Camera->GetCameraComponent()->SetFieldOfView(52.f);
			Controller.SetViewTarget(Camera);
			Ammo = State.GetCurrentMagCapacity();
			UE_LOG(LogTemp, Display, TEXT("HQ_STREAM_TEST mount=%s state=%s ammo=%d start=%s target=%s"),
				*Turret.GetName(), *State.GetName(), Ammo, *Start.ToString(), *Target.ToString());
			return Target;
		}

		bool CheckActive(UBulletStreamComponent& Emitter, const int32 Spent)
		{
			const FProcMeshSection* Section = Emitter.GetProcMeshSection(0);
			if (not Section || not Section->bSectionVisible || not Emitter.IsVisible() || not Emitter.GetMaterial(0)
				|| Emitter.bHiddenInGame || (Spent > 10 && not Emitter.WasRecentlyRendered()))
			{
				return Finish(TEXT("FAIL no visible section"));
			}
			int32 Playing = 0;
			for (USceneComponent* Child : Emitter.GetAttachChildren())
			{
				const UAudioComponent* Audio = Cast<UAudioComponent>(Child);
				if (not Audio || not Audio->IsPlaying() || not Audio->Sound || not Audio->Sound->IsLooping())
				{
					continue;
				}
				++Playing;
				const int32 CurrentId = Audio->GetUniqueID();
				LoopId = LoopId == INDEX_NONE ? CurrentId : LoopId;
				if (CurrentId != LoopId)
				{
					return Finish(TEXT("FAIL loop restarted"));
				}
			}
			if (Playing != 1)
			{
				return Finish(TEXT("FAIL expected one playing loop"));
			}
			if (Pictures < 4 && Spent >= 9 + Pictures * 5)
			{
				UE_LOG(LogTemp, Display, TEXT("HQ_STREAM_TEST sample %d material=%s registered=%d hidden=%d rendered=%d bounds=%s socket=%s"),
					Spent, *GetNameSafe(Emitter.GetMaterial(0)), Emitter.IsRegistered(), Emitter.bHiddenInGame,
					Emitter.WasRecentlyRendered(), *Emitter.Bounds.GetBox().ToString(), *Emitter.GetComponentLocation().ToString());
				if (not bRecord)
				{
					const FString Path = FPaths::ProjectSavedDir() / FString::Printf(TEXT("BulletStream/Shot%d.png"), Pictures);
					FScreenshotRequest::RequestScreenshot(Path, false, false);
				}
				++Pictures;
			}
			return true;
		}

		bool Observe(ACPPTurretsMaster& Turret, UWeaponState& State, UBulletStreamComponent& Emitter, const double Now)
		{
			const int32 Spent = Ammo - State.GetCurrentMagCapacity();
			if (bRecord && Spent > 0 && not bCheckedCooldown)
			{
				FirstShot = FirstShot < 0. ? Now : FirstShot;
				const FString Path = FPaths::ProjectSavedDir() / FString::Printf(TEXT("BulletStream/Frames/Stream%04d.png"), Frame++);
				FScreenshotRequest::RequestScreenshot(Path, false, false);
			}
			if (Spent >= 5 && Spent < BurstSize)
			{
				return CheckActive(Emitter, Spent);
			}
			if (Spent == BurstSize && FinishedBurstAt < 0.)
			{
				FinishedBurstAt = Now;
				UE_LOG(LogTemp, Display, TEXT("HQ_STREAM_TEST spent=%d loop=%d captures=%d"), Spent, LoopId, Pictures);
			}
			constexpr double Settle = .45;
			if (FinishedBurstAt > 0. && Now - FinishedBurstAt > Settle && not bCheckedCooldown)
			{
				if (Emitter.IsComponentTickEnabled() || Emitter.GetNumChildrenComponents() != 0 || Spent != BurstSize)
				{
					return Finish(TEXT("FAIL cooldown leaked FX"));
				}
				if (bRecord)
				{
					UE_LOG(LogTemp, Display, TEXT("HQ_STREAM_TEST frames=%d seconds=%.4f burst=%.4f"), Frame,
						Now - FirstShot, FinishedBurstAt - FirstShot);
				}
				bCheckedCooldown = true;
			}
			if (Spent >= BurstSize + 6 && InterruptedAt < 0.)
			{
				if (not bCheckedCooldown || Emitter.GetNumChildrenComponents() != 1 || LoopId == INDEX_NONE)
				{
					return Finish(TEXT("FAIL second burst"));
				}
				InterruptedAt = Now;
				Turret.DisableTurret();
			}
			if (InterruptedAt > 0. && Now - InterruptedAt > Settle)
			{
				return Finish(Emitter.IsComponentTickEnabled() || Emitter.GetNumChildrenComponents() != 0
					? TEXT("FAIL interrupt leaked FX") : TEXT("PASS"));
			}
			return true;
		}

		bool Step(UWorld* World)
		{
			ACPPController* Controller = Cast<ACPPController>(World->GetFirstPlayerController());
			if (not Controller || not World->HasBegunPlay())
			{
				return true;
			}
			Unpause(*Controller);
			const double Now = World->GetTimeSeconds();
			StartedAt = StartedAt < 0. ? Now : StartedAt;
			const double Elapsed = Now - StartedAt;
			if (Elapsed < 3.)
			{
				return true;
			}
			ANomadicVehicle* Truck = FindTruck(World);
			if (not Truck && not bOrdered)
			{
				Truck = SpawnTruck(World);
				bOrdered = true;
			}
			if (not Truck || Elapsed > 45.)
			{
				return Finish(TEXT("FAIL missing truck or timeout"));
			}
			if (not bOrdered)
			{
				bOrdered = true;
				if (Truck->GetIsInTruckMode())
				{
					Truck->CreateBuildingAtLocation(Truck->GetActorLocation(), Truck->GetActorRotation(), true);
				}
			}
			if (Truck->GetNomadicStatus() != ENomadStatus::Building)
			{
				if (Elapsed > 14.)
				{
					(void)Truck->ShippingTest_ForceFinishConversionToBuilding();
				}
				return true;
			}
			ACPPTurretsMaster* Turret = FindMount(*Truck);
			UWeaponState* State = Turret ? Turret->GetLargestCalibreWeapon() : nullptr;
			if (not Cast<UWeaponStateBulletStream>(State))
			{
				return Finish(TEXT("FAIL wrong weapon on HQ"));
			}
			UBulletStreamComponent* Emitter = Turret->FindComponentByClass<UBulletStreamComponent>();
			if (not Emitter)
			{
				return Finish(TEXT("FAIL missing emitter"));
			}
			DeployedAt = DeployedAt < 0. ? Now : DeployedAt;
			if (Now - DeployedAt < 2.)
			{
				return true;
			}
			if (Ammo == 0)
			{
				Turret->SetEngageGroundLocation(Aim(*Controller, *Turret, *State));
			}
			return Observe(*Turret, *State, *Emitter, Now);
		}
	};

	/** @brief Verify the vehicle Blueprints route the roof gun to a red stream and fire a live IS-3. */
	struct FISRun
	{
		TArray<TWeakObjectPtr<ATankMaster>> Tanks;
		TWeakObjectPtr<UBulletStreamComponent> Emitter;
		FRun View;
		double StartedAt = -1.;
		double SpawnedAt = -1.;
		double CapturedAt = -1.;

		bool Spawn(UWorld& World)
		{
			const FString Root = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Heavy/");
			constexpr float Spacing = 1150.f;
			for (const FString& Suffix : TArray<FString>{TEXT("-3"), TEXT("-1"), TEXT("-2"), TEXT("6")})
			{
				const FString Name = TEXT("Rus_Vehicle_IS") + Suffix;
				const FString Path = Root + (Suffix == TEXT("6") ? TEXT("IS6/") : TEXT("IS-1And-2/")) + Name + TEXT(".") + Name + TEXT("_C");
				UClass* TankClass = LoadClass<ATankMaster>(nullptr, *Path);
				const FVector Anchor(16796.f, -15808.f + Tanks.Num() * Spacing, 0.f);
				FVector Ground;
				if (not TankClass || not GlobalAbilityHelpers::TryFindGroundLocation(&World, Anchor, Ground))
				{
					return false;
				}
				FActorSpawnParameters Params;
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				Tanks.Add(World.SpawnActor<ATankMaster>(TankClass, Ground + FVector::UpVector * 100, FRotator::ZeroRotator, Params));
			}
			return true;
		}

		bool CheckMount(ACPPController& Controller, ATankMaster* Tank)
		{
			if (not IsValid(Tank))
			{
				return false;
			}
			for (UHullWeaponComponent* Hull : Tank->GetHullWeapons())
			{
				if (IsValid(Hull) && CheckGun(Controller, *Tank, *Hull))
				{
					return true;
				}
			}
			UE_LOG(LogTemp, Error, TEXT("IS_STREAM_TEST missing mounted DShK %s"), *Tank->GetName());
			return false;
		}

		bool CheckGun(ACPPController& Controller, ATankMaster& Tank, UHullWeaponComponent& Hull)
		{
			for (UWeaponState* Gun : Hull.GetWeapons())
			{
				if (not IsValid(Gun) || Gun->GetRawWeaponData().WeaponName != EWeaponName::DShk_12_7MM)
				{
					continue;
				}
				UE_LOG(LogTemp, Display, TEXT("IS_STREAM_TEST %s %s socket=%s ammo=%d"), *Tank.GetName(),
					*Gun->GetName(), *Gun->GetWeaponSocket().ToString(), Gun->GetCurrentMagCapacity());
				constexpr int32 BeltCapacity = 200;
				if (not Gun->IsA<UWeaponStateBulletStream>() || Gun->GetRawWeaponData().MagCapacity != BeltCapacity)
				{
					return false;
				}
				if (&Tank == Tanks[0].Get())
				{
					Hull.SetEngageGroundLocation(View.Aim(Controller, Tank, *Gun));
					Emitter = Gun->GetWeaponMeshComponent()->GetOwner()->FindComponentByClass<UBulletStreamComponent>();
				}
				return true;
			}
			return false;
		}

		bool Step(UWorld& World)
		{
			ACPPController* Controller = Cast<ACPPController>(World.GetFirstPlayerController());
			if (not Controller || not World.HasBegunPlay())
			{
				return true;
			}
			Unpause(*Controller);
			const double Now = World.GetTimeSeconds();
			StartedAt = StartedAt < 0. ? Now : StartedAt;
			if (Now - StartedAt > 25.)
			{
				return Finish(TEXT("FAIL IS DShK timeout"));
			}
			if (Now - StartedAt < 3.)
			{
				return true;
			}
			if (Tanks.IsEmpty())
			{
				SpawnedAt = Now;
				return Spawn(World) || Finish(TEXT("FAIL IS spawn"));
			}
			if (Now - SpawnedAt < 2.)
			{
				return true;
			}
			if (View.Ammo == 0)
			{
				for (const TWeakObjectPtr<ATankMaster>& Tank : Tanks)
				{
					if (not CheckMount(*Controller, Tank.Get()))
					{
						return Finish(TEXT("FAIL IS mount"));
					}
				}
			}
			if (CapturedAt > 0.)
			{
				return Now - CapturedAt < 1. || Finish(TEXT("PASS IS DShK"));
			}
			const FProcMeshSection* Section = Emitter.IsValid() ? Emitter->GetProcMeshSection(0) : nullptr;
			if (Section && Section->bSectionVisible && Section->ProcVertexBuffer.ContainsByPredicate([](const FProcMeshVertex& Vertex)
			{
				return Vertex.Color.R > 240 && Vertex.Color.G < 10 && Vertex.Color.A > 200;
			}))
			{
				if (++View.Pictures == 12)
				{
					FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("BulletStream/IS3.png"), false, false);
					CapturedAt = Now;
				}
			}
			return true;
		}
	};

	static FAutoConsoleCommandWithWorld RunIS(TEXT("RTS.Test.ISDShK"),
		TEXT("Check IS roof guns and capture the red stream on UT_Nomadics."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (not World || not World->IsGameWorld() || not World->GetMapName().Contains(TEXT("UT_Nomadics")))
			{
				return;
			}
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
				[WeakWorld = TWeakObjectPtr<UWorld>(World), Test = FISRun()](float) mutable
				{
					return WeakWorld.IsValid() && Test.Step(*WeakWorld.Get());
				}));
		}));

	static FAutoConsoleCommandWithWorld Run(TEXT("RTS.Test.HQBulletStream"),
		TEXT("Deploy and fire the HQ on UT_Nomadics, then exit."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (not World || not World->IsGameWorld() || not World->GetMapName().Contains(TEXT("UT_Nomadics")))
			{
				return;
			}
			UE_LOG(LogTemp, Display, TEXT("HQ_STREAM_TEST starting"));
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
				[WeakWorld = TWeakObjectPtr<UWorld>(World), Test = FRun()](float) mutable
				{
					return WeakWorld.IsValid() && Test.Step(WeakWorld.Get());
				}));
		}));
}
#endif
