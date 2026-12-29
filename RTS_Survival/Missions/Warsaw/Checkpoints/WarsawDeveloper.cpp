// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawDeveloper.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "EngineUtils.h"
#include "Components/DecalComponent.h"
#include "Engine/DamageEvents.h"
#include "GameFramework/WorldSettings.h"
#include "Materials/Material.h"
#include "Particles/ParticleSystem.h"
#include "Particles/ParticleSystemComponent.h"
#include "UObject/UObjectIterator.h"
#include "HAL/IConsoleManager.h"
#include "TimerManager.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Enemy/Convoy/ConvoyRoute.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Environment/Warsaw/Death/WarsawDeathSubsystem.h"
#include "RTS_Survival/Environment/Warsaw/Death/WarsawTruckWay.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Interfaces/AttackMove/AttackMoveSight.h"
#include "RTS_Survival/Missions/Warsaw/Checkpoints/WarsawStartSubsystem.h"
#include "RTS_Survival/Missions/Warsaw/Data/WarsawData.h"
#include "RTS_Survival/Missions/Warsaw/Director/WarsawDirector.h"
#include "RTS_Survival/Missions/Warsaw/Enemy/WarsawEnemyPart.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawConvoysPart.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawPlayerPart.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawSitesPart.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawTrucksPart.h"
#include "RTS_Survival/Missions/Warsaw/Poles/WarsawPolesPart.h"
#include "RTS_Survival/Missions/Warsaw/Stages/WarsawStage.h"
#include "RTS_Survival/Missions/Warsaw/State/WarsawStateful.h"
#include "RTS_Survival/Missions/Warsaw/Tests/WarsawNavProbe.h"
#include "RTS_Survival/Missions/Warsaw/Tests/WarsawPlateProbe.h"
#include "RTS_Survival/Missions/Warsaw/Tests/WarsawSight.h"
#include "RTS_Survival/Missions/Warsaw/Tests/WarsawSightProbe.h"
#include "RTS_Survival/Missions/Warsaw/Trucks/WarsawGrainTruck.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
// Last: it leans on what the headers above bring in.
#include "RTS_Survival/Resources/Harvester/Harvester.h"

namespace WarsawDeveloperPrivate
{
	using FWords = TArray<FString>;

	/** Finds an enum value by its name (Brewery, South ...). */
	template <typename TEnum>
	bool TryParse(const FWords& Words, const int32 Index, TEnum& OutValue)
	{
		if (not Words.IsValidIndex(Index))
		{
			return false;
		}
		const int64 Value = StaticEnum<TEnum>()->GetValueByNameString(Words[Index]);
		if (Value == INDEX_NONE)
		{
			return false;
		}
		OutValue = static_cast<TEnum>(Value);
		return true;
	}

	float GetNumber(const FWords& Words, const int32 Index, const float Fallback)
	{
		return Words.IsValidIndex(Index) ? FCString::Atof(*Words[Index]) : Fallback;
	}

	/** What the silos, gates and yards on the map really show, to compare with the state of the rules. */
	FString DescribeWorld(const AWarsawDirector& Director)
	{
		TArray<FString> Rows;
		for (TActorIterator<AActor> It(Director.GetWorld()); It; ++It)
		{
			if (not It->Implements<UWarsawStateful>() || It->Tags.IsEmpty())
			{
				continue;
			}
			Rows.Add(FString::Printf(TEXT("%s:%d"), *It->Tags[0].ToString(), IWarsawStateful::Execute_GetWarsawState(*It)));
		}
		Rows.Sort();
		return FString::Join(Rows, TEXT(","));
	}

	const FString NeedsPocket = TEXT("Needs a pocket: Brewery, Power or OldTown.");

	FString Go(AWarsawDirector& Director, const FWords& Words)
	{
		if (Words.IsValidIndex(1) && UWarsawStartSubsystem::Go(Director, FName(*Words[1])))
		{
			return TEXT("Loading ") + Words[1];
		}
		return TEXT("Unknown checkpoint; see Warsaw List.");
	}

	FString List(AWarsawDirector& Director, const FWords&)
	{
		FString Text;
		if (IsValid(Director.GetCheckpoints()))
		{
			for (const FWarsawCheckpoint& Row : Director.GetCheckpoints()->Checkpoints)
			{
				Text += FString::Printf(TEXT("\n%-14s %s"), *Row.Name.ToString(), *Row.LookAt);
			}
		}
		return Text;
	}

	FString State(AWarsawDirector& Director, const FWords&)
	{
		return WarsawDeveloper::Describe(Director);
	}

	FString Finish(AWarsawDirector& Director, const FWords&)
	{
		const EWarsawStageId Stage = Director.GetState().Stage;
		if (Stage == EWarsawStageId::Praga)
		{
			Director.GetPlayerPart()->DeployHeadquartersNow();
			Director.GetTrucks()->CaptureStranded();
		}
		if (Stage == EWarsawStageId::Pockets)
		{
			Director.GetEnemyPart()->KillGarrison(TEXT("g_gate"));
			Director.EditRules().NoteGateGarrisonDead();
		}
		Director.EditRules().FinishStage();
		return TEXT("Finished ") + UEnum::GetValueAsString(Stage);
	}

	FString Convoy(AWarsawDirector& Director, const FWords& Words)
	{
		EWarsawRoad Road = EWarsawRoad::None;
		(void)TryParse(Words, 1, Road);
		if (Words.Contains(TEXT("Broken")))
		{
			Director.GetConvoys()->BreakNextRoad();
			return TEXT("The next convoy gets a road nobody can drive");
		}
		Director.EditRules().SendConvoyNow(Road);
		return TEXT("Convoy sent");
	}

	FString Raid(AWarsawDirector& Director, const FWords& Words)
	{
		EWarsawRaidTarget Target;
		if (not TryParse(Words, 1, Target))
		{
			return TEXT("Needs a target: IslandNorth, IslandSouth, Power, Brewery, OldTown or Praga.");
		}
		Director.EditRules().SendRaidNow(Target);
		return TEXT("Raid sent");
	}

	FString Food(AWarsawDirector& Director, const FWords& Words)
	{
		EWarsawPocket Pocket;
		if (not TryParse(Words, 1, Pocket) || Pocket == EWarsawPocket::None)
		{
			return NeedsPocket;
		}
		constexpr float Percent = 100.f;
		Director.EditRules().SetFood(Pocket, GetNumber(Words, 2, Percent) / Percent);
		return TEXT("Food set");
	}

	FString Feed(AWarsawDirector& Director, const FWords& Words)
	{
		EWarsawPocket Pocket;
		if (not TryParse(Words, 1, Pocket) || Pocket == EWarsawPocket::None)
		{
			return NeedsPocket;
		}
		const int32 Trucks = FMath::Clamp(FMath::RoundToInt32(GetNumber(Words, 2, 1.f)), 1, 20);
		for (int32 Truck = 0; Truck < Trucks; ++Truck)
		{
			(void)Director.EditRules().NoteTruckDelivered(Pocket);
		}
		return FString::Printf(TEXT("%d trucks delivered"), Trucks);
	}

	FString Block(AWarsawDirector& Director, const FWords& Words)
	{
		EWarsawPocket Pocket = EWarsawPocket::None;
		if (not TryParse(Words, 1, Pocket) || Pocket == EWarsawPocket::None)
		{
			return NeedsPocket;
		}
		Director.GetEnemyPart()->BlockNow(Pocket);
		return TEXT("A raid stands on the road");
	}

	/** Damage from nobody, so the mission has to notice the wreck by itself. */
	FString Shell(AWarsawDirector& Director, const FWords& Words)
	{
		AActor* const Target = Words.IsValidIndex(1) ? Director.FindTagged(FName(*Words[1])) : nullptr;
		if (not IsValid(Target))
		{
			return TEXT("Needs a tag: WAR_Dump or WAR_Junction");
		}
		constexpr float MoreThanAnyHealth = 1.0e6f;
		const float Dealt = Target->TakeDamage(MoreThanAnyHealth, FDamageEvent(), nullptr, nullptr);
		return FString::Printf(TEXT("%.0f damage"), Dealt);
	}

	/** Grain in front of a captured truck, to watch it stop at the bloom and drive on. */
	/** Why a search for a way ended: the navigation was still building, or it stopped short of the goal. */
	FString DescribeSearch(const UWorld& World, const TArray<FVector>& Way, const FVector& Goal)
	{
		constexpr double CmPerMetre = 100.0;
		const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		const int32 Tasks = IsValid(Navigation) ? Navigation->GetNumRemainingBuildTasks() : -1;
		const double Left = Way.IsEmpty() ? -1.0 : FVector::Dist2D(Way.Last(), Goal) / CmPerMetre;
		const auto GetMetresOff = [&World](const FVector& Place)
		{
			FVector OnMesh;
			return UConvoyRouteLibrary::ProjectToVehicleNavmesh(&World, Place, OnMesh) ? FVector::Dist2D(Place, OnMesh) / CmPerMetre : -1.0;
		};
		return FString::Printf(TEXT("nav_tasks=%d points=%d metres_short=%.0f start_off=%.1f goal_off=%.1f from=%s goal=%s"), Tasks, Way.Num(),
		                       Left, Way.IsEmpty() ? -1.0 : GetMetresOff(Way[0]), GetMetresOff(Goal),
		                       Way.IsEmpty() ? TEXT("-") : *Way[0].ToCompactString(), *Goal.ToCompactString());
	}

	FString Spill(AWarsawDirector& Director, const FWords& Words)
	{
		constexpr float DefaultMetres = 60.f;
		constexpr double CmPerMetre = 100.0;
		constexpr int32 Loads = 1;
		UWarsawDeathSubsystem* const Death = Director.GetWorld()->GetSubsystem<UWarsawDeathSubsystem>();
		const FWarsawTruck* const Row = Director.GetTrucks()->GetTrucks().FindByPredicate([](const FWarsawTruck& Each)
		{
			return Each.Truck.IsValid();
		});
		TArray<FVector> Way;
		const bool bHasWay = Row != nullptr && UConvoyRouteLibrary::FindChainedVehiclePath(
			Director.GetWorld(), Row->Truck->GetActorLocation(), Row->Goal.GetLocation(), Way);
		if (not IsValid(Death) || Row == nullptr)
		{
			return TEXT("No captured truck is on its way");
		}
		// The bare search first, for the log: it fails when an end lies beside the vehicles' navmesh.
		const FString Search = FString::Printf(TEXT("bare_search=%d "), bHasWay)
			+ DescribeSearch(*Director.GetWorld(), Way, Row->Goal.GetLocation());
		if (not WarsawTruckWay::Find(Director.GetWorld(), Row->Truck->GetActorLocation(), Row->Goal.GetLocation(), Way))
		{
			return TEXT("No way found: ") + Search;
		}
		double Left = GetNumber(Words, 1, DefaultMetres) * CmPerMetre;
		for (int32 Index = 1; Index < Way.Num(); ++Index)
		{
			const double Leg = FVector::Dist(Way[Index - 1], Way[Index]);
			if (Leg < Left)
			{
				Left -= Leg;
				continue;
			}
			const FVector Place = FMath::Lerp(Way[Index - 1], Way[Index], Left / FMath::Max(Leg, 1.0));
			const bool bGrows = Death->SpillGrain(Place, Loads);
			return FString::Printf(TEXT("Grain at %s grows=%d %s"), *Place.ToCompactString(), bGrows, *Search);
		}
		return TEXT("The way is shorter than that");
	}

	/** @return Whether a truck from the headquarters reaches the yard of each pocket, and how far the goal lies from the navmesh. */
	FString Goals(AWarsawDirector& Director, const FWords&)
	{
		constexpr double CmPerMetre = 100.0;
		const AActor* const Base = Director.GetPlayerPart()->GetHeadquartersActor();
		if (not IsValid(Base))
		{
			return TEXT("No headquarters");
		}
		const UWorld* const World = Director.GetWorld();
		const FVector From = Director.GetGround(FVector2D(Base->GetActorLocation()) + FVector2D(-2500.0, 0.0));
		FString Text;
		for (const EWarsawPocket Pocket : {EWarsawPocket::Brewery, EWarsawPocket::Power, EWarsawPocket::OldTown})
		{
			const FVector Goal = Director.GetTrucks()->GetDeliveryPoint(Pocket).GetLocation();
			FVector OnMesh;
			const bool bIsNear = UConvoyRouteLibrary::ProjectToVehicleNavmesh(World, Goal, OnMesh);
			TArray<FVector> Way;
			const bool bIsBare = UConvoyRouteLibrary::FindChainedVehiclePath(World, From, Goal, Way);
			const bool bIsReached = WarsawTruckWay::Find(World, From, Goal, Way);
			Text += FString::Printf(TEXT("%s off=%.1f bare=%d reached=%d | "), *UEnum::GetValueAsString(Pocket),
			                        bIsNear ? FVector::Dist(Goal, OnMesh) / CmPerMetre : -1.0, bIsBare, bIsReached);
		}
		return Text;
	}

	FString Clear(AWarsawDirector& Director, const FWords& Words)
	{
		EWarsawPocket Pocket = EWarsawPocket::None;
		if (not TryParse(Words, 1, Pocket))
		{
			return TEXT("Needs a pocket: Brewery, Power or OldTown");
		}
		return FString::Printf(TEXT("%d raids gone"), Director.GetEnemyPart()->KillRaids(Pocket));
	}

	FString Kill(AWarsawDirector& Director, const FWords& Words)
	{
		EWarsawPocket Pocket;
		if (not TryParse(Words, 1, Pocket) || Pocket == EWarsawPocket::None)
		{
			return NeedsPocket;
		}
		Director.EditRules().KillPocketNow(Pocket);
		return TEXT("Pocket fallen");
	}

	FString Blow(AWarsawDirector& Director, const FWords& Words)
	{
		EWarsawSite Site;
		if (not TryParse(Words, 1, Site))
		{
			return TEXT("Needs a site: WeighStation, AmmoDump, RailJunction, PalmHouse or Boats.");
		}
		Director.EditRules().NoteSiteDone(Site);
		return TEXT("Site done");
	}

	FString Garrison(AWarsawDirector& Director, const FWords& Words)
	{
		if (not Words.IsValidIndex(1))
		{
			return TEXT("Needs a garrison: g_gate, g_court, g_island ...");
		}
		Director.GetEnemyPart()->KillGarrison(FName(*Words[1]));
		return TEXT("Garrison removed");
	}

	FString Assault(AWarsawDirector& Director, const FWords&)
	{
		Director.GetEnemyPart()->KillGarrison(TEXT("g_gate"));
		Director.EditRules().NoteGateGarrisonDead();
		Director.EditRules().NoteNearCitadel();
		return TEXT("Gate garrison removed, late division called");
	}

	FString Breach(AWarsawDirector& Director, const FWords& Words)
	{
		const bool bIsBySecondWay = Words.IsValidIndex(1) && Words[1] == TEXT("Second");
		if (bIsBySecondWay)
		{
			Director.EditRules().OpenSecondWayNow();
		}
		else
		{
			(void)Assault(Director, Words);
		}
		Director.EditRules().NoteBreach(bIsBySecondWay);
		return TEXT("Breached");
	}

	FString SecondWay(AWarsawDirector& Director, const FWords&)
	{
		Director.EditRules().OpenSecondWayNow();
		return TEXT("Second way open");
	}

	FString Vault(AWarsawDirector& Director, const FWords& Words)
	{
		if (not Director.GetState().bIsBreached)
		{
			return TEXT("The vault does not burn yet; use Warsaw Breach first.");
		}
		constexpr float DefaultSeconds = 30.f;
		Director.EditRules().SetVaultLeft(GetNumber(Words, 1, DefaultSeconds));
		return TEXT("Vault time set");
	}

	FString Speed(AWarsawDirector& Director, const FWords& Words)
	{
		Director.SetTimeLapse(GetNumber(Words, 1, 1.f));
		return FString::Printf(TEXT("Mission clock x%.0f"), Director.GetTimeLapse());
	}

	FString Skip(AWarsawDirector& Director, const FWords& Words)
	{
		constexpr float DefaultSeconds = 60.f;
		constexpr float MostSeconds = 3600.f;
		const float Seconds = FMath::Clamp(GetNumber(Words, 1, DefaultSeconds), 0.f, MostSeconds);
		Director.SkipSeconds(Seconds);
		return FString::Printf(TEXT("%.0f s passed"), Seconds);
	}

	FString Truck(AWarsawDirector& Director, const FWords&)
	{
		const AActor* const Base = Director.GetPlayerPart()->GetHeadquartersActor();
		if (not IsValid(Base))
		{
			return TEXT("No headquarters");
		}
		const FVector2D Place = FVector2D(Base->GetActorLocation()) + FVector2D(-2500.0, 0.0);
		constexpr bool bIsCaptured = true;
		Director.GetTrucks()->SpawnTruck(Director.GetGround(Place), 0.f, bIsCaptured);
		return TEXT("Captured truck at the headquarters");
	}

	FString Send(AWarsawDirector& Director, const FWords& Words)
	{
		EWarsawPocket Pocket;
		if (not TryParse(Words, 1, Pocket) || Pocket == EWarsawPocket::None)
		{
			return NeedsPocket;
		}
		const TArray<FWarsawTruck>& Trucks = Director.GetTrucks()->GetTrucks();
		if (Trucks.IsEmpty())
		{
			return TEXT("No captured truck");
		}
		const int32 Number = Trucks.Last().Number;
		Director.GetTrucks()->Redirect(Number, Pocket);
		return FString::Printf(TEXT("Truck %d redirected"), Number);
	}

	FString Map(AWarsawDirector& Director, const FWords&)
	{
		return WarsawPlateProbe::ToggleMap(Director);
	}

	FString Plate(AWarsawDirector& Director, const FWords&)
	{
		return WarsawPlateProbe::Describe(Director);
	}

	FString Press(AWarsawDirector& Director, const FWords& Words)
	{
		EWarsawPocket Pocket;
		const bool bHasPocket = TryParse(Words, 1, Pocket) && Pocket != EWarsawPocket::None;
		return bHasPocket ? WarsawPlateProbe::Press(Director, Pocket) : FString(NeedsPocket);
	}

	FString Click(AWarsawDirector& Director, const FWords& Words)
	{
		EWarsawPocket Pocket;
		const bool bHasPocket = TryParse(Words, 1, Pocket) && Pocket != EWarsawPocket::None;
		return bHasPocket ? WarsawPlateProbe::Click(Director, Pocket) : FString(NeedsPocket);
	}

	FString Win(AWarsawDirector& Director, const FWords& Words)
	{
		if (not Director.GetState().bIsBreached)
		{
			(void)Breach(Director, {TEXT("Breach")});
		}
		Director.EditRules().NoteVaultReached();
		return TEXT("Vault reached");
	}

	FString March(AWarsawDirector& Director, const FWords& Words)
	{
		FVector Goal;
		const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(&Director);
		if (not Words.IsValidIndex(1) || not IsValid(Manager) || not Director.TryGetGround(FName(*Words[1]), Goal))
		{
			return TEXT("Needs a layout point: slip_n, weigh, dz_breach ...");
		}
		constexpr double ProjectCm = 3000.0;
		constexpr double GuardCm = 7000.0;
		const AActor* const Base = Director.GetPlayerPart()->GetHeadquartersActor();
		const bool bLeavesGuard = Words.Contains(TEXT("Guard")) && IsValid(Base);
		const bool bIsHalf = Words.Contains(TEXT("Half"));
		bool bIsTurn = false;
		int32 Count = 0;
		for (AActor* const Unit : SkirmishUnitOrders::GetCombatUnitsOfPlayer(*Manager, UWarsawSitesPart::HumanPlayer))
		{
			const bool bIsGuard = bLeavesGuard && FVector::Dist2D(Unit->GetActorLocation(), Base->GetActorLocation()) < GuardCm;
			if (bIsGuard || Director.GetPoles()->GetIsPole(Unit))
			{
				continue;
			}
			bIsTurn = not bIsTurn;
			if (bIsHalf && not bIsTurn)
			{
				continue;
			}
			const bool bIsSent = SkirmishUnitOrders::IssueAttackMove(*Unit, Goal, ProjectCm) == ESkirmishOrderResult::Issued;
			Count += bIsSent ? 1 : 0;
		}
		return FString::Printf(TEXT("%d units march"), Count);
	}

	FString Reinforce(AWarsawDirector& Director, const FWords& Words)
	{
		const FWarsawCheckpoint* const Row = Words.IsValidIndex(2) && IsValid(Director.GetCheckpoints())
			? Director.GetCheckpoints()->Find(FName(*Words[1])) : nullptr;
		if (Row == nullptr)
		{
			return TEXT("Needs a checkpoint and a layout point: Reinforce GateFight slip_m");
		}
		TArray<FEnemyPlacementUnit> Force = Row->Force;
		Force.SetNum(FMath::Clamp(FMath::RoundToInt32(GetNumber(Words, 3, static_cast<float>(Force.Num()))), 1, FMath::Max(1, Force.Num())));
		Director.GetPlayerPart()->SpawnForce(Force, FName(*Words[2]));
		return FString::Printf(TEXT("%d units on their way"), Force.Num());
	}

	bool TryGetTruckPlace(const AWarsawDirector& Director, FVector& OutPlace)
	{
		for (const FWarsawTruck& Row : Director.GetTrucks()->GetTrucks())
		{
			if (Row.Truck.IsValid())
			{
				OutPlace = Row.Truck->GetActorLocation();
				return true;
			}
		}
		return false;
	}

	FString Look(AWarsawDirector& Director, const FWords& Words)
	{
		const ACPPController* const Controller = Cast<ACPPController>(Director.GetWorld()->GetFirstPlayerController());
		FVector Goal;
		const bool bIsTruck = Words.IsValidIndex(1) && Words[1] == TEXT("truck") && TryGetTruckPlace(Director, Goal);
		if (not Words.IsValidIndex(1) || not IsValid(Controller)
			|| (not bIsTruck && not Director.TryGetGround(FName(*Words[1]), Goal)))
		{
			return TEXT("Needs a layout point or truck: hq, pocket_brewery, dz_breach ...");
		}
		Controller->FocusCameraOnLocation(Goal);
		return TEXT("Camera moved");
	}

	/** @return Whether the part stands in the picture and near enough to matter; OutScreen is its place in pixels. */
	bool GetIsOnScreen(const ACPPController& Controller, const USceneComponent& Part, FVector2D& OutScreen)
	{
		constexpr double FarthestCm = 20000.0;
		constexpr double MarginPixels = 150.0;
		int32 Width = 0;
		int32 Height = 0;
		Controller.GetViewportSize(Width, Height);
		FVector Eye;
		FRotator View;
		Controller.GetPlayerViewPoint(Eye, View);
		return Part.IsRegistered() && Part.IsVisible() && FVector::Dist(Eye, Part.GetComponentLocation()) < FarthestCm
			&& Controller.ProjectWorldLocationToScreen(Part.GetComponentLocation(), OutScreen)
			&& OutScreen.X > -MarginPixels && OutScreen.X < Width + MarginPixels
			&& OutScreen.Y > -MarginPixels && OutScreen.Y < Height + MarginPixels;
	}

	/** Names every effect, decal and area mark in the picture, with its owner and its place on the screen. */
	FString Effects(AWarsawDirector& Director, const FWords&)
	{
		const UWorld* const World = Director.GetWorld();
		const ACPPController* const Controller = Cast<ACPPController>(World->GetFirstPlayerController());
		if (not IsValid(Controller))
		{
			return TEXT("No camera");
		}
		int32 Count = 0;
		const auto Tell = [&Count, World, Controller](const USceneComponent& Part, const UObject* const Asset)
		{
			FVector2D Screen;
			if (Part.GetWorld() != World || not GetIsOnScreen(*Controller, Part, Screen))
			{
				return;
			}
			++Count;
			UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW effect %s at=(%.0f, %.0f) owner=%s part=%s"), *GetNameSafe(Asset),
			       Screen.X, Screen.Y, *GetNameSafe(Part.GetOwner()), *Part.GetName());
		};
		for (TObjectIterator<UFXSystemComponent> It; It; ++It)
		{
			if (It->IsActive())
			{
				Tell(**It, It->GetFXSystemAsset());
			}
		}
		for (TObjectIterator<UDecalComponent> It; It; ++It)
		{
			Tell(**It, It->GetDecalMaterial());
		}
		for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
		{
			UMaterialInterface* const Material = It->GetNumMaterials() > 0 ? It->GetMaterial(0) : nullptr;
			const FString Name = IsValid(Material) ? GetNameSafe(Material->GetBaseMaterial()) : FString();
			if (Name.Contains(TEXT("Radius")) || Name.Contains(TEXT("Area")) || Name.Contains(TEXT("Selection")) || Name.Contains(TEXT("Ring")))
			{
				Tell(**It, Material->GetBaseMaterial());
			}
		}
		return FString::Printf(TEXT("%d effects in the picture"), Count);
	}

	FString Tremble(AWarsawDirector& Director, const FWords& Words)
	{
		constexpr double DefaultSeconds = 10.0;
		return WarsawNavProbe::Tremble(*Director.GetWorld(), Words.IsValidIndex(1) ? FCString::Atod(*Words[1]) : DefaultSeconds);
	}

	FString Sight(AWarsawDirector& Director, const FWords& Words)
	{
		constexpr double DefaultSeconds = 60.0;
		return WarsawSightProbe::Watch(Director, Words.IsValidIndex(1) ? FCString::Atod(*Words[1]) : DefaultSeconds);
	}

	FString Marks(AWarsawDirector& Director, const FWords& Words)
	{
		return WarsawNavProbe::SetMarks(*Director.GetWorld(), Words.IsValidIndex(1) && Words[1] == TEXT("On"));
	}

	FString LeaveWalls(AWarsawDirector& Director, const FWords& Words)
	{
		UAttackMoveRule* const Rule = Director.GetWorld()->GetSubsystem<UAttackMoveRule>();
		if (not IsValid(Rule))
		{
			return TEXT("No such rule here");
		}
		Rule->SetIsOn(Words.IsValidIndex(1) && Words[1] == TEXT("On"));
		return UAttackMoveRule::GetIsOn(Director.GetWorld()) ? TEXT("on") : TEXT("off");
	}

	/** Deadly damage from nobody to your drop-offs, the headquarters among them, and to every combat unit you have. */
	FString Raze(AWarsawDirector& Director, const FWords&)
	{
		constexpr float MoreThanAnyHealth = 1.0e6f;
		TArray<AActor*> Targets;
		for (TObjectIterator<UResourceDropOff> It; It; ++It)
		{
			if (It->GetWorld() == Director.GetWorld() && IsValid(It->GetOwner()))
			{
				Targets.AddUnique(It->GetOwner());
			}
		}
		const int32 DropOffs = Targets.Num();
		if (const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(&Director))
		{
			Targets.Append(SkirmishUnitOrders::GetCombatUnitsOfPlayer(*Manager, UWarsawSitesPart::HumanPlayer));
		}
		for (AActor* const Target : Targets)
		{
			(void)Target->TakeDamage(MoreThanAnyHealth, FDamageEvent(), nullptr, nullptr);
		}
		return FString::Printf(TEXT("%d drop-offs and %d units shot"), DropOffs, Targets.Num() - DropOffs);
	}

	FString Film(AWarsawDirector& Director, const FWords& Words)
	{
		if (not Words.IsValidIndex(1) || Director.FindFilm(FName(*Words[1])) == nullptr)
		{
			return TEXT("Needs a film of DA_Warschau_Films: Opening, JoinedPower, FallenOldTown ...");
		}
		for (TObjectIterator<UWarsawStage> It; It; ++It)
		{
			if (not It->IsTemplate() && It->GetDirector() == &Director && It->PlayFilm(FName(*Words[1])))
			{
				return TEXT("Film runs");
			}
		}
		return TEXT("Film refused");
	}

	FString Slomo(AWarsawDirector& Director, const FWords& Words)
	{
		Director.GetWorldSettings()->SetTimeDilation(FMath::Clamp(GetNumber(Words, 1, 1.f), 0.1f, 20.f));
		return TEXT("Game speed set");
	}

	FString Cut(AWarsawDirector& Director, const FWords&)
	{
		const bool bIsPlaying = Director.GetIsFilmPlaying();
		Director.CutFilm();
		return bIsPlaying ? TEXT("Film ended") : TEXT("No film runs");
	}

	FString Units(AWarsawDirector& Director, const FWords&)
	{
		const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(&Director);
		if (not IsValid(Manager))
		{
			return FString();
		}
		FString Text;
		constexpr int32 Players[] = {1, 2};
		for (const int32 Player : Players)
		{
			const TArray<AActor*> Army = SkirmishUnitOrders::GetCombatUnitsOfPlayer(*Manager, Player);
			Text += FString::Printf(TEXT("player%d=%d "), Player, Army.Num());
		}
		const AActor* const Headquarters = Director.GetPlayerPart()->GetHeadquartersActor();
		Text += FString::Printf(TEXT("headquarters=%s"), IsValid(Headquarters)
			? *Headquarters->GetActorLocation().ToCompactString() : TEXT("none"));
		return Text;
	}

	/** Marks every unit of the map as seen by its enemy, what the fog of war does when it runs. */
	void ShowAll(UWorld& World)
	{
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			if (not It->FindComponentByClass<UFowComp>())
			{
				continue;
			}
			It->Tags.AddUnique(DeveloperSettings::GamePlay::FoW::TagUnitInEnemyVision);
			It->Tags.Remove(DeveloperSettings::GamePlay::FoW::TagUnitHiddenByFog);
			if (It->IsHidden())
			{
				It->SetActorHiddenInGame(false);
			}
		}
	}

	FString Reveal(AWarsawDirector& Director, const FWords& Words)
	{
		constexpr float EverySeconds = 1.f;
		constexpr bool bIsRepeated = true;
		const bool bIsBySight = Words.Contains(TEXT("Sight"));
		void (*const Show)(UWorld&) = bIsBySight ? &WarsawSight::Update : &ShowAll;
		UWorld* const World = Director.GetWorld();
		Show(*World);
		FTimerHandle Handle;
		World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(World, [World, Show]()
		{
			Show(*World);
		}), EverySeconds, bIsRepeated);
		return bIsBySight ? TEXT("Everybody sees as far as with the fog of war") : TEXT("Everybody sees everybody until the map loads again");
	}

	bool TryReadUnit(const FString& Name, FEnemyPlacementUnit& OutUnit)
	{
		const int64 Vehicle = StaticEnum<ETankSubtype>()->GetValueByNameString(Name);
		const int64 Squad = StaticEnum<ESquadSubtype>()->GetValueByNameString(Name);
		if (Vehicle == INDEX_NONE && Squad == INDEX_NONE)
		{
			return false;
		}
		OutUnit = Vehicle != INDEX_NONE ? FEnemyPlacementUnit::MakeVehicle(static_cast<ETankSubtype>(Vehicle))
			: FEnemyPlacementUnit::MakeSquad(static_cast<ESquadSubtype>(Squad));
		return true;
	}

	/** Reads a layout point or a place in metres, such as 262,-190. */
	bool TryReadPlace(const AWarsawDirector& Director, const FString& Word, FVector& OutGround)
	{
		FString East;
		FString North;
		if (not Word.Split(TEXT(","), &North, &East))
		{
			return Director.TryGetGround(FName(*Word), OutGround);
		}
		constexpr double CmPerMetre = 100.0;
		constexpr double HighCm = 10000.0;
		const FVector Place(FCString::Atod(*North) * CmPerMetre, FCString::Atod(*East) * CmPerMetre, 0.0);
		const FVector Up(0.0, 0.0, HighCm);
		FHitResult Hit;
		const bool bIsHit = Director.GetWorld()->LineTraceSingleByChannel(Hit, Place + Up, Place - Up, COLLISION_TRACE_LANDSCAPE);
		OutGround = Hit.ImpactPoint;
		return bIsHit;
	}

	FString Spawn(AWarsawDirector& Director, const FWords& Words)
	{
		FVector Ground;
		if (not Words.IsValidIndex(2) || not TryReadPlace(Director, Words[1], Ground))
		{
			return TEXT("Needs a layout point and units: Spawn hq Tank_PzIII_M*2 Squad_Ger_LMGSquad");
		}
		TArray<FEnemyPlacementUnit> Units;
		for (int32 Index = 2; Index < Words.Num(); ++Index)
		{
			FString Name = Words[Index];
			FString Number;
			(void)Words[Index].Split(TEXT("*"), &Name, &Number);
			FEnemyPlacementUnit Unit;
			if (not TryReadUnit(Name, Unit))
			{
				return TEXT("No such unit: ") + Name;
			}
			constexpr int32 MostOfOne = 20;
			for (int32 Count = 0; Count < FMath::Clamp(FCString::Atoi(*Number), 1, MostOfOne); ++Count)
			{
				Units.Add(Unit);
			}
		}
		Director.GetPlayerPart()->SpawnForceAt(Units, Ground);
		return FString::Printf(TEXT("%d units on their way"), Units.Num());
	}

	/** Takes the army of a checkpoint away, so that Spawn can give another. */
	FString Disband(AWarsawDirector& Director, const FWords&)
	{
		const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(&Director);
		int32 Count = 0;
		if (not IsValid(Manager))
		{
			return TEXT("No units");
		}
		for (AActor* const Unit : SkirmishUnitOrders::GetCombatUnitsOfPlayer(*Manager, UWarsawSitesPart::HumanPlayer))
		{
			if (not Director.GetPoles()->GetIsPole(Unit))
			{
				(void)Unit->Destroy();
				++Count;
			}
		}
		return FString::Printf(TEXT("%d units taken away"), Count);
	}

	/** What the ground still holds within reach of the headquarters. */
	FString DescribeFields(const AWarsawDirector& Director)
	{
		constexpr double NearCm = 16000.0;
		const AActor* const Base = Director.GetPlayerPart()->GetHeadquartersActor();
		int32 Radixite = 0;
		int32 Metal = 0;
		for (TActorIterator<AActor> It(Director.GetWorld()); IsValid(Base) && It; ++It)
		{
			const UResourceComponent* const Field = It->FindComponentByClass<UResourceComponent>();
			if (IsValid(Field) && FVector::Dist2D(It->GetActorLocation(), Base->GetActorLocation()) < NearCm)
			{
				(Field->GetResourceType() == ERTSResourceType::Resource_Metal ? Metal : Radixite) += Field->GetTotalAmount();
			}
		}
		return FString::Printf(TEXT(" in the ground: radixite=%d metal=%d"), Radixite, Metal);
	}

	/** Tells what the player has, and with Empty takes it away, so that a full store does not end the counting. */
	FString Bank(AWarsawDirector& Director, const FWords& Words)
	{
		UPlayerResourceManager* const Resources = FRTS_Statics::GetPlayerResourceManager(&Director);
		if (not IsValid(Resources))
		{
			return TEXT("No resources");
		}
		TMap<ERTSResourceType, int32> Stock;
		for (const ERTSResourceType Type : {ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal,
		                                    ERTSResourceType::Resource_VehicleParts})
		{
			Stock.Add(Type, Resources->GetResourceAmount(Type));
		}
		if (Words.Contains(TEXT("Empty")))
		{
			(void)Resources->PayForCosts(Stock);
		}
		return FString::Printf(TEXT("radixite=%d metal=%d parts=%d"), Stock[ERTSResourceType::Resource_Radixite],
		                       Stock[ERTSResourceType::Resource_Metal], Stock[ERTSResourceType::Resource_VehicleParts])
			+ DescribeFields(Director);
	}

	/** Sends your harvesters to work: the first ones to metal, the others to radixite. */
	FString SendHarvesters(AWarsawDirector& Director, const FWords& Words)
	{
		int32 MetalLeft = FMath::RoundToInt32(GetNumber(Words, 1, 1.f));
		int32 OnMetal = 0;
		int32 OnRadixite = 0;
		for (TActorIterator<AActor> It(Director.GetWorld()); It; ++It)
		{
			UHarvester* const Harvester = It->FindComponentByClass<UHarvester>();
			if (not IsValid(Harvester) || Harvester->GetOwningPlayer() != UWarsawSitesPart::HumanPlayer)
			{
				continue;
			}
			const bool bMetal = MetalLeft > 0 && Harvester->GetCanHarvestResource(ERTSResourceType::Resource_Metal);
			MetalLeft -= bMetal ? 1 : 0;
			(bMetal ? OnMetal : OnRadixite) += 1;
			Harvester->StartAutonomousHarvest(bMetal ? ERTSResourceType::Resource_Metal : ERTSResourceType::Resource_Radixite);
		}
		return FString::Printf(TEXT("harvesters on radixite=%d on metal=%d"), OnRadixite, OnMetal);
	}

	FString Army(AWarsawDirector& Director, const FWords&)
	{
		const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(&Director);
		FString Text;
		if (not IsValid(Manager))
		{
			return Text;
		}
		for (AActor* const Unit : SkirmishUnitOrders::GetCombatUnitsOfPlayer(*Manager, UWarsawSitesPart::HumanPlayer))
		{
			Text += FString::Printf(TEXT("%s at %s | "), *Unit->GetName(),
			                        *SkirmishUnitOrders::GetUnitLocation(*Unit).ToCompactString());
		}
		return Text;
	}

	/** @return Why a vehicle column cannot drive this leg, or nothing. */
	FString FindFault(const UWorld* const World, const FVector& From, const FVector& To)
	{
		FVector Start, Goal;
		if (not UConvoyRouteLibrary::ProjectToVehicleNavmesh(World, From, Start))
		{
			return TEXT("start is off the vehicle navmesh");
		}
		if (not UConvoyRouteLibrary::ProjectToVehicleNavmesh(World, To, Goal))
		{
			return TEXT("end is off the vehicle navmesh");
		}
		TArray<FVector> Points;
		const bool bIsReached = UConvoyRouteLibrary::FindChainedVehiclePath(World, Start, Goal, Points);
		return bIsReached ? FString() : FString::Printf(TEXT("closed, the search ends at %s after %d points"),
			Points.IsEmpty() ? TEXT("its start") : *Points.Last().ToCompactString(), Points.Num());
	}

	FString Roads(AWarsawDirector& Director, const FWords&)
	{
		FString Text;
		int32 Legs = 0;
		int32 Faults = 0;
		for (const TPair<FName, FWarsawPath>& Row : Director.GetLayout().Paths)
		{
			const FString Name = Row.Key.ToString();
			if (not Name.StartsWith(TEXT("convoy")) && not Name.StartsWith(TEXT("raid")))
			{
				continue;
			}
			const TArray<FVector> Path = Director.GetGroundPath(Row.Key);
			for (int32 Index = 1; Index < Path.Num(); ++Index)
			{
				++Legs;
				const FString Fault = FindFault(Director.GetWorld(), Path[Index - 1], Path[Index]);
				if (Fault.IsEmpty())
				{
					continue;
				}
				++Faults;
				Text += FString::Printf(TEXT(" | %s leg %d from %s to %s: %s"), *Name, Index,
				                        *Path[Index - 1].ToCompactString(), *Path[Index].ToCompactString(), *Fault);
			}
		}
		return FString::Printf(TEXT("%d of %d legs closed"), Faults, Legs) + Text;
	}

	FString Trucks(AWarsawDirector& Director, const FWords&)
	{
		FString Text;
		const UWarsawDeathSubsystem* const Death = Director.GetWorld()->GetSubsystem<UWarsawDeathSubsystem>();
		const TArray<FWarsawSpill> Heaps = IsValid(Death) ? Death->GetSpills() : TArray<FWarsawSpill>();
		for (const FWarsawTruck& Row : Director.GetTrucks()->GetTrucks())
		{
			const AWarsawGrainTruck* const Truck = Row.Truck.Get();
			if (not IsValid(Truck))
			{
				continue;
			}
			Text += FString::Printf(TEXT("%d %s to %s %s%s at %s speed=%.0f"), Row.Number, *Truck->GetName(),
			                        *UEnum::GetValueAsString(Row.Pocket), *UEnum::GetValueAsString(Row.State),
			                        Row.bWaitsForBloom ? TEXT(" bloom") : TEXT(""),
			                        *Truck->GetActorLocation().ToCompactString(), Truck->GetVelocity().Size2D());
			for (const FWarsawSpill& Heap : Heaps)
			{
				Text += FString::Printf(TEXT(" spill=%d m=%.0f reach=%.0f"), static_cast<int32>(Heap.State),
				                        FVector::Dist2D(Truck->GetActorLocation(), Heap.Location) / 100.0, Heap.ReachCm / 100.f);
			}
			Text += TEXT(" | ");
		}
		return Text.IsEmpty() ? TEXT("No captured truck") : Text;
	}

	// Units of the Drive command.
	TArray<TWeakObjectPtr<AActor>> Driven;

	FString Drive(AWarsawDirector& Director, const FWords& Words)
	{
		constexpr double ApartCm = 900.0;
		constexpr double LiftCm = 60.0;
		constexpr double WayCm = 20000.0;
		FVector Place;
		if (Words.IsValidIndex(1) && Words[1].StartsWith(TEXT("/")) && Director.TryGetGround(TEXT("hq"), Place))
		{
			UClass* const Kind = LoadClass<AActor>(nullptr, *Words[1]);
			Place += FVector(-3000.0, Driven.Num() * ApartCm, LiftCm);
			AActor* const Unit = Kind ? FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
				*Director.GetWorld(), Kind, FTransform(Place), UWarsawSitesPart::HumanPlayer,
				ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn) : nullptr;
			Driven.Add(Unit);
			return GetNameSafe(Unit);
		}
		FString Text;
		for (const TWeakObjectPtr<AActor>& Unit : Driven)
		{
			if (not Unit.IsValid())
			{
				continue;
			}
			// Vehicles only drive on what answers this trace channel.
			FHitResult Ground;
			FCollisionQueryParams Query;
			Query.AddIgnoredActor(Unit.Get());
			const FVector Here = Unit->GetActorLocation();
			(void)Director.GetWorld()->LineTraceSingleByChannel(
				Ground, Here + FVector(0.0, 0.0, 200.0), Here - FVector(0.0, 0.0, 300.0), COLLISION_TRACE_LANDSCAPE, Query);
			UPrimitiveComponent* const Body = Cast<UPrimitiveComponent>(Unit->GetRootComponent());
			Text += FString::Printf(TEXT("%s at %s speed=%.0f ground=%s below=%.0f mass=%.0f | "), *Unit->GetName(),
			                        *Here.ToCompactString(), Body ? Body->GetPhysicsLinearVelocity().Size2D() : -1.0,
			                        *GetNameSafe(Ground.GetActor()), Ground.Distance - 200.f, Body ? Body->GetMass() : 0.f);
			if (Words.IsValidIndex(1))
			{
				continue;
			}
			(void)SkirmishUnitOrders::IssueMove(*Unit, Unit->GetActorLocation() - FVector(0.0, WayCm, 0.0), 1500.0);
		}
		return Text;
	}

	TArray<FEnemyPlacementUnit> GetAllUnits(const AWarsawDirector& Director)
	{
		const UWarsawForces& Forces = Director.GetForces();
		TArray<FEnemyPlacementUnit> Units = Forces.PragaProbe.Units;
		Units.Append(Forces.LateDivision.Units);
		Units.Append(Forces.BatteryGuns.Units);
		for (const FWarsawGarrison& Row : Forces.Garrisons)
		{
			Units.Append(Row.Units);
		}
		for (const FWarsawUnits& Row : Forces.RaidsByWeight)
		{
			Units.Append(Row.Units);
		}
		if (IsValid(Director.GetCheckpoints()))
		{
			for (const FWarsawCheckpoint& Row : Director.GetCheckpoints()->Checkpoints)
			{
				Units.Append(Row.Force);
			}
		}
		return Units;
	}

	FString Check(AWarsawDirector& Director, const FWords&)
	{
		const ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(&Director);
		if (not IsValid(Spawner))
		{
			return TEXT("No unit spawner on the map");
		}
		TSet<FString> Missing;
		const TArray<FEnemyPlacementUnit> Units = GetAllUnits(Director);
		for (const FEnemyPlacementUnit& Unit : Units)
		{
			const FTrainingOption Option = Unit.ToTrainingOption();
			if (not Spawner->GetHasClassForTrainingOption(Option))
			{
				Missing.Add(Option.GetTrainingName());
			}
		}
		return FString::Printf(TEXT("checked=%d missing=%d %s"), Units.Num(), Missing.Num(),
		                       *FString::Join(Missing.Array(), TEXT(",")));
	}

	FString Groups(AWarsawDirector& Director, const FWords&)
	{
		return Director.GetEnemyPart()->Describe();
	}

	FString Poles(AWarsawDirector& Director, const FWords& Words)
	{
		if (Words.IsValidIndex(1) && Words[1] == TEXT("Wake"))
		{
			Director.GetPoles()->WakeAll();
		}
		return Director.GetPoles()->Describe();
	}

	struct FCommand
	{
		const TCHAR* Name;
		const TCHAR* Help;
		FString (*Run)(AWarsawDirector&, const FWords&);
	};

	const FCommand Commands[] = {
		{TEXT("List"), TEXT("shows the checkpoints"), &List},
		{TEXT("Go"), TEXT("<checkpoint> loads the map and starts there"), &Go},
		{TEXT("State"), TEXT("prints the mission state"), &State},
		{TEXT("Finish"), TEXT("fulfils the running stage"), &Finish},
		{TEXT("Speed"), TEXT("<times> speeds up the mission clock, units stay normal; 1 = normal"), &Speed},
		{TEXT("Skip"), TEXT("<seconds> lets mission time pass at once"), &Skip},
		{TEXT("Truck"), TEXT("a captured grain truck at the headquarters"), &Truck},
		{TEXT("Send"), TEXT("<Brewery|Power|OldTown> sends the newest captured truck to that pocket"), &Send},
		{TEXT("Map"), TEXT("opens or closes the tactical map"), &Map},
		{TEXT("Plate"), TEXT("reads the mission's plate in the tactical map, and names its widgets over the battlefield"), &Plate},
		{TEXT("Press"), TEXT("<Brewery|Power|OldTown> presses that button of the newest truck in the tactical map"), &Press},
		{TEXT("Click"), TEXT("<Brewery|Power|OldTown> the same with the mouse, the map must be open"), &Click},
		{TEXT("Convoy"), TEXT("[South|River] sends a grain convoy now; Broken = the next one gets a road nobody can drive"), &Convoy},
		{TEXT("Raid"), TEXT("<IslandNorth|IslandSouth|Power|Brewery|OldTown|Praga> sends a raid now"), &Raid},
		{TEXT("Block"), TEXT("<Brewery|Power|OldTown> puts a raid on the road of a pocket at once"), &Block},
		{TEXT("Shell"), TEXT("<WAR_Dump|WAR_Junction> shoots a side target to pieces with nobody near"), &Shell},
		{TEXT("Spill"), TEXT("[metres] drops grain on the road ahead of a captured truck; the Purple Death grows on it"), &Spill},
		{TEXT("Clear"), TEXT("<Brewery|Power|OldTown> removes the raids at a pocket and opens its road"), &Clear},
		{TEXT("Feed"), TEXT("<Brewery|Power|OldTown> [trucks] delivers grain"), &Feed},
		{TEXT("Food"), TEXT("<Brewery|Power|OldTown> <0-100> sets the food"), &Food},
		{TEXT("Kill"), TEXT("<Brewery|Power|OldTown> lets a pocket fall"), &Kill},
		{TEXT("Blow"), TEXT("<WeighStation|AmmoDump|RailJunction|PalmHouse|Boats> does a side target"), &Blow},
		{TEXT("Garrison"), TEXT("<g_gate|g_court|g_island ...> removes a garrison"), &Garrison},
		{TEXT("SecondWay"), TEXT("opens the way of the Old Town"), &SecondWay},
		{TEXT("Assault"), TEXT("removes the gate garrison and calls the late division"), &Assault},
		{TEXT("Breach"), TEXT("[Second] breaches the Citadel"), &Breach},
		{TEXT("Vault"), TEXT("<seconds> sets what is left of the fire"), &Vault},
		{TEXT("Win"), TEXT("reaches the vault"), &Win},
		{TEXT("March"), TEXT("<layout point> [Guard] [Half] sends your army there; Guard = units within 70 m of the headquarters stay"), &March},
		{TEXT("Look"), TEXT("<layout point|truck> moves the camera there"), &Look},
		{TEXT("Slomo"), TEXT("<times> speeds up the whole game"), &Slomo},
		{TEXT("Film"), TEXT("<name> plays that film now"), &Film},
		{TEXT("Tremble"), TEXT("<seconds> logs how every vehicle trembles on the spot"), &Tremble},
		{TEXT("Marks"), TEXT("Off|On: standing vehicles mark the navigation or not, to measure the cost"), &Marks},
		{TEXT("LeaveWalls"), TEXT("On|Off: attack moves leave targets behind walls, until the map loads again"), &LeaveWalls},
		{TEXT("Sight"), TEXT("<seconds> logs who is seen, how late, and which guns aim at something behind a wall"), &Sight},
		{TEXT("Raze"), TEXT("shoots your drop-offs and all your units; the headquarters dies too"), &Raze},
		{TEXT("Effects"), TEXT("names every effect and area mark in the picture, for the log"), &Effects},
		{TEXT("Cut"), TEXT("ends the running film"), &Cut},
		{TEXT("Units"), TEXT("counts the armies"), &Units},
		{TEXT("Reinforce"), TEXT("<checkpoint> <layout point> [number] gives you the units of that checkpoint once more"), &Reinforce},
		{TEXT("Army"), TEXT("lists your units and where they stand"), &Army},
		{TEXT("Reveal"), TEXT("[Sight] both armies see each other, or only as far as with the fog of war; for runs without a graphics card, where it does not start"), &Reveal},
		{TEXT("Spawn"), TEXT("<layout point> <unit>[*number]... gives you these units"), &Spawn},
		{TEXT("Disband"), TEXT("takes your army away; the Poles stay"), &Disband},
		{TEXT("Bank"), TEXT("[Empty] tells your radixite, metal and vehicle parts; Empty = takes them away"), &Bank},
		{TEXT("Harvest"), TEXT("[number on metal] sends all your harvesters to work; one to metal unless you say otherwise"), &SendHarvesters},
		{TEXT("Roads"), TEXT("names the legs of the convoy and raid roads that vehicles cannot drive"), &Roads},
		{TEXT("Goals"), TEXT("shows whether a truck reaches the yard of each pocket"), &Goals},
		{TEXT("Trucks"), TEXT("shows where the captured trucks are"), &Trucks},
		{TEXT("Drive"), TEXT("[class path] spawns a unit at the headquarters; without a class all of them drive 200 m west; ? shows them"), &Drive},
		{TEXT("Groups"), TEXT("lists the enemy groups: units, what they do, metres from their post"), &Groups},
		{TEXT("Poles"), TEXT("[Wake] counts the defenders of the pockets; Wake = they fight before you are near"), &Poles},
		{TEXT("Check"), TEXT("names the unit types of the mission that the unit spawner does not know"), &Check}
	};
}

FString WarsawDeveloper::Run(AWarsawDirector& Director, const TArray<FString>& Words)
{
#if UE_BUILD_SHIPPING
	return FString();
#else
	using namespace WarsawDeveloperPrivate;
	if (Words.IsEmpty() || not Director.GetIsReady())
	{
		return TEXT("The mission has not started yet.");
	}
	for (const FCommand& Command : Commands)
	{
		if (Words[0].Equals(Command.Name, ESearchCase::IgnoreCase))
		{
			const FString Answer = Command.Run(Director, Words);
			// The events of the command go out now, so its result is there when the console closes.
			Director.SkipSeconds(0.f);
			UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW command %s: %s"), *FString::Join(Words, TEXT(" ")), *Answer);
			return Answer;
		}
	}
	return TEXT("Unknown command ") + Words[0];
#endif
}

FString WarsawDeveloper::Describe(const AWarsawDirector& Director)
{
	const FWarsawState& State = Director.GetState();
	FString Text = FString::Printf(
		TEXT("stage=%s clock=%.0f hunger=%.0f hq=%d truck=%d landing=%.0f convoys=%d roads=%d raidpairs=%d dug=%.0f second=%d"),
		*StaticEnum<EWarsawStageId>()->GetNameStringByValue(static_cast<int64>(State.Stage)), State.Clock, State.HungerClock,
		State.bIsHqDeployed, State.bIsGrainTruckCaptured, State.LandingHeldAt, State.ConvoysSent, State.Roads.Num(),
		State.RaidPairsSent, State.DugSeconds, State.bIsSecondWayOpen);
	for (int32 Index = 0; Index < FWarsawState::PocketCount; ++Index)
	{
		const FWarsawPocketState& Pocket = State.Pockets[Index];
		Text += FString::Printf(TEXT(" %s=%.2f/%d/%s%s"),
		                        *StaticEnum<EWarsawPocket>()->GetNameStringByValue(Index), Pocket.Food, Pocket.Trucks,
		                        *StaticEnum<EWarsawPocketLife>()->GetNameStringByValue(static_cast<int64>(Pocket.Life)),
		                        Pocket.bIsBlocked ? TEXT("/blocked") : TEXT(""));
	}
	Text += TEXT(" sites=");
	for (const EWarsawSite Site : State.Sites)
	{
		Text += StaticEnum<EWarsawSite>()->GetNameStringByValue(static_cast<int64>(Site)) + TEXT(",");
	}
	Text += FString::Printf(TEXT(" gatedead=%d courtdead=%d late=%d breached=%d bysecond=%d vault=%.0f/%.0f trucks=%d won=%d"),
	                        State.bIsGateGarrisonDead, State.bIsCourtGarrisonDead, State.bIsLateDivisionIn, State.bIsBreached,
	                        State.bIsBreachedBySecondWay, State.VaultLeft, State.VaultTotal,
	                        Director.GetTrucks()->GetTrucks().Num(), State.bIsWon);
	Text += TEXT(" world=") + WarsawDeveloperPrivate::DescribeWorld(Director);
	return Text;
}

#if !UE_BUILD_SHIPPING
namespace WarsawConsolePrivate
{
	void Print(FOutputDevice& Output)
	{
		for (const WarsawDeveloperPrivate::FCommand& Command : WarsawDeveloperPrivate::Commands)
		{
			Output.Logf(TEXT("Warsaw %s %s"), Command.Name, Command.Help);
		}
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice Command(
		TEXT("Warsaw"),
		TEXT("Skip-forward for Ger_Warschau. Type Warsaw without words for the list."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(
			[](const TArray<FString>& Words, UWorld* const World, FOutputDevice& Output)
			{
				AWarsawDirector* const Director = AWarsawDirector::Get(World);
				if (not IsValid(Director))
				{
					Output.Log(TEXT("This map has no Warsaw mission."));
					return;
				}
				if (Words.IsEmpty())
				{
					Print(Output);
					return;
				}
				Output.Log(WarsawDeveloper::Run(*Director, Words));
			}));
}
#endif
