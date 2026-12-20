// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "EngineUtils.h"
#include "Components/SkeletalMeshComponent.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Buildings/BuildingExpansion/RepairCrewBehaviour.h"
#include "RTS_Survival/Subsystems/RadiusSubsystem/RTSRadiusPoolSubsystem/RTSRadiusPoolSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Enemy/StrategicAI/StrategicAIHelpers.h"

ABuildingExpansion* MapTest_BuildSovietRepairPost(UWorld& World, int32 Player);

namespace RepairPostTest
{
	constexpr int32 ExpectedCrew = 3;
	constexpr float StartHealth = 0.5f;
	constexpr float TestSpeed = 3.f;

	/** @brief Exercise a real crew in RTS_ToCopySmall with -ExecCmds=RTS.RepairPost.Validate. */
	struct FScenario
	{
		TWeakObjectPtr<UWorld> World;
		TWeakObjectPtr<ABuildingExpansion> Post;
		TWeakObjectPtr<UHealthComponent> Tank;
		TWeakObjectPtr<UHealthComponent> Structure;
		TWeakObjectPtr<UHealthComponent> Distant;
		TSet<uint32> InitialUnits;
		float Started = -1.f;
		int32 Stage = 0;
		bool bSuccess = true;
		const bool bSoviet = FParse::Param(FCommandLine::Get(), TEXT("SovietRepairPost"));
		TWeakObjectPtr<ANomadicVehicle> Headquarters;

		void Check(const bool bCondition, const TCHAR* Label)
		{
			bSuccess &= bCondition;
			UE_LOG(LogTemp, Display, TEXT("REPAIR_POST_TEST %s %s"), bCondition ? TEXT("PASS") : TEXT("FAIL"), Label);
		}

		TArray<ASquadUnit*> Workers(UWorld& Level) const
		{
			TArray<ASquadUnit*> Result;
			for (TActorIterator<ASquadUnit> Soldier(&Level); Soldier; ++Soldier)
			{
				if (Soldier->IsUnitAlive() && not InitialUnits.Contains(Soldier->GetUniqueID()) &&
					Soldier->GetName().Contains(bSoviet ? TEXT("Rus_Inf_RepairPost") : TEXT("Ger_Inf_Scavenger")))
				{
					Result.Add(*Soldier);
				}
			}
			return Result;
		}

		AActor* Spawn(UWorld& Level, const TCHAR* Path, const FVector& Position) const
		{
			UClass* Type = LoadClass<AActor>(nullptr, Path);
			FVector Ground;
			if (not Type || not GlobalAbilityHelpers::TryFindGroundLocation(&Level, Position, Ground))
			{
				return nullptr;
			}
			return FRTSUnitOwnerSpawning::SpawnUnitForPlayer(Level, Type, FTransform(Ground), bSoviet ? RTSPlayers::FirstAIPlayer : RTSPlayers::HumanPlayer);
		}

		static UHealthComponent* Damage(AActor* Unit)
		{
			UHealthComponent* Health = IsValid(Unit) ? Unit->FindComponentByClass<UHealthComponent>() : nullptr;
			if (not IsValid(Health))
			{
				return nullptr;
			}
			Health->SetCurrentHealth(Health->GetMaxHealth() * StartHealth);
			return Health;
		}

		void SetUpSoviet(UWorld& Level, const FVector& Origin)
		{
			ANomadicVehicle* HQ = Cast<ANomadicVehicle>(Spawn(Level, TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/RusHQ/Rus_HQ_Truck.Rus_HQ_Truck_C"), Origin));
			Headquarters = HQ;
			if (not IsValid(HQ))
			{
				Check(false, TEXT("HQ spawn"));
				return;
			}
			HQ->InitializeSovietHeadquarters();
			Check(HQ->GetUnlockedBuildingExpansionTypes().ContainsByPredicate([](const FBxpOptionData& Option)
			{
				return Option.ExpansionType == EBuildingExpansionType::BTX_RusRepairPost;
			}), TEXT("Soviet HQ option"));
			HQ->CreateBuildingAtLocation(HQ->GetActorLocation(), FRotator::ZeroRotator, true);
			Stage = -1;
		}

		void BuildSovietPost(UWorld& Level, ANomadicVehicle* HQ)
		{
			Stage = 0;
			Started = Level.GetTimeSeconds();
			const FVector Origin = HQ->GetActorLocation();
			Check(HQ->ShippingTest_ForceFinishConversionToBuilding(), TEXT("HQ deploy"));
			Post = MapTest_BuildSovietRepairPost(Level, RTSPlayers::FirstAIPlayer);
			Check(Post.IsValid() && Post->GetBuildingExpansionType() == EBuildingExpansionType::BTX_RusRepairPost
				&& Post->GetBuildingExpansionOwner().GetObject() == HQ && HQ->GetBuildingExpansionAtIndex(0) == Post.Get(),
				TEXT("Soviet post attached to HQ slot"));
			if (not Post.IsValid())
			{
				return;
			}
			Check(not MapTest_BuildSovietRepairPost(Level, RTSPlayers::FirstAIPlayer), TEXT("no duplicate post"));
			const FVector Outward = (Post->GetActorLocation() - Origin).GetSafeNormal2D();
			const TCHAR* TankPath = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C");
			Tank = Damage(Spawn(Level, TankPath, Post->GetActorLocation() + Outward * 1200.f));
			Structure = Damage(HQ);
			Distant = Damage(Spawn(Level, TankPath, Post->GetActorLocation() - Outward * 4200.f));
			Check(Tank.IsValid() && Structure.IsValid() && Distant.IsValid(), TEXT("Soviet damage targets"));
		}

		void SetUp(UWorld& Level)
		{
			for (ASquadUnit* Soldier : Workers(Level))
			{
				InitialUnits.Add(Soldier->GetUniqueID());
			}
			const ACPPGameState* State = Level.GetGameState<ACPPGameState>();
			if (not IsValid(State))
			{
				Check(false, TEXT("game state"));
				return;
			}
			if (bSoviet)
			{
				SetUpSoviet(Level, FVector(-2642.f, -4082.f, 0.f));
				return;
			}
			const FNomadicData Data = State->GetNomadicDataOfPlayer(RTSPlayers::HumanPlayer, ENomadicSubtype::Nomadic_GerCommunicationCenter);
			Check(Data.BuildingExpansionOptions.ContainsByPredicate([](const FBxpOptionData& Option)
			{
				return Option.ExpansionType == EBuildingExpansionType::BTX_GerRepairPost;
			}), TEXT("T2 option"));
			const FVector Origin(-2642.f, -4082.f, 0.f);
			const TCHAR* TankPath = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C");
			Post = Cast<ABuildingExpansion>(Spawn(Level, TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/RepairPost/Ger_Bxp_RepairPost.Ger_Bxp_RepairPost_C"), Origin));
			Check(Post.IsValid() && Post->GetBuildingExpansionType() == EBuildingExpansionType::BTX_GerRepairPost, TEXT("post type"));
			Tank = Damage(Spawn(Level, TankPath, Origin + FVector(1000.f, 900.f, 0.f)));
			Structure = Damage(Spawn(Level, TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/HQ/HQRadar/Ger_Bxp_HQRadar.Ger_Bxp_HQRadar_C"), Origin + FVector(-1100.f, 900.f, 0.f)));
			Distant = Damage(Spawn(Level, TankPath, Origin + FVector(4200.f, 0.f, 0.f)));
			Check(Tank.IsValid() && Structure.IsValid() && Distant.IsValid(), TEXT("damage targets"));
		}

		void CheckHover(const TArray<ASquadUnit*>& Crew)
		{
			UBehaviourComp* Behaviours = Post->FindComponentByClass<UBehaviourComp>();
			const URepairCrewBehaviour* Hover = IsValid(Behaviours)
				? Cast<URepairCrewBehaviour>(Behaviours->GetBehaviourByClass(URepairCrewBehaviour::StaticClass())) : nullptr;
			Check(IsValid(Hover), TEXT("repair crew behaviour installed"));
			if (not IsValid(Hover))
			{
				return;
			}
			TArray<bool> Previous;
			for (const ASquadUnit* Worker : Crew)
			{
				Previous.Add(Worker->GetMesh()->bRenderCustomDepth);
			}
			const FBehaviourUIData Data = Hover->GetUIData();
			Behaviours->OnBehaviourHovered(true, Data);
			const URTSRadiusPoolSubsystem* Pool = Post->GetWorld()->GetSubsystem<URTSRadiusPoolSubsystem>();
			const int32 Radius = Hover->GetShownRadiusId();
			Check(IsValid(Pool) && Pool->GetIsRTSRadiusIdActive(Radius), TEXT("hover shows repair radius"));
			Check(Hover->GetVisibleDotCount() > 0, TEXT("hover shows dots"));
			constexpr int32 RadixiteStencil = 1;
			for (const ASquadUnit* Worker : Crew)
			{
				const USkeletalMeshComponent* Mesh = Worker->GetMesh();
				Check(Mesh->bRenderCustomDepth && Mesh->CustomDepthStencilValue == RadixiteStencil, TEXT("worker outlined"));
			}
			Behaviours->OnBehaviourHovered(false, Data);
			Check(IsValid(Pool) && not Pool->GetIsRTSRadiusIdActive(Radius) && Hover->GetVisibleDotCount() == 0,
			      TEXT("hover clears radius and dots"));
			for (int32 Index = 0; Index < Crew.Num(); ++Index)
			{
				Check(Crew[Index]->GetMesh()->bRenderCustomDepth == Previous[Index], TEXT("worker outline restored"));
			}
		}

		void Advance(UWorld& Level, const float Elapsed)
		{
			const auto Crew = Workers(Level);
			if (Stage == 0 && Elapsed >= 16.f)
			{
				Check(Crew.Num() == ExpectedCrew, TEXT("initial three"));
				CheckHover(Crew);
				UE_LOG(LogTemp, Display, TEXT("REPAIR_POST_TEST HP vehicle=%.3f building=%.3f"),
					Tank.IsValid() ? Tank->GetHealthPercentage() : 0.f,
					Structure.IsValid() ? Structure->GetHealthPercentage() : 0.f);
				if (bSoviet)
				{
					Check(Headquarters.IsValid() && Headquarters->IsBuildingAbleToExpand(), TEXT("HQ remains deployed"));
					for (ASquadUnit* Worker : Crew)
					{
						Check(FRTSPlayers::GetOwningPlayerOfActor(Worker) == RTSPlayers::FirstAIPlayer
							&& FStrategicAIHelpers::GetIsExcludedFromEnemyUnitPools(Worker->GetSquadControllerChecked()),
							TEXT("Soviet ownership and crew reserved"));
					}
				}
				Check(Tank.IsValid() && Tank->GetHealthPercentage() > StartHealth, TEXT("vehicle repaired"));
				Check(Structure.IsValid() && Structure->GetHealthPercentage() > StartHealth, TEXT("structure repaired"));
				Check(Distant.IsValid() && FMath::IsNearlyEqual(Distant->GetHealthPercentage(), StartHealth), TEXT("outside range ignored"));
				if (not Crew.IsEmpty())
				{
					Crew[0]->TakeFatalDamage();
				}
				++Stage;
			}
			else if (Stage == 1 && Elapsed >= 21.f)
			{
				Check(Crew.Num() == ExpectedCrew - 1, TEXT("one casualty, delayed replacement"));
				++Stage;
			}
			else if (Stage == 2 && Elapsed >= 36.f)
			{
				Check(Crew.Num() == ExpectedCrew, TEXT("replacement"));
				Post->StartPackUpBuildingExpansion(10.f);
				++Stage;
			}
			else if (Stage == 3 && Elapsed >= 39.f)
			{
				Check(Crew.IsEmpty(), TEXT("packed crew removed"));
				Post->CancelPackUpBuildingExpansion();
				++Stage;
			}
			else if (Stage == 4 && Elapsed >= 44.f)
			{
				Check(Crew.Num() == ExpectedCrew, TEXT("cancel restores three"));
				CheckHover(Crew);
				if (bSoviet && Headquarters.IsValid())
				{
					Headquarters->TakeFatalDamage();
				}
				else
				{
					Post->TakeFatalDamage();
				}
				++Stage;
			}
			else if (Stage == 5 && Elapsed >= 64.f)
			{
				Check(Crew.IsEmpty(), TEXT("destroyed post stays empty"));
				Check(not Post.IsValid() || not Post->IsUnitAlive(), TEXT("post dead"));
				++Stage;
			}
		}

		bool Tick(float)
		{
			UWorld* Level = World.Get();
			if (not IsValid(Level))
			{
				return false;
			}
			ACPPController* Controller = FRTS_Statics::GetRTSController(Level);
			if (not IsValid(Controller))
			{
				return true;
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
			if (Level->GetTimeSeconds() < 5.f)
			{
				return true;
			}
			if (Started < 0.f)
			{
				Started = Level->GetTimeSeconds();
				SetUp(*Level);
				UGameplayStatics::SetGlobalTimeDilation(Level, TestSpeed);
			}
			if (Stage == -1 && Headquarters.IsValid())
			{
				// Let the truck finish its pending move before advancing the headless deployment animation.
				constexpr float DeploymentDelay = 5.f;
				if (Level->GetTimeSeconds() - Started < DeploymentDelay)
				{
					return true;
				}
				BuildSovietPost(*Level, Headquarters.Get());
			}
			if (Stage >= 5 || Post.IsValid())
			{
				Advance(*Level, Level->GetTimeSeconds() - Started);
				if (Stage < 6)
				{
					return true;
				}
			}
			else
			{
				Check(false, TEXT("post survived setup"));
			}
			UE_LOG(LogTemp, Display, TEXT("REPAIR_POST_TEST RESULT %s"), bSuccess ? TEXT("PASS") : TEXT("FAIL"));
			Controller->ConsoleCommand(TEXT("quit"));
			return false;
		}
	};

	static FAutoConsoleCommandWithWorld Validate(TEXT("RTS.RepairPost.Validate"), TEXT("Run on RTS_ToCopySmall only"),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (not IsValid(World) || not World->IsGameWorld() || not World->GetMapName().EndsWith(TEXT("RTS_ToCopySmall")))
			{
				return;
			}
			const TSharedRef<FScenario> Test = MakeShared<FScenario>();
			Test->World = World;
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Test](const float Delta)
			{
				return Test->Tick(Delta);
			}), 0.2f);
		}));
}

#endif
