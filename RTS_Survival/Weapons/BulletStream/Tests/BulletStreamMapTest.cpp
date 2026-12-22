// Copyright (c) Bas Blokzijl. All rights reserved.
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "ActiveSound.h"
#include "AudioDevice.h"
#include "AudioThread.h"
#include "RTS_Survival/Weapons/BulletStream/EmplacedDShK.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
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

	/** Spawn the shipped bunker and tower families and fire the first guard tower into open ground. */
	struct FEmplacementRun
	{
		TArray<TWeakObjectPtr<ABuildingExpansion>> Buildings;
		TSharedRef<TAtomic<bool>, ESPMode::ThreadSafe> HeardReport = MakeShared<TAtomic<bool>, ESPMode::ThreadSafe>(false);
		TWeakObjectPtr<UEmplacedDShK> TowerGun;
		TWeakObjectPtr<UBulletStreamComponent> Emitter;
		FRun View;
		double SpawnedAt = -1.;
		double CapturedAt = -1.;

		bool Spawn(UWorld& World)
		{
			const FString Root = TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBunkers/Rus_BXP_");
			constexpr float Spacing = 1900.f;
			for (const TCHAR* Suffix : {TEXT("GuardTowerMG"), TEXT("GuardTowerMG_Soviet"),
				TEXT("GuardTowerMG_Soviet_Propaganda"), TEXT("MGBunker"), TEXT("MGBunkerOneCamoed"),
				TEXT("RusBunker03"), TEXT("RusBunker03_Soviet")})
			{
				const FString Path = Root + Suffix + TEXT(".Rus_BXP_") + Suffix + TEXT("_C");
				UClass* Type = LoadClass<ABuildingExpansion>(nullptr, *Path);
				FVector Ground(16796.f, -15808.f + Buildings.Num() * Spacing, 0.f);
				const FVector Anchor = Ground;
				GlobalAbilityHelpers::TryFindGroundLocation(&World, Anchor, Ground);
				FActorSpawnParameters Params;
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				if (not Type)
				{
					return false;
				}
				ABuildingExpansion* Building = World.SpawnActor<ABuildingExpansion>(Type, Ground, FRotator::ZeroRotator, Params);
				URTSComponent* RTS = IsValid(Building) ? Building->FindComponentByClass<URTSComponent>() : nullptr;
				if (not IsValid(RTS))
				{
					return false;
				}
				RTS->SetOwningPlayerRuntime(1);
				Building->SetActorHiddenInGame(false);
				Buildings.Add(Building);
			}
			return true;
		}

		void CheckAudio(UWorld& World) const
		{
			const FAudioDeviceHandle Device = World.GetAudioDevice();
			if (not Device.IsValid() || HeardReport->Load())
			{
				return;
			}
			FAudioThread::RunCommandOnAudioThread([Device, Result = HeardReport]()
			{
				static const FName Report(TEXT("SW_DShK_Emplacement"));
				for (const FActiveSound* Sound : Device->GetActiveSounds())
				{
					if (Sound && Sound->GetSound() && Sound->GetSound()->GetFName() == Report)
					{
						Result->Store(true);
						return;
					}
				}
			});
		}

		bool CheckHull(UHullWeaponComponent& Hull, ACPPController& Controller, int32& Count)
		{
			for (UWeaponState* Gun : Hull.GetWeapons())
			{
				if (not IsValid(Gun) || Gun->GetRawWeaponData().WeaponName != EWeaponName::DShk_12_7MM)
				{
					continue;
				}
				UMeshComponent* Mesh = Gun->GetWeaponMeshComponent();
				if (not Gun->IsA<UEmplacedDShK>() || not IsValid(Mesh))
				{
					return false;
				}
				++Count;
				UE_LOG(LogTemp, Display, TEXT("EMPLACED_DSHK mesh=%s visible=%d hidden=%d socket=%s"),
					*Mesh->GetName(), Mesh->IsVisible(), Mesh->GetOwner()->IsHidden(), *Gun->GetWeaponSocket().ToString());
				if (TowerGun.IsValid())
				{
					continue;
				}
				TowerGun = Cast<UEmplacedDShK>(Gun);
				Emitter = Mesh->GetOwner()->FindComponentByClass<UBulletStreamComponent>();
				const FVector Aim = View.Aim(Controller, *Mesh->GetOwner(), *Gun);
				Hull.SetEngageGroundLocation(Aim);
				Gun->Fire(Aim);
			}
			return true;
		}

		bool CheckMounts(ABuildingExpansion& Building, ACPPController& Controller)
		{
			int32 Count = 0;
			TInlineComponentArray<UHullWeaponComponent*> Hulls(&Building);
			for (UHullWeaponComponent* Hull : Hulls)
			{
				if (not CheckHull(*Hull, Controller, Count))
				{
					return false;
				}
			}
			UE_LOG(LogTemp, Display, TEXT("EMPLACED_DSHK %s guns=%d"), *Building.GetName(), Count);
			const int32 Expected = Building.GetName().Contains(TEXT("MGBunkerOneCamoed")) ? 2 : 1;
			return Count == Expected;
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
			if (Now < 3.)
			{
				return true;
			}
			if (Buildings.IsEmpty())
			{
				SpawnedAt = Now;
				return Spawn(World) || Finish(TEXT("FAIL emplacement spawn"));
			}
			if (Now - SpawnedAt < 2.)
			{
				return true;
			}
			if (Now - SpawnedAt > 15.)
			{
				UE_LOG(LogTemp, Error, TEXT("EMPLACED_DSHK ammo=%d emitter=%s sections=%d"),
					TowerGun.IsValid() ? TowerGun->GetCurrentMagCapacity() : -1,
					*GetNameSafe(Emitter.Get()), Emitter.IsValid() ? Emitter->GetNumSections() : -1);
				return Finish(TEXT("FAIL emplacement timeout"));
			}
			if (not TowerGun.IsValid())
			{
				for (const auto& Building : Buildings)
				{
					if (not Building.IsValid() || not CheckMounts(*Building.Get(), *Controller))
					{
						return Finish(TEXT("FAIL emplacement weapon"));
					}
				}
			}
			CheckAudio(World);
			if (CapturedAt > 0.)
			{
				return Now - CapturedAt < 1. || Finish(HeardReport->Load()
					? TEXT("PASS emplaced DShK") : TEXT("FAIL no emplacement audio"));
			}
			const FProcMeshSection* Section = Emitter.IsValid() ? Emitter->GetProcMeshSection(0) : nullptr;
			if (Section && Section->bSectionVisible && Section->ProcVertexBuffer.ContainsByPredicate([](const FProcMeshVertex& Vertex)
			{
				return Vertex.Color.R > 240 && Vertex.Color.G < 10 && Vertex.Color.A > 200;
			}))
			{
				// Allow the camera and muzzle to settle, then capture consecutive phases of the burst.
				constexpr int32 LastFrame = 20;
				++View.Pictures;
				if (View.Pictures >= 5)
				{
					const FString Path = FString::Printf(TEXT("BulletStream/Emplacement%02d.png"), View.Pictures);
					FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / Path, false, false);
				}
				if (View.Pictures == LastFrame)
				{
					CapturedAt = Now;
				}
			}
			return true;
		}
	};

	/**
	 * Spawn both command tanks and fire everything at open ground: the hull MG must be the overloaded MG 42 stream (blue
	 * vertices, commander loop, overload mag) and the coaxial MG 34 must stay a trace weapon. Counts rounds per gun as a
	 * fire-rate check and captures frames of hull and coax firing side by side.
	 */
	struct FCommanderRun
	{
		struct FGun
		{
			TWeakObjectPtr<UWeaponState> Hull;
			TWeakObjectPtr<UWeaponState> Coax;
			TWeakObjectPtr<UBulletStreamComponent> Emitter;
			int32 HullRounds = 0;
			int32 CoaxRounds = 0;
			int32 HullAmmo = 0;
			int32 CoaxAmmo = 0;
			bool bBlue = false;
			bool bHeardCue = false;
		};
		TArray<TWeakObjectPtr<ATankMaster>> Tanks;
		TArray<FGun> Guns;
		FRun View;
		double StartedAt = -1.;
		double SpawnedAt = -1.;
		double FiringAt = -1.;
		int32 Pictures = 0;

		bool Spawn(UWorld& World)
		{
			const FString Root = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/");
			for (const TCHAR* Name : {TEXT("PanzerIV/Ger_Vehicle_PanzerIV_Commander"),
			                          TEXT("PanzerIII/Ger_Vehicle_PanzerIII_J_Commander")})
			{
				const FString Asset(Name);
				const FString Path = Root + Asset + TEXT(".") + FPaths::GetBaseFilename(Asset) + TEXT("_C");
				UClass* TankClass = LoadClass<ATankMaster>(nullptr, *Path);
				constexpr float Spacing = 1250.f;
				const FVector Anchor(16796.f, -15808.f + Tanks.Num() * Spacing, 0.f);
				FVector Ground;
				if (not TankClass || not GlobalAbilityHelpers::TryFindGroundLocation(&World, Anchor, Ground))
				{
					UE_LOG(LogTemp, Error, TEXT("CMD_MG42_TEST cannot spawn %s"), *Path);
					return false;
				}
				FActorSpawnParameters Params;
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				Tanks.Add(World.SpawnActor<ATankMaster>(TankClass, Ground + FVector::UpVector * 100,
				                                        FRotator::ZeroRotator, Params));
			}
			return true;
		}

		bool Arm(ACPPController& Controller, ATankMaster& Tank)
		{
			FGun Gun;
			for (UHullWeaponComponent* Hull : Tank.GetHullWeapons())
			{
				for (UWeaponState* State : IsValid(Hull) ? Hull->GetWeapons() : TArray<UWeaponState*>())
				{
					if (not IsValid(State))
					{
						continue;
					}
					const EWeaponName Name = State->GetRawWeaponData().WeaponName;
					UE_LOG(LogTemp, Display, TEXT("CMD_MG42_TEST %s hull weapon %s class=%s mag=%d cooldown=%.3f reload=%.3f acc=%d dmg=%.2f"),
						*Tank.GetName(), *Global_GetWeaponEnumAsString(Name), *State->GetClass()->GetName(),
						State->GetRawWeaponData().MagCapacity, State->GetRawWeaponData().BaseCooldown,
						State->GetRawWeaponData().ReloadSpeed, State->GetRawWeaponData().Accuracy,
						State->GetRawWeaponData().BaseDamage);
					if (Name != EWeaponName::Ger_TankMG_42 || not State->IsA<UWeaponStateBulletStream>())
					{
						UE_LOG(LogTemp, Error, TEXT("CMD_MG42_TEST hull is not the MG 42 stream on %s"), *Tank.GetName());
						return false;
					}
					Gun.Hull = State;
					Gun.HullAmmo = State->GetCurrentMagCapacity();
					Gun.Emitter = State->GetWeaponMeshComponent()->GetOwner()->FindComponentByClass<UBulletStreamComponent>();
					Hull->SetEngageGroundLocation(View.Aim(Controller, Tank, *State));
				}
			}
			for (ACPPTurretsMaster* Turret : Tank.GetTurrets())
			{
				for (UWeaponState* State : IsValid(Turret) ? Turret->GetWeapons() : TArray<UWeaponState*>())
				{
					if (not IsValid(State) || State->GetRawWeaponData().WeaponCalibre > 10.f)
					{
						continue;
					}
					const EWeaponName Name = State->GetRawWeaponData().WeaponName;
					UE_LOG(LogTemp, Display, TEXT("CMD_MG42_TEST %s coax weapon %s class=%s mag=%d cooldown=%.3f"),
						*Tank.GetName(), *Global_GetWeaponEnumAsString(Name), *State->GetClass()->GetName(),
						State->GetRawWeaponData().MagCapacity, State->GetRawWeaponData().BaseCooldown);
					if (State->IsA<UWeaponStateBulletStream>() || Name == EWeaponName::Ger_TankMG_42)
					{
						UE_LOG(LogTemp, Error, TEXT("CMD_MG42_TEST coax was swapped on %s"), *Tank.GetName());
						return false;
					}
					Gun.Coax = State;
					Gun.CoaxAmmo = State->GetCurrentMagCapacity();
					// Aim the main turret slightly to the side so hull and coax streams read apart in the capture.
					Turret->SetEngageGroundLocation(View.Aim(Controller, Tank, *State) + Tank.GetActorRightVector() * 260.f);
				}
			}
			if (not Gun.Hull.IsValid() || not Gun.Emitter.IsValid())
			{
				UE_LOG(LogTemp, Error, TEXT("CMD_MG42_TEST missing hull stream on %s"), *Tank.GetName());
				return false;
			}
			Guns.Add(Gun);
			return true;
		}

		static void Count(int32& Last, int32& Rounds, const UWeaponState* State)
		{
			if (not IsValid(State))
			{
				return;
			}
			const int32 Now = State->GetCurrentMagCapacity();
			Rounds += Now < Last ? Last - Now : 0;
			Last = Now;
		}

		void Watch(FGun& Gun)
		{
			Count(Gun.HullAmmo, Gun.HullRounds, Gun.Hull.Get());
			Count(Gun.CoaxAmmo, Gun.CoaxRounds, Gun.Coax.Get());
			UBulletStreamComponent* Emitter = Gun.Emitter.Get();
			if (not Emitter)
			{
				return;
			}
			const FProcMeshSection* Section = Emitter->GetProcMeshSection(0);
			if (Section && Section->bSectionVisible && Section->ProcVertexBuffer.ContainsByPredicate(
				[](const FProcMeshVertex& Vertex) { return Vertex.Color.B > 240 && Vertex.Color.R < 170 && Vertex.Color.A > 150; }))
			{
				Gun.bBlue = true;
			}
			for (USceneComponent* Child : Emitter->GetAttachChildren())
			{
				const UAudioComponent* Audio = Cast<UAudioComponent>(Child);
				if (Audio && Audio->IsPlaying() && Audio->Sound
					&& Audio->Sound->GetName() == TEXT("Cue_CommanderMG42_Overload"))
				{
					if (not Gun.bHeardCue)
					{
						UE_LOG(LogTemp, Display, TEXT("CMD_MG42_TEST loop %s looping=%d duration=%.3f"),
							*Audio->Sound->GetName(), Audio->Sound->IsLooping(), Audio->Sound->GetDuration());
					}
					Gun.bHeardCue = true;
				}
			}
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
			if (Now - StartedAt > 40.)
			{
				return Finish(TEXT("FAIL commander MG 42 timeout"));
			}
			if (Now - StartedAt < 3.)
			{
				return true;
			}
			if (Tanks.IsEmpty())
			{
				SpawnedAt = Now;
				return Spawn(World) || Finish(TEXT("FAIL commander spawn"));
			}
			// Let the default behaviours (Beh_CommanderMgs) land before reading the stats.
			if (Now - SpawnedAt < 3.)
			{
				return true;
			}
			if (FiringAt < 0.)
			{
				FiringAt = Now;
				for (const TWeakObjectPtr<ATankMaster>& Tank : Tanks)
				{
					if (not Tank.IsValid() || not Arm(*Controller, *Tank.Get()))
					{
						return Finish(TEXT("FAIL commander mounts"));
					}
				}
				// Keep the camera on the first tank (Aim moved it to each in turn).
				View.Aim(*Controller, *Tanks[0].Get(), *Guns[0].Hull.Get());
				return true;
			}
			for (FGun& Gun : Guns)
			{
				Watch(Gun);
			}
			const double Firing = Now - FiringAt;
			if (Guns[0].bBlue && Pictures < 6 && Firing > 1. + Pictures * .35)
			{
				FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()
					/ FString::Printf(TEXT("CommanderMG42/Shot%d.png"), Pictures), false, false);
				++Pictures;
			}
			constexpr double Window = 15.;
			if (Firing < Window)
			{
				return true;
			}
			bool bPass = true;
			for (int32 Index = 0; Index < Guns.Num(); ++Index)
			{
				const FGun& Gun = Guns[Index];
				UE_LOG(LogTemp, Display, TEXT("CMD_MG42_TEST %s rounds in %.0f s: hull MG 42=%d coax MG 34=%d blue=%d cue=%d hullmag=%d"),
					*GetNameSafe(Tanks[Index].Get()), Window, Gun.HullRounds, Gun.CoaxRounds, Gun.bBlue, Gun.bHeardCue,
					Gun.Hull.IsValid() ? Gun.Hull->GetRawWeaponData().MagCapacity : -1);
				bPass = bPass && Gun.bBlue && Gun.bHeardCue && Gun.HullRounds >= BurstSize;
			}
			return Finish(bPass ? TEXT("PASS commander MG 42") : TEXT("FAIL commander MG 42 checks"));
		}
	};

	static FAutoConsoleCommandWithWorld RunCommander(TEXT("RTS.Test.CommanderMG42"),
		TEXT("Fire the command tanks' hull MG 42 and coax MG 34 on UT_Nomadics, then exit."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (not World || not World->IsGameWorld() || not World->GetMapName().Contains(TEXT("UT_Nomadics")))
			{
				return;
			}
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
				[WeakWorld = TWeakObjectPtr<UWorld>(World), Test = FCommanderRun()](float) mutable
				{
					return WeakWorld.IsValid() && Test.Step(*WeakWorld.Get());
				}));
		}));

	static FAutoConsoleCommandWithWorld RunEmplaced(TEXT("RTS.Test.EmplacedDShK"),
		TEXT("Check Soviet fortification heavy MGs on UT_Nomadics, then exit."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (not World || not World->IsGameWorld() || not World->GetMapName().Contains(TEXT("UT_Nomadics")))
			{
				return;
			}
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
				[WeakWorld = TWeakObjectPtr<UWorld>(World), Test = FEmplacementRun()](float) mutable
				{
					return WeakWorld.IsValid() && Test.Step(*WeakWorld.Get());
				}));
		}));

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
