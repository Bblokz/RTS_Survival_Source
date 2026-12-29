// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailPlayerTestSubsystem.h"

#if RTS_WITH_MAP_TESTS
// The weapon headers are not self-contained: these engine types must come first.
#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailConstructionComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailDepot.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailPlacementComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailCar.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHatch.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBay.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBays.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBaysComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTrafficComponent.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingMenuManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/SellMode/RTSSellRules.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

namespace ShieldRailPlayerBays
{
	constexpr EBuildingExpansionType Types[] = {
		EBuildingExpansionType::BTX_RusRailRepairBay, EBuildingExpansionType::BTX_RusRailMedBay
	};
	constexpr float DamagedShare = 0.35f;
	constexpr float WholeShare = 0.98f;
	// Free ground around the bay's own place: a hull is longer than its middle, a man is not.
	constexpr double OutsideMargins[] = {250.0, 0.0};
	const TCHAR* const TankPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/")
		TEXT("Rus_Vehicle_T3476_Soviet.Rus_Vehicle_T3476_Soviet_C");
	const TCHAR* const SquadPath = TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");
	// Fresh units: one that has fought in the yard may be down to its last man.
	constexpr int32 MostBayUnits = 6;
	constexpr double BayUnitLoadTime = 3.0;

	// In the bay's own frame, the one of the unit or soldier that is deepest inside.
	FVector2D FindInnermost(AActor& Unit, const ABuildingExpansion& Bay, const FVector2D& Half)
	{
		TArray<FVector> Spots;
		if (ASquadController* Squad = Cast<ASquadController>(&Unit))
		{
			for (ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
			{
				if (RTSFunctionLibrary::RTSIsValid(Soldier))
				{
					Spots.Add(Soldier->GetActorLocation());
				}
			}
		}
		if (Spots.IsEmpty())
		{
			Spots.Add(CastChecked<ICommands>(&Unit)->GetOwnerLocation());
		}
		FVector2D Innermost(UE_BIG_NUMBER);
		for (const FVector& Spot : Spots)
		{
			const FVector2D InBay(Bay.GetActorTransform().InverseTransformPositionNoScale(Spot));
			Innermost = (InBay / Half).GetAbsMax() < (Innermost / Half).GetAbsMax() ? InBay : Innermost;
		}
		return Innermost;
	}

	FVector2D GetHalfPlace(const int32 Index)
	{
		return ShieldRailHQBays::Find(Types[Index])->Size * 0.5 + FVector2D(OutsideMargins[Index]);
	}

	bool GetIsPlaceholderRun()
	{
		return FParse::Param(FCommandLine::Get(), TEXT("ShieldRailBaysPlaceholder"));
	}

	/** @return The health of a unit, for a squad that of its weakest living soldier. */
	float GetHealthShare(AActor& Unit)
	{
		ASquadController* Squad = Cast<ASquadController>(&Unit);
		if (Squad == nullptr)
		{
			const UHealthComponent* Health = Unit.FindComponentByClass<UHealthComponent>();
			return IsValid(Health) ? Health->GetHealthPercentage() : 0.f;
		}
		float Lowest = 1.f;
		for (const ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
		{
			const UHealthComponent* Health = Soldier->FindComponentByClass<UHealthComponent>();
			Lowest = IsValid(Health) ? FMath::Min(Lowest, Health->GetHealthPercentage()) : Lowest;
		}
		return Lowest;
	}

	void SetHealthShare(const AActor& Unit, const float Share)
	{
		if (UHealthComponent* Health = Unit.FindComponentByClass<UHealthComponent>())
		{
			Health->SetCurrentHealth(Health->GetMaxHealth() * Share);
		}
	}

	void DamageUnit(AActor& Unit)
	{
		ASquadController* Squad = Cast<ASquadController>(&Unit);
		if (Squad == nullptr)
		{
			SetHealthShare(Unit, DamagedShare);
			return;
		}
		for (const ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
		{
			SetHealthShare(*Soldier, DamagedShare);
		}
	}
}

void UShieldRailPlayerTestSubsystem::BuyBays()
{
	using namespace ShieldRailPlayerBays;
	const UPlayerResourceManager* Resources = GetPlayer()->GetPlayerResourceManager();
	UShieldRailHQBaysComponent* Bays = UShieldRailHQBaysComponent::FindOrAdd(*FindBase());
	const auto Click = [this](const EBuildingExpansionType Type)
	{
		bool bIsLocked = false;
		const FTrainingOption Option(EAllUnitType::UNType_BuildingExpansion, static_cast<uint8>(Type));
		GetMenu()->MapTest_ClickTrainingOption(FindHeadquarters()->GetTrainerComponent(), Option, bIsLocked);
	};
	const auto GetWealth = [Resources]()
	{
		return FIntPoint(Resources->GetResourceAmount(ERTSResourceType::Resource_Radixite),
		                 Resources->GetResourceAmount(ERTSResourceType::Resource_Metal));
	};
	for (const EBuildingExpansionType Type : Types)
	{
		FillStorage();
		const FIntPoint Before = GetWealth();
		const FShieldRailPlayerPrice* Price = GetDefault<UShieldRailSettings>()->FindPlayerPrice(Type);
		Click(Type);
		const FIntPoint Paid = Before - GetWealth();
		// The second click must not cost or build anything.
		Click(Type);
		const bool bIsPaidOnce = Price != nullptr && Paid == FIntPoint(Price->Radixite, Price->Metal) &&
			Before - GetWealth() == Paid;
		if (not IsValid(Bays->FindBay(Type)) || not bIsPaidOnce)
		{
			Finish(false, FString::Printf(TEXT("bay %d: there=%d refusal=%d paid=%s"), static_cast<int32>(Type),
			                              IsValid(Bays->FindBay(Type)) ? 1 : 0, static_cast<int32>(Bays->GetRefusal(Type)),
			                              *Paid.ToString()));
			return;
		}
		// The first is cancelled once and bought again.
		if (Type != Types[0])
		{
			continue;
		}
		const bool bIsCancelled = GetPlayer()->GetShieldRailPlacement()->CancelBay(Type);
		if (not bIsCancelled || GetWealth() != Before || IsValid(Bays->FindBay(Type)))
		{
			Finish(false, TEXT("a cancelled bay does not give everything back"));
			return;
		}
		Click(Type);
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER both bays bought"));
	EnterStep(EStep::CheckHatch);
}

void UShieldRailPlayerTestSubsystem::CheckHatch()
{
	const ANomadicVehicle* Headquarters = FindHeadquarters();
	TInlineComponentArray<UShieldRailHatchPost*> Posts(Headquarters);
	if (not M_HatchTarget.IsValid())
	{
		UClass* Class = LoadClass<AActor>(nullptr, ShieldRailPlayerBays::TankPath);
		// Before the hatch tower, on the drop-off side of the HQ, within reach of a rifle.
		const FTransform Building = Headquarters->GetAttachToMeshComponent()->GetComponentTransform();
		const FVector Place = Building.TransformPosition(FVector(900.0, 3600.0, 200.0));
		M_HatchTarget = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			*GetWorld(), Class, FTransform(Place), static_cast<uint8>(RTSPlayers::FirstAIPlayer),
			ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
		return;
	}
	if (UHealthComponent* Health = M_HatchTarget->FindComponentByClass<UHealthComponent>())
	{
		Health->SetCurrentHealth(Health->GetMaxHealth());
	}
	M_NextStepAt = 0.0;
	int32 FiredCount = 0;
	for (const UShieldRailHatchPost* Post : Posts)
	{
		ACPPTurretsMaster* Soldier = Post->GetMountedTurret();
		const TArray<UWeaponState*> Weapons = IsValid(Soldier) ? Soldier->GetWeapons() : TArray<UWeaponState*>();
		if (Weapons.IsEmpty())
		{
			continue;
		}
		const int32 Rounds = Weapons[0]->GetCurrentMagCapacity();
		int32& Last = M_HatchRounds.FindOrAdd(Post->GetFName(), Rounds);
		if (Rounds < Last && not M_HatchFired.Contains(Post->GetFName()))
		{
			M_HatchFired.Add(Post->GetFName());
			UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER hatch %s fired: %s"), *Post->GetName(),
			       *Soldier->GetClass()->GetName());
		}
		Last = Rounds;
		FiredCount += M_HatchFired.Contains(Post->GetFName()) ? 1 : 0;
	}
	if (Posts.Num() == GetDefault<UShieldRailSettings>()->HQHatchSoldiers.Num() && FiredCount == Posts.Num())
	{
		M_HatchTarget->Destroy();
		EnterStep(EStep::ServeUnits);
	}
}

void UShieldRailPlayerTestSubsystem::ServeUnits()
{
	using namespace ShieldRailPlayerBays;
	const UShieldRailHQBaysComponent* Bays = UShieldRailHQBaysComponent::FindOrAdd(*FindBase());
	int32 DoneCount = 0;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Types); ++Index)
	{
		const ABuildingExpansion* Bay = Bays->FindBay(Types[Index]);
		if (not IsValid(Bay))
		{
			Finish(false, FString::Printf(TEXT("bay %d is gone"), Index));
			return;
		}
		if (not Bay->GetIsStanding())
		{
			return;
		}
	}
	// One after the other, so that each can be seen at work.
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Types); ++Index)
	{
		const ABuildingExpansion* Bay = Bays->FindBay(Types[Index]);
		IShieldRailHQBay* Works = ShieldRailHQBays::FindWorks(*Bay);
		if (Works == nullptr)
		{
			if (not GetIsPlaceholderRun())
			{
				Finish(false, Bay->GetName() + TEXT(" is no working bay"));
				return;
			}
			++DoneCount;
			continue;
		}
		if (M_BayUnitsDone.Contains(Index))
		{
			++DoneCount;
			continue;
		}
		AActor* Unit = FindOrSpawnBayUnit(Index);
		if (Unit == nullptr || not ServeUnit(Index, *Works, *Bay, *Unit))
		{
			return;
		}
		M_BayUnitsDone.Add(Index);
		++DoneCount;
	}
	if (DoneCount == UE_ARRAY_COUNT(Types))
	{
		EnterStep(EStep::TradeBays);
	}
}

AActor* UShieldRailPlayerTestSubsystem::FindOrSpawnBayUnit(const int32 Index)
{
	using namespace ShieldRailPlayerBays;
	const double Now = GetWorld()->GetTimeSeconds();
	AActor* Unit = M_BayUnits[Index].Get();
	if (IsValid(Unit) && RTSFunctionLibrary::RTSIsValid(Unit))
	{
		return Now - M_BayUnitSpawnedAt < BayUnitLoadTime ? nullptr : Unit;
	}
	if (++M_BayUnitCount > MostBayUnits)
	{
		Finish(false, FString::Printf(TEXT("the enemy kills every unit for bay %d"), Index));
		return nullptr;
	}
	M_ServedUnits.Remove(Index);
	bM_WasBayWorking[Index] = false;
	M_BayUnitSpawnedAt = Now;
	// On the bays' side, clear of the loop track.
	const FTransform Building = FindHeadquarters()->GetAttachToMeshComponent()->GetComponentTransform();
	const FVector Place = Building.TransformPosition(FVector(1300.0, -5000.0, 200.0));
	M_BayUnits[Index] = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*GetWorld(), LoadClass<AActor>(nullptr, Index == 0 ? TankPath : SquadPath), FTransform(Place),
		static_cast<uint8>(RTSPlayers::HumanPlayer), ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	return nullptr;
}

bool UShieldRailPlayerTestSubsystem::ServeUnit(
	const int32 Index, IShieldRailHQBay& Works, const ABuildingExpansion& Bay, AActor& Unit)
{
	using namespace ShieldRailPlayerBays;
	if (not M_ServedUnits.Contains(Index))
	{
		DamageUnit(Unit);
		const bool bIsTaken = Works.GetCanServe(Unit) && Works.OrderInto(Unit);
		UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER bay=%s unit=%s taken=%d why=%s"), *Bay.GetName(),
		       *Unit.GetName(), bIsTaken ? 1 : 0, *Works.GetRefusal(Unit).ToString());
		if (not bIsTaken)
		{
			Finish(false, Bay.GetName() + TEXT(" refuses a damaged unit"));
			return false;
		}
		M_ServedUnits.Add(Index);
		return false;
	}
	bM_WasBayWorking[Index] |= Works.GetIsWorking();
	const FVector2D HalfPlace = GetHalfPlace(Index);
	const FVector2D InBay = FindInnermost(Unit, Bay, HalfPlace);
	const bool bIsOutside = (InBay / HalfPlace).GetAbsMax() > 1.0;
	const bool bIsDone = bM_WasBayWorking[Index] && not Works.GetIsWorking() && bIsOutside &&
		GetHealthShare(Unit) >= WholeShare;
	UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER bay=%s works=%d health=%.2f outside=%d in_bay=%s"), *Bay.GetName(),
	       Works.GetIsWorking() ? 1 : 0, GetHealthShare(Unit), bIsOutside ? 1 : 0, *InBay.ToString());
	return bIsDone;
}

bool UShieldRailPlayerTestSubsystem::GetIsBaySceneReady(const FString& Name) const
{
	using namespace ShieldRailPlayerBays;
	const UShieldRailHQBaysComponent* Bays = UShieldRailHQBaysComponent::FindOrAdd(*FindBase());
	const ABuildingExpansion* Repair = Bays->FindBay(Types[0]);
	const ABuildingExpansion* Med = Bays->FindBay(Types[1]);
	if (not IsValid(Repair) || not IsValid(Med))
	{
		return false;
	}
	if (Name == TEXT("8_bays"))
	{
		return Repair->GetIsStanding() && Med->GetIsStanding();
	}
	const int32 Index = Name == TEXT("8_repair_bay") ? 0 : 1;
	const IShieldRailHQBay* Works = ShieldRailHQBays::FindWorks(Index == 0 ? *Repair : *Med);
	AActor* Unit = M_BayUnits[Index].Get();
	// In the middle of its work, not while the unit still drives in.
	const float Health = IsValid(Unit) && M_ServedUnits.Contains(Index) ? GetHealthShare(*Unit) : 0.f;
	return Works != nullptr && Works->GetIsWorking() && Health > DamagedShare + 0.1f && Health < WholeShare;
}

void UShieldRailPlayerTestSubsystem::StageBayPicture(const FString& Name) const
{
	constexpr float NearZoom = 3500.f;
	constexpr float PlateZoom = 5500.f;
	const FTransform Building = FindHeadquarters()->GetAttachToMeshComponent()->GetComponentTransform();
	if (Name == TEXT("8_repair_bay") || Name == TEXT("8_med_bay"))
	{
		const FShieldRailHQBayPlace* Place = ShieldRailHQBays::Find(ShieldRailPlayerBays::Types[Name == TEXT("8_med_bay") ? 1 : 0]);
		LookAt(Building.TransformPosition(Place->Middle), NearZoom);
		return;
	}
	const FVector Hatch(-100.0, 1360.0, 0.0);
	LookAt(Name == TEXT("8_hatch") ? Building.TransformPosition(Hatch) : Building.GetLocation(),
	       Name == TEXT("8_hatch") ? NearZoom : PlateZoom);
}

bool UShieldRailPlayerTestSubsystem::TrySellBay(ABuildingExpansion& Bay, const EBuildingExpansionType Type)
{
	const FShieldRailPlayerPrice* Price = GetDefault<UShieldRailSettings>()->FindPlayerPrice(Type);
	FRTSSellQuote Quote;
	const bool bIsSold = RTSSellRules::ExecuteSale(&Bay, Quote);
	const int32 Radixite = Quote.Refund.FindRef(ERTSResourceType::Resource_Radixite);
	const int32 Metal = Quote.Refund.FindRef(ERTSResourceType::Resource_Metal);
	const bool bIsRight = Price != nullptr &&
		FMath::Abs(Radixite - Price->Radixite * RTSSellRules::RefundFraction) <= 1.f &&
		FMath::Abs(Metal - Price->Metal * RTSSellRules::RefundFraction) <= 1.f;
	UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER sold=%d refund=%d/%d refusal=%d"), bIsSold ? 1 : 0, Radixite,
	       Metal, static_cast<int32>(Quote.Refusal));
	if (not bIsSold || not bIsRight)
	{
		Finish(false, TEXT("a bay is not sold for its share of the price"));
		return false;
	}
	return true;
}

bool UShieldRailPlayerTestSubsystem::TryBuyBayAgain(const EBuildingExpansionType Type)
{
	FillStorage();
	bool bIsLocked = false;
	const FTrainingOption Option(EAllUnitType::UNType_BuildingExpansion, static_cast<uint8>(Type));
	GetMenu()->MapTest_ClickTrainingOption(FindHeadquarters()->GetTrainerComponent(), Option, bIsLocked);
	const ABuildingExpansion* Bay = UShieldRailHQBaysComponent::FindOrAdd(*FindBase())->FindBay(Type);
	if (not IsValid(Bay))
	{
		Finish(false, FString::Printf(TEXT("bay %d cannot be bought again"), static_cast<int32>(Type)));
		return false;
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER bought again %s"), *Bay->GetName());
	return true;
}

bool UShieldRailPlayerTestSubsystem::GetIsCraneHelping(
	const ABuildingExpansion& Bay, const EBuildingExpansionType Type)
{
	const TOptional<float> Progress = UShieldRailConstructionComponent::FindOrAdd(*FindBase())->GetProgress(Bay);
	const double Now = GetWorld()->GetTimeSeconds();
	constexpr double SampleSeconds = 6.0;
	if (not Progress.IsSet() || (M_BuildSampleAt > 0.0 && Now - M_BuildSampleAt < SampleSeconds))
	{
		return false;
	}
	const float Speed = (Progress.GetValue() - M_BuildSample) * ShieldRailDepot::GetBuildSeconds(Type) /
		FMath::Max(Now - M_BuildSampleAt, SampleSeconds);
	const bool bHasSample = M_BuildSampleAt > 0.0;
	M_BuildSampleAt = Now;
	M_BuildSample = Progress.GetValue();
	UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER building speed=%.2f sampled=%d"), Speed, bHasSample ? 1 : 0);
	for (const FShieldRailDriver& Driver : FindBase()->GetTraffic()->GetDrivers())
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER car=%s crane=%d at=%s goal=%s has=%d drives=%d ordered=%d waits=%d in_shed=%d"),
		       *Driver.Car->GetName(), Driver.Car->GetKind() == EShieldRailCarKind::Crane ? 1 : 0,
		       *Driver.Car->GetActorLocation().ToCompactString(), *Driver.Goal.ToCompactString(), Driver.bHasGoal ? 1 : 0,
		       Driver.Car->GetIsDriving() ? 1 : 0, Driver.bIsOrdered ? 1 : 0, Driver.bIsWaiting ? 1 : 0,
		       Driver.bIsLeavingShed ? 1 : 0);
	}
	for (const FShieldRailTenant& Tenant : FindBase()->GetTenants())
	{
		const ABuildingExpansion* Building = Cast<ABuildingExpansion>(Tenant.Building.Get());
		if (IsValid(Building) && not Building->GetIsStanding())
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER unfinished %s"), *Building->GetName());
		}
	}
	// Between without a crane (1) and with one (the factor).
	return bHasSample && Speed > (1.f + GetDefault<UShieldRailSettings>()->CraneBuildSpeedFactor) * 0.5f;
}

void UShieldRailPlayerTestSubsystem::TradeBays()
{
	using namespace ShieldRailPlayerBays;
	enum ETradePhase { Sell, BuySold, BuyLost, WaitForBoth };
	const UShieldRailHQBaysComponent* Bays = UShieldRailHQBaysComponent::FindOrAdd(*FindBase());
	ABuildingExpansion* RepairBay = Bays->FindBay(Types[0]);
	ABuildingExpansion* MedBay = Bays->FindBay(Types[1]);
	bool bIsDone = false;
	switch (M_TradePhase)
	{
	case Sell:
		bIsDone = IsValid(MedBay) && TrySellBay(*MedBay, Types[1]);
		break;
	case BuySold:
		bIsDone = not IsValid(MedBay) && TryBuyBayAgain(Types[1]);
		if (bIsDone && IsValid(RepairBay))
		{
			RepairBay->TriggerDestroyActor(ERTSDeathType::Kinetic);
		}
		break;
	case BuyLost:
		bIsDone = not IsValid(RepairBay) && TryBuyBayAgain(Types[0]);
		break;
	default:
		if (IsValid(RepairBay) && RepairBay->GetIsStanding() && IsValid(MedBay) && MedBay->GetIsStanding())
		{
			EnterStep(EStep::LoseHQ);
		}
		return;
	}
	M_TradePhase += bIsDone ? 1 : 0;
}

void UShieldRailPlayerTestSubsystem::WatchBayCrane()
{
	const EBuildingExpansionType Type = ShieldRailPlayerBays::Types[0];
	// The crane may come from the far end of the base and arrive too late for the first ones.
	constexpr int32 MostTries = 3;
	ABuildingExpansion* Bay = UShieldRailHQBaysComponent::FindOrAdd(*FindBase())->FindBay(Type);
	if (not IsValid(Bay))
	{
		M_BuildSampleAt = 0.0;
		(void)TryBuyBayAgain(Type);
		return;
	}
	if (GetIsCraneHelping(*Bay, Type))
	{
		EnterStep(EStep::CutTrack);
		return;
	}
	if (not Bay->GetIsStanding())
	{
		return;
	}
	if (++M_TradePhase >= MostTries)
	{
		Finish(false, TEXT("the crane did not help with the bay"));
		return;
	}
	Bay->TriggerDestroyActor(ERTSDeathType::Kinetic);
}

bool UShieldRailPlayerTestSubsystem::GetAreBaysLost() const
{
	const UShieldRailHQBaysComponent* Bays = UShieldRailHQBaysComponent::FindOrAdd(*FindBase());
	return not IsValid(Bays->FindBay(ShieldRailPlayerBays::Types[0])) &&
		not IsValid(Bays->FindBay(ShieldRailPlayerBays::Types[1]));
}
#endif
